"""Make a standard CPC 6128 DATA-format disk (.dsk, 40 tracks, 9 x 512-byte sectors &C1-&C9).

Files get AMSDOS headers (binary) and the BASIC loader is stored as plain ASCII, which RUN"KASTRO" loads.
"""
import struct

TRACKS, SECTS, SSZ, BLOCK = 40, 9, 512, 1024

def amsdos_header(name, ext, data, load, entry=0, ftype=2):
    h = bytearray(128)
    h[1:9] = name.ljust(8).encode()
    h[9:12] = ext.ljust(3).encode()
    h[18] = ftype
    struct.pack_into("<HHH", h, 21, load, len(data), entry)     # load address, data length, entry
    h[64:67] = struct.pack("<I", len(data))[:3]                  # logical length
    struct.pack_into("<H", h, 67, sum(h[:67]) & 0xFFFF)          # checksum of bytes 0-66
    return bytes(h)

def make_dsk(files):
    """files: list of (name, ext, raw bytes as stored on disk)."""
    disk = bytearray(TRACKS * SECTS * SSZ)
    for i in range(4 * SSZ):                                     # empty directory: 64 entries of &E5
        disk[i] = 0xE5
    def put(block, chunk):
        for half in range(2):
            ls = block * 2 + half                                # logical sector, DATA format: no reserved tracks
            part = chunk[half * SSZ:(half + 1) * SSZ]
            disk[ls * SSZ: ls * SSZ + len(part)] = part
    nb, ne = 2, 0                                                # blocks 0-1 hold the directory
    for name, ext, raw in files:
        blocks = []
        for o in range(0, len(raw), BLOCK):
            put(nb, raw[o:o + BLOCK].ljust(BLOCK, b"\x1a"))
            blocks.append(nb)
            nb += 1
        recs = (len(raw) + 127) // 128
        for x in range(0, max(1, len(blocks)), 16):              # one directory extent per 16 blocks
            part = blocks[x:x + 16]
            rc = min(128, recs - x * 8)
            e = bytearray(32)
            e[0] = 0
            e[1:9] = name.ljust(8).encode()
            e[9:12] = ext.ljust(3).encode()
            e[12] = x // 16
            e[15] = rc
            e[16:16 + len(part)] = bytes(part)
            disk[ne * 32: ne * 32 + 32] = e
            ne += 1
    assert nb <= 180, "disk full"
    # EXTENDED-free standard DSK container
    out = bytearray(256)
    out[0:34] = b"MV - CPCEMU Disk-File\r\nDisk-Info\r\n"
    out[34:48] = b"Strategos CPC "
    out[48], out[49] = TRACKS, 1
    struct.pack_into("<H", out, 50, 256 + SECTS * SSZ)
    for t in range(TRACKS):
        ti = bytearray(256)
        ti[0:12] = b"Track-Info\r\n"
        ti[16], ti[17] = t, 0
        ti[20], ti[21], ti[22], ti[23] = 2, SECTS, 0x4E, 0xE5
        order = [0, 5, 1, 6, 2, 7, 3, 8, 4]                     # usual 2:1 interleave of the DATA format
        for n, s in enumerate(order):
            ti[24 + n * 8: 32 + n * 8] = bytes([t, 0, 0xC1 + s, 2, 0, 0, 0, 0])
        out += ti
        for s in order:
            ls = t * SECTS + s
            out += disk[ls * SSZ:(ls + 1) * SSZ]
    return bytes(out)

def read_dir(dsk):
    """Tiny reader for self-checks: returns {NAME.EXT: bytes as stored}."""
    tsz = struct.unpack_from("<H", dsk, 50)[0]
    def sector(ls):
        t, s = divmod(ls, SECTS)
        ti = 256 + t * tsz
        for n in range(SECTS):
            if dsk[ti + 24 + n * 8 + 2] == 0xC1 + s:
                return dsk[ti + 256 + n * SSZ: ti + 256 + (n + 1) * SSZ]
    d = b"".join(sector(i) for i in range(4))
    files = {}
    for e in range(64):
        en = d[e * 32:(e + 1) * 32]
        if en[0] == 0xE5:
            continue
        nm = en[1:9].decode().strip() + "." + en[9:12].decode().strip()
        data = b"".join(sector(b * 2) + sector(b * 2 + 1) for b in en[16:32] if b)
        files.setdefault(nm, []).append((en[12], en[15], data))
    out = {}
    for nm, ex in files.items():
        ex.sort()
        out[nm] = b"".join(d for _, _, d in ex)[:sum((rc) * 128 for _, rc, _ in ex)]
    return out
