#!/usr/bin/env python3
import argparse
import struct
import zlib
import math
import os
from pathlib import Path


def parse_mtl(path):
    materials = {}
    current = None
    if not path.exists():
        return materials
    for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        if parts[0] == "newmtl" and len(parts) >= 2:
            current = parts[1]
            materials[current] = {"kd": (0.85, 0.86, 0.9), "map_kd": None}
        elif parts[0] == "Kd" and current and len(parts) >= 4:
            materials[current]["kd"] = tuple(max(0.0, min(1.0, float(v))) for v in parts[1:4])
        elif parts[0] == "map_Kd" and current and len(parts) >= 2:
            materials[current]["map_kd"] = " ".join(parts[1:])
    return materials


def paeth(a, b, c):
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def load_png_rgba(path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"unsupported texture format in {path}")
    pos = 8
    width = height = bit_depth = color_type = interlace = None
    idat = []
    palette = None
    transparency = b""
    while pos + 8 <= len(data):
        size = struct.unpack(">I", data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        payload = data[pos + 8:pos + 8 + size]
        pos += 12 + size
        if kind == b"IHDR":
            width, height, bit_depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", payload)
        elif kind == b"IDAT":
            idat.append(payload)
        elif kind == b"PLTE":
            palette = [tuple(payload[i:i + 3]) for i in range(0, len(payload), 3)]
        elif kind == b"tRNS":
            transparency = payload
        elif kind == b"IEND":
            break

    if bit_depth != 8 or interlace != 0 or color_type not in (2, 3, 6):
        raise ValueError(f"unsupported PNG color mode in {path}")
    channels = {2: 3, 3: 1, 6: 4}[color_type]
    bpp = channels
    row_len = width * channels
    raw = zlib.decompress(b"".join(idat))
    rows = []
    prev = bytearray(row_len)
    i = 0
    for _ in range(height):
        filt = raw[i]
        i += 1
        row = bytearray(raw[i:i + row_len])
        i += row_len
        for x in range(row_len):
            left = row[x - bpp] if x >= bpp else 0
            up = prev[x]
            up_left = prev[x - bpp] if x >= bpp else 0
            if filt == 1:
                row[x] = (row[x] + left) & 255
            elif filt == 2:
                row[x] = (row[x] + up) & 255
            elif filt == 3:
                row[x] = (row[x] + ((left + up) >> 1)) & 255
            elif filt == 4:
                row[x] = (row[x] + paeth(left, up, up_left)) & 255
            elif filt != 0:
                raise ValueError(f"unsupported PNG filter in {path}")
        rows.append(bytes(row))
        prev = row

    rgba = bytearray(width * height * 4)
    out = 0
    for row in rows:
        if color_type == 6:
            for x in range(0, len(row), 4):
                rgba[out:out + 4] = row[x:x + 4]
                out += 4
        elif color_type == 2:
            for x in range(0, len(row), 3):
                rgba[out:out + 4] = row[x:x + 3] + b"\xff"
                out += 4
        else:
            if palette is None:
                raise ValueError(f"palette PNG without PLTE in {path}")
            for index in row:
                r, g, b = palette[index]
                a = transparency[index] if index < len(transparency) else 255
                rgba[out:out + 4] = bytes((r, g, b, a))
                out += 4
    return width, height, bytes(rgba)


def sample_texture(texture, uv):
    width, height, pixels = texture
    u = uv[0] % 1.0
    v = uv[1] % 1.0
    x = max(0, min(width - 1, int(u * (width - 1) + 0.5)))
    y = max(0, min(height - 1, int((1.0 - v) * (height - 1) + 0.5)))
    i = (y * width + x) * 4
    return (
        pixels[i] / 255.0,
        pixels[i + 1] / 255.0,
        pixels[i + 2] / 255.0,
        pixels[i + 3],
    )


def parse_index(token, count):
    if not token:
        return None
    idx = int(token)
    if idx < 0:
        return count + idx
    return idx - 1


def normalize(v):
    mag = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    if mag <= 0.000001:
        return (0.0, 1.0, 0.0)
    return (v[0] / mag, v[1] / mag, v[2] / mag)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def shade_color(kd, normal):
    light = normalize((-0.45, 0.8, 0.38))
    n = normalize(normal)
    lambert = max(0.0, n[0] * light[0] + n[1] * light[1] + n[2] * light[2])
    shade = 0.54 + 0.46 * lambert
    return tuple(int(max(0, min(255, round(c * shade * 255.0)))) for c in kd)


def parse_obj(path):
    positions = []
    texcoords = []
    normals = []
    vertices = []
    materials = {}
    textures = {}
    current_material = {"kd": (0.85, 0.86, 0.9), "map_kd": None}
    src_dir = path.parent

    for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        kind = parts[0]
        if kind == "mtllib" and len(parts) >= 2:
            materials.update(parse_mtl(src_dir / " ".join(parts[1:])))
        elif kind == "v" and len(parts) >= 4:
            color = (1.0, 1.0, 1.0)
            if len(parts) >= 7:
                color = tuple(max(0.0, min(1.0, float(v))) for v in parts[4:7])
            positions.append((float(parts[1]), float(parts[2]), float(parts[3]), color))
        elif kind == "vt" and len(parts) >= 3:
            texcoords.append((float(parts[1]), float(parts[2])))
        elif kind == "vn" and len(parts) >= 4:
            normals.append(normalize((float(parts[1]), float(parts[2]), float(parts[3]))))
        elif kind == "usemtl" and len(parts) >= 2:
            current_material = materials.get(parts[1], current_material)
        elif kind == "f" and len(parts) >= 4:
            refs = []
            for token in parts[1:]:
                fields = token.split("/")
                vi = parse_index(fields[0], len(positions))
                ti = parse_index(fields[1], len(texcoords)) if len(fields) >= 2 and fields[1] else None
                ni = parse_index(fields[2], len(normals)) if len(fields) >= 3 else None
                if vi is None or vi < 0 or vi >= len(positions):
                    raise ValueError(f"bad vertex index in {path}: {token}")
                refs.append((vi, ti, ni))
            for i in range(1, len(refs) - 1):
                tri = [refs[0], refs[i], refs[i + 1]]
                p0 = positions[tri[0][0]][:3]
                p1 = positions[tri[1][0]][:3]
                p2 = positions[tri[2][0]][:3]
                face_normal = normalize(cross(sub(p1, p0), sub(p2, p0)))
                for vi, ti, ni in tri:
                    p = positions[vi][:3]
                    vertex_color = positions[vi][3]
                    n = normals[ni] if ni is not None and 0 <= ni < len(normals) else face_normal
                    base = current_material["kd"]
                    alpha = 255
                    map_kd = current_material.get("map_kd")
                    if map_kd and ti is not None and 0 <= ti < len(texcoords):
                        texture_path = src_dir / map_kd
                        if texture_path not in textures:
                            textures[texture_path] = load_png_rgba(texture_path)
                        sampled = sample_texture(textures[texture_path], texcoords[ti])
                        base = sampled[:3]
                        alpha = sampled[3]
                    base = tuple(base[j] * vertex_color[j] for j in range(3))
                    r, g, b = shade_color(base, n)
                    vertices.append((p[0], p[1], p[2], r, g, b, alpha))
    if not vertices:
        raise ValueError(f"no triangles in {path}")
    radius = 0.0
    height = 0.0
    for x, y, z, *_ in vertices:
        radius = max(radius, math.sqrt(x * x + z * z))
        height = max(height, y)
    return vertices, radius, height


def c_ident(name):
    out = []
    for ch in name:
        out.append(ch.upper() if ch.isalnum() else "_")
    return "".join(out)


def write_outputs(meshes, out_h, out_c):
    guard = "TRAD_GENERATED_ASSETS_H"
    h = []
    h.append("/* Generated by tools/obj_to_c.py. Do not edit by hand. */\n")
    h.append(f"#ifndef {guard}\n#define {guard}\n\n")
    h.append("#include <stdint.h>\n\n")
    h.append("typedef struct TradVertex {\n")
    h.append("    float x, y, z;\n")
    h.append("    uint8_t r, g, b, a;\n")
    h.append("} TradVertex;\n\n")
    h.append("typedef struct TradMesh {\n")
    h.append("    const TradVertex *vertices;\n")
    h.append("    int vertex_count;\n")
    h.append("    float radius;\n")
    h.append("    float height;\n")
    h.append("} TradMesh;\n\n")
    h.append("typedef enum TradMeshId {\n")
    for i, mesh in enumerate(meshes):
        comma = "," if i + 1 < len(meshes) else ""
        h.append(f"    TRAD_MESH_{c_ident(mesh['name'])} = {i}{comma}\n")
    h.append("} TradMeshId;\n\n")
    h.append(f"#define TRAD_MESH_COUNT {len(meshes)}\n")
    h.append("extern const TradMesh trad_meshes[TRAD_MESH_COUNT];\n\n")
    h.append(f"#endif /* {guard} */\n")

    c = []
    c.append("/* Generated by tools/obj_to_c.py. Do not edit by hand. */\n")
    c.append('#include "generated_assets.h"\n\n')
    for mesh in meshes:
        ident = c_ident(mesh["name"]).lower()
        c.append(f"static const TradVertex trad_vertices_{ident}[] = {{\n")
        for x, y, z, r, g, b, a in mesh["vertices"]:
            c.append(f"    {{ {x:.6f}f, {y:.6f}f, {z:.6f}f, {r}, {g}, {b}, {a} }},\n")
        c.append("};\n\n")
    c.append("const TradMesh trad_meshes[TRAD_MESH_COUNT] = {\n")
    for mesh in meshes:
        ident = c_ident(mesh["name"]).lower()
        count = len(mesh["vertices"])
        c.append(
            f"    [TRAD_MESH_{c_ident(mesh['name'])}] = "
            f"{{ trad_vertices_{ident}, {count}, {mesh['radius']:.6f}f, {mesh['height']:.6f}f }},\n"
        )
    c.append("};\n")

    out_h.write_text("".join(h), encoding="utf-8")
    out_c.write_text("".join(c), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--src-dir", required=True)
    parser.add_argument("--out-h", required=True)
    parser.add_argument("--out-c", required=True)
    parser.add_argument("models", nargs="+")
    args = parser.parse_args()

    src_dir = Path(args.src_dir)
    meshes = []
    for name in args.models:
        obj = src_dir / f"{name}.obj"
        vertices, radius, height = parse_obj(obj)
        meshes.append({"name": name, "vertices": vertices, "radius": radius, "height": height})

    out_h = Path(args.out_h)
    out_c = Path(args.out_c)
    out_h.parent.mkdir(parents=True, exist_ok=True)
    out_c.parent.mkdir(parents=True, exist_ok=True)
    write_outputs(meshes, out_h, out_c)


if __name__ == "__main__":
    main()
