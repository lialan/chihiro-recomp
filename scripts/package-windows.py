"""Package a Windows build for players: the one self-contained exe (renamed
<name>.exe), licences and a README -- and no game data. Refuses an exe that
imports anything but Windows' own DLLs and the GPU driver's vulkan-1.dll.
Writes build/<name>-Windows/ and, with those files at its root,
build/<name>-v<version>-Windows.zip and its .sha256."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import zipfile

p = argparse.ArgumentParser(description=__doc__)
for a in ("root", "build", "deps"):
    p.add_argument("--" + a, type=Path, required=True)
for a in ("game", "name", "title", "xbe", "xbe-sha256", "source-file",
          "source-sha256", "prefix", "version"):
    p.add_argument("--" + a, required=True)
p.add_argument("--disc-file", default="", help="the arcade disc the exe also takes (a CHD)")
p.add_argument("--disc-sha256", default="")
p.add_argument("--license-dir", type=Path, action="append", default=[],
               help="more share/licenses folders to look in (the toolchain's winpthreads)")
args = p.parse_args()

objdump = shutil.which("x86_64-w64-mingw32-objdump") or shutil.which("objdump")
if not objdump:
    p.error("MinGW objdump is required to check the exe's imports")
out = args.build / f"{args.name}-Windows"
if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)

# What Windows has itself, and vulkan-1.dll, which the GPU driver installs.
system = set("""advapi32 bcrypt cfgmgr32 comctl32 comdlg32 crypt32 dinput8 gdi32 hid
imm32 kernel32 ntdll ole32 oleaut32 setupapi shell32 shlwapi user32 ucrtbase
uxtheme version vulkan-1 winmm ws2_32 xinput1_4""".split())


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


exe = args.build / f"{args.game}.exe"
imports = re.findall(r"DLL Name:\s*(\S+)",
                     subprocess.check_output([objdump, "-p", str(exe)], text=True))
extra = [d for d in imports if d.lower().removesuffix(".dll") not in system
         and not d.lower().startswith(("api-ms-win-", "ext-ms-win-"))]
if extra:
    raise SystemExit(f"{exe.name} imports {', '.join(extra)}: not one self-contained exe")
shutil.copy2(exe, out / f"{args.name}.exe")

# Licences of what is linked in: SDL2, zstd, zlib, winpthreads and the GCC
# runtime (its exception needs no notice; included anyway), the toolkit, and
# the third-party models embedded in the binary.
lic = out / "licenses"
lic.mkdir()
for name in ("SDL2", "zstd", "zlib", "libwinpthread", "libgcc"):
    for base in [args.deps / "share/licenses"] + [d for d in args.license_dir]:
        if (base / name).is_dir():
            shutil.copytree(base / name, lic / name)
            break
    else:
        raise SystemExit(f"no licence for {name} in {args.deps}/share/licenses or --license-dir")
tk = args.root / "external/xboxrecomp"
for f in ("LICENSE", "NOTICE"):
    if (tk / f).is_file():
        shutil.copy2(tk / f, lic / f"xboxrecomp-{f}.txt")
if (tk / "LICENSES").is_dir():
    shutil.copytree(tk / "LICENSES", lic / "xboxrecomp-LICENSES")
shutil.copy2(args.root / "third_party/README.md", lic / "third-party-assets.md")

readme = args.root / f"games/{args.game}/README-windows.txt"
text = readme.read_text() if readme.is_file() else ""
(out / "README.txt").write_text(text.replace("\n", "\r\n"))


def rev(path):
    return subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"], text=True).strip()


exe_sha = sha256(out / f"{args.name}.exe")
(out / "manifest.json").write_text(json.dumps({
    "title": args.title, "version": args.version,
    "revisions": {"chihiro-recomp": rev(args.root), "xboxrecomp": rev(tk)},
    "needs": {"file": args.source_file, "sha256": args.source_sha256,
              "xbe": args.xbe, "xbe_sha256": args.xbe_sha256,
              **({"or_disc": args.disc_file, "disc_sha256": args.disc_sha256}
                 if args.disc_file else {})},
    "data_dir": f"%LOCALAPPDATA%\\{args.prefix}",
    "exe": {"name": f"{args.name}.exe", "sha256": exe_sha, "imports": sorted(imports)},
}, indent=2) + "\n")

zpath = args.build / f"{args.name}-v{args.version}-Windows.zip"
if zpath.exists():
    zpath.unlink()
with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for f in sorted(out.rglob("*")):
        if f.is_file():
            z.write(f, f.relative_to(out).as_posix())
digest = sha256(zpath)
(zpath.parent / (zpath.name + ".sha256")).write_text(f"{digest}  {zpath.name}\n")
print(f"{args.name}.exe sha256 {exe_sha}; imports: {', '.join(sorted(imports))}")
print(f"{zpath} ({zpath.stat().st_size} bytes) sha256 {digest}; no game data")
