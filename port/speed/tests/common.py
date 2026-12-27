"""What the checks share: their count, a scratch folder, and made-up runs."""
import json
import os
import shutil
import struct
import subprocess
import tempfile

from measure import folders, run_files

RESULTS = []                    # (a check's name, whether it held)
SCRATCH = []                    # the scratch folder, once there is one
SPEED_RING = 65536              # Capacity in samples, as in host/sampler.c.
MAIN = 1000                     # a made-up run's main thread


def check(name, ok, detail=""):
    RESULTS.append((name, bool(ok)))
    print("%s: %s%s" % (name, "pass" if ok else "FAIL", " (%s)" % (detail,) if detail else ""))


def have(*tools):
    return all(shutil.which(tool) for tool in tools)


def read(path):
    with open(path, errors="replace") as f:
        return f.read()


def scratch(name, *inside):
    """Replace any test folder of this name and its contents with a fresh one with the requested subfolders.
    The test runner removes the scratch tree on exit."""
    if not SCRATCH:
        os.makedirs(folders.OUT, exist_ok=True)
        SCRATCH.append(tempfile.mkdtemp(prefix="test-", dir=folders.OUT))
    return folders.fresh(os.path.join(SCRATCH[0], name), *inside)


def compiled(name, source, *options):
    """A small C program, built with clang into a scratch folder; its path, or None after a check that says so."""
    folder = scratch(name)
    program = os.path.join(folder, name)
    folders.write(program + ".c", source)
    p = subprocess.run(["clang", *options, "-o", program, program + ".c"], capture_output=True, text=True)
    if p.returncode != 0:
        check("the test program %s builds" % name, False, p.stderr[-300:])
        return None
    return program


def write_samples(folder, rows, main=MAIN):
    """samples.bin from ROWS of (milliseconds, thread, address), a sample for every 2 ms of processor time."""
    head = struct.pack("<%dI" % run_files.HEADER_WORDS, run_files.MAGIC, 2000, len(rows), 0, SPEED_RING,
                       main, 0, 0, *([0] * 8))
    with open(os.path.join(folder, run_files.SAMPLES), "wb") as f:
        f.write(head + b"".join(run_files.SAMPLE.pack(*row, 0) for row in rows))


def made_run(name, samples=(), maps="", threads=None, progress=(), report=None, log=None):
    """Create and return a test run folder. SAMPLES contains write_samples rows. MAPS, THREADS and LOG are text.
    PROGRESS accepts file text or (seconds, frames, draws, triangles) rows. REPORT is written as JSON."""
    folder = scratch(name)
    write_samples(folder, samples)
    folders.write(os.path.join(folder, "samples.bin.maps"), maps)
    if threads is not None:
        folders.write(os.path.join(folder, "samples.bin.threads"), threads)
    if isinstance(progress, str):
        folders.write(os.path.join(folder, "progress.tsv"), progress)
    else:
        run_files.write_progress(os.path.join(folder, "progress.tsv"), progress)
    if report is not None:
        folders.write(os.path.join(folder, "report.json"), json.dumps(report))
    if log is not None:
        folders.write(os.path.join(folder, run_files.LOG), log)
    return folder


def close(value, wanted, by=1e-6):
    return abs(value - wanted) < by
