"""Distances, angles, the boxes of trigger volumes, and places along a line. A place is (x, y, z)."""
import collections
import math
import struct

from driver.watches import BOX_FIELDS, box_spec, triple

SPEED = 0.066            # a free walk's distance in one of the game's ticks, the stick at its end
# a drop deeper than DEEP is gone to with half a stick from so near its rim on: at a run a unit flies far past it
DEEP, TO_THE_RIM = 1.5, 1.2
# a box in space: its three ways, one of its corners, and how far it reaches from there along each of them
Box = collections.namedtuple("Box", "forward left up corner extent")
Axes = collections.namedtuple("Axes", "forward left up place")     # what a thing of the game stands by, and where
UNIT_MIDDLE = 0.39       # how high the middle of a standing unit is over its feet


def flat(a, b):
    """How far apart two places are, seen from above."""
    return math.hypot(a[0] - b[0], a[1] - b[1])


def between(a, b, share):
    """The place at this share of the line from place a to place b: a at 0, b at 1."""
    return tuple(p + share * (q - p) for p, q in zip(a[:3], b[:3]))


def heading(a, b):
    """The way from place a to place b, in radians round."""
    return math.atan2(b[1] - a[1], b[0] - a[0])


def bearing(a, b):
    """Return the direction from a to b in degrees, measured from the positive x axis."""
    return math.degrees(heading(a, b))


def half_turn(degrees):
    """The same angle as -180 to 180 degrees."""
    return (degrees + 180.0) % 360.0 - 180.0


def box(reads, n):
    """Trigger volume n as a Box, or None for missing or out-of-range fields or a bad forward length.
    A box on an object is in that object's node frame."""
    got = []
    for off in BOX_FIELDS:
        v = triple(reads.get(box_spec(n, off)))
        if v is None or any(abs(x) > 1e6 for x in v):
            return None
        got.append(v)
    vf, vu, vp, ve = got
    if abs(math.sqrt(sum(x * x for x in vf)) - 1.0) > 0.05:
        return None
    vl = (vu[1] * vf[2] - vu[2] * vf[1], vu[2] * vf[0] - vu[0] * vf[2], vu[0] * vf[1] - vu[1] * vf[0])
    return Box(vf, vl, vu, vp, ve)


def axes_of(node):
    """The Axes of a node as the game keeps it, 13 floats: a scale, three ways and a place."""
    n = struct.unpack("<13f", node)
    return Axes(n[1:4], n[4:7], n[7:10], n[10:])


def level_box(corner, extent):
    """A box along the world's axes."""
    return Box((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), corner, extent)


def box_at(middle, wide, high=1.0):
    """A box along the world's axes that reaches so far from its middle to every side, and up and down."""
    x, y, z = middle
    return level_box((x - wide, y - wide, z - high), (2.0 * wide, 2.0 * wide, 2.0 * high))


def local(p, b):
    """A place in a box's own frame: how far from its corner along its forward, its left and its up."""
    vf, vl, vu, vp, ve = b
    d = [p[i] - vp[i] for i in range(3)]
    return [sum(d[i] * ax[i] for i in range(3)) for ax in (vf, vl, vu)]


def inside(p, b):
    loc = local(p, b)
    return all(0.0 <= loc[k] <= b.extent[k] for k in range(3))


def unit_inside(p, b):
    """Return True if both the unit's feet at p and its estimated center are inside the volume.
    The game checks the center in trigger_volume_contains_object. The driver also checks
    the feet because it uses their position to find the floors leading into the volume."""
    return inside(p, b) and inside((p[0], p[1], p[2] + UNIT_MIDDLE), b)


def center(b):
    vf, vl, vu, vp, ve = b
    return tuple(vp[i] + vf[i] * ve[0] / 2 + vl[i] * ve[1] / 2 + vu[i] * ve[2] / 2 for i in range(3))


OffLine = collections.namedtuple("OffLine", "beside along height")


def off_line(a, b, p):
    """Return the horizontal distance from p to segment ab, the fraction along it, and the segment's height
    at the nearest point. All places use the start's frame. The fraction stops at zero before a and can
    exceed 1 beyond b. The distance and height use b beyond that end."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy or 1.0))
    k = min(1.0, t)
    return OffLine(math.hypot(p[0] - a[0] - k * dx, p[1] - a[1] - k * dy), t, a[2] + k * (b[2] - a[2]))


def road_ahead(road, i, t, far):
    """Return the point far units ahead along the road, measuring distance horizontally.
    Start at fraction t of the segment from point i - 1 to point i. If t exceeds 1, start at point i.
    Follow the remaining segments and stop at the end of the road."""
    a, b = road[i - 1], road[i]
    at = [a[k] + min(1.0, t) * (b[k] - a[k]) for k in range(3)]
    while True:
        left = flat(at, road[i])
        if left >= far or i == len(road) - 1:
            k = min(1.0, far / left) if left > 1e-6 else 1.0
            return tuple(at[n] + k * (road[i][n] - at[n]) for n in range(3))
        far, at, i = far - left, road[i], i + 1
