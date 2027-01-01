"""update.cmd, which fetches a newer build when a player starts it: its whole work under Wine. curl, tar and certutil are
made up (stand_in_tools.c), and so are the builds and GitHub's list of them. Start at check_update."""

import concurrent.futures
import contextlib
import hashlib
import io
import json
import re
import shutil
import subprocess
import zipfile

from first_start_tests.windows import windows_path
from linker.common import load_file
from test_discs import make_folder

from .common import COMMIT, ROOT, first, maker, marks, windows_programs

PAGE = maker.SOURCE + "/releases"
API = "https://api.github.com/repos/kirklandsig/halo2-decompiled/releases"
LIST = API + "?per_page=100"
WORK = "halo2-port-update"
OLDER, OWN, NEWEST = ("port-test-windows-2026-01-" + day for day in ("08", "09", "09b"))
UNTOUCHED, FINISHED = "Nothing was changed.", "Done: this folder has %s now." % NEWEST
PUT_BACK, NOT_ALL_BACK = "The build from before is back. Nothing else was changed.", "Not all old files could be put back."
STOPPED = 9         # the status of a start that the test stops in the middle
NEVER_STOPPED = 1000            # more moves than a start makes
CURL_CUT_SHORT, CURL_CANNOT_WRITE = 18, 23          # curl's own statuses
STARTS_AT_ONCE = 8
# what a player may have in the folder: none of it is in a ZIP file
PLAYERS = {"drives/u/00000001/profile": b"mine", "drives/settings.txt": b"HALO2_PORT_WIDESCREEN = 1", "maps/a.map": b"a map",
           "game files/maps/a.map": b"an image's", "game files/copied-from.txt": b"my disc.iso", "content/pack/b.map": b"a pack", "my disc.iso": b"an image", "log.txt": b"the last game", "settings.txt": b"mine too",
           "avcodec-61.dll": b"an older build's"}


# ---- the builds and GitHub's list ----

def build_files(name):
    """The files of a made-up build, each with its name in it, as the folder maker makes them."""
    files = maker.windows_files(windows_programs(), b"list\r\n", COMMIT, "a command")
    return {file: data + b"rem %s\r\n" % name.encode() for file, (data, _) in files.items()}


def zip_file(files, folder="halo2-port-windows/"):
    """A ZIP file with these files in one folder, stored as they are."""
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
        for name, data in files.items():
            z.writestr(folder + name, data)
    return out.getvalue()


def release(tag, commit, files, documented=False):
    """A release as GitHub's API describes one, from {name: bytes}. The API's documentation shows the values of a file in
    another order than its answers have; documented: that order."""
    def asset(number, name, data):
        link = {"browser_download_url": "%s/download/%s/%s" % (PAGE, tag, name)}
        rest = {"id": number, "name": name, "label": None, "uploader": {"login": "nobody", "url": "https://api.github.com/users/nobody"},
                "content_type": "application/zip", "state": "uploaded", "size": len(data),
                "digest": "sha256:" + hashlib.sha256(data).hexdigest(), "download_count": 3}
        first_line = {"url": "%s/assets/%d" % (API, number)}
        return {**first_line, **link, **rest} if documented else {**first_line, **rest, **link}
    return {"url": API + "/7", "html_url": PAGE + "/tag/" + tag, "target_commitish": commit,
            "name": "A test build: \"%s\" & more" % tag, "draft": False, "prerelease": True,
            "assets": [asset(number, *file) for number, file in enumerate(files.items(), 1)],
            "body": "What is new: \"size\": 5, 100% \u00e9\r\n" + "a long page " * 2000}


def releases(newest, documented=False):
    """GitHub's list. The newest Windows build is neither its first nor its only one, and OWN is the build in the folder: its
    source is this checkout's commit, which the folder maker writes into version.txt."""
    return [release("port-test-android-2026-01-10", "a" * 40, {"app.apk": b"app", "app.zip": b"app"}, documented),
            release(OLDER, "b" * 40, {"halo2-port-windows.zip": b"older"}, documented),
            release(NEWEST, "c" * 40, {"ffmpeg-1.tar.xz": b"source", "new.zip": newest}, documented),
            release(OWN, maker.Commit().name, {"halo2-port-windows.zip": b"own"}, documented)]


def newest_file(listed):
    """What GitHub's list says of the newest build's ZIP file"""
    newest, = (one for one in listed if one["html_url"].endswith("/" + NEWEST))
    return next(file for file in newest["assets"] if file["name"] == "new.zip")


# ---- a player's folder and its starts ----

def build_tools(out):
    """(the stand-in program, Wine's command, the folder of Wine's 32-bit programs), or (None, why not, None)"""
    pc_check = load_file(ROOT / "port" / "runtime" / "pc_check.py", "port_pc_check")
    try:
        builder = pc_check.Builder("msvcrt", out)
    except RuntimeError as e:
        return None, str(e), None
    wine, why_not = builder.probe.wine_ready()
    if not wine:
        return None, why_not, None
    tests = builder.runtime_tests
    names = (*tests.WINDOWS_HOST_LAYER, tests.WINDOWS_START, tests.WINDOWS_START_LIBRARY["msvcrt"])
    objects = [builder.compile("port/runtime/" + name) for name in names]
    objects.append(builder.compile("port/link/folder_tests/stand_in_tools.c", ["-I."]))
    builder.libraries = builder.import_libraries(objects)
    return builder.link("tools.exe", objects), wine, builder.dll_dir


class Updater:
    """Starts update.cmd in made-up folders. windows is the folder that it takes for Windows's own, with the stand-ins in it;
    old and new are the files of the two builds, and zip is the new one's ZIP file. stop is a batch file that check_stops has
    update.cmd call before each move. It counts PORT_TEST_MOVES down and ends the run with STOPPED when it goes below zero."""

    def __init__(self, tool, wine, programs):
        self.wine, self.base = wine, first.OUT / "cases"
        self.tool, self.tool_path = tool.read_bytes(), windows_path(tool)
        self.windows = self.base / "windows"
        system = self.windows / "System32"
        system.mkdir(parents=True)
        for name in ("curl.exe", "tar.exe", "certutil.exe"):
            shutil.copyfile(tool, system / name)
        for name in ("findstr.exe", "cmd.exe"):         # (Wine's cmd looks for itself here)
            shutil.copyfile("%s/%s" % (programs, name), system / name)
        self.stop = self.base / "stop.cmd"
        self.stop.write_bytes(b"@set /a PORT_TEST_MOVES-=1\r\n@if %%PORT_TEST_MOVES%% lss 0 exit %d\r\n" % STOPPED)
        self.old, self.new = build_files("old"), build_files("new")
        self.new.update({"update.cmd": b"echo WRONG: a line of the new file has run\r\n" * 300, "a new file.txt": b"new"})
        self.zip = zip_file(self.new)

    def server(self, name, listed, files):
        """The folder that the made-up curl fetches from. listed: GitHub's list, or None where there is no way to it"""
        folder = make_folder(self.base / name / "server", files)
        if listed is not None:
            (folder / "releases.json").write_text(json.dumps(listed, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        return folder

    def folder(self, name, files):
        """A player's folder, under a name that a careless script trips over"""
        return make_folder(self.base / name / "halo2 (new) & \u00e9 \u0414 ^ ! x", {**files, **PLAYERS})

    def start(self, folder, reply="yes", windows=None, **settings):
        """(the status, the text window's words) of one start in this folder. The server is the one beside it"""
        lines = ["@echo off", "set SystemRoot=" + windows_path(windows or self.windows),
                 "set PORT_TEST_SERVER=" + windows_path(folder.parent / "server"), "set PORT_TEST_STOP=" + windows_path(self.stop)] + \
            ["set %s=%s" % pair for pair in settings.items()] + ["update.cmd"]
        batch = folder.parent / "start.bat"
        batch.write_bytes("".join(line + "\r\n" for line in lines).encode("ascii"))
        q = subprocess.run([self.wine, "cmd", "/c", windows_path(batch)], cwd=str(folder), env=first.test_settings.fresh(windows=True),
                           input=(reply + "\r\n" if reply else "").encode(), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=900)
        return q.returncode, q.stdout.replace(b"\r", b"").decode("utf-8", "replace")

    @contextlib.contextmanager
    def beside(self, folder, *command):
        """Another program that runs in the folder. It says a line when it is there, and ends with its input"""
        with subprocess.Popen([self.wine, *command], cwd=str(folder), env=first.test_settings.fresh(windows=True),
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as program:
            program.stdout.readline()
            try:
                yield
            finally:
                program.stdin.close()


def updated(player, folder):
    """whether the folder has the new build and all that is the player's, and nothing else"""
    return first.listing(folder) == {**player.new, **PLAYERS}


# ---- the checks ----

def check_text(check):
    """What can be read in the file itself: where it goes, which programs it starts, and that each mark is used."""
    text = (ROOT / "port" / "runtime" / "windows" / "update.cmd").read_text(encoding="ascii")
    commands = [line for line in text.splitlines() if not line.lstrip().startswith(("rem ", "echo "))]
    code = "\n".join(commands)
    gone_to, there = marks(text)
    check("update.cmd: plain letters, and every mark is gone to", gone_to == there, gone_to ^ there)
    check("update.cmd: two addresses, both of this project", set(re.findall(r"\w+://[^\"]+", code)) == {PAGE, LIST},
          re.findall(r"\w+://[^\"]+", code))
    check("update.cmd: no programs but Windows's four, and its clock", set(re.findall(r"(\w+)\.exe [-/]", code)) ==
          {"curl", "findstr", "certutil", "tar", "timeout"} and "powershell" not in text.lower())
    check("update.cmd: https alone", code.count("curl.exe ") == code.count('--proto "=https"') == 2)


def check_answers(player, check):
    """What a start says and leaves with each answer of GitHub's and of the player's."""
    old, listed = player.old, releases(player.zip)
    files = {"new.zip": player.zip}
    own, without_own = ([one for one in listed if not one["html_url"].endswith("/" + tag)] for tag in (NEWEST, OWN))
    not_listed = {**old, "version.txt": b"Halo 2 (native port)\r\nSource: not known\r\n"}
    asked = [OWN, NEWEST, PAGE + "/tag/" + NEWEST, "Type yes"]

    def case(name, listed, words, build=old, files=files, reply="yes", changed=False, left_over=None, **settings):
        """One start: it says these words, and the folder has the new build after it or is as it was. left_over: files that
        an earlier start left, which go away"""
        folder, server = player.folder(name, {**build, **(left_over or {})}), player.server(name, listed, files)
        status, screen = player.start(folder, reply, **settings)
        right = updated(player, folder) if changed else first.listing(folder) == {**build, **PLAYERS}
        said = [FINISHED] if changed else [] if "RECOMPLAUNCHER" in settings else [UNTOUCHED]
        requests = (server / "requests.txt").read_text().splitlines() if (server / "requests.txt").exists() else []
        links = [line.split(" ")[-1] for line in requests]
        allowed = [LIST, "%s/download/%s/new.zip" % (PAGE, NEWEST)]
        check("update.cmd: " + name, right and status == (0 if changed or "RECOMPLAUNCHER" in settings else 1) and
              all(word in screen for word in words + said) and "WRONG" not in screen and links == allowed[:len(links)],
              status, sorted(first.listing(folder)), links, screen)
        return screen, links

    wrong_sum = releases(player.zip[:-1] + b"x")
    no_sum, wrong_size = (releases(player.zip) for _ in range(2))
    newest_file(no_sum)["digest"] = None
    newest_file(wrong_size)["size"] += 1
    broken, other, deep = b"no ZIP file", zip_file({"other.exe": b""}), zip_file({**player.new, "more/a.txt": b""})
    not_fetched, damaged = "could not be reached", "could not be unpacked"
    cases = [
        ("a newer build is taken", listed, asked, dict(changed=True)),
        ("the values in the order of GitHub's documentation", releases(player.zip, documented=True), asked, dict(changed=True)),
        ("a folder whose build is not on the page", listed, ["a build that is not on that page (its source: not known)", NEWEST],
         dict(build=not_listed, changed=True)),
        ("a folder whose build was taken off the page", without_own,
         ["a build that is not on that page (its source: " + maker.Commit().name[:10], NEWEST], dict(reply="no")),
        ("the newest is here already", own, ["You have the newest build, " + OWN], {}),
        ("the answer no", listed, asked, dict(reply="no")),
        ("the answer y", listed, asked, dict(reply="y")),
        ("no answer", listed, asked, dict(reply="")),
        ("no way to GitHub", None, [not_fetched], {}),
        ("a list with no Windows build", listed[:1], ["no Windows build that this file can read", PAGE], {}),
        ("a list that states no SHA-256", no_sum, ["no Windows build that this file can read", PAGE], {}),
        ("a connection that breaks off", listed, [not_fetched], dict(PORT_TEST_BROKEN_OFF=CURL_CUT_SHORT)),
        ("a disk that is full", listed, ["The disk may be full"], dict(PORT_TEST_BROKEN_OFF=CURL_CANNOT_WRITE)),
        ("another SHA-256", wrong_sum, ["is not the one that GitHub's list describes"], {}),
        ("another size", wrong_size, ["is not the one that GitHub's list describes"], {}),
        ("a broken ZIP file", releases(broken), [damaged], dict(files={"new.zip": broken})),
        ("a ZIP file without the game", releases(other), ["is not among the unpacked files"], dict(files={"new.zip": other})),
        ("a ZIP file with folders", releases(deep), ["has folders in it"], dict(files={"new.zip": deep})),
        ("a file in place of the whole folder", listed, ["Unpack the whole ZIP"], dict(build={"update.cmd": old["update.cmd"]})),
        ("what a broken download left", listed, asked, dict(reply="no", left_over={WORK + "/new.zip": b"half", WORK + "/new/play.cmd": b""})),
        ("a folder that may be RecompLauncher's", listed, ["If RecompLauncher installed this folder, answer no"] + asked,
         dict(reply="no", build={**old, "game/maps/a.map": b"a map"})),
        ("RecompLauncher", listed, ["RecompLauncher installed this game and does its updates"], dict(RECOMPLAUNCHER=1))]
    with concurrent.futures.ThreadPoolExecutor(STARTS_AT_ONCE) as pool:
        left = dict(zip([one[0] for one in cases], pool.map(lambda one: case(*one[:3], **one[3]), cases)))
    fetched = [name for name, (_, links) in left.items() if len(links) == 2]
    check("update.cmd: nothing is fetched without a yes", not {"the answer no", "the answer y", "no answer", "the newest is here already"} &
          set(fetched) and "a newer build is taken" in fetched and not left["RecompLauncher"][1], fetched)


def check_held(player, check):
    """A start beside a running game or another program that holds a file, one that may not write into the folder, and one on
    a Windows without tar.exe."""
    older_windows = player.base / "older windows"
    shutil.copytree(player.windows, older_windows, ignore=shutil.ignore_patterns("tar.exe"))
    server = player.server("held", releases(player.zip), {"new.zip": player.zip})
    for name, words, command, more, mode, windows in (
            ("a game that runs", "halo2-port.exe still runs", ["halo2-port.exe"], {"halo2-port.exe": player.tool}, 0o755, None),
            ("a settings window that is open", "halo2-settings.exe still runs", ["halo2-settings.exe"], {"halo2-settings.exe": player.tool},
             0o755, None),
            ("a file that another program holds", "A file could not be replaced", [player.tool_path, "play.cmd"], {}, 0o755, None),
            ("another update in the folder", "another update runs in it", [player.tool_path, WORK + "/new.zip"],
             {WORK + "/new.zip": b"half"}, 0o755, None),
            ("a folder that nobody may write to", "This folder cannot be written to", None, {}, 0o555, None),
            ("an older Windows", "This Windows lacks tar.exe", None, {}, 0o755, older_windows)):
        files = {**player.old, **more}
        folder = player.folder(name, files)
        shutil.copytree(server, folder.parent / "server")
        folder.chmod(mode)
        with player.beside(folder, *command) if command else contextlib.nullcontext():
            status, screen = player.start(folder, windows=windows)
        folder.chmod(0o755)
        check("update.cmd: " + name, status == 1 and words in screen and UNTOUCHED in screen and
              first.listing(folder) == {**files, **PLAYERS}, status, sorted(first.listing(folder)), screen)


def check_stops(player, check):
    """An update that is stopped in the middle, as by a power cut: before each file that it moves. No game can start from a
    mixture then, and the next start puts the old build back; one that is stopped itself leaves that to the one after it.
    Before the last move, update.cmd's own, the new build is complete, and it stays."""
    move = b"move /y "
    text = player.old["update.cmd"]
    old = {**player.old, "update.cmd": text.replace(move, b'call "%PORT_TEST_STOP%" & ' + move)}
    server = player.server("stops", releases(player.zip), {"new.zip": player.zip})
    # each file leaves and its new one comes, but for one that is new and for update.cmd, which is replaced at once
    moves = sum(2 if name in old else 1 for name in player.new) - 1
    whole = {**player.new, "update.cmd": old["update.cmd"], **PLAYERS}

    def stopped(name, count):
        """Return the folder and exit status after a start that stops before this move, numbered from 0."""
        folder = player.folder(name, old)
        shutil.copytree(server, folder.parent / "server")
        return folder, player.start(folder, PORT_TEST_MOVES=count)[0]

    def back(count):
        """What is wrong after a stop at this move, or None"""
        folder, status = stopped("stop %d" % count, count)
        there = {name: data for name, data in first.listing(folder).items() if not name.startswith(WORK)}
        complete = there == whole
        if status != STOPPED or "halo2-port.exe" in there and not complete and there != {**old, **PLAYERS}:
            return count, status, sorted(there)
        status, screen = player.start(folder, "no", PORT_TEST_MOVES=NEVER_STOPPED)
        right = first.listing(folder) == (whole if complete else {**old, **PLAYERS})
        said = (UNTOUCHED if count == 0 or complete else PUT_BACK) in screen
        return None if right and said and complete == (count == moves - 1) else (count, status, screen)

    def back_again(count):
        """Return details of a failed recovery check, or None if it passes.
        Stop the update halfway through. Stop the next run before recovery move count, starting at zero.
        The game must stay unavailable until a third run restores the old build."""
        folder, _ = stopped("stop twice %d" % count, moves // 2)
        status = player.start(folder, "no", PORT_TEST_MOVES=count)[0]
        runnable = (folder / "halo2-port.exe").exists()
        player.start(folder, "no", PORT_TEST_MOVES=NEVER_STOPPED)
        right = first.listing(folder) == {**old, **PLAYERS}
        return None if right and status == STOPPED and not runnable else (count, status, runnable, sorted(first.listing(folder)))

    with concurrent.futures.ThreadPoolExecutor(STARTS_AT_ONCE) as pool:
        wrong = [one for one in pool.map(back, range(moves)) if one]
        # (most files take two moves, out and in, so after half of all moves about a quarter of that number have to go back)
        wrong_again = [one for one in pool.map(back_again, range(moves // 4)) if one]
    check("update.cmd: stopped before each of its moves", text.count(move) == 2 and not wrong, wrong)
    check("update.cmd: stopped once more while the old files go back", not wrong_again, wrong_again)
    folder, _ = stopped("stop and hold", moves - 2)          # halo2-port.exe and update.cmd still have to come
    with player.beside(folder, player.tool_path, "a new file.txt"):
        status, screen = player.start(folder, "no", PORT_TEST_MOVES=NEVER_STOPPED)
    runnable, (_, later) = (folder / "halo2-port.exe").exists(), player.start(folder, "no", PORT_TEST_MOVES=NEVER_STOPPED)
    check("update.cmd: stopped, and another program holds a file that came new", status == 1 and NOT_ALL_BACK in screen and
          not runnable and PUT_BACK in later and first.listing(folder) == {**old, **PLAYERS}, screen, later, sorted(first.listing(folder)))
    folder, status = stopped("not stopped", moves)
    check("update.cmd: these are all its moves", status == 0 and updated(player, folder), status, sorted(first.listing(folder)))


def check_update(check):
    check_text(check)
    tool, wine, programs = build_tools(first.OUT / "tools")
    if tool is None:
        return "its starts skipped (%s)" % wine
    player = Updater(tool, wine, programs)
    for part in (check_answers, check_held, check_stops):
        part(player, check)
    return ""
