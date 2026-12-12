"""Build the HomeDeck PC simulator, run it, or render every app to PNG.

    python sim/build.py                  build sim/build/homedeck_sim.exe
    python sim/build.py --run [args]     build, then open the simulator window (args go to the exe)
    python sim/build.py --shots          build, then write sim/out/<app>.png + _sheet.png
    python sim/build.py --shots --time 2026-12-12T12:58:20
    python sim/build.py --shots --lang id   Bahasa Indonesia screens -> sim/out-id

The exe compiles the same UI sources as the firmware (firmware/components/homedeck_ui) with LVGL
9.6 and the sample data in sim/svc_sim.c. Needs: pip install ziglang pillow. SDL2 is in
sim/third_party.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SIM = Path(__file__).resolve().parent
ROOT = SIM.parent
LVGL = ROOT / "third_party" / "lvgl-9.6.0"
UI = ROOT / "firmware" / "components" / "homedeck_ui"
SDL = SIM / "third_party" / "SDL2-2.30.9" / "x86_64-w64-mingw32"
BUILD = SIM / "build"
OUT = SIM / "out"
ZIG = [sys.executable, "-m", "ziglang"]
INC = [SIM, LVGL, UI, SDL / "include"]
FLAGS = ["-std=gnu11", "-O2", "-w", "-DLV_CONF_INCLUDE_SIMPLE", "-DLV_LVGL_H_INCLUDE_SIMPLE",
         "-DSDL_MAIN_HANDLED", "-DHOMEDECK_SDL"] + [f"-I{p}" for p in INC]
DEFAULT_TIME = "2026-12-12T12:58:20"


def sources():
    lib = [p for p in sorted((LVGL / "src").rglob("*.c"))]
    app = sorted(UI.glob("*.c")) + sorted((UI / "fonts").glob("*.c"))
    sim = [SIM / "svc_sim.c", SIM / "sim_main.c"]
    return lib, app + sim


def obj_for(src, folder):
    tag = hashlib.md5(str(src).encode()).hexdigest()[:8]
    return folder / f"{src.stem}-{tag}.o"


def compile_one(job):
    src, obj, newest_header = job
    if obj.exists() and obj.stat().st_mtime > max(src.stat().st_mtime, newest_header):
        return None
    r = subprocess.run(ZIG + ["cc"] + FLAGS + ["-c", str(src), "-o", str(obj)], capture_output=True, text=True)
    return (src, r.stderr) if r.returncode else None


def build():
    subprocess.run([sys.executable, str(ROOT / "tools" / "make_lang.py")], check=True)   # lang_id.c
    lib, app = sources()
    (BUILD / "lib").mkdir(parents=True, exist_ok=True)
    (BUILD / "app").mkdir(parents=True, exist_ok=True)
    hdr = max(p.stat().st_mtime for d in (SIM, UI) for p in d.glob("*.h"))
    lv_hdr = (SIM / "lv_conf.h").stat().st_mtime
    jobs = [(s, obj_for(s, BUILD / "lib"), lv_hdr) for s in lib] + [(s, obj_for(s, BUILD / "app"), hdr) for s in app]
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        errors = [e for e in ex.map(compile_one, jobs) if e]
    for src, err in errors:
        print(f"--- {src.name}\n{err}")
    if errors:
        sys.exit(f"{len(errors)} file(s) failed")
    exe = BUILD / "homedeck_sim.exe"
    objs = [str(o) for _, o, _ in jobs]
    rsp = BUILD / "objs.rsp"
    rsp.write_text("\n".join(o.replace("\\", "/") for o in objs))
    r = subprocess.run(ZIG + ["cc", "-o", str(exe), f"@{rsp}", str(SDL / "lib" / "libSDL2.dll.a")],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr)
    shutil.copy2(SDL / "bin" / "SDL2.dll", BUILD / "SDL2.dll")
    print(f"built {exe}")
    return exe


WEB_FLAGS = ["-target", "wasm32-wasi", "-std=gnu11", "-O2", "-w", "-DLV_CONF_INCLUDE_SIMPLE",
             "-DLV_LVGL_H_INCLUDE_SIMPLE"] + [f"-I{p}" for p in (SIM, LVGL, UI)]


def compile_web(job):
    src, obj, newest_header = job
    if obj.exists() and obj.stat().st_mtime > max(src.stat().st_mtime, newest_header):
        return None
    r = subprocess.run(ZIG + ["cc"] + WEB_FLAGS + ["-c", str(src), "-o", str(obj)], capture_output=True, text=True)
    return (src, r.stderr) if r.returncode else None


def web():
    """Build sim/web/homedeck.wasm (the browser simulator) and sim/web/index.html around it."""
    lib, app = sources()
    app = [p for p in app if p.name != "sim_main.c"] + [SIM / "web_main.c"]
    lib = [p for p in lib if "drivers" not in p.parts]
    for d in ("wlib", "wapp"):
        (BUILD / d).mkdir(parents=True, exist_ok=True)
    hdr = max(p.stat().st_mtime for d in (SIM, UI) for p in d.glob("*.h"))
    lv_hdr = (SIM / "lv_conf.h").stat().st_mtime
    jobs = [(s, obj_for(s, BUILD / "wlib"), lv_hdr) for s in lib] + [(s, obj_for(s, BUILD / "wapp"), hdr) for s in app]
    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        errors = [e for e in ex.map(compile_web, jobs) if e]
    for src, err in errors:
        print(f"--- {src.name}\n{err}")
    if errors:
        sys.exit(f"{len(errors)} file(s) failed")
    out = SIM / "web"
    out.mkdir(exist_ok=True)
    rsp = BUILD / "wobjs.rsp"
    rsp.write_text("\n".join(str(o).replace("\\", "/") for _, o, _ in jobs))
    wasm = out / "homedeck.wasm"
    r = subprocess.run(ZIG + ["cc", "-target", "wasm32-wasi", "-O2", "-mexec-model=reactor", "-o", str(wasm),
                              f"@{rsp}", "-Wl,--initial-memory=33554432", "-Wl,--strip-all"],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr)
    print(f"built {wasm} ({wasm.stat().st_size // 1024} KB)")
    page = SIM / "web_page.html"
    if page.exists():
        import base64
        html = page.read_text(encoding="utf-8").replace("@@WASM_BASE64@@", base64.b64encode(wasm.read_bytes()).decode())
        (out / "index.html").write_text(html, encoding="utf-8")
        print(f"wrote {out / 'index.html'}")


def shots(exe, at, lang="en"):
    from PIL import Image
    out = OUT if lang == "en" else OUT.parent / f"out-{lang}"
    out.mkdir(exist_ok=True)
    tmp = BUILD / "shots"
    shutil.rmtree(tmp, ignore_errors=True)
    tmp.mkdir()
    r = subprocess.run([str(exe), "--shots", str(tmp), "--time", at, "--lang", lang], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"simulator failed ({r.returncode}):\n{r.stdout}\n{r.stderr}")
    imgs = []
    for bmp in sorted(tmp.glob("*.bmp"), key=lambda p: p.stat().st_mtime):
        im = Image.open(bmp).convert("RGB")
        im.save(out / f"{bmp.stem}.png", optimize=True)
        imgs.append((bmp.stem, im))
    cols, tw, th = 4, 512, 300
    rows = (len(imgs) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * tw + (cols + 1) * 12, rows * th + (rows + 1) * 12), (5, 7, 10))
    for i, (_, im) in enumerate(imgs):
        sheet.paste(im.resize((tw, th), Image.LANCZOS), (12 + i % cols * (tw + 12), 12 + i // cols * (th + 12)))
    sheet.save(out / "_sheet.png", optimize=True)
    print(f"{len(imgs)} screens -> {out}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--run", action="store_true")
    ap.add_argument("--shots", action="store_true")
    ap.add_argument("--time", default=DEFAULT_TIME)
    ap.add_argument("--web", action="store_true", help="build the browser simulator only")
    ap.add_argument("--lang", default="en", choices=["en", "id"], help="screen language for --shots (id -> sim/out-id)")
    args, rest = ap.parse_known_args()
    if args.web:
        return web()
    exe = build()
    if args.shots:
        shots(exe, args.time, args.lang)
    if args.run:
        subprocess.Popen([str(exe)] + rest, cwd=BUILD)


if __name__ == "__main__":
    main()
