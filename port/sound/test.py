"""Build the sound device, verify the game ABI and check its calls and rendered samples."""
import argparse
import array
import cmath
from concurrent.futures import ThreadPoolExecutor
import math
import operator
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
SOUND = ROOT / "port" / "sound"
OUT = ROOT / "build" / "port" / "sound"
sys.path.append(str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
CALLERS = ("unknown_21e4b0", "unknown_21e330", "unknown_221490", "unknown_191270",
           "unknown_21fa80", "unknown_124f90", "unknown_2ae170", "sound_stream_flush")
GAME_SUPPORT = ("unknown_21e230", "unknown_21e270", "unknown_12c040", "unknown_0e4050",
                "crc", "unknown_218850", "unknown_13b390", "unknown_17ca10")
FAMILIES = ("startup", "frame", "buffer", "stream", "decoder", "effects", "game", "sources", "mixer", "processing")
# Lane 7 reads this literal for a whole-game build. Its double arithmetic
# is SSE2's, as the link builds every port C object, so the tests check what
# the game runs. The first include directory holds a C view only while the
# platform header needs one.
RUNTIME_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-mstackrealign",
              "-fms-extensions", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64", "-msse2", "-mfpmath=sse",
              "-Ibuild/port/sound/include", "-Iport/platform"]
GAME_CXX = ["clang++", "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10",
            "-msse", "-msse2", "-std=gnu++11", "-fms-extensions", "-fms-compatibility",
            "-fasm-blocks", "-Xclang", "-fno-wchar", "-Wno-error=address-of-temporary",
            "-Wno-c++11-narrowing", "-fno-exceptions", "-fno-rtti", "-fcheck-new", "-w",
            "-Xclang", "-fdefault-calling-conv=fastcall", "-DGAME_BUILD=1", "-O1"]
LINK = ["clang", "--target=i686-linux-gnu", "-m32", "-no-pie", "-Wl,--gc-sections"]
SECTIONS = ["-ffunction-sections", "-fdata-sections"]
RESET_COUNTER = "g_dwDirectSoundDeltaPanicCount"


def run(cmd, log, **kwargs):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace",
                       timeout=60, **kwargs)
    log.write("$ " + " ".join(map(str, cmd)) + "\n" + p.stdout + p.stderr)
    if p.returncode:
        raise RuntimeError((p.stdout + p.stderr)[-5000:] or f"{cmd[0]} exited {p.returncode}")
    return p.stdout


def compile_one(command, source, prefix, log):
    obj = OUT / "obj" / (prefix + source.stem + ".o")
    run(command + SECTIONS + ["-c", source, "-o", obj], log)
    return obj


def llvm_nm():
    for name in ["llvm-nm"] + [f"llvm-nm-{n}" for n in range(24, 13, -1)]:
        if shutil.which(name):
            return name
    raise RuntimeError("llvm-nm is required to measure the game objects")


def symbols(nm, obj, flag, log):
    lines = run([nm, flag, "--extern-only", "--format=posix", obj], log).splitlines()
    return {line.split()[0] for line in lines if line.split()}


def strip_comments(source):
    return re.sub(r"/\*.*?\*/|//[^\n]*", " ", source, flags=re.S)


def prepare_header(platform):
    """Expose the same records and declarations to C until the four object bodies are guarded."""
    original = (platform / "sound_device.h").read_text()
    directory = OUT / "include"
    directory.mkdir(parents=True, exist_ok=True)
    dest = directory / "sound_device.h"
    clean = strip_comments(original)
    probe = subprocess.run(RUNTIME_CC[:7] + ["-I" + str(platform), "-x", "c", "-fsyntax-only", "-"],
                           input="#include <sound_device.h>\n", text=True, capture_output=True)
    if probe.returncode == 0:
        dest.unlink(missing_ok=True)
        return clean
    pattern = r"(?ms)^(struct (?:XMediaObject|IDirectSound(?:Buffer|Stream)?))\s*\{.*?^\};"
    view, count = re.subn(pattern, r"\1;", clean)
    if count != 4:
        raise RuntimeError(probe.stderr)
    content = "/* C view of the selected platform sound declarations. */\n" + view
    if not dest.exists() or dest.read_text() != content:
        dest.write_text(content)
    return clean


def inventory(header, nm, callers, log):
    declared = set(re.findall(r"\bWINAPI\s+(\w+)\s*\(", header))
    virtual = set()
    for tag, kind in (("IDirectSoundStream", "stream"), ("XMediaObject", "decoder")):
        body = re.search(r"struct " + tag + r"\s*\{(.*?)\n\};", header, re.S).group(1)
        for method in re.findall(r"virtual\s+\w+\s+(\w+)\(", body):
            if not method.startswith("port_slot"):
                virtual.add(kind + "." + method)
    imports = set().union(*(symbols(nm, obj, "--undefined-only", log) for obj in callers))
    if RESET_COUNTER not in imports:
        raise RuntimeError("the frame caller no longer references the reset counter")
    direct = {}
    for symbol in imports:
        match = re.fullmatch(r"_(\w+)@\d+", symbol)
        if match and match[1] in declared:
            direct[match[1]] = symbol
    if declared != direct.keys():
        raise RuntimeError("sound declarations missing from the compiled callers: " +
                           ", ".join(sorted(declared - direct.keys())))
    # Member forms in the game compile to their named entry. Ignore comments.
    patterns = set()
    for folder in (ROOT / "src", ROOT / "include"):
        for path in folder.rglob("*"):
            if path.suffix in (".cpp", ".c", ".h", ".inl"):
                source = strip_comments(path.read_text(errors="replace"))
                patterns.update(re.findall(r"\b(\w+)\s*\(", source))
    for call in declared | virtual:
        member = call.rsplit("_", 1)[-1].rsplit(".", 1)[-1]
        if call not in patterns and member not in patterns:
            raise RuntimeError(f"no source call for {call}")
    media = strip_comments((ROOT / "src/unknown_2ae170.cpp").read_text())
    driver = strip_comments((ROOT / "src/unknown_21e330.cpp").read_text())
    receivers = {"decoder": r"\bm_decoder", "stream": r"(?:\bstream->stream|\(\*stream\))"}
    for key in virtual:
        kind, method = key.split(".")
        if not re.search(receivers[kind] + r"->" + method + r"\s*\(", media + driver):
            raise RuntimeError(f"no call through the {kind} table for {method}")
    return direct, virtual


def link_objects(objects, nm, log):
    """Give each complete Microsoft name a distinct ELF name, as the whole-game link does."""
    names = set()
    for obj in objects:
        names.update(symbols(nm, obj, "--defined-only", log))
        names.update(symbols(nm, obj, "--undefined-only", log))
    mapping = OUT / "names.map"
    mapping.write_text("".join(f"{name} {name.replace('@', '~')}\n" for name in sorted(names) if "@" in name))
    result = {}
    for obj in objects:
        dest = OUT / "link" / obj.name
        run(["objcopy", "--redefine-syms=" + str(mapping), obj, dest], log)
        result[obj] = dest
    return result


def game_support(game, name, log):
    # The ratio helper and one virtual send exist only inline in their own
    # units. Force their ordinary out-of-line copies for the real callers.
    if name in ("unknown_0e4050", "unknown_2ae170"):
        path = OUT / ("keep_" + name + ".cpp")
        body = '/* Retain the inline game helper referenced by another unit. */\n'
        if name == "unknown_2ae170":
            body += '#define __forceinline inline\n'
        body += f'#include "{name}.cpp"\n'
        if name == "unknown_0e4050":
            body += 'auto *volatile keep_ratio = &function_12aff0;\n'
        else:
            body += ('void keep_send(c_sound_effects *e, s_mixbin_settings *bins) {\n'
                     '    e->c_sound_effects::add_send(0, 0, s_decibels(0ul), bins);\n}\n')
        path.write_text(body)
        return compile_one(game + ["-fno-inline-functions", "-I" + str(ROOT / "src")], path, "game_", log)
    return compile_one(game, ROOT / "src" / (name + ".cpp"), "game_", log)


def startup_constants(game, log):
    # Some game units start a writable global from a read-only constant that
    # src/globals.cpp defines. The tests link those units without that file,
    # so they get its float constants, copied here as the file gives them.
    lines = re.findall(r"^extern real const g_\w+ = [^;\n]+;$",
                       (ROOT / "src/globals.cpp").read_text(errors="replace"), re.M)
    path = OUT / "keep_startup_constants.cpp"
    path.write_text("/* The game's start-up constants, as src/globals.cpp defines them. */\n"
                    '#include "unknown_11c920.h"\n' + "".join(line + "\n" for line in lines))
    return compile_one(game, path, "game_", log)


def stereo(values):
    return [(v, v) for v in values]


def mix_reference():
    """Independent frame sequences for the short voices and their control changes."""
    expected = {}
    signals = {"mono8": stereo([-32768, 32512, 0]),
               "stereo8": [(-32768, 32512), (0, -256), (-32512, 32256)],
               "mono16": stereo([-256, 32640, -511]),
               "stereo16": [(-256, 32640), (-511, -32757), (32767, 0)]}
    for channels in (1, 2):
        values = [start + i for start in (1000, 200) for i in range(64)]
        signals[f"block{channels}"] = [(v, v if channels == 1 else -v) for v in values]
    for name, values in signals.items():
        for voice in ("buffer", "stream"):
            expected[name + "_" + voice] = values

    expected.update(loop=stereo([0, 500, 1000, 2000, 3000, 1500, 0]),
                    pause=stereo([0] * 3), resume=stereo([500, 1000, 2000]),
                    stopped=stereo([0, 0]), one_shot=stereo([1000, 2000, 3000, 3000, 0, 0]),
                    rate44100=stereo([round(min(i * 147 / 160, 146) * 128) for i in range(160)]))
    for name, level, count in (("tone", -600, 8), ("quiet", -6399, 2)):
        peak = 20000 * 10 ** (level / 2000) / 2
        expected[name] = [(round(sign * peak), round(sign * peak / 4)) for sign in [1, -1] * (count // 2)]
    surround = round(10000 / math.sqrt(2))
    for name, value in (("left", (10000, 0)), ("right", (0, 10000)), ("centre", (surround, surround)),
                        ("lfe", (5000, 5000)), ("rear_l", (surround, 0)), ("rear_r", (0, surround)),
                        ("alt_l", (10000, 0)), ("alt_r", (0, 10000)), ("alt_rear_l", (surround, 0)),
                        ("alt_rear_r", (0, surround)), ("bass_send", (0, 0)),
                        ("impulse_send", (5000, 5000)), ("wet_only", (0, 0))):
        expected[name] = [value]
    for name in ("floor", "mute", "return_stop", "empty_routes", "release"):
        expected[name] = stereo([0, 0])
    expected["return"] = [(501, 0)] * 2
    expected.update(short_refills=stereo([1000, 4000, -500, -1500]), starved=stereo([0, 0]),
                    after_starvation=stereo([2000, 6000]), flush_deadline=stereo([200] * 512 + [0] * 4))
    for name, value in (("coincident", (surround, surround)), ("staged_position", (surround, surround)),
                        ("right_distance", (0, 2500)), ("staged_axes", (0, 2500)),
                        ("rotated_axes", (1768, 1768)), ("far_clamp", (0, 0)),
                        ("source_rolloff", (1667, 0)),
                        ("diagonal", (round(10000 * math.sqrt(.2)), round(10000 * math.sqrt(.8)))),
                        ("voice_input", (1000, 0)), ("voice_send_and_dry", (100, 1000)),
                        ("voice_input_paused", (0, 1000)), ("voice_input_cleared", (0, 1000))):
        expected[name] = [value] * 2
    expected.update(ordered=[(3000, 400)] * 2, ordered_levels=[(300, 400)] * 2,
                    packet_start=stereo([0, 1000, 2000]), packet_edge=stereo([4000]),
                    pitch_and_refill=stereo([6000, 8000, -4000, -2000, 1000, 0]),
                    # two voices that add up to 60,000, then to 30,000: the guard turns the first pair
                    # down to full scale and is one 48,000th of the way back at each frame after it
                    sum=stereo([32767, -32768, round(30000 * (32768 / 60000 + 1 / 48000)),
                                round(-30000 * (32768 / 60000 + 2 / 48000))]))
    return expected


def filter_reference(signal, hz, db, peak=False, quality=2, shifts=None):
    """What the caller's quantized parameters make of SIGNAL: a peaking section by its difference equation, or the
    low-pass as the loop of two integrators its two numbers belong to."""
    word = -32768 if hz < 30 else 0 if hz > 8000 else int(math.log(2 * math.sin(math.pi * hz / 48000)) * 5909.2788)
    out = []
    if not peak:
        inverse = min(65535, int(math.exp(-min(22.5, db) * .115129255) * 32768)) / 32768
        low = band = 0
        for i, x in enumerate(signal):
            step = 2 ** max(-8, min(0, word / 4096 + (shifts[i] if shifts else 0)))
            band += step * (x - low - max(10 ** (-22.5 / 20), min(2 - step, inverse)) * band)
            low += step * band
            out.append(low)
        return out
    w = 2 * max(math.pi * 30 / 48000, min(math.pi / 6, math.asin(2 ** (word / 4096) / 2)))
    delta = int(math.expm1(db * .115129255) * 8192)
    a = math.sqrt(1 + max(-8191, min(32767, delta)) / 8192)
    alpha = math.sin(w) / (2 * (1 + quality))
    x1 = x2 = y1 = y2 = 0
    for x in signal:
        y = ((1 + alpha * a) * x - 2 * math.cos(w) * x1 + (1 - alpha * a) * x2 +
             2 * math.cos(w) * y1 - (1 - alpha / a) * y2) / (1 + alpha / a)
        out.append(y)
        x2, x1, y2, y1 = x1, x, y1, y
    return out


def filter_cases():
    left = [12000] + [0] * 95
    right = [0] * 4 + [-8000] + [0] * 91
    def filtered(left_samples, right_samples):
        return list(zip(map(round, left_samples), map(round, right_samples)))

    low = filter_reference(left, 1200, 0)
    peak = filter_reference(left, 1200, 7.5, True)
    shared = filter_reference([9000] + [0] * 95, 1200, 0)
    ring = stereo(map(round, filter_reference([12000] + [0] * 126, 1200, 0)))
    return {
        "bypass": list(zip(left, right)), "lowpass": filtered(low, filter_reference(right, 6000, 3.5)),
        "equalizer": filtered(peak, filter_reference(right, 6000, -7.5, True)),
        "combined": stereo(map(round, filter_reference(low, 6000, -7.5, True))),
        "filter_limits": filtered(filter_reference(left, 10, 36), filter_reference(right, 10000, 3.5)),
        "buffer_filter": stereo(map(round, low[:17])), "switch_bypass": stereo([0] * 11),
        "shared_filter": stereo(map(round, shared[:1])), "shared_filter_tail": stereo(map(round, shared[1:])),
        "buffer_ring": ring, "stream_ring": ring,
    }


def tone(i):
    phase = i % 64
    return (phase - 16 if phase < 32 else 48 - phase) * 512


def modulation_cases():
    def lfo(age, delay):
        return math.sin(2 * math.pi * max(0, age // 32 - delay) / 128)

    phase = 0
    unit = 48000 * 4096
    pitched = []
    for i in range(4224):
        frame, frac = divmod(phase, unit)
        pitched.append(tone(frame) + (tone(frame + 1) - tone(frame)) * frac / unit)
        ratio = 2 ** (.5 * lfo(i, 3)) if i < 4160 else 1
        phase += int(unit * ratio + .5)
    shifts = [1.5 * lfo(i, 0) for i in range(4096)]
    modulated = filter_reference(pitched[:4096], 1200, 0, shifts=shifts)
    swept = filter_reference([tone(i) for i in range(2048)], 1200, 0, shifts=shifts)
    equalized = filter_reference(swept, 6000, -7.5, True)
    attack = [12000 * i / 512 for i in range(512)]
    release = [(512 - i) / 512 for i in range(512)]
    spans = {
        "pitch_on": pitched[:2109], "osc_pause": [0] * 47, "pitch_resume": pitched[2109:4160],
        "pitch_reset": pitched[4160:],
        "combined_oscillators": [v * 10 ** (-3 * lfo(i, 0) / 20) for i, v in enumerate(modulated)],
        "moving_lowpass_fixed_peak": [v * 10 ** (-3 * lfo(i, 0) / 20) for i, v in enumerate(equalized)],
        "attack": attack, "sustain": [12000] * 53, "release_gain": [12000 * x for x in release] + [0] * 3,
        "new_attack": attack[:197], "release_during_attack": [attack[197] * x for x in release] + [0] * 2,
    }
    return {name: stereo(map(round, values)) for name, values in spans.items()}


def dulled(signal, levels):
    """SIGNAL with its lows at one level and its highs, at 5,000 Hz, at another. LEVELS has the two for each sample, as
    parts: a one-pole low-pass with a zero at half the rate, or, for two equal ones, no filter (its state follows)."""
    previous = low = 0
    for x, (bass, treble) in zip(signal, levels):
        part = max(.001, treble / bass)
        split = 7 if part == 1 else math.tan(math.pi * 5000 / 48000) * part / math.sqrt(1 - part * part)
        low = (split * (x + previous) + (1 - split) * low) / (1 + split)
        previous = x
        yield bass * (x if part == 1 else low)


def environment_cases():
    signals = {}
    # DC plus a tone at Nyquist. The low-pass keeps its history through the
    # committed setting changes.
    cases = [("open_direct", 64, 1, 0, 0), ("obstructed_direct", 97, 10 ** (-600 / 2000), 0, -2000),
             ("occluded_direct", 95, 10 ** (-600 / 2000), -600, -4700), ("muted_direct", 16, 0, -600, -4700)]
    levels = [(10 ** (low / 2000), 10 ** (high / 2000)) for _, count, _, low, high in cases for _ in range(count)]
    direct = dulled([12000, 0] * 136, levels)
    for name, count, base, _, _ in cases:
        signals[name] = stereo([round(base * next(direct)) for _ in range(count)])
    wet = dulled(([12000, 0] * 64)[:127], [(10 ** (-1100 / 2000), 10 ** (-2800 / 2000))] * 127)
    signals["occluded_wet"] = stereo(map(round, dulled(wet, [(1, 10 ** (-600 / 2000))] * 127)))
    source = filter_reference([12000] + [0] * 191, 2400, 6)
    direct = dulled(source, [(10 ** ((-602 - 602 / 4) / 2000), 10 ** ((-602 - 249 - 1204 - 602) / 2000))] * 192)
    room = dulled(source, [(10 ** ((-1804 - 602 / 4) / 2000), 10 ** ((-1804 - 1804 - 602) / 2000))] * 192)
    # Bin 0 takes the direct path to the left; bin 10 feeds only the room.
    signals["game_environment"] = [(round((d + r) / math.sqrt(2)), round(r / math.sqrt(2)))
                                   for d, r in zip(direct, room)]
    return signals


# The rooms' late field, as reverb.c has it: eight lines, where along them the
# two ears in front listen, the line each ear turns over, and which mix of the
# lines' ends feeds each line.
LINES = (1429, 1723, 1877, 2137, 1493, 1747, 1933, 2203)
LINE_PLACES = (0, .26, .47, .61, .03, .22, .43, .65)
LINE_SIGNS = (1, 1, -1, 1, 1, -1, 1, 1)
LINE_MIX = (2, 4, 7, 6, 1, 0, 3, 5)


def late_level(lengths, decay):
    """What an ear's four lines are turned down by: the late level names the whole field's loudness, whatever the DECAY
    time (in seconds) is. Every line has the click's power once, and an eighth of what all the ends give back."""
    kept = sum(.001 ** (2 * length / (48000 * decay)) for length in lengths) / 8
    return (4 * (1 + kept / (1 - kept))) ** -.5


def late_field(click, start, decay, frames):
    """What the two ears in front get of a CLICK whose late field begins at frame START, with no diffusion, no density
    and a DECAY time (in seconds) that is the same for all tones, worked out frame by frame. A mix takes the same part
    of every end, turned over where the two numbers have an odd count of ones in common."""
    gains = [.001 ** (length / (48000 * decay)) / math.sqrt(8) for length in LINES]
    turned = [[-1 if bin(row & end).count("1") % 2 else 1 for end in range(8)] for row in LINE_MIX]
    lines = [[0.] * frames for _ in LINES]
    for i in range(start, frames):
        ends = [g * line[i - length] if i >= length else 0 for g, line, length in zip(gains, lines, LINES)]
        for line, signs in zip(lines, turned):
            line[i] = sum(map(operator.mul, signs, ends)) + (click if i == start else 0)
    level = late_level(LINES, decay)
    places = [round(length * place) for length, place in zip(LINES, LINE_PLACES)]
    return [[level * sum(LINE_SIGNS[k] * lines[k][i - places[k]] for k in ear if i >= places[k]) for i in range(frames)]
            for ear in (range(4), range(4, 8))]


def room_cases():
    impulse = [0] * 96
    impulse[48] = 12000
    signals = {"early_wet": stereo(impulse)}
    signals["late_tail"] = list(zip(*(map(round, ear) for ear in late_field(12000, 96, .2, 24576))))
    signals["diffuse_tail"] = None
    signals["before_reload"] = None
    for name, count in (("room_floor", 5000), ("cleared_tail", 2300), ("reloaded_tail", 2300)):
        signals[name] = stereo([0] * count)
    for name in ("two_returns", "stopped_return"):
        values = stereo([0] * 128)
        if name == "two_returns":
            values[48] = (round(12000 * 10 ** -.3), 0)
        values[96] = (0, 1200)
        signals[name] = values
    signals["room_distance"] = stereo([round(12000 / math.sqrt(2) / 6), 0])
    return signals


def velocity_cases():
    def single(value):
        return struct.unpack("<f", struct.pack("<f", value))[0]
    signals = {}
    unit = 48000 * 4096
    speed = single(111.548553)
    for name, source, listener, scale in (
        ("stationary", 0, 0, 1), ("approaching", -32, 10, 1), ("receding", 65, -8, .5),
        ("zero_scale", 65, -8, 0), ("upper_doppler", -200, 0, 1), ("lower_doppler", 100, -110, 1),
    ):
        ratio = single(single(speed + listener) / max(.001, single(speed + source)))
        cents = single(single(math.log(max(.125, min(4, ratio)))) * single(1731.234))
        pitch = int(single(single(scale * cents * single(4096 / 1200)) - 501))
        step = round(unit * 2 ** (pitch / 4096))
        values = []
        for i in range(257):
            frame, fraction = divmod(i * step, unit)
            values.append(round(tone(frame) + (tone(frame + 1) - tone(frame)) * fraction / unit))
        signals[name] = stereo(values)
    return signals


def wave_samples(path):
    data = path.read_bytes()
    header = (b"RIFF", len(data) - 8, b"WAVE", b"fmt ", 16, 1, 2, 48000, 192000, 4, 16,
              b"data", len(data) - 44)
    if len(data) < 44 or len(data) % 4 or struct.unpack_from("<4sI4s4sIHHIIHH4sI", data) != header:
        raise RuntimeError(f"invalid stereo wave header or sizes in {path.name}")
    return list(struct.iter_unpack("<hh", data[44:]))


def capture(program, args, directory, env, log):
    result = subprocess.run([OUT / program, *args], cwd=directory, env=env, capture_output=True,
                            text=True, timeout=15)
    log.write(result.stdout + result.stderr)
    if result.returncode or "DONE" not in result.stdout.splitlines():
        raise RuntimeError(f"{program} capture failed: " + (result.stderr or result.stdout)[-2000:])
    return result


def check_impulse(samples, markers):
    start, stop = map(int, markers)
    if not 0 <= start <= stop <= len(samples) or stop - start < 48000:
        raise RuntimeError("game capture lacks a full second of the impulse")
    # The 255-to-0 wrap spans 48 output frames. Its final step is unique in the ramp.
    cycle = next((i for i in range(start + 1, stop) if samples[i] == (-16384, -16384) and
                  samples[i - 1][0] == round(-16384 + 255 * 128 / 48)), None)
    if cycle is None:
        raise RuntimeError("game impulse wrap or gain differs")
    def f32(x):
        return struct.unpack("<f", struct.pack("<f", x))[0]
    curve = [round(f32(f32(i * f32(0.001)) * 255)) for i in range(1000)]
    for i in range(start, stop):
        index, sub = divmod((i - cycle) % 48000, 48)
        sample = round(128 * (curve[index] - 128 + (curve[(index + 1) % 1000] - curve[index]) * sub / 48))
        if samples[i] != (sample, sample):
            raise RuntimeError(f"game impulse frame {i - start}: got {samples[i]}, expected {(sample, sample)}")
    return stop - start


def check_cached_packet(samples, output, channels):
    markers = re.search(rf"^CACHED {channels} (\d+) (\d+)$", output, re.M)
    if not markers:
        raise RuntimeError(f"missing game cache interval for {channels} channels")
    start, stop = map(int, markers.groups())
    if not 0 <= start <= stop <= len(samples) or stop - start != 215 * 48:
        raise RuntimeError(f"game cache interval differs for {channels} channels")

    first, second = (4096, 4096), (-8192, -8192)
    if channels == 2:
        first, second = (4096, -2048), (-8192, 1024)
    boundary, frames = 72 * 64, 144 * 64
    for i, actual in enumerate(samples[start:stop]):
        source, fraction = divmod(i * 44100, 48000)
        if source == boundary - 1:
            expected = tuple(a + round((b - a) * fraction / 48000) for a, b in zip(first, second))
        elif source < boundary:
            expected = first
        elif source < frames:
            expected = second
        else:
            expected = (0, 0)
        if actual != expected:
            raise RuntimeError(f"game cache frame {i} ({channels} channels): got {actual}, expected {expected}")


def output_checks(env, log):
    expected = mix_reference()
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        directory = Path(tmp)
        default = capture("mixer_test", [], directory, env, log)
        if list(directory.iterdir()) or default.stderr or "OUTPUT 0 0" not in default.stdout.splitlines():
            raise RuntimeError("default output produced a file or diagnostic")
        wave = directory / "mix.wav"
        recording = dict(env, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_OUTPUT="pulse")
        result = capture("mixer_test", [], directory, recording, log)
        if "OUTPUT 0 1" not in result.stdout.splitlines():
            raise RuntimeError("wave selection also opened a host output")
        samples = wave_samples(wave)
        spans = re.findall(r"^SPAN (\w+) (\d+) (\d+)$", result.stdout, re.M)
        if len(spans) != len(expected) or {s[0] for s in spans} != expected.keys():
            raise RuntimeError("mixer spans differ from the sample reference")
        end = 0
        for name, start, count in spans:
            start, count = int(start), int(count)
            values = expected[name]
            if start != end or len(values) != count or start + count > len(samples):
                raise RuntimeError(f"{name}: invalid output extent")
            for i, value in enumerate(values):
                if samples[start + i] != value:
                    raise RuntimeError(f"{name} frame {i}: got {samples[start + i]}, expected {value}")
            end += count
        if end != len(samples):
            raise RuntimeError("extra frames at wave close")
        wave.replace(OUT / "mix-check.wav")
        result = capture("game_test", ["capture"], directory, recording, log)
        samples = wave_samples(wave)
        markers = re.search(r"^IMPULSE (\d+) (\d+)$", result.stdout, re.M)
        if not markers:
            raise RuntimeError("missing game impulse interval")
        matched = check_impulse(samples, markers.groups())
        for channels in (1, 2):
            check_cached_packet(samples, result.stdout, channels)
        wave.replace(OUT / "game-impulse.wav")
        for args, frames in (([], []), (["samples"], expected["sum"] + stereo([0] * 257))):
            run([OUT / "mixer_test", "cut", *args], log, env=recording)
            if wave_samples(wave) != frames:
                raise RuntimeError("interrupted capture differs from the completed mixer writes")
        pulse_env = dict(env, HALO2_PORT_SOUND_OUTPUT="pulse", PULSE_COOKIE=str(directory / "cookie"),
                         XDG_CONFIG_HOME=str(directory / "config"))
        config = directory / "client.conf"
        config.write_text("# Disable server startup during the connection check.\nautospawn = no\n")
        pulse_env["PULSE_CLIENTCONFIG"] = str(config)
        fallback = capture("mixer_test", ["host"], directory, dict(pulse_env, SOUND_TEST_HIDE_PULSE="1"), log)
        notice = "sound: PulseAudio unavailable, using silence"
        if fallback.stderr.splitlines() != [notice] or "HOST 1 0" not in fallback.stdout.splitlines():
            raise RuntimeError("missing host library did not fall back to silence with one message")
        host = capture("mixer_test", ["host"], directory, pulse_env, log)
        # with no server the output waits for one (round 305)
        waits = "sound: pulse output: no sound device now, silence until one opens"
        if "HOST 1 1" in host.stdout.splitlines() and host.stderr.splitlines() in ([], [waits]):
            pulse_result = "no server, the output waits for one" if host.stderr else "open"
        elif "HOST 1 0" in host.stdout.splitlines() and host.stderr.splitlines() == [notice]:
            pulse_result = "unavailable, silent fallback"
        else:
            raise RuntimeError("host open/close check failed: " + host.stderr)
    return [f"mix: {len(expected)} of {len(expected)} stereo spans match ({end} frames)",
            f"output: 9 of 9 passed (default silence, wave selection, two headers, {matched} game impulse frames, mono and stereo cache, "
            "interrupted empty and populated captures)",
            f"host: 2 of 2 passed (missing-library fallback and installed-library open/close: {pulse_result})"]


# ---- The host outputs (alsa.c, pulse.c, output_windows.c, host_output.c and
# the output table in output.c): each output against a stand-in of its
# library (outputs_test_library.c) that records what it is given, driven by
# the mixer's own fixtures on Linux and by outputs_test.c on both hosts. No
# check needs a sound card or a sound server.
OUTPUT_FILES = ("output.c", "host_output.c", "pulse.c", "alsa.c", "output_windows.c")
OUTPUT_VARIABLES = ("HALO2_PORT_SOUND_PULSE_LIBRARY", "HALO2_PORT_SOUND_ALSA_LIBRARY", "HALO2_PORT_SOUND_ALSA_DEVICE",
                    "HALO2_PORT_SOUND_WINDOWS_LIBRARY", "HALO2_PORT_SOUND_QUEUE_MS", "SOUND_STAND_IN_RECORD",
                    "SOUND_STAND_IN_SLOW", "SOUND_STAND_IN_REFUSE", "SOUND_STAND_IN_FAIL_AFTER",
                    "SOUND_STAND_IN_HOLD", "HALO2_PORT_SOUND_TICK_MS", "SOUND_STAND_IN_PPM",
                    "HALO2_PORT_SOUND_FOLLOW", "HALO2_PORT_SOUND_CHANNELS",
                    "HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY", "SOUND_STAND_IN_SPEAKERS", "SOUND_STAND_IN_LOSE",
                    "SOUND_STAND_IN_LOST", "SOUND_STAND_IN_STALL", "SOUND_STAND_IN_APPEND")
STAND_IN_CC = ["clang", "--target=i686-linux-gnu", "-m32", "-std=c99", "-O1", "-shared", "-fPIC", "-Wall", "-Wextra",
               "-Werror", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64"]
# The Windows stand-in: a DLL whose calls test.py exports under the names
# output_windows.c finds (the export name and the object's name): the wave
# calls, and the component library's four calls of the speaker question
# (every Windows run names it for that question too, so none asks Wine's own).
WINDOWS_STAND_IN = "port_test_sound_wave.dll"
WINDOWS_STAND_IN_EXPORTS = {"waveOutOpen": "_stand_in_open@24", "waveOutPrepareHeader": "_stand_in_prepare@12",
                            "waveOutUnprepareHeader": "_stand_in_unprepare@12", "waveOutWrite": "_stand_in_write@12",
                            "waveOutReset": "_stand_in_reset@4", "waveOutClose": "_stand_in_close@4",
                            "waveOutPause": "_stand_in_pause@4", "waveOutRestart": "_stand_in_restart@4",
                            "CoInitializeEx": "_stand_in_setup@8", "CoUninitialize": "_stand_in_let_go@0",
                            "CoCreateInstance": "_stand_in_make@20", "CoTaskMemFree": "_stand_in_free@4",
                            # and the music decoder's one call (music_test_library.c)
                            "DllGetClassObject": "_stand_in_class@12"}
# A write of the mixer's only copies its block into the queue, so it takes
# well under LONGEST_WRITE_US, however slow the host. A busy machine holds
# the mixer's thread up now and then, most under Wine (at a load near 100,
# a write of 79 to 155 ms in runs of 400 to 550, and up to 41 ms in a
# minute's 11,000), so a
# run may have one write in a hundred over that (at least one), a minute
# one in a thousand, and no write LONGEST_WRITE_EVER_US or more: the
# held-host check holds the host twice as long, so a mixer that waited
# for it would fail there.
LONGEST_WRITE_US = 20000
LONG_WRITES_PER_HUNDRED = 1
LONG_WRITES_PER_THOUSAND = 1
LONGEST_WRITE_EVER_US = 500000
# What each output keeps with its host ahead of what plays (its reserve,
# in microseconds): the server's target fill and the kernel library's
# latency, 50 ms; the wave output's ten blocks of 10 ms. A host runs dry
# only when the output's thread, or under Wine the stand-in DLL's own
# device thread that gives the blocks back, is held up about that long.
# The stand-in lists, with each dry spell, how long since the output's
# write before it and the most it held in hand after any of the output's
# last ten writes. On a busy machine that happens now and then: at a load
# near 100 (the machine's own, or twelve busy loops sharing the program's
# four CPUs) a Windows minute ran dry 0 to 3 times, 1 to 35 ms each; with
# the program's threads given a CPU only every 12 to 25 ms (twelve busy
# loops on its two CPUs) 1 to 91 times, up to 98 ms each and 644 ms in
# all, the stand-in's own device thread late 20 ms or more up to 403
# times. So
# a minute's dry spells pass as hold-ups when each is under
# LONGEST_HOLD_UP_US and all together under HOLD_UPS_TOTAL_US; a queue
# that held its frames back again after a dry spell would hold them for
# its lead, 2 s in the minute.
OUTPUT_RESERVE_US = {"alsa": 50000, "pulse": 50000, "windows": 100000}
LONGEST_HOLD_UP_US = 200000
HOLD_UPS_TOTAL_US = 1000000
# The held host: the output's sixteenth host write held up HELD_HOST_MS
# (from about 1.65 s, once the wave device plays: it is held paused until
# it has its ten blocks, and a paused device is never dry) while the mixer
# brings numbered frames every 20 ms for 2.6 s through a 3,000 ms queue (a
# lead of 1.5 s; 2.5 s queued at most, so nothing is dropped): the mixer's
# writes stay short, every frame reaches the host in order, and the
# stand-in shows one dry spell, which came HELD_HOST_MS or more after the
# write before it, with at least IN_HAND_SHARE of the output's reserve in
# hand before it.
IN_HAND_SHARE = 0.6
HELD_HOST_MS = 1000
HELD_HOST_FRAMES = 124800
HELD_HOST_ARGUMENTS = ["passes", str(HELD_HOST_FRAMES), "20"]
HELD_HOST_SETTINGS = {"HALO2_PORT_SOUND_QUEUE_MS": "3000", "SOUND_STAND_IN_HOLD": f"15:{HELD_HOST_MS}"}
# A pause of the mixer longer than the queue's lead (the game's frames,
# once a sound update each, took 4 to 7 s on Linux in round 252's menus,
# longer than an 8,000 ms queue's lead of 4 s): a first pass of 0.5 s,
# then 3 s through a 4,000 ms queue (a lead of 2 s), then passes of 0.5
# and 2.5 s, each pass's frames spread over 200 ms, as the game's mixer
# takes a while to render a long pause. The host runs dry once, for about
# the second the pause is longer than the lead: the queue ends its hold as
# soon as a lead's worth of the burst is in, where a queue that took the
# burst's first block for new frames and held it a whole lead more left
# the host dry for about 2.5 s. The host is then as far behind as the
# pause was, so the shorter pauses after it leave no gap (a busy machine's
# hold-ups apart); every frame arrives in order and none is dropped.
LONG_PAUSE_FRAMES = 456000
LONG_PAUSE_ARGUMENTS = ["passes", str(LONG_PAUSE_FRAMES), "500,3000,500,2500,500,2500", "200"]
LONG_PAUSE_SETTINGS = {"HALO2_PORT_SOUND_QUEUE_MS": "4000"}
LONG_PAUSE_FIRST_FRAMES = 24000
LONG_PAUSE_SHORTFALL_US = 1000000
LONG_PAUSE_MOST_US = 1500000
# The game capture brings up to 1.03 s at once: a 2 s queue keeps it whole.
WHOLE_QUEUE_MS = "2000"
# The game's mixer while its frames come slower than one a second (whole-game
# runs measured 0.6 to 0.8 a second): once a pass, everything since the last
# pass at once, the pass lengths (ms) going round. A minute of it through a
# queue whose lead (half the setting, 2 s) is longer than every pass must
# reach the host whole, with no gap; a quarter of a minute through the
# default queue gives one counted underrun a pass and keeps the clock.
SLOW_PASSES_MS = "1250,1700,1100,1450,1350"
MINUTE_FRAMES = 60 * 48000
SLOW_QUEUE_MS = "4000"
CONTRAST_FRAMES = 15 * 48000
# A device whose own clock is off the host's (the stand-in's
# SOUND_STAND_IN_PPM; real cards are tens of parts in a million off, a few
# thousand at most): DRIFT_PPM fast and as slow, a minute of numbered
# frames brought every 10 ms, as the device's clock brings them, through
# the default queue. Followed (host_output.c), the stream stays whole:
# every frame in order but for single frames repeated (the fast device) or
# left out (the slow one), DRIFT_LEAST_SHARE or more of the drift that is
# owed (below) and no more than all of it with DRIFT_SPARE_FRAMES, the
# counts said at the end, nothing dropped and no gap but a busy machine's
# hold-ups. (The queue
# starts after two 5 s windows beyond a quarter of its lead, about 20 s in,
# and then keeps about 2,000 frames from where it settled, so 65 to 72% of
# the drift was followed at a load of 200.) On a busy machine a device
# that runs dry waits, which gives back the frames it had played too many
# of, and the following may start again; so what must be made up is
# counted in the samples the device took, not taken from the time
# (drift_owed): of each stretch with no dry spell and no skip in it only
# the drift past its first EDGE_REARM_FRAMES, less, for the fast device,
# what the dry spells before it gave back. The same spells put a slow
# device further behind, and both devices' levels above where they
# settled, so with a spell seen frames may be left out for the fast one and
# more than the drift for the slow one, and skips the machine caused pass
# as they do through the least queue below (a slow device's queue is fuller
# than its lead, so a hold-up shorter than the host's reserve can fill it:
# such a skip passes with no spell when the following has what it owes).
# (Until round 351 the whole
# minute's share was asked whatever the machine did, which failed on a
# loaded one, now and then with no dry spell at all: while the mixer's
# thread is held up the level looks lower, and one that settled so in the
# first window is followed later; 4,059 of 8,640 frames came with 40 busy
# loops on the program's one CPU. follow_test.c now holds the following
# itself to its counts, on a clock no machine can hold up.) Not followed
# (HALO2_PORT_SOUND_FOLLOW=0), the same minute runs the fast device dry
# from about 33 s on (24 underruns through the kernel library) and has
# about 4,800 of the oldest frames skipped for the slow one (at about 47 s).
DRIFT_PPM = 3000
DRIFT_FRAMES = MINUTE_FRAMES
DRIFT_ARGUMENTS = ["passes", str(DRIFT_FRAMES), "10"]
DRIFT_LEAST_SHARE = 0.5
# The wave output's device takes the whole default lead (its ten blocks,
# 100 ms), so through the default queue a fast device's drift comes out of
# the device's own reserve; under Wine at a load near 200 a held-up thread
# then ran it dry before the queue had started to follow (about 20 s in at
# DRIFT_PPM), and each refill to ten blocks put the level back where it
# had settled (one run in two followed nothing). Through 400 ms the queue
# keeps 100 ms of its own ahead of the device for the drift to come from.
DRIFT_WINDOWS_QUEUE_MS = "400"
DRIFT_SPARE_FRAMES = 1000
# The following at the queue's two limits (host_output.c). Through the
# most, EDGE_MOST_QUEUE_MS (a lead of 5 s), a minute DRIFT_PPM fast or
# slow moves the level 8,640 frames, far inside the lead and under the
# start distance (a quarter of the lead, 60,000 frames): the host takes
# every frame as the mixer made it, in order, nothing dropped, nothing
# left out or repeated, nothing said but a busy machine's hold-ups.
# Through the least, EDGE_LEAST_QUEUE_MS (a lead of 20 ms; the host's own
# 50 ms holds most of the level), a device EDGE_SLOW_PPM slow is followed
# with single frames left out, DRIFT_LEAST_SHARE of the minute's 2,880
# frames of drift or more (2,008 to 2,266 in six runs at a load near 120,
# 2,053 to 2,348 in eight at once at 143 to 165), and nothing dropped. (A
# fast device through the least queue runs the host dry now and then
# instead, and each dry spell gives the level back, so the following
# cannot see it: host_output.c's note.)
EDGE_MOST_QUEUE_MS = "10000"
EDGE_LEAST_QUEUE_MS = "40"
EDGE_SLOW_PPM = -1000
# Through the least queue the slow device's level has used most of the
# queue's spare 20 ms by the time the following starts (two windows past one
# host write's distance, about 20 s in), so a thread the machine holds up
# then for 18 ms or so has the queue skip its oldest frames: in a full test
# at a load near 136 one run had two skips of about a lead (962 and 1,089
# frames) beside 4 dry spells and 903 frames left out. Such skips pass when
# a dry spell was seen and they are the frames the output says it dropped. A
# skip cuts the queue to its lead and the following takes its level again
# from the next window, so, as from the start of a run, it leaves nothing
# out until the end of the third to fifth window of 5 s (15 to 25 s after
# the skip in eighteen runs at a load near 180, three of them with a skip),
# at most EDGE_REARM_FRAMES; the following must then have left out
# DRIFT_LEAST_SHARE of the drift that came after that (none with the
# following off). In a full test at a load near 181 one run had three skips
# beside 3 dry spells and left out 153 frames, too few for a last skip
# earlier than about 30 s in (until 2026-12-16 the check asked a quarter of
# the whole minute's drift, 720 frames, which a skip late in the minute
# leaves no time for). What was left out and skipped together must be no
# more than the drift, the dry spells' frames and DRIFT_SPARE_FRAMES. (A
# device that ran dry is behind by the spell, so the level is that much
# higher, and the following and the skips take that out too: in a full test
# at a load near 171 one run left out 1,917 frames and skipped 2,089 beside
# 6 dry spells of 38 ms in all, 1,824 frames.)
EDGE_REARM_FRAMES = 25 * (MINUTE_FRAMES // 60)
# The stand-ins time each write the device takes. With no drift asked for,
# each write's time once dropped its part of a microsecond, so through the
# wave output's short blocks (its device holds the whole lead, so the queue
# hands on what each of the mixer's writes brings) the device played 15 to
# 20 parts in a million fast, and 1,500 s level runs under Wine had their
# following repeat 657 to 666 frames for a drift the device did not have. The
# stand-ins now carry that part from one write to the next and list each
# device's frames and their time at its close; with no drift asked for,
# the runs of the slow minute, the device clock and the device order must
# give the frames their time to within this. (Before, the clock part's 9 s
# through the wave stand-in came out 102 to 110 us short, 11 to 12 parts in
# a million; the slow minute's writes are all whole blocks and came out
# exact.)
PACE_SPARE_US = 1
# The queue's setting, HALO2_PORT_SOUND_QUEUE_MS, at and past its limits
# (QUEUE_LIMITS_MS, host_output.c's least and most): a second of numbered
# frames at once with the host's first write held SETTING_HOLD, so the
# queue alone keeps the burst. The frames taken must be what the queue the
# setting gives can keep (from its lead, half the setting, to the whole of
# it, and the one write held), in order with the newest last, the rest
# counted as dropped; a setting taken otherwise than given (past a limit,
# or not a whole number: the default) is said once.
QUEUE_LIMITS_MS = (40, 10000)
QUEUE_DEFAULT_MS = 200
QUEUE_SETTINGS = (("40", 40), ("10000", 10000), ("39", 40), ("99999999999", 10000), ("lots", QUEUE_DEFAULT_MS),
                  ("-20", QUEUE_DEFAULT_MS), ("250ms", QUEUE_DEFAULT_MS))
SETTING_BURST = 48000
SETTING_HOLD = "0:300"
HOST_WRITE_FRAMES = 480  # the most one host write takes (host_output.h: 10 ms)
# Wine's own wave calls are run with every Wine sound driver switched off
# for the process, so nothing can play on the machine, and once more with
# only the kernel sound library's driver, on a configuration of that library
# whose one device is its null device, which takes samples and plays nothing
# (the driver writes only zeros there too). The settings below are the
# environment names Wine and that library read.
WINE_NO_SOUND = {"WINEDLLOVERRIDES": "winepulse.drv,winealsa.drv,wineoss.drv,winecoreaudio.drv=d",
                 "PULSE_SERVER": "unix:/nonexistent/port-sound-test"}
WINE_NULL_DEVICE = {"WINEDLLOVERRIDES": "winepulse.drv,wineoss.drv,winecoreaudio.drv=d",
                    "PULSE_SERVER": "unix:/nonexistent/port-sound-test"}
NULL_DEVICE_CONFIG = "pcm.!default {\n    type null\n}\n"
# The Windows burst that ended with signal 11 once in three test runs
# (round 248). Under Wine on a busy host a program is now and then ended
# with a fault of Wine's own when it ends while one of its threads is
# starting or ending: the start-up's time limit's thread starts just before
# main (98 runs in 1,200 of a program that ends at once), and the queue's
# thread and the wave stand-in's device thread used to end at each close
# (2 in 1,200). And the output unloaded its library at the close, while the
# stand-in's device thread could still be in the library's code (the
# runtime's threads run their last instructions after the join has
# returned): never more than 3 in 1,200, but every time once that thread's
# end was held up. Now the two threads start once and stay, the output
# keeps its library loaded, and outputs_test.exe keeps its own time limit
# (WINDOWS_LIMIT, a thread that runs before anything else starts) in place
# of the start-up's. Checked: the stand-in's device thread stays in its
# code after the close (it always does now) while the program waits
# LINGER_WAIT_MS more, and the burst itself REPEAT_RUNS times,
# REPEAT_AT_ONCE at a time.
WINDOWS_LIMIT = ["limit", "300"]
LINGER_WAIT_MS = "300"
# A device that goes away (a headset pulled out) and one that is not there
# when the game starts: LOST_FRAMES numbered frames as the game's mixer
# brings them, every 20 ms, while the wave stand-in is without a device from
# its LOST_AFTER'th write (or from the start) for LOST_MS. The output asks for a
# device every second (host_output.c, reopen_ms), so one plays again
# within about a second of the time it can: the frames taken are in order,
# with one gap, up to the last one. The gap is what came while there was no
# device but for the newest the queue kept, plus, for a device that only
# stopped, the output's patience with it (wave_patience_ms, 2 s) and the ten
# blocks it had. LOST_SLACK_MS is a busy machine's.
LOST_FRAMES = 336000
LOST_AFTER = 100
# A Windows PC's timer ticks every 15.6 ms unless a program asks for finer
# ticks, and a sleep lasts to the end of a tick. The output looks for a stuck
# device's blocks between sleeps of 1 ms, so one run has every sleep last a
# whole tick: a patience counted in sleeps would be 31 s there, not 2.
COARSE_TICK_US = "15625"
LOST_MS = 1500
LOST_SLACK_MS = 1200
LOST_KINDS = {"write": (LOST_MS, "the next write refused"),
              "stuck": (LOST_MS, "nothing given back, the reset and the close failing"),
              "absent": (LOST_MS, "none from the start"),
              "taken": (LOST_MS, "another program's from the start"),
              "halfway": (LOST_MS, "one that opens and then refuses, from the start")}
# The two Linux outputs (since round 302): a card or a server that goes
# while the game runs, and for the kernel library a card that opens again
# before it takes a format. One that is not there at the start still leaves
# the choice to the next output, or to silence.
LOST_LINUX = {"alsa": {"write": "the next write refused", "shape": "the next write refused, then its format",
                       "absent": "no card from the start"},
              "pulse": {"write": "the next write refused", "absent": "no server from the start"}}
# auto with neither a server nor a card at the start (round 305): (what
# comes, the settings, the output that must play then, the one named first)
LOST_AUTO = [("the server comes", {}, "pulse"),
             ("a card comes, and no server", {"SOUND_STAND_IN_REFUSE": "pulse"}, "alsa")]
LOST_LINE = "sound: windows output: no sound device now, silence until one opens"
FOUND_LINE = "sound: windows output: a sound device opened, playing on it"
REPEAT_RUNS = 48
REPEAT_AT_ONCE = 12


def numbered(first, count):
    return [((i & 0x7fff), (i >> 15)) for i in range(first, first + count)]


def recorded(path):
    return list(struct.iter_unpack("<hh", path.read_bytes())) if path.exists() else []


def numbered_bytes(first, count):
    """Numbered frames as the stand-ins record them (little-endian words)."""
    samples = array.array("h", bytes(4 * count))
    samples[0::2] = array.array("h", (i & 0x7fff for i in range(first, first + count)))
    samples[1::2] = array.array("h", (i >> 15 for i in range(first, first + count)))
    if sys.byteorder != "little":
        samples.byteswap()
    return samples.tobytes()


def frame_numbers(path):
    """The numbers of the numbered frames a stand-in took."""
    samples = array.array("h", path.read_bytes() if path.exists() else b"")
    if sys.byteorder != "little":
        samples.byteswap()
    return [left + (right << 15) for left, right in zip(samples[0::2], samples[1::2])]


class OutputRun:
    """One run of an output: its standard output and error lines, what the
    stand-in took and the calls it saw. A long run's frames stay in the
    file (frames is then None)."""
    def __init__(self, stdout, stderr, record, parse=True):
        self.stdout = stdout.replace("\r", "").splitlines()
        # the Windows start-up says once that it calls main
        self.stderr = [line for line in stderr.replace("\r", "").splitlines()
                       if line.strip() and not line.startswith("port windows: start-up done")]
        self.record = record
        self.frames = recorded(record) if parse else None
        calls = Path(str(record) + ".calls")
        self.calls = calls.read_text().splitlines() if calls.exists() else []

    def value(self, key):
        line = next((l for l in self.stdout if l.startswith(key + " ")), None)
        return line.split()[1:] if line else None

    def dry(self, note):
        """The stand-in's dry spells: (microseconds, frames taken before)."""
        return [tuple(map(int, c.split()[1:3])) for c in self.calls if (c.split() or [""])[0] == note]

    def spells(self, note):
        """The stand-in's dry spells with their hold-up fields: (dry,
        frames taken before, since the write before, most in hand), all
        but the frames in microseconds."""
        return [tuple(map(int, c.split()[1:5])) for c in self.calls
                if (c.split() or [""])[0] == note and len(c.split()) >= 5]

    def plain_calls(self):
        """The calls without the dry spells, the recoveries, the wave
        device's pauses until it has its blocks and the pace lines."""
        return [c for c in self.calls
                if (c.split() or [""])[0] not in ("underrun", "dry", "recover", "pause", "restart", "late", "pace")]

    def paces(self):
        """The stand-in's pace lines, one a device: (frames given a time
        to play, those times added up in microseconds)."""
        return [(int(c.split()[1]), int(c.split()[2])) for c in self.calls
                if c.startswith("pace ") and len(c.split()) == 3]

    def counts(self, name):
        """(underruns, dropped) from the end-of-run line, (0, 0) without one."""
        for line in self.stderr:
            match = re.fullmatch(rf"sound: {name} output: (\d+) underruns, (\d+) frames dropped", line)
            if match:
                return int(match[1]), int(match[2])
        return 0, 0


def write_problems(writes, per=100, allowed=LONG_WRITES_PER_HUNDRED):
    """The mixer's writes (outputs_test's WRITES line: how many, the
    longest, those over LONGEST_WRITE_US): `allowed` in `per` over that (at
    least one), none LONGEST_WRITE_EVER_US or longer."""
    if not writes or len(writes) < 3:
        return ["no WRITES line"]
    count, longest, slow = int(writes[0]), int(writes[1]), int(writes[2])
    problems = []
    if slow > max(1, count * allowed // per):
        problems.append(f"{slow} of {count} writes over {LONGEST_WRITE_US // 1000} ms")
    if longest >= LONGEST_WRITE_EVER_US:
        problems.append(f"a write took {longest} us")
    return problems


def write_text(writes):
    """The mixer's writes in words, for a check's label."""
    if not writes or len(writes) < 3:
        return "no writes"
    text = f"longest write {writes[1]} us"
    return text if writes[2] == "0" else text + f", {writes[2]} of {writes[0]} over {LONGEST_WRITE_US // 1000} ms"


def pace_problems(run, devices=1):
    """A stand-in on the host's clock (PACE_SPARE_US's note): each of the
    run's devices gave its frames their time at 48 kHz to within
    PACE_SPARE_US."""
    paces = run.paces()
    if len(paces) != devices or any(abs(us - frames * 1000000 / 48000) > PACE_SPARE_US for frames, us in paces):
        return [f"the stand-in's pace (frames, microseconds): {paces[:4]}"]
    return []


def hold_up_problems(spells):
    """Dry spells a busy machine may cause (OUTPUT_RESERVE_US's note):
    each under LONGEST_HOLD_UP_US, all together under HOLD_UPS_TOTAL_US."""
    problems = []
    long_ = [s for s in spells if s[0] >= LONGEST_HOLD_UP_US]
    if long_:
        problems.append(f"dry spells of {LONGEST_HOLD_UP_US // 1000} ms or more (us, frames, since the write "
                        f"before, in hand): {long_[:5]}")
    if sum(s[0] for s in spells) >= HOLD_UPS_TOTAL_US:
        problems.append(f"{len(spells)} dry spells, {sum(s[0] for s in spells)} us in all: {spells[:5]}")
    return problems


def hold_up_text(spells):
    """Dry spells in words, for a check's label."""
    if not spells:
        return "no gap"
    return (f"{len(spells)} dry spell{'s' if len(spells) > 1 else ''} while the machine held a thread up "
            f"({sum(s[0] for s in spells) // 1000} ms in all, the longest {max(s[0] for s in spells)} us; "
            f"in hand before each {min(s[3] for s in spells) // 1000} to {max(s[3] for s in spells) // 1000} ms)")


def drop_check(run, name, total):
    """A queue that gave way: the frames taken are the numbered stream in
    order, the newest last, with exactly the reported count missing."""
    numbers = [left + (right << 15) for left, right in run.frames]
    underruns, dropped = run.counts(name)
    writes = run.value("WRITES")
    longest = int(writes[1]) if writes else None
    problems = []
    if not dropped:
        problems.append("no frames dropped")
    if any(b <= a for a, b in zip(numbers, numbers[1:])) or (numbers and numbers[-1] != total - 1):
        problems.append("frames out of order or the newest missing")
    if len(numbers) + dropped != total:
        problems.append(f"{len(numbers)} taken + {dropped} dropped != {total}")
    problems += write_problems(writes)
    return problems, dropped, longest


def held_host_check(run, name, dry_note):
    """The held host (HELD_HOST_MS): the mixer's writes stay short, every
    frame reaches the host in order, the stand-in shows the hold as one
    dry spell, with the output's reserve in hand before it, and the output
    counts it (but the server's: its simple library reports no underrun,
    and its queue never ran empty); any other dry spell passes only as a
    busy machine's hold-up (OUTPUT_RESERVE_US's note)."""
    problems = []
    if run.frames != numbered(0, HELD_HOST_FRAMES):
        problems.append(f"{len(run.frames)} frames taken, not the {HELD_HOST_FRAMES} sent in order")
    hold = [c for c in run.calls if c.startswith("hold ")]
    spells = run.spells(dry_note)
    held = [s for s in spells if s[2] >= HELD_HOST_MS * 1000]
    if len(hold) != 1:
        problems.append(f"the host was held {len(hold)} times")
    if len(held) != 1 or held[0][3] < IN_HAND_SHARE * OUTPUT_RESERVE_US[name]:
        problems.append(f"dry spells (us, frames, since the write before, in hand): {spells[:5]}")
    others = [s for s in spells if s not in held]
    problems += hold_up_problems(others)
    underruns, dropped = run.counts(name)
    if dropped or not (0 if name == "pulse" else 1) <= underruns <= len(spells) or \
            any(not re.fullmatch(rf"sound: {name} output: \d+ underruns, 0 frames dropped", l) for l in run.stderr):
        problems.append("messages " + (" | ".join(run.stderr) or "none"))
    problems += write_problems(run.value("WRITES"))
    writes = run.value("WRITES")
    return (f"{name} host held {HELD_HOST_MS} ms in a write ({HELD_HOST_FRAMES} frames in order, "
            f"{write_text(writes)}, the dry spell {held[0][0] // 1000 if held else '?'} ms with "
            f"{held[0][3] // 1000 if held else '?'} ms in hand, {underruns} underrun{'s' if underruns != 1 else ''}"
            f"{', ' + hold_up_text(others) if others else ''})", problems)


def long_pause_check(run, name, dry_note):
    """A pause longer than the lead (LONG_PAUSE_ARGUMENTS): every frame in
    order, none dropped, one dry spell after the first pass, shorter than
    LONG_PAUSE_MOST_US, and any other only a busy machine's hold-up."""
    problems = []
    numbers = frame_numbers(run.record)
    if numbers != list(range(LONG_PAUSE_FRAMES)):
        problems.append(f"{len(numbers)} frames taken, not the {LONG_PAUSE_FRAMES} sent in order")
    spells = run.spells(dry_note)
    long_ = [s for s in spells if s[0] >= LONGEST_HOLD_UP_US]
    # the first pass brings its 0.5 s, give or take what its pass came late
    # or early by (under Wine a sleep may end a little early)
    if len(long_) != 1 or not LONG_PAUSE_FIRST_FRAMES * 9 // 10 <= long_[0][1] < 2 * LONG_PAUSE_FIRST_FRAMES or \
            long_[0][0] >= LONG_PAUSE_MOST_US:
        problems.append(f"dry spells (us, frames, since the write before, in hand): {spells[:5]}")
    others = [s for s in spells if s not in long_]
    problems += hold_up_problems(others)
    underruns, dropped = run.counts(name)
    if dropped or any(not re.fullmatch(rf"sound: {name} output: \d+ underruns, 0 frames dropped", l)
                      for l in run.stderr):
        problems.append("messages " + (" | ".join(run.stderr) or "none"))
    writes = run.value("WRITES")
    problems += write_problems(writes)
    gap = f"{long_[0][0] // 1000} ms" if len(long_) == 1 else "?"
    return (f"{name} a pause longer than the lead ({LONG_PAUSE_FRAMES} frames in order, dry {gap} where the "
            f"pause outlasted the lead by {LONG_PAUSE_SHORTFALL_US // 1000} ms"
            f"{', then ' + hold_up_text(others) if others else ', then no gap'}, {write_text(writes)})", problems)


class BackgroundRun:
    """A run of outputs_test that goes on while other checks run (the
    minute-long ones), its output in files."""
    def __init__(self, cmd, cwd, env, prefix, record, label):
        self.label, self.record, self.cmd = label, record, [str(c) for c in cmd]
        self.paths = [Path(str(prefix) + ".out"), Path(str(prefix) + ".err")]
        with open(self.paths[0], "wb") as stdout, open(self.paths[1], "wb") as stderr:
            self.process = subprocess.Popen(self.cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                                            stdout=stdout, stderr=stderr)

    def finish(self, log):
        try:
            code = self.process.wait(timeout=300)
        except subprocess.TimeoutExpired:
            # a run that does not end is waited for, never stopped
            code = self.process.wait()
        texts = [p.read_text(errors="replace") for p in self.paths]
        log.write(f"$ {self.label}: {' '.join(self.cmd)}: exit {code}\n" + "".join(texts))
        if code or "DONE" not in texts[0].replace("\r", "").splitlines():
            raise RuntimeError(f"{self.label} stopped with {code}: " + "".join(texts)[-2000:])
        return OutputRun(texts[0], texts[1], self.record, parse=False)


def slow_pass_checks(minute, contrast, name, calls_wanted, dry_note):
    """The minute through the slow queue: every frame, sample for sample,
    no gap the stand-in saw but a busy machine's hold-ups
    (OUTPUT_RESERVE_US's note), nothing else reported, short mixer writes
    (LONGEST_WRITE_US's note). The quarter minute through the default
    queue: one underrun a pass after
    the first, the same count the stand-in saw, the clock kept (frames in
    order, the newest last, taken + dropped = sent)."""
    results = []
    problems = []
    data = minute.record.read_bytes() if minute.record.exists() else b""
    if data != numbered_bytes(0, MINUTE_FRAMES):
        at = next((i // 4 for i in range(0, min(len(data), 4 * MINUTE_FRAMES), 4)
                   if data[i:i + 4] != numbered_bytes(i // 4, 1)), min(len(data) // 4, MINUTE_FRAMES))
        problems.append(f"{len(data) // 4} frames taken, first difference at frame {at}")
    gaps = minute.dry(dry_note)
    late = [int(c.split()[1]) for c in minute.calls if c.startswith("late ")]
    spells = minute.spells(dry_note)
    if len(spells) != len(gaps):
        problems.append(f"dry spells without their hold-up fields: {gaps[:5]}")
    problems += hold_up_problems(spells)
    gap_text = hold_up_text(spells) + \
        (f", the stand-in's own device thread late up to {max(late) // 1000} ms" if late else "")
    if minute.stderr and not (gaps and all(re.fullmatch(rf"sound: {name} output: \d+ underruns, 0 frames dropped", l)
                                           for l in minute.stderr)):
        problems.append("reported " + " | ".join(minute.stderr))
    calls = minute.plain_calls()
    if calls != [c.format(MINUTE_FRAMES) for c in calls_wanted]:
        problems.append(f"calls {calls}")
    problems += pace_problems(minute)
    if name == "windows" and (minute.calls[1:2] != ["pause"] or
                              minute.calls.count("restart") != minute.calls.count("pause")):
        problems.append("the device was not held paused until it had its blocks: " + " ".join(minute.calls[:4]))
    writes, passes = minute.value("WRITES"), minute.value("PASSES")
    longest = int(writes[1]) if writes else None
    slow = int(writes[2]) if writes and len(writes) > 2 else None
    problems += write_problems(writes, 1000, LONG_WRITES_PER_THOUSAND)
    count = int(passes[0]) if passes else 0
    rate = count / 60
    results.append((f"{name} a minute at {rate:.2f} passes a second through a {SLOW_QUEUE_MS} ms queue "
                    f"({MINUTE_FRAMES} frames, {gap_text}, longest write {longest} us, {slow} of "
                    f"{writes[0] if writes else 0} over {LONGEST_WRITE_US // 1000} ms)", problems))
    problems = []
    numbers = frame_numbers(contrast.record)
    underruns, dropped = contrast.counts(name)
    passes = contrast.value("PASSES")
    count = int(passes[0]) if passes else 0
    # each pass's dry spell lasts most of a pass; a shorter one is a busy
    # machine's hold-up (OUTPUT_RESERVE_US's note), which the output may
    # not see when it came while its thread or its host write was held up
    spells = contrast.spells(dry_note)
    seen = len(contrast.dry(dry_note))
    passes_dry = [s for s in spells if s[0] >= LONGEST_HOLD_UP_US]
    others = [s for s in spells if s[0] < LONGEST_HOLD_UP_US]
    if any(b <= a for a, b in zip(numbers, numbers[1:])) or not numbers or numbers[-1] != CONTRAST_FRAMES - 1:
        problems.append("frames out of order or the newest missing")
    if len(numbers) + dropped != CONTRAST_FRAMES:
        problems.append(f"{len(numbers)} taken + {dropped} dropped != {CONTRAST_FRAMES}")
    if len(spells) != seen or len(passes_dry) < count - 2 or not len(passes_dry) <= underruns <= seen:
        problems.append(f"{underruns} underruns reported, {seen} seen by the stand-in ({len(passes_dry)} of "
                        f"{LONGEST_HOLD_UP_US // 1000} ms or more), {count} passes")
    problems += hold_up_problems(others)
    results.append((f"{name} default queue at the same passes ({underruns} underruns in {count} passes, "
                    f"{seen} seen by the stand-in{' (' + hold_up_text(others) + ')' if others else ''}, "
                    f"{dropped} of {CONTRAST_FRAMES} frames dropped)", problems))
    return results


def drift_owed(ppm, spells, skips, taken):
    """The frames a followed device must have had repeated or left out in
    a minute (DRIFT_PPM's note): spells are the dry ones as the stand-in
    lists them, skips and taken places in the frames it took."""
    breaks = sorted([(s[1], s[0] * 48 // 1000 if ppm > 0 else 0) for s in spells] + [(at, 0) for at in skips] +
                    [(taken, 0)])
    owed = start = given_back = 0
    for at, dry in breaks:
        owed += max(0, (at - start - EDGE_REARM_FRAMES) * abs(ppm) / 1000000 - given_back)
        start = at
        given_back += dry
    return DRIFT_LEAST_SHARE * owed


def drift_check(run, name, ppm, dry_note, followed):
    """A minute from a device DRIFT_PPM off the host's clock (DRIFT_PPM's
    note): the frames the stand-in took, by their numbers, and what the
    output said at the end. The minute's record is deleted once read."""
    numbers = frame_numbers(run.record)
    run.record.unlink(missing_ok=True)
    steps = {}
    for a, b in zip(numbers, numbers[1:]):
        steps[b - a] = steps.get(b - a, 0) + 1
    underruns, dropped = run.counts(name)
    spells = run.spells(dry_note)
    followed_lines = [re.fullmatch(rf"sound: {name} output: followed the device's clock: (\d+) frames left out, "
                                   r"(\d+) repeated", l) for l in run.stderr]
    told = [m for m in followed_lines if m]
    others = [l for l, m in zip(run.stderr, followed_lines) if not m]
    way = "fast" if ppm > 0 else "slow"
    problems = []
    if not numbers or numbers[0] != 0 or numbers[-1] != DRIFT_FRAMES - 1:
        problems.append(f"{len(numbers)} frames, from {numbers[:1]} to {numbers[-1:]}")
    if followed:
        drift = abs(ppm) * DRIFT_FRAMES // 1000000
        repeated, left_out = steps.get(0, 0), steps.get(2, 0)
        changed, other = (repeated, left_out) if ppm > 0 else (left_out, repeated)
        dry_frames = sum(s[0] for s in spells) * (MINUTE_FRAMES // 60) // 1000000
        skipped = sum((step - 1) * count for step, count in steps.items() if step > 2)
        owed = drift_owed(ppm, spells, [i for i, (a, b) in enumerate(zip(numbers, numbers[1:])) if b - a > 2],
                          len(numbers))
        excused = bool(dropped and skipped == dropped and (spells or (ppm < 0 and changed >= owed)))
        if any(step < 0 for step in steps) or (skipped and not excused) or (other and not spells):
            problems.append(f"steps between frames {sorted(steps.items())[:6]}")
        made_up = repeated - left_out - skipped if ppm > 0 else left_out + skipped - repeated
        if changed < owed or made_up > drift + DRIFT_SPARE_FRAMES + (0 if ppm > 0 else dry_frames):
            problems.append(f"{repeated} frames repeated, {left_out} left out, {skipped} skipped and {dry_frames} "
                            f"frames' time dry for a drift of {drift} ({owed:.0f} owed at least)")
        if [tuple(map(int, t.groups())) for t in told] != ([(left_out, repeated)] if changed or other else []):
            problems.append("said " + " | ".join(run.stderr))
        if (dropped and not excused) or (others and not spells and not excused) or \
                any(not re.fullmatch(rf"sound: {name} output: \d+ underruns, {dropped if excused else 0} frames dropped",
                                     l) for l in others):
            problems.append("reported " + " | ".join(others))
        problems += hold_up_problems(spells)
        label = (f"{name} a device {abs(ppm)} parts in a million {way}, followed ({changed} of a drift of {drift} "
                 f"frames {'repeated' if ppm > 0 else 'left out'}"
                 f"{f', {other} the other way after a dry spell' if other else ''}"
                 f"{f', {skipped} skipped at a hold-up' if skipped else ''}, {hold_up_text(spells)})")
    else:
        if told:
            problems.append("followed: " + " | ".join(run.stderr))
        if any(b <= a for a, b in zip(numbers, numbers[1:])):
            problems.append("frames out of order")
        if ppm > 0 and not (underruns and spells):
            problems.append(f"no dry spell ({underruns} underruns, {len(spells)} seen)")
        if ppm < 0 and not dropped:
            problems.append("nothing skipped")
        label = (f"{name} the same device, not followed ({underruns} underruns, {dropped} frames dropped, "
                 f"{len(spells)} dry spells seen)")
    return label, problems


def edge_drift_check(run, name, ppm, queue_ms, dry_note):
    """A minute from a device off the host's clock through one of the
    queue's limits (EDGE_MOST_QUEUE_MS's note): through the most, every
    frame as made; through the least, a slow device followed. The minute's
    record is deleted once read."""
    numbers = frame_numbers(run.record)
    run.record.unlink(missing_ok=True)
    steps = {}
    for a, b in zip(numbers, numbers[1:]):
        steps[b - a] = steps.get(b - a, 0) + 1
    underruns, dropped = run.counts(name)
    spells = run.spells(dry_note)
    told = [re.fullmatch(rf"sound: {name} output: followed the device's clock: (\d+) frames left out, (\d+) repeated",
                         l) for l in run.stderr]
    others = [l for l, m in zip(run.stderr, told) if not m]
    told = [m for m in told if m]
    way = "fast" if ppm > 0 else "slow"
    problems = []
    if not numbers or numbers[0] != 0 or numbers[-1] != DRIFT_FRAMES - 1:
        problems.append(f"{len(numbers)} frames, from {numbers[:1]} to {numbers[-1:]}")
    # through the least queue, skips the machine's hold-ups caused (EDGE_REARM_FRAMES' note): steps of more than
    # one left-out frame, together the frames the output says it dropped, with a dry spell seen
    skips = {step: count for step, count in steps.items() if step > 2}
    skipped = sum((step - 1) * count for step, count in skips.items())
    last_skip = max((a for a, b in zip(numbers, numbers[1:]) if b - a > 2), default=None)
    excused = queue_ms != EDGE_MOST_QUEUE_MS and dropped and spells and skipped == dropped
    if (dropped and not excused) or (others and not spells) or \
            any(not re.fullmatch(rf"sound: {name} output: \d+ underruns, {dropped if excused else 0} frames dropped", l)
                for l in others):
        problems.append("reported " + " | ".join(others))
    problems += hold_up_problems(spells)
    drift = abs(ppm) * DRIFT_FRAMES // 1000000
    if queue_ms == EDGE_MOST_QUEUE_MS:
        if set(steps) - {1} or told:
            problems.append(f"changed: steps between frames {sorted(steps.items())[:6]}, said {run.stderr}")
        label = (f"{name} the most queue ({queue_ms} ms), a device {abs(ppm)} parts in a million {way}: every frame "
                 f"as made, the {drift} frames of drift kept inside the lead ({hold_up_text(spells)})")
    else:
        changed = steps.get(2, 0)
        if set(steps) - {1, 2} - (set(skips) if excused else set()):
            problems.append(f"steps between frames {sorted(steps.items())[:6]}")
        # after a skip, only the drift that comes once the following has its level again is owed
        owed = drift
        if excused:
            owed = drift * max(0, DRIFT_FRAMES - last_skip - EDGE_REARM_FRAMES) // DRIFT_FRAMES
        dry_frames = sum(s[0] for s in spells) * (MINUTE_FRAMES // 60) // 1000000 if excused else 0
        if not DRIFT_LEAST_SHARE * owed <= changed or \
                changed + (skipped if excused else 0) > drift + dry_frames + DRIFT_SPARE_FRAMES:
            problems.append(f"{changed} frames left out for a drift of {drift}"
                            f"{f' ({owed} owed after the last skip)' if excused else ''}")
        # the output says what it followed when it left anything out
        if [tuple(map(int, t.groups())) for t in told] != ([(changed, 0)] if changed else []):
            problems.append("said " + " | ".join(run.stderr))
        label = (f"{name} the least queue ({queue_ms} ms), a device {abs(ppm)} parts in a million {way}, followed "
                 f"({changed} of a drift of {drift} frames left out"
                 f"{f', {skipped} skipped at a hold-up, the last {last_skip / (MINUTE_FRAMES // 60):.1f} s in' if excused else ''}, "
                 f"{hold_up_text(spells)})")
    return label, problems


def setting_check(run, name, setting, ms):
    """A burst through the queue a setting gives (QUEUE_SETTINGS' note)."""
    numbers = [left + (right << 15) for left, right in run.frames]
    underruns, dropped = run.counts(name)
    capacity = ms * 48
    problems = []
    said = [l for l in run.stderr if l.startswith("sound: HALO2_PORT_SOUND_QUEUE_MS=")]
    want = [] if setting == str(ms) else [f"sound: HALO2_PORT_SOUND_QUEUE_MS={setting} is not a whole number of "
                                          f"milliseconds from {QUEUE_LIMITS_MS[0]} to {QUEUE_LIMITS_MS[1]}, using {ms}"]
    if said != want or any(not re.fullmatch(rf"sound: {name} output: \d+ underruns, \d+ frames dropped", l)
                           for l in run.stderr if l not in said):
        problems.append("said " + " | ".join(run.stderr))
    if any(b <= a for a, b in zip(numbers, numbers[1:])) or not numbers or numbers[-1] != SETTING_BURST - 1:
        problems.append("frames out of order or the newest missing")
    if len(numbers) + dropped != SETTING_BURST:
        problems.append(f"{len(numbers)} taken + {dropped} dropped != {SETTING_BURST}")
    least, most = min(capacity // 2, SETTING_BURST), min(capacity + HOST_WRITE_FRAMES, SETTING_BURST)
    if not least <= len(numbers) <= most:
        problems.append(f"{len(numbers)} frames kept, not {least} to {most}")
    return (f"{name} queue setting {setting!r}: {ms} ms ({len(numbers)} of {SETTING_BURST} frames kept"
            f"{', said once' if want else ''})", problems)


# A sound host that fails (round 351). Every call into a host's library is
# made on the outputs' own thread, and the game waits for it only so long:
# HOST_PATIENCE_MS for the question and the open together, HOST_GRACE_MS
# and the sound still to play for the close, each with HOST_LATE_MS for a
# busy machine. outputs_test.c's steps, each case through both Linux
# outputs, with the stand-in's calls stalled STALL_MS (far longer than the
# game waits; a server that does not answer waits for ever) or failing:
# - the last sound's wait never ends: the close comes back, the thread is
#   left behind;
# - the open does not answer in time: silence, and when it does answer the
#   game's sound plays (round 304; until then the run stayed silent), with
#   the pair the game has gone by since, though the host had said six before
#   it stalled and was opened with six; and when that host is lost later on,
#   it is said and opened again as any other;
# - one that answers late that it has nothing now is waited for as a lost
#   one is, and plays once it has (round 305; until then that ended the
#   output), and one that answers after the device was closed gives the host
#   back and leaves the next device its sound;
# - the question before the open does not answer: silence, and a late answer
#   changes nothing the game reads (the channels, looked at while the open
#   after it is slow too);
# - a write held up through the close: a device made meanwhile has silence
#   (the thread is still in the library), one made after it came back plays
#   every frame;
# - a write that fails, the host away for two seconds: the output is opened
#   again when the host is back, and what is played before and after is in
#   order, the newest last, with what was missed counted as dropped (but
#   for the failed write's own frames, one write's at most);
# - a device that opens each time and takes no write: it is never said that
#   one plays (until round 304 it was, at the first open);
# - the machine asleep for an hour in the middle of the open and of the
#   close, by a steady clock that counts the sleep: the wait goes on (until
#   round 304 it was over: silence, and a thread left behind);
# - the wall clock set back 20 s in the middle: every frame reaches the
#   host, on time.
# Before round 351 a host that did not answer held the game for as long as
# it did, a write held up through the close ended the program (or had two
# threads in one library), one that failed left the run silent and the wall
# clock set back kept the sound back for 20 s.
HOST_PATIENCE_MS = 5000
HOST_GRACE_MS = 3000
HOST_LATE_MS = 3000
STALL_MS = 30000
SIX_SPEAKERS = {"alsa": "6-6/3,4,7,8,5,6", "pulse": "1,2,3,7,5,6"}
NAP_MS = 500
UNANSWERED = "sound: no answer from the sound host, using silence"
UNANSWERED_YET = "sound: no answer from the sound host yet, silence until it opens"
FAILING_HOST_RUNS = {
    "drain": (["open", "write:500", "close"], {"SOUND_STAND_IN_STALL": f"drain:{STALL_MS}"}),
    "late": (["open", "set:SOUND_STAND_IN_STALL=", "write:5500", "close"],
             {"SOUND_STAND_IN_STALL": f"open:{HOST_PATIENCE_MS + 2000}", "SOUND_STAND_IN_SPEAKERS": SIX_SPEAKERS}),
    "late, lost": (["open", "set:SOUND_STAND_IN_STALL=", "write:5500", "close"],
                   {"SOUND_STAND_IN_STALL": f"open:{HOST_PATIENCE_MS + 2000}", "SOUND_STAND_IN_FAIL_AFTER": "100"}),
    "nothing": (["open", "set:SOUND_STAND_IN_STALL=", "write:3500", "set:SOUND_STAND_IN_REFUSE=", "write:2500", "close"],
                {"SOUND_STAND_IN_STALL": f"open:{HOST_PATIENCE_MS + 2000}",
                 "SOUND_STAND_IN_REFUSE": {"alsa": "alsa", "pulse": "pulse"}}),
    "open": (["open", "close", "set:SOUND_STAND_IN_STALL=", "sleep:4500", "open", "write:500", "close"],
             {"SOUND_STAND_IN_STALL": f"open:{HOST_PATIENCE_MS + 2000}"}),
    "question": (["open", "sleep:4500", "close"], {"SOUND_STAND_IN_STALL": f"ask:{HOST_PATIENCE_MS + 2000},open:4000",
                                                   "SOUND_STAND_IN_SPEAKERS": SIX_SPEAKERS}),
    "write": (["open", "write:1000", "close", "set:SOUND_STAND_IN_HOLD=", "open", "sleep:7000", "open", "write:500",
               "close"], {"SOUND_STAND_IN_HOLD": "20:9000"}),
    "away": (["open", "set:SOUND_STAND_IN_FAIL_AFTER=", "set:SOUND_STAND_IN_REFUSE={kind}", "write:2500",
              "set:SOUND_STAND_IN_REFUSE=", "write:2500", "close"], {"SOUND_STAND_IN_FAIL_AFTER": "20"}),
    "mute": (["open", "write:4500", "close"], {"SOUND_STAND_IN_FAIL_AFTER": "all"}),
    "nap": ([f"nap:{NAP_MS}", "open", "write:1000", f"nap:{NAP_MS}", "close"],
            {"SOUND_STAND_IN_STALL": f"open:{4 * NAP_MS},drain:{4 * NAP_MS}"}),
    "wall": (["wall:20", "open", "write:1000", "close"], {}),
}
# and under Wine, whose environment the driver leaves alone: the held write,
# a device made meanwhile, and the end after the write came back; and the
# device that opens late, each time as slowly
WINDOWS_HELD_STEPS = ["open", "write:1000", "close", "open", "close", "sleep:7000"]
WINDOWS_HELD_SETTINGS = {"SOUND_STAND_IN_HOLD": "20:9000"}
WINDOWS_LATE_STEPS = ["open", "write:16000", "close"]
WINDOWS_LATE_SETTINGS = {"SOUND_STAND_IN_STALL": f"open:{HOST_PATIENCE_MS + 1000}", "SOUND_STAND_IN_SPEAKERS": "6:3f",
                         "SOUND_STAND_IN_APPEND": "1"}


def failing_host_check(name, kind, run):
    """One of FAILING_HOST_RUNS through one output."""
    numbers = frame_numbers(run.record)
    run.record.unlink(missing_ok=True)
    lines = [l.split() for l in run.stdout]
    opens = [(l[2] == "1", int(l[3]), l[4]) for l in lines if l[0] == "OPEN"]
    closes = [int(l[2]) for l in lines if l[0] == "CLOSE"]
    wrote = [(int(l[2]), int(l[3]), l[4] == "1") for l in lines if l[0] == "WROTE"]
    slept = [l[2] for l in lines if l[0] == "SLEPT"]
    underruns, dropped = run.counts(kind)
    said = [l for l in run.stderr if not re.fullmatch(rf"sound: {kind} output: \d+ underruns, \d+ frames dropped", l)]
    left_behind = f"sound: {kind} output did not finish, left behind"
    problems = []

    def expect(what, found, wanted):
        if found != wanted:
            problems.append(f"{what}: {str(found)[:200]}, not {str(wanted)[:200]}")

    def within(what, ms, least, most):
        if not least <= ms <= most + HOST_LATE_MS:
            problems.append(f"{what} took {ms} ms, not {least} to {most + HOST_LATE_MS}")
    if any(b <= a for a, b in zip(numbers, numbers[1:])):
        problems.append("frames out of order")
    if name == "drain":
        expect("said", said, [left_behind])
        expect("opened", [o[0] for o in opens], [True])
        within("the close", closes[0], HOST_GRACE_MS, HOST_GRACE_MS + 250)
        label = f"the last sound's wait never ends: the close came back after {closes[0]} ms"
    elif name == "late":
        expect("said", said, [UNANSWERED_YET, f"sound: {kind} output: a sound device opened, playing on it"])
        expect("opened", [(o[0], o[2]) for o in opens], [(True, "2")])
        within("the open", opens[0][1], HOST_PATIENCE_MS, HOST_PATIENCE_MS)
        # (the kernel library is told the channels after its open came back)
        shape = {"alsa": r"shape 2 3 (\d) ", "pulse": r"connect .* 1 3 48000 (\d) ",
                 "windows": r"open \d+ \d+ (\d) "}[kind]
        expect("the channels of each open", [m[1] for m in (re.match(shape, c) for c in run.calls) if m],
               ["2" if kind == "alsa" else "6", "2"])
        first, last, active = wrote[0]
        steps = {b - a for a, b in zip(numbers, numbers[1:])}
        if not active or len(numbers) < 48000 or numbers[-1] != last - 1 or steps != {1}:
            problems.append(f"{len(numbers)} frames, from {numbers[:1]} to {numbers[-1:]} of {last}, steps {steps}")
        label = (f"no answer to the open for a while: silence after {opens[0][1]} ms, the sound from "
                 f"{(numbers[0] if numbers else 0) // 48} ms later, in the channels the game goes by")
    elif name == "late, lost":
        plays = f"sound: {kind} output: a sound device opened, playing on it"
        expect("said", said, [UNANSWERED_YET, plays, f"sound: {kind} output: no sound device now, silence until one opens",
                              plays])
        if numbers[-1:] != [wrote[0][1] - 1] or not 100 * HOST_WRITE_FRAMES < len(numbers) <= 200 * HOST_WRITE_FRAMES:
            problems.append(f"{len(numbers)} frames, to {numbers[-1:]}")
        label = "a host that opened late and is lost after a second: said, and opened again"
    elif name == "nothing":
        expect("said", said, [UNANSWERED_YET, f"sound: {kind} output: a sound device opened, playing on it"])
        expect("opened, then active", [opens[0][0]] + [w[2] for w in wrote], [True, True, True])
        if numbers[-1:] != [wrote[1][1] - 1] or not numbers or numbers[0] < wrote[1][0] - 48000:
            problems.append(f"{len(numbers)} frames, from {numbers[:1]} to {numbers[-1:]} of {wrote}")
        label = "no answer to the open, then that the host has nothing now: waited for, and played on when it has"
    elif name == "nothing, then a card":
        expect("said", said, [UNANSWERED_YET, "sound: alsa output: a sound device opened, playing on it"])
        expect("the card's opens", [c for c in run.calls if c.startswith("open ")], ["open default 0 1"])
        expect("opened, then active", [opens[0][0]] + [w[2] for w in wrote], [True, True, True])
        steps = {b - a for a, b in zip(numbers, numbers[1:])}
        if numbers[-1:] != [wrote[1][1] - 1] or numbers[0] < wrote[1][0] - 48000 or steps != {1}:
            problems.append(f"{len(numbers)} frames, from {numbers[:1]} to {numbers[-1:]} of {wrote}, steps {steps}")
        label = "auto, no answer to the server's open, then nothing there, then a card: played on it, no frame left out"
    elif name == "open":
        expect("said", said, [UNANSWERED_YET])
        expect("opened", [o[0] for o in opens], [True, True])
        within("the first open", opens[0][1], HOST_PATIENCE_MS, HOST_PATIENCE_MS)
        within("the first close", closes[0], 0, 0)
        expect("the second device's frames", numbers, list(range(wrote[0][0], wrote[0][1])))
        label = (f"closed before the open answered (the close took {closes[0]} ms): the next device plays "
                 f"all of its {len(numbers)} frames")
    elif name == "mute":
        expect("said", [l for l in said if "stopped" not in l],
               [f"sound: {kind} output: no sound device now, silence until one opens"])
        times = [int(m[1]) for m in (re.fullmatch(rf"sound: {kind} output: the host stopped (\d+) times", l)
                                     for l in said) if m]
        if len(times) != 1 or times[0] < 2 or numbers:
            problems.append(f"the host stopped {times} times, {len(numbers)} frames taken")
        label = f"a device that takes no write, opened {times[0] if times else '?'} times: none is said to play"
    elif name == "nap":
        expect("said", said, [])
        expect("opened", [o[0] for o in opens], [True])
        within("the open", opens[0][1], 4 * NAP_MS, 4 * NAP_MS)
        within("the close", closes[0], 4 * NAP_MS, 4 * NAP_MS)
        expect("the frames", numbers, list(range(*wrote[0][:2])))
        label = (f"asleep for an hour in the middle of the open and of the close: both waited for "
                 f"({opens[0][1]} and {closes[0]} ms), all {len(numbers)} frames")
    elif name == "question":
        expect("said", said, [UNANSWERED_YET])
        expect("opened", [o[0] for o in opens], [True])
        within("the open", opens[0][1], HOST_PATIENCE_MS, HOST_PATIENCE_MS)
        within("the close", closes[0], 0, 0)
        expect("the channels at the open and once the answer (six) came", [opens[0][2], *slept], ["2", "2"])
        expect("frames taken", len(numbers), 0)
        label = f"no answer to the question: silence after {opens[0][1]} ms, the late answer changes nothing"
    elif name == "held":
        expect("said", said, [left_behind, UNANSWERED])
        expect("opened", [o[0] for o in opens], [True, False])
        within("the first close", closes[0], HOST_GRACE_MS, HOST_GRACE_MS + 300)
        within("the second open", opens[1][1], 0, 0)
        label = (f"a write held up through the close ({closes[0]} ms): a device made then is silent, and the program "
                 "ends cleanly once the write came back")
    elif name == "write":
        expect("said", said, [left_behind, UNANSWERED])
        expect("opened", [o[0] for o in opens], [True, False, True])
        within("the first close", closes[0], HOST_GRACE_MS, HOST_GRACE_MS + 250)
        within("the second open", opens[1][1], 0, 0)
        first, last, _ = wrote[1]
        expect("the third device's frames", [n for n in numbers if n >= first], list(range(first, last)))
        label = (f"a write held up through the close ({closes[0]} ms): a device made then is silent, the one after "
                 f"it plays all of its {last - first} frames")
    elif name == "away":
        expect("said", said, [f"sound: {kind} output: no sound device now, silence until one opens",
                              f"sound: {kind} output: a sound device opened, playing on it"])
        sent, tried = wrote[-1][1], run.calls.count("refused 0")
        steps = [(b - a, len(numbers) - i - 1) for i, (a, b) in enumerate(zip(numbers, numbers[1:]))]
        gap, after = max(steps, default=(0, 0))
        missing = sent - len(numbers) - dropped
        if not numbers or numbers[0] != 0 or numbers[-1] != sent - 1:
            problems.append(f"{len(numbers)} frames, from {numbers[:1]} to {numbers[-1:]}")
        if not 0 <= missing <= HOST_WRITE_FRAMES:
            problems.append(f"{len(numbers)} taken + {dropped} dropped of {sent}")
        if not tried or after < 12000 or gap < 48000:
            problems.append(f"{tried} opens refused, a gap of {gap} frames, {after} after it")
        if not all(w[2] for w in wrote):
            problems.append("the output was given up")
        label = (f"a failed write, the host away for a while: opened again at try {tried + 1}, {after} frames played "
                 f"after a gap of {gap}")
    else:
        expect("said", said, [])
        expect("frames taken", len(numbers), wrote[0][1])
        expect("frames dropped", dropped, 0)
        problems += hold_up_problems(run.spells({"alsa": "underrun", "pulse": "dry"}[kind]))
        label = f"the wall clock set back 20 s in the middle: all {len(numbers)} frames on time"
    return f"{kind} {label}", problems


# The following counted in samples (follow_test.c): the queue on a clock
# that moves on only when its thread has nothing to do, so an hour with a
# device DRIFT_PPM fast or slow passes in seconds and gives the same counts
# on any machine. Followed, the device never runs dry, nothing is dropped,
# and all of the drift is made up but for what the level moves by before it
# is held (the start distance twice over and the two windows before it, less
# than the lead); not followed, the same device runs dry or has frames
# dropped; a device on the clock is given every frame as made.
FOLLOW_SECONDS = 3600
FOLLOW_LEAD = QUEUE_DEFAULT_MS * 48 // 2
# A player who changes devices (seconds, the change "from:how many ms later
# it plays:until"): a device on the clock gets every frame as made, and one
# off it is followed on, neither ever dry. (Before 2026-12-22 the 180 ms of
# a wireless pair were taken for a slow device: 9,044 frames left out, 3,905
# repeated, dry 2,362 times in the two minutes.)
FOLLOW_CASES = tuple((ppm, FOLLOW_SECONDS, mode, None) for ppm, mode in (
    (DRIFT_PPM, "on"), (-DRIFT_PPM, "on"), (0, "on"), (DRIFT_PPM, "off"), (-DRIFT_PPM, "off"))) + (
    (0, 120, "on", "20:180:70"), (0, 120, "on", "22:300:73"), (0, 120, "on", "20:40:70"),
    (1000, 300, "on", "60:180:200"), (-1000, 300, "on", "60:180:200"),
    (DRIFT_PPM, 300, "on", "60:180:200"), (-DRIFT_PPM, 300, "on", "62:180:203"))


def follow_check(ppm, seconds, mode, change, text):
    """One of FOLLOW_CASES from follow_test's FOLLOW line."""
    found = re.search(r"^FOLLOW (\d+) (\d+) (\d+) (\d+) (\d+) (\d+)$", text, re.M)
    if not found:
        return f"followed by the count, {ppm} {mode}", ["no FOLLOW line: " + text[-300:]]
    brought, taken, left_out, repeated, dropped, dry = map(int, found.groups())
    drift = abs(ppm) * brought // 1000000
    changed, other = (repeated, left_out) if ppm > 0 else (left_out, repeated)
    way = f"{abs(ppm)} parts in a million {'fast' if ppm > 0 else 'slow'}" if ppm else "on the clock"
    counts = (f"{left_out} left out, {repeated} repeated, {dropped} dropped, dry {dry} times")
    if mode == "off":
        good = not changed and not other and (dry if ppm > 0 else dropped)
    else:
        good = not other and not dropped and not dry and (drift - FOLLOW_LEAD < changed <= drift if ppm else not changed)
    if brought != seconds * 48000 or not 0 <= brought + repeated - left_out - dropped - taken <= 2 * FOLLOW_LEAD:
        good = False
        counts += f", {taken} taken of {brought}"
    span = "an hour" if seconds == FOLLOW_SECONDS else f"{seconds} s"
    if change:
        start, ms, end = change.split(":")
        way += f", from {start} to {end} s one that plays {ms} ms later"
    return (f"{span} counted in samples, a device {way}{', not followed' if mode == 'off' else ''} "
            f"(a drift of {drift} frames: {counts})", [] if good else ["not as it must be"])


def outputs_linux(host, env, log):
    """The two Linux outputs and the selection, against stand-ins."""
    out = OUT / "outputs"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    objects = [compile_one(host, SOUND / name, "outputs_", log) for name in OUTPUT_FILES + ("outputs_test.c",)]
    # the runtime's file with the call the queue thread makes first (the
    # alternate signal stack, since round 267), as the Windows program below
    # links the runtime's host layer; it needs nothing else of the runtime
    objects.append(compile_one(host, SOUND.parent / "runtime" / "sse_fixup.c", "outputs_", log))
    driver = OUT / "outputs_test"
    run(LINK + ["-Wl,--wrap=__clock_gettime64", "-o", driver] + objects + ["-lpthread", "-ldl"], log)
    follow = OUT / "follow_test"
    run(LINK + ["-o", follow, compile_one(host, SOUND / "follow_test.c", "outputs_", log), objects[-1], "-lpthread"],
        log)
    libraries = {}
    for kind in ("alsa", "pulse"):
        libraries[kind] = out / f"stand_in_{kind}.so"
        run(STAND_IN_CC + [f"-DSTAND_IN_{kind.upper()}", "-o", libraries[kind], SOUND / "outputs_test_library.c",
                           "-lpthread"], log)
    base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
    variable = {"alsa": "HALO2_PORT_SOUND_ALSA_LIBRARY", "pulse": "HALO2_PORT_SOUND_PULSE_LIBRARY"}
    missing = str(out / "no_such_library.so")
    counter = [0]

    def attempt(program, arguments, output, **extra):
        counter[0] += 1
        record = out / f"run{counter[0]}.pcm"
        settings = dict(base, SOUND_STAND_IN_RECORD=str(record), **extra)
        if output:
            settings["HALO2_PORT_SOUND_OUTPUT"] = output
        for kind, path in libraries.items():
            settings.setdefault(variable[kind], str(path))
        p = subprocess.run([program, *arguments], cwd=out, env=settings, capture_output=True, text=True,
                           errors="replace", timeout=60)
        log.write(f"$ {output} {program.name} {' '.join(arguments)} {extra}\n{p.stdout}{p.stderr}")
        if p.returncode or "DONE" not in p.stdout.splitlines():
            raise RuntimeError(f"{program.name} {' '.join(arguments)} through {output} stopped: "
                               + (p.stderr or p.stdout)[-2000:])
        return OutputRun(p.stdout, p.stderr, record)

    passed, failures = [], []

    def check(label, problems):
        (failures if problems else passed).append(label + (": " + "; ".join(problems) if problems else ""))

    reference = wave_samples(OUT / "mix-check.wav")
    opened = {"alsa": ["open default 0 1", "wait 0", "shape 2 3 2 48000 1 50000"],
              "pulse": ["connect -|Halo 2|-|Game sound 1 3 48000 2 - 9600"]}
    ended = {"alsa": ["drain", "close {}"], "pulse": ["drain", "free {}"]}
    dry_note = {"alsa": "underrun", "pulse": "dry"}

    # the slow passes, a minute long: started first, checked at the end
    def begin(arguments, output, **extra):
        counter[0] += 1
        record = out / f"run{counter[0]}.pcm"
        settings = dict(base, SOUND_STAND_IN_RECORD=str(record), HALO2_PORT_SOUND_OUTPUT=output, **extra)
        for kind, path in libraries.items():
            settings.setdefault(variable[kind], str(path))
        return BackgroundRun([driver, *arguments], out, settings, out / f"run{counter[0]}", record,
                             f"{output} outputs_test {' '.join(arguments)} {extra}")

    slow, paused = {}, {}
    for kind in ("alsa", "pulse"):
        slow[kind] = (begin(["passes", str(MINUTE_FRAMES), SLOW_PASSES_MS], kind, HALO2_PORT_SOUND_QUEUE_MS=SLOW_QUEUE_MS),
                      begin(["passes", str(CONTRAST_FRAMES), SLOW_PASSES_MS], kind))
        paused[kind] = begin(LONG_PAUSE_ARGUMENTS, kind, **LONG_PAUSE_SETTINGS)
    # a device fast and slow against the host's clock, followed (and not, through the kernel library)
    drifting = [(kind, ppm, followed, begin(DRIFT_ARGUMENTS, kind, SOUND_STAND_IN_PPM=str(ppm),
                                             **({} if followed else {"HALO2_PORT_SOUND_FOLLOW": "0"})))
                for kind in ("alsa", "pulse") for ppm in (DRIFT_PPM, -DRIFT_PPM)
                for followed in ((True, False) if kind == "alsa" else (True,))]
    # the following at the queue's two limits (EDGE_MOST_QUEUE_MS's note)
    edges = [(kind, ppm, queue, begin(DRIFT_ARGUMENTS, kind, SOUND_STAND_IN_PPM=str(ppm),
                                      HALO2_PORT_SOUND_QUEUE_MS=queue))
             for kind, ppm, queue in (("alsa", DRIFT_PPM, EDGE_MOST_QUEUE_MS), ("pulse", -DRIFT_PPM, EDGE_MOST_QUEUE_MS),
                                      ("alsa", EDGE_SLOW_PPM, EDGE_LEAST_QUEUE_MS),
                                      ("pulse", EDGE_SLOW_PPM, EDGE_LEAST_QUEUE_MS))]
    # the host that fails (FAILING_HOST_RUNS' note), and the following counted in samples
    failing = [(name, kind, begin(["steps", *(s.format(kind=kind) for s in steps)], kind, SOUND_STAND_IN_APPEND="1",
                                  **{k: v[kind] if isinstance(v, dict) else v for k, v in extra.items()}))
               for name, (steps, extra) in FAILING_HOST_RUNS.items() for kind in ("alsa", "pulse")]
    # auto opened late, with a server that has nothing and no card's library yet, and then the card
    failing.append(("nothing, then a card", "alsa",
                    begin(["steps", "open", "set:SOUND_STAND_IN_STALL=", "write:3500",
                           f"set:{variable['alsa']}={libraries['alsa']}", "write:3000", "close"], "auto",
                          SOUND_STAND_IN_APPEND="1", SOUND_STAND_IN_STALL=f"open:{HOST_PATIENCE_MS + 2000}",
                          SOUND_STAND_IN_REFUSE="pulse", **{variable["alsa"]: f"{libraries['alsa']}.not-yet"})))
    counted = [(case, subprocess.Popen([follow, str(case[0]), str(case[1]), case[2]] + ([case[3]] if case[3] else []),
                                       cwd=out, env=base, text=True, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                       stderr=subprocess.STDOUT)) for case in FOLLOW_CASES]

    # a card or a server that goes while the game runs (LOST_LINUX)
    losing = [(kind, how, begin(["passes", str(LOST_FRAMES), "20"], kind, SOUND_STAND_IN_APPEND="1",
                                SOUND_STAND_IN_LOSE=f"{LOST_AFTER}:{LOST_MS}:{how}", SOUND_STAND_IN_LOST="0" * 20))
              for kind in ("alsa", "pulse") for how in LOST_LINUX[kind]]
    waiting = [(what, comes, begin(["passes", str(LOST_FRAMES), "20"], "auto", SOUND_STAND_IN_APPEND="1",
                                   SOUND_STAND_IN_LOSE=f"0:{LOST_MS}:absent", SOUND_STAND_IN_LOST="0" * 20, **extra))
               for what, extra, comes in LOST_AUTO]

    def finish():
        for kind, how, lost in losing:
            try:
                label, problems = lost_device_check(lost.finish(log), how, kind)
                check(f"{kind}: {label}", problems)
            except (OSError, RuntimeError) as error:
                failures.append(f"{kind} lost device ({how}): {str(error)[-2000:]}")
        for what, comes, lost in waiting:
            try:
                label, problems = lost_device_check(lost.finish(log), "absent", comes, chosen="pulse")
                check(f"auto, no server and no card at the start, then {what}: {label}", problems)
            except (OSError, RuntimeError) as error:
                failures.append(f"auto waiting ({what}): {str(error)[-2000:]}")
        for name, kind, background in failing:
            try:
                check(*failing_host_check(name, kind, background.finish(log)))
            except (OSError, RuntimeError, IndexError) as error:
                failures.append(f"{kind} failing host ({name}): {type(error).__name__} {str(error)[-2000:]}")
        for case, process in counted:
            try:
                text = process.communicate(timeout=120)[0]
            except subprocess.TimeoutExpired:
                process.kill()
                text = process.communicate()[0] + "stopped after two minutes"
            log.write(f"$ follow_test {case}: exit {process.returncode}\n{text}")
            check(*follow_check(*case, text))
        for kind, (minute, contrast) in slow.items():
            try:
                for label, problems in slow_pass_checks(minute.finish(log), contrast.finish(log), kind,
                                                        opened[kind] + ended[kind], dry_note[kind]):
                    check(label, problems)
            except (OSError, RuntimeError) as error:
                failures.append(f"{kind} slow passes: {str(error)[-2000:]}")
            try:
                check(*long_pause_check(paused[kind].finish(log), kind, dry_note[kind]))
            except (OSError, RuntimeError) as error:
                failures.append(f"{kind} long pause: {str(error)[-2000:]}")
        for kind, ppm, followed, drifted in drifting:
            try:
                check(*drift_check(drifted.finish(log), kind, ppm, dry_note[kind], followed))
            except (OSError, RuntimeError) as error:
                failures.append(f"{kind} drift {ppm}: {str(error)[-2000:]}")
        for kind, ppm, queue, edged in edges:
            try:
                check(*edge_drift_check(edged.finish(log), kind, ppm, queue, dry_note[kind]))
            except (OSError, RuntimeError) as error:
                failures.append(f"{kind} drift {ppm} through {queue} ms: {str(error)[-2000:]}")
    for kind in ("alsa", "pulse"):
        # the mixer's own spans, as the wave capture has them
        result = attempt(OUT / "mixer_test", [], kind)
        calls = result.plain_calls()
        want = opened[kind] + [c.format(len(reference)) for c in ended[kind]]
        problems = []
        if result.frames != reference:
            at = next((i for i, (a, b) in enumerate(zip(result.frames, reference)) if a != b),
                      min(len(result.frames), len(reference)))
            problems.append(f"{len(result.frames)} frames taken, first difference at frame {at}")
        if calls != want:
            problems.append(f"calls {calls}")
        if "OUTPUT 0 1" not in result.stdout or any(not re.fullmatch(rf"sound: {kind} output: \d+ underruns, "
                                                                     r"0 frames dropped", l) for l in result.stderr):
            problems.append("output not open or an unexpected message: " + " | ".join(result.stderr))
        check(f"{kind} mixer spans ({len(reference)} frames)", problems)
        # the game driver's impulse and cached streams on the real clock
        result = attempt(OUT / "game_test", ["capture"], kind, HALO2_PORT_SOUND_QUEUE_MS=WHOLE_QUEUE_MS)
        problems = []
        text = "\n".join(result.stdout)
        markers = re.search(r"^IMPULSE (\d+) (\d+)$", text, re.M)
        try:
            if not markers:
                raise RuntimeError("no impulse interval")
            matched = check_impulse(result.frames, markers.groups())
            for channels in (1, 2):
                check_cached_packet(result.frames, text, channels)
        except RuntimeError as error:
            problems.append(str(error))
            matched = 0
        if result.counts(kind)[1]:
            problems.append("frames dropped with the whole queue")
        check(f"{kind} game capture ({matched} impulse frames, mono and stereo cache, "
              f"{len(result.frames)} frames)", problems)
        # a pause longer than the host holds: one underrun, every frame kept
        result = attempt(driver, ["gap"], kind)
        problems = []
        if result.stderr != [f"sound: {kind} output: 1 underruns, 0 frames dropped"]:
            problems.append("report " + " | ".join(result.stderr))
        if result.frames != numbered(0, 9600):
            problems.append(f"{len(result.frames)} frames taken")
        if len(result.dry(dry_note[kind])) != 1:
            problems.append("the stand-in ran dry %d times" % len(result.dry(dry_note[kind])))
        check(f"{kind} underrun counted", problems)
        # a host four times too slow: the mixer's writes stay short, the oldest frames give way
        result = attempt(driver, ["burst", "24000"], kind, SOUND_STAND_IN_SLOW="4", HALO2_PORT_SOUND_QUEUE_MS="50")
        problems, dropped, longest = drop_check(result, kind, 24000)
        check(f"{kind} slow host ({dropped} of 24000 frames dropped, longest write {longest} us)", problems)
        # the host held up in one write: the mixer never waits for it
        check(*held_host_check(attempt(driver, HELD_HOST_ARGUMENTS, kind, **HELD_HOST_SETTINGS), kind,
                               dry_note[kind]))
        # a host that fails: said once, the frames before the failure were
        # taken, and the close does not wait for it to come back
        result = attempt(driver, ["gap"], kind, SOUND_STAND_IN_FAIL_AFTER="3")
        problems = []
        if "STOPPED" in result.stdout or \
                result.stderr[:1] != [f"sound: {kind} output: no sound device now, silence until one opens"] or \
                any(not re.fullmatch(rf"sound: {kind} output: \d+ underruns, \d+ frames dropped", l)
                    for l in result.stderr[1:]):
            problems.append("said " + " | ".join(result.stderr))
        if not result.frames or result.frames != numbered(0, len(result.frames)):
            problems.append(f"{len(result.frames)} frames before the failure")
        check(f"{kind} failing host: said once, the end does not wait for it", problems)
        # an explicit choice that cannot open: its one line, silence
        notice = {"alsa": "sound: ALSA unavailable, using silence",
                  "pulse": "sound: PulseAudio unavailable, using silence"}[kind]
        result = attempt(driver, ["burst", "480"], kind, **{variable[kind]: missing})
        check(f"{kind} missing library", [] if result.stderr == [notice] and result.value("ACTIVE") == ["0"]
              else ["got " + " | ".join(result.stderr)])
        # with its library here it waits for a device, as the Windows output does
        result = attempt(driver, ["burst", "480"], kind, SOUND_STAND_IN_REFUSE=kind)
        check(f"{kind} refused device: the output waits for one",
              [] if result.stderr[:1] == [LOST_LINE.replace("windows", kind)] and result.value("ACTIVE") == ["1"] and
              not result.frames else ["got " + " | ".join(result.stderr)])
    # auto: the server first, then the kernel library, then silence, said once
    for label, extra, want in (
            ("auto takes pulse", {}, "pulse"),
            ("auto passes a missing pulse", {variable["pulse"]: missing}, "alsa"),
            ("auto passes a refusing pulse", {"SOUND_STAND_IN_REFUSE": "pulse"}, "alsa"),
            ("auto falls to silence", {variable["pulse"]: missing, variable["alsa"]: missing}, "silence")):
        result = attempt(driver, ["burst", "4800"], "auto", **extra)
        problems = []
        if result.stderr != [f"sound: auto output: {want}"]:
            problems.append("got " + " | ".join(result.stderr))
        if want == "silence":
            if result.value("ACTIVE") != ["0"]:
                problems.append("an output opened")
        elif result.frames != numbered(0, 4800):
            problems.append(f"{len(result.frames)} frames taken")
        check(label, problems)
    result = attempt(driver, ["burst", "480"], "nowhere")
    check("unknown output name", [] if result.stderr == ["sound: no output named nowhere, using silence"] else
          ["got " + " | ".join(result.stderr)])
    # the queue's setting at and past its limits (QUEUE_SETTINGS' note)
    for setting, ms in QUEUE_SETTINGS:
        result = attempt(driver, ["burst", str(SETTING_BURST)], "alsa", HALO2_PORT_SOUND_QUEUE_MS=setting,
                         SOUND_STAND_IN_HOLD=SETTING_HOLD)
        check(*setting_check(result, "alsa", setting, ms))
    # the host's own kernel sound library, if there is one, on a device that
    # does not exist: its calls are found, its own messages kept out
    result = attempt(driver, ["burst", "480"], "alsa", HALO2_PORT_SOUND_ALSA_LIBRARY="",
                     HALO2_PORT_SOUND_ALSA_DEVICE="port_test_no_such_device")
    check("installed kernel library, absent device: the output waits for one",
          [] if result.stderr in (["sound: ALSA unavailable, using silence"], [LOST_LINE.replace("windows", "alsa")])
          else ["got " + " | ".join(result.stderr)])
    # and waiting for one keeps no memory: every look, one a second, loads the
    # library again, and the settings it read (about 70 KB) used to stay behind
    settings = dict(base, HALO2_PORT_SOUND_OUTPUT="alsa", HALO2_PORT_SOUND_ALSA_LIBRARY="",
                    HALO2_PORT_SOUND_ALSA_DEVICE="port_test_no_such_device")
    waiter = subprocess.Popen([driver, "silent", "passes", str(9 * 48000), "20"], cwd=out, env=settings,
                              stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    sizes = []
    for seconds in (2.5, 4.5):
        time.sleep(seconds)
        sizes += [int(l.split()[1]) for l in Path(f"/proc/{waiter.pid}/status").read_text().splitlines()
                  if l.startswith("VmRSS")]
    waiter.wait()
    log.write(f"$ the wait's memory: {sizes} KB, exit {waiter.returncode}\n")
    check("installed kernel library, absent device: the wait keeps no memory",
          [] if len(sizes) == 2 and sizes[1] - sizes[0] < 100 and not waiter.returncode
          else [f"{sizes} KB, exit {waiter.returncode}"])
    return passed, failures, finish


def lost_device_check(result, kind, output="windows", chosen=None):
    """A device lost or missing for a while (LOST_KINDS, LOST_LINUX): (label,
    problems). chosen: auto's first choice (LOST_AUTO), whose name its own
    line and the first of the device's lines have."""
    how = LOST_KINDS[kind][1] if output == "windows" else LOST_LINUX[output][kind]
    problems = []
    said = [l for l in result.stderr if not re.fullmatch(rf"sound: {output} output: (\d+ underruns, \d+ frames dropped|"
                                                         r"followed the device's clock: .*)", l)]
    lines = [LOST_LINE.replace("windows", chosen or output), FOUND_LINE.replace("windows", output)]
    if said != ([f"sound: auto output: {chosen}"] if chosen else []) + lines or "STOPPED" in result.stdout or result.value("ACTIVE") != ["1"]:
        problems.append("messages " + " | ".join(result.stderr))
    taken = frame_numbers(result.record)
    gaps = [(i, b - a - 1) for i, (a, b) in enumerate(zip(taken, taken[1:])) if b != a + 1]
    if kind in ("absent", "taken", "halfway"):
        # the gap is before the first frame
        gap = taken[0] if taken else None
        wrong = gaps
    else:
        gap = gaps[0][1] if gaps else None
        wrong = gaps[1:] or not taken or taken[0] != 0
        # the device's own count of what it had taken when it went
        before = [int(line.split()[1]) for line in result.calls if line.startswith("gone ")]
        if not gaps or before != [gaps[0][0] + 1]:
            problems.append(f"the device went after {before} frames, the gap is after "
                            f"{gaps[0][0] + 1 if gaps else None}")
    # the blocks a stuck device kept are its own: not let go, not used again
    touched = [line for line in result.calls if line.startswith("kept ")]
    if touched:
        problems.append(f"{len(touched)} blocks the device still had were touched: {touched[0]}")
    if wrong or gap is None or any(size < 0 for _, size in gaps):
        problems.append(f"{len(taken)} frames taken, gaps {gaps[:4]}")
    else:
        least = 0 if kind == "stuck" else LOST_MS - QUEUE_DEFAULT_MS
        most = LOST_MS + 1000 + LOST_SLACK_MS + (2000 if kind == "stuck" else 0)
        if not least * 48 <= gap <= most * 48:
            problems.append(f"a gap of {gap // 48} ms")
    if not taken or taken[-1] != LOST_FRAMES - 1:
        problems.append(f"the last frame taken is {taken[-1] if taken else None}, not {LOST_FRAMES - 1}")
    writes = result.value("WRITES")
    problems += write_problems(writes)
    return (f"a sound device gone for {LOST_MS} ms ({how}): the output finds one again and plays to the "
            f"end (a gap of {gap // 48 if gap is not None else '?'} ms, {write_text(writes)})", problems)


def windows_outputs(host_env, log):
    """The Windows output as a Windows program under Wine, with its stand-in DLL."""
    sys.path.insert(0, str(ROOT / "port"))
    try:
        import probe
    except ImportError as error:
        return None, f"not run: no port/probe.py ({error})", None
    finally:
        sys.path.pop(0)
    tools = probe.windows_tools()
    dll_dir = probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
    if not tools or not dll_dir:
        return None, "not run: needs lld-link, llvm-readobj, llvm-dlltool and a folder of 32-bit Windows DLLs", None
    wine, why_not = probe.wine_ready()
    out = OUT / "outputs-windows"
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)

    def quiet(cmd):
        p = subprocess.run([str(c) for c in cmd], cwd=ROOT, capture_output=True, text=True, errors="replace",
                           timeout=120)
        log.write("$ " + " ".join(map(str, cmd)) + "\n" + p.stdout + p.stderr)
        if p.returncode or p.stderr.strip():
            raise RuntimeError(" ".join(map(str, cmd[:1] + cmd[-3:])) + ": " + (p.stdout + p.stderr)[-3000:])
        return p

    # the port's command for a sound file on Windows, warnings as errors, over
    # the runtime's stand-in headers; the host layer and start-up as the probe builds them
    port_cc = [c for c in probe.WINDOWS_PORT_CC if c != "-w"] + ["-Wall", "-Wextra", "-Werror",
                                                                 "-Wno-unused-parameter",
                                                                 "-I" + probe.WINDOWS_HOST_HEADERS]
    built = {}
    for name in ("output.c", "host_output.c", "output_windows.c", "outputs_test.c"):
        built[name] = out / (name[:-2] + ".obj")
        quiet(port_cc + ["-c", "port/sound/" + name, "-o", built[name]])
    built["stand-in"] = out / "stand_in_wave.obj"
    quiet(port_cc + ["-DSTAND_IN_WAVE", "-c", "port/sound/outputs_test_library.c", "-o", built["stand-in"]])
    built["music stand-in"] = out / "stand_in_music.obj"
    quiet(port_cc + ["-c", "port/sound/music_test_library.c", "-o", built["music stand-in"]])
    for key, src in (("host layer", "port/runtime/host_windows.c"), ("start", probe.WINDOWS_START),
                     ("start library", probe.WINDOWS_START_LIBRARY["msvcrt"])):
        built[key] = out / (Path(src).stem + ".obj")
        quiet(probe.WINDOWS_START_CC + ["-c", src, "-o", built[key]])

    def names(obj):
        p = subprocess.run([tools["nm"], obj], capture_output=True, text=True)
        return [line.split()[1] for line in p.stdout.splitlines() if len(line.split()) == 2 and line.split()[0] == "U"]

    imported = {}
    for obj in built.values():
        for name in names(obj):
            match = re.match(r"^__imp__(\w+)@(\d+)$", name)
            if match:
                imported[match[1]] = int(match[2])

    def import_library(name, decorated):
        listed = subprocess.run([tools["readobj"], "--coff-exports", os.path.join(dll_dir, name + ".dll")],
                                capture_output=True, text=True)
        exports = re.findall(r"^\s*Name: (\S+)$", listed.stdout, re.M)
        definition = out / (name + ".def")
        definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(
            ("%s@%d" % (e, decorated[e])) if e in decorated else e for e in exports)))
        library = out / (name + ".lib")
        quiet([tools["dlltool"], "-m", "i386", "-k", "-d", definition, "-l", library, "-D", name + ".dll"])
        return library

    libraries = [import_library("msvcrt", {})] + [import_library(name, imported)
                                                   for name in probe.WINDOWS_DECORATED_LIBRARIES]
    exe = out / "outputs_test.exe"
    quiet([tools["lld"]] + probe.WINDOWS_LINK_FLAGS + ["/ENTRY:" + probe.WINDOWS_ENTRY, "/OUT:" + str(exe),
                                                       "/WRAP:port_host_nanosleep"] +
          [built[k] for k in ("outputs_test.c", "output.c", "host_output.c", "output_windows.c",
                              "host layer",
                              "start", "start library")] + libraries)
    quiet([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO",
           "/OUT:" + str(out / WINDOWS_STAND_IN)] +
          ["/EXPORT:%s=%s" % pair for pair in sorted(WINDOWS_STAND_IN_EXPORTS.items())] +
          [built["stand-in"], built["music stand-in"], built["host layer"]] + libraries)
    if not wine:
        return None, "built (the program and its stand-in DLL), not run: " + why_not, None

    # every run with Wine's sound drivers off, so nothing can play here
    base = {k: v for k, v in test_settings.fresh(windows=True).items() if k not in OUTPUT_VARIABLES
            and k not in WINE_NO_SOUND and k != "ALSA_CONFIG_PATH"}
    base.update(WINE_NO_SOUND, WINEDEBUG="-all", LC_ALL="C", HALO2_PORT_GAMEPADS="0",
                HALO2_PORT_SOUND_WINDOWS_LIBRARY=WINDOWS_STAND_IN,
                HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY=WINDOWS_STAND_IN)
    base.pop("HALO2_PORT_WINDOWS_SECONDS", None)
    counter = [0]

    def settings_for(record, output, extra):
        settings = dict(base, SOUND_STAND_IN_RECORD="Z:" + str(record), HALO2_PORT_SOUND_OUTPUT=output, **extra)
        # Wine's own wave calls: no stand-in named
        return {k: v for k, v in settings.items() if v is not None}

    # the slow passes, a minute long, through the stand-in: started first
    def begin(arguments, output, **extra):
        counter[0] += 1
        record = out / f"run{counter[0]}.pcm"
        return BackgroundRun([wine, exe, *WINDOWS_LIMIT, *arguments], out, settings_for(record, output, extra),
                             out / f"run{counter[0]}", record, f"wine outputs_test.exe {' '.join(arguments)} {extra}")

    slow = (begin(["passes", str(MINUTE_FRAMES), SLOW_PASSES_MS], "windows", HALO2_PORT_SOUND_QUEUE_MS=SLOW_QUEUE_MS),
            begin(["passes", str(CONTRAST_FRAMES), SLOW_PASSES_MS], "windows"))
    paused = begin(LONG_PAUSE_ARGUMENTS, "windows", **LONG_PAUSE_SETTINGS)
    drifting = [(ppm, begin(DRIFT_ARGUMENTS, "windows", SOUND_STAND_IN_PPM=str(ppm),
                            HALO2_PORT_SOUND_QUEUE_MS=DRIFT_WINDOWS_QUEUE_MS)) for ppm in (DRIFT_PPM, -DRIFT_PPM)]
    losing = [(kind, begin(["passes", str(LOST_FRAMES), "20"], "windows", SOUND_STAND_IN_APPEND="1",
                           SOUND_STAND_IN_LOSE=f"{LOST_AFTER}:{LOST_KINDS[kind][0]}:{kind}",
                           SOUND_TEST_TICK_US=tick), tick)
              for kind, tick in [*((kind, None) for kind in LOST_KINDS), ("stuck", COARSE_TICK_US)]]
    held = [(name, begin(["steps", *steps], "windows", **extra))
            for name, steps, extra in (("held", WINDOWS_HELD_STEPS, WINDOWS_HELD_SETTINGS),
                                       ("late", WINDOWS_LATE_STEPS, WINDOWS_LATE_SETTINGS))]

    def attempt(arguments, output, **extra):
        counter[0] += 1
        record = out / f"run{counter[0]}.pcm"
        settings = settings_for(record, output, extra)
        paths = [out / f"run{counter[0]}.out", out / f"run{counter[0]}.err"]
        with open(paths[0], "wb") as stdout, open(paths[1], "wb") as stderr:
            code = subprocess.run([wine, str(exe), *WINDOWS_LIMIT, *arguments], cwd=out, env=settings,
                                  stdin=subprocess.DEVNULL,
                                  stdout=stdout, stderr=stderr, timeout=300).returncode
        texts = [p.read_text(errors="replace") for p in paths]
        log.write(f"$ wine outputs_test.exe {' '.join(arguments)} ({output}, {extra}): exit {code}\n" + "".join(texts))
        if code or "DONE" not in texts[0].replace("\r", "").splitlines():
            raise RuntimeError(f"outputs_test.exe {' '.join(arguments)} under Wine stopped with {code}: "
                               + "".join(texts)[-2000:])
        return OutputRun(texts[0], texts[1], record)

    passed, failures = [], []

    def check(label, problems):
        (failures if problems else passed).append(label + (": " + "; ".join(problems) if problems else ""))

    opened = "open 4294967295 1 2 48000 192000 4 16 0 0 0 0"
    for name, paced in (("mix-check.wav", False), ("game-impulse.wav", True)):
        reference = wave_samples(OUT / name)
        result = attempt(["replay", "Z:" + str(OUT / name)] + (["paced"] if paced else []), "windows")
        problems = []
        if result.frames != reference:
            at = next((i for i, (a, b) in enumerate(zip(result.frames, reference)) if a != b),
                      min(len(result.frames), len(reference)))
            problems.append(f"{len(result.frames)} frames taken, first difference at frame {at}")
        calls = result.plain_calls()
        if calls != [opened, "reset", f"close {len(reference)}"]:
            problems.append(f"calls {calls}")
        if any(not re.fullmatch(r"sound: windows output: \d+ underruns, 0 frames dropped", l) for l in result.stderr):
            problems.append("messages " + " | ".join(result.stderr))
        check(f"the mixer's {name} {'at its own pace' if paced else 'at once'} ({len(reference)} frames)", problems)
    result = attempt(["gap"], "windows")
    problems = []
    if result.stderr != ["sound: windows output: 1 underruns, 0 frames dropped"]:
        problems.append("report " + " | ".join(result.stderr))
    if result.frames != numbered(0, 9600):
        problems.append(f"{len(result.frames)} frames taken")
    if len(result.dry("dry")) != 1:
        problems.append("the stand-in ran dry %d times" % len(result.dry("dry")))
    check("underrun counted", problems)
    result = attempt(["burst", "24000"], "windows", SOUND_STAND_IN_SLOW="4", HALO2_PORT_SOUND_QUEUE_MS="50")
    problems, dropped, longest = drop_check(result, "windows", 24000)
    check(f"slow host ({dropped} of 24000 frames dropped, longest write {longest} us)", problems)
    check(*held_host_check(attempt(HELD_HOST_ARGUMENTS, "windows", **HELD_HOST_SETTINGS), "windows", "dry"))
    result = attempt(["gap"], "windows", SOUND_STAND_IN_FAIL_AFTER="3", SOUND_STAND_IN_APPEND="1")
    check("a failing device is let go, and the output goes on without one",
          [] if "STOPPED" not in result.stdout and result.stderr[:1] == [LOST_LINE] and
          result.frames[:3 * HOST_WRITE_FRAMES] == numbered(0, 3 * HOST_WRITE_FRAMES)
          else ["got " + " | ".join(result.stderr)])
    result = attempt(["burst", "480"], "windows", SOUND_STAND_IN_REFUSE="wave")
    check("no device at all: the output waits for one", [] if result.stderr[:1] == [LOST_LINE] and
          result.value("ACTIVE") == ["1"] and not result.frames else ["got " + " | ".join(result.stderr)])
    result = attempt(["burst", "480"], "windows", HALO2_PORT_SOUND_WINDOWS_LIBRARY="port_test_no_such_sound.dll")
    check("no library", [] if result.stderr == ["sound: Windows wave output unavailable, using silence"] and
          result.value("ACTIVE") == ["0"] else ["got " + " | ".join(result.stderr)])
    # six speakers asked for on a device that has two: its frames hold the
    # front pair with the centre and the rear on their sides
    result = attempt(["six", "9600"], "windows", SOUND_STAND_IN_REFUSE="six", SOUND_STAND_IN_APPEND="1",
                     HALO2_PORT_SOUND_CHANNELS="6")

    def folded(i):
        rear = 5 * i % 3000 - 1500 if i % 100 else 32000
        added = (3 * i % 4000 + rear) * 181
        added = abs(added) // 256 * (1 if added >= 0 else -1)
        return tuple(max(-32768, min(32767, front + added)) for front in
                     (i % 7000 if i % 100 else 20000, -(i % 5000)))
    check("six channels refused: played as two, the centre and the rear on their sides",
          [] if result.frames == [folded(i) for i in range(9600)] and
          "sound: windows output: the device takes no six channels, playing them as two" in result.stderr
          else [f"{len(result.frames)} frames, " + " | ".join(result.stderr)])
    result = attempt(["burst", "4800"], "auto")
    check("auto takes windows", [] if result.stderr == ["sound: auto output: windows"] and
          result.frames == numbered(0, 4800) else ["got " + " | ".join(result.stderr)])
    result = attempt(["burst", "480"], "auto", HALO2_PORT_SOUND_WINDOWS_LIBRARY="port_test_no_such_sound.dll")
    check("auto falls to silence", [] if result.stderr == ["sound: auto output: silence"] and
          result.value("ACTIVE") == ["0"] else ["got " + " | ".join(result.stderr)])

    # The library's own thread still in its code after its close: the
    # output keeps the library loaded, so the program ends cleanly.
    try:
        result = attempt(["wait", LINGER_WAIT_MS, "burst", "4800"], "windows")
        problems = [] if result.frames == numbered(0, 4800) and result.calls[-1:] == ["close 4800"] and \
            all(re.fullmatch(r"sound: windows output: \d+ underruns, 0 frames dropped", l) for l in result.stderr) \
            else [f"{len(result.frames)} frames taken, calls {result.calls[-1:]}, messages " + " | ".join(result.stderr)]
    except RuntimeError as error:
        problems = [str(error)[-600:]]
    check(f"the library's own thread in its code after the close, the program {LINGER_WAIT_MS} ms more: "
          "the library stays loaded, the program ends cleanly", problems)

    # The burst repeated, several runs at once (a run that does not end is
    # waited for, never stopped).
    def repeated(arguments, output, runs, at_once):
        bad = []
        for start in range(0, runs, at_once):
            waiting = []
            for _ in range(min(at_once, runs - start)):
                counter[0] += 1
                record = out / f"run{counter[0]}.pcm"
                paths = [out / f"run{counter[0]}.out", out / f"run{counter[0]}.err"]
                with open(paths[0], "wb") as stdout, open(paths[1], "wb") as stderr:
                    waiting.append((subprocess.Popen([wine, str(exe), *WINDOWS_LIMIT, *arguments], cwd=out,
                                                     env=settings_for(record, output, {}), stdin=subprocess.DEVNULL,
                                                     stdout=stdout, stderr=stderr), record, paths))
            for process, record, paths in waiting:
                code = process.wait()
                texts = [p.read_text(errors="replace").replace("\r", "") for p in paths]
                frames = recorded(record)
                if code or "DONE" not in texts[0].splitlines() or frames != numbered(0, 4800):
                    bad.append(f"exit {code}, {len(frames)} frames: " + " / ".join("".join(texts).splitlines())[-300:])
                for f in (record, Path(str(record) + ".calls")):
                    f.unlink(missing_ok=True)
        log.write(f"$ wine outputs_test.exe {' '.join(arguments)} ({output}) {runs} times, {at_once} at once: "
                  f"{runs - len(bad)} clean\n" + "".join(b + "\n" for b in bad))
        return bad

    # Wine's own wave calls, with no sound driver: a PC without a device
    for output, lines in (("windows", [LOST_LINE]), ("auto", ["sound: auto output: windows", LOST_LINE])):
        result = attempt(["silent", "burst", "4800"], output, HALO2_PORT_SOUND_WINDOWS_LIBRARY=None)
        check(f"Wine's wave calls, no sound driver: {output} says so and waits for a device",
              [] if result.stderr == lines and result.value("ACTIVE") == ["1"] else ["got " + " | ".join(result.stderr)])
    # and on the null device: the device opens, takes every block of the
    # mixer's two captures (zeros in place of their samples) with nothing
    # dropped, the mixer's writes stay short, the output finishes, and auto
    # takes it. That device plays faster than real time and in bursts, so
    # its underrun count is reported, not checked.
    config = out / "null-device.conf"
    config.write_text(NULL_DEVICE_CONFIG)
    null_device = dict(WINE_NULL_DEVICE, ALSA_CONFIG_PATH=str(config), HALO2_PORT_SOUND_WINDOWS_LIBRARY=None)
    counts = []
    for name, paced in (("mix-check.wav", False), ("game-impulse.wav", True)):
        frames = len(wave_samples(OUT / name))
        result = attempt(["silent", "replay", "Z:" + str(OUT / name)] + (["paced"] if paced else []), "windows",
                         **null_device)
        writes = result.value("WRITES")
        longest = int(writes[1]) if writes else None
        problems = []
        if result.value("ACTIVE") != ["1"] or result.value("SENT") != [str(frames)] or "STOPPED" in result.stdout:
            problems.append("not open, or not every frame sent: " + " ".join(result.stdout))
        underruns, dropped = result.counts("windows")
        if dropped or any(not re.fullmatch(r"sound: windows output: \d+ underruns, 0 frames dropped", l)
                          for l in result.stderr):
            problems.append("messages " + " | ".join(result.stderr))
        problems += write_problems(writes)
        counts.append(underruns)
        check(f"Wine's wave calls, null device: the mixer's {name} {'at its own pace' if paced else 'at once'} "
              f"({frames} frames, {write_text(writes)}, {underruns} underruns)", problems)
    result = attempt(["silent", "burst", "4800"], "auto", **null_device)
    check("Wine's wave calls, null device: auto takes windows",
          [] if result.stderr[:1] == ["sound: auto output: windows"] and result.value("ACTIVE") == ["1"] and
          all(re.fullmatch(r"sound: windows output: \d+ underruns, 0 frames dropped", l) for l in result.stderr[1:])
          else ["got " + " | ".join(result.stderr)])

    def finish():
        try:
            for label, problems in slow_pass_checks(slow[0].finish(log), slow[1].finish(log), "windows",
                                                    [opened, "reset", "close {}"], "dry"):
                check(label, problems)
        except (OSError, RuntimeError) as error:
            failures.append(f"slow passes: {str(error)[-2000:]}")
        try:
            check(*long_pause_check(paused.finish(log), "windows", "dry"))
        except (OSError, RuntimeError) as error:
            failures.append(f"long pause: {str(error)[-2000:]}")
        for name, background in held:
            try:
                check(*failing_host_check(name, "windows", background.finish(log)))
            except (OSError, RuntimeError, IndexError) as error:
                failures.append(f"failing host ({name}): {type(error).__name__} {str(error)[-2000:]}")
        for ppm, drifted in drifting:
            try:
                check(*drift_check(drifted.finish(log), "windows", ppm, "dry", True))
            except (OSError, RuntimeError) as error:
                failures.append(f"drift {ppm}: {str(error)[-2000:]}")
        for kind, lost, tick in losing:
            try:
                label, problems = lost_device_check(lost.finish(log), kind)
                check(label + (f", every sleep a whole tick of {int(tick) / 1000:.1f} ms" if tick else ""), problems)
            except (OSError, RuntimeError) as error:
                failures.append(f"lost device, {kind}: {str(error)[-2000:]}")
        # after the minute-long runs: the burst's runs at once would hold
        # their threads up
        bad = repeated(["burst", "4800"], "auto", REPEAT_RUNS, REPEAT_AT_ONCE)
        check(f"the burst that once ended with signal 11, {REPEAT_RUNS} times, {REPEAT_AT_ONCE} at once "
              f"({REPEAT_RUNS - len(bad)} clean)", bad[:3])
    return (passed, failures), None, finish


def host_output_checks(host, env, log):
    """Report lines, the number of checks passed, and whether all passed.
    A part that cannot build or run is reported, and the other parts of
    test.py go on."""
    finishing = []
    try:
        passed, failures, finish = outputs_linux(host, env, log)
        finishing.append(finish)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        passed, failures = [], [str(error)[-2000:]]
    try:
        result, why_not, finish = windows_outputs(env, log)
        if finish:
            finishing.append(finish)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        result, why_not = ([], [str(error)[-2000:]]), None
    # the minute-long runs of both parts went on meanwhile
    for finish in finishing:
        finish()
    lines = [f"host outputs (Linux): {len(passed)} of {len(passed) + len(failures)} passed ("
             + "; ".join(passed) + ")"]
    lines += ["FAIL host outputs: " + f for f in failures]
    count, ok = len(passed), not failures
    if result is None:
        lines.append("host outputs (Windows): " + why_not)
    else:
        passed, failures = result
        lines.append(f"host outputs (Windows, under Wine): {len(passed)} of {len(passed) + len(failures)} passed ("
                     + "; ".join(passed) + ")")
        lines += ["FAIL host outputs (Windows): " + f for f in failures]
        count += len(passed)
        ok = ok and not failures
    return lines, count, ok


# ---- The speakers' voice (voice_source.c): its device checks, by
# voice_source_test.c. "unit" drives the source's mix directly on the
# device's own routing. "device" runs the whole device on the test clock
# with a wave capture, linked with a copy of mixer.c that makes the one
# call the source needs (VOICE_MIXER_CALL, after the streams and before the
# input buffers' mix): the change requested of the device's owner, made
# here in the copy only until mixer.c makes the call itself.
VOICE_MIXER_ANCHOR = ("    for (LPDIRECTSOUNDSTREAM s = sound_device.streams; s; s = s->next)\n"
                      "        sound_stream_mix(s, mix, count);\n")
VOICE_MIXER_CALL = "    sound_voice_mix(mix, count);\n"


def voice_mixer(log):
    """The mixer the device check links: mixer.c itself once it calls the
    source, else a copy with the call; None when the copy cannot be made."""
    source = (SOUND / "mixer.c").read_text()
    if "sound_voice_mix(" in strip_comments(source):
        return SOUND / "mixer.c", "the device's own mixer.c, which makes the call"
    if source.count(VOICE_MIXER_ANCHOR) != 1 or source.count('#include "state.h"\n') != 1:
        return None, "mixer.c's render step changed: the copy with the call cannot be made"
    directory = OUT / "voice"
    directory.mkdir(parents=True, exist_ok=True)
    copy = directory / "mixer.c"
    copy.write_text(source.replace('#include "state.h"\n', '#include "state.h"\n#include "voice_source.h"\n')
                    .replace(VOICE_MIXER_ANCHOR, VOICE_MIXER_ANCHOR + VOICE_MIXER_CALL))
    log.write(f"voice: mixer.c copied to {copy} with the call after the streams\n")
    return copy, "a copy of mixer.c with the one call added (requested of the device's owner)"


def voice_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    try:
        test = compile_one(host, SOUND / "voice_source_test.c", "voice_", log)
        mixer, how = voice_mixer(log)
        extra = [test]
        if mixer is not None and mixer != SOUND / "mixer.c":
            patched = compile_one(host + ["-I" + str(SOUND)], mixer, "voice_", log)
            extra.append(patched)
        renamed = link_objects(extra, nm, log)
        linked = [objects[o] for o in device_objects]
        binaries = {"unit": linked}
        if mixer is not None:
            if mixer == SOUND / "mixer.c":
                binaries["device"] = linked
            else:
                binaries["device"] = [renamed[patched] if o.name == "sound_mixer.o" else objects[o]
                                      for o in device_objects]
        passed, failed, lines = 0, [], []
        for mode, inputs in binaries.items():
            binary = OUT / ("voice_" + mode + "_test")
            run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary, renamed[test]] +
                inputs + ["-lpthread", "-lm", "-ldl"], log)
            capture = OUT / "voice" / "device.wav"
            capture.parent.mkdir(parents=True, exist_ok=True)
            run_env = dict(env, HALO2_PORT_SOUND_WAV=str(capture)) if mode == "device" else env
            p = subprocess.run([binary, mode] + ([str(capture)] if mode == "device" else []), cwd=OUT, env=run_env,
                               capture_output=True, text=True, timeout=60)
            log.write(f"$ {binary} {mode}: exit {p.returncode}\n" + p.stdout + p.stderr)
            capture.unlink(missing_ok=True)
            results = [l.split(" ", 2) for l in p.stdout.splitlines() if l.startswith(("PASS ", "FAIL "))]
            passed += sum(1 for r in results if r[0] == "PASS")
            failed += [" ".join(r) for r in results if r[0] == "FAIL"]
            if "DONE" not in p.stdout.splitlines() or (p.returncode and not failed):
                failed.append(f"{mode}: stopped with exit {p.returncode}")
            lines.append(f"{mode} {sum(1 for r in results if r[0] == 'PASS')} of {len(results)}")
        summary = (f"voice source: {passed} of {passed + len(failed)} passed ({'; '.join(lines)}; device through "
                   + (how if mixer is not None else "nothing: " + how) + ")")
        return [summary] + ["FAIL voice source: " + f for f in failed], passed, not failed and mixer is not None
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        return ["FAIL voice source: " + str(error)[-2000:]], 0, False


# ---- The device's own clock (mixer.c): while a host output plays, the
# device renders every 10 ms on a thread of its own, so a game that calls
# it only once a slow frame still gives the host a whole stream.
# clock_test.c plays three known sounds (a 2 s buffer, a stream of four
# 0.5 s packets, a 1 s buffer) and makes the device's work call only after
# each of CLOCK_PAUSES_MS, each longer than the default queue's lead, as
# the game's main loop updates its sound once a frame (4 to 7 s a frame in
# the menus on a busy host in round 253). Through the default queue each
# output takes the whole stream with no gap but a busy machine's hold-ups
# (OUTPUT_RESERVE_US's note), every sound sample for sample, and the
# completions are delivered at the game's work call only; without the
# clock (HALO2_PORT_SOUND_TICK_MS=0) the same run leaves the host dry at
# every pause and cuts the sounds; a wave file has no clock thread (the
# mixer's pace is the game's) and gets every sound too. The clock thread's
# own processor time must stay under CLOCK_MOST_CPU of one CPU (it renders
# what the game's next call would have rendered; it adds only its wakes),
# and it is set beside the run without the clock through a queue long
# enough to keep everything (CLOCK_WHOLE_QUEUE_MS).
CLOCK_PAUSES_MS = "1500,3000,2500,1500,500"
CLOCK_PAUSES = 5
CLOCK_MOST_CPU = 0.02
CLOCK_WHOLE_QUEUE_MS = "8000"
# clock_test.c's rooms run: the seconds at its end that must be exactly
# silent and cost no more a frame than its start, with sound going in.
ROOMS_LAST_S = 10
# clock_test.c's jump run: the most of a jump of the clock the device renders
# with no output (mixer.c's most_elapsed_s); then it goes on at the clock's
# pace, the looped sound still playing (status 1).
JUMP_MOST_FRAMES = 60 * 48000
CLOCK_CALLBACKS = ["0", "4", "1", "2", "3", "4"]


def clock_sounds():
    """The three sounds clock_test.c plays, as stereo frame bytes (its
    sample formulas, in 32-bit unsigned arithmetic)."""
    def frames(count, left, right):
        samples = array.array("h", bytes(4 * count))
        samples[0::2] = array.array("h", (left(i & 0xffffffff) for i in range(count)))
        samples[1::2] = array.array("h", (right(i) for i in range(count)))
        if sys.byteorder != "little":
            samples.byteswap()
        return samples.tobytes()
    m = 0xffffffff
    return {"the 2 s buffer": frames(96000, lambda i: 1000 + (i * 7919 & m) % 20000,
                                     lambda i: -(1000 + (i * 104729 & m) % 16000)),
            "the stream's four packets": frames(96000, lambda i: -(2000 + (i * 3571 & m) % 15000),
                                                lambda i: 2000 + (i * 65537 & m) % 12000),
            "the 1 s buffer": frames(48000, lambda i: 3000 + (i * 48611 & m) % 9000,
                                     lambda i: 3000 + (i * 86243 & m) % 10000)}


def clock_sound_problems(data):
    """Each of the three sounds once, whole and sample for sample, in the
    order played. data: the stereo frames an output took."""
    problems, places = [], []
    for name, sound in clock_sounds().items():
        at = data.find(sound)
        while at >= 0 and at % 4:
            at = data.find(sound, at + 1)
        if at < 0:
            start = data.find(sound[:40])
            whole = 0
            if start >= 0:
                while whole < len(sound) // 4 and data[start + 4 * whole:start + 4 * whole + 4] == \
                        sound[4 * whole:4 * whole + 4]:
                    whole += 1
            problems.append(f"{name} not whole ({whole} of {len(sound) // 4} frames from its start)"
                            if start >= 0 else f"{name} missing")
        elif data.find(sound, at + 1) >= 0:
            problems.append(f"{name} twice")
        places.append(at)
    if not problems and places != sorted(places):
        problems.append("the sounds out of order")
    return problems


def clock_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "clock"
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "clock_test.c", "clock_", log)
        renamed = link_objects([test], nm, log)
        binary = OUT / "clock_test"
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary, renamed[test]] +
            [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        libraries = {}
        for kind in ("alsa", "pulse"):
            libraries[kind] = out / f"stand_in_{kind}.so"
            run(STAND_IN_CC + [f"-DSTAND_IN_{kind.upper()}", "-o", libraries[kind],
                               SOUND / "outputs_test_library.c", "-lpthread"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        base.update(HALO2_PORT_SOUND_ALSA_LIBRARY=str(libraries["alsa"]),
                    HALO2_PORT_SOUND_PULSE_LIBRARY=str(libraries["pulse"]))
        runs = {}
        for label, extra in (("wave", {"HALO2_PORT_SOUND_WAV": str(out / "wave.wav")}),
                             ("alsa", {"HALO2_PORT_SOUND_OUTPUT": "alsa"}),
                             ("pulse", {"HALO2_PORT_SOUND_OUTPUT": "pulse"}),
                             ("alsa without the clock", {"HALO2_PORT_SOUND_OUTPUT": "alsa",
                                                         "HALO2_PORT_SOUND_TICK_MS": "0"}),
                             ("alsa without the clock, whole queue", {
                                 "HALO2_PORT_SOUND_OUTPUT": "alsa", "HALO2_PORT_SOUND_TICK_MS": "0",
                                 "HALO2_PORT_SOUND_QUEUE_MS": CLOCK_WHOLE_QUEUE_MS})):
            name = f"run{len(runs) + 1}"
            record = out / (name + ".pcm")
            runs[label] = BackgroundRun([binary, "play", CLOCK_PAUSES_MS], out,
                                        dict(base, SOUND_STAND_IN_RECORD=str(record), **extra), out / name, record,
                                        f"clock_test play {CLOCK_PAUSES_MS} ({label})")
        results = {label: r.finish(log) for label, r in runs.items()}
        rooms = run([binary, "rooms"], log)
        passed, failed = [], []

        def check(label, problems):
            (failed if problems else passed).append(label + (": " + "; ".join(problems) if problems else ""))

        def common(result, moved):
            problems = []
            if result.value("MOVED") != [str(moved), str(CLOCK_PAUSES)]:
                problems.append(f"the device rendered with no call over {result.value('MOVED')} pauses")
            if result.value("CALLBACKS") != CLOCK_CALLBACKS:
                problems.append(f"completions delivered (before, after the work call, order) "
                                f"{result.value('CALLBACKS')}")
            return problems

        wall = {label: int((r.value("WALL_US") or ["0"])[0]) for label, r in results.items()}

        def work(result):
            return (result.value("WORK_US") or ["?"])[0]

        cpu = {label: int((r.value("CPU_US") or ["0"])[0]) for label, r in results.items()}
        # the wave file: no clock thread, every sound
        result = results["wave"]
        data = (out / "wave.wav").read_bytes()[44:] if (out / "wave.wav").exists() else b""
        problems = common(result, 0) + clock_sound_problems(data)
        if result.value("CLOCK_THREAD") != ["none"] or result.value("LIVE") != ["0"]:
            problems.append(f"a clock thread with a wave file: {result.value('CLOCK_THREAD')}")
        check(f"clock: a wave file keeps the game's pace (no clock thread; the three sounds whole, "
              f"{len(data) // 4} frames)", problems)
        # each host output through the default queue, with the clock
        for kind, note in (("alsa", "underrun"), ("pulse", "dry")):
            result = results[kind]
            data = result.record.read_bytes() if result.record.exists() else b""
            problems = common(result, CLOCK_PAUSES) + clock_sound_problems(data)
            spells = result.spells(note)
            if len(spells) != len(result.dry(note)):
                problems.append(f"dry spells without their hold-up fields: {result.dry(note)[:5]}")
            problems += hold_up_problems(spells) + pace_problems(result)
            underruns, dropped = result.counts(kind)
            if dropped or any(not re.fullmatch(rf"sound: {kind} output: \d+ underruns, 0 frames dropped", l)
                              for l in result.stderr):
                problems.append("messages " + " | ".join(result.stderr))
            # everything rendered from the device's start to its release
            if len(data) // 4 < wall[kind] * 48 // 1000 * 95 // 100:
                problems.append(f"{len(data) // 4} frames taken in {wall[kind] // 1000} ms")
            thread = result.value("CLOCK_THREAD") or ["none"]
            share = int(thread[0]) / wall[kind] if thread[0] != "none" and wall[kind] else None
            if share is None:
                problems.append("no clock thread")
            elif share >= CLOCK_MOST_CPU:
                problems.append(f"the clock thread took {share:.2%} of one CPU")
            cost = (f"the clock thread {int(thread[0]) // 1000} ms of CPU in {wall[kind] / 1e6:.1f} s, "
                    f"{share:.2%} of one CPU, {thread[1]} wakes" if share is not None else "no clock thread")
            check(f"clock: {kind} through the default queue, the game's calls {CLOCK_PAUSES_MS} ms apart "
                  f"({len(data) // 4} frames, {hold_up_text(spells)}, the three sounds whole, completions at "
                  f"the game's work call only, its longest work call {work(result)} us against "
                  f"{work(results['alsa without the clock, whole queue'])} us without the clock; "
                  f"{cost}; the whole process {cpu[kind] // 1000} ms against "
                  f"{cpu['alsa without the clock, whole queue'] // 1000} ms without the clock through a "
                  f"{CLOCK_WHOLE_QUEUE_MS} ms queue)", problems)
        # the same through the default queue without the clock: dry at each pause, the sounds cut
        result = results["alsa without the clock"]
        data = result.record.read_bytes() if result.record.exists() else b""
        problems = common(result, 0)
        spells = [s for s in result.spells("underrun") if s[0] >= LONGEST_HOLD_UP_US]
        underruns, dropped = result.counts("alsa")
        cut = clock_sound_problems(data)
        if len(spells) < CLOCK_PAUSES - 2 or not dropped or len(cut) < 2:
            problems.append(f"{len(spells)} long dry spells, {dropped} frames dropped, cut: {cut}")
        check(f"clock: alsa without the clock (HALO2_PORT_SOUND_TICK_MS=0) runs dry at the pauses "
              f"({len(spells)} dry spells of {LONGEST_HOLD_UP_US // 1000} ms or more, {dropped} frames dropped, "
              f"{len(cut)} of 3 sounds cut)", problems)
        result = results["alsa without the clock, whole queue"]
        data = result.record.read_bytes() if result.record.exists() else b""
        problems = common(result, 0) + clock_sound_problems(data)
        check(f"clock: alsa without the clock through a {CLOCK_WHOLE_QUEUE_MS} ms queue keeps the sounds whole",
              problems)
        # the rooms: a tail left to decay goes exactly silent, at no more cost than with sound going in
        found = re.search(r"^ROOMS (\d+) (\d+) (\d+) (\d+)$", rooms, re.M)
        problems = [] if found else ["no ROOMS line: " + rooms[-300:]]
        if found:
            loud_ns, last_ns, sounding, silent_end = map(int, found.groups())
            if sounding:
                problems.append(f"{sounding} frames of the last {ROOMS_LAST_S} s not silent")
            if last_ns > loud_ns:
                problems.append(f"{last_ns} ns a frame once quiet against {loud_ns} ns with sound going in")
        check(f"clock: the rooms' tails go silent and then cost no more (2 s of sound into both rooms, then 30 s "
              f"of none: {loud_ns} ns a frame with sound going in, {last_ns} ns over the last {ROOMS_LAST_S} s, "
              f"the last {silent_end / 48000:.1f} s exactly zero)" if found else "clock: the rooms' tails",
              problems)
        # eight hours asleep: with no output a minute of it at most; with one playing (its clock thread
        # looks every 10 ms) none, so a sound that was playing goes on from where it was
        for label, extra, want, text in (
                ("no output", {}, [JUMP_MOST_FRAMES, 480, 0, 1], f"renders {JUMP_MOST_FRAMES // 48000} s of sound and goes on"),
                ("an output playing", {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_RECORD": str(out / "jump.pcm")},
                 [0, 480, 1, 1], "renders none of it, and every sound goes on from where it was")):
            jumped = re.search(r"^JUMP (\d+) (\d+) (\d+) (\d+) (\d+)$",
                               run([binary, "jump"], log, env=dict(base, **extra)), re.M)
            rendered = list(map(int, jumped.groups())) if jumped else [None] * 5
            check(f"clock: a jump of eight hours (the program stopped, the machine asleep), {label}: {text} "
                  f"(24 voices, {rendered[4]} us)", [] if rendered[:4] == want else
                  [f"frames after the jump, 10 ms later, a 2 s sound's status, a looped one's {rendered[:4]}"])
        for path in out.glob("*.pcm"):
            path.unlink()
        (out / "wave.wav").unlink(missing_ok=True)
        summary = f"device clock: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"
        lines, count, ok = [summary] + ["FAIL device clock: " + f for f in failed], len(passed), not failed
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        lines, count, ok = ["FAIL device clock: " + str(error)[-2000:]], 0, False
    try:
        result, why_not = clock_windows(env, log)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        result, why_not = ([], [str(error)[-2000:]]), None
    if result is None:
        lines.append("device clock (Windows): " + why_not)
    else:
        passed, failed = result
        lines.append(f"device clock (Windows, under Wine): {len(passed)} of {len(passed) + len(failed)} passed ("
                     + "; ".join(passed) + ")")
        lines += ["FAIL device clock (Windows): " + f for f in failed]
        count += len(passed)
        ok = ok and not failed
    return lines, count, ok


class TimedRun:
    """A program run with its own processor time (the host's figures for
    the child, which under Wine is the Windows program's whole process)."""
    def __init__(self, cmd, cwd, env, prefix, record, label):
        self.label, self.record, self.cmd = label, record, [str(c) for c in cmd]
        self.paths = [Path(str(prefix) + ".out"), Path(str(prefix) + ".err")]
        with open(self.paths[0], "wb") as stdout, open(self.paths[1], "wb") as stderr:
            self.process = subprocess.Popen(self.cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL,
                                            stdout=stdout, stderr=stderr)

    def finish(self, log):
        _, status, usage = os.wait4(self.process.pid, 0)
        self.process.returncode = code = os.waitstatus_to_exitcode(status)
        self.cpu_us = int((usage.ru_utime + usage.ru_stime) * 1e6)
        texts = [p.read_text(errors="replace") for p in self.paths]
        log.write(f"$ {self.label}: {' '.join(self.cmd)}: exit {code}, {self.cpu_us} us of CPU\n" + "".join(texts))
        if code or "DONE" not in texts[0].replace("\r", "").splitlines():
            raise RuntimeError(f"{self.label} stopped with {code}: " + "".join(texts)[-2000:])
        return OutputRun(texts[0], texts[1], self.record, parse=False)


def windows_device_program(out, driver, log, names=None):
    """The device's files (or those of names) and a driver of its own
    (clock_test.c, order_test.c) built with the port's Windows command (warnings as
    errors), linked with the runtime's host layer, start-up and import
    libraries as the Windows outputs part built them this run, in a fresh
    folder out with the wave stand-in DLL beside it. Returns (program,
    wine, None), or (None, None, why not)."""
    made = OUT / "outputs-windows"
    needed = ["host_windows.obj", WINDOWS_STAND_IN]
    sys.path.insert(0, str(ROOT / "port"))
    try:
        import probe
    except ImportError as error:
        return None, None, f"not run: no port/probe.py ({error})"
    finally:
        sys.path.pop(0)
    tools = probe.windows_tools()
    start = [made / (Path(source).stem + ".obj") for source in (probe.WINDOWS_START,
                                                               probe.WINDOWS_START_LIBRARY["msvcrt"])]
    libraries = [made / (name + ".lib") for name in ("msvcrt",) + probe.WINDOWS_DECORATED_LIBRARIES]
    if not tools or any(not (made / n).exists() for n in needed) or any(not o.exists() for o in start) or \
            any(not l.exists() for l in libraries):
        return None, None, "not run: the Windows outputs part built no program this run"
    wine, why_not = probe.wine_ready()
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    port_cc = [c for c in probe.WINDOWS_PORT_CC if c != "-w"] + ["-Wall", "-Wextra", "-Werror",
                                                                 "-Wno-unused-parameter",
                                                                 "-I" + probe.WINDOWS_HOST_HEADERS]
    objects = []
    for source in [p for p in sorted(SOUND.glob("*.c")) if "_test" not in p.stem and p.stem not in ("pulse", "alsa")
                   and (names is None or p.name in names)] + [driver]:
        obj = out / (source.stem + ".obj")
        p = subprocess.run(port_cc + ["-c", str(source), "-o", str(obj)], cwd=ROOT, capture_output=True, text=True,
                           errors="replace", timeout=120)
        log.write(f"$ {' '.join(port_cc)} -c {source}\n{p.stdout}{p.stderr}")
        if p.returncode or p.stderr.strip():
            raise RuntimeError(f"{source.name} for Windows: {(p.stdout + p.stderr)[-3000:]}")
        objects.append(obj)
    exe = out / (driver.stem + ".exe")
    p = subprocess.run([tools["lld"]] + probe.WINDOWS_LINK_FLAGS + ["/ENTRY:" + probe.WINDOWS_ENTRY, "/OUT:" + str(exe)] +
                       [str(o) for o in objects + [made / "host_windows.obj"] + start + libraries], cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=120)
    log.write(f"$ lld-link {exe.name}\n{p.stdout}{p.stderr}")
    if p.returncode or p.stderr.strip():
        raise RuntimeError(f"{exe.name}: " + (p.stdout + p.stderr)[-3000:])
    shutil.copy(made / WINDOWS_STAND_IN, out / WINDOWS_STAND_IN)
    if not wine:
        return None, None, "built, not run: " + why_not
    return exe, wine, None


def windows_device_env(env):
    """A Windows device program's environment under Wine: Wine's sound
    drivers off, the wave output through its stand-in DLL, what lies under
    10 Hz left in the mix as in the other exact checks."""
    base = {k: v for k, v in test_settings.fresh(windows=True).items() if k not in OUTPUT_VARIABLES
            and k not in WINE_NO_SOUND and k != "ALSA_CONFIG_PATH"}
    base.update(WINE_NO_SOUND, WINEDEBUG="-all", LC_ALL="C", HALO2_PORT_GAMEPADS="0",
                HALO2_PORT_SOUND_WINDOWS_LIBRARY=WINDOWS_STAND_IN, HALO2_PORT_SOUND_OUTPUT="windows",
                HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY=WINDOWS_STAND_IN,
                HALO2_PORT_SOUND_MUSIC_LIBRARY=WINDOWS_STAND_IN, HALO2_PORT_SOUND_DEEP="keep")
    return base


def clock_windows(env, log):
    """The device's clock in a Windows build under Wine, through the wave
    output and its stand-in DLL (windows_device_program), Wine's sound
    drivers off. Returns ((passed, failed), None), or (None, why not)."""
    out = OUT / "clock-windows"
    exe, wine, why_not = windows_device_program(out, SOUND / "clock_test.c", log)
    if not exe:
        return None, why_not
    base = windows_device_env(env)
    runs = {}
    for label, extra in (("windows", {}), ("windows without the clock", {"HALO2_PORT_SOUND_TICK_MS": "0"}),
                         ("windows without the clock, whole queue", {"HALO2_PORT_SOUND_TICK_MS": "0",
                                                                     "HALO2_PORT_SOUND_QUEUE_MS": CLOCK_WHOLE_QUEUE_MS})):
        name = f"run{len(runs) + 1}"
        record = out / (name + ".pcm")
        runs[label] = TimedRun([wine, exe, "play", CLOCK_PAUSES_MS], out,
                               dict(base, SOUND_STAND_IN_RECORD="Z:" + str(record), **extra), out / name, record,
                               f"wine clock_test.exe play {CLOCK_PAUSES_MS} ({label})")
    results = {label: r.finish(log) for label, r in runs.items()}
    cpu = {label: r.cpu_us for label, r in runs.items()}
    passed, failed = [], []

    def check(label, problems):
        (failed if problems else passed).append(label + (": " + "; ".join(problems) if problems else ""))

    def common(result, moved):
        problems = []
        if result.value("MOVED") != [str(moved), str(CLOCK_PAUSES)]:
            problems.append(f"the device rendered with no call over {result.value('MOVED')} pauses")
        if result.value("CALLBACKS") != CLOCK_CALLBACKS:
            problems.append(f"completions delivered (before, after the work call, order) {result.value('CALLBACKS')}")
        return problems

    result = results["windows"]
    wall = int((result.value("WALL_US") or ["0"])[0])
    data = result.record.read_bytes() if result.record.exists() else b""
    problems = common(result, CLOCK_PAUSES) + clock_sound_problems(data)
    spells = result.spells("dry")
    problems += hold_up_problems(spells) + pace_problems(result)
    underruns, dropped = result.counts("windows")
    if dropped or any(not re.fullmatch(r"sound: windows output: \d+ underruns, 0 frames dropped", l)
                      for l in result.stderr):
        problems.append("messages " + " | ".join(result.stderr))
    if len(data) // 4 < wall * 48 // 1000 * 95 // 100:
        problems.append(f"{len(data) // 4} frames taken in {wall // 1000} ms")
    check(f"clock: windows through the default queue, the game's calls {CLOCK_PAUSES_MS} ms apart "
          f"({len(data) // 4} frames, {hold_up_text(spells)}, the three sounds whole, completions at the game's "
          f"work call only, its longest work call {(result.value('WORK_US') or ['?'])[0]} us against "
          f"{(results['windows without the clock, whole queue'].value('WORK_US') or ['?'])[0]} us without the "
          f"clock; the whole process {cpu['windows'] // 1000} ms of CPU against "
          f"{cpu['windows without the clock, whole queue'] // 1000} ms without the clock through a "
          f"{CLOCK_WHOLE_QUEUE_MS} ms queue)", problems)
    result = results["windows without the clock"]
    data = result.record.read_bytes() if result.record.exists() else b""
    problems = common(result, 0)
    spells = [s for s in result.spells("dry") if s[0] >= LONGEST_HOLD_UP_US]
    underruns, dropped = result.counts("windows")
    cut = clock_sound_problems(data)
    if len(spells) < CLOCK_PAUSES - 2 or not dropped or len(cut) < 2:
        problems.append(f"{len(spells)} long dry spells, {dropped} frames dropped, cut: {cut}")
    check(f"clock: windows without the clock (HALO2_PORT_SOUND_TICK_MS=0) runs dry at the pauses "
          f"({len(spells)} dry spells of {LONGEST_HOLD_UP_US // 1000} ms or more, {dropped} frames dropped, "
          f"{len(cut)} of 3 sounds cut)", problems)
    result = results["windows without the clock, whole queue"]
    data = result.record.read_bytes() if result.record.exists() else b""
    check(f"clock: windows without the clock through a {CLOCK_WHOLE_QUEUE_MS} ms queue keeps the sounds whole",
          common(result, 0) + clock_sound_problems(data))
    for path in out.glob("*.pcm"):
        path.unlink()
    return (passed, failed), None


# ---- The device's start-up and shutdown order (order_test.c, with
# mixer.c's start and stop and output.c's and host_output.c's open and
# close): the output opens with the device and closes with it, once a
# device whatever its references; the queue's thread and the device's
# clock thread start with the first device and serve every later one; a
# device made again opens its output again (auto says its choice once a
# process); the program's end closes a device that was never released.
# order_test.c makes the device three times: the first plays a 4 s sound
# and is released 0.5 s in, the second plays a 0.5 s sound whole and is
# released 0.8 s in, the third plays another 4 s sound and is left to the
# program's end 0.4 s in. Each device's frames (the stand-in's close line
# gives how many) must be silence until its sound starts, then the sound
# from its first frame, sample for sample: cut by the release (at least
# ORDER_LEAST_CUT_S of it), whole and then silence, cut by the end; they
# must be ORDER_LEAST_SHARE of the device's time or more (it renders from
# its clock's start, inside the creation call once the output has opened,
# to its release, so its time is taken from the creation call's return:
# until 2026-12-16 it was taken from before the call, and under Wine,
# where the first open loads the wave library, a full test at a load near
# 150 with nothing else under Wine had the first device give 24,726 frames
# in 554 ms, 93%), and the stand-in's calls each device's open and its
# drain and close, nothing between (the stand-in adds each device's to its
# files: SOUND_STAND_IN_APPEND). A wave file (HALO2_PORT_SOUND_WAV) takes
# the three devices' frames one after another (until 2026-12-16 a device
# made again started the file anew), and starts no thread.
ORDER_CALLS = {"alsa": (["open default 0 1", "wait 0", "shape 2 3 2 48000 1 50000"], "drain", "close"),
               "pulse": (["connect -|Halo 2|-|Game sound 1 3 48000 2 - 9600"], "drain", "free"),
               "windows": (["open 4294967295 1 2 48000 192000 4 16 0 0 0 0"], "reset", "close")}
ORDER_DRY = {"alsa": "underrun", "pulse": "dry", "windows": "dry"}
ORDER_DEVICES = 3
ORDER_LEAST_CUT_S = {1: 0.45, 3: 0.35}
ORDER_LEAST_SHARE = 0.95
ORDER_SLACK_US = 100000


def order_sounds():
    """The three sounds order_test.c plays, as stereo frame bytes (its
    sample formulas, in 32-bit unsigned arithmetic)."""
    def frames(count, left, right):
        samples = array.array("h", bytes(4 * count))
        samples[0::2] = array.array("h", (left(i) for i in range(count)))
        samples[1::2] = array.array("h", (right(i) for i in range(count)))
        if sys.byteorder != "little":
            samples.byteswap()
        return samples.tobytes()
    m = 0xffffffff
    return {1: frames(192000, lambda i: 1500 + (i * 6007 & m) % 18000, lambda i: -(1500 + (i * 92821 & m) % 14000)),
            2: frames(24000, lambda i: -(2500 + (i * 4099 & m) % 13000), lambda i: 2500 + (i * 77003 & m) % 11000),
            3: frames(192000, lambda i: 3500 + (i * 52361 & m) % 8000, lambda i: 3500 + (i * 81019 & m) % 9000)}


def order_device_problems(data, number, sound):
    """One device's frames (bytes): silence, then its sound from its first
    frame, cut (devices 1 and 3) or whole and silence after it (device 2).
    Returns (problems, frames of the sound played)."""
    start = len(data) - len(data.lstrip(b"\0"))
    start -= start % 4
    rest = data[start:]
    if number == 2:
        if rest[:len(sound)] != sound or rest[len(sound):].strip(b"\0"):
            same = len(os.path.commonprefix([rest, sound])) // 4
            return [f"device 2: after the silence {same} frames of the sound, then other frames"], same
        return [], len(sound) // 4
    played = len(rest) // 4
    if rest != sound[:len(rest)]:
        same = len(os.path.commonprefix([rest, sound])) // 4
        return [f"device {number}: {same} of the {played} frames after the silence are its sound's"], same
    least = int(ORDER_LEAST_CUT_S[number] * 48000)
    if not least <= played < len(sound) // 4:
        return [f"device {number}: {played} frames of its sound before the cut, not {least} to "
                f"{len(sound) // 4 - 1}"], played
    return [], played


def order_wave_devices(data):
    """A wave file's frames split into the three devices' (bytes): the
    first device's sound ends at its release, the second's silence after
    its sound runs into the third's before its sound."""
    sounds = order_sounds()
    start = len(data) - len(data.lstrip(b"\0"))
    start -= start % 4
    first = len(os.path.commonprefix([data[start:], sounds[1]]))
    first_end = start + first - first % 4
    second = data.find(sounds[2], first_end)
    while second >= 0 and (second - first_end) % 4:
        second = data.find(sounds[2], second + 1)
    if second < 0:
        return [data[:first_end], data[first_end:], b""]
    after = second + len(sounds[2])
    third = len(data) - len(data[after:].lstrip(b"\0"))
    third -= (third - after) % 4
    return [data[:first_end], data[first_end:third], data[third:]]


def order_problems(result, name, data, live):
    """One run of order_test (ORDER_CALLS' note). name: the output's, or
    "wave"; data: the frames it took. Returns (problems, the run's figures
    in words)."""
    fields = {}
    for line in result.stdout:
        words = line.split()
        if len(words) >= 2 and words[0] in ("THREADS", "OPEN", "RELEASED", "SESSION"):
            fields[(words[0], words[1])] = words[2:]
        elif words[:1] == ["EXTRA"]:
            fields[("EXTRA",)] = words[1:]
    problems = []
    flag = "1" if live else "0"
    if any(fields.get(("OPEN", str(k)), [None])[:1] != [flag] for k in range(1, ORDER_DEVICES + 1)) or \
            fields.get(("EXTRA",)) != [flag]:
        problems.append(f"output open {[fields.get(('OPEN', str(k))) for k in range(1, 4)]}, after the second "
                        f"reference {fields.get(('EXTRA',))}")
    if any(fields.get(("RELEASED", str(k)), [None])[:1] != ["0"] for k in (1, 2)):
        problems.append(f"an output still open after a release: {[fields.get(('RELEASED', str(k))) for k in (1, 2)]}")
    threads = [fields.get(("THREADS", w), ["?"])[0] for w in ("before", "first", "third")]
    if threads != ["none"] * 3:
        if not all(t.isdigit() for t in threads) or threads[2] != threads[1] or \
                (int(threads[1]) <= int(threads[0]) if live else threads[1] != threads[0]):
            problems.append(f"threads before the first device, with it and with the third: {threads}")
    sessions = [int(fields.get(("SESSION", str(k)), ["0"])[0]) for k in range(1, ORDER_DEVICES + 1)]
    if name == "wave":
        devices = order_wave_devices(data)
        totals = [len(d) // 4 for d in devices]
    else:
        opened, drain, close = ORDER_CALLS[name]
        calls = result.plain_calls()
        totals = [int(c.split()[1]) for c in calls if c.split()[0] == close and len(c.split()) == 2 and
                  c.split()[1].isdigit()]
        want = [line for n in totals for line in opened + [drain, f"{close} {n}"]]
        if len(totals) != ORDER_DEVICES or calls != want:
            problems.append(f"calls {calls[:12]}")
        problems += pace_problems(result, ORDER_DEVICES)
        if sum(totals) * 4 != len(data):
            problems.append(f"{len(data) // 4} frames taken, the close lines give {totals}")
        devices, at = [], 0
        for n in totals:
            devices.append(data[4 * at:4 * (at + n)])
            at += n
    sounds, played = order_sounds(), []
    for number, frames in zip(range(1, ORDER_DEVICES + 1), devices):
        found, count = order_device_problems(frames, number, sounds[number])
        problems += found
        played.append(count)
    if len(devices) == ORDER_DEVICES and name != "wave":
        for number, (n, us) in enumerate(zip(totals, sessions), 1):
            if not ORDER_LEAST_SHARE * us * 48 // 1000 <= n <= (us + ORDER_SLACK_US) * 48 // 1000:
                problems.append(f"device {number}: {n} frames in its {us // 1000} ms")
    if name != "wave":
        spells = result.spells(ORDER_DRY[name])
        problems += hold_up_problems(spells)
        others = [l for l in result.stderr if not l.startswith("sound: auto output: ")]
        if any(not re.fullmatch(rf"sound: {name} output: \d+ underruns, 0 frames dropped", l) for l in others):
            problems.append("said " + " | ".join(result.stderr))
        gaps = hold_up_text(spells)
    else:
        if result.stderr:
            problems.append("said " + " | ".join(result.stderr))
        gaps = "no thread"
    release = [int(fields.get(("RELEASED", str(k)), ["", "0"])[1]) // 1000 for k in (1, 2)]
    opens = [fields.get(("OPEN", str(k)), []) for k in range(1, ORDER_DEVICES + 1)]
    opens = "/".join(str(int(o[1]) // 1000) if len(o) > 1 and o[1].isdigit() else "?" for o in opens)
    words = (f"{' + '.join(map(str, played))} frames of the three sounds (cut, whole, cut) in "
             f"{' + '.join(str(len(d) // 4) for d in devices)}, opens {opens} ms, releases {release[0]} and "
             f"{release[1]} ms, threads {'/'.join(threads)}, {gaps}")
    return problems, words


def order_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "order"
    passed, failed = [], []

    def check(label, problems):
        (failed if problems else passed).append(label + (": " + "; ".join(problems) if problems else ""))
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "order_test.c", "order_", log)
        renamed = link_objects([test], nm, log)
        binary = OUT / "order_test"
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary, renamed[test]] +
            [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        libraries = {}
        for kind in ("alsa", "pulse"):
            libraries[kind] = out / f"stand_in_{kind}.so"
            run(STAND_IN_CC + [f"-DSTAND_IN_{kind.upper()}", "-o", libraries[kind],
                               SOUND / "outputs_test_library.c", "-lpthread"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        base.update(HALO2_PORT_SOUND_ALSA_LIBRARY=str(libraries["alsa"]),
                    HALO2_PORT_SOUND_PULSE_LIBRARY=str(libraries["pulse"]), SOUND_STAND_IN_APPEND="1")
        wave = out / "order.wav"
        runs = {}
        for label, extra in (("alsa", {"HALO2_PORT_SOUND_OUTPUT": "alsa"}),
                             ("auto", {"HALO2_PORT_SOUND_OUTPUT": "auto"}),
                             ("wave", {"HALO2_PORT_SOUND_WAV": str(wave)})):
            name = f"run{len(runs) + 1}"
            record = out / (name + ".pcm")
            runs[label] = BackgroundRun([binary, "order"], out, dict(base, SOUND_STAND_IN_RECORD=str(record), **extra),
                                        out / name, record, f"order_test order ({label})")
        results = {label: r.finish(log) for label, r in runs.items()}
        for label, name in (("alsa", "alsa"), ("auto", "pulse")):
            result = results[label]
            data = result.record.read_bytes() if result.record.exists() else b""
            problems, words = order_problems(result, name, data, True)
            if label == "auto" and [l for l in result.stderr if l.startswith("sound: auto output: ")] != \
                    ["sound: auto output: pulse"]:
                problems.append("auto said " + " | ".join(result.stderr))
            check(f"order: {name}{' (auto, said once)' if label == 'auto' else ''}, three devices ({words})", problems)
        result = results["wave"]
        try:
            wave_samples(wave)  # its header and sizes
            data = wave.read_bytes()[44:]
        except (OSError, RuntimeError) as error:
            data = b""
            failed.append(f"order: wave file: {error}")
        if data:
            problems, words = order_problems(result, "wave", data, False)
            check(f"order: a wave file keeps the three devices' frames one after another ({words})", problems)
        for path in out.glob("*.pcm"):
            path.unlink()
        wave.unlink(missing_ok=True)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"device order: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL device order: " + f for f in failed]
    count, ok = len(passed), not failed
    try:
        result, why_not = order_windows(env, log)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        result, why_not = ([], [str(error)[-2000:]]), None
    if result is None:
        lines.append("device order (Windows): " + why_not)
    else:
        passed, failed = result
        lines.append(f"device order (Windows, under Wine): {len(passed)} of {len(passed) + len(failed)} passed ("
                     + "; ".join(passed) + ")")
        lines += ["FAIL device order (Windows): " + f for f in failed]
        count += len(passed)
        ok = ok and not failed
    return lines, count, ok


def order_windows(env, log):
    """The device's start-up and shutdown order in a Windows build under
    Wine (windows_device_program), through auto, which takes the wave
    output and its stand-in DLL. Returns ((passed, failed), None), or
    (None, why not)."""
    out = OUT / "order-windows"
    exe, wine, why_not = windows_device_program(out, SOUND / "order_test.c", log)
    if not exe:
        return None, why_not
    record = out / "run1.pcm"
    result = TimedRun([wine, exe, "order"], out, dict(windows_device_env(env), HALO2_PORT_SOUND_OUTPUT="auto",
                                                      SOUND_STAND_IN_RECORD="Z:" + str(record),
                                                      SOUND_STAND_IN_APPEND="1"),
                      out / "run1", record, "wine order_test.exe order (auto)").finish(log)
    data = record.read_bytes() if record.exists() else b""
    problems, words = order_problems(result, "windows", data, True)
    if [l for l in result.stderr if l.startswith("sound: auto output: ")] != ["sound: auto output: windows"]:
        problems.append("auto said " + " | ".join(result.stderr))
    record.unlink(missing_ok=True)
    label = f"order: windows (auto, said once), three devices ({words})"
    return (([], [label + ": " + "; ".join(problems)]) if problems else ([label], [])), None


# ---- Six speakers (HALO2_PORT_SOUND_CHANNELS=6; surround_test.c): the
# device answers the game's speaker query with surround, each speaker bin
# keeps its own channel, and every output takes six channels in its own
# order: the wave file and the wave calls the extended format with the
# six-speaker mask, the sound server a map of the six, the kernel library
# its own order (front pair, rear pair, centre, low frequency).
SPEAKER_FRAMES = 24000
SPEAKERS_SURROUND = "SPEAKERS 0 65538"
SPEAKERS_STEREO = "SPEAKERS 0 0"
KERNEL_ORDER = (0, 1, 4, 5, 2, 3)  # the output's channel at each of the kernel library's places
WAVE_PCM_SUBFORMAT = "01000000-00001000800000aa00389b71"


def speaker_sound(c):
    """surround_test.c's sound C, sample for sample (its 32-bit products)."""
    step = 7919 + 104729 * c
    sign = -1 if c % 2 else 1
    return [sign * (1000 * (c + 1) + ((i * step) & 0xffffffff) % 3000) for i in range(SPEAKER_FRAMES)]


def speaker_problems(data, order=tuple(range(6))):
    """Each of the six channels (at the place ORDER gives it in a frame of
    DATA, raw little-endian words) holds its bin's sound, every sample,
    from where it starts, and nothing else."""
    samples = array.array("h", data[:len(data) - len(data) % 12])
    if sys.byteorder != "little":
        samples.byteswap()
    frames = len(samples) // 6
    problems = []
    for place, c in enumerate(order):
        channel = samples[place::6]
        start = next((i for i, v in enumerate(channel) if v), None)
        if start is None:
            problems.append(f"channel {place} (bin {c}) silent in {frames} frames")
            continue
        want = speaker_sound(c)
        got = list(channel[start:start + SPEAKER_FRAMES])
        if got != want:
            first = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), len(got))
            problems.append(f"channel {place} (bin {c}) differs at its sample {first} of {len(got)}")
        elif any(channel[:start]) or any(channel[start + SPEAKER_FRAMES:]):
            problems.append(f"channel {place} (bin {c}) has other sound")
    return problems


def speaker_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "speakers"
    passed, failed = [], []

    def check(label, problems):
        (failed if problems else passed).append(label + (": " + "; ".join(problems) if problems else ""))
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "surround_test.c", "surround_", log)
        renamed = link_objects([test], nm, log)
        binary = OUT / "surround_test"
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary, renamed[test]] +
            [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        libraries = {}
        for kind in ("alsa", "pulse"):
            libraries[kind] = out / f"stand_in_{kind}.so"
            run(STAND_IN_CC + [f"-DSTAND_IN_{kind.upper()}", "-o", libraries[kind],
                               SOUND / "outputs_test_library.c", "-lpthread"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        base.update(HALO2_PORT_SOUND_ALSA_LIBRARY=str(libraries["alsa"]),
                    HALO2_PORT_SOUND_PULSE_LIBRARY=str(libraries["pulse"]))
        six, two = out / "six.wav", out / "two.wav"
        runs = {}
        for label, extra in (("wave", {"HALO2_PORT_SOUND_WAV": str(six), "HALO2_PORT_SOUND_CHANNELS": "6"}),
                             ("alsa", {"HALO2_PORT_SOUND_OUTPUT": "alsa", "HALO2_PORT_SOUND_CHANNELS": "6"}),
                             ("pulse", {"HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_CHANNELS": "6"}),
                             ("stereo", {"HALO2_PORT_SOUND_WAV": str(two), "HALO2_PORT_SOUND_CHANNELS": "5"})):
            name = f"run{len(runs) + 1}"
            record = out / (name + ".pcm")
            runs[label] = BackgroundRun([binary, "speakers"], out, dict(base, SOUND_STAND_IN_RECORD=str(record),
                                                                        **extra),
                                        out / name, record, f"surround_test speakers ({label})")
        results = {label: r.finish(log) for label, r in runs.items()}

        def answered(result, want):
            got = [l for l in result.stdout if l.startswith("SPEAKERS ")]
            return [] if got == [want] else ["the speaker answer was " + " | ".join(got)]

        result = results["wave"]
        data = six.read_bytes() if six.exists() else b""
        header = (b"RIFF", len(data) - 8, b"WAVE", b"fmt ", 40, 0xfffe, 6, 48000, 576000, 12, 16, 22, 16, 0x3f,
                  bytes.fromhex("0100000000001000800000aa00389b71"), b"data", len(data) - 68)
        problems = answered(result, SPEAKERS_SURROUND) + (result.stderr and ["said " + " | ".join(result.stderr)] or [])
        if len(data) < 68 or (len(data) - 68) % 12 or struct.unpack_from("<4sI4s4sIHHIIHHHHI16s4sI", data) != header:
            problems.append("not a six-channel extended wave file")
        else:
            problems += speaker_problems(data[68:])
        check(f"six speakers: the device answers surround, a wave file of the extended format with the six-speaker "
              f"mask, each bin's {SPEAKER_FRAMES} samples in its own channel", problems)
        for label, order, opened in (
                ("alsa", KERNEL_ORDER, "shape 2 3 6 48000 1 50000"),
                ("pulse", tuple(range(6)), "connect -|Halo 2|-|Game sound 1 3 48000 6 map6:1,2,3,7,5,6 28800")):
            result = results[label]
            data = result.record.read_bytes() if result.record.exists() else b""
            problems = answered(result, SPEAKERS_SURROUND) + speaker_problems(data, order)
            if opened not in result.calls:
                problems.append("opened with " + " | ".join(result.calls[:4]))
            if result.stderr:
                problems.append("said " + " | ".join(result.stderr))
            what = "in its own order (front pair, rear pair, centre, low frequency)" if label == "alsa" else \
                "with the map of the six speakers"
            check(f"six speakers: {label} takes six channels {what}, each bin's samples in its channel", problems)
        result = results["stereo"]
        problems = answered(result, SPEAKERS_STEREO)
        if result.stderr != ["sound: HALO2_PORT_SOUND_CHANNELS=5 is not 2 or 6, using 2"]:
            problems.append("said " + " | ".join(result.stderr))
        try:
            frames = len(wave_samples(two))
            if frames < SPEAKER_FRAMES:
                problems.append(f"the stereo file holds {frames} frames")
        except (OSError, RuntimeError) as error:
            problems.append(str(error))
        check("six speakers: another setting gives the stereo pair (said once) and the ordinary answer", problems)
        for path in list(out.glob("*.pcm")) + [six, two]:
            path.unlink(missing_ok=True)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"six speakers: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL six speakers: " + f for f in failed]
    count, ok = len(passed), not failed
    try:
        result, why_not = speakers_windows(env, log)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        result, why_not = ([], [str(error)[-2000:]]), None
    if result is None:
        lines.append("six speakers (Windows): " + why_not)
    else:
        passed, failed = result
        lines.append(f"six speakers (Windows, under Wine): {len(passed)} of {len(passed) + len(failed)} passed ("
                     + "; ".join(passed) + ")")
        lines += ["FAIL six speakers (Windows): " + f for f in failed]
        count += len(passed)
        ok = ok and not failed
    return lines, count, ok


def speakers_windows(env, log):
    """Six speakers in a Windows build under Wine (windows_device_program)
    through the wave output and its stand-in DLL. Returns ((passed,
    failed), None), or (None, why not)."""
    out = OUT / "speakers-windows"
    exe, wine, why_not = windows_device_program(out, SOUND / "surround_test.c", log)
    if not exe:
        return None, why_not
    record = out / "run1.pcm"
    result = TimedRun([wine, exe, "speakers"], out, dict(windows_device_env(env), HALO2_PORT_SOUND_CHANNELS="6",
                                                         SOUND_STAND_IN_RECORD="Z:" + str(record)),
                      out / "run1", record, "wine surround_test.exe speakers").finish(log)
    data = record.read_bytes() if record.exists() else b""
    problems = speaker_problems(data)
    got = [l for l in result.stdout if l.startswith("SPEAKERS ")]
    if got != [SPEAKERS_SURROUND]:
        problems.append("the speaker answer was " + " | ".join(got))
    opened = [l.split() for l in result.calls if l.startswith("open ")]
    if len(opened) != 1 or opened[0][2:9] != ["65534", "6", "48000", "576000", "12", "16", "22"]:
        problems.append("opened with " + " | ".join(result.calls[:3]))
    if f"extended 16 63 {WAVE_PCM_SUBFORMAT}" not in result.calls:
        problems.append("no extended format: " + " | ".join(result.calls[:3]))
    if result.stderr:
        problems.append("said " + " | ".join(result.stderr))
    record.unlink(missing_ok=True)
    label = ("six speakers: windows takes the extended format with the six-speaker mask, each bin's samples in its "
             "channel")
    return (([], [label + ": " + "; ".join(problems)]) if problems else ([label], [])), None


# ---- The host's speakers (the channel setting in output.c, and each
# output's question to its host: pulse.c asks the server for its default
# sink's channel map, alsa.c asks the kernel library's device for the
# channels it takes itself and the channel maps it offers, output_windows.c
# asks the system for its default device's mix format). With
# HALO2_PORT_SOUND_CHANNELS unset or auto an output asks its host before it
# opens, and plays six channels (said once on standard error) when the host
# has the six speakers, else the pair; 2 and 6 are never asked. Each run is
# surround_test.c's six known sounds against a stand-in host answering from
# SOUND_STAND_IN_SPEAKERS, which lists each step of the question; a run
# that takes six is checked sample for sample in the channel order its host
# gave, and every run for the device's answer to the game, the channels
# the output opened, what it said and that the question gave back all it
# took. No check asks a real host.
HOST_SPEAKERS_SAID = "sound: {} output: the host has six speakers, using 6 channels"
PULSE_ASKED = ["loop new", "context Halo 2", "connect - 1 -", "sink @DEFAULT_SINK@", "operation unref", "disconnect",
               "context unref", "loop free"]
PULSE_UNANSWERED = ["loop new", "context Halo 2", "connect - 1 -", "disconnect", "context unref", "loop free"]
PULSE_OPENED = "connect -|Halo 2|-|Game sound 1 3 48000 "
ALSA_OPEN_ASKED = "open default 0 131073"


def alsa_asked(fewest, most, maps, looked):
    """The kernel library stand-in's steps of a question: the device opened
    without channel conversion, its channels, its maps when the answer
    needs them, all given back."""
    steps = [ALSA_OPEN_ASKED, "shape new", f"channels {fewest}-{most}, {maps} maps"]
    if looked:
        steps += [f"maps {maps}"] + (["maps free"] if maps else [])
    return steps + ["shape free", "close"]


# (label, settings, channels taken, the six bins' places in each frame, the
# question's steps (None: not asked), what is said, the opened line)
HOST_SPEAKER_CASES = (
    ("pulse: a sink of the six speakers", {"HALO2_PORT_SOUND_OUTPUT": "pulse", "SOUND_STAND_IN_SPEAKERS": "1,2,3,7,5,6"},
     6, (0, 1, 2, 3, 4, 5), PULSE_ASKED, [HOST_SPEAKERS_SAID.format("pulse")],
     PULSE_OPENED + "6 map6:1,2,3,7,5,6 28800"),
    ("auto (the server first, the setting auto): a sink with a side pair",
     {"HALO2_PORT_SOUND_OUTPUT": "auto", "HALO2_PORT_SOUND_CHANNELS": "auto", "SOUND_STAND_IN_SPEAKERS": "1,2,3,7,10,11"},
     6, (0, 1, 2, 3, 4, 5), PULSE_ASKED, ["sound: auto output: pulse", HOST_SPEAKERS_SAID.format("pulse")],
     PULSE_OPENED + "6 map6:1,2,3,7,5,6 28800"),
    ("pulse: a stereo sink", {"HALO2_PORT_SOUND_OUTPUT": "pulse", "SOUND_STAND_IN_SPEAKERS": "1,2"},
     2, None, PULSE_ASKED, [], PULSE_OPENED + "2 - 9600"),
    ("pulse: four speakers, no centre or low frequency",
     {"HALO2_PORT_SOUND_OUTPUT": "pulse", "SOUND_STAND_IN_SPEAKERS": "1,2,5,6"},
     2, None, PULSE_ASKED, [], PULSE_OPENED + "2 - 9600"),
    ("pulse: a server that never answers (the question gives up)",
     {"HALO2_PORT_SOUND_OUTPUT": "pulse", "SOUND_STAND_IN_SPEAKERS": "never"},
     2, None, PULSE_UNANSWERED, [], PULSE_OPENED + "2 - 9600"),
    ("pulse: the setting 2 is not asked",
     {"HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_CHANNELS": "2", "SOUND_STAND_IN_SPEAKERS": "1,2,3,7,5,6"},
     2, None, None, [], PULSE_OPENED + "2 - 9600"),
    ("pulse: the setting 6 is not asked",
     {"HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_CHANNELS": "6", "SOUND_STAND_IN_SPEAKERS": "1,2"},
     6, (0, 1, 2, 3, 4, 5), None, [], PULSE_OPENED + "6 map6:1,2,3,7,5,6 28800"),
    ("alsa: a card that can carry six, with a map of the six",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "2-8/3,4/3,4,5,6,7,8"},
     6, KERNEL_ORDER, alsa_asked(2, 8, 2, True), [HOST_SPEAKERS_SAID.format("alsa")], "shape 2 3 6 48000 1 50000"),
    ("alsa: a surround device in its own order (front pair, centre, low frequency, rear pair)",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "6-6/3,4,7,8,5,6"},
     6, (0, 1, 2, 3, 4, 5), alsa_asked(6, 6, 1, False), [HOST_SPEAKERS_SAID.format("alsa")],
     "shape 2 3 6 48000 1 50000"),
    ("alsa: a side pair, centre and low frequency first",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "2-8/3,4/7,8,3,4,9,10"},
     6, (2, 3, 0, 1, 4, 5), alsa_asked(2, 8, 2, True), [HOST_SPEAKERS_SAID.format("alsa")],
     "shape 2 3 6 48000 1 50000"),
    ("alsa: a device of two (the mixing device's own channels)",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "2-2"},
     2, None, alsa_asked(2, 2, 0, False), [], "shape 2 3 2 48000 1 50000"),
    ("alsa: can carry six, offers no map",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "2-8"},
     2, None, alsa_asked(2, 8, 0, True), [], "shape 2 3 2 48000 1 50000"),
    ("alsa: a busy device gives no answer",
     {"HALO2_PORT_SOUND_OUTPUT": "alsa", "SOUND_STAND_IN_SPEAKERS": "fail"},
     2, None, [ALSA_OPEN_ASKED], [], "shape 2 3 2 48000 1 50000"),
    ("auto: the server refuses, the kernel library is asked next",
     {"HALO2_PORT_SOUND_OUTPUT": "auto", "SOUND_STAND_IN_REFUSE": "pulse",
      "SOUND_STAND_IN_SPEAKERS": "2-8/3,4,5,6,7,8"},
     6, KERNEL_ORDER, PULSE_UNANSWERED + alsa_asked(2, 8, 1, True),
     ["sound: auto output: alsa", HOST_SPEAKERS_SAID.format("alsa")], "shape 2 3 6 48000 1 50000"),
)
COMPONENT_MAKE = ("make bcde0395-e52f-467c-8e3d-c4579291692e a95664d2-9614-4f35-a746-de8db63617e6 23 -")
COMPONENT_ASKED = ["setup - 0", COMPONENT_MAKE, "default device 0 0",
                   "activate 1cb9ad4c-dbfa-4c32-b178-c2f568a703b2 23 -", "mix format", "free format",
                   "release client 0", "release device 0", "release list 0", "let go: 0 objects, 0 formats left"]
WINDOWS_SIX_OPENED = ["65534", "6", "48000", "576000", "12", "16", "22"]
WINDOWS_PAIR_OPENED = ["1", "2", "48000", "192000", "4", "16", "0"]
WINDOWS_SPEAKER_CASES = (
    ("windows: the six speakers (front, centre, low frequency, rear)", "6:3f", 6, COMPONENT_ASKED,
     [HOST_SPEAKERS_SAID.format("windows")], WINDOWS_SIX_OPENED),
    ("windows: the six with a side pair", "6:60f", 6, COMPONENT_ASKED, [HOST_SPEAKERS_SAID.format("windows")],
     WINDOWS_SIX_OPENED),
    ("windows: the stereo pair", "2:3", 2, COMPONENT_ASKED, [], WINDOWS_PAIR_OPENED),
    ("windows: no default device", "none", 2,
     ["setup - 0", COMPONENT_MAKE, "default device 0 0", "release list 0", "let go: 0 objects, 0 formats left"], [],
     WINDOWS_PAIR_OPENED),
)


def pair_problems(data):
    """A stereo stream: whole frames of two words, the sound's length, not silent."""
    samples = array.array("h", data[:len(data) - len(data) % 4])
    if len(data) % 4 or len(samples) // 2 < SPEAKER_FRAMES or not any(samples):
        return [f"not a stereo stream of the sound ({len(data)} bytes)"]
    return []


def asked_problems(path, want):
    steps = path.read_text().splitlines() if path.exists() else None
    if want is None:
        return [] if steps is None else ["asked: " + " | ".join(steps)]
    return [] if steps == want else ["asked " + (" | ".join(steps) if steps is not None else "nothing")]


def host_speaker_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "host-speakers"
    passed, failed = [], []

    def check(label, problems):
        (failed if problems else passed).append(label + (": " + "; ".join(problems) if problems else ""))
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "surround_test.c", "host_speakers_", log)
        renamed = link_objects([test], nm, log)
        binary = OUT / "host_speakers_test"
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary, renamed[test]] +
            [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        libraries = {}
        for kind in ("alsa", "pulse"):
            libraries[kind] = out / f"stand_in_{kind}.so"
            run(STAND_IN_CC + [f"-DSTAND_IN_{kind.upper()}", "-o", libraries[kind],
                               SOUND / "outputs_test_library.c", "-lpthread"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        base.update(HALO2_PORT_SOUND_ALSA_LIBRARY=str(libraries["alsa"]),
                    HALO2_PORT_SOUND_PULSE_LIBRARY=str(libraries["pulse"]))
        runs = []
        for number, case in enumerate(HOST_SPEAKER_CASES, 1):
            record = out / f"run{number}.pcm"
            runs.append((case, BackgroundRun([binary, "speakers"], out, dict(base, SOUND_STAND_IN_RECORD=str(record),
                                                                             **case[1]),
                                             out / f"run{number}", record, f"host speakers ({case[0]})")))
        for (label, _, channels, order, steps, said, opened), background in runs:
            result = background.finish(log)
            data = result.record.read_bytes() if result.record.exists() else b""
            want = SPEAKERS_SURROUND if channels == 6 else SPEAKERS_STEREO
            got = [l for l in result.stdout if l.startswith("SPEAKERS ")]
            problems = [] if got == [want] else ["the speaker answer was " + " | ".join(got)]
            problems += speaker_problems(data, order) if channels == 6 else pair_problems(data)
            problems += asked_problems(Path(str(result.record) + ".speakers"), steps)
            if not any(l.startswith(opened) for l in result.calls):
                problems.append("opened with " + " | ".join(result.calls[:4]))
            if result.stderr != said:
                problems.append("said " + " | ".join(result.stderr))
            check(f"host speakers: {label}: {'six channels' if channels == 6 else 'the pair'}", problems)
        for path in out.glob("run*.pcm*"):
            path.unlink(missing_ok=True)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"host speakers: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL host speakers: " + f for f in failed]
    count, ok = len(passed), not failed
    try:
        result, why_not = host_speakers_windows(env, log)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        result, why_not = ([], [str(error)[-2000:]]), None
    if result is None:
        lines.append("host speakers (Windows): " + why_not)
    else:
        passed, failed = result
        lines.append(f"host speakers (Windows, under Wine): {len(passed)} of {len(passed) + len(failed)} passed ("
                     + "; ".join(passed) + ")")
        lines += ["FAIL host speakers (Windows): " + f for f in failed]
        count += len(passed)
        ok = ok and not failed
    return lines, count, ok


def host_speakers_windows(env, log):
    """The Windows output's question under Wine (windows_device_program),
    the component library's calls and the wave calls both from the stand-in
    DLL. Returns ((passed, failed), None), or (None, why not)."""
    out = OUT / "host-speakers-windows"
    exe, wine, why_not = windows_device_program(out, SOUND / "surround_test.c", log)
    if not exe:
        return None, why_not
    passed, failed = [], []
    runs = []
    for number, case in enumerate(WINDOWS_SPEAKER_CASES, 1):
        record = out / f"run{number}.pcm"
        runs.append((case, TimedRun([wine, exe, "speakers"], out,
                                    dict(windows_device_env(env), SOUND_STAND_IN_SPEAKERS=case[1],
                                         SOUND_STAND_IN_RECORD="Z:" + str(record)),
                                    out / f"run{number}", record, f"wine surround_test.exe speakers ({case[0]})")))
    for (label, _, channels, steps, said, opened), timed in runs:
        result = timed.finish(log)
        data = result.record.read_bytes() if result.record.exists() else b""
        want = SPEAKERS_SURROUND if channels == 6 else SPEAKERS_STEREO
        got = [l for l in result.stdout if l.startswith("SPEAKERS ")]
        problems = [] if got == [want] else ["the speaker answer was " + " | ".join(got)]
        problems += speaker_problems(data) if channels == 6 else pair_problems(data)
        problems += asked_problems(Path(str(result.record) + ".speakers"), steps)
        lines = [l.split() for l in result.calls if l.startswith("open ")]
        if len(lines) != 1 or lines[0][2:9] != opened:
            problems.append("opened with " + " | ".join(result.calls[:3]))
        if result.stderr != said:
            problems.append("said " + " | ".join(result.stderr))
        (failed if problems else passed).append(
            f"host speakers: {label}: {'six channels' if channels == 6 else 'the pair'}" +
            (": " + "; ".join(problems) if problems else ""))
    for path in out.glob("run*.pcm*"):
        path.unlink(missing_ok=True)
    return (passed, failed), None


# ---- The positional processing (routing.c): once the game selects its
# light four-channel positional processing, a 3D voice's four positional
# bins (6 front left, 7 front right, 8 rear left, 9 rear right) take its
# left and right shares (the pan) times its front and rear shares (its
# direction's projection on the listener's forward axis, split by equal
# power). positions_test.c plays one known sound at each of ten positions
# in turn as the game routes its 3D voices, on the test clock; every
# sample of each position is checked against this file's own working of
# the device's gains, in the six speakers' channels (the listener facing
# +Z, and turned to face +X) and through the stereo pair's fold, and
# without the game's selection the four keep the pan's two levels.
POSITIONS = ((0, 0, 2), (-3, 0, 0), (3, 0, 0), (0, 0, -1), (-1, 0, 1), (1.5, 0, -0.5), (0, 2, 0), (1, -1, 2),
             (-2, 0.5, -3), (0, 0, 0))
POSITION_FRAMES = 4800
LISTENERS = {"ahead": ((0.0, 0.0, 1.0), (0.0, 1.0, 0.0)), "turned": ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0))}
FOLD_SURROUND = 0.7071067811865475


def position_sound():
    """positions_test.c's sound, sample for sample."""
    values = [3000 + ((i * 7919) & 0xffffffff) % 5000 for i in range(POSITION_FRAMES)]
    return [-v if i % 2 else v for i, v in enumerate(values)]


def position_gains(at, listener, light):
    """The gains of bins 6, 7, 8 and 9 for a source AT, as routing.c works
    them out (the same operations in the same order, in doubles). LISTENER
    names one of LISTENERS or is a facing itself (forward, up)."""
    forward, up = LISTENERS[listener] if isinstance(listener, str) else listener
    x, y, z = (float(c) for c in at)
    distance = math.sqrt(x * x + y * y + z * z)
    rx = up[1] * forward[2] - up[2] * forward[1]
    ry = up[2] * forward[0] - up[0] * forward[2]
    rz = up[0] * forward[1] - up[1] * forward[0]
    width = math.sqrt(rx * rx + ry * ry + rz * rz)
    lateral = (rx * x + ry * y + rz * z) / width if width > 0 else x
    pan = lateral / distance if distance > 0 and math.isfinite(lateral) else 0.0
    pan = max(-1.0, min(pan, 1.0))
    left, right = 1.0 * math.sqrt((1 - pan) / 2), 1.0 * math.sqrt((1 + pan) / 2)
    if not light:
        return {6: left, 7: right, 8: left, 9: right}
    fx, fy, fz = forward
    length = math.sqrt(fx * fx + fy * fy + fz * fz)
    ahead = (fx * x + fy * y + fz * z) / length if length > 0 else z
    along = ahead / distance if distance > 0 and math.isfinite(ahead) else 0.0
    along = max(-1.0, min(along, 1.0))
    front, rear = math.sqrt((1 + along) / 2), math.sqrt((1 - along) / 2)
    return {6: left * front, 7: right * front, 8: left * rear, 9: right * rear}


def position_runs(samples, width):
    """The runs of frames with any sound (each position's sound, in turn)."""
    frames = len(samples) // width
    runs, start = [], None
    for i in range(frames + 1):
        loud = i < frames and any(samples[width * i:width * i + width])
        if loud and start is None:
            start = i
        elif not loud and start is not None:
            runs.append((start, i))
            start = None
    return runs


def position_problems(data, width, listener, light):
    samples = array.array("h", data[:len(data) - len(data) % (2 * width)])
    if sys.byteorder != "little":
        samples.byteswap()
    runs = position_runs(samples, width)
    if len(runs) != len(POSITIONS):
        return [f"{len(runs)} sounds where {len(POSITIONS)} were played"]
    sound, problems = position_sound(), []
    for number, ((start, stop), at) in enumerate(zip(runs, POSITIONS)):
        g = position_gains(at, listener, light)
        if stop - start != POSITION_FRAMES:
            problems.append(f"position {number} {at}: {stop - start} frames")
            continue
        for k, x in enumerate(sound):
            frame = tuple(samples[width * (start + k):width * (start + k) + width])
            if width == 6:
                want = (round(g[6] * x), round(g[7] * x), 0, 0, round(g[8] * x), round(g[9] * x))
            else:
                want = (round(g[6] * 1 * x + g[8] * FOLD_SURROUND * x), round(g[7] * 1 * x + g[9] * FOLD_SURROUND * x))
            if frame != want:
                problems.append(f"position {number} {at}: frame {k} is {frame}, not {want}")
                break
    return problems


def positions_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "positions"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "positions_test.c", "positions_", log)
        renamed = link_objects([test], nm, log)
        binary = OUT / "positions_test"
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary, renamed[test]] +
            [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        cases = (("six speakers, the listener facing +Z", "6", "light", "ahead"),
                 ("six speakers, the listener turned to face +X", "6", "light", "turned"),
                 ("the stereo pair's fold", "2", "light", "ahead"),
                 ("six speakers without the game's selection: the four keep the pan's two levels", "6", "plain",
                  "ahead"))
        for number, (label, channels, light, listener) in enumerate(cases, 1):
            wave = out / f"run{number}.wav"
            result = capture("positions_test", ["positions", light, listener], out,
                             dict(base, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=channels), log)
            problems = [] if "DONE" in result.stdout.splitlines() else ["did not finish: " + result.stdout[-500:]]
            want = SPEAKERS_SURROUND if channels == "6" else SPEAKERS_STEREO
            if want not in result.stdout.splitlines():
                problems.append("the speaker answer differs")
            if result.stderr:
                problems.append("said " + result.stderr.strip())
            data = wave.read_bytes() if wave.exists() else b""
            header = 68 if channels == "6" else 44
            problems += position_problems(data[header:], int(channels), listener, light == "light")
            wave.unlink(missing_ok=True)
            (failed if problems else passed).append(
                f"positions: {label}: the {len(POSITIONS)} positions' {POSITION_FRAMES} frames each, every channel" +
                (": " + "; ".join(problems) if problems else ""))
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"positions: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL positions: " + f for f in failed]
    return lines, len(passed), not failed


# The rooms' bin of a 3D voice (2026-12-18, round 267). The game gives each
# 3D voice the rooms' bin 10 at full level beside the four positional bins.
# Where the game places a sound among the four speakers itself, it gives
# bin 10 the root of the four speaker levels' squares added up (its
# four-speaker sends), the sound's whole power wherever it is; so once the
# game has selected the positional processing, the port's own gives the
# rooms a 3D source at its whole level (its distance gain), the same on
# both sides, whichever way the listener faces. positions_test.c with
# "room" programs the first room as one reflection at full level 0.15 s
# after its input and nothing else, so what the rooms' bin took from each
# position comes back on the front pair by itself, after the sound: with
# the selection it is the sound itself, sample for sample, at every
# position; without it the rooms keep the mean of the pan's two sides
# (0.7071 of the level ahead, 0.5 to a side), as before this round. The
# room's line holds single precision, so the mean is rounded to it here.
ROOM_DELAY_FRAMES = 7200


def single(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def room_send_problems(data, width, listener, light, lines):
    samples = array.array("h", data[:len(data) - len(data) % (2 * width)])
    if sys.byteorder != "little":
        samples.byteswap()
    if f"ROOM 9 {ROOM_DELAY_FRAMES}" not in lines:
        return ["the room was not programmed"]
    runs = position_runs(samples, width)
    if len(runs) != 2 * len(POSITIONS):
        return [f"{len(runs)} runs of sound where {len(POSITIONS)} sounds and their reflections were played"]
    sound, problems = position_sound(), []
    for number, at in enumerate(POSITIONS):
        (start, stop), (wet_start, wet_stop) = runs[2 * number], runs[2 * number + 1]
        g = position_gains(at, listener, light)
        # the rooms' two sides: the source's whole level with the selection, the pan's without
        sides = (1.0 * 1.0, 1.0 * 1.0) if light else (g[6], g[7])
        if stop - start != POSITION_FRAMES or wet_stop - wet_start != POSITION_FRAMES:
            problems.append(f"position {number} {at}: {stop - start} frames, then {wet_stop - wet_start}")
            continue
        if wet_start - start != ROOM_DELAY_FRAMES:
            problems.append(f"position {number} {at}: the reflection {wet_start - start} frames after the sound")
            continue
        for k, x in enumerate(sound):
            frame = tuple(samples[width * (start + k):width * (start + k) + width])
            wet = tuple(samples[width * (wet_start + k):width * (wet_start + k) + width])
            back = round(single((sides[0] * x + sides[1] * x) / 2))
            if width == 6:
                want = (round(g[6] * x), round(g[7] * x), 0, 0, round(g[8] * x), round(g[9] * x))
                want_wet = (back, back, 0, 0, 0, 0)
            else:
                want = (round(g[6] * 1 * x + g[8] * FOLD_SURROUND * x), round(g[7] * 1 * x + g[9] * FOLD_SURROUND * x))
                want_wet = (back, back)
            if frame != want:
                problems.append(f"position {number} {at}: frame {k} is {frame}, not {want}")
                break
            if wet != want_wet:
                problems.append(f"position {number} {at}: the reflection's frame {k} is {wet}, not {want_wet}")
                break
    return problems


def room_send_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed.
    positions_checks, which runs first, built positions_test."""
    out = OUT / "room-sends"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        whole = "the room returns each sound whole, the same at every position"
        cases = (("six speakers, the listener facing +Z: " + whole, "6", "light", "ahead"),
                 ("six speakers, the listener turned to face +X: " + whole, "6", "light", "turned"),
                 ("the stereo pair: " + whole, "2", "light", "ahead"),
                 ("six speakers without the game's selection: the rooms keep the mean of the pan's two sides", "6",
                  "plain", "ahead"),
                 ("six speakers after sounds with an infinite place, distance and room loss: " + whole, "6", "light", "ahead"))
        for number, (label, channels, light, listener) in enumerate(cases, 1):
            wave = out / f"run{number}.wav"
            lost = "infinite" in label
            result = capture("positions_test", ["positions", light, listener, "lost" if lost else "room"], out,
                             dict(base, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=channels), log)
            lines = result.stdout.splitlines()
            problems = []
            if (SPEAKERS_SURROUND if channels == "6" else SPEAKERS_STEREO) not in lines:
                problems.append("the speaker answer differs")
            if result.stderr:
                problems.append("said " + result.stderr.strip())
            data = wave.read_bytes() if wave.exists() else b""
            header = 68 if channels == "6" else 44
            data = data[header:]
            if lost:
                # the three sounds' 0.1 s, with the 0.2 s after each
                data = data[3 * 2 * int(channels) * (POSITION_FRAMES + 9600):]
            problems += room_send_problems(data, int(channels), listener, light == "light", lines)
            wave.unlink(missing_ok=True)
            (failed if problems else passed).append(
                f"room sends: {label} ({len(POSITIONS)} positions, {POSITION_FRAMES} frames of the sound and of its "
                f"reflection each, every channel)" + (": " + "; ".join(problems) if problems else ""))
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"room sends: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL room sends: " + f for f in failed]
    return lines, len(passed), not failed


# A placed voice's gains glide (2026-12-18, round 267; to the next move,
# 2026-12-19, round 268). The game moves a source or turns the listener at
# its own calls, once a frame of its own, so a placed 3D voice's four gains
# used to change in one step at a block's first frame. Once the game has
# selected the positional processing, a positional gain that a block finds
# moved sets out from the gain it has reached, in a straight line, and takes
# as long over it as the voice's last move is old (its first placed block
# counts as a move): at an even pace it arrives as the next move comes, so a
# steady move is one line. A voice at rest for more than three frames of the
# game (round 279) or half a second takes one frame of the game instead, the
# frames between the game's last two commits of its deferred settings. Either
# time is at least a block (256
# frames) and at most half a second (24,000). positions_test.c plays one voice for
# 0.4 s: with "moving" it goes through the positions, a new one every
# second work call (1,920 frames: each glide takes all of them); with
# "turning" it stays at (1, 0, 2) while the listener turns to a new facing
# every fourth (3,840 frames). Each work call renders 960 frames in blocks
# of 256, 256, 256 and 192, and a move is made between two work calls.
# Every sample of every channel is checked against this file's working of
# the device's gains (PlacedVoice: the glide with the same operations in
# the same order; a gain that has arrived is the gain itself, as the
# device's plain path has it). Without the game's selection the gains step
# as before. A sound that starts has no gain to glide from: with
# "restarting" the voice is given its data again while it plays and played
# from the first frame at a new position every fourth work call, with
# "stopping" it is stopped, moved and played on from where it was, and in
# both the new place's gains must be there from the first frame. With
# "pacing" the voice moves at an uneven pace (PACE, positions_test.c's
# table), each move deferred as the game's are and the device's commit made
# before every work call, as the game makes it every frame: the glides'
# lengths must be PACE_GLIDES (the time since the move before, 60 ms with a
# frame of 20 among them; a block at the least where two moves are 5 ms
# apart; after 80, 160 and 600 ms at rest the game's frame: 20 ms, a block where it was
# 5 ms, half a second where it was 600 ms, and a block again where the
# block that follows the move is only 48 frames long: the glide goes on
# through the next), four moves come before the last has arrived and set
# out from where the gain is, and no gain changes by more than 1/256 of
# full level from one frame to the next.
MOVE_STEPS, MOVE_STEP_FRAMES, MOVE_BLOCK = 20, 960, 256
MOVE_AFTER = 5      # the work calls after the last move ("restarting": the last start's sound plays on in them)
MOVE_FACINGS = tuple(((single(x), single(y), single(z)), (0.0, 1.0, 0.0))
                     for x, y, z in ((0, 0, 1), (1, 0, 0), (0, 0, -1), (-1, 0, 0), (0.6, 0, 0.8)))
GLIDE_LEAST, GLIDE_MOST, GLIDE_STILL = 256, 24000, 3
# (a work call's milliseconds, whether the voice moves before it)
REST = (20, 0)
PACE = ((REST,) * 2 + ((20, 1), REST, (20, 1), (20, 1), REST, REST, (5, 1), (5, 1), (20, 1)) + (REST,) * 7 +
        ((20, 1),) + (REST,) * 3 + ((20, 1),) + (REST,) * 29 + ((20, 1), REST, (5, 0)) + (REST,) * 25 +
        ((5, 0), (20, 1), (600, 0), (20, 1)) + (REST,) * 24 + ((5, 0), (1, 1), REST, REST))
# each move's glide: its frames, and how many of them were rendered when the next move came (or the sound ended)
PACE_GLIDES = ((1920, 1920), (1920, 960), (960, 960), (2880, 240), (256, 240), (256, 256), (960, 960),
               (960, 960), (960, 960), (256, 256), (24000, 24000), (256, 256))


def glide_length(since, pace):
    """A glide's frames: the voice's last move is SINCE frames old, and the game's last frame took PACE (0: not
    known, before its second commit)."""
    rest = since > GLIDE_MOST or pace and since > GLIDE_STILL * pace
    return min(max(pace if rest else since, GLIDE_LEAST), GLIDE_MOST)


class PlacedVoice:
    """routing.c's glide of one placed voice: for each positional bin the
    pair of gains it is going to, the pair it set out from, the glide's
    frames and how many are rendered. SCALE is each bin's share of its
    speaker (the stereo pair's fold; 1 with six speakers); a bin plays the
    left gain of its pair (6, 8) or the right (7, 9)."""
    SIDE = {6: 0, 7: 1, 8: 0, 9: 1}

    def __init__(self, scale):
        self.scale = scale
        self.routes = None          # bin: [from pair, to pair, frames, done]
        self.placed_at = self.moved_at = self.committed_at = self.pace = 0
        self.glides = []            # each move: [frames, rendered]
        self.steepest = 0.0         # the largest change of a gain from one frame to the next

    def start(self):
        """A sound starts: nothing to glide from."""
        self.routes = None

    def commit(self, frame):
        """The game's commit at the device's FRAME: its pace."""
        self.pace, self.committed_at = frame - self.committed_at, frame

    @staticmethod
    def back(k, total, unit):
        return (total - 1 - k) * unit if k < total else 0.0

    def block(self, frame, frames, target):
        """One block of FRAMES frames at the device's FRAME, each bin's
        pair of gains now TARGET's: each frame's gain of each bin."""
        if self.routes is None or self.placed_at != frame:
            self.routes = {b: [pair, pair, 0, 0] for b, pair in target.items()}
            self.moved_at = frame
        else:
            since = frame - self.moved_at
            length = glide_length(since, self.pace)
            moves = False
            for b, pair in target.items():
                route = self.routes[b]
                if route[1] != pair:
                    start, to, total, done = route
                    if done and done < total:
                        back = self.back(done - 1, total, 1.0 / total)
                        to = tuple(to[s] - (to[s] - start[s]) * back for s in (0, 1))
                    self.routes[b] = [to, pair, length, 0]
                    moves = True
            if moves:
                self.moved_at = frame
                self.glides.append([length, 0])
        rows = [dict() for _ in range(frames)]
        gliding = False
        for b, route in self.routes.items():
            start, to, total, done = route
            side, scale = self.SIDE[b], self.scale[b]
            if done < total:
                gliding = True
                first, last, unit = start[side] * scale, to[side] * scale, 1.0 / total
                for i in range(frames):
                    rows[i][b] = last - (last - first) * self.back(done + i, total, unit)
                self.steepest = max(self.steepest, abs(last - first) * unit)
                route[3] = min(done + frames, total)
            else:
                gain = to[side] * scale
                for i in range(frames):
                    rows[i][b] = gain
        if gliding and self.glides:
            self.glides[-1][1] = min(self.glides[-1][1] + frames, self.glides[-1][0])
        self.placed_at = frame + frames
        return rows


def placed_pairs(g):
    """position_gains' four as the device's pairs: bins 6 and 7 share the
    front pair, 8 and 9 the rear one."""
    return {6: (g[6], g[7]), 7: (g[6], g[7]), 8: (g[8], g[9]), 9: (g[8], g[9])}


def moving_problems(data, width, listener, light, mode, lines):
    """MODE: positions_test's word. With the selection (LIGHT) the gains
    glide where the voice goes on playing."""
    samples = array.array("h", data[:len(data) - len(data) % (2 * width)])
    if sys.byteorder != "little":
        samples.byteswap()
    if mode == "pacing":
        if f"PACING {len(PACE)} {sum(ms for ms, _ in PACE)} {sum(move for _, move in PACE)}" not in lines:
            return ["the voice was not played at the pace"], None
        calls = [(ms * 48, move, False, number) for number, (ms, move) in enumerate(PACE)]
        length = sum(frames for frames, _, _, _ in calls)
    else:
        if f"MOVING {MOVE_STEPS} {MOVE_STEP_FRAMES}" not in lines:
            return ["the voice was not played"], None
        steps = MOVE_STEPS + (MOVE_AFTER if mode == "restarting" else 0)
        calls = [(MOVE_STEP_FRAMES, False, mode in ("restarting", "stopping") and step % 4 == 0 and
                  step < MOVE_STEPS, step) for step in range(steps)]
        length = MOVE_STEPS * MOVE_STEP_FRAMES
    count = sum(frames for frames, _, _, _ in calls)
    runs = position_runs(samples, width)
    if len(runs) != 1 or runs[0][1] - runs[0][0] != count:
        return [f"runs of sound {runs[:4]} where one of {count} frames was played"], None
    start = runs[0][0]
    values = [3000 + ((i * 7919) & 0xffffffff) % 5000 for i in range(length)]
    sound = [-v if i % 2 else v for i, v in enumerate(values)]
    fold = {6: 1.0, 7: 1.0, 8: FOLD_SURROUND, 9: FOLD_SURROUND} if width == 2 else {6: 1.0, 7: 1.0, 8: 1.0, 9: 1.0}
    voice = PlacedVoice(fold)
    k, at, began, before, moves = 0, 0, 0, None, 0
    for frames, move, starts, step in calls:
        at += move
        if starts:
            began = k
            voice.start()
        if mode == "pacing":
            voice.commit(k)
        if mode == "turning":
            g = position_gains((1, 0, 2), MOVE_FACINGS[min(step // 4, len(MOVE_FACINGS) - 1)], light)
        elif mode == "moving":
            g = position_gains(POSITIONS[min(step // 2, len(POSITIONS) - 1)], listener, light)
        elif mode == "pacing":
            g = position_gains(POSITIONS[at % len(POSITIONS)], listener, light)
        else:
            g = position_gains(POSITIONS[min(step // 4, MOVE_STEPS // 4 - 1)], listener, light)
        moves += before is not None and g != before
        before = g
        done = 0
        while done < frames:
            block = min(MOVE_BLOCK, frames - done)
            if light:
                rows = voice.block(k, block, placed_pairs(g))
            else:
                rows = [{b: g[b] * fold[b] for b in g}] * block
            for j, now in enumerate(rows):
                x = sound[k + j - began if mode == "restarting" else k + j]
                if width == 6:
                    want = (round(now[6] * x), round(now[7] * x), 0, 0, round(now[8] * x), round(now[9] * x))
                else:
                    want = (round(now[6] * x + now[8] * x), round(now[7] * x + now[9] * x))
                frame = tuple(samples[width * (start + k + j):width * (start + k + j) + width])
                if frame != want:
                    return [f"work call {step}, frame {done + j}: {frame}, not {want}"], voice
            k += block
            done += block
    return ([] if moves else ["no gain moved"]), voice


def moving_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed.
    positions_checks, which runs first, built positions_test."""
    out = OUT / "moving"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        glides = "every gain glides from each move to the next, "
        cases = (("six speakers, the source through the ten positions: " + glides + "1,920 frames", "6", "light",
                  "ahead", "moving", [[1920, 1920]] * 9),
                 ("six speakers, the same with the listener facing +X: " + glides + "1,920 frames", "6", "light",
                  "turned", "moving", [[1920, 1920]] * 9),
                 ("six speakers, the listener turning through five facings: " + glides + "3,840 frames", "6",
                  "light", "ahead", "turning", [[3840, 3840]] * 4),
                 ("the stereo pair, the source through the ten positions: " + glides + "1,920 frames", "2", "light",
                  "ahead", "moving", [[1920, 1920]] * 9),
                 ("the stereo pair, the listener turning: " + glides + "3,840 frames", "2", "light", "ahead",
                  "turning", [[3840, 3840]] * 4),
                 ("six speakers without the game's selection: the gains step as before", "6", "plain", "ahead",
                  "moving", []),
                 ("six speakers, the playing voice given its sound again at a new place: the new place's gains "
                  "from the first frame", "6", "light", "ahead", "restarting", []),
                 ("six speakers, the voice stopped, moved and played on: the new place's gains from the first "
                  "frame", "6", "light", "ahead", "stopping", []),
                 ("six speakers, moves at an uneven pace: each glide as long as the move before is old, after three "
                  "frames of the game at rest one frame of it, a block at the least, half a second at the most, a move "
                  "before the last arrived sets out from where the gain is", "6", "light", "ahead", "pacing",
                  [list(g) for g in PACE_GLIDES]),
                 ("the stereo pair, moves at an uneven pace: the same through the fold", "2", "light", "ahead",
                  "pacing", [list(g) for g in PACE_GLIDES]),
                 ("six speakers without the game's selection, moves at an uneven pace: the gains step", "6",
                  "plain", "ahead", "pacing", []))
        for number, (label, channels, light, listener, mode, glides_wanted) in enumerate(cases, 1):
            wave = out / f"run{number}.wav"
            result = capture("positions_test", ["positions", light, listener, mode], out,
                             dict(base, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=channels), log)
            lines = result.stdout.splitlines()
            problems = []
            if (SPEAKERS_SURROUND if channels == "6" else SPEAKERS_STEREO) not in lines:
                problems.append("the speaker answer differs")
            if result.stderr:
                problems.append("said " + result.stderr.strip())
            data = wave.read_bytes() if wave.exists() else b""
            header = 68 if channels == "6" else 44
            found, voice = moving_problems(data[header:], int(channels), listener, light == "light", mode, lines)
            problems += found
            note = "every frame of the sound, every channel"
            if voice and not found and light == "light":
                if voice.glides != glides_wanted:
                    problems.append(f"the glides (frames, rendered) are {voice.glides}, not {glides_wanted}")
                if voice.steepest > 1 / GLIDE_LEAST:
                    problems.append(f"a gain changes by {voice.steepest:.6f} of full level in one frame")
                if glides_wanted:
                    note += f"; {len(voice.glides)} glides, the steepest {voice.steepest * 32768:.1f} steps of 16 " \
                            "bits a frame at full level"
            wave.unlink(missing_ok=True)
            (failed if problems else passed).append(
                f"gliding gains: {label} ({note})" + (": " + "; ".join(problems) if problems else ""))
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"gliding gains: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL gliding gains: " + f for f in failed]
    return lines, len(passed), not failed


# The gains the game moves on other routes glide too (2026-12-19, round
# 269). Round 268's glide carried only a placed voice's four positional
# gains; a voice's volume and its bins' levels, which the game sets at its
# own calls (a stream's levels as a sound fades or moves away, a voice's
# speaker levels where the game places a sound itself), still stepped at a
# block's first frame on a voice that is not 3D, on a stream and on a 3D
# voice's send to the rooms. Once the game has selected the positional
# processing, every path of every route glides by round 268's rule
# (GlidingVoice below: as long as the voice's last move is old, the game's
# frame after three of them or half a second at rest, a block at the least, half a second at
# the most, a move before the last has arrived sets out from where the gain
# is); a route whose level goes to nothing glides there and one that comes
# back from nothing glides up from it; a route given another bin starts
# plain. levels_test.c moves the levels at an uneven pace (LEVEL_PACE, its
# table), each move made with the game's own kind of call and the device's
# commit made before every work call: "voice", a voice that is not 3D on
# the speaker bins 0, 1, 4 and 5 (one route to nothing and back, then the
# voice's volume, then the fourth route given bin 2); "stream", a stream's
# send to bin 11, the input of a voice's submix that routes bins 0 and 1 at
# full level, as the game makes its voices (to nothing and back too);
# "rooms", a 3D voice's bin 10 with the first room programmed as one
# reflection 0.15 s after its input, the level moving inside the sound's
# 0.1 s, so the reflection shows what the rooms' bin took by itself. Every
# sample of every channel is checked against this file's working of the
# device's gains, and the glides' lengths against the numbers stated here.
# Without the game's selection the gains step as before.
REST = (20, 0)
LEVEL_PACE = ((REST,) * 2 + ((20, 1), REST, (20, 2), (20, 3), REST, REST, (5, 4), (5, 5), (20, 6)) + (REST,) * 7 +
              ((20, 7),) + (REST,) * 3 + ((20, 8),) + (REST,) * 29 + ((20, 9), REST, (20, 10), REST, (20, 11),
                                                                     (20, 12), REST))
LEVEL_ROWS = ((0, -600, -1200, -10000), (-300, -600, -1200, -10000), (-300, -900, -1500, -2000),
              (-1000, -900, -1500, -2000), (-1000, 0, -1500, -10000), (-200, -300, -400, -10000),
              (-200, -300, -400, -500), (-200, -300, -400, -500), (-700, -100, -400, -500),
              (-700, -100, -900, -500), (-400, -100, -900, -1300), (-700, -2500, -900, -500), (0, 0, 0, 0))
STREAM_LEVELS = (0, -300, -10000, -1500, -800, -10000, -400, -1200, -600, -10000, -10000, -2000, 0)
LEVEL_BINS, LEVEL_VOLUME_ROW, LEVEL_RELIST_ROW, LEVEL_RELISTED_BIN = (0, 1, 4, 5), 7, 10, 2
ROOM_PACE = (REST, (20, 1), (5, 2), (15, 3), (20, 4)) + (REST,) * 10
ROOM_LEVELS = (0, -600, -1500, -300, -900)
ROOM_SOUND_FRAMES = 4800
# each mode's glides' frames, one for each block with a move: the time since the move before (a block at the
# least; after 80, 160 and 600 ms at rest the game's frame, 20 ms)
LEVEL_GLIDES = {"voice": [1920, 1920, 960, 2880, 256, 256, 960, 960, 960, 1920, 1920, 960],
                "stream": [1920, 1920, 960, 2880, 256, 256, 960, 960, 960, 960, 960],
                "rooms": [960, 960, 256, 720]}
SIX_SHARE = {0: ("dry", 0), 6: ("dry", 0), 1: ("dry", 1), 7: ("dry", 1), 2: ("centre", 0), 3: ("centre", 1),
             4: ("rear", 0), 8: ("rear", 0), 5: ("rear", 1), 9: ("rear", 1)}
# A buffer that plays its own samples starts at its first level (2026-12-20,
# round 270). The game's impulse buffers play silence at no volume from its
# start-up, and the game starts a curve in one (function_21f720) by
# rewriting it while paused, resuming it, seeking it to its first byte and
# giving it full volume. With round 269's glide the silent route stayed
# known at zero, so that start glided up from nothing over a block whenever
# the device rendered no frame in the pause (the game capture's first
# impulse frames came out at 0.39 to 0.85 of their level in about a third of
# its runs, through every output), and over a block after one silent frame
# whenever the device rendered one between the seek and the volume. Now a
# seek forgets a buffer's gains, as its data and its play do, and a buffer
# that has routed no level since it started keeps them forgotten. "impulse"
# (levels_test.c) makes three starts on the test clock: the first buffer's
# with no frame between the calls, the second's with a millisecond (48
# frames, rendered silent) between the seek and the volume, and the
# second's again by the seek and the volume alone while it sounds at -6 dB.
# From each seek, IMPULSE_WINDOW frames: silent for the frames before the
# volume, then the curve (the test's sound from its first sample) at full
# level on bin 14, which folds to half of full level on each side of the
# front pair, with six speakers too; nothing before the first start.
IMPULSE_STARTS, IMPULSE_WINDOW = 3, 2400


def impulse_problems(data, width, lines):
    samples = array.array("h", data[:len(data) - len(data) % (2 * width)])
    if sys.byteorder != "little":
        samples.byteswap()
    if f"LEVELS impulse {IMPULSE_STARTS}" not in lines:
        return ["the starts were not made"]
    starts = [tuple(map(int, line.split()[1:])) for line in lines if re.fullmatch(r"START \d+ \d+ \d+", line)]
    if [s[0] for s in starts] != list(range(1, IMPULSE_STARTS + 1)):
        return [f"the starts said are {starts}"]
    frames = len(samples) // width
    first = starts[0][1]
    quiet = next((i for i in range(min(first, frames)) if any(samples[width * i:width * i + width])), None)
    if quiet is not None:
        return [f"frame {quiet} before the first start is not silent"]
    for number, at, silent in starts:
        if at + IMPULSE_WINDOW > frames:
            return [f"{frames} frames, start {number} at {at}"]
        for k in range(IMPULSE_WINDOW):
            x = 3000 + (k * 7919) % 5000
            value = 0 if k < silent else round(0.5 * (-x if k % 2 else x))
            want = (value, value) + (0,) * (width - 2)
            frame = tuple(samples[width * (at + k):width * (at + k) + width])
            if frame != want:
                return [f"start {number}, frame {k} from the seek: {frame}, not {want}"]
    return []


# A flushed stream starts at its own level (2026-12-22, round 272). The game
# flushes a channel's stream before the channel starts a sound
# (function_21ec00, function_21f5d0), and a packet submitted at the device
# frame of the flush found the gains of what was cut off still known, so the
# start came at the old level and glided to its own over the time since the
# old one's last move; with one frame rendered between the two calls it came
# at its own. A stream whose voice starts afresh now forgets its gains
# (stream.c).
# "restart" (levels_test.c) plays four packets of the test's sound on one
# stream, three of them submitted at the very frame the last one was cut off
# or ended, 5 ms into a glide to other levels: after a flush and after a
# timed flush with no release (another sound: its own level from its first
# frame), and after a packet that ended there by itself (the same sound goes
# on, and its glide with it). Every frame from a sound's start is checked:
# at its levels for RESTART_WORK frames, then gliding for RESTART_GLIDE more
# (the glide as long as the start is old), and the last one's glide on from
# there into the next packet.
RESTART_LEVELS = ((0, -600), (-1200, -300), (-300, -1500))
RESTART_STARTS, RESTART_WORK, RESTART_GLIDE = 3, 2880, 240
# each packet's levels at its start, and whether the glide before goes on through it
RESTART_PACKETS = ((0, False), (2, False), (0, False), (1, True))


def restart_problems(data, width, light, lines):
    samples = array.array("h", data[:len(data) - len(data) % (2 * width)])
    if sys.byteorder != "little":
        samples.byteswap()
    if f"LEVELS restart {RESTART_STARTS}" not in lines:
        return ["the starts were not made"]
    starts = [tuple(map(int, line.split()[1:])) for line in lines if re.fullmatch(r"START \d+ \d+ \d+", line)]
    length = RESTART_WORK + RESTART_GLIDE
    if len(starts) != RESTART_STARTS or \
            starts != [(n, starts[0][1] + (n - 1) * length, 0) for n in range(1, RESTART_STARTS + 1)]:
        return [f"the starts said are {starts}"]
    first = starts[0][1] - length
    levels = [tuple(sound_level(v) for v in row) for row in RESTART_LEVELS]
    if len(samples) // width < first + len(RESTART_PACKETS) * length - RESTART_GLIDE:
        return [f"{len(samples) // width} frames, the last start at {starts[-1][1]}"]
    for number, (row, goes_on) in enumerate(RESTART_PACKETS):
        start = levels[row]
        moved = levels[1]
        for k in range(length if number < RESTART_STARTS else RESTART_WORK):
            # frames into the glide: from the move, RESTART_WORK frames after the sound's start, or from the
            # move before this packet
            done = k + RESTART_GLIDE if goes_on else k - RESTART_WORK
            begun = levels[RESTART_PACKETS[number - 1][0]] if goes_on else start
            if done < 0:
                gains = start
            elif not light or done >= RESTART_WORK:
                gains = moved
            else:
                back = PlacedVoice.back(done, RESTART_WORK, 1.0 / RESTART_WORK)
                gains = tuple(moved[s] - (moved[s] - begun[s]) * back for s in (0, 1))
            x = 3000 + (k * 7919) % 5000
            want = tuple(round(g * (-x if k % 2 else x)) for g in gains) + (0,) * (width - 2)
            at = first + number * length + k
            frame = tuple(samples[width * at:width * at + width])
            if frame != want:
                what = f"start {number}" if number else "the first sound"
                return [f"{what}, frame {k} from its packet: {frame}, not {want}"]
    return []


def sound_level(volume):
    """routing.c's sound_level: a volume in hundredths of a decibel as a gain."""
    if volume <= -6400:
        return 0.0
    if volume >= 0:
        return 1.0
    return math.pow(10, volume / 2000.0)


class GlidingVoice:
    """routing.c's glides of one voice (struct sound_glide): for each path
    the pair it set out from, the pair it is going to, the glide's frames and
    how many are rendered; which paths the last block routed, each route's
    bin, and the voice's last move. Without the selection (LIGHT false) every
    gain is plain."""

    def __init__(self, light):
        self.light = light
        self.paths, self.bins, self.known = {}, {}, set()
        self.at = self.moved_at = self.pace = self.committed_at = 0
        self.glides = []            # each block with a move: the glide's frames
        self.steepest = 0.0         # the largest change of a path's gain from one frame to the next

    def commit(self, frame):
        self.pace, self.committed_at = frame - self.committed_at, frame

    def sounding(self, route, known):
        return any(p in known and (self.paths[p][1] != (0.0, 0.0) or self.paths[p][3] < self.paths[p][2])
                   for p in range(3 * route, 3 * route + 3))

    def block(self, frame, frames, routes):
        """ROUTES: (route, bin, send, {path: pair}) in the device's order.
        Gives each routed path's (from, to, done, total) for the block."""
        out = {}
        if not self.light:
            for _, _, send, pairs in routes:
                if send:
                    out.update({p: (pair, pair, 0, 0) for p, pair in pairs.items()})
            return out
        known = set(self.known) if self.at == frame else set()
        since = frame - self.moved_at
        length = glide_length(since, self.pace)
        routed, moves = set(), False
        for route, b, send, pairs in routes:
            if self.bins.get(route, 0) != b:
                known -= {3 * route, 3 * route + 1, 3 * route + 2}
            self.bins[route] = b
            if not send and not self.sounding(route, known):
                for p in range(3 * route, 3 * route + 3):
                    self.paths[p] = [(0.0, 0.0), (0.0, 0.0), 0, 0]
                    routed.add(p)
                continue
            for p, pair in pairs.items():
                state = self.paths.get(p)
                if p not in known:
                    state = [pair, pair, 0, 0]
                elif state[1] != pair:
                    start, to, total, done = state
                    if done and done < total:
                        back = PlacedVoice.back(done - 1, total, 1.0 / total)
                        to = tuple(to[s] - (to[s] - start[s]) * back for s in (0, 1))
                    state = [to, pair, length, 0]
                    moves = True
                self.paths[p] = state
                routed.add(p)
                start, to, total, done = state
                if done < total:
                    out[p] = (start, to, done, total)
                    self.steepest = max(self.steepest, max(abs(to[s] - start[s]) for s in (0, 1)) / total)
                    state[3] = min(done + frames, total)
                else:
                    out[p] = (to, to, 0, 0)
        if moves or self.at != frame or not self.known:
            self.moved_at = frame
        if moves:
            self.glides.append(length)
        self.known, self.at = routed, frame + frames
        return out


def path_gains(gain, frames, share=(1.0, 1.0)):
    """Each frame's gain on each side of one path, (from, to, done, total),
    both ends taking SHARE first, as routing.c's speakers do; a side at zero
    at both ends is None (left out)."""
    start, to, done, total = gain
    rows = []
    for side in (0, 1):
        first, last = start[side] * share[side], to[side] * share[side]
        if first == 0 and last == 0:
            rows.append(None)
        elif done < total:
            unit = 1.0 / total
            rows.append([last - (last - first) * PlacedVoice.back(done + i, total, unit) for i in range(frames)])
        else:
            rows.append([last] * frames)
    return rows


def speaker_share(b, width):
    """A speaker bin's (sums, side's share) for each side: six speakers' own
    channel or the stereo pair's fold."""
    if width == 6:
        where, side = SIX_SHARE[b]
        return where, (1.0, 0.0) if side == 0 else (0.0, 1.0)
    fold = {0: (1.0, 0.0), 6: (1.0, 0.0), 1: (0.0, 1.0), 7: (0.0, 1.0), 2: (FOLD_SURROUND, FOLD_SURROUND),
            4: (FOLD_SURROUND, 0.0), 8: (FOLD_SURROUND, 0.0), 5: (0.0, FOLD_SURROUND), 9: (0.0, FOLD_SURROUND)}
    return "dry", fold[b]


def level_problems(data, width, light, mode, lines):
    """Every frame of the capture against the device's gains. Gives the
    problems and the GlidingVoice of the moving voice."""
    samples = array.array("h", data[:len(data) - len(data) % (2 * width)])
    if sys.byteorder != "little":
        samples.byteswap()
    pace = ROOM_PACE if mode == "rooms" else LEVEL_PACE
    if f"LEVELS {mode} {len(pace)} {sum(ms for ms, _ in pace)} {sum(1 for _, m in pace if m)}" not in lines:
        return ["the levels were not moved at the pace"], None
    total = sum(ms * 48 for ms, _ in pace)
    start = next((i for i in range(len(samples) // width) if any(samples[width * i:width * i + width])), None)
    if start is None or len(samples) // width < start + total:
        return [f"{len(samples) // width} frames, the sound from {start}, where {total} were played"], None
    values = [3000 + ((i * 7919) & 0xffffffff) % 5000 for i in range(total)]
    sound = [-v if i % 2 else v for i, v in enumerate(values)]
    voice = GlidingVoice(light)
    bins, volume, row, room_level = list(LEVEL_BINS), 1.0, 0, 0
    direct = position_gains((0, 0, 2), "ahead", light) if mode == "rooms" else None
    k = 0
    for step, (ms, move) in enumerate(pace):
        if mode == "rooms" and move:
            room_level = move
        elif move == LEVEL_VOLUME_ROW and mode == "voice":
            volume = sound_level(-600)
        elif move:
            row = move
            if move == LEVEL_RELIST_ROW and mode == "voice":
                bins[3] = LEVEL_RELISTED_BIN
        voice.commit(k)
        frames = ms * 48
        done = 0
        while done < frames:
            block = min(MOVE_BLOCK, frames - done)
            if mode == "voice":
                routes = []
                for i, b in enumerate(bins):
                    send = volume * 1.0 * 1.0 * sound_level(LEVEL_ROWS[row][i])
                    routes.append((i, b, send, {3 * i: (send, send)}))
            elif mode == "stream":
                send = 1.0 * 1.0 * 1.0 * sound_level(STREAM_LEVELS[row])
                routes = [(0, 11, send, {0: (send, send)})]
            else:
                send = 1.0 * 1.0 * 1.0 * sound_level(ROOM_LEVELS[room_level])
                wet = (1.0 * send * 1.0, 1.0 * send * 1.0) if light else \
                      (direct[6] * send * 1.0, direct[7] * send * 1.0)
                routes = [(4, 10, send, {13: wet})]
            gains = voice.block(k, block, routes)
            for j in range(block):
                frame = tuple(samples[width * (start + k + j):width * (start + k + j) + width])
                x = sound[k + j] if mode != "rooms" or k + j < ROOM_SOUND_FRAMES else 0
                if mode == "rooms" and k + j >= ROOM_DELAY_FRAMES:
                    continue        # the reflection's time, checked below
                if mode == "rooms":
                    if light:
                        want = (round(direct[6] * x), round(direct[7] * x), 0, 0, 0, 0)
                    else:
                        want = (round(direct[6] * x), round(direct[7] * x), 0, 0, round(direct[8] * x),
                                round(direct[9] * x))
                    if width == 2:
                        if light:
                            want = (round(direct[6] * x), round(direct[7] * x))
                        else:
                            want = (round(direct[6] * x + direct[8] * FOLD_SURROUND * x),
                                    round(direct[7] * x + direct[9] * FOLD_SURROUND * x))
                    if frame != want:
                        return [f"the sound: work call {step}, frame {done + j}: {frame}, not {want}"], voice
                    continue
                sums = {"dry": [0.0, 0.0], "centre": [0.0, 0.0], "rear": [0.0, 0.0]}
                if mode == "voice":
                    for i, b in enumerate(bins):
                        if 3 * i not in gains:
                            continue
                        where, share = speaker_share(b, width)
                        g = gains[3 * i]
                        if width == 6 and b in (2, 3):
                            middle = lambda pair: ((pair[0] + pair[1]) / 2,) * 2
                            g = (middle(g[0]), middle(g[1]), g[2], g[3])
                        for side, row_gains in enumerate(path_gains(g, block, share)):
                            if row_gains is not None:
                                sums[where][side] += row_gains[j] * x
                else:
                    bus = [0.0, 0.0]
                    if 0 in gains:
                        for side, row_gains in enumerate(path_gains(gains[0], block)):
                            if row_gains is not None:
                                bus[side] += row_gains[j] * x
                    sums["dry"][0] += 1.0 * bus[0]
                    sums["dry"][1] += 1.0 * bus[1]
                order = ("dry", "centre", "rear") if width == 6 else ("dry",)
                want = tuple(round(v) for where in order for v in sums[where])
                if frame != want:
                    return [f"work call {step}, frame {done + j}: {frame}, not {want}"], voice
            if mode == "rooms":
                # the reflection: what the rooms' bin took, ROOM_DELAY_FRAMES on
                for j in range(block):
                    if k + j >= ROOM_SOUND_FRAMES:
                        break
                    x = sound[k + j]
                    rows = path_gains(gains[13], block) if 13 in gains else [None, None]
                    left = rows[0][j] * x if rows[0] is not None else 0.0
                    right = rows[1][j] * x if rows[1] is not None else 0.0
                    back = round(single((left + right) / 2))
                    at = start + k + j + ROOM_DELAY_FRAMES
                    wet = tuple(samples[width * at:width * at + width])
                    want = (back, back, 0, 0, 0, 0) if width == 6 else (back, back)
                    if wet != want:
                        return [f"the reflection: work call {step}, frame {done + j}: {wet}, not {want}"], voice
            k += block
            done += block
    return [], voice


def level_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "levels"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "levels_test.c", "levels_", log)
        renamed = link_objects([test], nm, log)
        binary = OUT / "levels_test"
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary, renamed[test]] +
            [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        each = "each glide as long as the move before is old, the game's frame after three of them at rest, a " \
               "block at the least"
        cases = (("a voice that is not 3D, six speakers: its levels glide, to nothing and back, its volume, a route "
                  "given another bin starts plain; " + each, "6", "light", "voice"),
                 ("a voice that is not 3D, the stereo pair: the same through the fold", "2", "light", "voice"),
                 ("a voice that is not 3D, six speakers without the game's selection: the levels step", "6",
                  "plain", "voice"),
                 ("a stream's send to a voice's submix, six speakers: it glides, to nothing and back; " + each, "6",
                  "light", "stream"),
                 ("a stream's send to a voice's submix, without the game's selection: it steps", "6", "plain",
                  "stream"),
                 ("a 3D voice's send to the rooms, six speakers: the room takes the level gliding (moves 20, 20, 5 "
                  "and 15 ms apart)", "6", "light", "rooms"),
                 ("a 3D voice's send to the rooms, the stereo pair: the same", "2", "light", "rooms"),
                 ("a 3D voice's send to the rooms, without the game's selection: it steps", "6", "plain", "rooms"),
                 ("a buffer of its own samples starts at its first level (the game's impulse: a curve started with "
                  "no frame between the calls, with a silent millisecond between the seek and the volume, and again "
                  "while sounding at -6 dB), six speakers", "6", "light", "impulse"),
                 ("the impulse's starts, the stereo pair", "2", "light", "impulse"),
                 ("the impulse's starts, without the game's selection", "6", "plain", "impulse"),
                 ("a stream given another packet at the frame a glide was cut off (after a flush and after a timed "
                  "one: another sound, at its own level from its first frame; after a packet that ended there: the "
                  "glide goes on), six speakers", "6", "light", "restart"),
                 ("the stream's starts, the stereo pair", "2", "light", "restart"),
                 ("the stream's starts, without the game's selection", "6", "plain", "restart"))
        for number, (label, channels, light, mode) in enumerate(cases, 1):
            wave = out / f"run{number}.wav"
            result = capture("levels_test", ["levels", mode, light], out,
                             dict(base, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=channels), log)
            lines = result.stdout.splitlines()
            problems = []
            if (SPEAKERS_SURROUND if channels == "6" else SPEAKERS_STEREO) not in lines:
                problems.append("the speaker answer differs")
            if mode == "rooms" and f"ROOM 9 {ROOM_DELAY_FRAMES}" not in lines:
                problems.append("the room was not programmed")
            if result.stderr:
                problems.append("said " + result.stderr.strip())
            data = wave.read_bytes() if wave.exists() else b""
            header = 68 if channels == "6" else 44
            if mode == "impulse":
                found, voice = impulse_problems(data[header:], int(channels), lines), None
                note = f"{IMPULSE_STARTS} starts, {IMPULSE_WINDOW} frames from each seek, every channel"
            elif mode == "restart":
                found, voice = restart_problems(data[header:], int(channels), light == "light", lines), None
                note = "every frame of the four packets, every channel"
            else:
                found, voice = level_problems(data[header:], int(channels), light == "light", mode, lines)
                note = "every frame of the sound, every channel"
            problems += found
            if voice and not found and light == "light":
                if voice.glides != LEVEL_GLIDES[mode]:
                    problems.append(f"the glides' frames are {voice.glides}, not {LEVEL_GLIDES[mode]}")
                if voice.steepest > 1 / GLIDE_LEAST:
                    problems.append(f"a gain changes by {voice.steepest:.6f} of full level in one frame")
                note += f"; {len(voice.glides)} glides, the steepest {voice.steepest * 32768:.1f} steps of 16 bits " \
                        "a frame at full level"
            elif voice and not found and voice.glides:
                problems.append(f"glides without the selection: {voice.glides}")
            wave.unlink(missing_ok=True)
            (failed if problems else passed).append(
                f"gliding levels: {label} ({note})" + (": " + "; ".join(problems) if problems else ""))
        run([binary, "centre"], log)
        passed.append("asymmetric submix to the centre and low-frequency speakers, steady and gliding")
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"gliding levels: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL gliding levels: " + f for f in failed]
    return lines, len(passed), not failed


# The sound folder's two threads and a stack overflow (2026-12-18). The
# mixer's clock thread and the host outputs' queue thread are the folder's
# own (pthread_create), so each takes the runtime's alternate signal stack
# first thing (port_host_fault_stack, port/runtime/host_faults.h): without
# it a stack overflow there ends the run by the fault with nothing said,
# since no handler can run on a stack that is used up. threads_test.c
# stands on each thread (in front of the mixer's call to the speakers'
# voice, which the rendering thread makes; as the queue's output) and
# either notes the thread's alternate stack or uses the thread's stack up.
THREAD_STACK_LEAST = 65536
THREAD_OVERFLOW = re.compile(r"port runtime: stack overflow on thread \d+ \(not the main thread\): at 0x[0-9a-f]+, "
                             r"address 0x[0-9a-f]+, stack pointer 0x[0-9a-f]+; the thread's stack 0x[0-9a-f]+ to "
                             r"0x[0-9a-f]+ \((\d+) KB\), the address \d+ bytes (?:below|above) its bottom")
SIGSEGV_STATUS = -11


def threads_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "threads"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "threads_test.c", "threads_", log)
        renamed = link_objects([test], nm, log)
        binary = OUT / "threads_test"
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-Wl,--wrap=sound_voice_mix",
                    "-o", binary, renamed[test]] +
            [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        library = out / "stand_in_alsa.so"
        run(STAND_IN_CC + ["-DSTAND_IN_ALSA", "-o", library, SOUND / "outputs_test_library.c", "-lpthread"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        base.pop("HALO2_PORT_FAULT_STACK", None)
        record = out / "record.pcm"
        base.update(HALO2_PORT_SOUND_ALSA_LIBRARY=str(library), HALO2_PORT_SOUND_OUTPUT="alsa",
                    SOUND_STAND_IN_RECORD=str(record))
        names = {"clock": ("the mixer's clock thread", "CLOCK_THREAD"),
                 "feed": ("the host outputs' queue thread", "FEED_THREAD")}

        def once(thread, mode, extra):
            p = subprocess.run([binary, thread, mode], cwd=out, env=dict(base, **extra), capture_output=True,
                               text=True, errors="replace", timeout=60)
            log.write(p.stdout + p.stderr)
            for leftover in (record, Path(str(record) + ".calls")):
                leftover.unlink(missing_ok=True)
            return p

        for thread, (label, mark) in names.items():
            # its alternate stack, and none with the runtime's switch (so the check can tell)
            for extra, least, most, what in (({}, THREAD_STACK_LEAST, None, "has an alternate signal stack"),
                                             ({"HALO2_PORT_FAULT_STACK": "0"}, 0, 0,
                                              "has none with HALO2_PORT_FAULT_STACK=0")):
                p = once(thread, "stack", extra)
                found = re.search(rf"^{mark} stack (\d+)$", p.stdout, re.M)
                size = int(found[1]) if found else -1
                problems = []
                if p.returncode or "DONE" not in p.stdout.splitlines() or not found:
                    problems.append(f"status {p.returncode}: {(p.stdout + p.stderr)[-300:]}")
                elif size < least or (most is not None and size > most):
                    problems.append(f"{size} bytes")
                if thread == "clock" and "LIVE 1" not in p.stdout.splitlines():
                    problems.append("no host output was open")
                (failed if problems else passed).append(
                    f"threads: {label} {what} ({size} bytes)" + (": " + "; ".join(problems) if problems else ""))
            # a stack overflow on it: the runtime's line, then the end by the fault; with the switch, no line
            for extra, said, what in (({}, True, "a stack overflow on it is reported, then the run ends by the fault"),
                                      ({"HALO2_PORT_FAULT_STACK": "0"}, False,
                                       "with HALO2_PORT_FAULT_STACK=0 the same overflow ends the run with no line")):
                p = once(thread, "overflow", extra)
                lines = [line for line in p.stderr.splitlines() if "stack overflow" in line]
                problems = []
                if p.returncode != SIGSEGV_STATUS:
                    problems.append(f"status {p.returncode}: {(p.stdout + p.stderr)[-300:]}")
                if said and (len(lines) != 1 or not THREAD_OVERFLOW.match(lines[0])):
                    problems.append(f"said {lines[:2]}")
                if not said and lines:
                    problems.append(f"said {lines[:2]}")
                kept = THREAD_OVERFLOW.match(lines[0])[1] + " KB of stack kept" if said and not problems else "no line"
                (failed if problems else passed).append(
                    f"threads: {label}: {what} ({kept})" + (": " + "; ".join(problems) if problems else ""))
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"sound threads: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL sound threads: " + f for f in failed]
    return lines, len(passed), not failed


def check_diffusion(name, samples):
    count = 24000 if name == "diffuse_tail" else 192
    if len(samples) != count or any(frame != (0, 0) for frame in samples[:96]):
        raise RuntimeError(f"{name}: late onset differs")
    # the first arrival, after the four series all-passes: the left ear's first line, listened to at its start (at
    # density .4 the lines are shorter by .45 * .4 of their length)
    first = round(12000 * (.8 * .7) ** 4 * late_level([round(.82 * length) for length in LINES], .6))
    if abs(samples[96][0] - first) > 1 or samples[96][1]:
        raise RuntimeError(f"{name}: got {samples[96]} at the first arrival, not {(first, 0)}")
    if count == 24000:
        energy = [sum(l*l + r*r for l, r in samples[i:i+4000]) for i in (2000, 10000, 18000)]
        different = sum(l != r for l, r in samples[2000:12000])
        if not energy[0] > energy[1] > energy[2] > 0 or different < 500:
            raise RuntimeError(f"{name}: tail energy {energy}, {different} differing stereo frames")


def processing_checks(env, log):
    expected = {**filter_cases(), **modulation_cases(), **environment_cases(), **room_cases(), **velocity_cases()}
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        directory = Path(tmp)
        default = capture("processing_test", [], directory, env, log)
        if list(directory.iterdir()) or default.stderr or "OUTPUT 0 0" not in default.stdout.splitlines():
            raise RuntimeError("processed voices opened an output in the default configuration")
        wave = directory / "processing.wav"
        result = capture("processing_test", [], directory, dict(env, HALO2_PORT_SOUND_WAV=str(wave)), log)
        samples = wave_samples(wave)
        spans = re.findall(r"^SPAN (\w+) (\d+) (\d+)$", result.stdout, re.M)
        if len(spans) != len(expected) or {name for name, _, _ in spans} != expected.keys():
            raise RuntimeError("processing spans differ from the reference")
        end = 0
        for name, start, count in spans:
            start, count = int(start), int(count)
            values = expected[name]
            if start != end or start + count > len(samples) or (values is not None and len(values) != count):
                raise RuntimeError(f"{name}: invalid processing interval")
            if values is None:
                check_diffusion(name, samples[start:start+count])
                end += count
                continue
            tolerance = 0 if name in ("room_floor", "cleared_tail", "reloaded_tail", "muted_direct", "osc_pause") else 1
            for i, value in enumerate(values):
                actual = samples[start + i]
                if any(abs(x - y) > tolerance for x, y in zip(actual, value)):
                    raise RuntimeError(f"{name} frame {i}: got {actual}, expected {value}")
            end += count
        if end != len(samples):
            raise RuntimeError("extra frames at processing capture close")
        split = directory / "split.wav"
        capture("processing_test", ["split"], directory, dict(env, HALO2_PORT_SOUND_WAV=str(split)), log)
        if split.read_bytes() != wave.read_bytes():
            other = wave_samples(split)
            at = next((i for i, pair in enumerate(zip(samples, other)) if pair[0] != pair[1]),
                      min(len(samples), len(other)))
            raise RuntimeError(f"irregular frame pumps changed the processing capture at frame {at}")
        wave.replace(OUT / "processing-check.wav")
    return len(expected), end


# The output's guard against full scale (guard_test.c): 24 looped voices of
# one 1 kHz sine, 12 of them just under full scale together (12 * 2,700 =
# 32,400), all 24 twice that. Under full scale every sample must come out as
# it went in; over it the guard turns all the speakers down together, so the
# sine keeps its shape and its place between them. GUARD_MOST is the most
# that may be left beside the sine, as a part of it: the peaks cut flat left
# 0.23 of it, and rounding to 16 bits leaves about 0.00002. The same with a
# 60 Hz sine, whose side rises past full scale for longer than the guard's
# line down: GUARD_ROW is the longest row of frames that may stay at full
# scale (135 when the gain followed each sample), and GUARD_DEEP the most
# that may be left beside that sine.
GUARD_LEVEL, GUARD_FIRST, GUARD_VOICES = 2700, 12, 24
GUARD_PARTS = [24000, 24000, 48000]
GUARD_MOST, GUARD_DEEP, GUARD_ROW = 0.001, 0.005, 30
GUARD_SETTLED = 20      # ms and more, in whole cycles: the first cycles' turn down
GUARD_BACK = 36000      # 0.75 s: the gain is at one again


def beside_the_sine(samples, cycle):
    """What is left of SAMPLES (whole cycles of CYCLE frames) without their sine, as a part of it."""
    turns = [2 * math.pi * (i % cycle) / cycle for i in range(len(samples))]
    a = 2 * sum(s * math.sin(t) for s, t in zip(samples, turns)) / len(samples)
    b = 2 * sum(s * math.cos(t) for s, t in zip(samples, turns)) / len(samples)
    rest = sum((s - a * math.sin(t) - b * math.cos(t)) ** 2 for s, t in zip(samples, turns)) / len(samples)
    return math.sqrt(rest / ((a * a + b * b) / 2)) if a or b else 1.0


def guard_problems(data, channels, hz):
    """Problems of a captured run, the parts beside the sine at its start over full scale and after, and the
    longest row of frames at full scale."""
    words = struct.unpack(f"<{len(data) // 2}h", data)
    left, right = words[0::channels], words[1::channels]
    if len(left) != sum(GUARD_PARTS):
        return [f"{len(left)} frames, not {sum(GUARD_PARTS)}"], (1.0, 1.0, 0)
    cycle = 48000 // hz
    sine = [round(GUARD_LEVEL * math.sin(2 * math.pi * hz * i / 48000)) * GUARD_FIRST for i in range(cycle)]
    share = 10 ** (-600 / 2000)
    problems = []
    over, after = GUARD_PARTS[0], GUARD_PARTS[0] + GUARD_PARTS[1]
    for name, first, last in (("before", 0, over), ("after", after + GUARD_BACK, len(left))):
        wrong = [i for i in range(first, last)
                 if left[i] != sine[i % cycle] or right[i] != round(sine[i % cycle] * share)]
        if wrong:
            problems.append(f"{len(wrong)} frames under full scale changed {name}, the first at {wrong[0]}: "
                            f"{left[wrong[0]]} for {sine[wrong[0] % cycle]}")
    first = -(-GUARD_SETTLED * 48 // cycle) * cycle
    start, settled = (beside_the_sine(left[a:b], cycle) for a, b in ((over, over + first), (over + first, after)))
    if settled > (GUARD_MOST if hz == 1000 else GUARD_DEEP):
        problems.append(f"{settled:.4f} of the sine beside it over full scale")
    row = longest = 0
    for value in left:
        row = row + 1 if value in (32767, -32768, -32767) else 0
        longest = max(longest, row)
    if longest > GUARD_ROW:
        problems.append(f"{longest} frames in a row at full scale")
    moved = max(abs(r - l * share) for l, r in zip(left, right))
    if moved > 1:
        problems.append(f"the right speaker up to {moved:.0f} steps from its share of the left")
    if max(left[over:after]) < 32000:
        problems.append(f"turned down to {max(left[over:after])}, more than full scale asks for")
    return problems, (start, settled, longest)


def guard_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "guard"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "guard_test.c", "guard_", log)
        renamed = link_objects([test], nm, log)
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", OUT / "guard_test",
                    renamed[test]] + [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}
        for channels, header, hz, label in (("2", 44, 1000, "the stereo pair"), ("6", 68, 1000, "six speakers"),
                                            ("2", 44, 60, "a deep note")):
            wave = out / f"run{channels}-{hz}.wav"
            result = capture("guard_test", ["deep"] if hz == 60 else [], out,
                             dict(base, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=channels), log)
            problems = [] if "GUARD " + " ".join(map(str, GUARD_PARTS)) in result.stdout.splitlines() \
                else ["did not finish: " + result.stdout[-500:]]
            data = wave.read_bytes() if wave.exists() else b""
            found, (start, settled, longest) = guard_problems(data[header:], int(channels), hz)
            wave.unlink(missing_ok=True)
            problems += found
            (failed if problems else passed).append(
                f"full scale: {label}: {GUARD_FIRST} voices just under it unchanged, {GUARD_VOICES} at twice that "
                f"turned down together ({start:.4f} of the sine beside it at its start, {settled:.5f} after, "
                f"at most {longest} frames in a row at full scale)" + (": " + "; ".join(problems) if problems else ""))
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"full scale: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL full scale: " + f for f in failed]
    return lines, len(passed), not failed


# What lies under 10 Hz, taken out of the mix in front of the guard (deep.c,
# deep_test.c). The device plays the same sounds twice: with
# HALO2_PORT_SOUND_DEEP=keep, where every sample must be the sum worked out
# here, and without it, where every sample must be that sum through the same
# filter, written here as one difference equation for each speaker. On what
# comes out the terms are measured: the most each tone may lose, a speaker
# with nothing, the heard tone beside a swing that alone goes over full
# scale (the guard must not turn it down), silence to the bit after the last
# sound, and how fast what is taken away moves: it may add no step where a
# swing begins and ends at its top.
DEEP_HZ = 10
DEEP_TONES, DEEP_TONE_LEVEL = [5, 10, 20, 40, 1000, 0], 8000
DEEP_LOSS = {5: (12.0, 12.6), 10: (2.9, 3.1), 20: (0, 0.5), 40: (0, 0.1), 1000: (0, 0.01)}  # dB, the least and the most
DEEP_SWING_HZ, DEEP_SWING_LEVEL, DEEP_HEARD_HZ, DEEP_HEARD_LEVEL = 4, 20000, 1000, 3000
DEEP_PARTS = [76800, 96000, 48000, 24000, 96000]   # a lot of tones, the swing, the cut, the silence before each, the last silence
DEEP_SILENT = 48000                         # a second after the last sound every sample is nothing
DEEP_MOVES = 0.005                          # the most the part taken away moves from a frame to the next, of the swing


def deep_sounds(channels):
    """What each speaker is given, frame for frame, each tone's speaker and first frame, and the swing's and the
    cut's first frames."""
    lot, swing, cut, before, after = DEEP_PARTS
    given, at = [[] for _ in range(channels)], {}
    cycle = {(hz, level, wave): [round(level * wave(2 * math.pi * i / (48000 // hz))) for i in range(48000 // hz)]
             for hz, level, wave in [(hz, DEEP_TONE_LEVEL, math.sin) for hz in DEEP_TONES if hz] +
             [(DEEP_SWING_HZ, DEEP_SWING_LEVEL, math.sin), (DEEP_SWING_HZ, DEEP_SWING_LEVEL, math.cos),
              (DEEP_HEARD_HZ, DEEP_HEARD_LEVEL, math.sin),
              (DEEP_HEARD_HZ, DEEP_HEARD_LEVEL // 3, math.sin)]}

    def lasting(key, frames):
        return (cycle[key] * (frames // len(cycle[key]) + 1))[:frames]
    for speaker in given:
        speaker.extend([0] * before)
    for first in range(0, len(DEEP_TONES), channels):
        for number, hz in enumerate(DEEP_TONES[first:first + channels]):
            at[hz] = (number, len(given[number]))
            given[number].extend((lasting((hz, DEEP_TONE_LEVEL, math.sin), lot) if hz else [0] * lot) + [0] * before)
    slow = lasting((DEEP_SWING_HZ, DEEP_SWING_LEVEL, math.sin), swing)
    heard = lasting((DEEP_HEARD_HZ, DEEP_HEARD_LEVEL, math.sin), swing)
    parts = [[2 * a + b for a, b in zip(slow, heard)],
             lasting((DEEP_HEARD_HZ, DEEP_HEARD_LEVEL // 3, math.sin), swing)] + [[0] * swing] * (channels - 2)
    start = len(given[0])
    cuts = [lasting((DEEP_SWING_HZ, DEEP_SWING_LEVEL, math.cos), cut)] + [[0] * cut] * (channels - 1)
    for speaker, part, last in zip(given, parts, cuts):
        speaker.extend(part + [0] * before + last + [0] * after)
    return given, at, start, start + swing + before


def without_the_deep(samples):
    """The second order high pass at DEEP_HZ as one difference equation (its two poles as Butterworth has them)."""
    w = math.tan(math.pi * DEEP_HZ / 48000)
    whole = 1 / (1 + math.sqrt(2) * w + w * w)
    a1, a2 = 2 * (w * w - 1) * whole, (1 - math.sqrt(2) * w + w * w) * whole
    out, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
    for x in samples:
        y = whole * (x - 2 * x1 + x2) - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, x, y1, y
        out.append(y)
    return out


def strength(samples, hz):
    """The level of HZ in SAMPLES, whole cycles of it."""
    turns = [2 * math.pi * hz * i / 48000 for i in range(len(samples))]
    return math.hypot(sum(s * math.sin(t) for s, t in zip(samples, turns)),
                      sum(s * math.cos(t) for s, t in zip(samples, turns))) * 2 / len(samples)


def deep_problems(speakers, channels, keep):
    """Problems of a captured run, and what the report says of it."""
    given, at, start, cut_start = deep_sounds(channels)
    lot, swing, cut, before, after = DEEP_PARTS
    if [len(s) for s in speakers] != [len(s) for s in given]:
        return [f"{len(speakers[0])} frames, not {len(given[0])}"], ""
    problems = []
    if keep:
        # (the swing goes over full scale, where the guard is at work)
        wrong = sum(a != b for s, g in zip(speakers, given) for a, b in zip(s[:start], g))
        turned = strength(speakers[0][start + 4800:start + swing], DEEP_HEARD_HZ) / DEEP_HEARD_LEVEL
        if wrong:
            problems.append(f"{wrong} samples changed")
        return problems, f"every sample of the tones as it went in; the guard leaves {turned:.2f} of the tone beside the swing"
    apart = max(abs(a - b) for s, g in zip(speakers, given) for a, b in zip(s, without_the_deep(g)))
    if apart > 1:
        problems.append(f"up to {apart:.1f} steps from the filter worked out here")
    lost = {}
    for hz, (least, most) in DEEP_LOSS.items():
        speaker, first = at[hz]
        # the last 0.8 s of it: whole cycles, and the start is over
        lost[hz] = -20 * math.log10(strength(speakers[speaker][first + lot - 38400:first + lot], hz) / DEEP_TONE_LEVEL)
        if not least - 0.005 <= lost[hz] <= most:
            problems.append(f"{hz} Hz lost {lost[hz]:.2f} dB, not {least} to {most}")
    if channels == 6 and any(speakers[DEEP_TONES.index(0)]):
        problems.append("the speaker with nothing has sound")
    heard = strength(speakers[0][start + 4800:start + swing], DEEP_HEARD_HZ) / DEEP_HEARD_LEVEL
    if abs(heard - 1) > 0.001:
        problems.append(f"{heard:.3f} of the tone beside the swing is left")
    if any(any(s[cut_start + cut + DEEP_SILENT:]) for s in speakers):
        problems.append("sound left a second after the last one")
    taken = [a - b for a, b in zip(given[0][cut_start - 10:], speakers[0][cut_start - 10:])]
    moves = max(abs(b - a) for a, b in zip(taken, taken[1:])) - 1    # both are whole numbers
    if moves > DEEP_MOVES * DEEP_SWING_LEVEL:
        problems.append(f"what is taken away moves by {moves} steps from a frame to the next")
    return problems, ("lost " + ", ".join(f"{lost[hz]:.2f} dB at {hz:,} Hz" for hz in lost) +
                      f"; {heard:.3f} of the tone beside the swing left; from a swing that begins and ends at its top, "
                      f"a jump of {DEEP_SWING_LEVEL:,} steps, what is taken away moves by at most {moves} steps a frame")


def deep_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "deep"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "deep_test.c", "deep_", log)
        renamed = link_objects([test], nm, log)
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", OUT / "deep_test",
                    renamed[test]] + [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES + ("HALO2_PORT_SOUND_DEEP",)}
        for channels, header, keep, label in ((2, 44, True, "kept, the stereo pair"), (2, 44, False, "the stereo pair"),
                                              (6, 68, True, "kept, six speakers"), (6, 68, False, "six speakers")):
            wave = out / f"run{channels}{'-keep' if keep else ''}.wav"
            settings = dict(base, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=str(channels))
            if keep:
                settings["HALO2_PORT_SOUND_DEEP"] = "keep"
            result = capture("deep_test", [], out, settings, log)
            problems = [] if "DEEP " + " ".join(map(str, DEEP_PARTS)) in result.stdout.splitlines() \
                else ["did not finish: " + result.stdout[-500:]]
            words = array.array("h", wave.read_bytes()[header:] if wave.exists() else b"")
            wave.unlink(missing_ok=True)
            found, said = deep_problems([words[i::channels] for i in range(channels)], channels, keep)
            problems += found
            (failed if problems else passed).append(f"{label}: {said}" + (": " + "; ".join(problems) if problems else ""))
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"under {DEEP_HZ} Hz: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += [f"FAIL under {DEEP_HZ} Hz: " + f for f in failed]
    return lines, len(passed), not failed


# The rooms' echo beside the level set for it (reverb.c, echo_test.c). The
# late level names the whole loudness of the late field: noise must come back
# at that level from the speakers in front and from those behind, however long
# the decay time is. The echo behind is another than the one in front, so on
# two speakers, where it is folded in at 0.7071, both together are 1.8 dB
# louder than the front alone (one echo from both would be 4.6 dB louder). Six
# speakers give the front and the rear pair apart, and the sound itself on the
# centre speaker. And no part of the echo may be the sound over again: a copy
# that stands out some tens of milliseconds after a footstep or a shot is
# heard as a second one. A click must come back as many small returns, on
# every speaker, none of which stands out from those around it.
ECHO_DECAYS_MS = (300, 1000, 1500, 3000, 6000)
ECHO_LEVEL_DB = 0.4         # the most the echo may be off its level (left and right are up to 0.35 dB apart from it)
ECHO_FOLDED_DB = (1.4, 2.2) # both together over the front alone, on two speakers
ECHO_RUMBLE_DB = 4.0        # the most a rumble under 35 Hz may come back over its level, after three seconds' decay
ECHO_COPY_PART = 0.05       # the most of a speaker's whole echo that one frame of a click's may have
ECHO_STANDS_OUT_DB = 6.0    # the most its loudest millisecond may be over the mean of the ten on each side
ECHO_FIRST_MS = 20          # the late field is dense from its start: in its first 20 ms
ECHO_RETURNS = 150          # at least so many frames have a return within 20 dB of the biggest


def echo_power(words, channels, speakers):
    """The mean power of SPEAKERS from the second second on, when the room is full."""
    first = 96000 * channels
    return sum(sum(v * v for v in words[first + c::channels]) for c in speakers) / len(speakers) / (len(words) / channels - 96000)


def echo_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "echo"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "echo_test.c", "echo_", log)
        renamed = link_objects([test], nm, log)
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", OUT / "echo_test",
                    renamed[test]] + [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}

        def echo(channels, kind, decay_ms):
            wave = out / f"{kind}{decay_ms}-{channels}.wav"
            result = capture("echo_test", [kind, str(decay_ms)], out,
                             dict(base, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=str(channels)), log)
            words = array.array("h", wave.read_bytes()[68 if channels == 6 else 44:] if wave.exists() else b"")
            wave.unlink(missing_ok=True)
            found = re.search(r"^ECHO (\d+) (\d+) (\d+)$", result.stdout, re.M)
            if not found or len(words) != int(found[1]) * channels:
                raise RuntimeError(f"echo_test {kind} {decay_ms}: {len(words)} words; {result.stdout[-500:]}")
            return words, {"early": int(found[2]), "late": int(found[3])}

        def check(label, problems):
            (failed if problems else passed).append(label + (": " + "; ".join(problems) if problems else ""))

        def decibels(power, beside):
            return 10 * math.log10(power / beside)

        for decay_ms in ECHO_DECAYS_MS:
            six, _ = echo(6, "noise", decay_ms)
            two, _ = echo(2, "noise", decay_ms)
            given, front, rear = (echo_power(six, 6, speakers) for speakers in ((2,), (0, 1), (4, 5)))
            levels = {"in front": decibels(front, given), "behind": decibels(rear, given)}
            folded = decibels(echo_power(two, 2, (0, 1)), front)
            problems = [f"{where} it is {level:+.2f} dB off its level" for where, level in levels.items()
                        if abs(level) > ECHO_LEVEL_DB]
            if not ECHO_FOLDED_DB[0] <= folded <= ECHO_FOLDED_DB[1]:
                problems.append(f"not {ECHO_FOLDED_DB[0]} to {ECHO_FOLDED_DB[1]} dB")
            check(f"a decay of {decay_ms / 1000:g} s: noise comes back at {levels['in front']:+.2f} dB of the level set "
                  f"in front and {levels['behind']:+.2f} behind, both on two speakers {folded:+.2f} dB over the front "
                  f"alone", problems)
        six, _ = echo(6, "rumble", 3000)
        level = decibels(echo_power(six, 6, (0, 1)), echo_power(six, 6, (2,)))
        check(f"a decay of 3 s: a rumble under 35 Hz comes back at {level:+.2f} dB",
              [f"over {ECHO_RUMBLE_DB} dB"] if level > ECHO_RUMBLE_DB else [])
        for kind, name in (("early", "early reflections"), ("late", "late field")):
            words, delays = echo(6, kind, 1500)
            problems, worst = [], 0
            for c in (0, 1, 4, 5):
                heard = words[c::6]
                begin = next((i for i, v in enumerate(heard) if v), len(heard))
                # within the first tenth of the longest line's way: 5 ms
                if not delays[kind] <= begin <= delays[kind] + 240:
                    problems.append(f"speaker {c} begins at frame {begin}, not at {delays[kind]}")
                worst = max(worst, max(v * v for v in heard) / max(1, sum(v * v for v in heard)))
            check(f"a click's {name} hold no copy of it: the biggest single return has {100 * worst:.1f}% of a speaker's "
                  "echo", problems + ([f"over {100 * ECHO_COPY_PART:g}%"] if worst > ECHO_COPY_PART else []))
        heard = [words[c::6] for c in (0, 1, 4, 5)]
        loud = [sum(v * v for one in heard for v in one[i:i + 48]) for i in range(delays["late"], len(heard[0]) - 48, 48)]
        most = max(range(len(loud)), key=loud.__getitem__)
        around = [loud[i] for i in range(max(0, most - 10), min(len(loud), most + 11)) if i != most]
        over = decibels(loud[most], sum(around) / len(around))
        first = [[abs(v) for v in one[delays["late"]:delays["late"] + ECHO_FIRST_MS * 48]] for one in heard]
        returns = min(sum(v > max(one) / 10 for v in one) for one in first)
        likeness = max(abs(sum(map(operator.mul, a, b))) / math.sqrt(sum(v * v for v in a) * sum(v * v for v in b))
                       for i, a in enumerate(heard) for b in heard[:i])
        check(f"a click's late field is dense from its start: its loudest millisecond is {over:+.1f} dB over those around "
              f"it, {returns} frames of its first {ECHO_FIRST_MS} ms have a return, and no two speakers have the same echo "
              f"(likeness {likeness:.2f} at most)",
              [w for w, bad in ((f"over {ECHO_STANDS_OUT_DB} dB", over > ECHO_STANDS_OUT_DB),
                                (f"under {ECHO_RETURNS} returns", returns < ECHO_RETURNS),
                                ("too alike", likeness > .2)) if bad])
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"the rooms' echo: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL the rooms' echo: " + f for f in failed]
    return lines, len(passed), not failed


# The numbers the game gives the device (numbers_test.c plays one at a time over
# a known sound): what each stands for and what comes out. The values are the
# ones a campaign level and split screen games on several maps asked for, their
# ends and some between. The device plays 48,000 frames a second, and a pitch is
# 4,096 steps an octave from there, whatever the sound's own rate; every level is
# in hundredths of a decibel, silent from -6,400 on; a highs' level holds at
# 5,000 Hz. The low-pass is the loop of two integrators (filter.c), here as the
# answer of its equation to a tone.
NUMBER_MS = 400
NUMBER_LEVEL_DB, NUMBER_PITCH_PART, NUMBER_TIME_MS, NUMBER_DECAY_PART = .1, .0005, .1, .08
NUMBER_PITCHES = ((22050, -4597), (32000, -2396)) + tuple((44100, p) for p in (-5176, -3910, -2207, -1180, -501, 0, 523, 1225, 2011))
NUMBER_LEVELS = (-14, -300, -600, -900, -1400, -2200, -3815, -5527, -6180, -6400)
NUMBER_CORNERS = (0, 0xffb4, 0xfec6, 0xf589, 0xe898, 0xd540)
NUMBER_HIGHS = (-18, -73, -141, -616, -889, -1200, -2634)
NUMBER_ROOM = (-1200, 0, 1490, 590, -10000, 7, 441, 11, 100, 100, 5000)


def tone_level(heard, hz, first=9600, count=9600):
    """The size and the phase of a tone of HZ in COUNT frames of HEARD from FIRST on, as a complex number."""
    turn = 2 * math.pi * hz / 48000
    total = sum(v * (1 - math.cos(2 * math.pi * i / count)) * complex(math.cos(turn * i), -math.sin(turn * i))
                for i, v in enumerate(heard[first:first + count]))
    return 2 * total / count


def decay_time(heard, hz):
    """The seconds in which the tones about HZ (130 Hz to each side) lose 60 dB: the slope of their energy in steps of
    50 ms from 100 ms on, as far as 25 dB down."""
    turn = [complex(math.cos(2 * math.pi * hz * i / 48000), -math.sin(2 * math.pi * hz * i / 48000)) for i in range(160)]
    parts = [abs(sum(map(operator.mul, heard[i:i + 160], turn))) ** 2 for i in range(4800, len(heard) - 159, 160)]
    steps = [sum(parts[i:i + 15]) for i in range(0, len(parts) - 14, 15)]
    levels = [10 * math.log10(step) for step in steps[:next((i for i, step in enumerate(steps) if step < steps[0] / 316),
                                                           len(steps))]]
    middle, mean = (len(levels) - 1) / 2, sum(levels) / len(levels)
    slope = sum((i - middle) * level for i, level in enumerate(levels)) / sum((i - middle) ** 2 for i in range(len(levels)))
    return -60 * .05 / slope if len(levels) > 2 else 0


def loop_level(word, inverse, hz):
    """What the low-pass of these two numbers makes of a tone of HZ, in decibels."""
    step, z = 2 ** ((word - 65536 if word & 0x8000 else word) / 4096), complex(math.cos(2 * math.pi * hz / 48000),
                                                                             -math.sin(2 * math.pi * hz / 48000))
    return 20 * math.log10(abs(step * step / (1 - (2 - step * inverse - step * step) * z + (1 - step * inverse) * z * z)))


def numbers_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "numbers"
    passed, failed = [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "numbers_test.c", "numbers_", log)
        renamed = link_objects([test], nm, log)
        run(LINK + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", OUT / "numbers_test",
                    renamed[test]] + [objects[o] for o in device_objects] + ["-lpthread", "-lm", "-ldl"], log)
        base = {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}

        def heard(what, rate, hz, *numbers, ms=NUMBER_MS):
            wave = out / "heard.wav"
            capture("numbers_test", [what, str(rate), repr(hz), str(ms), *map(str, numbers)], out,
                    dict(base, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS="2"), log)
            words = array.array("h", wave.read_bytes()[44:])
            wave.unlink()
            return words[0::2]

        def decibels(level, beside):
            return 20 * math.log10(max(abs(level), 1e-9) / abs(beside))

        def check(name, unit, most, rows):
            """ROWS: what was given, what it stands for and what came out."""
            wrong = [f"{given}: {got:.4g} {unit}, not {wanted:.4g}" for given, wanted, got in rows
                     if not abs(got - wanted) <= (most * abs(wanted) if unit in ("Hz", "s") else most)]
            worst = max(abs(got - wanted) / (abs(wanted) if unit in ("Hz", "s") else 1) for _, wanted, got in rows)
            told = f"{100 * worst:.2g}%" if unit in ("Hz", "s") else f"{worst:.2g} {unit}"
            (failed if wrong else passed).append(f"{name} ({len(rows)} values, {rows[0][0]} to {rows[-1][0]}): "
                                                 f"within {told}" + "".join("; " + w for w in wrong))
            log.write(f"NUMBERS {name}\n" + "".join(f"  {given}: wanted {wanted:.6g} {unit}, got {got:.6g}\n"
                                                    for given, wanted, got in rows))

        rows = []
        for rate, pitch in NUMBER_PITCHES:
            wanted = 1000 / rate * 48000 * 2 ** (pitch / 4096)
            words = heard("pitch", rate, 1000., pitch)
            a, b = (tone_level(words, wanted, first, 4800) for first in (4800, 9600))
            turned = (cmath.phase(b / a) - 2 * math.pi * wanted / 10 + math.pi) % (2 * math.pi) - math.pi
            rows.append((pitch, wanted, wanted + turned / (2 * math.pi) * 10))
        check("a stream's pitch", "Hz", NUMBER_PITCH_PART, rows)

        rows = []
        for delta, depth in ((8, 25), (4, 25)):
            # the wave's top, a quarter of a turn in, where the pitch stands still for a while
            quarter = 65536 // delta // 4 * 32
            words = heard("vibrato", 48000, 1000., 0, delta, depth, ms=quarter // 48 + 300)
            wanted = 1000 * 2 ** (depth / 128)
            a, b = (tone_level(words, wanted, first, 4800) for first in (quarter - 4800, quarter))
            turned = (cmath.phase(b / a) - 2 * math.pi * wanted / 10 + math.pi) % (2 * math.pi) - math.pi
            rows.append((f"{depth} at {delta}", wanted, wanted + turned / (2 * math.pi) * 10))
        check("an oscillator's highest pitch, a quarter of its turn in", "Hz", NUMBER_PITCH_PART, rows)

        whole = tone_level(heard("volume", 48000, 1000., 0), 1000)
        check("full level", "dB", NUMBER_LEVEL_DB, [(0, 0, decibels(whole, 8000))])
        for what, name, more, lost in (("volume", "a stream's volume", (), 0), ("bus", "a buffer's volume", (), 0),
                                       ("send", "a send to one side", (6,), 0),
                                       ("send", "a send to the centre, on two speakers", (2,), 10 * math.log10(.5))):
            rows, silent = [], None
            for level in NUMBER_LEVELS:
                words = heard(what, 48000, 1000., *more, level)
                if level > -6400:
                    rows.append((level, level / 100 + lost, decibels(tone_level(words, 1000), whole)))
                else:
                    silent = any(words)
            check(name, "dB", NUMBER_LEVEL_DB, rows)
            if silent:
                failed.append(f"{name}: -6400 is heard")

        rows = []
        for hz in (500, 4000, 12000, 18000):
            open_level = tone_level(heard("volume", 48000, float(hz), 0), hz)
            for word in NUMBER_CORNERS:
                wanted = loop_level(word, 1, hz)
                rows.append((f"{word:#x} at {hz} Hz", wanted, decibels(tone_level(heard("filter", 48000, float(hz), 1, 0, word, 0x8000), hz), open_level)))
        check("a stream's low-pass", "dB", NUMBER_LEVEL_DB, rows)
        words, plain = (heard(what, 48000, 0., *more) for what, more in (("bus_filter", (1, 0, 0, 0x8000)), ("bus", (0,))))
        (passed if words == plain else failed).append("a buffer's low-pass at its end leaves every sample as it is")
        words, plain = (heard(what, 48000, 1000., *more) for what, more in (("filter", (3, 0, 0xe742, 0)), ("volume", (0,))))
        (passed if words == plain else failed).append("a stream's parametric filter at 0 dB leaves every sample as it is")

        nothing = (0, 0, 0, 0, 0, 0, 250)
        for name, place, low in (("a blocked source's highs", 4, 0), ("a source's highs through a wall", 5, .25)):
            rows = []
            for hz in (5000, 100):
                open_level = tone_level(heard("source", 48000, float(hz), *nothing), hz)
                for level in NUMBER_HIGHS:
                    given = list(nothing)
                    given[place] = level
                    got = decibels(tone_level(heard("source", 48000, float(hz), *given), hz), open_level)
                    if hz == 5000:
                        rows.append((level, level / 100, got))
                    elif level >= -889:
                        rows.append((f"{level} at {hz} Hz", low * level / 100, got))
            check(name, "dB", NUMBER_LEVEL_DB, rows)

        # two runs of one room that differ in one number: what they give back differs by that number alone
        at_level = tone_level(heard("room", 48000, 5000., *NUMBER_ROOM, ms=1000), 5000, 36000)
        for name, place in (("a room's level", 0), ("a room's highs", 1), ("a room's late level", 6)):
            rows = []
            for less in (-100, -300, -698, -1200, -3300 if place == 1 else -2500):
                given = list(NUMBER_ROOM)
                given[place] += less
                rows.append((less, less / 100, decibels(tone_level(heard("room", 48000, 5000., *given, ms=1000), 5000, 36000),
                                                        at_level)))
            check(name, "dB", NUMBER_LEVEL_DB if name != "a room's highs" else .2, rows)
        for name, place, other in (("a room's first reflection", 5, 7), ("a room's late field", 7, 5)):
            rows = []
            for ms in (7, 11, 30, 100, 300):
                given = [0, 0, 1490, 1000, *((0, ms, -10000, 0) if place == 5 else (-10000, 0, 0, ms)), 0, 100, 5000]
                words = heard("room", 48000, 0., *given, ms=ms + 60)
                rows.append((ms, ms, next((i for i, v in enumerate(words) if v), len(words)) / 48))
            check(name, "ms", NUMBER_TIME_MS, rows)
        rows = []
        for decay, ratio in ((1000, 830), (1490, 590), (3000, 690), (4240, 330), (5240, 330)):
            reference = 6000 if decay > 5000 else 5000
            given = [0, 0, decay, ratio, -10000, 0, 1000, 0, 100, 100, reference]
            words = heard("room", 48000, 0., *given, ms=1200)
            for hz in (0, reference):
                wanted = decay / 1000 * (ratio / 1000 if hz else 1)
                rows.append((f"{decay} ms, highs {ratio / 1000:g} of it, at {hz} Hz", wanted, decay_time(words, hz)))
        check("a room's decay time", "s", NUMBER_DECAY_PART, rows)

        rows = []
        for release in (9, 23):
            words = heard("envelope", 48000, 1000., 0, release, 100, ms=600)
            last = max(i for i, v in enumerate(words) if v)
            rows.append((release, 100 + release * 512 / 48, (last + 1) / 48))
        check("an envelope's release, from the flush at 100 ms to silence", "ms", 1, rows)
    except (OSError, RuntimeError, ValueError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"the game's numbers: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed)})"]
    lines += ["FAIL the game's numbers: " + f for f in failed]
    return lines, len(passed), not failed


# ---- The game's music (music.c, with music_linux.c or music_windows.c and
# the decoder object of decoder.c): containers made here, read through the
# object as the game's music codec asks it (music_test.c), and decoded by a
# stand-in of the host's decoder (music_test_library.c) whose sound is known
# pair for pair, a block late, as a real decoder's is. With no decoder on
# the host, a refused form or no output playing, the piece must last as long
# in silence (the length its header gives), or the game's next piece would
# come too soon. No check needs a
# decoder on this machine, and no file of the game is read.
MUSIC_FILES = ("music.c", "music_linux.c", "music_windows.c", "decoder.c")
MUSIC_BLOCK, MUSIC_RATE, MUSIC_BLOCK_PAIRS = 743, 16000, 2048
MUSIC_SETTINGS = bytes.fromhex("00880000170000000000")
MUSIC_SILENT_PAIRS = MUSIC_BLOCK * 44100 // MUSIC_RATE
MUSIC_LASTS_MS, MUSIC_BEFORE_MS = 1857, 1579 # a length its header gives, and the time it counts before the start
MUSIC_NAMES = {name: bytes.fromhex(text) for name, text in {
    "container": "3026b2758e66cf11a6d900aa0062ce6c", "file": "a1dcab8c47a9cf118ee400c00c205365",
    "stream": "9107dcb7b7a9cf118ee600c00c205365", "audio": "409e69f84d5bcf11a8fd00805f5c442b",
    "spread": "50cdc3bf8f61cf118bb200aa00b4e220", "data": "3626b2758e66cf11a6d900aa0062ce6c",
    "other": "00112233445566778899aabbccddeeff"}.items()}


def music_block(number, refused=False):
    return struct.pack("<IB", number, 255 if refused else 0) + bytes((number * 7 + i) & 255 for i in range(MUSIC_BLOCK - 5))


def music_packets(blocks, layout, size):
    """The packets of blocks: one a packet ("whole"), three a packet
    ("several"), each block in three parts, two parts a packet ("parts"),
    or packets of another stream between ("streams")."""
    parts = []
    for number, block in enumerate(blocks):
        cuts = [0, 300, 500, len(block)] if layout == "parts" else [0, len(block)]
        parts += [(1, number, len(block), a, block[a:b]) for a, b in zip(cuts, cuts[1:])]
        if layout == "streams":
            parts.append((2, number, 40, 0, bytes(40)))
    group = {"whole": 0, "streams": 0, "several": 3, "parts": 2}[layout]
    packets = []
    for i in range(0, len(parts), group or 1):
        def payload(part, counted):
            stream, number, whole, at, data = part
            return struct.pack("<BBIBII", stream | 0x80, number & 255, at, 8, whole, 0) + \
                (struct.pack("<H", len(data)) if counted else b"") + data
        body = b"".join(payload(part, bool(group)) for part in parts[i:i + (group or 1)])
        if group:
            body = bytes([len(parts[i:i + group]) | 0x80]) + body
        # the padding's length in two bytes
        head = bytes([0x82, 0, 0, 0x10 | bool(group), 0x5d])
        padding = size - len(head) - 2 - 6 - len(body)
        packets.append(head + struct.pack("<HIH", padding, i * 46, 46) + body + bytes(padding))
    return b"".join(packets)


def music_file(blocks, layout="whole", channels=2, rate=44100, span=1, kind=0x161, lasts=0):
    size = {"whole": 790, "several": 2400, "parts": 620, "streams": 790}[layout]
    packets = music_packets(blocks, layout, size)
    wave = struct.pack("<HHIIHHH", kind, channels, rate, MUSIC_RATE, MUSIC_BLOCK, 16, 10) + MUSIC_SETTINGS
    spread = struct.pack("<BHHHB", span, MUSIC_BLOCK, MUSIC_BLOCK, 1, 0)

    def piece(name, body):
        return MUSIC_NAMES[name] + struct.pack("<Q", 24 + len(body)) + body
    objects = [piece("file", bytes(16) + struct.pack("<QQQQQQIIII", 0, 0, len(packets) // size,
                                                     (lasts + MUSIC_BEFORE_MS) * 10000 if lasts else 0, 0,
                                                     MUSIC_BEFORE_MS if lasts else 0, 2, size, size, MUSIC_RATE * 8)),
               piece("other", bytes(33)),
               piece("stream", MUSIC_NAMES["audio"] + MUSIC_NAMES["spread"] +
                     struct.pack("<QIIHI", 0, len(wave), len(spread), 1, 0) + wave + spread)]
    body = b"".join(objects)
    header = MUSIC_NAMES["container"] + struct.pack("<QIBB", 30 + len(body), len(objects), 1, 2) + body
    return header + MUSIC_NAMES["data"] + struct.pack("<Q", 50 + len(packets)) + bytes(16) + \
        struct.pack("<QH", len(packets) // size, 0x101) + packets


def music_pairs(numbers, channels=2):
    """The stand-in's sound of blocks; None stands for a refused one, whose
    time passes in silence, before the sound of the block held then."""
    out, held = array.array("h"), None
    for number in list(numbers) + ["end"]:
        if number is None:
            out.extend([0, 0] * MUSIC_SILENT_PAIRS)
            continue
        if held is not None:
            for k in range(MUSIC_BLOCK_PAIRS):
                v = (held * MUSIC_BLOCK_PAIRS + k) % 30000 + 1
                out.extend((v, -v if channels == 2 else v))
        held = number
    return out.tobytes()


# What the one line says when the host cannot play the game's music: the
# packages, by name, that a player has to install (README.md, "The game's
# music", has where the names come from).
MUSIC_MISSING = {"linux": "libavcodec60:i386 on Ubuntu 24.04", "windows": "add the Media Feature Pack in Settings"}


def music_library_cases(folder, whole):
    """The Linux decoder's file found by its own name, as on a player's
    system: the stand-in under those names in folders of their own, which
    the loader looks in before the system's. (Cases as music_cases's.)"""
    _, _, _, sound, opened, _ = whole
    silent = bytes(4 * (MUSIC_LASTS_MS * 44100 // 1000))

    def files(name, *versions):
        place = folder / name
        place.mkdir()
        for version in versions:
            shutil.copy(OUT / "stand_in_music.so", place / f"libavcodec.so.{version}")
        return {"HALO2_PORT_SOUND_MUSIC_LIBRARY": None, "LD_LIBRARY_PATH": str(place)}
    every = ("63", "62", "61", "60", "59", "58", "58.134")
    cases = [(f"version {version} alone has the decoder", whole[1],
              dict(files(f"only-{version}", *every), MUSIC_STAND_IN_ONLY=f".so.{version}"), sound, opened, None)
             for version in every]
    cases.append(("no version has the decoder", whole[1], dict(files("none", *every), MUSIC_STAND_IN_ONLY="none"),
                  silent, None, "libavcodec-freeworld.i686 from RPM Fusion"))
    return cases


def music_cases(system):
    """(name, container, settings, expected sound, decoders opened, lines said)."""
    blocks = [music_block(n) for n in range(40)]
    sound = music_pairs(range(40))
    silent = bytes(4 * (MUSIC_LASTS_MS * 44100 // 1000))
    whole = music_file(blocks, lasts=MUSIC_LASTS_MS)
    opened = f"open 2 44100 {MUSIC_RATE} {MUSIC_BLOCK} {MUSIC_SETTINGS.hex()}"
    mono = opened.replace("open 2", "open 1")
    refused = [music_block(n, n == 7) for n in range(40)]
    left_out = "sound: music: a piece in a form the port does not read, left out"
    cases = [("one block a packet, as the game's own", whole, {}, sound, opened, None),
             ("three blocks a packet", music_file(blocks, "several"), {}, sound, opened, None),
             ("blocks in three parts over packets", music_file(blocks, "parts"), {}, sound, opened, None),
             ("another stream's packets between", music_file(blocks, "streams"), {}, sound, opened, None),
             ("one channel", music_file(blocks, channels=1), {}, music_pairs(range(40), 1), mono, None),
             ("cut short in its 12th packet", whole[:len(whole) - 28 * 790 - 100], {}, music_pairs(range(11)), opened,
              None),
             ("a block the decoder refuses", music_file(refused), {},
              music_pairs([None if n == 7 else n for n in range(40)]), opened, None),
             ("no output playing", whole, {"MUSIC_TEST_NO_OUTPUT": "1"}, silent, None, None),
             ("no output playing, a header without the length", music_file(blocks), {"MUSIC_TEST_NO_OUTPUT": "1"},
              bytes(4 * MUSIC_SILENT_PAIRS * 40), None, None),
             ("no decoder on the host", whole, {"HALO2_PORT_SOUND_MUSIC_LIBRARY": "no_such_music_library"}, silent, None,
              MUSIC_MISSING[system]),
             ("a decoder that takes no piece", whole, {"MUSIC_STAND_IN_REFUSE": "1"}, silent, None,
              "does not take the game's music, the music is silent"),
             ("another rate", music_file(blocks, rate=32000), {}, b"", None, left_out),
             ("another kind", music_file(blocks, kind=0x162), {}, b"", None, left_out),
             ("blocks spread over packets", music_file(blocks, span=4), {}, b"", None, left_out),
             ("a header cut short", whole[:200], {}, b"", None, left_out),
             # the callback gives less than was asked for, so the first read is the last, filled up
             ("no container: silence, as before", bytes(range(256)) * 300, {}, bytes(65536), None, None)]
    return cases


def music_run(command, out, name, data, env, wine, request):
    source, sound, calls = (out / (name + end) for end in (".in", ".pcm", ".calls"))
    source.write_bytes(data)
    at = "Z:" if wine else ""
    p = subprocess.run([str(c) for c in command] + [at + str(source), at + str(sound), str(request)], cwd=out,
                       env=dict(env, MUSIC_STAND_IN_RECORD=at + str(calls)), capture_output=True, text=True,
                       errors="replace", timeout=60)
    got = sound.read_bytes() if sound.exists() else b""
    lines = calls.read_text().splitlines() if calls.exists() else []
    for path in (source, sound, calls):
        path.unlink(missing_ok=True)
    return p, got, lines


def music_problems(p, got, lines, expected, opened, said):
    problems = []
    if p.returncode or "DONE" not in p.stdout.splitlines():
        problems.append(f"stopped with exit {p.returncode}: {(p.stdout + p.stderr)[-300:]}")
    if got != expected:
        at = next((i for i, (a, b) in enumerate(zip(got, expected)) if a != b), min(len(got), len(expected)))
        problems.append(f"{len(got) // 4} pairs of {len(expected) // 4}, the first wrong one {at // 4}")
    if lines != ([opened, "close"] if opened else []):
        problems.append(f"the decoder was asked {lines[:3]}")
    messages = [l for l in p.stderr.splitlines() if l.startswith("sound:")]
    if len(messages) != bool(said) or (said and said not in messages[0]):
        problems.append(f"said {messages[:2]}")
    return problems


def music_checks(host, nm, objects, device_objects, env, log):
    """Report lines, the number of checks passed, and whether all passed."""
    out = OUT / "music"
    passed, failed, notes = [], [], []
    try:
        if out.exists():
            shutil.rmtree(out)
        out.mkdir(parents=True)
        test = compile_one(host, SOUND / "music_test.c", "music_", log)
        renamed = link_objects([test], nm, log)
        binary = OUT / "music_test"
        run(LINK + ["-o", binary, renamed[test]] +
            [objects[o] for o in device_objects if o.name in ("sound_music.o", "sound_music_linux.o", "sound_decoder.o")] +
            ["-lpthread", "-lm", "-ldl"], log)
        programs = [("linux", [binary], {k: v for k, v in env.items() if k not in OUTPUT_VARIABLES}, False)]
        exe, wine, why_not = windows_device_program(OUT / "music-windows", SOUND / "music_test.c", log, MUSIC_FILES)
        if exe:
            programs.append(("windows", [wine, exe], windows_device_env(env), True))
        else:
            notes.append("windows " + why_not)
        for system, command, base, under_wine in programs:
            folder = out if system == "linux" else OUT / "music-windows"
            cases = [(name, data, extra, sound, opened, said, 65536) for name, data, extra, sound, opened, said in
                     music_cases(system)]
            first = cases[0]
            if system == "linux":
                cases += [(f"samples of kind {kind}", first[1], {"MUSIC_STAND_IN_KIND": kind}, *first[3:])
                          for kind in ("1", "3", "6")]
                cases.append(("the older versions' channel setting", first[1], {"MUSIC_STAND_IN_OLDER": "1"}, *first[3:]))
                cases += [(*case, 65536) for case in music_library_cases(folder, first[:6])]
            cases.append(("asked for 1,000 bytes at a time", *first[1:6], 1000))

            def one(numbered_case):
                i, (_, data, extra, sound, opened, said, request) = numbered_case
                settings = {k: v for k, v in dict(base, **extra).items() if v is not None}
                p, got, lines = music_run(command, folder, f"piece{i}", data, settings, under_wine, request)
                return p, music_problems(p, got, lines, sound, opened, said)
            # four at a time: nothing here is timed, and each has files of its own
            with ThreadPoolExecutor(4) as pool:
                for (name, *_), (p, problems) in zip(cases, pool.map(one, enumerate(cases))):
                    log.write(f"$ music_test, {system}: {name}: exit {p.returncode}\n{p.stdout}{p.stderr}")
                    (failed if problems else passed).append(
                        f"{system}: {name}" + (": " + "; ".join(problems) if problems else ""))
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        failed.append(str(error)[-2000:])
    lines = [f"music: {len(passed)} of {len(passed) + len(failed)} passed ({'; '.join(passed + notes)})"]
    lines += ["FAIL music: " + f for f in failed]
    return lines, len(passed), not failed


def measure(args, log):
    header = prepare_header(args.platform)
    host = RUNTIME_CC[:-2] + ["-I" + str(OUT / "include"), "-I" + str(args.platform),
                              "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter"]
    game = GAME_CXX + ["-include", args.compat / "msvc.h", "-I" + str(args.compat),
                       "-I" + str(args.platform), "-I" + str(ROOT / "include")]
    nm = llvm_nm()
    callers = {s: compile_one(game, ROOT / "src" / (s + ".cpp"), "game_", log) for s in CALLERS}
    direct, virtual = inventory(header, nm, callers.values(), log)
    expected = set(direct) | virtual
    census = f"{len(direct)} named calls from {len(callers)} game objects and {len(virtual)} virtual methods"
    if args.baseline:
        return [census, f"Start: 0 of {len(expected)} sound calls checked"], True

    native = [compile_one(host, p, "sound_", log) for p in sorted(SOUND.glob("*.c"))
              if "_test" not in p.stem]
    defined = set().union(*(symbols(nm, obj, "--defined-only", log) for obj in native))
    exports = {n for n in defined if re.fullmatch(r"[_@]\w+@\d+", n)}
    unexpected = {n for n in defined - exports - {RESET_COUNTER} if not n.startswith("sound_")}
    if unexpected:
        raise RuntimeError("unexpected device exports: " + ", ".join(sorted(unexpected)))
    if exports != set(direct.values()) or RESET_COUNTER not in defined:
        raise RuntimeError("game and device symbols differ: " + ", ".join(sorted(exports ^ set(direct.values()))) +
                           ("; missing reset counter" if RESET_COUNTER not in defined else ""))

    families = FAMILIES[:FAMILIES.index(args.through) + 1]
    runtime = [compile_one(host, p, "runtime_", log) for p in sorted(args.runtime.glob("*.c"))
               if "_test" not in p.stem]
    if not runtime:
        raise RuntimeError("no runtime sources in " + str(args.runtime))
    runtime.append(compile_one(host, args.compat / "msvc_runtime.c", "compat_", log))
    observe = compile_one(host, SOUND / "observe_test.c", "inspect_", log)
    tests = {f: compile_one(game, SOUND / (f + "_test.cpp"), "test_", log) for f in families}
    support = []
    if "game" in families:
        support = [callers[n] for n in ("unknown_21e4b0", "unknown_21e330", "unknown_221490",
                                        "unknown_191270", "sound_stream_flush")]
        support.extend(game_support(game, name, log) for name in (*GAME_SUPPORT, "unknown_2ae170"))
    processing = []
    if "processing" in tests:
        processing = [obj for obj in support if obj != callers["unknown_21e330"]]
        processing += [compile_one(game, SOUND / "parameters_test.cpp", "test_", log),
                       compile_one(game, SOUND / "velocity_test.cpp", "test_", log),
                       game_support(game, "unknown_219880", log), game_support(game, "unknown_2197f0", log),
                       game_support(game, "sound_level_constants", log),
                       startup_constants(game, log)]
    objects = link_objects(list(dict.fromkeys([*native, *runtime, observe, *tests.values(), *support,
                                               *processing])), nm, log)
    report = [census, f"ABI: {len(exports)} named calls and the per-frame counter match the game objects"]
    passed, failed = set(), set()
    ok = True
    env = dict(os.environ, HALO2_PORT_ROOT=str(OUT / "host"), HALO2_PORT_GAMEPADS="0")
    for key in ("HALO2_PORT_SOUND_WAV", "HALO2_PORT_SOUND_OUTPUT", "SOUND_TEST_HIDE_PULSE") + OUTPUT_VARIABLES:
        env.pop(key, None)
    # the device looks for the host's music decoder as an output opens: every
    # run here finds the stand-in, so none loads (or misses) the machine's own
    env["HALO2_PORT_SOUND_MUSIC_LIBRARY"] = str(OUT / "stand_in_music.so")
    # what the device takes out under 10 Hz stays in: the exact checks read the
    # mix as it was before that, and deep_checks alone looks at the taking
    env["HALO2_PORT_SOUND_DEEP"] = "keep"
    run(STAND_IN_CC + ["-o", env["HALO2_PORT_SOUND_MUSIC_LIBRARY"], SOUND / "music_test_library.c"], log)
    fixture_checks = 0
    for family, test in tests.items():
        binary = OUT / (family + "_test")
        inputs = [test, observe, *native, *runtime]
        if family == "game":
            inputs += support
        elif family == "processing":
            inputs += processing
        wrap = ["-Wl,--wrap=?function_1915f0~~YIXXZ"] if family == "game" else []
        run(LINK + wrap + ["-Wl,--wrap=sound_now", "-Wl,--wrap=free", "-Wl,--wrap=dlopen", "-o", binary] +
            [objects[obj] for obj in inputs] + ["-lpthread", "-lm", "-ldl"], log)
        p = subprocess.run([binary], cwd=OUT, env=env, capture_output=True, text=True, timeout=15)
        log.write(p.stdout + p.stderr)
        group, group_failed = set(), set()
        done = False
        for line in p.stdout.splitlines():
            if line == "DONE":
                done = True
                continue
            fields = line.split(" ", 2)
            if len(fields) == 3 and fields[0] in ("PASS", "FAIL"):
                label = fields[1]
                if fields[0] == "FAIL":
                    failed.add(label)
                    group_failed.add(label)
                    report.append(line)
                elif label in expected:
                    group.add(label)
                elif not label.startswith("test."):
                    raise RuntimeError("unrecognized check: " + line)
        if not done or (p.returncode and not (p.returncode == 1 and group_failed)):
            ok = False
            report.append(f"{family}: stopped with exit {p.returncode}; see test.log")
        else:
            passed.update(group)
        checks = p.stdout.count('PASS ')
        fixture_checks += checks
        report.append(f"{family}: {len(group - failed)} distinct calls passing, {checks} checks passed")
    passed -= failed
    missing = sorted(expected - passed)
    if "mixer" in tests and ok and not failed:
        report.extend(output_checks(env, log))
        total = fixture_checks + len(mix_reference()) + 11
        lines, count, outputs_ok = host_output_checks(host, env, log)
        report.extend(lines)
        total += count
        ok = ok and outputs_ok
        lines, count, voice_ok = voice_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and voice_ok
        lines, count, clock_ok = clock_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and clock_ok
        lines, count, order_ok = order_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and order_ok
        lines, count, speakers_ok = speaker_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and speakers_ok
        lines, count, host_speakers_ok = host_speaker_checks(host, nm, objects, [*native, *runtime, observe], env,
                                                             log)
        report.extend(lines)
        total += count
        ok = ok and host_speakers_ok
        lines, count, positions_ok = positions_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and positions_ok
        lines, count, room_sends_ok = room_send_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and room_sends_ok
        lines, count, moving_ok = moving_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and moving_ok
        lines, count, levels_ok = level_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and levels_ok
        lines, count, guard_ok = guard_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and guard_ok
        lines, count, deep_ok = deep_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and deep_ok
        lines, count, echo_ok = echo_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and echo_ok
        lines, count, numbers_ok = numbers_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and numbers_ok
        lines, count, music_ok = music_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and music_ok
        lines, count, threads_ok = threads_checks(host, nm, objects, [*native, *runtime, observe], env, log)
        report.extend(lines)
        total += count
        ok = ok and threads_ok
        if "processing" in tests:
            count, frames = processing_checks(env, log)
            report.append(f"processing: {count} of {count} stereo spans match ({frames} frames)")
            report.append("processing output: 2 of 2 passed (silent default and byte-identical irregular pumps)")
            total += count + 2
        report.append(f"Total: {total} checks passed")
    report.append(f"End: {len(passed)} of {len(expected)} sound calls implemented and passing")
    if missing:
        report.append("without passing checks: " + ", ".join(missing))
    return report, ok and not failed and ("game" not in tests or not missing)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for folder in ("platform", "compat", "runtime"):
        parser.add_argument("--" + folder, type=Path, default=SOUND.parent / folder)
    parser.add_argument("--through", choices=FAMILIES, default=FAMILIES[-1])
    parser.add_argument("--baseline", action="store_true", help="count calls using only the game objects")
    parser.add_argument("--prepare", action="store_true", help="prepare the current platform header for a C build")
    args = parser.parse_args()
    test_settings.own(OUT / "host")
    for folder in ("platform", "compat", "runtime"):
        setattr(args, folder, getattr(args, folder).resolve())
    if args.prepare:
        prepare_header(args.platform)
        return 0
    for folder in ("obj", "link", "host"):
        (OUT / folder).mkdir(parents=True, exist_ok=True)
    with (OUT / "test.log").open("w") as log:
        try:
            report, ok = measure(args, log)
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            report, ok = [str(error)], False
    summary = "\n".join(report) + "\n"
    (OUT / "summary.txt").write_text(summary)
    print(summary, end="")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
