"""Bake one static Lambertian bounce from an indoor scene recipe."""

import argparse
import ast
from dataclasses import dataclass
import os
from pathlib import Path
import struct
import tempfile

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
AUTHORED_DDS_MAGIC = 0x31494747  # GGI1, in the first DDS reserved word
MAX_PATCH_COUNT = 4096


@dataclass
class SurfaceObject:
    center: np.ndarray
    size: np.ndarray
    albedo: np.ndarray

    @property
    def bounds(self):
        return self.center - self.size * 0.5, self.center + self.size * 0.5


def read_recipe(source):
    light = None
    bounds = None
    surfaces = []
    for line in source.decode("utf-8").splitlines():
        line = line.partition("//")[0].strip()
        if not line:
            continue
        record, opening, arguments = line.partition("(")
        if not opening or not arguments.endswith(")"):
            raise ValueError(f"invalid indoor layout record: {line}")
        fields = ast.literal_eval(f"({arguments[:-1]},)")
        if record == "GY_INDOOR_BOUNDS" and bounds is None:
            if len(fields) != 6:
                raise ValueError("indoor bounds need six coordinates")
            bounds = np.asarray(fields, dtype=np.float32).reshape(2, 3)
            if not np.isfinite(bounds).all() or np.any(bounds[1] - bounds[0] < 0.1):
                raise ValueError("indoor bounds must be finite and have positive extent")
        elif record == "GY_INDOOR_LIGHT" and light is None:
            pitch, yaw, intensity = fields
            pitch, yaw = np.deg2rad((pitch, yaw))
            toward_light = np.array((-np.sin(yaw) * np.cos(pitch), np.sin(pitch), -np.cos(yaw) * np.cos(pitch)),
                                    dtype=np.float32)
            light = toward_light, intensity
        elif record == "GY_INDOOR_SUN" and light is None:
            x, y, z, r, g, b = fields
            direction = np.asarray((x, y, z), dtype=np.float32)
            intensity = np.asarray((r, g, b), dtype=np.float32)
            length = float(np.linalg.norm(direction))
            if not np.isfinite(length) or length < 1e-6:
                raise ValueError("indoor sun direction is invalid")
            light = direction / length, intensity
        elif record in ("GY_INDOOR_FLOOR", "GY_INDOOR_BOX"):
            _, *values = fields
            x, y, z, *dimensions, r, g, b = values
            size = (dimensions[0], 0, dimensions[1]) if record == "GY_INDOOR_FLOOR" else dimensions
            center = np.array((x, y, z), dtype=np.float32)
            albedo = np.array((r, g, b), dtype=np.float32)
            size = np.asarray(size, dtype=np.float32)
            if (not np.isfinite(center).all() or not np.isfinite(size).all() or
                    not np.isfinite(albedo).all() or np.any(albedo < 0) or np.any(albedo > 1) or
                    np.any(size[[0, 2]] <= 0) or (record == "GY_INDOOR_BOX" and size[1] <= 0)):
                raise ValueError("invalid indoor surface dimensions or albedo")
            surfaces.append(SurfaceObject(center, size, albedo))
        else:
            raise ValueError(f"unexpected indoor layout record: {record}")
    if light is None or not surfaces:
        raise ValueError("an indoor layout needs a light and surfaces")
    toward_light, intensity = light
    if not np.isfinite(toward_light).all() or not np.isfinite(intensity).all() or np.any(intensity < 0):
        raise ValueError("indoor light must be finite and nonnegative")
    return toward_light, intensity, surfaces, bounds


def read_layout(path):
    return read_recipe(path.read_bytes())[:3]


def recipe_fingerprint(source):
    hash_value = 0xCBF29CE484222325
    for byte in source:
        hash_value = ((hash_value ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return hash_value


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
    budget = MAX_PATCH_COUNT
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
            subdivisions = np.ceil(np.asarray((width, height)) / PATCH_WIDTH)
            if np.prod(subdivisions, dtype=np.float64) > budget:
                raise ValueError("too many surface patches; simplify the baking room geometry")
            count_u, count_v = subdivisions.astype(int)
            budget -= count_u * count_v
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
    if not centers:
        return (np.empty((0, 3), dtype=np.float32), np.empty((0, 3), dtype=np.float32),
                np.empty(0, dtype=np.float32), np.empty((0, 3), dtype=np.float32))
    return tuple(np.concatenate(parts) for parts in (centers, normals, areas, outgoing))


def bake(toward_light, intensity, surfaces, bounds=None):
    # Authored horizontal planes cast shadows. Keep the original preset bake reproducible.
    blockers = tuple(surface.bounds for surface in surfaces if bounds is not None or np.all(surface.size > 0))
    patches, normals, areas, outgoing = surface_patches(surfaces, toward_light, intensity, blockers)
    width, height, depth = GRID_SIZE
    room_min, room_max = (ROOM_MIN, ROOM_MAX) if bounds is None else bounds
    x, y, z = (np.linspace(start, stop, count, dtype=np.float32)
               for start, stop, count in zip(room_min, room_max, GRID_SIZE))
    grid_z, grid_y, grid_x = np.meshgrid(z, y, x, indexing="ij")
    probes = np.stack((grid_x, grid_y, grid_z), axis=-1).reshape(-1, 3)
    # Keep probes on the interior side of the ground and wall boundary planes.
    probes[:, 0] = np.maximum(probes[:, 0], room_min[0] + SURFACE_OFFSET)
    probes[:, 1] = np.maximum(probes[:, 1], room_min[1] + SURFACE_OFFSET)
    probes[:, 2] = np.minimum(probes[:, 2], room_max[2] - SURFACE_OFFSET)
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


def write_volume(path, lighting, bounds=None, fingerprint=0):
    width, height, depth = GRID_SIZE
    depth *= len(AXES)
    reserved = [0] * 11
    if bounds is not None:
        encoded_bounds = struct.unpack("<6I", struct.pack("<6f", *bounds.ravel()))
        reserved[:9] = [AUTHORED_DDS_MAGIC, *encoded_bounds, fingerprint & 0xFFFFFFFF, fingerprint >> 32]
    header = struct.pack(
        "<31I",
        124, 0x80100F, height, width, width * 8, depth, 1,
        *reserved,
        32, 4, int.from_bytes(b"DX10", "little"), 0, 0, 0, 0, 0,
        0x1008, 0x200000, 0, 0, 0,
    )
    pixels = np.ones((*lighting.shape[:-1], 4), dtype="<f2")
    pixels[..., :3] = lighting
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".indoor-bake-", delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(b"DDS " + header + struct.pack("<5I", RGBA16_FLOAT, 4, 0, 1, 0))
            stream.write(pixels.tobytes())
        os.replace(temporary, path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--layout", type=Path, default=LAYOUT_PATH)
    parser.add_argument("--output", type=Path, default=OUTPUT_PATH)
    args = parser.parse_args()
    source = args.layout.read_bytes()
    toward_light, intensity, surfaces, bounds = read_recipe(source)
    lighting = bake(toward_light, intensity, surfaces, bounds)
    if not np.isfinite(lighting).all() or lighting.min() < 0 or lighting.max() > 65504:
        raise ValueError("indoor bake produced invalid RGB for the half-float volume")
    write_volume(args.output, lighting, bounds, recipe_fingerprint(source))
    print(f"{args.output}: {lighting.shape}, irradiance/pi range [{lighting.min():.6f}, {lighting.max():.6f}]")


if __name__ == "__main__":
    main()
