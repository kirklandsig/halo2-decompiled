// @flags /O2 /arch:SSE /Gr
/* Groups physics contacts into impacts so that nearby contacts can share sounds and effects.
   Each physics component holds the bodies of one object. The other side of a contact can be the level.
   A model's joints and a vehicle's friction points, such as its wheels, make impacts too.
   A hit can produce a single burst. Sliding and rolling can keep a sound or effect going.
   A tag identifies a sound or effect definition. Only continuous sounds and effects keep
   their handles on the impact.
   Start at impacts_update, near the end, which runs each running tick. It assigns contacts to impacts,
   calls impact_update for active impacts, merges neighbors and ranks the impacts for the next time room is short.
   impact_type_update tells hits from sliding and rolling. impact_update_sounds_and_effects plays them.
   The last function tells the sound code where a looping sound plays. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "port_differences.h"
#include "model_tag.h"
#include "globals.h"
#include "data_array.h"
#include "record_pool_slot.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "physlib_components.h"
#include "impacts.h"
#include "object_datum.h"
#include "player_datum.h"
#include "object_queries.h"
#include "object_markers.h"
#include "object_tag_definitions.h"
#include <math.h>
#include <string.h>
#include "array_sort.h"
#include "layout_checks.h"
#include "physics_model_blocks.h"
#include "physlib_component_impact_list.h"
#include "game_state_module_callbacks.h"
#include "sound_sources.h"
#include "effects.h"
#include "string_handles.h"
#include "physlib_component_main_body.h"
#include "simulation_entity_create.h"
#include "vector_magnitudes.h"
#include "physlib_component_constraint_body_indices.h"
#include "matrix4x3.h"
#include "game_time.h"
#include "object_looping_sound_playback.h"
#include "vector3d_compression.h"
#include "sound_play_requests.h"
#include "material_impact_response.h"
#include "structure_location.h"
#include "location_queries.h"
#include "effect_instances.h"
#include "physlib_component_impacts.h"
#include "value_limits.h"

// The groups of impacts by what touches. Each sets the impulse and speed that make a hit and the impulse for
// full strength.
enum e_impact_physics_type
{
	_impact_biped_or_creature = 0,
	_impact_two_free_bodies = 1,
	_impact_default = 2
};

// Names of markers, as string handles. The first labels the contact point for the effects started here.
// The second is the place on a vehicle's model where a sound shared by several friction points plays.
enum
{
	_marker_impact_effect = 0x600022b,
	_marker_shared_impact_sound = 0x60005bd
};

enum
{
	// The scan includes this count, so it checks up to 33 components per update.
	k_impact_scan_last_count = 0x20,
	k_impact_component_b_faster_flag = 2, // s_impact::flags
	k_maximum_sound_center_body_level = 3,
	k_impact_peak_speed_ticks = 3,
	k_impact_peak_delay_ticks = 1,
	k_impact_hit_holdoff_ticks = 2,
	k_impact_loop_wait_ticks = 2,
	// Saturated signed-byte timers; 0x7f starts past every holdoff window.
	k_impact_timer_limit = 0x7e,
	k_impact_timer_initial = 0x7f
};

// An impact's priority starts at the squared distance to the nearest local camera, capped at 25,000,000.
// Without a local player it starts at the cap. A loop or effect handle multiplies it by 1.5.
// Here a new impact can replace one whose priority is more than 1.1 times its own squared distance.
#define k_impact_distance_squared_limit 25000000.0f
#define k_impact_replacement_distance_squared_scale 1.1f
#define k_playing_impact_priority_scale 1.5f
#define k_impact_close_distance_squared 0.25f
#define k_impact_match_distance_squared 16.0f
#define k_impact_merge_distance_squared 4.0f
#define k_impact_reference_axis_alignment 0.9f
#define k_impact_minimum_tangent_length 0.001f
#define k_real_maximum 3.4028235e+38f

#define k_impact_repeat_seconds 0.2f
#define k_impact_repeat_strength_ratio 1.3f
#define k_impact_inactive_seconds 0.2f
#define k_impact_mode_hold_seconds 0.5f
#define k_impact_mode_change_seconds 0.3f
#define k_impact_roll_level_limit 0.5f
#define k_impact_roll_override_strength 0.25f

#define k_impact_biped_or_creature_minimum_impulse 1.0f
#define k_impact_biped_or_creature_maximum_impulse 5.0f
#define k_impact_two_free_bodies_minimum_impulse 0.05f
#define k_impact_two_free_bodies_maximum_impulse 0.5f
#define k_impact_default_minimum_impulse 0.3f
#define k_impact_default_maximum_impulse 2.0f
#define k_impact_biped_or_creature_hit_speed 1.0f
#define k_impact_default_hit_speed 0.5f
#define k_impact_angular_speed_squared_threshold 2.4674013f
#define k_impact_minimum_motion_speed 0.05f
#define k_impact_negligible_slip_speed 0.001f
#define k_friction_point_full_roll_speed 7.0f
#define k_contact_full_roll_speed 0.5f
#define k_impact_full_slide_speed 4.0f
#define k_friction_point_roll_ratio 8.0f
#define k_contact_roll_ratio 1.25f
#define k_physlib_contact_margin_default 0.0328f

// Compares two pairs of materials. The class holds no data.
class c_impact_material_comparator
{
public:
	static bool impact_has_same_materials(long impact_definition_index,
		c_surface_material_index impact_material_a, c_surface_material_index impact_material_b,
		c_surface_material_index contact_material_a, c_surface_material_index contact_material_b);
};

// Returns the object's header, which holds its type and the address of its data.
PRIVATE inline s_object_header_datum *impact_object_header_get(long object_index)
{
	return (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
}

long g_impact_lowest_sorted_position;
// Impact indices with the lowest priority value first. Deleting an impact leaves NONE in its slot until the next sort.
long g_impacts_by_priority[k_maximum_impacts];

// Normals less than about 58 degrees apart count as aligned. The original works this out when the game starts, as the
// cosine of 45 radians, and so do the PC version and the whole-game build. The build that the single functions are
// checked in takes the result, which saves it a call at the start.
#define k_impact_matching_angle_radians 45.0
#define k_impact_matching_cosine 0.52532196f
real g_impact_matching_normal_cosine =
	PORT_OR_CONSOLE((real)cos(k_impact_matching_angle_radians), k_impact_matching_cosine);

// Returns a time in seconds as a number of game ticks, rounded with the current x87 rounding mode.
PRIVATE inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

// Returns the local user's camera view, or null for NONE or without a loaded level section.
PRIVATE inline s_camera_observer_view *local_player_get_observer_view(long local_index)
{
	s_camera_observer_view *result = NULL;

	if (local_index != NONE && g_scenario_loaded_structure != NONE)
	{
		s_camera_observer_state_view *camera = &g_camera_observer_cameras[local_index];
		result = &camera->view;
	}
	return result;
}

// The parameters for starting an effect. The effect system reads the same block as s_effect_parameters.
// This copy has signed longs for the flags and source, as impact_effect_data_initialize writes them.
struct s_effect_new_data
{
	long flags;
	long tag_index;
	long object_index;
	s_effect_owner owner;
	short node_index;
	byte unknown1a[2];
	s_effect_marker const *markers;
	long marker_count;
	vector3f velocity;
	long marker_name;
	long scale_a_function;
	long scale_b_function;
	short tint_color_index;
	byte unknown3e[2];
	real scale_a;
	real scale_b;
	point3f const *tint_color;
	vector3f const *direction;
	long const *spawn_extents;
	dword light_color;
	dword surface_color;
	long source;
};

CHECK_SIZE(s_effect_new_data, sizeof(s_effect_parameters));
CHECK_OFFSET(s_effect_new_data, owner, offsetof(s_effect_parameters, owner));
CHECK_OFFSET(s_effect_new_data, markers, offsetof(s_effect_parameters, markers));
CHECK_OFFSET(s_effect_new_data, velocity, offsetof(s_effect_parameters, velocity));
CHECK_OFFSET(s_effect_new_data, tint_color, offsetof(s_effect_parameters, tint_color));
CHECK_OFFSET(s_effect_new_data, direction, offsetof(s_effect_parameters, direction));
CHECK_OFFSET(s_effect_new_data, spawn_extents, offsetof(s_effect_parameters, spawn_extents));
CHECK_OFFSET(s_effect_new_data, source, offsetof(s_effect_parameters, source));

// The start of a joint in the physics model, the same for all six types. Each node has a frame for the joint.
// A joint to the world has no second node. Its second frame comes from the first frame in world coordinates.
// link_index selects the joint's s_physics_link, or NONE.
// That link can also override friction for a limited hinge or ragdoll joint.
struct s_impact_joint
{
	long unknown00;
	short node_a;
	short node_b;
	transform4x3f frame_a;
	transform4x3f frame_b;
	short link_index;
	byte unknown72[6];
};
CHECK_OFFSET(s_impact_joint, link_index, 0x70);
CHECK_SIZE(s_impact_joint, 0x78);

void impact_update_sounds_and_effects(long impact_index, long rigid_body_index_a,
	long rigid_body_index_b, s_impact *impact);

// Returns the impact in the pool slot named by the low bits of its index.
PRIVATE inline s_impact *impact_get(long impact_index)
{
	return &((s_impact *)g_impacts->data)[impact_index & k_record_pool_index_mask];
}

// Returns the bytes of a tag, which the caller casts to the tag's own record.
PRIVATE inline byte *impact_tag_get(long tag_index)
{
	return g_tag_instances[tag_index & k_tag_index_mask].bytes;
}

// Returns the object definition for a physics component. impact_object_definition_get does the same for
// the choice of materials. It is forced inline there to match the original's code.
PRIVATE inline byte *impact_component_definition_get(long component_index)
{
	return impact_tag_get(
		impact_object_header_get(physlib_component_get(component_index)->object_index)->object->definition_index);
}

// Returns true for rolling and sliding. Both can sustain an effect across ticks.
PRIVATE __forceinline bool impact_type_is_continuous(char type)
{
	return PIN(type, _impact_rolling, _impact_sliding) == type;
}

real g_physlib_contact_margin = k_physlib_contact_margin_default;

// Lets hits play and loops start or change. It stays true in the game.
// The console checker looks it up by its linker name in config/globals.csv.
#define g_impact_playback_enabled g_impacts_effects_enabled
bool g_impact_playback_enabled = true;

// Allocates the pools for impacts and the lists that link them to components.
// @retail 0x2263c0
void impacts_initialize(void)
{
	g_impacts = data_new_inlined("impacts", k_maximum_impacts, sizeof(s_impact), 0, g_memory_virtual_allocator);
	// The misspelled name is the original's.
	g_impact_arrays = data_new_inlined("impact arrarys", k_maximum_impacts, sizeof(s_physlib_impact_list),
		0, g_memory_virtual_allocator);
}

// Releases both impact pools.
// @retail 0x226440
void impacts_dispose(void)
{
	data_dispose(g_impacts);
	data_dispose(g_impact_arrays);
	g_impacts = NULL;
	g_impact_arrays = NULL;
}

// True if a contact and an impact join the same pair of materials, in either order.
// The definition index does not affect the match.
// @retail 0x227600
bool c_impact_material_comparator::impact_has_same_materials(
	long impact_definition_index,
	c_surface_material_index impact_material_a,
	c_surface_material_index impact_material_b,
	c_surface_material_index contact_material_a,
	c_surface_material_index contact_material_b)
{
	if (impact_material_a == contact_material_a && impact_material_b == contact_material_b ||
		impact_material_b == contact_material_a && impact_material_a == contact_material_b)
	{
		return true;
	}
	return false;
}

// Returns 1 if A has a larger priority value than B and goes after it, or 0 otherwise.
// The context is unused. Returning the result as a long matches the original's code.
// @retail 0x227350
long __stdcall impact_sort_compare(
	long impact_index_a,
	long impact_index_b,
	void *context)
{
	s_impact *impacts = (s_impact *)g_impacts->data;

	return impacts[impact_index_a & k_record_pool_index_mask].priority > impacts[impact_index_b & k_record_pool_index_mask].priority;
}

// Returns the impact index in the last priority slot as it stood on entry, or NONE for an empty list.
// If the slot was empty, the scan moves the cursor past trailing empty slots for the next call.
// This call still returns NONE.
// @retail 0x227390
long impacts_last_sorted(void)
{
	long index = g_impact_lowest_sorted_position;
	long result = NONE;

	if (index != NONE)
	{
		result = g_impacts_by_priority[index];
		while (index >= 0 && g_impacts_by_priority[index] == NONE)
		{
			g_impact_lowest_sorted_position = --index;
		}
	}
	return result;
}

// Returns true if the impact holds any looping sound or effect handle.
// @retail 0x22a0e0
bool impact_has_sounds_or_effects(
	s_impact *impact)
{
	return impact->looping_sound_a != NONE || impact->looping_sound_b != NONE ||
		impact->effect_a != NONE || impact->effect_b != NONE;
}

// Keeps the strongest pending impulse. For 0.2 seconds after a hit playback attempt,
// including the last rounded tick, a new peak must exceed 130 percent of that attempt's strength.
// @retail 0x229430
void impact_set_peak(
	s_impact *impact,
	real strength)
{
	if (!impact->has_pending_impulse || strength > impact->pending_impulse_strength)
	{
		if (impact->last_impulse_time == NONE ||
			game_time_clock_tick_count() - impact->last_impulse_time > game_seconds_to_ticks_round(k_impact_repeat_seconds) ||
			strength > impact->last_impulse_scale * k_impact_repeat_strength_ratio)
		{
			impact->has_pending_impulse = true;
			impact->pending_impulse_strength = strength;
		}
	}
}

// Returns the squared distance to the nearest local camera for use in ranking impacts.
// The limit is the square of 5,000 world units. With no local players, the function returns that limit.
// @retail 0x22a560
real impact_distance_squared_to_nearest_player(
	point3f const *point,
	long type)
{
	real result = k_impact_distance_squared_limit;
	s_record_pool_iterator iterator;
	s_player_datum *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->user_index != NONE)
		{
			s_camera_observer_view *view = local_player_get_observer_view(player->user_index);
			vector3f delta;
			real distance_squared;

			vector3d_from_points3d(point, &view->position, &delta);
			// The four identical cases match the original's code.
			switch (type)
			{
			case _impact_hit:
				distance_squared = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				break;
			case _impact_quiet:
				distance_squared = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				break;
			case _impact_rolling:
				distance_squared = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				break;
			case _impact_sliding:
				distance_squared = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				break;
			default:
				__assume(0);
			}
			result = MIN(distance_squared, result);
		}
	}
	return result;
}

// Returns true if B exists and its object moves faster than A's.
// @retail 0x2283e0
bool impact_component_b_is_faster(
	long component_a,
	long component_b)
{
	bool result = false;

	if (component_b != NONE)
	{
		s_object_common_datum *object_b = impact_object_header_get(physlib_component_get(component_b)->object_index)->object;
		s_object_common_datum *object_a = impact_object_header_get(physlib_component_get(component_a)->object_index)->object;

		result = length_sq3f(&object_b->linear_velocity) > length_sq3f(&object_a->linear_velocity);
	}
	return result;
}

// Returns whether the component belongs to a biped. The level has no component on its side of a contact.
PRIVATE inline bool impact_component_is_biped(long component_index)
{
	return component_index != NONE &&
		((1 << impact_object_header_get(physlib_component_get(component_index)->object_index)->type) & k_object_biped_flag);
}

// Returns true if every biped in the contact uses its physics model.
// Other object types pass this test. The level has no component and also passes.
// @retail 0x2276d0
bool impact_components_valid(
	long component_a,
	long component_b)
{
	bool a_is_biped = impact_component_is_biped(component_a);
	bool b_is_biped = impact_component_is_biped(component_b);
	bool a_valid = true;
	bool b_valid = true;

	if (a_is_biped)
		a_valid = TEST_FIELD_BIT(physlib_component_get(component_a)->uses_physics_model);
	if (b_is_biped)
		b_valid = TEST_FIELD_BIT(physlib_component_get(component_b)->uses_physics_model);
	return a_valid && b_valid;
}

// Copies a vehicle's ground contact, such as a wheel touching the road, to its impact.
// The friction point supplies the slip direction and speed above its sliding threshold.
// Braking or locking rules out rolling.
// @retail 0x22a440
void impact_set_contact(
	s_impact *impact,
	s_impact_data const *contact,
	vector3f const *slip_direction,
	real excess_slip_speed,
	bool braking_or_locked)
{
	impact->normal = contact->normal;
	impact->position = contact->position;
	impact->contact_impulse = 0.0f;
	impact->tangential_speed = excess_slip_speed;
	impact->motion_direction = *slip_direction;
	impact->is_braking_or_locked = braking_or_locked;
}

// Places a shared sound's impact at the vehicle's world position.
// At rest or nearly at rest, it uses the vehicle's forward direction.
// @retail 0x22a4b0
void impact_set_contact_from_component(
	s_impact *impact)
{
	s_physlib_component *component = physlib_component_get(impact->component_a);
	s_object_common_datum *object = impact_object_header_get(component->object_index)->object;

	impact->normal = object->up;
	object_get_world_position(component->object_index, &impact->position);
	impact->contact_impulse = 0.0f;
	impact->tangential_speed = 0.0f;
	impact->motion_direction = object->linear_velocity;
	if (vector3f_normalize_get_length(&impact->motion_direction) == g_math_real_zero)
		impact->motion_direction = object->forward;
}

// Returns true if the contact matches the impact without testing position or normals.
// Both must have the same sound sharing setting and the same materials in either order.
// For shared sounds that is enough. Other impacts also need the same component pair
// in either order, the same friction point index and the same joint type.
// The joint types are NONE without a joint. The joint index is ignored.
// @retail 0x227640
bool impacts_match(
	long impact_component_a,
	long impact_component_b,
	long contact_component_a,
	long contact_component_b,
	c_surface_material_index impact_material_a,
	c_surface_material_index impact_material_b,
	c_surface_material_index contact_material_a,
	c_surface_material_index contact_material_b,
	long impact_friction_point,
	long contact_friction_point,
	bool impact_shares_sound,
	bool contact_shares_sound,
	long impact_joint_type,
	long contact_joint_type)
{
	if (impact_shares_sound)
	{
		if (contact_shares_sound)
		{
			if (impact_material_a == contact_material_a && impact_material_b == contact_material_b ||
				impact_material_b == contact_material_a && impact_material_a == contact_material_b)
				goto matched;
		}
	}
	else if (!contact_shares_sound)
	{
		if ((impact_component_a == contact_component_a && impact_component_b == contact_component_b ||
			impact_component_a == contact_component_b && impact_component_b == contact_component_a) &&
			c_impact_material_comparator::impact_has_same_materials(NONE,
				impact_material_a, impact_material_b, contact_material_a, contact_material_b) &&
			impact_joint_type == contact_joint_type &&
			impact_friction_point == contact_friction_point)
			goto matched;
	}
	return false;
matched:
	return true;
}

// Returns the squared length of the vector.
// The helper is forced inline and adds each square separately to match the original's code.
PRIVATE __forceinline real vector3d_length_squared(vector3f const *vector)
{
	real length_squared = vector->i * vector->i;
	length_squared += vector->j * vector->j;
	length_squared += vector->k * vector->k;
	return length_squared;
}

// Returns true if the contact matches the impact and its components are valid.
// The two must pass impacts_match, and the contact's components must pass impact_components_valid.
// With position checking off, distance and normals do not matter.
// With it on, contacts closer than half a world unit need no normal test.
// From there to just under four units, their normals must also pass the alignment test.
// Callers can also test the impacts of the contact's component B. A match there stops them from
// creating a new impact, but they do not attach the contact to the impact they found.
// @retail 0x2274f0
bool impact_matches_data(
	s_impact *impact,
	s_impact_data const *contact,
	bool check_position)
{
	// The volatile read matches the original's code.
	unsigned long component_b = *(volatile long *)&contact->component_b;

	if (impacts_match(impact->component_a, impact->component_b, contact->component_a, component_b,
		impact->material_a, impact->material_b, contact->material_a, contact->material_b,
		impact->friction_point_index, contact->friction_point_index,
		impact->is_shared_sound, contact->is_shared_sound, impact->joint.type, contact->joint.type))
	{
		if (check_position)
		{
			vector3f delta;
			real distance_squared;

			vector3d_from_points3d(&impact->position, &contact->position, &delta);
			distance_squared = vector3d_length_squared(&delta);
			if (!(distance_squared < k_impact_close_distance_squared) &&
				(!(distance_squared < k_impact_match_distance_squared) ||
					!(dot3f(&impact->normal, &contact->normal) > g_impact_matching_normal_cosine)))
			{
				return false;
			}
		}
		if (impact_components_valid(contact->component_a, component_b))
			return true;
	}
	return false;
}

// Returns the dot product of two vectors. The contact calculation adds the products
// in reverse component order, k, j, i.
PRIVATE __forceinline real vector3d_dot_product(vector3f const *first, vector3f const *second)
{
	real dot = first->k * second->k;
	dot += first->j * second->j;
	dot += first->i * second->i;
	return dot;
}

/* Subtracts scale times the axis from the vector. impact_build_matrix supplies the dot product
   of the up and forward axes as the scale. Subtracting the projection leaves a forward
   direction tangent to the contact. */
PRIVATE __forceinline void vector3d_subtract_scaled(vector3f const *axis, vector3f *vector, real scale)
{
	vector3f projection;
	projection.i = scale;
	projection.i *= axis->i;
	projection.j = axis->j * scale;
	projection.k = axis->k * scale;
	vector->i -= projection.i;
	vector->j -= projection.j;
	vector->k -= projection.k;
}

/* Returns the object axis from which to build a tangent to the contact. This is the forward axis unless it is
   nearly parallel to the normal, where it would give a poor tangent. Then it is the up axis. */
PRIVATE __forceinline vector3f const *impact_choose_reference_axis(s_object_common_datum *object, vector3f const *normal)
{
	vector3f const *axis = &object->forward;
	real alignment = axis->k * normal->k;
	alignment += object->forward.j * normal->j;
	alignment += object->forward.i * normal->i;
	// The negated comparisons also select the up axis for an unordered result.
	if (!(alignment >= 0.0f))
		alignment = -alignment;
	if (!(alignment < k_impact_reference_axis_alignment))
		axis = &object->up;
	return axis;
}

// Builds two axes in the contact plane from the object's orientation and the contact normal.
// @retail 0x227810
void impact_build_matrix(
	long component_index,
	s_impact const *impact,
	matrix3x3 *matrix)
{
	s_physlib_component *component = physlib_component_get(component_index);
	s_object_header_datum *header = impact_object_header_get(component->object_index);
	s_object_common_datum *object = header->object;

	matrix->up = impact->normal;
	vector3f const *forward = impact_choose_reference_axis(object, &impact->normal);
	matrix->forward = *forward;
	real scale = vector3d_dot_product(&matrix->up, &matrix->forward);
	vector3d_subtract_scaled(&matrix->up, &matrix->forward, scale);
	vector3f_normalize_get_length(&matrix->forward);
	cross3f_staged(&matrix->up, &matrix->forward, &matrix->left);
	vector3f_normalize_get_length(&matrix->left);
}

// Returns the physics type that sets the hit thresholds. Free main bodies on both sides
// take precedence. A joint between two bodies of one component tests its main body twice.
// Otherwise a biped or creature on side A gets special thresholds only without a friction point.
// @retail 0x2273d0
long impact_get_physics_type(
	long friction_point_index,
	long component_b,
	long component_a)
{
	long result = _impact_default;

	if (friction_point_index == NONE &&
		((1 << impact_object_header_get(physlib_component_get(component_a)->object_index)->type) &
			(k_object_biped_flag | k_object_creature_flag)))
	{
		result = _impact_biped_or_creature;
	}
	if (component_a != NONE && component_b != NONE)
	{
		s_physlib_component *physlib_component_a = physlib_component_get(component_a);
		s_physlib_component *physlib_component_b = physlib_component_get(component_b);
		long rigid_body_index_a = physlib_component_main_rigid_body_index_get(physlib_component_a);
		long rigid_body_index_b = physlib_component_main_rigid_body_index_get(physlib_component_b);

		if (rigid_body_index_a != NONE && rigid_body_index_b != NONE &&
			!physlib_component_rigid_body_get(rigid_body_index_a, physlib_component_a)->m_fixed &&
			!physlib_component_a->rigid_body_keyframed(rigid_body_index_a) &&
			!physlib_component_rigid_body_get(rigid_body_index_b, physlib_component_b)->m_fixed &&
			!physlib_component_b->rigid_body_keyframed(rigid_body_index_b))
		{
			result = _impact_two_free_bodies;
		}
	}
	return result;
}

// Makes the key that names a joint by its type and its index in that type's block of the physics model.
PRIVATE inline s_physics_model_element_key physics_model_element_key_make(short type, short index)
{
	s_physics_model_element_key key;

	key.type = type;
	key.index = index;
	return key;
}

// Finds the rigid body indices that represent the impact on its two sides.
// A joint supplies its bodies. A friction point uses A's main body.
// Ordinary contacts supply the lowest index on each side. Missing bodies give NONE.
// @retail 0x227990
void impact_rigid_body_indices_get(
	s_impact const *impact,
	long impact_index,
	long *rigid_body_index_a,
	long *rigid_body_index_b)
{
	s_physlib_component *component = physlib_component_get(impact->component_a);
	long index;

	if (impact->joint.type != NONE)
	{
		long constraint_index = NONE;

		// A matching joint must exist. The last match wins.
		for (index = 0; index < component->constraints.size; index++)
		{
			s_physlib_component_constraint *constraint = &component->constraints.data[index];
			s_physics_model_element_key key = physics_model_element_key_make(constraint->constraint_type,
				constraint->definition_index);

			if (key.type == impact->joint.type && key.index == impact->joint.index)
			{
				constraint_index = index;
			}
		}
		physlib_component_constraint_body_indices_get(component, constraint_index, rigid_body_index_a, rigid_body_index_b);
	}
	else if (impact->friction_point_index != NONE)
	{
		*rigid_body_index_a = physlib_component_main_rigid_body_index_get(component);
		*rigid_body_index_b = NONE;
	}
	else
	{
		*rigid_body_index_a = NONE;
		*rigid_body_index_b = NONE;
		// Different contacts can supply the two lowest indices.
		for (index = 0; index < component->contacts.size; index++)
		{
			s_physlib_component_contact *contact = &component->contacts.data[index];

			if (contact->impact_index == impact_index)
			{
				if (*rigid_body_index_a == NONE || contact->rigid_body_index_a < *rigid_body_index_a)
				{
					*rigid_body_index_a = contact->rigid_body_index_a;
				}
				if (contact->component_b != NONE &&
					(*rigid_body_index_b == NONE || contact->rigid_body_index_b < *rigid_body_index_b))
				{
					*rigid_body_index_b = contact->rigid_body_index_b;
				}
			}
		}
	}
}

// Applies the frame's scale, rotation and translation to the contact point.
PRIVATE __forceinline void matrix4x3_map_contact_point(transform4x3f const *frame, point3f const *source, point3f *out)
{
	real scaled_x = source->x;
	real scaled_y = source->y;
	real scaled_z = source->z;
	if (frame->scale != 1.f)
	{
		scaled_x = frame->scale * scaled_x;
		scaled_y = frame->scale * scaled_y;
		scaled_z = frame->scale * scaled_z;
	}
	out->x = frame->up.i * scaled_z + frame->left.i * scaled_y + frame->forward.i * scaled_x + frame->position.x;
	real rotated_y = frame->up.j * scaled_z;
	rotated_y += frame->left.j * scaled_y;
	rotated_y += frame->forward.j * scaled_x;
	out->y = rotated_y + frame->position.y;
	out->z = frame->up.k * scaled_z + frame->left.k * scaled_y + frame->forward.k * scaled_x + frame->position.z;
}

// Saves the contact in each body's coordinates to follow its motion.
// A joint takes the first body's world position and leaves local positions unchanged.
// @retail 0x2281a0
void impact_local_positions_update(
	s_impact *impact,
	long rigid_body_index_a,
	long rigid_body_index_b)
{
	transform4x3f matrix;
	transform4x3f inverse;

	physlib_component_get(impact->component_a)->rigid_body_matrix_get(rigid_body_index_a, &matrix);
	if (impact->joint.type != NONE)
	{
		impact->position = matrix.position;
	}
	else
	{
		matrix4x3_invert(&matrix, &inverse);
		matrix4x3_map_contact_point(&inverse, &impact->position, &impact->local_position_a);
		if (impact->component_b != NONE)
		{
			physlib_component_get(impact->component_b)->rigid_body_matrix_get(rigid_body_index_b, &matrix);
			matrix4x3_invert(&matrix, &inverse);
			matrix4x3_map_contact_point(&inverse, &impact->position, &impact->local_position_b);
		}
	}
}

// The extent of a contact patch, measured from the impact's position in world units. a and b name the object whose
// matrix from impact_build_matrix is used. For a, x runs along the matrix's forward axis and y along its left axis.
// For b, impact_orientation_get multiplies by the transposed matrix, so x and y do not run along B's axes.
struct s_impact_contact_bounds
{
	real max_x_a;
	real min_x_b;
	real min_y_b;
	real max_y_a;
	real min_x_a;
	real min_y_a;
	real max_y_b;
	real max_x_b;
};

/* Finds the center, axes and half extents of the contact patch, the rectangle around the impact's contacts.
   A joint uses the rigid body's axes and has zero extent.
   A single contact has zero extent too and any two axes in the contact plane,
   unless measure_shared_sound_bounds is set for a shared sound. The parameter order matches the original's code. */
// @retail 0x227af0
void impact_orientation_get(
	s_impact const *impact,
	long impact_index,
	long rigid_body_index,
	point3f *position,
	vector3f *up,
	vector3f *forward,
	vector3f *left,
	real *half_extent_forward,
	real *half_extent_left,
	bool measure_shared_sound_bounds)
{
	// A joint takes its orientation directly from its first rigid body.
	*up = impact->normal;
	*position = impact->position;
	if (impact->joint.type != NONE)
	{
		transform4x3f matrix;

		physlib_component_get(impact->component_a)->rigid_body_matrix_get(rigid_body_index, &matrix);
		*position = matrix.position;
		*forward = matrix.forward;
		*up = matrix.up;
		*left = matrix.left;
		*half_extent_forward = 0.0f;
		*half_extent_left = 0.0f;
	}
	else if (impact->reference_count <= 1 && !(impact->is_shared_sound && measure_shared_sound_bounds))
	{
		*half_extent_forward = 0.0f;
		*half_extent_left = 0.0f;

		// For vertical or nearly vertical normals, use world forward to find a tangent.
		cross3f_staged(up, g_real_math_up3d, forward);
		real length = vector3f_normalize_get_length(forward);
		if (length < k_impact_minimum_tangent_length)
		{
			cross3f_staged(up, g_real_math_forward3d, forward);
			vector3f_normalize_get_length(forward);
		}
		cross3f_staged(up, forward, left);
		vector3f_normalize_get_length(left);
	}
	else
	{
		s_physlib_component *component = physlib_component_get(impact->component_a);
		bool has_component_b = impact->component_b != NONE;

		// Measure the contact patch along axes derived from each object's orientation.
		s_impact_contact_bounds bounds;
		bounds.min_x_a = k_real_maximum;
		bounds.max_x_a = -k_real_maximum;
		bounds.min_y_a = k_real_maximum;
		bounds.max_y_a = -k_real_maximum;
		bounds.min_x_b = k_real_maximum;
		bounds.max_x_b = -k_real_maximum;
		bounds.min_y_b = k_real_maximum;
		bounds.max_y_b = -k_real_maximum;
		matrix3x3 matrix_a;
		matrix3x3 matrix_b;
		long contact_index;

		impact_build_matrix(impact->component_a, impact, &matrix_a);
		if (has_component_b)
		{
			impact_build_matrix(impact->component_b, impact, &matrix_b);
		}

		// Only the contacts that still belong to this impact contribute to its bounds.
		for (contact_index = 0; contact_index < component->contacts.size; contact_index++)
		{
			s_physlib_component_contact *contact = &component->contacts.data[contact_index];

			if (contact->impact_index == impact_index)
			{
				vector3f delta;
				real x;
				real y;

				point3f const *point = &contact->position;
				delta.i = point->x - position->x;
				delta.j = point->y - position->y;
				delta.k = point->z - position->z;

				// A uses the axes as rows and B uses them as columns, as in the original.
				x = dot3f(&matrix_a.forward, &delta);
				y = dot3f(&matrix_a.left, &delta);
				if (!(bounds.max_x_a > x))
					bounds.max_x_a = x;
				if (bounds.min_x_a > x)
					bounds.min_x_a = x;
				if (!(bounds.max_y_a > y))
					bounds.max_y_a = y;
				if (bounds.min_y_a > y)
					bounds.min_y_a = y;
				if (has_component_b)
				{
					x = matrix_b.up.i * delta.k + matrix_b.left.i * delta.j + matrix_b.forward.i * delta.i;
					y = matrix_b.up.j * delta.k + matrix_b.left.j * delta.j + matrix_b.forward.j * delta.i;
					if (!(bounds.max_x_b > x))
						bounds.max_x_b = x;
					if (bounds.min_x_b > x)
						bounds.min_x_b = x;
					if (!(bounds.max_y_b > y))
						bounds.max_y_b = y;
					if (bounds.min_y_b > y)
						bounds.min_y_b = y;
				}
			}
		}

		// The larger bounding rectangle sets the center and axes. B wins a tie.
		if (has_component_b && !((bounds.max_y_a - bounds.min_y_a) * (bounds.max_x_a - bounds.min_x_a) >
			(bounds.max_x_b - bounds.min_x_b) * (bounds.max_y_b - bounds.min_y_b)))
		{
			real x_center;
			real y_center;

			*half_extent_forward = (bounds.max_x_b - bounds.min_x_b) * 0.5f;
			*half_extent_left = (bounds.max_y_b - bounds.min_y_b) * 0.5f;
			*forward = matrix_b.forward;
			*left = matrix_b.left;
			x_center = (bounds.max_x_b + bounds.min_x_b) * 0.5f;
			position->x += forward->i * x_center;
			position->y += forward->j * x_center;
			position->z += forward->k * x_center;
			y_center = (bounds.max_y_b + bounds.min_y_b) * 0.5f;
			position->x += left->i * y_center;
			position->y += left->j * y_center;
			position->z += left->k * y_center;
		}
		else
		{
			real x_center;
			real y_center;

			*half_extent_forward = (bounds.max_x_a - bounds.min_x_a) * 0.5f;
			*half_extent_left = (bounds.max_y_a - bounds.min_y_a) * 0.5f;
			*forward = matrix_a.forward;
			*left = matrix_a.left;
			x_center = (bounds.max_x_a + bounds.min_x_a) * 0.5f;
			position->x += forward->i * x_center;
			position->y += forward->j * x_center;
			position->z += forward->k * x_center;
			y_center = (bounds.max_y_a + bounds.min_y_a) * 0.5f;
			position->x += left->i * y_center;
			position->y += left->j * y_center;
			position->z += left->k * y_center;
		}
	}
}

/* Returns the squared length of the vector.
   The sum uses the order k, i, j to match the original's code. */
static inline real squared_length_kij(vector3f const *vector)
{
	real sum = vector->k * vector->k;
	sum += vector->i * vector->i;
	sum += vector->j * vector->j;
	return sum;
}

// Classifies the impact as a hit, sliding, rolling or quiet. A hit takes precedence
// and needs enough impulse and peak linear or angular speed.
// Sliding and rolling update their own levels. Quiet leaves both unchanged.
// @retail 0x228f30
void impact_type_update(
	long impact_index,
	long rigid_body_index_a,
	long rigid_body_index_b,
	s_impact *impact)
{
	s_physlib_component *component = physlib_component_get(impact->component_a);
	long physics_type = impact_get_physics_type(impact->friction_point_index, impact->component_b, impact->component_a);
	real maximum_impulse;
	real minimum_impulse;
	real linear_speed_threshold;
	real strength;
	vector3f angular_velocity;

	// The impulse range maps a hit from the threshold to full strength.
	switch (physics_type)
	{
	case _impact_biped_or_creature:
		maximum_impulse = k_impact_biped_or_creature_maximum_impulse;
		break;
	case _impact_two_free_bodies:
		maximum_impulse = k_impact_two_free_bodies_maximum_impulse;
		break;
	default:
		maximum_impulse = k_impact_default_maximum_impulse;
		break;
	}
	switch (physics_type)
	{
	case _impact_biped_or_creature:
		minimum_impulse = k_impact_biped_or_creature_minimum_impulse;
		break;
	case _impact_two_free_bodies:
		minimum_impulse = k_impact_two_free_bodies_minimum_impulse;
		break;
	default:
		minimum_impulse = k_impact_default_minimum_impulse;
		break;
	}
	linear_speed_threshold = physics_type != _impact_biped_or_creature ?
		k_impact_default_hit_speed : k_impact_biped_or_creature_hit_speed;

	// Measure spin relative to B or, if absent, the level.
	vector3f const *body_angular_velocity;
	s_physlib_component_rigid_body const *first_body = &component->rigid_bodies.data[rigid_body_index_a];
	angular_velocity = first_body->angular_velocity;
	real linear_speed_squared = impact->peak_speed_squared;
	strength = 0.0f;
	if (impact->component_b != NONE)
	{
		body_angular_velocity =
			&physlib_component_get(impact->component_b)->rigid_bodies.data[rigid_body_index_b].angular_velocity;
		angular_velocity.i -= body_angular_velocity->i;
		angular_velocity.j -= body_angular_velocity->j;
		angular_velocity.k -= body_angular_velocity->k;
	}

	impact->type = NONE;
	// The second test compares relative angular speed with a quarter turn per second.
	if ((linear_speed_squared > linear_speed_threshold * linear_speed_threshold ||
		squared_length_kij(&angular_velocity) > k_impact_angular_speed_squared_threshold) &&
		impact->contact_impulse > minimum_impulse)
	{
		impact->type = _impact_hit;
		real impulse;

		// The separate cases for a smaller and an equal impulse match the original's code.
		if (impact->contact_impulse > maximum_impulse)
		{
			impulse = maximum_impulse;
		}
		else if (impact->contact_impulse < maximum_impulse)
		{
			impulse = impact->contact_impulse;
		}
		else
		{
			impulse = impact->contact_impulse;
		}
		strength = (impulse - minimum_impulse) / (maximum_impulse - minimum_impulse);
	}
	else if (impact->is_shared_sound)
	{
		// A shared loop counts friction points with the same materials in the same order, even without references.
		long list_index = component->impact_list_index;
		long rolling_count = 0;
		long sliding_count = 0;
		real rolling_total = 0.0f;
		real sliding_total = 0.0f;
		long slot;

		// Keep the list and impact lookups written out to preserve the loads in this loop.
		for (slot = 0; slot < (list_index == NONE ? 0 :
			((s_physlib_impact_list *)g_impact_arrays->data)[list_index & k_record_pool_index_mask].count); slot++)
		{
			long other_index =
				((s_physlib_impact_list *)g_impact_arrays->data)[list_index & k_record_pool_index_mask].impact_indices[slot];

			if (other_index != impact_index)
			{
				s_impact *other = &((s_impact *)g_impacts->data)[other_index & k_record_pool_index_mask];

				if (!other->is_shared_sound &&
					impact->material_a == c_surface_material_index(other->material_a) &&
					impact->material_b == c_surface_material_index(other->material_b) &&
					other->friction_point_index != NONE)
				{
					switch (other->type)
					{
					case _impact_rolling:
						rolling_count++;
						rolling_total += other->rolling_level;
						break;
					case _impact_sliding:
						sliding_count++;
						sliding_total += other->sliding_level;
						break;
					}
				}
			}
		}

		// Average the more common motion's levels. Sliding wins a nonzero tie.
		if (sliding_count > 0 && sliding_count >= rolling_count)
		{
			impact->type = _impact_sliding;
			impact->sliding_level = sliding_total / sliding_count;
		}
		else if (rolling_count > 0)
		{
			impact->type = _impact_rolling;
			impact->rolling_level = rolling_total / rolling_count;
		}
		else
		{
			impact->type = _impact_quiet;
		}
	}
	else
	{
		s_physlib_component *component_a = physlib_component_get(impact->component_a);
		real maximum_speed = k_friction_point_full_roll_speed;
		real speed_ratio;
		c_physlib_rigid_body_view *rigid_body;
		vector3f velocity;
		real speed;

		// Friction points use a higher full rolling speed and a higher body-to-slip speed ratio.
		if (impact->friction_point_index == NONE)
		{
			maximum_speed = k_contact_full_roll_speed;
		}
		speed_ratio = impact->friction_point_index != NONE ? k_friction_point_roll_ratio : k_contact_roll_ratio;
		rigid_body = component_a->rigid_bodies.data[rigid_body_index_a].rigid_body;
		if (!rigid_body->m_fixed)
		{
			// The point view takes x, y and z from the four numbers of the physics velocity.
			point3f const *linear_velocity = (point3f const *)&rigid_body->m_motion->m_linear_velocity;
			velocity.i = linear_velocity->x;
			velocity.j = linear_velocity->y;
			velocity.k = linear_velocity->z;
		}
		else
		{
			velocity = *g_real_math_zero_vector3d;
		}
		if (impact->component_b != NONE)
		{
			vector3f velocity_b;

			physlib_component_rigid_body_linear_velocity_get(physlib_component_get(impact->component_b),
				rigid_body_index_b, &velocity_b);
			velocity.i -= velocity_b.i;
			velocity.j -= velocity_b.j;
			velocity.k -= velocity_b.k;
		}
		speed = (real)sqrt(length_sq3f(&velocity));

		// Rolling uses relative body speed when slip is small enough and the point is free to roll. Otherwise
		// sufficient slip produces sliding.
		if (speed > k_impact_minimum_motion_speed && !impact->is_braking_or_locked &&
			(impact->tangential_speed < k_impact_negligible_slip_speed || speed / impact->tangential_speed > speed_ratio))
		{
			impact->type = _impact_rolling;
			impact->rolling_level = (MIN(speed, maximum_speed) - k_impact_minimum_motion_speed) /
				(maximum_speed - k_impact_minimum_motion_speed);
		}
		else if (impact->tangential_speed > k_impact_minimum_motion_speed)
		{
			impact->type = _impact_sliding;
			impact->sliding_level = (MIN(impact->tangential_speed, k_impact_full_slide_speed) - k_impact_minimum_motion_speed) /
				(k_impact_full_slide_speed - k_impact_minimum_motion_speed);
		}
		else
		{
			impact->type = _impact_quiet;
		}
	}

	// Offer the peak from the second hit on and when hits stop. A playback attempt resets the run.
	if (impact->type == _impact_hit)
	{
		if (!impact->impulse_ticks)
		{
			impact->peak_impulse_strength = 0.0f;
		}
		impact->peak_impulse_strength = MAX(impact->peak_impulse_strength, strength);
		if (impact->impulse_ticks == k_impact_peak_delay_ticks)
		{
			impact_set_peak(impact, impact->peak_impulse_strength);
		}
		impact->impulse_ticks = MIN(impact->impulse_ticks + 1, k_impact_peak_delay_ticks);
	}
	else
	{
		if (impact->impulse_ticks)
		{
			impact_set_peak(impact, impact->peak_impulse_strength);
		}
		impact->impulse_ticks = 0;
	}

	// Changing between sliding and rolling keeps the run of continuous motion intact.
	impact->continuous_ticks = PIN(impact->type, _impact_rolling, _impact_sliding) == impact->type ?
		MIN(impact->continuous_ticks + 1, k_impact_timer_limit) : 0;
}

// Requests stops for selected loops and pauses or finishes selected effects, clearing their handles.
// Effects that use object functions pause and finish on resume.
// Switching between sliding and rolling can leave loops running.
// @retail 0x22a060
void impact_sounds_stop(
	s_impact *impact,
	bool stop_effects,
	bool stop_looping_sounds)
{
	if (stop_looping_sounds)
	{
		if (impact->looping_sound_a != NONE)
		{
			object_looping_sound_request_stop(impact->looping_sound_a);
			impact->looping_sound_a = NONE;
		}
		if (impact->looping_sound_b != NONE)
		{
			object_looping_sound_request_stop(impact->looping_sound_b);
			impact->looping_sound_b = NONE;
		}
	}
	if (stop_effects)
	{
		if (impact->effect_a != NONE)
		{
			effect_pause_or_finish(impact->effect_a, true);
			impact->effect_a = NONE;
		}
		if (impact->effect_b != NONE)
		{
			effect_pause_or_finish(impact->effect_b, true);
			impact->effect_b = NONE;
		}
	}
}

// Drops one reference to the impact. Before the last one goes, a run of hits
// gets a chance to play its peak even if it lasts only one tick.
// @retail 0x2277b0
void impact_release(
	long impact_index,
	s_impact *impact)
{
	// The equal clamp bounds test for one, as in the original.
	// The counter stays at one until hits stop or playback is attempted.
	if (impact->reference_count == 1 &&
		PIN(impact->impulse_ticks, k_impact_peak_delay_ticks, k_impact_peak_delay_ticks) == impact->impulse_ticks)
	{
		long rigid_body_index_a;
		long rigid_body_index_b;

		impact_rigid_body_indices_get(impact, impact_index, &rigid_body_index_a, &rigid_body_index_b);
		impact_set_peak(impact, impact->peak_impulse_strength);
		impact_update_sounds_and_effects(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
	}
	impact->reference_count--;
}

// Requests loop stops, pauses or finishes effects, unlinks the impact and frees its record.
// Releasing the last reference can still play a hit.
// @retail 0x2266a0
void impact_delete(
	long impact_index)
{
	s_impact *impact = impact_get(impact_index);
	s_physlib_component *component = physlib_component_get(impact->component_a);
	s_physlib_impact_list *impacts;

	if (impact->sort_index != NONE)
	{
		g_impacts_by_priority[impact->sort_index] = NONE;
	}
	impact_sounds_stop(impact, true, true);

	// Detach each source of a reference before returning the impact to the pool.
	if (impact->reference_count != 0)
	{
		if (impact->friction_point_index != NONE)
		{
			impact_release(impact_index, impact);
		}
		else
		{
			for (long index = 0; index < component->contacts.size; index++)
			{
				s_physlib_component_contact *contact = &component->contacts.data[index];

				if (contact->impact_index == impact_index)
				{
					impact_release(impact_index, impact);
					contact->impact_index = NONE;
				}
			}
			for (long index = 0; index < component->constraints.size; index++)
			{
				s_physlib_component_constraint *constraint = &component->constraints.data[index];

				if (constraint->impact_index == impact_index)
				{
					impact_release(impact_index, impact);
					component->constraints.data[index].impact_index = NONE;
				}
			}
		}
	}

	// Fill the gap with the last impact. An empty list can go back to its pool.
	impacts = physlib_impact_list_get(component->impact_list_index);
	for (long index = 0; index < impacts->count; index++)
	{
		if (impacts->impact_indices[index] == impact_index)
		{
			impacts->impact_indices[index] = impacts->impact_indices[impacts->count - 1];
			impacts->count--;
			break;
		}
	}
	if (physlib_impact_list_get(component->impact_list_index)->count == 0)
	{
		record_pool_release(g_impact_arrays, component->impact_list_index);
		component->impact_list_index = NONE;
	}
	record_pool_release(g_impacts, impact_index);
}

// Creates an impact with no references and returns its index. It uses the smaller of the two
// sound sizes or component A's size for a hit on the level. The caller links the impact
// to component A and adds the first reference.
// @retail 0x2264a0
long impact_new(
	s_impact_data const *contact,
	long initial_type)
{
	long impact_index = record_pool_allocate(g_impacts);
	s_object_definition *definition_a;
	s_impact *impact = impact_get(impact_index);

	definition_a = (s_object_definition *)impact_component_definition_get(contact->component_a);

	if (contact->component_b != NONE)
	{
		s_object_definition *definition_b = (s_object_definition *)impact_component_definition_get(contact->component_b);

		impact->sound_size = MIN(definition_a->impact_sound_size, definition_b->impact_sound_size);
	}
	else
	{
		impact->sound_size = definition_a->impact_sound_size;
	}

	// Set priority now. The next sort assigns the rank.
	impact->flags = 0;
	impact->priority = impact_distance_squared_to_nearest_player(&contact->position, initial_type);
	impact->type = (char)initial_type;
	impact->reference_count = 0;
	impact->inactive_ticks = 0;
	impact->component_a = contact->component_a;
	impact->component_b = contact->component_b;
	// The friction point is separate from the impact motion type.
	impact->friction_point_index = (char)contact->friction_point_index;
	impact->is_shared_sound = contact->is_shared_sound;
	impact->is_braking_or_locked = false;
	impact->material_a = contact->material_a;
	impact->material_b = contact->material_b;

	// Start past the holdoffs. Hits still need a peak and loops need sustained motion.
	impact->impulse_age_ticks = k_impact_timer_initial;
	impact->active_type_ticks = k_impact_timer_initial;
	impact->pending_type_ticks = k_impact_timer_initial;
	impact->looping_sound_a = NONE;
	impact->looping_sound_b = NONE;
	impact->effect_a = NONE;
	impact->effect_b = NONE;
	impact->playback_mode = NONE;
	impact->impulse_ticks = 0;
	impact->has_pending_impulse = false;
	impact->peak_impulse_strength = 0.0f;
	impact->pending_impulse_strength = 0.0f;
	impact->pending_type = NONE;

	// Use a vertical normal for a contact without a direction.
	impact->normal = contact->normal;
	vector3f_normalize_or_default(&impact->normal, g_real_math_up3d);
	// Copying the position as three 32-bit values matches the original's code.
	dword const *position_bits = (dword const *)&contact->position;
	*(dword *)&impact->position.x = position_bits[0];
	*(dword *)&impact->position.y = position_bits[1];
	*(dword *)&impact->position.z = position_bits[2];
	impact->sliding_level = 0.0f;
	impact->rolling_level = 0.0f;
	impact->sort_index = NONE;
	impact->peak_speed_squared = 0.0f;
	impact->peak_speed_age_ticks = 0;
	impact->continuous_ticks = 0;
	impact->joint = contact->joint;
	impact->last_impulse_time = NONE;
	impact->last_impulse_scale = 0.0f;
	if (impact_component_b_is_faster(contact->component_a, contact->component_b))
	{
		impact->flags |= (long)k_impact_component_b_faster_flag;
	}
	else
	{
		impact->flags &= ~(long)k_impact_component_b_faster_flag;
	}

	// Hold a temporary reference while setting positions for contacts and joints.
	if (contact->friction_point_index == NONE)
	{
		impact->reference_count++;
		impact_local_positions_update(impact, contact->rigid_body_index_a, contact->rigid_body_index_b);
		impact_release(impact_index, impact);
	}
	return impact_index;
}

/* Returns the object that owns the component.
   The extra references in this and the next lookup match the original's code. */
static __forceinline s_object_common_datum *impact_component_get_object(long component_index)
{
	s_physlib_component *component = physlib_component_get(component_index);
	s_physlib_component *&barrier = component;
	return impact_object_header_get(barrier->object_index)->object;
}

/* Returns the tag index of the object's footstep effects, or NONE. That tag can give the object sounds and effects
   of its own for each material that it touches. */
static __forceinline long impact_get_footstep_effects_tag(long component_index)
{
	s_physlib_component *component = physlib_component_get(component_index);
	s_physlib_component *&barrier = component;
	s_object_common_datum *object = impact_object_header_get(barrier->object_index)->object;
	s_object_common_datum *&object_barrier = object;
	s_object_definition *definition = (s_object_definition *)impact_tag_get(object_barrier->definition_index);
	s_object_definition *&definition_barrier = definition;
	return definition_barrier->footstep_effects.tag_index;
}

// Selects sound and effect tags for one component from the materials and motion.
// The primary and secondary ones come from a table of responses, the material ones from the hit material itself.
// A submerged contact uses the liquid as the hit material. For level contacts, the liquid
// test samples one contact margin along the normal to clear the surface.
// @retail 0x2285d0
void impact_material_effects_get_for_component(
	long component_index,
	long friction_point_index,
	vector3f const *normal,
	long sound_size,
	bool has_component_b,
	point3f const *position,
	c_surface_material_index source_material,
	c_surface_material_index hit_material,
	long type,
	long *primary_sound,
	long *primary_effect,
	long *material_sound,
	long *material_effect,
	long *secondary_sound,
	long *secondary_effect)
{
	point3f point = *position;
	long tag_index = NONE;
	c_surface_material_index liquid_material;
	s_location location;
	long event_index;

	if (!has_component_b)
	{
		point.x += normal->i * g_physlib_contact_margin;
		point.y += normal->j * g_physlib_contact_margin;
		point.z += normal->k * g_physlib_contact_margin;
	}
	location_find_for_position(&location, &point);
	if (location.cluster_index == NONE)
	{
		location = impact_component_get_object(component_index)->location;
	}
	if (location_point_is_submerged(&location, &point, &liquid_material.m_index))
	{
		hit_material.m_index = liquid_material.m_index;
	}

	// Vehicle friction points use the global responses. Other contacts can use the
	// object's footstep effects.
	if (component_index != NONE && friction_point_index == NONE)
	{
		tag_index = impact_get_footstep_effects_tag(component_index);
	}

	// Hits have one event per sound size. Sliding and rolling share a sound event but have separate effect events.
	switch (type)
	{
	case _impact_hit:
		event_index = sound_size + (long)_material_effect_impact_size_0;
		break;
	case _impact_rolling:
		event_index = _material_effect_rolling;
		break;
	default:
		event_index = _material_effect_sliding;
		break;
	}
	material_effects_select_tags(tag_index, false, position, source_material, hit_material, event_index, sound_size,
		primary_sound, primary_effect, material_sound, material_effect, secondary_sound, secondary_effect);
}

// Returns the object definition for a physics component, forced inline to match the original's code.
PRIVATE __forceinline s_object_definition *impact_object_definition_get(long component_index)
{
	return (s_object_definition *)impact_tag_get(
		impact_object_header_get(physlib_component_get(component_index)->object_index)->object->definition_index);
}

// Selects sound and effect tags for the impact's materials and type of motion.
// The lookup uses component A as its source unless only B has a footstep effects tag.
// The chosen component's material comes first in the lookup.
// @retail 0x2284c0
void impact_material_effects_get(
	s_impact const *impact,
	point3f const *position,
	c_surface_material_index material_a,
	c_surface_material_index material_b,
	long type,
	long *primary_sound,
	long *primary_effect,
	long *material_sound,
	long *material_effect,
	long *secondary_sound,
	long *secondary_effect)
{
	long component_index;
	c_surface_material_index hit_material;
	c_surface_material_index source_material;

	bool use_component_b = impact->component_b != NONE &&
		impact_object_definition_get(impact->component_a)->footstep_effects.tag_index == NONE &&
		impact_object_definition_get(impact->component_b)->footstep_effects.tag_index != NONE;

	// The separate tests for each choice match the original's code.
	if (use_component_b)
		hit_material = material_a;
	else
		hit_material = material_b;
	if (use_component_b)
		source_material = material_b;
	else
		source_material = material_a;
	if (use_component_b)
		component_index = impact->component_b;
	else
		component_index = impact->component_a;
	impact_material_effects_get_for_component(component_index, impact->friction_point_index, &impact->normal,
		impact->sound_size, impact->component_b != NONE,
		position, source_material, hit_material, type,
		primary_sound, primary_effect, material_sound, material_effect, secondary_sound, secondary_effect);
}

// Returns sliding intensity for sliding, otherwise rolling intensity even for NONE.
// Clamps the result to 0 through 1.
PRIVATE __forceinline real impact_level_get(s_impact const *impact, char type)
{
	real level;

	if (type == _impact_sliding)
	{
		level = PIN(impact->sliding_level, 0.0f, 1.0f);
	}
	else
	{
		level = PIN(impact->rolling_level, 0.0f, 1.0f);
	}
	return level;
}

/* Sets the parameters of a new impact effect to their defaults.
   They match effect_parameters_initialize_inline in the effect system. */
PRIVATE __forceinline void impact_effect_data_initialize(s_effect_new_data *parameters)
{
	memset(parameters, 0, sizeof(*parameters));
	parameters->tag_index = NONE;
	parameters->node_index = NONE;
	parameters->object_index = NONE;
	parameters->scale_a_function = _string_id_none;
	parameters->scale_b_function = _string_id_none;
	parameters->tint_color_index = 0;
	parameters->owner.object_index = NONE;
	parameters->owner.player_index = NONE;
	parameters->owner.team = NONE;
	parameters->scale_a = 1.0f;
	parameters->scale_b = 1.0f;
	parameters->marker_name = _string_id_none;
	parameters->light_color = k_default_effect_color;
	parameters->surface_color = k_default_effect_color;
	parameters->source = 0;
	parameters->flags = 0;
}

// Plays a pending hit or starts, changes and stops the sounds and effects of continuous motion.
// A hit can play up to three sound and effect pairs. Sliding and rolling can sustain two pairs
// and switch between the main and alternate sounds without restarting the loops.
// @retail 0x2294a0
void impact_update_sounds_and_effects(
	long impact_index,
	long rigid_body_index_a,
	long rigid_body_index_b,
	s_impact *impact)
{
	s_object_common_datum *object = impact_object_header_get(physlib_component_get(impact->component_a)->object_index)->object;
	s_effect_marker effect_marker;
	long primary_hit_effect = NONE;
	long last_hit_effect = NONE;
	real scale;
	bool play_hit = false;

	effect_marker.position = impact->position;
	effect_marker.name = _marker_impact_effect;
	effect_marker.forward = impact->normal;

	// Sliding playback blocks hits. Rolling allows them below level 0.5 or above strength 0.25.
	if (impact->has_pending_impulse && g_impact_playback_enabled && impact->impulse_age_ticks > k_impact_hit_holdoff_ticks)
	{
		play_hit = true;
		if (impact_type_is_continuous(impact->playback_mode))
		{
			real level = impact->playback_mode == _impact_sliding ? impact->sliding_level : impact->rolling_level;

			if (impact->playback_mode != _impact_rolling || !(level < k_impact_roll_level_limit ||
				impact->pending_impulse_strength > k_impact_roll_override_strength))
			{
				play_hit = false;
			}
		}
	}

	// Play the primary, material and secondary responses at the same point and strength.
	if (play_hit)
	{
		s_sound_position sound_position;

		scale = PIN(impact->pending_impulse_strength, 0.0f, 1.0f);
		long primary_sound = NONE;
		long primary_effect = NONE;
		long material_sound = NONE;
		long material_effect = NONE;
		long secondary_sound = NONE;
		long secondary_effect = NONE;
		sound_position.position = impact->position;
		sound_position.compressed_forward = vector3d_compress(&impact->motion_direction);
		sound_position.velocity = *g_real_math_zero_vector3d;
		sound_position.location = object->location;
		impact_material_effects_get(impact, &impact->position,
			c_surface_material_index(impact->material_a), c_surface_material_index(impact->material_b), _impact_hit,
			&primary_sound, &primary_effect, &material_sound, &material_effect, &secondary_sound, &secondary_effect);
		if (primary_sound != NONE)
		{
			s_sound_label_play play;

			play.tag_index = primary_sound;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			sound_play_position_with_label(&sound_position, &play);
		}
		if (material_sound != NONE)
		{
			s_sound_label_play play;

			play.tag_index = material_sound;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			sound_play_position_with_label(&sound_position, &play);
		}
		if (secondary_sound != NONE)
		{
			s_sound_label_play play;

			play.tag_index = secondary_sound;
			play.label = NONE;
			play.scale = scale;
			play.variant = NULL;
			sound_play_position_with_label(&sound_position, &play);
		}

		// Joints play sounds only. Other hits can start effects along the contact normal.
		if (impact->joint.type == NONE)
		{
			s_effect_new_data parameters;

			if (primary_effect != NONE)
			{
				impact_effect_data_initialize(&parameters);
				parameters.tag_index = primary_effect;
				parameters.marker_count = 1;
				parameters.markers = &effect_marker;
				parameters.scale_a = scale;
				parameters.scale_b = scale;
				primary_hit_effect = effect_new_from_parameters((s_effect_parameters *)&parameters);
			}
			if (material_effect != NONE)
			{
				impact_effect_data_initialize(&parameters);
				parameters.tag_index = material_effect;
				parameters.marker_count = 1;
				parameters.markers = &effect_marker;
				parameters.scale_a = scale;
				parameters.scale_b = scale;
				last_hit_effect = effect_new_from_parameters((s_effect_parameters *)&parameters);
			}
			// The secondary effect overwrites the material effect's handle even on failure.
			if (secondary_effect != NONE)
			{
				impact_effect_data_initialize(&parameters);
				parameters.tag_index = secondary_effect;
				parameters.marker_count = 1;
				parameters.markers = &effect_marker;
				parameters.scale_a = scale;
				parameters.scale_b = scale;
				last_hit_effect = effect_new_from_parameters((s_effect_parameters *)&parameters);
			}
		}

		// Peaks within 0.2 seconds must clear the repeat threshold even if no tag was found.
		impact->last_impulse_time = g_game_time_globals->game_time;
		impact->last_impulse_scale = scale;
		impact->impulse_age_ticks = 0;
		impact->impulse_ticks = 0;
	}
	else
	{
		char type = impact->type;

		// Quiet motion stops playback if no hit plays and the updates since playback started or changed
		// add up to over 0.5 seconds. A merge can count more than one update per tick.
		if (impact->type == _impact_quiet &&
			impact->active_type_ticks * g_game_time_globals->seconds_per_tick > k_impact_mode_hold_seconds &&
			impact_has_sounds_or_effects(impact))
		{
			impact_sounds_stop(impact, true, true);
			impact->playback_mode = NONE;
		}
		// Give continuous motion time to settle before starting or changing a loop.
		else if (impact_type_is_continuous(type) && impact->continuous_ticks > k_impact_loop_wait_ticks)
		{
			char playing_type = impact->playback_mode;
			if (type != playing_type &&
				impact->active_type_ticks * g_game_time_globals->seconds_per_tick > k_impact_mode_hold_seconds)
			{
				bool keep_loops = false;

				// Only a different request resets the timer. Completing a change leaves it running.
				if (impact->pending_type != type)
				{
					char *pending_ticks = &impact->pending_type_ticks;
					*pending_ticks = 0;
					impact->pending_type = type;
				}
				if (impact->pending_type == type)
				{
					if (impact->pending_type_ticks * g_game_time_globals->seconds_per_tick > k_impact_mode_change_seconds ||
						!impact_has_sounds_or_effects(impact))
					{
						if (impact_has_sounds_or_effects(impact))
						{
							keep_loops = impact_type_is_continuous(playing_type) &&
								impact_type_is_continuous(impact->pending_type);
							impact_sounds_stop(impact, true, !keep_loops);
						}
						impact->playback_mode = NONE;
					}
				}

				// Keep existing loops across a slide or roll change and switch their alternate tracks.
				if (g_impact_playback_enabled && (!impact_has_sounds_or_effects(impact) || keep_loops))
				{
					// A joint can play a loop but cannot start an effect.
					bool start_looping_sounds = impact->friction_point_index == NONE || impact->is_shared_sound;
					bool start_effects = (impact->friction_point_index == NONE || !impact->is_shared_sound) &&
						impact->joint.type == NONE;
					scale = impact_level_get(impact, impact->type);
					long primary_sound_tag_index = NONE;
					long material_sound_tag_index = NONE;
					long primary_effect = NONE;
					long material_effect = NONE;

					impact_material_effects_get(impact, &impact->position,
						c_surface_material_index(impact->material_a), c_surface_material_index(impact->material_b), impact->type,
						&primary_sound_tag_index, &primary_effect, &material_sound_tag_index, &material_effect, NULL, NULL);
					if (start_looping_sounds)
					{
						if (keep_loops)
						{
							if (impact->looping_sound_a != NONE)
							{
								object_looping_sound_set_alternate(impact->looping_sound_a, impact->type != _impact_rolling);
							}
							if (impact->looping_sound_b != NONE)
							{
								object_looping_sound_set_alternate(impact->looping_sound_b, impact->type != _impact_rolling);
							}
						}
						else
						{
							if (primary_sound_tag_index != NONE)
							{
								impact->looping_sound_a = looping_sound_attach_to_impact(primary_sound_tag_index, impact_index);
								object_looping_sound_set_alternate(impact->looping_sound_a, impact->type != _impact_rolling);
							}
							if (material_sound_tag_index != NONE)
							{
								impact->looping_sound_b = looping_sound_attach_to_impact(material_sound_tag_index, impact_index);
								object_looping_sound_set_alternate(impact->looping_sound_b, impact->type != _impact_rolling);
							}
						}
					}

					// Each friction point places its own effects even when the sound is shared.
					if (start_effects)
					{
						s_effect_new_data parameters;

						if (primary_effect != NONE)
						{
							impact_effect_data_initialize(&parameters);
							parameters.tag_index = primary_effect;
							parameters.marker_count = 1;
							parameters.markers = &effect_marker;
							parameters.scale_a = scale;
							parameters.scale_b = scale;
							impact->effect_a = effect_new_from_parameters((s_effect_parameters *)&parameters);
						}
						if (material_effect != NONE)
						{
							impact_effect_data_initialize(&parameters);
							parameters.tag_index = material_effect;
							parameters.marker_count = 1;
							parameters.markers = &effect_marker;
							parameters.scale_a = scale;
							parameters.scale_b = scale;
							impact->effect_b = effect_new_from_parameters((s_effect_parameters *)&parameters);
						}
					}
					if (impact_has_sounds_or_effects(impact))
					{
						impact->active_type_ticks = 0;
						impact->playback_mode = impact->type;
					}
				}
			}
		}
	}

	// Advance the timers even on updates that started no sound or effect.
	impact->pending_type_ticks = MIN(impact->pending_type_ticks + 1, k_impact_timer_limit);
	impact->impulse_age_ticks = MIN(impact->impulse_age_ticks + 1, k_impact_timer_limit);
	impact->active_type_ticks = MIN(impact->active_type_ticks + 1, k_impact_timer_limit);

	// Move continuous effects and retained hit effects with the contact patch.
	if (impact->effect_a != NONE || impact->effect_b != NONE || primary_hit_effect != NONE || last_hit_effect != NONE)
	{
		real level = impact_level_get(impact, impact->playback_mode);
		s_physlib_component *component = physlib_component_get(impact->component_a);
		transform4x3f matrix;
		point2f size;
		vector3f velocity;
		c_physlib_rigid_body_view *rigid_body;

		// The effect faces along the contact normal. Swapping forward and up also reverses left.
		impact_orientation_get(impact, impact_index, rigid_body_index_a, &matrix.position, &matrix.forward, &matrix.up,
			&matrix.left, &size.x, &size.y, false);
		matrix.left.i *= -1.0f;
		matrix.left.j *= -1.0f;
		matrix.left.k *= -1.0f;

		// Subtract the other body's velocity while the contact still has a reference.
		rigid_body = component->rigid_bodies.data[rigid_body_index_a].rigid_body;
		if (!rigid_body->m_fixed)
		{
			// The point view takes x, y and z from the four numbers of the physics velocity.
			point3f const *linear_velocity = (point3f const *)&rigid_body->m_motion->m_linear_velocity;
			velocity.i = linear_velocity->x;
			velocity.j = linear_velocity->y;
			velocity.k = linear_velocity->z;
		}
		else
		{
			velocity = *g_real_math_zero_vector3d;
		}
		if (impact->reference_count != 0 && impact->component_b != NONE)
		{
			vector3f velocity_b;

			physlib_component_rigid_body_linear_velocity_get(physlib_component_get(impact->component_b),
				rigid_body_index_b, &velocity_b);
			velocity.i -= velocity_b.i;
			velocity.j -= velocity_b.j;
			velocity.k -= velocity_b.k;
		}

		// Drop finished effects. A hit only receives motion on its first update.
		if (impact->effect_a != NONE && !effect_sustain_with_motion(impact->effect_a, &velocity, level, 0.0f, &matrix, &size.x))
		{
			impact->effect_a = NONE;
		}
		if (impact->effect_b != NONE && !effect_sustain_with_motion(impact->effect_b, &velocity, level, 0.0f, &matrix, &size.x))
		{
			impact->effect_b = NONE;
		}
		if (primary_hit_effect != NONE)
		{
			effect_sustain_with_motion(primary_hit_effect, &velocity,
				PIN(impact->pending_impulse_strength, 0.0f, 1.0f), level, &matrix, &size.x);
		}
		if (last_hit_effect != NONE)
		{
			effect_sustain_with_motion(last_hit_effect, &velocity,
				PIN(impact->pending_impulse_strength, 0.0f, 1.0f), level, &matrix, &size.x);
		}
	}

	// Clear even a blocked hit. Continuing hits can submit a blocked peak again.
	impact->has_pending_impulse = false;
}

// Returns the dot product of the two normals.
static inline real impact_contact_alignment(s_impact const *impact, s_physlib_component_contact const *contact)
{
	return dot3f(&impact->normal, &contact->normal);
}

/* Updates one impact's position, motion type, sounds and effects.
   Drops ordinary contacts that drift too far away and uses the rest to compute the average
   position, combined normal and strongest impulse. A joint uses the first body's position. */
// @retail 0x228770
void impact_update(
	long impact_index,
	s_impact *impact)
{
	s_physlib_component *component = physlib_component_get(impact->component_a);
	long rigid_body_index_a;
	long rigid_body_index_b;
	vector3f normal;
	point3f position;

	impact_rigid_body_indices_get(impact, impact_index, &rigid_body_index_a, &rigid_body_index_b);
	// Vehicle physics supplies the contact point and slip, or the position of a shared sound.
	if (impact->friction_point_index != NONE)
	{
		impact_type_update(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		impact_update_sounds_and_effects(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		return;
	}

	{
		transform4x3f matrix;

		// Follow the saved point on A. With two bodies, use the midpoint of their predictions.
		component->rigid_body_matrix_get(rigid_body_index_a, &matrix);
		matrix4x3_map_contact_point(&matrix, &impact->local_position_a, &impact->position);
		if (impact->component_b != NONE)
		{
			point3f position_b;
			vector3f delta;

			physlib_component_get(impact->component_b)->rigid_body_matrix_get(rigid_body_index_b, &matrix);
			matrix4x3_map_contact_point(&matrix, &impact->local_position_b, &position_b);
			vector3d_from_points3d(&impact->position, &position_b, &delta);
			// Adding half the separation to the first point gives the midpoint.
			vector3f_add_scaled((vector3f const *)&impact->position, &delta, 0.5f, (vector3f *)&impact->position);
		}
	}
	normal = *g_real_math_zero_vector3d;
	impact->tangential_speed = 0.0f;
	impact->contact_impulse = 0.0f;
	position = *g_real_math_origin3d;
	if (impact->joint.type == NONE)
	{
		real mass_ratio = 1.0f;
		long contact_index;

		// Scale up the impulse when the first body is heavier.
		if (impact->component_b != NONE && impact->reference_count != 0)
		{
			s_physlib_component *component_b = physlib_component_get(impact->component_b);
			long mass_rigid_body_index_a;
			long mass_rigid_body_index_b;
			real mass_a;
			real mass_b;

			impact_rigid_body_indices_get(impact, impact_index, &mass_rigid_body_index_a, &mass_rigid_body_index_b);
			mass_a = physlib_component_rigid_body_mass_get(mass_rigid_body_index_a, component);
			mass_b = physlib_component_rigid_body_mass_get(mass_rigid_body_index_b, component_b);
			if (mass_a > mass_b)
			{
				mass_ratio = mass_a / mass_b;
			}
		}

		// Keep contacts under 0.5 world units away, or under 4 if the normals align.
		for (contact_index = 0; contact_index < component->contacts.size; contact_index++)
		{
			s_physlib_component_contact *contact = &component->contacts.data[contact_index];

			if (contact->impact_index == impact_index)
			{
				vector3f delta;
				real distance_squared;

				vector3d_from_points3d(&impact->position, &contact->position, &delta);
				distance_squared = delta.i * delta.i;
				distance_squared += delta.k * delta.k;
				distance_squared += delta.j * delta.j;
				bool keep = distance_squared < k_impact_close_distance_squared ||
					(distance_squared < k_impact_match_distance_squared &&
						impact_contact_alignment(impact, contact) > g_impact_matching_normal_cosine);
				if (keep)
				{
					impact->contact_impulse = MAX(contact->impulse * mass_ratio, impact->contact_impulse);
					normal.i = contact->normal.i + normal.i;
					normal.j = contact->normal.j + normal.j;
					normal.k = contact->normal.k + normal.k;
					// Vector addition accumulates the coordinates for the mean contact point.
					vector3f_add((vector3f const *)&position, (vector3f const *)&contact->position, (vector3f *)&position);
				}
				else
				{
					impact_release(impact_index, impact);
					contact->impact_index = NONE;
				}
			}
		}

		// While the component's 0.35-second window is open, add its stored peak speed, scaled by restitution,
		// to the impulse as for collision damage. A weaker impact can renew the window without replacing the peak.
		if (game_time_clock_tick_count() - component->last_impact_time <
			game_seconds_to_ticks_round(k_physlib_recent_impact_seconds))
		{
			impact->contact_impulse += component->recent_impact_speed;
		}
	}

	// Continue updating impacts that still have a contact or joint reference.
	if (impact->reference_count != 0)
	{
		vector3f velocity;
		real speed_squared;

		impact->normal = normal;
		vector3f_normalize_or_default(&impact->normal, g_real_math_up3d);
		// The repeated point velocity queries match the original's code. Ordinary contacts query the velocities again
		// below to measure slip.
		{
			vector3f point_vel_a;
			physlib_component_rigid_body_point_velocity_get(&point_vel_a, rigid_body_index_a, component, &impact->position);
		}
		if (impact->component_b != NONE)
		{
			vector3f point_vel_b;
			physlib_component_rigid_body_point_velocity_get(&point_vel_b, rigid_body_index_b,
				physlib_component_get(impact->component_b), &impact->position);
		}
		if (impact->joint.type == NONE)
		{
			vector3f velocity_a;
			vector3f velocity_b;

			physlib_component_rigid_body_point_velocity_get(&velocity_a, rigid_body_index_a, component, &impact->position);
			if (impact->component_b != NONE)
			{
				physlib_component_rigid_body_point_velocity_get(&velocity_b, rigid_body_index_b,
					physlib_component_get(impact->component_b), &impact->position);
				vector3d_from_points3d(&velocity_b.xyz, &velocity_a.xyz, &velocity_a);
			}
			// Only relative motion along the contact plane contributes to tangential speed.
			real dot;
			vector3f scaled_normal;
			dot = dot3f(&impact->normal, &velocity_a);
			vector3f_scale(&impact->normal, dot, &scaled_normal);
			vector3d_from_points3d(&scaled_normal.xyz, &velocity_a.xyz, &impact->motion_direction);
			impact->tangential_speed = vector3f_normalize_get_length(&impact->motion_direction);
			if (impact->tangential_speed == 0.0f)
			{
				impact->motion_direction = *g_real_math_up3d;
			}
		}

		// Save the average contact position in each body's coordinates for the next update.
		// A joint uses the first body's position instead.
		vector3f_scale((vector3f const *)&position, 1.0f / impact->reference_count, (vector3f *)&position);
		impact->position = position;
		impact_local_positions_update(impact, rigid_body_index_a, rigid_body_index_b);

		// Track relative body speed separately from motion along the surface.
		s_physlib_component_rigid_body const *primary_body = &component->rigid_bodies.data[rigid_body_index_a];
		velocity = primary_body->linear_velocity;
		if (impact->component_b != NONE)
		{
			s_physlib_component_rigid_body const *rigid_body_b =
				&physlib_component_get(impact->component_b)->rigid_bodies.data[rigid_body_index_b];
			vector3d_from_points3d(&rigid_body_b->linear_velocity.xyz, &velocity.xyz, &velocity);
		}
		speed_squared = velocity.i * velocity.i;
		speed_squared += velocity.k * velocity.k;
		speed_squared += velocity.j * velocity.j;
		// A new peak in relative speed lasts three updates unless a higher one replaces it.
		if (impact->peak_speed_age_ticks >= k_impact_peak_speed_ticks)
		{
			impact->peak_speed_squared = 0.0f;
			impact->peak_speed_age_ticks = 0;
		}
		if (speed_squared > impact->peak_speed_squared)
		{
			impact->peak_speed_squared = speed_squared;
			impact->peak_speed_age_ticks = 0;
		}
		impact->peak_speed_age_ticks++;
		impact_type_update(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
		impact_update_sounds_and_effects(impact_index, rigid_body_index_a, rigid_body_index_b, impact);
	}
}

// Links an active component's unassigned joints to existing or new impacts.
// The link between the joint's nodes supplies the materials and can suppress the impact.
// @retail 0x226a60
void impact_bind_joints(
	long component_index)
{
	s_physlib_component *component = physlib_component_get(component_index);

	if (TEST_FIELD_BIT(component->uses_physics_model) && physlib_component_any_rigid_body_active(component))
	{
		s_object_definition *definition = (s_object_definition *)impact_tag_get(
			impact_object_header_get(component->object_index)->object->definition_index);
		s_model_tag_view *model = (s_model_tag_view *)impact_tag_get(definition->model_tag_index);
		byte *physics_model = impact_tag_get(model->physics_model_index);
		long constraint_index;

		for (constraint_index = 0; constraint_index < component->constraints.size; constraint_index++)
		{
			if (component->constraints.data[constraint_index].impact_index == NONE)
			{
				s_physlib_component_constraint *constraint = &component->constraints.data[constraint_index];
				s_physics_model_element_key joint_key;
				long element_size;
				s_physics_model_block *block;
				s_impact_joint *joint_definition = NULL;
				short link_index;

				// Each kind of joint has its own block and stride.
				joint_key = physics_model_element_key_make(constraint->constraint_type, constraint->definition_index);
				block = physics_model_constraint_block_get(physics_model, &joint_key, &element_size);
				if (joint_key.index < block->count)
				{
					joint_definition = (s_impact_joint *)(block->address + joint_key.index * element_size);
				}
				// This lookup assumes every live constraint has a definition in the model.
				link_index = joint_definition->link_index;
				if (link_index != NONE)
				{
					long joint_count;
					s_physics_link *link = &((s_physics_model_tag *)physics_model)->links[link_index];
					joint_count = link->constraint_count;
					long joint_index;

					// Only the entry for this joint can suppress its impact.
					for (joint_index = 0; joint_index < joint_count; joint_index++)
					{
						s_physics_link_constraint *joint = &link->constraints[joint_index];

						if (joint->constraint_type == joint_key.type && joint->constraint_index == joint_key.index)
						{
							if (joint->flags & k_physics_link_constraint_suppresses_impact_flag)
							{
								goto next;
							}
							break;
						}
					}
					{
						s_impact_data contact;
						transform4x3f matrix;
						long rigid_body_index_a;
						long rigid_body_index_b;
						long impact_index;

						// Place the impact on the first body. A joint to the world has no second body.
						physlib_component_constraint_body_indices_get(component, constraint_index,
							&rigid_body_index_a, &rigid_body_index_b);
						component->rigid_body_matrix_get(rigid_body_index_a, &matrix);
						// The casts read the link's two shorts as material indices without constructing new values.
						impact_data_set(&contact, false, component_index, rigid_body_index_a,
							*(c_surface_material_index const *)&link->material_a,
							rigid_body_index_b != NONE ? component_index : NONE, rigid_body_index_b,
							*(c_surface_material_index const *)&link->material_b,
							&matrix.position, &matrix.forward, NONE, &joint_key);

						// A joint can reuse an impact without a distance test.
						impact_index = physlib_component_impact_find(component, &contact, false);
						if (impact_index == NONE)
						{
							// impact_index is NONE here, which skips the rigid body's permission check.
							if (physlib_component_impact_make_room(impact_index, component,
								impact_distance_squared_to_nearest_player(&contact.position, _impact_quiet) *
									k_impact_replacement_distance_squared_scale))
							{
								impact_index = impact_new(&contact, _impact_quiet);
								physlib_component_impact_add(component, impact_index);
							}
						}
						if (impact_index != NONE)
						{
							s_impact *impact = impact_get(impact_index);

							component->constraints.data[constraint_index].impact_index = impact_index;
							impact->reference_count++;
						}
					}
				}
			}
		next:
			;
		}
	}
}

// A walk over the impact pool that also keeps the address of the current impact.
struct s_impact_iterator
{
	s_impact *impact;
	s_record_pool_iterator iterator;
};

s_impact_component_iterator g_impact_component_iterator;

/* Advances to the next component and returns true if one exists.
   The iterator keeps that component and clears it when the scan reaches the end.
   The single assignment after the two branches matches the original's code. */
static __forceinline bool impact_component_iterator_next(s_impact_component_iterator *iterator)
{
	s_record_pool *pool = iterator->iterator.data;
	long index = data_next_absolute_index_inlined(pool, iterator->iterator.index + 1);
	s_physlib_component *component;

	if (index != NONE)
	{
		s_record_pool_slot *slot = (s_record_pool_slot *)(pool->data + pool->size * index);
		iterator->iterator.index = index;
		iterator->iterator.datum_index = (slot->salt << k_record_pool_salt_shift) | index;
		component = (s_physlib_component *)slot;
	}
	else
	{
		iterator->iterator.index = pool->maximum_count;
		iterator->iterator.datum_index = NONE;
		component = NULL;
	}
	iterator->component = component;
	return component != NULL;
}

// Assigns impacts to contacts and joints that lack them, checking up to 33 components per update.
// A nearby match here or any match on the other component prevents a new contact impact.
// The first iterator call skips one component, which does not count, or restarts the scan at the end.
// @retail 0x226ce0
void impacts_assign_component_contacts(void)
{
	long count = 0;

	// Both iterators hold the current record pointer followed by the pool cursor.
	if (!data_datum_iterator_next((s_data_datum_iterator *)&g_impact_component_iterator))
	{
		g_impact_component_iterator.iterator.data = g_physlib_components;
		g_impact_component_iterator.iterator.index = NONE;
		g_impact_component_iterator.iterator.datum_index = NONE;
	}
	do
	{
		if (!impact_component_iterator_next(&g_impact_component_iterator))
		{
			break;
		}
		s_physlib_component *component = g_impact_component_iterator.component;
		if (physlib_component_any_rigid_body_active(component) &&
			(component->impact_list_index == NONE ? 0 : physlib_impact_list_get(component->impact_list_index)->count) <
				MAXIMUM_IMPACTS_PER_COMPONENT)
		{
			long contact_index;

			for (contact_index = 0; contact_index < component->contacts.size; contact_index++)
			{
				s_physlib_component_contact *contact = &component->contacts.data[contact_index];
				long component_index = g_impact_component_iterator.iterator.datum_index;

				if (contact->impact_index == NONE)
				{
					s_physlib_component *component_b = contact->component_b != NONE ?
						physlib_component_get(contact->component_b) : NULL;
					s_impact_data candidate;
					long impact_index;

					impact_data_set(&candidate, false, component_index, contact->rigid_body_index_a,
						c_surface_material_index(contact->material_a), contact->component_b,
						contact->rigid_body_index_b, c_surface_material_index(contact->material_b),
						&contact->position, &contact->normal, NONE, NULL);
					impact_index = physlib_component_impact_find(component, &candidate, true);
					if (impact_index == NONE)
					{
						// A match anywhere on the other component leaves this contact unassigned.
						if ((!component_b || physlib_component_impact_find(component_b,
							&candidate, false) == impact_index) &&
							impact_components_valid(candidate.component_a, candidate.component_b) &&
							physlib_component_impact_make_room(contact->rigid_body_index_a, component,
								impact_distance_squared_to_nearest_player(&candidate.position, _impact_quiet) *
									k_impact_replacement_distance_squared_scale))
						{
							impact_index = impact_new(&candidate, _impact_quiet);
							physlib_component_impact_add(component, impact_index);
						}
					}
					if (impact_index != NONE)
					{
						s_impact *impact = impact_get(impact_index);

						contact->impact_index = impact_index;
						impact->reference_count++;
					}
				}
			}
		}
		// Joint contacts get a separate pass even when the ordinary contact scan was skipped.
		impact_bind_joints(g_impact_component_iterator.iterator.datum_index);
		count++;
	} while (count <= k_impact_scan_last_count);
}

// Merges impacts of the same component that lie close together. An impact can take matching contacts
// from another one less than two world units away.
// If the donor has a loop or effect handle, the recipient must have one too.
// The donor is updated if it retains contacts. The recipient is updated after all transfers.
// @retail 0x226f80
void impacts_merge_nearby(void)
{
	s_impact_iterator iterator;

	iterator.iterator.data = g_impacts;
	iterator.iterator.index = NONE;
	while ((iterator.impact = (s_impact *)data_iterator_next_inlined(&iterator.iterator)) != NULL)
	{
		s_impact *impact = iterator.impact;
		long impact_index = iterator.iterator.datum_index;
		s_physlib_component *component = physlib_component_get(impact->component_a);
		bool is_playing = impact_has_sounds_or_effects(impact);
		bool merged = false;
		long slot_index;

		// Only look for donors among the impacts of the same component.
		for (slot_index = 0; slot_index < (component->impact_list_index == NONE ? 0 :
			physlib_impact_list_get(component->impact_list_index)->count); slot_index++)
		{
			long other_index = physlib_impact_list_get(component->impact_list_index)->impact_indices[slot_index];

			if (other_index != impact_index)
			{
				s_impact *other = impact_get(other_index);
				bool other_is_playing = impact_has_sounds_or_effects(other);

				if (other->reference_count != 0)
				{
					vector3f delta;

					vector3d_from_points3d(&impact->position, &other->position, &delta);
					if (delta.i * delta.i + delta.j * delta.j + delta.k * delta.k < k_impact_merge_distance_squared &&
						(is_playing && !other_is_playing || is_playing == other_is_playing))
					{
						bool transferred = false;
						long contact_index;

						// Test each contact against the receiving impact before transferring its reference.
						for (contact_index = 0; contact_index < component->contacts.size; contact_index++)
						{
							s_physlib_component_contact *contact = &component->contacts.data[contact_index];

							if (contact->impact_index == other_index)
							{
								s_impact_data candidate;

								impact_data_set(&candidate, false,
									other->component_a, contact->rigid_body_index_a, other->material_a,
									other->component_b, contact->rigid_body_index_b, other->material_b,
									&contact->position, &contact->normal, NONE, NULL);
								if (impact_matches_data(impact, &candidate, true))
								{
									// Keep the release out of line to match the original's code.
#pragma inline_depth(0)
									impact_release(other_index, other);
#pragma inline_depth()
									impact->reference_count++;
									contact->impact_index = impact_index;
									merged = true;
									transferred = true;
								}
							}
						}

						// Recompute the donor's center. This can advance its playback timers twice in one tick.
						if (transferred && other->reference_count != 0)
						{
							impact_update(other_index, other);
						}
					}
				}
			}
		}

		// Update the recipient once after all donors have been checked.
		if (merged)
		{
			impact_update(impact_index, impact);
		}
	}
}

// Sorts impacts by capped squared distance to the nearest local camera, lowest first.
// A loop or effect handle multiplies the distance squared by 1.5. Merging can move an
// impact without changing its rank. When only the global pool is full, the last slot
// supplies the eviction candidate unless it is empty.
// @retail 0x227280
void impacts_sort_by_priority(void)
{
	s_record_pool_iterator iterator;
	long count = 0;
	long rank;

	iterator.data = g_impacts;
	iterator.index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		g_impacts_by_priority[count++] = iterator.datum_index;
	}
	if (count > 1)
	{
		c_array_sorter sorter;

		// The cast hides that the comparison returns a long instead of a bool.
		sorter.sort_4byte(g_impacts_by_priority, count, (t_sort_4byte_compare_function)impact_sort_compare, NULL);
	}
	for (rank = 0; rank < count; rank++)
	{
		impact_get(g_impacts_by_priority[rank])->sort_index = (char)rank;
	}
	if (count > 0)
	{
		g_impact_lowest_sorted_position = count - 1;
	}
	else
	{
		g_impact_lowest_sorted_position = NONE;
	}
}

// Updates active impacts, merges nearby contacts and ranks the survivors.
// Impacts can linger for 0.2 seconds after losing their last reference or going to sleep.
// They expire sooner if they have neither a loop or effect handle nor a recent hit attempt.
// @retail 0x2268e0
void impacts_update(void)
{
	s_impact_iterator iterator;

	impacts_assign_component_contacts();
	iterator.iterator.data = g_impacts;
	iterator.iterator.index = NONE;
	while ((iterator.impact = (s_impact *)data_iterator_next_inlined(&iterator.iterator)) != NULL)
	{
		s_impact *impact = iterator.impact;
		long impact_index = iterator.iterator.datum_index;
		s_physlib_component *component = physlib_component_get(impact->component_a);

		if (impact->reference_count != 0 && physlib_component_any_rigid_body_active(component))
		{
			impact->inactive_ticks = 0;
			impact_update(impact_index, impact);
		}
		else
		{
			impact->inactive_ticks = MIN(impact->inactive_ticks + 1, k_impact_timer_limit);
			if (!impact_has_sounds_or_effects(impact) &&
				(impact->last_impulse_time == NONE ||
				 game_time_clock_tick_count() - impact->last_impulse_time > game_seconds_to_ticks_round(k_impact_repeat_seconds)) ||
				impact->inactive_ticks * g_game_time_globals->seconds_per_tick >= k_impact_inactive_seconds)
			{
				impact_delete(impact_index);
				continue;
			}
		}
		impact->priority = impact_distance_squared_to_nearest_player(&impact->position, impact->type);
		if (impact_has_sounds_or_effects(impact))
		{
			// A loop or effect handle makes eviction easier at the same distance.
			impact->priority *= k_playing_impact_priority_scale;
		}
	}
	impacts_merge_nearby();
	impacts_sort_by_priority();
}

// Where a looping sound of an impact plays. The sound code passes the spatial fields of its own record here
// unless a stop is requested.
struct s_impact_sound_location
{
	s_sound_position spatial;
};

// Returns true if it writes the main rigid body's center of mass to center.
// The physics model gives each body a level, a number that also helps to choose the collision layer of a crate.
// A highest level above 3 among the component's bodies or a missing main body leaves center unchanged.
// The sound then uses the impact position.
static __forceinline bool impact_component_center_get(s_physlib_component *component, point3f *center)
{
	if ((char)component->maximum_body_level <= k_maximum_sound_center_body_level &&
		physlib_component_main_body_index(component) != NONE)
	{
		c_physlib_rigid_body_view *rigid_body =
			component->rigid_bodies.data[physlib_component_main_body_index(component)].rigid_body;

		point3f const *center_of_mass = &rigid_body->m_motion->m_center_of_mass;
		real x = center_of_mass->x;
		real z = center_of_mass->z;
		real y = center_of_mass->y;
		center->x = x;
		center->y = y;
		center->z = z;
		return true;
	}
	return false;
}

// Positions a looping sound and sets its volume scale from 0 to 1. Shared sounds follow
// a vehicle marker or the vehicle itself. Other loops use the impact position unless
// the impact still has a reference and component A's main body supplies a center of mass.
// @retail 0x22a110
void impact_sound_location_get(s_impact const *impact, s_impact_sound_location *source_location, real *scale)
{
	s_physlib_component *component = physlib_component_get(impact->component_a);
	s_object_common_datum *object = impact_object_header_get(component->object_index)->object;
	real level = impact->playback_mode == _impact_sliding ? impact->sliding_level : impact->rolling_level;

	if (impact->is_shared_sound)
	{
		s_object_marker marker;

		if (object_find_markers(component->object_index, _marker_shared_impact_sound, &marker, 1, false) == 1)
		{
			source_location->spatial.position = marker.matrix.position;
		}
		else
		{
			object_get_world_position(component->object_index, &source_location->spatial.position);
		}
	}
	else
	{
		source_location->spatial.position = impact->position;
		if (impact->reference_count > 0)
		{
			if (impact->component_b != NONE)
			{
				// Both center lookups use component A, as in the original.
				s_physlib_component *component_a_again = physlib_component_get(impact->component_a);
				point3f center_a;
				point3f second_center_a;
				bool has_center_a = false;
				bool has_second_center_a = false;

				if (impact_component_center_get(component, &center_a))
				{
					source_location->spatial.position = center_a;
					has_center_a = true;
				}
				if (impact_component_center_get(component_a_again, &second_center_a))
				{
					source_location->spatial.position = second_center_a;
					has_second_center_a = true;
				}
				if (has_center_a && has_second_center_a)
				{
					point3f_midpoint(&center_a, &second_center_a, &source_location->spatial.position);
				}
			}
			else
			{
				impact_component_center_get(component, &source_location->spatial.position);
			}
		}
	}

	source_location->spatial.compressed_forward = vector3d_compress(&impact->motion_direction);
	source_location->spatial.velocity = *g_real_math_zero_vector3d;
	source_location->spatial.location = object->location;
	*scale = PIN(level, 0.0f, 1.0f);
}
