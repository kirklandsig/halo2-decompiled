"""The places in memory that the player reads, against the game's own headers, and the sound device's against port/sound/state.h."""

import re
import subprocess

import keys
import probe
import trouble
from person import reading, vehicles
from person.scenes import SCENE_BEGINS
from rules import progress
from tests.checks import ROOT, check

GAME = ["clang++", "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2", "-std=gnu++11",
        "-fms-extensions", "-fms-compatibility", "-fasm-blocks", "-Xclang", "-fno-wchar",
        "-Wno-error=address-of-temporary", "-Wno-c++11-narrowing", "-fno-exceptions", "-fno-rtti", "-fcheck-new", "-w",
        "-Xclang", "-fdefault-calling-conv=fastcall", "-DGAME_BUILD=1", "-fsyntax-only", "-include", "port/compat/msvc.h",
        "-Iport/compat", "-Iport/platform", "-Iinclude"]
HEADERS = ("globals.h", "screen_widgets.h", "window_channels.h", "player_slots.h", "input_gamepads.h", "base_definitions.h",
           "game_state_memory.h", "havok_components.h")
# (the game's record, its field, where the player looks for it)
PLACES = [
    ("c_window_channel", "focus", "%d + (int)offsetof(c_window_channel, current)" % reading.FOCUS),
    ("c_ui_screen", "screen_id", reading.SCREEN_ID),
    ("c_ui_widget", "type", reading.WIDGET_TYPE),
    ("c_ui_widget", "parent", reading.WIDGET_PARENT),
    ("s_game_time_globals", "is_paused", reading.TIME_PAUSED),
    ("s_game_time_globals", "game_time", reading.TIME_TICK),
    ("s_input_globals", "gamepads", reading.INPUT_HANDLES),
    ("s_input_globals", "gamepad_states", reading.INPUT_STATES),
    ("s_input_controller_sample", "values", reading.INPUT_FRAMES),
    ("s_input_controller_sample", "thumbsticks", reading.INPUT_STATE_SIZE - 8),
    ("s_player_slot_view", "profile", reading.SLOT_SETTINGS),
    ("s_player_profile_settings", "controller_flags", reading.SETTING_FLAGS),
    ("s_player_profile_settings", "look_sensitivity", reading.SETTING_LOOK),
    ("s_player_slots_storage", "reconnect", reading.ASKED_BACK),
    ("s_game_state_globals", "has_valid_save", progress.STORE_SAVED),
    ("s_game_state_globals", "time", progress.STORE_TIME),
    ("s_havok_component", "rigid_bodies", vehicles.PARTS),
    ("s_havok_component_rigid_body", "rigid_body", vehicles.PART_BODY),
    ("hkRigidBody", "m_motion", vehicles.MOTION),
    ("c_havok_body_motion_state", "m_linear_velocity", vehicles.FLIES),
    ("c_havok_body_motion_state", "m_angular_velocity", vehicles.TUMBLES)]
SCENE_FIELDS = (("s_ai_globals", "vocalizations_enabled", "g_ai_shared_state"),
                ("s_current_game", "includes_camera_visibility", "g_current_game"),
                ("s_looping_sound_globals", "allows_cutscene_loops", "g_object_looping_sound_globals"))
SIZES = [("s_input_controller_sample", reading.INPUT_STATE_SIZE), ("s_player_slot_view", reading.SLOT_SIZE),
         ("s_havok_component", vehicles.BODY_SIZE)]


def game_places(folder):
    """Each place, by the compiler that makes the game."""
    marks = {name: where for name, where, _ in SCENE_BEGINS}
    places = PLACES + [(record, field, marks[name]) for record, field, name in SCENE_FIELDS]
    lines = ["#include <xtl.h>"] + ['#include "%s"' % name for name in HEADERS] + ["#include <stddef.h>"]
    lines += ["typedef char place_%d[(int)offsetof(%s, %s) == %s ? 1 : -1];" % (i, *place) for i, place in enumerate(places)]
    lines += ["typedef char size_%d[sizeof(%s) == %d ? 1 : -1];" % (i, *size) for i, size in enumerate(SIZES)]
    source = folder / "places.cpp"
    source.write_text("\n".join(lines) + "\n")
    p = subprocess.run(GAME + [str(source)], cwd=ROOT, capture_output=True, text=True)
    wrong = re.findall(r"places\.cpp:(\d+).*?error", p.stderr)
    return check(p.returncode == 0, "%d places in the game's memory" % (len(places) + len(SIZES)),
                 "; ".join(lines[int(n) - 1] for n in wrong) or p.stderr[:300]) + game_names()


def game_names():
    """The names of the game's records. (One that is joined with another loses its name: the run would then find nothing.)"""
    text = "".join(f.read_text(errors="replace") for d, k in (("include", "*.h"), ("src", "*.cpp")) for f in sorted((ROOT / d).glob(k)))

    def there(name):
        return re.search(r"\b%s\b[^;(]{0,40};" % name, text) and (
            name == reading.SLOTS or not re.search(r"#define %s \(+[a-z(]" % name, text))
    names = sorted(set(trouble.NAMES + keys.NAMES) - {reading.SOUND})
    gone = [name for name in names if not there(name)]
    bad = check(not gone, "the game's records still have the names the scripts look for", ", ".join(gone))
    begins = re.search(r"\nvoid cutscene_begin\(void\)\n.*?\n}\n", text, re.S).group(0)
    sets = [what for _, _, what in SCENE_BEGINS]
    return bad + check((begins.count("= true;"), begins.count("= false;"), sets.count(0)) == (sets.count(1), 2, 1),
                       "a scene's marks are the ones the game's own call sets (but for the one that is clear in a level already)")


def sound_places(folder):
    """Each place in the sound device, by each host's compiler."""
    bad = 0
    names = [("IDirectSound", "buffers", "buffers", 0), ("IDirectSound", "streams", "streams", 0),
             ("IDirectSoundBuffer", "playing", "playing", 0), ("IDirectSoundStream", "count", "packets", 0),
             ("IDirectSoundBuffer", "voice.gain", "gain", 0), ("IDirectSoundBuffer", "next", None, reading.BUFFER_NEXT),
             ("IDirectSoundStream", "next", None, reading.STREAM_NEXT)]
    linux = ["clang", "--target=i686-linux-gnu", "-std=c99", "-w", "-fms-extensions", "-D__int64=long long", "-Iport/platform"]
    windows = probe.WINDOWS_PORT_CC + ["-I" + probe.WINDOWS_HOST_HEADERS]
    for host, compiler, places in (("Linux", linux, reading.SOUND_LINUX), ("Windows", windows, reading.SOUND_WINDOWS)):
        source = folder / "sound.c"
        source.write_text('#include "state.h"\n#include <stddef.h>\n' + "".join(
            "typedef char place_%d[offsetof(struct %s, %s) == %d ? 1 : -1];\n" % (i, a, b, places[c] if c else d)
            for i, (a, b, c, d) in enumerate(names)))
        p = subprocess.run(compiler + ["-fsyntax-only", "-Iport/sound", str(source)], cwd=ROOT, capture_output=True, text=True)
        bad += check(p.returncode == 0, "%d places in the sound device, %s" % (len(names), host), p.stderr[:300])
    return bad
