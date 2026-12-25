"""port/winplay/tests/support.py: what every check shares: the list of checks, scratch folders, the harness as a command, and
the harness's own numbers changed for a while."""

import contextlib
import os
import subprocess
import sys
import tempfile

import run as command  # noqa: F401  (port/winplay/run.py: test.py's folder is on the path)
from winplay.paths import HERE, OUT, ROOT, load_script  # noqa: F401

CHECKS = []


def check(fn):
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    """A check that this checkout cannot make: a file it reads is not there."""


def scratch():
    os.makedirs(OUT, exist_ok=True)
    return tempfile.mkdtemp(prefix="test-", dir=OUT)


def scratch_folder(prefix="test-"):
    """A folder for one check, gone after it: under build/, never the system's temporary folder."""
    os.makedirs(OUT, exist_ok=True)
    return tempfile.TemporaryDirectory(prefix=prefix, dir=OUT)


def capture(argv, env=None):
    """run.py as a command: (exit status, standard output, standard error)."""
    p = subprocess.run([sys.executable, os.path.join(HERE, "run.py")] + argv, capture_output=True, text=True, env=env,
                       cwd=ROOT)
    return p.returncode, p.stdout, p.stderr


def harness():
    """The harness's modules, but for the checks themselves."""
    return [m for name, m in sorted(sys.modules.items())
            if name.startswith("winplay.") and not name.startswith("winplay.tests")]


def change(**values):
    """Numbers of the harness changed by name, in every module that has them; put_back() ends it."""
    for name, value in values.items():
        having = [m for m in harness() if hasattr(m, name)]
        assert having, "the harness has no %s" % name
        for m in having:
            setattr(m, name, value)


@contextlib.contextmanager
def put_back(*classes):
    """Whatever the block changes in the harness's modules and their classes, and in the stand-in classes given, is as before
    after it."""
    held = [(m, dict(vars(m))) for m in harness()]
    owners = {id(c): c for _, names in held for c in names.values()
              if isinstance(c, type) and c.__module__.startswith("winplay.")}
    held += [(c, dict(vars(c))) for c in list(owners.values()) + list(classes)]
    try:
        yield
    finally:
        for owner, names in held:
            for name in [n for n in vars(owner) if n not in names]:
                delattr(owner, name)
            for name, value in names.items():
                if vars(owner).get(name) is not value:
                    setattr(owner, name, value)
