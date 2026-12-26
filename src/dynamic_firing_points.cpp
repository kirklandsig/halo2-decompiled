// @flags /O2 /Ob1 /arch:SSE /Gr
/* Dynamic firing points: sets of up to 32 places around an object where actors can fight from, made while the
   game runs and shared by the actors that use them. A set holds either rings of points around the object
   (type 0) or the points at its cover markers (type 1). */
#include "angles.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "object_datum.h"
#include "path_sector_traces.h"
#include "slot_handler.h"
#include "path_point_positions.h"
#include "vector_magnitudes.h"
#include "globals.h"
#include "data_array.h"
#include "firing_position_ownership.h"
#include "object_markers.h"
#include "axis_rotation.h"
#include "dynamic_firing_points.h"
#include "vocalization_selection.h"
#include "ai_path_locations.h"
#include "object_attachment.h"
#include "actor_unit_management.h"
#include "record_pool.h"
#include "render_light_setup.h"
#include "object_queries.h"
#include "breakable_surface_groups.h"
#include "structure_cluster_portals.h"
#include "quaternion_and_segment_math.h"
#include "object_tag_definitions.h"

enum
{
	_dynamic_firing_set_rings = 0,
	_dynamic_firing_set_cover = 1,
	_cover_pose_none = 0,
	_cover_pose_1 = 1,
	_cover_pose_2 = 2,
	_cover_pose_3 = 3,
	_marker_cover_2 = 0x100006c0,
	_marker_cover_1 = 0x110006c1,
	_marker_cover_3 = 0x0b0006c2,
	k_ring_count = 2,
	k_ring_spoke_count = 8
};

#define k_dynamic_firing_point_limit 32
#define k_dynamic_firing_set_index_mask 0x7fff
#define k_object_ai_allows_cover_flag 4
#define k_firing_position_standing_flag 0x40
#define k_firing_position_cover_flags 0x90
#define k_cover_up_alignment_minimum 0.9f
#define k_cover_forward_alignment_minimum 0.99f
#define k_cover_drift_distance_squared_limit 0.002500000176951289f
#define k_rings_drift_distance_squared_limit 0.04000000283122063f
#define k_cover_marker_side_offset 0.25f
#define k_cover_marker_back_offset 0.15f
#define k_dynamic_attach_maximum_speed 0.1f
#define k_dynamic_attach_maximum_distance 15.0f
#define k_marker_cluster_probe_height 0.05f
#define k_eighth_pi 0.39269909262657166f
#define k_inner_ring_radius_scale 1.2
#define k_ring_ground_probe_height 0.5f
#define k_ring_cluster_probe_height 0.1f
#define k_ring_attach_reassignment_delay_seconds 8
#define k_dynamic_attach_failure_timeout_seconds 5.0f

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
	s_firing_position_definition_view entries[k_dynamic_firing_point_limit];
	byte marker_types[k_dynamic_firing_point_limit * sizeof(short)];
};

/* The actor tracks its chosen object separately from the set it currently uses.
   The attachment test resets update_count on success, even if the actor then fails to get a set. */
struct s_location_record_actor_view
{
	byte unknown000[0x3f4];
	long record_index;
	long owner_index;
	short update_count;
	byte unknown3fe[0x888 - 0x3fe];
};

// Releases the actor's current firing position and clears its dynamic references. The last user frees the set.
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
	s_object_definition *tag = (s_object_definition *)g_tag_instances[object_get(object_index)->tag_index & 0xffff].bytes;
	long result = NONE;
	if (tag->ai_properties.count > 0 && (*(byte *)tag->ai_properties.address & k_object_ai_allows_cover_flag))
	{
		result = dynamic_firing_points_allocate(object_index, _dynamic_firing_set_cover);
		if (result != NONE)
		{
			s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (result & 0xffff) * sizeof(s_location_record_view));
			record->count = k_dynamic_firing_point_limit;
		}
	}
	return result;
}

PRIVATE inline real record_dot3f(vector3f const *first, vector3f const *second)
{
	return first->i * second->i + first->j * second->j + first->k * second->k;
}

// Checks the owner's ground point at most once per tick. It must still have a sector and be within
// 0.05 units of the original point for cover or 0.2 for rings. For cover, the up and forward axes
// must also stay within about 26 and 8 degrees of their original directions, respectively.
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
			if (record->type != _dynamic_firing_set_cover || (!(record_dot3f(&record->up, &up) < k_cover_up_alignment_minimum) && !(record_dot3f(&record->forward, &forward) < k_cover_forward_alignment_minimum)))
			{
				real threshold = record->type == _dynamic_firing_set_cover ? k_cover_drift_distance_squared_limit : k_rings_drift_distance_squared_limit;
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

// Finds a reachable cover point at the marker's height. Add 0.15 times the horizontal part of its up axis.
// Modes 1 and 2 also move 0.25 units left or right along the flattened marker axis. Mode 3 stays centered.
// On success, reported_point receives the world position if supplied.
// @retail 0x26e180
bool dynamic_firing_points_project_marker(long record_index, s_record_motion_view const *motion, short mode, point3f *reported_point,
	s_path_node_position *output, long *output_sector)
{
	bool result = false;
	s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (record_index & 0xffff) * sizeof(s_location_record_view));
	if (record->type == _dynamic_firing_set_cover)
	{
		vector3f direction = motion->direction;
		direction.k = 0.0f;
		if (vector3f_normalize_get_length(&direction) > 0.0f)
		{
			point3f point;
			real x, y, z;
			switch (mode)
			{
			case _cover_pose_1:
				x = direction.i * k_cover_marker_side_offset + motion->position.x;
				y = direction.j * k_cover_marker_side_offset + motion->position.y;
				z = direction.k * k_cover_marker_side_offset + motion->position.z;
				break;
			case _cover_pose_2:
				x = motion->position.x - direction.i * k_cover_marker_side_offset;
				y = motion->position.y - direction.j * k_cover_marker_side_offset;
				z = motion->position.z - direction.k * k_cover_marker_side_offset;
				break;
			case _cover_pose_3:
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
				point.x = side.i * k_cover_marker_back_offset + x;
				point.y = side.j * k_cover_marker_back_offset + y;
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
	s_location_record_view *record = &((s_location_record_view *)g_ai_dynamic_firing_points->data)[reference.block_or_type & k_dynamic_firing_set_index_mask];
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
		if (ignore_speed || sqrt(length_sq3f(&object->velocity)) < k_dynamic_attach_maximum_speed)
		{
			point3f position = object->position;
			vector3f delta;
			vector3d_from_points3d(&position, &actor->position, &delta);
			if (sqrt(delta.j * delta.j + (delta.i * delta.i + delta.k * delta.k)) < k_dynamic_attach_maximum_distance)
				result = true;
		}
	}
	return result;
}

/* Direction holds yaw and pitch, with flag 0x80 selecting straight up instead. */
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
	short cluster_index;
	long sector_index;
	vector2f direction;
};

/* Each leaf belongs to one cluster in the loaded structure. */
struct s_bsp_leaf_clusters_view
{
	byte unknown00[0x30];
	struct s_leaf_cluster_entry
	{
		word cluster_index;
		byte unknown02[6];
	} *entries;
};

struct s_bsp3d;

PRIVATE __forceinline bool location_entry_active(dword const *bits, long index)
{
	return (bits[index >> 5] & (1UL << (index & 31))) != 0;
}

PRIVATE __forceinline void location_entry_activate(dword *bits, long index)
{
	bits[index >> 5] |= 1UL << (index & 31);
}

// Puts a firing point into a slot. Returns false if the index is not valid or no cluster is found
// 0.05 units above the point. A slot already in use counts as success.
// @retail 0x26d9c0
bool dynamic_firing_points_add_marker(long record_index, s_path_node_position const *point, short entry_index, short type, long sector_index, vector3f const *direction)
{
	s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (record_index & 0xffff) * sizeof(s_location_record_view));
	bool result = false;
	if (entry_index >= 0 && entry_index < k_dynamic_firing_point_limit)
	{
		if (!location_entry_active(record->active, entry_index))
		{
			s_location_entry_view *entry = (s_location_entry_view *)&record->entries[entry_index];
			point3f position;
			path_point_get_world_position(point, &position);
			position.x = g_real_math_up3d->i * k_marker_cluster_probe_height + position.x;
			position.y = g_real_math_up3d->j * k_marker_cluster_probe_height + position.y;
			position.z = g_real_math_up3d->k * k_marker_cluster_probe_height + position.z;
			long leaf_index = bsp3d_find_leaf((s_bsp3d *)g_structure_collision_bsp, 0, &position);
			if (leaf_index == NONE)
				goto done;
			entry->cluster_index = ((s_bsp_leaf_clusters_view *)g_loaded_level_section)->entries[leaf_index].cluster_index;
			if (entry->cluster_index == NONE)
				goto done;
			location_entry_activate(record->active, entry_index);
			entry->sector_index = sector_index;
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
			entry->flags |= k_firing_position_standing_flag;
			long type_value = type;
			dword flags = entry->flags;
			if (type_value > _cover_pose_none && type_value <= _cover_pose_3)
				entry->flags = (word)(flags | k_firing_position_cover_flags);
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
	short count = object_find_markers(object_index, _marker_cover_2, markers, capacity, false);
	if (types)
	{
		for (short i = 0; i < count; ++i)
			types[i] = _cover_pose_2;
	}
	if (count < capacity)
	{
		short added = object_find_markers(object_index, _marker_cover_1, markers + count, capacity - count, false);
		if (types)
		{
			for (short i = count; i < count + added; ++i)
				types[i] = _cover_pose_1;
		}
		count += added;
		if (count < capacity)
		{
			added = object_find_markers(object_index, _marker_cover_3, markers + count, capacity - count, false);
			if (types)
			{
				for (short i = count; i < count + added; ++i)
					types[i] = _cover_pose_3;
			}
			count += added;
		}
	}
	return count;
}

struct s_pathfinding_data;
struct s_path_trace_result;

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

// Traces eight spokes at 1.2 times the object's radius and eight more at 2.2 times, rotated 22.5 degrees.
// Skips blocked traces and points without a cluster. If no BSP leaf is found, the slot keeps its old cluster.
// The local order and unused saved_pathfinding match the original's code.
// @retail 0x26d570
long dynamic_firing_points_generate_rings(long object_index)
{
	long result = dynamic_firing_points_allocate(object_index, _dynamic_firing_set_rings);
	if (result != NONE)
	{
		s_location_record_view *record = (s_location_record_view *)(g_ai_dynamic_firing_points->data + (result & 0xffff) * sizeof(s_location_record_view));
		real radius = ((s_object_common_datum *)object_get(object_index))->bounds_radius;
		long sector_index = record->location_index;
		long ring = 0;
		long rings_remaining = k_ring_count;
		do
		{
			for (short spoke = 0; spoke < k_ring_spoke_count; spoke++)
			{
				vector3f direction = *g_real_math_forward3d;
				real angle = (real)spoke * k_quarter_pi + (real)ring * k_eighth_pi;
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
					(real)((double)radius * k_inner_ring_radius_scale + (real)ring * radius), NULL,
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
						point.n[component] += g_real_math_up3d->n[component] * k_ring_ground_probe_height;
					point3f world;
					if (!path_node_point_to_world(record->point.output_index, &point, &world))
						world = point;
					s_pathfinding_data *volatile saved_pathfinding = NULL;
					structure = (s_record_pathfinding_view *)g_loaded_level_section;
					if (structure->count > 0)
						saved_pathfinding = structure->pathfinding;
					entry->sector_index = path_probe_ground_along_axis(g_real_math_up3d, &world, (long *)&entry->location, (s_collision_test_result *)&collision);
					point3f const &contact = collision.point;
					vector3f const *up = g_real_math_up3d;
					point.x = up->i * k_ring_cluster_probe_height + contact.x;
					point.y = up->j * k_ring_cluster_probe_height + contact.y;
					point.z = up->k * k_ring_cluster_probe_height + contact.z;
					long leaf_index = bsp3d_find_leaf((s_bsp3d *)g_structure_collision_bsp, 0, &point);
					if (leaf_index != NONE)
						entry->cluster_index = ((s_bsp_leaf_clusters_view *)g_loaded_level_section)->entries[leaf_index].cluster_index;
					if (entry->cluster_index != NONE)
					{
						entry->flags |= k_firing_position_standing_flag;
						entry->direction.i = 0.0f;
						entry->direction.j = k_half_pi;
						entry->area_index = NONE;
						((short *)record->marker_types)[record->count] = _cover_pose_none;
						location_entry_activate(record->active, record->count);
						if (++record->count == k_dynamic_firing_point_limit)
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

// An actor in a vehicle drops the owner. Otherwise, attaching to its rings adds eight seconds
// to the wait for actor_update_squad_reassignment. A failed update detaches the actor.
// After over five seconds of failed attachment tests, the actor drops the owner and clears the wait.
// @retail 0x26dde0
void __stdcall dynamic_firing_points_update_actor(long actor_index)
{
	s_location_record_actor_view *actor = (s_location_record_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_location_record_actor_view));
	if (actor->owner_index != NONE)
	{
		if (((s_actor_view *)actor)->vehicle_index != NONE)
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
				record_index = dynamic_firing_points_find(actor->owner_index, _dynamic_firing_set_rings);
				if (record_index == NONE)
					record_index = dynamic_firing_points_generate_rings(*(long volatile *)&actor->owner_index);
				if (record_index != NONE)
				{
					dynamic_firing_points_attach_actor(record_index, actor_index);
					((s_actor_view *)actor)->reassignment_ticks += g_game_time_globals->ticks_per_second * k_ring_attach_reassignment_delay_seconds;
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
		if ((real)actor->update_count * g_game_time_globals->seconds_per_tick > k_dynamic_attach_failure_timeout_seconds)
		{
			dynamic_firing_points_set_owner(actor_index, NONE);
			((s_actor_view *)actor)->reassignment_ticks = 0;
		}
	}
}
