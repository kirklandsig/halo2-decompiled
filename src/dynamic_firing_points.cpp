// @flags /O2 /Ob1 /arch:SSE /Gr
/* Dynamic firing points: sets of up to 32 places around an object where actors can fight from, made while the
   game runs and shared by the actors that use them. A set holds either rings of points around the object
   (type 0) or the points at its cover markers (type 1). */
#include "base_definitions.h"
#include "path_sector_traces.h"
#include "slot_handler.h"
#include "path_point_positions.h"
#include "vector_magnitudes.h"
#include "globals.h"
#include "data_array.h"
#include "firing_position_ownership.h"
#include "object_markers.h"
#include "axis_rotation.h"

/* A set of firing points. owner is the object they are around, count the number of slots and users the
   number of actors. point, up and forward tell where the owner was when the set was made, and location_index
   is the pathfinding sector there. valid is the result of the last test of that place, and time the tick of
   the test. active has a bit for each slot in use, and marker_types a short for each slot. */
struct s_location_record_view
{
	short salt;
	short type;
	long owner;
	short count;
	short users;
	s_path_node_position point;
	vector3f up;
	vector3f forward;
	long location_index;
	bool valid;
	byte unknown39[3];
	long time;
	dword active[1];
	s_firing_position_definition_view entries[32];
	byte marker_types[0x40];
};

/* The fields of an actor for its set. update_count is the number of ticks without a usable set. */
struct s_location_record_actor_view
{
	byte unknown000[0x3f4];
	long record_index;
	long owner_index;
	short update_count;
	byte unknown3fe[0x888 - 0x3fe];
};

void path_find_root_ground_point(long object_index, long *location_index, s_location_view *location);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
void actor_release_position_claims(long actor_index, bool conditional);

// Takes an actor off its set, with its claims on dynamic firing points, and frees the set after its last
// user.
// @retail 0x26dc20
void dynamic_firing_points_detach_actor(long actor_index)
{
	s_location_record_actor_view *actor = (s_location_record_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_location_record_actor_view));
	long record_index = actor->record_index;
	actor_release_position_claims(actor_index, true);
	actor->record_index = NONE;
	s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (record_index & 0xffff) * sizeof(s_location_record_view));
	if (--record->users == 0)
		record_pool_release(g_ai_dynamic_firing_points, record_index);
}

// Sets the object whose firing points the actor uses, or NONE. A change takes the actor off its old set.
// @retail 0x26def0
void dynamic_firing_points_set_owner(long actor_index, long owner_index)
{
	s_location_record_actor_view *actor = (s_location_record_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_location_record_actor_view));
	if (actor->owner_index != owner_index)
	{
		if (actor->record_index != NONE)
			dynamic_firing_points_detach_actor(actor_index);
		actor->owner_index = owner_index;
		actor->update_count = 0;
	}
}

// Makes an empty set for an object and notes the object's place and axes. Returns NONE if there is no
// pathfinding sector under the object or the pool is full.
// @retail 0x26d3f0
long dynamic_firing_points_allocate(long object_index, short type)
{
	long result = NONE;
	long location_index = NONE;
	s_path_node_position location;
	vector3f up, forward;
	path_find_root_ground_point(object_index, &location_index, (s_location_view *)&location);
	if (location_index != NONE)
	{
		result = record_pool_allocate(g_ai_dynamic_firing_points);
		if (result != NONE)
		{
			s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (result & 0xffff) * sizeof(s_location_record_view));
			record->owner = object_index;
			record->count = 0;
			record->users = 0;
			record->type = type;
			memset(record->active, 0, sizeof(record->active));
			object_get_facing_in_world(object_index, &forward, &up);
			record->point = location;
			record->location_index = location_index;
			record->up = up;
			record->forward = forward;
			record->valid = true;
			record->time = g_game_time_globals->game_time;
		}
	}
	return result;
}

// Makes a set of 32 unused slots for the cover markers of an object, if its definition allows cover (bit 2 in
// the flags of its first AI property). Returns NONE if not.
// @retail 0x26d500
long dynamic_firing_points_create_cover(long object_index)
{
	byte *tag = g_tag_instances[object_get(object_index)->tag_index & 0xffff].bytes;
	long result = NONE;
	if (*(long *)(tag + 0x5c) > 0 && (**(byte **)(tag + 0x60) & 4))
	{
		result = dynamic_firing_points_allocate(object_index, 1);
		if (result != NONE)
		{
			s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (result & 0xffff) * sizeof(s_location_record_view));
			record->count = 32;
		}
	}
	return result;
}

PRIVATE inline real record_dot3f(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + a->j * b->j + a->k * b->k;
}

// Tells whether the owner is still where it was when the set was made. The test runs at most once a tick.
// The owner may have moved by 0.05 units for a cover set and by 0.2 for the rings. For a cover set it may
// also have tilted by no more than about 26 degrees and turned by no more than about 8.
// @retail 0x26dc90
bool dynamic_firing_set_is_valid(long record_index)
{
	s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (record_index & 0xffff) * sizeof(s_location_record_view));
	bool result;
	if (g_game_time_globals->game_time > record->time)
	{
		long owner = record->owner;
		record->valid = false;
		if (owner != NONE)
		{
			vector3f up, forward;
			object_get_facing_in_world(owner, &forward, &up);
			if (record->type != 1 || (!(record_dot3f(&record->up, &up) < 0.9f) && !(record_dot3f(&record->forward, &forward) < 0.99f)))
			{
				real threshold = record->type == 1 ? 0.002500000176951289f : 0.04000000283122063f;
				long location_index;
				s_path_node_position location;
				path_find_root_ground_point(owner, &location_index, (s_location_view *)&location);
				if (location_index != NONE && path_point_distance_squared(&location, &record->point) <= threshold)
				{
					record->valid = true;
					result = true;
					goto update_time;
				}
			}
		}
		result = false;
update_time:
		record->time = g_game_time_globals->game_time;
		return result;
	}
	return record->valid;
}

/* An s_object_marker: direction is the left axis of its world matrix and side the up axis. */
struct s_record_motion_view
{
	byte unknown00[0x48];
	vector3f direction;
	vector3f side;
	point3f position;
};

real vector3f_normalize_get_length(vector3f *vector);
bool path_find_reachable_sector(point3f const *origin, point3f const *target, long sector_index, long *output_sector);

// Gets the point where an actor stands at a cover marker, if it can be reached from the owner. The point is
// 0.15 units from the marker along its up axis, and 0.25 to one side for type 1 or to the other for type 2.
// reported_point may be null; it gets the point in the world.
// @retail 0x26e180
bool dynamic_firing_points_project_marker(long record_index, s_record_motion_view const *motion, short mode, point3f *reported_point,
	s_path_node_position *output, long *output_sector)
{
	bool result = false;
	s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (record_index & 0xffff) * sizeof(s_location_record_view));
	if (record->type == 1)
	{
		vector3f direction = motion->direction;
		direction.k = 0.0f;
		if (vector3f_normalize_get_length(&direction) > 0.0f)
		{
			point3f point;
			real x, y, z;
			switch (mode)
			{
			case 1:
				x = direction.i * 0.25f + motion->position.x;
				y = direction.j * 0.25f + motion->position.y;
				z = direction.k * 0.25f + motion->position.z;
				break;
			case 2:
				x = motion->position.x - direction.i * 0.25f;
				y = motion->position.y - direction.j * 0.25f;
				z = motion->position.z - direction.k * 0.25f;
				break;
			case 3:
				point = motion->position;
				x = point.x;
				y = point.y;
				z = point.z;
				break;
			default:
				mode = NONE;
				break;
			}
			if (mode != NONE)
			{
				vector3f side = motion->side;
				point.x = side.i * 0.15f + x;
				point.y = side.j * 0.15f + y;
				point.z = z;
				short index = record->point.output_index;
				if (path_node_point_from_world(index, &point, &output->point))
				{
					output->output_index = index;
					if (path_find_reachable_sector(&record->point.point, &output->point, record->location_index, output_sector))
					{
						if (reported_point)
							*reported_point = point;
						result = true;
					}
					else
						goto failed;
				}
				else
					goto failed;
			}
		}
	}
failed:
	return result;
}

// Returns the set of a type for an object, or NONE.
// @retail 0x26db50
long dynamic_firing_points_find(long owner, short type)
{
	long result = NONE;
	long const *owner_reference = &owner;
	s_record_pool_iterator iterator;
	iterator.data = g_ai_dynamic_firing_points;
	iterator.index = NONE;
	s_location_record_view *record;
	while ((record = (s_location_record_view *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (record->owner == *owner_reference && record->type == type)
		{
			result = iterator.datum_index;
			break;
		}
	}
	return result;
}

// Makes the actor a user of a set, unless it is one already.
// @retail 0x26dbd0
void dynamic_firing_points_attach_actor(long record_index, long actor_index)
{
	s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (record_index & 0xffff) * sizeof(s_location_record_view));
	s_location_record_actor_view *actor = (s_location_record_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_location_record_actor_view));
	if (actor->record_index != record_index)
	{
		actor->record_index = record_index;
		record->users++;
	}
}

// Returns the firing point that a dynamic reference names, or null if its slot is not in use. The set is in
// the low 15 bits of block_or_type.
// @retail 0x26e030
s_firing_position_definition_view *__stdcall dynamic_firing_points_get_entry(s_reference reference)
{
	s_firing_position_definition_view *result = NULL;
	long index = reference.entry_index;
	s_location_record_view *record = &((s_location_record_view *)g_ai_dynamic_firing_points->data)[reference.block_or_type & 0x7fff];
	if (index >= 0 && index < record->count && (record->active[index >> 5] & (1 << (index & 0x1f))))
		result = &record->entries[index];
	return result;
}

struct s_record_object_motion_view
{
	byte unknown00[0x30];
	point3f position;
	byte unknown3c[0x88 - 0x3c];
	vector3f velocity;
};

long object_get_root(long object_index);

// Tells whether an actor may use the firing points of an object: the object's root must be within 15 units of
// the actor and, unless ignore_speed is set, slower than 0.1.
// @retail 0x26df40
bool dynamic_firing_points_can_attach(long actor_index, long object_index, bool ignore_speed)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (object_index != NONE)
	{
		long root_index = object_get_root(object_index);
		s_record_object_motion_view *object = (s_record_object_motion_view *)((s_object_header_view *)g_object_headers->data)[root_index & 0xffff].object;
		if (ignore_speed || sqrt(length_sq3f(&object->velocity)) < 0.1f)
		{
			point3f position = object->position;
			vector3f delta;
			vector3d_from_points3d(&position, &actor->position, &delta);
			if (sqrt(delta.j * delta.j + (delta.i * delta.i + delta.k * delta.k)) < 15.0f)
				result = true;
		}
	}
	return result;
}

/* A firing point. sector is the cluster it is in, owner its pathfinding sector, and direction a yaw and a
   pitch. Bit 0x80 of flags makes firing_position_get_world_facing return straight up instead of them. */
struct s_location_entry_view
{
	union
	{
		s_path_node_position location;
		struct
		{
			byte unknown00[0xe];
			word flags;
		};
	};
	short area_index;
	short sector;
	long owner;
	vector2f direction;
};

/* The leaves of the level's BSP. sector is the cluster of a leaf. */
struct s_record_sector_map
{
	byte unknown00[0x30];
	struct s_sector_entry
	{
		word sector;
		byte unknown02[6];
	} *entries;
};

struct s_bsp3d;
struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *vector);

PRIVATE __forceinline bool location_entry_active(dword const *bits, long index)
{
	return (bits[index >> 5] & (1UL << (index & 31))) != 0;
}

PRIVATE __forceinline void location_entry_activate(dword *bits, long index)
{
	bits[index >> 5] |= 1UL << (index & 31);
}

// Puts a firing point into a slot. False if the index is not valid or no cluster is found 0.05 units above
// the point. A slot in use is left as it is, which counts as success. owner is the pathfinding sector of the
// point.
// @retail 0x26d9c0
bool dynamic_firing_points_add_marker(long record_index, s_path_node_position const *point, short entry_index, short type, long owner, vector3f const *direction)
{
	s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (record_index & 0xffff) * sizeof(s_location_record_view));
	bool result = false;
	if (entry_index >= 0 && entry_index < 32)
	{
		if (!location_entry_active(record->active, entry_index))
		{
			s_location_entry_view *entry = (s_location_entry_view *)&record->entries[entry_index];
			point3f position;
			path_point_get_world_position(point, &position);
			position.x = g_real_math_up3d->i * 0.05f + position.x;
			position.y = g_real_math_up3d->j * 0.05f + position.y;
			position.z = g_real_math_up3d->k * 0.05f + position.z;
			long sector_index = bsp3d_find_leaf((s_bsp3d *)g_structure_collision_bsp, 0, &position);
			if (sector_index == NONE)
				goto done;
			entry->sector = ((s_record_sector_map *)g_loaded_level_section)->entries[sector_index].sector;
			if (entry->sector == NONE)
				goto done;
			location_entry_activate(record->active, entry_index);
			entry->owner = owner;
			entry->location = *point;
			entry->flags = 0;
			entry->area_index = NONE;
			if (direction)
				vector3f_get_yaw_and_pitch(&entry->direction, direction);
			else
			{
				entry->direction.i = 0.0f;
				entry->direction.j = 0.0f;
			}
			entry->flags |= 0x40;
			long type_value = type;
			dword flags = entry->flags;
			if (type_value > 0 && type_value <= 3)
				entry->flags = (word)(flags | 0x90);
			((short *)record->marker_types)[entry_index] = type;
		}
		result = true;
	}
done:
	return result;
}

// Finds up to capacity cover markers of an object and returns their number. They have three names, which give
// the types 2, 1 and 3 in this order. types may be null.
// @retail 0x26e090
short __stdcall dynamic_firing_points_collect_markers(long object_index, s_object_marker *markers, short *types, short capacity)
{
	short count = object_find_markers(object_index, 0x100006c0, markers, capacity, false);
	if (types)
	{
		for (short i = 0; i < count; ++i)
			types[i] = 2;
	}
	if (count < capacity)
	{
		short added = object_find_markers(object_index, 0x110006c1, markers + count, capacity - count, false);
		if (types)
		{
			for (short i = count; i < count + added; ++i)
				types[i] = 1;
		}
		count += added;
		if (count < capacity)
		{
			added = object_find_markers(object_index, 0x0b0006c2, markers + count, capacity - count, false);
			if (types)
			{
				for (short i = count; i < count + added; ++i)
					types[i] = 3;
			}
			count += added;
		}
	}
	return count;
}

struct s_pathfinding_data;
struct s_path_trace_result;
struct s_collision_test_result;
bool path_trace_sectors(s_pathfinding_data const *pathfinding, point3f const *origin, long sector_index,
	long target_sector_index, vector3f const *direction, real distance, s_path_location const *location,
	s_path_trace_result *trace);
long path_probe_ground_along_axis(vector3f const *up, point3f const *point, long *location, s_collision_test_result *collision);

struct s_record_pathfinding_view
{
	byte field_0[0xc4];
	long count;
	s_pathfinding_data *pathfinding;
};

struct s_record_collision_view
{
	long type;
	real fraction;
	point3f point;
	byte field_14[0x24 - 0x14];
	short material_type;
	byte field_26[0x5c - 0x26];
};

// Makes a set of up to 16 points in two rings of eight around an object, at 1.2 and 2.2 times its radius. The
// second ring is turned by 22.5 degrees. Points with something in the way or without a cluster are left out;
// when no BSP leaf is found, the cluster that the slot already holds decides. The order of the locals and the
// unused saved_pathfinding are there to match the original's code.
// @retail 0x26d570
long dynamic_firing_points_generate_rings(long object_index)
{
	long result = dynamic_firing_points_allocate(object_index, 0);
	if (result != NONE)
	{
		s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (result & 0xffff) * sizeof(s_location_record_view));
		real radius = *(real *)((byte *)object_get(object_index) + 0x3c);
		long sector_index = record->location_index;
		long ring = 0;
		long rings_remaining = 2;
		do
		{
			for (short spoke = 0; spoke < 8; spoke++)
			{
				vector3f direction = *g_real_math_forward3d;
				real angle = (real)spoke * 0.7853981852531433f + (real)ring * 0.39269909262657166f;
				real sine = (real)sin(angle);
				real cosine = (real)cos(angle);
				vector3d_rotate_about_axis(&direction, g_real_math_up3d, sine, cosine);
				s_record_pathfinding_view *structure = (s_record_pathfinding_view *)g_loaded_level_section;
				s_pathfinding_data *pathfinding = NULL;
				if (structure->count > 0)
					pathfinding = structure->pathfinding;
				s_sector_trace_result trace;
				point3f *origin = &record->point.point;
				if (!path_trace_sectors(pathfinding, origin, sector_index, NONE, &direction,
					(real)((double)radius * 1.2 + (real)ring * radius), NULL,
					(s_path_trace_result *)&trace) && !trace.blocked)
				{
					real trace_distance = trace.distance;
					point3f point;
					real_point3d_set(&point, direction.i * trace_distance + origin->x,
						direction.j * trace_distance + origin->y, direction.k * trace_distance + origin->z);
					s_record_collision_view collision;
					collision.material_type = NONE;
					s_location_entry_view *entry = (s_location_entry_view *)&record->entries[record->count];
					for (long component = 0; component < 3; ++component)
						point.n[component] += g_real_math_up3d->n[component] * 0.5f;
					point3f world;
					if (!path_node_point_to_world(record->point.output_index, &point, &world))
						world = point;
					s_pathfinding_data *volatile saved_pathfinding = NULL;
					structure = (s_record_pathfinding_view *)g_loaded_level_section;
					if (structure->count > 0)
						saved_pathfinding = structure->pathfinding;
					entry->owner = path_probe_ground_along_axis(g_real_math_up3d, &world, (long *)&entry->location, (s_collision_test_result *)&collision);
					point3f const &contact = collision.point;
					vector3f const *up = g_real_math_up3d;
					point.x = up->i * 0.1f + contact.x;
					point.y = up->j * 0.1f + contact.y;
					point.z = up->k * 0.1f + contact.z;
					long sector = bsp3d_find_leaf((s_bsp3d *)g_structure_collision_bsp, 0, &point);
					if (sector != NONE)
						entry->sector = ((s_record_sector_map *)g_loaded_level_section)->entries[sector].sector;
					if (entry->sector != NONE)
					{
						entry->flags |= 0x40;
						entry->direction.i = 0.0f;
						entry->direction.j = 1.5707963705062866f;
						entry->area_index = NONE;
						((short *)record->marker_types)[record->count] = 0;
						location_entry_activate(record->active, record->count);
						if (++record->count == 32)
							break;
					}
				}
			}
			ring++;
		}
		while (--rings_remaining);
	}
	return result;
}

// Keeps an actor on a set for the object it was given, each tick. If the actor has none, it gets the rings
// of that object, and its wait for another squad (+0x2c, actor_update_squad_reassignment) grows by 8
// seconds. The actor gives the object up when it is in a vehicle (+0x26c), or after five seconds without a
// usable set, which also ends the wait.
// @retail 0x26dde0
void __stdcall dynamic_firing_points_update_actor(long actor_index)
{
	s_location_record_actor_view *actor = (s_location_record_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_location_record_actor_view));
	if (actor->owner_index != NONE)
	{
		if (*(long *)((byte *)actor + 0x26c) != NONE)
		{
			dynamic_firing_points_set_owner(actor_index, NONE);
			return;
		}
		bool has_record = actor->record_index != NONE;
		bool valid = dynamic_firing_points_can_attach(actor_index, actor->owner_index, has_record);
		if (valid)
		{
			long record_index = actor->record_index;
			actor->update_count = 0;
			if (record_index == NONE)
			{
				record_index = dynamic_firing_points_find(actor->owner_index, 0);
				if (record_index == NONE)
					record_index = dynamic_firing_points_generate_rings(*(long volatile *)&actor->owner_index);
				if (record_index != NONE)
				{
					dynamic_firing_points_attach_actor(record_index, actor_index);
					*(short *)((byte *)actor + 0x2c) += g_game_time_globals->ticks_per_second * 8;
				}
				else
					goto failure;
			}
			else
				valid = dynamic_firing_set_is_valid(record_index);
			if (valid)
				return;
		}
	failure:
		if (actor->record_index != NONE)
			dynamic_firing_points_detach_actor(actor_index);
		++actor->update_count;
		if ((real)actor->update_count * g_game_time_globals->rate > 5.0f)
		{
			dynamic_firing_points_set_owner(actor_index, NONE);
			*(short *)((byte *)actor + 0x2c) = 0;
		}
	}
}
