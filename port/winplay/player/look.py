"""Read the game's look-stick settings for the turn calculations in port/play/driver/look.py.

When the settings are unavailable, estimate turns at full deflection from the initial turn rate
and the number of stick reads."""

import os

from winplay.paths import PLAY, load_script

game_look = load_script("play_driver_look", os.path.join(PLAY, "driver", "look.py"))
# Map the play driver's memory types to winplay's watch types.
KINDS = {"2": "i16", "float2": "f32x2", "float3": "f32x3", "float4": "f32x4"}


def our_spec(place):
    """Convert a play driver memory specification to a winplay watch specification."""
    at, kind = place.rsplit(":", 1)
    return "%s:%s" % (at, KINDS[kind])


# LOOK_VIEW gives the player's yaw and pitch in radians. The camera can lag behind and look higher.
# LOOK_HELD gives the time each stick axis has spent at or beyond its threshold.
LOOK_VIEW, LOOK_HELD = our_spec(game_look.VIEW), our_spec(game_look.HELD)
# At full deflection, each read after FAST_FIRST counts as FAST_LATE reads at the initial speed.
FAST_FIRST, FAST_LATE = 5, 2.1


class Settings:
    """The settings as Look.read() asks for them. VALUE gives a watch's spec its value."""

    def __init__(self, value):
        self.value = value

    def get(self, place):
        return self.value(our_spec(place))


def read_look(value):
    """Returns the rule for turning the view with the look stick under the game's current settings,
    or None if required settings are missing or invalid."""
    return game_look.Look.read(Settings(value))


def fast_weight(reads):
    """What READS reads of a turn at full deflection count for, in reads at the turn's first pace."""
    return min(reads, FAST_FIRST) + FAST_LATE * max(0, reads - FAST_FIRST)


def fast_reads(want, rate):
    """The reads that a turn of WANT degrees to either side takes at full deflection, RATE degrees a read at first."""
    n = abs(want) / rate
    return n if n <= FAST_FIRST else FAST_FIRST + (n - FAST_FIRST) / FAST_LATE


def fast_turned(got, want, reads, rate):
    """Estimate the unsigned turn in degrees. GOT is the signed shortest angle between the two views.
    If it points opposite to WANT, use the longer arc when it is at most twice the turn predicted
    from READS and the initial RATE in degrees per read."""
    if (got > 0) == (want > 0) or 360.0 - abs(got) > 2.0 * rate * fast_weight(reads):
        return abs(got)
    return 360.0 - abs(got)
