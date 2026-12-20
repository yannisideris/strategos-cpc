"""Build Strategos CPC: cards + assets -> z88dk -> bank images -> STRATEGO.DSK + Strategos.html (+ docs/)."""
import hashlib, os, re, subprocess, sys
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor

ROOT = Path(__file__).resolve().parent.parent
SHORT = Path(r"C:\PROJEC~1.COD\STRATE~1")           # z88dk cannot cope with spaces
# z88dk 2.4: tools/z88dk here, or else the copy in the Kastro CPC project next door
Z = SHORT / "tools" / "z88dk"
if not (ROOT / "tools" / "z88dk").exists():
    Z = Path(r"C:\PROJEC~1.COD\KASTRO~1") / "tools" / "z88dk"
BUILD = ROOT / "build"

def run(cmd, cwd):
    env = dict(os.environ)
    env["PATH"] = str(Z / "bin") + os.pathsep + env["PATH"]
    env["ZCCCFG"] = str(Z / "lib" / "config")
    r = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True)
    out = (r.stdout + r.stderr).strip()
    if out:
        print(out)
    if r.returncode:
        sys.exit("build failed")

def fingerprint(name, flags):
    """of a source file, every header it pulls in, and the compiler flags"""
    seen, todo, h = set(), [name], hashlib.sha256(repr(flags).encode())
    while todo:
        f = todo.pop()
        if f in seen or not (ROOT / "src" / f).exists():
            continue
        seen.add(f)
        b = (ROOT / "src" / f).read_bytes()
        h.update(f.encode() + b)
        todo += re.findall(r'#include "([^"]+)"', b.decode("utf-8", "replace"))
    return h.hexdigest()

def main():
    for t in ("cards.py", "assets.py"):
        subprocess.run([sys.executable, str(ROOT / "tools" / t)], check=True)
    BUILD.mkdir(exist_ok=True)
    for f in BUILD.glob("strat*"):
        f.unlink()
    src = SHORT / "src"
    zcc = str(Z / "bin" / "zcc.exe")
    base = [zcc, "+z80", "-clib=sdcc_iy", "-SO3", "--opt-code-speed", "--max-allocs-per-node20000"]
    objs, jobs, keys = [], [], {}
    for name, seg in (("shared", None), ("names", None), ("logic", "logic"), ("cards", "logic"), ("render", "render"), ("assets", "render")):
        o = str(SHORT / "build" / (name + ".o"))
        flags = [] if seg is None else [f"--codeseg{'code_' + seg}", f"--constseg{'rodata_' + seg}",
                                        f"--dataseg{'data_' + seg}", f"--bssseg{'bss_' + seg}"]
        key = BUILD / (name + ".key")                   # unchanged source, headers and flags: the object stands
        k = fingerprint(name + ".c", base + flags)
        if key.exists() and key.read_text() == k and (BUILD / (name + ".o")).exists():
            objs.append(o)
            continue
        key.unlink(missing_ok=True)
        keys[key] = k
        jobs.append((base + flags + ["-c", str(src / (name + ".c")), "-o", o], str(SHORT / "build")))
        objs.append(o)
    with ThreadPoolExecutor(5) as ex:           # each file on its own: they compile side by side
        list(ex.map(lambda j: run(*j), jobs))
    for key, k in keys.items():
        key.write_text(k)
    lib = Z / "libsrc" / "_DEVELOPMENT"
    run([str(Z / "bin" / "z88dk-z80asm.exe"), "-mz80", "-b", "-m", "-D__SDCC_IY", f"-I{lib / 'target' / 'z80'}",
         f"-I{lib}", f"-L{lib / 'lib' / 'sdcc_iy'}", "-lz80", "-o" + str(SHORT / "build" / "strat.bin"),
         str(src / "crt.asm"), str(src / "hw.asm")] + objs, cwd=str(SHORT / "build"))
    shared = (BUILD / "strat_CODE.bin").read_bytes()
    render = (BUILD / "strat_RENDER.bin").read_bytes()
    logic = (BUILD / "strat_LOGIC.bin").read_bytes()
    print(f"SHARED &C000-&{0xC000 + len(shared):04X} ({len(shared)} B, stack above)")
    print(f"RENDER &0000-&{len(render):04X} ({len(render)} B of 14848)")
    print(f"LOGIC  &0000-&{len(logic):04X} ({len(logic)} B of 49152)")
    for f in BUILD.glob("strat_*.bin"):
        if f.stem not in ("strat_CODE", "strat_RENDER", "strat_LOGIC") and f.stat().st_size:
            sys.exit(f"stray section output {f.name}: something is outside the bank layout")
    assert 0xC000 + len(shared) <= 0xFE00, "SHARED leaves too little stack"
    assert len(render) <= 0x3A00, "render bank runs into the blitter tables at &3A00"
    assert len(logic) <= 0xC000, "logic is larger than three banks"
    out = BUILD / "disk"
    out.mkdir(exist_ok=True)
    for f in out.glob("*.BIN"):
        f.unlink()
    files = {"S7.BIN": shared, "S0.BIN": render}
    for k in range(0, len(logic), 0x4000):
        files[f"S{4 + k // 0x4000}.BIN"] = logic[k:k + 0x4000]
    for n, b in files.items():
        (out / n).write_bytes(b)
    print("files:", ", ".join(f"{n} {len(b)}" for n, b in files.items()))
    make_disk(files)
    return files

def make_disk(files):
    """STRATEGO.DSK: an ASCII BASIC loader that pages each extra bank in at &4000 and loads it there."""
    sys.path.insert(0, str(ROOT / "tools"))
    from mkdsk import amsdos_header, make_dsk, read_dir
    bank = {"S7.BIN": 0xC7, "S4.BIN": 0xC4, "S5.BIN": 0xC5, "S6.BIN": 0xC6}
    lines = ["10 MODE 1:BORDER 0:INK 0,0:INK 1,21:MEMORY &3FFF",
             '20 PRINT"STRATEGOS - loading..."']
    n = 30
    for f in ("S7.BIN", "S4.BIN", "S5.BIN", "S6.BIN"):
        if f in files:
            lines.append(f'{n} OUT &7F00,&{bank[f]:02X}:LOAD"{f[:-4]}",&4000')
            n += 10
    lines.append(f'{n} OUT &7F00,&C0:LOAD"S0",&4000:CALL &4000')
    basic = ("\r\n".join(lines) + "\r\n").encode() + b"\x1a"
    entries = [("STRATEGO", "BAS", basic)]
    for f, b in files.items():
        entries.append((f[:-4], "BIN", amsdos_header(f[:-4], "BIN", b, 0x4000, 0x4000) + b))
    dsk = make_dsk(entries)
    (BUILD / "STRATEGO.DSK").write_bytes(dsk)
    back = read_dir(dsk)
    for name, ext, raw in entries:
        assert back[f"{name}.{ext}"][:len(raw)] == raw, f"disk check failed for {name}.{ext}"
    print(f"STRATEGO.DSK {len(dsk)} B, {len(entries)} files, read back OK")
    make_player(files, dsk)
    (BUILD / "STRATEGO.BAS.txt").write_text("\n".join(lines) + "\n")

def make_player(files, dsk):
    """Strategos.html: the game, a small CPC emulator and the disk image in one file."""
    import base64, json
    t = (ROOT / "tools" / "player.html").read_text(encoding="utf-8")
    # Locate the game's 16-bit random state in S7 after linking, since its address can move.
    symbols = (BUILD / "strat.map").read_text(encoding="utf-8", errors="replace")
    match = re.search(r"^_rs\s+=\s+\$([0-9A-Fa-f]+)\b", symbols, re.M)
    if not match:
        sys.exit("player: missing _rs in strat.map")
    seed_offset = int(match[1], 16) - 0xC000
    if not 0 <= seed_offset <= len(files["S7.BIN"]) - 2:
        sys.exit("player: _rs outside S7.BIN")
    t = t.replace("/*SEED_OFFSET*/", hex(seed_offset))
    bins = {f[:-4]: base64.b64encode(b).decode() for f, b in files.items()}
    t = t.replace("<script>/*Z80*/</script>", "<script>" + (ROOT / "emu" / "z80.js").read_text(encoding="utf-8") + "</script>")
    t = t.replace("<script>/*CPC*/</script>", "<script>" + (ROOT / "emu" / "cpc.js").read_text(encoding="utf-8") + "</script>")
    t = t.replace("/*BIN*/", json.dumps(bins)).replace("/*DSK*/", base64.b64encode(dsk).decode())
    (BUILD / "Strategos.html").write_text(t, encoding="utf-8")
    print(f"Strategos.html {len(t) // 1024} KB")
    # GitHub Pages copy: the full player and the disk image
    docs = ROOT / "docs"
    docs.mkdir(exist_ok=True)
    (docs / "index.html").write_text(t, encoding="utf-8")
    (docs / "STRATEGO.DSK").write_bytes(dsk)

if __name__ == "__main__":
    main()
