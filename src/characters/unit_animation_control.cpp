// @flags /O2 /arch:SSE /Gr
/* Controls the animation, pose, gaze and speech of bipeds and vehicles.
   A clip is a single animation. The model's animation graph, a tag, lists its clips. The base animation
   moves the whole unit. Overlays play on top of it and add actions, flinches or aiming poses. The graph
   looks up both by mode (a stance or seat), weapon class, weapon type and set (an action such as idle or
   open). _string_id_current requests the current name or a default. The weapon type can override the
   class unless the class is dual.
   Start at unit_animation_advance_channels, which advances animations one tick. unit_animation_base_change starts a
   base animation and unit_animation_play_name an overlay. unit_animation_play_hit_reaction plays flinches
   and deaths, unit_animation_play_from_graph the animations of scripts. unit_adjust_node_orientations adds
   the overlays, aim and grips to the pose. unit_adjust_node_matrices then pulls the limbs to a ride or
   weapon and unit_eyes_look_at_target turns the eyes. The functions for dialogue request spoken lines and
   cries. unit_dialogue_spoken_line_advance starts their sounds and notifies listeners. */

#include "unit_animation_control.h"
#include "object_script_values.h"
#include "unit_request_dispatch.h"
#include "unit_request_ticks.h"
#include "actor_datum.h"
#include "game_loop.h"
#include "damage_report.h"
#include "bitstream_vectors.h"
#include "string_handles.h"
#include "unit_dialogue_state.h"
#include "ai_dialogue_requests.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "units.h"
#include "unit_record.h"
#include "globals.h"
#include "animation_graph_lookups.h"
#include "animation_state.h"
#include <string.h>
#include "object_markers.h"
#include <xmmintrin.h>
#include <math.h>
#include "vector_magnitudes.h"
#include "bit_vector.h"
#include "vector_products.h"
#include "unit_weapon_views.h"
#include "object_tag_definitions.h"
#include "reciprocal_normalize.h"

#include "unit_seat_entry_animation.h"
#include "sound_permutations.h"
#include "object_queries.h"
#include "matrix_products.h"
#include "matrix4x3.h"
#include "quaternion_and_segment_math.h"
#include "unit_animation_layers.h"
#include "render_model_nodes_and_permutations.h"
#include "unit_script_functions.h"
#include "object_attachment.h"
#include "animation_blend_counter.h"
#include "render_model_attachment_transforms.h"
#include "sound_playback.h"
#include "unit_object_type.h"
#include "unit_weapon_queries.h"
#include "first_person_users.h"
#include "unit_dual_wielding.h"
#include "vocalization_conditions.h"
#include "unit_spoken_lines.h"
#include "random_fraction.h"
#include "vocalization_selection.h"
#include "player_lifecycle.h"
#include "object_baked_lighting.h"
#include "sound_play_requests.h"
#include "vocalization_listeners.h"
#include "vocalization_queue.h"
#include "machine_object_type.h"
#include "unit_actions.h"
#include "animation_playback_sampling.h"
#include "bitset.h"
#include "object_transforms.h"
#include "bipeds.h"
#include "biped_airborne_and_motion.h"
#include "simulation_objects.h"
#include "damage.h"
#include "weapons.h"
#include "biped_airborne.h"

// Limits and priorities of the cries.
enum
{
	_special_death_cry_bit = 7,
	k_death_cry_alert_threshold = 5,
	k_injury_cry_priority = 12,
	k_adopted_sound_priority = 14,
	k_death_cry_priority = 15,
	k_cry_count_limit = 3
};

// Cries of pain and death, by their place among the fallback lines of the global dialogue table.
// unit_dialogue_get_fallback_entry returns the global line type for a cry, or NONE on failure.
// The unit's own dialogue supplies the sound for that line type.
// The special death cry takes precedence.
enum
{
	_cry_default_death = 0,
	_cry_ignore_difficulty_death = 1, /* distributed clients use the default death cry instead */
	_cry_incident_or_driver_death = 2, /* damage categories 3, 4 and 9 */
	_cry_special_death = 3,
	_cry_killed_outright = 4,
	_cry_surprise_death = 5,
	_cry_body = 7,
	_cry_severe_body_first = 8,
	_cry_severe_body_second = 9,
	_cry_shield = 10,
	_cry_ignore_difficulty_injury = 11
};

#define k_death_cry_damage_margin 0.2f
#define k_first_severe_cry_chance 0.6667f
#define k_cry_during_speech_chance 0.4f
#define k_dialogue_pause_seconds 0.25f
#define k_adopted_sound_pause_seconds 0.8f
#define k_cry_pause_seconds 0.5f
#define k_long_cry_pause_seconds 2.0f
#define k_cry_memory_seconds 1.5f
#define k_silent_injury_seconds 0.5f
#define k_silent_line_seconds 1.5f
#define k_sound_overlay_step 0.1f

// Counts and sizes.
enum
{
	k_mirrored_move_count = 4,
	k_mirror_pair_size = 2,
	k_weapon_name_count = 2, /* a weapon's class and type */
	k_unit_hit_reaction_count = 8, /* the reactions of damage_report.h */
	k_indexed_hit_set_count = 4,
	k_animation_request_phase_mask = 0xf /* compare the low four bits of the counter and unit index */
};

// Flags of the animation control and of its channels. A channel plays one clip.
enum
{
	k_unit_releases_on_end_flag = 0x100, /* releases_on_end in the control's flags */
	k_animation_interrupt_event = 1 << _animation_event_interrupt, /* in triggered_events from the last update or advance */
	k_channel_script_once = k_channel_scripted | k_channel_plays_flag,
	k_channel_script_loop = k_channel_script_once | k_channel_loops_flag
};

// What the eyes follow.
enum
{
	k_unit_eye_target = 0x8000, /* in input_buttons */
	k_unit_eye_target_high = 0x80, /* the same bit in the second byte of input_buttons */
	k_unit_watch_player = 1 /* in eye_tracking_flags */
};

// Sets of animations. Nothing in the game's code asks for _animation_play_once, the two turns or a set with
// a number or "other" in its name. They are named for how the lists below treat them.
enum
{
	_animation_play_once = 0x700000d,
	_animation_gesture_other = 0xa000767,
	_animation_smash_other = 0xd00022c,
	_animation_move_other_0 = 0xb000018,
	_animation_move_other_1 = 0xa000019,
	_animation_move_turn_left = 0xa00001a, /* The strings of both turns also name vehicle inputs in vehicles.cpp. */
	_animation_move_turn_right = 0xb00001b,
	_animation_aim_without_grip_0 = 0xc000058, /* These four request aim and fade out reach but still allow grip clips. */
	_animation_aim_without_grip_1 = 0xb000059,
	_animation_aim_without_grip_2 = 0xb00005a,
	_animation_aim_without_grip_3 = 0xc00005b,
	_animation_flinch_channel_overlay = 0x10000551, /* the default overlay of flinch_channel, which plays between flinches.
	                                                   A sound drives another one, _animation_overlay_default. */
	_animation_aim_raised = 0xc000026,
	_animation_aim_lowered = 0xe000028,
	_animation_move_aim_raised = 0xb000027,
	_animation_move_aim_lowered = 0xd000029,
	_animation_look = 0x400004b,
	_animation_dual_pose = 0xb00054a,
	_animation_grip = 0x400060b,
	_animation_indexed_death = 0x600008d,
	_animation_indexed_death_over_threshold = 0x600008e
};

#define k_animation_half_blend_seconds 0.1335f
#define k_eye_radians_per_degree 0.017453292f
#define k_eye_yaw_limit_degrees 30.0f
#define k_eye_pitch_limit_degrees 15.0f
#define k_full_aim_weight 0.9999f
#define k_ride_overlay_midpoint 0.5f

/* This view of s_unit_record in unit_record.h names the fields that the animations need. Bits 24 to 31 of
   state_flags have a byte of their own here, eye_tracking_flags. */
struct s_unit_animation_object
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0x10a - 0x18];
	word : 2;
	word body_depleted : 1;
	word : 13;
	byte unknown10c[0x116 - 0x10c];
	short node_matrices_offset;
	byte unknown118[0x12a - 0x118];
	short animation_state_offset;
	byte unknown12c[0x134 - 0x12c];
	byte unknown134[3];
	byte eye_tracking_flags;
	byte unknown138[4];
	long controlling_player;
	byte unknown140[8];
	dword input_buttons;
	byte unknown14c[0x1f6 - 0x14c];
	char first_eye_node_index;
	char second_eye_node_index;
	byte unknown1f8[0x33e - 0x1f8];
	short animation_control_offset;
};

/* What a unit keeps for its overlays, fades, grips, eyes and aim. This view of s_unit_animation_control in
   unit_animation_access.h names each overlay channel. The macro lets it keep the record's own name. It stores the
   delay as an unsigned byte and the angle limits as longs. The stance lookup decrements a signed delay. An aiming
   screen is a grid of animation frames, one for each step of yaw and pitch. Its frame counts and angle steps give
   the limits, which are written here as reals.
   playing_impulse is set when an impulse (a single requested animation), an indexed hit reaction or a script
   starts. unit_adjust_node_matrices clears it after the call to unit_animation_hold_weapon.
   That requires control updates, a graph, a base clip, a primary weapon slot and both weapon names.
   flags, besides the named ones: bit 2 the unit keeps its death pose, bit 3 the death reaction is for a hit
   from behind, bit 4 a scripted animation plays, bits 5 and 6 the limits of the aiming and the look angles
   are valid.
   When an offhand request changes the class to dual, saved_primary_weapon_class keeps the previous class
   and offhand_weapon_type keeps the second weapon's type. Dropping the offhand requests the saved class again.
   action_channel plays the overlays of the unit's actions, secondary_action_channel those of the weapon in
   its other hand, and flinch_channel flinches or else the default overlay. raised_aim_animation is the aiming
   pose with the weapon ready to fire, lowered_aim_animation the one with the weapon held down. The fades
   double as s_blend_counter records, whose tick counts are signed. */
#define s_unit_animation_control_state_view s_unit_animation_control
struct s_unit_animation_control_state_view
{
	union
	{
		word flags;
		struct
		{
			word playing_impulse : 1;
			word has_ride_overlays : 1;
			word : 5;
			word is_playing_hit_reaction : 1;
			word releases_on_end : 1;
			word : 7;
		};
	};
	byte periodic_frame_countdown; /* times the brief showings of periodic_animation's frame 17 between sounds */
	byte stance_request_delay;
	long aim_angle_limits[k_aim_limit_count];
	long look_angle_limits[k_aim_limit_count];
	byte unknown24[0x28 - 0x24];
	long attached_object_index;
	long next_mode;
	byte unknown30[4];
	c_animation_in_graph periodic_animation;
	byte unknown38[0x7c - 0x38];
	short first_eye_node_index;
	short second_eye_node_index;
	s_unit_animation_fade fades[k_unit_fade_count];
	long saved_primary_weapon_class;
	long offhand_weapon_type;
	c_animation_channel action_channel;
	c_animation_channel secondary_action_channel;
	c_animation_channel flinch_channel;
	c_animation_in_graph raised_aim_animation;
	c_animation_in_graph lowered_aim_animation;
	c_animation_in_graph primary_dual_animation;
	c_animation_in_graph secondary_dual_animation;
	c_animation_in_graph primary_grip_animation;
	c_animation_in_graph secondary_grip_animation;
	c_animation_in_graph look_animation;
	c_animation_in_graph ride_overlays[k_unit_ride_overlay_count]; /* one for each axis of the ride's acceleration */
};
#undef s_unit_animation_control_state_view

CHECK_OFFSET(s_unit_animation_control, next_mode, 0x2c);
CHECK_OFFSET(s_unit_animation_control, periodic_animation, 0x34);
CHECK_OFFSET(s_unit_animation_control, action_channel, 0x9c);
CHECK_OFFSET(s_unit_animation_control, ride_overlays, 0x118);
CHECK_SIZE(s_unit_animation_control, 0x124);

// These two views lead from the unit definition to its model, then to the render model or graph.
struct s_unit_animation_definition
{
	byte unknown00[0x38];
	long model_tag_index;
	byte unknown3c[0xbc - 0x3c];
	dword flags;
};

struct s_unit_animation_model
{
	byte unknown00[4];
	long render_model_tag_index;
	byte unknown08[0x14 - 8];
	long graph_tag_index;
};

CHECK_OFFSET(s_unit_animation_model, render_model_tag_index, 4);
CHECK_OFFSET(s_unit_animation_model, graph_tag_index, 0x14);
CHECK_OFFSET(s_animation, playback_flags, 0x18);
CHECK_OFFSET(s_unit_record, death_delay_ticks, 0x1f4);
CHECK_OFFSET(s_unit_record, eye_target_point, 0x1a4);

// A unit by its index, then the blocks for playback, animation control and speech that lie at stored byte offsets
// from its start, and the data of a tag.
#define UNIT_ANIMATION_OBJECT(index) ((s_unit_animation_object *)OBJECT_DATUM_AT(index))
#define UNIT_ANIMATION_STATE(unit) ((s_animation_state *)((byte *)(unit) + (unit)->animation_state_offset))
#define UNIT_ANIMATION_CONTROL(unit) ((s_unit_animation_control *)((byte *)(unit) + (unit)->animation_control_offset))
#define UNIT_DIALOGUE_STATE(unit) ((s_unit_dialogue_state *)((byte *)(unit) + (unit)->dialogue_offset))
#define TAG_BYTES(index) (g_tag_instances[(index) & k_tag_index_mask].bytes)
#define GRAPH_GET(index) ((s_graph_tag *)TAG_BYTES(index))

// Nothing in the game's code changes these two. unit_animation_base_change skips transitions for units
// that a player controls. Eyes can follow a target.
bool g_unit_player_animation_transitions_enabled;
bool g_unit_eye_tracking_enabled = true;

// Tells whether the base animation can repeat at its end. A seat entry or a listed set gives way to idle
// unless another set is requested. Scripts that loop or hold their last pose bypass this check.
// @retail 0x111010
bool unit_animation_state_can_repeat(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	bool result = true;
	if (unit_animation_is_seat_entry(unit_index))
		result = false;
	else
	{
		switch (UNIT_ANIMATION_STATE(unit)->current_set)
		{
		case _animation_exit:
		case _animation_gesture_immediate_8:
		case _animation_gesture_directed_9:
		case _animation_melee:
		case _animation_draw:
		case _animation_board:
		case _animation_gesture_immediate_2:
		case _animation_gesture_directed_5:
		case _animation_gesture_directed_6:
		case _animation_gesture_directed_7:
		case _animation_random_idle:
		case _animation_hard_flinch:
		case _animation_enter_vertical:
		case _animation_exit_vertical:
		case _animation_plant_weapon:
		case _animation_play_once:
		case _animation_flinch:
		case _animation_takeoff:
		case _animation_gesture_directed_10:
		case _animation_eject:
		case _animation_squad_spawn:
		case _animation_gesture_immediate_11:
		case _animation_turn_left:
		case _animation_dive_back:
		case _animation_dive_left:
		case _animation_landing_0:
		case _animation_landing_1:
		case _animation_turn_right:
		case _animation_dive_forward:
		case _animation_dive_right:
		case _animation_evade_left:
		case _animation_prepare_jump:
		case _animation_melee_rising:
		case _animation_smash_ahead_or_left:
		case _animation_melee_variant_1:
		case _animation_gesture_other:
		case _animation_evade_right:
		case _animation_smash_right:
		case _animation_lunge_strike:
		case _animation_melee_first:
		case _animation_melee_second:
		case _animation_melee_third:
		case _animation_melee_flurry:
		case _animation_melee_variant_3:
		case _animation_throw_grenade:
		case _animation_surprise_rear:
		case _animation_smash_other:
		case _animation_surprise_front:
		case _animation_melee_airborne:
		case _animation_revival_end_alternate:
		case _animation_scripted:
		case _animation_suppress_fall_dialogue:
		case _animation_melee_variant_2:
		case _animation_revival_release:
		case _animation_throw_grenade_alternate:
		case _animation_melee_after_first:
		case _animation_melee_after_second:
		case _animation_airborne_lunge_strike:
			result = false;
		}
	}
	return result;
}

/* Converts seconds to game ticks, rounding to the nearest tick. */
PRIVATE __forceinline short dialogue_seconds_to_ticks(real seconds)
{
	long ticks;
	seconds *= g_game_time_globals->ticks_per_second;
	__asm
	{
		fld seconds
		fistp ticks
	}
	return (short)ticks;
}

// Returns the length of a spoken line in ticks. Without a sound, priority 12 gets half a second
// and any other priority gets 1.5 seconds. Injury cries use priority 12.
// @retail 0x1145f0
short dialogue_sound_get_duration_ticks(long sound_tag_index, s_sound_permutation_choice const *permutation_choice, short priority)
{
	if (sound_tag_index != NONE)
		return dialogue_seconds_to_ticks(sound_permutation_choice_duration(sound_tag_index, permutation_choice));
	if (priority == k_injury_cry_priority)
		return dialogue_seconds_to_ticks(k_silent_injury_seconds);
	return dialogue_seconds_to_ticks(k_silent_line_seconds);
}

// Tells whether the unit has eyes that may turn and something for them to follow, an explicit target
// (k_unit_eye_target) or the player. Eye tracking and control updates must be enabled and a base clip present.
// One eye is enough. The caller checks the target, head marker, node bounds and mask.
// @retail 0x113260
bool unit_eyes_can_look(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	bool result = false;
	if (!(bool)((definition->flags >> _unit_skip_control_update_bit) & 1) && state->graph_tag_index != NONE &&
		state->channels[_animation_channel_base].graph_tag_index != NONE && state->channels[_animation_channel_base].animation_id.index != NONE &&
		g_unit_eye_tracking_enabled && ((unit->input_buttons & k_unit_eye_target) || (unit->eye_tracking_flags & k_unit_watch_player)) &&
		(unit->first_eye_node_index != NONE || unit->second_eye_node_index != NONE))
		result = true;
	return result;
}

// Places the unit's root relative to the object its scripted animation follows.
// Applies that object's first node transform if the object still exists.
// @retail 0x112dc0
void __stdcall unit_adjust_root_matrix(long unit_index, transform4x3f *matrix)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (control->attached_object_index != NONE && object_try_get(control->attached_object_index, (dword)NONE))
	{
		s_unit_animation_object *attached_object = UNIT_ANIMATION_OBJECT(control->attached_object_index);
		transform4x3f *nodes = (transform4x3f *)((byte *)attached_object + attached_object->node_matrices_offset);
		matrix4x3_concatenate(nodes, matrix, matrix);
	}
}

/* Converts a world point to the matrix's local coordinates and returns out. A zero scale gives
   the origin. This is the same operation as matrix4x3_unapply_point. Written this way to match
   the original's code. */
PRIVATE inline point3f *transform_point_to_local_space(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	if (matrix->scale != 0.0f)
	{
		real x = point->x - matrix->position.x;
		real y = point->y - matrix->position.y;
		real z = point->z - matrix->position.z;
		if (matrix->scale != 1.0f)
		{
			real inverse = 1.0f / matrix->scale;
			x = inverse * x;
			y = inverse * y;
			z = inverse * z;
		}
		out->x = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
		out->y = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
		out->z = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
	}
	else
	{
		out->x = 0.0f;
		out->y = 0.0f;
		out->z = 0.0f;
	}
	return out;
}

/* Converts an eye movement limit from degrees to radians. */
PRIVATE __forceinline real eye_limit_degrees_to_radians(real degrees)
{
	return degrees * k_eye_radians_per_degree;
}

/* Turns a node toward a target point, at most 30 degrees sideways and 15 up or down from the orientation.
   The node keeps its position and scale. */
// @retail 0x112e20
void node_matrix_turn_toward_point(transform4x3f *matrix, point3f const *target, transform4x3f const *orientation)
{
	static real yaw_limit = eye_limit_degrees_to_radians(k_eye_yaw_limit_degrees);
	static real pitch_limit = eye_limit_degrees_to_radians(k_eye_pitch_limit_degrees);
	real scale = matrix->scale;
	transform4x3f frame;
	matrix4x3_from_position_and_axes(&frame, &matrix->position, &orientation->forward, &orientation->up);
	vector3f direction;
	transform_point_to_local_space(&frame, target, &direction.xyz);
	particle_direction_normalize(&direction);
	s_view_angles angles;
	// Yaw and pitch occupy the two components in that order.
	vector3f_get_yaw_and_pitch((vector2f *)&angles, &direction);
	if (0.0f - yaw_limit > angles.yaw)
		angles.yaw = 0.0f - yaw_limit;
	else if (angles.yaw > yaw_limit)
		angles.yaw = yaw_limit;
	if (0.0f - pitch_limit > angles.pitch)
		angles.pitch = 0.0f - pitch_limit;
	else if (angles.pitch > pitch_limit)
		angles.pitch = pitch_limit;
	transform4x3f rotation;
	matrix4x3_from_euler_angles(angles.yaw, angles.pitch, 0.0f, &rotation);
	matrix4x3_concatenate(&frame, &rotation, matrix);
	matrix->scale = scale;
}

// Empties a channel. c_animation_channel::clear is written out here to match the original's code.
PRIVATE __forceinline void overlay_channel_set_empty(c_animation_channel *channel)
{
	channel->graph_tag_index = NONE;
	channel->animation_id.graph_index = NONE;
	channel->animation_id.index = NONE;
	channel->frame_position = 0.0f;
	channel->delay_ticks = 0;
	channel->status_flags = 0;
	channel->flags = 0;
	channel->rate = 1.0f;
	channel->triggered_events = 0;
	channel->remaining_events = 0;
	channel->set_id = NONE;
	channel->item_index = NONE;
	channel->animation_index = NONE;
	channel->source_kind = NONE;
}

// Empties the two channels that play the unit's action overlays.
// @retail 0x114240
void unit_animation_stop_overlays(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	overlay_channel_set_empty(&control->action_channel);
	overlay_channel_set_empty(&control->secondary_action_channel);
}

// Tells whether the first action overlay is one of four that keep either overlay from being cleared at its end.
// @retail 0x110fc0
bool unit_animation_keeps_overlays_at_end(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	bool result = false;
	switch (UNIT_ANIMATION_CONTROL(unit)->action_channel.set_id)
	{
	case _animation_charge_0:
	case _animation_charge_1:
	case _animation_overheated:
	case _animation_offhand_overheated:
		result = true;
	}
	return result;
}

/* Opposite movement sets. Switching without a transition reverses fractional progress. */
const long g_unit_animation_mirror_table[k_mirrored_move_count][k_mirror_pair_size] =
{
	{ _animation_move_forward, _animation_move_back },
	{ _animation_move_back, _animation_move_forward },
	{ _animation_move_left, _animation_move_right },
	{ _animation_move_right, _animation_move_left },
};

// These two resets, and four more functions declared further down, are in unit_animation_access.cpp.
// Its header has the other view of the animation control, so this file cannot include it.
void unit_animation_channel_blend_reset(long object_index);
void unit_animation_periodic_layer_reset(long object_index);

// Returns true unless the base clip or first action overlay disables the layer. bit is the number of
// the playback flag that does so, such as _disable_aim_bit. A missing clip disables nothing.
// Each test reads two bytes starting at the playback flags to match the original's code.
// @retail 0x111590
bool unit_animation_allows_layer(long unit_index, long bit)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = true;
	if (state->channels[_animation_channel_base].animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(state->channels[_animation_channel_base].graph_tag_index);
		s_animation *animation = animation_graph_resolve_and_request(graph, state->channels[_animation_channel_base].animation_id);
		if (animation && ((1 << bit) & *(word *)&animation->playback_flags))
			result = false;
	}
	if (control->action_channel.animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(control->action_channel.graph_tag_index);
		s_animation *animation = animation_graph_resolve_and_request(graph, control->action_channel.animation_id);
		if (animation && ((1 << bit) & *(word *)&animation->playback_flags))
			return false;
	}
	return result;
}

// Bends limbs toward paired markers on another object. A marker is a named point and orientation on a model.
// The graph lists the pairs by mode and optionally weapon class, with "any" as a fallback. The caller passes
// an iterator that stands before its first pair. The first complete pair claims each node, even one out of
// reach. Weights above zero through 1 blend position but use the full target rotation.
// @retail 0x113980
void __stdcall unit_animation_pull_limbs_to_object(long object_index, long target_index, bool uses_weapon_class, real weight,
	s_animation_state *state, s_graph_pair_iterator *iterator, long node_count, transform4x3f *nodes)
{
	if (object_index != NONE && target_index != NONE && weight > 0.0f)
	{
		s_graph_tag *graph;
		if (state->node_count() != 0)
		{
			s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(object_index);
			s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
			s_unit_animation_model *model = (s_unit_animation_model *)TAG_BYTES(definition->model_tag_index);
			s_object_marker marker;
			s_object_marker target;
			dword claimed_nodes[k_animation_node_mask_words];
			bit_vector_fill(claimed_nodes, state->node_count(), 0);
			for (;;)
			{
				bool found;
				// Only weapon grips take the weapon class into account.
				if (uses_weapon_class)
					found = state->pairs_iterate(iterator);
				else
				{
					graph = state->graph_get();
					iterator->mode = state->current_mode;
					iterator->weapon_class = state->current_weapon_class;
					found = animation_graph_next_mode_pair(graph, iterator);
				}
				if (!found)
					break;
				// A missing target leaves the node available for another pair.
				long target_name = iterator->target_marker_name;
				if (target_name != NONE && target_name && iterator->marker_name != NONE && iterator->marker_name)
				{
					if (object_find_markers(object_index, iterator->marker_name, &marker, 1, false))
					{
						if (!bit_vector_test(claimed_nodes, marker.node_index))
						{
							target_name = iterator->target_marker_name;
							if (object_find_markers(target_index, target_name, &target, 1, false))
							{
								render_model_reach_marker_target(model->render_model_tag_index, marker.node_index,
									nodes, &marker.node_matrix,
									&target.matrix, weight, node_count);
								bit_vector_set(claimed_nodes, marker.node_index, true);
							}
						}
					}
				}
			}
		}
	}
}

bool unit_animation_state_finished(s_animation_state *state);
long unit_animation_get_event_phase(long unit_index, bool primary);

// Tells whether the unit has an unfrozen base animation whose transition, if any, is still running.
// Without a transition, tests the base animation itself.
// @retail 0x113e40
bool unit_animation_base_is_unfinished(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	return state && state->graph_tag_index != NONE && state->channels[_animation_channel_base].graph_tag_index != NONE &&
		state->channels[_animation_channel_base].animation_id.index != NONE && !(state->flags & k_animation_state_is_frozen_flag) &&
			!unit_animation_state_finished(state);
}

// Returns true if the name matches either action overlay's set or the requested base set.
// Only a match on the base set requires a base clip. The graph can supply a different set.
// @retail 0x114040
bool unit_animation_is_playing_name(long unit_index, long name)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = false;
	if (control->action_channel.set_id == name)
		result = true;
	else if (control->secondary_action_channel.set_id == name)
		result = true;
	else
	{
		long current_set, current_mode;
		if (unit_animation_get_current_names(unit_index, &current_mode, &current_set))
		{
			if (current_set == name)
				result = true;
		}
	}
	return result;
}

// Returns true if the unit's base animation allows gunner control. Opening allows control only
// before the primary event. Closing allows it from that event on. Without the event both deny
// control. These restrictions end when the clip is about to finish or has finished.
// A unit index of NONE allows control.
// @retail 0x1143d0
bool unit_animation_allows_gunner(long unit_index)
{
	bool result = true;
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		s_animation_state *state = UNIT_ANIMATION_STATE(unit);
		long name = state->current_set;
		if (state->channels[_animation_channel_base].graph_tag_index != NONE &&
			state->channels[_animation_channel_base].animation_id.index != NONE &&
			!(state->channels[_animation_channel_base].status_flags & k_channel_is_at_end_mask))
		{
			if (name == _animation_open)
			{
				if (unit_animation_get_event_phase(unit_index, true) != _before_animation_event)
					result = false;
			}
			else if (name == _animation_close)
			{
				if (unit_animation_get_event_phase(unit_index, true) != _animation_event_reached)
					result = false;
			}
		}
	}
	return result;
}

// Advances the five layer fades one tick and returns true unless all were already disabled or finished.
// @retail 0x113910
bool unit_animation_layer_weights_advance(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	// The blend functions read the ticks and curve of a fade as signed bytes.
	bool result = animation_blend_counter_advance((s_blend_counter *)&control->fades[_fade_weapon_grip]);
	result |= animation_blend_counter_advance((s_blend_counter *)&control->fades[_fade_parent_hold]);
	result |= animation_blend_counter_advance((s_blend_counter *)&control->fades[_fade_weapon_lowering]);
	result |= animation_blend_counter_advance((s_blend_counter *)&control->fades[_fade_look]);
	result |= animation_blend_counter_advance((s_blend_counter *)&control->fades[_fade_aim]);
	return result;
}

// Starts to fade toward the raised aiming pose, in which an actor may fire.
// The counter rounds the requested seconds to ticks, caps the count at 127 and stores one tick less.
// A new fade starts one tick along. One tick or less disables the fade.
// @retail 0x113d20
void unit_animation_raise_weapon(long unit_index, real seconds)
{
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		animation_blend_counter_set((s_blend_counter *)&UNIT_ANIMATION_CONTROL(unit)->fades[_fade_weapon_lowering], false, seconds);
	}
}

// Starts to fade toward the lowered aiming pose, in which an actor holds fire.
// The counter rounds the requested seconds to ticks, caps the count at 127 and stores one tick less.
// A new fade starts one tick along. One tick or less leaves the weapon raised.
// @retail 0x113d60
void unit_animation_lower_weapon(long unit_index, real seconds)
{
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		animation_blend_counter_set((s_blend_counter *)&UNIT_ANIMATION_CONTROL(unit)->fades[_fade_weapon_lowering], true, seconds);
	}
}

// Returns true if the fade runs or last ran in the direction specified by counts_up.
// A completed fade still records its direction. A disabled fade returns false for either direction.
PRIVATE __forceinline bool animation_fade_last_ran_toward(s_unit_animation_fade const *fade, bool counts_up)
{
	return fade->duration_ticks && (fade->blend_flags & k_animation_blend_counts_up_flag) == counts_up;
}

// Returns 1 if the weapon counts as raised for firing, otherwise 0. Without a fade it counts as raised.
// @retail 0x113da0
long unit_animation_is_weapon_raised(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (!control->fades[_fade_weapon_lowering].duration_ticks ||
		(animation_fade_last_ran_toward(&control->fades[_fade_weapon_lowering], false) &&
			(control->fades[_fade_weapon_lowering].blend_flags & k_animation_blend_has_finished_flag)))
		return 1;
	return 0;
}

// Returns 1 if the fade has finished lowering the weapon, otherwise 0.
// @retail 0x113df0
long unit_animation_is_weapon_lowered(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (animation_fade_last_ran_toward(&control->fades[_fade_weapon_lowering], true) &&
		(control->fades[_fade_weapon_lowering].blend_flags & k_animation_blend_has_finished_flag))
		return 1;
	return 0;
}

/* Returns the movement set that mirrors the given set, or NONE if it has no mirror. */
static __forceinline long mirrored_name_get(long name)
{
	for (long i = 0; i < (long)NUMBEROF(g_unit_animation_mirror_table); i++)
	{
		if (name == g_unit_animation_mirror_table[i][0])
			return g_unit_animation_mirror_table[i][1];
	}
	return NONE;
}

/* Returns true if the set is one of the four movement directions in the mirror table. */
static inline bool name_is_mirrored(long name)
{
	return name == _animation_move_forward || name == _animation_move_back || name == _animation_move_left ||
		name == _animation_move_right;
}

/* Looks up the channel's clip for the new weapon names and returns true if it keeps the same clip
   or starts a replacement. Returns false if the channel is empty, no clip fits, the replacement
   fails to start or the unit has no graph. */
static inline bool channel_refresh_if_valid(s_animation_state *state, c_animation_channel *channel, long weapon_class,
	long weapon_type)
{
	bool result = false;

	if (state->graph_tag_index != NONE)
		result = state->channel_refresh(channel, weapon_class, weapon_type);
	return result;
}

/* Switches a fade off. */
PRIVATE __forceinline void unit_animation_fade_clear(s_unit_animation_fade *fade)
{
	fade->duration_ticks = 0;
	fade->progress_ticks = 0;
	fade->blend_flags = 0;
}

// Clears the five layer fades and sets their curves: quintic (the smoother one) for raising and lowering
// the weapon between the two aiming poses, smoothstep for the others.
// @retail 0x113870
void unit_animation_fades_reset(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	unit_animation_fade_clear(&control->fades[_fade_weapon_grip]);
	unit_animation_fade_clear(&control->fades[_fade_parent_hold]);
	unit_animation_fade_clear(&control->fades[_fade_weapon_lowering]);
	unit_animation_fade_clear(&control->fades[_fade_look]);
	unit_animation_fade_clear(&control->fades[_fade_aim]);
	control->fades[_fade_weapon_grip].curve_type = _animation_blend_smoothstep;
	control->fades[_fade_parent_hold].curve_type = _animation_blend_smoothstep;
	control->fades[_fade_weapon_lowering].curve_type = _animation_blend_quintic;
	control->fades[_fade_look].curve_type = _animation_blend_smoothstep;
	control->fades[_fade_aim].curve_type = _animation_blend_smoothstep;
}

#include "channel_start_out_of_line.h"

// Starts the default overlay on the channel it shares with flinches, which ends a flinch that plays there.
// Does nothing if the graph has none for the unit's mode and weapon.
// @retail 0x114330
void unit_animation_start_default_overlay(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	long weapon[k_weapon_name_count] = { state->current_weapon_class, state->current_weapon_type };

	if (state->graph_tag_index != NONE)
	{
		c_animation_in_graph animation_id = GRAPH_GET(state->graph_tag_index)->overlay_get(state->current_mode, weapon[0],
			weapon[1], _animation_flinch_channel_overlay, NULL, NULL, NULL);

		if (animation_id.index != NONE &&
			channel_start_out_of_line(state, &control->flinch_channel, animation_id, _animation_flinch_channel_overlay, NONE, NONE,
				_channel_source_overlay, k_channel_usual_flags | k_channel_starts_late_flag))
		{
			control->is_playing_hit_reaction = false;
		}
	}
}

// Finds overlays for the unit's mode, set and weapons, including aim, look, grips and ride acceleration.
// The movement sets listed here have aiming poses of their own. Unlisted sets, such as moving up or down, have
// none. Aim, look, weapon poses and grips fall back to base clips. Starting the default overlay can replace a flinch.
// @retail 0x113410
void unit_animation_find_overlays(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);

	if (state)
	{
		// Choose the raised and lowered aiming sets.
		long raised_set = NONE;
		long lowered_set = NONE;
		long weapon_class = state->current_weapon_class;
		long weapon_type = state->current_weapon_type;
		long offhand_weapon_type = control->offhand_weapon_type;

		switch (state->current_set)
		{
		case _animation_idle:
		case _animation_open:
		case _animation_close:
		case _animation_airborne:
		case _animation_turn_left:
		case _animation_landing_0:
		case _animation_landing_1:
		case _animation_landing_attack:
		case _animation_turn_right:
		case _animation_aim_without_grip_1:
		case _animation_aim_without_grip_2:
		case _animation_aim_without_grip_0:
		case _animation_aim_without_grip_3:
			raised_set = _animation_aim_raised;
			lowered_set = _animation_aim_lowered;
			break;
		// Attached units skip both aiming poses during entry and exit.
		case _animation_exit:
		case _animation_enter:
			if (unit->parent_index == NONE)
			{
				raised_set = _animation_aim_raised;
				lowered_set = _animation_aim_lowered;
			}
			break;
		case _animation_move_back:
		case _animation_move_left:
		case _animation_move_forward:
		case _animation_move_right:
		case _animation_move_other_1:
		case _animation_move_turn_left:
		case _animation_evade_left:
		case _animation_move_other_0:
		case _animation_move_turn_right:
		case _animation_evade_right:
		case _animation_move_direction_9:
		case _animation_move_direction_7:
		case _animation_move_direction_8:
		case _animation_move_direction_6:
			raised_set = _animation_move_aim_raised;
			lowered_set = _animation_move_aim_lowered;
			break;
		}

		control->raised_aim_animation = state->overlay_or_animation_get(weapon_class, raised_set, weapon_type);
		control->lowered_aim_animation = state->overlay_or_animation_get(weapon_class, lowered_set, weapon_type);
		control->look_animation = state->overlay_or_animation_get(weapon_class, _animation_look, weapon_type);
		// Each weapon gets a pose and grip. Offhand type NONE uses the current type.
		if (weapon_class == _animation_dual_weapon_class)
		{
			control->primary_dual_animation = state->overlay_or_animation_get(weapon_class, _animation_dual_pose, weapon_type);
			control->secondary_dual_animation = state->overlay_or_animation_get(weapon_class, _animation_dual_pose,
				offhand_weapon_type);
			control->primary_grip_animation = state->overlay_or_animation_get(weapon_class, _animation_grip, weapon_type);
			control->secondary_grip_animation = state->overlay_or_animation_get(weapon_class, _animation_grip,
				offhand_weapon_type);
		}
		else
		{
			control->primary_dual_animation.graph_index = NONE;
			control->primary_dual_animation.index = NONE;
			control->secondary_dual_animation.graph_index = NONE;
			control->secondary_dual_animation.index = NONE;
			control->primary_grip_animation = state->overlay_or_animation_get(weapon_class, _animation_grip, weapon_type);
			control->secondary_grip_animation = state->overlay_or_animation_get(weapon_class, _animation_grip, weapon_type);
		}
		unit_animation_start_default_overlay(unit_index);

		// A ride can supply a separate animation for each axis of acceleration.
		bool any_overlay = false;
		for (long i = 0; i < (long)NUMBEROF(control->ride_overlays); i++)
		{
			control->ride_overlays[i] = state->acceleration_overlay_get(i);
			if (control->ride_overlays[i].index != NONE)
				any_overlay = true;
		}
		if (any_overlay)
			control->has_ride_overlays = true;
		else
			control->has_ride_overlays = false;
	}
}

// Switches the running overlays to those for the unit's new mode and weapons. Clears channels without a match.
// @retail 0x113740
void unit_animation_refresh_channels(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);

	state->channel_refresh(&control->action_channel, _string_id_current, _string_id_current);
	state->channel_refresh(&control->flinch_channel, _string_id_current, _string_id_current);
	state->channel_refresh(&control->secondary_action_channel, _animation_dual_weapon_class, control->offhand_weapon_type);
}

// Returns the time in seconds to blend into the new base animation, at least minimum.
// Landings blend in half the usual time unless the mode or weapon changes.
// @retail 0x1137b0
real unit_animation_get_blend_time(bool weapon_changed, real minimum, bool mode_changed, long set, long current_set)
{
	real result = k_action_blend_seconds;

	if (set == _animation_landing_1 || set == _animation_landing_0 || set == _animation_landing_attack)
		result = k_animation_half_blend_seconds;
	if (mode_changed || weapon_changed)
		result = k_action_blend_seconds;
	// Idle and the four movement directions also use the usual time, which the result holds already.
	if (current_set == _animation_idle)
	{
		if (name_is_mirrored(set))
			result = k_action_blend_seconds;
	}
	else if (name_is_mirrored(current_set) && (name_is_mirrored(set) || set == _animation_idle))
	{
		result = k_action_blend_seconds;
	}
	return result > minimum ? result : minimum;
}

// Resets the unit's animation control: clears its overlays, fades and weapon names and finds its eye nodes.
// @retail 0x10f260
void __stdcall unit_animation_reset(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);

	unit_animation_overlay_channels_reset(unit_index);
	control->attached_object_index = NONE;
	control->flags = 0;
	memset(control->aim_angle_limits, 0, sizeof(control->aim_angle_limits));
	memset(control->look_angle_limits, 0, sizeof(control->look_angle_limits));
	control->periodic_frame_countdown = 0;
	control->stance_request_delay = 0;

	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	control->first_eye_node_index = (short)model_find_node_by_name(definition->model_tag_index, _unit_first_eye_node);
	control->second_eye_node_index = (short)model_find_node_by_name(definition->model_tag_index, _unit_second_eye_node);

	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state)
	{
		state->current_weapon_class = NONE;
		state->current_weapon_type = NONE;
	}
	unit_animation_channel_blend_reset(unit_index);
	unit_animation_periodic_layer_reset(unit_index);
	unit_animation_fades_reset(unit_index);
	control->saved_primary_weapon_class = NONE;
	control->offhand_weapon_type = NONE;
}

// Tries to put the unit back on its model's own animation graph after a script used another one.
// Also clears the stance delay. A change of graph resets animation control even if it fails.
// @retail 0x10f1e0
void unit_animation_restore_model_graph(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	long graph_tag_index = ((s_unit_animation_model *)TAG_BYTES(definition->model_tag_index))->graph_tag_index;

	UNIT_ANIMATION_CONTROL(unit)->stance_request_delay = 0;
	if (state->graph_tag_index != graph_tag_index)
	{
		state->initialize(graph_tag_index, definition->model_tag_index, true);
		state->current_weapon_class = NONE;
		state->current_weapon_type = NONE;
		unit_animation_reset(unit_index);
	}
}

// Requests a base animation and returns true if a clip starts or k_animation_set_accepts_names_flag
// allows the names alone. Passing _string_id_current for both mode and set skips the base lookup,
// keeps the weapon names and returns true. A successful mode or set change updates the overlays.
// Without a transition or a channel reset, the same set goes on from the fraction of the old clip
// that has played, and the opposite movement set from one minus that.
// @retail 0x10f430
bool __stdcall unit_animation_base_change(long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend,
	bool force, long flags)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	long current_set = state->current_set;
	long old_mode = state->current_mode;
	bool result;

	if (current_set != NONE)
	{
		if (current_set == set || set == _string_id_current)
			flags |= k_animation_set_keeps_fraction_flag;
		else if (current_set == mirrored_name_get(set))
			flags |= k_animation_set_reverses_fraction_flag;
	}
	// Player units skip transitions unless g_unit_player_animation_transitions_enabled is set.
	if (unit->controlling_player != NONE && !g_unit_player_animation_transitions_enabled)
		flags |= k_animation_set_without_transition_flag;
	if (mode == _string_id_current && set == _string_id_current)
		result = true;
	else
		result = state->animation_set(mode, weapon_class, weapon_type, set, flags, k_channel_usual_flags);
	if (result)
	{
		bool mode_changed = old_mode != mode && mode != _string_id_current || force;
		bool set_changed = current_set != set && set != _string_id_current || force;

		if (mode_changed)
		{
			unit_animation_refresh_channels(unit_index);
			if (state->acceleration_overlay_exists())
				control->has_ride_overlays = true;
			else
				control->has_ride_overlays = false;
		}
		if (mode_changed || set_changed)
		{
			real seconds = unit_animation_get_blend_time(false, blend, mode_changed, set, current_set);

			// The cast to short matches the original's code. It changes nothing for the bit that is tested.
			if (seconds > 0.0f && !(bool)(((dword)(short)state->flags >> _animation_state_blend_forbidden_bit) & 1))
				object_blend_node_orientations(unit_index, seconds);
			unit_animation_find_overlays(unit_index);
		}
	}
	return result;
}

// Stops the action overlay with this set name, or requests the default set if only the base clip was
// requested by it. Returns true if either matched, even if the default set fails to start.
// The first matching overlay is cleared, even an empty one for NONE.
// @retail 0x1140b0
bool unit_animation_stop_name(long unit_index, long name)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = false;
	if (control->action_channel.set_id == name)
	{
		control->action_channel.clear();
		object_blend_node_orientations(unit_index, k_action_blend_seconds);
		result = true;
	}
	else if (control->secondary_action_channel.set_id == name)
	{
		control->secondary_action_channel.clear();
		object_blend_node_orientations(unit_index, k_action_blend_seconds);
		result = true;
	}
	else
	{
		long current_mode, current_set;
		if (unit_animation_get_current_names(unit_index, &current_mode, &current_set) && current_set == name)
		{
			unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, _string_id_default,
				0.0f, false, 0);
			result = true;
		}
	}
	return result;
}

/* Declared ahead of its definition to keep it out of line, which matches the original's code. */
__declspec(noinline) bool __stdcall unit_animation_play_name(long unit_index, long name, real blend,
	c_animation_channel **output, long overlay_weapon_choice);

// Plays the named set as an action overlay or, if the graph has none, as the base animation. Returns true
// if the overlay starts, a base clip already has that requested set or the base change succeeds.
// Writes the channel to output if supplied on success. overlay_weapon_choice selects the weapon and the
// channel of an overlay (_action_channel_default and the choices after it).
// @retail 0x113e90
bool __stdcall unit_animation_play_name(long unit_index, long name, real blend,
	c_animation_channel **output, long overlay_weapon_choice)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	c_animation_channel *channel = overlay_weapon_choice == _action_channel_secondary ?
		&control->secondary_action_channel : &control->action_channel;
	long weapon_type;
	long weapon_class = _string_id_current;
	weapon_type = _string_id_current;
	if (overlay_weapon_choice == _action_use_offhand_weapon || overlay_weapon_choice == _action_channel_secondary)
	{
		weapon_class = _animation_dual_weapon_class;
		weapon_type = control->offhand_weapon_type;
	}
	else if (overlay_weapon_choice == _action_use_primary_weapon && state->current_weapon_class == _animation_dual_weapon_class)
	{
		weapon_class = control->saved_primary_weapon_class;
		weapon_type = _string_id_current;
	}
	bool allows_blend_out = true;
	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(channel->graph_tag_index);
		s_animation *animation = animation_graph_resolve_and_request(graph, channel->animation_id);
		allows_blend_out = !TEST_FIELD_BIT(animation->disables_blend_out);
	}
	if (state->overlay_play(channel, k_channel_usual_flags | k_channel_starts_late_flag, name, weapon_class, weapon_type))
	{
		if (blend > 0.0f && allows_blend_out && channel->allows_blend_in())
			object_blend_node_orientations(unit_index, blend);
		if (output)
			*output = channel;
		return true;
	}
	long current_mode, current_set;
	if (unit_animation_get_current_names(unit_index, &current_mode, &current_set) && current_set == name)
	{
		if (output)
			*output = &UNIT_ANIMATION_STATE(unit)->channels[_animation_channel_base];
		return true;
	}
	if (unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, name, blend, false, 0))
	{
		if (output)
			*output = &UNIT_ANIMATION_STATE(unit)->channels[_animation_channel_base];
		return true;
	}
	return false;
}

// Requests a base mode and set with the current weapon and returns true if unit_animation_base_change succeeds.
// @retail 0x10f5c0
bool unit_animation_set_mode(long unit_index, real blend, long flags, long mode, long set)
{
	return unit_animation_base_change(unit_index, mode, _string_id_current, _string_id_current, set, blend, false, flags);
}

/* Returns the requested set even when the base plays idle instead, or NONE without a base animation. */
// @retail 0x10f5f0
long unit_animation_get_name(long unit_index)
{
	s_animation_state *state = UNIT_ANIMATION_STATE(UNIT_ANIMATION_OBJECT(unit_index));
	long result = NONE;

	if (state->graph_tag_index != NONE && state->channels[_animation_channel_base].graph_tag_index != NONE &&
		state->channels[_animation_channel_base].animation_id.index != NONE)
	{
		result = state->current_set;
	}
	return result;
}

// Requests weapon animations and normally returns true if the base accepts the names. A dead unit returns true
// unchanged. Switching to two weapons saves the primary class and offhand type but returns false when the cleared
// offhand channel fails to refresh. Dropping the offhand requests the saved class.
// @retail 0x10fd40
bool unit_animation_set_weapon(long unit_index, long weapon_type, long weapon_class, bool primary)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long old_weapon_class = state->current_weapon_class;
	long old_weapon_type = state->current_weapon_type;
	bool takes_offhand = !primary && weapon_type != _string_id_default;
	bool drops_offhand = !primary && weapon_type == _string_id_default;

	if (TEST_FIELD_BIT(unit->body_depleted))
		return true;

	// Offhand changes keep the current base weapon type.
	long base_weapon_type = weapon_type;
	if (takes_offhand)
	{
		weapon_class = _animation_dual_weapon_class;
		base_weapon_type = _string_id_current;
	}
	else if (drops_offhand)
	{
		weapon_class = control->saved_primary_weapon_class;
		base_weapon_type = _string_id_current;
	}

	bool result = state->animation_set(_string_id_current, weapon_class, base_weapon_type, _string_id_current,
		k_animation_set_tries_default_set_flag | k_animation_set_accepts_names_flag | k_animation_set_keeps_fraction_flag,
		k_channel_usual_flags);
	if (result)
	{
		bool class_changed = old_weapon_class != weapon_class && weapon_class != _string_id_current;
		bool type_changed = old_weapon_type != base_weapon_type && base_weapon_type != _string_id_current;

		if (class_changed || type_changed)
		{
			real seconds = unit_animation_get_blend_time(true, 0.0f, false, state->current_set, state->current_set);

			channel_refresh_if_valid(state, &control->action_channel, _string_id_current, _string_id_current);
			channel_refresh_if_valid(state, &control->flinch_channel, _string_id_current, _string_id_current);
			// The cast to short matches the original's code, as in unit_animation_base_change.
			if (seconds > 0.0f && !(bool)(((dword)(short)state->flags >> _animation_state_blend_forbidden_bit) & 1))
				object_blend_node_orientations(unit_index, seconds);
			if (takes_offhand)
			{
				control->saved_primary_weapon_class = old_weapon_class;
				control->offhand_weapon_type = weapon_type;
				control->secondary_action_channel.clear();
				// Refreshing the just-cleared channel returns false even though the weapon class changed.
				result = channel_refresh_if_valid(state, &control->secondary_action_channel,
					_animation_dual_weapon_class, control->offhand_weapon_type);
			}
			else if (drops_offhand)
			{
				control->secondary_action_channel.clear();
				control->offhand_weapon_type = NONE;
				control->saved_primary_weapon_class = NONE;
			}
			unit_animation_find_overlays(unit_index);
		}
	}
	return result;
}

// Plays the named clip of a graph for a script and returns true if it starts. The unit changes to that graph.
// Only a nonlooping base clip can hold its last pose. A failed graph change can end the previous script.
// @retail 0x1101e0
bool unit_animation_play_from_graph(long animation_graph_index, long unit_index, long animation_name, bool loop, bool hold_last_pose)
{
	bool result = false;

	if (UNIT_ANIMATION_OBJECT(unit_index)->animation_state_offset != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(animation_graph_index);

		if (graph)
		{
			// A missing clip leaves the current scripted animation alone.
			c_animation_in_graph first_id = graph->animation_by_name(animation_name);
			if (first_id.index == NONE)
				goto return_play_result;

			s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
			s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
			s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
			s_animation_state *state = UNIT_ANIMATION_STATE(unit);

			// The previous script releases the unit before the graph changes.
			unit_end_scripted_animation(unit_index, _string_id_current);
			if (state->graph_tag_index != animation_graph_index &&
				!state->initialize(animation_graph_index, definition->model_tag_index, true))
			{
				goto return_play_result;
			}

			// Playback uses the clip from the unit's active graph.
			c_animation_in_graph animation_id = GRAPH_GET(state->graph_tag_index)->animation_by_name(animation_name);
			unit_animation_reset(unit_index);

			dword channel_flags = loop ? k_channel_script_loop : k_channel_script_once;
			s_graph_tag *state_graph = GRAPH_GET(state->graph_tag_index);
			// Any type but _animation_type_base plays as an action overlay.
			if (animation_graph_resolve_and_request(state_graph, animation_id)->type)
			{
				control->action_channel.clear();
				result = state->channel_play(&control->action_channel, animation_id, channel_flags);
			}
			else
			{
				result = state->play(animation_id, channel_flags);
				if (result)
				{
					if (!hold_last_pose)
						control->releases_on_end = true;
					else
						control->releases_on_end = false;
				}
			}
			unit_animation_start_default_overlay(unit_index);
		}
	}
return_play_result:
	return result;
}

// Pulls the unit's limbs toward the weapon's markers by the grip fade's weight.
// @retail 0x113ba0
void unit_animation_hold_weapon(long unit_index, long weapon_index, long node_count, transform4x3f *nodes)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state->graph_tag_index != NONE && state->channels[_animation_channel_base].graph_tag_index != NONE &&
		state->channels[_animation_channel_base].animation_id.index != NONE && weapon_index != NONE && control->fades[_fade_weapon_grip].duration_ticks)
	{
		real weight = animation_blend_get_weight((s_blend_counter *)&control->fades[_fade_weapon_grip]);
		if (!(fabs(weight) < k_real_epsilon))
		{
			// The search stands before the first pair and tries the exact names before "any".
			// animation_marker_pair_iterator_reset is written out here to match the original's code.
			s_graph_pair_iterator iterator;
			iterator.marker_name = NONE;
			iterator.target_marker_name = NONE;
			iterator.index = NONE;
			iterator.step = _marker_pair_exact;
			iterator.mode = NONE;
			iterator.weapon_class = NONE;
			unit_animation_pull_limbs_to_object(unit_index, weapon_index, true, weight, state, &iterator, node_count, nodes);
		}
	}
}

// Pulls the unit's limbs toward the parent's markers by the hold fade's weight.
// @retail 0x113c60
void unit_animation_hold_parent(long unit_index, long parent_index, long node_count, transform4x3f *nodes)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state->graph_tag_index != NONE && state->channels[_animation_channel_base].graph_tag_index != NONE &&
		state->channels[_animation_channel_base].animation_id.index != NONE && parent_index != NONE && control->fades[_fade_parent_hold].duration_ticks)
	{
		real weight = animation_blend_get_weight((s_blend_counter *)&control->fades[_fade_parent_hold]);
		if (!(fabs(weight) < k_real_epsilon))
		{
			// The search stands before the first pair and tries the exact names before "any".
			// animation_marker_pair_iterator_reset is written out here to match the original's code.
			s_graph_pair_iterator iterator;
			iterator.marker_name = NONE;
			iterator.target_marker_name = NONE;
			iterator.index = NONE;
			iterator.step = _marker_pair_exact;
			iterator.mode = NONE;
			iterator.weapon_class = NONE;
			unit_animation_pull_limbs_to_object(unit_index, parent_index, false, weight, state, &iterator, node_count, nodes);
		}
	}
}

// Tells whether a seated unit's animation lets its limbs be pulled to the object it rides on.
// @retail 0x111490
bool unit_animation_can_hold_parent(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	bool result = false;
	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		result = true;
		if (unit_animation_is_seat_entry(unit_index))
			result = false;
		else
		{
			switch (UNIT_ANIMATION_STATE(unit)->current_set)
			{
			case _animation_exit:
			case _animation_gesture_immediate_8:
			case _animation_gesture_directed_9:
			case _animation_board:
			case _animation_gesture_immediate_2:
			case _animation_gesture_directed_5:
			case _animation_gesture_directed_6:
			case _animation_gesture_directed_7:
			case _animation_hard_flinch:
			case _animation_gesture_directed_10:
			case _animation_eject:
			case _animation_gesture_immediate_11:
			case _animation_gesture_other:
			case _animation_death_grounded:
			case _animation_surprise_rear:
			case _animation_death_airborne:
			case _animation_surprise_front:
			case _animation_revival_end_alternate:
			case _animation_suppress_fall_dialogue:
			case _animation_revival_release:
				result = false;
			}
		}
		if (!unit_animation_allows_layer(unit_index, _disable_parent_hold_bit))
			result = false;
	}
	return result;
}

// Returns true if the unit can reach for its weapon. The first list allows action overlays and the
// second excludes base sets. Seat entry or either clip disabling the grip layer rules out a grip.
// The caller rules out two weapons.
// @retail 0x1112f0
bool unit_animation_can_hold_weapon(long unit_index)
{
	bool result = true;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	// NONE passes for both an empty channel and a clip played without a set ID.
	switch (control->action_channel.set_id)
	{
	case NONE:
	case _animation_melee:
	case _animation_fire_0:
	case _animation_fire_1:
	case _animation_chamber_0:
	case _animation_chamber_1:
	case _animation_charge_0:
	case _animation_charge_1:
	case _animation_melee_rising:
	case _animation_melee_variant_1:
	case _animation_lunge:
	case _animation_lunge_strike:
	case _animation_melee_first:
	case _animation_melee_second:
	case _animation_melee_third:
	case _animation_melee_flurry:
	case _animation_melee_variant_3:
	case _animation_melee_airborne:
	case _animation_melee_random_0:
	case _animation_melee_random_1:
	case _animation_melee_random_2:
	case _animation_melee_random_3:
	case _animation_melee_variant_2:
	case _animation_melee_after_first:
	case _animation_melee_after_second:
	case _animation_airborne_lunge:
	case _animation_airborne_lunge_strike:
		break;
	default:
		result = false;
		break;
	}
	// The base animation can still prevent a grip.
	if (unit_animation_is_seat_entry(unit_index))
		result = false;
	else
	{
		switch (state->current_set)
		{
		case _animation_exit:
		case _animation_hard_flinch:
		case _animation_prepare_jump:
		case _animation_aim_without_grip_1:
		case _animation_aim_without_grip_2:
		case _animation_death_grounded:
		case _animation_aim_without_grip_0:
		case _animation_aim_without_grip_3:
		case _animation_rising:
		case _animation_death_airborne:
		case _animation_revival_end_alternate:
		case _animation_scripted:
		case _animation_revival_release:
		case _animation_on_live_biped:
			result = false;
		}
	}
	if (!unit_animation_allows_layer(unit_index, _disable_weapon_grip_bit))
		result = false;
	return result;
}

// Returns true if a new action must wait. A listed overlay can override the base set or a seat change.
// In each switch only players can interrupt early. The first group requires the interrupt event in the
// base channel's stored event mask. The second requires a primary weapon in hand and no time left on
// either weapon's state timer.
// @retail 0x110ab0
bool __stdcall unit_animation_blocks_new_action(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long name = state->current_set;
	long overlay = control->action_channel.set_id;
	long player_index = unit->controlling_player;
	bool result = false;
	bool weapons_ready = false;
	bool interruptible = false;
	// Only a player can use a weapon timer or the interrupt event to start early.
	if (player_index != NONE)
	{
		// The two reads of g_object_headers match the original's code.
		s_record_pool *primary_objects = g_object_headers;
		long primary_weapon_index = unit_action_pool_hand_weapon_get(primary_objects, unit_index, _unit_hand_primary);
		if (primary_weapon_index != NONE)
			weapons_ready = ((s_weapon_firing_view *)OBJECT_DATUM_AT(primary_weapon_index))->state_ticks <= 0;
		s_record_pool *offhand_objects = g_object_headers;
		long offhand_weapon_index = unit_action_pool_hand_weapon_get(offhand_objects, unit_index, _unit_hand_offhand);
		if (offhand_weapon_index != NONE && ((s_weapon_firing_view *)OBJECT_DATUM_AT(offhand_weapon_index))->state_ticks > 0)
			weapons_ready = false;
		if (state->channels[_animation_channel_base].triggered_events & k_animation_interrupt_event)
			interruptible = true;
	}
	// Check the seat and base set before the overlay gets the final say.
	if (unit_animation_is_changing_seat(unit_index))
		result = true;
	else
	{
		switch (name)
		{
		case _animation_exit:
		case _animation_gesture_immediate_8:
		case _animation_gesture_directed_9:
		case _animation_board:
		case _animation_gesture_immediate_2:
		case _animation_gesture_directed_5:
		case _animation_gesture_directed_6:
		case _animation_gesture_directed_7:
		case _animation_random_idle:
		case _animation_hard_flinch:
		case _animation_enter_vertical:
		case _animation_exit_vertical:
		case _animation_plant_weapon:
		case _animation_flinch:
		case _animation_takeoff:
		case _animation_gesture_directed_10:
		case _animation_eject:
		case _animation_gesture_immediate_11:
		case _animation_dive_back:
		case _animation_dive_left:
		case _animation_dive_forward:
		case _animation_dive_right:
		case _animation_evade_left:
		case _animation_prepare_jump:
		case _animation_smash_ahead_or_left:
		case _animation_gesture_other:
		case _animation_evade_right:
		case _animation_smash_right:
		case _animation_revival_hold_1:
		case _animation_death_grounded:
		case _animation_revival_hold_0:
		case _animation_surprise_rear:
		case _animation_death_airborne:
		case _animation_smash_other:
		case _animation_surprise_front:
		case _animation_revival_end_alternate:
		case _animation_suppress_fall_dialogue:
		case _animation_revival_release:
		case _animation_on_live_biped:
			result = !interruptible;
			break;
		// Weapon timers decide when players can interrupt these actions.
		case _animation_melee:
		case _animation_draw:
		case _animation_melee_rising:
		case _animation_melee_variant_1:
		case _animation_lunge_strike:
		case _animation_melee_first:
		case _animation_melee_second:
		case _animation_melee_third:
		case _animation_melee_flurry:
		case _animation_melee_variant_3:
		case _animation_throw_grenade:
		case _animation_melee_airborne:
		case _animation_melee_variant_2:
		case _animation_throw_grenade_alternate:
		case _animation_melee_after_first:
		case _animation_melee_after_second:
		case _animation_airborne_lunge_strike:
			result = !weapons_ready;
			break;
		}
	}
	// An overlay can override even a seat animation.
	switch (overlay)
	{
	case _animation_smash_ahead_or_left:
	case _animation_smash_right:
	case _animation_smash_other:
		result = !interruptible;
		break;
	case _animation_melee:
	case _animation_melee_rising:
	case _animation_melee_variant_1:
	case _animation_lunge_strike:
	case _animation_melee_first:
	case _animation_melee_second:
	case _animation_melee_third:
	case _animation_melee_flurry:
	case _animation_melee_variant_3:
	case _animation_throw_grenade:
	case _animation_melee_airborne:
	case _animation_melee_variant_2:
	case _animation_throw_grenade_alternate:
	case _animation_melee_after_first:
	case _animation_melee_after_second:
	case _animation_airborne_lunge_strike:
		result = !weapons_ready;
		break;
	}
	return result;
}

// Returns true if the base animation can change to the requested set now. A listed overlay overrides
// the current base request, which can differ from the clip playing. Depending on the set, a player needs
// the interrupt event on the relevant channel or a primary weapon in hand and both weapon timers clear.
// @retail 0x1103a0
bool __stdcall unit_animation_can_change_to(long unit_index, long requested, bool allow_idle)
{
	// The two reads of g_object_headers and the cleared byte match the original's code.
	s_record_pool *primary_objects = g_object_headers;
	s_record_pool *offhand_objects = g_object_headers;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	bool result = true;
	byte cleared = false;
	bool weapons_ready = cleared;
	bool interruptible = cleared;
	// A busy offhand weapon can delay a player's next action.
	if (unit->controlling_player != NONE)
	{
		long primary_weapon_index = unit_action_pool_hand_weapon_get(primary_objects, unit_index, _unit_hand_primary);
		if (primary_weapon_index != NONE)
			weapons_ready = ((s_weapon_firing_view *)OBJECT_DATUM_AT(primary_weapon_index))->state_ticks <= 0;
		long offhand_weapon_index = unit_action_pool_hand_weapon_get(offhand_objects, unit_index, _unit_hand_offhand);
		if (offhand_weapon_index != NONE && ((s_weapon_firing_view *)OBJECT_DATUM_AT(offhand_weapon_index))->state_ticks > 0)
			weapons_ready = false;
		if (state->channels[_animation_channel_base].triggered_events & k_animation_interrupt_event)
			interruptible = true;
	}
	// Check the base set first. Some sets can yield early to a hard flinch.
	if (unit_animation_is_seat_entry(unit_index))
		result = interruptible;
	else
	{
		switch (state->current_set)
		{
		case _animation_exit:
		case _animation_scripted:
			result = interruptible;
			break;
		case _animation_gesture_immediate_8:
		case _animation_gesture_directed_9:
		case _animation_gesture_immediate_2:
		case _animation_gesture_directed_5:
		case _animation_gesture_directed_6:
		case _animation_gesture_directed_7:
		case _animation_random_idle:
		case _animation_flinch:
		case _animation_takeoff:
		case _animation_gesture_directed_10:
		case _animation_gesture_immediate_11:
		case _animation_prepare_jump:
		case _animation_smash_ahead_or_left:
		case _animation_gesture_other:
		case _animation_smash_right:
		case _animation_throw_grenade:
		case _animation_surprise_rear:
		case _animation_smash_other:
		case _animation_surprise_front:
		case _animation_suppress_fall_dialogue:
		case _animation_throw_grenade_alternate:
			if (requested != _animation_hard_flinch)
				result = interruptible;
			break;
		// Melee and draw animations yield when the player's weapons are ready.
		case _animation_melee:
		case _animation_draw:
		case _animation_melee_rising:
		case _animation_melee_variant_1:
		case _animation_lunge_strike:
		case _animation_melee_first:
		case _animation_melee_second:
		case _animation_melee_third:
		case _animation_melee_flurry:
		case _animation_melee_variant_3:
		case _animation_melee_airborne:
		case _animation_melee_variant_2:
		case _animation_melee_after_first:
		case _animation_melee_after_second:
		case _animation_airborne_lunge_strike:
			result = weapons_ready;
			break;
		case _animation_board:
		case _animation_eject:
			result = interruptible;
			break;
		case _animation_hard_flinch:
			// A hard flinch gives way immediately to death or landing.
			switch (requested)
			{
			case _animation_indexed_death:
			case _animation_indexed_death_over_threshold:
			case _animation_landing_0:
			case _animation_landing_1:
			case _animation_landing_attack:
			case _animation_death_grounded:
			case _animation_death_airborne:
				result = true;
				break;
			default:
				result = interruptible;
				break;
			}
			break;
		case _animation_indexed_death:
		case _animation_indexed_death_over_threshold:
		case _animation_death_grounded:
		case _animation_death_airborne:
			result = requested == _animation_death_grounded || requested == _animation_death_airborne ? true : interruptible;
			break;
		case _animation_enter_vertical:
		case _animation_exit_vertical:
		case _animation_plant_weapon:
		case _animation_dive_back:
		case _animation_dive_left:
		case _animation_landing_attack:
		case _animation_dive_forward:
		case _animation_dive_right:
		case _animation_evade_left:
		case _animation_evade_right:
			result = interruptible;
			break;
		// allow_idle decides whether these poses can return to idle unless an overlay overrides the decision.
		case _animation_open:
		case _animation_close:
		case _animation_squad_spawn:
		case _animation_turn_left:
		case _animation_turn_right:
			if (requested == _animation_idle)
				result = allow_idle;
			break;
		case _animation_move_up:
		case _animation_move_down:
		case _animation_revival_hold_1:
		case _animation_revival_hold_0:
		case _animation_revival_end_alternate:
		case _animation_revival_release:
			result = false;
			break;
		}
	}
	// Outside the sets listed below, only a player can interrupt a smash, on the action channel's interrupt event.
	bool overlay_interruptible = false;
	if (unit->controlling_player != NONE && (control->action_channel.triggered_events & k_animation_interrupt_event))
		overlay_interruptible = true;
	switch (control->action_channel.set_id)
	{
	case _animation_smash_ahead_or_left:
	case _animation_smash_right:
	case _animation_smash_other:
		switch (requested)
		{
		case _animation_idle:
		case _animation_hard_flinch:
		case _animation_turn_left:
		case _animation_move_back:
		case _animation_move_left:
		case _animation_landing_0:
		case _animation_landing_1:
		case _animation_landing_attack:
		case _animation_turn_right:
		case _animation_move_forward:
		case _animation_move_right:
			result = true;
			break;
		default:
			result = overlay_interruptible;
			break;
		}
		break;
	// Melee and grenade overlays allow the same sets as a smash. Other requests need a player with ready weapons.
	case _animation_melee:
	case _animation_melee_rising:
	case _animation_melee_variant_1:
	case _animation_lunge_strike:
	case _animation_melee_first:
	case _animation_melee_second:
	case _animation_melee_third:
	case _animation_melee_flurry:
	case _animation_melee_variant_3:
	case _animation_throw_grenade:
	case _animation_melee_airborne:
	case _animation_melee_variant_2:
	case _animation_throw_grenade_alternate:
	case _animation_melee_after_first:
	case _animation_melee_after_second:
	case _animation_airborne_lunge_strike:
		switch (requested)
		{
		case _animation_idle:
		case _animation_hard_flinch:
		case _animation_turn_left:
		case _animation_move_back:
		case _animation_move_left:
		case _animation_landing_0:
		case _animation_landing_1:
		case _animation_landing_attack:
		case _animation_turn_right:
		case _animation_move_forward:
		case _animation_move_right:
			result = true;
			break;
		default:
			result = weapons_ready;
			break;
		}
		break;
	}
	return result;
}

bool unit_is_playing_hit_reaction(long object_index);

// Returns true if the channel has a clip, whether or not it is playing.
// Declared here so that the compiler inlines the test, which matches the original's code.
PRIVATE __forceinline bool unit_channel_has_animation(c_animation_channel const *channel);

/* Returns true if the absolute value is below k_real_epsilon and counts as zero. */
PRIVATE __forceinline bool real_is_near_zero(real value)
{
	return fabs(value) < k_real_epsilon;
}

/* Sets the aim or look fade to 0.267 seconds in or half that out, rounded to ticks. */
PRIVATE __forceinline void unit_aim_fade_set_active(s_unit_animation_fade *fade, bool active)
{
	animation_blend_counter_set((s_blend_counter *)fade, active, active ? k_action_blend_seconds : k_animation_half_blend_seconds);
}

/* Returns true if the raised aiming pose needs sampling. It is skipped when both angles count as zero and its
   weight is at least 0.9999. The lowered pose has no such exception. */
PRIVATE __forceinline bool aim_pose_has_effect(real weight, bool centered)
{
	return weight < k_full_aim_weight || !centered;
}

/* Writes the aiming screen's right, left, down and up limits to bounds in radians.
   Right and down are negative. */
PRIVATE __forceinline void aim_overlay_get_angle_limits(s_aiming_screen const *screen, real *bounds)
{
	bounds[_aim_limit_right] = 0.0f - screen->right_frame_count * screen->right_yaw_per_frame;
	bounds[_aim_limit_left] = screen->left_frame_count * screen->left_yaw_per_frame;
	bounds[_aim_limit_down] = 0.0f - screen->down_frame_count * screen->down_pitch_per_frame;
	bounds[_aim_limit_up] = screen->up_frame_count * screen->up_pitch_per_frame;
}

/* Converts a direction in the world to the unit's own forward, left and up. */
PRIVATE __forceinline void vector_to_unit_space(transform4x3f const *matrix, vector3f const *direction, vector3f *result)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	result->i = matrix->forward.k * z + matrix->forward.j * y;
	result->i += x * matrix->forward.i;
	result->j = matrix->left.k * z + matrix->left.j * y;
	result->j += x * matrix->left.i;
	result->k = matrix->up.k * z + matrix->up.j * y;
	result->k += x * matrix->up.i;
}

// Adds both actions, a flinch or default overlay, dual weapon poses, a sound fallback, ride acceleration,
// aim, look and grips to the base pose in that order. A positive seat weight scales a playing hit reaction.
// Look angles are relative to aim if either aiming screen exists, otherwise to facing.
// @retail 0x112070
void __stdcall unit_adjust_node_orientations(long unit_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_definition *definition = (s_unit_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_graph_tag *graph = state->graph_get();
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	void const *render_model =
		TAG_BYTES(((s_unit_animation_model *)TAG_BYTES(definition->object.model_tag_index))->render_model_tag_index);
	c_animation_channel channel;
	dword flags;
	// Both action channels can supply poses even after playback stops.
	if (unit_channel_has_animation(&control->action_channel))
		control->action_channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	if (unit_channel_has_animation(&control->secondary_action_channel))
		control->secondary_action_channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	if (unit_channel_has_animation(&control->flinch_channel))
	{
		s_unit_seat_definition *seat = unit_get_seat_definition(unit_index);
		if (unit_is_playing_hit_reaction(unit_index) && seat && seat->flinch_weight > 0.0f)
			control->flinch_channel.sample(render_model, seat->flinch_weight, node_mask, node_count, transforms, 0, unit_index);
		else
			control->flinch_channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	}
	// Each dual weapon affects only its own arm.
	if (control->primary_dual_animation.valid() && state->channel_play(&channel, control->primary_dual_animation, k_channel_right_arm_only_flag))
		channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	if (control->secondary_dual_animation.valid() && state->channel_play(&channel, control->secondary_dual_animation, k_channel_left_arm_only_flag))
		channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	word_flags_set(&control->flags, _aim_limits_bit, false);
	word_flags_set(&control->flags, _look_limits_bit, false);
	if (!bit_vector_test(&definition->unit.flags, _unit_skip_control_update_bit) && state->has_graph())
	{
		flags = 0;
		// A unit without lip poses (periodic_animation) plays a fallback overlay as strongly as the sound asks.
		// This is the set _animation_overlay_default, not the _animation_flinch_channel_overlay on the flinch channel.
		// The test looks up the unit's animation control again to read periodic_animation.
		if (unit->default_overlay_weight > 0.0f &&
			!UNIT_ANIMATION_CONTROL(UNIT_ANIMATION_OBJECT(unit_index))->periodic_animation.valid())
		{
			c_animation_in_graph id = state->overlay_default_get();
			if (id.valid() && state->channel_play(&channel, id, flags))
				channel.sample(render_model, unit->default_overlay_weight, node_mask, node_count, transforms, 0, unit_index);
		}
		if (state->current_set != _animation_scripted)
		{
			if (TEST_FIELD_BIT(control->has_ride_overlays))
			{
				for (long i = 0; i < (long)NUMBEROF(control->ride_overlays); i++)
				{
					c_animation_in_graph id = control->ride_overlays[i];
					if (id.valid())
					{
						// Acceleration from -1 to 1 spans the clip. Skip positions near the midpoint.
						real ratio = unit->smoothed_ride_acceleration.n[i] * k_ride_overlay_midpoint;
						ratio += k_ride_overlay_midpoint;
						if (ratio < 0.0f)
							ratio = 0.0f;
						else if (ratio > 1.0f)
							ratio = 1.0f;
						if (!real_is_near_zero(ratio - k_ride_overlay_midpoint) && state->channel_play(&channel, id, flags))
							channel.sample_ratio(ratio, 1.0f, node_count, transforms, node_mask);
					}
				}
			}
			// Aim and look share a frame so the head can turn relative to the weapon.
			if (!bit_vector_test(&definition->unit.flags, _unit_skip_aim_update_bit))
			{
				vector2f aim_angles; // i is the yaw and j the pitch.
				memcpy(&aim_angles, g_real_math_zero_euler2d, sizeof(aim_angles));
				transform4x3f matrix;
				vector3f local_direction;
				object_get_facing_in_world(unit_index, &matrix.forward, &matrix.up);
				cross3f_staged(&matrix.up, &matrix.forward, &matrix.left);
				bool active = false;
				c_animation_in_graph raised = control->raised_aim_animation;
				c_animation_in_graph lowered = control->lowered_aim_animation;
				if (raised.valid() || lowered.valid())
				{
					s_aiming_screen const *raised_screen = NULL;
					s_aiming_screen const *lowered_screen = NULL;
					if (raised.valid())
						raised_screen = (s_aiming_screen const *)animation_graph_get_aiming_screen(graph, raised);
					if (lowered.valid())
						lowered_screen = (s_aiming_screen const *)animation_graph_get_aiming_screen(graph, lowered);
					if (raised_screen || lowered_screen)
					{
						// These two byte offsets give &unit->aim_direction here and &unit->look_vector
						// below. The offsets match the original's code.
						vector_to_unit_space(&matrix, (vector3f *)((byte *)unit + (long)offsetof(s_unit_record, aim_direction)), &local_direction);
						vector3f_get_yaw_and_pitch(&aim_angles, &local_direction);
						word_flags_set(&control->flags, _aim_limits_bit, true);
						if (raised_screen)
							aim_overlay_get_angle_limits(raised_screen, (real *)control->aim_angle_limits);
						else if (lowered_screen)
							aim_overlay_get_angle_limits(lowered_screen, (real *)control->aim_angle_limits);
						active = unit_animation_allows_layer(unit_index, _disable_aim_bit);
						if ((state->current_set == _animation_open || state->current_set == _animation_close) && !unit_animation_state_finished(state))
							active = false;
						bool angles_centered = real_is_near_zero(aim_angles.j) && real_is_near_zero(aim_angles.i);
						if (control->fades[_fade_aim].duration_ticks)
						{
							real weight = animation_blend_get_weight((s_blend_counter *)&control->fades[_fade_aim]);
							real blend = animation_blend_get_weight((s_blend_counter *)&control->fades[_fade_weapon_lowering]);
							c_animation_channel raised_channel, lowered_channel;
							state->channel_play(&raised_channel, raised, flags);
							state->channel_play(&lowered_channel, lowered, flags);
							if (weight > k_real_epsilon)
							{
								if (raised_screen && lowered_screen)
								{
									// The raised and lowered poses share the aim weight. A tiny share gives the other
									// pose full weight even during a fade. If both shares are tiny, the lowered pose
									// wins.
									real raised_weight = (1.0f - blend) * weight;
									real lowered_weight = blend * weight;
									if (k_real_epsilon > raised_weight)
										lowered_weight = 1.0f;
									else
									{
										if (k_real_epsilon > lowered_weight)
										{
											raised_weight = 1.0f;
											lowered_weight = 0.0f;
										}
										if (raised_weight > k_real_epsilon && aim_pose_has_effect(raised_weight, angles_centered))
											raised_channel.sample_aiming(aim_angles.i, aim_angles.j, raised_weight, node_mask, node_count, transforms);
									}
									if (lowered_weight > k_real_epsilon)
										lowered_channel.sample_aiming(aim_angles.i, aim_angles.j, lowered_weight, node_mask, node_count, transforms);
								}
								else if (raised_screen)
								{
									if (aim_pose_has_effect(weight, angles_centered))
										raised_channel.sample_aiming(aim_angles.i, aim_angles.j, weight, node_mask, node_count, transforms);
								}
								else if (lowered_screen)
									lowered_channel.sample_aiming(aim_angles.i, aim_angles.j, weight, node_mask, node_count, transforms);
							}
						}
					}
				}
				unit_aim_fade_set_active(&control->fades[_fade_aim], active);
				active = false;
				// The look pose needs a weapon slot selected for the primary hand or a player who controls the unit.
				if (unit->primary_weapon_slot != NONE || unit->controlling_player != NONE)
				{
					c_animation_in_graph id = control->look_animation;
					if (id.valid())
					{
						state->channel_play(&channel, id, flags);
						if (unit_channel_has_animation(&channel))
						{
							s_aiming_screen const *screen = (s_aiming_screen const *)animation_graph_get_aiming_screen(graph, id);
							if (screen)
							{
								vector_to_unit_space(&matrix, (vector3f *)((byte *)unit + (long)offsetof(s_unit_record, look_vector)), &local_direction);
								vector2f look_angles;
								vector3f_get_yaw_and_pitch(&look_angles, &local_direction);
								word_flags_set(&control->flags, _look_limits_bit, true);
								look_angles.i -= aim_angles.i;
								look_angles.j -= aim_angles.j;
								aim_overlay_get_angle_limits(screen, (real *)control->look_angle_limits);
								active = unit_animation_allows_layer(unit_index, _disable_look_bit);
								if (control->fades[_fade_look].duration_ticks)
								{
									real weight = animation_blend_get_weight((s_blend_counter *)&control->fades[_fade_look]);
									if (weight > k_real_epsilon && (weight < k_full_aim_weight ||
										!(real_is_near_zero(look_angles.i) && real_is_near_zero(look_angles.j))))
										channel.sample_aiming(look_angles.i, look_angles.j, weight, node_mask, node_count, transforms);
								}
							}
						}
					}
				}
				unit_aim_fade_set_active(&control->fades[_fade_look], active);
			}
		}
	}
	// Grips adjust the arms after aiming.
	if ((unit_weapon_view_get(unit_index)->primary_weapon_slot != NONE &&
		unit_weapon_view_get(unit_index)->secondary_weapon_slot != NONE) == false)
	{
		if (control->primary_grip_animation.valid())
		{
			// Once the hand's reach for the weapon has faded out, the grip clip moves only the right arm.
			flags = 0;
			if (control->fades[_fade_weapon_grip].duration_ticks && animation_blend_get_weight((s_blend_counter *)&control->fades[_fade_weapon_grip]) < k_real_epsilon)
				flags = k_channel_right_arm_only_flag;
			if (state->channel_play(&channel, control->primary_grip_animation, flags))
				channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
		}
	}
	else
	{
		if (control->primary_grip_animation.valid() && state->channel_play(&channel, control->primary_grip_animation, k_channel_right_arm_only_flag))
			channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
		if (control->secondary_grip_animation.valid() && state->channel_play(&channel, control->secondary_grip_animation, k_channel_left_arm_only_flag))
			channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	}
}

// Pulls the unit's limbs toward matching markers on its parent and primary weapon.
// Each hold fades in over 0.267 seconds and out over a quarter of that, rounded to ticks.
// With two weapons, the pull toward the primary weapon continues as it fades out.
// @retail 0x1130f0
void __stdcall unit_adjust_node_matrices(long unit_index, long node_count, transform4x3f *nodes)
{
	// Written this way to match the original's code.
	long const *unit_reference = &unit_index;
	unit_index = *unit_reference;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (!(bool)((definition->flags >> _unit_skip_control_update_bit) & 1) && state->graph_tag_index != NONE &&
		state->channels[_animation_channel_base].graph_tag_index != NONE && state->channels[_animation_channel_base].animation_id.index != NONE)
	{
		bool can_hold_parent = unit_animation_can_hold_parent(unit_index);
		bool can_hold_weapon = unit_animation_can_hold_weapon(unit_index);
		if (unit_is_dual_wielding(unit_index))
			can_hold_weapon = false;
		animation_blend_counter_set((s_blend_counter *)&control->fades[_fade_parent_hold], can_hold_parent,
			can_hold_parent ? k_action_blend_seconds : k_animation_quarter_blend_seconds);
		animation_blend_counter_set((s_blend_counter *)&control->fades[_fade_weapon_grip], can_hold_weapon,
			can_hold_weapon ? k_action_blend_seconds : k_animation_quarter_blend_seconds);
		unit_animation_hold_parent(unit_index, unit->parent_index, node_count, nodes);
		if (unit->primary_weapon_slot != NONE && state->current_weapon_class != NONE &&
			state->current_weapon_type != NONE)
		{
			// Read the unit again after unit_animation_hold_parent.
			long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_RECORD_AT(unit_index)->primary_weapon_slot);
			unit_animation_hold_weapon(unit_index, weapon_index, node_count, nodes);
			// Hits, scripts and one-shot animations set this flag, but nothing reads it.
			control->playing_impulse = false;
		}
	}
}

/* Declared ahead of its definition to keep it out of line, which matches the original's code. */
__declspec(noinline) bool unit_dialogue_submit_fallback_then_entry(short fallback_index, short entry_index,
	long unit_index, long priority, void const *context);

/* Requests a spoken line and returns true if the unit accepts it for playback.
   Uses the fallback entry only if entry_index is NONE. context can point to an
   s_vocalization_context that describes the line's subject or be null.
   Returns false if the unit has no such line or may not say it now. */
// @retail 0x114b60
bool unit_dialogue_submit_fallback_then_entry(short fallback_index, short entry_index, long unit_index, long priority,
	void const *context)
{
	bool result = false;
	if (entry_index == NONE)
		entry_index = unit_dialogue_get_fallback_entry(fallback_index);
	if (entry_index != NONE)
	{
		long sound_tag_index = NONE;
		if (unit_dialogue_can_start(unit_index, entry_index, (short)priority, NULL, &sound_tag_index))
		{
			s_unit_dialogue_request request;
			memset(&request, 0, sizeof(request));
			request.priority = (short)priority;
			request.entry_index = entry_index;
			request.sound_tag_index = sound_tag_index;
			request.post_playback_delay_ticks = dialogue_seconds_to_ticks(k_dialogue_pause_seconds);
			request.record_index = NONE;
			if (context)
			{
				memcpy(&request.context, context, sizeof(request.context));
			}
			else
			{
				request.context.rule_group_index = NONE;
				request.context.target_index = NONE;
				request.context.listener_event.message_type = _ai_message_none;
			}
			unit_dialogue_start(unit_index, &request);
			result = true;
		}
	}
	return result;
}

// Requests a spoken line and returns true if the unit accepts it for playback.
// Uses the fallback entry only if entry_index is NONE. This exchanges the first two arguments
// of unit_dialogue_submit_fallback_then_entry.
bool unit_dialogue_request_entry(short entry_index, short fallback_index, long unit_index, long priority,
	void const *context)
{
	return unit_dialogue_submit_fallback_then_entry(fallback_index, entry_index, unit_index, priority, context);
}

// Selects an injury or death cry and returns true if the unit accepts it for playback.
// Death cries bypass the injury timers. A severe flinch that queues a line blocks further
// injury cries for two seconds.
// @retail 0x1147e0
bool unit_dialogue_react_to_damage(long unit_index, bool killed_outright, real recent_body_damage,
	real recent_shield_damage, long damage_definition_index, bool was_lethal)
{
	bool result = false;
	char is_severe_flinch = 0;
	short priority;
	short entry;
	long sound_tag_index;
	bool was_killed = was_lethal;
	// This byte tests for an outright kill on death or lingering body damage on injury.
	bool killed_outright_or_has_body_damage = killed_outright;
	// Written this way to match the original's code.
	long const *unit_reference = &unit_index;
	unit_index = *unit_reference;
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_dialogue_state *state = UNIT_DIALOGUE_STATE(unit);
	short category = 0;
	bool use_special_death_cry = false;
	if (damage_definition_index != NONE)
	{
		s_damage_definition *definition = (s_damage_definition *)TAG_BYTES(damage_definition_index);
		category = definition->category;
		use_special_death_cry = (definition->hit_rules >> _special_death_cry_bit) & 1;
	}
	short selection;
	// The surprise death cry requires an actor below the alert threshold. Without an actor,
	// it requires lingering body damage no greater than the recent body damage plus the margin.
	if (was_killed)
	{
		long actor_index = unit->actor_index;
		bool was_alert_or_damaged = false;
		if (actor_index != NONE)
			was_alert_or_damaged = ((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask].alert_state >= k_death_cry_alert_threshold;
		else if (unit->lingering_body_damage > recent_body_damage + k_death_cry_damage_margin)
			was_alert_or_damaged = true;
		if (category == _damage_category_special_death_cry || use_special_death_cry)
			selection = _cry_special_death;
		else if (category == _damage_category_ignore_capacity_difficulty)
			// This gives _cry_ignore_difficulty_death, or _cry_default_death on a distributed client.
			selection = g_current_game->simulation_mode != _simulation_distributed_client;
		else if (category == _damage_category_single_incident_outside_combat ||
			category == _damage_category_triple_incident_outside_combat || category == _damage_category_driver_credit)
			selection = _cry_incident_or_driver_death;
		else if (!was_alert_or_damaged && category == _damage_category_surprise_death_cry)
			selection = _cry_surprise_death;
		else
			selection = killed_outright_or_has_body_damage ? _cry_killed_outright : _cry_default_death;
	}
	else
	{
		// The timer from a severe cry blocks injury cries only.
		if (state->severe_cry_ticks)
			goto finish;
		killed_outright_or_has_body_damage = unit->lingering_body_damage > 0.0f;
		long severity;
		unit_get_flinch_severity(unit_index, &severity, recent_shield_damage, recent_body_damage);
		is_severe_flinch = severity == _unit_reaction_hard;
		if (category == _damage_category_ignore_capacity_difficulty)
			selection = _cry_ignore_difficulty_injury;
		else if (is_severe_flinch)
		{
			if (killed_outright_or_has_body_damage)
				selection = random_draw_fraction(&g_random_seeds->deterministic_seed) < k_first_severe_cry_chance ?
					_cry_severe_body_first : _cry_severe_body_second;
			else
				selection = _cry_shield;
		}
		else
		{
			// Ordinary cries wait half a second, or two after the third. Three remembered cries block them.
			// During speech or its pause, only 40% reach the priority check.
			if (state->cry_pause_ticks || state->cry_count >= k_cry_count_limit)
				goto finish;
			if (state->request.priority && !(random_draw_fraction(&g_random_seeds->deterministic_seed) < k_cry_during_speech_chance))
				goto finish;
			selection = killed_outright_or_has_body_damage ? _cry_body : _cry_shield;
		}
	}
	sound_tag_index = NONE;
	// Resolve the fallback before reserving the speaker.
	priority = was_killed ? k_death_cry_priority : k_injury_cry_priority;
	entry = unit_dialogue_get_fallback_entry(selection);
	if (entry != NONE && unit_dialogue_can_start(unit_index, entry, priority, NULL, &sound_tag_index))
	{
		s_unit_dialogue_request request;
		memset(&request, 0, sizeof(request));
		request.priority = priority;
		request.entry_index = entry;
		request.sound_tag_index = sound_tag_index;
		request.post_playback_delay_ticks = dialogue_seconds_to_ticks(k_dialogue_pause_seconds);
		request.record_index = NONE;
		request.context.rule_group_index = NONE;
		request.context.target_index = NONE;
		request.context.listener_event.message_type = _ai_message_none;
		unit_dialogue_start(unit_index, &request);
		result = true;
		// Start the cooldown only if the line was accepted.
		if (is_severe_flinch)
			state->severe_cry_ticks = dialogue_seconds_to_ticks(k_long_cry_pause_seconds);
		else
		{
			state->cry_pause_ticks = dialogue_seconds_to_ticks(k_cry_pause_seconds);
			state->cry_memory_ticks = dialogue_seconds_to_ticks(k_cry_memory_seconds);
			if (++state->cry_count == k_cry_count_limit)
				state->cry_pause_ticks = dialogue_seconds_to_ticks(k_long_cry_pause_seconds);
		}
	}
finish:
	return result;
}

// Replaces a living unit's spoken line with an already playing sound at priority 14,
// regardless of the current line's priority.
// The sound continues without a gesture or movement pause. Even on a dead unit,
// a matching sound tag updates the playback index and started flag.
// @retail 0x114710
void __stdcall unit_dialogue_adopt_sound(long unit_index, long sound_tag_index, long playing_sound_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_dialogue_state *dialogue_state = UNIT_DIALOGUE_STATE(unit);
	s_unit_dialogue_request request;
	memset(&request, 0, sizeof(request));
	request.priority = k_adopted_sound_priority;
	request.entry_index = NONE;
	request.sound_tag_index = sound_tag_index;
	request.post_playback_delay_ticks = dialogue_seconds_to_ticks(k_adopted_sound_pause_seconds);
	request.record_index = NONE;
	request.context.rule_group_index = NONE;
	request.context.target_index = NONE;
	request.context.listener_event.message_type = _ai_message_none;
	unit_dialogue_start(unit_index, &request);
	if (dialogue_state->request.sound_tag_index == sound_tag_index)
	{
		dialogue_state->playing_sound_index = playing_sound_index;
		dialogue_state->started = 1;
		vocalization_on_playback_start(NONE, unit_index, NONE, &dialogue_state->request.context);
	}
}

/* Declared here to keep the call out of line, which matches the original's code. */
__declspec(noinline) s_camera_observer_view *camera_observer_player_get_view_state(long local_player_index);

// Turns each available eye toward the requested point or, if the unit follows the player,
// toward the first active local player's camera. An explicit point takes precedence.
// node_mask, which may be null, holds a bit for each node to compute.
// @retail 0x1132f0
void unit_eyes_look_at_target(long unit_index, dword const *node_mask, long node_count, transform4x3f *nodes)
{
	/* Written this way to match the original's code. */
	(void)&node_mask;
	(void)&node_count;
	(void)&nodes;
	if (unit_eyes_can_look(unit_index))
	{
		// The animation view reads the tracking flag as a byte. The full unit supplies the target point.
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		point3f const *target_point;
		// The target flag is read from the second byte of the buttons to match the original's code.
		union
		{
			long input_buttons;
			char input_button_bytes[sizeof(long)];
		} input;
		input.input_buttons = unit->input_buttons;
		if ((input.input_button_bytes[1] & (char)k_unit_eye_target_high) != 0)
			target_point = &((s_unit_record *)unit)->eye_target_point.xyz;
		else
		{
			if (!(unit->eye_tracking_flags & k_unit_watch_player))
				return;
			long local_player_index = first_user_with_a_player();
			if (local_player_index == NONE)
				return;
			// The view is NULL without a loaded structure. Its first field is position, so the original
			// machine code leaves target_point null in that case. C++ does not guarantee this behavior.
			target_point = &camera_observer_player_get_view_state(local_player_index)->position;
		}
		if (target_point)
		{
			s_object_marker marker;
			if (object_find_markers(unit_index, _marker_head, &marker, 1, false) > 0)
			{
				char first_node_index = unit->first_eye_node_index;
				if (first_node_index >= 0 && first_node_index < node_count && (!node_mask || bit_vector_has_bit(node_mask, first_node_index)))
					node_matrix_turn_toward_point(&nodes[first_node_index], target_point, &marker.matrix);
				char second_node_index = unit->second_eye_node_index;
				if (second_node_index >= 0 && second_node_index < node_count && (!node_mask || bit_vector_has_bit(node_mask, second_node_index)))
					node_matrix_turn_toward_point(&nodes[second_node_index], target_point, &marker.matrix);
			}
		}
	}
}

// Advances speech and cry timers one tick. The first tick tries to start a pending sound.
// Calls the listener handler when the delay expires or the pause after the sound ends, whichever comes first.
// Moves the sound overlay weight toward zero by at most 0.1 per tick.
// @retail 0x114c60
void unit_dialogue_spoken_line_advance(long unit_index)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_dialogue_state *dialogue_state = UNIT_DIALOGUE_STATE(unit);
	// Forget one cry per interval. The timer runs once more after the last cry.
	// The casts to short in this function change no value.
	short cry_memory_ticks = dialogue_state->cry_memory_ticks;
	if ((short)cry_memory_ticks > 0)
	{
		cry_memory_ticks--;
		dialogue_state->cry_memory_ticks = (short)cry_memory_ticks;
		if (!(short)cry_memory_ticks)
		{
			short cry_count = dialogue_state->cry_count;
			if ((short)cry_count > 0)
			{
				dialogue_state->cry_count = (short)(cry_count - 1);
				dialogue_state->cry_memory_ticks = dialogue_seconds_to_ticks(k_cry_memory_seconds);
			}
		}
	}
	short severe_cry_ticks = dialogue_state->severe_cry_ticks;
	if ((short)severe_cry_ticks > 0)
		dialogue_state->severe_cry_ticks = (short)(severe_cry_ticks - 1);
	short cry_pause_ticks = dialogue_state->cry_pause_ticks;
	if ((short)cry_pause_ticks > 0)
		dialogue_state->cry_pause_ticks = (short)(cry_pause_ticks - 1);
	if (dialogue_state->request.priority > 0)
	{
		// Try playback once. The queue supplies a recording. For unqueued sounds with one pitch range, choose the
		// recording here.
		if (!dialogue_state->started)
		{
			long sound_tag_index = dialogue_state->request.sound_tag_index;
			if (sound_tag_index != NONE)
			{
				long playback_label = dialogue_state->playback_label;
				if (dialogue_state->request.record_index == NONE)
					sound_choose_permutation(sound_tag_index, &dialogue_state->request.permutation, NULL);
				s_sound_label_play sound;
				sound.tag_index = dialogue_state->request.sound_tag_index;
				sound.scale = 1.0f;
				sound.label = playback_label;
				// The sound request takes two bytes, the pitch range and the recording within it.
				sound.variant = &dialogue_state->request.permutation;
				dialogue_state->playing_sound_index = sound_play_on_marker(unit_index, _marker_head, &sound);
			}
			vocalization_on_playback_start(dialogue_state->request.record_index, unit_index, dialogue_state->request.entry_word,
				&dialogue_state->request.context);
			dialogue_state->started = true;
		}
		// The pause countdown starts one tick after the sound timer expires.
		short notification_ticks = dialogue_state->notification_ticks;
		if ((short)notification_ticks > 0)
			dialogue_state->notification_ticks = (short)(notification_ticks - 1);
		short sound_ticks = dialogue_state->sound_ticks;
		if ((short)sound_ticks > 0)
		{
			sound_ticks--;
			dialogue_state->sound_ticks = (short)sound_ticks;
			if (!(short)sound_ticks)
				dialogue_state->playing_sound_index = NONE;
		}
		else
		{
			if (!dialogue_state->sound_finished)
				dialogue_state->sound_finished = true;
			short pause_ticks = dialogue_state->pause_ticks;
			if ((short)pause_ticks > 0)
				dialogue_state->pause_ticks = (short)(pause_ticks - 1);
		}
	}
	// Pass the line's target and message to the listener handler once, even if AI is inactive or the line ends early.
	if (dialogue_state->request.priority > 0 && !dialogue_state->notification_ticks && !dialogue_state->listeners_notified)
	{
		vocalization_notify_listeners(dialogue_state->request.entry_index, dialogue_state->request.record_index, unit_index,
			(byte *)&dialogue_state->request.context);
		dialogue_state->listeners_notified = true;
	}
	if (dialogue_state->request.priority > 0 && !dialogue_state->sound_ticks && !dialogue_state->pause_ticks)
	{
		if (!dialogue_state->listeners_notified)
		{
			vocalization_notify_listeners(dialogue_state->request.entry_index, dialogue_state->request.record_index, unit_index,
				(byte *)&dialogue_state->request.context);
			dialogue_state->listeners_notified = true;
		}
		if (dialogue_state->request.record_index != NONE)
			vocalization_queue_remove_record(unit_index, dialogue_state->request.record_index);
		dialogue_state->request.priority = 0;
	}
	real weight_change = 0.0f - unit->default_overlay_weight;
	if (-k_sound_overlay_step > weight_change)
		weight_change = -k_sound_overlay_step;
	else if (weight_change > k_sound_overlay_step)
		weight_change = k_sound_overlay_step;
	unit->default_overlay_weight += weight_change;
}

long unit_animation_mode_from_stance(long unit_index, bool crouched, bool no_request);

// Counts updates across all units that skip the attempt to change the base animation.
// The low four bits must match the unit index's low four bits to enter the resource request branch.
long g_unit_animation_request_counter;

/* Returns true if the channel has a clip, whether or not it is playing. */
PRIVATE __forceinline bool unit_channel_has_animation(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

/* Returns true if the animation state has its frozen flag set. */
static inline bool animation_state_frozen(s_animation_state const *state)
{
	return (bool)(state->flags & k_animation_state_is_frozen_flag);
}

/* Returns true if playback is enabled and neither paused nor ended.
   Start delays and the last step count as running. */
static inline bool animation_channel_running(c_animation_channel const *channel)
{
	return (channel->flags & k_channel_plays_flag) && !(channel->status_flags & (k_channel_is_paused_flag | k_channel_has_ended_flag));
}

// Advances the unit's animations one tick, starts the requested or following ones and returns true while any is
// active. That is a running multi-frame base clip, an unfinished base after a change attempt, a running overlay
// or an active fade, lip animation or blend between 13 poses. The last three can count while frozen. An ending action
// can choose the next clip. The end of a grounded death can request deletion.
// @retail 0x111650
bool __stdcall unit_animation_advance_channels(long unit_index, long *animation_request)
{
	s_unit_header *header = &((s_unit_header *)g_object_headers->data)[unit_index & k_object_pool_index_mask];
	s_unit_record *unit_data = header->unit;
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit_data);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit_data);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit_data->definition_index);
	long next_mode = _string_id_current;
	long next_set = _string_id_current;
	bool must_replace_base = false;
	bool skip_interrupt_check = false;
	bool allow_idle = false;
	long change_flags = 0;
	bool is_running = unit_animation_layer_weights_advance(unit_index);
	// allow_idle lets a turn, opening, closing or squad spawn return to idle. It counts only with a set that is
	// neither zero nor NONE, such as _string_id_current.
	if (animation_request[k_animation_request_mode_word] != NONE && animation_request[k_animation_request_mode_word])
		next_mode = animation_request[k_animation_request_mode_word];
	if (animation_request[k_animation_request_set_word] != NONE && animation_request[k_animation_request_set_word])
	{
		next_set = animation_request[k_animation_request_set_word];
		allow_idle = ((bool *)animation_request)[k_animation_allow_idle_byte];
	}
	// Only unattached units adjust the request here for their pose and stance.
	if (unit_data->parent_index == NONE)
	{
		if (state->current_mode == _animation_mode_menu_preview)
			next_mode = _animation_mode_menu_preview;
		else if (TEST_FIELD_BIT(unit_data->body_depleted))
			next_mode = _animation_mode_default;
		else
		{
			s_unit_record *acting_unit = UNIT_RECORD_AT(unit_index);
			if (UNIT_ACTIONS_GET(acting_unit)->pose_mode)
				next_set = _string_id_current;
			else
			{
				if (next_mode == _string_id_current)
					next_mode = unit_animation_mode_from_stance(unit_index, ((bool *)animation_request)[k_animation_crouched_byte], false);
				if (unit_data->death_delay_ticks > 0)
					next_mode = _unit_mode_skip_idle_turn;
				if (control->next_mode != NONE)
					next_mode = control->next_mode;
			}
		}
	}
	if (unit_channel_has_animation(&state->channels[_animation_channel_base]))
	{
		// Deliver base events before deciding whether this set can repeat. A shift turns the size of the pose in bytes
		// into its number of nodes.
		s_object_common_datum *posed_unit = UNIT_RECORD_AT(unit_index);
		state->update(object_play_animation_event, unit_index,
			(unsigned long)(long)posed_unit->orientations_size >> k_orientation_size_shift,
			(s_blend_orientation *)((byte *)posed_unit + posed_unit->previous_orientations_offset),
			(s_blend_orientation *)((byte *)posed_unit + posed_unit->orientations_offset));
		long playing_mode = state->current_mode;
		long playing_set = state->current_set;
		word active_flags = state->channels[_animation_channel_base].triggered_events;
		if (active_flags)
			unit_action_on_animation_event(unit_index, playing_set, active_flags, (word)state->channels[_animation_channel_base].remaining_events);
		if (!(state->flags & k_animation_state_is_frozen_flag) && animation_channel_running(&state->channels[_animation_channel_base]) &&
			state->channels[_animation_channel_base].animation_channel_get_clip()->frame_count > 1)
		{
			is_running = true;
			if (state->channels[_animation_channel_base].status_flags & k_channel_is_at_end_mask)
			{
				// Looping scripts keep running. A script that holds its last pose freezes the state.
				// The flags are cast to long wherever this function sets them, which matches the original's code.
				long channel_flags = state->channels[_animation_channel_base].flags;
				if ((channel_flags & k_channel_scripted) && (channel_flags & k_channel_loops_flag))
					must_replace_base = false;
				else if ((channel_flags & k_channel_scripted) && !(control->flags & k_unit_releases_on_end_flag))
				{
					state->flags |= (long)k_animation_state_is_frozen_flag;
					must_replace_base = false;
				}
				else
				{
					// An action can choose its own successor without another interrupt check.
					long following_mode = _string_id_current;
					long following_set = _string_id_current;
					unit_action_on_animation_end(unit_index, playing_set, &following_mode, &following_set);
					if (following_mode != _string_id_current || following_set != _string_id_current)
					{
						next_mode = following_mode;
						next_set = following_set;
						skip_interrupt_check = true;
					}
					switch (playing_set)
					{
					case _animation_move_up:
					case _animation_move_down:
						// Move the biped by the pelvis displacement since frame zero if either requested name differs
						// from the playing name. This compares _string_id_current as written. Otherwise save the move
						// for the next tracking update. This applies only while an animation drives its physics.
						if (unit_data->object_type == _object_kind_biped &&
							!object_is_settling_after_creation(unit_index))
						{
							long pelvis_node = ((s_biped_definition *)TAG_BYTES(UNIT_ANIMATION_OBJECT(unit_index)->definition_index))->biped.pelvis_node_index;
							if (pelvis_node != NONE)
							{
								s_animation_data channel_data;
								c_animation_channel_data_get(&state->channels[_animation_channel_base], &channel_data);
								vector3f offset;
								if (channel_data.has_animated_position((short)pelvis_node))
								{
									// The clip stores animated positions only for nodes whose bits are set.
									long position_index = bit_vector_count_bits(
										(dword *)channel_data.get_animated_position_flags(), pelvis_node + 1) - 1;
									transform4x3f world_transform;
									object_compute_world_transform(unit_index, &world_transform);
									point3f animated_position;
									c_animation_channel_node_position_get(&state->channels[_animation_channel_base],
										&animated_position, 0.0f, (short)position_index);
									transform4x3f_apply_point(&world_transform, &animated_position, &animated_position);
									transform4x3f *pelvis_transform = object_node_transform(unit_index, (short)pelvis_node);
									vector3d_from_points3d(&animated_position, &pelvis_transform->position, &offset);
								}
								else
									offset = *g_real_math_zero_vector3d;
								biped_apply_animation_offset(unit_index, &offset, next_set != playing_set || next_mode != playing_mode);
								must_replace_base = next_set != playing_set;
							}
						}
						break;
					// Pause enabled clips on all three channels when opening or closing ends.
					case _animation_open:
					case _animation_close:
						if (unit_channel_has_animation(&state->channels[_animation_channel_transition]) &&
							(state->channels[_animation_channel_transition].flags & k_channel_plays_flag))
							state->channels[_animation_channel_transition].status_flags |= (long)k_channel_is_paused_flag;
						if (unit_channel_has_animation(&state->channels[_animation_channel_base]) &&
							(state->channels[_animation_channel_base].flags & k_channel_plays_flag))
							state->channels[_animation_channel_base].status_flags |= (long)k_channel_is_paused_flag;
						if (unit_channel_has_animation(&state->channels[_animation_channel_slow_movement]) &&
							(state->channels[_animation_channel_slow_movement].flags & k_channel_plays_flag))
							state->channels[_animation_channel_slow_movement].status_flags |= (long)k_channel_is_paused_flag;
						break;
					case _animation_landing_0:
					case _animation_landing_1:
					case _animation_landing_attack:
						if (unit_data->object_type == _object_kind_biped)
						{
							biped_clear_landing(unit_index);
							must_replace_base = true;
						}
						break;
					case _animation_scripted:
						unit_end_scripted_animation(unit_index, next_mode);
						skip_interrupt_check = true;
						break;
					case _animation_death_airborne:
						must_replace_base = false;
						break;
					case _animation_death_grounded:
						{
							// Never remove a replicated client copy. Keep the last death pose if the body stays.
							// A body whose base has changed to the airborne death must come to rest first.
							bool should_destroy = false;
							if ((bool)((definition->flags >> _unit_destroy_on_death_bit) & 1))
							{
								if (unit_animation_get_name(unit_index) != _animation_death_airborne ||
									(unit_data->motion_state_flags & k_motion_at_rest))
									should_destroy = true;
							}
							if (!simulation_object_is_client_copy(unit_index) && should_destroy)
								damage_destroy_object(unit_index);
							else
							{
								control->flags |= (long)(1 << _unit_death_pose_bit);
								state->flags |= (long)k_animation_state_is_frozen_flag;
							}
						}
						break;
					}
					if (!unit_animation_state_can_repeat(unit_index))
					{
						must_replace_base = true;
						if (next_set == _string_id_current)
							next_set = _animation_idle;
					}
					// A boarding seat with a target can accept idle without a matching clip.
					long ridden_index = unit_data->parent_index;
					if (ridden_index != NONE && unit_animation_is_seat_entry(unit_index))
					{
						s_unit_definition *ridden_definition = (s_unit_definition *)TAG_BYTES(UNIT_ANIMATION_OBJECT(ridden_index)->definition_index);
						s_unit_seat_definition *seat = (s_unit_seat_definition *)ridden_definition->unit.seats.address +
							unit_data->parent_seat_index;
						if ((bool)((seat->flag_bits >> _seat_boarding_bit) & 1) && seat->boarding_target_seat != NONE)
						{
							change_flags = k_animation_set_accepts_names_flag;
							next_mode = _string_id_current;
							next_set = _animation_idle;
						}
					}
				}
			}
		}
	}
	// A missing base or the end of a nonrepeatable set forces an attempt to change the base
	// even without a new request. The attempt can fail or leave the base unchanged.
	bool has_base_animation = unit_channel_has_animation(&state->channels[_animation_channel_base]);
	bool is_change_requested = false;
	bool is_change_forced = false;
	if (next_mode != state->current_mode && next_mode != _string_id_current)
		is_change_requested = true;
	if (next_set != state->current_set && next_set != _string_id_current)
		is_change_requested = true;
	if (must_replace_base || !has_base_animation)
		is_change_forced = true;
	if ((is_change_requested && (skip_interrupt_check || unit_animation_can_change_to(unit_index, next_set, allow_idle))) ||
		is_change_forced)
	{
		if (!unit_animation_base_change(unit_index, next_mode, _string_id_current, _string_id_current, next_set, 0.0f, false,
			change_flags | k_animation_set_may_wait_flag | k_animation_set_is_unused_flag))
		{
			if (((next_set == _string_id_current && state->current_set == _animation_idle) || next_set == _animation_idle) &&
				!(state->transition_flags & k_transition_waits_for_event_flag))
				state->channels_clear();
		}
		if (state->graph_tag_index != NONE && unit_channel_has_animation(&state->channels[_animation_channel_base]) &&
			!unit_animation_state_finished(state))
			is_running = true;
	}
	// Spread requests across sixteen phases. Frozen units still request weapon animations.
	else if (!((++g_unit_animation_request_counter ^ unit_index) & k_animation_request_phase_mask))
	{
		if (state->graph_tag_index != NONE && !(state->flags & k_animation_state_is_frozen_flag))
			state->resources_request(state->current_mode, state->current_weapon_class, state->current_weapon_type, true, true);
		for (long slot_index = 0; slot_index < k_unit_weapon_slot_count; slot_index++)
		{
			long weapon_index = unit_data->weapon_object_indices[slot_index];
			if (weapon_index != NONE)
				weapon_request_animations(weapon_index, unit_index);
		}
	}
	if (!animation_state_frozen(state))
	{
		// Try to restore the default overlay when the hit reaction ends.
		c_animation_channel *flinch_channel = &control->flinch_channel;
		if (unit_channel_has_animation(flinch_channel))
		{
			state->channel_update(flinch_channel, object_play_animation_event, unit_index);
			if ((flinch_channel->status_flags & k_channel_is_at_end_mask) && TEST_FIELD_BIT(control->is_playing_hit_reaction))
			{
				flinch_channel->clear();
				control->is_playing_hit_reaction = false;
				unit_animation_start_default_overlay(unit_index);
			}
			if (unit_channel_has_animation(flinch_channel) && animation_channel_running(flinch_channel))
				is_running = true;
		}
	}
	if (!animation_state_frozen(state))
	{
		// When the first action overlay is about to end, ends or repeats, end its script if it has one
		// and call the action-end handler. A looping script skips both steps. The handler can request another cycle.
		c_animation_channel *first_overlay = &control->action_channel;
		if (unit_channel_has_animation(first_overlay))
		{
			state->channel_update(first_overlay, object_play_animation_event, unit_index);
			long first_name = first_overlay->set_id;
			word active_flags = first_overlay->triggered_events;
			if (active_flags)
				unit_action_on_animation_event(unit_index, first_name, active_flags, (word)first_overlay->remaining_events);
			if (first_overlay->status_flags & (k_channel_is_at_end_mask | k_channel_has_looped_flag))
			{
				long channel_flags = first_overlay->flags;
				if (!((channel_flags & k_channel_scripted) && (channel_flags & k_channel_loops_flag)))
				{
					if ((bool)((first_overlay->flags >> _channel_scripted_bit) & 1))
						unit_end_scripted_animation(unit_index, state->current_mode);
					unit_action_on_animation_end(unit_index, first_name, NULL, NULL);
					if (first_overlay->set_id == first_name && !unit_animation_keeps_overlays_at_end(unit_index))
					{
						first_overlay->clear();
						if (unit_data->object_type != _object_kind_vehicle)
							object_blend_node_orientations(unit_index, k_action_blend_seconds);
					}
				}
			}
			if (unit_channel_has_animation(first_overlay) && animation_channel_running(first_overlay))
				is_running = true;
		}
	}
	if (!animation_state_frozen(state))
	{
		// The offhand has its own events and, except on vehicles, a faster blend out.
		c_animation_channel *second_overlay = &control->secondary_action_channel;
		if (unit_channel_has_animation(second_overlay))
		{
			state->channel_update(second_overlay, object_play_animation_event, unit_index);
			long second_name = second_overlay->set_id;
			word active_flags = second_overlay->triggered_events;
			if (active_flags)
				unit_action_on_animation_event(unit_index, second_name, active_flags, (word)second_overlay->remaining_events);
			if (second_overlay->status_flags & (k_channel_is_at_end_mask | k_channel_has_looped_flag))
			{
				unit_action_on_animation_end(unit_index, second_name, NULL, NULL);
				// The first overlay also decides whether to keep the second one.
				if (second_overlay->set_id == second_name && !unit_animation_keeps_overlays_at_end(unit_index))
				{
					second_overlay->clear();
					if (unit_data->object_type != _object_kind_vehicle)
						object_blend_node_orientations(unit_index, k_animation_half_blend_seconds);
				}
			}
			if (unit_channel_has_animation(second_overlay) && animation_channel_running(second_overlay))
				is_running = true;
		}
	}
	is_running |= unit_animation_periodic_layer_update(unit_index);
	is_running |= unit_animation_channel_blend_update(unit_index);
	return is_running;
}

// What each reaction of damage_report.h plays: an entry of g_unit_animation_hit_reaction_table, a set and a mode
// for the base animation. NONE leaves one out. Without an entry the base set can still change.
// The eight reactions in order: none, soft flinch, hard flinch, grounded death, 4 (without a name there),
// airborne death, strong death and death over threshold.
const long g_unit_hit_animation_index_table[k_unit_hit_reaction_count] =
{
	NONE, 0, 1, 2,
	2, NONE, NONE, 3
};
const long g_unit_hit_animation_set_table[k_unit_hit_reaction_count] =
{
	NONE, NONE, _animation_hard_flinch, _animation_death_grounded,
	_animation_death_grounded, _animation_death_airborne, _animation_death_grounded, _animation_death_grounded
};
const long g_unit_hit_animation_mode_table[k_unit_hit_reaction_count] =
{
	NONE, NONE, NONE, _animation_mode_default,
	_animation_mode_default, _animation_mode_default, _animation_mode_default, _animation_mode_default
};

// The sets whose clips are chosen by hit side and variant. g_unit_hit_animation_index_table picks one for a reaction.
// If a clip is missing, the lookup falls back to another variant, then to another side.
const long g_unit_animation_hit_reaction_table[k_indexed_hit_set_count] =
{
	_animation_soft_flinch, _animation_hard_flinch, _animation_indexed_death, _animation_indexed_death_over_threshold
};

/* Returns the channel's position in the clip in seconds at 30 frames per second.
   A paused or ended clip keeps its position. A channel without a clip gives zero. */
static inline real channel_position_seconds(c_animation_channel const *channel)
{
	real elapsed = 0.0f;

	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
		elapsed = channel->frame_position * (1.0f / k_animation_frames_per_second);
	return elapsed;
}

// Plays the flinch or death animation for a hit. Returns true if an indexed clip starts or the unit accepts
// the base set, which can suffice even if no clip starts. An indexed animation has clips for
// different sides of a hit and their variants. The lookup can report the side and variant
// even if playback fails. Only a successful indexed start sets played_indexed_animation to true.
// A light flinch or a death that falls back to the flinch channel returns false if the reaction
// there has not passed the light flinch interrupt time.
// @retail 0x10ff40
bool unit_animation_play_hit_reaction(long unit_index, long type, short side, short variant,
	bool *played_indexed_animation, short *side_out, short *variant_out)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_unit_definition *definition = (s_unit_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	*played_indexed_animation = false;
	long set = g_unit_hit_animation_set_table[type];
	long mode = g_unit_hit_animation_mode_table[type];
	long lookup = g_unit_hit_animation_index_table[type];
	bool force_overlay = false;
	bool result = false;
	long indexed_set = NONE;
	if (lookup != NONE)
		indexed_set = g_unit_animation_hit_reaction_table[lookup];
	c_animation_channel *overlay;
	if (set != NONE)
	{
		overlay = NULL;
		// Death and a hard flinch replacing one past its interrupt time bypass the seat, pose, airborne and set checks.
		if (type < _unit_death_grounded &&
			(state->current_set != _animation_hard_flinch || !(channel_position_seconds(&state->channels[_animation_channel_base]) >
				definition->unit.hard_ping_interrupt_time)))
		{
			if (!unit_animation_can_change_to(unit_index, set, true) || unit_get_seat_definition(unit_index))
				force_overlay = true;
			else
			{
				if (unit_action_get_pose_mode(unit_index).value != _unit_pose_none ||
					(((s_object_header_datum *)g_object_headers->data)[unit_index & k_object_pool_index_mask].type == _object_kind_biped &&
						biped_is_airborne(unit_index)))
					force_overlay = true;
			}
		}
		if (indexed_set != NONE)
		{
			// Try the directional hit on a copy before committing to a new base set.
			// The copy lies in plain bytes, so that no constructor fills it first.
			byte channel_storage[sizeof(c_animation_channel)];
			c_animation_channel *channel = (c_animation_channel *)channel_storage;
			channel->copy_from(&state->channels[_animation_channel_base]);
			if (!state->channel_play_indexed(channel, indexed_set, side, variant, 0, 0))
				force_overlay = true;
		}
		// Only hard flinches and over-threshold deaths have a fallback on the flinch channel.
		if (force_overlay)
		{
			if (indexed_set == _animation_hard_flinch)
			{
				indexed_set = _animation_soft_flinch;
				set = NONE;
			}
			else if (indexed_set == _animation_indexed_death_over_threshold)
			{
				indexed_set = _animation_indexed_death;
				set = NONE;
			}
			else
				goto done;
		}
	}
	if (set == NONE)
	{
		overlay = &control->flinch_channel;
		if (TEST_FIELD_BIT(control->is_playing_hit_reaction) && overlay->graph_tag_index != NONE &&
			overlay->animation_id.index != NONE &&
			definition->unit.soft_ping_interrupt_time >= overlay->frame_position * (1.0f / k_animation_frames_per_second))
			goto done;
	}
	// Seated units request their current mode, or the default if none is set.
	long selected_set = set;
	if (selected_set != NONE)
	{
		long selected_mode = _string_id_current;
		long play_flags = k_animation_set_tries_default_set_flag;
		if (indexed_set != NONE)
			play_flags = k_animation_set_tries_default_set_flag | k_animation_set_accepts_names_flag |
				k_animation_set_only_looks_up_flag;
		if ((unit->parent_index == NONE || unit->parent_seat_index == NONE) && mode != NONE)
			selected_mode = mode;
		result = unit_animation_base_change(unit_index, selected_mode, _string_id_current, _string_id_current, selected_set,
			0.0f, false, play_flags);
	}
	if (indexed_set != NONE)
	{
		// Report the actual side and variant selected by the graph.
		bool animated;
		if (overlay)
		{
			animated = state->channel_play_indexed(overlay, indexed_set, side, variant, side_out, variant_out);
			if (animated)
				control->is_playing_hit_reaction = true;
		}
		else
			animated = state->play_indexed(indexed_set, side, variant, side_out, variant_out);
		if (animated)
		{
			*played_indexed_animation = result = true;
			goto done;
		}
	}
done:
	return result;
}

// _unit_eyes_follow_player_bit of s_unit_record::state_flags, which unit_eyes_can_look reads as k_unit_watch_player.
enum
{
	k_unit_eyes_follow_player_flag = 1 << _unit_eyes_follow_player_bit
};

// Sets whether the unit's eyes follow the first active local player's camera.
// Following the player requires both eyes. An explicit target takes precedence and needs only one.
// @retail 0x1130a0
void unit_eyes_set_follow_player(long unit_index, bool follow_player)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	if (follow_player && (unit->first_eye_node_index == NONE || unit->second_eye_node_index == NONE))
		follow_player = false;
	dword *flags = &unit->state_flags;
	follow_player ? (*flags |= k_unit_eyes_follow_player_flag) : (*flags &= ~k_unit_eyes_follow_player_flag);
}
