#!/usr/bin/env python3
"""port/online/headset_server_test.py: test headset recovery when the sound
server starts late, stops and restarts, and when it stands still for a while.
headset_server_test.c uses a stand-in client library, so the test needs no
sound device. voice_sound_test.c checks speech after muting,
playback delay, lost frames and shutdown.

Check that the headset plays and records each time, reports device changes,
sends no voice frames for background noise and closes every stream.
The server comes and goes when the headset has done its part, so the
test takes some fifteen seconds, and longer on a busy PC.
Output: build/port/headset-server/. Exit status 0 when it passes."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
import build_test  # noqa: E402
import test_settings  # noqa: E402  (port/test_settings.py)
SOURCES = build_test.PORT_HOST_SOURCES + ("headset_server_test.c",)
# (voice_sound_test.c has voice_sound.c in it)
VOICE_SOUND_SOURCES = [name for name in build_test.PORT_HOST_SOURCES if name != "voice_sound.c"]


def main():
    test_settings.own(os.path.join(ROOT, "build", "port", "online-root"))
    out = os.path.join(ROOT, "build", "port", "headset-server")
    os.makedirs(out, exist_ok=True)
    library, program = os.path.join(out, "stand_in.so"), os.path.join(out, "headset_server_test")
    voice_sound = os.path.join(out, "voice_sound_test")
    host = build_test.RUNTIME_CC + [build_test.NATIVE_FLAG, "-pthread"]
    commands = [host + ["-shared", "-fPIC", os.path.join(HERE, "headset_server_test_stand_in.c"), "-o", library],
                host + [os.path.join(HERE, name) for name in SOURCES] +
                [os.path.join(ROOT, build_test.RUNTIME_FAULTS), "-o", program, "-lm", "-ldl"],
                host + [os.path.join(HERE, name) for name in (*VOICE_SOUND_SOURCES, "voice_sound_test.c")] +
                [os.path.join(ROOT, build_test.RUNTIME_FAULTS), "-o", voice_sound, "-lm", "-ldl"]]
    for command in commands:
        p = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        if p.returncode:
            print(p.stderr[-3000:])
            return 1
    p = subprocess.run([program], cwd=out, env=test_settings.fresh(PORT_ONLINE_HEADSET_LIBRARY=library), timeout=600,
                       capture_output=True, text=True)
    print(p.stdout + p.stderr, end="")
    # Each device reports one initial absence, two stops (the server gone, and standing still) and three recoveries. One
    # that is switched off while the server stands still may report a stop more.
    counts = [p.stderr.count(words) for words in ("no sound device now", "device stopped", "a sound device again")]
    sound = subprocess.run([voice_sound], cwd=out, env=test_settings.fresh(), timeout=600, capture_output=True, text=True)
    print(sound.stdout + sound.stderr, end="")
    good = p.returncode == 0 and counts in ([2, 4, 6], [2, 5, 6], [2, 6, 6]) and sound.returncode == 0
    print("headset server test: %s" % ("pass" if good else "FAIL"))
    return 0 if good else 1


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
