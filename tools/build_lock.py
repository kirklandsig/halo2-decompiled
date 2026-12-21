"""Writer exclusion for builds that publish SDK outputs at stable paths.

The build owns an OS lock. Each SDK invocation has a small supervisor with
a duplicate of that lock as stdin. Killing the build cannot release the last
copy while a compiler is still writing. The SDK itself gets no lock handle.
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
    if os.name == 'nt':
        import _winapi
        import msvcrt
        # Exclusive share mode follows the open handle across DuplicateHandle.
        waiting = False
        while True:
            try:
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


# Allow time for an OS kill to complete, independently of the SDK deadline.
STOP_TIMEOUT = 10


def run_once(command, cwd, env, timeout, *, stdin=None, guard=False):
    # Wine services can inherit the first client's standard handles and outlive
    # the SDK process. Regular files let us wait for the tool and read its
    # output immediately, even if a service still has the files open.
    posix = os.name == 'posix'
    with tempfile.TemporaryFile(mode='w+', errors='replace') as out, tempfile.TemporaryFile(mode='w+', errors='replace') as err:
        p = subprocess.Popen(command, cwd=cwd, env=env, stdin=stdin, stdout=out, stderr=err,
                             start_new_session=posix)
        expired = False
        try:
            p.wait(timeout)
        except subprocess.TimeoutExpired:
            expired = True
            try:
                if posix:
                    try:
                        os.killpg(p.pid, signal.SIGKILL)
                    except (ProcessLookupError, PermissionError):
                        # A Wine launcher can have a distinct guest child. Killing
                        # just the launcher could release the lease under that guest.
                        # Give the synchronous launcher time to report guest exit.
                        pass
                else:
                    p.kill()
                p.wait(STOP_TIMEOUT)
            except (OSError, subprocess.TimeoutExpired) as exc:
                if p.poll() is None:
                    print(f'Could not stop {command[0]} (pid {p.pid}): {exc}', file=sys.stderr, flush=True)
                    if guard:
                        # The parent has its own deadline and fails without retrying.
                        # Keep the orphan's leases until the OS confirms its exit.
                        p.wait()
                    raise RuntimeError(f'Could not confirm termination of {command[0]}') from exc
        out.seek(0)
        err.seek(0)
        stdout, stderr = out.read(), err.read()
        if expired:
            raise subprocess.TimeoutExpired(command, timeout, output=stdout, stderr=stderr)
        return p.returncode, stdout, stderr


def supervised(command, cwd, env, lease, timeout, input_lease=None):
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
        p = subprocess.Popen([sys.executable, '-B', __file__, str(timeout), *command], cwd=cwd, env=env,
                             stdin=lease, stdout=subprocess.PIPE, text=True, start_new_session=os.name == 'posix',
                             creationflags=subprocess.CREATE_NEW_PROCESS_GROUP if os.name == 'nt' else 0, **options)
    try:
        reply, _ = p.communicate(timeout=timeout + 2 * STOP_TIMEOUT)
    except subprocess.TimeoutExpired as exc:
        # Windows communicate() may still have a reader thread inside read().
        # Closing that stream here could wait for the detached supervisor.
        if os.name != 'nt':
            p.stdout.close()
        raise RuntimeError(f'SDK supervisor did not confirm exit of {command[0]}; check its diagnostics') from exc
    if p.returncode:
        raise RuntimeError(f'SDK supervisor exited {p.returncode}: {command[0]}')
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
        os._exit(0)  # the parent exited while the tool was running
