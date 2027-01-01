"""Read collision surfaces from the loaded level and moving objects, and test lines of sight.

Start at Surfaces.sees. Surfaces.level reads the surfaces of the level itself, Surfaces.carried those of a moving object.
crosses() takes a five-element surface (low corner, high corner, plane normal, plane distance, vertices)."""

import itertools
import math
import struct

from winplay.carriers import CARRIER_MATRICES, CARRIER_MATRIX_SIZE, CARRIER_MODEL
from winplay.geometry import from_node, to_node
from winplay.memory import TAG_RECORD, record_offset

INSTANCES_MOST = 4096   # maximum number of instances to read per structure
SIGHT_FAR = 16.0        # half-width of the cube of level surfaces cached around the eye
SIGHT_MOVED = 4.0       # refresh the cache when the eye moves farther than this from the cube's center
SIGHT_ENDS = (0.05, 0.25)       # distances to trim from the eye and target ends of a sight line
# Find the object's collision meshes through its model.
# Search the first SHAPE_IN bytes of the model for SHAPE_GROUP ("coll" in ASCII) followed by
# the collision model's handle. Each region lists alternate sets of meshes.
# Read the first set. Each mesh names the node whose matrix places it in
# the world (see carriers.py).
# The _AT offsets lead from the collision model to its regions, from a region to its sets (LOOKS),
# from a set to its meshes and from a mesh to its polygons. SHAPE_MOST caps the region, set and mesh
# counts. Mesh.polygons applies its own limits to the polygon data.
SHAPE_GROUP, SHAPE_IN = 0x636f6c6c, 0x100
SHAPE_REGION_BYTES, SHAPE_MESH_BYTES = 0xc, 0x44
SHAPE_REGIONS_AT, SHAPE_LOOKS_AT, SHAPE_MESHES_AT, SHAPE_POLYGONS_AT = 0x1c, 4, 4, 4
SHAPE_MOST = 256


def moved(points, matrix):
    """POINTS as an instance's or a node's matrix places them in the world; as they are for None."""
    if matrix is None:
        return points
    return [from_node(matrix, point) for point in points]


def bounds_of_points(points):
    """Return the low and high corners of the axis-aligned box enclosing the given vertices."""
    # A whole mesh can be large. Consume its vertices once without making a flat copy.
    points = iter(points)
    first = next(points, None)
    if first is None:
        raise ValueError("no vertices, so no box around them")
    low = [first[k] for k in range(3)]
    high = low.copy()
    for point in points:
        for k in (0, 1, 2):
            if point[k] < low[k]:
                low[k] = point[k]
            elif point[k] > high[k]:
                high[k] = point[k]
    return low, high


def bounds(polygons, matrix):
    """Return the world-axis bounds of the polygons' local bounding box after applying MATRIX."""
    vertices = itertools.chain.from_iterable(points for points, _ in polygons)
    low, high = bounds_of_points(vertices)
    corners = itertools.product(*zip(low, high))
    return bounds_of_points(moved(corners, matrix))


def surface_of(p):
    """Build a surface for crosses() from vertices P. Return None for a polygon with negligible area."""
    # Recompute the normal from the vertices because the stored mesh normal may be in another frame.
    n = [sum((c[(k + 1) % 3] - d[(k + 1) % 3]) * (c[(k + 2) % 3] + d[(k + 2) % 3])
             for c, d in zip(p, p[1:] + p[:1])) for k in range(3)]
    size = math.sqrt(sum(x * x for x in n))
    if size <= 1e-9:
        return None
    n = [x / size for x in n]
    low, high = bounds_of_points(p)
    return low, high, n, sum(n[k] * p[0][k] for k in range(3)), p


def crosses(a, b, surface):
    """Whether the line from A to B passes through the convex SURFACE."""
    least, most, n, d, p = surface
    for k in range(3):
        if min(a[k], b[k]) > most[k] or max(a[k], b[k]) < least[k]:
            return False
    da, db = sum(n[k] * a[k] for k in range(3)) - d, sum(n[k] * b[k] for k in range(3)) - d
    if da * db >= 0.0:
        return False
    q = [a[k] + da / (da - db) * (b[k] - a[k]) for k in range(3)]

    # Drop the axis with the largest normal component. In the remaining two dimensions,
    # the intersection must lie on the same side of every directed edge of the convex polygon.
    k = max(range(3), key=lambda i: abs(n[i]))
    i, j, side = (k + 1) % 3, (k + 2) % 3, 0
    for c, e in zip(p, p[1:] + p[:1]):
        turn = (e[i] - c[i]) * (q[j] - c[j]) - (e[j] - c[j]) * (q[i] - c[i])
        if abs(turn) > 1e-9:
            if side and (turn > 0.0) != (side > 0):
                return False
            side = 1 if turn > 0.0 else -1
    return True


def through(a, b, near, moving):
    """Whether the line from A to B passes through one of the surfaces NEAR, or of the objects MOVING (all_carried's)."""
    if any(crosses(a, b, surface) for surface in near):
        return True
    for _, matrix, surfaces in moving:
        # Moving surfaces stay in node coordinates. Transform the line into that frame.
        c, d = to_node(matrix, a), to_node(matrix, b)
        if any(crosses(c, d, surface) for surface in surfaces):
            return True
    return False


class Surfaces:
    """The surfaces of the structure loaded now, read anew when another one is loaded, and those of moving objects."""

    def __init__(self, source, memory):
        self.source, self.memory = source, memory
        self.key = None                         # which structure is read
        self.lots = None                        # its surfaces: [(polygons, their matrix or None, their box)]
        self.forget()

    def forget(self):
        """What is kept of a structure, dropped."""
        self.lots = None
        self.near, self.near_at = [], None      # the surfaces round the last eye
        self.shapes = {}                        # an object's meshes by its definition's data address

    def level(self):
        """Read the loaded structure's surfaces into self.lots unless the cached mesh key still matches.
        Return a reason if the mesh is missing or changes during the read, otherwise None even for an empty mesh.
        Include the structure's own mesh and its instances. An instance is a section's mesh placed by a matrix.
        The records are those that Mesh reads, by the source's own constants."""
        src, memory = self.source, self.memory
        key = src.Mesh.where(memory)
        if key is None:
            return "no collision mesh is loaded"
        if self.lots is not None and key == self.key:
            return None
        self.forget()
        lots = [(src.Mesh.polygons(memory, memory.pointer("g_structure_collision_bsp")), None)]
        structure, read = memory.pointer("g_loaded_level_section"), {}
        count, data = memory.get(structure + src.INSTANCES, "<iI") or (0, 0)
        sections = memory.word(structure + src.SECTIONS)
        for i in range(max(0, min(count, INSTANCES_MOST))):
            raw = memory.bytes(data + i * src.INSTANCE_SIZE, src.INSTANCE_SIZE)
            if raw is None:
                break
            section, = struct.unpack_from("<h", raw, src.INSTANCE_SECTION)
            if section < 0:
                continue
            if section not in read:
                read[section] = src.Mesh.polygons(memory, sections + section * src.SECTION_SIZE + src.SECTION_MESH)
            lots.append((read[section], struct.unpack_from("<13f", raw)))
        if src.Mesh.where(memory) != key:
            return "the level changed while its mesh was read"
        self.key, self.lots = key, [(p, m, bounds(p, m)) for p, m in lots if p]
        return None

    def definition_address(self, tags, handle):
        """Read the definition pointer for a handle whose low half indexes the tag table."""
        return self.memory.word(tags + record_offset(TAG_RECORD, handle))

    def shape(self, data, tags):
        """The collision meshes of the object whose definition's data is at DATA: [(node, polygons, their surfaces in the
        node's frame)]."""
        memory = self.memory

        def list_at(address):
            count, first = memory.get(address, "<iI") or (0, 0)
            return max(0, min(count, SHAPE_MOST)) if first else 0, first

        def tag(handle):
            return self.definition_address(tags, handle) if handle not in (0, 0xffffffff) else 0
        model = tag(memory.word(data + CARRIER_MODEL))
        head, got = memory.bytes(model, SHAPE_IN) if model else None, []
        words = struct.unpack("<%dI" % (SHAPE_IN // 4), head) if head else ()
        at = next((tag(b) for a, b in zip(words, words[1:]) if a == SHAPE_GROUP and b != 0xffffffff), 0)
        if not at:
            return got
        regions, first = list_at(at + SHAPE_REGIONS_AT)
        for r in range(regions):
            looks, look = list_at(first + r * SHAPE_REGION_BYTES + SHAPE_LOOKS_AT)
            meshes, mesh = list_at(look + SHAPE_MESHES_AT) if looks else (0, 0)
            for k in range(meshes):
                record = mesh + k * SHAPE_MESH_BYTES
                node = memory.get(record, "<h")
                polygons = self.source.Mesh.polygons(memory, record + SHAPE_POLYGONS_AT)
                if node and node[0] >= 0 and polygons:
                    got.append((node[0], polygons, [q for q in (surface_of(c) for c, _ in polygons) if q]))
        return got

    def carried(self, on):
        """Return the meshes of one moving object at its current position.
        ON is a pair of addresses for the object and the definition table.
        Each result is (polygons, current node matrix, surfaces in node coordinates)."""
        memory, (obj, tags) = self.memory, on
        handle = memory.word(obj)
        data = self.definition_address(tags, handle) if handle else 0
        if not data:
            return []
        if data not in self.shapes:
            self.shapes[data] = self.shape(data, tags)
        offset, got = memory.get(obj + CARRIER_MATRICES, "<h"), []
        for node, polygons, surfaces in self.shapes[data] if offset else ():
            m = memory.get(obj + offset[0] + CARRIER_MATRIX_SIZE * node, "<13f")
            if m and m[0] > 0.0:
                got.append((polygons, m, surfaces))
        return got

    def all_carried(self, on):
        """Return one list of the meshes from carried() for all objects in ON.
        ON accepts one address pair or a list of pairs. None gives an empty list."""
        if not on:
            return []
        if not isinstance(on[0], list):
            on = [on]
        return [mesh for pair in on for mesh in self.carried(pair)]

    @staticmethod
    def faces(lots, low, high):
        """Yield polygons whose world bounds overlap the box from LOW to HIGH.
        Each result is (world vertices, original normal, matrix or None)."""
        for polygons, matrix, (a, b) in lots:
            if any(a[k] > high[k] or b[k] < low[k] for k in range(3)):
                continue
            for corners, normal in polygons:
                p = moved(corners, matrix)
                if all(min(c[k] for c in p) <= high[k] and max(c[k] for c in p) >= low[k] for k in range(3)):
                    yield p, normal, matrix

    def within(self, low, high):
        """The level's surfaces whose bounds overlap the box between two corners."""
        return [q for q in (surface_of(p) for p, _, _ in self.faces(self.lots, low, high)) if q]

    def round_eye(self, eye):
        """The surfaces near EYE, kept while the eye stays near."""
        if self.near_at is None or math.dist(eye, self.near_at) > SIGHT_MOVED:
            self.near, self.near_at = self.within([c - SIGHT_FAR for c in eye], [c + SIGHT_FAR for c in eye]), list(eye)
        return self.near

    def sees(self, req):
        """Answer the sight request REQ and return the reply, {"id", "sees", "why"}.
        "sees" tells for each point of REQ's "at" whether it is visible from its "eye". It is None when level() reports
        an error, with the reason in "why". Failed reads can also leave surfaces out of the test.
        Test nearby level surfaces and the moving objects listed in "on"."""
        why = self.level()
        if why is not None:
            return {"id": req.get("id"), "sees": None, "why": why}
        eye, got = req["eye"], []
        near, moving = self.round_eye(eye), self.all_carried(req.get("on"))
        for at in req["at"]:
            far = math.dist(eye, at)
            if far <= sum(SIGHT_ENDS):
                got.append(True)
                continue
            a = [eye[k] + SIGHT_ENDS[0] / far * (at[k] - eye[k]) for k in range(3)]
            b = [at[k] + SIGHT_ENDS[1] / far * (eye[k] - at[k]) for k in range(3)]
            got.append(not through(a, b, near, moving))
        return {"id": req.get("id"), "sees": got, "why": None}
