"""Check that each test belongs to a suite or runs on its own.
Exercise the runner on made-up tests.
"""

import ast
from concurrent.futures import ThreadPoolExecutor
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


@pytest.mark.parametrize("option", ["-h", "--help"])
def test_help_before_discovery(runner, monkeypatch, capsys, option):
    """Help explains selection and logs without preparing or running any tests."""
    monkeypatch.setattr(runner.test_settings, "own", lambda root: pytest.fail("help started the suite"))
    monkeypatch.setattr(runner, "discover", lambda port: pytest.fail("help looked for tests"))
    with pytest.raises(SystemExit) as exit_status:
        runner.main([option])
    assert exit_status.value.code == 0
    output = capsys.readouterr().out
    assert runner.__doc__.strip() in output
    assert "Run the small tests" in output and "WORD" in output
    assert "runtime or window" in output
    assert "build/port/small/<path below port>/test.log" in output


def python_inputs(port, script, tree, sources):
    """Look for the folder's actual commands, including the graphics suite's two build lists."""
    if script == port / "graphics/alone_tests.py":
        driver = script.with_name("test.py")
        if not driver.is_file() or "from alone_tests import run_alone_tests" not in driver.read_text():
            return
    elif script.name != "test.py":
        return
    for node in ast.walk(tree):
        if isinstance(node, ast.Call):
            function = ast.unparse(node.func)
            if function == "settings_test.check":
                yield sources / "settings_test.py"
            if function not in ("run", "subprocess.run", "runpy.run_path"):
                continue
        elif isinstance(node, ast.Assign) and sources == port / "graphics":
            if not any(getattr(t, "id", "") in ("OWN_PROGRAM_TESTS", "BACKEND_TEST") for t in node.targets):
                continue
        else:
            continue
        for part in ast.walk(node):
            if isinstance(part, ast.Constant) and isinstance(part.value, str) and part.value.endswith("_test.py"):
                yield sources / part.value


def script_inputs(port, script):
    """Yield test paths suggested by string literals, imports and build lists.

    The scan never runs the script. Even a string in an unused assignment
    can match, and a path computed at runtime can escape the scan.
    """
    folder = script.parent
    sources = {port / "android": port / "android/host", port / "speed/tests": port / "speed/host",
               port / "longrun": port / "longrun/host", port / "graphics/host": port / "graphics",
               port / "linker/tests": port / "linker/tests/sources"}.get(folder, folder)
    text = script.read_text()
    tree = ast.parse(text)
    yield from python_inputs(port, script, tree, sources)
    for node in ast.walk(tree):
        if isinstance(node, ast.Constant) and isinstance(node.value, str):
            word = node.value
            if re.fullmatch(r"[\w/]+_test\.(c|cpp)", word):
                yield port.parent / word if word.startswith("port/") else sources / word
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
                    module = port / (name + ".py")
                # Importing a helper does not run its own tests under __main__.
                if module.is_file() and "__main__" not in module.read_text():
                    yield module

    if script in (port / "sound/test.py", port / "library/test.py"):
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


def registrations(path, listing):
    """Read the driver's registered checks in isolation. The suites change imports and environment settings."""
    script = f"import runpy\ndriver = runpy.run_path({path.name!r})\n{listing}"
    result = subprocess.run([sys.executable, "-B", "-c", script], cwd=path.parent, capture_output=True, text=True, check=True)
    return [tuple(line.split()) for line in result.stdout.splitlines()]


def check_drawing_lists(folder):
    """Each drawing function that runs a host program must be in one of the PC suite's two drawing lists."""
    files = list((folder / "tests").glob("drawing_*.py"))
    if not files:
        return
    driver = ast.parse((folder / "test.py").read_text())
    names = [ast.unparse(item) for node in driver.body if isinstance(node, ast.Assign)
             and ast.unparse(node.targets[0]) in ("DRAWING", "PC_ALONE") for item in node.value.elts]
    for path in files:
        for fn in ast.parse(path.read_text()).body:
            if isinstance(fn, ast.FunctionDef) and any(isinstance(call, ast.Call) and ast.unparse(call.func) == "host_test"
                                                       for call in ast.walk(fn)):
                name = f"{path.stem}.{fn.name}"
                assert names.count(name) == 1, name


def suite_files(runner):
    """Find inputs from the suite drivers independently of small test discovery."""
    port = runner.PORT
    scripts = {path for path in port.rglob("test.py") if runner.in_scope(path.relative_to(port))}
    covered = {port / name for name in runner.separate_suites()}
    scripts.update(covered)
    scripts.update(port / name for name in runner.FOLDER_TESTS)
    # Parts of those suites with build lists or imports of their own.
    for name in ("online/build_test_windows.py", "runtime/windows_start_tests.py",
                 "longrun/tests/choices.py", "window/demo_test.py", "window/wine_test.py"):
        scripts.add(port / name)
    for pattern in ("graphics/*_tests.py", "sound/test_*.py", "speed/tests/drawing_*.py", "linker/tests/*.py"):
        scripts.update(port.glob(pattern))
    for script in scripts:
        if script.is_file():
            covered.update(script_inputs(port, script))

    android = port / "android/app"
    if (android / "test/run.sh").is_file():
        covered.update(android / name for name in re.findall(r"test/\w+_test\.c\b", (android / "test/run.sh").read_text()))
    check_drawing_lists(port / "speed")
    return covered


def registered_files(port):
    """Compare the drivers' registrations with the definitions in the source tree."""
    covered = set()
    for suite in ("winplay", "menus"):
        folder = port / suite
        if not (folder / "test.py").is_file():
            continue
        expected = [(path.stem, name) for path in (folder / "tests").glob("*.py")
                    for name in re.findall(r"^@check\ndef (\w+)\(", path.read_text(), re.M)]
        registered = registrations(folder / "test.py", "for fn in driver.get('CHECKS', []): "
                                   "print(fn.__module__.split('.')[-1], fn.__name__)")
        assert sorted(registered) == sorted(expected), suite
        covered.update(folder / "tests" / (module + ".py") for module, name in registered)
    linker = port / "link/link_test.py"
    if linker.is_file():
        expected = [(path.stem, name) for path in (port / "linker/tests").glob("*.py")
                    for name in re.findall(r"^def (check_\w+)\(", path.read_text(), re.M)]
        registered = registrations(linker, "for module, name, _ in driver['checks'](): print(module, name)")
        assert sorted(registered) == sorted(expected), linker
    return covered


def check_coverage(runner):
    port = runner.PORT
    # Import one driver at a time while the main thread scans the source files.
    with ThreadPoolExecutor(max_workers=1) as pool:
        registered = pool.submit(registered_files, port)
        covered = suite_files(runner) | {port / name for name in runner.discover(port)}
        covered.update(registered.result())
    candidates = set(runner.candidates(port))
    missing = {name.as_posix() for name in candidates if port / name not in covered}
    assert not missing, "no suite reference or standalone test found for " + ", ".join(sorted(missing))
    return candidates


def test_each_candidate_has_a_suite_reference_or_is_discovered(runner):
    candidates = check_coverage(runner)
    assert not (runner.separate_suites() | runner.FOLDER_TESTS) - candidates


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


def test_a_command_on_a_page_and_an_import_do_not_run_a_script(tree, runner):
    folder = tree / "link"
    folder.mkdir()
    (folder / "check_results_test.py").write_text('if __name__ == "__main__": print("ran")')
    (folder / "test.py").write_text("import check_results_test")
    (folder / "README.md").write_text("    python3 port/link/check_results_test.py")
    assert runner.main([]) == 0
    assert (runner.OUT / "link/check_results_test.py/test.log").read_text() == "ran\n"


def test_separate_suite_does_not_hide_other_tests_in_its_folder(tree, runner):
    folder = tree / "sound"
    folder.mkdir()
    for name in ("sound_checks_test.py", "another_test.py"):
        (folder / name).write_text('if __name__ == "__main__": pass')
    assert list(runner.discover(tree)) == [Path("sound/another_test.py")]
    check_coverage(runner)


def test_a_documented_script_without_a_runner_is_an_error(tree, runner):
    folder = tree / "example"
    folder.mkdir()
    (folder / "README.md").write_text("    python3 -B port/example/lost_test.py")
    (folder / "lost_test.py").write_text("def test_lost(): pass")
    with pytest.raises(AssertionError, match="example/lost_test.py"):
        check_coverage(runner)


def test_folder_suite_must_still_run_its_script(tree, runner):
    folder = tree / "library"
    folder.mkdir()
    (folder / "movie_index_test.py").write_text('if __name__ == "__main__": pass')
    suite = folder / "test.py"
    suite.write_text('import subprocess, sys\nsubprocess.run([sys.executable, "movie_index_test.py"])')
    assert not list(runner.discover(tree))
    check_coverage(runner)
    suite.write_text('import movie_index_test\nunused = "movie_index_test.py"')
    with pytest.raises(AssertionError, match="library/movie_index_test.py"):
        check_coverage(runner)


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


def test_python_command_must_execute_the_test_with_assertions(tree, runner, monkeypatch):
    name = Path("bad_test.py")
    (tree.parent / "other.py").write_text("pass")
    for option in ("-V", "-c pass", "-O", "other.py"):
        (tree / name).write_text(f'"""python3 {option} port/bad_test.py"""\nassert False')
        assert runner.run_one(name)[0] == "FAIL"
    monkeypatch.setenv("PYTHONOPTIMIZE", "1")
    (tree / name).write_text('"""python3 -B port/bad_test.py"""\nassert False')
    assert runner.run_one(name)[0] == "FAIL"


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


def test_no_matching_name_is_an_error(tree, runner, capsys):
    (tree / "test_ok.py").write_text('if __name__ == "__main__": pass')
    assert runner.main(["missing"]) == 1
    assert capsys.readouterr().err.strip() == "no test has this name"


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
