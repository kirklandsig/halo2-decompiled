#!/usr/bin/env python3
"""port/online/changing_network_test.py: what a changing network, a
stranger and a flood of datagrams do to the native networking
(changing_network_test.cpp, changing_network_test_host.c).

    python3 port/online/changing_network_test.py                # every part, about half a minute
    python3 port/online/changing_network_test.py --only gap,gone
    python3 port/online/changing_network_test.py --online DIR   # the folder's files from DIR

Each part runs in its own network namespace (unshare). Traffic stays on
this machine and the host's network settings stay unchanged.

- cards and tunnel test which card the game chooses when a virtual card
  comes first or a VPN carries the default route.
- cable and late bring up a preferred card during a session or in the menus.
  tunnel-later starts a VPN after the game. moved changes the card's address.
  In slow-list the system takes three seconds to list its cards.
  none starts without a card, then adds IPv6 and finally IPv4.
- gap cuts the network twice for 1.5 seconds. long-gap cuts it for 8 seconds.
  gap-after-a-wait cuts it for 1.5 seconds after 12 seconds without a network
  update. gone cuts it for 13 seconds.
- taken occupies every set of ports until one comes free. robbed takes a
  port while the network is down.
- doubles sends repeated datagrams, datagrams for another machine and
  datagrams with a different protocol signature.
- others checks who receives the PC's other address. nobody checks that
  the game sends no probes to a broadcast or loopback address.
- flood sends 5,000 and 10,000 datagrams a second alongside a member's traffic.
  probes repeatedly asks for replies without session data.
- drown counts how many datagrams each of the four busy ports gives the
  game in two frames, with a clock that advances as the game reads.

flood and probes measure time and run one at a time. The others run alongside
them. Needs Linux with user namespaces, the ip command and the port's compiler.
Output goes to build/port/changing-network/.
Exit status 0 when no selected part fails, 1 when one does or the build
fails, and 3 when this machine cannot run the test. The two tunnel tests count
as passes if the system cannot open a tunnel."""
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

WAITING = ["cards", "tunnel", "tunnel-later", "cable", "late", "slow-list", "moved",
           "gap", "long-gap", "gap-after-a-wait", "gone", "none", "doubles",
           "others", "nobody", "taken", "robbed", "drown"]
MEASURING = ["flood", "probes"]
HOST_SIDE = build_test.PORT_HOST_SOURCES + ("changing_network_test_host.c",)
PART_SECONDS = 120


def build(online, out):
    """Build the test in out and return its path. Take the networking
    sources from online and the changing_network test files from here."""
    probe = build_test.load_probe(ROOT)
    compile_options = argparse.Namespace(compiler="clang", target="msvc-elf", std="gnu++11",
                                         cc="fastcall", host_headers=False)
    os.makedirs(out, exist_ok=True)

    def source(name):
        return os.path.join(HERE if name.startswith("changing_network") else online, name)

    jobs = []
    for name in ("online_offline.cpp",) + build_test.NATIVE_GAME_SIDE + ("changing_network_test.cpp",):
        command = build_test.compile_command(probe, compile_options, source(name))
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
    p = subprocess.run(["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie", "-pthread",
                        "-Wl,--wrap=" + build_test.TEST_CLOCK] +
                       [d[0] for d in done] + ["-o", program, "-lm", "-ldl"], capture_output=True, text=True)
    if p.returncode:
        sys.exit(p.stderr[-3000:])
    return program


def run(program, part):
    """Run one part in a network of its own. Return its exit status and what it printed.
    The status is 3 when the part does not end within PART_SECONDS. The parts named here have
    the loopback interface from the start. others, nobody and none bring it up themselves."""
    loopback = "ip link set lo up; " if part in MEASURING + ["doubles", "taken", "drown"] else ""
    env = {k: v for k, v in test_settings.fresh().items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    try:
        p = subprocess.run(["unshare", "-Urn", "sh", "-c", loopback + 'exec "$@"', "sh", program, part], env=env,
                           capture_output=True, text=True, timeout=PART_SECONDS)
    except subprocess.TimeoutExpired as e:
        return 3, (e.stdout or b"").decode(errors="replace") + "%s: FAILS (no end after %d s)\n" % (part, PART_SECONDS)
    return p.returncode, p.stdout + p.stderr


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--online", default=HERE, metavar="DIR",
                    help="the folder whose files are tested (default: this one)")
    ap.add_argument("--only", default=None, metavar="PART,PART", help="these parts alone")
    ap.add_argument("--tag", default="changing-network",
                    help="output folder under build/port (default: changing-network)")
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
