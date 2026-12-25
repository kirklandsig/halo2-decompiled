"""Prepare SDK commands for Windows or Wine and execute them under build locks.

run_once returns the status and both streams. run_tool retries timeouts and raises on failure.
"""
import os
import subprocess
import sys

import build_lock

TOOL_TIMEOUT = max(1, int(os.environ.get('HALO2_TOOL_TIMEOUT') or 600))
# ^ seconds one cl/link/lib run may take before it is killed and retried once;
#   Wine occasionally wedges a tool at 0% CPU, and one wedge must not stall a build


PATH_SWITCHES = ('/Fo', '/Fe', '/Fd', '/Fa', '/OUT:', '/MAP:')


def wine_path(path):
    """An absolute host path as Wine's Z: drive sees it."""
    return 'Z:' + path.replace('/', '\\')


def tool_arg(arg):
    """Under Wine, cl and link read a leading '/' as a switch, so absolute host
    paths, alone or after a switch such as /Fo, go over as Z: drive paths. On
    Windows, including MSYS2's and Cygwin's Python, arguments pass unchanged."""
    if sys.platform in ('win32', 'cygwin', 'msys'):
        return arg
    if os.path.dirname(arg) not in ('', '/') and os.path.isdir(os.path.dirname(arg)):
        return wine_path(arg)
    for switch in PATH_SWITCHES:
        if arg.startswith(switch + '/'):
            return switch + wine_path(arg[len(switch):])
    return arg


def sdk_tool_command(tool, args, xdk):
    """Builds the command and environment for a tool in the Xbox SDK."""
    include, lib = (tool_arg(os.path.join(xdk, d)) for d in ('include', 'lib'))
    env = dict(os.environ, INCLUDE=include, LIB=lib)
    command = [os.path.join(xdk, 'bin', 'vc71', tool), '/nologo', *(tool_arg(a) for a in args)]
    if sys.platform in ('darwin', 'linux'):
        command.insert(0, 'wine')
    return command, env


def run_once(command, cwd, env):
    return build_lock.run_once(command, cwd, env, TOOL_TIMEOUT)


def run_tool(tool, args, cwd, xdk, *, lease=None, input_lease=None, retry_timeout=True, compiler_output=None):
    """Generic SDK tools retain their one timeout retry. Compiles manage their own attempts."""
    command, env = sdk_tool_command(tool, args, xdk)
    if compiler_output is not None and env.get('_CL_'):
        # VC processes _CL_ after argv. Preserve its flags and finish with our /Fo.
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
