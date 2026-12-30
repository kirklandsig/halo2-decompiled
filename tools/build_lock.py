"""Lock build outputs and run SDK commands under a timeout.

writer() yields an open lock file as a lease. supervised() starts this
file as a supervisor with a copy of that lease on stdin and a separate
copy of any input lease. The supervisor keeps the locks if the build dies
while a compiler or linker is writing. The SDK receives neither lock.

The supervisor and sdk_tools.py both call run_once() to run one command,
capture stdout and stderr in temporary files and confirm termination after
a timeout.
"""
import contextlib
import json
import os
import signal
import subprocess
import sys
import tempfile
import time


@contextlib.contextmanager
def writer(path):
    """Acquire an exclusive OS lock on path and yield the open lock file.

    Pass the file to supervised() as lease or input_lease. Closing it
    releases this process's copy while the supervisor keeps its own.
    """
    if os.name == 'nt':
        import _winapi
        import msvcrt
        # Exclusive share mode follows the open handle across DuplicateHandle.
        waiting = False
        while True:
            try:
                # Read/write access, no sharing, OPEN_ALWAYS (4) to create
                # or open the lock file, FILE_ATTRIBUTE_NORMAL (0x80).
                handle = _winapi.CreateFile(path, 0xc0000000, 0, 0, 4, 0x80, 0)
                break
            except OSError as exc:
                if exc.winerror != 32:  # ERROR_SHARING_VIOLATION
                    raise
                if not waiting:
                    print(f'waiting for another build on {path}', file=sys.stderr, flush=True)
                    waiting = True
                time.sleep(0.05)
        file = os.fdopen(msvcrt.open_osfhandle(handle, os.O_RDWR), 'r+b')
    else:
        import fcntl
        file = open(path, 'a+b')
    with file:
        if os.name != 'nt':
            try:
                fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                print(f'waiting for another build on {path}', file=sys.stderr, flush=True)
                fcntl.flock(file, fcntl.LOCK_EX)
        yield file  # close only: an explicit unlock would release the supervisor's copy


# Seconds to wait for the OS to confirm termination after the SDK timeout.
STOP_TIMEOUT = 10


def run_once(command, cwd, env, timeout, *, stdin=None, guard=False):
    """Run one SDK command and return (exit code, stdout, stderr).
    After timeout seconds, try to stop it and raise TimeoutExpired with
    its output. If termination cannot be confirmed, raise RuntimeError.
    With guard=True the supervisor waits for exit before raising that error
    so it retains the leases while the tool can still write."""
    # Wine services can inherit the first client's standard handles and outlive
    # the SDK process. Regular files let us wait for the tool and read its
    # output immediately, even if a service still has the files open.
    posix = os.name == 'posix'
    with tempfile.TemporaryFile(mode='w+', errors='replace') as out, \
            tempfile.TemporaryFile(mode='w+', errors='replace') as err:
        tool = subprocess.Popen(command, cwd=cwd, env=env, stdin=stdin, stdout=out, stderr=err,
                                start_new_session=posix)
        expired = False
        try:
            tool.wait(timeout)
        except subprocess.TimeoutExpired:
            expired = True
            try:
                if posix:
                    try:
                        os.killpg(tool.pid, signal.SIGKILL)
                    except (ProcessLookupError, PermissionError):
                        # A Wine launcher can have a distinct guest child. Killing
                        # just the launcher could release the lease under that guest.
                        # Give the synchronous launcher time to report guest exit.
                        pass
                else:
                    tool.kill()
                tool.wait(STOP_TIMEOUT)
            except (OSError, subprocess.TimeoutExpired) as exc:
                if tool.poll() is None:
                    print(f'Could not stop {command[0]} (pid {tool.pid}): {exc}', file=sys.stderr, flush=True)
                    if guard:
                        # The parent has its own deadline and fails without retrying.
                        # Keep the orphan's leases until the OS confirms its exit.
                        tool.wait()
                    raise RuntimeError(f'Could not confirm termination of {command[0]}') from exc
        out.seek(0)
        err.seek(0)
        stdout, stderr = out.read(), err.read()
        if expired:
            raise subprocess.TimeoutExpired(command, timeout, output=stdout, stderr=stderr)
        return tool.returncode, stdout, stderr


def supervised(command, cwd, env, lease, timeout, input_lease=None):
    """Run command through a supervisor holding the output lease and,
    for a linker, the input lease. Return [exit code, stdout, stderr].
    A confirmed tool timeout raises TimeoutExpired and permits a retry.
    A failed or unresponsive supervisor raises RuntimeError to stop the build."""
    # Popen.communicate (unlike subprocess.run) leaves the detached supervisor
    # alive on KeyboardInterrupt. The child owns its own tool timeout.
    # A linker also needs the root lease while it reads the response file and
    # objects. Pass both leases only to the supervisor. Each SDK process gets
    # its own standard handles and inherits neither lock.
    options = {}
    with contextlib.ExitStack() as stack:
        if input_lease is not None:
            if os.name == 'nt':
                import msvcrt
                duplicate = stack.enter_context(os.fdopen(os.dup(input_lease.fileno()), 'rb'))
                handle = msvcrt.get_osfhandle(duplicate.fileno())
                os.set_handle_inheritable(handle, True)
                options['startupinfo'] = subprocess.STARTUPINFO(lpAttributeList={'handle_list': [handle]})
            else:
                options['pass_fds'] = (input_lease.fileno(),)
        supervisor = subprocess.Popen(
            [sys.executable, '-B', __file__, str(timeout), *command], cwd=cwd, env=env,
            stdin=lease, stdout=subprocess.PIPE, text=True, start_new_session=os.name == 'posix',
            creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if os.name == 'nt' else 0, **options)
    try:
        # Allow time beyond the tool deadline for termination and the supervisor's reply.
        reply, _ = supervisor.communicate(timeout=timeout + 2 * STOP_TIMEOUT)
    except subprocess.TimeoutExpired as exc:
        # Windows communicate() may still have a reader thread inside read().
        # Closing that stream here could wait for the detached supervisor.
        if os.name != 'nt':
            supervisor.stdout.close()
        raise RuntimeError(f'SDK supervisor did not confirm exit of {command[0]}; check its diagnostics') from exc
    if supervisor.returncode:
        raise RuntimeError(f'SDK supervisor exited {supervisor.returncode}: {command[0]}')
    # The supervisor sends [tool exit code, stdout, stderr], with null for a timeout.
    result = json.loads(reply)
    if result[0] is None:
        raise subprocess.TimeoutExpired(command, timeout, output=result[1], stderr=result[2])
    return result


if __name__ == '__main__':
    try:
        result = run_once(sys.argv[2:], None, None, int(sys.argv[1]), stdin=subprocess.DEVNULL, guard=True)
    except subprocess.TimeoutExpired as exc:
        result = (None, exc.output, exc.stderr)
    try:
        print(json.dumps(result), flush=True)
    except OSError:
        os._exit(0)  # the supervisor could not send its reply
