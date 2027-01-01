"""Build the Windows C compiler commands from those in port/probe.py and port/runtime/test.py.
NotMade is the exception that the steps of the Windows build raise to stop it (windows_files.py, windows_link.py)."""

from .commands import link_options_for_probe, with_host_fp


class NotMade(Exception):
    """Explain why the Windows build stopped. The summary starts with "windows link: " followed by how.
    port/winplay/image.py looks for "windows link: failed" to recognize a failed build."""

    def __init__(self, why, *lines, how="not made"):
        super().__init__(why)
        self.lines = ["windows link: %s: %s" % (how, why)] + ["  " + line for line in lines]


# clang can turn pow(2, x) into a call of exp2, which older Windows libraries lack. A crash report follows the
# frame pointers (port/runtime/crash_frames.h). Linux port C builds keep them with -mstackrealign.
WINDOWS_C_FLAGS = ["-fno-builtin-pow", "-fno-omit-frame-pointer"]


def windows_port_c_commands(args, probe, runtime, layer_object):
    """Return a dictionary of three C compiler commands with the requested floating-point options.
    "layer" is a whole command: it compiles the compiler layer's runtime, port/compat/msvc_runtime.c, into layer_object.
    The other two have no source or object yet. "runtime" is for the Windows runtime and start-up, "port" for the
    port's other C files. The parameter runtime is the port/runtime/test.py module."""
    layer = list(probe.windows_runtime_command(link_options_for_probe(args), layer_object))
    runtime_command = [flag for flag in runtime.WINDOWS_CC if not flag.startswith("-W")] + ["-w"]
    return {"layer": with_host_fp(layer, args.host_fp),
            "runtime": with_host_fp(runtime_command, args.host_fp) + WINDOWS_C_FLAGS,
            "port": with_host_fp(list(probe.WINDOWS_PORT_CC), args.host_fp) + WINDOWS_C_FLAGS}
