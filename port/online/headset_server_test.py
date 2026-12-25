#!/usr/bin/env python3
"""port/online/headset_server_test.py: the sound headset (voice_sound.c)
when the desktop's sound server starts after the game, and when it goes away
and comes back, as at an update or a sign-out (headset_server_test.c, over a
stand-in for the server's client library: no sound of this machine's is used).
The headset must play and record each time, say what became of its devices,
send nothing of a room in which nobody speaks, and leave no stream open at its
end. Eight seconds.
Output: build/port/headset-server/. Exit status 0 when it passes."""
import importlib.util
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.append(os.path.join(ROOT, "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
SOURCES = ("voice_sound.c", "voice_sound_posix.c", "voice_codec.c", "voice_headset.c", "online_host.c", "online_host_posix.c",
           "voice_speakers_test_stand_in.c", "headset_server_test.c")


def main():
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"))
    spec = importlib.util.spec_from_file_location("online_build_test", os.path.join(HERE, "build_test.py"))
    build_test = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(build_test)
    out = os.path.join(ROOT, "build", "port", "headset-server")
    os.makedirs(out, exist_ok=True)
    library, program = os.path.join(out, "stand_in.so"), os.path.join(out, "headset_server_test")
    host = build_test.RUNTIME_CC + [build_test.NATIVE_FLAG, "-pthread"]
    commands = [host + ["-shared", "-fPIC", "-DSTAND_IN", os.path.join(HERE, "headset_server_test.c"), "-o", library],
                host + [os.path.join(HERE, name) for name in SOURCES] +
                [os.path.join(ROOT, build_test.RUNTIME_FAULTS), "-o", program, "-lm", "-ldl"]]
    for command in commands:
        p = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            print(p.stderr[-3000:])
            return 1
    p = subprocess.run([program], cwd=out, env=test_settings.fresh(PORT_ONLINE_HEADSET_LIBRARY=library), timeout=60,
                       capture_output=True, text=True)
    print(p.stdout + p.stderr, end="")
    # the microphone and the earpiece each: none at first, there, gone, there again
    said = [p.stderr.count(words) for words in ("no sound device now", "device stopped", "a sound device again")]
    good = p.returncode == 0 and said == [2, 2, 4]
    print("headset server test: %s" % ("pass" if good else "FAIL"))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
