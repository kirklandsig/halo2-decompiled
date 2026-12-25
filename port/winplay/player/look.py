"""port/winplay/player/look.py: how the game turns the look stick into a turn of the view.

The rule is the game's own, and port/play's driver has it (port/play/driver/look.py): which push turns the view by so many
degrees, by the settings of the going game. Here those settings are read the way this harness reads. Where they cannot be, a
turn with the stick right over is known by its first reads (fast_weight())."""

import os

from winplay.paths import PLAY, load_script

game_look = load_script("play_driver_look", os.path.join(PLAY, "driver", "look.py"))
KINDS = {"2": "i16", "float2": "f32x2", "float3": "f32x3", "float4": "f32x4"}   # that file's word for a kind, and this harness's


def our_spec(place):
    """A place of the game's memory as that file writes it, as a watch's spec here."""
    at, kind = place.rsplit(":", 1)
    return "%s:%s" % (at, KINDS[kind])


# where the first player looks (the turn and the up-down angle, in radians): the stick moves it at each of the game's steps,
# while the camera follows with a frame that is drawn, and looks some degrees higher; and how long each axis has been held past
# its threshold
LOOK_VIEW, LOOK_HELD = our_spec(game_look.VIEW), our_spec(game_look.HELD)
# A turn with the stick right over grows faster than its length: the reads after the FIRST count LATE times
FAST_FIRST, FAST_LATE = 5, 2.1


class Settings:
    """The settings as Look.read() asks for them. VALUE gives a watch's spec its value."""

    def __init__(self, value):
        self.value = value

    def get(self, place):
        return self.value(our_spec(place))


def read_look(value):
    """The rule by the settings as they are now; None where one is not read, or is none a player could have."""
    return game_look.Look.read(Settings(value))


def fast_weight(reads):
    """What READS reads of a turn with the stick right over count for, in reads at its first pace."""
    return min(reads, FAST_FIRST) + FAST_LATE * max(0, reads - FAST_FIRST)


def fast_reads(want, rate):
    """The reads of a turn of WANT degrees with the stick right over, RATE degrees a read at first."""
    n = abs(want) / rate
    return n if n <= FAST_FIRST else FAST_FIRST + (n - FAST_FIRST) / FAST_LATE


def fast_turned(got, want, reads, rate):
    """How far such a turn went, by the angle GOT between the views before and after it: the long way round when it ends on
    the side WANT is not and that is no more than twice what RATE says."""
    if (got > 0) == (want > 0) or 360.0 - abs(got) > 2.0 * rate * fast_weight(reads):
        return abs(got)
    return 360.0 - abs(got)
