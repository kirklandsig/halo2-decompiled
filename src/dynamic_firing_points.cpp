// @flags /O2 /Ob1 /arch:SSE /Gr
// Actors share firing positions around an object. The game can trace rings around its
// base or project individual cover markers into reachable pathfinding sectors.
// A set holds the positions for one object. An s_reference identifies one position in a set.
// A marker gives a pose on the model. A sector is a walkable patch of ground.
// Start at dynamic_firing_points_update_actor, at the end. actor_collect_object_cover_positions uses the markers.

#include "angles.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "object_datum.h"
#include "path_sector_traces.h"
#include "slot_handler.h"
#include "path_point_positions.h"
#include "vector_magnitudes.h"
#include "path_node_bindings.h"
#include "breakable_surface_groups.h"
#include "globals.h"
#include "data_array.h"
#include "firing_position_ownership.h"
#include "object_markers.h"
#include "axis_rotation.h"
#include "dynamic_firing_points.h"
#include "ai_path_locations.h"
#include "object_attachment.h"
#include "actor_unit_management.h"
#include "actor_path_maneuvers.h"
#include "record_pool.h"
#include "object_queries.h"
#include "structure_cluster_portals.h"
#include "quaternion_and_segment_math.h"
#include "object_tag_definitions.h"
#include "collision_result.h"
#include "structure_geometry.h"
#include "bit_vector.h"
#include "tag_links.h"

enum
{
	_cover_pose_none = 0,
	_cover_pose_right = 1,
	_cover_pose_left = 2,
	_cover_pose_center = 3,
	_marker_cover_left = 0x100006c0,
	_marker_cover_right = 0x110006c1,
	_marker_cover_center = 0x0b0006c2,
	k_ring_count = 2,
	k_ring_spoke_count = 8
};

#define k_object_ai_allows_cover_flag 4
#define k_cover_up_alignment_minimum 0.9f
#define k_cover_forward_alignment_minimum 0.99f
#define k_cover_drift_distance_squared_limit 0.0025000002f
#define k_rings_drift_distance_squared_limit 0.040000003f
#define k_cover_marker_side_offset 0.25f
#define k_cover_marker_back_offset 0.15f
#define k_dynamic_attach_maximum_speed 0.1f
#define k_dynamic_attach_maximum_distance 15.0f
#define k_marker_cluster_probe_height 0.05f
#define k_eighth_pi 0.3926991f
#define k_inner_ring_radius_scale 1.2
#define k_ring_ground_probe_height 0.5f
#define k_ring_cluster_probe_height 0.1f
#define k_ring_attach_reassignment_delay_seconds 8
#define k_dynamic_attach_failure_timeout_seconds 5.0f

#define DYNAMIC_FIRING_SET_GET(index) \
	((s_dynamic_firing_set *)(g_ai_dynamic_firing_points->data + ((index) & k_record_pool_index_mask) * sizeof(s_dynamic_firing_set)))

// Detaches the actor and releases its position claims, including any scenario claim.
// The actor keeps the owner for a later retry.
// The last user frees the set.
// @retail 0x26dc20
void dynamic_firing_points_detach_actor(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long record_index = actor->location_record_index;
	actor_release_position_claims(actor_index, true);
	actor->location_record_index = NONE;
	s_dynamic_firing_set *record = DYNAMIC_FIRING_SET_GET(record_index);
	if (--record->users == 0)
		record_pool_release(g_ai_dynamic_firing_points, record_index);
}

// Sets the object whose firing points the actor uses, or NONE. A change takes the actor off its old set.
// @retail 0x26def0
void dynamic_firing_points_set_owner(long actor_index, long owner_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->location_record_owner_index != owner_index)
	{
		if (actor->location_record_index != NONE)
			dynamic_firing_points_detach_actor(actor_index);
		actor->location_record_owner_index = owner_index;
		actor->location_record_failed_update_ticks = 0;
	}
}

// Returns the index of a new empty set of firing points for an object. Saves the root object's ground point and sector
// and the owner's own axes in world space. Returns NONE if there is no ground sector or the pool is full.
// @retail 0x26d3f0
long dynamic_firing_points_allocate(long object_index, short type)
{
	long result = NONE;
	long sector_index = NONE;
	s_path_node_position location;
	vector3f up, forward;
	// Both ground lookups use only the point part of s_location_view. The sector goes in a separate local.
	path_find_root_ground_point(object_index, &sector_index, (s_location_view *)&location);
	if (sector_index != NONE)
	{
		result = record_pool_allocate(g_ai_dynamic_firing_points);
		if (result != NONE)
		{
			s_dynamic_firing_set *record = DYNAMIC_FIRING_SET_GET(result);
			record->owner = object_index;
			record->count = 0;
			record->users = 0;
			record->type = type;
			memset(record->active, 0, sizeof(record->active));
			object_get_facing_in_world(object_index, &forward, &up);
			record->point = location;
			record->sector_index = sector_index;
			record->up = up;
			record->forward = forward;
			record->valid = true;
			record->last_check_tick = g_game_time_globals->game_time;
		}
	}
	return result;
}

// Returns the index of a new set of 32 empty cover slots, or NONE if the set cannot be created.
// The object's first AI property must allow cover. The root object must have a ground sector,
// and the pool must have a free record.
// @retail 0x26d500
long dynamic_firing_points_create_cover(long object_index)
{
	s_object_definition *tag =
		(s_object_definition *)g_tag_instances[object_get(object_index)->tag_index & k_tag_index_mask].bytes;
	long result = NONE;
	if (tag->ai_properties.count > 0 &&
		(((s_object_ai_properties *)tag->ai_properties.address)->flags_low & k_object_ai_allows_cover_flag))
	{
		result = dynamic_firing_points_allocate(object_index, _dynamic_firing_set_cover);
		if (result != NONE)
		{
			s_dynamic_firing_set *record = DYNAMIC_FIRING_SET_GET(result);
			record->count = k_dynamic_firing_point_limit;
		}
	}
	return result;
}

// Returns true if the set passed its last check or was just created.
// Checks at most once per tick. Deleting the owner leaves the cached result unchanged
// until the next check. The owner must exist and the root object's ground point must
// still have a sector. The point must stay within 0.05 units of its original position
// for cover or 0.2 for rings. For cover, the owner's up and forward axes must also stay
// within about 26 and 8 degrees of their original directions, respectively.
// @retail 0x26dc90
bool dynamic_firing_set_is_valid(long record_index)
{
	s_dynamic_firing_set *record = DYNAMIC_FIRING_SET_GET(record_index);
	bool result;
	if (g_game_time_globals->game_time > record->last_check_tick)
	{
		long owner = record->owner;
		record->valid = false;
		if (owner != NONE)
		{
			vector3f up, forward;
			object_get_facing_in_world(owner, &forward, &up);
			if (record->type != _dynamic_firing_set_cover ||
				(!(dot3f(&record->up, &up) < k_cover_up_alignment_minimum) &&
				!(dot3f(&record->forward, &forward) < k_cover_forward_alignment_minimum)))
			{
				real maximum_drift_squared = record->type == _dynamic_firing_set_cover
					? k_cover_drift_distance_squared_limit : k_rings_drift_distance_squared_limit;
				long sector_index;
				s_path_node_position location;
				path_find_root_ground_point(owner, &sector_index, (s_location_view *)&location);
				if (sector_index != NONE && path_point_distance_squared(&location, &record->point) <= maximum_drift_squared)
				{
					record->valid = true;
					result = true;
					goto update_time;
				}
			}
		}
		result = false;
update_time:
		record->last_check_tick = g_game_time_globals->game_time;
		return result;
	}
	return record->valid;
}

CHECK_OFFSET(s_object_marker, matrix.left, 0x48);
CHECK_OFFSET(s_object_marker, matrix.up, 0x54);
CHECK_OFFSET(s_object_marker, matrix.position, 0x60);

// Returns true if the horizontal path from the root object's stored ground point to the proposed firing point tests
// clear. The caller still checks the returned sector. The point stays at the cover marker's height. The right pose
// steps along the marker's horizontal left axis, the left pose steps against it and the center pose has no side offset.
// All three step back along the marker's projected up axis.
// @retail 0x26e180
bool dynamic_firing_points_project_marker(long record_index, s_object_marker const *marker, short pose,
	point3f *output_world_point, s_path_node_position *output, long *output_sector)
{
	bool result = false;
	s_dynamic_firing_set *record = DYNAMIC_FIRING_SET_GET(record_index);
	if (record->type == _dynamic_firing_set_cover)
	{
		// Even the center pose requires a usable horizontal left axis.
		vector3f direction = marker->matrix.left;
		direction.k = 0.0f;
		if (vector3f_normalize_get_length(&direction) > 0.0f)
		{
			point3f point;
			real x, y, z;
			switch (pose)
			{
			case _cover_pose_right:
				x = direction.i * k_cover_marker_side_offset + marker->matrix.position.x;
				y = direction.j * k_cover_marker_side_offset + marker->matrix.position.y;
				z = direction.k * k_cover_marker_side_offset + marker->matrix.position.z;
				break;
			case _cover_pose_left:
				x = marker->matrix.position.x - direction.i * k_cover_marker_side_offset;
				y = marker->matrix.position.y - direction.j * k_cover_marker_side_offset;
				z = marker->matrix.position.z - direction.k * k_cover_marker_side_offset;
				break;
			case _cover_pose_center:
				point = marker->matrix.position;
				x = point.x;
				y = point.y;
				z = point.z;
				break;
			default:
				pose = NONE;
				break;
			}
			if (pose != NONE)
			{
				vector3f marker_up = marker->matrix.up;
				point.x = marker_up.i * k_cover_marker_back_offset + x;
				point.y = marker_up.j * k_cover_marker_back_offset + y;
				point.z = z;

				// Test reachability in the same coordinate system as the owner's ground point.
				short binding_index = record->point.binding_index;
				if (path_node_point_from_world(binding_index, &point, &output->point))
				{
					output->binding_index = binding_index;
					if (path_find_reachable_sector(&record->point.point, &output->point, record->sector_index, output_sector))
					{
						if (output_world_point)
							*output_world_point = point;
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

// Returns the first matching set index for this object and type, or NONE.
// @retail 0x26db50
long dynamic_firing_points_find(long owner, short type)
{
	long result = NONE;
	// The pool walk reads the owner through a pointer to its stack slot to match the original's code.
	long const *owner_reference = &owner;
	s_record_pool_iterator iterator;
	iterator.data = g_ai_dynamic_firing_points;
	iterator.index = NONE;
	s_dynamic_firing_set *record;
	while ((record = (s_dynamic_firing_set *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (record->owner == *owner_reference && record->type == type)
		{
			result = iterator.datum_index;
			break;
		}
	}
	return result;
}

// Counts the actor as a user of this set unless already attached. The caller releases any old set.
// @retail 0x26dbd0
void dynamic_firing_points_attach_actor(long record_index, long actor_index)
{
	s_dynamic_firing_set *record = DYNAMIC_FIRING_SET_GET(record_index);
	s_actor_view *actor = actor_get(actor_index);
	if (actor->location_record_index != record_index)
	{
		actor->location_record_index = record_index;
		record->users++;
	}
}

// Returns the firing point that a dynamic reference names, or null if its slot is inactive. The low 15 bits
// of block_or_type must name a live set. The lookup does not check this.
// @retail 0x26e030
s_firing_position_definition_view *__stdcall dynamic_firing_points_get_entry(s_reference reference)
{
	s_firing_position_definition_view *result = NULL;
	long index = reference.entry_index;
	s_dynamic_firing_set *record =
		&((s_dynamic_firing_set *)g_ai_dynamic_firing_points->data)[reference.block_or_type & k_dynamic_firing_set_index_mask];
	if (index >= 0 && index < record->count && (record->active[index >> (long)k_bit_vector_dword_shift] &
		(1 << (index & (long)k_bit_vector_dword_mask))))
		result = &record->entries[index];
	return result;
}

// Returns true if the actor is close enough to the root object's bounds center and either
// the root moves slowly enough or ignore_speed is set.
// NONE returns false. Any other object index must name a live object.
// An actor already using the set can skip the speed test.
// @retail 0x26df40
bool dynamic_firing_points_can_attach(long actor_index, long object_index, bool ignore_speed)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (object_index != NONE)
	{
		long root_index = object_get_root(object_index);
		s_object_common_datum *root = OBJECT_DATUM_AT(root_index);
		if (ignore_speed || sqrt(length_sq3f(&root->linear_velocity)) < k_dynamic_attach_maximum_speed)
		{
			point3f center = root->bounds_center;
			vector3f delta;
			vector3d_from_points3d(&center, &actor->position, &delta);
			if (sqrt(delta.j * delta.j + (delta.i * delta.i + delta.k * delta.k)) < k_dynamic_attach_maximum_distance)
				result = true;
		}
	}
	return result;
}

// Copy the path point before setting the flags in its last two bytes. Using
// s_firing_position_definition_view here changes the code for both markers and rings.
struct s_dynamic_firing_position
{
	union
	{
		s_path_node_position point;
		struct
		{
			byte position_and_binding[0xe];
			word flags;
		};
	};
	short area_index;
	short cluster_index;
	long sector_index;
	vector2f facing_angles;
};
CHECK_SIZE(s_dynamic_firing_position, 0x20);
CHECK_OFFSET(s_dynamic_firing_position, flags, 0xe);
CHECK_OFFSET(s_dynamic_firing_position, facing_angles, 0x18);

// Returns true if the firing point slot is active.
// These shifts use the unsigned high bit when the last marker is active.
PRIVATE __forceinline bool location_entry_active(dword const *bits, long index)
{
	return (bits[index >> (long)k_bit_vector_dword_shift] & (1UL << (index & (long)k_bit_vector_dword_mask))) != 0;
}

// Marks the firing point slot as active.
PRIVATE __forceinline void location_entry_activate(dword *bits, long index)
{
	bits[index >> (long)k_bit_vector_dword_shift] |= 1UL << (index & (long)k_bit_vector_dword_mask);
}

// Returns true if it adds the firing point or the slot is already in use.
// Leaves an occupied slot unchanged. Returns false for an invalid index.
// For a new point, the game looks up the region of the level (cluster) 0.05 units above it.
// The lookup fails if it finds no leaf in the collision tree or the leaf has no cluster.
// @retail 0x26d9c0
bool dynamic_firing_points_add_marker(long record_index, s_path_node_position const *point, short entry_index,
	short pose, long sector_index, vector3f const *direction)
{
	s_dynamic_firing_set *record = DYNAMIC_FIRING_SET_GET(record_index);
	bool result = false;
	if (entry_index >= 0 && entry_index < k_dynamic_firing_point_limit)
	{
		if (!location_entry_active(record->active, entry_index))
		{
			s_dynamic_firing_position *entry = (s_dynamic_firing_position *)&record->entries[entry_index];
			point3f position;
			path_point_get_world_position(point, &position);
			position.x = g_real_math_up3d->i * k_marker_cluster_probe_height + position.x;
			position.y = g_real_math_up3d->j * k_marker_cluster_probe_height + position.y;
			position.z = g_real_math_up3d->k * k_marker_cluster_probe_height + position.z;
			long leaf_index = bsp3d_find_leaf((s_bsp3d *)g_structure_collision_bsp, 0 /* root */, &position);
			if (leaf_index == NONE)
				goto done;
			// Both cluster lookups read the leaf's cluster_index as an unsigned word before testing entry->cluster_index.
			entry->cluster_index = (word)g_loaded_level_section->leaves[leaf_index].cluster_index;
			if (entry->cluster_index == NONE)
				goto done;
			location_entry_activate(record->active, entry_index);
			entry->sector_index = sector_index;
			entry->point = *point;
			entry->flags = 0;
			entry->area_index = NONE;
			if (direction)
				vector3f_get_yaw_and_pitch(&entry->facing_angles, direction);
			else
			{
				entry->facing_angles.i = 0.0f;
				entry->facing_angles.j = 0.0f;
			}
			entry->flags |= k_firing_position_standing_flag;
			long pose_index = pose;
			dword flags = entry->flags;
			if (pose_index > _cover_pose_none && pose_index <= _cover_pose_center)
				entry->flags = (word)(flags | k_firing_position_cover_flag | k_firing_position_faces_up_flag);
			record->marker_types[entry_index] = pose;
		}
		result = true;
	}
done:
	return result;
}

// Collects up to capacity cover markers from an object and returns their number. Left poses come first,
// then right and center. The caller can omit the pose array. Even a failed search can write the first marker slot.
// @retail 0x26e090
short __stdcall dynamic_firing_points_collect_markers(long object_index, s_object_marker *markers,
	short *types, short capacity)
{
	short count = object_find_markers(object_index, _marker_cover_left, markers, capacity, false);
	if (types)
	{
		for (short i = 0; i < count; ++i)
			types[i] = _cover_pose_left;
	}
	if (count < capacity)
	{
		short added = object_find_markers(object_index, _marker_cover_right, markers + count, capacity - count, false);
		if (types)
		{
			for (short i = count; i < count + added; ++i)
				types[i] = _cover_pose_right;
		}
		count += added;
		if (count < capacity)
		{
			added = object_find_markers(object_index, _marker_cover_center, markers + count, capacity - count, false);
			if (types)
			{
				for (short i = count; i < count + added; ++i)
					types[i] = _cover_pose_center;
			}
			count += added;
		}
	}
	return count;
}

// Returns the index of two rings of firing points around an object, or NONE if allocation fails.
// Each outer spoke falls between two inner spokes.
// Only clear traces reach the ground probe. The set can be returned with no active points.
// The local order and unused saved_pathfinding match the original's code.
// @retail 0x26d570
long dynamic_firing_points_generate_rings(long object_index)
{
	long result = dynamic_firing_points_allocate(object_index, _dynamic_firing_set_rings);
	if (result != NONE)
	{
		s_dynamic_firing_set *record = DYNAMIC_FIRING_SET_GET(result);
		real radius = object_get(object_index)->bounds_radius;
		long sector_index = record->sector_index;
		long ring = 0;
		long rings_remaining = k_ring_count;
		do
		{
			for (short spoke = 0; spoke < k_ring_spoke_count; spoke++)
			{
				// Place each outer spoke halfway between two inner spokes.
				vector3f direction = *g_real_math_forward3d;
				real angle = (real)spoke * k_quarter_pi + (real)ring * k_eighth_pi;
				real sine = (real)sin(angle);
				real cosine = (real)cos(angle);
				vector3d_rotate_about_axis(&direction, g_real_math_up3d, sine, cosine);

				// Discard spokes blocked before they reach the ring.
				s_structure_bsp_tag *structure = g_loaded_level_section;
				s_pathfinding_data *pathfinding = NULL;
				if (structure->pathfinding_count > 0)
					pathfinding = structure->pathfinding;
				s_path_trace_result trace;
				point3f *origin = &record->point.point;
				if (!path_trace_sectors(pathfinding, origin, sector_index, NONE, &direction,
					(real)((double)radius * k_inner_ring_radius_scale + (real)ring * radius), NULL,
					&trace) && !trace.blocked)
				{
					// Raise the trace endpoint half a unit before converting it to world space.
					// path_probe_ground_along_axis starts another half unit above the supplied point.
					real trace_distance = trace.distance;
					point3f point;
					real_point3d_set(&point, direction.i * trace_distance + origin->x,
						direction.j * trace_distance + origin->y, direction.k * trace_distance + origin->z);
					s_collision_test_result collision;
					collision.material_type = NONE;
					s_dynamic_firing_position *entry = (s_dynamic_firing_position *)&record->entries[record->count];
					for (long component = 0; component < (long)NUMBEROF(point.n); ++component)
						point.n[component] += g_real_math_up3d->n[component] * k_ring_ground_probe_height;
					point3f world;
					if (!path_node_point_to_world(record->point.binding_index, &point, &world))
						world = point;
					s_pathfinding_data *volatile saved_pathfinding = NULL;
					structure = g_loaded_level_section;
					if (structure->pathfinding_count > 0)
						saved_pathfinding = structure->pathfinding;
					// The probe writes the ground contact into entry->point.
					// On a miss it writes the supplied world point and returns NONE.
					entry->sector_index = path_probe_ground_along_axis(g_real_math_up3d, &world,
						&entry->point, &collision);

					// The cluster probe starts just above the hit or, on a miss, just above the end of the ground probe.
					point3f const &contact = collision.point;
					vector3f const *up = g_real_math_up3d;
					point.x = up->i * k_ring_cluster_probe_height + contact.x;
					point.y = up->j * k_ring_cluster_probe_height + contact.y;
					point.z = up->k * k_ring_cluster_probe_height + contact.z;
					long leaf_index = bsp3d_find_leaf((s_bsp3d *)g_structure_collision_bsp, 0 /* root */, &point);
					if (leaf_index != NONE)
						entry->cluster_index = (word)g_loaded_level_section->leaves[leaf_index].cluster_index;

					// A missing leaf leaves cluster_index untouched. A fresh slot starts at zero,
					// which passes this test. A previous rejection can have left NONE here.
					if (entry->cluster_index != NONE)
					{
						entry->flags |= k_firing_position_standing_flag;
						entry->facing_angles.i = 0.0f;
						entry->facing_angles.j = k_half_pi;
						entry->area_index = NONE;
						record->marker_types[record->count] = _cover_pose_none;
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

// Checks the actor's current set of firing points or tries to attach it to the owner's rings.
// An actor in a vehicle drops the owner. Attaching to the rings delays squad reassignment.
// A failed update detaches the actor. Passing the attachment test resets the failure count even if allocation fails.
// @retail 0x26dde0
void __stdcall dynamic_firing_points_update_actor(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->location_record_owner_index != NONE)
	{
		if (actor->vehicle_index != NONE)
		{
			dynamic_firing_points_set_owner(actor_index, NONE);
			return;
		}
		bool has_record = actor->location_record_index != NONE;
		bool valid = dynamic_firing_points_can_attach(actor_index, actor->location_record_owner_index, has_record);
		if (valid)
		{
			long record_index = actor->location_record_index;
			actor->location_record_failed_update_ticks = 0;
			if (record_index == NONE)
			{
				record_index = dynamic_firing_points_find(actor->location_record_owner_index,
					_dynamic_firing_set_rings);
				// The original compiler reloads the owner after searching the pool.
				if (record_index == NONE)
					record_index = dynamic_firing_points_generate_rings(
						*(long volatile *)&actor->location_record_owner_index);
				if (record_index != NONE)
				{
					dynamic_firing_points_attach_actor(record_index, actor_index);
					actor->reassignment_ticks += g_game_time_globals->ticks_per_second *
						k_ring_attach_reassignment_delay_seconds;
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
		if (actor->location_record_index != NONE)
			dynamic_firing_points_detach_actor(actor_index);
		// A failed allocation or validity check starts the count at one. Only failed attachment
		// tests let it grow past five seconds.
		++actor->location_record_failed_update_ticks;
		if ((real)actor->location_record_failed_update_ticks * g_game_time_globals->seconds_per_tick >
			k_dynamic_attach_failure_timeout_seconds)
		{
			dynamic_firing_points_set_owner(actor_index, NONE);
			actor->reassignment_ticks = 0;
		}
	}
}

s_record_pool *g_ai_dynamic_firing_points;

// Clears the owner of each dynamic firing point set that belonged to the deleted object.
// @retail 0x26e370
void dynamic_firing_points_on_object_deleted(long object_index)
{
	s_record_pool_iterator iterator;
	s_dynamic_firing_set *record;

	iterator.data = g_ai_dynamic_firing_points;
	iterator.index = NONE;
	while ((record = (s_dynamic_firing_set *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (record->owner == object_index)
			record->owner = NONE;
	}
}
