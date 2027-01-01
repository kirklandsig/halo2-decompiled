"""port/winplay/tests/support.py: the list of checks for test.py and the helpers the checks share to create scratch
folders, run the harness and temporarily replace its module and class attributes.
Start with @check, which registers a function when test.py imports its module."""

import contextlib
import os
import subprocess
import sys
import tempfile

import run  # noqa: F401  (load the modules of port/winplay/run.py for harness())
from winplay.paths import HERE, OUT, ROOT

CHECKS = []


def check(fn):
    """Add FN to the checks that test.py runs, and return it. FN passes when it returns.
    If FN returns a truthy value, test.py prints it after the function's name. An exception fails it, and Skip skips it."""
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    """Raise to skip a check when its prerequisites are unavailable."""


def scratch_folder(prefix="test-"):
    """A folder for one check, gone after it: under build/, never the system's temporary folder."""
    os.makedirs(OUT, exist_ok=True)
    return tempfile.TemporaryDirectory(prefix=prefix, dir=OUT, ignore_cleanup_errors=True)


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
    """Replace each named attribute in every loaded harness module that defines it. Use inside put_back()."""
    for name, value in values.items():
        having = [m for m in harness() if hasattr(m, name)]
        assert having, "the harness has no %s" % name
        for m in having:
            setattr(m, name, value)


@contextlib.contextmanager
def put_back(*classes):
    """Restore the attributes of loaded harness modules, their classes and the supplied stand-in classes on exit.
    The snapshots are shallow. Changes inside mutable objects persist."""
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
                if name not in vars(owner) or vars(owner)[name] is not value:
                    setattr(owner, name, value)
