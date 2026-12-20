#!/usr/bin/env python3
# port/play/drive_link.py: port/link.py's run with port/play/drive.py beside
# it. run.py --drive starts this in link.py's place: it loads link.py
# unchanged as a module, has its sampler call the driver after each sample
# (with the sample's watched values and script threads) and runs link.py's
# own main with the words left once its own are taken out. The driver is
# loaded again when its file changes, keeping what it knows, so a driver
# put right reaches a run that is going. Python 3, standard library only.
#
#   drive_link.py --drive-link PATH --drive-script FILE --drive-log FILE
#                 [--drive-held FILE] [--drive-opt NAME=VALUE ...] LINK.PY WORDS...

import importlib.util
import os
import re
import sys
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
OWN = ("--drive-link", "--drive-script", "--drive-log", "--drive-held", "--drive-opt")
# the runtime's line for a gamepad step it has made (port/runtime/gamepad_script.c): its script line
MADE_RE = re.compile(rb"gamepad script: [0-9.]+ s \(line (\d+)")


def split_words(argv):
    """(this wrapper's options, link.py's words): each of OWN takes the next word (or NAME=VALUE after an
    equals sign); --drive-opt may come again."""
    own, rest, i = {"--drive-opt": []}, [], 0
    while i < len(argv):
        w = argv[i]
        name, eq, value = w.partition("=")
        if name in OWN:
            if not eq:
                if i + 1 >= len(argv):
                    raise SystemExit("drive_link.py: %s takes a value" % name)
                value = argv[i + 1]
                i += 1
            if name == "--drive-opt":
                own[name].append(value)
            else:
                own[name] = value
        else:
            rest.append(w)
        i += 1
    for name in ("--drive-link", "--drive-script", "--drive-log"):
        if name not in own:
            raise SystemExit("drive_link.py: %s is needed" % name)
    return own, rest


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


class Beside:
    """The driver beside the sampler: made at the first sample, made again (with the old one's state) when
    drive.py's file changes."""

    def __init__(self, own, log):
        self.own, self.log = own, log
        self.path = os.path.join(HERE, "drive.py")
        self.mtime, self.driver = None, None
        held = own.get("--drive-held")
        self.held = open(held).read().split("\n")[:-1] if held and os.path.exists(held) else []

    def send(self, lines):
        with open(self.own["--drive-script"], "a") as f:
            f.write("".join(l + "\n" for l in lines))

    def script(self):
        try:
            with open(self.own["--drive-script"]) as f:
                return f.read()
        except OSError:
            return ""

    def get(self):
        try:
            mtime = os.stat(self.path).st_mtime
        except OSError:
            return self.driver
        if mtime != self.mtime:
            self.mtime = mtime
            try:
                mod = load("play_drive", self.path)
                new = mod.Driver(self.send, self.script, self.log.write,
                                 self.driver.held if self.driver else self.held,
                                 mod.parse_opts(self.own["--drive-opt"]))
                if self.driver is not None:
                    new.s, new.sent = self.driver.s, self.driver.sent
                self.log.write("drive_link: drive.py %s\n" % ("loaded again" if self.driver else "loaded"))
                self.driver = new
            except Exception:
                self.log.write("drive_link: drive.py did not load:\n" + traceback.format_exc())
        return self.driver


def main(argv=None):
    own, rest = split_words(sys.argv[1:] if argv is None else argv)
    log = open(own["--drive-log"], "a", buffering=1)
    link = load("link", own["--drive-link"])
    beside = Beside(own, log)
    take = link.Sampler.take
    failures = [0]
    # the run's standard error as link.py reads it (its StreamLines): the runtime's line for each gamepad
    # step it makes names the script's line, so the driver knows how far the followed script has been made
    streams, made = [], {"line": None, "seen": {}}
    init = link.StreamLines.__init__

    def init_and_keep(self, stream, t0, keep=None):
        init(self, stream, t0, keep)
        streams.append(self)

    link.StreamLines.__init__ = init_and_keep

    def take_and_drive(self, pid, seconds, may_stop):
        take(self, pid, seconds, may_stop)
        try:
            driver = beside.get()
            if driver is None or not self.watched:
                return
            for st in streams:
                n = len(st.chunks)
                for chunk in st.chunks[made["seen"].get(id(st), 0):n]:
                    m = MADE_RE.search(chunk)
                    if m:
                        made["line"] = max(made["line"] or 0, int(m.group(1)))
                made["seen"][id(st)] = n
            driver.made_line = made["line"]
            reads = dict((w[0], v) for w, v in zip(self.watches, self.watched[-1][1]))
            scripts = self.samples[-1][2] if self.samples else None
            driver.sample(seconds, scripts[0] if scripts else None, reads, scripts)
        except Exception:
            # the first five failures whole, then one in a hundred (a run goes on whatever the driver does)
            failures[0] += 1
            if failures[0] <= 5 or failures[0] % 100 == 0:
                log.write("drive_link: the driver failed at %.1f s (%d so far):\n%s" % (
                    seconds, failures[0], traceback.format_exc()))

    link.Sampler.take = take_and_drive
    sys.argv = [own["--drive-link"]] + rest
    return link.main()


if __name__ == "__main__":
    sys.exit(main())
