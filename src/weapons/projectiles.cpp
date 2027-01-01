// @flags /O2 /Ob1 /arch:SSE /Gr
// Bullets, rockets and grenades: how to aim them, how they fly and follow a target, and what they do when
// they hit, stick or detonate.
// Start at projectile_on_simulation_tick, which runs when the object system updates the shot.
// projectile_advance_flight steers
// the shot (projectile_compute_guidance_point), traces its path and passes each hit to projectile_resolve_collision.
// Flight can cross several surfaces in a tick, using the time left after each hit for the next trace.
// projectile_attach_at_impact sticks a shot to its target and projectile_trigger_explosion detonates it.
// projectile_initialize sets up a new shot, and projectile_run_launch_tick lets some kinds fly at once when they are
// fired. Weapons and actors aim with projectile_solve_launch_trajectory.
// Clients repeat what the host reports with projectile_play_impact_effects, projectile_play_material_effects,
// projectile_spawn_detonation_effect and projectile_play_detonation_sound.
// g_object_type_projectile at the end lists the callbacks that the object system calls.
// In distributed play the weapon's projectile mode (weapon_definition.h) decides whether each machine creates its own shots
// or the host sends shots and their changes. Synchronous play would need neither, but it does not run (network/simulation/README.md).

#include "tag_groups.h"
#include "angles.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "biped_platform_contact.h"
#include "model_tag.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "unit_object_type.h"
#include "object_script_values.h"
#include "bitstream_vectors.h"
#include "globals.h"
#include "projectile_datum.h"
#include "projectile_impact_rules.h"
#include "impacts.h"
#include "real_math_types.h"
#include "object_markers.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector_split.h"
#include "axis_rotation.h"
#include "object_iterator.h"
#include "effects.h"
#include "sound_sources.h"
#include "bit_vector.h"
#include "object_dispatch.h"
#include <math.h>
#include <string.h>

#include "projectiles.h"
#include "record_pool.h"
#include "game_difficulty_table.h"
#include "object_attachment.h"
#include "object_lifecycle.h"
#include "moving_platforms.h"
#include "vector_basis_and_quaternion.h"
#include "effect_instances.h"
#include "material_impact_response.h"
#include "sound_play_requests.h"
#include "structure_location.h"
#include "vector3d_compression.h"
#include "object_transforms.h"
#include "object_velocity_change.h"
#include "game_time.h"
#include "random_numbers.h"
#include "actor_lifecycle.h"
#include "simulation_event_senders.h"
#include "simulation_item_events.h"
#include "vector_magnitudes.h"
#include "collision_queries.h"
#include "curve_tables.h"
#include "object_memory_and_update.h"
#include "ai_projectile_events.h"
#include "simulation_entity_create.h"
#include "random_fraction.h"
#include "contrail_points.h"
#include "object_widgets.h"
#include "damage.h"
#include "object_queries.h"
#include "vector_angle_and_perpendicular.h"
#include "ai.h"
#include "game_physlib_world.h"
#include "simulation_objects.h"
#include "object_deletion.h"
#include "breakable_surface_destruction.h"
#include "simulation_event_shots.h"
#include "game_subsystem_callbacks.h"
#include "object_base_type.h"
#include "physics_globals.h"
#include "object_placement_data.h"
#include "game_loop.h"
#include "string_handles.h"
#include "damage_report.h"
#include "structure_geometry.h"
#include "value_limits.h"
#include "port_differences.h"
#include "float_rounding.h"
#include "ai_dialogue_requests.h"
#include "damage_event.h"

// What to do with a shot at the end of its flight update. A higher request replaces a lower one.
enum e_projectile_action
{
	_projectile_continue,
	_projectile_go_off,
	_projectile_remove
};

// What starts the fuse of a shot that has not stuck to anything (timer_start_condition). Any other value starts it
// on the first flight update. The setting is in s_projectile_definition, the tag that all shots of a kind share.
enum e_projectile_timer_start
{
	_timer_on_floor_hit = 1,
	_timer_near_rest,
	_timer_on_any_hit
};

// The slots for the responses to a hit (e_projectile_response in projectile_impact_rules.h) in the material effects
// tag, which lists sounds and effects for each kind of contact.
// The last two responses share a slot. e_material_effect_event in material_effect_events.h has the same numbers.
enum e_projectile_effect_slot
{
	_effect_slot_detonate = 0xf,
	_effect_slot_vanish,
	_effect_slot_pass_through,
	_effect_slot_attach,
	_effect_slot_bounce,
	_effect_slot_alternate_bounce
};

// String handles of the values that a shot supplies to its model and attachments (projectile_get_function_value).
enum e_projectile_model_function
{
	_projectile_function_lifetime = 0xe000562,
	_projectile_function_tracer = 0x6000564,
	_projectile_function_range_fraction = 0xf000563,
	_projectile_function_acceleration = 0x12000565,
	_projectile_function_attached = 0x11000566
};

// Bit of vitality_state_flags that marks the body as depleted. An occupied vehicle can defer depletion.
enum { _vitality_body_depleted_bit = 2 };

// Rows of the difficulty table (game_difficulty_table.h).
enum
{
	_projectile_speed_difficulty_row = 10,
	_player_target_guidance_modifier = 19
};

// The markers of a detonation effect, one for each direction it can use.
enum
{
	_detonation_marker_forward = 0,
	_detonation_marker_down = 1,
	_detonation_marker_up = 2,
	_detonation_marker_reverse = 3,
	k_detonation_marker_count = 4
};

enum
{
	k_aim_marker_capacity = 2,
	k_projectile_material_variant = 0,  // The slot among a material's own sounds and effects that a hit can add.
	k_material_effect_layers = 3,  // Primary, hit material and secondary, in this order.
	k_maximum_hits_per_tick = 10,
	k_flyby_listener_count = 4,

	// Ticks of offset in each wander curve per unit of the projectile index's salt.
	k_pitch_phase_ticks = 3,
	k_yaw_phase_ticks = 7
};

// Distances are in world units, speeds in units per second, times in seconds and angles in radians.
#define k_player_projectile_speed_scale 1.5f
#define k_minimum_scaled_arc_time 0.001f
#define k_inverse_right_angle 0.63661975f
#define k_maximum_lead_time 2.0f
#define k_maximum_lead_distance 2.0f
#define k_spiral_angular_speed 6.5f
#define k_spiral_radius_per_unit 0.05f
#define k_maximum_spiral_radius 2.0f
#define k_full_wander_distance 10.0f
#define k_no_wander_distance 2.0f
#define k_maximum_wander 0.8f
#define k_wander_per_unit 0.1f
// The smooth noise table repeats after 28 curve units.
#define k_wander_seconds_per_curve_unit 3.0f
#define k_floor_normal_threshold 0.3f
#define k_stop_speed_squared 0.09f
#define k_fog_plane_clearance 0.001f
#define k_impact_effect_speed 0.25f  // Material effects and sounds require a higher speed into the surface.

/* The wander of a guided shot counts ticks in 16 bits and starts over after 65,536. */
#define k_wander_tick_mask 0xffff

// The live shot at an object index and the definition that all shots of its kind share.
#define PROJECTILE_GET(index) ((s_projectile *)OBJECT_DATUM_AT(index))
#define PROJECTILE_DEFINITION_GET(tag) ((s_projectile_definition *)g_tag_instances[(tag) & k_tag_index_mask].bytes)

// These macros access fields by byte offset to match the original's code.
#define PROJECTILE_TAG_FIELD(type, base, member) (*(type *)((byte *)(base) + offsetof(s_projectile_definition, member)))
#define PROJECTILE_FIELD(type, base, member) (*(type *)((byte *)(base) + offsetof(s_projectile, member)))
#define PROJECTILE_PLACEMENT(type, base, member) (*(type const *)((base) + offsetof(s_object_placement_data, member)))
#define PROJECTILE_CHILD_LINK(base, member) (*(long *)((byte *)(base) + offsetof(s_object_common_datum, member)))

void projectile_advance_flight(long projectile_index, vector3f *bounce_velocity);

// Returns the factor by which the difficulty table multiplies the speed of a shot. Outside the campaign the column
// for Normal difficulty applies.
PRIVATE inline real projectile_difficulty_scale()
{
	return game_lookup_difficulty_modifier(g_current_game->game_mode == _game_mode_campaign_level ? g_current_game->difficulty :
		_game_difficulty_normal, _projectile_speed_difficulty_row);
}

// Scales the vector to length one and returns its old length. A vector shorter than 0.0001 stays as it is and gives
// zero. The sum runs in the order j, k, i because its rounding affects the aiming direction and spin axis.
PRIVATE inline real projectile_normalize(vector3f *vector)
{
	real magnitude = (real)sqrt(vector->j * vector->j + vector->k * vector->k + vector->i * vector->i);

	if (!(fabs(magnitude) < k_real_epsilon))
	{
		vector->i = (1.0f / magnitude) * vector->i;
		real inverse = 1.0f / magnitude;
		vector->j = vector->j * inverse;
		vector->k = vector->k * inverse;
		return magnitude;
	}
	return 0.0f;
}

// Copies the guidance target. An object index of NONE clears it.
// @retail 0xf8db0
void projectile_set_target(long projectile_index, s_projectile_target const *target)
{
	PROJECTILE_GET(projectile_index)->target = *target;
}

// Returns gravity in air in world units per second squared. Downward is negative.
// @retail 0xfa170
real projectile_get_gravity(long definition_index)
{
	return 0.0f - PROJECTILE_DEFINITION_GET(definition_index)->gravity_scale * g_physics_globals->gravity;
}

/* Makes a projectile forget its target if that is the object that is being deleted. */
// @retail 0xfa9f0
void __stdcall projectile_clear_target(long projectile_index, long object_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (projectile->target.object_index == object_index)
	{
		projectile->target.object_index = NONE;
		projectile->target.marker_index = NONE;
	}
}

// Requests detonation or removal at the end of the projectile's flight update.
// Removal takes precedence over detonation.
// @retail 0xfaa30
static inline void projectile_request_end_action(long projectile_index, short action)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (action > projectile->action)
		projectile->action = action;
}

/* Sets the range of a projectile's damage, which differs between air and water. */
// @retail 0xfbfd0
static inline void projectile_update_range_for_medium(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);

	projectile->damage_range = TEST_FIELD_BIT(projectile->object_flags.is_underwater) ? definition->water_damage_range :
		definition->air_damage_range;
}

/* Returns the index of the first contrail, the visible trail behind the shot, or NONE if its
   slot is invalid or holds no contrail. Each projectile stores the byte offset of its attachment slots. */
// @retail 0xfd410
long projectile_get_contrail(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	long attachment_index = projectile->attachment_index;
	long result = NONE;

	if (attachment_index != NONE)
	{
		s_object_attachment_slot *slots =
			(s_object_attachment_slot *)((byte *)projectile + projectile->attachment_states_offset);

		if (attachment_index >= 0 &&
			attachment_index < (long)(projectile->attachment_states_size / sizeof(s_object_attachment_slot)) &&
			slots[attachment_index].kind == _attachment_contrail)
		{
			result = slots[attachment_index].index;
		}
	}
	return result;
}

// Stores the contrail index in the projectile attachment slot if the slot exists.
// @retail 0xfd460
void projectile_set_contrail(long projectile_index, long contrail_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	long attachment_index = projectile->attachment_index;

	if (attachment_index != NONE)
	{
		s_object_attachment_slot *slots =
			(s_object_attachment_slot *)((byte *)projectile + projectile->attachment_states_offset);

		if (attachment_index >= 0 &&
			attachment_index < (long)(projectile->attachment_states_size / sizeof(s_object_attachment_slot)))
		{
			slots[attachment_index].kind = _attachment_contrail;
			slots[projectile->attachment_index].index = contrail_index;
		}
	}
}

/* Returns the scale of a projectile's speed. For a definition that goes by the difficulty it is 1.5 when a
   player fires it and the difficulty table's value otherwise. */
// @retail 0xfd8b0
real projectile_get_speed_scale(long definition_index, long player_index)
{
	if (TEST_FIELD_BIT(PROJECTILE_DEFINITION_GET(definition_index)->flag_bits.difficulty_scaled))
	{
		if (player_index == NONE)
			return projectile_difficulty_scale();
		return k_player_projectile_speed_scale;
	}
	return 1.0f;
}

// Estimates flight time in seconds at launch speed, or returns 0 for a nonpositive speed.
// Difficulty scaling uses the table even for players, whose shots actually use 1.5.
// @retail 0xfa7b0
real projectile_get_flight_duration(long definition_index, real distance)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	real scale = TEST_FIELD_BIT(definition->flag_bits.difficulty_scaled) ? projectile_difficulty_scale() : 1.0f;
	real speed = definition->launch_speed * scale;

	if (speed > 0.0f)
		return distance / speed;
	return 0.0f;
}

// Detaches the projectile and completes its fuse and arming timers, so that it can detonate in its next update.
// Returns true to stop the destruction notice from reaching the projectile's children.
// @retail 0xfd3c0
bool __stdcall projectile_on_parent_destroyed(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	dword *flags = &projectile->projectile.flags;

	projectile->arming_fraction = 1.0f;
	projectile->lifetime_fraction = 1.0f;
	*flags &= ~k_projectile_attached;
	object_detach_from_parent(projectile_index);
	return true;
}

/* The walk over all projectiles: the current one and the object iterator. */
struct s_projectile_iterator
{
	s_projectile *datum;
	s_object_table_cursor iterator;
};

/* Tells whether there is any projectile in the game and gives the index of the first one. */
// @retail 0xfa9a0
bool __stdcall projectile_find_first(long *first_projectile_index)
{
	s_projectile_iterator iterator;

	object_iterator_new(&iterator.iterator, k_object_projectile_flag, 0);
	if (iterator.datum = (s_projectile *)object_advance_walk(&iterator.iterator))
	{
		*first_projectile_index = iterator.iterator.object_index;
		return true;
	}
	return false;
}

/* Aims straight at the target and always returns true. Writes the unit direction and, if requested,
   the distance, the speed and the flight time. A target less than 0.0001 units away gives zero distance
   and an upward direction. Speeds at or below 0.0001 give zero flight time. */
// @retail 0xfa580
bool projectile_aim_straight(real speed, point3f const *origin, point3f const *target, vector3f *direction,
	real *distance, real *speed_out, real *time)
{
	vector3f vector;

	for (long component = 0; component < NUMBEROF(vector.n); ++component)
		vector.n[component] = target->n[component] - origin->n[component];

	real length = projectile_normalize(&vector);

	if (length == 0.0f)
		vector = *g_real_math_up3d;

	real seconds = 0.0f;
	if (speed > k_real_epsilon)
		seconds = length / speed;
	*direction = vector;
	if (distance)
		*distance = length;
	if (speed_out)
		*speed_out = speed;
	if (time)
		*time = seconds;
	return true;
}

/* Computes one tick's rotation from angular velocity. Flight can apply it at each step, about this axis
   or, for a shot aligned to its velocity, about its direction of travel. */
// @retail 0xfbd40
void projectile_update_spin(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	dword *flags = &projectile->projectile.flags;
	vector3f axis = projectile->angular_velocity;
	real speed = projectile_normalize(&axis);

	if (speed > k_real_epsilon)
	{
		real angle = speed * g_game_time_globals->seconds_per_tick;

		*flags |= k_projectile_rotating;
		projectile->rotation_axis = axis;
		projectile->rotation_sine = (real)sin(angle);
		projectile->rotation_cosine = (real)cos(angle);
	}
	else
	{
		*flags &= ~k_projectile_rotating;
		projectile->rotation_sine = 0.0f;
		projectile->rotation_cosine = 1.0f;
	}
}

// Gives the model and attachments a value of the shot by name: lifetime, tracer status, range fraction,
// acceleration progress or attachment status.
// Returns true for a known name and marks positive values active. Unknown names return false
// and leave both outputs untouched. Acceleration here uses distance traveled and the unscaled start distance.
// Flight itself uses curve_distance and scales the start distance.
// @retail 0xfbe70
bool __stdcall projectile_get_function_value(long projectile_index, long name, real *value, bool *active)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	bool result = true;
	real output;

	switch (name)
	{
	case _projectile_function_lifetime:
		output = projectile->lifetime_fraction;
		break;
	case _projectile_function_tracer:
		output = TEST_FIELD_BIT(projectile->flags.is_tracer) ? 1.0f : 0.0f;
		break;
	case _projectile_function_range_fraction:
		if (definition->maximum_range != 0.0f)
			output = projectile->distance_traveled / definition->maximum_range;
		else
			output = 0.0f;
		break;
	case _projectile_function_acceleration:
		if (TEST_FIELD_BIT(projectile->flags.has_speed_override))
			output = 1.0f;
		else if (definition->launch_speed == 0.0f || definition->terminal_speed == 0.0f)
			output = 1.0f;
		else
			output = PIN((projectile->distance_traveled - definition->acceleration_start_distance) *
				definition->inverse_acceleration_distance, 0.0f, 1.0f);
		break;
	case _projectile_function_attached:
		output = TEST_FIELD_BIT(projectile->flags.is_attached) ? 1.0f : 0.0f;
		break;
	default:
		result = false;
		break;
	}
	if (result)
	{
		*value = output;
		*active = output > 0.0f;
	}
	return result;
}

// Gets the aim point on a valid object. A marker gives a named position and orientation on the model.
// The console requires NONE or a valid model target index. NONE, a missing marker or an invalid index
// on the port selects the body marker, then the first node. An empty name selects the first node directly.
// @retail 0xf86f0
void projectile_get_target_point(s_projectile_target const *target, point3f *point)
{
	long object_index = target->object_index;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_marker marker;

	if (target->marker_index == NONE)
	{
		object_find_markers(object_index, _marker_unit_body, &marker, 1, false);
		*point = marker.matrix.position;
		return;
	}

	s_model_tag_view *model =
		(s_model_tag_view *)g_tag_instances[
			((s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->model_tag_index &
				k_tag_index_mask].bytes;
	// Another machine can send an index for which the model has no target. The PC version aims at the body then.
	long marker_name = PORT_VALUE_IF(target->marker_index < 0 || target->marker_index >= model->target_count, (long)_marker_unit_body)
		model->targets[target->marker_index].marker_name;
	s_object_marker markers[k_aim_marker_capacity];

	if (object_find_markers(object_index, marker_name, markers, NUMBEROF(markers), false) > 0)
	{
		*point = markers[0].matrix.position;
		return;
	}

	object_find_markers(object_index, _marker_unit_body, &marker, 1, false);
	*point = marker.matrix.position;
}

/* Runs the first flight tick at launch for shots whose definition has flies_at_launch, so that they can hit
   at once. The other shots wait for their next update to try to move. The tick runs even if the shot does not move.
   This can detonate the projectile or request its deletion. */
// @retail 0xfa100
void projectile_run_launch_tick(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (TEST_FIELD_BIT(PROJECTILE_DEFINITION_GET(projectile->tag_index)->flag_bits.flies_at_launch))
	{
		vector3f bounce_velocity = projectile->linear_velocity;

		projectile_advance_flight(projectile_index, &bounce_velocity);
	}
}

/* Advances flight one tick and always returns true to keep the shot awake.
   A platform moves the shot first. Flight uses relative velocity, then adds platform motion back.
   Bounces use the original velocity unless the shot turns with the platform, in which case
   they use the rotated relative velocity. */
// @retail 0xf8de0
bool __stdcall projectile_on_simulation_tick(long projectile_index)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	vector3f *velocity = &projectile->linear_velocity;
	vector3f bounce_velocity = *velocity;
	vector3f platform_velocity;
	bool moved;
	bool rotate;

	// Read the rotation flag only when trying to move the projectile with a platform.
	if ((!(projectile->motion_state_flags & k_motion_at_rest) || TEST_FIELD_BIT(projectile->flags.is_resting_on_platform)) &&
		(rotate = TEST_FIELD_BIT(projectile->flags.rotates_with_platform),
			object_move_with_platform(projectile_index, &platform_velocity, rotate, &bounce_velocity)))
	{
		moved = true;
	}
	else
	{
		moved = false;
	}
	projectile_advance_flight(projectile_index, &bounce_velocity);
	if (moved)
	{
		velocity->i += platform_velocity.i;
		velocity->j += platform_velocity.j;
		velocity->k += platform_velocity.k;
	}
	return true;
}

/* The default response requests detonation and has three empty effect references. */
s_projectile_material_response g_projectile_impact_fallback;

/* Returns the first matching response for the material or its ancestors,
   or g_projectile_impact_fallback if none matches. */
// @retail 0xfd4c0
s_projectile_material_response *__stdcall projectile_get_material_response(s_projectile_definition const *definition,
	c_surface_material_index material_index)
{
	s_projectile_material_response *result = NULL;
	long response_count = definition->material_response_count;
	long i;

	while (!result && global_material_get(material_index.m_index))
	{
		for (i = 0; i < response_count; i++)
		{
			s_projectile_material_response *response = (s_projectile_material_response *)definition->material_responses + i;

			if (response->material_index == material_index.m_index)
			{
				result = response;
				break;
			}
		}
		material_index.m_index = ((s_global_material *)global_material_get(material_index.m_index))->parent_index;
	}
	if (!result)
		result = &g_projectile_impact_fallback;
	return result;
}

// The material index that means no surface.
extern short g_surface_material_none;

// Sets the defaults for playing an effect: no object, owner or markers, unit scales and gray tints.
PRIVATE inline void projectile_effect_parameters_initialize(s_effect_parameters *parameters)
{
	memset(parameters, 0, sizeof(*parameters));
	parameters->tag_index = NONE;
	parameters->node_index = NONE;
	parameters->object_index = NONE;
	parameters->owner.object_index = NONE;
	parameters->owner.player_index = NONE;
	parameters->scale_a_function = _string_id_none;
	parameters->owner.team = NONE;
	parameters->scale_b_function = _string_id_none;
	parameters->scale_a = 1.0f;
	parameters->scale_b = 1.0f;
	parameters->tint_color_index = 0;
	parameters->marker_name = _string_id_none;
	parameters->light_color = k_default_effect_color;
	parameters->surface_color = k_default_effect_color;
	parameters->source = 0;
}

/* Adds velocity to a projectile without a parent and adds spin about a random axis by up to a quarter
   turn per second for each unit of the push's strength. Wakes the projectile. */
// @retail 0xfa820
void projectile_apply_impulse(long projectile_index, vector3f const *impulse)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (projectile->parent_object_index == NONE)
	{
		vector3f_add(&projectile->linear_velocity, impulse, &projectile->linear_velocity);

		vector3f axis;
		random_unit_vector(&g_random_seeds->deterministic_seed, &axis);
		real spin = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
		spin *= (real)sqrt(length_sq3f(impulse));

		vector3f rotation;
		vector3f_scale(&axis, spin * k_half_pi, &rotation);
		vector3f *angular_velocity = &projectile->angular_velocity;
		angular_velocity->i = projectile->angular_velocity.i + rotation.i;
		angular_velocity->j = projectile->angular_velocity.j + rotation.j;
		angular_velocity->k = projectile->angular_velocity.k + rotation.k;
		projectile_update_spin(projectile_index);
		object_set_physics_at_rest(projectile_index, false);
	}
}

/* Requests the projectile's detonation sound, if any, at point. */
// @retail 0xfcdd0
void projectile_play_detonation_sound(long definition_index, point3f const *point, vector3f const *forward)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	if (definition->detonation_sound_index != NONE)
	{
		s_sound_position position = { 0 };
		s_location location = { 0 };

		location_find_for_position(&location, point);
		position.position = *point;
		position.compressed_forward = vector3d_compress(forward);
		position.velocity = *g_real_math_zero_vector3d;
		position.location = location;
		sound_play_at_position(&position, 1.0f, definition->detonation_sound_index);
	}
}

// Requests the combined, airburst or ordinary detonation effect, in that order of priority.
// @retail 0xfcbc0
void projectile_spawn_detonation_effect(long definition_index, point3f const *point, vector3f const *forward,
	s_effect_owner const *owner, bool combined, bool airburst)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	s_effect_marker markers[k_detonation_marker_count];
	s_effect_parameters parameters;
	long effect_index;

	markers[_detonation_marker_reverse].position = *point;
	markers[_detonation_marker_up].position = *point;
	markers[_detonation_marker_down].position = *point;
	markers[_detonation_marker_forward].position = *point;
	markers[_detonation_marker_forward].forward = *forward;
	markers[_detonation_marker_down].forward = *g_real_math_down3d;
	markers[_detonation_marker_up].forward = *g_real_math_up3d;
	markers[_detonation_marker_reverse].forward.i = 0.0f - forward->i;
	markers[_detonation_marker_reverse].forward.j = 0.0f - forward->j;
	markers[_detonation_marker_reverse].forward.k = 0.0f - forward->k;
	markers[_detonation_marker_forward].name = _marker_effect_direction;
	markers[_detonation_marker_down].name = _marker_effect_down;
	markers[_detonation_marker_up].name = _marker_effect_up;
	markers[_detonation_marker_reverse].name = _marker_effect_reverse;
	if (combined)
		effect_index = PROJECTILE_TAG_FIELD(long, definition, combined_detonation_effect_index);
	else if (airburst)
		effect_index = PROJECTILE_TAG_FIELD(long, definition, airburst_effect_index);
	else
		effect_index = PROJECTILE_TAG_FIELD(long, definition, detonation_effect_index);

	projectile_effect_parameters_initialize(&parameters);
	parameters.tag_index = effect_index;
	parameters.marker_count = NUMBEROF(markers);
	parameters.markers = markers;
	parameters.flags = k_force_effect_creation;
	if (owner)
		parameters.owner = *owner;
	effect_new_from_parameters(&parameters);
}

// Sets the same defaults as projectile_effect_parameters_initialize for an impact, in a different order to match
// the original's code.
PRIVATE inline void projectile_impact_parameters_reset(s_effect_parameters *parameters)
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

// Selects up to three effects and three sounds for a hit or a detonation on this material.
// The projectile's material effects tag supplies the primary and secondary ones and can ask for one more from the
// material that was hit. Effects and sounds are chosen separately.
// Each output is optional and receives NONE for a missing tag or a point beyond camera range.
// @retail 0xfd740
void projectile_get_material_effects(point3f const *point, s_projectile_definition const *definition, long effect_slot,
	short material_index, long *primary_effect, long *material_effect, long *secondary_effect,
	long *primary_sound, long *material_sound, long *secondary_sound)
{
	// A projectile keeps the tag for its hits where a biped keeps the one for its footsteps.
	long material_effects_tag_index = definition->object.footstep_effects.tag_index;

	if (material_effects_tag_index != NONE)
	{
		material_effects_select_tags(material_effects_tag_index, false, point, c_surface_material_index(g_surface_material_none),
			c_surface_material_index(material_index), effect_slot, k_projectile_material_variant,
			primary_sound, primary_effect, material_sound, material_effect, secondary_sound, secondary_effect);
		return;
	}
	if (primary_effect)
		*primary_effect = NONE;
	if (material_effect)
		*material_effect = NONE;
	if (secondary_effect)
		*secondary_effect = NONE;
	if (primary_sound)
		*primary_sound = NONE;
	if (material_sound)
		*material_sound = NONE;
	if (secondary_sound)
		*secondary_sound = NONE;
}

// Selects effects and sounds for a hit during flight, as projectile_get_material_effects does.
// Each output is optional and receives NONE if there is no matching tag.
// Replicated multiplayer projectiles bypass the camera distance test on the host.
// @retail 0xfd7d0
void projectile_select_collision_effects(long projectile_index, long *primary_effect, long *material_effect,
	long *secondary_effect, point3f const *point, s_projectile_definition const *definition, long effect_slot,
	c_surface_material_index material_index, long *primary_sound, long *material_sound, long *secondary_sound)
{
	long material_effects_tag_index = definition->object.footstep_effects.tag_index;

	if (material_effects_tag_index != NONE)
	{
		bool ignore_distance = false;

		if (projectile_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(projectile_index);
			// The reference keeps the object lookup ahead of the game mode tests.
			s_object_common_datum *const &source_object = object;

			if (g_current_game->game_mode == _game_mode_multiplayer &&
				g_current_game->simulation_mode != _simulation_distributed_client &&
				source_object->replication_entity_index != NONE)
				ignore_distance = true;
		}
		material_effects_select_tags(material_effects_tag_index, ignore_distance, point,
			c_surface_material_index(g_surface_material_none), material_index, effect_slot, k_projectile_material_variant,
			primary_sound, primary_effect, material_sound, material_effect, secondary_sound, secondary_effect);
		return;
	}
	if (primary_effect)
		*primary_effect = NONE;
	if (material_effect)
		*material_effect = NONE;
	if (secondary_effect)
		*secondary_effect = NONE;
	if (primary_sound)
		*primary_sound = NONE;
	if (material_sound)
		*material_sound = NONE;
	if (secondary_sound)
		*secondary_sound = NONE;
}

/* Sticks the shot to a node or to the world for object_index NONE. The location may be NULL.
   Active AI can register the shot as a hazard if its hazard radius is positive.
   The distributed host reports the attachment of replicated shots. */
// @retail 0xfd560
void projectile_attach_at_impact(long projectile_index, long object_index, short node_index, point3f const *point,
	s_world_location const *location)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);

	if (object_index != NONE && TEST_FIELD_BIT(definition->flag_bits.combines_attached_projectiles))
	{
		// Restart both timers on matching uncombined shots up to the limit. Zero means unlimited.
		short attached_count = 0;

		for (long child_index = OBJECT_DATUM_AT(object_index)->first_child_index; child_index != NONE; )
		{
			s_projectile *child = PROJECTILE_GET(child_index);

			if (child->tag_index == projectile->tag_index && !TEST_FIELD_BIT(child->flags.was_combined))
			{
				child->arming_fraction = 0.0f;
				child->lifetime_fraction = 0.0f;
				attached_count++;
			}

			short maximum = definition->maximum_attached_count;

			if (maximum && attached_count >= maximum)
			{
				projectile->projectile.flags |= k_projectile_attachment_limit_reached;
				break;
			}
			// The sibling link belongs to the common object record, even for a different kind of child.
			child_index = ((s_object_common_datum *)child)->next_sibling_index;
		}
	}

	// The projectile stops at contact before it moves with its parent.
	// The attachment event and object placement use different views of the same eight location bytes.
	object_set_position_and_axes(projectile_index, point, NULL, NULL, (s_location const *)location, false);
	object_change_velocities_and_wake(projectile_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
	projectile->projectile.flags |= k_projectile_attached;
	object_set_physics_at_rest(projectile_index, true);
	if (object_index != NONE)
	{
		object_link_to_parent_node(object_index, projectile_index, (short)(node_index));

		s_object_header_datum *header =
			&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];

		if ((1 << header->type) & k_object_unit_mask)
		{
			s_unit_record *parent = (s_unit_record *)header->object;

			if (parent->actor_index != NONE && g_ai_shared_state->active)
				actor_on_projectile_attached(projectile_index, parent->actor_index);
		}
	}

	// Choose the fuse for a shot that has stuck. A seat grenade is one that a unit attaches to the vehicle it is
	// boarding. A new fuse of at least one tick changes the timer rate but keeps the elapsed fraction.
	real seconds = 0.0f;

	if (TEST_FIELD_BIT(projectile->flags.is_seat_grenade))
		seconds = PROJECTILE_TAG_FIELD(real, definition, seat_grenade_fuse_time);
	else if (TEST_FIELD_BIT(definition->flag_bits.uses_attachment_timer))
		seconds = PROJECTILE_TAG_FIELD(real, definition, maximum_fuse_time);

	real ticks = g_game_time_globals->ticks_per_second * seconds;

	if (ticks >= 1.0f)
		projectile->lifetime_step = 1.0f / ticks;
	simulation_event_send_projectile_attached(projectile_index, object_index, point, node_index, location);
}

/* Finds a launch direction and returns true for a valid arc at the chosen speed or for straight aim.
   Uses the longer flight if high_arc is set and the shorter otherwise. If no arc works at the
   chosen speed, returns false with the minimum-speed arc. If the launch velocity cannot be
   normalized, returns false and points at the target or straight up.
   The minimum-speed arc is the slowest launch that reaches the target.
   Only direction is required among the outputs. Without positive gravity or when horizontal
   distance and height above the origin are both at most 0.0001, straight aim leaves minimum_speed
   and both speed components untouched. Near the minimum speed, rounding in the products can
   change the sign of the discriminant and trigger the fallback. */
// @retail 0xfa1a0
bool projectile_solve_ballistic_arc(real speed, real gravity_scale, point3f const *origin, point3f const *target,
	real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc, vector3f *direction,
	real *speed_out, real *time_out, real *distance, real *vertical_speed, real *horizontal_speed)
{
	bool result = true;
	vector3f delta;

	delta.i = target->x - origin->x;
	delta.j = target->y - origin->y;

	real horizontal_squared = delta.j * delta.j + delta.i * delta.i;
	real horizontal = (real)sqrt(horizontal_squared);
	s_physics_globals *physics = g_physics_globals;
	delta.k = target->z - origin->z;

	// The first test adds nothing to the second. Both stand to match the original's code.
	bool has_gravity = !(0.0f > physics->gravity * gravity_scale) && physics->gravity * gravity_scale > 0.0f;

	if (has_gravity && (horizontal > k_real_epsilon || delta.k > k_real_epsilon))
	{
		real gravity = physics->gravity * gravity_scale;
		/* With gravity g, launch speed v, straight distance d and height h to the target, the flight time t solves
		   (g * g / 4) * t^4 + (g * h - v * v) * t^2 + d * d = 0, a quadratic equation in t^2.
		   At minimum speed its two solutions coincide. */
		real gravity_term = gravity * gravity * 0.25f;
		real distance_squared = delta.k * delta.k + horizontal_squared;
		real discriminant_base = distance_squared * gravity_term * 4.0f;
		real negative_root = -(real)sqrt(discriminant_base);
		real minimum_speed_time = (real)sqrt(negative_root * (-1.0f / (2.0f * gravity_term)));
		real height_term = gravity * delta.k;
		real minimum_speed_squared = height_term - negative_root;
		real minimum_speed_value = 0.0f > minimum_speed_squared ? 0.0f : (real)sqrt(minimum_speed_squared);
		real chosen_speed;
		real time;
		bool found = false;

		if (minimum_speed)
			*minimum_speed = minimum_speed_value;

		// A forced speed wins. Otherwise the requested flight time can lower the launch speed.
		if (forced_speed)
		{
			chosen_speed = *forced_speed;
		}
		else
		{
			chosen_speed = speed;
			if (time_scale)
			{
				real scale_value = *time_scale;

				if (scale_value > 0.0f)
				{
					real scaled_time = scale_value * minimum_speed_time;

					if (k_minimum_scaled_arc_time > scaled_time)
						scaled_time = k_minimum_scaled_arc_time;
					else if (scaled_time > minimum_speed_time)
						scaled_time = minimum_speed_time;

					real negative_speed_term =
						-(distance_squared / (scaled_time * scaled_time) + scaled_time * scaled_time * gravity_term);
					real scaled_time_speed = (real)sqrt(height_term - negative_speed_term);

					if (speed > scaled_time_speed)
						chosen_speed = scaled_time_speed;
				}
			}
		}

		// The longer flight gives the high arc. Fall back to the minimum-speed arc if the chosen arc fails.
		if (chosen_speed >= minimum_speed_value)
		{
			real time_coefficient = height_term - chosen_speed * chosen_speed;
			real discriminant = time_coefficient * time_coefficient - discriminant_base;

			if (0.0f > time_coefficient && discriminant >= 0.0f)
			{
				real time_squared = ((real)sqrt(discriminant) * (high_arc ? 1 :
					-1) - time_coefficient) / (2.0f * gravity_term);

				if (time_squared > 0.0f)
				{
					time = (real)sqrt(time_squared);
					found = true;
				}
			}
		}
		if (!found)
		{
			result = false;
			time = minimum_speed_time;
			chosen_speed = minimum_speed_value;
		}

		vector3f velocity;

		// Add back the vertical speed lost to gravity over half the flight.
		vector3f_scale(&delta, 1.0f / time, &velocity);
		velocity.k += time * gravity * 0.5f;

		real horizontal_speed_value = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j);

		real vertical = velocity.k;
		real launch_speed_times_time = time * chosen_speed;

		if (vector3f_normalize_get_length(&velocity) == 0.0f)
		{
			result = false;
			velocity = delta;
			if (vector3f_normalize_get_length(&velocity) == 0.0f)
				velocity = *g_real_math_up3d;
		}
		*direction = velocity;
		if (distance)
			*distance = launch_speed_times_time;
		if (speed_out)
			*speed_out = chosen_speed;
		if (vertical_speed)
			*vertical_speed = vertical;
		if (horizontal_speed)
			*horizontal_speed = horizontal_speed_value;
		if (time_out)
			*time_out = time;
		return result;
	}
	return projectile_aim_straight(speed, origin, target, direction, distance, speed_out, time_out);
}

/* Finds a launch direction and returns true for straight aim or a successful ballistic solution.
   The ballistic solver can change the launch speed. It returns false with a fallback direction
   if the chosen arc fails or the launch velocity cannot be normalized.
   The linear output is false when the ballistic solver is called, even if it falls back to
   straight aim. Straight aim leaves minimum_speed untouched.
   aims_with_gravity and a positive gravity_scale select the ballistic solver. Flight applies
   gravity_scale even without the flag. */
// @retail 0xfa6a0
bool projectile_solve_launch_trajectory(long definition_index, real const *speed_override, point3f const *origin,
	point3f const *target, real *minimum_speed, real const *time_scale, real const *forced_speed, bool high_arc,
	vector3f *direction, real *speed_out, real *time, real *distance, bool *linear)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	real speed;
	bool result;

	if (!speed_override)
	{
		real scale = TEST_FIELD_BIT(definition->flag_bits.difficulty_scaled) ? projectile_difficulty_scale() : 1.0f;

		speed = definition->launch_speed * scale;
	}
	else
	{
		speed = *speed_override;
	}

	if (TEST_FIELD_BIT(definition->flag_bits.aims_with_gravity) && definition->gravity_scale > 0.0f)
	{
		result = projectile_solve_ballistic_arc(speed, definition->gravity_scale, origin, target, minimum_speed,
			time_scale, forced_speed, high_arc, direction, speed_out, time, distance, NULL, NULL);
		if (linear)
			*linear = false;
		return result;
	}
	result = projectile_aim_straight(speed, origin, target, direction, distance, speed_out, time);
	if (linear)
		*linear = true;
	return result;
}

// What a trace along a shot's path found. This view of s_collision_test_result in collision_result.h names the
// surface references and flags one by one and overlays the normal and the full plane.
// t is the fraction along the trace. A nudge along the normal leaves it unchanged. Backtracking reduces it.
// Object hits identify the node and region. The #define gives the view the shared name, which the traces take.
#define s_projectile_hit_view s_collision_test_result
struct s_projectile_hit_view
{
	long type;
	real t;
	point3f point;
	s_location start_location;
	s_location end_location;
	short material_type;
	byte unknown26[2];
	union
	{
		vector3f normal;
		struct
		{
			vector3f n;
			real d;
		} plane;
	};
	long fog_plane_index;
	long geometry_instance_index;
	long struck_object_index;
	short region_index;
	short node_index;
	// A binary space partition (BSP) divides space into leaves. The key selects a BSP of the object hit.
	dword bsp_key;
	// The three surface references follow the order in collision_result.h.
	long leaf_reference;
	long surface_index;
	long oriented_plane_reference;
	byte surface_flags;
	byte breakable_index;
	short bsp_material_index;
};
CHECK_SIZE(s_projectile_hit_view, 0x5c);
CHECK_OFFSET(s_projectile_hit_view, surface_index, 0x50);
#undef s_projectile_hit_view

/* Tells whether the projectile hits something on the straight way to point and describes the hit in collision.
   Tests the center line first. If it misses and a player fired the projectile with a radius of at least
   0.0001, tests only objects along parallel lines one radius to either side, stopping at the first hit. */
// @retail 0xfc030
bool projectile_path_has_collision(long projectile_index, point3f const *point, s_collision_test_result *collision)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	point3f const *origin = &projectile->position;
	bool hit;
	{
		long ignore_object_index = projectile->ignore_object_index;
		vector3f vector;

		vector3d_from_points3d(origin, point, &vector);
		hit = collision_trace_line(k_collision_shot_mask, origin, &vector, ignore_object_index, projectile_index, collision);
	}
	if (hit)
		return true;
	else
	{
		if (!(k_real_epsilon > PROJECTILE_TAG_FIELD(real, definition, collision_radius)) &&
			projectile->firing_player_index != NONE)
		{
			vector3f side;
			vector3f delta;

			// Below 0.0001 units of horizontal travel, both offsets use the world's left axis.
			vector3d_from_points3d(origin, point, &delta);
			cross3f_staged(g_real_math_up3d, &delta, &side);
			if (vector3f_normalize_get_length(&side) == 0.0f)
				side = *g_real_math_left3d;

			point3f start;
			point3f end;
			point3f opposite_start;
			point3f opposite_end;

			point_offset_along_vector(&projectile->position, &side, definition->collision_radius, &start);
			point_offset_along_vector(point, &side, definition->collision_radius, &end);
			point_offset_along_vector(&projectile->position, &side, -definition->collision_radius, &opposite_start);
			point_offset_along_vector(point, &side, -definition->collision_radius, &opposite_end);
			// A hit on the first offset takes priority regardless of distance.
			{
				long ignore_object_index = projectile->ignore_object_index;
				vector3f vector;

				vector3d_from_points3d(&start, &end, &vector);
				if (collision_trace_line(k_collision_projectile_objects_mask, &start, &vector, ignore_object_index, NONE,
					collision))
					return true;
			}
			{
				long ignore_object_index = projectile->ignore_object_index;
				vector3f vector;

				vector3d_from_points3d(&opposite_start, &opposite_end, &vector);
				if (collision_trace_line(k_collision_projectile_objects_mask, &opposite_start, &vector,
					ignore_object_index, NONE, collision))
					return true;
			}
		}
		return false;
	}
}

// Plays the effects and sounds for a detonation on this material.
// @retail 0xfcea0
void projectile_play_material_effects(long definition_index, point3f const *point, vector3f const *direction,
	s_effect_owner const *owner, short material_index, vector3f const *normal)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	long sounds[k_material_effect_layers];
	long effect_indices[k_material_effect_layers];
	s_location location;
	long i;

	location_find_for_position(&location, point);
	projectile_get_material_effects(point, definition, _effect_slot_detonate, material_index, &effect_indices[0],
		&effect_indices[1], &effect_indices[2], &sounds[0], &sounds[1], &sounds[2]);
	// The impact markers give each effect six possible directions.
	for (i = 0; i < NUMBEROF(effect_indices); i++)
	{
		long effect_index = effect_indices[i];

		if (effect_index != NONE)
		{
			s_effect_marker markers[k_impact_marker_count];
			s_effect_parameters parameters;

			effect_markers_from_impact(point, direction, markers, normal);
			projectile_effect_parameters_initialize(&parameters);
			parameters.markers = markers;
			parameters.tag_index = effect_index;
			parameters.marker_count = NUMBEROF(markers);
			parameters.flags = k_force_effect_creation;
			if (owner)
				parameters.owner = *owner;
			effect_new_from_parameters(&parameters);
		}
	}
	// The sounds come from a fixed point in the world.
	for (i = 0; i < NUMBEROF(sounds); i++)
	{
		long sound_index = sounds[i];

		if (sound_index != NONE)
		{
			s_sound_position position;
			s_sound_request request;

			position.position = *point;
			position.compressed_forward = vector3d_compress(direction);
			position.velocity = *g_real_math_zero_vector3d;
			position.location = location;
			request.location.distance_mode = _sound_distance_from_point;
			request.location.flags = 0;
			request.location.spatial = position;
			request.location.scale = 1.0f;
			request.location.spatialization = _sound_spatialization_in_world;
			request.location.requested_spatialization = _sound_spatialization_in_world;
			request.location.gain = 0;
			request.marker = NULL;
			request.source = NULL;
			request.variant = NULL;
			request.object_index = NONE;
			request.platform_playback = NONE;
			sound_play_request(&request, sound_index);
		}
	}
}

/* Replays the effects and sounds of an impact that the host reports. The material effects come from
   the detonation slot, even when the shot sticks. The attached flag binds the effects to an
   object node. With use_attached_effect the projectile's attached effect, if it has one,
   replaces all other effects and sounds. */
// @retail 0xfd0e0
void projectile_play_impact_effects(long definition_index, real effect_strength, real remaining_target_vitality,
	vector3f const *direction, point3f const *point, vector3f const *normal, word material_index, bool attached,
	long object_index, long node_index, bool use_attached_effect)
{
	long sounds[k_material_effect_layers];
	long effect_indices[k_material_effect_layers];
	s_location location;
	long i;

	effect_indices[0] = NONE;
	effect_indices[1] = NONE;
	effect_indices[2] = NONE;
	sounds[0] = NONE;
	sounds[1] = NONE;
	sounds[2] = NONE;
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(definition_index);
	location_find_for_position(&location, point);
	{
		s_effect_marker markers[k_impact_marker_count];
		s_effect_parameters parameters;

		effect_markers_from_impact(point, direction, markers, normal);
		projectile_impact_parameters_reset(&parameters);

		// A hit on an object can follow the struck node as it moves.
		if (attached)
		{
			parameters.flags = k_attach_effect;
			parameters.object_index = object_index;
			parameters.node_index = node_index;
		}
		parameters.scale_a = effect_strength;
		parameters.markers = markers;
		parameters.scale_b = remaining_target_vitality;
		parameters.marker_count = NUMBEROF(markers);
		projectile_get_material_effects(point, definition, _effect_slot_detonate, material_index, &effect_indices[0],
			&effect_indices[1], &effect_indices[2], &sounds[0], &sounds[1], &sounds[2]);
		// The attached effect, if requested and defined, replaces the material effects and sounds.
		if (use_attached_effect && definition->attached_effect_index != NONE)
		{
			parameters.flags |= k_force_effect_creation;
			parameters.tag_index = definition->attached_effect_index;
			effect_new_from_parameters(&parameters);
			return;
		}
		for (i = 0; i < NUMBEROF(effect_indices); i++)
		{
			if (effect_indices[i] != NONE)
			{
				parameters.tag_index = effect_indices[i];
				effect_new_from_parameters(&parameters);
			}
		}
		parameters.flags |= k_force_effect_creation;

		// The projectile can supply one more effect in addition to the material layers.
		if (definition->material_effect_index != NONE)
		{
			parameters.tag_index = definition->material_effect_index;
			effect_new_from_parameters(&parameters);
		}
	}

	// Play each sound at the impact point, even for an effect attached to a node.
	for (i = 0; i < NUMBEROF(sounds); i++)
	{
		long sound_index = sounds[i];

		if (sound_index != NONE)
		{
			s_sound_position position;
			s_sound_request request;

			position.position = *point;
			position.compressed_forward = vector3d_compress(direction);
			position.velocity = *g_real_math_zero_vector3d;
			position.location = location;
			request.location.distance_mode = _sound_distance_from_point;
			request.location.flags = 0;
			request.location.spatial = position;
			request.location.scale = 1.0f;
			request.location.spatialization = _sound_spatialization_in_world;
			request.location.requested_spatialization = _sound_spatialization_in_world;
			request.location.gain = 0;
			request.object_index = NONE;
			request.platform_playback = NONE;
			request.marker = NULL;
			request.source = NULL;
			request.variant = NULL;
			sound_play_request(&request, sound_index);
		}
	}
}

// Gives a random number from lower to upper, from the seed that stays in step across machines.
PRIVATE __forceinline real projectile_random_range(real lower, real upper)
{
	real random = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);

	return (upper - lower) * random + lower;
}

/* Returns the outermost parent of an object, the object itself if it has no parent, or NONE for NONE. */
PRIVATE inline long projectile_object_root(long object_index)
{
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = OBJECT_DATUM_AT(object_index)->parent_index;
	}
	return root;
}

// Initializes the projectile and always returns true to let object creation continue.
// placement points to the bytes of the s_object_placement_data that creates it.
// Clears the target and sets the timers, contrail slot, spin and underwater state.
// Adds forward launch speed to the placement velocity.
// @retail 0xf8200
bool __stdcall projectile_initialize(long projectile_index, byte const *placement, long out_of_memory_address)
{
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(PROJECTILE_GET(projectile_index)->tag_index);
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	// Each shot starts as a tracer. The weapon clears the flag for the shots between two tracers.
	bit_vector_set(&projectile->projectile.flags, _projectile_tracer_bit, true);
	projectile->target.object_index = NONE;
	projectile->target.marker_index = NONE;
	projectile->action = _projectile_continue;
	projectile->material_index = g_surface_material_none;
	PROJECTILE_FIELD(vector3f, projectile, surface_normal) = *g_real_math_up3d;
	projectile->ignore_object_index = projectile_object_root(PROJECTILE_PLACEMENT(long, placement, object_index));
	projectile->damage_scale = 1.0f;
	projectile->shot_id = NONE;
	projectile->age_ticks = 0;
	projectile->speed_scale = projectile_get_speed_scale(projectile->tag_index,
		PROJECTILE_PLACEMENT(long, placement, player_index));

	// Only a range of turn rates requires a random draw.
	if (definition->minimum_guidance_angular_speed == definition->maximum_guidance_angular_speed)
	{
		projectile->guidance_angular_speed = definition->minimum_guidance_angular_speed;
	}
	else
	{
		projectile->guidance_angular_speed =
			projectile_random_range(definition->minimum_guidance_angular_speed, definition->maximum_guidance_angular_speed);
	}

	real ticks;

	// The attachment timer starts with the minimum fuse time. Sticking can change its rate.
	if (TEST_FIELD_BIT(definition->flag_bits.uses_attachment_timer))
		ticks = g_game_time_globals->ticks_per_second * definition->minimum_fuse_time;
	else if (definition->minimum_fuse_time == definition->maximum_fuse_time)
		ticks = g_game_time_globals->ticks_per_second * definition->minimum_fuse_time;
	else
		ticks = projectile_random_range(definition->minimum_fuse_time, definition->maximum_fuse_time) *
			g_game_time_globals->ticks_per_second;
	if (ticks >= 1.0f)
		PROJECTILE_FIELD(real, projectile, lifetime_step) = 1.0f / ticks;

	// Arming sets the earliest tick for normal detonation. Damage can trigger an explosion sooner.
	real arming_ticks = g_game_time_globals->ticks_per_second * definition->arming_seconds;

	if (arming_ticks >= 1.0f)
		projectile->arming_step = 1.0f / arming_ticks;

	projectile->attachment_index = NONE;
	// A non-tracer drops the first contrail on its first tick.
	for (short i = 0; i < definition->object.attachments.count; i++)
	{
		if (((s_attachment_definition const *)definition->object.attachments.address)[i].group == _tag_code_contrail)
		{
			projectile->attachment_index = i;
			break;
		}
	}

	// Placement velocity can include platform motion and an actor's launch speed adjustment.
	real speed = projectile->speed_scale * definition->launch_speed;
	vector3f *forward = &projectile->forward;

	vector3f_add_scaled(&projectile->linear_velocity, forward, speed, &projectile->linear_velocity);
	projectile->curve_speed = projectile->speed_scale * definition->launch_speed;
	bit_vector_set(&projectile->projectile.flags, _projectile_speed_override_bit, false);

	// The medium at the bounds center determines the initial damage range.
	bool under_water = false;
	short cluster_index = projectile->location.cluster_index;

	if (cluster_index != NONE)
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		s_level_cluster *cluster = &bsp->clusters[cluster_index];

		// A cluster can be wholly submerged or split by the plane.
		if ((byte)cluster->fog_reference != k_cluster_without_fog)
		{
			s_bsp_fog_plane *plane = &bsp->fog_planes[cluster->fog_reference & k_fog_reference_index_mask];
			point3f *center = &projectile->bounds_center;

			if (plane->material_type != NONE &&
				(!(cluster->fog_reference & k_fog_reference_plane_flag) ||
				0.0f > plane_distance_to_point(&plane->plane, center)))
			{
				under_water = true;
			}
		}
	}
	bit_vector_set(&projectile->object.flags, _object_underwater_bit, under_water);

	projectile_update_spin(projectile_index);
	projectile_update_range_for_medium(projectile_index);
	bit_vector_set(&projectile->object.flags, _object_shadow_disabled_bit, true);
	bit_vector_set(&projectile->object.flags, _object_delete_on_deactivation_bit, true);
	projectile->initial_position = PROJECTILE_PLACEMENT(point3f, placement, position);
	PROJECTILE_FIELD(long, projectile, weapon_definition_index) = NONE;

	long owner_index = PROJECTILE_PLACEMENT(long, placement, object_index);

	// A shot from a biped with stable support inherits its platform state and turns if the platform allows it.
	// The test is that of biped_has_stable_support, applied to the shooter's outermost parent.
	if (owner_index != NONE)
	{
		long root = projectile_object_root(owner_index);
		s_object_header_datum *header =
			&((s_object_header_datum *)g_object_headers->data)[root & k_object_pool_index_mask];

		if ((1 << header->type) & k_object_biped_flag)
		{
			s_object_common_datum *unit = header->object;
			long settled_carrier_index = ((s_biped_record *)unit)->settled_carrier_index;

			if (settled_carrier_index != NONE &&
				(TEST_FIELD_BIT(unit->was_carried_by_platform) || TEST_FIELD_BIT(unit->carried_by_platform) ||
					settled_carrier_index == ((s_biped_record *)unit)->carrier_object_index))
			{
				bit_vector_set(&projectile->projectile.flags, _projectile_rotates_with_platform_bit, true);
				word_flags_set(&projectile->rigid_body_flags, _carried_by_platform_bit,
					TEST_FIELD_BIT(header->object->carried_by_platform));
				word_flags_set(&projectile->rigid_body_flags, _was_carried_by_platform_bit,
					TEST_FIELD_BIT(header->object->was_carried_by_platform));
				projectile->object.platform_index = header->object->platform_index;
			}
		}
	}
	return true;
}

// The direction in which the aim point wanders, in radians.
struct s_projectile_aim_angles
{
	real yaw;
	real pitch;
};

// Converts the guidance yaw and pitch to a direction for the wandering aim point.
static __forceinline void projectile_aim_direction_from_angles(vector3f *out, s_projectile_aim_angles const *angles)
{
	unrounded_real cosine_pitch = (unrounded_real)cos(angles->pitch);
	out->i = (unrounded_real)cos(angles->yaw) * cosine_pitch;
	out->j = (unrounded_real)sin(angles->yaw) * cosine_pitch;
	out->k = (real)sin(angles->pitch);
}

// Clamps the value to the given range. Guidance evaluates the value once.
// PIN can evaluate its argument up to three times.
static inline real projectile_pin_real(real value, real minimum, real maximum)
{
	return value < minimum ? minimum : (value > maximum ? maximum : value);
}

/* Gives the guided shot's aim point for this step. The target object must be valid.
   With a positive target_lead_factor and a shot speed above 0.0001 units per second, it predicts up to 2 seconds of
   travel from the target's root object velocity, scales the travel by the factor and limits the lead to 2 units.
   With uses_spiral_guidance and a distance above 0.0001 units, the aim point spirals around the predicted point.
   The spiral uses the direction and distance before the lead. A vertical line of sight gives no spiral offset.
   When the spiral test fails, the aim point wanders by up to 0.8 units unless
   disables_guidance_wander is set.
   Wander fades within 10 units of the predicted point and stops within 2 units. */
// @retail 0xf87f0
void projectile_compute_guidance_point(long projectile_index, point3f *aim_point)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	s_projectile_target *target = &projectile->target;
	// The address is worked out in bytes to match the original's code.
	point3f *center = (point3f *)((byte *)projectile + offsetof(s_projectile, bounds_center));
	point3f aim_position;
	vector3f to_target;

	projectile_get_target_point(target, &aim_position);
	vector3d_from_points3d(center, &aim_position, &to_target);

	real distance = normalize3d(&to_target);

	// Predict the target position using its root velocity and the current flight speed.
	if (definition->target_lead_factor > 0.0f)
	{
		real speed = magnitude3d(&projectile->linear_velocity);

		if (speed > k_real_epsilon)
		{
			vector3f target_velocity;

			object_root_read_velocities(target->object_index, &target_velocity, NULL);

			real target_speed = vector3f_normalize_get_length(&target_velocity);
			real time = distance / speed;
			time = projectile_pin_real(time, 0.0f, k_maximum_lead_time);
			real lead = definition->target_lead_factor * target_speed;
			lead *= time;
			lead = projectile_pin_real(lead, 0.0f, k_maximum_lead_distance);

			point_offset_along_vector(&aim_position, &target_velocity, lead, &aim_position);
		}
	}

	// Spiral around the line of sight, tightening the radius on approach.
	if (TEST_FIELD_BIT(definition->flag_bits.uses_spiral_guidance) && distance > k_real_epsilon)
	{
		// Starts sideways to the line of sight and turns about it with time.
		vector3f spiral_direction;

		cross3f_staged(g_real_math_up3d, &to_target, &spiral_direction);
		vector3f_normalize_get_length(&spiral_direction);

		real time = game_time_get_seconds();
		real angle = time * k_spiral_angular_speed;
		real radius = projectile_pin_real(distance * k_spiral_radius_per_unit, 0.0f, k_maximum_spiral_radius);
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);

		vector3f_rotate_about_axis(&spiral_direction, &to_target, sine, cosine);
		point_offset_along_vector(&aim_position, &spiral_direction, radius, aim_point);
		return;
	}
	else if (!TEST_FIELD_BIT(definition->flag_bits.disables_guidance_wander))
	{
		vector3f offset;

		vector3d_from_points3d(&aim_position, center, &offset);

		real range = magnitude3d(&offset);
		real radius;

		if (range > k_full_wander_distance)
			radius = k_maximum_wander;
		else if (range > k_no_wander_distance)
		{
			radius = (range - k_no_wander_distance) * k_wander_per_unit;
			radius = projectile_pin_real(radius, 0.0f, k_maximum_wander);
		}
		else
			radius = 0.0f;

		// Offset the two curves so shots fired together can wander apart. The salt in the
		// upper 16 bits of the projectile index distinguishes successive uses of a pool slot.
		long ticks = g_game_time_globals->game_time;
		real pitch_time = (real)((ticks + (projectile_index >> (long)k_record_pool_salt_shift) * k_pitch_phase_ticks) &
			k_wander_tick_mask) * g_game_time_globals->seconds_per_tick;
		real yaw = curve_evaluate_periodic(_periodic_curve_noise_smooth,
			(real)((ticks + (projectile_index >> (long)k_record_pool_salt_shift) * k_yaw_phase_ticks) &
			k_wander_tick_mask) * g_game_time_globals->seconds_per_tick * (1.0f / k_wander_seconds_per_curve_unit)) * k_unit_full_turn;
		s_projectile_aim_angles angles;
		angles.pitch = k_unit_half_turn - curve_evaluate_periodic(_periodic_curve_noise_smooth,
			pitch_time * (1.0f / k_wander_seconds_per_curve_unit)) * k_half_pi;
		angles.yaw = yaw;
		vector3f wander;
		projectile_aim_direction_from_angles(&wander, &angles);
		point_offset_along_vector(&aim_position, &wander, radius, aim_point);
		return;
	}
	*aim_point = aim_position;
}

/* Detonations probe only downward for a surface. */
vector3f const g_projectile_detonation_probe_table[] = { { 0.0f, 0.0f, -1.0f } };

// Detonates the shot once, possibly with others on the same target. Only distributed clients
// skip damage. They still play effects and sound here. Flight hides copies of host shots instead of calling
// this function and leaves playback to the host's event.
// advance_contrail updates the trail to detonation, remaining_seconds before the tick ends, and leaves it attached.
// @retail 0xfc330
void __stdcall projectile_trigger_explosion(long projectile_index, bool advance_contrail, real remaining_seconds)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);

	if (TEST_FIELD_BIT(projectile->flags.has_detonated))
		return;

	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	// Some fields of the definition are read through this byte pointer to match the original's code.
	byte *definition_bytes = (byte *)definition;
	bool combined = false;
	long combined_parent_index = NONE;
	bool airburst = true;
	real damage_scale = projectile->damage_scale;

	bit_vector_set(&projectile->projectile.flags, _projectile_detonated_bit, true);
	if (TEST_FIELD_BIT(definition->flag_bits.combines_attached_projectiles) &&
		!(TEST_FIELD_BIT(projectile->flags.was_combined)) &&
		projectile->parent_object_index != NONE)
	{
		s_object_common_datum *parent = OBJECT_DATUM_AT(projectile->parent_object_index);
		long attached_count = 0;

		// Only shots on a living parent count.
		if (!(TEST_FIELD_BIT(parent->body_depleted)))
		{
			for (long child_index = PROJECTILE_CHILD_LINK(parent, first_child_index); child_index != NONE; )
			{
				s_projectile *child = PROJECTILE_GET(child_index);

				if (child->tag_index == projectile->tag_index && !(TEST_FIELD_BIT(child->flags.was_combined)))
					attached_count++;
				child_index = PROJECTILE_CHILD_LINK(child, next_sibling_index);
			}
		}

		/* Above the nonzero limit, the last matches up to that limit combine on a living biped
		   other than a campaign player. Earlier matches get random reductions to both timer fractions.
		   Seat grenade direct damage takes priority over the group's direct damage. */
		if (parent->object_type == _object_kind_biped &&
			PROJECTILE_TAG_FIELD(short, definition_bytes, maximum_attached_count) &&
			(short)attached_count > PROJECTILE_TAG_FIELD(short, definition_bytes, maximum_attached_count) &&
			!(((s_unit_record *)parent)->controlling_player != NONE &&
				g_current_game->game_mode == _game_mode_campaign_level))
		{
			// The blast starts at the mean position of the shots, adjusted for walls.
			real inverse_count = 1.0f;
			point3f center = *g_real_math_origin3d;

			for (long child_index = PROJECTILE_CHILD_LINK(parent, first_child_index); child_index != NONE; )
			{
				s_projectile *child = PROJECTILE_GET(child_index);

				if (child->tag_index == projectile->tag_index && !(TEST_FIELD_BIT(child->flags.was_combined)))
				{
					if ((short)attached_count <= definition->maximum_attached_count)
					{
						point3f child_position;

						// Shots in the group cannot detonate again on their own.
						bit_vector_set(&child->projectile.flags, _projectile_combined_bit, true);
						bit_vector_set(&child->projectile.flags, _projectile_detonated_bit, true);
						child->lifetime_fraction = 0.0f;
						child->arming_fraction = 0.0f;
						object_get_world_position(child_index, &child_position);
						center.x += child_position.x;
						center.y += child_position.y;
						center.z = center.z + child_position.z;
					}
					else
					{
						dword *seed = &g_random_seeds->deterministic_seed;

						child->lifetime_fraction = random_draw_fraction(seed) * child->lifetime_fraction;
						child->arming_fraction = random_draw_fraction(seed) * child->arming_fraction;
					}
					attached_count--;
				}
				child_index = PROJECTILE_CHILD_LINK(child, next_sibling_index);
			}

			inverse_count /= (real)definition->maximum_attached_count;

			center.x *= inverse_count;
			center.y *= inverse_count;
			center.z *= inverse_count;
			// Save the target for any direct damage before detaching the shot.
			combined_parent_index = projectile->parent_object_index;
			object_detach_from_parent(projectile_index);
			{
				point3f prior_position = projectile->position;
				object_set_position_and_axes(projectile_index, &center, NULL, NULL, NULL, false);
				object_move_out_of_wall(projectile_index, &prior_position, projectile->parent_object_index);
			}
			combined = true;
		}
	}

	point3f position;
	vector3f forward;
	vector3f up;

	// Sound and effects use the final explosion center.
	object_get_world_position(projectile_index, &position);
	object_get_facing_in_world(projectile_index, &forward, &up);
	if (definition->detonation_sound_index != NONE)
	{
		s_sound_position sound_position;

		sound_position.position = position;
		sound_position.compressed_forward = vector3d_compress(&forward);
		sound_position.velocity = *g_real_math_zero_vector3d;
		sound_position.location = projectile->location;
		sound_play_at_position(&sound_position, 1.0f, definition->detonation_sound_index);
	}
	// Advance the contrail by the part of the tick that precedes detonation.
	if (advance_contrail)
	{
		long contrail_index = projectile_get_contrail(projectile_index);

		if (contrail_index != NONE)
			contrail_update(contrail_index, false, g_game_time_globals->seconds_per_tick - remaining_seconds);
	}

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		// Apply any direct damage to the parent before area damage.
		long damage_index;

		if (TEST_FIELD_BIT(projectile->flags.is_seat_grenade))
			damage_index = definition->seat_grenade_direct_damage_index;
		else if (combined)
			damage_index = definition->combined_direct_damage_index;
		else
			damage_index = definition->detonation_direct_damage_index;

		long object_index = combined ? combined_parent_index : projectile->parent_object_index;

		if (object_index != NONE && damage_index != NONE)
		{
			s_damage_event damage;

			damage_event_initialize(&damage, damage_index);
			damage.damage_kind =
				(definition->damage_reporting_type & k_damage_reporting_mask) | k_damage_from_behind_or_attachment;
			damage.scale = damage_scale;
			damage.flags |= k_damage_from_attached_projectile | k_damage_scale_for_actor;
			object_get_facing_in_world(projectile_index, &damage.direction, NULL);
			object_get_world_position(projectile_index, &damage.position);
			damage.origin = damage.position;
			damage.shot_identifier = projectile->shot_id;
			object_get_owner(projectile_index, &damage.owner);
			damage_apply_to_object(&damage, object_index, NONE, NONE, NONE, NULL);
		}
	}

	c_surface_material_index material_index(projectile->material_index);
	real probe_length = definition->airburst_probe_length;
	// Unless combined, airbursts share the ordinary detonation flag and replay as ordinary blasts on clients.
	dword effect_flags = 0;

	/* Only a missed downward probe gives an airburst. A shot with no probe length, a parent or
	   resting physics keeps its previous material. If the original impact response is detonation,
	   the explosion skips the material effects even when the shot hits too slowly for the impact
	   to play them. A failed attempt to pass through a surface can also cause detonation, but it
	   does not set that skip flag. */
	if (probe_length == 0.0f || projectile->parent_object_index != NONE ||
		(projectile->motion_state_flags & k_motion_at_rest))
	{
		airburst = false;
	}
	else
	{
		material_index = c_surface_material_index(g_surface_material_none);
		for (dword i = 0; i < NUMBEROF(g_projectile_detonation_probe_table); i++)
		{
			s_collision_test_result collision;
			vector3f vector;
			vector3f const *probe = &g_projectile_detonation_probe_table[i];

			vector.i = probe->i * probe_length;
			vector.j = probe->j * probe_length;
			collision.material_type = NONE;
			vector.k = probe->k * probe_length;
			if (collision_trace_line(k_collision_shot_mask, &position, &vector, projectile_index, NONE, &collision))
			{
				material_index = c_surface_material_index(collision.material_type);
				airburst = false;
				break;
			}
		}
	}

	long effect_index;

	// A combined blast uses its own effect even in midair.
	if (combined)
		effect_index = PROJECTILE_TAG_FIELD(long, definition_bytes, combined_detonation_effect_index);
	else if (airburst)
		effect_index = PROJECTILE_TAG_FIELD(long, definition_bytes, airburst_effect_index);
	else
		effect_index = PROJECTILE_TAG_FIELD(long, definition_bytes, detonation_effect_index);

	s_projectile *current = PROJECTILE_GET(projectile_index);
	s_effect_owner owner;

	owner.object_index = current->object.owner_object_index;
	owner.player_index = PROJECTILE_FIELD(long, current, object.owner_player_index);
	owner.team = current->object.owner_team;
	if (!(material_index == c_surface_material_index(NONE)) &&
		!(TEST_FIELD_BIT(projectile->flags.skips_material_effects)))
	{
		bit_vector_set(&projectile->projectile.flags, _projectile_skips_material_effects_bit, true);
		effect_flags = k_material_effect_flag;
		projectile_play_material_effects(projectile->tag_index, &position, &forward, &owner, material_index.m_index,
			&projectile->surface_normal);
	}

	// The effect comes from the group or the single projectile.
	if (effect_index != NONE)
	{
		if (combined)
			effect_flags |= k_combined_detonation_effect_flag;
		else
			effect_flags |= k_detonation_effect_flag;
		projectile_spawn_detonation_effect(projectile->tag_index, &position, &forward, &owner, combined, airburst);
	}
	if (definition->detonation_sound_index != NONE)
		effect_flags |= k_detonation_sound_flag;
	// Clients do not report the effects.
	switch (g_current_game->simulation_mode)
	{
	case _simulation_synchronous_client:
	case _simulation_distributed_client:
		break;
	default:
		if (effect_flags)
			simulation_event_send_projectile_effect(projectile_index, &material_index.m_index,
				&projectile->surface_normal, effect_flags);
		break;
	}

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		// A combined explosion takes priority over the seat grenade for area damage.
		long area_index;

		if (combined)
			area_index = PROJECTILE_TAG_FIELD(long, definition_bytes, combined_area_damage_index);
		else if (TEST_FIELD_BIT(projectile->flags.is_seat_grenade))
			area_index = PROJECTILE_TAG_FIELD(long, definition_bytes, seat_grenade_area_damage_index);
		else
			area_index = PROJECTILE_TAG_FIELD(long, definition_bytes, detonation_area_damage_index);

		if (area_index != NONE)
		{
			s_damage_event damage;
			damage_event_initialize(&damage, area_index);
			damage.damage_kind = definition->damage_reporting_type & k_damage_reporting_mask;

			s_projectile *object = PROJECTILE_GET(projectile_index);

			damage.owner.object_index = object->object.owner_object_index;
			damage.owner.player_index = PROJECTILE_FIELD(long, object, object.owner_player_index);
			damage.owner.team = object->object.owner_team;
			damage.scale = damage_scale;
			object_get_root_location(projectile_index, &damage.location);
			damage.origin = position;
			damage.position = position;
			damage.direction = forward;
			damage.shot_identifier = projectile->shot_id;
			damage_apply_in_radius(&damage, NONE);
		}
	}
	// Create the widgets in the projectile's definition, such as cloth. Object creation skips them for projectiles.
	object_widgets_new(projectile_index);
	ai_report_projectile_event(projectile_index, &position, _ai_stimulus_detonation, definition->detonation_noise, 1);
}

void projectile_resolve_collision(vector3f *velocity, long projectile_index, s_collision_test_result const *collision,
	point3f *end_point, vector3f *bounce_velocity, long collision_count);

/* Returns true if the shot is armed and a pending detonation can proceed at the end of the tick.
   A zero arming step arms the shot at once. */
PRIVATE inline bool projectile_armed(s_projectile const *projectile)
{
	return projectile->arming_step == 0.0f || !(1.0f > projectile->arming_fraction);
}

/* Returns true when this machine is a distributed client and the object has a replication_entity_index,
   which marks it as a copy of the host's object. */
PRIVATE inline bool projectile_is_replicated_on_client(long object_index)
{
	bool result = false;

	if (g_current_game->simulation_mode == _simulation_distributed_client)
		result = OBJECT_DATUM_AT(object_index)->replication_entity_index != NONE;
	return result;
}

/* Advances timers and flight one tick. A hit can leave time for another step.
   Supply the initial velocity in bounce_velocity, or the rotated relative velocity if a platform
   turns the shot. Each bounce updates it. Flight can request deletion or hide a client copy. */
// @retail 0xf8eb0
void projectile_advance_flight(long projectile_index, vector3f *bounce_velocity)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(PROJECTILE_GET(projectile_index)->tag_index);
	real remaining = g_game_time_globals->seconds_per_tick;
	bool sound_requested = false;
	short collision_count = 0;

	// Only tracers keep their first contrail.
	if (!bit_vector_test(&projectile->projectile.flags, _projectile_tracer_bit))
	{
		long contrail_index = projectile_get_contrail(projectile_index);

		if (contrail_index != NONE)
		{
			contrail_delete_points(contrail_index);
			record_pool_release(g_contrails, contrail_index);
		}
		projectile_set_contrail(projectile_index, NONE);
		projectile->attachment_index = NONE;
	}

	{
		s_collision_test_result collision;
		bool start_timer;

		// Arming advances every tick. The fuse waits for its start condition or an attachment.
		projectile->arming_fraction += projectile->arming_step;
		projectile->age_ticks = projectile->age_ticks + 1;
		switch (definition->timer_start_condition)
		{
		case _timer_on_floor_hit:
			start_timer = bit_vector_test(&projectile->projectile.flags, _projectile_hit_floor_bit);
			break;
		case _timer_near_rest:
			start_timer = bit_vector_test(&projectile->projectile.flags, _projectile_near_rest_bit);
			break;
		case _timer_on_any_hit:
			start_timer = bit_vector_test(&projectile->projectile.flags, _projectile_hit_bit);
			break;
		default:
			start_timer = true;
			break;
		}
		if (bit_vector_test(&projectile->projectile.flags, _projectile_timer_started_bit) ||
			bit_vector_test(&projectile->projectile.flags, _projectile_attached_bit) || start_timer)
		{
			if (!bit_vector_test(&projectile->projectile.flags, _projectile_timer_started_bit))
				bit_vector_set(&projectile->projectile.flags, _projectile_timer_started_bit, true);

			real lifetime_step = projectile->lifetime_step;

			projectile->lifetime_fraction += lifetime_step;
			if (projectile->lifetime_fraction >= 1.0f)
				projectile_request_end_action(projectile_index, _projectile_go_off);
		}

		// An unarmed shot can keep moving with a detonation pending.
		while (remaining > 0.0f &&
			(projectile->action == _projectile_continue ||
				(projectile->action == _projectile_go_off && projectile->arming_step != 0.0f &&
					projectile->arming_fraction < 1.0f)) &&
			!bit_vector_test(&projectile->projectile.flags, _projectile_attached_bit) &&
				!field_bit_test(projectile->motion_state_flags, _object_motion_at_rest_bit) &&
			!bit_vector_test(&projectile->projectile.flags, _projectile_resting_on_platform_bit) &&
				projectile->parent_object_index == NONE)
		{
			real step_start = remaining;
			collision.material_type = NONE;
			bool traced_path = false;
			real speed = magnitude3d(&projectile->linear_velocity);
			real average_speed = speed;
			vector3f velocity = projectile->linear_velocity;
			vector3f average_velocity = projectile->linear_velocity;

			// Steer toward the aim point. For player targets, scale the turn rate by difficulty or use Normal outside
			// the campaign.
			if (projectile->target.object_index != NONE && object_try_get(projectile->target.object_index, NONE) &&
				projectile->guidance_angular_speed > 0.0f)
			{
				real rate = projectile->guidance_angular_speed;
				s_projectile_target const *aim_target = &projectile->target;

				if (TEST_FIELD_BIT((1 << OBJECT_DATUM_AT(aim_target->object_index)->object_type) & k_object_unit_mask) &&
					UNIT_RECORD_AT(aim_target->object_index)->controlling_player != NONE)
				{
					rate *= game_get_campaign_modifier(_player_target_guidance_modifier);
				}

				point3f aim_point;
				vector3f to_aim;
				vector3f axis;

				projectile_compute_guidance_point(projectile_index, &aim_point);
				vector3d_from_points3d(&projectile->position, &aim_point, &to_aim);
				cross3f_staged(&projectile->linear_velocity, &to_aim, &axis);
				if ((bit_vector_test(&definition->flags, _projectile_guide_behind_bit) ||
					dot3f(&to_aim, &projectile->linear_velocity) > 0.0f) &&
					vector3f_normalize_get_length(&axis) > 0.0f)
				{
					real angle = rate * remaining;

					vector3d_rotate_about_axis(&velocity, &axis, (real)sin(angle), (real)cos(angle));
					if (bit_vector_test(&definition->flags, _projectile_face_aim_point_bit))
					{
						vector3f guided_forward = to_aim;
						vector3f guided_up = projectile->up;
						vector3f side;

						vector3f_normalize_get_length(&guided_forward);
						cross3f(&guided_forward, &guided_up, &side);
						cross3f_staged(&side, &guided_forward, &guided_up);
						vector3f_normalize_get_length(&guided_up);
						object_set_position_and_axes(projectile_index, NULL, &guided_forward, &guided_up, NULL, false);
					}
				}
			}

			// Add the change in curve speed along the forward axis to preserve inherited motion.
			// A speed override keeps the turn but leaves travel based on the starting velocity.
			// Without an override, a zero launch or terminal speed cancels the turn in velocity.
			if (!bit_vector_test(&projectile->projectile.flags, _projectile_speed_override_bit))
			{
				if (definition->launch_speed != 0.0f && definition->terminal_speed != 0.0f)
				{
					vector3f forward = projectile->forward;
					real interpolation = PIN((projectile->curve_distance - definition->acceleration_start_distance *
						projectile->speed_scale) *
						definition->inverse_acceleration_distance, 0.0f, 1.0f);
					real new_speed = ((definition->terminal_speed - definition->launch_speed) * interpolation +
						definition->launch_speed) * projectile->speed_scale;
					real change = new_speed - projectile->curve_speed;

					projectile->curve_speed = new_speed;
					projectile->curve_distance += new_speed * remaining;
					vector3f_add_scaled(&velocity, &forward, change, &velocity);
					average_velocity.i = (projectile->linear_velocity.i + velocity.i) * 0.5f;
					average_velocity.j = (projectile->linear_velocity.j + velocity.j) * 0.5f;
					average_velocity.k = (projectile->linear_velocity.k + velocity.k) * 0.5f;

					real new_magnitude = magnitude3d(&velocity);

					average_speed = (new_magnitude + speed) * 0.5f;
					if (definition->maximum_range == 0.0f && definition->maximum_fuse_time == 0.0f &&
						projectile->distance_traveled >= projectile->damage_range)
					{
						projectile_request_end_action(projectile_index, _projectile_remove);
					}
				}
				else
				{
					velocity = projectile->linear_velocity;
					average_velocity = projectile->linear_velocity;
				}
			}

			// Use the average vertical speed for travel and the final speed for the next step.
			real gravity = bit_vector_test(&projectile->object.flags, _object_underwater_bit) ?
				definition->underwater_gravity_scale * physics_gravity_get() :
					definition->gravity_scale * physics_gravity_get();
			real drop = gravity * remaining;

			velocity.k -= drop;
			average_velocity.k -= drop * 0.5f;

			// Limit the trace by range using speed before gravity, but keep the full step time.
			real fraction;
			real step_distance;

			if (definition->maximum_range != 0.0f &&
				projectile->distance_traveled + (step_distance = average_speed * remaining) > definition->maximum_range)
			{
				if (average_speed != 0.0f)
					fraction = (definition->maximum_range - projectile->distance_traveled) / step_distance;
				else
					fraction = 0.0f;
				projectile_request_end_action(projectile_index, _projectile_go_off);
			}
			else
			{
				fraction = 1.0f;
			}

			point3f end_point;

			end_point.x = average_velocity.i * (fraction * remaining) + projectile->position.x;
			end_point.y = average_velocity.j * (fraction * remaining) + projectile->position.y;
			end_point.z = average_velocity.k * (fraction * remaining) + projectile->position.z;

			bool hit = false;

			/* A further step after ten hits requests detonation instead of tracing another line. */
			if (collision_count != k_maximum_hits_per_tick)
			{
				if (projectile->action != _projectile_remove)
				{
					traced_path = true;
					hit = projectile_path_has_collision(projectile_index, &end_point, &collision);
					if (hit)
					{
						vector3f change;

						// Apply the hit fraction to the full step's velocity change and time even on a shortened trace.
						remaining = (1.0f - collision.t) * remaining;
						vector3d_from_points3d((point3f const *)&projectile->linear_velocity, (point3f const *)&velocity,
							&change);
						vector3f_add_scaled(&projectile->linear_velocity, &change, collision.t, &velocity);
						bit_vector_set(&projectile->projectile.flags, _projectile_hit_bit, true);
						if (collision.normal.k > k_floor_normal_threshold)
							bit_vector_set(&projectile->projectile.flags, _projectile_hit_floor_bit, true);
						ai_on_projectile_impact(projectile_index, collision.struck_object_index);
						projectile->ignore_object_index = NONE;
						collision_count += 1;
						projectile_resolve_collision(&velocity, projectile_index, &collision, &end_point, bounce_velocity,
							collision_count);
						ai_report_projectile_event(projectile_index, &collision.point, _ai_stimulus_projectile_impact,
							definition->impact_noise, 1);
					}
				}
			}
			else
			{
				projectile_request_end_action(projectile_index, _projectile_go_off);
			}
			if (!hit)
				remaining = 0.0f;

			if (!bit_vector_test(&projectile->projectile.flags, _projectile_attached_bit) && traced_path)
			{
				vector3f movement;
				vector3f forward = projectile->forward;
				vector3f up = projectile->up;

				vector3d_from_points3d(&projectile->position, &end_point, &movement);

				vector3f const *moved_by = &movement;

				// Count travel for range and flyby sound unless this step attaches the shot.
				projectile->distance_traveled += magnitude3d(moved_by);
				if (!sound_requested && definition->flyby_sound_index != NONE)
				{
					for (long listener = 0; listener < k_flyby_listener_count; listener++)
					{
						if (sound_play_projectile_flyby(listener, projectile->firing_player_index,
							definition->flyby_sound_index, &collision.end_location,
							&projectile->position, &movement))
						{
							sound_requested = true;
						}
					}
				}

				// Spin about the forward axis when aligned to velocity, otherwise about the stored axis.
				if (bit_vector_test(&definition->flags, _projectile_align_to_velocity_bit) &&
					(velocity.i != 0.0f || velocity.j != 0.0f || velocity.k != 0.0f))
				{
					forward = velocity;

					real length = vector3f_normalize_get_length(&forward);

					if (length > 0.0f)
					{
						vector3f side;

						cross3f_staged(&up, &forward, &side);
						cross3f_staged(&forward, &side, &up);

						real up_length = vector3f_normalize_get_length(&up);

						if (up_length == 0.0f)
							vector3f_normalize_get_length(vector3f_get_any_perpendicular(&forward, &up));
					}
					else
					{
						forward = projectile->forward;
					}
					vector3f_rotate_about_axis(&up, &forward, projectile->rotation_sine, projectile->rotation_cosine);
				}
				else if (TEST_FIELD_BIT(projectile->flags.rotating))
				{
					vector3d_rotate_about_axis(&forward, &projectile->rotation_axis, projectile->rotation_sine,
						projectile->rotation_cosine);
					vector3f_rotate_about_axis(&up, &projectile->rotation_axis, projectile->rotation_sine,
						projectile->rotation_cosine);
				}

				object_set_position_and_axes(projectile_index, &end_point, &forward, &up, &collision.end_location, false);
				object_store_velocities(projectile_index, &velocity, NULL, false);
				physlib_object_set_velocity(projectile_index, &velocity, NULL, true);
				if (length_sq3f(&velocity) > k_real_epsilon)
				{
					object_set_physics_at_rest(projectile_index, false);
					object_wake_with_parents(projectile_index);
					object_request_late_update(projectile_index);
				}
				// Advance the contrail at intermediate hits.
				if (remaining > 0.0f && collision_count != 0)
				{
					long contrail_index = projectile_get_contrail(projectile_index);

					if (contrail_index != NONE)
					{
						real elapsed = step_start - remaining;

						contrail_update(contrail_index, false, elapsed);
					}
				}
			}
		}
	}

	// Wait for arming before detonating. Client copies stay hidden until the host deletes them.
	switch (projectile->action)
	{
	case _projectile_go_off:
		if (!projectile_armed(projectile))
			break;
		if (simulation_object_is_client_copy(projectile_index))
		{
			projectile_request_end_action(projectile_index, _projectile_remove);
		}
		else
		{
			bool no_collision_this_tick = collision_count == 0;

			projectile_trigger_explosion(projectile_index, no_collision_this_tick, remaining);
		}
		// Fall through to hide a client copy or request deletion after detonation.
	case _projectile_remove:
		if (simulation_object_is_client_copy(projectile_index))
		{
			s_projectile *current = PROJECTILE_GET(projectile_index);

			if (!bit_vector_test(&current->object.flags, _object_hidden_bit))
			{
				if (object_root_is_in_clusters(projectile_index))
					object_relink_attached_lights(projectile_index, k_remove_attached_lights, 0, 0, false);
				bit_vector_set(&current->object.flags, _object_hidden_bit, true);
				object_refresh_cluster_record(projectile_index);
			}
		}
		else
		{
			object_request_deletion(projectile_index);
		}
		break;
	}
}

// The kind (e_object_kind) of an object that the shot hit.
#define COLLIDED_OBJECT_TYPE(index) \
	(((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask].type)

// Starts a sound at a fixed world position and returns its index, or NONE on failure.
PRIVATE inline long projectile_sound_start(s_sound_position const *position, real scale, long tag_index)
{
	s_sound_request request;

	request.location.distance_mode = _sound_distance_from_point;
	request.location.flags = 0;
	request.location.spatial = *position;
	request.location.scale = scale;
	request.location.spatialization = _sound_spatialization_in_world;
	request.location.requested_spatialization = _sound_spatialization_in_world;
	request.location.gain = 0;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	return sound_play_request(&request, tag_index);
}

/* Applies impact damage and uses the material response to choose motion, effects and sounds.
   velocity holds the incoming velocity on entry and the outgoing velocity on return.
   bounce_velocity starts with the tick's initial velocity or, if a platform turns the shot,
   the rotated velocity relative to the platform. Each bounce reflects bounce_velocity and adds
   only the change to velocity, so guidance and gravity do not contribute to the reflection.
   Distributed clients can use shield material without applying damage. For replicated shots that
   stick or detonate, they replay the original material's effects and sounds only if the host sends
   an impact event. The host skips the event when the speed into the surface is too low. */
// @retail 0xfaa60
void projectile_resolve_collision(vector3f *velocity, long projectile_index, s_collision_test_result const *collision,
	point3f *end_point, vector3f *bounce_velocity, long collision_count)
{
	s_projectile *projectile = PROJECTILE_GET(projectile_index);
	s_projectile_definition *definition = PROJECTILE_DEFINITION_GET(projectile->tag_index);
	c_surface_material_index material_index(collision->material_type);
	vector3f direction = *velocity;
	real effect_strength = 1.0f;
	real remaining_target_vitality = 0.0f;
	real speed = normalize3d(&direction);
	long sounds[k_material_effect_layers];
	long effect_indices[k_material_effect_layers];
	real damage_scale;

	effect_indices[0] = NONE;
	effect_indices[1] = NONE;
	effect_indices[2] = NONE;
	sounds[0] = NONE;
	sounds[1] = NONE;
	sounds[2] = NONE;
	if (speed == 0.0f)
		direction = *g_real_math_up3d;

	// Include the distance to this contact in the damage falloff.
	if (field_bit_test(definition->projectile.flags, _projectile_scale_damage_by_distance_bit))
	{
		vector3f offset;

		vector3d_from_points3d(&projectile->position, &collision->point, &offset);
		damage_scale = 1.0f - ((real)sqrt(basis_dot_xzy(&offset,
			&offset)) + projectile->projectile.distance_traveled) / projectile->projectile.damage_range;
		damage_scale = PIN(projectile->projectile.damage_scale * damage_scale, 0.0f, 1.0f);
	}
	else
		damage_scale = projectile->projectile.damage_scale;

	long mode = g_current_game->simulation_mode;

	// Save the object and node for the weapon fire event only if the first hit this tick is on a replicated object.
	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority && collision_count == 1 &&
		collision->type == _collision_hit_object &&
		field_bit_test(definition->projectile.flags, _projectile_flies_at_launch_bit) &&
			!field_bit_test(projectile->projectile.flags, _projectile_saved_hit_target_bit) &&
		collision->struck_object_index != NONE &&
		OBJECT_DATUM_AT(collision->struck_object_index)->replication_entity_index != NONE)
	{
		projectile->projectile.saved_hit_target.object_index = collision->struck_object_index;
		projectile->projectile.saved_hit_target.node_index = collision->node_index;
		bit_vector_set(&projectile->projectile.flags, _projectile_saved_hit_target_bit, true);
	}

	// Distributed clients choose the shield material locally. Hosts and synchronous clients use the damage result.
	if (collision->type == _collision_hit_object && definition->projectile.impact_damage_index != NONE)
	{
		if (g_current_game->simulation_mode == _simulation_distributed_client)
		{
			if (collision->struck_object_index != NONE)
			{
				long object_index = collision->struck_object_index;
				// Read through s_projectile to match the original's code.
				s_projectile *object = PROJECTILE_GET(object_index);

				if (object->object.shield_vitality > 0.0f &&
					!field_bit_test(object->object.vitality_state_flags, _vitality_body_depleted_bit) &&
					projectile->object.owner_object_index != object_index)
				{
					s_object_definition *object_definition =
						(s_object_definition *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
					long model_index = object_definition->model_tag_index;

					if (model_index != NONE)
					{
						s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
						long damage_info_count = model->damage_info_count;

						if (damage_info_count > 0)
						{
							s_damage_info *damage_info = model->damage_info;

							material_index.m_index = damage_info->shield_material_index.m_index;
							remaining_target_vitality = object->object.shield_vitality;
						}
					}
				}
			}
		}
		else
		{
			// The damage result can override the surface material.
			s_damage_event damage;

			damage_event_initialize(&damage, definition->projectile.impact_damage_index);
			bit_vector_set(&damage.flags, _damage_scale_for_actor_bit, true);
			damage.damage_kind = definition->projectile.damage_reporting_type & k_damage_reporting_mask;
			damage.scale = damage_scale;
			damage.shot_identifier = projectile->projectile.shot_id;
			object_get_owner(projectile_index, &damage.owner);
			damage.origin = collision->point;
			damage.position = collision->point;
			damage.direction = *velocity;
			vector3f_normalize_get_length(&damage.direction);
			damage_apply_to_object(&damage, collision->struck_object_index, collision->node_index, collision->region_index,
				collision->bsp_material_index, &collision->plane.n);
			if (global_material_get_by_index(damage.material_index))
				material_index = damage.material_index;
			remaining_target_vitality = damage.remaining_vitality;
		}
	}

	projectile->projectile.material_index = material_index.m_index;
	projectile->projectile.surface_normal = collision->plane.n;

	s_projectile_material_response *response = projectile_get_material_response(definition, material_index);
	// Playback uses the speed into the surface after noise. The alternate response uses full speed and the angle from
	// the surface.
	real normal_speed = 0.0f - dot3f(velocity, &collision->plane.n);

	if (response->effects.velocity_noise > 0.0f)
		normal_speed -= random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, 0.0f,
			response->effects.velocity_noise);

	real angle = vector3f_angle_between(&direction, &collision->plane.n) - k_half_pi;

	if (response->effects.angular_noise > 0.0f)
		angle += random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -response->effects.angular_noise,
			response->effects.angular_noise);

	// Test the alternate response against the shot speed, angle and kind of object hit.
	bool use_alternate = response->potential.chance_fraction > 0.0f;

	if (response->potential.angle.upper != 0.0f)
		use_alternate = use_alternate && angle >= response->potential.angle.lower && angle <= response->potential.angle.upper;
	if (response->potential.velocity.upper != 0.0f)
		use_alternate = use_alternate && speed >= response->potential.velocity.lower &&
			speed <= response->potential.velocity.upper;
	if (response->potential.flags & k_response_exclude_units)
		use_alternate = use_alternate && !(collision->type == _collision_hit_object &&
			TEST_FIELD_BIT((1 << COLLIDED_OBJECT_TYPE(collision->struck_object_index)) & k_object_unit_mask));
	if (response->potential.flags & k_response_units_only)
		use_alternate = use_alternate && collision->type == _collision_hit_object &&
			TEST_FIELD_BIT((1 << COLLIDED_OBJECT_TYPE(collision->struck_object_index)) & k_object_unit_mask);
	if (response->potential.chance_fraction < 1.0f)
		use_alternate = use_alternate &&
			random_draw_fraction(&g_random_seeds->deterministic_seed) < response->potential.chance_fraction;

	short response_type = use_alternate ? response->potential.response : response->response;

	// Select the material effects before penetration can change the response.
	long effect_slot;

	switch (response_type)
	{
	case _response_detonate:
		bit_vector_set(&projectile->projectile.flags, _projectile_skips_material_effects_bit, true);
		effect_slot = _effect_slot_detonate;
		break;
	case _response_vanish:
		effect_slot = _effect_slot_vanish;
		break;
	case _response_pass_through:
		effect_slot = _effect_slot_pass_through;
		break;
	case _response_attach:
		effect_slot = _effect_slot_attach;
		break;
	case _response_bounce:
		effect_slot = _effect_slot_bounce;
		break;
	case _response_bounce_with_minimum_damage_afterward:
	case _response_vanish_with_bounce_effects:
		effect_slot = _effect_slot_alternate_bounce;
		break;
	default:
		effect_slot = NONE;
		break;
	}
	if (effect_slot != NONE)
		projectile_select_collision_effects(projectile_index, &effect_indices[0], &effect_indices[1], &effect_indices[2],
			&collision->point, definition, effect_slot, material_index, &sounds[0], &sounds[1], &sounds[2]);

	// A breakable surface of the level takes a damage event of its own, which can shatter it.
	// Distributed clients leave this to the host.
	if (g_current_game->simulation_mode != _simulation_distributed_client && (collision->type == _collision_hit_level ||
		collision->type == _collision_hit_instance) && field_bit_test(collision->surface_flags, _surface_breakable_bit))
	{
		s_damage_event damage;

		damage_event_initialize(&damage, definition->projectile.impact_damage_index);
		bit_vector_set(&damage.flags, _damage_scale_for_actor_bit, true);
		damage.origin = collision->point;
		damage.position = collision->point;
		damage.direction = *velocity;
		vector3f_normalize_get_length(&damage.direction);
		damage.damage_kind = definition->projectile.damage_reporting_type & k_damage_reporting_mask;
		// The cast uses the material number in place to match the original's code.
		damage.material_index = *(c_surface_material_index const *)&collision->material_type;
		s_projectile_material_response *damage_response = projectile_get_material_response(definition,
			*(c_surface_material_index const *)&collision->material_type);

		damage.material_response = damage_response;
		damage.location = collision->end_location;
		damage.scale = damage_scale;
		damage.shot_identifier = projectile->projectile.shot_id;
		breakable_surface_try_shatter(collision->geometry_instance_index, collision->breakable_index, &damage,
			collision->surface_index);
	}

	*end_point = collision->point;

	/* A shot can pass through only fog planes and objects. A fog plane switches between the air and water
	   damage ranges. Traces ignore a pierced object until the next hit. At any other surface this response
	   changes to attachment with a nonzero maximum fuse time or to detonation without one. */
	if (response_type == _response_pass_through)
	{
		if (collision->type == _collision_hit_fog_plane)
		{
			if (!bit_vector_test(&projectile->object.flags, _object_underwater_bit))
				bit_vector_set(&projectile->object.flags, _object_underwater_bit, true);
			else
				bit_vector_set(&projectile->object.flags, _object_underwater_bit, false);
			projectile_update_range_for_medium(projectile_index);
			end_point->x -= collision->plane.n.i * k_fog_plane_clearance;
			end_point->y -= collision->plane.n.j * k_fog_plane_clearance;
			end_point->z -= collision->plane.n.k * k_fog_plane_clearance;
		}
		else if (collision->type == _collision_hit_object)
		{
			vector3f_scale(velocity, 1.0f - response->penetration.initial_friction, velocity);
			projectile->projectile.ignore_object_index = collision->struck_object_index;
		}
		else
		{
			if (definition->projectile.maximum_fuse_time != 0.0f)
			{
				bit_vector_set(&projectile->projectile.flags, _projectile_hit_floor_bit, true);
				bit_vector_set(&projectile->projectile.flags, _projectile_hit_bit, true);
				bit_vector_set(&projectile->projectile.flags, _projectile_near_rest_bit, true);
				response_type = _response_attach;
			}
			else
				response_type = _response_detonate;
		}
	}
	// Later hits use minimum damage, which can exceed zero. A blast can replace this scale with distance falloff.
	if (response_type == _response_bounce_with_minimum_damage_afterward)
		projectile->projectile.damage_scale = 0.0f;
	if (response_type == _response_bounce || response_type == _response_bounce_with_minimum_damage_afterward)
	{
		vector3f perpendicular;
		vector3f parallel;
		vector3f reflected;

		vector3f_split_by_normal(bounce_velocity, &collision->plane.n, &parallel, &perpendicular);
		real parallel_scale = 1.0f - response->reflection.parallel_friction;
		real perpendicular_scale = 1.0f - response->reflection.perpendicular_friction;
		reflected.i = parallel.i * parallel_scale - perpendicular.i * perpendicular_scale;
		reflected.j = parallel.j * parallel_scale - perpendicular.j * perpendicular_scale;
		reflected.k = parallel.k * parallel_scale - perpendicular.k * perpendicular_scale;
		vector3f_assign(velocity, velocity->i + (reflected.i - bounce_velocity->i),
			velocity->j + (reflected.j - bounce_velocity->j), velocity->k + (reflected.k - bounce_velocity->k));
		*bounce_velocity = reflected;
	}
	else if (response_type != _response_pass_through)
		*velocity = *g_real_math_zero_vector3d;
	// Perturb the outgoing velocity before testing for a stop.
	if (response->effects.angular_noise > 0.0f)
		random_vector_in_cone(&g_random_seeds->deterministic_seed, velocity, 0.0f, response->effects.angular_noise, velocity);
	if (response->effects.velocity_noise != 0.0f)
	{
		real length = vector3f_normalize_get_length(velocity);

		if (length != 0.0f)
			vector3f_scale(velocity, length + random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
				-response->effects.velocity_noise,
				response->effects.velocity_noise), velocity);
	}

	real speed_squared = length_sq3f(velocity);

	if (response_type != _response_attach &&
		speed_squared < definition->projectile.minimum_speed * definition->projectile.minimum_speed)
		projectile_request_end_action(projectile_index, _projectile_go_off);
	/* Below 0.3 units per second the shot can stop on a floor in the world or on its platform.
	   Matching object and platform indices count as platform rest even when both are NONE. */
	if (speed_squared < k_stop_speed_squared)
	{
		bit_vector_set(&projectile->projectile.flags, _projectile_near_rest_bit, true);
		if (collision->plane.n.k > k_floor_normal_threshold && (collision->struck_object_index == NONE ||
			collision->struck_object_index == projectile->object.platform_index))
		{
			vector3f_assign(velocity, 0.0f, 0.0f, 0.0f);
			if (collision->struck_object_index == projectile->object.platform_index)
				bit_vector_set(&projectile->projectile.flags, _projectile_resting_on_platform_bit, true);
			else
				object_set_physics_at_rest(projectile_index, true);
			if (definition->projectile.maximum_fuse_time == 0.0f)
				projectile_request_end_action(projectile_index, _projectile_go_off);
		}
	}

	// Set the scale of the effects from the angle measured from the surface or the damage scale for this hit.
	short scale_effects_by = response->effects.scale_effects_by;

	switch (scale_effects_by)
	{
	case _scale_effects_by_angle:
		effect_strength = angle * k_inverse_right_angle;
		effect_strength = PIN(effect_strength, 0.0f, 1.0f);
		break;
	case _scale_effects_by_damage:
		effect_strength = damage_scale;
		break;
	}

	s_effect_marker markers[k_impact_marker_count];
	vector3f forward = direction;
	bool is_not_replicated_on_client = !projectile_is_replicated_on_client(projectile_index);
	bool detonates = response_type == _response_detonate;
	bool attaches = response_type == _response_attach;
	bool use_attached_effect = !field_bit_test(projectile->projectile.flags, _projectile_timer_started_bit) &&
		(field_bit_test(projectile->projectile.flags, _projectile_near_rest_bit) || response_type == _response_attach);

	vector3f_normalize_or_default(&forward, g_real_math_down3d);
	effect_markers_from_impact(&collision->point, &forward, markers, &collision->plane.n);
	effect_strength = PIN(effect_strength, 0.0f, 1.0f);
	remaining_target_vitality = PIN(remaining_target_vitality, 0.0f, 1.0f);

	{
		s_effect_parameters parameters;

		projectile_effect_parameters_initialize(&parameters);
		parameters.markers = markers;
		parameters.scale_a = effect_strength;
		parameters.scale_b = remaining_target_vitality;
		parameters.marker_count = NUMBEROF(markers);
		// Use the collision record for distance checks and decal placement.
		parameters.source = (s_effect_source *)collision;

		// A client's copy of a host shot that sticks or detonates plays nothing here. It waits for the host's event.
		if (!(g_current_game->simulation_mode == _simulation_distributed_client &&
			!is_not_replicated_on_client && (detonates || attaches)))
		{
			// The speed threshold gates material effects, sounds and the event, but not the attached effect.
			if (normal_speed > k_impact_effect_speed)
			{
				bool playback_requested = false;

				// Impact markers follow the struck node, or node zero for NONE.
				for (long effect = 0; effect < NUMBEROF(effect_indices); effect++)
				{
					if (effect_indices[effect] != NONE)
					{
						parameters.tag_index = effect_indices[effect];
						{
							s_projectile *current = PROJECTILE_GET(projectile_index);

							parameters.owner.object_index = current->object.owner_object_index;
							parameters.owner.player_index = current->object.owner_player_index;
							parameters.owner.team = current->object.owner_team;
						}
						bit_vector_set(&parameters.flags, _effect_forces_creation_bit, false);
						if (collision->type == _collision_hit_object)
						{
							bit_vector_set(&parameters.flags, _effect_attached_bit, true);
							parameters.object_index = collision->struck_object_index;
							parameters.node_index = collision->node_index;
						}
						effect_new_from_parameters(&parameters);
						playback_requested = true;
					}
				}
				// The projectile's own material effect bypasses the distance test.
				long material_effect_index = definition->projectile.material_effect_index;

				if (material_effect_index != NONE && !(material_index == c_surface_material_index(g_surface_material_none)))
				{
					parameters.tag_index = material_effect_index;
					{
						s_projectile *current = PROJECTILE_GET(projectile_index);

						parameters.owner.object_index = current->object.owner_object_index;
						parameters.owner.player_index = current->object.owner_player_index;
						parameters.owner.team = current->object.owner_team;
					}
					bit_vector_set(&parameters.flags, _effect_forces_creation_bit, true);
					if (collision->type == _collision_hit_object)
					{
						bit_vector_set(&parameters.flags, _effect_attached_bit, true);
						parameters.object_index = collision->struck_object_index;
						parameters.node_index = collision->node_index;
					}
					effect_new_from_parameters(&parameters);
					playback_requested = true;
				}
				// Impact sounds stay where the shot hit.
				for (long sound = 0; sound < NUMBEROF(sounds); sound++)
				{
					long sound_index = sounds[sound];

					if (sound_index != NONE)
					{
						s_sound_position position;

						position.position = collision->point;
						dword compressed_forward = vector3d_compress(&direction);

						position.compressed_forward = compressed_forward;
						position.velocity = *g_real_math_zero_vector3d;
						position.location = collision->end_location;
						projectile_sound_start(&position, 1.0f, sound_index);
						playback_requested = true;
					}
				}
				// An attached effect request can trigger an event even without a tag.
				// Only a hit on a replicated object carries the request.
				if ((use_attached_effect || playback_requested) && g_current_game->simulation_mode != _simulation_distributed_client &&
					projectile->replication_entity_index != NONE && (detonates || attaches))
					simulation_event_send_projectile_impact(projectile_index, &forward, collision, use_attached_effect,
						effect_strength, remaining_target_vitality);
			}
			if (!field_bit_test(projectile->projectile.flags, _projectile_timer_started_bit) &&
				(field_bit_test(projectile->projectile.flags, _projectile_near_rest_bit) ||
				response_type == _response_attach))
			{
				// Request the attached effect if the shot sticks or nears rest before the timer starts.
				long attach_effect_index = definition->projectile.attached_effect_index;

				parameters.tag_index = attach_effect_index;
				{
					s_projectile *current = PROJECTILE_GET(projectile_index);

					parameters.owner.object_index = current->object.owner_object_index;
					parameters.owner.player_index = current->object.owner_player_index;
					parameters.owner.team = current->object.owner_team;
				}
				bit_vector_set(&parameters.flags, _effect_forces_creation_bit, true);
				if (collision->type == _collision_hit_object)
				{
					bit_vector_set(&parameters.flags, _effect_attached_bit, true);
					parameters.object_index = collision->struck_object_index;
					parameters.node_index = collision->node_index;
				}
				effect_new_from_parameters(&parameters);
			}
		}
	}

	// Attach now unless a client copy awaits the event. At the end of flight, removal takes priority over detonation,
	// which requires arming.
	switch (response_type)
	{
	case _response_vanish:
	case _response_vanish_with_bounce_effects:
		projectile_request_end_action(projectile_index, _projectile_remove);
		break;
	case _response_detonate:
		projectile_request_end_action(projectile_index, _projectile_go_off);
		break;
	case _response_attach:
		// The attachment event uses the same leaf, cluster and level section as the collision.
		if (!projectile_is_replicated_on_client(projectile_index))
			projectile_attach_at_impact(projectile_index, collision->type == _collision_hit_object ? collision->struck_object_index :
				NONE, collision->node_index, end_point,
				(s_world_location const *)&collision->end_location);
		break;
	}
}

// The callback slots run up to the type hierarchy in s_object_type_definition.
enum
{
	k_projectile_callback_count = (offsetof(s_object_type_definition, type_hierarchy) -
		offsetof(s_object_type_definition, callbacks_before_create)) / sizeof(void *)
};

// What the object system knows of the projectile type: the size of a shot and its callbacks. The scenario places no
// projectiles. The callback order follows s_object_type_definition in object_dispatch.h.
struct s_projectile_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short scenario_datums_offset;
	long scenario_palette_offset_and_datum_size;
	void *functions[k_projectile_callback_count];
	void *parent;
	void *self;
	void *remaining_hierarchy[k_object_type_hierarchy_size - 2];
	void *next;
};

CHECK_SIZE(s_projectile_type_definition_view, sizeof(s_object_type_definition));
CHECK_OFFSET(s_projectile_type_definition_view, scenario_palette_offset_and_datum_size,
	offsetof(s_object_type_definition, scenario_palette_offset));
CHECK_OFFSET(s_projectile_type_definition_view, parent, offsetof(s_object_type_definition, type_hierarchy));

s_projectile_type_definition_view g_object_type_projectile =
{
	"projectile",
	_tag_code_projectile,
	sizeof(s_projectile),
	NONE,
	NONE,
	{
		(void *)callback_empty, (void *)callback_empty, (void *)callback_empty, (void *)callback_empty,
		NULL, NULL, NULL, (void *)projectile_initialize,
		NULL, NULL, NULL, NULL,
		(void *)projectile_on_simulation_tick, NULL, NULL, (void *)projectile_get_function_value,
		NULL, NULL, (void *)projectile_clear_target, NULL,
		NULL, (void *)projectile_on_parent_destroyed, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL
	},
	&g_object_type_base,
	&g_object_type_projectile
};
