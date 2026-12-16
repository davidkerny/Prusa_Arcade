#!/usr/bin/env python3
"""Link the PC test with every static variable on pages of its own (make host-pages).

  python3 tools/host_test/page_align.py OBJDIR OUT -- CC [FLAGS...]

Takes every .o under OBJDIR (compiled with -fdata-sections: one section per variable), copies
each to OBJDIR/aligned/ with all its .data.* and .bss.* sections (and plain .data/.bss) aligned
to 4096 bytes (objcopy --set-section-alignment), and links OUT from the copies with CC FLAGS
... -lm. Then the write tracking's static pages (--write-statics, port/mem_track.c) are one
variable each, so tools/host_test/write_report.py tells the variables a race writes exactly.
"""
import os
import subprocess
import sys


def sections(obj):
    out = subprocess.run(["readelf", "-SW", obj], capture_output=True, text=True, check=True).stdout
    names = []
    for line in out.splitlines():
        line = line.strip()
        if not line.startswith("["):
            continue
        parts = line.split("]", 1)[1].split()
        if parts:
            names.append(parts[0])
    return [n for n in names if n in (".data", ".bss") or n.startswith(".data.") or n.startswith(".bss.")]


def main():
    if "--" not in sys.argv or len(sys.argv) < 5:
        print(__doc__)
        return 2
    i = sys.argv.index("--")
    objdir, out = sys.argv[1], sys.argv[2]
    cc = sys.argv[i + 1:]
    aligned_dir = os.path.join(objdir, "aligned")
    objs = []
    for root, dirs, files in os.walk(objdir):
        if os.path.abspath(root).startswith(os.path.abspath(aligned_dir)):
            continue
        for f in sorted(files):
            if f.endswith(".o"):
                objs.append(os.path.join(root, f))
    copies = []
    for obj in sorted(objs):
        rel = os.path.relpath(obj, objdir)
        dst = os.path.join(aligned_dir, rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        args = []
        for name in sections(obj):
            args += ["--set-section-alignment", "%s=4096" % name]
        subprocess.run(["objcopy"] + args + [obj, dst], check=True)
        copies.append(dst)
    subprocess.run(cc + ["-o", out] + copies + ["-lm"], check=True)
    print("%s: %d objects, every static variable page-aligned" % (out, len(copies)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
