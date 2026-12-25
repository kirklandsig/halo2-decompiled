"""The bench of the sound test: it links a program with the device, runs it on the stand-ins of the hosts' libraries, and
reads what it played."""
import array
import functools
import itertools
import struct
import subprocess

from test_build import LINK, OUT, SOUND, STAND_IN_CC, compile_one, fresh_folder, link_objects, run
from test_runs import Started

# the settings that name another file for an output's library
LIBRARY_SETTING = {"alsa": "HALO2_PORT_SOUND_ALSA_LIBRARY", "pulse": "HALO2_PORT_SOUND_PULSE_LIBRARY",
                   "windows": "HALO2_PORT_SOUND_WINDOWS_LIBRARY"}
# the calls of the device that observe_test.c stands in front of: the clock, free and the loader
OBSERVED = ("sound_now", "free", "dlopen")
WAVE_HEADER_BYTES = {2: 44, 6: 68}


def wave_data(path, channels=2):
    """The frames of a wave file (bytes), its header and sizes checked"""
    data = path.read_bytes() if path.exists() else b""
    frame, start = 2 * channels, WAVE_HEADER_BYTES[channels]
    form = (1, channels, 48000, 48000 * frame, frame, 16)
    if channels == 6:       # the extended format, the mask of the six speakers and the identifier of plain samples
        form = (0xfffe, *form[1:], 22, 16, 0x3f, bytes.fromhex("0100000000001000800000aa00389b71"))
    header = (b"RIFF", len(data) - 8, b"WAVE", b"fmt ", start - 28, *form, b"data", len(data) - start)
    shape = "<4sI4s4sIHHIIHH" + ("HHI16s" if channels == 6 else "") + "4sI"
    if len(data) < start or (len(data) - start) % frame or struct.unpack_from(shape, data) != header:
        raise RuntimeError(f"{path.name} is no wave file of {channels} channels, or its sizes are wrong")
    return data[start:]


def wave_samples(path):
    """The frames of a stereo wave file as pairs"""
    return list(struct.iter_unpack("<hh", wave_data(path)))


def capture(program, args, directory, env, log):
    result = subprocess.run([OUT / program, *args], cwd=directory, env=env, capture_output=True,
                            text=True, timeout=15)
    log.write(result.stdout + result.stderr)
    if result.returncode or "DONE" not in result.stdout.splitlines():
        raise RuntimeError(f"{program} capture failed: " + (result.stderr or result.stdout)[-2000:])
    return result


class Recording:
    """A run into a wave file: the lines it printed, what it said beside them, and the file's samples"""

    def __init__(self, result, data, width):
        self.lines, self.said, self.width = result.stdout.splitlines(), result.stderr.strip(), width
        self.samples = array.array("h", data)

    def __len__(self):
        return len(self.samples) // self.width

    def frame(self, i):
        return tuple(self.samples[self.width * i:self.width * (i + 1)])

    def channel(self, c):
        return self.samples[c::self.width]


class Bench:
    """Programs of the test on Linux, linked with the device. WindowsBench (test_windows.py) has the same calls."""
    system = "linux"
    out = OUT
    outputs = ("alsa", "pulse")
    drive = ""              # what a program puts in front of this system's paths
    jobs = 4                # runs that go on at once where nothing is timed

    def __init__(self, host, nm, device, env, log):
        """HOST: the command for the port's C files. DEVICE: the objects by name, of the device, the runtime and
        observe_test.c"""
        self.host, self.nm, self.device, self.env, self.log = host, nm, device, env, log
        self.programs, self.numbers = {}, itertools.count(1)
        self.folder = fresh_folder(self.out / "runs")

    @functools.cached_property
    def stand_ins(self):
        """The settings that name the stand-ins of the hosts' libraries"""
        made = {}
        for kind in self.outputs:
            library = OUT / f"stand_in_{kind}.so"
            self.run(STAND_IN_CC + ["-o", library, SOUND / f"outputs_test_{kind}.c", "-lpthread"])
            made[LIBRARY_SETTING[kind]] = str(library)
        return made

    def run(self, command, **kwargs):
        return run(command, self.log, **kwargs)

    def compile(self, source):
        return compile_one(self.host, source, "test_", self.log)

    def link(self, program, objects, wrap):
        self.run(LINK + ["-Wl,--wrap=" + name for name in wrap] + ["-o", program, *objects, "-lpthread", "-lm", "-ldl"])

    def program(self, name, files=None, wrap=()):
        """Builds NAME.c with the whole device, or with FILES of it alone. WRAP: the calls that it stands in front of"""
        if name in self.programs:
            return
        driver = self.compile(SOUND / (name + ".c"))
        if files is None:
            objects, wrap = list(self.device.values()), OBSERVED + tuple(wrap)
        else:       # (a thread of the folder's asks the runtime for its alternate signal stack: this file of it)
            objects = [self.device["sound_" + file] for file in files] + [self.device["runtime_sse_fixup"]]
        self.link(OUT / name, [link_objects([driver], self.nm, self.log)[driver], *objects], wrap)
        self.programs[name] = OUT / name

    def settings(self, **own):
        """A run's settings: the stand-ins and the run's own, of which None takes one away"""
        every = {**self.env, **self.stand_ins, **own}
        return {name: value for name, value in every.items() if value is not None}

    def start(self, name, arguments, **settings):
        """Starts a program, which goes on while others are checked"""
        return Started([self.programs[name], *arguments], self.folder, f"{name}-{next(self.numbers)}", settings, self.settings,
                       self.log, self.drive)

    def record(self, name, arguments, channels=2, **settings):
        """Runs a program of the device on the test clock into a wave file"""
        wave = self.folder / (name + ".wav")
        wave.unlink(missing_ok=True)
        own = dict(settings, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=str(channels))
        result = capture(self.programs[name], map(str, arguments), self.folder, self.settings(**own), self.log)
        return Recording(result, wave_data(wave, channels), channels)
