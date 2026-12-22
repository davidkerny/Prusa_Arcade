#!/usr/bin/env python3
"""more_drives.py DATA_DIR FROM TO [JOBS] [--play NAME]: random drives the image was not profiled with.

After `make snapshot-check` (its programs and lists are used). The image holds the code, the writable
variables and the writable heap blocks that the profile's drives needed; a drive that needs more
goes wrong on the printer without a word. So for each seed FROM..TO the PC test drives 4,000 frames
(port/host_monkey.c; odd seeds without end, two of four seeds with the printer's 70 ms a frame) and
its three runs are compared with the image's lists. A miss:

  code   a function entered which the image does not hold
  static a static variable written which the image keeps in flash
  block  a heap block written or freed which the image keeps in flash
  heap   an allocation the printer's race heap refuses, or one late in the race
  error  a sanitizer's find, a crash

--play: the seeds play one of port/host_monkey.c's plays (water, chase, ...) instead of just driving.

A miss's cure: the seed into snapshot_check.sh's $MONKEYS. Exit code 1 if there is one.
"""
import concurrent.futures
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_profile  # noqa: E402

FRAMES = 4000
CHECK = "build/snapcheck"
HOST = CHECK + "/host/carmahost"
PAGES = "build/host-pages/carmahost-pages"
COV = "build/host-cov/carmahost"
SIZES = "build/printer/sizes/carma.elf"
OUT = "build/more_drives"


def lines(path):
    if not os.path.exists(path):  # its run died: reported as such
        return []
    return [x.split() for x in open(path, errors="replace") if x.strip()]


def run(cmd, log):
    with open(log, "w") as f:
        return subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, timeout=900).returncode


def drive(data, seed, play, image_code, flash_statics, profile, heap):
    d = "%s/%s%d" % (OUT, play, seed)
    os.makedirs(d, exist_ok=True)
    args = ["--dir", data, "--script", "tools/host_test/lomem.txt", "--shots", os.path.abspath(d),
            "--freeze-at-start", "--monkey", str(seed), "--race-frames", str(FRAMES)]
    args += ["--endless"] if seed % 2 else []
    args += ["--frame-ms", "70"] if seed % 4 >= 2 else []
    args += ["--play", play] if play else []
    miss = []
    if run([HOST, "--write-track", "--alloc-log"] + args, d + "/run.log"):
        miss.append("error exit code (%s/run.log)" % d)
    if run([PAGES, "--write-track", "--write-statics"] + args, d + "/statics.log"):
        miss.append("error exit code (%s/statics.log)" % d)
    if run([COV] + args, d + "/cov.log"):
        miss.append("error exit code (%s/cov.log)" % d)
    text = open(d + "/run.log", errors="replace").read()
    miss += ["error " + x[:120] for x in re.findall(r"^(?:\*\*\*.*|.*runtime error.*|.*AddressSanitizer.*)$", text, re.M)[:3]]

    run(["python3", "tools/host_test/write_report.py", d + "/statics.log", PAGES, "--arm", SIZES,
         "--statics-list", d + "/statics_ro.txt"], d + "/statics_report.txt")
    run(["python3", "tools/host_test/code_report.py", d + "/cov.log", COV, SIZES, "--list", d + "/race.txt"],
        d + "/code_report.txt")
    entered = {x[0] for x in lines(d + "/race.txt")}
    unwritten = {x[0] for x in lines(d + "/statics_ro.txt")}
    miss += ["code " + f for f in sorted(entered - image_code)]
    if len(entered) < 500 or len(unwritten) < 500:
        miss.append("error no lists (%s)" % d)
    else:
        miss += ["static " + v for v in sorted(flash_statics - unwritten)]

    r = make_profile.read(d + "/run.log")
    if r:
        cls, _, freed_later, written, _, _, _ = r
        for n in sorted(written | freed_later):  # the profile starts with allocation 1
            if n <= len(profile) and profile[n - 1] != "R":
                miss.append("block %d %s" % (n, cls.get(n, "?")))
    else:
        miss.append("error no freeze (%s/run.log)" % d)
    h = subprocess.run(["python3", "tools/host_test/race_heap.py", str(heap), d + "/run.log"], capture_output=True, text=True)
    if h.returncode:
        miss.append("heap " + h.stdout.strip()[:160])
    race = re.findall(r"^quit (frame .*)$", text, re.M)
    return seed, miss, (race[-1] if race else "no race")[:90], (re.findall(r"most (?:in use )?(\d+)", h.stdout) or ["?"])[0]


def main():
    argv, play = sys.argv[1:], ""
    if "--play" in argv[:-1]:
        i = argv.index("--play")
        play = argv[i + 1]
        del argv[i:i + 2]
    if len(argv) < 3:
        sys.exit(__doc__)
    data, first, last = os.path.abspath(argv[0]), int(argv[1]), int(argv[2])
    jobs = int(argv[3]) if len(argv) > 3 else 4
    os.environ["ASAN_OPTIONS"] = "detect_leaks=0:allow_user_segv_handler=1"
    code = {x[0] for x in lines("build/printer/racecode.txt")}
    # the smaller ones stay in RAM (tools/emu/flashdata.py, as the Makefile calls it)
    statics = {x[0] for x in lines("build/printer/statics_ro.txt") if int(x[1]) >= 129}
    profile = open(CHECK + "/alloc.profile").read()
    end = re.findall(r"^mem end:.* the race.s own .*\) of (\d+);", open(CHECK + "/emu-lomem-restored/run.log", errors="replace").read(), re.M)
    heap = int(end[-1])
    bad = {}
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        todo = [pool.submit(drive, data, s, play, code, statics, profile, heap) for s in range(first, last + 1)]
        for t in concurrent.futures.as_completed(todo):
            seed, miss, race, _ = t.result()
            kinds = sorted({re.sub(r"block \d+", "block", m) for m in miss})
            print("%s %d: %s | %s" % (play or "seed", seed, "; ".join(kinds[:8]) or "ok", race), flush=True)
            for m in miss:
                bad.setdefault(m, []).append(seed)
    for m, seeds in sorted(bad.items())[:40]:
        print("miss: %s (seeds %s)" % (m, " ".join(map(str, sorted(seeds)[:12]))))
    print("more drives: %d, %d kinds of misses, race heap %d B" % (last - first + 1, len(bad), heap))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
