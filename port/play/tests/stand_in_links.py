"""No checks: programs that stand in for port/link.py, and runs of run.py against them."""
import json
import os
import subprocess
import sys
import time

from tests.common import HERE, capture, scratch

# The program behind FAKE_LINK and QUICK_LINK. link_program puts frame_count, link_delay and frame_delay before it.
# runs.py appends lines that use its imports and its names here, out and root, so keep those names.
# It writes to port-out beside itself, which must be the folder in StandIn.port_out.
LINK_BODY = r'''
# Record the launch arguments, environment and initial cache contents in seen.json.
# Then simulate a run that produces frames and logs and ends with a signal.
import os, sys, time, struct, json
args = sys.argv[1:]
def opt(name):
    return args[args.index(name) + 1] if name in args else None
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, "port-out", opt("--tag"))
rdir = os.path.join(out, "run")
os.makedirs(out, exist_ok=True)
kept_n = os.environ.get("HALO2_PORT_DRIVE_N")
kept_z = os.environ.get("HALO2_PORT_DRIVE_Z")
with open(os.path.join(here, "seen.json"), "w") as f:
    json.dump({"args": args, "drive": os.environ.get("HALO2_PORT_DRIVE_D"),
               "graphics": os.environ.get("HALO2_PORT_GRAPHICS"),
               "cache": [kept_z, kept_n], "keeps": os.environ.get("HALO2_PORT_KEEP_COPIES"),
               "cached": sorted(os.listdir(kept_n)) if kept_n and os.path.isdir(kept_n) else None,
               "cached z": sorted(os.listdir(kept_z)) if kept_z and os.path.isdir(kept_z) else None,
               "preferences": open(os.path.join(kept_z, "preferences.dat")).read()
               if kept_z and os.path.isfile(os.path.join(kept_z, "preferences.dat")) else None}, f)
if kept_n:
    with open(os.path.join(kept_n, "cache000.map"), "w") as f:   # a stand-in for a copy on n:
        f.write("x")
if kept_z and os.path.isdir(kept_z):
    for name in ("preferences.dat", "cache001.map"):           # what the game writes on z: as a game starts
        with open(os.path.join(kept_z, name), "w") as f:
            f.write("y")
time.sleep(link_delay)
os.makedirs(rdir, exist_ok=True)
root = opt("--port-root")
for d in ("z", "n"):
    os.makedirs(os.path.join(root, d), exist_ok=True)
def write_bmp(path, n):
    # Unlit pixels need all four bytes zero for the frame checksum. tests.common.write_bmp always sets byte four.
    body = b"".join(bytes((y * 40, x * 30, n * 20 % 256, 255)) if x < n % 8 else bytes(4)
                    for y in range(5, -1, -1) for x in range(8))
    head = b"BM" + struct.pack("<IHHI", 54 + len(body), 0, 0, 54) + struct.pack(
        "<IiiHHIIiiII", 40, 8, 6, 1, 32, 0, len(body), 2835, 2835, 0, 0)
    with open(path + ".tmp", "wb") as f:
        f.write(head + body)
    os.replace(path + ".tmp", path)
frame = os.path.join(rdir, "frame.bmp")
for n in range(1, frame_count + 1):
    write_bmp(frame, n)
    with open(frame + ".txt.tmp", "w") as f:
        f.write("backend\tvulkan\nframe\t%d\nsize\t8 x 6\n" % n)
    os.replace(frame + ".txt.tmp", frame + ".txt")
    time.sleep(frame_delay)
for d in ("z", "n"):
    os.rmdir(os.path.join(root, d))
with open(os.path.join(out, "run.txt"), "w") as f:
    f.write("image-run.elf linked; the run stopped at signal 11 in physlib_island_solve_constraints+0x2d "
            "(src/physics_library/constraints/physlib_island_constraint_solver.cpp): a write at address 0x10; files the run opened: "
            "d: 3 files (secret_name.map)\n")
    f.write("pad\truntime\t8.00 s (line 6): start-button down (at 8.4 s of the run)\t\t\n")
    f.write("pad\truntime\t11.00 s (line 6): start-button up (at 11.5 s of the run)\t\t\n")
    f.write("pad\truntime\t12.00 s (line 7, read 61): dpad-down tap (at 12.5 s of the run)\t\t\n")
    f.write("pad\truntime\t13.00 s (line 9, tick 525 of level 3): pad 2: a-button tap (at 13.5 s of the run)\t\t\n")
    f.write("pad\truntime\t14.00 s (line 8, level 3, its tick 0): mark (at 14.5 s of the run)\t\t\n")
    f.write("signal\t11\tphyslib_island_solve_constraints+0x2d (src/physics_library/constraints/physlib_island_constraint_solver.cpp)\t"
            "a write at address 0x10\t\n")
    f.write("stack\t\tfunction_3193c0+0x88 (src/physics_library/dynamics/physlib_motion_accessors.cpp)\t\t\n")
    f.write("frame\t1\tfunction_3193c0+0x88 (src/physics_library/dynamics/physlib_motion_accessors.cpp)\t\t\n")
    f.write("frame\t2\tc_physlib_island_integrator::physlib_island_integrate+0x1f1 "
            "(src/physics_library/dynamics/physlib_island_integration.cpp)\t\t\n")
with open(os.path.join(out, "script-bodies.txt"), "w") as f:
    f.write("script 0 type 0 return 4\n")
with open(os.path.join(out, "progress.tsv"), "w") as f:
    f.write("seconds\tframes presented\tclears\timmediate primitives\tdraw calls\tmixer frame\n")
    f.write("0.00\t0\t0\t0\t0\t0\n1.10\t5\t5\t0\t7\t3\n2.50\t12\t12\t0\t40\t9\n3.90\t12\t12\t0\t40\t9\n")
with open(os.path.join(out, "files.tsv"), "w") as f:
    f.write("drive\tpath in the drive's folder\topens\tfailed opens\topens for writing\tfirst failure\t"
            "bytes now\tkind\n")
    f.write("d\tmaps/secret_name.map\t2\t0\t0\t\t1000\tfile\n")
    f.write("d\tmaps/other_secret.map\t1\t0\t0\t\t2000\tfile\n")
    f.write("d\tmaps/missing.bin\t1\t1\t0\tENOENT\t\tfile\n")
    f.write("u\tprofiles\t1\t0\t1\t\t\tfolder\n")
    f.write("z\tcache000.map\t1\t0\t1\t\t\tfile\n")
'''


def link_program(frame_count, link_delay, frame_delay):
    """Build a stand-in that waits link_delay seconds, then writes frame_count frames frame_delay seconds apart."""
    settings = "frame_count, link_delay, frame_delay = %d, %r, %r\n" % (frame_count, link_delay, frame_delay)
    return settings + LINK_BODY


FAKE_LINK = link_program(frame_count=12, link_delay=0.6, frame_delay=0.3)
QUICK_LINK = link_program(frame_count=1, link_delay=0.05, frame_delay=0.05)

HANGING_LINK = r'''
# Simulate a stalled run. The stand-in and its child both sleep for five minutes.
import os, subprocess, sys, time
args = sys.argv[1:]
root = args[args.index("--port-root") + 1]
os.makedirs(os.path.join(root, "z"), exist_ok=True)
child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(300)"])
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "child.pid"), "w") as f:
    f.write(str(child.pid))
time.sleep(300)
'''


class StandIn:
    """Set up a scratch folder for run.py with the supplied Python source in place of link.py.
    words holds the command-line arguments shared by runs in this folder."""

    def __init__(self, name, program):
        self.work = os.path.join(scratch(), name)
        self.play, self.port_out = os.path.join(self.work, "play"), os.path.join(self.work, "port-out")
        self.data = os.path.join(self.work, "data")
        os.makedirs(os.path.join(self.data, "maps"))
        self.words = ["--tag", "t", "--out", self.play, "--port-out", self.port_out, "--link", self.link(program)]

    def link(self, program, name="link.py"):
        path = os.path.join(self.work, name)
        with open(path, "w") as f:
            f.write(program)
        return path

    def run(self, name, *more):
        """Call run.py with the extra arguments and return its exit code and standard output."""
        return capture(["--name", name, *self.words, *more])

    def start(self, name, *more):
        """Start run.py in a separate process and return that process and the PID of the stand-in's child.
        The stand-in must write the child's PID to child.pid, as HANGING_LINK does.
        Wait up to 10 seconds for the file to contain the PID."""
        process = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), "--name", name, *self.words, *more],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        path = os.path.join(self.work, "child.pid")
        for _ in range(200):
            if os.path.exists(path) and os.path.getsize(path):
                break
            time.sleep(0.05)
        return process, int(self.read(path))

    def file(self, run_name, name):
        return os.path.join(self.play, run_name, name)

    @staticmethod
    def read(path):
        with open(path, errors="replace") as f:
            return f.read()

    def seen(self, name="seen.json"):
        """What the stand-in was given."""
        return json.loads(self.read(os.path.join(self.work, name)))
