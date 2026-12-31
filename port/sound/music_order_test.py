"""A restart plays from the beginning. A missing block costs its time in
silence. Stopping or reaching the end frees the decoder exactly once.

Start one of the numbered pieces, request one packet, or stop. The game
has one WMA channel. A short read closes it before another can start.
Replay through music_test.c with the delayed decoder from test_music.py.

    python3 port/sound/music_order_test.py
"""
from collections import deque
import os
from pathlib import Path
import subprocess
import tempfile

from test_music import (BLOCK_PAIRS, SILENT_PAIRS, WHOLE_FRAME_SETTINGS, first_difference,
                        music_block, music_file, music_pairs)

# Short orders outside the search           Why they need a decision
# Start, no memory for decoder object       The game counts a started chunk but only a live decoder can release it on a read.
# Read, no memory to queue packet           The game has advanced the decoder and its WMA packet_failed does nothing.
# Read, host call never returns             A timeout cannot free buffers still in use by the host.
REQUEST = 16384
FAILED_OUTPUT = 105  # music_test_linux.c accepts the input but fails on receive


def pieces():
    # A has an exact final packet, B a short one. The stand-in keeps the
    # last block until the next one or the decoder's final call.
    for name, numbers in (("A", range(7)), ("B", range(7, 13)), ("empty", [])):
        data = music_file([music_block(i) for i in numbers])
        yield name, data, music_pairs(list(numbers)[1:])

    # With whole frames the failed block is known even on the first
    # call. The first frame actually decoded still supplies the lead-in.
    for at in (0, 3):
        for failed in ("send", "receive"):
            numbers = list(range(7))
            blocks = [music_block(i) for i in numbers]
            blocks[at] = music_block(at, True) if failed == "send" else music_block(FAILED_OUTPUT)
            data = music_file(blocks, settings=WHOLE_FRAME_SETTINGS)
            del numbers[at]
            sound = music_pairs(numbers[1:])
            where = max(0, at - 1) * BLOCK_PAIRS * 4
            yield f"{failed}-{at}", data, sound[:where] + bytes(4 * SILENT_PAIRS) + sound[where:]


def replay(folder, sounds, steps):
    paths, limits, wanted = [], [], bytearray()
    active = previous = None
    for action in steps:
        if action == "stop":
            previous = (active, limits[-1], "stop")
            active = None
        elif action == "read":
            offset = limits[-1] * REQUEST
            packet = sounds[active][offset:offset + REQUEST]
            wanted.extend(packet)
            limits[-1] += 1
            if len(packet) < REQUEST:
                previous = (active, limits[-1], "end")
                active = None
        else:
            active = action
            paths.append(folder / action)
            limits.append(0)

    out, log = folder / "out", folder / "calls"
    log.write_bytes(b"")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("MUSIC_STAND_IN_", "MUSIC_TEST_"))}
    env.update(HALO2_PORT_SOUND_MUSIC_LIBRARY=str(folder / "host.so"), MUSIC_STAND_IN_RECORD=str(log),
               MUSIC_TEST_LIMITS="".join(map(str, limits)))
    result = subprocess.run([folder / "play", paths[0], out, str(REQUEST), "0", *paths[1:]],
                            env=env, capture_output=True, timeout=3)
    if result.returncode or b"DONE" not in result.stdout:
        raise ValueError(result.stderr)
    if f" calls {sum(limits)} ".encode() not in result.stdout:
        raise ValueError("unexpected number of read calls")
    if [line.split()[0] for line in log.read_text().splitlines()] != ["open", "close"] * sum(bool(n) for n in limits):
        raise ValueError("wrong decoder lifetime")
    actual = out.read_bytes()
    if actual != wanted:
        raise ValueError(f"first wrong pair {first_difference(actual, wanted)}, got {len(actual)//4} of {len(wanted)//4}")
    # A stopped decoder has no live state. Keep how it ended so that
    # a restart after a stop and one after draining are both tried.
    return active, limits[-1], previous


def search(folder):
    sounds = {}
    for name, data, sound in pieces():
        (folder / name).write_bytes(data)
        sounds[name] = sound
    queue = deque([((), None)])
    seen = set()
    tried = 0
    while queue:
        path, playing = queue.popleft()
        for action in ("read", "stop") if playing else sounds:
            steps = (*path, action)
            try:
                state = replay(folder, sounds, steps)
            except (ValueError, subprocess.TimeoutExpired) as why:
                raise SystemExit(f"{' '.join(steps)} failed, {why}") from why
            tried += 1
            if state not in seen and len(steps) < 8:
                seen.add(state)
                queue.append((steps, state[0]))
    print(f"PASS {tried} music paths through 8 steps, {len(seen)} distinct states")


def main():
    cc = ["clang", "-O2", "-fms-extensions", "-Wno-ignored-attributes", "-Iport/platform"]
    Path("build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir="build") as name:
        folder = Path(name).resolve()
        subprocess.run(cc + ["-shared", "-fPIC", "port/sound/music_test_linux.c", "-o", folder / "host.so"], check=True)
        subprocess.run(cc + ["port/sound/" + f + ".c" for f in ("music_test", "decoder", "music", "music_linux")] +
                       ["-lm", "-ldl", "-pthread", "-o", folder / "play", "-x", "c", "-"],
                       input=b"int port_host_fault_stack(void) { return 0; }", check=True)
        search(folder)


if __name__ == "__main__":
    main()
