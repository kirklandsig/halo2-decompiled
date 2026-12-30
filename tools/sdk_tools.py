"""Run Xbox SDK tools on Windows or under Wine.

build.py uses run_tool to run a command and check its exit status.
game_build.py uses sdk_tool_command and run_once to inspect failures itself.
"""
import os
import subprocess
import sys

import build_lock

TOOL_TIMEOUT = max(1, int(os.environ.get('HALO2_TOOL_TIMEOUT') or 600))
# Seconds per attempt, with a minimum of one. A stalled Wine tool can otherwise
# hold up the whole build. The caller decides whether to retry.


PATH_SWITCHES = ('/Fo', '/Fe', '/Fd', '/Fa', '/OUT:', '/MAP:')


def wine_path(path):
    """Express an absolute host path on Wine's Z: drive."""
    return 'Z:' + path.replace('/', '\\')


def tool_arg(arg):
    """Convert host paths to Wine's Z: drive so cl and link can distinguish them from switches.

    Convert a standalone argument if it has an existing parent directory
    other than the root. Leave bare filenames unchanged. Convert absolute
    paths attached to a switch in PATH_SWITCHES even if the parent is missing.
    On Windows, including MSYS2 and Cygwin, pass all arguments through unchanged.
    """
    if sys.platform in ('win32', 'cygwin', 'msys'):
        return arg
    if os.path.dirname(arg) not in ('', '/') and os.path.isdir(os.path.dirname(arg)):
        return wine_path(arg)
    for switch in PATH_SWITCHES:
        if arg.startswith(switch + '/'):
            return switch + wine_path(arg[len(switch):])
    return arg


def sdk_tool_command(tool, args, xdk):
    """Return the command and environment for an Xbox SDK tool."""
    include, lib = (tool_arg(os.path.join(xdk, d)) for d in ('include', 'lib'))
    env = dict(os.environ, INCLUDE=include, LIB=lib)
    command = [os.path.join(xdk, 'bin', 'vc71', tool), '/nologo', *(tool_arg(a) for a in args)]
    if sys.platform in ('darwin', 'linux'):
        command.insert(0, 'wine')
    return command, env


def run_once(command, cwd, env):
    """Run command in cwd with environment env and return (exit code, stdout,
    stderr). On timeout, try to stop the tool without retrying. Raise
    TimeoutExpired if the tool stops or RuntimeError if its exit is unconfirmed."""
    return build_lock.run_once(command, cwd, env, TOOL_TIMEOUT)


def run_tool(tool, args, cwd, xdk, *, lease=None, input_lease=None, retry_timeout=True, compiler_output=None):
    """Run an SDK tool in cwd and return stdout. A nonzero exit raises
    SystemExit. Retry a timeout once unless retry_timeout is false, in which
    case the caller handles TimeoutExpired.

    With a lease, a supervisor holds the output lock and any input_lease
    until the tool exits. compiler_output specifies the required object path."""
    command, env = sdk_tool_command(tool, args, xdk)
    if compiler_output is not None and env.get('_CL_'):
        # VC processes _CL_ after argv, so its /Fo could redirect the object.
        # Convert the path with its switch, then strip the three-character /Fo
        # prefix so the quotes enclose only the path.
        env['_CL_'] += ' /Fo"' + tool_arg('/Fo' + compiler_output)[3:] + '"'
    for attempt in (1, 2):
        try:
            if lease is None:
                returncode, stdout, stderr = run_once(command, cwd, env)
            else:
                returncode, stdout, stderr = build_lock.supervised(command, cwd, env, lease, TOOL_TIMEOUT, input_lease)
            break
        except subprocess.TimeoutExpired as exc:
            if exc.output or exc.stderr:
                print((exc.output or '') + (exc.stderr or ''), file=sys.stderr, end='')
            if not retry_timeout:
                raise
            if attempt == 2:
                raise SystemExit(f'{tool} timed out after {TOOL_TIMEOUT}s; set HALO2_TOOL_TIMEOUT to change it')
            print(f'{tool} timed out after {TOOL_TIMEOUT}s; retrying once', file=sys.stderr)
    if returncode:
        raise SystemExit(f'{tool} failed:\n{stdout}{stderr}')
    return stdout
