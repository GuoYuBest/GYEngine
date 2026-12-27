"""Bake one static Lambertian bounce for the Indoor Corner Test scene."""

import argparse
import ast
from dataclasses import dataclass
from pathlib import Path
import struct

import numpy as np

from BakeEnvironment import RGBA16_FLOAT


ROOT = Path(__file__).resolve().parent.parent
LAYOUT_PATH = ROOT / "Source/GYEngine/Engine/Core/IndoorCornerLayout.inl"
OUTPUT_PATH = ROOT / "Content/Lighting/IndoorCornerBounce.dds"
GRID_SIZE = (28, 16, 28)
ROOM_MIN = (-6.1, 0.0, -3.6)
ROOM_MAX = (6.5, 6.5, 8.4)
PATCH_WIDTH = 0.45
SURFACE_OFFSET = 0.01
PROBE_BATCH_SIZE = 48
AXES = np.array(((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)),
                dtype=np.float32)


@dataclass
class SurfaceObject:
    center: np.ndarray
    size: np.ndarray
    albedo: np.ndarray

    @property
    def bounds(self):
        return self.center - self.size * 0.5, self.center + self.size * 0.5


def read_layout(path):
    light = None
    surfaces = []
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.partition("//")[0].strip()
        if not line:
            continue
        record, opening, arguments = line.partition("(")
        if not opening or not arguments.endswith(")"):
            raise ValueError(f"invalid indoor layout record: {line}")
        fields = ast.literal_eval(f"({arguments[:-1]},)")
        if record == "GY_INDOOR_LIGHT" and light is None:
            pitch, yaw, intensity = fields
            pitch, yaw = np.deg2rad((pitch, yaw))
            toward_light = np.array((-np.sin(yaw) * np.cos(pitch), np.sin(pitch), -np.cos(yaw) * np.cos(pitch)),
                                    dtype=np.float32)
            light = toward_light, intensity
        elif record in ("GY_INDOOR_FLOOR", "GY_INDOOR_BOX"):
            _, *values = fields
            x, y, z, *dimensions, r, g, b = values
            size = (dimensions[0], 0, dimensions[1]) if record == "GY_INDOOR_FLOOR" else dimensions
            center = np.array((x, y, z), dtype=np.float32)
            albedo = np.array((r, g, b), dtype=np.float32)
            surfaces.append(SurfaceObject(center, np.array(size, dtype=np.float32), albedo))
        else:
            raise ValueError(f"unexpected indoor layout record: {record}")
    if light is None or not surfaces:
        raise ValueError("an indoor layout needs a light and surfaces")
    toward_light, intensity = light
    return toward_light, intensity, surfaces


def box_intersections(origins, directions, minimum, maximum, maximum_parameter):
    """Test the open ray or segment against a solid axis-aligned box."""
    parallel = np.abs(directions) < 1e-7
    safe_direction = np.where(parallel, 1, directions)
    first = (minimum - origins) / safe_direction
    last = (maximum - origins) / safe_direction
    outside = np.any(parallel & ((origins < minimum) | (origins > maximum)), axis=-1)
    entry = np.max(np.where(parallel, -np.inf, np.minimum(first, last)), axis=-1)
    exit = np.min(np.where(parallel, np.inf, np.maximum(first, last)), axis=-1)
    return (~outside) & (exit >= entry) & (exit > 1e-5) & (entry < maximum_parameter)


def visible(origins, directions, blockers, maximum_parameter):
    blocked = np.zeros(np.broadcast_shapes(origins.shape[:-1], directions.shape[:-1]), dtype=bool)
    for minimum, maximum in blockers:
        blocked |= box_intersections(origins, directions, minimum, maximum, maximum_parameter)
    return ~blocked


def surface_patches(surfaces, toward_light, intensity, blockers):
    centers, normals, areas, outgoing = [], [], [], []
    for surface in surfaces:
        face_indices = (2,) if surface.size[1] == 0 else range(len(AXES))
        for face_index in face_indices:
            normal = AXES[face_index]
            direct_cosine = normal @ toward_light
            if direct_cosine <= 0:
                continue
            normal_axis = face_index // 2
            axis_u, axis_v = tuple(axis for axis in range(3) if axis != normal_axis)
            width, height = surface.size[[axis_u, axis_v]]
            count_u, count_v = np.ceil((width / PATCH_WIDTH, height / PATCH_WIDTH)).astype(int)
            u = (np.arange(count_u, dtype=np.float32) + 0.5) / count_u - 0.5
            v = (np.arange(count_v, dtype=np.float32) + 0.5) / count_v - 0.5
            u, v = np.meshgrid(u, v)
            face_center = surface.center + 0.5 * surface.size * normal
            positions = np.tile(face_center, (count_u * count_v, 1))
            positions[:, axis_u] += u.ravel() * width
            positions[:, axis_v] += v.ravel() * height
            positions = positions[visible(positions + SURFACE_OFFSET * normal, toward_light, blockers, np.inf)]
            patch_count = len(positions)
            centers.append(positions)
            normals.append(np.broadcast_to(normal, (patch_count, 3)))
            areas.append(np.full(patch_count, width * height / (count_u * count_v), dtype=np.float32))
            lambertian_radiance = surface.albedo * (intensity * direct_cosine / np.pi)
            outgoing.append(np.broadcast_to(lambertian_radiance, (patch_count, 3)))
    return tuple(np.concatenate(parts) for parts in (centers, normals, areas, outgoing))


def bake(toward_light, intensity, surfaces):
    blockers = tuple(surface.bounds for surface in surfaces if np.all(surface.size > 0))
    patches, normals, areas, outgoing = surface_patches(surfaces, toward_light, intensity, blockers)
    width, height, depth = GRID_SIZE
    x, y, z = (np.linspace(start, stop, count, dtype=np.float32)
               for start, stop, count in zip(ROOM_MIN, ROOM_MAX, GRID_SIZE))
    grid_z, grid_y, grid_x = np.meshgrid(z, y, x, indexing="ij")
    probes = np.stack((grid_x, grid_y, grid_z), axis=-1).reshape(-1, 3)
    # Keep probes on the interior side of the ground and wall boundary planes.
    probes[:, 0] = np.maximum(probes[:, 0], ROOM_MIN[0] + SURFACE_OFFSET)
    probes[:, 1] = np.maximum(probes[:, 1], ROOM_MIN[1] + SURFACE_OFFSET)
    probes[:, 2] = np.minimum(probes[:, 2], ROOM_MAX[2] - SURFACE_OFFSET)
    occupied = np.zeros(len(probes), dtype=bool)
    for minimum, maximum in blockers:
        occupied |= np.all((probes >= minimum) & (probes <= maximum), axis=-1)
    result = np.zeros((len(probes), len(AXES), 3), dtype=np.float32)
    light_visible_points = patches + SURFACE_OFFSET * normals
    patch_radiance = outgoing * areas[:, None] / np.pi

    free_probes = np.flatnonzero(~occupied)
    for start in range(0, len(free_probes), PROBE_BATCH_SIZE):
        ids = free_probes[start:start + PROBE_BATCH_SIZE]
        origins = probes[ids, None, :]
        offset = patches[None, :, :] - origins
        squared_distance = np.einsum("...i,...i->...", offset, offset)
        patch_direction = offset / np.sqrt(np.maximum(squared_distance, 1e-8))[..., None]
        source_cosine = np.maximum(-np.einsum("bpi,pi->bp", patch_direction, normals), 0)
        unoccluded = visible(origins, light_visible_points[None, :, :] - origins, blockers, 1 - 1e-5)
        # The equivalent patch disk limits the near-field singularity of point quadrature.
        falloff = np.maximum(squared_distance, areas[None, :] / np.pi)
        transfer = source_cosine * unoccluded / falloff
        receiver_cosine = np.maximum(patch_direction @ AXES.T, 0)
        result[ids] = (receiver_cosine * transfer[..., None]).transpose(0, 2, 1) @ patch_radiance

    return result.reshape(depth, height, width, len(AXES), 3).transpose(3, 0, 1, 2, 4)


def write_volume(path, lighting):
    width, height, depth = GRID_SIZE
    depth *= len(AXES)
    header = struct.pack(
        "<31I",
        124, 0x80100F, height, width, width * 8, depth, 1,
        *([0] * 11),
        32, 4, int.from_bytes(b"DX10", "little"), 0, 0, 0, 0, 0,
        0x1008, 0x200000, 0, 0, 0,
    )
    pixels = np.ones((*lighting.shape[:-1], 4), dtype="<f2")
    pixels[..., :3] = lighting
    with path.open("wb") as stream:
        stream.write(b"DDS " + header + struct.pack("<5I", RGBA16_FLOAT, 4, 0, 1, 0))
        stream.write(pixels.tobytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--layout", type=Path, default=LAYOUT_PATH)
    parser.add_argument("--output", type=Path, default=OUTPUT_PATH)
    args = parser.parse_args()
    lighting = bake(*read_layout(args.layout))
    if not np.isfinite(lighting).all() or lighting.min() < 0 or lighting.max() > 65504:
        raise ValueError("indoor bake produced invalid RGB for the half-float volume")
    write_volume(args.output, lighting)
    print(f"{args.output}: {lighting.shape}, irradiance/pi range [{lighting.min():.6f}, {lighting.max():.6f}]")


if __name__ == "__main__":
    main()
