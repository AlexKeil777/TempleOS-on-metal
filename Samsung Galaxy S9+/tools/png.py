"""png.py - read a PNG (QEMU screendumps) into rows of pixels, standard library only."""
import struct
import zlib


def load(path):
    """-> (width, height, pixel(x, y) -> (r, g, b))"""
    d = open(path, "rb").read()
    i, idat, w, h, ct = 8, b"", 0, 0, 2
    while i < len(d):
        n, = struct.unpack(">I", d[i:i + 4])
        t, c = d[i + 4:i + 8], d[i + 8:i + 8 + n]
        if t == b"IHDR":
            w, h, _, ct = struct.unpack(">IIBB", c[:10])
        elif t == b"IDAT":
            idat += c
        i += 12 + n
    raw, bpp = zlib.decompress(idat), (3 if ct == 2 else 4)
    stride, rows, prev, o = w * bpp, [], bytearray(w * bpp), 0
    for _ in range(h):
        f, line = raw[o], bytearray(raw[o + 1:o + 1 + stride])
        o += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b, c = prev[x], (prev[x - bpp] if x >= bpp else 0)
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line))
        prev = line
    return w, h, lambda x, y: tuple(rows[y][x * bpp:x * bpp + 3])


def landscape(pixel):
    """The phone held with its top to the left: landscape (X, Y) is panel (1439 - Y, X)."""
    return lambda x, y: pixel(1439 - y, x)


def save_landscape(src, dst):
    """Rotate a portrait panel screenshot to how the phone is held (top to the left)."""
    w, h, px = load(src)
    rows = []
    for y in range(w):  # landscape row y = panel column 1439 - y
        row = bytearray(b"\0")
        for x in range(h):
            row += bytes(px(w - 1 - y, x))
        rows.append(bytes(row))
    raw = zlib.compress(b"".join(rows), 9)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))

    with open(dst, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", h, w, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", raw) + chunk(b"IEND", b""))
