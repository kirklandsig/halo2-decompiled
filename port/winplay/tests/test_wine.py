"""port/winplay/tests/test_wine.py: checks of the harness's own Wine prefix (which folder may be one, where it is, how it is
deleted), of the base for the game's network ports, and of the player's executable given with --xbe or --xbe-beside."""

import json
import os
from unittest import mock

from winplay import drives, run_summary, wine
from winplay.paths import ROOT
from winplay.tests.support import capture, check
from winplay.tests.stage import Stage


@check
def prefix_refused():
    """The harness's Wine prefix is outside the checkout (a prefix links a drive to the whole disk) and is its own: a folder
    inside the checkout, Wine's default prefix, the home folder and a folder with things in it that the harness did not mark
    are refused before anything runs. A folder not there yet, an empty one and a marked one are its own."""
    with Stage() as stage:
        foreign = foreign_prefix(stage)
        inside = (os.path.join(ROOT, "build", "winplay", "prefix"), os.path.join(ROOT, "port", "prefix"), ROOT)
        others = (os.path.expanduser("~/.wine"), os.path.expanduser("~"), foreign)
        for bad in inside + others:
            assert wine.prefix_problem(bad), bad
            argv = stage.argv("--no-data")
            argv[argv.index("--prefix") + 1] = bad
            status, out, err = capture(argv, stage.env())
            assert status != 0 and "Wine prefix" in err, (bad, err)
            assert ("outside the checkout" in err) == (bad in inside), (bad, err)
        assert not os.path.exists(stage.calls) and not os.path.exists(stage.seen), "something ran"
        assert sorted(os.listdir(foreign)) == ["drive_c", "system.reg"], "a refused folder was written to"
        # (a work tree's main checkout counts as the checkout too)
        tree, main = os.path.join(stage.dir, "tree"), os.path.join(stage.dir, "main")
        os.makedirs(tree)
        with open(os.path.join(tree, ".git"), "w") as f:
            f.write("gitdir: %s\n" % os.path.join(main, ".git", "worktrees", "tree"))
        assert wine.checkout_folders(tree) == [os.path.realpath(tree), os.path.realpath(main)]
        assert wine.prefix_problem(os.path.join(main, "build", "prefix"), tree)

        assert wine.prefix_problem(stage.prefix) is None
        os.makedirs(stage.prefix)
        assert wine.prefix_problem(stage.prefix) is None
        wine.mark_prefix(stage.prefix)
        os.makedirs(os.path.join(stage.prefix, "drive_c"))
        assert wine.prefix_problem(stage.prefix) is None
    return "%d refused" % len(inside + others)


def foreign_prefix(stage):
    """A prefix that the harness did not make."""
    path = os.path.join(stage.prefix_home, "someone-elses")
    os.makedirs(os.path.join(path, "drive_c"))
    open(os.path.join(path, "system.reg"), "w").close()
    return path


@check
def prefix_default():
    """The prefix is the setting's folder, or one in the user's cache folder, never in the checkout; and Wine's environment
    has it, no display, and no menu entries made."""
    home, given = os.path.expanduser("~"), "/a/folder/of/the/setting"
    with mock.patch.dict(os.environ):
        os.environ.pop(wine.PREFIX_SETTING, None)
        os.environ["XDG_CACHE_HOME"] = "/a/cache"
        assert wine.default_prefix() == "/a/cache/halo2-port-winplay/prefix", wine.default_prefix()
        del os.environ["XDG_CACHE_HOME"]
        usual = wine.default_prefix()
        assert usual.startswith(home + os.sep) and \
            not (os.path.realpath(usual) + os.sep).startswith(os.path.realpath(ROOT) + os.sep), usual
        os.environ[wine.PREFIX_SETTING] = given
        assert wine.default_prefix() == given
        os.environ.update(DISPLAY=":99", WAYLAND_DISPLAY="wayland-99")
        env = wine.wine_environment(given)
    assert env["WINEPREFIX"] == given and "DISPLAY" not in env and "WAYLAND_DISPLAY" not in env, env
    assert "winemenubuilder.exe=d" in env["WINEDLLOVERRIDES"], env["WINEDLLOVERRIDES"]


@check
def prefix_deleted():
    """Only a marked prefix is deleted, and never while a Wine server runs in it: also one whose socket is in the user's run
    folder, where some systems' Wine keeps it."""
    with Stage() as stage:
        def delete(prefix):
            return capture(["--prefix", prefix, "--delete-prefix"], stage.env())
        foreign = foreign_prefix(stage)
        done, why = wine.delete_prefix(foreign)
        status, _, err = delete(foreign)
        assert not done and status != 0 and "the prefix is kept" in err and os.path.isdir(os.path.join(foreign, "drive_c")), (why, err)

        os.makedirs(os.path.join(stage.prefix, "drive_c"))
        wine.mark_prefix(stage.prefix)
        folders = wine.server_folders(stage.prefix)
        assert len(folders) >= 2 and all(os.path.basename(f).startswith("server-") for f in folders)
        assert not wine.server_running(stage.prefix)
        run = os.path.join(stage.prefix_home, "run")
        there = os.path.join(run, "wine", os.path.basename(folders[0]))
        os.makedirs(there)
        open(os.path.join(there, "socket"), "w").close()
        with mock.patch.dict(os.environ, XDG_RUNTIME_DIR=run):
            assert wine.server_running(stage.prefix)
            done, why = wine.delete_prefix(stage.prefix, wait=0)
        assert not done and "server" in why and os.path.isdir(stage.prefix), why

        status, out, err = delete(stage.prefix)
        assert status == 0 and "is deleted" in out and not os.path.exists(stage.prefix), out + err
        status, out, err = delete(stage.prefix)
        assert status == 0 and "no Wine prefix to delete" in out, out + err
        assert not os.path.exists(stage.seen), "Wine was started"


@check
def port_base_of_its_own():
    """The base chosen for the game's network ports is one of the harness's own, and a base is passed over while another
    program holds one of its ports."""
    import socket
    base = wine.port_base()
    assert wine.PORT_BASE_FIRST <= base < wine.PORT_BASE_FIRST + wine.PORT_BASE_STEP * wine.PORT_BASE_COUNT, base
    held = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        held.bind(("", base + wine.PORT_NUMBERS[3]))
        assert wine.port_base() != base
    finally:
        held.close()
    return "a base with one of its ports held is passed over"


def players_executable(stage):
    """Write a made-up executable of the player's, whose name no report may have, and return its path."""
    path = os.path.join(stage.dir, "players-own-program.bin")
    with open(path, "wb") as f:
        f.write(b"not an executable: a file of port/winplay/test.py's own\n")
    return path


@check
def player_executable():
    """--xbe (or HALO2_PORT_XBE): the player's own executable reaches the run spelled for Wine's Z: drive, is found unchanged
    after it, and is never named in a report; the loader's line when it found no start-up values is read.
    The stand-in for Wine writes that line in its mode "no-values"."""
    path = os.path.join(ROOT, "port", "library", "startup.c")
    loader_compared = False
    if os.path.isfile(path):
        with open(path) as f:
            text = f.read()
        assert run_summary.LOADER_MISSING_TEXT in text and 'getenv("%s")' % wine.LOADER_SETTING in text, \
            "port/library/startup.c no longer writes the line or reads the setting the harness knows"
        loader_compared = True
    with Stage() as stage:
        xbe = players_executable(stage)
        status, out, err = capture(stage.argv("--dry-run", "--no-data", "--xbe", xbe), stage.env())
        assert status == 0, err
        assert "%s=(the player's executable)" % wine.LOADER_SETTING in out and "players-own-program" not in out, out
        status, out, err = capture(stage.argv("--no-data", "--xbe", xbe, "--name", "with"), stage.env())
        assert status == 0, err + out
        seen = stage.seen_runs()[-1]["env"]
        assert seen[wine.LOADER_SETTING] == "Z:" + xbe, seen.get(wine.LOADER_SETTING)
        written, text = stage.report("with"), stage.text("with")
        assert written["settings"]["xbe"] is True and written["summary"]["start-up values"] == "asked for"
        assert written["summary"]["executable"] == {"unchanged": True}
        assert "the player's executable: not changed by the run" in text
        assert "the player's executable was named and the port's loader did not say it found none" in text
        assert "players-own-program" not in text + json.dumps(written) + out, "the executable is named in the report"
        # the setting from the caller's environment, as the data folder's is
        status, out, err = capture(stage.argv("--no-data", "--name", "env"),
                                   dict(stage.env("no-values"), HALO2_PORT_XBE=xbe))
        assert status == 0, err + out
        assert stage.seen_runs()[-1]["env"][wine.LOADER_SETTING] == "Z:" + xbe
        written, text = stage.report("env"), stage.text("env")
        assert written["summary"]["start-up values"] == "not found", written["summary"]["start-up values"]
        assert "start-up values: NOT loaded" in text and "the player's executable was named" in text
        # a layer's line that names the file: the report does not
        assert "port example: could not read (the player's executable)" in text, text
        assert "players-own-program" not in text + json.dumps(written), "the executable is named in the report"
        # without it: nothing passed, and the loader's line still read
        status, out, err = capture(stage.argv("--no-data", "--name", "without"), stage.env("no-values"))
        assert status == 0, err + out
        assert wine.LOADER_SETTING not in stage.seen_runs()[-1]["env"]
        written, text = stage.report("without"), stage.text("without")
        assert written["settings"]["xbe"] is False and "executable" not in written["summary"]
        assert "start-up values: NOT loaded" in text and "name the player's executable with --xbe" in text
        status, out, err = capture(stage.argv("--no-data", "--name", "plain"), stage.env())
        assert status == 0 and stage.report("plain")["summary"]["start-up values"] == "not asked for"
        assert "start-up values" not in stage.text("plain")
        status, out, err = capture(stage.argv("--no-data", "--xbe", os.path.join(stage.dir, "none")), stage.env())
        assert status != 0 and "--xbe names no file" in err and "none" not in err, err
    return "4 runs, 1 dry run%s" % (
        ", the loader's own line" if loader_compared else " (port/library has no loader here: its line not compared)")


@check
def executable_beside_the_data():
    """--xbe-beside: the run's d: is a folder of two links, the data's maps folder and the executable under its own name; the
    loader's setting is not passed; the folder is gone after the run, the data and the executable are as they were, and no
    report names the executable."""
    with Stage() as stage:
        xbe = players_executable(stage)
        status, out, err = capture(stage.argv("--no-data", "--xbe", xbe, "--xbe-beside"), stage.env())
        assert status != 0 and "--xbe-beside needs the data" in err, err
        status, out, err = capture(stage.argv("--data", stage.data, "--xbe-beside"), stage.env())
        assert status != 0 and "--xbe-beside needs the data" in err, err
        assert not os.path.exists(stage.seen), "something ran"
        status, out, err = capture(stage.argv("--dry-run", "--data", stage.data, "--xbe", xbe, "--xbe-beside"),
                                   stage.env())
        assert status == 0 and wine.LOADER_SETTING + "=" not in out and "a folder of two links" in out, out + err
        assert "players-own-program" not in out, out
        for mode, values in (("limit", "asked for"), ("no-values", "not found")):
            name = "beside-" + mode
            status, out, err = capture(stage.argv("--data", stage.data, "--xbe", xbe, "--xbe-beside", "--trace-files",
                                                  "--name", name), stage.env(mode))
            assert status == 0, err + out
            seen = stage.seen_runs()[-1]
            side = os.path.join(stage.out, name, "side")
            assert wine.LOADER_SETTING not in seen["env"], "the executable was named to the run"
            assert seen["env"]["HALO2_PORT_DRIVE_D"] == "Z:" + side, seen["env"]["HALO2_PORT_DRIVE_D"]
            assert seen["d"] == {"maps": os.path.join(stage.data, "maps"), "players-own-program.bin": xbe}, seen["d"]
            assert not os.path.lexists(side), "the folder of links was left behind"
            assert os.path.isfile(xbe) and os.path.isfile(os.path.join(stage.data, "maps", "example_level.map"))
            report, text = stage.report(name), stage.text(name)
            assert report["settings"]["xbe_beside"] is True and report["summary"]["start-up values"] == values
            assert report["summary"]["executable"] == {"unchanged": True}
            assert report["summary"]["data"]["unchanged"] is True
            assert "the player's executable beside it" in text, text
            assert ("beside the data, not named, and the port's loader did not say" in text) == (mode == "limit")
            assert ("found none; the player's executable was beside the data, not named)" in text) == \
                (mode == "no-values")
            assert "players-own-program" not in text + json.dumps(report) + out, "the executable is named"
        # a kept side folder (a run stopped hard) goes with --clean; what its links point at stays
        side = os.path.join(stage.out, "beside-limit", "side")
        drives.make_side(side, stage.data, xbe)
        status, out, err = capture(["--out", stage.out, "--clean"], stage.env())
        assert status == 0 and not os.path.lexists(side), out + err
        assert os.path.isfile(xbe) and os.path.isfile(os.path.join(stage.data, "maps", "example_level.map"))
    return "2 runs, 1 dry run, 2 refusals"
