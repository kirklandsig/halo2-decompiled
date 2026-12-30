"""Check which test files the suites mention or the small runner discovers.
Exercise the runner on made-up tests.
"""

import ast
from pathlib import Path
import re
import subprocess
import sys

import pytest

PORT = Path(__file__).resolve().parents[1] / "port"


@pytest.fixture
def runner(monkeypatch):
    monkeypatch.syspath_prepend(str(PORT))
    import small_tests
    return small_tests


def test_help_before_discovery(runner, monkeypatch, capsys):
    monkeypatch.setattr(runner.test_settings, "own", lambda root: pytest.fail("help started the suite"))
    with pytest.raises(SystemExit) as exit_status:
        runner.main(["--help"])
    assert exit_status.value.code == 0
    assert runner.__doc__.strip() in capsys.readouterr().out


def script_inputs(script):
    """Yield test paths suggested by string literals, imports and build lists.

    The scan never runs the script. Even a string in an unused assignment
    can match, and a path computed at runtime can escape the scan.
    """
    folder = script.parent
    sources = {PORT / "android": PORT / "android/host", PORT / "speed/tests": PORT / "speed/host",
               PORT / "longrun": PORT / "longrun/host", PORT / "graphics/host": PORT / "graphics",
               PORT / "linker/tests": PORT / "linker/tests/sources"}.get(folder, folder)
    text = script.read_text()
    tree = ast.parse(text)
    for node in ast.walk(tree):
        if isinstance(node, ast.Constant) and isinstance(node.value, str):
            word = node.value
            if re.fullmatch(r"[\w/]+_test\.(c|cpp|py)", word):
                yield PORT.parent / word if word.startswith("port/") else sources / word
            elif word == "tests.test_actions":
                yield folder / "test_actions.py"  # python -m unittest
            elif folder.name in ("online", "sound") and re.fullmatch(r"\w+_test", word):
                # The sound bench and online build add the extension.
                extension = ".cpp" if "build_test.run_parts_test(" in text else ".c"
                yield sources / (word + extension)
        elif isinstance(node, (ast.Import, ast.ImportFrom)):
            names = [node.module] if isinstance(node, ast.ImportFrom) else [item.name for item in node.names]
            for name in names:
                if not name or not (name.startswith("test_") or name.endswith("_test")):
                    continue
                module = folder / (name + ".py")
                if not module.exists():
                    module = PORT / (name + ".py")
                # Importing a helper does not run its own tests under __main__.
                if module.is_file() and "__main__" not in module.read_text():
                    yield module

    if script in (PORT / "sound/test.py", PORT / "library/test.py"):
        # Both suites build NAME_test.cpp for each family. Sound links two
        # further objects into the processing test from a literal tuple.
        for node in tree.body:
            if isinstance(node, ast.Assign) and any(getattr(t, "id", "") == "FAMILIES" for t in node.targets):
                for name in ast.literal_eval(node.value):
                    yield folder / (name + "_test.cpp")
        for node in ast.walk(tree):
            if isinstance(node, ast.ListComp) and "_test.cpp" in ast.get_source_segment(text, node.elt):
                for loop in node.generators:
                    if isinstance(loop.iter, ast.Tuple):
                        for name in ast.literal_eval(loop.iter):
                            yield folder / (name + "_test.cpp")


def suite_files(runner):
    """Return absolute paths to documented scripts and apparent suite inputs.

    Scan Python runners and their helpers, the Android test script and
    winplay's registered checks for references to test files.
    """
    documented = {PORT / name for name in runner.python_suites(PORT)}
    scripts = {p for p in documented if p.name == "test.py" or p.name.endswith("_test.py")}
    # Parts of those suites with build lists or imports of their own.
    for name in ("graphics/host/vulkan_test.py", "online/build_test_windows.py", "runtime/windows_start_tests.py",
                 "longrun/tests/choices.py", "window/demo_test.py", "window/wine_test.py"):
        scripts.add(PORT / name)
    for pattern in ("graphics/*_tests.py", "sound/test_*.py", "speed/tests/drawing_*.py", "linker/tests/*.py"):
        scripts.update(PORT.glob(pattern))
    covered = documented | {path for script in scripts if script.is_file() for path in script_inputs(script)}

    android = PORT / "android/app"
    covered.update(android / name for name in re.findall(r"test/\w+_test\.c\b", (android / "test/run.sh").read_text()))
    # winplay/test.py imports test_*.py. Each @check registers one case.
    covered.update(p for p in (PORT / "winplay/tests").glob("test_*.py") if "\n@check\n" in p.read_text())
    return covered


def test_each_candidate_has_a_suite_reference_or_is_discovered(runner):
    covered = suite_files(runner) | {PORT / name for name in runner.discover(PORT)}
    missing = {name.as_posix() for name in runner.candidates(PORT) if PORT / name not in covered}
    assert not missing, "no suite reference or standalone test found for " + ", ".join(sorted(missing))


@pytest.fixture
def tree(tmp_path, monkeypatch, runner):
    port = tmp_path / "port"
    port.mkdir()
    monkeypatch.setattr(runner, "ROOT", tmp_path)
    monkeypatch.setattr(runner, "PORT", port)
    monkeypatch.setattr(runner, "OUT", tmp_path / "build/small")
    monkeypatch.setattr(runner.test_settings, "own", lambda root: None)
    monkeypatch.setenv("HALO2_PORT_ROOT", str(tmp_path / "build/root"))
    return port


def test_discover_both_python_names_and_only_the_first_comment(tree, runner):
    for name in ("test_first.py", "last_test.py"):
        (tree / name).write_text('if __name__ == "__main__": pass')
    (tree / "test_helper.py").write_text("def answer(): return 1")
    (tree / "forgotten_test.c").write_text("/* No command */\n/* clang -o build/test port/forgotten_test.c */")
    for folder in ("macos", "checks", "compat/not_x86"):
        (tree / folder).mkdir(parents=True)
        (tree / folder / "test_first.py").write_text('if __name__ == "__main__": pass')
    assert set(runner.discover(tree)) == {Path("test_first.py"), Path("last_test.py")}


def test_interpreter_alone_does_not_make_a_helper_a_test(tree, runner):
    (tree / "test_helper.py").write_text('"""Interpreter name only.\n    python3 \n"""')
    assert list(runner.discover(tree)) == []


@pytest.mark.parametrize("command", ["python ", "python3\t"])
def test_python_command_without_main_guard(tree, runner, command):
    script = tree / "args_test.py"
    script.write_text(f'# {command}port/args_test.py "two words"\n')
    assert list(runner.discover(tree)) == [Path(script.name)]
    assert runner.commands(script, runner.OUT) == ([], [sys.executable, "port/args_test.py", "two words"])


def test_separate_builds_and_run_arguments(tree, runner):
    for part in ("left", "right"):
        folder = tree / part
        folder.mkdir()
        name = folder / "same_test.cpp"
        name.write_text(f"""/* Test.
    clang++ -DNAME='two words' \\
        port/{part}/same_test.cpp -o build/same && build/same "a b" */""")
        out = runner.OUT / name.relative_to(tree)
        build, run = runner.commands(name, out)
        assert build == ["clang++", "-DNAME=two words", f"port/{part}/same_test.cpp", "-o", str(out / "same")]
        assert run == [str(out / "same"), "a b"]


def test_failures_count_and_other_tests_still_run(tree, runner, capsys):
    (tree / "bad_test.c").write_text("/* clang port/bad_test.c -o build/test && build/typo */")
    (tree / "missing_test.c").write_text("/* no-such-compiler port/missing_test.c -o build/test */")
    (tree / "test_exit.py").write_text('if __name__ == "__main__": raise SystemExit(7)')
    (tree / "test_ok.py").write_text('"""Run it.\n    python3 port/test_ok.py ok\n"""\n'
                                     'import sys\nprint(sys.argv[1])')
    assert runner.main([]) == 1
    lines = capsys.readouterr().out.splitlines()
    assert len(lines) == 5
    assert lines[-1] == "1 passed, 3 failed, 0 not run"
    assert "run exited 7" in lines[2]
    assert (runner.OUT / "test_ok.py/test.log").read_text() == "ok\n"


def test_timeout_and_failed_build(tree, runner, monkeypatch):
    name = Path("sample_test.c")
    (tree / name).write_text("/* clang port/sample_test.c -o build/test */")
    calls = []

    def run(command, **options):
        calls.append(command)
        assert options["timeout"] > 0
        if len(calls) == 1:
            return subprocess.CompletedProcess(command, 2)
        if len(calls) == 2:
            return subprocess.CompletedProcess(command, 0)
        raise subprocess.TimeoutExpired(command, options["timeout"])

    monkeypatch.setattr(subprocess, "run", run)
    assert runner.run_one(name)[0] == "FAIL"
    assert len(calls) == 1
    status, reason = runner.run_one(name)
    assert status == "FAIL" and "seconds" in reason
    assert len(calls) == 3


def test_unavailable_host_is_not_a_failure(tree, runner, monkeypatch, capsys):
    (tree / "arm_test.c").write_text("/* On ARM Linux run\nclang port/arm_test.c -o build/a */")
    (tree / "old_test.c").write_text("/* clang -m32 port/old_test.c -o build/a */")
    (tree / "windows_test.c").write_text("/* clang port/windows_test.c -o build/a.exe && wine build/a.exe */")
    monkeypatch.setattr(runner.platform, "machine", lambda: "x86_64")
    monkeypatch.setattr(runner.shutil, "which", lambda tool: None)

    def missing_libraries(command, **options):
        assert "-m32" in command and "port/old_test.c" not in command
        return subprocess.CompletedProcess(command, 1)

    monkeypatch.setattr(subprocess, "run", missing_libraries)
    assert runner.main([]) == 0
    lines = capsys.readouterr().out.splitlines()
    assert "ARM Linux" in lines[0] and "32-bit" in lines[1] and "wine" in lines[2]
    assert lines[-1] == "0 passed, 0 failed, 3 not run"


def test_pixel_commands_need_no_previous_graphics_build(runner, tmp_path):
    folder = tmp_path / "pixel tests"
    for test in ("pixel_read_test", "pixel_scan_test"):
        name = Path("graphics", test + ".cpp")
        out = folder / test
        build, run = runner.commands(PORT / name, out)
        assert "port/" + name.as_posix() in build
        assert run == [str(out / test)]
        assert (out / "game_program.h").is_file()
        assert (out / "layer/words/string.h").is_file()
        assert "typedef unsigned int DWORD;" in (out / "layer/platform/system_types.h").read_text()


def test_no_stale_program_after_empty_build(tree, runner, monkeypatch):
    name = Path("empty_test.c")
    (tree / name).write_text("/* clang port/empty_test.c -o build/empty */")
    folder = runner.OUT / name
    folder.mkdir(parents=True)
    old = folder / "empty"
    old.write_text("previous build")

    def build_nothing(command, **options):
        if command[0] == "clang":
            return subprocess.CompletedProcess(command, 0)
        assert not old.exists()
        raise FileNotFoundError("missing program")

    monkeypatch.setattr(subprocess, "run", build_nothing)
    assert runner.run_one(name) == ("FAIL", "missing program")
