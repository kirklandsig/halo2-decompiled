"""Build the Windows sound tests and run them under Wine with its sound drivers disabled by default."""
import argparse
import itertools
from pathlib import Path
import subprocess

import probe            # port/probe.py: how the port builds for Windows
import test_settings
from test_bench import OBSERVED, c_source_names
from test_build import OUT, ROOT, WINDOWS_STAND_IN, WINDOWS_STAND_IN_EXPORTS, fresh_folder
from test_runs import NotRun, Started

NO_DRIVER = {"WINEDLLOVERRIDES": "winepulse.drv,winealsa.drv,wineoss.drv,winecoreaudio.drv=d",
             "PULSE_SERVER": "unix:/nonexistent/port-sound-test"}
LINUX_FILES = ("alsa", "pulse")


class WindowsBench:
    """Build and run the Windows sound tests under Wine. The parts of the test use this class like Bench in
    test_bench.py, which explains drive and jobs. The device links with the runtime's host layer
    and startup code. One DLL stands in for the system's sound libraries and music decoder.
    LINUX is the bench of the Linux programs, for a part that compares the two systems.
    Starting the bench clears the Windows build folder."""
    system = "windows"
    outputs = ("windows",)
    drive = "Z:"
    jobs = 4

    def __init__(self, log, linux):
        self.log, self.linux, self.programs, self.numbers = log, linux, {}, itertools.count(1)
        self.tools, dlls = probe.windows_tools(), probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
        if not self.tools or not dlls:
            raise NotRun("needs lld-link, llvm-readobj, llvm-dlltool and a folder of 32-bit Windows DLLs")
        self.wine, self.no_wine = probe.wine_ready()
        self.folder = fresh_folder(OUT / "windows")
        self.host_layer = [self.compile("port/runtime/" + name, probe.WINDOWS_START_CC)
                           for name in probe.load_runtime_test().WINDOWS_HOST_LAYER]
        self.start_up = [self.compile(source, probe.WINDOWS_START_CC)
                         for source in (probe.WINDOWS_START, probe.WINDOWS_START_LIBRARY["msvcrt"])]
        self.libraries = [probe.windows_import_libraries(self.tools, dlls, self.folder, self.tool)["msvcrt"][0]]
        self.libraries += probe.windows_decorated_libraries(self.tools, dlls, self.folder, self.tool,
                                                            [*self.host_layer, *self.start_up])[0]
        stand_ins = [self.compile(f"port/sound/{name}.c") for name in ("outputs_test_wave", "music_test_windows")]
        self.build([self.tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO",
                    f"/OUT:{self.folder / WINDOWS_STAND_IN}"] +
                   ["/EXPORT:%s=%s" % pair for pair in sorted(WINDOWS_STAND_IN_EXPORTS.items())] +
                   stand_ins + self.host_layer + self.libraries)

    # the port's own command for a sound file on Windows, over the runtime's stand-in headers
    port_cc = [word for word in probe.WINDOWS_PORT_CC if word != "-w"] + [
        "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-I" + probe.WINDOWS_HOST_HEADERS]

    def tool(self, command):
        p = subprocess.run([str(word) for word in command], cwd=ROOT, capture_output=True, text=True, errors="replace",
                           timeout=120)
        self.log.write("$ " + " ".join(map(str, command)) + "\n" + p.stderr)
        return p

    def build(self, command):
        """Run the compiler or linker. Treat a nonzero exit or any nonblank stderr output as an error."""
        p = self.tool(command)
        if p.returncode or p.stderr.strip():
            raise RuntimeError(" ".join(map(str, command[:1] + command[-3:])) + ": " + (p.stdout + p.stderr)[-3000:])

    def compile(self, source, command=None):
        made = self.folder / (Path(source).stem + ".obj")
        if not made.exists():
            self.build((command or self.port_cc) + ["-c", source, "-o", made])
        return made

    def program(self, name, files=None, wrap=()):
        """Link NAME.c with all device sources or just those named in FILES, excluding Linux outputs.
        The full build also links observe_test.c and wraps the calls in OBSERVED, apart from the Linux loader's.
        WRAP names further calls to intercept. Build even if Wine is unavailable, then report NotRun."""
        if name not in self.programs:
            if files is None:
                files = [*c_source_names(), "observe_test"]
                wrap = [*(call for call in OBSERVED if call != "dlopen"), *wrap]
            objects = [self.compile(f"port/sound/{file}.c") for file in [*files, name] if file not in LINUX_FILES]
            made = self.folder / (name + ".exe")
            self.build([self.tools["lld"]] + probe.WINDOWS_LINK_FLAGS +
                       [f"/ENTRY:{probe.WINDOWS_ENTRY}", f"/OUT:{made}"] +
                       ["/WRAP:" + call for call in wrap] +
                       objects + self.host_layer + self.start_up + self.libraries)
            self.programs[name] = made
        if not self.wine:
            raise NotRun("built, but " + self.no_wine)

    def settings(self, **own):
        """Return the test environment with the stand-ins selected. OWN overrides settings or removes them with None."""
        every = {**test_settings.fresh(windows=True), **NO_DRIVER, "WINEDEBUG": "-all", "LC_ALL": "C",
                 "HALO2_PORT_GAMEPADS": "0", "HALO2_PORT_SOUND_OUTPUT": "windows",
                 "HALO2_PORT_SOUND_WINDOWS_LIBRARY": WINDOWS_STAND_IN,
                 "HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY": WINDOWS_STAND_IN,
                 "HALO2_PORT_SOUND_MUSIC_LIBRARY": WINDOWS_STAND_IN, "ALSA_CONFIG_PATH": None, **own}
        return {name: value for name, value in every.items() if value is not None}

    def start(self, name, arguments, **settings):
        """Start a program in the background. Call finish() on the result to collect its output."""
        return Started([self.wine, self.programs[name], *arguments], self.folder,
                       f"{name}-{next(self.numbers)}", settings, self.settings, self.log, self.drive)
