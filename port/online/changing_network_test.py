#!/usr/bin/env python3
"""port/online/changing_network_test.py: what a changing network, a
stranger and a flood of datagrams do to the native networking
(changing_network_test.cpp, changing_network_test_host.c).

    python3 port/online/changing_network_test.py                # every part, about half a minute
    python3 port/online/changing_network_test.py --only gap,gone
    python3 port/online/changing_network_test.py --online DIR   # the folder's files from DIR

The parts, each a run of its own in a network of its own (unshare), so
that nothing leaves the machine and nothing of its is changed:
- which card is taken: cards (a virtual machine's first), tunnel (the
  system sends everything through a private network's tunnel);
- when it changes: cable (a better one comes while a session is on), late
  (a better one comes in the menus), tunnel-later (a private network is
  started after the game), moved (the card gets another address), gap,
  long-gap, gap-after-a-wait and gone (the network is away for 1.5, 8, 1.5
  and 13 seconds with a session on), none (no card at first);
- ports: taken (every set of them, until one comes free), robbed (another
  program takes one of the copy's while the network is away);
- what comes twice, or to the wrong machine, or from another state of the
  port: doubles;
- what is told, and to whom: others (the PC's address on its other network),
  nobody (a session that names everybody's address, or the PC's own);
- what a stranger sends: flood (5,000 and 10,000 datagrams a second beside
  a member's), drown (all four ports, as fast as four senders can), probes
  (one machine asks for a session's data again and again).
The last three measure time, so they run one after another; the others,
which mostly wait, run beside them. Needs Linux with user namespaces, the
ip command and the port's compiler. Output: build/port/changing-network/.
Exit status 0 when every part passes."""
import argparse
import concurrent.futures
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
import build_test  # noqa: E402
import test_settings  # noqa: E402  (port/test_settings.py)
WAITING = ["cards", "tunnel", "tunnel-later", "cable", "late", "moved", "gap", "long-gap", "gap-after-a-wait", "gone", "none", "doubles",
           "others", "nobody", "taken", "robbed"]
MEASURING = ["flood", "drown", "probes"]
HOST_SIDE = ("online_host.c", "online_host_posix.c", "voice_headset.c", "voice_codec.c", "voice_sound.c", "voice_sound_posix.c",
             "voice_speakers_test_stand_in.c", "changing_network_test_host.c")
PART_SECONDS = 120


def build(online, out):
    """The test program, built as build_test.py builds the native test."""
    probe = build_test.load_probe(ROOT)
    like = argparse.Namespace(compiler="clang", target="msvc-elf", std="gnu++11", cc="fastcall", host_headers=False)
    os.makedirs(out, exist_ok=True)

    def source(name):
        return os.path.join(HERE if name.startswith("changing_network") else online, name)

    jobs = []
    for name in ("online_offline.cpp",) + build_test.NATIVE_GAME_SIDE + ("changing_network_test.cpp",):
        command = build_test.compile_command(probe, like, source(name))
        jobs.append((name, command[:-1] + ["-I" + online, build_test.NATIVE_FLAG, command[-1]]))
    for name in HOST_SIDE:
        jobs.append((name, build_test.RUNTIME_CC + [build_test.NATIVE_FLAG, "-I" + online, "-c", source(name)]))
    jobs.append((os.path.basename(build_test.RUNTIME_FAULTS),
                 build_test.RUNTIME_CC + ["-w", "-c", os.path.join(ROOT, build_test.RUNTIME_FAULTS)]))

    def compile_one(job):
        name, command = job
        made = os.path.join(out, os.path.splitext(name)[0] + ".o")
        p = subprocess.run(command + ["-o", made], cwd=ROOT, capture_output=True, text=True,
                           env=dict(os.environ, LC_ALL="C"))
        return made, p.returncode, p.stdout + p.stderr

    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        done = list(pool.map(compile_one, jobs))
    for made, code, text in done:
        if text.strip():
            print(text.strip()[-3000:])
        if code:
            sys.exit("cannot build " + made)
    program = os.path.join(out, "changing_network_test")
    p = subprocess.run(["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie", "-pthread"] +
                       [d[0] for d in done] + ["-o", program, "-lm", "-ldl"], capture_output=True, text=True)
    if p.returncode:
        sys.exit(p.stderr[-3000:])
    return program


def run(program, part):
    """One part in a network of its own: (its exit status, what it printed)."""
    loopback = "ip link set lo up; " if part in MEASURING + ["doubles", "taken"] else ""
    env = {k: v for k, v in test_settings.fresh().items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    try:
        p = subprocess.run(["unshare", "-Urn", "sh", "-c", loopback + 'exec "$@"', "sh", program, part], env=env,
                           capture_output=True, text=True, timeout=PART_SECONDS)
    except subprocess.TimeoutExpired as e:
        return 3, (e.stdout or b"").decode(errors="replace") + "%s: FAILS (no end after %d s)\n" % (part, PART_SECONDS)
    return p.returncode, p.stdout + p.stderr


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--online", default=HERE, metavar="DIR", help="the folder whose files are tested (default: this one)")
    ap.add_argument("--only", default=None, metavar="PART,PART", help="these parts alone")
    ap.add_argument("--tag", default="changing-network", help="output folder under build/port (default: changing-network)")
    args = ap.parse_args()
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"))
    if subprocess.run(["unshare", "-Urn", "ip", "link", "show", "lo"], capture_output=True).returncode:
        print("changing network test: not run (it needs user namespaces and the ip command)")
        return 3
    parts = args.only.split(",") if args.only else WAITING + MEASURING
    for part in parts:
        if part not in WAITING + MEASURING:
            sys.exit("no such part: " + part)
    program = build(os.path.abspath(args.online), os.path.join(ROOT, "build", "port", args.tag))
    failed = []

    def take(part, result):
        print("%s\n%s" % (part, result[1].rstrip()), flush=True)
        if result[0]:
            failed.append(part)

    with concurrent.futures.ThreadPoolExecutor(len(WAITING)) as pool:
        waiting = [(part, pool.submit(run, program, part)) for part in parts if part in WAITING]
        for part in parts:
            if part in MEASURING:
                take(part, run(program, part))
        for part, result in waiting:
            take(part, result.result())
    print("changing network test: %d of %d parts pass%s" % (
        len(parts) - len(failed), len(parts), "; failed: " + ", ".join(failed) if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
