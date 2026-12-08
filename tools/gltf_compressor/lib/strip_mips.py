#!/usr/bin/env python3
"""Оставляет в KTX2-текстурах GLB только базовый уровень (без мипмапов).

    python3 -I strip_mips.py in.glb out.glb

Уровни KTX2 с суперсжатием (Zstd/zlib) сжаты по отдельности, поэтому лишние уровни просто выбрасываются,
перекодирования нет. Остальное содержимое GLB (геометрия, EXT_meshopt_compression) копируется как есть,
смещения bufferView пересчитываются. Только стандартная библиотека.
"""
import json
import struct
import sys

KTX2_MAGIC = bytes([0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A])
JSON_CHUNK = 0x4E4F534A
BIN_CHUNK = 0x004E4942


def pad(n, a):
    return (n + a - 1) // a * a


def read_glb(data):
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2:
        raise ValueError("не GLB 2.0")
    js = None
    bin_ = b""
    off = 12
    while off < min(length, len(data)):
        clen, ctype = struct.unpack_from("<II", data, off)
        body = data[off + 8 : off + 8 + clen]
        if ctype == JSON_CHUNK:
            js = json.loads(body)
        elif ctype == BIN_CHUNK:
            bin_ = bytes(body)
        off += 8 + pad(clen, 4)
    if js is None:
        raise ValueError("нет JSON-чанка")
    return js, bin_


def write_glb(js, bin_):
    j = json.dumps(js, separators=(",", ":")).encode()
    j += b" " * (pad(len(j), 4) - len(j))
    b = bin_ + b"\0" * (pad(len(bin_), 4) - len(bin_))
    out = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(j) + (8 + len(b) if b else 0))
    out += struct.pack("<II", len(j), JSON_CHUNK) + j
    if b:
        out += struct.pack("<II", len(b), BIN_CHUNK) + b
    return out


def strip_ktx2(b):
    """KTX2 → KTX2 с одним уровнем (уровень 0). None, если уровней уже один."""
    if b[:12] != KTX2_MAGIC:
        raise ValueError("не KTX2")
    (vk, ts, w, h, dep, layers, faces, levels, scheme) = struct.unpack_from("<9I", b, 12)
    dfd_off, dfd_len, kvd_off, kvd_len = struct.unpack_from("<4I", b, 48)
    sgd_off, sgd_len = struct.unpack_from("<2Q", b, 64)
    if levels <= 1:
        return None
    lvl_off, lvl_len, lvl_unc = struct.unpack_from("<3Q", b, 80)  # индекс уровня 0 — первый
    dfd = b[dfd_off : dfd_off + dfd_len]
    kvd = b[kvd_off : kvd_off + kvd_len] if kvd_len else b""
    sgd = b[sgd_off : sgd_off + sgd_len] if sgd_len else b""
    level0 = b[lvl_off : lvl_off + lvl_len]

    pos = 80 + 24  # заголовок + индекс из одного уровня
    new_dfd_off = pos
    pos += len(dfd)
    new_kvd_off = pos if kvd else 0
    pos += len(kvd)
    pos = pad(pos, 8)
    new_sgd_off = pos if sgd else 0
    pos += len(sgd)
    pos = pad(pos, 16)  # выравнивание данных уровня: не меньше lcm(размер блока, 4); 16 покрывает все блоки
    new_lvl_off = pos

    out = bytearray(new_lvl_off + len(level0))
    out[0:12] = KTX2_MAGIC
    struct.pack_into("<9I", out, 12, vk, ts, w, h, dep, layers, faces, 1, scheme)
    struct.pack_into("<4I", out, 48, new_dfd_off, len(dfd), new_kvd_off, len(kvd))
    struct.pack_into("<2Q", out, 64, new_sgd_off, len(sgd))
    struct.pack_into("<3Q", out, 80, new_lvl_off, len(level0), lvl_unc)
    out[new_dfd_off : new_dfd_off + len(dfd)] = dfd
    if kvd:
        out[new_kvd_off : new_kvd_off + len(kvd)] = kvd
    if sgd:
        out[new_sgd_off : new_sgd_off + len(sgd)] = sgd
    out[new_lvl_off:] = level0
    return bytes(out)


def main(src, dst):
    js, bin_ = read_glb(open(src, "rb").read())
    buffers = js.get("buffers", [])
    if not buffers or "uri" in buffers[0]:
        raise ValueError("ожидается один встроенный буфер (GLB)")

    # Все куски буфера 0: обычные bufferView и сжатые источники EXT_meshopt_compression.
    # holders: (словарь, ключ смещения, ключ длины) — что править после перекладки.
    ranges = {}  # (offset, length) -> {"holders": [...], "ktx": bool}
    ktx_views = set()
    for im in js.get("images", []):
        if "bufferView" in im:
            ktx_views.add(im["bufferView"])

    def add(d, ktx):
        key = (d.get("byteOffset", 0), d["byteLength"])
        r = ranges.setdefault(key, {"holders": [], "ktx": False})
        r["holders"].append(d)
        r["ktx"] = r["ktx"] or ktx

    for i, bv in enumerate(js.get("bufferViews", [])):
        if bv.get("buffer", 0) == 0:
            add(bv, i in ktx_views)
        ext = bv.get("extensions", {}).get("EXT_meshopt_compression")
        if ext and ext.get("buffer", 0) == 0:
            add(ext, False)

    new_bin = bytearray()
    stripped = 0
    for (off, length) in sorted(ranges):
        r = ranges[(off, length)]
        chunk = bin_[off : off + length]
        if r["ktx"] and chunk[:12] == KTX2_MAGIC:
            new = strip_ktx2(chunk)
            if new is not None:
                chunk = new
                stripped += 1
        new_bin += b"\0" * (pad(len(new_bin), 8) - len(new_bin))
        new_off = len(new_bin)
        new_bin += chunk
        for d in r["holders"]:
            d["byteOffset"] = new_off
            d["byteLength"] = len(chunk)
    buffers[0]["byteLength"] = len(new_bin)

    open(dst, "wb").write(write_glb(js, bytes(new_bin)))
    return stripped


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: strip_mips.py in.glb out.glb")
    try:
        n = main(sys.argv[1], sys.argv[2])
    except Exception as e:  # noqa: BLE001 — для скрипта-обёртки достаточно текста ошибки
        sys.exit(f"strip_mips: {e}")
    print(f"strip_mips: уровней оставлено 1 у {n} текстур")
