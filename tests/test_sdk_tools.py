"""Test the checker and whole-game SDK launchers on Windows and under Wine.

Run pytest tests/test_sdk_tools.py. Fake processes let the tests inspect
commands, environment variables, retries and termination without an SDK.
"""
import os
import signal
import subprocess

import pytest

import build_lock
import game_build
import sdk_tools


@pytest.mark.skipif(sdk_tools.sys.platform in ('win32', 'cygwin', 'msys'), reason='paths pass through unchanged on Windows')
def test_tool_arg_gives_wine_absolute_paths_as_drive_paths(tmp_path):
    path = str(tmp_path / 'crc.cpp')
    win = 'Z:' + path.replace('/', '\\')
    assert sdk_tools.tool_arg(path) == win
    assert sdk_tools.tool_arg('/Fo' + path) == '/Fo' + win
    assert sdk_tools.tool_arg('/OUT:' + path) == '/OUT:' + win
    for switch in ('/c', '/O2', '/GL', '/I', '/MAPINFO:FIXUPS', 'libcmt.lib'):
        assert sdk_tools.tool_arg(switch) == switch


@pytest.mark.parametrize('platform', ['win32', 'cygwin', 'msys'])
def test_tool_arg_leaves_arguments_alone_on_windows(monkeypatch, tmp_path, platform):
    monkeypatch.setattr(sdk_tools.sys, 'platform', platform)
    path = str(tmp_path / 'crc.cpp')
    for arg in (path, '/Fo' + path, '/OUT:' + path, '/c', '/O2'):
        assert sdk_tools.tool_arg(arg) == arg


@pytest.mark.parametrize('platform', ['darwin', 'linux', 'win32', 'cygwin', 'msys'])
@pytest.mark.parametrize('launcher', ['checker', 'whole-game'])
def test_sdk_launchers_pass_paths_and_environment(tmp_path, monkeypatch, platform, launcher):
    xdk = tmp_path / 'Xbox SDK'
    for folder in ('include', 'lib'):
        (xdk / folder).mkdir(parents=True)
    monkeypatch.chdir(tmp_path)
    monkeypatch.setenv('XDK_DIR', xdk.name)
    source = str(tmp_path / 'test source.cpp')
    output = '/tmp/test output.obj'
    args = ['/c', source, '/Fo' + output]
    calls = []

    def fake_once(command, cwd, env):
        calls.append((command, cwd, env))
        return 0, 'output\n', 'warning\n'

    monkeypatch.setattr(sdk_tools.sys, 'platform', platform)
    monkeypatch.setenv('WINEDEBUG', '-all')
    monkeypatch.setattr(sdk_tools, 'run_once', fake_once)
    expected_cwd = str(tmp_path)
    if launcher == 'checker':
        assert sdk_tools.run_tool('CL.Exe', args, expected_cwd, str(xdk)) == 'output\n'
    else:
        monkeypatch.setattr(game_build, 'ROOT', expected_cwd)
        assert game_build.tool('CL.Exe', args, game_build.xdk_dir()) == (0, 'output\nwarning\n')

    def expected_path(path):
        path = str(path)
        if platform in ('darwin', 'linux'):
            return 'Z:' + path.replace('/', '\\')
        return path

    prefix = ['wine'] if platform in ('darwin', 'linux') else []
    (command, cwd, env), = calls
    assert command == [*prefix, str(xdk / 'bin' / 'vc71' / 'CL.Exe'), '/nologo', '/c',
                       expected_path(source), '/Fo' + expected_path(output)]
    assert cwd == expected_cwd
    assert env['INCLUDE'] == expected_path(xdk / 'include')
    assert env['LIB'] == expected_path(xdk / 'lib')
    assert env['WINEDEBUG'] == '-all'


def test_run_tool_retries_once_after_a_timeout(tmp_path, monkeypatch):
    """After run_once reports a timeout, run_tool retries the same command once."""
    xdk = tmp_path / 'xdk'
    (xdk / 'bin' / 'vc71').mkdir(parents=True)
    calls = []

    def fake_once(command, cwd, env):
        calls.append(command)
        if len(calls) == 1:
            raise subprocess.TimeoutExpired(command, sdk_tools.TOOL_TIMEOUT)
        return 0, 'ok', ''

    monkeypatch.setattr(sdk_tools, 'run_once', fake_once)
    assert sdk_tools.run_tool('CL.Exe', [], str(tmp_path), str(xdk)) == 'ok'
    assert len(calls) == 2
    assert calls[0] == calls[1]


def test_run_tool_reports_a_failed_tool_without_retrying(tmp_path, monkeypatch):
    calls = []

    def fake_once(command, cwd, env):
        calls.append(command)
        return 2, 'link output\n', 'link error\n'

    monkeypatch.setattr(sdk_tools, 'run_once', fake_once)
    with pytest.raises(SystemExit) as error:
        sdk_tools.run_tool('Link.Exe', [], str(tmp_path), str(tmp_path))
    assert str(error.value) == 'Link.Exe failed:\nlink output\nlink error\n'
    assert len(calls) == 1


@pytest.mark.parametrize('deadline', [build_lock.STOP_TIMEOUT, build_lock.STOP_TIMEOUT + 1])
def test_running_a_tool_kills_it_on_timeout(tmp_path, monkeypatch, deadline):
    """On POSIX the launcher kills the process group. Elsewhere it kills the child."""
    started = {}
    waits = []
    monkeypatch.setattr(sdk_tools, 'TOOL_TIMEOUT', deadline)

    class Hung:
        pid = 4242

        def kill(self):
            killed.append(self.pid)

        def wait(self, timeout):
            """Time out on the tool deadline and finish on the wait after the kill."""
            waits.append(timeout)
            if not killed:
                raise subprocess.TimeoutExpired('CL.Exe', timeout)

    def fake_popen(command, **kwargs):
        started.update(kwargs)
        return Hung()

    killed = []
    monkeypatch.setattr(sdk_tools.subprocess, 'Popen', fake_popen)
    if os.name == 'posix':
        monkeypatch.setattr(sdk_tools.os, 'killpg', lambda pid, sig: killed.append((pid, sig)))
    with pytest.raises(subprocess.TimeoutExpired):
        sdk_tools.run_once(['CL.Exe'], str(tmp_path), {})
    assert waits == [sdk_tools.TOOL_TIMEOUT, build_lock.STOP_TIMEOUT]
    assert started['start_new_session'] == (os.name == 'posix')
    if os.name == 'posix':
        assert killed == [(4242, signal.SIGKILL)]
    else:
        assert killed == [4242]
