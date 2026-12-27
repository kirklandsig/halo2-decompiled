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
WAVE_EXTENSION_BYTES = 22  # valid bits, speaker mask and PCM identifier
WAVE_OUTSIDE_FORMAT = 28   # RIFF and WAVE plus the fmt and data chunk headers


def c_source_names(folder=SOUND, omit=()):
    """List non-test C files in build order, omitting the requested names. Names exclude the .c suffix."""
    return [path.stem for path in sorted(folder.glob("*.c")) if "_test" not in path.stem and path.stem not in omit]


def linux_link_command(program, objects, wrap):
    """Build the Linux link command with the wrappers and objects in the caller's order."""
    wrappers = ["-Wl,--wrap=" + name for name in wrap]
    return LINK + wrappers + ["-o", program, *objects, "-lpthread", "-lm", "-ldl"]


def wave_data(path, channels=2):
    """The frames of a wave file (bytes), its header and sizes checked"""
    data = path.read_bytes() if path.exists() else b""
    frame, start = 2 * channels, WAVE_HEADER_BYTES[channels]
    form = (1, channels, 48000, 48000 * frame, frame, 16)
    if channels == 6:       # the extended format, the mask of the six speakers and the identifier of plain samples
        form = (0xfffe, *form[1:], WAVE_EXTENSION_BYTES, 16, 0x3f, bytes.fromhex("0100000000001000800000aa00389b71"))
    header = (b"RIFF", len(data) - 8, b"WAVE", b"fmt ", start - WAVE_OUTSIDE_FORMAT, *form, b"data", len(data) - start)
    shape = "<4sI4s4sIHHIIHH" + ("HHI16s" if channels == 6 else "") + "4sI"
    if len(data) < start or (len(data) - start) % frame or struct.unpack_from(shape, data) != header:
        raise RuntimeError(f"{path.name} is no wave file of {channels} channels, or its sizes are wrong")
    return data[start:]


def wave_samples(path):
    """The frames of a stereo wave file as pairs"""
    return list(struct.iter_unpack("<hh", wave_data(path)))


def capture(program, args, directory, env, log):
    """Run a program from OUT in DIRECTORY. Return its process result after checking for success and DONE."""
    result = subprocess.run([OUT / program, *args], cwd=directory, env=env, capture_output=True,
                            text=True, timeout=600)
    log.write(result.stdout + result.stderr)
    if result.returncode or "DONE" not in result.stdout.splitlines():
        raise RuntimeError(f"{program} capture failed: " + (result.stderr or result.stdout)[-2000:])
    return result


class Recording:
    """A run's stdout lines, stderr text and interleaved wave samples. Width is the channel count."""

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
    """Build and run Linux sound tests. WindowsBench in test_windows.py provides the same interface
    for program, settings and start."""
    system = "linux"
    out = OUT
    outputs = ("alsa", "pulse")
    drive = ""              # what a program puts in front of this system's paths
    jobs = 4                # runs that go on at once where nothing is timed

    def __init__(self, host, nm, device, env, log):
        """Set up the Linux test bench and clear the runs directory.
        HOST is the command for the port's C files. DEVICE holds the objects of the device, the runtime and
        observe_test.c by name."""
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
        self.run(linux_link_command(program, objects, wrap))

    def program(self, name, files=None, wrap=()):
        """Build NAME.c once. FILES selects device objects by stem. WRAP names calls to intercept.
        The full build also links the runtime and wraps the calls in OBSERVED.
        """
        if name in self.programs:
            return
        driver = self.compile(SOUND / (name + ".c"))
        if files is None:
            objects, wrap = list(self.device.values()), OBSERVED + tuple(wrap)
        else:
            # Device threads get their alternate signal stacks from runtime/sse_fixup.c.
            objects = [self.device["sound_" + file] for file in files] + [self.device["runtime_sse_fixup"]]
        self.link(OUT / name, [link_objects([driver], self.nm, self.log)[driver], *objects], wrap)
        self.programs[name] = OUT / name

    def settings(self, **own):
        """A run's settings: the stand-ins and the run's own, of which None takes one away"""
        every = {**self.env, **self.stand_ins, **own}
        return {name: value for name, value in every.items() if value is not None}

    def start(self, name, arguments, **settings):
        """Start a program in the background. Call finish() on the result to collect its output."""
        return Started([self.programs[name], *arguments], self.folder, f"{name}-{next(self.numbers)}",
                       settings, self.settings, self.log, self.drive)

    def record(self, name, arguments, channels=2, **settings):
        """Run the program with wave output and return a Recording. The program controls the test clock."""
        wave = self.folder / (name + ".wav")
        wave.unlink(missing_ok=True)
        own = dict(settings, HALO2_PORT_SOUND_WAV=str(wave), HALO2_PORT_SOUND_CHANNELS=str(channels))
        result = capture(self.programs[name], map(str, arguments), self.folder, self.settings(**own), self.log)
        return Recording(result, wave_data(wave, channels), channels)
