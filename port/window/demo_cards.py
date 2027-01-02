"""Find which graphics device the game tries first and explain which drivers the player may need.
Start with print_cards for --cards or graphics_said for the message before a run.

The game needs a 32-bit Vulkan driver to use a graphics card. A 32-bit program
(host/vulkan_devices.c) lists the devices the Vulkan loader reports. The installation
advice also checks the host's cards and looks for drivers with only a 64-bit library.
See docs/demo.md, "Which graphics card draws"."""

import json
import os
import pathlib
import subprocess

from demo_library import ELF_32_X86, ELF_64_X86, LIBRARY_DIRS, elf_kind, loader_cache

ROOT = pathlib.Path(__file__).resolve().parents[2]
# Build the device probe for the same 32-bit target as the game.
# CARD_SECONDS limits the probe's run while it loads the host's drivers.
CARD_SOURCES = ("port/window/host/vulkan_devices.c", "port/graphics/vulkan_api.h")
CARD_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-msse2", "-mfpmath=sse", "-w"]
CARD_FOLDER = ROOT / "build" / "port" / "window-check"
CARD_SECONDS = 30
# names a device by a part of its name (port/graphics/graphics_vulkan.c)
CARD_SETTING = "HALO2_PORT_VULKAN_DEVICE"
# the kinds of device, by Vulkan's numbers
CARD_PACKAGE, CARD_DISCRETE, CARD_SOFTWARE = 1, 2, 4
CARD_KINDS = {CARD_PACKAGE: "a graphics card in the processor's package", CARD_DISCRETE: "a graphics card",
              3: "a virtual machine's graphics card", CARD_SOFTWARE: "a software driver: the processor draws"}
# the order in which the graphics device takes them, the highest first (port_vk_choose in port/graphics/graphics_vulkan.c),
# and the place of every kind not named here
CARD_RANKS = {CARD_DISCRETE: 3, CARD_PACKAGE: 2, CARD_SOFTWARE: 0}
CARD_OTHER_RANK = 1
# For the installation advice: the kernel's list of PCI devices, the card makers by their PCI vendor IDs, and the version
# file and the Vulkan library of NVIDIA's own driver. NVIDIA cards using nouveau get the Mesa advice, as AMD's and Intel's do.
PCI_DEVICES = "/sys/bus/pci/devices"
CARD_MAKERS = {"0x10de": "NVIDIA", "0x1002": "AMD", "0x8086": "Intel"}
NVIDIA_VERSION = "/sys/module/nvidia/version"
NVIDIA_LIBRARY = "libGLX_nvidia.so.0"
# where the Vulkan loader finds the drivers: a file each, which names the driver's library
DRIVER_FOLDERS = ("/etc/vulkan/icd.d", "/usr/local/etc/vulkan/icd.d", "/usr/local/share/vulkan/icd.d",
                  "/usr/share/vulkan/icd.d")
# what a player installs where the driver's 32-bit form is not there
CARD_ADVICE = {
    "mesa": [
        "  on Debian and Ubuntu: sudo dpkg --add-architecture i386; sudo apt update; sudo apt install "
        "mesa-vulkan-drivers:i386 libvulkan1:i386",
        "  on Fedora: sudo dnf install mesa-vulkan-drivers.i686 vulkan-loader.i686",
        "  on Arch (its multilib packages): lib32-vulkan-icd-loader with lib32-vulkan-radeon (AMD) or "
        "lib32-vulkan-intel (Intel)",
        "  elsewhere: the 32-bit (i386 or i686) package of the Mesa Vulkan drivers and of the Vulkan loader"],
    "nvidia": [
        "  on Ubuntu: sudo dpkg --add-architecture i386; sudo apt update; sudo apt install libnvidia-gl-NNN:i386 "
        "libvulkan1:i386 (NNN: the installed driver's number)",
        "  on Debian: sudo dpkg --add-architecture i386; sudo apt update; sudo apt install nvidia-vulkan-icd:i386 "
        "libvulkan1:i386",
        "  on Fedora: sudo dnf install libGLX_nvidia.so.0 vulkan-loader.i686 (a library's file name alone names its "
        "32-bit package there)",
        "  on Arch (its multilib packages): lib32-nvidia-utils lib32-vulkan-icd-loader",
        "  elsewhere: the 32-bit form of the NVIDIA driver's libraries, of the same version as the driver"],
}


def card_program():
    """the program that lists the graphics devices (CARD_SOURCES), built
    when missing or no newer than its newest source: (its file, None), or
    (None, why)"""
    sources = [ROOT / name for name in CARD_SOURCES]
    if not all(source.is_file() for source in sources):
        return None, "this tree does not have the program that lists the graphics devices"
    # (one built with options that the environment adds, as port/checks does, is not for a run without them)
    program = CARD_FOLDER / ("vulkan_devices" + ("-options-added" if os.environ.get("CCC_OVERRIDE_OPTIONS") else ""))
    try:
        if program.is_file() and program.stat().st_mtime > max(s.stat().st_mtime for s in sources):
            return program, None
        CARD_FOLDER.mkdir(parents=True, exist_ok=True)
        # built beside it and put in place whole, so two runs at once each
        # find a whole program
        made = CARD_FOLDER / ("%s.%d" % (program.name, os.getpid()))
        p = subprocess.run(CARD_CC + [str(sources[0]), "-o", str(made), "-ldl"], cwd=str(ROOT), capture_output=True,
                           text=True, errors="replace", timeout=300, stdin=subprocess.DEVNULL)
        if p.returncode or not made.is_file():
            return None, "the program that lists the graphics devices could not be built (%s)" % (
                (p.stderr.strip().splitlines() or ["no word why"])[0])
        os.replace(str(made), str(program))
    except (OSError, subprocess.SubprocessError) as e:
        return None, "the program that lists the graphics devices could not be built (%s)" % e
    return program, None


def graphics_devices(environment, seconds=CARD_SECONDS, loader=None):
    """Lists the Vulkan devices available to the game in its environment, using the optional loader if given.
    Returns ([(kind, name)], None) in loader order, ([], why) if the probe reports no devices or cannot
    list them, or (None, why) if the probe itself fails."""
    program, why = card_program()
    if program is None:
        return None, why
    try:
        p = subprocess.run([str(program)] + ([loader] if loader else []), env=environment, capture_output=True,
                           text=True, errors="replace", timeout=seconds, stdin=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        return None, "the host's Vulkan drivers did not answer in %g s; the game may wait on them too" % seconds
    except OSError as e:
        return None, "the program that lists the graphics devices did not start (%s)" % e.strerror
    if p.returncode:
        return None, "a Vulkan driver of the host's %s while the devices were listed; the game may meet the same" % (
            "stopped the program that asked (signal %d)" % -p.returncode if p.returncode < 0 else
            "ended the program that asked (exit %d)" % p.returncode)
    devices = []
    for line in p.stdout.splitlines():
        parts = line.split("\t")
        if parts[0] == "none" and len(parts) == 2:
            return [], parts[1]
        if parts[0] == "device" and len(parts) == 4 and parts[2].isdigit():
            devices.append((int(parts[2]), parts[3]))
    return (devices, None) if devices else (None, "the program that lists the graphics devices said nothing")


def device_taken(devices, wanted):
    """Return the index of the first device the game tries, or None if there is none.
    With a name wanted that is the first device whose name contains it. Otherwise it is
    the kind highest in CARD_RANKS, and of two alike the first."""
    if wanted:
        return next((i for i, (_, name) in enumerate(devices) if wanted in name), None)
    return max(range(len(devices)), key=lambda i: CARD_RANKS.get(devices[i][0], CARD_OTHER_RANK), default=None)


def device_words(device):
    """a device in words: its name and what it is"""
    kind, name = device
    return "%s (%s)" % (name, CARD_KINDS.get(kind, "a device of another kind"))


def host_cards(folder=PCI_DEVICES):
    """Return (maker, kernel driver) pairs for PCI display controllers.
    An unrecognized vendor ID gives None. A missing driver link gives ""."""
    cards = []
    try:
        entries = sorted(pathlib.Path(folder).iterdir())
    except OSError:
        return cards
    for entry in entries:
        try:
            if not (entry / "class").read_text().strip().startswith("0x03"):      # a display controller
                continue
            maker = CARD_MAKERS.get((entry / "vendor").read_text().strip())
        except OSError:
            continue
        driver = entry / "driver"
        cards.append((maker, os.path.basename(os.readlink(str(driver))) if driver.is_symlink() else ""))
    return cards


def drivers_only_64(folders=None, cache=loader_cache, dirs=LIBRARY_DIRS):
    """the host's Vulkan drivers, by their manifests, whose library is here
    in its 64-bit form and not in its 32-bit one: [library's name]. cache:
    the loader's cache for a name (a stand-in in the tests)"""
    if folders is None:
        home = os.environ.get("XDG_DATA_HOME") or os.path.join(os.path.expanduser("~"), ".local", "share")
        folders = DRIVER_FOLDERS + (os.path.join(home, "vulkan", "icd.d"),)
    kinds = {}
    for folder in folders:
        try:
            files = sorted(pathlib.Path(folder).glob("*.json"))
        except OSError:
            continue
        for file in files:
            try:
                library = json.loads(file.read_text(errors="replace"))["ICD"]["library_path"]
            except (OSError, ValueError, KeyError, TypeError):
                continue
            if not isinstance(library, str) or not library:
                continue
            name = os.path.basename(library)
            places = [library if library.startswith("/") else str(file.parent / library)] if "/" in library else []
            places += cache(name) + [os.path.join(d, name) for d in dirs]
            kinds.setdefault(name, set()).update(elf_kind(place) for place in places)
    return sorted(name for name, found in kinds.items() if ELF_64_X86 in found and ELF_32_X86 not in found)


def installation_lines(family, version):
    """Return package instructions with the NVIDIA driver's major version when known."""
    number = (version or "").split(".")[0]
    return [line.replace("-NNN:", "-%s:" % number).replace(" (NNN: the installed driver's number)", "")
            if number.isdigit() else line for line in CARD_ADVICE[family]]


def card_advice(cards, only_64, version=None):
    """what a player is told when no graphics card draws. With a known
    maker, list the recognized cards, the 64-bit-only drivers and what
    to install. version: NVIDIA's installed driver's, when known"""
    named = [(maker, driver) for maker, driver in cards if maker]
    if not named:
        return ["This host shows no graphics card of a maker whose Vulkan driver the port knows of%s, so there is "
                "nothing to install." % (" (its display's kernel driver: %s)" % ", ".join(
                    sorted(set(driver or "none" for _, driver in cards))) if cards else "")]
    lines = ["The port is a 32-bit x86 program, so it draws on a graphics card only through the 32-bit form of the "
             "card's Vulkan driver, and found none here. This host's graphics card%s: %s." % (
                 "" if len(named) == 1 else "s", ", ".join("%s's (kernel driver %s)" % (maker, driver or "none")
                                                          for maker, driver in named))]
    if only_64:
        lines.append("Vulkan drivers here in their 64-bit form alone: %s." % ", ".join(only_64))
    families = []
    for maker, driver in named:
        family = "nvidia" if maker == "NVIDIA" and driver != "nouveau" else "mesa"
        if family not in families:
            families.append(family)
    for family in families:
        lines.append("Install the 32-bit form of %s:" % ("NVIDIA's driver" if family == "nvidia" else
                                                       "the Mesa Vulkan drivers (AMD's, Intel's and nouveau's cards)"))
        lines += installation_lines(family, version)
    return lines


def second_card_advice(cards, only_64, version=None):
    """what a player is told when the host has an NVIDIA card using
    NVIDIA's own driver, whose Vulkan library is here in its 64-bit
    form alone; [] when that is not so"""
    if NVIDIA_LIBRARY not in only_64 or not any(maker == "NVIDIA" and driver == "nvidia" for maker, driver in cards):
        return []
    return ["This host has an NVIDIA card too, whose Vulkan driver is here in its 64-bit form alone. With its 32-bit "
            "form the game would draw on that card:"] + installation_lines("nvidia", version)


def nvidia_version():
    """the version of NVIDIA's kernel driver, or None"""
    try:
        return pathlib.Path(NVIDIA_VERSION).read_text().strip()
    except OSError:
        return None


def host_card_advice(why=None):
    """Check this host's cards and drivers for advice when no graphics card draws. WHY there is no device, if there
    is none: where Vulkan could not start, a driver is there and another one would not help."""
    if why and why.startswith("the Vulkan loader could not start Vulkan"):
        return []
    return card_advice(host_cards(), drivers_only_64(), nvidia_version())


def print_cards(wanted):
    """Prints the graphics devices for --cards and marks the one
    device_taken selects, if any. Returns 1 if there are no devices
    or they could not be listed."""
    devices, why = graphics_devices(dict(os.environ))
    if not devices:
        print("\n".join(["no graphics device for the game here: %s" % why] + host_card_advice(why)))
        return 1
    taken = device_taken(devices, wanted)
    print("the graphics devices the host's Vulkan loader gives a 32-bit program, in its order:")
    for i, device in enumerate(devices):
        print("  %s%s" % (device_words(device), "  <- a run draws on this one" if i == taken else ""))
    if taken is None:
        print("none of them has the name asked for (%s)" % wanted)
    elif devices[taken][0] == CARD_SOFTWARE and not wanted:
        print("\n".join(host_card_advice()))
    return 0


def graphics_said(devices, why, taken, wanted):
    """demo.py's words on what will draw the game: (the line's words, the
    notes after it, whether a run stops before the build)"""
    if devices is None:
        return "not known (%s); the run goes on, and its log says what drew it" % why, [], False
    if wanted and taken is None:
        return "no graphics device here has the name asked for, %s (%s)" % (
            wanted, "; ".join(device_words(device) for device in devices) or why), [], True
    if not devices:
        return "no graphics device (%s): the game draws with its own software path, on the processor, its slowest" \
            % why, host_card_advice(why), False
    others = [device_words(device) for i, device in enumerate(devices) if i != taken]
    line = device_words(devices[taken])
    if wanted:
        line += ", by the name asked for"
    if others:
        line += "; also here: %s (--card NAME takes another)" % ", ".join(others)
    if devices[taken][0] not in (CARD_DISCRETE, CARD_SOFTWARE) and not wanted:
        return line, second_card_advice(host_cards(), drivers_only_64(), nvidia_version()), False
    if devices[taken][0] != CARD_SOFTWARE or wanted:
        return line, [], False
    return line + ", many times slower than a graphics card", host_card_advice(), False
