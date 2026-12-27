"""Bake a DirectX cubemap into the three DDS inputs used by scene PBR."""

import argparse
from pathlib import Path
import struct

import numpy as np


ROOT = Path(__file__).resolve().parent.parent
RGBA16_FLOAT = 10
RG16_FLOAT = 34
RGBA8_SRGB = 29
DDS_HEADER_BYTES = 148
CUBE_SAMPLE_COUNT = 512
BRDF_SAMPLE_COUNT = 8192
CHUNK_SIZE = 256


def direction_from_face(face, u, v):
    """DirectX cube faces are +X, -X, +Y, -Y, +Z, -Z, with V down."""
    face, u, v = np.broadcast_arrays(face, u, v)
    one = np.ones_like(u)
    x = np.choose(face, [one, -one, u, u, u, -u])
    y = np.choose(face, [-v, -v, one, -one, -v, -v])
    z = np.choose(face, [-u, u, v, -v, one, -one])
    direction = np.stack((x, y, z), axis=-1)
    return direction / np.linalg.norm(direction, axis=-1, keepdims=True)


def face_from_direction(direction):
    x, y, z = np.moveaxis(direction, -1, 0)
    axis = np.argmax(np.abs(direction), axis=-1)
    major = np.take_along_axis(direction, axis[..., None], axis=-1)[..., 0]
    face = axis * 2 + (major < 0)
    u = np.choose(face, [-z, z, x, x, x, -x]) / np.abs(major)
    v = np.choose(face, [-y, -y, z, -z, -y, -y]) / np.abs(major)
    return face, u, v


def cube_directions(size):
    coordinates = (np.arange(size, dtype=np.float32) + 0.5) * (2.0 / size) - 1.0
    u, v = np.meshgrid(coordinates, coordinates)
    return direction_from_face(np.arange(6)[:, None, None], u, v)


def read_cube(path):
    data = path.read_bytes()
    if len(data) < DDS_HEADER_BYTES or data[:4] != b"DDS " or data[84:88] != b"DX10":
        raise ValueError("expected a DX10 DDS cubemap")
    header_size, _, height, width, _, _, mip_count = struct.unpack_from("<7I", data, 4)
    pixel_format, dimension, misc, array_size, _ = struct.unpack_from("<5I", data, 128)
    if (
        header_size != 124 or width < 1 or width != height or dimension != 3 or
        not (misc & 4) or array_size != 1 or pixel_format not in (RGBA8_SRGB, RGBA16_FLOAT)
    ):
        raise ValueError("expected one square RGBA8 sRGB or RGBA16F TextureCube")
    mip_count = max(1, mip_count)
    if mip_count > width.bit_length():
        raise ValueError("DDS contains too many mip levels")
    mip_widths = [max(1, width >> mip) for mip in range(mip_count)]
    dtype = np.dtype("u1" if pixel_format == RGBA8_SRGB else "<f2")
    expected = DDS_HEADER_BYTES + 6 * sum(size * size for size in mip_widths) * 4 * dtype.itemsize
    if len(data) != expected:
        raise ValueError("unexpected DDS cubemap payload length")
    mips = [np.empty((6, size, size, 3), dtype=np.float32) for size in mip_widths]
    offset = DDS_HEADER_BYTES
    for face in range(6):
        for size, mip in zip(mip_widths, mips):
            pixels = np.frombuffer(data, dtype=dtype, count=size * size * 4, offset=offset)
            rgb = pixels.reshape(size, size, 4)[..., :3].astype(np.float32)
            if pixel_format == RGBA8_SRGB:
                rgb /= 255.0
                rgb = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
            if not np.isfinite(rgb).all() or np.any(rgb < 0):
                raise ValueError("cubemap radiance must be finite and nonnegative")
            mip[face] = rgb
            offset += pixels.nbytes
    return mips


def write_dds(path, mips, cube):
    size = mips[0].shape[-2]
    fmt, bytes_per_texel = (RGBA16_FLOAT, 8) if cube else (RG16_FLOAT, 4)
    mip_flag = 0x20000 if len(mips) > 1 else 0
    mip_caps = 0x400000 if len(mips) > 1 else 0
    complex_cap = 0x8 if cube or len(mips) > 1 else 0
    header = struct.pack(
        "<31I",
        124, 0x100F | mip_flag, size, size, size * bytes_per_texel, 0, len(mips),
        *([0] * 11),
        32, 4, int.from_bytes(b"DX10", "little"), 0, 0, 0, 0, 0,
        0x1000 | complex_cap | mip_caps, 0xFE00 if cube else 0, 0, 0, 0,
    )
    with path.open("wb") as stream:
        stream.write(b"DDS " + header + struct.pack("<5I", fmt, 3, 4 if cube else 0, 1, 0))
        for face in range(6 if cube else 1):
            for mip in mips:
                pixels = mip[face] if cube else mip
                if cube:
                    alpha = np.ones(pixels.shape[:2] + (1,), dtype=np.float32)
                    pixels = np.concatenate((pixels, alpha), axis=-1)
                stream.write(np.clip(pixels, 0, 65504).astype("<f2").tobytes())


def sample_mip(image, direction):
    face, u, v = face_from_direction(direction)
    size = image.shape[1]
    x = (u + 1.0) * (size * 0.5) - 0.5
    y = (v + 1.0) * (size * 0.5) - 0.5
    x0 = np.floor(x).astype(np.int32)
    y0 = np.floor(y).astype(np.int32)
    wx, wy = (x - x0).astype(np.float32), (y - y0).astype(np.float32)

    def tap(xi, yi):
        border = (xi < 0) | (xi >= size) | (yi < 0) | (yi >= size)
        colors = image[face, np.clip(yi, 0, size - 1), np.clip(xi, 0, size - 1)]
        if np.any(border):
            # Reproject taps across a face edge instead of extending the edge texel.
            uv_scale = np.float32(2.0 / size)
            neighbor = direction_from_face(
                face[border], (xi[border] + 0.5).astype(np.float32) * uv_scale - 1.0,
                (yi[border] + 0.5).astype(np.float32) * uv_scale - 1.0,
            )
            other_face, other_u, other_v = face_from_direction(neighbor)
            ix = np.clip(((other_u + 1.0) * (size * 0.5)).astype(np.int32), 0, size - 1)
            iy = np.clip(((other_v + 1.0) * (size * 0.5)).astype(np.int32), 0, size - 1)
            colors[border] = image[other_face, iy, ix]
        return colors

    top = tap(x0, y0) * (1.0 - wx[..., None]) + tap(x0 + 1, y0) * wx[..., None]
    bottom = tap(x0, y0 + 1) * (1.0 - wx[..., None]) + tap(x0 + 1, y0 + 1) * wx[..., None]
    return top * (1.0 - wy[..., None]) + bottom * wy[..., None]


def sample_lod(source, direction, lod):
    lower = int(lod)
    upper = min(lower + 1, len(source) - 1)
    first = sample_mip(source[lower], direction)
    if upper == lower or lod == lower:
        return first
    return first * (upper - lod) + sample_mip(source[upper], direction) * (lod - lower)


def hammersley(count):
    index = np.arange(count, dtype=np.uint32)
    bits = index.copy()
    inverse = np.zeros(count, dtype=np.float32)
    scale = 0.5
    while np.any(bits):
        inverse += (bits & 1).astype(np.float32) * scale
        bits >>= 1
        scale *= 0.5
    return (index.astype(np.float32) + 0.5) / count, inverse


def ggx_half_vectors(roughness, polar, azimuth):
    alpha_squared = roughness ** 4
    z = np.sqrt((1.0 - polar) / (1.0 + (alpha_squared - 1.0) * polar))
    radius = np.sqrt(np.maximum(1.0 - z * z, 0.0))
    return np.stack((radius * np.cos(azimuth), radius * np.sin(azimuth), z), axis=-1)


def convolve_cube(source, size, directions, weights, lod):
    normals = cube_directions(size).reshape(-1, 3)
    result = np.empty_like(normals)
    weights = weights / np.sum(weights)
    for start in range(0, len(normals), CHUNK_SIZE):
        normal = normals[start:start + CHUNK_SIZE]
        axis = np.where(np.abs(normal[:, 1:2]) < 0.95, (0, 1, 0), (1, 0, 0)).astype(np.float32)
        tangent = np.cross(axis, normal)
        tangent /= np.linalg.norm(tangent, axis=-1, keepdims=True)
        bitangent = np.cross(normal, tangent)
        world = (
            directions[None, :, 0:1] * tangent[:, None, :] +
            directions[None, :, 1:2] * bitangent[:, None, :] +
            directions[None, :, 2:3] * normal[:, None, :]
        )
        if np.ndim(lod) == 0:
            radiance = sample_lod(source, world, lod)
        else:
            # Group samples by input mip so each texture array is indexed in a batch.
            radiance = np.empty_like(world)
            levels = lod.astype(np.int32)
            for level in np.unique(levels):
                selected = levels == level
                lower = sample_mip(source[level], world[:, selected])
                if level + 1 < len(source):
                    fraction = lod[selected] - level
                    upper = sample_mip(source[level + 1], world[:, selected])
                    lower = lower * (1.0 - fraction[None, :, None]) + upper * fraction[None, :, None]
                radiance[:, selected] = lower
        result[start:start + len(normal)] = np.einsum("ijk,j->ik", radiance, weights)
    return result.reshape(6, size, size, 3)


def cube_texel_solid_angles(edges):
    u, v = np.meshgrid(edges, edges)
    corner = np.arctan2(u * v, np.sqrt(1.0 + u * u + v * v))
    return np.diff(np.diff(corner, axis=0), axis=1)


def bake_irradiance(source, size=32):
    # Integrate a fixed set of world-space texels for every output direction.
    # This keeps a narrow HDR light from appearing and disappearing as a
    # tangent-space sampling pattern rotates with the normal.
    input_size = 2 * size
    image = next((mip for mip in source if mip.shape[1] <= input_size), source[-1])
    width = image.shape[1]
    count = min(width, input_size)
    indices = np.arange(count + 1) * width // count
    edges = indices * (2.0 / width) - 1.0
    weights = cube_texel_solid_angles(edges).astype(np.float32)
    if count < width:
        # A single-mip input may be large. Preserve its solid-angle-weighted
        # energy in the reduced integration grid, including odd edge sizes.
        source_weights = cube_texel_solid_angles(np.linspace(-1.0, 1.0, width + 1)).astype(np.float32)
        reduced = np.empty((6, count, count, 3), dtype=np.float32)
        for face, pixels in enumerate(image):
            weighted = pixels * source_weights[..., None]
            strip = np.add.reduceat(weighted, indices[:-1], axis=0)
            reduced[face] = np.add.reduceat(strip, indices[:-1], axis=1) / weights[..., None]
        image = reduced
    centers = ((edges[:-1] + edges[1:]) * 0.5).astype(np.float32)
    u, v = np.meshgrid(centers, centers)
    lights = direction_from_face(np.arange(6)[:, None, None], u, v).reshape(-1, 3)
    weights = np.tile(weights.ravel(), 6)
    weighted_radiance = image.reshape(-1, 3) * weights[:, None]
    normals = cube_directions(size).reshape(-1, 3)
    result = np.empty_like(normals)
    for start in range(0, len(normals), CHUNK_SIZE):
        normal = normals[start:start + CHUNK_SIZE]
        cosine = normal @ lights.T
        np.maximum(cosine, 0.0, out=cosine)
        # The quadrature's discrete integral of cos(theta) is close to pi.
        # Normalize by that sum so constant radiance remains exactly constant.
        result[start:start + len(normal)] = (cosine @ weighted_radiance) / (cosine @ weights)[:, None]
    return result.reshape(6, size, size, 3)


def bake_specular(source, polar, azimuth, size=128):
    mip_count = size.bit_length()
    source_width = source[0].shape[1]
    source_texel_area = 4.0 * np.pi / (6.0 * source_width * source_width)
    mirror_lod = np.clip(np.log2(source_width / size), 0, len(source) - 1)
    mips = [sample_lod(source, cube_directions(size), mirror_lod)]
    for mip in range(1, mip_count):
        roughness = mip / (mip_count - 1)
        half_vectors = ggx_half_vectors(roughness, polar, azimuth)
        no_h = half_vectors[:, 2]
        light = 2.0 * no_h[:, None] * half_vectors
        light[:, 2] -= 1.0
        visible = light[:, 2] > 0
        alpha_squared = roughness ** 4
        d_denom = 1.0 - no_h * no_h * (1.0 - alpha_squared)
        distribution = alpha_squared / (np.pi * d_denom * d_denom)
        # V=N, so the light-direction PDF is D(NoH)*NoH/(4*VoH) = D/4.
        sample_solid_angle = 4.0 / (len(polar) * distribution[visible])
        lod = np.clip(0.5 * np.log2(sample_solid_angle / source_texel_area), 0, len(source) - 1)
        mips.append(convolve_cube(source, size >> mip, light[visible], light[visible, 2], lod))
    return mips


def bake_brdf(polar, azimuth, size=128):
    # Integration and runtime sampling use texel centers for both axes.
    axis = (np.arange(size, dtype=np.float32) + 0.5) / size
    no_v = axis[:, None]
    view_x = np.sqrt(1.0 - no_v * no_v)
    result = np.empty((size, size, 2), dtype=np.float32)
    for index, roughness in enumerate(axis):
        half = ggx_half_vectors(roughness, polar, azimuth)
        no_h = half[:, 2]
        vo_h = np.maximum(view_x * half[:, 0] + no_v * no_h, 0.0)
        no_l = np.maximum(2.0 * vo_h * no_h - no_v, 0.0)
        alpha_squared = roughness ** 4
        # Height-correlated Smith visibility matches EvaluatePBRDirectLight.
        denominator = (
            no_l * np.sqrt(no_v * no_v * (1.0 - alpha_squared) + alpha_squared) +
            no_v * np.sqrt(no_l * no_l * (1.0 - alpha_squared) + alpha_squared)
        )
        weight = 2.0 * no_l * vo_h / (np.maximum(denominator, 1e-5) * no_h)
        fresnel = (1.0 - np.minimum(vo_h, 1.0)) ** 5
        result[index, :, 0] = np.mean((1.0 - fresnel) * weight, axis=1)
        result[index, :, 1] = np.mean(fresnel * weight, axis=1)
    return result


def make_fixture(kind, size=128):
    direction = cube_directions(size)
    constant = np.array((0.25, 0.5, 2.0), dtype=np.float32)
    radiance = np.broadcast_to(constant, direction.shape).copy()
    if kind == "hdr":
        source = np.array((-0.40, 0.55, -0.73), dtype=np.float32)
        source /= np.linalg.norm(source)
        cos_angle = np.einsum("...i,i->...", direction, source)
        radiance *= 0.15
        radiance += np.exp((cos_angle - 1.0) / 0.003)[..., None] * np.array(
            (32.0, 22.0, 10.0), dtype=np.float32
        )
    mips = [radiance]
    while size > 1:
        size //= 2
        mips.append(mips[-1].reshape(6, size, 2, size, 2, 3).mean(axis=(2, 4)))
    return mips


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source_options = parser.add_mutually_exclusive_group()
    source_options.add_argument("--input", type=Path, help="RGBA8 sRGB or RGBA16F DX10 cubemap")
    source_options.add_argument("--fixture", choices=("hdr", "constant"), help="synthetic linear HDR input")
    parser.add_argument("--output", type=Path, help="directory for the three products")
    parser.add_argument("--write-fixture-source", type=Path, help="optional synthetic source DDS path")
    parser.add_argument("--sky-key", help="sky cubemap asset key for a profile under Content/Lighting/Skies")
    parser.add_argument("--probe", type=float, nargs=4, metavar=("X", "Y", "Z", "RADIUS"),
                        help="metadata for a local reflection profile under Content/Lighting/Probes/0 or /1")
    args = parser.parse_args()
    if args.fixture and not args.output:
        parser.error("synthetic fixtures require an explicit --output directory")
    if args.write_fixture_source and not args.fixture:
        parser.error("--write-fixture-source requires --fixture")
    if args.sky_key and (not args.output or len(args.sky_key) >= 512 or not args.sky_key.isprintable()):
        parser.error("--sky-key requires an explicit output directory and a printable asset key")
    if args.probe and (not args.output or not np.all(np.isfinite(args.probe)) or args.probe[-1] <= 0):
        parser.error("--probe requires an explicit output directory and a finite positive radius")
    default_source = ROOT / "Content" / "Texture" / "x1_CubeMap.dds"
    output = args.output or ROOT / "Content" / "Lighting"
    source = make_fixture(args.fixture) if args.fixture else read_cube(args.input or default_source)
    output.mkdir(parents=True, exist_ok=True)
    if args.write_fixture_source:
        args.write_fixture_source.parent.mkdir(parents=True, exist_ok=True)
        write_dds(args.write_fixture_source, source, cube=True)

    polar, inverse = hammersley(CUBE_SAMPLE_COUNT)
    azimuth = inverse * (2.0 * np.pi)
    irradiance = bake_irradiance(source)
    specular = bake_specular(source, polar, azimuth)
    # Grazing-angle GGX weights have higher variance than the cubemap
    # filters. Use a larger deterministic sample set for the small LUT.
    brdf_polar, brdf_inverse = hammersley(BRDF_SAMPLE_COUNT)
    brdf = bake_brdf(brdf_polar, brdf_inverse * (2.0 * np.pi))
    if any(not np.isfinite(image).all() for image in [irradiance, *specular, brdf]):
        raise ValueError("the bake produced non-finite samples")
    if args.fixture == "constant":
        constant = np.array([0.25, 0.5, 2.0])
        for image in [irradiance, *specular]:
            if not np.allclose(image, constant, atol=1e-5, rtol=0):
                raise ValueError("cube integration failed to preserve constant radiance")
    write_dds(output / "SkyIrradiance_CubeMap.dds", [irradiance], cube=True)
    write_dds(output / "SkySpecular_CubeMap.dds", specular, cube=True)
    write_dds(output / "EnvironmentBRDF.dds", [brdf], cube=False)
    if args.sky_key:
        (output / "sky-key.txt").write_text(args.sky_key + "\n", encoding="utf-8")
    if args.probe:
        (output / "probe.txt").write_text(" ".join(str(value) for value in args.probe) + "\n", encoding="ascii")
    print(f"Baked environment maps into {output}")


if __name__ == "__main__":
    main()
