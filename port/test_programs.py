"""port/test_programs.py: the small programs that tests write and start.

The system starts no program that somebody may still write to ("Text
file busy"). A test with several threads can come to that by chance: a
start that another thread makes while this one writes the file takes the
open file along, and holds it for a moment more. So a stand-in program
is written here, or handed to ready_to_start() when it was copied.

It needs nothing else of the port, as test_settings.py beside it.
Python 3's standard library only.
"""
import pathlib
import time

# After a minute, a writer is probably holding the file open for another reason.
WRITER_TIMEOUT_SECONDS = 60
WRITER_RETRY_SECONDS = 0.002


def ready_to_start(path):
    """Returns the program's path when nobody has it open to write to it any more"""
    import fcntl    # Linux only; imported here so that Windows can import the module

    end = time.monotonic() + WRITER_TIMEOUT_SECONDS
    with open(path, "rb") as program:
        while True:
            try:
                # (a lease for reading is given only while nobody writes)
                fcntl.fcntl(program, fcntl.F_SETLEASE, fcntl.F_RDLCK)
                fcntl.fcntl(program, fcntl.F_SETLEASE, fcntl.F_UNLCK)
                return path
            except BlockingIOError:
                if time.monotonic() > end:
                    raise
                time.sleep(WRITER_RETRY_SECONDS)


def write_program(path, text):
    """Writes a program that a test can start at once"""
    path = pathlib.Path(path)
    path.write_text(text)
    path.chmod(0o755)
    return ready_to_start(path)
