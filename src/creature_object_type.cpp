// @flags /O2 /Gr /arch:SSE
/* CREATURE_OBJECT_TYPE.CPP: an object's forward vector in the world (the command
   scripts' command_script_update_facing calls it). object_get_world_position (simulation_entity_create.cpp)
   does the same for the position. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "real_math_types.h"
#include <string.h>
#include "object_markers.h"
#include "animation_state.h"
#include "object_queries.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"

/* the object as this reads it */
struct s_forward_flags
{
	union
	{
		word value;
		struct
		{
			word flag0 : 1;
			word is_playing_request : 1;
			word keeps_request_active : 1;
			word death_animation_finished : 1;
			word has_animation_motion : 1;
			word is_airborne : 1;
			word was_pushed : 1;
			word : 9;
		};
	};
};

struct s_forward_object
{
	long definition_index;
	byte unknown04[0x14 - 4];
	long parent_index;
	char parent_node;
	byte unknown19[0x30 - 0x19];
	point3f center;
	byte unknown3c[0x64 - 0x3c];
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown88[0x90 - 0x88];
	real vertical_velocity;
	vector3f angular_velocity;
	byte unknowna0[0xf0 - 0xa0];
	real shield_vitality;
	byte unknownf4[0x10a - 0xf4];
	word : 2;
	word frozen : 1;
	word : 13;
	byte unknown10c[0x116 - 0x10c];
	short nodes_offset;
	byte unknown118[0x12a - 0x118];
	short animation_state_offset;
	s_forward_flags flags;
	byte unknown12e[0x146 - 0x12e];
	char speed_mode;
	byte unknown147;
	vector3f control;
	vector3f requested_forward;
	vector3f requested_up;
	vector3f turn_velocity;
	real turn;
	char mode;
};

struct s_forward_object_header
{
	byte unknown0[8];
	s_forward_object *object;
};

// Tells whether the creature is still playing an animation that its control request asked for.
// @retail 0x118f70
byte creature_is_playing_request(long object_index)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	byte flags = (byte)object->flags.value;
	flags >>= 1;
	flags &= 1;
	return flags;
}

// Notes that the physics of another object acts on the creature, until its next update.
// @retail 0x119250
void creature_mark_pushed(long object_index)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_forward_flags *flags = &object->flags;
	flags->was_pushed = true;
}

/* sets or clears the given bits of an object's flags */
PRIVATE __forceinline void forward_flags_set(s_forward_flags *flags, word mask, bool enabled)
{
	if (enabled)
		flags->value |= mask;
	else
		flags->value &= ~mask;
}

__declspec(noinline) void creature_set_controlled(long object_index, bool enabled);

// Sets whether the creature follows its control request; a dead one never does.
// @retail 0x118fe0
void creature_set_controlled(long object_index, bool enabled)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	if (TEST_FIELD_BIT(object->frozen))
		enabled = false;
	forward_flags_set(&object->flags, 1, enabled);
}

__declspec(noinline) bool creature_is_moving(long object_index);

// Tells whether a living creature is in the air or moving by its own effort.
// @retail 0x119bc0
bool creature_is_moving(long object_index)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	bool result = false;
	if (!TEST_FIELD_BIT(object->frozen) && (TEST_FIELD_BIT(object->flags.is_airborne) || TEST_FIELD_BIT(object->flags.has_animation_motion)))
		result = true;
	return result;
}

struct s_creature_control_request
{
	long animation_mode;
	long animation_name;
	bool enabled;
	byte unknown09[2];
	bool force;
	byte unknown0c[0xc];
	vector3f forward;
	vector3f up;
};

__declspec(noinline) void creature_control_set_defaults(s_creature_control_request *request);

// Clears a control request to its defaults: idle, facing forward and upright.
// @retail 0x118f90
void creature_control_set_defaults(s_creature_control_request *request)
{
	memset(request, 0, sizeof(*request));
	request->animation_mode = 0x6000086;
	request->animation_name = 0x400000c;
	request->forward = *g_real_math_forward3d;
	request->up = *g_real_math_up3d;
}

// Picks the animation for the way a creature moves: rising, falling, idle or one of four directions.
// @retail 0x119500
void creature_choose_move_animation(long object_index, long state, s_creature_control_request *request)
{
	if (request->enabled)
	{
		s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
		if (TEST_FIELD_BIT(object->flags.is_airborne) && (object->mode == 1 || object->mode == 3) && object->parent_index == NONE)
		{
			if (object->vertical_velocity > 0.0f)
				request->animation_name = 0xd00003f;
			else
				request->animation_name = 0x800001e;
			return;
		}
		switch (state)
		{
		case 1: request->animation_name = 0x400000c; break;
		case 2: request->animation_name = 0xa000017; break;
		case 3: request->animation_name = 0x9000016; break;
		case 4: request->animation_name = 0xa000014; break;
		case 5: request->animation_name = 0x9000015; break;
		}
	}
}

void object_blend_node_orientations(long object_index, real seconds);

void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_store_velocities(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity, bool skip_update);
void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);
real vector3f_normalize_get_length(vector3f *vector);
void object_get_facing_vector(long object_index, vector3f *forward);
bool character_physics_steer_flight(long object_index, void const *settings_pointer, vector3f *facing, vector3f const *control,
	real threshold, real *turn);
void vector3f_turn_with_acceleration(vector3f *forward, vector3f const *target, real rate, vector3f *position, real max_angle, real scale);
void axes_from_forward_and_up(vector3f const *in, vector3f const *up, vector3f *forward, vector3f *left, vector3f *out);
real vector3f_angle_between(vector3f const *a, vector3f const *b);
void object_dispatch_moved(long object_index, long a, long b, long c);

struct s_creature_turning_definition
{
	byte unknown00[0xc4];
	real max_angle;
	real acceleration;
	real speed_scale;
	byte unknownd0[4];
	dword flags;
	byte unknownd8[0x13c - 0xd8];
	byte settings[1];
};

PRIVATE __forceinline void creature_get_world_up(long object_index, vector3f *up)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	if (object->parent_index == NONE)
		*up = object->up;
	else
	{
		s_forward_object *parent = ((s_forward_object_header *)g_object_headers->data)[object->parent_index & 0xffff].object;
		transform4x3f *matrix = (transform4x3f *)((byte *)parent + parent->nodes_offset + object->parent_node * 0x34);
		real i = object->up.i, j = object->up.j, k = object->up.k;
		up->i = matrix->up.i * k + matrix->left.i * j + matrix->forward.i * i;
		up->j = matrix->up.j * k + matrix->left.j * j + matrix->forward.j * i;
		up->k = matrix->up.k * k + matrix->left.k * j + matrix->forward.k * i;
	}
}
/* object_up and object_forward are initialised eight local symbols apart on purpose (ahead of the zero velocity, and
   ahead of the position block): the compiler orders each agreement's i product by the field pointer's symbol number
   modulo 8, and retail's order (the local's component loaded first in both) needs both numbers at a multiple of 8 */
// @retail 0x1197b0
void creature_update_facing(long object_index)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_creature_turning_definition *definition = (s_creature_turning_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	if ((bool)((definition->flags >> 4) & 1))
	{
		character_physics_steer_flight(object_index, definition->settings, &object->requested_forward, &object->control, 0.9f, &object->turn);
	}
	else
	{
		vector3f turn_velocity;
		vector3f up, new_forward;
		vector3f *object_up;
		{
			vector3f target_up, first_left, basis_forward, left;
			real max_angle = definition->max_angle;
			real acceleration = definition->acceleration;
			if (object->speed_mode == 1)
			{
				max_angle *= definition->speed_scale;
				acceleration *= definition->speed_scale;
			}
			vector3f forward;
			if (max_angle == 0.0f && acceleration == 0.0f)
			{
				forward = object->requested_forward;
				turn_velocity = *g_real_math_zero_vector3d;
			}
			else
			{
				object_get_facing_vector(object_index, &forward);
				turn_velocity = object->turn_velocity;
				vector3f_turn_with_acceleration(&forward, &object->requested_forward, g_game_time_globals->rate, &turn_velocity, max_angle, acceleration);
			}
			object_up = &object->up;
			vector3f temporary_velocity = *g_real_math_zero_vector3d;
			creature_get_world_up(object_index, &up);
			axes_from_forward_and_up(&forward, &object->requested_up, &new_forward, &first_left, &target_up);
			axes_from_forward_and_up(&forward, &up, &basis_forward, &left, &up);
			if (vector3f_angle_between(&target_up, &up) > max_angle * g_game_time_globals->rate)
			{
				vector3f_turn_with_acceleration(&up, &target_up, g_game_time_globals->rate, &temporary_velocity, max_angle, acceleration * 2.0f);
				axes_from_forward_and_up(&forward, &up, &basis_forward, &left, &up);
			}
			else
				up = target_up;
		}
		vector3f *object_forward = &object->forward;
		{
			point3f position = object->position;
			object_dispatch_moved(object_index, (long)&position, (long)&new_forward, (long)&up);
		}
		if (dot3f(object_up, &up) < 0.9999f || dot3f(object_forward, &new_forward) < 0.9999f)
		{
			*object_up = up;
			*object_forward = new_forward;
			object_request_late_update(object_index);
		}
		object->turn_velocity = turn_velocity;
	}
}

struct s_creature_physics_flags_view
{
	byte unknown00[0xd4];
	dword flags;
};

// Adds an impulse to the creature's velocity, makes it spin when dead or loose, and wakes it.
// @retail 0x119020
void creature_apply_impulse(long object_index, vector3f const *impulse)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_creature_physics_flags_view *definition = (s_creature_physics_flags_view *)g_tag_instances[object->definition_index & 0xffff].bytes;
	object_set_physics_at_rest(object_index, false);
	vector3f velocity_before_impulse;
	object_root_read_velocities(object_index, &velocity_before_impulse, NULL);
	vector3f velocity;
	velocity.i = impulse->i + velocity_before_impulse.i;
	velocity.j = impulse->j + velocity_before_impulse.j;
	velocity.k = impulse->k + velocity_before_impulse.k;
	if (TEST_FIELD_BIT(object->frozen) || (bool)((definition->flags >> 3) & 1) || object->mode == 2)
	{
		vector3f axis;
		cross3f(g_real_math_up3d, impulse, &axis);
		vector3f_normalize_get_length(&axis);
		real first_axis = axis.i;
		real fraction = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
		real magnitude = (real)sqrt(impulse->i * impulse->i + (impulse->j * impulse->j + impulse->k * impulse->k));
		real scale = fraction * magnitude * 1.57079637f;
		object->angular_velocity.i += scale * first_axis;
		object->angular_velocity.j += scale * axis.j;
		object->angular_velocity.k += scale * axis.k;
	}
	object_store_velocities(object_index, &velocity, NULL, false);
	havok_object_set_velocity(object_index, &velocity, NULL, 1);
	if (length_sq3f(&velocity) > 0.0001f)
	{
		object_set_physics_at_rest(object_index, false);
		object_wake_with_parents(object_index);
		object_request_late_update(object_index);
	}
}

PRIVATE __forceinline bool animation_name_is_directional_move(long name)
{
	return name == 0xa000014 || name == 0x9000015 || name == 0x9000016 || name == 0xa000017;
}

// Changes the mode and name of the creature's animation and blends into it.
// @retail 0x119650
bool creature_animation_set_state(long object_index, long mode, long set, real seconds, long flags)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
	long old_mode = state->active_stance;
	long old_set = state->current_set;
	bool result;
	if (mode != 0x7000101 || set != 0x7000101)
		result = state->animation_set(mode, 0x7000101, 0x7000101, set, flags, 0x3f);
	else
		result = true;
	if (result)
	{
		bool mode_changed = old_mode != mode && mode != 0x7000101;
		bool set_changed = old_set != set && set != 0x7000101;
		if (mode_changed || set_changed)
		{
			real blend = 0.267f;
			if (mode_changed)
				blend = 0.267f;
			if ((old_set == 0x400000c && animation_name_is_directional_move(set)) ||
				(animation_name_is_directional_move(old_set) && (animation_name_is_directional_move(set) || set == 0x400000c)))
				blend = 0.267f;
			if (!(blend > seconds))
				blend = seconds;
			if (blend > 0.0f)
				object_blend_node_orientations(object_index, blend);
		}
	}
	return result;
}

// Starts the animation asked for if it differs from the current one or must be started again.
// @retail 0x1195c0
void creature_animation_apply_request(long object_index, s_creature_control_request const *request)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
	bool changed = false;
	if (request->animation_mode != state->active_stance && request->animation_mode != 0x7000101)
		changed = true;
	if (request->animation_name != state->current_set && request->animation_name != 0x7000101)
		changed = true;
	if (request->force || state->channels[0].graph_tag_index == NONE || state->channels[0].animation_id.index == NONE || changed)
	{
		if (!creature_animation_set_state(object_index, request->animation_mode, request->animation_name, 0.0f, 0) && request->animation_name == 0x400000c)
			state->channels_clear();
	}
}

// Gets the position of the creature's head marker, or its center when it has none.
// @retail 0x118e10
void creature_get_head_position(long object_index, point3f *point)
{
	s_object_marker marker;
	if (object_find_markers(object_index, 0x4000095, &marker, 1, false) > 0)
		*point = marker.matrix.position;
	else
		*point = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object->center;
}

struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

struct s_damage_event
{
	long definition_index;
	union { byte unknown04[4]; dword flags; };
	s_damage_owner owner;
	long unknown14;
	long unknown18;
	long unknown1c;
	short unknown20;
	short unknown22;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real unknown54;
	real unknown58;
	real unknown5c;
	real distance;
	real distance_scale;
	bool in_unknown_radius;
	byte unknown69[3];
	vector3f cone_direction;
	real unknown78;
	short material_index;
	short unknown7e;
	byte unknown80[4];
	bool unknown84;
	byte unknown85[3];
};

void damage_event_initialize(s_damage_event *data, long definition_index);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short unknown0c, short region_entry_index, vector3f const *unknown14);

struct s_creature_impact_damage_view
{
	byte unknown00[0x16c];
	long effect_index;
	byte unknown170[4];
	long alternate_effect_index;
};

// Damages the object that the creature clings to, with another effect while its shield is up.
// @retail 0x11a140
void creature_damage_parent(long object_index)
{
	s_forward_object_header *headers = (s_forward_object_header *)g_object_headers->data;
	s_forward_object *object = headers[object_index & 0xffff].object;
	s_creature_impact_damage_view *definition = (s_creature_impact_damage_view *)g_tag_instances[object->definition_index & 0xffff].bytes;
	s_forward_object *parent = headers[object->parent_index & 0xffff].object;
	long effect_index = definition->effect_index;
	if (parent->shield_vitality > 0.0f && definition->alternate_effect_index != NONE)
		effect_index = definition->alternate_effect_index;
	if (effect_index != NONE)
	{
		s_damage_event data;
		data.material_index = NONE;
		damage_event_initialize(&data, effect_index);
		object_get_damage_owner(object_index, &data.owner);
		data.origin = object->center;
		data.position = object->center;
		damage_apply_to_object(&data, object->parent_index, NONE, NONE, NONE, NULL);
	}
}

/* the object's forward vector, turned by its parent's node when it has a
   parent */
// @retail 0x118e80
void object_get_facing_vector(long object_index, vector3f *forward)
{
	s_forward_object_header *headers = (s_forward_object_header *)g_object_headers->data;
	s_forward_object *object = headers[object_index & 0xffff].object;

	if (object->parent_index == NONE)
	{
		if (forward)
		{
			*forward = object->forward;
		}
		return;
	}

	s_forward_object *parent = headers[object->parent_index & 0xffff].object;
	transform4x3f *matrix = (transform4x3f *)((byte *)parent + parent->nodes_offset + object->parent_node * 0x34);

	if (forward)
	{
		real i = object->forward.i;
		real j = object->forward.j;
		real k = object->forward.k;

		forward->i = matrix->rotation.up.i * k + matrix->rotation.left.i * j + matrix->rotation.forward.i * i;
		forward->j = matrix->rotation.up.j * k + matrix->rotation.left.j * j + matrix->rotation.forward.j * i;
		forward->k = matrix->rotation.up.k * k + matrix->rotation.left.k * j + matrix->rotation.forward.k * i;
	}
}


bool creature_get_pending_launch_velocity(long arg_0, point3f *arg_1);
void __stdcall object_change_velocities_and_wake(long arg_0, vector3f const *arg_1, vector3f const *arg_2);

// Gives a creature on the ground the velocity that its swarm has waiting for it, such as a leap.
// @retail 0x118b10
bool creature_apply_pending_velocity(long arg_0)
{
    s_forward_object *local_0 = ((s_forward_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
    bool local_1 = false;
    vector3f local_2;
    if ((*((byte *)local_0 + 0x144) & 0x10) && !TEST_FIELD_BIT(local_0->flags.is_airborne)
        && *(long *)((byte *)local_0 + 0x134) != NONE
        && creature_get_pending_launch_velocity(arg_0, (point3f *)&local_2))
    {
        object_change_velocities_and_wake(arg_0, &local_2, NULL);
        local_1 = true;
    }
    return local_1;
}


struct s_creature_animation_request
{
    long animation_mode;
    long animation_name;
    bool uses_move_animation;
    bool has_explicit_request;
    bool field_a;
    bool forces_restart;
};

void __stdcall object_play_animation_event(long arg_0, real arg_1, s_animation_frame_event const *arg_2);
void creature_on_animation_end(long arg_0, long arg_1, long arg_2);

// Advances the creature's animation and fills in which one is wanted next.
// @retail 0x119380
bool creature_animation_update(long arg_0, s_creature_animation_request *arg_1)
{
    bool local_2 = false;
    s_forward_object *local_0 = ((s_forward_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
    s_animation_state *local_1 = (s_animation_state *)((byte *)local_0 + local_0->animation_state_offset);
    memset(arg_1, 0, sizeof(*arg_1));
    arg_1->animation_mode = 0x7000101;
    arg_1->animation_name = 0x7000101;
    if (local_1->channels[0].graph_tag_index != NONE && local_1->channels[0].animation_id.index != NONE)
    {
        s_forward_object *local_3 = ((s_forward_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
        long local_4 = local_1->current_set;
        local_1->update(object_play_animation_event, arg_0,
            (unsigned long)(long)*(short *)((byte *)local_3 + 0x110) >> 5,
            (s_blend_orientation *)((byte *)local_3 + *(short *)((byte *)local_3 + 0x10e)),
            (s_blend_orientation *)((byte *)local_3 + *(short *)((byte *)local_3 + 0x112)));
        if ((local_1->channels[0].flags & 1) && !(local_1->channels[0].status_flags & 9)
            && (local_1->channels[0].status_flags & 2))
        {
            if (local_4 == 0xc000043)
            {
                local_0->flags.death_animation_finished = true;
                local_1->flags |= 1;
            }
            if (TEST_FIELD_BIT(local_0->flags.is_playing_request) && !TEST_FIELD_BIT(local_0->flags.keeps_request_active))
            {
                *((byte *)local_0 + 0x12c) &= ~2;
                arg_1->forces_restart = true;
                if (*(long *)((byte *)local_0 + 0x134) != NONE)
                    creature_on_animation_end(arg_0, local_1->active_stance, local_1->current_set);
            }
            local_2 = true;
        }
    }
    if (!TEST_FIELD_BIT(local_0->frozen))
    {
        arg_1->animation_mode = *(long *)((byte *)local_0 + 0x13c);
        arg_1->animation_name = *(long *)((byte *)local_0 + 0x140);
        word local_5 = *(word *)((byte *)local_0 + 0x144);
        if (local_5 & 1)
        {
            arg_1->has_explicit_request = true;
            arg_1->field_a = (bool)((*((byte *)local_0 + 0x144) >> 1) & 1);
            local_0->flags.is_playing_request = true;
            return true;
        }
        if (TEST_FIELD_BIT(local_0->flags.is_playing_request) && !(local_5 & 4))
        {
            arg_1->animation_name = local_1->current_set;
            return true;
        }
        arg_1->uses_move_animation = true;
        local_2 = true;
    }
    return local_2;
}


void character_physics_set_mode(void *arg_0, long arg_1);
bool object_memory_append(long arg_0, long arg_1, short arg_2, long arg_3);

// Sets up a new creature: its physics, control defaults, team, swarm data and first animation.
// @retail 0x118510
bool __stdcall creature_create(long arg_0, void const *arg_1, bool *arg_2)
{
    s_forward_object *local_0 = ((s_forward_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
    byte *local_1 = g_tag_instances[local_0->definition_index & 0xffff].bytes;
    *(short *)((byte *)local_0 + 0x12e) = NONE;
    *((byte *)local_0 + 0x130) = 0;
    *((byte *)local_0 + 0x131) = 0;
    local_0->turn = 0.0f;
    byte *local_2 = (byte *)local_0 + 0x17c;
    *(long *)(local_2 + 8) = NONE;
    *(long *)(local_2 + 0xc) = NONE;
    *(long *)(local_2 + 4) = arg_0;
    *local_2 = 0;
    if ((bool)((*(dword *)(local_1 + 0xd4) >> 4) & 1))
        character_physics_set_mode(local_2, 2);
    else
    {
        local_0->flags.value |= 0xa0;
        character_physics_set_mode(local_2, 1);
    }
    *(short *)((byte *)local_0 + 0x206) = 0;
    creature_control_set_defaults((s_creature_control_request *)((byte *)local_0 + 0x13c));
    s_forward_object *local_3 = ((s_forward_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
    bool local_4;
    if (local_3->animation_state_offset != NONE)
        local_4 = true;
    else
        local_4 = false;
    if (local_4)
    {
        short local_5 = *(short const *)((byte const *)arg_1 + 0xb4);
        if (local_5 != NONE)
        {
            *(long *)((byte *)local_0 + 0x134) = local_5;
            local_4 = object_memory_append(arg_0, 0x138, *(short const *)((byte const *)arg_1 + 0xb6), 0) != 0;
            local_0 = ((s_forward_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
        }
        else
            *(long *)((byte *)local_0 + 0x134) = NONE;
        if (local_4)
        {
            short local_6 = *(short const *)((byte const *)arg_1 + 0x64);
            *(short *)((byte *)local_0 + 0x12e) = local_6;
            if (g_current_game_options->state == 1 && (local_6 == 0 || local_6 == NONE))
                *(short *)((byte *)local_0 + 0x12e) = *(short *)(local_1 + 0xc0);
            creature_animation_set_state(arg_0, 0x7000001, 0x7000001, 0.0f, 2);
        }
        else
            *arg_2 = true;
    }
    return local_4;
}




struct s_havok_component;
struct s_character_physics_update_input_datum_a;
struct s_source_a;
struct s_biped_physics_result;
struct s_biped_physics_input;

struct s_creature_physics_input
{
    byte field_0[0x14];
    bool is_valid;
    byte field_15[0x44 - 0x15];
    long support_component_index;
    bool field_48;
    byte field_49[3];
    point3f field_4c;
};

struct s_creature_physics_result
{
    long field_0;
    dword contact_flags;
    long field_8;
    long field_c;
};

point3f *object_get_world_position(long arg_0, point3f *arg_1);
long object_get_root(long arg_0);
bool kill_volume_is_object_inside(long arg_0);
bool havok_component_any_rigid_body_active(s_havok_component *arg_0);
void character_physics_initialize_contact_input(s_character_physics_update_input_datum_a *arg_0, s_source_a *arg_1,
    long arg_2, long arg_3, long arg_4, bool arg_5, bool arg_6, bool arg_7,
    bool arg_8, bool arg_9, point3f *arg_10, point3f *arg_11, point3f *arg_12);
void character_physics_update_contacts(void *arg_0, s_biped_physics_result *arg_1, s_biped_physics_input const *arg_2);
// Reads the result of the creature's physics and decides whether it is in the air.
// @retail 0x118b80
void __stdcall creature_late_update(long arg_0)
{
    s_forward_object_header *local_0 = (s_forward_object_header *)g_object_headers->data;
    s_forward_object *local_1 = local_0[arg_0 & 0xffff].object;
    long local_2 = *(long *)((byte *)local_1 + 0xb4);
    if (local_2 != NONE)
    {
        s_havok_component *local_3 = (s_havok_component *)(g_havok_components->data + (local_2 & 0xffff) * 0xa0);
        byte *local_4 = g_tag_instances[local_1->definition_index & 0xffff].bytes;
        s_forward_object *local_5 = local_0[object_get_root(arg_0) & 0xffff].object;
        if (!(*((byte *)local_5 + 0xc1) & 1) && kill_volume_is_object_inside(arg_0))
            *((byte *)local_1 + 0x10a) |= 0x20;
        point3f local_6;
        object_get_world_position(arg_0, &local_6);
        bool local_7 = creature_apply_pending_velocity(arg_0);
        if (havok_component_any_rigid_body_active(local_3) || local_7
            || !(bool)((*(word *)((byte *)local_1 + 0xc0) >> 6) & 1))
        {
            word local_8 = *(word *)((byte *)local_1 + 0xc0);
            long local_9;
            if ((bool)((local_8 >> 2) & 1) || (bool)((local_8 >> 1) & 1))
                local_9 = *(long *)((byte *)local_1 + 0xb8);
            else
                local_9 = NONE;
            s_creature_physics_input local_10;
            s_creature_physics_result local_11;
            byte *local_12 = local_4 + 0xd4;
            byte *local_13 = (byte *)local_1 + 0x17c;
            character_physics_initialize_contact_input((s_character_physics_update_input_datum_a *)&local_10,
                (s_source_a *)local_13, (long)local_12, *(long *)((byte *)local_1 + 0xb4),
                local_9, (bool)((local_8 >> 8) & 1), TEST_FIELD_BIT(local_1->flags.is_airborne), false,
                false, local_7, &local_6,
                (point3f *)&local_1->forward, (point3f *)&local_1->control);
            if (!(bool)((*(dword *)local_12 >> 4) & 1))
            {
                local_10.is_valid = true;
                local_10.support_component_index = *(long *)((byte *)local_1 + 0x1a8);
            }
            else
            {
                local_10.is_valid = true;
            }
            character_physics_update_contacts(local_13, (s_biped_physics_result *)&local_11,
                (s_biped_physics_input const *)&local_10);
            if (local_11.contact_flags & 1)
            {
                long local_14 = *((byte *)local_1 + 0x130) + 1;
                if (local_14 > 0xfe)
                    local_14 = 0xfe;
                *((byte *)local_1 + 0x130) = (byte)local_14;
                *((byte *)local_1 + 0x131) = 0;
            }
            else
            {
                long local_15 = *((byte *)local_1 + 0x131) + 1;
                *((byte *)local_1 + 0x130) = 0;
                if (local_15 > 0xfe)
                    local_15 = 0xfe;
                *((byte *)local_1 + 0x131) = (byte)local_15;
            }
            forward_flags_set(&local_1->flags, 0x100, (bool)(local_11.contact_flags & 1));
            forward_flags_set(&local_1->flags, 0x80, (bool)(local_11.contact_flags & 1));
            if (TEST_FIELD_BIT(local_1->flags.is_airborne))
            {
                real threshold_scale = (bool)((*(dword *)local_12 >> 3) & 1) ? 3.0f : 1.0f;
                if (*((byte *)local_1 + 0x131) * g_game_time_globals->rate > threshold_scale * 0.15f)
                    forward_flags_set(&local_1->flags, 0x20, false);
            }
            else
            {
                real threshold_scale = (bool)((*(dword *)local_12 >> 3) & 1) ? 3.0f : 1.0f;
                if (local_7 || *((byte *)local_1 + 0x130) * g_game_time_globals->rate > threshold_scale * 0.15f)
                    forward_flags_set(&local_1->flags, 0x20, true);
            }
        }
    }
}



struct s_biped_ground_collision;
struct s_damage_event;
struct s_damage_owner;
struct s_creature_path_collision
{
    long hit_kind;
    real hit_fraction;
    point3f point;
    byte field_14[8];
    s_location end_location;
    short material_type;
    byte field_26[2];
    vector3f normal;
    byte field_34[0xc];
    long object_index;
    short region_index;
    short node_index;
    byte field_48[0x12];
    short bsp_surface_index;
};

struct s_creature_damage_buffer
{
    long field_0;
    byte field_4[0x84];
};

short __stdcall objects_search_by_radius(long arg_0, dword arg_1, void const *arg_2, point3f const *arg_3,
    real arg_4, long *arg_5, short arg_6);
bool game_is_team_hostile(short arg_0, short arg_1);
bool collision_trace_single_object(long arg_0, s_biped_ground_collision *arg_1, long arg_2,
    point3f const *arg_3, vector3f const *arg_4, long arg_5, long arg_6);
void damage_event_initialize(s_damage_event *arg_0, long arg_1);
void __stdcall object_get_damage_owner(long arg_0, s_damage_owner *arg_1);
void __stdcall damage_apply_to_object(s_damage_event *arg_0, long arg_1, short arg_2, short arg_3, short arg_4, vector3f const *arg_5);
void __stdcall damage_destroy_object(long arg_0);
void object_set_position_and_axes(long arg_0, point3f const *arg_1, vector3f const *arg_2, vector3f const *arg_3,
    s_location const *arg_4, bool arg_5);
void __stdcall object_link_to_parent_node(long arg_0, long arg_1, short arg_2);
static __inline real squared_length_jk(vector3f const *v)
{
    real length_squared = v->j * v->j;
    length_squared += v->k * v->k;
    return length_squared;
}
static __inline void vector3f_negate(vector3f const *v, vector3f *r)
{
    r->i = 0.0f - v->i;
    r->j = 0.0f - v->j;
    r->k = 0.0f - v->k;
}
// Damages the nearest enemy biped in the creature's path; the creature then dies, clings on or bounces.
// @retail 0x119c10
long creature_strike_enemy_in_path(long arg_0)
{
    s_forward_object *local_0 = ((s_forward_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
    long local_1 = NONE;
    vector3f local_2;
    object_root_read_velocities(arg_0, &local_2, NULL);
    real local_3 = (real)sqrt(squared_length_jk(&local_2) + local_2.i * local_2.i);
    if (local_3 > 0.0001f)
    {
        real local_4 = *(real *)((byte *)local_0 + 0x3c) + 0.1f;
        real local_7;
        long local_10;
        long local_11;
        long local_12;
        point3f local_13;
        vector3f local_14;
        s_location local_15;
        /* the scan's scope: its scaled velocity gives up its frame slot to the later output vector */
        {
            vector3f local_6;
            real local_5 = local_4 / local_3;
            vector3f_scale(&local_2, local_5, &local_6);
            local_7 = 3.402823466e+38f;
            long local_8[16];
            long local_9 = objects_search_by_radius(1, 3, (byte *)local_0 + 0x28, &local_0->center, local_4, local_8, 16);
            for (long local_16 = 0; local_16 < local_9; local_16++)
            {
                long local_17 = local_8[local_16];
                s_forward_object *local_18 = ((s_forward_object_header *)g_object_headers->data)[local_17 & 0xffff].object;
                if (!TEST_FIELD_BIT(local_18->frozen)
                    && game_is_team_hostile(*(short *)((byte *)local_0 + 0x12e), *(short *)((byte *)local_18 + 0x138)))
                {
                    s_creature_path_collision local_19;
                    local_19.material_type = NONE;
                    if (collision_trace_single_object(0x1800038, (s_biped_ground_collision *)&local_19, local_17,
                        &local_0->center, &local_6, NONE, NONE) && local_19.hit_kind == 4)
                    {
                        byte *local_20 = g_object_headers->data + (local_19.object_index & 0xffff) * 12;
                        if (!local_20[3] && local_7 > local_19.hit_fraction)
                        {
                            local_1 = local_19.object_index;
                            local_11 = local_19.node_index;
                            local_10 = local_19.region_index;
                            local_12 = local_19.bsp_surface_index;
                            local_13 = local_19.point;
                            local_14 = local_19.normal;
                            local_15 = local_19.end_location;
                            local_7 = local_19.hit_fraction;
                        }
                    }
                }
            }
        }
        if (local_1 != NONE)
        {
            byte *local_21 = g_tag_instances[local_0->definition_index & 0xffff].bytes;
            long local_22 = *(long *)(local_21 + 0x16c);
            s_forward_object *local_23 = ((s_forward_object_header *)g_object_headers->data)[local_1 & 0xffff].object;
            bool local_24 = false;
            if (local_23->shield_vitality > 0.0f)
            {
                local_24 = (bool)((*(dword *)(local_21 + 0xbc) >> 4) & 1);
                if (*(long *)(local_21 + 0x174) != NONE)
                    local_22 = *(long *)(local_21 + 0x174);
            }
            if (local_22 != NONE)
            {
                s_creature_damage_buffer local_25;
                *(short *)((byte *)&local_25 + 0x7c) = NONE;
                damage_event_initialize((s_damage_event *)&local_25, local_22);
                object_get_damage_owner(arg_0, (s_damage_owner *)((byte *)&local_25 + 8));
                *(s_location *)((byte *)&local_25 + 0x1c) = local_15;
                *(point3f *)((byte *)&local_25 + 0x24) = local_13;
                *(point3f *)((byte *)&local_25 + 0x30) = local_0->center;
                damage_apply_to_object((s_damage_event *)&local_25, local_1, local_11, local_10, local_12, &local_14);
            }
            if (local_24)
                damage_destroy_object(arg_0);
            else if ((bool)((*(dword *)(local_21 + 0xbc) >> 5) & 1))
            {
                vector3f_negate(&local_14, &local_2);
                vector3f local_26;
                vector3f local_30;
                axes_from_forward_and_up(&local_2, &local_0->up, &local_2, &local_26, &local_30);
                object_set_position_and_axes(arg_0, &local_13, &local_2, &local_30, &local_15, false);
                object_link_to_parent_node(local_1, arg_0, (short)local_11);
                *((byte *)local_0 + 0x204) = (byte)real_to_long(g_game_time_globals->ticks_per_second * 0.2f);
            }
            else
            {
                real local_29 = (0.0f - dot3f(&local_14, &local_2)) * 1.7f;
                if (0.4f > local_29)
                    local_29 = 0.4f;
                vector3f_add_scaled((vector3f const *)((byte *)local_0 + 0x88), &local_14, local_29, &local_2);
                object_store_velocities(arg_0, &local_2, NULL, false);
                havok_object_set_velocity(arg_0, &local_2, NULL, 1);
                if (length_sq3f(&local_2) > 0.0001f)
                {
                    object_set_physics_at_rest(arg_0, false);
                    object_wake_with_parents(arg_0);
                    object_request_late_update(arg_0);
                }
            }
        }
    }
    return local_1 != NONE;
}


#include "physics_globals.h"

struct s_biped_physics_output;
struct s_biped_physics_move;
struct s_creature_move_input
{
    long field_0;
    byte field_4[0x134];
    vector3f velocity;
    byte field_144[0xc];
};

struct s_creature_move_output
{
    byte field_0;
    byte field_1[3];
    long direction;
    byte field_8;
    byte field_9[3];
    vector3f linear_velocity;
    vector3f forward;
    vector3f up;
    byte field_30[0x40];
};

void character_physics_initialize_movement_input(s_biped_physics_output *arg_0, void *arg_1, void *arg_2, real arg_3,
    long arg_4, long arg_5, void const *arg_6, long arg_7, bool arg_8, bool arg_9,
    bool arg_10, bool arg_11, bool arg_12, bool arg_13, bool arg_14, bool arg_15,
    real arg_16, real arg_17, vector3f const *arg_18, point3f const *arg_19,
    vector3f const *arg_20, vector3f const *arg_21, vector3f const *arg_22,
    vector3f const *arg_23, vector3f const *arg_24, long arg_25);
void character_physics_set_flight_input(s_biped_physics_output *arg_0, real arg_1, long arg_2, real arg_3);
void character_physics_update_orientation(void *arg_1, vector3f const *arg_3, vector3f const *arg_2, s_biped_physics_output *arg_0);
void character_physics_set_walking_input(s_biped_physics_output *arg_0, void *arg_1, bool arg_3, bool arg_4, bool arg_5, real arg_2, real arg_6);
void __stdcall character_physics_compute_move(s_biped_physics_move *arg_0, void *arg_1, s_biped_physics_output *arg_2);

#include "object_velocities.h"

// Updates a creature: animation, facing, movement, attacks and the countdown to its death.
// @retail 0x118700
bool __stdcall creature_update(long arg_0)
{
    s_forward_object *local_0 = ((s_forward_object_header *)g_object_headers->data)[arg_0 & 0xffff].object;
    byte *local_1 = g_tag_instances[local_0->definition_index & 0xffff].bytes;
    s_animation_state *local_2 = (s_animation_state *)((byte *)local_0 + local_0->animation_state_offset);
    s_creature_move_input local_3;
    *(short *)((byte *)&local_3 + 0x50) = NONE;
    *(short *)((byte *)&local_3 + 0x52) = NONE;
    bool local_4 = false;
    if (*(long *)((byte *)local_0 + 0xb4) != NONE)
    {
        point3f local_5;
        object_get_world_position(arg_0, &local_5);
        if (local_0->flags.value & 1)
            local_4 = true;
        else
        {
            creature_control_set_defaults((s_creature_control_request *)((byte *)local_0 + 0x13c));
            local_0->requested_forward = local_0->forward;
            local_0->requested_up = local_0->up;
        }
        s_creature_animation_request local_6;
        local_4 |= creature_animation_update(arg_0, &local_6);
        if (local_0->parent_index == NONE)
            creature_update_facing(arg_0);
        vector3f local_7;
        object_root_read_velocities(arg_0, &local_7, NULL);
        byte *local_9 = (byte *)local_0 + 0x17c;
        s_forward_flags object_flags = local_0->flags;
        word local_10 = *(word *)((byte *)local_0 + 0xc0);
        byte *local_8 = local_1 + 0xd4;
        character_physics_initialize_movement_input((s_biped_physics_output *)&local_3, local_9, local_2, 1.0f,
            *(long *)((byte *)local_0 + 0xb4), arg_0, local_8, 0xf,
            (bool)((local_10 >> 6) & 1), false, true, false,
            (bool)((local_10 >> 8) & 1), TEST_FIELD_BIT(object_flags.is_airborne),
            (bool)((object_flags.value >> 8) & 1), false, g_physics_globals->gravity, 1.0f,
            &local_0->control, &local_5, &local_0->forward, &local_0->up,
            &local_0->forward, &local_0->forward, &local_7, 0);
        if ((bool)((*(dword *)local_8 >> 4) & 1))
        {
            character_physics_set_flight_input((s_biped_physics_output *)&local_3, local_0->turn, arg_0, 0.0f);
            character_physics_update_orientation(local_9, &local_0->forward, &local_0->up, (s_biped_physics_output *)&local_3);
        }
        else
            character_physics_set_walking_input((s_biped_physics_output *)&local_3, local_9, false, false, TEST_FIELD_BIT(local_0->flags.was_pushed), 0.0f, 0.0f);
        s_creature_move_output local_11;
        character_physics_compute_move((s_biped_physics_move *)&local_11, local_9, (s_biped_physics_output *)&local_3);
        if ((bool)((*(dword *)local_8 >> 4) & 1))
        {
            local_0->forward = local_11.forward;
            local_0->up = local_11.up;
            character_physics_update_orientation(local_9, &local_0->forward, &local_0->up, (s_biped_physics_output *)&local_3);
        }
        bool local_13 = length_sq3f(&local_3.velocity) > 0.0f;
        forward_flags_set(&local_0->flags, 0x10, local_13);
        bool local_force = creature_is_moving(arg_0);
        object_velocities_store(arg_0, &local_11.linear_velocity, NULL);
        havok_object_set_velocity(arg_0, &local_11.linear_velocity, NULL, local_force);
        creature_choose_move_animation(arg_0, local_11.direction, (s_creature_control_request *)&local_6);
        creature_animation_apply_request(arg_0, (s_creature_control_request *)&local_6);
        if (!TEST_FIELD_BIT(local_0->frozen) && (*((byte *)local_0 + 0x144) & 8)
            && local_0->parent_index == NONE)
            creature_strike_enemy_in_path(arg_0);
        if (local_0->parent_index != NONE)
        {
            if (!--*((char *)local_0 + 0x204))
            {
                creature_damage_parent(arg_0);
                *((char *)local_0 + 0x204) = (char)real_to_long(g_game_time_globals->ticks_per_second * 0.2f);
            }
            local_4 = true;
        }
        else
            *((char *)local_0 + 0x204) = NONE;
        if (!TEST_FIELD_BIT(local_0->frozen) || !(*((byte *)local_0 + 0xc1) & 1))
        {
            *(long *)((byte *)local_0 + 0xbc) = g_game_time_globals->game_time;
            object_request_late_update(arg_0);
            local_4 = true;
        }
        if (*(short *)((byte *)local_0 + 0x206))
        {
            if (--*(short *)((byte *)local_0 + 0x206) <= 0)
                damage_destroy_object(arg_0);
            local_4 = true;
        }
        local_0->flags.was_pushed = false;
    }
    return local_4;
}

/* the creature object type's definition (retail g_object_type_creature): its callbacks
   and its type list (object, then creature) */
struct s_creature_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short unknown0e;
	void *functions[29];
	void *types[2];
	byte unknown8c[0xc8 - 0x8c];
};

void __stdcall callback_ignore_argument(dword value);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
extern s_creature_type_definition_view g_object_type_creature;

s_creature_type_definition_view g_object_type_creature =
{
	"creature",
	'crea',
	0x208,
	0x368,
	0x370,
	0x34,
	{
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, (void *)creature_create,
		NULL, NULL, NULL, NULL,
		(void *)creature_update, (void *)creature_late_update, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		(void *)callback_ignore_argument
	},
	{ &g_object_type_base, &g_object_type_creature }
};
