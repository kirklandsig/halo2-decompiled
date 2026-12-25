"""How the Windows program's files are compiled and linked: the commands of port/probe.py and port/runtime/test.py, which own
them."""

from .commands import probe_settings, with_host_fp


class NotMade(Exception):
    """Why a Windows program cannot be made: the summary's words, and more lines. how: what the summary's line begins with
    (port/winplay/run.py knows a file that does not compile by it)."""

    def __init__(self, why, *lines, how="not made"):
        super().__init__(why)
        self.lines = ["windows link: %s: %s" % (how, why)] + ["  " + line for line in lines]


# clang makes pow(2, x) a call of exp2 wherever it can see the 2, and msvcrt.dll has no exp2
WINDOWS_C_LIBRARY_FLAGS = ["-fno-builtin-pow"]


def windows_port_c_commands(args, probe, runtime, layer_object):
    """The commands for the port's own C files, each with the port's floating point (with_host_fp): {"layer": the compiler
    layer's, whole, with its source and layer_object; "runtime": the runtime's Windows files' and the start-up's; "port":
    every other's}. runtime: port/runtime/test.py."""
    layer = list(probe.windows_runtime_command(probe_settings(args, probe), layer_object))
    own = [flag for flag in runtime.WINDOWS_CC if not flag.startswith("-W")] + ["-w"]
    return {"layer": with_host_fp(layer, args.host_fp),
            "runtime": with_host_fp(own, args.host_fp) + WINDOWS_C_LIBRARY_FLAGS,
            "port": with_host_fp(list(probe.WINDOWS_PORT_CC), args.host_fp) + WINDOWS_C_LIBRARY_FLAGS}
