#!/usr/bin/env python3
"""port/checks/menus_runner.py: port/menus/run.py for one group of menu paths, with both checkers in the game's build and a
folder for their reports. menus.py names it to port/menus/suite.py, which calls it in that file's place; what follows it is
port/menus/run.py's own."""

import os
import sys
from pathlib import Path

sys.dont_write_bytecode = True
CHECKS = Path(__file__).resolve().parent
if str(CHECKS) not in sys.path:
    sys.path.append(str(CHECKS))
import run as checks  # noqa: E402

RUNNER = checks.ROOT / "port" / "menus" / "run.py"
FOLDER = checks.OUT / "menus"           # the reports of a group: in the folder with its first path's name


def main():
    words = sys.argv[1:]
    found = checks.settings(address=True, undefined=checks.UNDEFINED_DEFAULT)
    folder = FOLDER / words[0]
    folder.mkdir(parents=True, exist_ok=True)
    # (a Vulkan driver that draws on the processor needs a second a frame with the checkers, and the addresses they need)
    more = ["--graphics", "software"] + ["--link-arg=" + word for word in found["link_args"]]
    more += ["--env=%s=%s:log_path=%s" % (name, value, folder / "log") for name, value in sorted(found["run"].items())]
    os.environ[checks.OVERRIDE_SETTING] = found["override"]
    # (this process becomes the runner, so that the set's signals reach it)
    os.execv(sys.executable, [sys.executable, str(RUNNER)] + words + ["--play-arg=" + word for word in more])


if __name__ == "__main__":
    main()
