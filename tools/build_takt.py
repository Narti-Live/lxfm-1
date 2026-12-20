#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build TAKT for the M-VAVE FM-1 on Felucca's toolchain setup (tools/build.py's helpers).
  JIELI_TOOLCHAIN=... AC79_SDK=... FM1_LOADER=<ota.bin> python3 tools/build_takt.py <version>
The app is firmware/takt/takt.c (one unit, with Felucca's platform files); the update loader is the pinned one
(FM1_LOADER, the same bytes every TAKT and Felucca package carries). Writes build/takt-<version>-UNTESTED.fwsc."""
import hashlib, os, re, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build as B
import fm1pkg_make

def main():
    ver = sys.argv[1]
    for rel, sha in B.SDK_SHA256.items():
        if hashlib.sha256(fm1pkg_make.sdk_file(rel)).hexdigest() != sha:
            raise SystemExit(f"build_takt: SDK {rel} is not AC79NN_SDK_V1.2.1's")
    ota = Path(os.environ["FM1_LOADER"]).read_bytes()
    B.OUT.mkdir(parents=True, exist_ok=True)
    B.generate()
    flags = [*B.CFLAGS, "-mllvm", "-enable-global-merge=false", "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/takt",
             "-Ibuild/gen", f'-DFELUCCA_ID="{B.PRODUCT}"', f'-DFELUCCA_VERSION="TAKT {ver}"', f'-DTAKT_VERSION="{ver}"']
    out = B.OUT
    B.tc_all(("cc", "-c", B.FW / "crt0.S", "-o", out / "crt0.o"),
             ("cc", "-c", B.FW / "hal" / "fm1_vec.S", "-o", out / "fm1_vec.o"),
             ("cc", "-c", B.FW / "hal" / "fm1_isr.S", "-o", out / "fm1_isr.o"),
             ("cc", *flags, "-c", B.FW / "takt" / "takt.c", "-o", out / "takt.o"))
    elf = out / "takt.elf"
    B.tc("pi32v2/bin/ld", "-T", B.FW / "app.ld", out / "crt0.o", out / "fm1_vec.o", out / "fm1_isr.o",
         out / "takt.o", "-o", elf)
    for sect in ("text.bin", "data.bin", "ramtext.bin"):
        (out / sect).unlink(missing_ok=True)
    *_, syms, sz = B.tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, out / "text.bin"),
                            ("common/bin/objcopy", "-O", "binary", "-j", ".data", elf, out / "data.bin"),
                            ("common/bin/objcopy", "-O", "binary", "-j", ".ram_text", elf, out / "ramtext.bin"),
                            ("common/bin/objdump", "-t", elf),
                            ("common/bin/objdump", "-h", elf))
    def symv(name):
        return int(re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M).group(1), 16)
    img = bytearray((out / "text.bin").read_bytes())
    for sect, lname in (("ramtext.bin", "_rt_load"), ("data.bin", "_data_load")):
        load = symv(lname)
        blob = (out / sect).read_bytes() if (out / sect).exists() else b""
        if blob:
            if load % 4 or load - B.APP_XIP < len(img):
                raise SystemExit(f"{lname} {load:#x}: misplaced")
            img += b"\xff" * (load - B.APP_XIP - len(img)) + blob
    img += b"\xff" * (-len(img) % 4)
    print(sz)
    name = out / f"takt-{ver}-UNTESTED.fwsc"
    pkg = fm1pkg_make.ufw(fm1pkg_make.flash_image(bytes(img), fm1pkg_make.KEY), ota, B.PRODUCT)
    name.write_bytes(pkg)
    print(f"app {len(img)} B ({fm1pkg_make.APP_SLOT - len(img)} B free), package {name} {len(pkg)} B, identity {B.PRODUCT}")

if __name__ == "__main__":
    os.chdir(Path(__file__).resolve().parent.parent)
    main()
