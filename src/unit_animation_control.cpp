// @flags /O2 /arch:SSE /Gr
/* What a unit's body does beyond its physics: starts and ends its base animation and the overlays for its
   actions, weapons and flinches, moves them on each tick, and lays aiming, looking and the grip of its hands
   over the pose. Also the lines that a unit speaks. Modes, weapon classes and types and sets are string ids
   (s_animation_names in animation_state.h); 0x7000101 keeps the present one. */

#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "unit_dialogue_state.h"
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

struct s_unit_animation_object
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0x10a - 0x18];
	word flag0 : 1;
	word flag1 : 1;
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
	long player_index;
	byte unknown140[8];
	dword input_bits;
	byte unknown14c[0x1f6 - 0x14c];
	char first_eye_node_index;
	char second_eye_node_index;
	byte unknown1f8[0x33e - 0x1f8];
	short control_offset;
};

struct s_unit_animation_object_header
{
	byte unknown00[8];
	s_unit_animation_object *object;
};

/* The fade of one layer over the base animation, which src/animation_blend_counter.cpp runs. The control has
   five: 0 the grip of the hands on the weapon, 1 the hold on the object the unit rides, 2 the change from the
   first aiming pose to the second, 3 looking, 4 aiming. flags: 1 fades in, 2 finished. */
struct s_unit_animation_slot
{
	byte elapsed_ticks;
	byte count;
	byte curve_type;
	byte flags;
};

/* The animation control of a unit.
   flags, besides the named ones: bit 2 the unit stays at the end of its death animation, bit 4 a scripted
   animation plays, bits 5 and 6 the limits of the aiming and the look angles are valid.
   weapon_class and weapon_type are set while the unit has two weapons: the class of the first one before
   that, and the type of the second one.
   action_channel plays the overlays of the unit's actions, secondary_action_channel those of the weapon in its other hand,
   and flinch_channel flinches or else the default overlay. raised_aim_animation is the first aiming pose. */
struct s_unit_animation_control
{
	union
	{
		word flags;
		struct
		{
			word flag0 : 1;
			word overlay : 1;
			word : 5;
			word is_playing_hit_reaction : 1;
			word releases_on_end : 1;
			word : 7;
		};
	};
	byte countdown;
	byte stance_request_delay;
	long aim_angle_limits[4];
	long look_angle_limits[4];
	byte unknown24[0x28 - 0x24];
	long attached_object_index;
	byte unknown2c[0x34 - 0x2c];
	c_animation_in_graph periodic_animation;
	byte unknown38[0x7c - 0x38];
	short first_eye_node_index;
	short second_eye_node_index;
	s_unit_animation_slot slots[5];
	long weapon_class;
	long weapon_type;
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
	c_animation_in_graph overlays[3];
};

/* the definition of a unit and that of its model, which lead to the render model and the animation graph */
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

#define UNIT_ANIMATION_OBJECT(index) (((s_unit_animation_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define UNIT_ANIMATION_STATE(unit) ((s_animation_state *)((byte *)(unit) + (unit)->animation_state_offset))
#define UNIT_ANIMATION_CONTROL(unit) ((s_unit_animation_control *)((byte *)(unit) + (unit)->control_offset))
#define TAG_BYTES(index) (g_tag_instances[(index) & 0xffff].bytes)
#define GRAPH_GET(index) ((s_graph_tag *)TAG_BYTES(index))

bool g_unit_player_animation_transitions_enabled;
bool g_unit_eye_tracking_enabled = true;

// Seat entry and the listed sets cannot repeat. Without a requested next set the unit returns to rest.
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
		case _animation_exit: case 0x400076c: case 0x400076d:
		case _animation_melee: case _animation_draw: case _animation_board:
		case 0x5000768: case 0x5000769: case 0x500076a: case 0x500076b:
		case 0x600005f: case _animation_hard_flinch: case _animation_enter_vertical: case _animation_exit_vertical: case _animation_plant_weapon:
		case 0x700000d: case _animation_flinch: case _animation_takeoff: case 0x700076e:
		case _animation_eject: case _animation_squad_spawn: case 0x800076f:
		case 0x900000e: case 0x9000011: case 0x9000012: case _animation_landing_0: case _animation_landing_1:
		case 0xa00000f: case 0xa000010: case 0xa000013: case 0xa00002d: case _animation_prepare_jump:
		case _animation_melee_rising: case _animation_smash_ahead_or_left: case _animation_melee_variant_1: case 0xa000767:
		case 0xb00002e: case _animation_smash_right: case _animation_lunge_strike:
		case _animation_melee_first: case _animation_melee_second: case _animation_melee_third: case _animation_melee_flurry: case _animation_melee_variant_3:
		case _animation_throw_grenade: case 0xd00002b: case 0xd00022c:
		case 0xe00002a: case _animation_melee_airborne: case _animation_revival_end_alternate: case 0xe0000c2: case 0xe0000c3: case _animation_melee_variant_2:
		case _animation_revival_release: case _animation_throw_grenade_alternate: case _animation_melee_after_first: case _animation_melee_after_second: case _animation_airborne_lunge_strike:
			result = false;
		}
	}
	return result;
}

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

// Returns the length of a spoken line in ticks. A line without a sound takes half a second with priority 12
// (type) and 1.5 seconds with any other.
// @retail 0x1145f0
short dialogue_sound_get_duration_ticks(long definition_index, s_sound_permutation_choice const *reference, short type)
{
	if (definition_index != NONE)
		return dialogue_seconds_to_ticks(sound_permutation_choice_duration(definition_index, reference));
	if (type == 12)
		return dialogue_seconds_to_ticks(0.5f);
	return dialogue_seconds_to_ticks(1.5f);
}

// Tells whether an animated unit has an eye node and something for its eyes to look at: a point of its own
// (bit 15 of its input) or the local player.
// @retail 0x113260
bool unit_eyes_can_look(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	bool result = false;
	if (!(bool)((definition->flags >> 11) & 1) && state->graph_tag_index != NONE &&
		state->channels[0].graph_tag_index != NONE && state->channels[0].animation_id.index != NONE &&
		g_unit_eye_tracking_enabled && ((unit->input_bits & 0x8000) || (unit->eye_tracking_flags & 1)) &&
		(unit->first_eye_node_index != NONE || unit->second_eye_node_index != NONE))
		result = true;
	return result;
}

// Moves the root of a unit into the frame of the object that its scripted animation is attached to, if any.
// @retail 0x112dc0
void __stdcall unit_adjust_root_matrix(long unit_index, transform4x3f *matrix)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (control->attached_object_index != NONE && object_try_get(control->attached_object_index, (dword)NONE))
	{
		s_unit_animation_object *parent = UNIT_ANIMATION_OBJECT(control->attached_object_index);
		transform4x3f *nodes = (transform4x3f *)((byte *)parent + parent->node_matrices_offset);
		matrix4x3_concatenate(nodes, matrix, matrix);
	}
}

/* The same as matrix4x3_unapply_point. Written this way to match the original's code. */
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

PRIVATE __forceinline real eye_limit_degrees_to_radians(real degrees)
{
	return degrees * 0.017453292f;
}

/* Turns a node toward a target point, at most 30 degrees sideways and 15 up or down from the orientation. */
// @retail 0x112e20
void node_matrix_turn_toward_point(transform4x3f *matrix, point3f const *target, transform4x3f const *orientation)
{
	static real yaw_limit = eye_limit_degrees_to_radians(30.0f);
	static real pitch_limit = eye_limit_degrees_to_radians(15.0f);
	real scale = matrix->scale;
	transform4x3f frame;
	matrix4x3_from_position_and_axes(&frame, &matrix->position, &orientation->forward, &orientation->up);
	vector3f direction;
	transform_point_to_local_space(&frame, target, (point3f *)&direction);
	particle_direction_normalize(&direction);
	s_view_angles angles;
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

/* the same as c_animation_channel::clear, written out to match the original's code */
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

// Tells whether the action overlay is one of four that stay on their last frame when they end.
// @retail 0x110fc0
bool unit_animation_overlay_holds_end(long unit_index)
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

/* pairs of sets whose animations are mirror images of each other */
const long g_unit_animation_mirror_table[4][2] =
{
	{ _animation_move_forward, _animation_move_back },
	{ _animation_move_back, _animation_move_forward },
	{ _animation_move_left, _animation_move_right },
	{ _animation_move_right, _animation_move_left },
};

void unit_animation_channel_blend_reset(long object_index);
void unit_animation_periodic_layer_reset(long object_index);

// Tells whether both the base animation and the action overlay allow a layer: 2 the hold on the object the
// unit rides, 3 the grip on the weapon, 4 aiming, 5 looking. The bit of that number in the flags of an
// animation (at 0x18) switches the layer off.
// @retail 0x111590
bool unit_animation_allows_layer(long unit_index, long bit)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = true;
	if (state->channels[0].animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(state->channels[0].graph_tag_index);
		s_animation *animation = animation_graph_resolve_and_request(graph, state->channels[0].animation_id);
		if (animation && ((1 << bit) & *(word *)((byte *)animation + 0x18)))
			result = false;
	}
	if (control->action_channel.animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(control->action_channel.graph_tag_index);
		s_animation *animation = animation_graph_resolve_and_request(graph, control->action_channel.animation_id);
		if (animation && ((1 << bit) & *(word *)((byte *)animation + 0x18)))
			return false;
	}
	return result;
}

// Bends the unit's limbs so that its markers meet the paired markers of another object, by a weight from 0
// to 1. With alternate the pairs are those for the unit's mode and weapon class, else those for the mode
// alone. A node is moved for the first marker only.
// @retail 0x113980
void __stdcall unit_animation_pull_limbs_to_object(long object_index, long target_index, bool alternate, real weight,
	s_animation_state *state, s_graph_pair_iterator *iterator, long node_count, transform4x3f *nodes)
{
	if (object_index != NONE && target_index != NONE && weight > 0.0f)
	{
		s_graph_tag *graph;
		if (state->node_count() != 0)
		{
			s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(object_index);
			s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
			byte *model = TAG_BYTES(definition->model_tag_index);
			s_object_marker marker;
			s_object_marker target;
			dword visited[8];
			bit_vector_fill(visited, state->node_count(), 0);
			for (;;)
			{
				bool found;
				if (alternate)
					found = state->pairs_iterate(iterator);
				else
				{
					graph = state->graph_get();
					iterator->mode = state->active_stance;
					iterator->weapon_class = state->current_weapon_class;
					found = animation_graph_next_mode_pair(graph, iterator);
				}
				if (!found)
					break;
				long target_name = iterator->b;
				if (target_name != NONE && target_name && iterator->a != NONE && iterator->a)
				{
					if (object_find_markers(object_index, iterator->a, &marker, 1, false))
					{
						if (!bit_vector_test(visited, marker.node_index))
						{
							target_name = iterator->b;
							if (object_find_markers(target_index, target_name, &target, 1, false))
							{
								render_model_reach_marker_target(*(long *)(model + 4), marker.node_index, nodes, &marker.node_matrix,
									&target.matrix, weight, node_count);
								bit_vector_set(visited, marker.node_index, true);
							}
						}
					}
				}
			}
		}
	}
}

bool unit_animation_state_finished(s_animation_state *state);
long unit_animation_get_event_phase(long object_index, bool first);

// Tells whether the unit has a base animation that is neither frozen nor finished.
// @retail 0x113e40
bool unit_animation_base_is_unfinished(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	return state && state->graph_tag_index != NONE && state->channels[0].graph_tag_index != NONE &&
		state->channels[0].animation_id.index != NONE && !(state->flags & 1) && !unit_animation_state_finished(state);
}

// Tells whether an action overlay or the base animation of the unit has the given name.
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
		long second, first;
		if (unit_animation_get_current_names(unit_index, &first, &second))
		{
			if (second == name)
				result = true;
		}
	}
	return result;
}

// Tells whether the animation of a vehicle leaves its gun to the gunner. While the vehicle opens (0x700005c)
// that is before the primary event of the animation, while it closes (0x700005d) from that event on.
// @retail 0x1143d0
bool unit_animation_allows_gunner(long unit_index)
{
	bool result = true;
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		s_animation_state *state = UNIT_ANIMATION_STATE(unit);
		long name = state->current_set;
		if (state->channels[0].graph_tag_index != NONE && state->channels[0].animation_id.index != NONE &&
			!(state->channels[0].status_flags & 0xa))
		{
			if (name == _animation_open)
			{
				if (unit_animation_get_event_phase(unit_index, true) != 2)
					result = false;
			}
			else if (name == _animation_close)
			{
				if (unit_animation_get_event_phase(unit_index, true) != 1)
					result = false;
			}
		}
	}
	return result;
}

// Advances the five layer fades by one tick. A fade counts as active on its last tick.
// @retail 0x113910
bool unit_animation_layer_weights_advance(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = animation_blend_counter_advance((s_blend_counter *)&control->slots[0]);
	result |= animation_blend_counter_advance((s_blend_counter *)&control->slots[1]);
	result |= animation_blend_counter_advance((s_blend_counter *)&control->slots[2]);
	result |= animation_blend_counter_advance((s_blend_counter *)&control->slots[3]);
	result |= animation_blend_counter_advance((s_blend_counter *)&control->slots[4]);
	return result;
}

// Starts to fade from the second aiming pose to the first, in which an actor may fire, over a time in
// seconds.
// @retail 0x113d20
void unit_animation_raise_weapon(long unit_index, real seconds)
{
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		animation_blend_counter_set((s_blend_counter *)&UNIT_ANIMATION_CONTROL(unit)->slots[2], false, seconds);
	}
}

// Starts to fade from the first aiming pose to the second, in which an actor does not fire.
// @retail 0x113d60
void unit_animation_lower_weapon(long unit_index, real seconds)
{
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		animation_blend_counter_set((s_blend_counter *)&UNIT_ANIMATION_CONTROL(unit)->slots[2], true, seconds);
	}
}

/* whether the last fade of the slot went in the given direction; it may be over */
PRIVATE __forceinline bool animation_slot_running(s_unit_animation_slot const *slot, bool up)
{
	return slot->count && (slot->flags & 1) == up;
}

// Tells whether the unit is fully in its first aiming pose, in which an actor may fire.
// @retail 0x113da0
long unit_animation_is_weapon_raised(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (!control->slots[2].count ||
		(animation_slot_running(&control->slots[2], false) && (control->slots[2].flags & 2)))
		return 1;
	return 0;
}

// Tells whether the unit is fully in its second aiming pose, in which an actor does not fire.
// @retail 0x113df0
long unit_animation_is_weapon_lowered(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	if (animation_slot_running(&control->slots[2], true) && (control->slots[2].flags & 2))
		return 1;
	return 0;
}

/* the set that mirrors the given one, or NONE */
static __forceinline long mirrored_name_get(long name)
{
	for (long i = 0; i < 4; i++)
	{
		if (name == g_unit_animation_mirror_table[i][0])
			return g_unit_animation_mirror_table[i][1];
	}
	return NONE;
}

static inline bool name_is_mirrored(long name)
{
	return name == _animation_move_forward || name == _animation_move_back || name == _animation_move_left || name == _animation_move_right;
}

static inline void quad_clear(long *quad)
{
	quad[0] = 0;
	quad[1] = 0;
	quad[2] = 0;
	quad[3] = 0;
}

static inline bool channel_refresh_if_valid(s_animation_state *state, c_animation_channel *channel, long weapon_class,
	long weapon_type)
{
	bool result = false;

	if (state->graph_tag_index != NONE)
		result = state->channel_refresh(channel, weapon_class, weapon_type);
	return result;
}

static inline void slot_reset(s_unit_animation_slot *slot, byte value)
{
	slot->elapsed_ticks = 0;
	slot->count = 0;
	slot->curve_type = value;
	slot->flags = 0;
}

PRIVATE __forceinline void unit_animation_fade_clear(s_unit_animation_slot *slot)
{
	slot->count = 0;
	slot->elapsed_ticks = 0;
	slot->flags = 0;
}

// Clears the five layer fades of the unit and sets the curve of each: 2, the smoother one, for the change of
// the aiming pose, 1 for the others.
// @retail 0x113870
void unit_animation_fades_reset(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	unit_animation_fade_clear(&control->slots[0]);
	unit_animation_fade_clear(&control->slots[1]);
	unit_animation_fade_clear(&control->slots[2]);
	unit_animation_fade_clear(&control->slots[3]);
	unit_animation_fade_clear(&control->slots[4]);
	control->slots[0].curve_type = 1;
	control->slots[1].curve_type = 1;
	control->slots[2].curve_type = 2;
	control->slots[3].curve_type = 1;
	control->slots[4].curve_type = 1;
}

#include "channel_start_out_of_line.h"

// Starts the default overlay (0x10000551), which the third channel plays while no flinch is using it.
// @retail 0x114330
void unit_animation_start_default_overlay(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	long weapon[2] = { state->current_weapon_class, state->current_weapon_type };

	if (state->graph_tag_index != NONE)
	{
		c_animation_in_graph animation_id = GRAPH_GET(state->graph_tag_index)->overlay_get(state->active_stance, weapon[0],
			weapon[1], 0x10000551, NULL, NULL, NULL);

		if (animation_id.index != NONE &&
			channel_start_out_of_line(state, &control->flinch_channel, animation_id, 0x10000551, NONE, NONE, 1, 0x803f))
		{
			control->is_playing_hit_reaction = false;
		}
	}
}

// Looks up the overlays that go with the unit's mode, set and weapons: two aiming poses, looking, the grips
// of its hands and three for the acceleration of a ride. The last group of sets has aiming poses of its own,
// and sets that are not listed have none. Two weapons (0x400054b) need a grip for each hand.
// @retail 0x113410
void unit_animation_find_overlays(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);

	if (state)
	{
		long first_set = NONE;
		long second_set = NONE;
		long weapon_class = state->current_weapon_class;
		long weapon_type = state->current_weapon_type;
		long other_weapon_type = control->weapon_type;

		switch (state->current_set)
		{
		case _animation_idle:
		case _animation_open:
		case _animation_close:
		case _animation_airborne:
		case 0x900000e:
		case _animation_landing_0:
		case _animation_landing_1:
		case _animation_landing_attack:
		case 0xa00000f:
		case 0xb000059:
		case 0xb00005a:
		case 0xc000058:
		case 0xc00005b:
			first_set = 0xc000026;
			second_set = 0xe000028;
			break;
		case _animation_exit:
		case _animation_enter:
			if (unit->parent_index == NONE)
			{
				first_set = 0xc000026;
				second_set = 0xe000028;
			}
			break;
		case _animation_move_back:
		case _animation_move_left:
		case _animation_move_forward:
		case _animation_move_right:
		case 0xa000019:
		case 0xa00001a:
		case 0xa00002d:
		case 0xb000018:
		case 0xb00001b:
		case 0xb00002e:
		case 0xc000033:
		case 0xc000034:
		case 0xd000032:
		case 0xd000035:
			first_set = 0xb000027;
			second_set = 0xd000029;
			break;
		}

		control->raised_aim_animation = state->overlay_or_animation_get(weapon_class, first_set, weapon_type);
		control->lowered_aim_animation = state->overlay_or_animation_get(weapon_class, second_set, weapon_type);
		control->look_animation = state->overlay_or_animation_get(weapon_class, 0x400004b, weapon_type);
		if (weapon_class == _animation_dual_weapon_class)
		{
			control->primary_dual_animation = state->overlay_or_animation_get(weapon_class, 0xb00054a, weapon_type);
			control->secondary_dual_animation = state->overlay_or_animation_get(weapon_class, 0xb00054a,
				other_weapon_type);
			control->primary_grip_animation = state->overlay_or_animation_get(weapon_class, 0x400060b, weapon_type);
			control->secondary_grip_animation = state->overlay_or_animation_get(weapon_class, 0x400060b,
				other_weapon_type);
		}
		else
		{
			control->primary_dual_animation.graph_index = NONE;
			control->primary_dual_animation.index = NONE;
			control->secondary_dual_animation.graph_index = NONE;
			control->secondary_dual_animation.index = NONE;
			control->primary_grip_animation = state->overlay_or_animation_get(weapon_class, 0x400060b, weapon_type);
			control->secondary_grip_animation = state->overlay_or_animation_get(weapon_class, 0x400060b, weapon_type);
		}
		unit_animation_start_default_overlay(unit_index);

		bool any_overlay = false;
		for (long i = 0; i < 3; i++)
		{
			control->overlays[i] = state->overlay_kind_get(i);
			if (control->overlays[i].index != NONE)
				any_overlay = true;
		}
		if (any_overlay)
			control->overlay = true;
		else
			control->overlay = false;
	}
}

// Switches the running overlays to those for the unit's new mode and weapons.
// @retail 0x113740
void unit_animation_refresh_channels(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);

	state->channel_refresh(&control->action_channel, _string_id_current, _string_id_current);
	state->channel_refresh(&control->flinch_channel, _string_id_current, _string_id_current);
	state->channel_refresh(&control->secondary_action_channel, _animation_dual_weapon_class, control->weapon_type);
}

// The base animation normally blends over 0.267 seconds. The three landing sets take half that time
// unless the mode (changed) or weapon (other) changes. The result is at least minimum seconds.
// @retail 0x1137b0
real unit_animation_get_blend_time(bool other, real minimum, bool changed, long set, long current_set)
{
	real result = 0.267f;

	if (set == _animation_landing_1 || set == _animation_landing_0 || set == _animation_landing_attack)
		result = 0.1335f;
	if (changed || other)
		result = 0.267f;
	if (current_set == _animation_idle)
	{
		if (name_is_mirrored(set))
			result = 0.267f;
	}
	else if (name_is_mirrored(current_set) && (name_is_mirrored(set) || set == _animation_idle))
	{
		result = 0.267f;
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
	control->countdown = 0;
	control->stance_request_delay = 0;

	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	control->first_eye_node_index = (short)model_find_node_by_name(definition->model_tag_index, 0x80001a2);
	control->second_eye_node_index = (short)model_find_node_by_name(definition->model_tag_index, 0x90001a3);

	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state)
	{
		state->current_weapon_class = NONE;
		state->current_weapon_type = NONE;
	}
	unit_animation_channel_blend_reset(unit_index);
	unit_animation_periodic_layer_reset(unit_index);
	unit_animation_fades_reset(unit_index);
	control->weapon_class = NONE;
	control->weapon_type = NONE;
}

// Puts the unit back on the animation graph of its model after another graph was used.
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

// Passes flags to s_animation_state::animation_set. The same set keeps its progress and a mirrored
// set starts at one minus that fraction. A mode or set change refreshes overlays and requests at least
// blend seconds of blending if allowed. force requests both updates even without a change.
// @retail 0x10f430
bool __stdcall unit_animation_base_change(long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend,
	bool force, long flags)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	long current_set = state->current_set;
	long old_mode = state->active_stance;
	bool result;

	if (current_set != NONE)
	{
		if (current_set == set || set == _string_id_current)
			flags |= 0x20;
		else if (current_set == mirrored_name_get(set))
			flags |= 0x40;
	}
	// Player units skip transitions unless g_unit_player_animation_transitions_enabled is set.
	if (unit->player_index != NONE && !g_unit_player_animation_transitions_enabled)
		flags |= 0x200;
	if (mode == _string_id_current && set == _string_id_current)
		result = true;
	else
		result = state->animation_set(mode, weapon_class, weapon_type, set, flags, 0x3f);
	if (result)
	{
		bool mode_changed = old_mode != mode && mode != _string_id_current || force;
		bool set_changed = current_set != set && set != _string_id_current || force;

		if (mode_changed)
		{
			unit_animation_refresh_channels(unit_index);
			if (state->overlay_exists())
				control->overlay = true;
			else
				control->overlay = false;
		}
		if (mode_changed || set_changed)
		{
			real seconds = unit_animation_get_blend_time(false, blend, mode_changed, set, current_set);

			if (seconds > 0.0f && !(bool)(((dword)(short)state->flags >> 4) & 1))
				object_blend_node_orientations(unit_index, seconds);
			unit_animation_find_overlays(unit_index);
		}
	}
	return result;
}

// Stops the first matching action overlay or requests the default set if the base animation matches.
// Returns whether a name matched, even if the change to the default set fails.
// @retail 0x1140b0
bool unit_animation_stop_name(long unit_index, long name)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	bool result = false;
	if (control->action_channel.set_id == name)
	{
		control->action_channel.clear();
		object_blend_node_orientations(unit_index, 0.267f);
		result = true;
	}
	else if (control->secondary_action_channel.set_id == name)
	{
		control->secondary_action_channel.clear();
		object_blend_node_orientations(unit_index, 0.267f);
		result = true;
	}
	else
	{
		long first, second;
		if (unit_animation_get_current_names(unit_index, &first, &second) && second == name)
		{
			unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, _string_id_default, 0.0f, false, 0);
			result = true;
		}
	}
	return result;
}

/* Written this way to match the original's code. */
__declspec(noinline) bool __stdcall unit_animation_play_name(long unit_index, long name, real blend, c_animation_channel **output, long mode);

// Tries an overlay first, then keeps or starts the named base animation. On success, output can receive
// the channel. Overlay mode 0 uses the current weapon, 2 the first of two, and 1 and 3 the other weapon.
// Only mode 3 uses the second overlay channel.
// @retail 0x113e90
bool __stdcall unit_animation_play_name(long unit_index, long name, real blend, c_animation_channel **output, long mode)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	c_animation_channel *channel = mode == 3 ? &control->secondary_action_channel : &control->action_channel;
	long weapon_type;
	long weapon_class = _string_id_current;
	weapon_type = _string_id_current;
	if (mode == 1 || mode == 3)
	{
		weapon_class = _animation_dual_weapon_class;
		weapon_type = control->weapon_type;
	}
	else if (mode == 2 && state->current_weapon_class == _animation_dual_weapon_class)
	{
		weapon_class = control->weapon_class;
		weapon_type = _string_id_current;
	}
	bool can_blend = true;
	if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(channel->graph_tag_index);
		s_animation *animation = animation_graph_resolve_and_request(graph, channel->animation_id);
		can_blend = !TEST_FIELD_BIT(animation->disables_blend_out);
	}
	if (state->overlay_play(channel, 0x803f, name, weapon_class, weapon_type))
	{
		if (blend > 0.0f && can_blend && channel->allows_blend_in())
			object_blend_node_orientations(unit_index, blend);
		if (output)
			*output = channel;
		return true;
	}
	long first, second;
	if (unit_animation_get_current_names(unit_index, &first, &second) && second == name)
	{
		if (output)
			*output = &UNIT_ANIMATION_STATE(unit)->channels[0];
		return true;
	}
	if (unit_animation_base_change(unit_index, _string_id_current, _string_id_current, _string_id_current, name, blend, false, 0))
	{
		if (output)
			*output = &UNIT_ANIMATION_STATE(unit)->channels[0];
		return true;
	}
	return false;
}

// Changes the mode and set of the unit's base animation and keeps its weapon.
// @retail 0x10f5c0
bool unit_animation_set_mode(long unit_index, real blend, long flags, long mode, long set)
{
	return unit_animation_base_change(unit_index, mode, _string_id_current, _string_id_current, set, blend, false, flags);
}

/* Returns the set of the unit's base animation, or NONE while it plays nothing. */
// @retail 0x10f5f0
long unit_animation_get_name(long unit_index)
{
	s_animation_state *state = UNIT_ANIMATION_STATE(UNIT_ANIMATION_OBJECT(unit_index));
	long result = NONE;

	if (state->graph_tag_index != NONE && state->channels[0].graph_tag_index != NONE &&
		state->channels[0].animation_id.index != NONE)
	{
		result = state->current_set;
	}
	return result;
}

// With flag set, changes the first weapon. Otherwise the unit takes a second weapon or drops it if
// weapon_type is 0x7000001. A dead unit reports success without changing weapons.
// @retail 0x10fd40
bool unit_animation_set_weapon(long unit_index, long weapon_type, long weapon_class, bool flag)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long old_weapon_class = state->current_weapon_class;
	long old_weapon_type = state->current_weapon_type;
	bool take_other = !flag && weapon_type != _string_id_default;
	bool drop_other = !flag && weapon_type == _string_id_default;

	if (TEST_FIELD_BIT(unit->body_depleted))
		return true;

	long type = weapon_type;
	if (take_other)
	{
		weapon_class = _animation_dual_weapon_class;
		type = _string_id_current;
	}
	else if (drop_other)
	{
		weapon_class = control->weapon_class;
		type = _string_id_current;
	}

	bool result = state->animation_set(_string_id_current, weapon_class, type, _string_id_current, 0x26, 0x3f);
	if (result)
	{
		bool class_changed = old_weapon_class != weapon_class && weapon_class != _string_id_current;
		bool type_changed = old_weapon_type != type && type != _string_id_current;

		if (class_changed || type_changed)
		{
			real seconds = unit_animation_get_blend_time(true, 0.0f, false, state->current_set, state->current_set);

			channel_refresh_if_valid(state, &control->action_channel, _string_id_current, _string_id_current);
			channel_refresh_if_valid(state, &control->flinch_channel, _string_id_current, _string_id_current);
			if (seconds > 0.0f && !(bool)(((dword)(short)state->flags >> 4) & 1))
				object_blend_node_orientations(unit_index, seconds);
			if (take_other)
			{
				control->weapon_class = old_weapon_class;
				control->weapon_type = weapon_type;
				control->secondary_action_channel.clear();
				result = channel_refresh_if_valid(state, &control->secondary_action_channel, _animation_dual_weapon_class, control->weapon_type);
			}
			else if (drop_other)
			{
				control->secondary_action_channel.clear();
				control->weapon_type = NONE;
				control->weapon_class = NONE;
			}
			unit_animation_find_overlays(unit_index);
		}
	}
	return result;
}

// Plays a scripted animation from the requested graph as a base animation or overlay. flag makes it
// loop. For a nonlooping base animation, global_flag holds the last pose instead of releasing the unit
// when the animation ends.
// @retail 0x1101e0
bool unit_animation_play_from_graph(long animation_graph_index, long unit_index, long animation_name, bool flag, bool global_flag)
{
	bool result = false;

	if (UNIT_ANIMATION_OBJECT(unit_index)->animation_state_offset != NONE)
	{
		s_graph_tag *graph = GRAPH_GET(animation_graph_index);

		if (graph)
		{
			c_animation_in_graph first_id = graph->animation_by_name(animation_name);
			if (first_id.index == NONE)
				goto return_play_result;

			s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
			s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
			s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
			s_animation_state *state = UNIT_ANIMATION_STATE(unit);

			unit_end_scripted_animation(unit_index, _string_id_current);
			if (state->graph_tag_index != animation_graph_index &&
				!state->initialize(animation_graph_index, definition->model_tag_index, true))
			{
				goto return_play_result;
			}

			c_animation_in_graph animation_id = GRAPH_GET(state->graph_tag_index)->animation_by_name(animation_name);
			unit_animation_reset(unit_index);

			dword channel_flags = flag ? 0x4003 : 0x4001;
			s_graph_tag *state_graph = GRAPH_GET(state->graph_tag_index);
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
					if (!global_flag)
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

// Pulls the unit's limbs to the markers of the weapon it holds, by the weight of that fade.
// @retail 0x113ba0
void unit_animation_hold_weapon(long unit_index, long target_index, long node_count, transform4x3f *nodes)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state->graph_tag_index != NONE && state->channels[0].graph_tag_index != NONE &&
		state->channels[0].animation_id.index != NONE && target_index != NONE && control->slots[0].count)
	{
		real weight = animation_blend_get_weight((s_blend_counter *)&control->slots[0]);
		if (!(fabs(weight) < 0.0001f))
		{
			s_graph_pair_iterator iterator;
			iterator.a = NONE;
			iterator.b = NONE;
			iterator.index = NONE;
			iterator.step = 0;
			iterator.mode = NONE;
			iterator.weapon_class = NONE;
			unit_animation_pull_limbs_to_object(unit_index, target_index, true, weight, state, &iterator, node_count, nodes);
		}
	}
}

// Pulls the unit's limbs to the markers of the object it rides on, by the weight of that fade.
// @retail 0x113c60
void unit_animation_hold_parent(long unit_index, long target_index, long node_count, transform4x3f *nodes)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (state->graph_tag_index != NONE && state->channels[0].graph_tag_index != NONE &&
		state->channels[0].animation_id.index != NONE && target_index != NONE && control->slots[1].count)
	{
		real weight = animation_blend_get_weight((s_blend_counter *)&control->slots[1]);
		if (!(fabs(weight) < 0.0001f))
		{
			s_graph_pair_iterator iterator;
			iterator.a = NONE;
			iterator.b = NONE;
			iterator.index = NONE;
			iterator.step = 0;
			iterator.mode = NONE;
			iterator.weapon_class = NONE;
			unit_animation_pull_limbs_to_object(unit_index, target_index, false, weight, state, &iterator, node_count, nodes);
		}
	}
}

// Tells whether a seated unit's animation lets its limbs be pulled to the object it rides on.
// @retail 0x111490
bool unit_animation_can_hold_parent(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	bool result = false;
	if (unit->parent_index != NONE && ((s_unit_record *)unit)->parent_seat_index != NONE)
	{
		result = true;
		if (unit_animation_is_seat_entry(unit_index))
			result = false;
		else
		{
			switch (UNIT_ANIMATION_STATE(unit)->current_set)
			{
			case _animation_exit: case 0x400076c: case 0x400076d:
			case _animation_board: case 0x5000768: case 0x5000769: case 0x500076a: case 0x500076b:
			case _animation_hard_flinch: case 0x700076e: case _animation_eject: case 0x800076f:
			case 0xa000767: case _animation_death_grounded: case 0xd00002b: case _animation_death_airborne:
			case 0xe00002a: case _animation_revival_end_alternate: case 0xe0000c3: case _animation_revival_release:
				result = false;
			}
		}
		if (!unit_animation_allows_layer(unit_index, 2))
			result = false;
	}
	return result;
}

// The first list permits a weapon grip and the second rules it out. Seat entry or a disabled grip
// layer also prevents the unit from reaching for the weapon.
// @retail 0x1112f0
bool unit_animation_can_hold_weapon(long unit_index)
{
	bool result = true;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	switch (control->action_channel.set_id)
	{
	case NONE: case _animation_melee: case _animation_fire_0: case _animation_fire_1:
	case _animation_chamber_0: case _animation_chamber_1: case _animation_charge_0: case _animation_charge_1:
	case _animation_melee_rising: case _animation_melee_variant_1: case _animation_lunge: case _animation_lunge_strike:
	case _animation_melee_first: case _animation_melee_second: case _animation_melee_third: case _animation_melee_flurry: case _animation_melee_variant_3:
	case _animation_melee_airborne: case _animation_melee_random_0: case _animation_melee_random_1: case _animation_melee_random_2: case _animation_melee_random_3: case _animation_melee_variant_2:
	case _animation_melee_after_first: case _animation_melee_after_second: case _animation_airborne_lunge: case _animation_airborne_lunge_strike:
		break;
	default:
		result = false;
		break;
	}
	if (unit_animation_is_seat_entry(unit_index))
		result = false;
	else
	{
		switch (state->current_set)
		{
		case _animation_exit: case _animation_hard_flinch: case _animation_prepare_jump: case 0xb000059: case 0xb00005a:
		case _animation_death_grounded: case 0xc000058: case 0xc00005b: case _animation_rising: case _animation_death_airborne:
		case _animation_revival_end_alternate: case 0xe0000c2: case _animation_revival_release: case 0x1000003c:
			result = false;
		}
	}
	if (!unit_animation_allows_layer(unit_index, 3))
		result = false;
	return result;
}

// Checks whether a new action must wait. Listed overlays override the base and seat checks. For players,
// the first group in each switch unlocks on base event 4. The second requires a first weapon and no
// positive state timer (0x17c) on either weapon.
// @retail 0x110ab0
bool __stdcall unit_animation_blocks_new_action(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long name = state->current_set;
	long overlay = control->action_channel.set_id;
	long controlling = unit->player_index;
	bool result = false;
	bool weapons_ready = false;
	bool interruptible = false;
	if (controlling != NONE)
	{
		// The two reads of g_object_headers match the original's code.
		s_record_pool *first_objects = g_object_headers;
		long first = unit_action_pool_hand_weapon_get(first_objects, unit_index, 0);
		if (first != NONE)
			weapons_ready = *(short *)((byte *)UNIT_ANIMATION_OBJECT(first) + 0x17c) <= 0;
		s_record_pool *second_objects = g_object_headers;
		long second = unit_action_pool_hand_weapon_get(second_objects, unit_index, 1);
		if (second != NONE && *(short *)((byte *)UNIT_ANIMATION_OBJECT(second) + 0x17c) > 0)
			weapons_ready = false;
		if (state->channels[0].triggered_events & 0x10)
			interruptible = true;
	}
	if (unit_animation_is_changing_seat(unit_index))
		result = true;
	else
	{
		switch (name)
		{
		case _animation_exit:
		case 0x400076c:
		case 0x400076d:
		case _animation_board:
		case 0x5000768:
		case 0x5000769:
		case 0x500076a:
		case 0x500076b:
		case 0x600005f:
		case _animation_hard_flinch:
		case _animation_enter_vertical:
		case _animation_exit_vertical:
		case _animation_plant_weapon:
		case _animation_flinch:
		case _animation_takeoff:
		case 0x700076e:
		case _animation_eject:
		case 0x800076f:
		case 0x9000011:
		case 0x9000012:
		case 0xa000010:
		case 0xa000013:
		case 0xa00002d:
		case _animation_prepare_jump:
		case _animation_smash_ahead_or_left:
		case 0xa000767:
		case 0xb00002e:
		case _animation_smash_right:
		case _animation_revival_hold_1:
		case _animation_death_grounded:
		case _animation_revival_hold_0:
		case 0xd00002b:
		case _animation_death_airborne:
		case 0xd00022c:
		case 0xe00002a:
		case _animation_revival_end_alternate:
		case 0xe0000c3:
		case _animation_revival_release:
		case 0x1000003c:
			result = !interruptible;
			break;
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
	switch (overlay)
	{
	case _animation_smash_ahead_or_left:
	case _animation_smash_right:
	case 0xd00022c:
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

// Checks the requested set against the base animation, then lets listed overlays override the result.
// Players can interrupt on the relevant channel's event 4 or when weapon timers expire, depending on
// the set. For five sets including opening and closing, allow controls the return to rest (0x400000c).
// @retail 0x1103a0
bool __stdcall unit_animation_can_change_to(long unit_index, long requested, bool allow)
{
	// The two reads of g_object_headers and the cleared byte match the original's code.
	s_record_pool *first_objects = g_object_headers;
	s_record_pool *second_objects = g_object_headers;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	bool result = true;
	byte cleared = false;
	bool weapons_ready = cleared;
	bool interruptible = cleared;
	if (unit->player_index != NONE)
	{
		long first = unit_action_pool_hand_weapon_get(first_objects, unit_index, 0);
		if (first != NONE)
			weapons_ready = *(short *)((byte *)UNIT_ANIMATION_OBJECT(first) + 0x17c) <= 0;
		long second = unit_action_pool_hand_weapon_get(second_objects, unit_index, 1);
		if (second != NONE && *(short *)((byte *)UNIT_ANIMATION_OBJECT(second) + 0x17c) > 0)
			weapons_ready = false;
		if (state->channels[0].triggered_events & 0x10)
			interruptible = true;
	}
	if (unit_animation_is_seat_entry(unit_index))
		result = interruptible;
	else
	{
		switch (state->current_set)
		{
		case _animation_exit:
		case 0xe0000c2:
			result = interruptible;
			break;
		case 0x400076c:
		case 0x400076d:
		case 0x5000768:
		case 0x5000769:
		case 0x500076a:
		case 0x500076b:
		case 0x600005f:
		case _animation_flinch:
		case _animation_takeoff:
		case 0x700076e:
		case 0x800076f:
		case _animation_prepare_jump:
		case _animation_smash_ahead_or_left:
		case 0xa000767:
		case _animation_smash_right:
		case _animation_throw_grenade:
		case 0xd00002b:
		case 0xd00022c:
		case 0xe00002a:
		case 0xe0000c3:
		case _animation_throw_grenade_alternate:
			if (requested != _animation_hard_flinch)
				result = interruptible;
			break;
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
			switch (requested)
			{
			case 0x600008d: case 0x600008e: case _animation_landing_0: case _animation_landing_1: case _animation_landing_attack:
			case _animation_death_grounded: case _animation_death_airborne:
				result = true;
				break;
			default:
				result = interruptible;
				break;
			}
			break;
		case 0x600008d:
		case 0x600008e:
		case _animation_death_grounded:
		case _animation_death_airborne:
			result = requested == _animation_death_grounded || requested == _animation_death_airborne ? true : interruptible;
			break;
		case _animation_enter_vertical:
		case _animation_exit_vertical:
		case _animation_plant_weapon:
		case 0x9000011:
		case 0x9000012:
		case _animation_landing_attack:
		case 0xa000010:
		case 0xa000013:
		case 0xa00002d:
		case 0xb00002e:
			result = interruptible;
			break;
		case _animation_open:
		case _animation_close:
		case _animation_squad_spawn:
		case 0x900000e:
		case 0xa00000f:
			if (requested == _animation_idle)
				result = allow;
			break;
		case 0x800001c:
		case 0xa00001d:
		case _animation_revival_hold_1:
		case _animation_revival_hold_0:
		case _animation_revival_end_alternate:
		case _animation_revival_release:
			result = false;
			break;
		}
	}
	bool overlay_interruptible = false;
	if (unit->player_index != NONE && (control->action_channel.triggered_events & 0x10))
		overlay_interruptible = true;
	switch (control->action_channel.set_id)
	{
	case _animation_smash_ahead_or_left:
	case _animation_smash_right:
	case 0xd00022c:
		switch (requested)
		{
		case _animation_idle:
		case _animation_hard_flinch:
		case 0x900000e:
		case _animation_move_back:
		case _animation_move_left:
		case _animation_landing_0:
		case _animation_landing_1:
		case _animation_landing_attack:
		case 0xa00000f:
		case _animation_move_forward:
		case _animation_move_right:
			result = true;
			break;
		default:
			result = overlay_interruptible;
			break;
		}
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
		switch (requested)
		{
		case _animation_idle:
		case _animation_hard_flinch:
		case 0x900000e:
		case _animation_move_back:
		case _animation_move_left:
		case _animation_landing_0:
		case _animation_landing_1:
		case _animation_landing_attack:
		case 0xa00000f:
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

PRIVATE __forceinline bool unit_channel_has_animation(c_animation_channel const *channel);

PRIVATE __forceinline bool aim_angle_is_near_zero(real value)
{
	return fabs(value) < 0.0001f;
}

/* fades the aiming or the look layer in over 0.267 seconds, or out over half of that */
PRIVATE __forceinline void unit_aim_fade_set_active(s_unit_animation_slot *slot, bool active)
{
	animation_blend_counter_set((s_blend_counter *)slot, active, active ? 0.267f : 0.1335f);
}

/* whether an aiming pose changes anything: at full weight and with both angles at 0 it does not */
PRIVATE __forceinline bool aim_pose_has_effect(real weight, bool centered)
{
	return weight < 0.9999f || !centered;
}

/* the angles that an aiming screen reaches to the right, to the left, down and up, in radians */
PRIVATE __forceinline void aim_overlay_get_angle_limits(s_aiming_screen const *screen, real *bounds)
{
	bounds[0] = 0.0f - screen->right_frame_count * screen->right_yaw_per_frame;
	bounds[1] = screen->left_frame_count * screen->left_yaw_per_frame;
	bounds[2] = 0.0f - screen->down_frame_count * screen->down_pitch_per_frame;
	bounds[3] = screen->up_frame_count * screen->up_pitch_per_frame;
}

/* turns a direction from the world into the frame of the unit */
PRIVATE __forceinline void vector_to_unit_space(transform4x3f const *matrix, vector3f const *v, vector3f *result)
{
	real x = v->i;
	real y = v->j;
	real z = v->k;
	result->i = matrix->forward.k * z + matrix->forward.j * y;
	result->i += x * matrix->forward.i;
	result->j = matrix->left.k * z + matrix->left.j * y;
	result->j += x * matrix->left.i;
	result->k = matrix->up.k * z + matrix->up.j * y;
	result->k += x * matrix->up.i;
}

// Adds both action channels, a flinch or default overlay, dual weapon poses, sound, ride acceleration,
// aim, look and grips to the base pose, in that order. A positive seat weight at 0x1c scales flinches.
// The look angles are relative to the aim angles.
// @retail 0x112070
void __stdcall unit_adjust_node_orientations(long unit_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_definition *definition = (s_unit_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	s_graph_tag *graph = state->graph_get();
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	void const *render_model =
		TAG_BYTES(((s_unit_animation_model *)TAG_BYTES(definition->object.model_tag_index))->render_model_tag_index);
	c_animation_channel channel;
	dword flags;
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
	if (control->primary_dual_animation.valid() && state->channel_play(&channel, control->primary_dual_animation, 0x400))
		channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	if (control->secondary_dual_animation.valid() && state->channel_play(&channel, control->secondary_dual_animation, 0x800))
		channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	word_flags_set(&control->flags, 5, false);
	word_flags_set(&control->flags, 6, false);
	if (!bit_vector_test(&definition->unit.flags, 11) && state->has_graph())
	{
		flags = 0;
		// The sound weight at 0x208 drives a fallback overlay when the periodic animation is absent.
		if (((s_unit_record *)unit)->default_overlay_weight > 0.0f &&
			!UNIT_ANIMATION_CONTROL(UNIT_ANIMATION_OBJECT(unit_index))->periodic_animation.valid())
		{
			c_animation_in_graph id = state->overlay_default_get();
			if (id.valid() && state->channel_play(&channel, id, flags))
				channel.sample(render_model, ((s_unit_record *)unit)->default_overlay_weight, node_mask, node_count, transforms, 0, unit_index);
		}
		if (state->current_set != 0xe0000c2)
		{
			if (TEST_FIELD_BIT(control->overlay))
			{
				for (long i = 0; i < 3; i++)
				{
					c_animation_in_graph id = control->overlays[i];
					if (id.valid())
					{
						// Acceleration from -1 to 1 selects the overlay position.
						real ratio = *(real *)((byte *)unit + 0x288 + i * 4) * 0.5f;
						ratio += 0.5f;
						if (ratio < 0.0f) ratio = 0.0f;
						else if (ratio > 1.0f) ratio = 1.0f;
						if (!aim_angle_is_near_zero(ratio - 0.5f) && state->channel_play(&channel, id, flags))
							channel.sample_ratio(ratio, 1.0f, node_count, transforms, node_mask);
					}
				}
			}
			if (!bit_vector_test(&definition->unit.flags, 10))
			{
				vector2f angles;
				memcpy(&angles, g_real_math_zero_euler2d, sizeof(angles));
				transform4x3f matrix;
				vector3f projected;
				object_get_facing_in_world(unit_index, &matrix.forward, &matrix.up);
				cross3f_staged(&matrix.up, &matrix.forward, &matrix.left);
				bool active = false;
				c_animation_in_graph first = control->raised_aim_animation;
				c_animation_in_graph second = control->lowered_aim_animation;
				if (first.valid() || second.valid())
				{
					s_aiming_screen const *screen_a = NULL;
					s_aiming_screen const *screen_b = NULL;
					if (first.valid())
						screen_a = (s_aiming_screen const *)animation_graph_get_aiming_screen(graph, first);
					if (second.valid())
						screen_b = (s_aiming_screen const *)animation_graph_get_aiming_screen(graph, second);
					if (screen_a || screen_b)
					{
						vector_to_unit_space(&matrix, (vector3f *)((byte *)unit + 0x168), &projected);
						vector3f_get_yaw_and_pitch(&angles, &projected);
						word_flags_set(&control->flags, 5, true);
						if (screen_a) aim_overlay_get_angle_limits(screen_a, (real *)control->aim_angle_limits);
						else if (screen_b) aim_overlay_get_angle_limits(screen_b, (real *)control->aim_angle_limits);
						active = unit_animation_allows_layer(unit_index, 4);
						if ((state->current_set == _animation_open || state->current_set == _animation_close) && !unit_animation_state_finished(state))
							active = false;
						bool angles_centered = aim_angle_is_near_zero(angles.j) && aim_angle_is_near_zero(angles.i);
						if (control->slots[4].count)
						{
							real weight = animation_blend_get_weight((s_blend_counter *)&control->slots[4]);
							real blend = animation_blend_get_weight((s_blend_counter *)&control->slots[2]);
							c_animation_channel a, b;
							state->channel_play(&a, first, flags);
							state->channel_play(&b, second, flags);
							if (weight > 0.0001f)
							{
								if (screen_a && screen_b)
								{
									real wa = (1.0f - blend) * weight;
									real wb = blend * weight;
									if (0.0001f > wa) wb = 1.0f;
									else
									{
										if (0.0001f > wb) { wa = 1.0f; wb = 0.0f; }
										if (wa > 0.0001f && aim_pose_has_effect(wa, angles_centered))
											a.sample_aiming(angles.i, angles.j, wa, node_mask, node_count, transforms);
									}
									if (wb > 0.0001f)
										b.sample_aiming(angles.i, angles.j, wb, node_mask, node_count, transforms);
								}
								else if (screen_a)
								{
									if (aim_pose_has_effect(weight, angles_centered))
										a.sample_aiming(angles.i, angles.j, weight, node_mask, node_count, transforms);
								}
								else if (screen_b)
									b.sample_aiming(angles.i, angles.j, weight, node_mask, node_count, transforms);
							}
						}
					}
				}
				unit_aim_fade_set_active(&control->slots[4], active);
				active = false;
				if (((s_unit_record *)unit)->current_weapon_index != NONE || unit->player_index != NONE)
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
								vector_to_unit_space(&matrix, (vector3f *)((byte *)unit + 0x18c), &projected);
								vector2f relative;
								vector3f_get_yaw_and_pitch(&relative, &projected);
								word_flags_set(&control->flags, 6, true);
								relative.i -= angles.i;
								relative.j -= angles.j;
								aim_overlay_get_angle_limits(screen, (real *)control->look_angle_limits);
								active = unit_animation_allows_layer(unit_index, 5);
								if (control->slots[3].count)
								{
									real weight = animation_blend_get_weight((s_blend_counter *)&control->slots[3]);
									if (weight > 0.0001f && (weight < 0.9999f ||
										!(aim_angle_is_near_zero(relative.i) && aim_angle_is_near_zero(relative.j))))
										channel.sample_aiming(relative.i, relative.j, weight, node_mask, node_count, transforms);
								}
							}
						}
					}
				}
				unit_aim_fade_set_active(&control->slots[3], active);
			}
		}
	}
	if ((unit_weapon_view_get(unit_index)->current_weapon_index != NONE &&
		unit_weapon_view_get(unit_index)->secondary_weapon_index != NONE) == false)
	{
		if (control->primary_grip_animation.valid())
		{
			flags = 0;
			if (control->slots[0].count && animation_blend_get_weight((s_blend_counter *)&control->slots[0]) < 0.0001f)
				flags = 0x400;
			if (state->channel_play(&channel, control->primary_grip_animation, flags))
				channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
		}
	}
	else
	{
		if (control->primary_grip_animation.valid() && state->channel_play(&channel, control->primary_grip_animation, 0x400))
			channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
		if (control->secondary_grip_animation.valid() && state->channel_play(&channel, control->secondary_grip_animation, 0x800))
			channel.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	}
}

// Fades the hold of the unit's limbs on its vehicle and its weapon in over 0.267 seconds or out over a
// quarter of that, and pulls the limbs to both. A unit with two weapons does not reach for one with its
// other hand.
// @retail 0x1130f0
void __stdcall unit_adjust_node_matrices(long unit_index, long node_count, transform4x3f *nodes)
{
	// Written this way to match the original's code.
	long const *unit_reference = &unit_index;
	unit_index = *unit_reference;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit->definition_index);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	if (!(bool)((definition->flags >> 11) & 1) && state->graph_tag_index != NONE &&
		state->channels[0].graph_tag_index != NONE && state->channels[0].animation_id.index != NONE)
	{
		bool parent = unit_animation_can_hold_parent(unit_index);
		bool weapon = unit_animation_can_hold_weapon(unit_index);
		if (unit_is_dual_wielding(unit_index))
			weapon = false;
		animation_blend_counter_set((s_blend_counter *)&control->slots[1], parent, parent ? 0.267f : 0.06675f);
		animation_blend_counter_set((s_blend_counter *)&control->slots[0], weapon, weapon ? 0.267f : 0.06675f);
		unit_animation_hold_parent(unit_index, unit->parent_index, node_count, nodes);
		if (((s_unit_record *)unit)->current_weapon_index != NONE && state->current_weapon_class != NONE && state->current_weapon_type != NONE)
		{
			long held = unit_inventory_weapon_index(unit_index, ((s_unit_record *)UNIT_ANIMATION_OBJECT(unit_index))->current_weapon_index);
			unit_animation_hold_weapon(unit_index, held, node_count, nodes);
			control->flag0 = false;
		}
	}
}

__declspec(noinline) bool unit_dialogue_submit_fallback_then_entry(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);

/* Makes the unit say an entry of its dialogue, or the fallback one if entry_index is NONE. extra, which may
   be null, says what the line is about (an s_vocalization_context). Returns false if the unit has no
   such line or may not say it now. */
// @retail 0x114b60
bool unit_dialogue_submit_fallback_then_entry(short fallback_index, short entry_index, long unit_index, long priority, void const *extra)
{
	bool result = false;
	if (entry_index == NONE)
		entry_index = unit_dialogue_get_fallback_entry(fallback_index);
	if (entry_index != NONE)
	{
		long definition_index = NONE;
		if (unit_dialogue_can_start(unit_index, entry_index, (short)priority, NULL, &definition_index))
		{
			s_unit_dialogue_request request;
			memset(&request, 0, sizeof(request));
			request.priority = (short)priority;
			request.entry_index = entry_index;
			request.sound_tag_index = definition_index;
			request.post_playback_delay_ticks = dialogue_seconds_to_ticks(0.25f);
			request.record_index = NONE;
			if (extra)
			{
				memcpy(&request.context, extra, sizeof(request.context));
			}
			else
			{
				request.context.rule_group_index = NONE;
				request.context.target_index = NONE;
				request.context.listener_event.message_type = 0;
			}
			unit_dialogue_start(unit_index, &request);
			result = true;
		}
	}
	return result;
}

/* the same request with the entry first, for callers written in that order */
bool unit_dialogue_request_entry(short entry_index, short fallback_index, long unit_index, long priority, void const *extra)
{
	return unit_dialogue_submit_fallback_then_entry(fallback_index, entry_index, unit_index, priority, extra);
}

// Selects an injury or death cry. The damage report supplies killed_outright in bit 6 and
// was_lethal in bit 0. A severe hit blocks further injury cries for two seconds.
// @retail 0x1147e0
bool unit_dialogue_react_to_damage(long unit_index, bool killed_outright, real recent_body_damage, real recent_shield_damage, long definition_index, bool was_lethal)
{
	bool result = false;
	char is_severe_flinch = 0;
	short priority;
	short entry;
	long tag_index;
	bool was_killed = was_lethal;
	bool has_body_damage = killed_outright;
	// Written this way to match the original's code.
	long const *unit_reference = &unit_index;
	unit_index = *unit_reference;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_dialogue_state *state = (s_unit_dialogue_state *)((byte *)unit + ((s_unit_record *)unit)->dialogue_offset);
	short type = 0;
	bool special = false;
	if (definition_index != NONE)
	{
		byte *definition = TAG_BYTES(definition_index);
		type = *(short *)(definition + 0x12);
		special = (*(dword *)(definition + 0x14) >> 7) & 1;
	}
	short selection;
	if (was_killed)
	{
		long actor_index = ((s_unit_record *)unit)->actor_index;
		bool strong = false;
		if (actor_index != NONE)
			strong = *(short *)((byte *)g_actors->data + (actor_index & 0xffff) * 0x888 + 0x86) >= 5;
		else if (((s_object_common_datum *)unit)->lingering_body_damage > recent_body_damage + 0.2f)
			strong = true;
		if (type == 7 || special)
			selection = 3;
		else if (type == 1)
			selection = g_current_game->simulation_mode != 4;
		else if (type == 3 || type == 4 || type == 9)
			selection = 2;
		else if (!strong && type == 6)
			selection = 5;
		else
			selection = has_body_damage ? 4 : 0;
	}
	else
	{
		if (state->severe_cry_ticks)
			goto finish;
		has_body_damage = ((s_object_common_datum *)unit)->lingering_body_damage > 0.0f;
		long range;
		unit_get_flinch_severity(unit_index, &range, recent_shield_damage, recent_body_damage);
		is_severe_flinch = range == 2;
		if (type == 1)
			selection = 11;
		else if (is_severe_flinch)
		{
			if (has_body_damage)
				selection = random_draw_fraction(&g_random_seeds->deterministic_seed) < 0.6667f ? 8 : 9;
			else
				selection = 10;
		}
		else
		{
			// Ordinary cries wait half a second, or two after the third. During speech only 40% pass.
			if (state->cry_pause_ticks || state->cry_count >= 3)
				goto finish;
			if (state->request.priority && !(random_draw_fraction(&g_random_seeds->deterministic_seed) < 0.4f))
				goto finish;
			selection = has_body_damage ? 7 : 10;
		}
	}
	tag_index = NONE;
	priority = was_killed ? 15 : 12;
	entry = unit_dialogue_get_fallback_entry(selection);
	if (entry != NONE && unit_dialogue_can_start(unit_index, entry, priority, NULL, &tag_index))
	{
		s_unit_dialogue_request request;
		memset(&request, 0, sizeof(request));
		request.priority = priority;
		request.entry_index = entry;
		request.sound_tag_index = tag_index;
		request.post_playback_delay_ticks = dialogue_seconds_to_ticks(0.25f);
		request.record_index = NONE;
		request.context.rule_group_index = NONE;
		request.context.target_index = NONE;
		request.context.listener_event.message_type = 0;
		unit_dialogue_start(unit_index, &request);
		result = true;
		if (is_severe_flinch)
			state->severe_cry_ticks = dialogue_seconds_to_ticks(2.0f);
		else
		{
			state->cry_pause_ticks = dialogue_seconds_to_ticks(0.5f);
			state->cry_memory_ticks = dialogue_seconds_to_ticks(1.5f);
			if (++state->cry_count == 3)
				state->cry_pause_ticks = dialogue_seconds_to_ticks(2.0f);
		}
	}
finish:
	return result;
}

// Makes a sound that already plays on the unit its current spoken line, with priority 14, so that the unit
// acts it out and no lesser line starts over it.
// @retail 0x114710
void __stdcall unit_dialogue_adopt_sound(long unit_index, long sound_tag_index, long playing_sound_index)
{
    s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
    s_unit_dialogue_state *dialogue_state = (s_unit_dialogue_state *)((byte *)unit + ((s_unit_record *)unit)->dialogue_offset);
    s_unit_dialogue_request request;
    memset(&request, 0, sizeof(request));
    request.priority = 14;
    request.entry_index = NONE;
    request.sound_tag_index = sound_tag_index;
    request.post_playback_delay_ticks = dialogue_seconds_to_ticks(0.8f);
    request.record_index = NONE;
    request.context.rule_group_index = NONE;
    request.context.target_index = NONE;
    request.context.listener_event.message_type = 0;
    unit_dialogue_start(unit_index, &request);
    if (dialogue_state->request.sound_tag_index == sound_tag_index)
    {
        dialogue_state->playing_sound_index = playing_sound_index;
        dialogue_state->started = 1;
        vocalization_on_playback_start(NONE, unit_index, NONE, (long const *)&dialogue_state->request.context);
    }
}

__declspec(noinline) s_camera_observer_view *camera_observer_player_get_view_state(long local_player_index);

// Turns the unit's two eye nodes toward the point it was told to look at, or toward the camera of the first
// local player if the unit's eyes follow the player. node_mask, which may be null, holds a bit for each node
// to compute.
// @retail 0x1132f0
void unit_eyes_look_at_target(long unit_index, dword const *node_mask, long node_count, transform4x3f *nodes)
{
    /* Written this way to match the original's code. */
    (void)&node_mask;
    (void)&node_count;
    (void)&nodes;
    if (unit_eyes_can_look(unit_index))
    {
        s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
        point3f const *target_point;
        union
        {
            long motion_sample;
            char unit_input_flags[4];
        } input;
        input.motion_sample = unit->input_bits;
        if ((input.unit_input_flags[1] & (char)0x80) != 0)
            target_point = (point3f *)((byte *)unit + 0x1a4);
        else
        {
            if (!(unit->eye_tracking_flags & 1))
                return;
            long local_player_index = players_first_active_local_player();
            if (local_player_index == NONE)
                return;
            target_point = (point3f const *)camera_observer_player_get_view_state(local_player_index);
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

struct s_sound_label_play;
/* a sound to play: the label that others find it by, its tag, its scale and the permutation */
struct s_dialogue_sound_play
{
    long label;
    long tag_index;
    real scale;
    void const *permutation;
};

// Starts a pending sound on the first tick and notifies listeners after the delay or at line end,
// whichever comes first. The line ends after the sound and its pause. Each tick advances the cry
// timers and moves the sound overlay weight at 0x208 toward zero by at most 0.1.
// @retail 0x114c60
void unit_dialogue_spoken_line_advance(long unit_index)
{
    s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
    s_unit_dialogue_state *dialogue_state = (s_unit_dialogue_state *)((byte *)unit + ((s_unit_record *)unit)->dialogue_offset);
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
                dialogue_state->cry_memory_ticks = dialogue_seconds_to_ticks(1.5f);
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
        if (!dialogue_state->started)
        {
            long sound_tag_index = dialogue_state->request.sound_tag_index;
            if (sound_tag_index != NONE)
            {
                long playback_label = dialogue_state->playback_label;
                if (dialogue_state->request.record_index == NONE)
                    sound_choose_permutation(sound_tag_index, &dialogue_state->request.permutation, NULL);
                s_dialogue_sound_play sound;
                sound.tag_index = dialogue_state->request.sound_tag_index;
                sound.scale = 1.0f;
                sound.label = playback_label;
                sound.permutation = &dialogue_state->request.permutation;
                dialogue_state->playing_sound_index = sound_play_on_marker(unit_index, _marker_head, (s_sound_label_play const *)&sound);
            }
            vocalization_on_playback_start(dialogue_state->request.record_index, unit_index, dialogue_state->request.entry_word, (long const *)&dialogue_state->request.context);
            dialogue_state->started = true;
        }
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
    if (dialogue_state->request.priority > 0 && !dialogue_state->notification_ticks && !dialogue_state->listeners_notified)
    {
        vocalization_notify_listeners(dialogue_state->request.entry_index, dialogue_state->request.record_index, unit_index, (byte *)&dialogue_state->request.context);
        dialogue_state->listeners_notified = true;
    }
    if (dialogue_state->request.priority > 0 && !dialogue_state->sound_ticks && !dialogue_state->pause_ticks)
    {
        if (!dialogue_state->listeners_notified)
        {
            vocalization_notify_listeners(dialogue_state->request.entry_index, dialogue_state->request.record_index, unit_index, (byte *)&dialogue_state->request.context);
            dialogue_state->listeners_notified = true;
        }
        if (dialogue_state->request.record_index != NONE)
            vocalization_queue_remove_record(unit_index, dialogue_state->request.record_index);
        dialogue_state->request.priority = 0;
    }
    real weight_change = 0.0f - ((s_unit_record *)unit)->default_overlay_weight;
    if (-0.1f > weight_change)
        weight_change = -0.1f;
    else if (weight_change > 0.1f)
        weight_change = 0.1f;
    ((s_unit_record *)unit)->default_overlay_weight += weight_change;
}

long unit_animation_mode_from_stance(long unit_index, bool alternate, bool no_request);
long g_unit_animation_request_counter;

PRIVATE __forceinline bool unit_channel_has_animation(c_animation_channel const *channel)
{
    return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

/* whether the state's animations stay where they are */
static inline bool animation_state_frozen(s_animation_state const *state)
{
    return (bool)(state->flags & 1);
}

/* whether the channel's animation is running: started, and neither paused nor at its end */
static inline bool animation_channel_running(c_animation_channel const *channel)
{
    return (channel->flags & 1) && !(channel->status_flags & 9);
}

// Advances the unit's animations and fades and selects what plays next. names holds the requested mode
// and set, then bytes for permission to return to rest and for crouching. Channel flag 0x4000 marks
// scripted playback. Returns true if any fade, channel or layer reports activity.
// @retail 0x111650
bool __stdcall unit_animation_advance_channels(long unit_index, long *names)
{
    s_unit_animation_object_header *header = &((s_unit_animation_object_header *)g_object_headers->data)[unit_index & 0xffff];
    s_unit_animation_object *unit_data = header->object;
    s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit_data);
    s_animation_state *state = UNIT_ANIMATION_STATE(unit_data);
    s_unit_animation_definition *definition = (s_unit_animation_definition *)TAG_BYTES(unit_data->definition_index);
    long next_mode = _string_id_current;
    long next_set = _string_id_current;
    bool must_replace = false;
    bool skips_check = false;
    bool may_interrupt = false;
    long change_flags = 0;
    bool is_running = unit_animation_layer_weights_advance(unit_index);
    if (names[0] != NONE && names[0])
        next_mode = names[0];
    if (names[1] != NONE && names[1])
    {
        next_set = names[1];
        may_interrupt = ((bool *)names)[8];
    }
    if (unit_data->parent_index == NONE)
    {
        if (state->active_stance == 0x20001b3)
            next_mode = 0x20001b3;
        else if (TEST_FIELD_BIT(unit_data->body_depleted))
            next_mode = _animation_mode_default;
        else
        {
            s_unit_record *acting_unit = (s_unit_record *)UNIT_ANIMATION_OBJECT(unit_index);
            if (*(short *)((byte *)acting_unit + acting_unit->actions_offset + 0x36))
                next_set = _string_id_current;
            else
            {
                if (next_mode == _string_id_current)
                    next_mode = unit_animation_mode_from_stance(unit_index, ((bool *)names)[9], false);
                if (*((byte *)unit_data + 0x1f4) > 0)
                    next_mode = 0x7000039;
                if (*(long *)((byte *)control + 0x2c) != NONE)
                    next_mode = *(long *)((byte *)control + 0x2c);
            }
        }
    }
    if (unit_channel_has_animation(&state->channels[0]))
    {
        s_object_common_datum *posed_unit = (s_object_common_datum *)UNIT_ANIMATION_OBJECT(unit_index);
        state->update(object_play_animation_event, unit_index,
            (unsigned long)(long)posed_unit->orientations_size >> 5,
            (s_blend_orientation *)((byte *)posed_unit + posed_unit->root_node_offset),
            (s_blend_orientation *)((byte *)posed_unit + posed_unit->orientations_offset));
        long playing_mode = state->active_stance;
        long playing_set = state->current_set;
        word active_flags = state->channels[0].triggered_events;
        if (active_flags)
            unit_action_on_animation_event(unit_index, playing_set, active_flags, (word)state->channels[0].remaining_events);
        if (!(state->flags & 1) && animation_channel_running(&state->channels[0]) &&
            state->channels[0].animation_channel_get_clip()->frame_count > 1)
        {
            is_running = true;
            if (state->channels[0].status_flags & 0xa)
            {
                long channel_flags = state->channels[0].flags;
                if ((channel_flags & 0x4000) && (channel_flags & 2))
                    must_replace = false;
                else if ((channel_flags & 0x4000) && !(control->flags & 0x100))
                {
                    state->flags |= 1;
                    must_replace = false;
                }
                else
                {
                    long following_mode = _string_id_current;
                    long following_set = _string_id_current;
                    unit_action_on_animation_end(unit_index, playing_set, &following_mode, &following_set);
                    if (following_mode != _string_id_current || following_set != _string_id_current)
                    {
                        next_mode = following_mode;
                        next_set = following_set;
                        skips_check = true;
                    }
                    switch (playing_set)
                    {
                    case 0x800001c:
                    case 0xa00001d:
                        if (!*((byte *)unit_data + 0xaa) && !object_is_settling_after_creation(unit_index))
                        {
                            long pelvis_node = ((s_biped_definition *)TAG_BYTES(UNIT_ANIMATION_OBJECT(unit_index)->definition_index))->biped.pelvis_node_index;
                            if (pelvis_node != NONE)
                            {
                                s_animation_data channel_data;
                                c_animation_channel_data_get(&state->channels[0], &channel_data);
                                vector3f offset;
                                if (channel_data.has_animated_position((short)pelvis_node))
                                {
                                    long position_index = bit_vector_count_bits((dword *)channel_data.get_animated_position_flags(), pelvis_node + 1) - 1;
                                    transform4x3f world_transform;
                                    object_compute_world_transform(unit_index, &world_transform);
                                    point3f animated_position;
                                    c_animation_channel_node_position_get(&state->channels[0], &animated_position, 0.0f, (short)position_index);
                                    transform4x3f_apply_point(&world_transform, &animated_position, &animated_position);
                                    transform4x3f *pelvis_transform = object_node_transform(unit_index, (short)pelvis_node);
                                    vector3d_from_points3d(&animated_position, &pelvis_transform->position, &offset);
                                }
                                else
                                    offset = *g_real_math_zero_vector3d;
                                biped_apply_animation_offset(unit_index, &offset, next_set != playing_set || next_mode != playing_mode);
                                must_replace = next_set != playing_set;
                            }
                        }
                        break;
                    case _animation_open:
                    case _animation_close:
                        if (unit_channel_has_animation(&state->channels[2]) && (state->channels[2].flags & 1))
                            state->channels[2].status_flags |= 1;
                        if (unit_channel_has_animation(&state->channels[0]) && (state->channels[0].flags & 1))
                            state->channels[0].status_flags |= 1;
                        if (unit_channel_has_animation(&state->channels[1]) && (state->channels[1].flags & 1))
                            state->channels[1].status_flags |= 1;
                        break;
                    case _animation_landing_0:
                    case _animation_landing_1:
                    case _animation_landing_attack:
                        if (!*((byte *)unit_data + 0xaa))
                        {
                            biped_clear_landing(unit_index);
                            must_replace = true;
                        }
                        break;
                    case 0xe0000c2:
                        unit_end_scripted_animation(unit_index, next_mode);
                        skips_check = true;
                        break;
                    case _animation_death_airborne:
                        must_replace = false;
                        break;
                    case _animation_death_grounded:
                        {
                            bool should_destroy = false;
                            if ((bool)((definition->flags >> 1) & 1))
                            {
                                if (unit_animation_get_name(unit_index) != _animation_death_airborne || (*((byte *)unit_data + 0xc1) & 1))
                                    should_destroy = true;
                            }
                            if (!simulation_object_is_client_copy(unit_index) && should_destroy)
                                damage_destroy_object(unit_index);
                            else
                            {
                                control->flags |= 4;
                                state->flags |= 1;
                            }
                        }
                        break;
                    }
                    if (!unit_animation_state_can_repeat(unit_index))
                    {
                        must_replace = true;
                        if (next_set == _string_id_current)
                            next_set = _animation_idle;
                    }
                    long ridden_index = unit_data->parent_index;
                    if (ridden_index != NONE && unit_animation_is_seat_entry(unit_index))
                    {
                        s_unit_definition *ridden_definition = (s_unit_definition *)TAG_BYTES(UNIT_ANIMATION_OBJECT(ridden_index)->definition_index);
                        s_unit_seat_definition *seat = (s_unit_seat_definition *)ridden_definition->unit.seats.address + ((s_unit_record *)unit_data)->parent_seat_index;
                        if ((bool)((seat->flag_bits >> 11) & 1) && seat->boarding_target_seat != NONE)
                        {
                            change_flags = 4;
                            next_mode = _string_id_current;
                            next_set = _animation_idle;
                        }
                    }
                }
            }
        }
    }
    bool has_base_animation = unit_channel_has_animation(&state->channels[0]);
    bool is_change_requested = false;
    bool is_change_forced = false;
    if (next_mode != state->active_stance && next_mode != _string_id_current)
        is_change_requested = true;
    if (next_set != state->current_set && next_set != _string_id_current)
        is_change_requested = true;
    if (must_replace || !has_base_animation)
        is_change_forced = true;
    if ((is_change_requested && (skips_check || unit_animation_can_change_to(unit_index, next_set, may_interrupt))) || is_change_forced)
    {
        if (!unit_animation_base_change(unit_index, next_mode, _string_id_current, _string_id_current, next_set, 0.0f, false, change_flags | 0x401))
        {
            if (((next_set == _string_id_current && state->current_set == _animation_idle) || next_set == _animation_idle) && !(state->transition_flags & 1))
                state->channels_clear();
        }
        if (state->graph_tag_index != NONE && unit_channel_has_animation(&state->channels[0]) && !unit_animation_state_finished(state))
            is_running = true;
    }
    else if (!((++g_unit_animation_request_counter ^ unit_index) & 0xf))
    {
        if (state->graph_tag_index != NONE && !(state->flags & 1))
            state->resources_request(state->active_stance, state->current_weapon_class, state->current_weapon_type, true, true);
        for (long slot_index = 0; slot_index < 4; slot_index++)
        {
            long weapon_index = ((long *)((byte *)unit_data + 0x218))[slot_index];
            if (weapon_index != NONE)
                weapon_request_animations(weapon_index, unit_index);
        }
    }
    if (!animation_state_frozen(state))
    {
        c_animation_channel *flinch_channel = &control->flinch_channel;
        if (unit_channel_has_animation(flinch_channel))
        {
            state->channel_update(flinch_channel, object_play_animation_event, unit_index);
            if ((flinch_channel->status_flags & 0xa) && TEST_FIELD_BIT(control->is_playing_hit_reaction))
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
        c_animation_channel *first_overlay = &control->action_channel;
        if (unit_channel_has_animation(first_overlay))
        {
            state->channel_update(first_overlay, object_play_animation_event, unit_index);
            long first_name = first_overlay->set_id;
            word active_flags = first_overlay->triggered_events;
            if (active_flags)
                unit_action_on_animation_event(unit_index, first_name, active_flags, (word)first_overlay->remaining_events);
            if (first_overlay->status_flags & 0xe)
            {
                long channel_flags = first_overlay->flags;
                if (!((channel_flags & 0x4000) && (channel_flags & 2)))
                {
                    if ((bool)((first_overlay->flags >> 14) & 1))
                        unit_end_scripted_animation(unit_index, state->active_stance);
                    unit_action_on_animation_end(unit_index, first_name, NULL, NULL);
                    if (first_overlay->set_id == first_name && !unit_animation_overlay_holds_end(unit_index))
                    {
                        first_overlay->clear();
                        if (*((byte *)unit_data + 0xaa) != 1)
                            object_blend_node_orientations(unit_index, 0.267f);
                    }
                }
            }
            if (unit_channel_has_animation(first_overlay) && animation_channel_running(first_overlay))
                is_running = true;
        }
    }
    if (!animation_state_frozen(state))
    {
        c_animation_channel *second_overlay = &control->secondary_action_channel;
        if (unit_channel_has_animation(second_overlay))
        {
            state->channel_update(second_overlay, object_play_animation_event, unit_index);
            long second_name = second_overlay->set_id;
            word active_flags = second_overlay->triggered_events;
            if (active_flags)
                unit_action_on_animation_event(unit_index, second_name, active_flags, (word)second_overlay->remaining_events);
            if (second_overlay->status_flags & 0xe)
            {
                unit_action_on_animation_end(unit_index, second_name, NULL, NULL);
                // The first overlay also decides whether to keep the second one.
                if (second_overlay->set_id == second_name && !unit_animation_overlay_holds_end(unit_index))
                {
                    second_overlay->clear();
                    if (*((byte *)unit_data + 0xaa) != 1)
                        object_blend_node_orientations(unit_index, 0.1335f);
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

/* The pose mode of a unit's actions, 0 for none. Written this way to match the original's code. */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};

/* By the type of a reaction to damage (0 none, 1 a light flinch, 2 a hard one, 3 and up a death): the index
   of its set in g_unit_animation_hit_reaction_table, and the set and the mode that the base animation
   changes to. */
const long g_unit_hit_animation_index_table[8] = { NONE, 0, 1, 2, 2, NONE, NONE, 3 };
const long g_unit_hit_animation_set_table[8] = { NONE, NONE, _animation_hard_flinch, _animation_death_grounded, _animation_death_grounded, _animation_death_airborne, _animation_death_grounded, _animation_death_grounded };
const long g_unit_hit_animation_mode_table[8] = { NONE, NONE, NONE, _animation_mode_default, _animation_mode_default, _animation_mode_default, _animation_mode_default, _animation_mode_default };

/* The sets with an animation for each side the hit can come from: a light flinch, a hard one and two deaths.
   */
const long g_unit_animation_hit_reaction_table[4] = { 0x600008b, _animation_hard_flinch, 0x600008d, 0x600008e };

/* the time a channel has played in seconds, at 30 frames per second; 0 when it plays nothing */
static inline real channel_elapsed_seconds(c_animation_channel const *channel)
{
    real elapsed = 0.0f;

    if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
        elapsed = channel->frame_position * (1.0f / 30.0f);
    return elapsed;
}

// Plays a flinch or death. unit_play_damage_reaction supplies side (0 to 3) and value for the variant.
// A base change alone can succeed. Only an indexed animation sets flag and supplies side_out and
// value_out. A light flinch waits until the previous flinch on the third channel passes its time limit.
// @retail 0x10ff40
bool unit_animation_play_hit_reaction(long unit_index, long type, short side, short value,
    bool *flag, short *side_out, short *value_out)
{
    s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
    s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
    s_unit_definition *definition = (s_unit_definition *)TAG_BYTES(unit->definition_index);
    s_animation_state *state = UNIT_ANIMATION_STATE(unit);
    *flag = false;
    long set = g_unit_hit_animation_set_table[type];
    long mode = g_unit_hit_animation_mode_table[type];
    long lookup = g_unit_hit_animation_index_table[type];
    bool force_overlay = false;
    bool result = false;
    long animation = NONE;
    if (lookup != NONE) animation = g_unit_animation_hit_reaction_table[lookup];
    c_animation_channel *overlay;
    if (set != NONE)
    {
        overlay = NULL;
        // A hard flinch past its interrupt time bypasses the seat, pose, airborne and set checks.
        if (type < 3 &&
            (state->current_set != _animation_hard_flinch || !(channel_elapsed_seconds(&state->channels[0]) > definition->unit.hard_ping_interrupt_time)))
        {
            if (!unit_animation_can_change_to(unit_index, set, true) || unit_get_seat_definition(unit_index))
                force_overlay = true;
            else
            {
                if (unit_action_get_pose_mode(unit_index).value != _unit_pose_none ||
                    (*((byte *)g_object_headers->data + (unit_index & 0xffff) * 12 + 3) == 0 && biped_is_airborne(unit_index)))
                    force_overlay = true;
            }
        }
        if (animation != NONE)
        {
            byte channel_storage[sizeof(c_animation_channel)];
            c_animation_channel *channel = (c_animation_channel *)channel_storage;
            channel->copy_from(&state->channels[0]);
            if (!state->channel_play_indexed(channel, animation, side, value, 0, 0))
                force_overlay = true;
        }
        // A blocked or missing hard flinch falls back to a light one on the third channel.
        if (force_overlay)
        {
            if (animation == _animation_hard_flinch)
            {
                animation = 0x600008b;
                set = NONE;
            }
            else if (animation == 0x600008e)
            {
                animation = 0x600008d;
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
            definition->unit.soft_ping_interrupt_time >= overlay->frame_position * (1.0f / 30.0f))
            goto done;
    }
    long selected_set = set;
    if (selected_set != NONE)
    {
        long selected_mode = _string_id_current;
        long play_flags = 2;
        if (animation != NONE)
            play_flags = 14;
        if ((unit->parent_index == NONE || ((s_unit_record *)unit)->parent_seat_index == NONE) && mode != NONE)
            selected_mode = mode;
        result = unit_animation_base_change(unit_index, selected_mode, _string_id_current, _string_id_current, selected_set, 0.0f, false, play_flags);
    }
    if (animation != NONE)
    {
        bool animated;
        if (overlay)
        {
            animated = state->channel_play_indexed(overlay, animation, side, value, side_out, value_out);
            if (animated)
                control->is_playing_hit_reaction = true;
        }
        else
            animated = state->play_indexed(animation, side, value, side_out, value_out);
        if (animated)
        {
            *flag = result = true;
            goto done;
        }
    }
done:
    return result;
}
