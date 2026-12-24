// @flags /O2 /Gr /arch:SSE
/* The creature object type: small creatures that a swarm or a flock controls. Creates and updates them,
   chooses their animations, turns and moves them, and lets them strike an enemy in their path. Also gives the
   facing of any object in the world. */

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

/* the word of creature flags at +0x12c */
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

/* The object fields that this file reads. frozen is the damage flag of a depleted body, so it is set for a
   dead creature. mode is the physics mode: 1 walking, 2 flying, 3 a loose body. */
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

// Tells whether the creature still plays an animation that its control request asked for.
// @retail 0x118f70
byte creature_is_playing_request(long object_index)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	byte flags = (byte)object->flags.value;
	flags >>= 1;
	flags &= 1;
	return flags;
}

// Notes that another object pushes the creature. The mark lasts until the creature's next update.
// @retail 0x119250
void creature_mark_pushed(long object_index)
{
	s_forward_object *object = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_forward_flags *flags = &object->flags;
	flags->was_pushed = true;
}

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

// Sets a control request to its defaults: the default mode and the idle animation, facing along x and
// upright.
// @retail 0x118f90
void creature_control_set_defaults(s_creature_control_request *request)
{
	memset(request, 0, sizeof(*request));
	request->animation_mode = 0x6000086;
	request->animation_name = 0x400000c;
	request->forward = *g_real_math_forward3d;
	request->up = *g_real_math_up3d;
}

// Picks the animation for the way a creature moves. A walking or loose creature in the air rises or falls;
// otherwise state is the direction of the move: 1 idle, 2 right, 3 left, 4 forward, 5 back.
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

/* the creature's up vector in the world, turned by its parent's node when it has a parent */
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

/* Turns a creature toward the direction its control request asks for. A flying one (bit 4 of the definition's
   flags) is steered by the flight physics. Any other turns with the definition's largest turn rate and
   acceleration, or at once if both are zero; speed mode 1 scales the two. The up vector follows with twice
   the acceleration. A turn too small to matter is not stored. The places where object_up and object_forward
   are set are written this way to match the original's code. */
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

// Adds an impulse to the creature's velocity and wakes it. A dead one, a flying one and one with bit 3 of the
// definition's flags also spins about the level axis across the impulse, at a random rate.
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

/* the four walking animations: forward, back, left and right */
PRIVATE __forceinline bool animation_name_is_directional_move(long name)
{
	return name == 0xa000014 || name == 0x9000015 || name == 0x9000016 || name == 0xa000017;
}

// Changes the mode and the name of the creature's animation; 0x7000101 keeps the current one. A change blends
// for at most 0.267 seconds, or for the given time if that is shorter. The repeated value matches the
// original's code.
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

// Starts the animation asked for if it differs from the current one, if none plays or if a restart is forced.
// Without an idle animation in the graph the creature stops playing.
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

// Damages the object that the creature clings to. A target whose shield is up can get a damage effect of its
// own.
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

/* the object's forward vector in the world, turned by its parent's node when it has a parent */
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


bool creature_get_pending_launch_velocity(long object_index, point3f *velocity);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);

// Gives a creature on the ground the velocity that its swarm has waiting for it, such as a leap. Bit 4 of the
// control flags at +0x144 allows it. True if the creature was launched.
// @retail 0x118b10
bool creature_apply_pending_velocity(long object_index)
{
    s_forward_object *creature = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    bool result = false;
    vector3f velocity;
    if ((*((byte *)creature + 0x144) & 0x10) && !TEST_FIELD_BIT(creature->flags.is_airborne)
        && *(long *)((byte *)creature + 0x134) != NONE
        && creature_get_pending_launch_velocity(object_index, (point3f *)&velocity))
    {
        object_change_velocities_and_wake(object_index, &velocity, NULL);
        result = true;
    }
    return result;
}


/* the first part of an s_creature_control_request, as the animation update fills it in */
struct s_creature_animation_request
{
    long animation_mode;
    long animation_name;
    bool uses_move_animation;
    bool has_explicit_request;
    bool field_a;
    bool forces_restart;
};

void __stdcall object_play_animation_event(long user, real frame, s_animation_frame_event const *event);
void creature_on_animation_end(long object_index, long mode, long set);

// Advances the creature's animation and fills in which one is wanted next: the requested one (bit 0 of the
// control flags at +0x144), the same again while a request still plays, or else one for the way it moves. A
// request ends with its animation unless bit 2 keeps it. The name 0xc000043 is the death animation, after
// which the pose is held. True while the creature is alive or an animation has just ended.
// @retail 0x119380
bool creature_animation_update(long object_index, s_creature_animation_request *request)
{
    bool result = false;
    s_forward_object *creature = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    s_animation_state *animation = (s_animation_state *)((byte *)creature + creature->animation_state_offset);
    memset(request, 0, sizeof(*request));
    request->animation_mode = 0x7000101;
    request->animation_name = 0x7000101;
    if (animation->channels[0].graph_tag_index != NONE && animation->channels[0].animation_id.index != NONE)
    {
        s_forward_object *orientation_owner = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        long playing_set = animation->current_set;
        animation->update(object_play_animation_event, object_index,
            (unsigned long)(long)*(short *)((byte *)orientation_owner + 0x110) >> 5,
            (s_blend_orientation *)((byte *)orientation_owner + *(short *)((byte *)orientation_owner + 0x10e)),
            (s_blend_orientation *)((byte *)orientation_owner + *(short *)((byte *)orientation_owner + 0x112)));
        if ((animation->channels[0].flags & 1) && !(animation->channels[0].status_flags & 9)
            && (animation->channels[0].status_flags & 2))
        {
            if (playing_set == 0xc000043)
            {
                creature->flags.death_animation_finished = true;
                animation->flags |= 1;
            }
            if (TEST_FIELD_BIT(creature->flags.is_playing_request) && !TEST_FIELD_BIT(creature->flags.keeps_request_active))
            {
                *((byte *)creature + 0x12c) &= ~2;
                request->forces_restart = true;
                if (*(long *)((byte *)creature + 0x134) != NONE)
                    creature_on_animation_end(object_index, animation->active_stance, animation->current_set);
            }
            result = true;
        }
    }
    if (!TEST_FIELD_BIT(creature->frozen))
    {
        request->animation_mode = *(long *)((byte *)creature + 0x13c);
        request->animation_name = *(long *)((byte *)creature + 0x140);
        word control_flags = *(word *)((byte *)creature + 0x144);
        if (control_flags & 1)
        {
            request->has_explicit_request = true;
            request->field_a = (bool)((*((byte *)creature + 0x144) >> 1) & 1);
            creature->flags.is_playing_request = true;
            return true;
        }
        if (TEST_FIELD_BIT(creature->flags.is_playing_request) && !(control_flags & 4))
        {
            request->animation_name = animation->current_set;
            return true;
        }
        request->uses_move_animation = true;
        result = true;
    }
    return result;
}


void character_physics_set_mode(void *state, long mode);
bool object_memory_append(long object_index, long block_offset, short size, long alignment_bits);

// Sets up a new creature: its physics (mode 2 for a flying one, else 1 and in the air), control defaults,
// team, first animation and the data block of its swarm or flock, whose type and size the placement gives. A
// creature without an animation graph is refused. failed is set when there is no memory for the block. In the
// campaign the team 0 or -1 of a placement stands for the team of the definition.
// @retail 0x118510
bool __stdcall creature_create(long object_index, void const *placement, bool *failed)
{
    s_forward_object *creature = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    byte *definition = g_tag_instances[creature->definition_index & 0xffff].bytes;
    *(short *)((byte *)creature + 0x12e) = NONE;
    *((byte *)creature + 0x130) = 0;
    *((byte *)creature + 0x131) = 0;
    creature->turn = 0.0f;
    byte *physics = (byte *)creature + 0x17c;
    *(long *)(physics + 8) = NONE;
    *(long *)(physics + 0xc) = NONE;
    *(long *)(physics + 4) = object_index;
    *physics = 0;
    if ((bool)((*(dword *)(definition + 0xd4) >> 4) & 1))
        character_physics_set_mode(physics, 2);
    else
    {
        creature->flags.value |= 0xa0;
        character_physics_set_mode(physics, 1);
    }
    *(short *)((byte *)creature + 0x206) = 0;
    creature_control_set_defaults((s_creature_control_request *)((byte *)creature + 0x13c));
    s_forward_object *animated_creature = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    bool result;
    if (animated_creature->animation_state_offset != NONE)
        result = true;
    else
        result = false;
    if (result)
    {
        short controller_type = *(short const *)((byte const *)placement + 0xb4);
        if (controller_type != NONE)
        {
            *(long *)((byte *)creature + 0x134) = controller_type;
            result = object_memory_append(object_index, 0x138, *(short const *)((byte const *)placement + 0xb6), 0) != 0;
            creature = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
        }
        else
            *(long *)((byte *)creature + 0x134) = NONE;
        if (result)
        {
            short team = *(short const *)((byte const *)placement + 0x64);
            *(short *)((byte *)creature + 0x12e) = team;
            if (g_current_game_options->state == 1 && (team == 0 || team == NONE))
                *(short *)((byte *)creature + 0x12e) = *(short *)(definition + 0xc0);
            creature_animation_set_state(object_index, 0x7000001, 0x7000001, 0.0f, 2);
        }
        else
            *failed = true;
    }
    return result;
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

point3f *object_get_world_position(long object_index, point3f *result);
long object_get_root(long object_index);
bool kill_volume_is_object_inside(long object_index);
bool havok_component_any_rigid_body_active(s_havok_component *component);
void character_physics_initialize_contact_input(s_character_physics_update_input_datum_a *datum, s_source_a *source,
    long settings_address, long component_index, long platform_index, bool is_at_rest, bool is_airborne, bool keeps_ground,
    bool recently_jumped, bool jumped_now, point3f *position, point3f *facing, point3f *control);
void character_physics_update_contacts(void *physics, s_biped_physics_result *result, s_biped_physics_input const *input);

// The second update of a tick, after the physics. Marks a creature in a kill volume to die, launches it if
// its swarm asks for that, and tests its contacts for ground. Bit 0 of the contact flags means no ground. The
// bytes at +0x130 and +0x131 count the ticks in a row without and with ground, up to 254. The creature counts
// as airborne, or as landed again, after 0.15 seconds, or three times that with bit 3 of the definition's
// flags; a launch makes it airborne at once.
// @retail 0x118b80
void __stdcall creature_late_update(long object_index)
{
    s_forward_object_header *headers = (s_forward_object_header *)g_object_headers->data;
    s_forward_object *creature = headers[object_index & 0xffff].object;
    long component_index = *(long *)((byte *)creature + 0xb4);
    if (component_index != NONE)
    {
        s_havok_component *component = (s_havok_component *)(g_havok_components->data + (component_index & 0xffff) * 0xa0);
        byte *definition = g_tag_instances[creature->definition_index & 0xffff].bytes;
        s_forward_object *root = headers[object_get_root(object_index) & 0xffff].object;
        if (!(*((byte *)root + 0xc1) & 1) && kill_volume_is_object_inside(object_index))
            *((byte *)creature + 0x10a) |= 0x20;
        point3f position;
        object_get_world_position(object_index, &position);
        bool was_launched = creature_apply_pending_velocity(object_index);
        if (havok_component_any_rigid_body_active(component) || was_launched
            || !(bool)((*(word *)((byte *)creature + 0xc0) >> 6) & 1))
        {
            word state_flags = *(word *)((byte *)creature + 0xc0);
            long platform_index;
            if ((bool)((state_flags >> 2) & 1) || (bool)((state_flags >> 1) & 1))
                platform_index = *(long *)((byte *)creature + 0xb8);
            else
                platform_index = NONE;
            s_creature_physics_input input;
            s_creature_physics_result result;
            byte *physics_definition = definition + 0xd4;
            byte *physics = (byte *)creature + 0x17c;
            character_physics_initialize_contact_input((s_character_physics_update_input_datum_a *)&input,
                (s_source_a *)physics, (long)physics_definition, *(long *)((byte *)creature + 0xb4),
                platform_index, (bool)((state_flags >> 8) & 1), TEST_FIELD_BIT(creature->flags.is_airborne), false,
                false, was_launched, &position,
                (point3f *)&creature->forward, (point3f *)&creature->control);
            if (!(bool)((*(dword *)physics_definition >> 4) & 1))
            {
                input.is_valid = true;
                input.support_component_index = *(long *)((byte *)creature + 0x1a8);
            }
            else
            {
                input.is_valid = true;
            }
            character_physics_update_contacts(physics, (s_biped_physics_result *)&result,
                (s_biped_physics_input const *)&input);
            if (result.contact_flags & 1)
            {
                long airborne_ticks = *((byte *)creature + 0x130) + 1;
                if (airborne_ticks > 0xfe)
                    airborne_ticks = 0xfe;
                *((byte *)creature + 0x130) = (byte)airborne_ticks;
                *((byte *)creature + 0x131) = 0;
            }
            else
            {
                long ground_ticks = *((byte *)creature + 0x131) + 1;
                *((byte *)creature + 0x130) = 0;
                if (ground_ticks > 0xfe)
                    ground_ticks = 0xfe;
                *((byte *)creature + 0x131) = (byte)ground_ticks;
            }
            forward_flags_set(&creature->flags, 0x100, (bool)(result.contact_flags & 1));
            forward_flags_set(&creature->flags, 0x80, (bool)(result.contact_flags & 1));
            if (TEST_FIELD_BIT(creature->flags.is_airborne))
            {
                real threshold_scale = (bool)((*(dword *)physics_definition >> 3) & 1) ? 3.0f : 1.0f;
                if (*((byte *)creature + 0x131) * g_game_time_globals->rate > threshold_scale * 0.15f)
                    forward_flags_set(&creature->flags, 0x20, false);
            }
            else
            {
                real threshold_scale = (bool)((*(dword *)physics_definition >> 3) & 1) ? 3.0f : 1.0f;
                if (was_launched || *((byte *)creature + 0x130) * g_game_time_globals->rate > threshold_scale * 0.15f)
                    forward_flags_set(&creature->flags, 0x20, true);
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

short __stdcall objects_search_by_radius(long mask, dword type_mask, void const *location, point3f const *position,
    real radius, long *objects, short maximum_count);
bool game_is_team_hostile(short team, short other_team);
bool collision_trace_single_object(long flags, s_biped_ground_collision *output, long object_index,
    point3f const *point, vector3f const *vector, long ignore_object_index, long ignore_unit_index);
void damage_event_initialize(s_damage_event *data, long definition_index);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short region_index, short region_entry_index, vector3f const *normal);
void __stdcall damage_destroy_object(long object_index);
void object_set_position_and_axes(long object_index, point3f const *position, vector3f const *forward, vector3f const *up,
    s_location const *location, bool force_body_sync);
void __stdcall object_link_to_parent_node(long parent_index, long object_index, short node_index);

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

// Looks along the creature's velocity, 0.1 units farther than its radius, for the nearest living enemy biped
// and damages it. A target whose shield is up can get a damage effect of its own (+0x174 of the definition).
// By the definition's flags at +0xbc the creature then dies on a shield (bit 4) or attaches itself to the
// node it hit (bit 5), where it does damage every 0.2 seconds. Otherwise it bounces off. True if it struck
// something.
// @retail 0x119c10
long creature_strike_enemy_in_path(long creature_index)
{
    s_forward_object *creature = ((s_forward_object_header *)g_object_headers->data)[creature_index & 0xffff].object;
    long target_index = NONE;
    vector3f velocity;
    object_root_read_velocities(creature_index, &velocity, NULL);
    real speed = (real)sqrt(squared_length_jk(&velocity) + velocity.i * velocity.i);
    if (speed > 0.0001f)
    {
        real reach = *(real *)((byte *)creature + 0x3c) + 0.1f;
        real closest_fraction;
        long target_region;
        long target_node;
        long target_surface;
        point3f hit_point;
        vector3f hit_normal;
        s_location hit_location;
        /* The search is a block of its own to match the original's code. */
        {
            vector3f movement;
            real velocity_scale = reach / speed;
            vector3f_scale(&velocity, velocity_scale, &movement);
            closest_fraction = 3.402823466e+38f;
            long nearby_objects[16];
            long nearby_count = objects_search_by_radius(1, 3, (byte *)creature + 0x28, &creature->center, reach, nearby_objects, 16);
            for (long nearby_index = 0; nearby_index < nearby_count; nearby_index++)
            {
                long candidate_index = nearby_objects[nearby_index];
                s_forward_object *candidate = ((s_forward_object_header *)g_object_headers->data)[candidate_index & 0xffff].object;
                if (!TEST_FIELD_BIT(candidate->frozen)
                    && game_is_team_hostile(*(short *)((byte *)creature + 0x12e), *(short *)((byte *)candidate + 0x138)))
                {
                    s_creature_path_collision collision;
                    collision.material_type = NONE;
                    if (collision_trace_single_object(0x1800038, (s_biped_ground_collision *)&collision, candidate_index,
                        &creature->center, &movement, NONE, NONE) && collision.hit_kind == 4)
                    {
                        byte *hit_header = g_object_headers->data + (collision.object_index & 0xffff) * 12;
                        if (!hit_header[3] && closest_fraction > collision.hit_fraction)
                        {
                            target_index = collision.object_index;
                            target_node = collision.node_index;
                            target_region = collision.region_index;
                            target_surface = collision.bsp_surface_index;
                            hit_point = collision.point;
                            hit_normal = collision.normal;
                            hit_location = collision.end_location;
                            closest_fraction = collision.hit_fraction;
                        }
                    }
                }
            }
        }
        if (target_index != NONE)
        {
            byte *definition = g_tag_instances[creature->definition_index & 0xffff].bytes;
            long effect_index = *(long *)(definition + 0x16c);
            s_forward_object *target = ((s_forward_object_header *)g_object_headers->data)[target_index & 0xffff].object;
            bool dies_on_shield = false;
            if (target->shield_vitality > 0.0f)
            {
                dies_on_shield = (bool)((*(dword *)(definition + 0xbc) >> 4) & 1);
                if (*(long *)(definition + 0x174) != NONE)
                    effect_index = *(long *)(definition + 0x174);
            }
            if (effect_index != NONE)
            {
                s_creature_damage_buffer damage;
                *(short *)((byte *)&damage + 0x7c) = NONE;
                damage_event_initialize((s_damage_event *)&damage, effect_index);
                object_get_damage_owner(creature_index, (s_damage_owner *)((byte *)&damage + 8));
                *(s_location *)((byte *)&damage + 0x1c) = hit_location;
                *(point3f *)((byte *)&damage + 0x24) = hit_point;
                *(point3f *)((byte *)&damage + 0x30) = creature->center;
                damage_apply_to_object((s_damage_event *)&damage, target_index, target_node, target_region, target_surface, &hit_normal);
            }
            if (dies_on_shield)
                damage_destroy_object(creature_index);
            else if ((bool)((*(dword *)(definition + 0xbc) >> 5) & 1))
            {
                vector3f_negate(&hit_normal, &velocity);
                vector3f attached_left;
                vector3f attached_up;
                axes_from_forward_and_up(&velocity, &creature->up, &velocity, &attached_left, &attached_up);
                object_set_position_and_axes(creature_index, &hit_point, &velocity, &attached_up, &hit_location, false);
                object_link_to_parent_node(target_index, creature_index, (short)target_node);
                *((byte *)creature + 0x204) = (byte)real_to_long(g_game_time_globals->ticks_per_second * 0.2f);
            }
            else
            {
                real bounce_speed = (0.0f - dot3f(&hit_normal, &velocity)) * 1.7f;
                if (0.4f > bounce_speed)
                    bounce_speed = 0.4f;
                vector3f_add_scaled((vector3f const *)((byte *)creature + 0x88), &hit_normal, bounce_speed, &velocity);
                object_store_velocities(creature_index, &velocity, NULL, false);
                havok_object_set_velocity(creature_index, &velocity, NULL, 1);
                if (length_sq3f(&velocity) > 0.0001f)
                {
                    object_set_physics_at_rest(creature_index, false);
                    object_wake_with_parents(creature_index);
                    object_request_late_update(creature_index);
                }
            }
        }
    }
    return target_index != NONE;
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

void character_physics_initialize_movement_input(s_biped_physics_output *state, void *physics, void *animation_state, real speed_scale,
    long component_index, long object_index, void const *definition, long value, bool is_physics_active, bool is_turning,
    bool stops_at_facing_goal, bool is_landing, bool is_at_rest, bool is_airborne, bool lacks_ground, bool is_stunned,
    real gravity, real boost, vector3f const *control, point3f const *position,
    vector3f const *forward, vector3f const *up, vector3f const *facing_goal,
    vector3f const *facing, vector3f const *ground_velocity, long material);
void character_physics_set_flight_input(s_biped_physics_output *output, real bank_angle, long object_index, real crouch);
void character_physics_update_orientation(void *physics, vector3f const *forward, vector3f const *up, s_biped_physics_output *output);
void character_physics_set_walking_input(s_biped_physics_output *output, void *physics, bool airborne, bool limited, bool has_external_force, real rate, real crouch);
void __stdcall character_physics_compute_move(s_biped_physics_move *move, void *physics, s_biped_physics_output *output);

#include "object_velocities.h"

// Updates a creature: animation, facing, movement, attack and the countdowns. Bit 3 of the control flags at
// +0x144 lets it strike an enemy in its path. While it clings to a parent, the byte at +0x204 counts down to
// the next damage, 0.2 seconds each time. The word at +0x206 counts the ticks from its death to its
// destruction. True if the creature needs more updates.
// @retail 0x118700
bool __stdcall creature_update(long object_index)
{
    s_forward_object *creature = ((s_forward_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    byte *definition = g_tag_instances[creature->definition_index & 0xffff].bytes;
    s_animation_state *animation = (s_animation_state *)((byte *)creature + creature->animation_state_offset);
    s_creature_move_input move_input;
    *(short *)((byte *)&move_input + 0x50) = NONE;
    *(short *)((byte *)&move_input + 0x52) = NONE;
    bool is_active = false;
    if (*(long *)((byte *)creature + 0xb4) != NONE)
    {
        point3f position;
        object_get_world_position(object_index, &position);
        if (creature->flags.value & 1)
            is_active = true;
        else
        {
            creature_control_set_defaults((s_creature_control_request *)((byte *)creature + 0x13c));
            creature->requested_forward = creature->forward;
            creature->requested_up = creature->up;
        }
        s_creature_animation_request request;
        is_active |= creature_animation_update(object_index, &request);
        if (creature->parent_index == NONE)
            creature_update_facing(object_index);
        vector3f current_velocity;
        object_root_read_velocities(object_index, &current_velocity, NULL);
        byte *physics = (byte *)creature + 0x17c;
        s_forward_flags object_flags = creature->flags;
        word state_flags = *(word *)((byte *)creature + 0xc0);
        byte *physics_definition = definition + 0xd4;
        character_physics_initialize_movement_input((s_biped_physics_output *)&move_input, physics, animation, 1.0f,
            *(long *)((byte *)creature + 0xb4), object_index, physics_definition, 0xf,
            (bool)((state_flags >> 6) & 1), false, true, false,
            (bool)((state_flags >> 8) & 1), TEST_FIELD_BIT(object_flags.is_airborne),
            (bool)((object_flags.value >> 8) & 1), false, g_physics_globals->gravity, 1.0f,
            &creature->control, &position, &creature->forward, &creature->up,
            &creature->forward, &creature->forward, &current_velocity, 0);
        if ((bool)((*(dword *)physics_definition >> 4) & 1))
        {
            character_physics_set_flight_input((s_biped_physics_output *)&move_input, creature->turn, object_index, 0.0f);
            character_physics_update_orientation(physics, &creature->forward, &creature->up, (s_biped_physics_output *)&move_input);
        }
        else
            character_physics_set_walking_input((s_biped_physics_output *)&move_input, physics, false, false, TEST_FIELD_BIT(creature->flags.was_pushed), 0.0f, 0.0f);
        s_creature_move_output move;
        character_physics_compute_move((s_biped_physics_move *)&move, physics, (s_biped_physics_output *)&move_input);
        if ((bool)((*(dword *)physics_definition >> 4) & 1))
        {
            creature->forward = move.forward;
            creature->up = move.up;
            character_physics_update_orientation(physics, &creature->forward, &creature->up, (s_biped_physics_output *)&move_input);
        }
        bool is_moving = length_sq3f(&move_input.velocity) > 0.0f;
        forward_flags_set(&creature->flags, 0x10, is_moving);
        bool local_force = creature_is_moving(object_index);
        object_velocities_store(object_index, &move.linear_velocity, NULL);
        havok_object_set_velocity(object_index, &move.linear_velocity, NULL, local_force);
        creature_choose_move_animation(object_index, move.direction, (s_creature_control_request *)&request);
        creature_animation_apply_request(object_index, (s_creature_control_request *)&request);
        if (!TEST_FIELD_BIT(creature->frozen) && (*((byte *)creature + 0x144) & 8)
            && creature->parent_index == NONE)
            creature_strike_enemy_in_path(object_index);
        if (creature->parent_index != NONE)
        {
            if (!--*((char *)creature + 0x204))
            {
                creature_damage_parent(object_index);
                *((char *)creature + 0x204) = (char)real_to_long(g_game_time_globals->ticks_per_second * 0.2f);
            }
            is_active = true;
        }
        else
            *((char *)creature + 0x204) = NONE;
        if (!TEST_FIELD_BIT(creature->frozen) || !(*((byte *)creature + 0xc1) & 1))
        {
            *(long *)((byte *)creature + 0xbc) = g_game_time_globals->game_time;
            object_request_late_update(object_index);
            is_active = true;
        }
        if (*(short *)((byte *)creature + 0x206))
        {
            if (--*(short *)((byte *)creature + 0x206) <= 0)
                damage_destroy_object(object_index);
            is_active = true;
        }
        creature->flags.was_pushed = false;
    }
    return is_active;
}

/* the record of the creature object type: its sizes, callbacks and type list (object, then creature) */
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
