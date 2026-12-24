// @flags /O2 /arch:SSE /Gr
/* UNIT_ANIMATION_CONTROL.CPP: a unit's animation control: resetting the state at the
   object's offset +0x33e, and starting a unit's base animation, its weapon
   animations and its overlays on the animation state at offset +0x12a
   (animation_state.cpp). The neighbouring queries are in unknown_10db60.cpp,
   unit_animation_layers.cpp and unknown_10ee20.cpp. */

#include "base_definitions.h"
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

/* the unit (a view of the object data) */
struct s_unit_animation_object
{
	long definition_index;
	byte unknown004[0x14 - 4];
	long parent_index;
	byte unknown018[0x10a - 0x18];
	word flag0 : 1;
	word flag1 : 1;
	word animation_frozen : 1;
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

/* a 4 byte state of the control, five of them at +0x80 */
struct s_unit_animation_slot
{
	byte elapsed_ticks;
	byte count;
	byte curve_type;
	byte flags;
};

/* the state at the unit's offset +0x33e */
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
	c_animation_channel channel_bc;
	c_animation_channel channel_dc;
	c_animation_in_graph animation_fc;
	c_animation_in_graph lowered_aim_animation;
	c_animation_in_graph primary_dual_animation;
	c_animation_in_graph secondary_dual_animation;
	c_animation_in_graph primary_grip_animation;
	c_animation_in_graph secondary_grip_animation;
	c_animation_in_graph look_animation;
	c_animation_in_graph overlays[3];
};

/* the unit's definition (its model at +0x38) and the model's (its animation
   graph at +0x14) */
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

bool unit_animation_is_seat_entry(long object_index);

// Tells whether the base animation may go on after its end, unlike actions that must return to idle.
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
		case 0x400004a: case 0x400076c: case 0x400076d:
		case 0x500000a: case 0x5000024: case 0x50000c3:
		case 0x5000768: case 0x5000769: case 0x500076a: case 0x500076b:
		case 0x600005f: case 0x600008c: case 0x60000cc: case 0x60000cd: case 0x60006ac:
		case 0x700000d: case 0x700002c: case 0x7000543: case 0x700076e:
		case 0x80000c4: case 0x800061e: case 0x800076f:
		case 0x900000e: case 0x9000011: case 0x9000012: case 0x900001f: case 0x9000020:
		case 0xa00000f: case 0xa000010: case 0xa000013: case 0xa00002d: case 0xa00003e:
		case 0xa000040: case 0xa00022d: case 0xa0005b9: case 0xa000767:
		case 0xb00002e: case 0xb00022e: case 0xb0005b2:
		case 0xc000073: case 0xc000075: case 0xc000077: case 0xc0006b3: case 0xc0006cd:
		case 0xd000021: case 0xd00002b: case 0xd00022c:
		case 0xe00002a: case 0xe000038: case 0xe00003b: case 0xe0000c2: case 0xe0000c3: case 0xe00067d:
		case 0xf00003a: case 0x1000006c: case 0x11000074: case 0x11000076: case 0x140005b3:
			result = false;
		}
	}
	return result;
}

real sound_permutation_reference_duration(long definition_index, s_sound_permutation_reference const *reference);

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

// Gets the length of a spoken line in ticks, or a set length by its priority when it has no sound.
// @retail 0x1145f0
short dialogue_sound_get_duration_ticks(long definition_index, s_sound_permutation_reference const *reference, short type)
{
	if (definition_index != NONE)
		return dialogue_seconds_to_ticks(sound_permutation_reference_duration(definition_index, reference));
	if (type == 12)
		return dialogue_seconds_to_ticks(0.5f);
	return dialogue_seconds_to_ticks(1.5f);
}

// Tells whether an animated unit has an eye node and something for its eyes to look at.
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

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

// Places the root of a unit relative to the object that its scripted animation is attached to.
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

void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
void matrix4x3_from_euler_angles(real yaw, real pitch, real roll, transform4x3f *out);
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);

/* matrix4x3_unapply_point's body, which retail expands here (its own file is built /Ob1) */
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


/* turns a node transform toward a target point, within yaw and pitch limits */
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
	normalize_particle_direction_2b(&direction);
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
	overlay_channel_set_empty(&control->channel_bc);
}

// Tells whether the action overlay is one of four that stay on their last frame when they end.
// @retail 0x110fc0
bool unit_animation_overlay_holds_end(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	bool result = false;
	switch (UNIT_ANIMATION_CONTROL(unit)->action_channel.set_id)
	{
	case 0x9000008:
	case 0x9000009:
	case 0xa000066:
	case 0xf00067f:
		result = true;
	}
	return result;
}

/* the names whose animations mirror each other */
const long g_unit_animation_mirror_table[4][2] =
{
	{ 0xa000014, 0x9000015 },
	{ 0x9000015, 0xa000014 },
	{ 0x9000016, 0xa000017 },
	{ 0xa000017, 0x9000016 },
};

void unit_animation_overlay_channels_reset(long object_index);
void unit_animation_channel_blend_reset(long object_index);
void unit_animation_periodic_layer_reset(long object_index);
long render_model_find_named_entry(long render_model_index, long name);
void unit_end_scripted_animation(long unit_index, long field_7c);
s_animation *animation_graph_resolve_and_request(s_graph_tag *graph, c_animation_in_graph animation_id);

// Tells whether neither the base animation nor the action overlay switches off the given layer.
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
void object_blend_node_orientations(long object_index, real seconds);

struct s_blend_counter;
void animation_blend_counter_set(s_blend_counter *slot, char flag, real seconds);
bool animation_blend_counter_advance(s_blend_counter *slot);

void render_model_reach_marker_target(long render_model_index, long node_index, transform4x3f *nodes, transform4x3f const *marker_matrix,
	transform4x3f const *target_matrix, real weight, long node_count);
void bit_vector_fill(dword *vector, long count, byte value);

// Bends the unit's limbs so that its markers meet the paired markers of another object, by a weight.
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
bool unit_animation_get_current_names(long object_index, long *first, long *second);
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
	else if (control->channel_bc.set_id == name)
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

// Tells whether a rising or falling animation leaves the vehicle's gun free for its gunner to use.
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
			if (name == 0x700005c)
			{
				if (unit_animation_get_event_phase(unit_index, true) != 2)
					result = false;
			}
			else if (name == 0x700005d)
			{
				if (unit_animation_get_event_phase(unit_index, true) != 1)
					result = false;
			}
		}
	}
	return result;
}

// Moves the five layer fades of the unit on by a tick and tells whether any is still running.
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

// Starts fading from the second aiming pose back to the first, in which an actor may fire.
// @retail 0x113d20
void unit_animation_raise_weapon(long unit_index, real seconds)
{
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		animation_blend_counter_set((s_blend_counter *)&UNIT_ANIMATION_CONTROL(unit)->slots[2], false, seconds);
	}
}

// Starts fading from the first aiming pose to the second, in which an actor does not fire.
// @retail 0x113d60
void unit_animation_lower_weapon(long unit_index, real seconds)
{
	if (unit_index != NONE)
	{
		s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
		animation_blend_counter_set((s_blend_counter *)&UNIT_ANIMATION_CONTROL(unit)->slots[2], true, seconds);
	}
}

/* whether the slot is counting, up (bit 0 of its flags) or down; bit 1 is set
   once it has finished */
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
	return name == 0xa000014 || name == 0x9000015 || name == 0x9000016 || name == 0xa000017;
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

PRIVATE __forceinline void unit_animation_fade_clear(s_unit_animation_slot *arg_0)
{
	arg_0->count = 0;
	arg_0->elapsed_ticks = 0;
	arg_0->flags = 0;
}

// Clears the five layer fades of the unit and sets the curve of each.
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

// Starts the overlay that the third channel plays while no light hit reaction is using it.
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
			channel_start_out_of_line(state, &control->channel_dc, animation_id, 0x10000551, NONE, NONE, 1, 0x803f))
		{
			control->is_playing_hit_reaction = false;
		}
	}
}

// Looks up the aiming, look, weapon and motion overlays that go with the unit's state and weapons.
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
		case 0x400000c:
		case 0x700005c:
		case 0x700005d:
		case 0x800001e:
		case 0x900000e:
		case 0x900001f:
		case 0x9000020:
		case 0x90006b2:
		case 0xa00000f:
		case 0xb000059:
		case 0xb00005a:
		case 0xc000058:
		case 0xc00005b:
			first_set = 0xc000026;
			second_set = 0xe000028;
			break;
		case 0x400004a:
		case 0x5000049:
			if (unit->parent_index == NONE)
			{
				first_set = 0xc000026;
				second_set = 0xe000028;
			}
			break;
		case 0x9000015:
		case 0x9000016:
		case 0xa000014:
		case 0xa000017:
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

		control->animation_fc = state->overlay_or_animation_get(weapon_class, first_set, weapon_type);
		control->lowered_aim_animation = state->overlay_or_animation_get(weapon_class, second_set, weapon_type);
		control->look_animation = state->overlay_or_animation_get(weapon_class, 0x400004b, weapon_type);
		if (weapon_class == 0x400054b)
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

// Switches the running overlays to the versions for the unit's new mode and weapons.
// @retail 0x113740
void unit_animation_refresh_channels(long unit_index)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);

	state->channel_refresh(&control->action_channel, 0x7000101, 0x7000101);
	state->channel_refresh(&control->channel_dc, 0x7000101, 0x7000101);
	state->channel_refresh(&control->channel_bc, 0x400054b, control->weapon_type);
}

// Picks the seconds to blend from one animation state to another, never less than the given minimum.
// @retail 0x1137b0
real unit_animation_get_blend_time(bool other, real minimum, bool changed, long set, long current_set)
{
	real result = 0.267f;

	if (set == 0x9000020 || set == 0x900001f || set == 0x90006b2)
		result = 0.1335f;
	if (changed || other)
		result = 0.267f;
	if (current_set == 0x400000c)
	{
		if (name_is_mirrored(set))
			result = 0.267f;
	}
	else if (name_is_mirrored(current_set) && (name_is_mirrored(set) || set == 0x400000c))
	{
		result = 0.267f;
	}
	return result > minimum ? result : minimum;
}

// Clears the unit's animation control: its overlays, fades, eye nodes and weapon names.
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
	control->first_eye_node_index = (short)render_model_find_named_entry(definition->model_tag_index, 0x80001a2);
	control->second_eye_node_index = (short)render_model_find_named_entry(definition->model_tag_index, 0x90001a3);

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

// Changes the mode, weapon and name of the unit's base animation, with blending, and renews its overlays.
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
		if (current_set == set || set == 0x7000101)
			flags |= 0x20;
		else if (current_set == mirrored_name_get(set))
			flags |= 0x40;
	}
	if (unit->player_index != NONE && !g_unit_player_animation_transitions_enabled)
		flags |= 0x200;
	if (mode == 0x7000101 && set == 0x7000101)
		result = true;
	else
		result = state->animation_set(mode, weapon_class, weapon_type, set, flags, 0x3f);
	if (result)
	{
		bool mode_changed = old_mode != mode && mode != 0x7000101 || force;
		bool set_changed = current_set != set && set != 0x7000101 || force;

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

// Stops the overlay or base animation with the given name and tells whether it was playing.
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
	else if (control->channel_bc.set_id == name)
	{
		control->channel_bc.clear();
		object_blend_node_orientations(unit_index, 0.267f);
		result = true;
	}
	else
	{
		long first, second;
		if (unit_animation_get_current_names(unit_index, &first, &second) && second == name)
		{
			unit_animation_base_change(unit_index, 0x7000101, 0x7000101, 0x7000101, 0x7000001, 0.0f, false, 0);
			result = true;
		}
	}
	return result;
}

/* kept out of line: retail calls it from every caller */
__declspec(noinline) bool __stdcall unit_animation_play_name(long unit_index, long name, real blend, c_animation_channel **output, long mode);

// Plays a named animation as an overlay, or as the base animation, and gives the channel it plays on.
// @retail 0x113e90
bool __stdcall unit_animation_play_name(long unit_index, long name, real blend, c_animation_channel **output, long mode)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	c_animation_channel *channel = mode == 3 ? &control->channel_bc : &control->action_channel;
	long weapon_type;
	long weapon_class = 0x7000101;
	weapon_type = 0x7000101;
	if (mode == 1 || mode == 3)
	{
		weapon_class = 0x400054b;
		weapon_type = control->weapon_type;
	}
	else if (mode == 2 && state->current_weapon_class == 0x400054b)
	{
		weapon_class = control->weapon_class;
		weapon_type = 0x7000101;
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
		if (blend > 0.0f && can_blend && channel->is_unflagged0())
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
	if (unit_animation_base_change(unit_index, 0x7000101, 0x7000101, 0x7000101, name, blend, false, 0))
	{
		if (output)
			*output = &UNIT_ANIMATION_STATE(unit)->channels[0];
		return true;
	}
	return false;
}



// Changes the mode and name of the unit's base animation and keeps its weapon.
// @retail 0x10f5c0
bool unit_animation_set_mode(long unit_index, real blend, long flags, long mode, long set)
{
	return unit_animation_base_change(unit_index, mode, 0x7000101, 0x7000101, set, blend, false, flags);
}

/* the name of the state the unit's animation is in, NONE while it plays nothing */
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

// Switches the unit's animations to a weapon, or takes a second weapon into or out of its other hand.
// @retail 0x10fd40
bool unit_animation_set_weapon(long unit_index, long weapon_type, long weapon_class, bool flag)
{
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	long old_weapon_class = state->current_weapon_class;
	long old_weapon_type = state->current_weapon_type;
	bool take_other = !flag && weapon_type != 0x7000001;
	bool drop_other = !flag && weapon_type == 0x7000001;

	if (TEST_FIELD_BIT(unit->animation_frozen))
		return true;

	long type = weapon_type;
	if (take_other)
	{
		weapon_class = 0x400054b;
		type = 0x7000101;
	}
	else if (drop_other)
	{
		weapon_class = control->weapon_class;
		type = 0x7000101;
	}

	bool result = state->animation_set(0x7000101, weapon_class, type, 0x7000101, 0x26, 0x3f);
	if (result)
	{
		bool class_changed = old_weapon_class != weapon_class && weapon_class != 0x7000101;
		bool type_changed = old_weapon_type != type && type != 0x7000101;

		if (class_changed || type_changed)
		{
			real seconds = unit_animation_get_blend_time(true, 0.0f, false, state->current_set, state->current_set);

			channel_refresh_if_valid(state, &control->action_channel, 0x7000101, 0x7000101);
			channel_refresh_if_valid(state, &control->channel_dc, 0x7000101, 0x7000101);
			if (seconds > 0.0f && !(bool)(((dword)(short)state->flags >> 4) & 1))
				object_blend_node_orientations(unit_index, seconds);
			if (take_other)
			{
				control->weapon_class = old_weapon_class;
				control->weapon_type = weapon_type;
				control->channel_bc.clear();
				result = channel_refresh_if_valid(state, &control->channel_bc, 0x400054b, control->weapon_type);
			}
			else if (drop_other)
			{
				control->channel_bc.clear();
				control->weapon_type = NONE;
				control->weapon_class = NONE;
			}
			unit_animation_find_overlays(unit_index);
		}
	}
	return result;
}

// Plays a named animation of any graph on the unit, as its base animation or as an overlay.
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

			unit_end_scripted_animation(unit_index, 0x7000101);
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

real animation_blend_get_weight(s_blend_counter const *slot);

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
	if (unit->parent_index != NONE && *(short *)((byte *)unit + 0x1fc) != NONE)
	{
		result = true;
		if (unit_animation_is_seat_entry(unit_index))
			result = false;
		else
		{
			switch (UNIT_ANIMATION_STATE(unit)->current_set)
			{
			case 0x400004a: case 0x400076c: case 0x400076d:
			case 0x50000c3: case 0x5000768: case 0x5000769: case 0x500076a: case 0x500076b:
			case 0x600008c: case 0x700076e: case 0x80000c4: case 0x800076f:
			case 0xa000767: case 0xc000043: case 0xd00002b: case 0xd000042:
			case 0xe00002a: case 0xe00003b: case 0xe0000c3: case 0xf00003a:
				result = false;
			}
		}
		if (!unit_animation_allows_layer(unit_index, 2))
			result = false;
	}
	return result;
}


// Tells whether the unit's animations let its limbs be pulled to the weapon it holds.
// @retail 0x1112f0
bool unit_animation_can_hold_weapon(long unit_index)
{
	bool result = true;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	switch (control->action_channel.set_id)
	{
	case NONE: case 0x500000a: case 0x6000006: case 0x6000007:
	case 0x9000004: case 0x9000005: case 0x9000008: case 0x9000009:
	case 0xa000040: case 0xa0005b9: case 0xa0005bb: case 0xb0005b2:
	case 0xc000073: case 0xc000075: case 0xc000077: case 0xc0006b3: case 0xc0006cd:
	case 0xe000038: case 0xe000607: case 0xe000608: case 0xe000609: case 0xe00060a: case 0xe00067d:
	case 0x11000074: case 0x11000076: case 0x130005bc: case 0x140005b3:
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
		case 0x400004a: case 0x600008c: case 0xa00003e: case 0xb000059: case 0xb00005a:
		case 0xc000043: case 0xc000058: case 0xc00005b: case 0xd00003f: case 0xd000042:
		case 0xe00003b: case 0xe0000c2: case 0xf00003a: case 0x1000003c:
			result = false;
		}
	}
	if (!unit_animation_allows_layer(unit_index, 3))
		result = false;
	return result;
}


bool unit_animation_is_changing_seat(long unit_index);
long unit_inventory_weapon_index(long unit_index, short weapon_index);

// whether the unit's current animation state and overlay let it be interrupted now (the state name and the
// overlay against fixed sets; the interruptibility and weapon-depletion flags when the unit is controlled). Each
// hand query looks the unit up again through its own copy of the object pool, as retail does.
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
	bool depleted = false;
	bool interruptible = false;
	if (controlling != NONE)
	{
		s_record_pool *first_objects = g_object_headers;
		long first = unit_action_pool_hand_weapon_get(first_objects, unit_index, 0);
		if (first != NONE)
			depleted = *(short *)((byte *)UNIT_ANIMATION_OBJECT(first) + 0x17c) <= 0;
		s_record_pool *second_objects = g_object_headers;
		long second = unit_action_pool_hand_weapon_get(second_objects, unit_index, 1);
		if (second != NONE && *(short *)((byte *)UNIT_ANIMATION_OBJECT(second) + 0x17c) > 0)
			depleted = false;
		if (state->channels[0].triggered_events & 0x10)
			interruptible = true;
	}
	if (unit_animation_is_changing_seat(unit_index))
		result = true;
	else
	{
		switch (name)
		{
		case 0x400004a:
		case 0x400076c:
		case 0x400076d:
		case 0x50000c3:
		case 0x5000768:
		case 0x5000769:
		case 0x500076a:
		case 0x500076b:
		case 0x600005f:
		case 0x600008c:
		case 0x60000cc:
		case 0x60000cd:
		case 0x60006ac:
		case 0x700002c:
		case 0x7000543:
		case 0x700076e:
		case 0x80000c4:
		case 0x800076f:
		case 0x9000011:
		case 0x9000012:
		case 0xa000010:
		case 0xa000013:
		case 0xa00002d:
		case 0xa00003e:
		case 0xa00022d:
		case 0xa000767:
		case 0xb00002e:
		case 0xb00022e:
		case 0xb0005b8:
		case 0xc000043:
		case 0xc0005b7:
		case 0xd00002b:
		case 0xd000042:
		case 0xd00022c:
		case 0xe00002a:
		case 0xe00003b:
		case 0xe0000c3:
		case 0xf00003a:
		case 0x1000003c:
			result = !interruptible;
			break;
		case 0x500000a:
		case 0x5000024:
		case 0xa000040:
		case 0xa0005b9:
		case 0xb0005b2:
		case 0xc000073:
		case 0xc000075:
		case 0xc000077:
		case 0xc0006b3:
		case 0xc0006cd:
		case 0xd000021:
		case 0xe000038:
		case 0xe00067d:
		case 0x1000006c:
		case 0x11000074:
		case 0x11000076:
		case 0x140005b3:
			result = !depleted;
			break;
		}
	}
	switch (overlay)
	{
	case 0xa00022d:
	case 0xb00022e:
	case 0xd00022c:
		result = !interruptible;
		break;
	case 0x500000a:
	case 0xa000040:
	case 0xa0005b9:
	case 0xb0005b2:
	case 0xc000073:
	case 0xc000075:
	case 0xc000077:
	case 0xc0006b3:
	case 0xc0006cd:
	case 0xd000021:
	case 0xe000038:
	case 0xe00067d:
	case 0x1000006c:
	case 0x11000074:
	case 0x11000076:
	case 0x140005b3:
		result = !depleted;
		break;
	}
	return result;
}


// whether a requested animation may replace the unit's current one (the state name and the overlay against fixed
// sets of requests). Each hand query looks the unit up again through its own copy of the object pool, as retail
// does, and both flags start from one cleared value.
// @retail 0x1103a0
bool __stdcall unit_animation_can_change_to(long unit_index, long requested, bool allow)
{
	s_record_pool *first_objects = g_object_headers;
	s_record_pool *second_objects = g_object_headers;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	s_unit_animation_control *control = UNIT_ANIMATION_CONTROL(unit);
	s_animation_state *state = UNIT_ANIMATION_STATE(unit);
	bool result = true;
	byte cleared = false;
	bool depleted = cleared;
	bool interruptible = cleared;
	if (unit->player_index != NONE)
	{
		long first = unit_action_pool_hand_weapon_get(first_objects, unit_index, 0);
		if (first != NONE)
			depleted = *(short *)((byte *)UNIT_ANIMATION_OBJECT(first) + 0x17c) <= 0;
		long second = unit_action_pool_hand_weapon_get(second_objects, unit_index, 1);
		if (second != NONE && *(short *)((byte *)UNIT_ANIMATION_OBJECT(second) + 0x17c) > 0)
			depleted = false;
		if (state->channels[0].triggered_events & 0x10)
			interruptible = true;
	}
	if (unit_animation_is_seat_entry(unit_index))
		result = interruptible;
	else
	{
		switch (state->current_set)
		{
		case 0x400004a:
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
		case 0x700002c:
		case 0x7000543:
		case 0x700076e:
		case 0x800076f:
		case 0xa00003e:
		case 0xa00022d:
		case 0xa000767:
		case 0xb00022e:
		case 0xd000021:
		case 0xd00002b:
		case 0xd00022c:
		case 0xe00002a:
		case 0xe0000c3:
		case 0x1000006c:
			if (requested != 0x600008c)
				result = interruptible;
			break;
		case 0x500000a:
		case 0x5000024:
		case 0xa000040:
		case 0xa0005b9:
		case 0xb0005b2:
		case 0xc000073:
		case 0xc000075:
		case 0xc000077:
		case 0xc0006b3:
		case 0xc0006cd:
		case 0xe000038:
		case 0xe00067d:
		case 0x11000074:
		case 0x11000076:
		case 0x140005b3:
			result = depleted;
			break;
		case 0x50000c3:
		case 0x80000c4:
			result = interruptible;
			break;
		case 0x600008c:
			switch (requested)
			{
			case 0x600008d: case 0x600008e: case 0x900001f: case 0x9000020: case 0x90006b2:
			case 0xc000043: case 0xd000042:
				result = true;
				break;
			default:
				result = interruptible;
				break;
			}
			break;
		case 0x600008d:
		case 0x600008e:
		case 0xc000043:
		case 0xd000042:
			result = requested == 0xc000043 || requested == 0xd000042 ? true : interruptible;
			break;
		case 0x60000cc:
		case 0x60000cd:
		case 0x60006ac:
		case 0x9000011:
		case 0x9000012:
		case 0x90006b2:
		case 0xa000010:
		case 0xa000013:
		case 0xa00002d:
		case 0xb00002e:
			result = interruptible;
			break;
		case 0x700005c:
		case 0x700005d:
		case 0x800061e:
		case 0x900000e:
		case 0xa00000f:
			if (requested == 0x400000c)
				result = allow;
			break;
		case 0x800001c:
		case 0xa00001d:
		case 0xb0005b8:
		case 0xc0005b7:
		case 0xe00003b:
		case 0xf00003a:
			result = false;
			break;
		}
	}
	bool overlay_interruptible = false;
	if (unit->player_index != NONE && (control->action_channel.triggered_events & 0x10))
		overlay_interruptible = true;
	switch (control->action_channel.set_id)
	{
	case 0xa00022d:
	case 0xb00022e:
	case 0xd00022c:
		switch (requested)
		{
		case 0x400000c:
		case 0x600008c:
		case 0x900000e:
		case 0x9000015:
		case 0x9000016:
		case 0x900001f:
		case 0x9000020:
		case 0x90006b2:
		case 0xa00000f:
		case 0xa000014:
		case 0xa000017:
			result = true;
			break;
		default:
			result = overlay_interruptible;
			break;
		}
		break;
	case 0x500000a:
	case 0xa000040:
	case 0xa0005b9:
	case 0xb0005b2:
	case 0xc000073:
	case 0xc000075:
	case 0xc000077:
	case 0xc0006b3:
	case 0xc0006cd:
	case 0xd000021:
	case 0xe000038:
	case 0xe00067d:
	case 0x1000006c:
	case 0x11000074:
	case 0x11000076:
	case 0x140005b3:
		switch (requested)
		{
		case 0x400000c:
		case 0x600008c:
		case 0x900000e:
		case 0x9000015:
		case 0x9000016:
		case 0x900001f:
		case 0x9000020:
		case 0x90006b2:
		case 0xa00000f:
		case 0xa000014:
		case 0xa000017:
			result = true;
			break;
		default:
			result = depleted;
			break;
		}
		break;
	}
	return result;
}

extern point2f *g_real_math_zero_euler2d;
struct s_unit_seat_definition;
s_unit_seat_definition *unit_get_seat_definition(long unit_index);
bool unit_animation_control_channel_playing(long object_index);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);

bool unit_is_dual_wielding(long unit_index);
PRIVATE __forceinline bool unit_channel_has_animation(c_animation_channel const *arg_0);

PRIVATE __forceinline bool aim_angle_is_near_zero(real value)
{
	return fabs(value) < 0.0001f;
}

PRIVATE __forceinline void unit_aim_fade_set_active(s_unit_animation_slot *slot, bool active)
{
	animation_blend_counter_set((s_blend_counter *)slot, active, active ? 0.267f : 0.1335f);
}

PRIVATE __forceinline bool aim_pose_has_effect(real weight, bool centered)
{
	return weight < 0.9999f || !centered;
}

PRIVATE __forceinline void aim_overlay_get_angle_limits(s_aiming_screen const *screen, real *bounds)
{
	bounds[0] = 0.0f - screen->right_frame_count * screen->right_yaw_per_frame;
	bounds[1] = screen->left_frame_count * screen->left_yaw_per_frame;
	bounds[2] = 0.0f - screen->down_frame_count * screen->down_pitch_per_frame;
	bounds[3] = screen->up_frame_count * screen->up_pitch_per_frame;
}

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

// Lays the action, aiming, look, motion and weapon overlays over the unit's base animation.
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
	if (unit_channel_has_animation(&control->channel_bc))
		control->channel_bc.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
	if (unit_channel_has_animation(&control->channel_dc))
	{
		s_unit_seat_definition *seat = unit_get_seat_definition(unit_index);
		if (unit_animation_control_channel_playing(unit_index) && seat && *(real *)((byte *)seat + 0x1c) > 0.0f)
			control->channel_dc.sample(render_model, *(real *)((byte *)seat + 0x1c), node_mask, node_count, transforms, 0, unit_index);
		else
			control->channel_dc.sample(render_model, 1.0f, node_mask, node_count, transforms, 0, unit_index);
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
		if (*(real *)((byte *)unit + 0x208) > 0.0f &&
			!UNIT_ANIMATION_CONTROL(UNIT_ANIMATION_OBJECT(unit_index))->periodic_animation.valid())
		{
			c_animation_in_graph id = state->overlay_default_get();
			if (id.valid() && state->channel_play(&channel, id, flags))
				channel.sample(render_model, *(real *)((byte *)unit + 0x208), node_mask, node_count, transforms, 0, unit_index);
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
				c_animation_in_graph first = control->animation_fc;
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
						if ((state->current_set == 0x700005c || state->current_set == 0x700005d) && !unit_animation_state_finished(state))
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
				if (*(char *)((byte *)unit + 0x212) != NONE || unit->player_index != NONE)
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
		unit_weapon_view_get(unit_index)->next_weapon_index != NONE) == false)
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

// Fades the reach of the unit's limbs in or out and pulls them to its vehicle and its weapon.
// @retail 0x1130f0
void __stdcall unit_adjust_node_matrices(long unit_index, long node_count, transform4x3f *nodes)
{
	// Retail keeps the object argument on the stack.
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
		if (*(char *)((byte *)unit + 0x212) != NONE && state->current_weapon_class != NONE && state->current_weapon_type != NONE)
		{
			long held = unit_inventory_weapon_index(unit_index, *(char *)((byte *)UNIT_ANIMATION_OBJECT(unit_index) + 0x212));
			unit_animation_hold_weapon(unit_index, held, node_count, nodes);
			control->flag0 = false;
		}
	}
}

short unit_dialogue_get_fallback_entry(short index);
bool unit_dialogue_can_start(long unit_index, short entry_index, short priority, long *previous, long *tag_index);
void unit_dialogue_start(long unit_index, void const *request);

struct s_unit_dialogue_request_target
{
	short marker;
	short unknown02;
	long object_index;
	long flags;
	byte unknown0c[0x1c - 0xc];
};

struct s_unit_dialogue_request
{
	short priority;
	short entry_index;
	long definition_index;
	short unknown08;
	short delay;
	s_sound_permutation_reference permutation;
	short unknown0e;
	long sound_index;
	s_unit_dialogue_request_target extra;
};

__declspec(noinline) bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);

/* The request's definition is a local of its own; the priority argument is kept in a register from entry, so the
   local takes the argument's stack home. */
// @retail 0x114b60
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra)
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
			request.definition_index = definition_index;
			request.delay = dialogue_seconds_to_ticks(0.25f);
			request.sound_index = NONE;
			if (extra)
			{
				memcpy(&request.extra, extra, sizeof(request.extra));
			}
			else
			{
				request.extra.marker = NONE;
				request.extra.object_index = NONE;
				request.extra.flags = 0;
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
	return unit_submit_entry_request(fallback_index, entry_index, unit_index, priority, extra);
}

real random_draw_fraction(dword *seed);
void unit_get_flinch_severity(long unit_index, long *result, real a, real b);

// Makes a unit cry out when hurt or killed, choosing the line by the kind and strength of the damage.
// @retail 0x1147e0
bool unit_dialogue_react_to_damage(long unit_index, bool a, real b, real c, long definition_index, bool hard)
{
	bool result = false;
	char outside = 0;
	short priority;
	short entry;
	long tag_index;
	bool local_0 = hard;
	bool local_1 = a;
	// Retail preserves the object argument on the stack throughout the request.
	long const *unit_reference = &unit_index;
	unit_index = *unit_reference;
	s_unit_animation_object *unit = UNIT_ANIMATION_OBJECT(unit_index);
	byte *state = (byte *)unit + *(short *)((byte *)unit + 0x342);
	short type = 0;
	bool special = false;
	if (definition_index != NONE)
	{
		byte *definition = TAG_BYTES(definition_index);
		type = *(short *)(definition + 0x12);
		special = (*(dword *)(definition + 0x14) >> 7) & 1;
	}
	short selection;
	if (local_0)
	{
		long actor_index = *(long *)((byte *)unit + 0x12c);
		bool strong = false;
		if (actor_index != NONE)
			strong = *(short *)((byte *)g_actors->data + (actor_index & 0xffff) * 0x888 + 0x86) >= 5;
		else if (*(real *)((byte *)unit + 0x100) > b + 0.2f)
			strong = true;
		if (type == 7 || special)
			selection = 3;
		else if (type == 1)
			selection = g_current_game_options->mode != 4;
		else if (type == 3 || type == 4 || type == 9)
			selection = 2;
		else if (!strong && type == 6)
			selection = 5;
		else
			selection = local_1 ? 4 : 0;
	}
	else
	{
		if (*(short *)(state + 0x42))
			goto local_2;
		local_1 = *(real *)((byte *)unit + 0x100) > 0.0f;
		long range;
		unit_get_flinch_severity(unit_index, &range, c, b);
		outside = range == 2;
		if (type == 1)
			selection = 11;
		else if (outside)
		{
			if (local_1)
				selection = random_draw_fraction(&g_random_seeds->deterministic_seed) < 0.6667f ? 8 : 9;
			else
				selection = 10;
		}
		else
		{
			if (*(short *)(state + 0x40) || *(short *)(state + 0x3e) >= 3)
				goto local_2;
			if (*(short *)(state + 0xc) && !(random_draw_fraction(&g_random_seeds->deterministic_seed) < 0.4f))
				goto local_2;
			selection = local_1 ? 7 : 10;
		}
	}
	tag_index = NONE;
	priority = local_0 ? 15 : 12;
	entry = unit_dialogue_get_fallback_entry(selection);
	if (entry != NONE && unit_dialogue_can_start(unit_index, entry, priority, NULL, &tag_index))
	{
		s_unit_dialogue_request request;
		memset(&request, 0, sizeof(request));
		request.priority = priority;
		request.entry_index = entry;
		request.definition_index = tag_index;
		request.delay = dialogue_seconds_to_ticks(0.25f);
		request.sound_index = NONE;
		request.extra.marker = NONE;
		request.extra.object_index = NONE;
		request.extra.flags = 0;
		unit_dialogue_start(unit_index, &request);
		result = true;
		if (outside)
			*(short *)(state + 0x42) = dialogue_seconds_to_ticks(2.0f);
		else
		{
			*(short *)(state + 0x40) = dialogue_seconds_to_ticks(0.5f);
			*(short *)(state + 0x3c) = dialogue_seconds_to_ticks(1.5f);
			if (++*(short *)(state + 0x3e) == 3)
				*(short *)(state + 0x40) = dialogue_seconds_to_ticks(2.0f);
		}
	}
local_2:
	return result;
}


void vocalization_on_playback_start(long record_index, long object_index, short type, long const *target);

// Makes a sound that has just started on the unit its current spoken line.
// @retail 0x114710
void __stdcall unit_dialogue_adopt_sound(long arg_0, long arg_1, long arg_2)
{
    s_unit_animation_object *local_0 = UNIT_ANIMATION_OBJECT(arg_0);
    byte *local_1 = (byte *)local_0 + *(short *)((byte *)local_0 + 0x342);
    s_unit_dialogue_request local_2;
    memset(&local_2, 0, sizeof(local_2));
    local_2.priority = 14;
    local_2.entry_index = NONE;
    local_2.definition_index = arg_1;
    local_2.delay = dialogue_seconds_to_ticks(0.8f);
    local_2.sound_index = NONE;
    local_2.extra.marker = NONE;
    local_2.extra.object_index = NONE;
    local_2.extra.flags = 0;
    unit_dialogue_start(arg_0, &local_2);
    if (*(long *)(local_1 + 0x10) == arg_1)
    {
        *(long *)(local_1 + 0x54) = arg_2;
        local_1[0x48] = 1;
        vocalization_on_playback_start(NONE, arg_0, NONE, (long const *)(local_1 + 0x20));
    }
}


long players_first_active_local_player();
__declspec(noinline) s_player_state *camera_observer_player_get_view_state(long arg_0);
bool bit_vector_has_bit(dword const *arg_0, long arg_1);

// Turns the unit's two eye nodes toward its look point, or toward the local player's view.
// @retail 0x1132f0
void unit_eyes_look_at_target(long arg_0, dword const *arg_1, long arg_2, transform4x3f *arg_3)
{
    (void)&arg_1;
    (void)&arg_2;
    (void)&arg_3;
    if (unit_eyes_can_look(arg_0))
    {
        s_unit_animation_object *local_0 = UNIT_ANIMATION_OBJECT(arg_0);
        point3f const *local_1;
        union
        {
            long motion_sample;
            char unit_input_flags[4];
        } local_6;
        local_6.motion_sample = local_0->input_bits;
        if ((local_6.unit_input_flags[1] & (char)0x80) != 0)
            local_1 = (point3f *)((byte *)local_0 + 0x1a4);
        else
        {
            if (!(local_0->eye_tracking_flags & 1))
                return;
            long local_2 = players_first_active_local_player();
            if (local_2 == NONE)
                return;
            local_1 = (point3f const *)camera_observer_player_get_view_state(local_2);
        }
        if (local_1)
        {
            s_object_marker local_3;
            if (object_find_markers(arg_0, 0x4000095, &local_3, 1, false) > 0)
            {
                char local_4 = local_0->first_eye_node_index;
                if (local_4 >= 0 && local_4 < arg_2 && (!arg_1 || bit_vector_has_bit(arg_1, local_4)))
                    node_matrix_turn_toward_point(&arg_3[local_4], local_1, &local_3.matrix);
                char local_5 = local_0->second_eye_node_index;
                if (local_5 >= 0 && local_5 < arg_2 && (!arg_1 || bit_vector_has_bit(arg_1, local_5)))
                    node_matrix_turn_toward_point(&arg_3[local_5], local_1, &local_3.matrix);
            }
        }
    }
}

struct s_sound_label_play;
struct s_dialogue_sound_play
{
    long label;
    long tag_index;
    real scale;
    void const *permutation;
};

void sound_choose_permutation(long arg_0, s_sound_permutation_reference *arg_1, bool *arg_2);
long sound_play_on_marker(long arg_0, long arg_1, s_sound_label_play const *arg_2);
void __stdcall vocalization_notify_listeners(short arg_1, long arg_0, long arg_2, void *arg_3);
void vocalization_queue_remove_record(long arg_0, long arg_1);

// Counts down the unit's spoken line: starts its sound after a delay, tells listeners and ends it.
// @retail 0x114c60
void unit_dialogue_spoken_line_advance(long arg_0)
{
    s_unit_animation_object *local_0 = UNIT_ANIMATION_OBJECT(arg_0);
    byte *local_1 = (byte *)local_0 + *(short *)((byte *)local_0 + 0x342);
    short local_2 = *(short *)(local_1 + 0x3c);
    if ((short)local_2 > 0)
    {
        local_2--;
        *(short *)(local_1 + 0x3c) = (short)local_2;
        if (!(short)local_2)
        {
            short local_3 = *(short *)(local_1 + 0x3e);
            if ((short)local_3 > 0)
            {
                *(short *)(local_1 + 0x3e) = (short)(local_3 - 1);
                *(short *)(local_1 + 0x3c) = dialogue_seconds_to_ticks(1.5f);
            }
        }
    }
    short local_4 = *(short *)(local_1 + 0x42);
    if ((short)local_4 > 0)
        *(short *)(local_1 + 0x42) = (short)(local_4 - 1);
    short local_5 = *(short *)(local_1 + 0x40);
    if ((short)local_5 > 0)
        *(short *)(local_1 + 0x40) = (short)(local_5 - 1);
    if (*(short *)(local_1 + 0xc) > 0)
    {
        if (!local_1[0x48])
        {
            long local_6 = *(long *)(local_1 + 0x10);
            if (local_6 != NONE)
            {
                long local_7 = *(long *)(local_1 + 8);
                if (*(long *)(local_1 + 0x1c) == NONE)
                    sound_choose_permutation(local_6, (s_sound_permutation_reference *)(local_1 + 0x18), NULL);
                s_dialogue_sound_play local_8;
                local_8.tag_index = *(long *)(local_1 + 0x10);
                local_8.scale = 1.0f;
                local_8.label = local_7;
                local_8.permutation = local_1 + 0x18;
                *(long *)(local_1 + 0x54) = sound_play_on_marker(arg_0, 0x4000095, (s_sound_label_play const *)&local_8);
            }
            vocalization_on_playback_start(*(long *)(local_1 + 0x1c), arg_0, *(word *)(local_1 + 0xe), (long const *)(local_1 + 0x20));
            local_1[0x48] = true;
        }
        short local_9 = *(short *)(local_1 + 0x4e);
        if ((short)local_9 > 0)
            *(short *)(local_1 + 0x4e) = (short)(local_9 - 1);
        short local_10 = *(short *)(local_1 + 0x4c);
        if ((short)local_10 > 0)
        {
            local_10--;
            *(short *)(local_1 + 0x4c) = (short)local_10;
            if (!(short)local_10)
                *(long *)(local_1 + 0x54) = NONE;
        }
        else
        {
            if (!local_1[0x4a])
                local_1[0x4a] = true;
            short local_11 = *(short *)(local_1 + 0x50);
            if ((short)local_11 > 0)
                *(short *)(local_1 + 0x50) = (short)(local_11 - 1);
        }
    }
    if (*(short *)(local_1 + 0xc) > 0 && !*(short *)(local_1 + 0x4e) && !local_1[0x49])
    {
        vocalization_notify_listeners(*(short *)(local_1 + 0xe), *(long *)(local_1 + 0x1c), arg_0, local_1 + 0x20);
        local_1[0x49] = true;
    }
    if (*(short *)(local_1 + 0xc) > 0 && !*(short *)(local_1 + 0x4c) && !*(short *)(local_1 + 0x50))
    {
        if (!local_1[0x49])
        {
            vocalization_notify_listeners(*(short *)(local_1 + 0xe), *(long *)(local_1 + 0x1c), arg_0, local_1 + 0x20);
            local_1[0x49] = true;
        }
        if (*(long *)(local_1 + 0x1c) != NONE)
            vocalization_queue_remove_record(arg_0, *(long *)(local_1 + 0x1c));
        *(short *)(local_1 + 0xc) = 0;
    }
    real local_12 = 0.0f - *(real *)((byte *)local_0 + 0x208);
    if (-0.1f > local_12)
        local_12 = -0.1f;
    else if (local_12 > 0.1f)
        local_12 = 0.1f;
    *(real *)((byte *)local_0 + 0x208) += local_12;
}

long unit_animation_mode_from_stance(long arg_0, bool arg_1, bool arg_2);
void __stdcall object_play_animation_event(long arg_0, real arg_1, s_animation_frame_event const *arg_2);
void unit_action_on_animation_event(long arg_0, long arg_1, long arg_2, long arg_3);
void unit_action_on_animation_end(long arg_0, long arg_1, long *arg_2, long *arg_3);
bool object_is_settling_after_creation(long arg_0);
void c_animation_channel_data_get(c_animation_channel const *arg_0, s_animation_data *arg_1);
long bit_vector_count_bits(dword const *arg_0, long arg_1);
transform4x3f *object_compute_world_transform(long arg_0, transform4x3f *arg_1);
void c_animation_channel_node_position_get(c_animation_channel const *arg_0, point3f *arg_1, real arg_2, short arg_3);
point3f *transform4x3f_apply_point(transform4x3f const *arg_0, point3f const *arg_1, point3f *arg_2);
transform4x3f *object_node_transform(long arg_0, short arg_1);
void biped_clear_landing(long arg_0);
void biped_apply_animation_offset(long arg_0, vector3f const *arg_1, bool arg_2);
bool simulation_object_is_client_copy(long arg_0);
void __stdcall damage_destroy_object(long arg_0);
void weapon_request_animations(long arg_0, long arg_1);
void object_blend_node_orientations(long arg_0, real arg_1);
bool unit_animation_periodic_layer_update(long arg_0);
bool unit_animation_channel_blend_update(long arg_0);
long g_unit_animation_request_counter;

PRIVATE __forceinline bool unit_channel_has_animation(c_animation_channel const *arg_0)
{
    return arg_0->graph_tag_index != NONE && arg_0->animation_id.index != NONE;
}

/* whether the state's animations are held where they are */
static inline bool animation_state_frozen(s_animation_state const *state)
{
    return (bool)(state->flags & 1);
}

/* whether the channel's animation is still running: advancing, and at neither its end nor its hold frame */
static inline bool animation_channel_running(c_animation_channel const *channel)
{
    return (channel->flags & 1) && !(channel->status_flags & 9);
}

// Advances the unit's base animation and overlays, and picks what follows when one of them ends.
// @retail 0x111650
bool __stdcall unit_animation_advance_channels(long arg_0, long *arg_1)
{
    s_unit_animation_object_header *header = &((s_unit_animation_object_header *)g_object_headers->data)[arg_0 & 0xffff];
    s_unit_animation_object *local_0 = header->object;
    s_unit_animation_control *local_1 = UNIT_ANIMATION_CONTROL(local_0);
    s_animation_state *local_2 = UNIT_ANIMATION_STATE(local_0);
    s_unit_animation_definition *local_3 = (s_unit_animation_definition *)TAG_BYTES(local_0->definition_index);
    long local_4 = 0x7000101;
    long local_5 = 0x7000101;
    bool local_6 = false;
    bool local_7 = false;
    bool local_8 = false;
    long local_9 = 0;
    bool local_10 = unit_animation_layer_weights_advance(arg_0);
    if (arg_1[0] != NONE && arg_1[0])
        local_4 = arg_1[0];
    if (arg_1[1] != NONE && arg_1[1])
    {
        local_5 = arg_1[1];
        local_8 = ((bool *)arg_1)[8];
    }
    if (local_0->parent_index == NONE)
    {
        if (local_2->active_stance == 0x20001b3)
            local_4 = 0x20001b3;
        else if (TEST_FIELD_BIT(local_0->animation_frozen))
            local_4 = 0x6000086;
        else
        {
            byte *local_11 = (byte *)UNIT_ANIMATION_OBJECT(arg_0);
            if (*(short *)(local_11 + *(short *)(local_11 + 0x346) + 0x36))
                local_5 = 0x7000101;
            else
            {
                if (local_4 == 0x7000101)
                    local_4 = unit_animation_mode_from_stance(arg_0, ((bool *)arg_1)[9], false);
                if (*((byte *)local_0 + 0x1f4) > 0)
                    local_4 = 0x7000039;
                if (*(long *)((byte *)local_1 + 0x2c) != NONE)
                    local_4 = *(long *)((byte *)local_1 + 0x2c);
            }
        }
    }
    if (unit_channel_has_animation(&local_2->channels[0]))
    {
        byte *local_12 = (byte *)UNIT_ANIMATION_OBJECT(arg_0);
        local_2->update(object_play_animation_event, arg_0,
            (unsigned long)(long)*(short *)(local_12 + 0x110) >> 5,
            (s_blend_orientation *)(local_12 + *(short *)(local_12 + 0x10e)),
            (s_blend_orientation *)(local_12 + *(short *)(local_12 + 0x112)));
        long local_13 = local_2->active_stance;
        long local_14 = local_2->current_set;
        word active_flags = local_2->channels[0].triggered_events;
        if (active_flags)
            unit_action_on_animation_event(arg_0, local_14, active_flags, (word)local_2->channels[0].remaining_events);
        if (!(local_2->flags & 1) && animation_channel_running(&local_2->channels[0]) &&
            local_2->channels[0].animation_channel_get_clip()->frame_count > 1)
        {
            local_10 = true;
            if (local_2->channels[0].status_flags & 0xa)
            {
                long channel_flags = local_2->channels[0].flags;
                if ((channel_flags & 0x4000) && (channel_flags & 2))
                    local_6 = false;
                else if ((channel_flags & 0x4000) && !(local_1->flags & 0x100))
                {
                    local_2->flags |= 1;
                    local_6 = false;
                }
                else
                {
                    long local_15 = 0x7000101;
                    long local_16 = 0x7000101;
                    unit_action_on_animation_end(arg_0, local_14, &local_15, &local_16);
                    if (local_15 != 0x7000101 || local_16 != 0x7000101)
                    {
                        local_4 = local_15;
                        local_5 = local_16;
                        local_7 = true;
                    }
                    switch (local_14)
                    {
                    case 0x800001c:
                    case 0xa00001d:
                        if (!*((byte *)local_0 + 0xaa) && !object_is_settling_after_creation(arg_0))
                        {
                            long local_17 = ((s_biped_definition *)TAG_BYTES(UNIT_ANIMATION_OBJECT(arg_0)->definition_index))->biped.pelvis_node_index;
                            if (local_17 != NONE)
                            {
                                s_animation_data local_18;
                                c_animation_channel_data_get(&local_2->channels[0], &local_18);
                                vector3f local_19;
                                if (local_18.has_animated_position((short)local_17))
                                {
                                    long local_20 = bit_vector_count_bits((dword *)local_18.get_animated_position_flags(), local_17 + 1) - 1;
                                    transform4x3f local_21;
                                    object_compute_world_transform(arg_0, &local_21);
                                    point3f local_22;
                                    c_animation_channel_node_position_get(&local_2->channels[0], &local_22, 0.0f, (short)local_20);
                                    transform4x3f_apply_point(&local_21, &local_22, &local_22);
                                    transform4x3f *local_23 = object_node_transform(arg_0, (short)local_17);
                                    vector3d_from_points3d(&local_22, &local_23->position, &local_19);
                                }
                                else
                                    local_19 = *g_real_math_zero_vector3d;
                                biped_apply_animation_offset(arg_0, &local_19, local_5 != local_14 || local_4 != local_13);
                                local_6 = local_5 != local_14;
                            }
                        }
                        break;
                    case 0x700005c:
                    case 0x700005d:
                        if (unit_channel_has_animation(&local_2->channels[2]) && (local_2->channels[2].flags & 1))
                            local_2->channels[2].status_flags |= 1;
                        if (unit_channel_has_animation(&local_2->channels[0]) && (local_2->channels[0].flags & 1))
                            local_2->channels[0].status_flags |= 1;
                        if (unit_channel_has_animation(&local_2->channels[1]) && (local_2->channels[1].flags & 1))
                            local_2->channels[1].status_flags |= 1;
                        break;
                    case 0x900001f:
                    case 0x9000020:
                    case 0x90006b2:
                        if (!*((byte *)local_0 + 0xaa))
                        {
                            biped_clear_landing(arg_0);
                            local_6 = true;
                        }
                        break;
                    case 0xe0000c2:
                        unit_end_scripted_animation(arg_0, local_4);
                        local_7 = true;
                        break;
                    case 0xd000042:
                        local_6 = false;
                        break;
                    case 0xc000043:
                        {
                            bool local_24 = false;
                            if ((bool)((local_3->flags >> 1) & 1))
                            {
                                if (unit_animation_get_name(arg_0) != 0xd000042 || (*((byte *)local_0 + 0xc1) & 1))
                                    local_24 = true;
                            }
                            if (!simulation_object_is_client_copy(arg_0) && local_24)
                                damage_destroy_object(arg_0);
                            else
                            {
                                local_1->flags |= 4;
                                local_2->flags |= 1;
                            }
                        }
                        break;
                    }
                    if (!unit_animation_state_can_repeat(arg_0))
                    {
                        local_6 = true;
                        if (local_5 == 0x7000101)
                            local_5 = 0x400000c;
                    }
                    long local_25 = local_0->parent_index;
                    if (local_25 != NONE && unit_animation_is_seat_entry(arg_0))
                    {
                        s_unit_definition *local_26 = (s_unit_definition *)TAG_BYTES(UNIT_ANIMATION_OBJECT(local_25)->definition_index);
                        byte *local_27 = (byte *)local_26->unit.seats.address + *(short *)((byte *)local_0 + 0x1fc) * 0xb0;
                        if ((bool)((*(dword *)local_27 >> 11) & 1) && *(short *)(local_27 + 0x3e) != NONE)
                        {
                            local_9 = 4;
                            local_4 = 0x7000101;
                            local_5 = 0x400000c;
                        }
                    }
                }
            }
        }
    }
    bool local_28 = unit_channel_has_animation(&local_2->channels[0]);
    bool local_29 = false;
    bool local_30 = false;
    if (local_4 != local_2->active_stance && local_4 != 0x7000101)
        local_29 = true;
    if (local_5 != local_2->current_set && local_5 != 0x7000101)
        local_29 = true;
    if (local_6 || !local_28)
        local_30 = true;
    if ((local_29 && (local_7 || unit_animation_can_change_to(arg_0, local_5, local_8))) || local_30)
    {
        if (!unit_animation_base_change(arg_0, local_4, 0x7000101, 0x7000101, local_5, 0.0f, false, local_9 | 0x401))
        {
            if (((local_5 == 0x7000101 && local_2->current_set == 0x400000c) || local_5 == 0x400000c) && !(local_2->transition_flags & 1))
                local_2->channels_clear();
        }
        if (local_2->graph_tag_index != NONE && unit_channel_has_animation(&local_2->channels[0]) && !unit_animation_state_finished(local_2))
            local_10 = true;
    }
    else if (!((++g_unit_animation_request_counter ^ arg_0) & 0xf))
    {
        if (local_2->graph_tag_index != NONE && !(local_2->flags & 1))
            local_2->resources_request(local_2->active_stance, local_2->current_weapon_class, local_2->current_weapon_type, true, true);
        for (long local_32 = 0; local_32 < 4; local_32++)
        {
            long local_31 = ((long *)((byte *)local_0 + 0x218))[local_32];
            if (local_31 != NONE)
                weapon_request_animations(local_31, arg_0);
        }
    }
    if (!animation_state_frozen(local_2))
    {
        c_animation_channel *local_33 = &local_1->channel_dc;
        if (unit_channel_has_animation(local_33))
        {
            local_2->channel_update(local_33, object_play_animation_event, arg_0);
            if ((local_33->status_flags & 0xa) && TEST_FIELD_BIT(local_1->is_playing_hit_reaction))
            {
                local_33->clear();
                local_1->is_playing_hit_reaction = false;
                unit_animation_start_default_overlay(arg_0);
            }
            if (unit_channel_has_animation(local_33) && animation_channel_running(local_33))
                local_10 = true;
        }
    }
    if (!animation_state_frozen(local_2))
    {
        c_animation_channel *local_34 = &local_1->action_channel;
        if (unit_channel_has_animation(local_34))
        {
            local_2->channel_update(local_34, object_play_animation_event, arg_0);
            long local_35 = local_34->set_id;
            word active_flags = local_34->triggered_events;
            if (active_flags)
                unit_action_on_animation_event(arg_0, local_35, active_flags, (word)local_34->remaining_events);
            if (local_34->status_flags & 0xe)
            {
                long channel_flags = local_34->flags;
                if (!((channel_flags & 0x4000) && (channel_flags & 2)))
                {
                    if ((bool)((local_34->flags >> 14) & 1))
                        unit_end_scripted_animation(arg_0, local_2->active_stance);
                    unit_action_on_animation_end(arg_0, local_35, NULL, NULL);
                    if (local_34->set_id == local_35 && !unit_animation_overlay_holds_end(arg_0))
                    {
                        local_34->clear();
                        if (*((byte *)local_0 + 0xaa) != 1)
                            object_blend_node_orientations(arg_0, 0.267f);
                    }
                }
            }
            if (unit_channel_has_animation(local_34) && animation_channel_running(local_34))
                local_10 = true;
        }
    }
    if (!animation_state_frozen(local_2))
    {
        c_animation_channel *local_36 = &local_1->channel_bc;
        if (unit_channel_has_animation(local_36))
        {
            local_2->channel_update(local_36, object_play_animation_event, arg_0);
            long local_37 = local_36->set_id;
            word active_flags = local_36->triggered_events;
            if (active_flags)
                unit_action_on_animation_event(arg_0, local_37, active_flags, (word)local_36->remaining_events);
            if (local_36->status_flags & 0xe)
            {
                unit_action_on_animation_end(arg_0, local_37, NULL, NULL);
                if (local_36->set_id == local_37 && !unit_animation_overlay_holds_end(arg_0))
                {
                    local_36->clear();
                    if (*((byte *)local_0 + 0xaa) != 1)
                        object_blend_node_orientations(arg_0, 0.1335f);
                }
            }
            if (unit_channel_has_animation(local_36) && animation_channel_running(local_36))
                local_10 = true;
        }
    }
    local_10 |= unit_animation_periodic_layer_update(arg_0);
    local_10 |= unit_animation_channel_blend_update(arg_0);
    return local_10;
}

/* a unit action state, returned by value through the caller's temporary */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);
bool biped_is_airborne(long object_index);
const long g_unit_hit_animation_index_table[8] = { NONE, 0, 1, 2, 2, NONE, NONE, 3 };
const long g_unit_hit_animation_set_table[8] = { NONE, NONE, 0x600008c, 0xc000043, 0xc000043, 0xd000042, 0xc000043, 0xc000043 };
const long g_unit_hit_animation_mode_table[8] = { NONE, NONE, NONE, 0x6000086, 0x6000086, 0x6000086, 0x6000086, 0x6000086 };
const long g_unit_animation_hit_reaction_table[4] = { 0x600008b, 0x600008c, 0x600008d, 0x600008e };

/* the time a channel has played, in seconds (none when it plays nothing) */
static inline real channel_elapsed_seconds(c_animation_channel const *channel)
{
    real elapsed = 0.0f;

    if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
        elapsed = channel->frame_position * (1.0f / 30.0f);
    return elapsed;
}

// Plays the unit's flinch or death from a hit, by the strength of the hit and the side it came from.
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
        if (type < 3 &&
            (state->current_set != 0x600008c || !(channel_elapsed_seconds(&state->channels[0]) > definition->unit.hard_ping_interrupt_time)))
        {
            if (!unit_animation_can_change_to(unit_index, set, true) || unit_get_seat_definition(unit_index))
                force_overlay = true;
            else
            {
                if (unit_action_get_pose_mode(unit_index).value != 0 ||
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
        if (force_overlay)
        {
            if (animation == 0x600008c)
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
        overlay = &control->channel_dc;
        if (TEST_FIELD_BIT(control->is_playing_hit_reaction) && overlay->graph_tag_index != NONE &&
            overlay->animation_id.index != NONE &&
            definition->unit.soft_ping_interrupt_time >= overlay->frame_position * (1.0f / 30.0f))
            goto done;
    }
    long selected_set = set;
    if (selected_set != NONE)
    {
        long selected_mode = 0x7000101;
        long play_flags = 2;
        if (animation != NONE)
            play_flags = 14;
        if ((unit->parent_index == NONE || *(short *)((byte *)unit + 0x1fc) == NONE) && mode != NONE)
            selected_mode = mode;
        result = unit_animation_base_change(unit_index, selected_mode, 0x7000101, 0x7000101, selected_set, 0.0f, false, play_flags);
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
