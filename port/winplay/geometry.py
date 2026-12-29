"""Distances, angles and conversions between coordinate frames. Points are [x, y, z], with z up.
Positive turns go left. Angles are in degrees except for the yaw stored in a start frame."""

import collections
import math

DIRECTION_LENGTH = (0.9, 1.1)     # three floats whose length is always in here are a direction


def distance(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


def is_direction(values):
    """Return True if there is at least one three-component list and all such lists have near-unit length."""
    vectors = [v for v in values if isinstance(v, list) and len(v) == 3]
    return bool(vectors) and all(DIRECTION_LENGTH[0] <= distance(v, (0, 0, 0)) <= DIRECTION_LENGTH[1] for v in vectors)


def angles(v):
    """A direction's (up-down angle, turn angle) in degrees: the third float is up, as the game's world has it."""
    n = distance(v, (0, 0, 0)) or 1.0
    return math.degrees(math.asin(max(-1.0, min(1.0, v[2] / n)))), math.degrees(math.atan2(v[1], v[0]))


def turn(a, b):
    """The angles from direction A to direction B: (up-down change, turn change), each in degrees, the turn taken the short
    way round."""
    pa, ya = angles(a)
    pb, yb = angles(b)
    return pb - pa, angle_change(ya, yb)


def flat(a, b):
    """Horizontal distance between two points, ignoring height."""
    return ((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** 0.5


def bearing(a, b):
    """The turn angle (degrees, as angles() gives it) from point A toward B."""
    return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))


def angle_change(a, b):
    """B - A in degrees, the short way round."""
    return (b - a + 180.0) % 360.0 - 180.0


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def volume_local(point, position, forward, up):
    """A point in a trigger volume's frame (trigger_volume_contains_point): its distance from the volume's position along
    forward, left and up."""
    d = [point[i] - position[i] for i in range(3)]
    return [sum(a * b for a, b in zip(d, axis)) for axis in (forward, cross(up, forward), up)]


def volume_inside(point, position, forward, up, extents):
    """Return (strictly inside, local coordinates). Points on the faces count as outside."""
    local = volume_local(point, position, forward, up)
    return all(0.0 < l < e for l, e in zip(local, extents)), local


def volume_centre(position, forward, up, extents):
    """The middle of a volume's box (trigger_volume_list_objects's centre)."""
    left = cross(up, forward)
    return [position[i] + 0.5 * (extents[0] * forward[i] + extents[1] * left[i] + extents[2] * up[i])
            for i in range(3)]


BoxParts = collections.namedtuple("BoxParts", "position forward up extents")


def box_parts(box, lead="volume "):
    """The BoxParts of a volume as read, whose fields' names begin with LEAD; None when one is missing."""
    parts = [box.get(lead + name) for name in ("position", "forward", "up", "extents")]
    return None if None in parts else BoxParts(*parts)


def box_centre(box):
    return volume_centre(*box_parts(box))


def rotate_from_node(matrix, vector):
    """Rotate a vector from a node's frame into world coordinates, by the node's forward, left and up axes.
    A node is a part of an object's model with a place and axes of its own. from_node() has the layout of MATRIX."""
    return [matrix[1 + i] * vector[0] + matrix[4 + i] * vector[1] + matrix[7 + i] * vector[2] for i in range(3)]


def from_node(matrix, place):
    """Convert a point from node coordinates to world coordinates.
    MATRIX holds a scale followed by four vectors, forward, left, up and position."""
    return [matrix[10 + i] + matrix[0] * value for i, value in enumerate(rotate_from_node(matrix, place))]


def to_node(matrix, point):
    """Convert a world point to node coordinates using the matrix described in from_node()."""
    d = [point[i] - matrix[10 + i] for i in range(3)]
    return [sum(matrix[k + i] * d[i] for i in range(3)) / matrix[0] for k in (1, 4, 7)]


def frame_to_world(frame, place):
    """A place of the player's start frame (x forward, y left, z up from the start's centre) as a point of the world. FRAME:
    (the start's centre, its facing in radians)."""
    c, yaw = frame
    return [c[0] + place[0] * math.cos(yaw) - place[1] * math.sin(yaw),
            c[1] + place[0] * math.sin(yaw) + place[1] * math.cos(yaw),
            c[2] + (place[2] if len(place) > 2 else 0.0)]


def world_to_frame(frame, point):
    """A point of the world as a place of the player's start frame."""
    c, yaw = frame
    dx, dy = point[0] - c[0], point[1] - c[1]
    return [dx * math.cos(yaw) + dy * math.sin(yaw), -dx * math.sin(yaw) + dy * math.cos(yaw),
            (point[2] - c[2]) if len(point) > 2 else 0.0]


def off_leg(point, a, b):
    """How far POINT is from the straight leg from A to B, flat."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = dx * dx + dy * dy
    s = 0.0 if n < 1e-9 else max(0.0, min(1.0, ((point[0] - a[0]) * dx + (point[1] - a[1]) * dy) / n))
    return flat(point, [a[0] + s * dx, a[1] + s * dy])


def off_line(point, places):
    """How near the line over PLACES passes POINT, flat."""
    return min([flat(point, places[0])] + [off_leg(point, a, b) for a, b in zip(places, places[1:])])


def turned_to(direction, yaw):
    """Turn the direction to YAW degrees while preserving its horizontal length and z component."""
    wide = math.hypot(direction[0], direction[1])
    return [wide * math.cos(math.radians(yaw)), wide * math.sin(math.radians(yaw)), direction[2]]
