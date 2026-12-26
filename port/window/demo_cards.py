"""port/window/demo_cards.py: which graphics device draws the game (README.md, "Which graphics card draws"). The game
reaches a graphics card only through the 32-bit form of its Vulkan driver, so a small program of the same kind
(host/vulkan_devices.c) asks what the game will get, and demo.py says what is missing."""

import json
import os
import pathlib
import subprocess

from demo_library import ELF_32_X86, ELF_64_X86, LIBRARY_DIRS, elf_kind, loader_cache

ROOT = pathlib.Path(__file__).resolve().parents[2]
# the program that asks what the game will get, how it is built, where, and the seconds it may take: it loads the PC's
# drivers
CARD_SOURCES = ("port/window/host/vulkan_devices.c", "port/graphics/vulkan_api.h")
CARD_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-msse2", "-mfpmath=sse", "-w"]
CARD_FOLDER = ROOT / "build" / "port" / "window-check"
CARD_SECONDS = 30
# names a device by a part of its name (port/graphics/graphics_vulkan.c)
CARD_SETTING = "HALO2_PORT_VULKAN_DEVICE"
# the kinds of device, by Vulkan's numbers
CARD_OWN, CARD_SOFTWARE = 2, 4
CARD_KINDS = {1: "a graphics card in the processor's package", CARD_OWN: "a graphics card",
              3: "a virtual machine's graphics card", CARD_SOFTWARE: "a software driver: the processor draws"}
# the PC's graphics cards as its kernel lists them, by maker. NVIDIA's have a driver of their own, the others Mesa's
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
    when it is not there or older than its sources: (its file, None), or
    (None, why)"""
    sources = [ROOT / name for name in CARD_SOURCES]
    if not all(source.is_file() for source in sources):
        return None, "this tree does not have the program that lists the graphics devices"
    program = CARD_FOLDER / "vulkan_devices"
    try:
        if program.is_file() and program.stat().st_mtime > max(s.stat().st_mtime for s in sources):
            return program, None
        CARD_FOLDER.mkdir(parents=True, exist_ok=True)
        # built beside it and put in place whole, so two runs at once each
        # find a whole program
        made = CARD_FOLDER / ("vulkan_devices.%d" % os.getpid())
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
    """the graphics devices the host's Vulkan loader gives the game, in the
    loader's order: ([(kind, name)], None); ([], why) when it gives none;
    (None, why) when it could not be asked. environment: the run's own (the
    loader reads its settings there). loader: another library's name than
    the usual loader's"""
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
    """the place of the device the game takes (the rule of
    port/graphics/graphics_vulkan.c, port_vulkan_pick): the first whose name
    contains wanted, or None; with nothing wanted, the first that is not a
    software one, else the first"""
    if wanted:
        return next((i for i, (_, name) in enumerate(devices) if wanted in name), None)
    return next((i for i, (kind, _) in enumerate(devices) if kind != CARD_SOFTWARE), 0 if devices else None)


def device_choice(devices, wanted):
    """(the place of the device that draws, or None; the name demo.py sets
    for it, or None where the game's own choice is that one, or it was
    named). The game's own choice stands, but where it is no card of its
    own and a later device is (a laptop's two cards), the later one is
    named for the run, when its name leads the game to it"""
    taken = device_taken(devices, wanted)
    if wanted or taken is None or devices[taken][0] in (CARD_OWN, CARD_SOFTWARE):
        return taken, None
    for i, (kind, name) in enumerate(devices):
        if kind == CARD_OWN and device_taken(devices, name) == i:
            return i, name
    return taken, None


def device_words(device):
    """a device in words: its name and what it is"""
    kind, name = device
    return "%s (%s)" % (name, CARD_KINDS.get(kind, "a device of another kind"))


def host_cards(folder=PCI_DEVICES):
    """the host's graphics cards as its kernel lists them: [(maker, or None
    for one with no Vulkan driver of its own, kernel driver or "")]"""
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


def card_advice(cards, only_64, version=None):
    """what a player is told when no graphics card draws: the host's cards,
    the drivers it has in their 64-bit form alone, and what to install for
    each maker's card. version: NVIDIA's installed driver's, when known"""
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
        number = (version or "").split(".")[0]
        lines += [line.replace("-NNN:", "-%s:" % number).replace(" (NNN: the installed driver's number)", "")
                  if number.isdigit() else line for line in CARD_ADVICE[family]]
    return lines


def second_card_advice(cards, only_64, version=None):
    """what a player is told when the game draws on the card in the
    processor's package while the host has an NVIDIA card too, whose own
    driver is here in its 64-bit form alone (a laptop's two cards); [] when
    that is not so"""
    if NVIDIA_LIBRARY not in only_64 or not any(maker == "NVIDIA" and driver == "nvidia" for maker, driver in cards):
        return []
    return ["This host has an NVIDIA card too, whose Vulkan driver is here in its 64-bit form alone. With its 32-bit "
            "form the game would draw on that card:"] + card_advice([("NVIDIA", "nvidia")], [], version)[2:]


def nvidia_version():
    """the version of NVIDIA's kernel driver, or None"""
    try:
        return pathlib.Path(NVIDIA_VERSION).read_text().strip()
    except OSError:
        return None


def print_cards(wanted):
    """demo.py --cards: the graphics devices the game can draw on, the one
    a run would take marked; exit 1 where there is none, or they could not
    be listed"""
    devices, why = graphics_devices(dict(os.environ))
    if not devices:
        print("no graphics device for the game here: %s" % why)
        print("\n".join(card_advice(host_cards(), drivers_only_64(), nvidia_version())))
        return 1
    taken, _ = device_choice(devices, wanted)
    print("the graphics devices the host's Vulkan loader gives a 32-bit program, in its order:")
    for i, device in enumerate(devices):
        print("  %s%s" % (device_words(device), "  <- a run draws on this one" if i == taken else ""))
    if taken is None:
        print("none of them has the name asked for (%s)" % wanted)
    elif devices[taken][0] == CARD_SOFTWARE and not wanted:
        print("\n".join(card_advice(host_cards(), drivers_only_64(), nvidia_version())))
    return 0


def graphics_said(devices, why, taken, named, wanted):
    """demo.py's words on what will draw the game: (the line's words, the
    notes after it, whether a run stops before the build)"""
    if devices is None:
        return "not known (%s); the run goes on, and its log says what drew it" % why, [], False
    if wanted and taken is None:
        return "no graphics device here has the name asked for, %s (%s)" % (
            wanted, "; ".join(device_words(device) for device in devices) or why), [], True
    if not devices:
        return "no graphics device (%s): the game draws with its own software path, on the processor, its slowest" \
            % why, card_advice(host_cards(), drivers_only_64(), nvidia_version()), False
    others = [device_words(device) for i, device in enumerate(devices) if i != taken]
    line = device_words(devices[taken])
    if named:
        line += ", named for the run by demo.py: the game's own choice would be %s" % \
            devices[device_taken(devices, "")][1]
    elif wanted:
        line += ", by the name asked for"
    if others:
        line += "; also here: %s (--card NAME takes another)" % ", ".join(others)
    if devices[taken][0] not in (CARD_OWN, CARD_SOFTWARE) and not wanted:
        return line, second_card_advice(host_cards(), drivers_only_64(), nvidia_version()), False
    if devices[taken][0] != CARD_SOFTWARE or wanted:
        return line, [], False
    return line + ", many times slower than a graphics card", \
        card_advice(host_cards(), drivers_only_64(), nvidia_version()), False
