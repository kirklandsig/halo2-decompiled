// @flags /O2 /arch:SSE /Gr
/* The biped object type: its definition g_object_type_biped and its larger callbacks, with the helpers for
   movement, jumping and landing, falls, melee lunges, ragdolls, the ground below a biped and its animation.
   The short callbacks are in biped_object_callbacks.cpp; biped_lunge_and_ragdoll.cpp holds the physics of
   lunges and fallen bodies. */
#include "orientations_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "vector_scale.h"
#include "vector2f_products.h"
#include "normalize3d.h"
#include "havok_components.h"
#include "object_markers.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "bit_vector.h"
#include "havok_bsp_surface_keys.h"
#include "physics_globals.h"
#include "animation_state.h"
#include "unit_weapon_views.h"
#include "object_tag_definitions.h"
#include <math.h>
#include <string.h>

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif

/* defined in biped_lunge_and_ragdoll.cpp */
void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine);

/* the length of one game tick in seconds */
PRIVATE inline real biped_tick_length()
{
	return g_game_time_globals->rate;
}

/* the biped's state_flags as single bits */
struct s_biped_flags_348
{
	word field_0 : 1;
	word field_1 : 1;
	word field_2 : 1;
	word field_3 : 1;
	word field_4 : 1;
	word field_5 : 1;
	word field_6 : 1;
	word field_7 : 1;
	word field_8 : 1;
	word field_9 : 1;
	word field_a : 1;
	word field_b : 1;
	word field_c : 1;
	word field_d : 1;
	word field_e : 1;
	word field_f : 1;
};

/* where one of an object's variable blocks is: its size and its offset from
   the object, in bytes */
struct s_biped_block
{
	short size;
	short offset;
};

/* The biped: the fields of every unit, then its own from +0x334. physics_mode is 1 walking, 2 flying, 3 a
   fallen body, 4 and 5 moved by an animation, and 6 a melee lunge. The state of the present mode starts at
   +0x3ec, so the fields from there on mean something else in each mode. */
struct s_biped
{
	long definition_index;
	dword object_flags;
	byte unknown008[0xc];
	long parent_object_index;
	byte unknown018[0x64 - 0x18];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	real scale;
	byte unknown0a4[0xb4 - 0xa4];
	long havok_component_index;
	long platform_index;
	long recent_active_tick;
	word havok_state_flags;
	byte unknown0c2[0xd4 - 0xc2];
	long network_entity_index;
	byte unknown0d8[0x10a - 0xd8];
	byte vitality_flags;
	byte unknown10b;
	s_biped_block start_orientations;
	s_biped_block orientations;
	short node_matrices_size;
	short node_matrices_offset;
	byte unknown118[0x12c - 0x118];
	long actor_index;
	byte unknown130[0x134 - 0x130];
	dword unit_flags;
	byte unknown138[0x13c - 0x138];
	long player_index;
	byte unknown140[0x148 - 0x140];
	dword control_flags;
	byte unknown14c[0x150 - 0x14c];
	vector3f facing_goal;
	vector3f aiming_goal;
	vector3f aiming_direction;
	byte unknown174[0x180 - 0x174];
	vector3f looking_goal;
	vector3f looking_direction;
	byte unknown198[0x1b0 - 0x198];
	vector3f control;
#if GAME_BUILD
	byte aiming_mode; /* a number and not a bool: a recorded animation puts any value here */
#else
	bool aiming_mode;
#endif
	byte unknown1bd[0x1fc - 0x1bd];
	short seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char current_weapon_index;
	byte unknown213[0x2c4 - 0x213];
	real crouch;
	byte unknown2c8[0x2e4 - 0x2c8];
	real movement_stun;
	byte unknown2e8[0x33e - 0x2e8];
	short animation_control_offset;
	byte unknown340[0x348 - 0x340];
	/* Bits: 0 off the ground, 1 slipping, 3 a copy of physics flag 1 of the definition, 4 sprinting, 5 a
	   lunge has turned the aim, 6 the next landing is a hard one, 7 an external force acts on it this tick, 8
	   the ragdoll could not start, 9 it had to wait because too many were active, 10 it never becomes a
	   ragdoll, 11 the movement of this tick is applied, 12 contact_normal and ground_hit_position are valid,
	   13 crouched by a fast lunge, 14 the change of height for that has started, 15 killed by a fall or a
	   kill volume. */
	union
	{
		word state_flags;
		s_biped_flags_348 flags_348_bits;
	};
	byte animation_movement_class;
	/* 0 no ragdoll, 1 an active ragdoll, 2 a ragdoll at rest that keeps its pose */
	union
	{
		byte ragdoll_mode;
		char ragdoll_state;
	};
	short landing_kind;
	byte landing_ticks;
	byte landing_duration_ticks;
	long ground_probe_time;
	long ground_surface_index;
	long ground_sector_index;
	long ground_instance_index;
	long ground_object_index;
	long ground_bsp_key;
	point3f last_ground_position;
	vector3f contact_normal;
	point3f ground_hit_position;
	long last_fall_dialogue_time;
	long melee_target_index;
	long bump_object_index;
	byte bump_ticks;
	char airborne_ticks;
	byte slipping_ticks;
	byte pivot_effect_ticks;
	char jump_ticks;
	byte stun_ticks;
	byte jump_hold_ticks;
	byte footstep_scale;
	real bank_angle;
	real torso_lean_fraction;
	byte idle_transition_state[2];
	char lunge_height_steps;
	byte long_fall_ticks;
	byte unknown3ac[0x3c8 - 0x3ac];
	bool has_camera_offset;
	byte unknown3c9[3];
	point3f camera_head_offset;
	long character_definition_index;
	byte physics_mode;
	byte unknown3dd[3];
	long physics_object_index;
	long carrier_object_index;
	long settled_carrier_index;
	long flight_recovery_ticks;
	byte unknown3f0[0x3f8 - 0x3f0];
	byte is_fast_lunge;
	byte is_lunge_active;
	byte unknown3fa[0x404 - 0x3fa];
	long ragdoll_platform_node_index;
	long support_component_index;
	byte unknown40c[0x434 - 0x40c];
	real lunge_distance_limit;
	byte unknown438[0x444 - 0x438];
	vector3f lunge_initial_aim;
	byte unknown450[0x45c - 0x450];
	real landing_velocity;
};

struct s_biped_header
{
	byte unknown00[8];
	s_biped *biped;
};

/* rounds to an integer in the processor's current rounding mode */
__forceinline long vehicle_round_ticks(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

#define BIPED_GET(index) (((s_biped_header *)g_object_headers->data)[(index) & 0xffff].biped)
#define BIPED_DEFINITION_GET(biped) (g_tag_instances[(biped)->definition_index & 0xffff].bytes)
/* the same definition with its type (object_tag_definitions.h): that of a biped, of a unit (such as the
   vehicle a biped rides) or of any object */
#define BIPED_DEFINITION(biped) ((s_biped_definition *)BIPED_DEFINITION_GET(biped))
#define UNIT_DEFINITION(unit) ((s_unit_definition *)BIPED_DEFINITION_GET(unit))
#define OBJECT_DEFINITION(object) ((s_object_definition *)BIPED_DEFINITION_GET(object))

void __stdcall unit_apply_placement(long unit_index, void const *placement);
void __stdcall biped_on_physics_detached(long biped_object_index);
bool biped_is_airborne(long object_index);
bool biped_is_grabbing(long unit_index);
bool command_script_get_crouch_speed(long actor_index, real *value);

/* Places a biped from its scenario datum. The part that all units share starts at +0x4c. */
// @retail 0xdc4a0
void __stdcall biped_place(long biped_object_index, byte const *placement)
{
	unit_apply_placement(biped_object_index, placement + 0x4c);
}

/* Gives a new biped the same clean state as one whose physics is detached. */
// @retail 0xdc540
bool __stdcall biped_on_create(long biped_object_index, long a, long b)
{
	biped_on_physics_detached(biped_object_index);
	return true;
}

/* How the animation set with this name moves a biped: 0 for standing idle and turning in place, 1 for
   stepping in the four directions and for being in the air, 2 for every other one. */
// @retail 0xdd300
char biped_animation_get_movement_class(long name)
{
	char result = 2;

	switch (name)
	{
	case 0xa00000f:
	case 0x900000e:
	case 0x400000c:
		result = 0;
		break;
	case 0x800001e:
	case 0x9000015:
	case 0x9000016:
	case 0xa000014:
	case 0xa000017:
	case 0xd000042:
		result = 1;
		break;
	}
	return result;
}

/* The change of the biped's crouch (0 standing, 1 crouched) in this tick, at the definition's speed or the
   one that the command script of its actor sets. It goes up while the biped is to crouch (bit 23 of
   unit_flags), else down. A fast lunge that crouches the biped does so at once. */
// @retail 0xdd7d0
real biped_get_crouch_change(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);
	real speed = *(real *)(definition + 0x250);
	real change;

	if (biped->actor_index != NONE &&
		*(long *)(g_actors->data + (biped->actor_index & 0xffff) * 0x888 + 0x858) != NONE)
	{
		command_script_get_crouch_speed(biped->actor_index, &speed);
	}
	change = g_game_time_globals->rate * speed;
	if (TEST_FIELD_BIT((biped->unit_flags >> 23) & 1))
	{
		real remaining = 1.0f - biped->crouch;

		if (change > remaining)
		{
			change = remaining;
		}
	}
	else
	{
		change = 0.0f - (change > biped->crouch ? biped->crouch : change);
	}
	if (biped->physics_mode == 6 && biped->is_fast_lunge && (TEST_FIELD_BIT((biped->state_flags >> 13) & 1)))
	{
		change = 1.0f - biped->crouch;
		if (!(1.0f > change))
		{
			change = 1.0f;
		}
	}
	return change;
}

/* The vertical speed that belongs to this tick's change of crouch, for a biped in the air or crouched by a
   lunge; false if there is none. biped_apply_physics_movement adds that speed and biped_late_update takes it
   out again after the physics. */
// @retail 0xdd8e0
bool __stdcall biped_crouch_get_vertical_speed(long biped_object_index, real *height_change)
{
	byte *definition = BIPED_DEFINITION_GET(BIPED_GET(biped_object_index));
	real change = biped_get_crouch_change(biped_object_index);
	bool result = false;

	if (!TEST_FIELD_BIT((*(dword *)(definition + 0x264) >> 1) & 1) &&
		(biped_is_airborne(biped_object_index) || biped_is_grabbing(biped_object_index)) && change != 0.0f)
	{
		*height_change = (*(real *)(definition + 0x268) - *(real *)(definition + 0x26c)) *
			g_game_time_globals->ticks_per_second * change;
		result = true;
	}
	return result;
}

struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;

/* Whether the biped stands on a surface of the structure itself, not of an instance or an object, that has
   flag bit 0 set. biped_get_ground_location does not remember such ground and probes for it again. */
// @retail 0xddf60
bool biped_ground_is_uncacheable(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool result = false;

	if (biped->ground_instance_index == NONE && biped->ground_surface_index != NONE && biped->ground_object_index == NONE)
	{
		result = *(*(byte **)((byte *)g_structure_collision_bsp + 0x2c) + biped->ground_surface_index * 8 + 4) & 1;
	}
	return result;
}

/* Whether the biped's physics must stay awake: it flies, lunges, is moved by an animation, is in the air or
   has a movement control pushed, or the surface below it has a velocity of its own. A fallen body stays awake
   only for the last reason, and a ragdoll for none of them. */
// @retail 0xddfb0
bool biped_has_reason_to_wake(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool resting = false;

	if (!biped->ragdoll_mode)
	{
		if (biped->havok_component_index != NONE)
		{
			s_havok_component *component = havok_component_get(biped->havok_component_index);

			if (*(byte *)(*(byte **)((byte *)component + 0x70) + 0x44) && !(TEST_FIELD_BIT((component->flags >> 18) & 1)))
			{
				resting = true;
			}
		}
		if (biped->physics_mode == 6)
		{
			return true;
		}
		if (biped->physics_mode == 3)
		{
			return resting;
		}
		if (!(0.0001f > (real)fabs(biped->control.i * biped->control.i + biped->control.j * biped->control.j +
			biped->control.k * biped->control.k)))
		{
			return true;
		}
		long mode = biped->physics_mode;

		if (mode == 4 || mode == 5 || biped_is_airborne(biped_object_index))
		{
			return true;
		}
	}
	return resting;
}

/* the input for a contact test of the biped (character_physics_update_contacts), with the fields that are set
   here; character_physics_initialize_contact_input fills the others */
struct s_character_physics_update_input_datum_a;
struct s_source_a;
struct s_biped_physics_input
{
	byte unknown00[0x14];
	bool valid;
	byte unknown15[0x44 - 0x15];
	long support_component_index;
	bool dead;
	byte unknown49[3];
	point3f position;
};

transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);
void character_physics_initialize_contact_input(s_character_physics_update_input_datum_a *datum, s_source_a *source, long movement_settings,
	long havok_component_index, long platform_object_index,
	bool b0, bool b1, bool b2, bool b3, bool b4, point3f *p1, point3f *p2, point3f *p3);
void havok_component_rigid_body_position_get(long rigid_body_index, s_havok_component *component,
	point3f *position);

/* Fills the input for the contact test: the biped's place, facing, controls and the platform that carries it,
   and what its physics mode needs. A definition with unit flag 11 uses the direction of the body, others the
   direction of aim. flag tells that the biped jumped in this tick. */
// @retail 0xdd0d0
void __stdcall biped_build_contact_input(long biped_object_index, s_biped_physics_input *input, bool flag)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);
	word const *animation_flags = (word const *)((byte *)biped + biped->animation_control_offset);
	transform4x3f matrix;
	vector3f facing;

	object_compute_world_transform(biped_object_index, &matrix);
	if (field_bit_test(*(dword *)(definition + 0xbc), 11))
	{
		facing = matrix.forward;
	}
	else
	{
		facing = BIPED_GET(biped_object_index)->aiming_direction;
	}
	character_physics_initialize_contact_input((s_character_physics_update_input_datum_a *)input, (s_source_a *)&biped->physics_mode,
		(long)(definition + 0x264), biped->havok_component_index,
		field_bit_test(biped->havok_state_flags, 2) || field_bit_test(biped->havok_state_flags, 1) ? biped->platform_index : NONE,
		field_bit_test(biped->havok_state_flags, 8), biped_is_airborne(biped_object_index),
		field_bit_test(*animation_flags, 2) && field_bit_test(*animation_flags, 4),
		0.16f > biped->jump_ticks * g_game_time_globals->rate, flag, &matrix.position, (point3f *)&facing,
		(point3f *)&biped->control);
	switch (biped->physics_mode)
	{
	case 1:
		input->valid = true;
		input->support_component_index = biped->support_component_index;
		break;
	case 2:
	case 6:
		input->valid = true;
		break;
	case 3:
		input->dead = biped->ragdoll_mode != 0;
		input->valid = true;
		break;
	case 4:
	case 5:
	{
		s_havok_component *component = havok_component_get(biped->havok_component_index);
		point3f position;

		havok_component_rigid_body_position_get(havok_component_main_rigid_body_index_get(component), component,
			&position);
		input->position = position;
		input->valid = true;
		break;
	}
	default:
		__assume(0);
	}
}

bool __stdcall unit_clamp_aim_direction(long unit_index, vector3f *direction, bool looking);
bool unit_animation_overlay_is_playing(long object_index);
void biped_camera_get_horizontal_axes(vector3f const *forward, vector3f const *up, vector2f *forward2d,
	vector2f *left2d);

/* Moves the camera offset of a player's biped (camera_head_offset) toward the present place of its head
   marker relative to its root node, by at most 0.01 units per tick along each axis. The offset is in the
   horizontal axes of the aim. The first call sets it at once, and it stays as it is while an animation
   overlay plays. */
// @retail 0xde190
void biped_camera_update_offset(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->player_index != NONE && !unit_animation_overlay_is_playing(biped_object_index))
	{
		transform4x3f const *nodes = object_node_matrix(object_get(biped_object_index), 0);
		s_object_marker marker;
		vector3f offset;
		vector3f aim;
		vector2f forward;
		vector2f left;
		point3f local;

		if (!object_find_markers(biped_object_index, 0xb0000dd, &marker, 1, false))
		{
			object_find_markers(biped_object_index, 0x4000095, &marker, 1, false);
		}
		offset.i = marker.matrix.position.x - nodes->position.x;
		offset.j = marker.matrix.position.y - nodes->position.y;
		offset.k = marker.matrix.position.z - nodes->position.z;
		aim = biped->aiming_direction;
		unit_clamp_aim_direction(biped_object_index, &aim, 0);
		biped_camera_get_horizontal_axes(&aim, &biped->up, &forward, &left);
		local.x = forward.j * offset.j + forward.i * offset.i;
		local.y = left.j * offset.j + left.i * offset.i;
		local.z = offset.k;
		if (biped->has_camera_offset)
		{
			for (long component = 0; component < 3; ++component)
			{
				real *current = &biped->camera_head_offset.n[component];
				real difference = local.n[component] - *current;
				if (difference < -0.01f)
					difference = -0.01f;
				else if (difference > 0.01f)
					difference = 0.01f;
				biped->camera_head_offset.n[component] += difference;
			}
		}
		else
		{
			biped->camera_head_offset = local;
			biped->has_camera_offset = true;
		}
	}
}

point3f *object_get_world_position(long object_index, point3f *result);
void biped_restore_default_physics(long unit_index);

/* Clears the biped's state: flags, landing, stun, crouch, melee target and ground, and returns it to its
   default physics mode. A jump_ticks of 0x7f stands for a jump long ago. */
// @retail 0xde4c0
void __stdcall biped_on_physics_detached(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_biped *current;

	biped->state_flags = 0;
	biped->animation_movement_class = 0;
	biped->ragdoll_mode = 0;
	biped->landing_ticks = 0;
	biped->landing_duration_ticks = 0;
	biped->landing_kind = NONE;
	biped->last_fall_dialogue_time = NONE;
	biped->melee_target_index = NONE;
	biped->bump_object_index = NONE;
	biped->bump_ticks = 0;
	biped->airborne_ticks = 0;
	biped->slipping_ticks = 0;
	biped->pivot_effect_ticks = 0;
	biped->jump_ticks = 0x7f;
	biped->stun_ticks = 0;
	biped->jump_hold_ticks = 0;
	biped->crouch = 0.0f;
	biped->bank_angle = 0.0f;
	biped->torso_lean_fraction = 0.0f;
	object_get_world_position(biped_object_index, &biped->last_ground_position);
	current = BIPED_GET(biped_object_index);
	current->ground_surface_index = NONE;
	current->ground_sector_index = NONE;
	current->ground_instance_index = NONE;
	current->ground_object_index = NONE;
	current->ground_bsp_key = NONE;
	current->ground_probe_time = NONE;
	word_flags_set(&biped->state_flags, 3, TEST_FIELD_BIT((definition->biped.flags >> 1) & 1));
	biped->character_definition_index = NONE;
	biped->physics_object_index = biped_object_index;
	biped->physics_mode = 0;
	biped->carrier_object_index = NONE;
	biped->settled_carrier_index = NONE;
	biped_restore_default_physics(biped_object_index);
}

bool __stdcall biped_can_see_melee_target(long biped_object_index, long target_index);
void character_physics_set_mode(void *state, long a);

/* Starts a lunge at a melee target, which switches the physics to mode 6; NONE forgets the target. flag asks
   for a fast lunge, which crouches a standing biped (state bit 13) and needs no clear view. For any other
   lunge of a player's biped the target must be in sight. */
// @retail 0xdee60
void biped_set_melee_target(long biped_object_index, long target_index, bool flag)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (target_index != NONE)
	{
		if (biped->physics_mode != 6)
		{
			biped->state_flags &= ~0x2000;
			biped->lunge_height_steps = 0;
			if (flag || biped->player_index == NONE || biped_can_see_melee_target(biped_object_index, target_index))
			{
				biped->melee_target_index = target_index;
				character_physics_set_mode(&biped->physics_mode, 6);
				biped->is_fast_lunge = flag;
				biped->lunge_initial_aim = biped->aiming_direction;
				if (flag && !TEST_FIELD_BIT((biped->unit_flags >> 23) & 1))
				{
					biped->state_flags |= 0x2000;
				}
			}
			else
			{
				biped->melee_target_index = NONE;
			}
		}
	}
	else
	{
		biped->melee_target_index = NONE;
	}
}

/* the input of a movement step, in spite of its name: biped_build_movement_input fills it and
   character_physics_compute_move reads it */
struct s_biped_physics_output
{
	byte unknown00[0x50];
	short animation_graph_index;
	short animation_index;
	byte unknown54[0xf0 - 0x54];
	real ground_height;
	byte unknownf4[0x150 - 0xf4];
};

long object_get_controlling_parent(long object_index);
void __stdcall biped_request_vehicle_airborne_dialogue(long biped_object_index);
void biped_check_fatal_descent(long biped_object_index);
long game_time_seconds_to_ticks(real seconds);
bool unit_request_by_type(long unit_index, long type);
bool __stdcall biped_update_stun_recovery(long biped_object_index);
bool __stdcall biped_update_facing(long biped_object_index, long *names);
void __stdcall biped_build_movement_input(long biped_object_index, s_biped_physics_output *output);
void character_physics_update_orientation(void *physics, vector3f const *forward, vector3f const *up, s_biped_physics_output *output);
bool __stdcall biped_apply_physics_movement(long biped_object_index, long *names, s_biped_physics_output *output);
bool __stdcall biped_update_ragdoll(long biped_object_index);
bool __stdcall biped_update_ragdoll_animation(long biped_object_index, long *names, s_biped_physics_output *output);
void __stdcall biped_manage_fall_and_tumble(long biped_object_index, long *names);
void __stdcall biped_advance_touchdown_recovery(long biped_object_index, long *names);
void biped_play_skid_effect(long biped_object_index);
void biped_play_pivot_effect(long biped_object_index);
real vector3f_normalize_get_length(vector3f *v);
bool unit_animation_base_is_unfinished(long unit_index);
void object_request_late_update(long object_index);
void simulation_entity_mark_changed(long index, dword mask);
bool __stdcall unit_action_advance_active_requests(long unit_index);
bool __stdcall unit_animation_advance_channels(long unit_index, long *names);
extern vector3f *g_real_math_zero_vector3d;

/* the byte at +0x10a as bits */
struct s_biped_flags_10a_view
{
	word bit0 : 1;
	word bit1 : 1;
	word body_depleted : 1;
	word unknown3 : 4;
	word is_damage_immune : 1;
};

// The update of each tick. A biped that rides in a vehicle or on another biped only gets its animation, and
// asks to leave a vehicle that has been upside down for longer than the seat allows (0.55 seconds by default;
// +0x34b of a vehicle counts those ticks). A free one also turns and moves. Returns true while the biped must
// stay awake. names is the request for the animation: the mode, the set, a byte that lets the set replace one
// that it otherwise could not, and a byte that tells whether the biped crouches. The biped is fetched again
// after object_request_late_update to match the original's code.
// @retail 0xdd360
bool __stdcall biped_tick_movement_and_animation(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	long parent_index = object_get_controlling_parent(biped->parent_object_index);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
	bool changed = false;
	long names[3];

	if (biped->havok_component_index != NONE)
	{
		memset(names, 0, sizeof(names));
		names[0] = 0x7000101;
		names[1] = 0x400000c;
		changed = biped_update_stun_recovery(biped_object_index);
		if (parent_index != NONE)
		{
			s_biped_header *header = &((s_biped_header *)g_object_headers->data)[parent_index & 0xffff];
			long parent_type = ((byte *)header)[3];

			if (parent_type == 1)
			{
				s_biped *vehicle = header->biped;

				biped_request_vehicle_airborne_dialogue(biped_object_index);
				if (*((byte *)g_current_game_options + 0xc) != 4)
				{
					biped_check_fatal_descent(biped_object_index);
				}
				if (*((byte *)g_current_game_options + 0xc) != 4 && vehicle->ragdoll_mode > 0)
				{
					long delay = vehicle_round_ticks(g_game_time_globals->ticks_per_second * 0.55f);

					if (biped->seat_index != NONE)
					{
						s_unit_definition *parent_unit_tag = UNIT_DEFINITION(BIPED_GET(biped->parent_object_index));
						byte *seat = (byte *)parent_unit_tag->unit.seats.address + biped->seat_index * 0xb0;

						if (*(real *)(seat + 0x20) > 0.0f)
						{
							delay = game_time_seconds_to_ticks(*(real *)(seat + 0x20));
						}
					}
					if (vehicle->ragdoll_mode > delay)
					{
						unit_request_by_type(biped_object_index, 0x1e);
					}
				}
				changed = true;
			}
			else if (parent_type == 0)
			{
				names[1] = TEST_FIELD_BIT(((s_biped_flags_10a_view *)&header->biped->vitality_flags)->body_depleted) ? 0x700003d : 0x1000003c;
				changed = true;
			}
		}
		else
		{
			s_biped_physics_output output;

			if (TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->body_depleted) ||
				(biped->physics_mode != 2 && !(TEST_FIELD_BIT((definition->biped.physics.flags >> 3) & 1))))
			{
				biped->facing_goal.k = 0.0f;
				if (vector3f_normalize_get_length(&biped->facing_goal) == 0.0f)
				{
					biped->facing_goal = *g_real_math_forward3d;
				}
			}
			biped->animation_movement_class = biped_animation_get_movement_class(*(long *)(state + 0x7c));
			if (0.1f * 0.1f > length_sq3f(&biped->control))
			{
				biped->control = *g_real_math_zero_vector3d;
			}
			if (TEST_FIELD_BIT(biped->state_flags & 1))
			{
				if (biped->airborne_ticks < 0x7f)
				{
					biped->airborne_ticks++;
				}
				changed = true;
			}
			else
			{
				biped->airborne_ticks = 0;
			}
			if (TEST_FIELD_BIT((biped->state_flags >> 1) & 1))
			{
				if ((char)biped->slipping_ticks < 0x7f)
				{
					biped->slipping_ticks++;
				}
				changed = true;
			}
			else
			{
				biped->slipping_ticks = 0;
			}
			output.animation_graph_index = NONE;
			output.animation_index = NONE;
			changed |= biped_update_facing(biped_object_index, names);
			biped_build_movement_input(biped_object_index, &output);
			character_physics_update_orientation(&biped->physics_mode, &biped->forward, &biped->up, &output);
			changed |= biped_apply_physics_movement(biped_object_index, names, &output);
			switch (biped->physics_mode)
			{
			case 1:
				if (biped_is_airborne(biped_object_index))
				{
					biped_manage_fall_and_tumble(biped_object_index, names);
				}
				else if (biped->landing_kind != NONE)
				{
					biped_advance_touchdown_recovery(biped_object_index, names);
				}
				else if (TEST_FIELD_BIT((biped->state_flags >> 1) & 1))
				{
					biped_play_skid_effect(biped_object_index);
				}
				changed = true;
				break;
			case 3:
				changed |= biped_update_ragdoll(biped_object_index);
				changed |= biped_update_ragdoll_animation(biped_object_index, names, &output);
				break;
			}
			biped_play_pivot_effect(biped_object_index);
		}
		biped_camera_update_offset(biped_object_index);
		if (TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->body_depleted) && (*((byte *)biped + 0xc1) & 1))
		{
			if (unit_animation_base_is_unfinished(biped_object_index))
			{
				object_request_late_update(biped_object_index);
				changed = true;
			}
			else
			{
				*(byte *)&biped->state_flags &= ~3;
			}
		}
		else
		{
			biped->recent_active_tick = g_game_time_globals->game_time;
			object_request_late_update(biped_object_index);
			biped = BIPED_GET(biped_object_index);
			changed = true;
			if (biped->network_entity_index != NONE)
			{
				simulation_entity_mark_changed(biped->network_entity_index, 4);
			}
		}

		bool action = unit_action_advance_active_requests(biped_object_index);

		changed |= unit_animation_advance_channels(biped_object_index, names) | action;
	}
	return changed;
}

/* What character_physics_update_contacts finds. flags: bit 0 the biped is off the ground, bit 1 it has just
   landed. contact_index is an index into the contacts of its havok component. */
struct s_biped_physics_result
{
	byte unknown00[4];
	byte flags;
	byte unknown05[3];
	long contact_index;
	long supporting_object_index;
};

struct s_damage_event
{
	long definition_index;
	dword flags;
	byte owner[0x7c - 0x8];
	short material_index;
	byte unknown7e[0x84 - 0x7e];
#if GAME_BUILD
	byte attack_category; /* a kind of damage and two flags: see damage.cpp */
#else
	bool attack_category;
#endif
	byte unknown85[0x88 - 0x85];
};

struct s_damage_owner;
struct s_table_holder;
void biped_check_long_fall(long biped_object_index);
bool kill_volume_is_object_inside(long biped_object_index);
void damage_event_initialize(s_damage_event *data, long definition_index);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void object_store_velocities(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool unknown);
void havok_object_set_velocity(long object_index, void *a, void *b, bool c);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_wake_with_parents(long object_index);
bool biped_update_jump_control(long biped_object_index);
bool havok_component_any_rigid_body_active(s_havok_component *component);
void character_physics_update_contacts(void *physics, s_biped_physics_result *result, s_biped_physics_input const *input);
bool havok_component_unknown10_recent(s_havok_component const *component);
void biped_begin_landing_recovery(long biped_object_index, real height);
real vector3f_normalize_or_default(vector3f *v, vector3f const *fallback);
void __stdcall biped_track_supporting_object(long biped_object_index, long unknown, void *a);
void *collision_model_object_resolve_bsp_key(s_table_holder *holder, dword position);
long object_get_root(long object_index);
extern long *g_havok_scenery_map;

/* whether the first flag of a surface in a collision bsp's surfaces is set */
#define BIPED_SURFACE_FLAG(bsp, surface) (*(*(byte **)((byte *)(bsp) + 0x2c) + (surface) * 8 + 4) & 1)

/* The second update of a tick, after the physics: applies the crouch and the jump control, kills a biped in a
   kill volume, and tests the contacts for the ground the biped stands on, which may belong to the structure,
   to an instance of geometry or to an object. An instance's surface with flag bit 0 set is not remembered. */
// The order of the ground tests and stores is written this way to match the original's code.
// @retail 0xdd990
void __stdcall biped_late_update(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(biped->havok_component_index);
		s_biped *root = BIPED_GET(object_get_root(biped_object_index));
		real crouch_change = biped_get_crouch_change(biped_object_index);
		real height_change;
		bool physics;

		biped_check_long_fall(biped_object_index);
		if (!(*((byte *)root + 0xc1) & 1) && kill_volume_is_object_inside(biped_object_index))
		{
			word_flags_set(&biped->state_flags, 15, true);
			if (*((byte *)g_current_game_options + 0xc) != 4)
			{
				s_damage_event data;

				data.material_index = NONE;
				damage_event_initialize(&data, *(long *)(*(byte **)((byte *)g_globals_tag + 0x144) + 0x28));
				data.attack_category = true;
				data.flags |= 4;
				object_get_damage_owner(biped_object_index, (s_damage_owner *)data.owner);
				damage_apply_to_object(&data, biped_object_index, NONE, NONE, NONE, NULL);
			}
		}
		if (biped_crouch_get_vertical_speed(biped_object_index, &height_change))
		{
			vector3f velocity;

			object_root_read_velocities(biped_object_index, &velocity, NULL);
			velocity.k -= height_change;
			object_store_velocities(biped_object_index, &velocity, NULL, false);
			havok_object_set_velocity(biped_object_index, &velocity, NULL, 1);
			/* Added in this order to match the original's code. */
			real speed_squared = velocity.i * velocity.i + velocity.k * velocity.k;

			speed_squared += velocity.j * velocity.j;
			if (speed_squared > 0.0001f)
			{
				object_set_physics_at_rest(biped_object_index, false);
				object_wake_with_parents(biped_object_index);
				object_request_late_update(biped_object_index);
			}
		}
		biped->crouch = PIN(crouch_change + biped->crouch, 0.0f, 1.0f);
		word_flags_set(&biped->state_flags, 11, false);
		physics = biped_update_jump_control(biped_object_index);
		if (havok_component_any_rigid_body_active(component) || physics || !(TEST_FIELD_BIT((biped->havok_state_flags >> 6) & 1)))
		{
			word_flags_set(&biped->state_flags, 12, false);
			object_get_world_position(biped_object_index, &biped->last_ground_position);
			if (!(TEST_FIELD_BIT((biped->havok_state_flags >> 8) & 1)))
			{
				biped->ground_surface_index = NONE;
				biped->ground_sector_index = NONE;
				biped->ground_instance_index = NONE;
				biped->ground_object_index = NONE;
				biped->ground_bsp_key = NONE;
			}
			if ((biped->parent_object_index == NONE && (TEST_FIELD_BIT((biped->havok_state_flags >> 6) & 1))) ||
				(biped->physics_mode == 3 && biped->ragdoll_platform_node_index != NONE))
			{
				s_biped_physics_input input;
				s_biped_physics_result result;
				long contact;

				biped_build_contact_input(biped_object_index, &input, physics);
				character_physics_update_contacts(&biped->physics_mode, &result, &input);
				contact = result.contact_index;
				if (!(*((byte *)biped + 0xc1) & 1) && contact != NONE &&
					PIN(contact, 0, component->contacts.size) == contact)
				{
					byte *entry = (byte *)component->contacts.data + contact * 0x48;
					dword key = *(dword *)(entry + 4);
					bool found = false;

					if (key != NONE)
					{
						long index = key & 0xffff;
						long surface = (key >> 16) & 0x1fff;

						switch (key >> 29)
						{
						case 1:
							biped->ground_instance_index = NONE;
							biped->ground_surface_index = index;
							biped->ground_object_index = NONE;
							biped->ground_bsp_key = NONE;
							biped->ground_sector_index = NONE;
							found = true;
							break;
						case 5:
						{
							byte *structure = (byte *)g_loaded_level_section;
							byte *instance = *(byte **)(structure + 0x144) + index * 0x58;
							byte *definition = *(byte **)(structure + 0x13c) + *(short *)(instance + 0x34) * 0xc8;
							byte *bsp = *(byte **)(*(byte **)(definition + 0xb4) + 0xc);

							if (!BIPED_SURFACE_FLAG(bsp, surface))
							{
								biped->ground_instance_index = index;
								biped->ground_surface_index = surface;
								biped->ground_object_index = NONE;
								biped->ground_bsp_key = NONE;
								biped->ground_sector_index = NONE;
							}
							else
							{
								biped->ground_instance_index = index;
							}
							found = true;
							break;
						}
						case 4:
						{
							long object_index = g_havok_scenery_map[index];

							if (object_index != NONE && (TEST_FIELD_BIT((BIPED_GET(object_index)->object_flags >> 22) & 1)))
							{
								s_biped *object = BIPED_GET(object_index);
								byte *model = g_tag_instances[OBJECT_DEFINITION(object)->model.tag_index & 0xffff].bytes;
								byte *region = *(byte **)(model + 0x74) + (surface & 0x1f) * 0x10;
								long permutation = (char)(*(byte **)(region + 0xc))[(surface >> 5 & 0xff) * 8 + 5];
								dword position = (((char)region[4] << 8) | (permutation & 0xff)) << 16;
								s_lookup lookup;
								s_lookup *lookup_pointer = &lookup;

								if (lookup_pointer->initialize(object_index))
								{
									byte *bsp = (byte *)collision_model_object_resolve_bsp_key((s_table_holder *)lookup_pointer, position);

									if (!BIPED_SURFACE_FLAG(bsp, *(long *)(entry + 0xc)))
									{
										biped->ground_instance_index = NONE;
										biped->ground_object_index = object_index;
										biped->ground_surface_index = *(long *)(entry + 0xc);
										biped->ground_bsp_key = position;
										biped->ground_sector_index = NONE;
										found = true;
									}
								}
							}
							break;
						}
						}
					}
					if (!found && *(long *)(entry + 0x18) != NONE &&
						(TEST_FIELD_BIT((BIPED_GET(*(long *)(entry + 0x18))->object_flags >> 22) & 1)))
					{
						biped->ground_instance_index = NONE;
						biped->ground_object_index = *(long *)(entry + 0x18);
						biped->ground_surface_index = NONE;
						biped->ground_bsp_key = NONE;
						biped->ground_sector_index = NONE;
					}
				}
				if (biped->physics_mode == 1 && (result.flags & 2))
				{
					real height = biped->landing_velocity;

					if (havok_component_unknown10_recent(component))
					{
						height = component->recent_impact_speed + height;
					}
					biped_begin_landing_recovery(biped_object_index, height);
				}
				if (contact != NONE)
				{
					byte *entry = (byte *)component->contacts.data + contact * 0x48;

					biped->ground_hit_position = *(point3f *)(entry + 0x1c);
					biped->contact_normal = *(vector3f *)(entry + 0x28);
					vector3f_normalize_or_default(&biped->contact_normal, g_real_math_up3d);
					word_flags_set(&biped->state_flags, 12, true);
					biped->last_ground_position = biped->ground_hit_position;
				}
				biped_track_supporting_object(biped_object_index, result.supporting_object_index, *(byte **)((byte *)component + 0x70) + 0xc);
				word_flags_set(&biped->state_flags, 0, (result.flags & 1) != 0);
			}
		}
	}
	word_flags_set(&biped->state_flags, 7, false);
}

struct s_character_physics_motion_input;
struct s_character_physics_component;
void character_physics_initialize_movement_input(s_biped_physics_output *output, void *physics, void *state, real speed_scale, long havok_component_index,
	long biped_object_index, void const *definition_physics, long a, bool b, bool turning, bool c, bool landing, bool d,
	bool grounded, bool e, bool f, real gravity, real boost, vector3f const *control, point3f const *position,
	vector3f const *forward, vector3f const *up, vector3f const *facing_goal,
	vector3f const *facing, vector3f const *ground_velocity, long material);
void character_physics_set_walking_input(s_biped_physics_output *output, void *physics, bool airborne, bool b, bool c, real rate, real crouch);
void character_physics_set_flight_input(s_biped_physics_output *output, real height, long biped_object_index, real crouch);
void character_physics_set_ragdoll_input(s_character_physics_component *component, s_character_physics_motion_input *datum, byte a,
	byte b);
void character_physics_set_tracking_input(s_character_physics_motion_input *datum,
	s_character_physics_component *component, c_animation_in_graph animation_id, point3f *p1, point3f *p2, point3f *p3);
void character_physics_set_lunge_target(s_character_physics_motion_input *datum, byte a, point3f *p1, point3f *p2, real v);
real game_get_campaign_modifier(short row);
real biped_get_speed_scale(long biped_object_index);
real unit_get_boost_fraction(long object_index);
bool __stdcall havok_components_find_closest_points(long component_a, long component_b, point3f *a, point3f *b, real *distance);
void __stdcall biped_measure_melee_target(long biped_object_index, long target_index, vector3f *offset, point3f *point);
vector3f *vector3f_get_up_for_forward(vector3f const *v, vector3f *out);
void biped_camera_apply_pitch_offset(long unit_index, point3f *position, vector3f *forward, vector3f *up);
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius);
void unit_get_aim_direction(long unit_index, vector3f *vector);
void biped_get_animation_motion(long biped_object_index, point3f *position, vector3f *velocity);
struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

/* the part of a collision result that the biped's traces to its eye and its melee target read */
struct s_biped_collision
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short material_index;
	byte unknown26[0x5c - 0x26];
};

/* Moves a point from a biped's origin to its eye: up by the camera height for the crouch, then to the place
   that biped_camera_apply_pitch_offset gives for its head, or to 0.05 units in front of what is in the
   way. */
PRIVATE __forceinline void biped_eye_raise(long biped_object_index, s_biped *self, s_biped_definition *self_definition, real crouch,
	point3f *eye)
{
	point3f head;
	vector3f forward;
	vector3f up;
	vector3f direction;
	s_biped_collision collision;

	{
		point3f scratch;

		real_point3d_set(&scratch, eye->x, eye->y, eye->z);
	}
	eye->z += ((1.0f - crouch) * self_definition->biped.standing_camera_height + self_definition->biped.crouching_camera_height * crouch) *
		self->scale;
	head = *eye;
	collision.material_index = NONE;
	forward = self->aiming_direction;
	vector3f_get_up_for_forward(&forward, &up);
	biped_camera_apply_pitch_offset(biped_object_index, &head, &forward, &up);
	vector3d_from_points3d(eye, &head, &direction);
	if (vector3f_normalize_get_length(&direction) > 0.0f)
	{
		vector3f back;
		point3f start;

		vector3f_scale(&direction, -0.25f, &back);
		if (collision_trace_line(0x4808c2d, eye, &back, NONE, NONE, (s_collision_test_result *)&collision))
		{
			real t = collision.t * 0.9f;

			vector3f_add_scaled((vector3f const *)eye, &back, t, (vector3f *)&start);
		}
		else
		{
			start = collision.point;
		}
		if (collision_trace_line(0x4808c2d, &start, &direction, NONE, NONE, (s_collision_test_result *)&collision))
		{
			vector3f to_hit;
			vector3f to_head;

			vector3d_from_points3d(&start, &collision.point, &to_hit);
			vector3d_from_points3d(&start, &head, &to_head);
			if (dot3f(&to_hit, &direction) < dot3f(&to_head, &direction) + 0.05f)
			{
				eye->x = collision.point.x - direction.i * 0.05f;
				eye->y = collision.point.y - direction.j * 0.05f;
				eye->z = collision.point.z - direction.k * 0.05f;
			}
			else
			{
				*eye = head;
			}
		}
		else
		{
			*eye = head;
		}
	}
}

/* A point on a biped. Mode 0 is its eye now, 1 the eye it would have standing at origin, and 2 crouched at
   origin. Mode 3 is origin moved by offsets along the forward vector, to its left and up. A lunge
   (biped_is_grabbing) counts as standing. */
PRIVATE __forceinline void biped_eye_point(point3f *point, long biped_object_index, short mode, point3f const *origin,
	vector3f const *forward, real const *offsets)
{
	s_biped *self = BIPED_GET(biped_object_index);
	s_biped_definition *self_definition = BIPED_DEFINITION(self);
	real crouch;

	if (mode == 0)
	{
		object_get_world_position(biped_object_index, point);
	}
	else
	{
		*point = *origin;
	}
	if (mode == 3)
	{
		vector3f side;

		vector3f_assign(&side, 0.0f - forward->j, forward->i, 0.0f);
		vector3f_add_scaled((vector3f const *)point, forward, offsets[0], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &side, offsets[1], (vector3f *)point);
		point->z = offsets[2] + point->z;
		return;
	}
	switch (mode)
	{
	case 1:
		crouch = 0.0f;
		break;
	case 2:
		crouch = 1.0f;
		break;
	default:
		crouch = biped_is_grabbing(biped_object_index) ? 0.0f : self->crouch;
		break;
	}
	biped_eye_raise(biped_object_index, self, self_definition, crouch, point);
}

/* Fills the input of the movement step for the biped's physics mode. A hard landing stops the biped; stun and
   the speed of its player scale a walk. With definition flag 6 every biped has a speed of its own, chosen by
   its index (0x89 is 137, the factor 1 / 137) and the difficulty, unless aiming_mode is set. When a crouched
   biped wants to stand up, material is the address of the definition's standing shape and the step tests
   whether it fits. */
// @retail 0xdc5c0
void __stdcall biped_build_movement_input(long biped_object_index, s_biped_physics_output *output)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_unit_definition *unit_tag = UNIT_DEFINITION(biped);
	s_biped_struct_definition *biped_record = &BIPED_DEFINITION(biped)->biped;
	long component_index = biped->havok_component_index;
	s_havok_component *component = havok_component_get(component_index);
	s_character_physics_motion_input *output_fields = (s_character_physics_motion_input *)output;
	short control_offset = biped->animation_control_offset;
	word const *animation_flags = (word const *)((byte *)biped + control_offset);
	short state_offset = *(short *)((byte *)biped + 0x12a);
	s_animation_state *state = (s_animation_state *)((byte *)biped + state_offset);
	long animation_id = state->current_set;
	bool airborne = animation_id == 0xe0000c2;
	long material = 0;
	real boost;
	point3f position;
	real speed_scale = 1.0f;
	vector3f velocity;
	vector3f facing;

	object_get_world_position(biped_object_index, &position);

	hkRigidBody *rigid_body = havok_component_rigid_body_get(0, component);
	bool fixed = rigid_body->m_fixed;

	if (!fixed)
	{
		c_havok_body_motion_state *motion = rigid_body->m_motion;

		vector3f_assign(&velocity, motion->m_linear_velocity(0), motion->m_linear_velocity(1), motion->m_linear_velocity(2));
	}
	else
	{
		velocity = *g_real_math_zero_vector3d;
	}

	dword unit_flags = unit_tag->unit.flags;

	if (field_bit_test(unit_flags, 11))
	{
		facing = biped->forward;
	}
	else
	{
		unit_get_aim_direction(biped_object_index, &facing);
	}
	if (biped->landing_kind == 1)
	{
		speed_scale = 0.0f;
	}
	else
	{
		byte mode = biped->physics_mode;

		if (mode == 1 && field_bit_test(biped_record->physics.flags, 2) && !airborne)
		{
			byte const *settings = *(byte **)((byte *)g_globals_tag + 0x134);
			real walking_speed = biped_get_speed_scale(biped_object_index);
			real penalty = biped->movement_stun * *(real *)(settings + 0x78);

			speed_scale = (1.0f - penalty) * walking_speed;
		}

		dword biped_flags = biped_record->flags;

		if (field_bit_test(biped_flags, 6) && !biped->aiming_mode)
		{
			real spread = game_get_campaign_modifier(8);
			dword phase = (dword)biped_object_index % 0x89;

			speed_scale = spread * (phase * 0.0072992700f) + 1.0f;
		}
	}
	if (!(biped->control_flags & 1) && field_bit_test(biped->unit_flags, 23))
	{
		long pill_count = biped_record->physics.pill_shapes.count;
		long address;

		if (pill_count)
		{
			long pill_shapes = (long)biped_record->physics.pill_shapes.address;

			address = pill_shapes + 0x20;
		}
		else
		{
			long sphere_shapes = (long)biped_record->physics.sphere_shapes.address;

			address = sphere_shapes + 0x30;
		}
		material = address;
	}
	if (biped->control_flags & 0x800)
	{
		boost = unit_get_boost_fraction(biped_object_index) * (unit_tag->unit.boost.boost_peak_power - 1.0f) + 1.0f;
	}
	else
	{
		boost = 1.0f;
	}

	long turn_id = state->current_set;
	bool turning = turn_id == 0x900000e || turn_id == 0xa00000f;
	s_character_physics_component *physics = (s_character_physics_component *)&biped->physics_mode;

	character_physics_initialize_movement_input(output, physics, state, speed_scale, biped->havok_component_index, biped_object_index,
		&biped_record->physics, 9, field_bit_test(biped->havok_state_flags, 6), turning, TEST_FIELD_BIT((biped->control_flags >> 3) & 1),
		field_bit_test(*animation_flags, 2), field_bit_test(biped->havok_state_flags, 8), biped_is_airborne(biped_object_index),
		field_bit_test(biped->state_flags, 1), biped->stun_ticks != 0, physics_gravity_get(), boost, &biped->control, &position,
		&biped->forward, &biped->up, &biped->facing_goal, &facing, &velocity, material);

	byte physics_mode = biped->physics_mode;

	switch (physics_mode)
	{
	case 1:
	{
		bool landing = state->active_stance == 0x6000085;
		real stun = (real)biped->stun_ticks;
		real crouch = biped->crouch;
		real tick_length = g_game_time_globals->rate;
		real recovery_time = definition->biped.stun_recovery_time;
		real rate = tick_length / recovery_time;
		real recovery_rate = rate * stun;
		bool limited = field_bit_test(biped->state_flags, 7);

		character_physics_set_walking_input(output, physics, airborne, landing, limited, recovery_rate, crouch);
		break;
	}
	case 2:
	{
		real crouch = biped->crouch;
		real rate = biped->bank_angle;

		character_physics_set_flight_input(output, rate, biped_object_index, crouch);
		break;
	}
	case 3:
	{
		bool dead = biped->ragdoll_mode != 0;

		character_physics_set_ragdoll_input(physics, output_fields, 1, dead);
		break;
	}
	case 6:
	{
		point3f target_position = position;
		bool moved = false;
		real distance = 0.0f;
		vector3f velocity = *g_real_math_zero_vector3d;

		if (biped->melee_target_index != NONE)
		{
			long target_index = biped->melee_target_index;
			long root_index = object_get_root(target_index);
			s_biped *root = BIPED_GET(root_index);
			long root_component_index = root->havok_component_index;
			bool has_component = root_component_index != NONE;

			if (has_component)
			{
				point3f nearest_a;
				point3f nearest_b;

				object_get_world_position(biped->melee_target_index, &target_position);
				object_root_read_velocities(root_index, &velocity, NULL);

				bool near_root = havok_components_find_closest_points(biped->havok_component_index, root->havok_component_index,
					&nearest_a, &nearest_b, &distance);

				if (near_root)
				{
					point3f point;
					real dx;
					real dy;
					long grabbed_index = biped->melee_target_index;

					biped_measure_melee_target(biped_object_index, grabbed_index, &biped->lunge_initial_aim, &point);
					dx = nearest_b.x - nearest_a.x;
					dy = nearest_b.y - nearest_a.y;

					real squared_length = dx * dx;

					squared_length += dy * dy;

					real length = (real)sqrt(squared_length);
					real separation = length > 0.0f ? length : 0.0f;

					distance = separation;
					moved = true;
				}

				s_object_header_view *header = object_header_get(biped->melee_target_index);

				if (((1 << header->type) & 1) && ((s_biped *)object_get(biped->melee_target_index))->physics_mode == 2)
				{
					point3f eye;
					real radius;
					real height;
					point3f center;

					biped_eye_point(&eye, biped_object_index, 0, NULL, NULL, NULL);

					long grabbed_index = biped->melee_target_index;

					biped_get_collision_capsule(grabbed_index, &center, &height, &radius);

					real diameter = radius * 2.0f;

					if (!(diameter > height))
					{
						diameter = height;
					}

					real half_radius = diameter * 0.5f;
					real center_height = center.z;
					real top = half_radius + center_height;
					real ground_height = output->ground_height;
					real eye_z = eye.z;
					real eye_height = eye_z - ground_height;
					real correction = top - eye_height;

					target_position.z -= correction;
				}
			}
		}

		bool held = biped->is_lunge_active;

		if (!moved && !held)
		{
			biped->lunge_distance_limit = 0.3f;
			distance = 0.3f;
			velocity = *g_real_math_zero_vector3d;
			vector3f_add_scaled((vector3f const *)&position, &facing, 0.3f, (vector3f *)&target_position);
			moved = true;
		}
		character_physics_set_lunge_target(output_fields, moved, &target_position, (point3f *)&velocity, distance);
		break;
	}
	case 4:
	case 5:
	{
		point3f body;
		vector3f velocity;

		state = (s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));

		biped_get_animation_motion(biped_object_index, &position, &velocity);
		havok_component_rigid_body_position_get(0, component, &body);
		character_physics_set_tracking_input(output_fields, (s_character_physics_component *)&velocity,
			state->current_animation_get(), &body, &position, (point3f *)&velocity);
		break;
	}
	default:
		__assume(0);
	}
}

struct s_location;
void __stdcall biped_mark_airborne(long biped_object_index);
void __stdcall biped_ragdoll_detach_platform(void *physics, long biped_object_index);
void __stdcall biped_exit_ragdoll(long biped_object_index, bool flag);
void __stdcall object_apply_impulse(long object_index, long node_index, point3f const *point,
	vector3f const *impulse, vector3f const *angular_impulse);
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward,
	vector3f const *up, s_location const *location, bool unknown);

/* Pushes a biped with a damage impulse, half as strong while it is alive. A flying biped, one that can follow
   surfaces, and a dead one that is hit hard also get a random spin. An impulse over 1.4 throws the biped into
   the air and frees a fallen body from its ragdoll and platform. A biped without a player is turned to face
   the way it is pushed. */
// @retail 0xde620
void __stdcall biped_apply_damage_impulse(long biped_object_index, vector3f const *impulse)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	if (!(TEST_FIELD_BIT((definition->unit.flags >> 20) & 1)))
	{
		bool strong = impulse->i * impulse->i + impulse->j * impulse->j + impulse->k * impulse->k > 1.4f * 1.4f;
		bool spinning = false;
		vector3f velocity = *impulse;
		vector3f spin = *g_real_math_zero_vector3d;

		if (!(TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->body_depleted)))
		{
			vector3f_scale(&velocity, 0.5f, &velocity);
		}
		word_flags_set(&biped->state_flags, 1, true);
		if ((TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->body_depleted)) || (TEST_FIELD_BIT((definition->biped.physics.flags >> 3) & 1)) || biped->physics_mode == 2)
		{
			vector3f axis;
			real magnitude;
			real spin_fraction;
			real angle;

			cross3f(g_real_math_up3d, &velocity, &axis);
			vector3f_normalize_get_length(&axis);
			magnitude = (real)sqrt(velocity.i * velocity.i + velocity.k * velocity.k + velocity.j * velocity.j);
			spin_fraction = (real)random_next(&g_random_seeds->deterministic_seed) * 1.5259022e-05f;
			/* Written this way to match the original's code. */
			spin.i = axis.i * (angle = spin_fraction * magnitude * 1.5707964f);
			spin.j = axis.j * angle;
			spin.k = axis.k * angle;
			spinning = strong || !(TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->body_depleted));
			if (!spinning)
			{
				goto apply;
			}
		}
		if (strong)
		{
			biped_mark_airborne(biped_object_index);
			if (biped->physics_mode == 3)
			{
				byte *ragdoll = (byte *)biped + 0x3ec;

				ragdoll[0xd] = 0;
				ragdoll[0xc] = 0;
				biped_ragdoll_detach_platform(ragdoll, biped_object_index);
				biped_exit_ragdoll(biped_object_index, true);
			}
		}
apply:
		bool linear = biped->physics_mode != 3 || strong;
		if (linear || spinning)
		{
			point3f position;

			object_get_world_position(biped_object_index, &position);
			object_apply_impulse(biped_object_index, NONE, &position, linear ? &velocity : NULL, spinning ? &spin : NULL);
		}
		if (biped->parent_object_index == NONE && biped->player_index == NONE)
		{
			byte mode_byte = biped->physics_mode;
			long mode = mode_byte;

			if (mode != 4 && mode != 5 && !biped->ragdoll_mode && (strong || mode_byte != 3) &&
				impulse->j * impulse->j + impulse->k * impulse->k + impulse->i * impulse->i > 1.4f * 1.4f)
			{
				vector3f away = *impulse;

				away.k = 0.0f;
				if (vector3f_normalize_get_length(&away) > 0.0f)
				{
					object_set_position_and_axes(biped_object_index, NULL, &away, g_real_math_up3d, NULL, false);
				}
			}
		}
	}
}

/* Whether a line from the biped's eye reaches a biped it would lunge at: at its center, or at one of three
   points up its height when its origin is at its feet. Any other object counts as seen. */
// @retail 0xde9d0
bool __stdcall biped_can_see_melee_target(long biped_object_index, long target_index)
{
	bool result = true;
	long const *self_reference = &biped_object_index;
	long self_index = *self_reference;
	s_biped_header *header = &((s_biped_header *)g_object_headers->data)[target_index & 0xffff];

	if ((1 << ((byte *)header)[3]) & 1)
	{
		s_biped *target = header->biped;
		s_biped_definition *target_definition = BIPED_DEFINITION(target);
		point3f center;
		point3f eye;
		real height;
		long count;
		long i;

		if (target_definition->biped.physics.flags & 1)
		{
			center = *(point3f *)((byte *)target + 0x30);
			count = 1;
			height = 0.0f;
		}
		else
		{
			real span;

			biped_get_collision_capsule(target_index, &center, &height, &span);
			height += target_definition->biped.physics.radius;
			center.z -= target_definition->biped.physics.radius * 0.5f;
			count = 3;
		}
		biped_eye_point(&eye, self_index, 0, NULL, NULL, NULL);
		result = false;

		for (i = 0; i < count; i++)
		{
			s_biped_collision collision;
			vector3f vector;

			collision.material_index = NONE;
			vector3d_from_points3d(&eye, &center, &vector);
			if (!collision_trace_line(0x84000d, &eye, &vector, self_index, target_index,
				(s_collision_test_result *)&collision))
			{
				result = true;
				break;
			}
			if (count > 1)
			{
				center.z += height / (real)(count - 1);
			}
		}
	}
	return result;
}

/* Tells the biped that a force from outside, such as a phantom volume, acts on it in this tick. */
// @retail 0xdef30
word *biped_mark_external_force(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	biped->state_flags |= 0x80;
	return &biped->state_flags;
}

/* The collision capsule of a biped: the center of its lower end, the distance from there up to the center of
   its upper end, and its radius. The length follows the crouch. A biped with a sphere (physics flag 1) has a
   height of 0, and one with physics flag 0 has its origin at that center instead of at its feet. */
// @retail 0xdf5f0
void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius)
{
	s_biped *biped = BIPED_GET(object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);

	object_get_world_position(object_index, center);
	if (!(*(dword *)(definition + 0x264) & 1))
	{
		center->z += *(real *)(definition + 0x270);
	}
	if (TEST_FIELD_BIT((*(dword *)(definition + 0x264) >> 1) & 1))
	{
		*height = 0.0f;
		*radius = *(real *)(definition + 0x270);
	}
	else
	{
		*height = (*(real *)(definition + 0x26c) - *(real *)(definition + 0x268)) * biped->crouch +
			*(real *)(definition + 0x268) - *(real *)(definition + 0x270) * 2.0f;
		*radius = *(real *)(definition + 0x270);
	}
}

real curve_evaluate_transition(real x, short curve);

/* The factor for the walking speed: 1 without a player, else the speed of the player, raised while the player
   sprints. The boost starts after a delay and grows over a duration, both from the globals. Sets state bit 4
   while there is a boost. */
// @retail 0xdfa60
real biped_get_speed_scale(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	real speed = 1.0f;

	if (biped->player_index != NONE)
	{
		real sprint = 0.0f;
		byte *globals = *(byte **)((byte *)g_globals_tag + 0xf4);
		byte *player = g_player_records->data + (biped->player_index & 0xffff) * 0x21c;
		long delay = vehicle_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(globals + 0x20));
		long duration = vehicle_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(globals + 0x24));
		long used = vehicle_round_ticks(*(short *)(player + 0x17e) * *(real *)(globals + 0x28));
		long remaining = *(short *)(player + 0x17c) - used;

		speed = *(real *)(player + 0x19c);
		if (remaining > delay)
		{
			real fraction = (real)(remaining - delay) / (real)(duration - 1);

			sprint = curve_evaluate_transition(PIN(fraction, 0.0f, 1.0f), 1);
			if (sprint > 0.0f)
			{
				*(byte *)&biped->state_flags |= 0x10;
			}
		}
		speed = (*(real *)(globals + 0x2c) - 1.0f) * sprint + speed;
	}
	return speed;
}

/* Forgets the ground the biped stands on, so that the next question probes for it. */
// @retail 0xdfd70
void biped_clear_ground_cache(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	biped->ground_surface_index = NONE;
	biped->ground_sector_index = NONE;
	biped->ground_instance_index = NONE;
	biped->ground_object_index = NONE;
	biped->ground_bsp_key = NONE;
	biped->ground_probe_time = NONE;
}

/* Gives the point biped_eye_point describes, for other files. */
// @retail 0xdef60
void __stdcall biped_get_aim_origin(point3f *point, long biped_object_index, short mode, point3f const *origin,
	vector3f const *forward, real const *offsets)
{
	biped_eye_point(point, biped_object_index, mode, origin, forward, offsets);
}

/* The capsule for aim assistance: its bottom point, the vector to its top and its radius, the definition's
   autoaim width. It runs from the pelvis node to the head node, or is the point between them for a biped with
   a sphere. Without those nodes it is the upper half of the collision capsule. */
// @retail 0xdf6c0
void __stdcall biped_get_autoaim_capsule(point3f *bottom, vector3f *axis, long biped_object_index, real *radius)
{
	byte *definition = BIPED_DEFINITION_GET(((s_biped *)object_get(biped_object_index)));

	if (*(short *)(definition + 0x254) != NONE && *(short *)(definition + 0x256) != NONE)
	{
		transform4x3f const *first_node = object_node_matrix(object_get(biped_object_index), *(short *)(definition + 0x254));
		transform4x3f const *second_node = object_node_matrix(object_get(biped_object_index), *(short *)(definition + 0x256));

		if (TEST_FIELD_BIT((*(dword *)(definition + 0x264) >> 1) & 1))
		{
			point3f const *second_point = &second_node->position;
			point3f const *first_point = &first_node->position;

			bottom->x = (first_point->x + second_point->x) * 0.5f;
			bottom->y = (first_point->y + second_point->y) * 0.5f;
			bottom->z = (first_point->z + second_point->z) * 0.5f;
			*axis = *g_real_math_zero_vector3d;
		}
		else
		{
			*bottom = first_node->position;
			vector3d_from_points3d(&first_node->position, &second_node->position, axis);
		}
		*radius = *(real *)(definition + 0x23c);
	}
	else
	{
		real height;
		real capsule_radius;
		real half;

		biped_get_collision_capsule(biped_object_index, bottom, &height, &capsule_radius);
		half = height * 0.5f;
		bottom->z += half;
		axis->i = g_real_math_up3d->i * half;
		axis->j = g_real_math_up3d->j * half;
		axis->k = g_real_math_up3d->k * half;
		*radius = *(real *)(definition + 0x23c);
	}
}

/* the part of a collision result that the probe for the ground reads */
struct s_biped_ground_collision
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short material_index;
	byte unknown26[2];
	vector3f normal;
	byte unknown34[0x3c - 0x34];
	long instance_index;
	long object_index;
	byte unknown44[4];
	long bsp_key;
	byte unknown4c[4];
	long surface_index;
	byte unknown54[0x5c - 0x54];
};

bool collision_test_vector_object(dword flags, s_collision_test_result *collision, long object_index,
	point3f const *point, vector3f const *vector);
bool collision_trace_single_object(long flags, s_biped_ground_collision *collision, long object_index, point3f const *point,
	vector3f const *vector, long a, long b);

/* Looks for ground along a direction, from 0.4 units behind the point (or the biped's origin). It tries the
   instance of geometry object_index, then the object other_index, then the whole world. a gets the surface, b
   the instance, c the object and d the key of its collision model. */
// @retail 0xdf880
bool __stdcall biped_probe_ground(point3f const *point, vector3f const *direction, long object_index,
	long biped_object_index, long other_index, real length, point3f *hit_point, vector3f *normal, long *a, long *b,
	long *c, long *d)
{
	s_biped_ground_collision collision;
	point3f start;
	vector3f vector;
	bool hit;

	if (point)
	{
		start = *point;
	}
	else
	{
		object_get_world_position(biped_object_index, &start);
	}
	start.x -= direction->i * 0.4f;
	start.y -= direction->j * 0.4f;
	start.z -= direction->k * 0.4f;
	vector.i = direction->i * length;
	vector.j = direction->j * length;
	vector.k = direction->k * length;
	collision.material_index = NONE;
	if (object_index != NONE &&
		collision_test_vector_object(0x84000d, (s_collision_test_result *)&collision, object_index, &start, &vector))
	{
		hit = true;
	}
	else if (other_index != NONE && collision_trace_single_object(0x84000d, &collision, other_index, &start, &vector, NONE, NONE))
	{
		hit = true;
	}
	else if (biped_ground_is_uncacheable(biped_object_index))
	{
		hit = collision_trace_line(0x800001, &start, &vector, NONE, NONE, (s_collision_test_result *)&collision);
	}
	else
	{
		hit = collision_trace_line(0x84000d, &start, &vector, NONE, NONE, (s_collision_test_result *)&collision);
	}
	if (hit)
	{
		if (a)
		{
			*a = collision.surface_index;
		}
		if (c)
		{
			*c = collision.object_index;
		}
		if (d)
		{
			*d = collision.bsp_key;
		}
		if (hit_point)
		{
			*hit_point = collision.point;
		}
		if (normal)
		{
			*normal = collision.normal;
		}
		if (b)
		{
			*b = collision.instance_index;
		}
	}
	return hit;
}

bool actor_get_support_probe_direction(long actor_index, point3f *point, vector3f *direction);
extern vector3f *g_real_math_down3d;

/* Looks for the ground with a probe of 2 units: where the actor says, against the biped's facing in physics
   mode 5, against the normal of its last contact, or straight down. object_index is the instance of geometry
   and other_index the object to try first. point stays as it is and the four indices become NONE if there is
   no ground. */
// @retail 0xdfba0
void __stdcall biped_find_support_surface(long biped_object_index, long other_index, long object_index, point3f *point, long *a,
	long *b, long *c, long *d)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	point3f start = biped->last_ground_position;
	vector3f direction;

	if (biped->actor_index == NONE || !actor_get_support_probe_direction(biped->actor_index, &start, &direction))
	{
		if (biped->physics_mode == 5)
		{
			direction.i = biped->forward.i * -1.0f;
			direction.j = biped->forward.j * -1.0f;
			direction.k = biped->forward.k * -1.0f;
		}
		else
		{
			if (TEST_FIELD_BIT((biped->state_flags >> 12) & 1))
			{
				direction.i = biped->contact_normal.i * -1.0f;
				direction.j = biped->contact_normal.j * -1.0f;
				direction.k = biped->contact_normal.k * -1.0f;
				start = biped->ground_hit_position;
			}
			else
			{
				direction = *g_real_math_down3d;
			}
			start.x += g_real_math_up3d->i * 0.05f;
			start.y += g_real_math_up3d->j * 0.05f;
			start.z += g_real_math_up3d->k * 0.05f;
		}
	}
	if (!biped_probe_ground(&start, &direction, object_index, biped_object_index, other_index, 2.0f, point, NULL, a, b, c, d))
	{
		*a = NONE;
		*c = NONE;
		*d = NONE;
		*b = NONE;
	}
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
long pathfinding_find_contact_sector(long a, long b, long object_index, long c, point3f const *point);

/* The ground the biped stands on: the surface, the pathfinding sector (location), the point, the object and
   the key of that object's collision model. It is remembered while it lasts and otherwise probed for at most
   once per tick. A flying biped has no ground, only its own position. */
// @retail 0xdfdb0
void biped_get_ground_location(long biped_object_index, long *surface, long *location, point3f *point, long *object,
	long *object_surface)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physics_mode == 2)
	{
		biped->ground_surface_index = NONE;
		biped->ground_sector_index = NONE;
		biped->ground_instance_index = NONE;
		biped->ground_object_index = NONE;
		biped->ground_bsp_key = NONE;
		object_get_world_position(biped_object_index, point);
	}
	else
	{
		if (biped->ground_surface_index != NONE && !biped_ground_is_uncacheable(biped_object_index))
		{
			bool object_valid = true;
			if (biped->ground_object_index != NONE)
				object_valid = object_try_get(biped->ground_object_index, NONE) != NULL;
			if (!object_valid) biped_clear_ground_cache(biped_object_index);
		}
		else if (g_game_time_globals->game_time > biped->ground_probe_time)
		{
			point3f ground = biped->last_ground_position;

			biped->ground_probe_time = g_game_time_globals->game_time;
			if (biped->ground_object_index != NONE && !object_try_get(biped->ground_object_index, NONE))
			{
				biped->ground_object_index = NONE;
			}
			biped_find_support_surface(biped_object_index, biped->ground_object_index, biped->ground_instance_index, &ground, &biped->ground_surface_index,
				&biped->ground_instance_index, &biped->ground_object_index, &biped->ground_bsp_key);
			biped->ground_sector_index = NONE;
			if (biped->ground_surface_index != NONE)
			{
				biped->last_ground_position = ground;
			}
		}
		if (biped->ground_sector_index == NONE)
		{
			if (biped->ground_surface_index != NONE)
			{
				biped->ground_sector_index = pathfinding_find_contact_sector(biped->ground_instance_index, biped->ground_surface_index, biped->ground_object_index, biped->ground_bsp_key,
					&biped->last_ground_position);
			}
			else
			{
				biped->ground_sector_index = NONE;
			}
		}
	}
	if (point)
	{
		*point = biped->last_ground_position;
	}
	if (surface)
	{
		*surface = biped->ground_surface_index;
	}
	if (object)
	{
		*object = biped->ground_object_index;
	}
	if (object_surface)
	{
		*object_surface = biped->ground_bsp_key;
	}
	if (location)
	{
		*location = biped->ground_sector_index;
	}
}

bool __stdcall object_move_to_clear_spot(long object_index, long ignore_index, point3f const *position, point3f *result,
	real minimum_radius, real radius, bool allow_downward);

/* Puts a biped that left a vehicle upright, facing level, at a clear spot near itself or else near the
   vehicle. The first try wants a spot that can be reached from the vehicle, the second takes any clear
   one. */
// @retail 0xe0070
void biped_place_after_vehicle_exit(long biped_object_index, long vehicle_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	long root_index = object_get_controlling_parent(vehicle_index);
	long attempt;
	bool success = false;

	if (root_index != NONE && ((1 << ((byte *)&((s_biped_header *)g_object_headers->data)[root_index & 0xffff])[3]) & 2))
	{
		vehicle_index = root_index;
	}
	biped->forward.k = 0.0f;
	if (vector3f_normalize_get_length(&biped->forward) == 0.0f)
	{
		biped->forward = *g_real_math_forward3d;
	}
	biped->up = *g_real_math_up3d;
	biped_mark_airborne(biped_object_index);
	for (attempt = vehicle_index == NONE; !success && attempt < 2; attempt++)
	{
		long ignore = attempt == 0 ? vehicle_index : NONE;
		point3f center;
		real height;
		real radius;

		biped_get_collision_capsule(biped_object_index, &center, &height, &radius);
		success = object_move_to_clear_spot(biped_object_index, ignore, NULL, 0, 0, radius * 2.0f, 1);
		if (!success)
		{
			s_biped *vehicle = BIPED_GET(vehicle_index);
			point3f point = *(point3f *)((byte *)vehicle + 0x30);
			real vehicle_radius = *(real *)((byte *)vehicle + 0x3c);

			success = object_move_to_clear_spot(biped_object_index, ignore, &point, 0, 0, vehicle_radius, 1);
		}
	}
}

bool havok_component_adjust_body_height(s_havok_component *component, long rigid_body_index, long a, long b, real rate, long value,
	long *result);
void __stdcall havok_object_rebuild_component(long object_index, dword flags);

/* Lets a biped that a fast lunge crouched stand up again. If its body fits at another height, the difference
   stays in lunge_height_steps and shrinks by one step per tick; otherwise the biped stays crouched. */
// @retail 0xe0c70
void biped_restore_height_after_lunge(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	s_havok_component *component;
	long rigid_body = NONE;
	long settled;

	if (BIPED_GET(biped_object_index)->lunge_height_steps && biped->havok_component_index != NONE)
	{
		component = havok_component_get(biped->havok_component_index);
		rigid_body = havok_component_main_rigid_body_index_get(component);
	}
	if (rigid_body != NONE &&
		component->havok_component_adjust_body_height(rigid_body, 9, (long)definition->biped.physics.pill_shapes.address + 0x20,
			biped_tick_length() * 0.15f, biped->lunge_height_steps, &settled))
	{
		biped->lunge_height_steps = settled;
		word_flags_set(&biped->state_flags, 13, false);
		word_flags_set(&biped->state_flags, 14, false);
		havok_object_rebuild_component(biped_object_index, 0);
	}
	else
	{
		bit_vector_set(&biped->unit_flags, 23, true);
	}
	word_flags_set(&biped->state_flags, 13, false);
	word_flags_set(&biped->state_flags, 14, false);
}

/* Kept out of line to match the original's code. */
__declspec(noinline) bool __stdcall biped_get_lunge_height_offset(long biped_object_index, real *seconds);

/* The height by which a lunge has moved the biped's body away from its place (written to seconds, although it
   is in units); false if there is none. A step is what 0.15 units per second make in one tick. */
// @retail 0xe0d70
bool __stdcall biped_get_lunge_height_offset(long biped_object_index, real *seconds)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool result = false;

	if (biped->lunge_height_steps)
	{
		*seconds = (real)(char)biped->lunge_height_steps * (g_game_time_globals->rate * 0.15f);
		result = true;
	}
	return result;
}

real biped_ragdoll_get_settle_fraction(void *ragdoll);
void havok_component_scale_joint_limits(s_havok_component *component, long rigid_body_index, real scale);

/* Widens the joint limits of a young ragdoll, back to normal within 1.25 seconds. How far they open, to
   between two and three times the normal ones, depends on the biped's index. */
// @retail 0xe0e00
void biped_ragdoll_scale_joints(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physics_mode == 3 && biped->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(biped->havok_component_index);

		if (TEST_FIELD_BIT((component->flags >> 11) & 1))
		{
			real scales[4];
			real scale;
			long i;

			scales[0] = 2.0f;
			scales[1] = 1.0f;
			scales[2] = 1.333f;
			scales[3] = 1.666f;
			scale = (1.0f - biped_ragdoll_get_settle_fraction((byte *)biped + 0x3ec)) * scales[biped_object_index & 3] + 1.0f;
			for (i = 0; i < *(long *)((byte *)component + 0x80); i++)
			{
				havok_component_scale_joint_limits(component, i, scale);
			}
		}
	}
}

real biped_ragdoll_node_offset_weight(void *ragdoll);

/* The offset of the ragdoll's nodes below its bodies: 0.125 units when it starts, gone after 0.15 seconds. */
// @retail 0xe1670
real biped_ragdoll_get_node_offset(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	real result = 0.0f;

	if (biped->ragdoll_mode == 1 && biped->physics_mode == 3)
	{
		result = biped_ragdoll_node_offset_weight((byte *)biped + 0x3ec) * -0.125f;
	}
	return result;
}

bool __stdcall biped_ragdoll_place_bodies(long biped_object_index, point3f const *point, real value);

/* Frees the bodies of an active ragdoll that are inside solid geometry, starting from its main body. */
// @retail 0xe1a80
void biped_ragdoll_refresh_placement(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->ragdoll_mode == 1 && biped->havok_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(biped->havok_component_index);
		long rigid_body = havok_component_main_rigid_body_index_get(component);

		if ((TEST_FIELD_BIT((component->flags >> 11) & 1)) && rigid_body != NONE)
		{
			real value = component->havok_component_body_radius_get(rigid_body);
			point3f const *position = (point3f const *)((byte *)havok_component_rigid_body_get(rigid_body, component)->m_motion + 0x70);
			point3f point;
			real_point3d_set(&point, position->x, position->y, position->z);

			biped_ragdoll_place_bodies(biped_object_index, &point, value);
		}
	}
}

struct s_list_rigid_bodies
{
	long count;
	char lists[256];
	char unlisted;
};

s_list_rigid_bodies *havok_component_map_node_bodies(long object_index, s_list_rigid_bodies *rigid_bodies);
bool __stdcall biped_ragdoll_place_body(long biped_object_index, point3f const *point, real value, long rigid_body_index, long a,
	long b, bool c);
bool __stdcall biped_ragdoll_place_linked_bodies(long biped_object_index, point3f const *point, real value, bool *result, dword *visited,
	long rigid_body_index, bool started);

/* Places the bodies of the ragdoll around a point, from the body of the root node outward; value is the
   radius of the space there. visited has one bit per body, so a ragdoll has at most 32. The result is true
   whenever the root node has a body, moved or not. */
// @retail 0xe1b60
bool __stdcall biped_ragdoll_place_bodies(long biped_object_index, point3f const *point, real value)
{
	s_list_rigid_bodies list;
	long count;
	dword visited[1];

	havok_component_map_node_bodies(biped_object_index, &list);
	count = havok_component_get(BIPED_GET(biped_object_index)->havok_component_index)->rigid_bodies.size;
	memset(visited, 0, sizeof(visited));
	bool result = false;
	if (PIN(count, 1, 32) == count && list.count > 0)
	{
		long root = list.lists[0];

		if (PIN(root, 0, count - 1) == root)
		{
			bool placement_result = biped_ragdoll_place_body(biped_object_index, point, value, root, NONE, NONE, 0);
			visited[root >> 5] |= 1 << (root & 0x1f);
			/* The list's address goes to a parameter that biped_ragdoll_place_linked_bodies only hands on. */
			result = biped_ragdoll_place_linked_bodies(biped_object_index, point, value, (bool *)&list, visited, root, placement_result);
		}
	}
	return result;
}

void object_physics_remove_from_world(long unit_index);
void havok_component_add_to_world(s_havok_component *component);

void object_orientations_from_matrices(long object_index, long a);

/* Sets or clears bit 29 of the object's flags, which marks its stored node orientations as the ones to keep.
   Before the bit is cleared, they are rebuilt from the node matrices. */
static inline void biped_orientation_flag_set(long biped_object_index, bool value)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped_object_index != NONE && *(short *)((byte *)biped + 0x112) != NONE)
	{
		if (value)
		{
			biped->object_flags |= 0x20000000;
		}
		else
		{
			if (TEST_FIELD_BIT((biped->object_flags >> 29) & 1))
			{
				object_orientations_from_matrices(biped_object_index, 0);
			}
			biped->object_flags &= ~0x20000000;
		}
	}
}

/* Builds the bodies of the ragdoll and places them around the dead biped's collision sphere, clear of solid
   geometry. A biped that had to wait for its ragdoll (state bit 9) is first lifted by 0.125 units. Returns
   whether the ragdoll could be placed. */
// @retail 0xe16b0
bool __stdcall biped_activate_ragdoll(long biped_object_index, bool fallen)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);
	byte *variant = *(byte **)(definition + 0x288) + *((byte *)biped + 0x3ff) * 0x80;
	s_havok_component *component = havok_component_get(biped->havok_component_index);
	real value = *(real *)(variant + 0x2c);
	bool asleep = (biped->havok_state_flags >> 6) & 1;
	bool result = false;
	point3f point;

	if (asleep)
	{
		object_physics_remove_from_world(biped_object_index);
	}
	object_get_world_position(biped_object_index, &point);
	point.x += *(real *)(variant + 0x70);
	point.y += *(real *)(variant + 0x74);
	point.z += *(real *)(variant + 0x78);
	if (TEST_FIELD_BIT((biped->state_flags >> 9) & 1))
	{
		s_biped *object = BIPED_GET(biped_object_index);
		dword node_count = *(short *)((byte *)object + 0x114) / sizeof(transform4x3f);
		transform4x3f *nodes = (transform4x3f *)((byte *)object + object->node_matrices_offset);

		*(real *)((byte *)biped + 0x6c) += 0.125f;
		for (; (long)node_count > 0; node_count--, nodes++)
		{
			nodes->position.z += 0.125f;
		}
	}
	havok_object_rebuild_component(biped_object_index, 0);
	if (TEST_FIELD_BIT((component->flags >> 11) & 1))
	{
		result = biped_ragdoll_place_bodies(biped_object_index, &point, value);
	}
	if (asleep)
	{
		s_biped *current = BIPED_GET(biped_object_index);

		if (current->havok_component_index != NONE)
		{
			havok_component_add_to_world(havok_component_get(current->havok_component_index));
		}
		*(byte *)&current->havok_state_flags |= 0x40;
	}
	if (result)
	{
		if (biped->physics_mode == 3)
		{
			*(long *)((byte *)biped + 0x448) = g_game_time_globals->game_time;
			biped_ragdoll_scale_joints(biped_object_index);
		}
		if (biped_object_index != NONE)
		{
			s_biped *object = BIPED_GET(biped_object_index);

			if (*(short *)((byte *)object + 0x112) != NONE)
			{
				object->object_flags |= 0x20000000;
			}
		}
	}
	return result;
}

void object_blend_node_orientations(long object_index, real seconds);
bool __stdcall unit_animation_base_change(long unit_index, long field_7c, long state_name, long weapon_name, long action_name,
	real blend, bool flags, long mode);

/* Ends a ragdoll: the biped blends in 0.267 seconds from the ragdoll's pose to its animation in the air, and
   its body is built again. The original clears ragdoll_mode before it tests it together with place, so the
   part that moves the biped to a clear spot and turns it along its slide never runs. */
// @retail 0xe18d0
void __stdcall biped_exit_ragdoll(long biped_object_index, bool place)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *ragdoll_state = &biped->ragdoll_mode;
	bool fallen = *ragdoll_state == 1;
	bool flagged = (biped->object_flags >> 29) & 1;

	if (flagged)
	{
		real blend = 0.267f;

		biped_orientation_flag_set(biped_object_index, false);
		object_blend_node_orientations(biped_object_index, blend);
		unit_animation_base_change(biped_object_index, 0x7000101, 0x7000101, 0x7000101, 0xd000042, 0.0f, false, 0x210);
	}
	*ragdoll_state = 0;
	biped->state_flags &= 0xf8ff;
	object_set_physics_at_rest(biped_object_index, false);
	havok_object_rebuild_component(biped_object_index, 0);
	if (place && *ragdoll_state)
	{
		point3f center;
		real height;
		real radius;
		vector3f velocity;

		biped_get_collision_capsule(biped_object_index, &center, &height, &radius);
		object_move_to_clear_spot(biped_object_index, NONE, NULL, 0, 0, radius * 2.0f, 0);
		object_root_read_velocities(biped_object_index, &velocity, NULL);
		if (velocity.j * velocity.j + velocity.i * velocity.i + velocity.k * velocity.k > 1.4f)
		{
			vector3f facing;

			facing = velocity;
			facing.k = 0.0f;
			if (vector3f_normalize_get_length(&facing) != 0.0f)
			{
				object_set_position_and_axes(biped_object_index, NULL, &facing, g_real_math_up3d, NULL, false);
			}
		}
	}
	if (fallen)
	{
		(*(long *)((byte *)g_current_game_options + 0x1130))--;
	}
}

/* Two switches. With g_biped_ragdoll_freeze_disabled a ragdoll starts with its physics marked as at rest and
   is never put to rest in its pose; with g_biped_ragdoll_disabled no ragdoll starts. */
byte g_biped_ragdoll_freeze_disabled;
byte g_biped_ragdoll_disabled;

struct s_small_index;
bool biped_ragdoll_can_start(void *ragdoll);
bool game_can_start_ragdoll(long type);
long unit_animation_get_event_phase(long object_index, bool first);
bool biped_ragdoll_has_recent_hit(void *ragdoll, vector3f *direction, long *value);
long havok_component_find_node_body(long object_index, long maximum_value);
real havok_component_rigid_body_mass_get(long rigid_body_index, s_havok_component *component);
void havok_component_rigid_body_linear_velocity_change(long rigid_body_index, s_havok_component *component,
	vector3f const *change);
short havok_component_main_body_index(const s_small_index *data);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity,
	vector3f const *angular_velocity);

PRIVATE inline point3f *biped_rigid_body_position(s_havok_component *component, long rigid_body_index)
{
	return (point3f *)(*(byte **)(*(byte **)((byte *)component->rigid_bodies.data + rigid_body_index * 0x60 + 0x40) +
		0x3c) + 0x70);
}

/* Steps a fallen body through its ragdoll. It becomes one when it lies still enough, the events of its death
   animation have passed and not too many ragdolls are active. A fresh hit then turns it over: each body is
   pushed square to the line from the center of mass to the body that was hit, by its distance along that
   line; without a hit the main body is pushed down. An active ragdoll is freed from solid geometry every 0.3
   seconds, and keeps its pose once its physics is at rest. One whose physics wakes again ends. The masses for
   the center are cut to whole numbers, as in the original. */
// @retail 0xe0ef0
bool __stdcall biped_update_ragdoll(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool result = false;

	switch (biped->ragdoll_state)
	{
	case 0:
	{
		byte *ragdoll = (byte *)biped + 0x3ec;
		byte *model;

		if (!(ragdoll[0x11] && !ragdoll[0x12] && (!biped_is_airborne(biped_object_index) || (*((byte *)biped + 0xc1) & 1))) &&
			!biped_ragdoll_can_start(ragdoll))
		{
			break;
		}
		model = g_tag_instances[BIPED_DEFINITION(biped)->object.model.tag_index & 0xffff].bytes;
		if (*(long *)(model + 0x24) == NONE || field_bit_test(biped->state_flags, 10))
		{
			break;
		}
		result = true;
		if (!g_biped_ragdoll_disabled)
		{
			if (!field_bit_test(BIPED_DEFINITION(biped)->biped.flags, 11))
			{
				bool held = field_bit_test(biped->unit_flags, 27) && !field_bit_test(biped->state_flags, 9);

				if (game_can_start_ragdoll(!held))
				{
					long primary = unit_animation_get_event_phase(biped_object_index, true);
					long secondary = unit_animation_get_event_phase(biped_object_index, false);

					if (field_bit_test(biped->unit_flags, 27) || (primary != 2 && secondary != 2))
					{
						biped->ragdoll_mode = 1;
						object_set_physics_at_rest(biped_object_index, false);
						if (g_biped_ragdoll_freeze_disabled)
						{
							biped->havok_state_flags |= 0x100;
						}
						if (biped_activate_ragdoll(biped_object_index, field_bit_test(biped->state_flags, 9)))
						{
							(*(long *)((byte *)g_current_game_options + 0x1130))++;
							if (biped->havok_component_index != NONE)
							{
								s_havok_component *component = havok_component_get(biped->havok_component_index);
								vector3f direction;
								long value;
								long hit_body;
								bool pushed = false;

								if (field_bit_test(component->flags, 11) && biped_ragdoll_has_recent_hit(ragdoll, &direction, &value) &&
									(hit_body = havok_component_find_node_body(biped_object_index, value)) != NONE)
								{
									s_biped_definition *definition = BIPED_DEFINITION(biped);
									real strength = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, 1.5f, 3.25f);
									real lift = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, 0.75f, 1.5f);
									point3f center = *g_real_math_origin3d;
									point3f const *hit_position = biped_rigid_body_position(component, hit_body);
									point3f hit;
									vector3f along;
									real total = 0.0f;
									long i;

									real_point3d_set(&hit, hit_position->x, hit_position->y, hit_position->z);
									for (i = 0; i < component->rigid_bodies.size; i++)
									{
										long mass = (long)havok_component_rigid_body_mass_get(i, component);
										point3f const *position = biped_rigid_body_position(component, i);
										vector3f weighted;

										vector3f_scale((vector3f const *)position, mass, &weighted);
										vector3f_add(&weighted, (vector3f const *)&center, (vector3f *)&center);
										total += mass;
									}

									real scale = 1.0f / total;

									center.x *= scale;
									center.y *= scale;
									center.z *= scale;
									vector3d_from_points3d(&center, &hit, &along);
									if (vector3f_normalize_get_length(&along) > 0.001f)
									{
										vector3f projected;

										vector3f_scale(&along, dot3f(&direction, &along), &projected);
										vector3d_from_points3d((point3f const *)&projected, (point3f const *)&direction, &direction);
										if (vector3f_normalize_get_length(&direction) != 0.0f)
										{
											vector3f_scale_in_place(&direction, MIN(definition->biped.headshot_acceleration_scale, 0.7f) * strength);

											real farthest = 0.0f;

											for (i = 0; i < component->rigid_bodies.size; i++)
											{
												point3f const *position = biped_rigid_body_position(component, i);
												vector3f offset;

												vector3d_from_points3d(&center, position, &offset);

												real distance = dot3f(&offset, &along);

												if (!(farthest > distance))
												{
													farthest = distance;
												}
											}
											for (i = 0; i < component->rigid_bodies.size; i++)
											{
												point3f const *position = biped_rigid_body_position(component, i);
												vector3f offset;
												vector3f change;

												vector3d_from_points3d(&center, position, &offset);

												real distance = dot3f(&offset, &along);
												real inverse_farthest = 1.0f / farthest;
												real side_scale = (0.0f > distance ? 0.65f : 1.0f) * inverse_farthest * distance;

												if (i == hit_body)
												{
													side_scale *= 2.0f;
												}
												vector3f_scale(&direction, side_scale, &change);
												change.k += lift;
												component->rigid_body_linear_velocity_change(i, &change);
											}
											pushed = true;
										}
									}
								}
								if (!pushed && component->rigid_bodies.size > 0)
								{
									vector3f change;

									vector3f_scale(g_real_math_down3d, 2.0f, &change);
									component->rigid_body_linear_velocity_change(
										havok_component_main_body_index((s_small_index const *)component), &change);
								}
							}
							word_flags_set(&biped->state_flags, 8, false);
						}
						else
						{
							biped->ragdoll_mode = 0;
							word_flags_set(&biped->state_flags, 8, true);
						}
					}
				}
				else
				{
					word_flags_set(&biped->state_flags, 9, true);
				}
			}
		}
		else
		{
			word_flags_set(&biped->state_flags, 8, true);
		}
		break;
	}
	case 1:
		if (!g_biped_ragdoll_freeze_disabled && (*((byte *)biped + 0xc1) & 1))
		{
			biped_orientation_flag_set(biped_object_index, true);
			biped->ragdoll_mode = 2;
			object_change_velocities_and_wake(biped_object_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
			havok_object_rebuild_component(biped_object_index, 0);
			(*(long *)((byte *)g_current_game_options + 0x1130))--;
		}
		else
		{
			if ((g_game_time_globals->game_time + (biped_object_index & 0xffff)) % vehicle_round_ticks(g_game_time_globals->ticks_per_second * 0.3f) == 0)
			{
				biped_ragdoll_refresh_placement(biped_object_index);
			}
			biped_ragdoll_scale_joints(biped_object_index);
		}
		result = true;
		break;
	default:
		if (!(*((byte *)biped + 0xc1) & 1))
		{
			biped_exit_ragdoll(biped_object_index, true);
		}
		break;
	}
	return result;
}

struct rigid_transform_scaled;
struct real_quaternion_transform;
bool character_physics_steer_flight(long biped_object_index, void const *definition_flight, vector3f *facing, vector3f const *control, real rate,
	real *turn);
bool object_stores_pose(long object_index);
void matrix4x3_rotation_between_vectors(transform4x3f *matrix, vector3f const *source_direction,
	vector3f const *target_direction);
void orientation_from_matrix4x3(transform4x3f const *matrix, rigid_transform_scaled *out);
void quaternion_transform_multiply(real_quaternion_transform const *a, real_quaternion_transform *out,
	real_quaternion_transform const *b);
bool biped_melee_target_is_reachable(vector3f const *aim, bool flag);
bool weapon_is_melee_weapon(long weapon_index);
long unit_inventory_weapon_index(long unit_index, short weapon_index);
real normalize2d(point2f *v);

/* Turns a vector about an axis by the angle with this sine and cosine. It is right only for a vector square
   to the axis. */
PRIVATE inline void biped_rotate(vector3f *v, vector3f const *axis, real sine, real cosine)
{
	vector3f cross;

	cross3f(axis, v, &cross);
	v->i = v->i * cosine + cross.i * sine;
	v->j = v->j * cosine + cross.j * sine;
	v->k = v->k * cosine + cross.k * sine;
}

/* Turns the biped toward its facing goal: a flying one by its flight controls, one that moves or has
   definition flag 0 at the definition's turning speed, and one that stands by asking for a turning animation
   (names[1]) once the goal is far enough to the side. A lunging biped turns its aim toward its target, at
   most 1.5 turns per second. */
// @retail 0xe01d0
bool __stdcall biped_update_facing(long biped_object_index, long *names)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	short state_offset = *(short *)((byte *)biped + 0x12a);
	s_animation_state *state = (s_animation_state *)((byte *)biped + state_offset);
	s_biped_struct_definition *biped_data = &definition->biped;
	bool result = false;
	real sine;
	real cosine;

	if (biped->physics_mode != 3)
	{
		result = true;
		if (biped->physics_mode != 6)
		{
			if (biped->physics_mode == 2)
			{
				if (biped->flight_recovery_ticks <= 0)
				{
					real rate = (biped->control_flags & 8) ? 0.99f :
						biped_data->cosine_stationary_turning_threshold;

					character_physics_steer_flight(biped_object_index, &biped_data->physics.flying_physics, &biped->facing_goal,
						&biped->control, rate, &biped->bank_angle);
				}
				else
				{
					biped->bank_angle = 0.0f;
				}
			}
			else if (biped->physics_mode != 5)
			{
				long name = state->active_stance;
				bool special = false;

				if (name != 0x6000084)
				{
					if (name == 0x7000039)
					{
						special = true;
					}

					bool aligned = field_bit_test(biped_data->physics.flags, 3);
					vector3f direction;
					real side;
					real facing;

					if (aligned)
					{
						vector3f const *goal = &biped->facing_goal;
						vector3f across;

						cross3f(&biped->up, goal, &across);
						cross3f(&across, &biped->up, &direction);
						if (vector3f_normalize_get_length(&direction) == 0.0f)
						{
							direction = biped->forward;
						}
						side = triple_product3f(&direction, &biped->forward, &biped->up);
						facing = dot3f(&biped->forward, &direction);
					}
					else
					{
						direction = biped->facing_goal;
						direction.k = 0.0f;
						if (normalize2d((point2f *)&direction) == 0.0f)
						{
							direction = biped->forward;
						}
						side = cross_product2d((vector2f *)&direction, (vector2f *)&biped->forward);
						facing = dot_product2d((vector2f *)&biped->forward, (vector2f *)&direction);
					}

					bool right = side > 0.0f;

					if (facing < -0.9f)
					{
						if (state->current_set == 0xa00000f)
						{
							right = true;
						}
						else if (state->current_set == 0x900000e)
						{
							right = false;
						}
					}
					if (biped->animation_movement_class != 1 && !(biped_data->flags & 1))
					{
						if (biped->animation_movement_class == 0 && !special && !TEST_FIELD_BIT((biped->unit_flags >> 11) & 1))
						{
							real threshold = 0.99f;

							if (!((biped->control_flags >> 3) & 1))
							{
								threshold = definition->biped.cosine_stationary_turning_threshold + 0.0001f;
							}
							if (facing <= threshold && !field_bit_test(definition->unit.flags, 20))
							{
								names[1] = right ? 0xa00000f : 0x900000e;
							}
						}
					}
					else
					{
						real angle = biped_tick_length() * biped_data->moving_turning_speed;
						vector3f turned = biped->forward;
						real overshoot;

						cosine = (real)cos(angle);
						sine = (real)sin(angle);
						if (right)
						{
							sine = -sine;
						}
						if (aligned)
						{
							vector3f const *up = &biped->up;

							rotate_direction(&turned, &biped->up, sine, cosine);
							overshoot = triple_product3f(&direction, &turned, up);
						}
						else
						{
							rotate2d((point2f *)&turned, sine, cosine);
							overshoot = cross_product2d((vector2f *)&direction, (vector2f *)&turned);
						}
						if (right ? overshoot < 0.0f : overshoot > 0.0f)
						{
							if (aligned)
							{
								vector3f across;

								cross3f(&biped->up, &direction, &across);
								if (vector3f_normalize_get_length(&across) > 0.0f)
								{
									cross3f(&across, &biped->up, &turned);
								}
							}
							else
							{
								vector3f_assign(&turned, direction.i, direction.j, 0.0f);
								biped->up = *g_real_math_up3d;
							}
							vector3f_normalize_get_length(&turned);
						}
						if (biped->player_index != NONE && object_stores_pose(biped_object_index) &&
							dot_product2d((vector2f *)&biped->forward, (vector2f *)&turned) < 0.98f)
						{
							transform4x3f rotation;
							rigid_transform_scaled orientation;

							matrix4x3_rotation_between_vectors(&rotation, &turned, &biped->forward);
							orientation_from_matrix4x3(&rotation, &orientation);

							real_quaternion_transform *current =
								(real_quaternion_transform *)((byte *)biped + biped->orientations.offset);
							real_quaternion_transform *original =
								(real_quaternion_transform *)((byte *)biped + biped->start_orientations.offset);

							if ((long)((dword)biped->start_orientations.size / sizeof(rigid_transform_scaled)) > 0)
							{
								quaternion_transform_multiply((real_quaternion_transform *)&orientation, current, current);
								quaternion_transform_multiply((real_quaternion_transform *)&orientation, original, original);
							}
						}
						biped->forward = turned;
					}
				}
			}
		}
	}
	if (biped->melee_target_index != NONE && biped->physics_mode == 6)
	{
		real limit = biped_tick_length() * 9.424778f;
		vector3f aim;

		biped_measure_melee_target(biped_object_index, biped->melee_target_index, &biped->lunge_initial_aim, (point3f *)&aim);
		if (biped_melee_target_is_reachable(&aim, weapon_is_melee_weapon(unit_action_pool_hand_weapon_get(g_object_headers, biped_object_index, 0))))
		{
			vector3f look;

			biped_measure_melee_target(biped_object_index, biped->melee_target_index, &biped->aiming_direction, (point3f *)&look);
			if (biped_melee_target_is_reachable(&look, weapon_is_melee_weapon(unit_inventory_weapon_index(biped_object_index,
				BIPED_GET(biped_object_index)->current_weapon_index))))
			{
				real yaw = PIN(look.i, -limit, limit);
				vector3f axis;

				vector3f_get_up_for_forward(&biped->aiming_direction, &axis);
				sine = (real)sin(yaw);

				real yaw_cosine = (real)cos(yaw);

				biped_rotate(&biped->aiming_direction, &axis, sine, yaw_cosine);
				if (biped->is_fast_lunge)
				{
					real pitch = PIN(look.j, -limit, limit);
					vector3f *heading = &biped->aiming_direction;

					sine = (real)sin(pitch);
					cosine = (real)cos(pitch);
					heading->i = heading->i * cosine + axis.i * sine;
					heading->j = heading->j * cosine + axis.j * sine;
					heading->k = heading->k * cosine + axis.k * sine;
				}
				biped->aiming_goal = biped->aiming_direction;
				biped->looking_direction = biped->aiming_direction;
				biped->looking_goal = biped->aiming_direction;
				biped->facing_goal = biped->aiming_direction;
				word_flags_set(&biped->state_flags, 5, true);
			}
		}
		result = true;
	}
	return result;
}

struct s_vehicle_ray;
bool __stdcall collision_point_is_inside_solid(long flags, s_vehicle_ray const *ray, long ignore_object_index, long ignore_unit_index);
void havok_component_rigid_body_matrix_get(long rigid_body_index, s_havok_component *component, transform4x3f *matrix);
void havok_component_rigid_body_matrix_set(long rigid_body_index, s_havok_component *component,
	transform4x3f const *matrix);
void havok_component_contact_properties_get(s_havok_component const *component, long contact_index, long *property_a,
	long *property_b);
void havok_constraint_pivots_get(s_havok_component_element0c const *constraint, point3f *pivot_a, point3f *pivot_b);
matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);

/* moves a point from a matrix's own space to the outer one */
PRIVATE inline void biped_matrix_transform(transform4x3f const *matrix, point3f const *point, point3f *result)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	result->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	result->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	result->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

/* Places one body of the ragdoll if it is inside solid geometry or the body it hangs from was moved
   (started). It is hung from the pivot of their constraint (contact_index), which is kept within reach of the
   center point and out of solid geometry, and turned back toward the center if it would still be inside. The
   first body goes to the point itself. value is the radius around the point, less a margin of 0.025 units.
   Returns whether the body was moved. */
// @retail 0xe1c40
bool __stdcall biped_ragdoll_place_body(long biped_object_index, point3f const *point, real value, long rigid_body_index,
	long contact_index, long parent_body_index, bool started)
{
	s_havok_component *component = havok_component_get(BIPED_GET(biped_object_index)->havok_component_index);
	point3f const *position = biped_rigid_body_position(component, rigid_body_index);
	point3f origin;
	transform4x3f matrix;
	bool result = false;

	real_point3d_set(&origin, position->x, position->y, position->z);
	havok_component_rigid_body_matrix_get(rigid_body_index, component, &matrix);
	if (started || collision_point_is_inside_solid(0x80040d, (s_vehicle_ray const *)&origin, biped_object_index, NONE))
	{
		if (parent_body_index != NONE)
		{
			transform4x3f parent;
			point3f pivot_a;
			point3f pivot_b;
			point3f const *parent_pivot;
			point3f const *child_pivot;
			point3f world_pivot;
			point3f child_world;
			vector3f offset;
			point3f target;
			point3f placed;
			vector3f delta;
			long property_a;
			long property_b;
			real distance;
			s_biped_collision collision;

			collision.material_index = NONE;
			havok_component_rigid_body_matrix_get(parent_body_index, component, &parent);
			havok_constraint_pivots_get(&component->constraints.data[contact_index], &pivot_a, &pivot_b);
			havok_component_contact_properties_get(component, contact_index, &property_a, &property_b);
			parent_pivot = property_a == parent_body_index ? &pivot_a : &pivot_b;
			child_pivot = property_a == parent_body_index ? &pivot_b : &pivot_a;
			biped_matrix_transform(&parent, parent_pivot, &world_pivot);
			biped_matrix_transform(&matrix, child_pivot, &child_world);
			vector3d_from_points3d(point, &world_pivot, &offset);
			distance = magnitude3d(&offset);
			real limit = value - 0.025f;
			bool within = limit > distance;

			target = world_pivot;
			if (!within)
			{
				if (collision_trace_line(0x80040d, point, &offset, biped_object_index, NONE, (s_collision_test_result *)&collision))
				{
					real t = collision.t;

					if (limit > t * distance)
					{
						target.x = offset.i * t + point->x;
						target.y = offset.j * t + point->y;
						target.z = offset.k * t + point->z;
					}
					else
					{
						target.x = offset.i * (t - 0.025f / distance) + point->x;
						t -= 0.025f / distance;
						target.y = offset.j * t + point->y;
						target.z = offset.k * t + point->z;
					}
				}
			}
			placed.x = (target.x - child_world.x) + origin.x;
			placed.y = (target.y - child_world.y) + origin.y;
			placed.z = (target.z - child_world.z) + origin.z;
			delta.i = placed.x - target.x;
			delta.j = placed.y - target.y;
			delta.k = placed.z - target.z;
			if (delta.k * delta.k + delta.j * delta.j + delta.i * delta.i > 0.001f * 0.001f &&
				collision_point_is_inside_solid(0x80040d, (s_vehicle_ray const *)&placed, biped_object_index, NONE))
			{
				vector3f back;
				vector3f direction = delta;

				back.i = (offset.i * -1.0f);
				back.j = (offset.j * -1.0f);
				back.k = (offset.k * -1.0f);
				if (vector3f_normalize_get_length(&back) != 0.0f && vector3f_normalize_get_length(&direction) != 0.0f)
				{
					transform4x3f rotation;

					matrix4x3_rotation_between_vectors(&rotation, &direction, &back);
					matrix3x3_concatenate(&rotation.rotation, &matrix.rotation, &matrix.rotation);
					vector3f_normalize_get_length(&matrix.forward);
					vector3f_normalize_get_length(&matrix.left);
					vector3f_normalize_get_length(&matrix.up);
				}
			}
			vector3f rotated_pivot;

			/* Only the turned axes carry the pivot, without the matrix's scale and position. */
			matrix3x3_rotate_vector(&matrix.rotation, (vector3f const *)child_pivot, &rotated_pivot);
			matrix.position.x = target.x - rotated_pivot.i;
			matrix.position.y = target.y - rotated_pivot.j;
			matrix.position.z = target.z - rotated_pivot.k;
			havok_component_rigid_body_matrix_set(rigid_body_index, component, &matrix);
		}
		else
		{
			vector3f shift;

			shift.i = origin.x - matrix.position.x;
			shift.j = origin.y - matrix.position.y;
			shift.k = origin.z - matrix.position.z;
			origin = *point;
			origin.z -= value - 0.025f;
			matrix.position.x = origin.x - shift.i;
			matrix.position.y = origin.y - shift.j;
			matrix.position.z = origin.z - shift.k;
			havok_component_rigid_body_matrix_set(rigid_body_index, component, &matrix);
		}
		result = true;
	}
	return result;
}

/* Places the bodies that constraints join to one body, and then the bodies joined to those. */
// @retail 0xe23e0
bool __stdcall biped_ragdoll_place_linked_bodies(long biped_object_index, point3f const *point, real value, bool *result, dword *visited,
	long rigid_body_index, bool started)
{
	s_havok_component *component = havok_component_get(BIPED_GET(biped_object_index)->havok_component_index);
	long i;

	for (i = 0; i < component->constraints.size; i++)
	{
		long a;
		long b;
		long other = NONE;

		havok_component_contact_properties_get(component, i, &a, &b);
		if (a == rigid_body_index)
		{
			other = b;
		}
		if (b == rigid_body_index)
		{
			other = a;
		}
		if (other != NONE && !(visited[other >> 5] & (1 << (other & 0x1f))))
		{
			bool placed = biped_ragdoll_place_body(biped_object_index, point, value, other, i, rigid_body_index, started);

			visited[other >> 5] |= 1 << (other & 0x1f);
			biped_ragdoll_place_linked_bodies(biped_object_index, point, value, result, visited, other, placed);
		}
	}
	return true;
}

struct s_character_flight_recovery;
void character_physics_start_flight_recovery(s_character_flight_recovery *timer);
bool animation_can_request_mode(void *data, long mode);
bool unit_dialogue_request_entry(short entry_index, short fallback_index, long unit_index, long priority, void const *extra);
void __stdcall object_physics_add_to_world(long unit_index);

/* Counts down the biped's stun. On the last tick a living biped that lies down while stunned (definition flag
   10) gets up again with its default physics, and a flying one starts to right itself. */
// @retail 0xe2d80
bool __stdcall biped_update_stun_recovery(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);
	bool result = false;

	if (biped->stun_ticks > 0 && biped->physics_mode == 3 && (TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 10) & 1)) &&
		!TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->body_depleted) && biped->stun_ticks == 1)
	{
		biped_restore_default_physics(biped_object_index);
		unit_animation_base_change(biped_object_index, 0x7000001, 0x7000101, 0x7000101, 0x7000001, 0.0f, false, 2);
		if (biped_object_index != NONE)
		{
			s_biped *current = BIPED_GET(biped_object_index);

			if (*(short *)((byte *)current + 0x112) != NONE)
			{
				if (TEST_FIELD_BIT((current->object_flags >> 29) & 1))
				{
					object_orientations_from_matrices(biped_object_index, 0);
				}
				current->object_flags &= ~0x20000000;
			}
		}
		if (biped->physics_mode == 2)
		{
			character_physics_start_flight_recovery((s_character_flight_recovery *)((byte *)biped + 0x3ec));
		}
	}
	if (biped->stun_ticks > 0)
	{
		biped->stun_ticks--;
		result = true;
	}
	return result;
}

/* Chooses the animation for the biped's movement: the mode for flying and for physics mode 5, and in place of
   the idle set the one for the direction: 1 idle, 2 right, 3 left, 4 forward, 5 back, 10 up and 11 down.
   value goes to out with a direction. */
// @retail 0xe2e90
void __stdcall biped_choose_movement_animation(long biped_object_index, long *field_7c, long *state_name, long direction, byte value,
	byte *out)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->landing_kind != 1)
	{
		switch (biped->physics_mode)
		{
		case 2:
			if (animation_can_request_mode((byte *)biped + *(short *)((byte *)biped + 0x12a), 0x6000542))
			{
				*field_7c = 0x6000542;
			}
			break;
		case 5:
			*field_7c = 0x50000cb;
			break;
		}
		if (*state_name == 0x400000c)
		{
			switch (direction)
			{
			case 1:
				*state_name = 0x400000c;
				break;
			case 2:
				*state_name = 0xa000017;
				break;
			case 3:
				*state_name = 0x9000016;
				break;
			case 4:
				*state_name = 0xa000014;
				break;
			case 5:
				*state_name = 0x9000015;
				break;
			case 6:
				*state_name = 0xd000035;
				break;
			case 7:
				*state_name = 0xc000034;
				break;
			case 8:
				*state_name = 0xd000032;
				break;
			case 9:
				*state_name = 0xc000033;
				break;
			case 10:
				*state_name = 0x800001c;
				break;
			case 11:
				*state_name = 0xa00001d;
				break;
			}
			if (direction)
			{
				*out = value;
			}
		}
	}
}

/* Stuns the biped for its definition's recovery time, at most 255 ticks. One with definition flag 10 falls
   down for it, and up to half of the time is added at random. */
// @retail 0xe3f00
void biped_start_stun(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);

	biped->stun_ticks = (byte)MIN(vehicle_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(definition + 0x214)), 0xff);
	unit_dialogue_request_entry(NONE, 0x14, biped_object_index, 0xd, 0);
	if (biped->stun_ticks > 1 && TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 10) & 1) && biped->physics_mode != 3)
	{
		if ((biped->stun_ticks >> 1) > 0)
		{
			short range = biped->stun_ticks >> 1;

			biped->stun_ticks += (byte)random_index(&g_random_seeds->deterministic_seed, range);
		}
		object_set_physics_at_rest(biped_object_index, false);
		character_physics_set_mode(&biped->physics_mode, 3);
	}
}

// @retail 0xe4020
bool biped_is_stunned(long biped_object_index)
{
	return BIPED_GET(biped_object_index)->stun_ticks > 0;
}

// @retail 0xe4300
void biped_clear_landing(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	biped->landing_kind = NONE;
	biped->landing_ticks = 0;
	biped->landing_duration_ticks = 0;
}

void biped_on_reanimation(long biped_object_index);

/* Lets a fallen body go when the platform that carries it is removed, and ends its ragdoll. */
// @retail 0xe4c10
void biped_on_platform_removed(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physics_mode == 3)
	{
		byte *ragdoll = (byte *)biped + 0x3ec;

		ragdoll[0xd] = 0;
		ragdoll[0xc] = 0;
		biped_ragdoll_detach_platform(ragdoll, biped_object_index);
		biped_exit_ragdoll(biped_object_index, true);
	}
}

void ai_on_unit_contact(long object_index, long biped_index);
bool recorded_animation_playing(long object_index);
real actor_get_jump_speed(long actor_index);

/* Tells the ai which object the biped touches. For a player or a recorded animation it also counts how long
   the biped touches the same one (bump_ticks). After 0.1 seconds the count turns negative for half a second,
   which starts again while the biped touches anything. */
// @retail 0xe2fa0
void __stdcall biped_track_supporting_object(long biped_object_index, long object_index, void *unused)
{
	/* Written this way to match the original's code. */
	void *const *reference = &unused;
	s_biped *biped = BIPED_GET(biped_object_index);
	char ticks = (char)biped->bump_ticks;

	if (0 > ticks)
	{
		if (object_index == NONE)
		{
			biped->bump_ticks = ticks + 1;
		}
		else
		{
			biped->bump_ticks = (byte)-(char)vehicle_round_ticks(g_game_time_globals->ticks_per_second * 0.5f);
		}
		return;
	}
	if (object_index != NONE && object_try_get(object_index, NONE))
	{
		ai_on_unit_contact(object_index, biped_object_index);
		if (biped->player_index != NONE || recorded_animation_playing(biped_object_index))
		{
			if (biped->bump_object_index != object_index)
			{
				biped->bump_object_index = object_index;
				biped->bump_ticks = 0;
			}
			else
			{
				biped->bump_ticks++;
				if ((char)biped->bump_ticks * g_game_time_globals->rate > 0.1f)
				{
					biped->bump_ticks = (byte)-(char)vehicle_round_ticks(g_game_time_globals->ticks_per_second * 0.5f);
				}
			}
		}
	}
}

/* Lets an actor cry out in a long fall. The fall counts from half a second in the air on, while there is no
   ground within 6 units or the biped would land faster than 1.5 times its jumping speed. After a second of it
   the actor asks for the line. The pause of half a second between two requests has no effect, because the
   last time is compared with 1 instead of NONE; the original has this too. */
// @retail 0xe30c0
void biped_check_long_fall(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
	bool stuck = false;
	long count;

	if (!TEST_FIELD_BIT((biped->state_flags >> 7) & 1) && biped->physics_mode == 1 && !TEST_FIELD_BIT((biped->unit_flags >> 9) & 1) &&
		!TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 2) & 1) && biped->actor_index != NONE &&
		*(long *)(state + 0x7c) != 0xe0000c3 && biped->airborne_ticks > game_time_seconds_to_ticks(0.5f))
	{
		byte *globals = *(byte **)((byte *)g_globals_tag + 0x144);
		point3f ground;

		stuck = true;
		if (biped_probe_ground(NULL, g_real_math_down3d, NONE, biped_object_index, NONE, 6.0f, &ground, NULL, NULL, NULL, NULL, NULL))
		{
			point3f position;
			vector3f velocity;

			object_get_world_position(biped_object_index, &position);
			object_root_read_velocities(biped_object_index, &velocity, NULL);
			if (velocity.k > 0.0f)
			{
				stuck = false;
			}
			else
			{
				real jump = *(real *)(globals + 0x64);

				if (biped->actor_index != NONE)
				{
					jump = actor_get_jump_speed(biped->actor_index);
				}
				jump *= 1.5f;
				if ((position.z - ground.z) * g_physics_globals->gravity * 2.0f + velocity.k * velocity.k < jump * jump)
				{
					stuck = false;
				}
			}
		}
	}
	if (stuck)
	{
		count = biped->long_fall_ticks + 1;
		if (count > 0xfe)
		{
			count = 0xfe;
		}
	}
	else
		count = 0;
	biped->long_fall_ticks = (byte)count;
	if (biped->long_fall_ticks >= vehicle_round_ticks((real)g_game_time_globals->ticks_per_second))
	{
		long last = biped->last_fall_dialogue_time;

		if (last - 1 != 0 || g_game_time_globals->ticks_per_second * 0.5f + (real)last < (real)g_game_time_globals->game_time)
		{
			biped->last_fall_dialogue_time = g_game_time_globals->game_time;
			unit_dialogue_request_entry(NONE, 0xe, biped_object_index, 0xd, 0);
		}
	}
}

bool object_get_platform_velocity(long object_index, vector3f *velocity, bool definition_flag_required);
void camera_start_fall_observer(long unit_index);
bool simulation_object_is_client_copy(long object_index);
void __stdcall object_request_deletion(long a);
__declspec(noinline) long unit_animation_get_overlay_name(long object_index);
void biped_update_tumble_rotation(long biped_object_index);

/* Kills a walking biped that falls faster than the globals' limit, measured against the platform below it. It
   does nothing in multiplayer. Riders of a vehicle are safe unless flag 6 of the vehicle's definition says
   otherwise. A biped without a player that has object flag 18 set is deleted. */
// @retail 0xe3700
void biped_check_fatal_descent(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *globals = *(byte **)((byte *)g_globals_tag + 0x144);
	byte *definition = BIPED_DEFINITION_GET(biped);
	bool immune = (TEST_FIELD_BIT((biped->unit_flags >> 9) & 1)) || (TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 2) & 1)) ||
		TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->is_damage_immune);
	vector3f velocity;
	real falling;
	real height_change;

	if (*(long *)((byte *)g_current_game_options + 8) == 2)
	{
		return;
	}
	object_root_read_velocities(biped_object_index, &velocity, NULL);
	falling = velocity.k;
	if ((TEST_FIELD_BIT((biped->state_flags >> 11) & 1)) && biped_crouch_get_vertical_speed(biped_object_index, &height_change))
	{
		falling -= height_change;
	}
	if (object_get_platform_velocity(biped_object_index, &velocity, false))
	{
		falling -= velocity.k;
	}
	if (!immune && biped->parent_object_index != NONE)
	{
		s_biped *parent = BIPED_GET(biped->parent_object_index);

		if ((1 << *((byte *)parent + 0xaa)) & 2)
		{
			if (!(TEST_FIELD_BIT((*(dword *)(BIPED_DEFINITION_GET(parent) + 0x1ec) >> 6) & 1)))
			{
				return;
			}
			object_root_read_velocities(biped_object_index, &velocity, NULL);
			falling = velocity.k;
		}
	}
	if (biped->physics_mode == 1 && 0.0f - *(real *)(globals + 0x5c) > falling)
	{
		if (!immune && !TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->body_depleted))
		{
			s_damage_event data;

			word_flags_set(&biped->state_flags, 15, true);
			if (biped->player_index != NONE)
			{
				camera_start_fall_observer(biped_object_index);
			}
			data.material_index = NONE;
			damage_event_initialize(&data, *(long *)(globals + 0x28));
			data.attack_category = true;
			data.flags |= 4;
			object_get_damage_owner(biped_object_index, (s_damage_owner *)data.owner);
			damage_apply_to_object(&data, biped_object_index, NONE, NONE, NONE, NULL);
		}
		if (*(long *)((byte *)g_current_game_options + 8) != 2 && (TEST_FIELD_BIT((biped->object_flags >> 18) & 1)) && biped->player_index == NONE &&
			!simulation_object_is_client_copy(biped_object_index))
		{
			object_request_deletion(biped_object_index);
		}
	}
}

/* Handles a biped in the air: checks for a deadly fall, asks for the animation in the air, and turns one with
   definition flag 3. While that one plays one of two overlay animations, it is also given a random spin. */
// @retail 0xe40d0
void __stdcall biped_manage_fall_and_tumble(long biped_object_index, long *names)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
	long name;

	if (*((byte *)g_current_game_options + 0xc) != 4)
	{
		biped_check_fatal_descent(biped_object_index);
	}
	if (TEST_FIELD_BIT((*(dword *)(definition + 0x1f0) >> 3) & 1))
	{
		long current = unit_animation_get_overlay_name(biped_object_index);

		if (current == 0xe000038 || current == 0xa000040)
		{
			real spin_fraction = (real)random_next(&g_random_seeds->deterministic_seed) * 1.5259022e-05f;
			real spin = spin_fraction * 1.0471976f + 1.5707964f;
			vector3f axis;
			bool found = false;

			if (0.8f > biped->up.k)
			{
				real cross_i = biped->up.j * g_real_math_up3d->k - g_real_math_up3d->j * biped->up.k;
				real cross_j = g_real_math_up3d->i * biped->up.k - biped->up.i * g_real_math_up3d->k;
				real cross_k = g_real_math_up3d->j * biped->up.i - biped->up.j * g_real_math_up3d->i;

				vector3f_assign(&axis, cross_i, cross_j, cross_k);
				found = vector3f_normalize_get_length(&axis) > 0.0f;
			}
			if (!found)
			{
				real angle_fraction = (real)random_next(&g_random_seeds->deterministic_seed) * 1.5259022e-05f;
				real angle = angle_fraction * 6.2831855f;

				vector3f_assign(&axis, (real)cos(angle), (real)sin(angle), 0.0f);
			}
			vector3f_add_scaled(&biped->angular_velocity, &axis, spin * g_game_time_globals->rate, &biped->angular_velocity);
		}
		biped_update_tumble_rotation(biped_object_index);
	}
	name = *(long *)(state + 0x7c);
	if (name == 0xa00003e || name == 0xd00003f)
		names[1] = 0xd00003f;
	else
		names[1] = 0x800001e;
}

/* Sets the up vector square to the facing and the given side. If they give none, the biped takes the default
   facing and up. */
PRIVATE inline void biped_set_up_from_side(s_biped *biped, vector3f const *side)
{
	cross3f_staged(side, &biped->forward, &biped->up);
	if (vector3f_normalize_get_length(&biped->up) == 0.0f)
	{
		biped->forward = *g_real_math_forward3d;
		biped->up = *g_real_math_up3d;
	}
}

/* Turns a biped by its angular velocity over one tick and keeps its facing and up vector square. */
// @retail 0xe3910
void biped_update_tumble_rotation(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	vector3f axis = biped->angular_velocity;
	real angle;
	real sine;
	real cosine;
	vector3f up;
	vector3f side;

	angle = normalize3d(&axis) * biped_tick_length();
	cosine = (real)cos(angle);
	sine = (real)sin(angle);
	rotate_direction(&biped->forward, &axis, sine, cosine);
	vector3f_normalize_get_length(&biped->forward);
	up = biped->up;
	rotate_direction(&up, &axis, sine, cosine);
	cross3f(&biped->forward, &up, &side);
	biped_set_up_from_side(biped, &side);
}

struct s_ai_event_payload;
bool ai_dialogue_request_actor_line(short type, long actor_index, s_ai_event_payload const *data, long target_index, long unknown);
bool unit_animation_has_action(long unit_index, long mode, long set);
real magnitude3d(vector3f const *v);

/* Lets an actor comment on a flight of its vehicle, one second after it left the ground and at most twice a
   second. Line 0x54 is for a fall: no ground within 8 units below, and no level enough ground within 8 units
   along the flight. Line 0x55 is for a vehicle that stays upright and turns slowly, 0x56 for one that
   tumbles. */
// @retail 0xe3380
void __stdcall biped_request_vehicle_airborne_dialogue(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped *vehicle = BIPED_GET(biped->parent_object_index);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);

	if ((TEST_FIELD_BIT((UNIT_DEFINITION(vehicle)->unit.flags >> 6) & 1)) && biped->actor_index != NONE &&
		*(long *)(state + 0x7c) != 0xe0000c3)
	{
		long time = g_game_time_globals->game_time;
		long ticks = g_game_time_globals->ticks_per_second;

		if (time - *(long *)((byte *)biped + 0x244) > ticks * 4 && *((byte *)vehicle + 0x34c) > ticks &&
			(biped->last_fall_dialogue_time == NONE || ticks * 0.5f + (real)biped->last_fall_dialogue_time < (real)time))
		{
			bool falling = false;

			biped->last_fall_dialogue_time = time;
			if (!biped_probe_ground(NULL, g_real_math_down3d, NONE, biped_object_index, NONE, 8.0f, NULL, NULL, NULL, NULL, NULL, NULL))
			{
				vector3f flight;

				falling = true;
				flight.i = vehicle->linear_velocity.i * 2.0f;
				flight.j = vehicle->linear_velocity.j * 2.0f;
				flight.k = vehicle->linear_velocity.k * 2.0f - physics_gravity_get() * 2.0f;
				if (vector3f_normalize_get_length(&flight) > 0.0f)
				{
					vector3f normal;

					if (biped_probe_ground(NULL, &flight, NONE, biped_object_index, NONE, 8.0f, NULL, &normal, NULL, NULL, NULL,
						NULL) && normal.k > 0.3f)
					{
						falling = false;
					}
				}
			}
			if (biped->actor_index != NONE)
			{
				if (falling)
				{
					ai_dialogue_request_actor_line(0x54, biped->actor_index, NULL, NONE, NONE);
				}
				else if (vehicle->up.k > 0.6f && 1.5707964f > magnitude3d(&vehicle->angular_velocity))
				{
					ai_dialogue_request_actor_line(0x55, biped->actor_index, NULL, NONE, NONE);
				}
				else
				{
					ai_dialogue_request_actor_line(0x56, biped->actor_index, NULL, NONE, NONE);
				}
			}
		}
	}
}

/* Chooses the animation of a fallen body. In the air it plays the set 0xd000042, if it has one, and tumbles;
   on the ground it plays 0xc000043. Once an animation has ended, its last pose is kept. A stunned living
   biped with definition flag 10 gets the mode 0x6000087 instead. */
// @retail 0xe3c90
bool __stdcall biped_update_ragdoll_animation(long biped_object_index, long *names, s_biped_physics_output *output)
{
	s_object_header_view *header = object_header_get(biped_object_index);
	s_biped *biped = (s_biped *)header->object;
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	s_animation_state *state = (s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));
	bool result = false;

	if (biped_is_airborne(biped_object_index) && !(*((byte *)biped + 0xc1) & 1) &&
		TEST_FIELD_BIT((BIPED_GET(biped_object_index)->object_flags >> 29) & 1))
	{
		real blend = 0.267f;

		biped_orientation_flag_set(biped_object_index, false);
		object_blend_node_orientations(biped_object_index, blend);
		unit_animation_base_change(biped_object_index, 0x7000101, 0x7000101, 0x7000101, 0xd000042, 0.0f, false, 0x210);
		result = true;
	}
	else if ((state->channels[0].graph_tag_index == NONE || state->channels[0].animation_id.index == NONE ||
		(*((byte *)state + 0x11) & 0xa)) &&
		!(TEST_FIELD_BIT((BIPED_GET(biped_object_index)->object_flags >> 29) & 1)) && state->current_set != 0xd000042)
	{
		biped_orientation_flag_set(biped_object_index, true);
	}
	else if (biped->ragdoll_mode)
	{
		names[0] = 0x7000101;
		names[1] = 0xc000043;
		((byte *)names)[8] = 0;
		((byte *)names)[9] = 0;
		if (biped->ragdoll_mode == 1)
		{
			result = true;
		}
	}
	else
	{
		if (biped_is_airborne(biped_object_index) && unit_animation_has_action(biped_object_index, 0x7000101, 0xd000042))
		{
			if (state->current_set == 0xd000042)
			{
				biped_update_tumble_rotation(biped_object_index);
			}
			if (TEST_FIELD_BIT(state->flags & 1))
			{
				state->flags &= ~1;
			}
			names[1] = 0xd000042;
			result = true;
		}
		else
		{
			if (state->current_set == 0xd000042)
			{
				biped->bank_angle = 0.0f;
				*(real *)((byte *)output + 0x28) = 0.0f;
				character_physics_update_orientation(&biped->physics_mode, &biped->forward, &biped->up, output);
			}
			names[1] = 0xc000043;
		}
		if (!(TEST_FIELD_BIT(((s_biped_flags_10a_view *)&biped->vitality_flags)->body_depleted)) && (TEST_FIELD_BIT((definition->biped.flags >> 10) & 1)) &&
			BIPED_GET(biped_object_index)->stun_ticks > 0)
		{
			names[0] = 0x6000087;
			names[1] = 0x400000c;
			((byte *)names)[8] = 1;
			((byte *)names)[9] = 1;
			result = true;
		}
		else
		{
			((byte *)names)[9] = 0;
		}
	}
	return result;
}

/* Starts the recovery from a landing at this speed (height, despite its name): none below the definition's
   soft landing speed, a soft one (landing_kind 0) below its hard landing speed, else a hard one (1). It lasts
   longer the harder the landing is. State bit 6, set when a biped is thrown out of a vehicle, makes it the
   longest hard one. */
// @retail 0xe4330
void biped_begin_landing_recovery(long biped_object_index, real height)
{
	/* how hard the landing is: the speed, less the soft landing speed for a soft one, and then as a fraction
	   of the range for its kind */
	real severity = height;
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *definition = BIPED_DEFINITION_GET(biped);
	real soft = *(real *)(definition + 0x204);
	real hard = *(real *)(definition + 0x208);
	real maximum = *(real *)(definition + 0x20c);
	real range;
	real time;
	short kind;
	bool forced = TEST_FIELD_BIT((biped->state_flags >> 6) & 1);
	/* Written this way to match the original's code. */
	bool const *forced_reference = &forced;

	if (!forced && soft > severity)
	{
		return;
	}
	if (forced)
	{
		severity = maximum;
		range = maximum - hard;
		time = *(real *)(definition + 0x200);
		*(byte *)&biped->state_flags &= ~0x40;
		kind = 1;
	}
	else if (hard > severity)
	{
		range = hard - soft;
		time = *(real *)(definition + 0x1fc);
		severity -= soft;
		kind = 0;
	}
	else
	{
		range = maximum - hard;
		time = *(real *)(definition + 0x200);
		kind = 1;
	}
	if (range > 0.0f)
	{
		severity = PIN(severity / range, 0.0f, 1.0f);
		long ticks = vehicle_round_ticks(g_game_time_globals->ticks_per_second * (time * severity));

		if (ticks > 0)
		{
			biped->landing_kind = kind;
			biped->landing_ticks = 0;
			biped->landing_duration_ticks = (byte)MIN(ticks, 0x7f);
		}
	}
}

bool cutscene_is_playing(void);
void __stdcall biped_play_footstep_effect(long biped_object_index, long type, real scale, long a);

/* Steps the recovery from a landing and asks for its animation. A soft landing ends halfway if the biped
   walks. The landing effect (type 5) plays on the first tick, but not in a cutscene. */
// @retail 0xe4450
void __stdcall biped_advance_touchdown_recovery(long biped_object_index, long *names)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	char ticks = (char)++biped->landing_ticks;
	char duration = (char)biped->landing_duration_ticks;
	bool first = (ticks < duration ? duration : (ticks > 1 ? 1 : ticks)) == ticks;

	if (ticks >= duration)
	{
		biped_clear_landing(biped_object_index);
	}
	if (biped->landing_kind == 0 &&
		(names[1] == 0xa000014 || names[1] == 0x9000015 || names[1] == 0x9000016 || names[1] == 0xa000017) &&
		(char)biped->landing_ticks >= (char)biped->landing_duration_ticks >> 1)
	{
		biped_clear_landing(biped_object_index);
	}
	if (!cutscene_is_playing() && (biped->landing_ticks == 1 || first))
	{
		biped_play_footstep_effect(biped_object_index, 5, 1.0f, 2);
	}
	if (biped->landing_kind != NONE)
	{
		byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);

		if ((*(long *)(state + 0x7c) == 0xd00003f || *(long *)(state + 0x7c) == 0x90006b2) &&
			unit_animation_has_action(biped_object_index, 0x7000101, 0x90006b2))
		{
			names[1] = 0x90006b2;
			return;
		}
		if (biped->landing_kind == 1)
		{
			names[1] = 0x9000020;
		}
		else if (biped->landing_kind == 0)
		{
			names[1] = 0x900001f;
		}
	}
}

/* Plays the sliding effect (type 2) for a biped that has slipped for more than 0.1 seconds and is faster than
   1 unit per second. */
// @retail 0xe45e0
void biped_play_skid_effect(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if ((char)biped->slipping_ticks * g_game_time_globals->rate > 0.1f)
	{
		vector3f velocity;

		object_root_read_velocities(biped_object_index, &velocity, NULL);
		if (velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k > 1.0f)
		{
			biped_play_footstep_effect(biped_object_index, 2, 1.0f, 2);
		}
	}
}

bool __stdcall biped_apply_takeoff_velocity(long biped_object_index);

/* Jumps when the jump control is held and the biped is on the ground, not in a hard landing, and has not
   jumped for 0.16 seconds. A player has to press the control anew for each jump, up to 0.3 seconds ahead.
   Returns whether it jumped. */
// @retail 0xe4680
bool biped_update_jump_control(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	bool jumping = (biped->control_flags >> 1) & 1;
	bool jumped = false;

	if (biped->jump_ticks < 0x7f)
	{
		biped->jump_ticks++;
	}
	if (jumping)
	{
		long delay = vehicle_round_ticks(g_game_time_globals->ticks_per_second * 0.3f);

		if ((biped->player_index == NONE || (char)biped->jump_hold_ticks < delay) &&
			biped->jump_ticks * g_game_time_globals->rate > 0.16f && !biped_is_airborne(biped_object_index) && biped->landing_kind != 1 &&
			biped_apply_takeoff_velocity(biped_object_index))
		{
			biped->jump_hold_ticks = (byte)delay;
			jumped = true;
		}
		if ((char)biped->jump_hold_ticks < 0x7f)
		{
			biped->jump_hold_ticks++;
		}
	}
	else
	{
		biped->jump_hold_ticks = 0;
	}
	return jumped;
}

bool actor_apply_jump_velocity(long actor_index, vector3f *facing, bool unused);

/* Raises the biped's speed along its up vector to its jump speed, measured against the platform it stands on.
   Stun makes a player's jump weaker. An actor may change the jump or refuse it. Returns whether the biped
   jumped. */
// @retail 0xe4770
bool __stdcall biped_apply_takeoff_velocity(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	byte *state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
	real jump;
	vector3f ground;
	vector3f raw;
	vector3f velocity;
	vector3f relative;
	bool riding;
	bool result = false;
	real along;

	if (biped_is_airborne(biped_object_index) || biped->landing_kind == 1)
	{
		goto done;
	}
	jump = definition->biped.jump_velocity;
	riding = object_get_platform_velocity(biped_object_index, &ground, false);
	result = true;
	if (biped->player_index != NONE)
	{
		byte *globals = *(byte **)((byte *)g_globals_tag + 0x134);

		jump = (1.0f - *(real *)(globals + 0x7c) * biped->movement_stun) * jump;
	}
	object_root_read_velocities(biped_object_index, &raw, NULL);
	velocity = raw;
	relative = raw;
	if (riding)
	{
		relative.i -= ground.i;
		relative.j -= ground.j;
		relative.k -= ground.k;
	}
	along = dot3f(&relative, &biped->up);
	if (jump > along)
	{
		real kick = jump - along;

		velocity.i += biped->up.i * kick;
		velocity.j += biped->up.j * kick;
		velocity.k += biped->up.k * kick;
	}
	if (biped->actor_index != NONE)
	{
		long name = *(long *)(state + 0x7c);

		result = actor_apply_jump_velocity(biped->actor_index, &velocity, name == 0xa00003e || name == 0xd00003f);
		if (!result)
		{
			goto done;
		}
		if (riding)
		{
			velocity.i += ground.i;
			velocity.j += ground.j;
			velocity.k += ground.k;
		}
	}
	biped_play_footstep_effect(biped_object_index, 4, 1.0f, 2);
	biped_mark_airborne(biped_object_index);
	biped->jump_ticks = 0;
	object_store_velocities(biped_object_index, &velocity, NULL, false);
	havok_object_set_velocity(biped_object_index, &velocity, NULL, 1);
	if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > 0.0001f)
	{
		object_set_physics_at_rest(biped_object_index, false);
		object_wake_with_parents(biped_object_index);
		object_request_late_update(biped_object_index);
	}
done:
	return result;
}

void biped_set_death_physics(long biped_object_index);
extern real g_havok_contact_margin;

/* Gives a dying biped the physics of a fallen body. One that rises in the air is first lifted a little, by at
   most twice the contact margin. object_index is the node that was hit and point the direction of the hit,
   both kept for the push of the ragdoll. knocked shows the end of the death animation at once, frozen, and
   rules out a ragdoll. */
// @retail 0xe4a20
void __stdcall biped_on_death(long biped_object_index, long object_index, point3f const *point, bool knocked)
{
	s_biped *biped = BIPED_GET(biped_object_index);

	if (biped->physics_mode != 3)
	{
		if (biped->parent_object_index == NONE && biped_is_airborne(biped_object_index))
		{
			vector3f velocity;

			object_root_read_velocities(biped_object_index, &velocity, NULL);
			if (g_real_math_up3d->k * velocity.k + g_real_math_up3d->j * velocity.j + g_real_math_up3d->i * velocity.i > 0.001f)
			{
				s_biped_definition *definition = BIPED_DEFINITION(biped);
				real room = definition->biped.physics.height_crouching - definition->biped.physics.radius * 2.0f;

				if (room > 0.0f)
				{
					real lift = room > g_havok_contact_margin * 2.0f ? g_havok_contact_margin * 2.0f : room;
					point3f position;

					object_get_world_position(biped_object_index, &position);
					position.z += lift;
					object_set_position_and_axes(biped_object_index, &position, NULL, NULL, NULL, false);
				}
			}
		}
		biped_set_death_physics(biped_object_index);
		if (point && object_index != NONE)
		{
			*(long *)((byte *)biped + 0x450) = object_index;
			*(long *)((byte *)biped + 0x44c) = g_game_time_globals->game_time;
			*(point3f *)((byte *)biped + 0x454) = *point;
		}
	}
	if (knocked)
	{
		s_animation_state *state = (s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));

		unit_animation_base_change(biped_object_index, 0x7000101, 0x7000101, 0x7000101, 0xc000043, 0.0f, false, 0x210);
		state->channels_finish();
		*((byte *)state + 0x6c) |= 1;
		*((byte *)state + 0x65) = 0;
		*((byte *)state + 0x64) = 0;
		*((byte *)state + 0x67) = 0;
		*((byte *)&biped->state_flags + 1) |= 4;
	}
}

/* Plays the turning effect (type 3) 0.1 seconds after the biped stops moving, scaled by footstep_scale (127
   is full), and each time a turning animation starts over. */
// @retail 0xe4c50
void biped_play_pivot_effect(long biped_object_index)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	byte *state;
	long name;
	bool timed = false;

	switch ((char)biped->animation_movement_class)
	{
	case 0:
		if ((char)biped->pivot_effect_ticks > 0)
		{
			biped->pivot_effect_ticks++;
			if ((char)biped->pivot_effect_ticks * g_game_time_globals->rate > 0.1f)
			{
				biped->pivot_effect_ticks = 0;
				timed = true;
			}
		}
		break;
	case 1:
		biped->pivot_effect_ticks = 1;
		break;
	default:
		biped->pivot_effect_ticks = 0;
		break;
	}
	if (!timed)
	{
		state = (byte *)biped + *(short *)((byte *)biped + 0x12a);
		name = *(long *)(state + 0x7c);
		if (name != 0x900000e && name != 0xa00000f)
		{
			return;
		}
		if (*(long *)state != NONE && *(short *)(state + 6) != NONE &&
			*(real *)(state + 0x1c) * 0.033333335f != 0.0f)
		{
			return;
		}
	}
	{
		real scale = 1.0f;

		if (timed)
		{
			scale = (char)biped->footstep_scale * 0.007874016f;
			scale = PIN(scale, 0.0f, 1.0f);
		}
		biped_play_footstep_effect(biped_object_index, 3, scale, 2);
		biped->footstep_scale = 0;
	}
}

transform4x3f *object_node_transform(long object_index, short node_index);
bool location_point_is_submerged(s_location const *location, point3f const *point, short *zone_index);
#include "impacts.h"
void material_effects_play(long tag_index, long object_index, long index, long variant, c_surface_material_index material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);

/* the marker name of one of the definition's contact points */
static inline long biped_contact_point_name(s_biped_definition const *definition, long index)
{
	return ((long *)definition->biped.contact_points.address)[index];
}

// Plays a movement effect of a walking biped at a contact point's marker, or at its origin: type 2 slides, 3
// turns, 4 jumps and 5 lands. The material is that of the ground, or of the water the biped stands in. A
// biped whose body is out of the physics world, and that is not attached to anything, finds the ground with a
// ray from its root node. The search through the model's regions there has no effect.
// @retail 0xe4d90
void __stdcall biped_play_footstep_effect(long biped_object_index, long type, real scale, long marker)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);

	if (biped->physics_mode == 1 && definition->object.footstep_effects.tag_index != NONE)
	{
		point3f point;

		{
			s_object_marker foot;

			if (marker < definition->biped.contact_points.count &&
				object_find_markers(biped_object_index, biped_contact_point_name(definition, marker), &foot, 1, false))
			{
				point = foot.matrix.position;
			}
			else
			{
				object_get_world_position(biped_object_index, &point);
			}
		}
		if (field_bit_test(biped->havok_state_flags, 6))
		{
			c_surface_material_index material(*(short *)((byte *)biped + 0x44c));
			c_surface_material_index zone;
			point3f probe;

			object_get_world_position(biped_object_index, &probe);
			probe.z = g_havok_contact_margin + probe.z;
			s_location *location = (s_location *)((byte *)biped + 0x28);
			if (location_point_is_submerged(location, &probe, &zone.m_index))
			{
				material = zone;
			}
			material_effects_play(definition->object.footstep_effects.tag_index, biped_object_index, type, definition->object.impact_sound_size, material,
				&point, (vector3f *)((byte *)biped + 0x450), (long)g_real_math_down3d, location, scale);
		}
		else if (biped->parent_object_index == NONE)
		{
			byte *model = g_tag_instances[definition->object.model.tag_index & 0xffff].bytes;
			long count = *(long *)(model + 0x78);

			if (PIN(0, 0, count - 1) == 0)
			{
				vector3f down;
				s_biped_ground_collision collision;
				long i;

				point = object_node_transform(biped_object_index, 0)->position;
				collision.material_index = NONE;
				for (i = 0; i < count; i++)
				{
					if (*(long *)(*(byte **)(model + 0x7c) + i * 0x5c) == 0x60005ba)
					{
						break;
					}
				}
				vector3f_add_scaled((vector3f const *)&point, g_real_math_up3d, 0.1f, (vector3f *)&point);
				down.i = g_real_math_down3d->i;
				down.j = g_real_math_down3d->j;
				down.k = g_real_math_down3d->k;
				if (collision_trace_line(0x84000d, &point, &down, NONE, NONE, (s_collision_test_result *)&collision))
				{
					material_effects_play(definition->object.footstep_effects.tag_index, biped_object_index, type, definition->object.impact_sound_size, c_surface_material_index(collision.material_index),
						&point, g_real_math_up3d, (long)g_real_math_down3d, (s_location *)((byte *)biped + 0x28), scale);
				}
			}
		}
	}
}

/* The result of a movement step (character_physics_compute_move). flags: bit 0 the biped slips, bit 1 the
   standing shape fits, bit 2 the physics mode is over. direction is one of those of
   biped_choose_movement_animation, and value tells that a turn was already ordered. */
struct s_biped_physics_move
{
	dword flags;
	long direction;
	byte value;
	byte unknown09[3];
	vector3f velocity;
	vector3f forward;
	vector3f up;
	byte unknown30[0x54 - 0x30];
	bool placed;
	byte unknown55[0x58 - 0x55];
	point3f placement;	/* where a move in mode 4 or 5 puts the biped, valid with placed */
	point3f position;	/* not a place: the velocity of what a walking biped stands on */
};

void __stdcall character_physics_compute_move(s_biped_physics_move *move, void *physics, s_biped_physics_output *output);
void matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);
vector3f *matrix4x3_unapply_vector(transform4x3f const *matrix, vector3f const *vector,
	vector3f *out);
bool __stdcall animation_blend_by_speed(s_animation_state *state, long biped_object_index, vector3f const *velocity);
bool __stdcall animation_blend_by_input(s_animation_state *state, long biped_object_index, vector3f const *control);
void unit_action_reset(long unit_index);
void __stdcall object_remove_from_clusters(long object_index);
void havok_object_sync_body_placement(long object_index, bool a, bool b);
void __stdcall object_add_to_clusters(long object_index, long unknown);
void dword_flag_set(dword *flags, long bit, bool value);

bool __stdcall object_set_placement(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool update, bool physics, bool force, bool keep_partition);

#include "object_velocities.h"

/* Computes and applies the movement of this tick: the facing and up vector, the request for the animation,
   the end of flight, lunge or animated movement, the crouch, the lean, and the new velocity. A biped whose
   body is out of the physics world is moved directly. A biped that stops keeps its moving animation for up to
   0.1 seconds. The lean (control flags 0x80 and 0x100) takes a quarter of a second to each side, and is off
   in multiplayer. */
// @retail 0xe24f0
bool __stdcall biped_apply_physics_movement(long biped_object_index, long *names, s_biped_physics_output *output)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_biped_definition *definition = BIPED_DEFINITION(biped);
	word const *animation_flags = (word const *)((byte *)biped + biped->animation_control_offset);
	s_animation_state *state = (s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));
	s_biped_physics_move move;
	bool result;
	bool grabbing;
	real change;

	word_flags_set(&biped->state_flags, 4, false);
	result = false;
	if (biped_has_reason_to_wake(biped_object_index))
	{
		result = true;
		if (*((byte *)biped + 0xc1) & 1)
		{
			object_set_physics_at_rest(biped_object_index, false);
		}
	}
	if (!((*((byte *)biped + 0xc1) & 1) && TEST_FIELD_BIT(((s_object_flags_10a *)biped)->has_died) &&
		((state->flags & 1) || (field_bit_test(*animation_flags, 2)))))
	{
		character_physics_compute_move(&move, &biped->physics_mode, output);
		biped->forward = move.forward;
		*(vector3f *)((byte *)output + 0xf4) = move.forward;
		biped->up = move.up;
		character_physics_update_orientation(&biped->physics_mode, &biped->forward, &biped->up, output);
		biped_choose_movement_animation(biped_object_index, &names[0], &names[1], move.direction, move.value, (byte *)&names[2]);
		long const mode = biped->physics_mode;
		if ((mode == 4 || mode == 5) && move.placed)
		{
			object_set_position_and_axes(biped_object_index, &move.placement, NULL, NULL, NULL, false);
		}
		long const requested = names[1];
		if (names[1] == 0x400000c && biped->animation_movement_class == 1)
		{
			if (biped->idle_transition_state[1])
			{
				biped->idle_transition_state[0] = 0;
			}
			else
			{
				biped->idle_transition_state[0]++;
			}
			if (0.1f > biped->idle_transition_state[0] * g_game_time_globals->rate)
			{
				names[1] = state->current_set;
				c_animation_in_graph animation_id = state->animation_get(0x400000c, 0x7000101, 0x7000101);
				if (animation_id.valid())
				{
					state->animation_touch(animation_id);
				}
			}
		}
		biped->idle_transition_state[1] = biped_animation_get_movement_class(requested);
		if (state->has_graph() && state->channels[0].graph_tag_index != NONE &&
			state->channels[0].animation_id.index != NONE && state->current_set != 0xe0000c2 &&
			(biped_object_index == NONE || !(*((byte *)BIPED_GET(biped_object_index) + 0xb3) > 0)))
		{
			if (bit_vector_test(&definition->biped.physics.flags, 2))
			{
				vector3f velocity = move.velocity;
				transform4x3f frame;
				vector3f local;

				if (biped->physics_mode == 1)
				{
					velocity.i -= move.position.x;
					velocity.j -= move.position.y;
					velocity.k -= move.position.z;
				}
				matrix4x3_from_forward_and_up(&frame, &biped->forward, &biped->up);
				matrix4x3_unapply_vector(&frame, &velocity, &local);
				animation_blend_by_speed(state, biped_object_index, &local);
			}
			else
			{
				animation_blend_by_input(state, biped_object_index, &biped->control);
			}
		}
		if (move.flags & 4)
		{
			switch (biped->physics_mode)
			{
			case 4:
				unit_action_reset(biped_object_index);
			default:
				biped_restore_default_physics(biped_object_index);
				break;
			case 6:
			{
				byte *grab = (byte *)biped + *(short *)((byte *)biped + 0x346);

				if (*(long *)(grab + 0x2c) != NONE && (char)grab[0x32] <= (char)grab[0x33])
				{
					break;
				}
				if (biped_is_grabbing(biped_object_index))
				{
					biped_restore_height_after_lunge(biped_object_index);
				}
				biped_restore_default_physics(biped_object_index);
				break;
			}
			}
		}
		if (biped->lunge_height_steps && !biped_is_grabbing(biped_object_index))
		{
			biped->lunge_height_steps += 0 >= biped->lunge_height_steps ? 1 : -1;
		}
		{
			bool crouched = bit_vector_test(&biped->unit_flags, 23);
			bool crouching = biped->control_flags & 1;
			bool released = bit_vector_test(&move.flags, 1);

			grabbing = biped_is_grabbing(biped_object_index);
			if (biped->physics_mode != 4 && !grabbing)
			{
				if ((!crouched && crouching) || (crouched && !crouching && released))
				{
					dword_flag_set(&biped->unit_flags, 23, crouching);
					havok_object_rebuild_component(biped_object_index, 0);
				}
			}
		}
		if (!(field_bit_test(biped->state_flags, 14)) && grabbing && !(bit_vector_test(&biped->unit_flags, 23)))
		{
			long ticks = (long)((0.0f - (definition->biped.physics.height_standing - definition->biped.physics.height_crouching)) /
				(g_game_time_globals->rate * 0.15f) + 0.5f);

			havok_object_rebuild_component(biped_object_index, 0);
			word_flags_set(&biped->state_flags, 13, true);
			biped->lunge_height_steps = (char)ticks;
			word_flags_set(&biped->state_flags, 14, true);
		}
		change = biped_get_crouch_change(biped_object_index);
		((byte *)names)[9] = bit_vector_test(&biped->unit_flags, 23);
		if (!(bit_vector_test(&definition->biped.physics.flags, 1)) && (biped_is_airborne(biped_object_index) || grabbing))
		{
			move.velocity.k += (definition->biped.physics.height_standing - definition->biped.physics.height_crouching) * g_game_time_globals->ticks_per_second *
				change;
		}
		word_flags_set(&biped->state_flags, 11, true);
		word_flags_set(&biped->state_flags, 1, move.flags & 1);
		if (field_bit_test(biped->havok_state_flags, 6))
		{
			s_havok_component *component = havok_component_get(biped->havok_component_index);

			if (!(bit_vector_test(&component->flags, 11)))
			{
				vector3f const *push = (vector3f const *)((byte *)output + 0x138);
				bool pushed = !biped->ragdoll_mode && length_sq3f(push) > 0.0f;
				bool resting = biped_has_reason_to_wake(biped_object_index) || pushed;

				object_velocities_store(biped_object_index, &move.velocity, NULL);
				havok_object_set_velocity(biped_object_index, &move.velocity, NULL, resting);
			}
		}
		else
		{
			point3f position;

			vector3f_add_scaled((vector3f const *)&biped->position, &move.velocity, g_game_time_globals->rate, (vector3f *)&position);
			object_set_placement(biped_object_index, &position, NULL, NULL, NULL, false, true, false, false);
			object_request_late_update(biped_object_index);
			object_velocities_store(biped_object_index, g_real_math_zero_vector3d, NULL);
			havok_object_set_velocity(biped_object_index, g_real_math_zero_vector3d, NULL, false);
		}
		bool can_lean = biped->crouch == 0.0f && g_current_game_options->state != 2;

		if (can_lean && (biped->control_flags & 0x80))
		{
			biped->torso_lean_fraction -= g_game_time_globals->rate * 4.0f;
			if (biped->torso_lean_fraction <= -1.0f)
			{
				biped->torso_lean_fraction = -1.0f;
			}
		}
		else if (can_lean && (biped->control_flags & 0x100))
		{
			biped->torso_lean_fraction += g_game_time_globals->rate * 4.0f;
			if (biped->torso_lean_fraction >= 1.0f)
			{
				biped->torso_lean_fraction = 1.0f;
			}
		}
		else if (biped->torso_lean_fraction > 0.0f)
		{
			biped->torso_lean_fraction -= g_game_time_globals->rate * 6.0f;
			if (biped->torso_lean_fraction <= 0.0f)
			{
				biped->torso_lean_fraction = 0.0f;
			}
		}
		else if (0.0f > biped->torso_lean_fraction)
		{
			biped->torso_lean_fraction += g_game_time_globals->rate * 6.0f;
			if (biped->torso_lean_fraction >= 0.0f)
			{
				biped->torso_lean_fraction = 0.0f;
			}
		}
		result = true;
	}
	return result;
}

struct s_biped_damage_flags
{
	word flag0 : 1;
	word flag1 : 1;
	word body_depleted : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word flag9 : 1;
	word flag10 : 1;
	word flag11 : 1;
	word flag12 : 1;
	word flag13 : 1;
	word flag14 : 1;
	word flag15 : 1;
};

struct s_biped_motion_definition
{
	byte unknown00[0x264];
	union
	{
		byte flags_byte;
		struct
		{
			dword flag0 : 1;
			dword flag1 : 1;
			dword flag2 : 1;
			dword flag3 : 1;
			dword is_flying : 1;
		};
	};

};

// The physics mode a biped returns to: 3 for a dead one, else 2 for one that flies and 1 for one that walks.
// @retail 0xe5980
long biped_get_default_physics_mode(long arg_159e6d_3)
{
	s_biped *biped = BIPED_GET(arg_159e6d_3);
	s_biped_damage_flags *flags =
		(s_biped_damage_flags *)&biped->vitality_flags;

	if (TEST_FIELD_BIT(flags->body_depleted))
		return 3;

	s_biped_motion_definition *definition =
		(s_biped_motion_definition *)BIPED_DEFINITION_GET(biped);

	return TEST_FIELD_BIT(definition->is_flying) ? 2 : 1;
}

/* the definition of an object type as it is filled in for the biped (s_object_type_definition names the
   callbacks); types are the base types, first to last */
struct s_biped_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short unknown0e;
	void *functions[29];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

void callback_empty();
void __stdcall callback_ignore_argument(dword value);
void __stdcall biped_on_bsp_unload(long index);
struct s_dc_object;
void __stdcall biped_offset_spawn_by_radius(s_dc_object *object);
void __stdcall biped_on_remove(long index);
bool __stdcall biped_query_function_value(long index, long code, real *out, bool *flag);
void __stdcall biped_on_object_removed(long index, long value);
void __stdcall biped_stay_upright_on_move(long index, long unused, vector3f *a, vector3f *b);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
struct s_unit_type_definition_view;
extern s_unit_type_definition_view g_object_type_unit;
extern s_biped_type_definition_view g_object_type_biped;

s_biped_type_definition_view g_object_type_biped =
{
	"biped",
	'bipd',
	0x464,
	0x60,
	0x68,
	0x54,
	{
		(void *)callback_empty, (void *)callback_empty, (void *)callback_empty, (void *)callback_empty,
		(void *)callback_ignore_argument, (void *)biped_on_bsp_unload, (void *)biped_offset_spawn_by_radius, (void *)biped_on_create,
		(void *)biped_place, NULL, NULL, (void *)biped_on_remove,
		(void *)biped_tick_movement_and_animation, (void *)biped_late_update, NULL, (void *)biped_query_function_value,
		NULL, NULL, (void *)biped_on_object_removed, NULL,
		NULL, NULL, (void *)biped_stay_upright_on_move, NULL,
		NULL, NULL, (void *)biped_on_physics_detached, NULL,
		(void *)callback_ignore_argument
	},
	{ &g_object_type_base, &g_object_type_unit, &g_object_type_biped }
};

PRIVATE inline void biped_animation_transform_velocity(transform4x3f const *matrix, vector3f *vector)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	if (matrix->scale != 1.0f)
	{
		x *= matrix->scale;
		y *= matrix->scale;
		z *= matrix->scale;
	}
	vector->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	vector->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	vector->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

PRIVATE inline void biped_animation_transform_position(transform4x3f const *matrix, point3f *point)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	point->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	point->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	point->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

// Gives the position and velocity that the biped's animation asks for, in world space; without them the
// biped's own position and a velocity of zero.
// @retail 0xe59e0
void biped_get_animation_motion(long biped_object_index, point3f *position, vector3f *velocity)
{
	s_biped *biped = BIPED_GET(biped_object_index);
	s_animation_state *state =
		(s_animation_state *)((byte *)biped + *(short *)((byte *)biped + 0x12a));
	transform4x3f matrix;

	object_compute_world_transform(biped_object_index, &matrix);
	if (state->velocity_get((vector3f *)position, velocity))
	{
		biped_animation_transform_position(&matrix, position);
		biped_animation_transform_velocity(&matrix, velocity);
	}
	else
	{
		*position = matrix.position;
		*velocity = *g_real_math_zero_vector3d;
	}
}

/* Whether a target measured by biped_measure_melee_target (yaw, pitch, gap) can be lunged at: closer than 1.2
   units, or 2 with a melee weapon (flag), and within 30 degrees up or down. The yaw limit falls from 50
   degrees at the biped to 15 at 1.2 units and reaches 0 at about 1.7, so the last part of the longer range is
   never used. */
// @retail 0xe63b0
bool biped_melee_target_is_reachable(vector3f const *aim, bool flag)
{
	real distance = aim->k < 0.0f ? 0.0f : aim->k;
	real range = 2.0f;
	bool result = false;

	if (!flag)
	{
		range = 1.2f;
	}

	if (distance < range)
	{
		real t = distance * 0.8333333f;
		real limit = (1.0f - t) * 0.87266463f + t * 0.2617994f;

		result = PIN(aim->i, 0.0f - limit, limit) == aim->i &&
			PIN(aim->j, -0.5235988f, 0.5235988f) == aim->j;
	}
	return result;
}

/* Turns the direction into the frame's axes, in place, and gives its yaw (x) and pitch (y) there in
   radians. */
static __forceinline void direction_angles_in_frame(matrix3x3 const *frame, vector3f *direction, point3f *angles)
{
	vector3f world = *direction;
	direction->i = dot3f(&world, &frame->forward);
	direction->j = dot3f(&world, &frame->left);
	direction->k = dot3f(&world, &frame->up);
	angles->x = (real)atan2(direction->j, direction->i);
	angles->y = (real)atan2(direction->k, sqrt(direction->j * direction->j + direction->i * direction->i));
}

/* Measures a target from the biped's eye against the reference direction in offset. point gets the yaw and
   pitch of the target in radians, and as z the gap between the two bodies, at least 0. In the same place the
   yaw is half a turn. */
// @retail 0xe5d50
void __stdcall biped_measure_melee_target(long biped_object_index, long target_index, vector3f *offset, point3f *point)
{
	point3f center;
	real height;
	real radius;
	point3f eye;
	point3f target;
	real target_height;
	real target_radius;
	point3f aim;
	vector3f direction;
	real distance;

	biped_get_collision_capsule(biped_object_index, &center, &height, &radius);

	biped_eye_point(&eye, biped_object_index, 0, NULL, NULL, NULL);

	if ((1 << ((byte *)&((s_biped_header *)g_object_headers->data)[target_index & 0xffff])[3]) & 1)
	{
		biped_get_collision_capsule(target_index, &target, &target_height, &target_radius);
	}
	else
	{
		point3f nearest_a;
		point3f nearest_b;
		real gap;

		s_biped *self = BIPED_GET(biped_object_index);
		s_biped *other = BIPED_GET(target_index);
		if (havok_components_find_closest_points(self->havok_component_index, other->havok_component_index,
			&nearest_a, &nearest_b, &gap))
		{
			target = nearest_b;
		}
		else
		{
			object_get_world_position(target_index, &target);
		}
		target_height = 0.0f;
		target_radius = 0.0f;
	}
	/* the point aimed at: on the target at the height of the eye, but not below its lower or above its upper
	   end */
	if (target.z > eye.z)
	{
		aim = target;
	}
	else if (eye.z > target.z + target_height)
	{
		aim = target;
		aim.z += target_height;
	}
	else
	{
		aim = target;
		aim.z = eye.z;
	}
	vector3d_from_points3d(&eye, &aim, &direction);
	distance = normalize3d(&direction);
	point->z = distance;
	if (distance == 0.0f)
	{
		point->y = 0.0f;
		point->x = 3.1415927f;
	}
	else
	{
		matrix3x3 frame;

		point->z = distance - (target_radius + radius);
		point->z = point->z < 0.0f ? 0.0f : point->z;
		frame.forward = *offset;
		vector3f_get_up_for_forward(&frame.forward, &frame.up);
		cross3f_staged(&frame.up, &frame.forward, &frame.left);
		direction_angles_in_frame(&frame, &direction, point);
	}
}

/* Chooses the melee target between a new candidate and the present one (or NONE), as far as they can be
   reached (biped_melee_target_is_reachable). If both can and are within 0.6 units, the one closer to the
   middle of the view wins, else the nearer one. NONE if neither can be reached. */
// @retail 0xe5bc0
long __stdcall biped_choose_melee_target(long unit_index, long object_index, long previous_index)
{
	long result = NONE;
	s_biped *unit = BIPED_GET(unit_index);
	bool flag = weapon_is_melee_weapon(unit_get_current_weapon(unit_index));

	if (previous_index == NONE)
	{
		vector3f measurement;

		biped_measure_melee_target(unit_index, object_index, &unit->aiming_direction, (point3f *)&measurement);
		if (biped_melee_target_is_reachable(&measurement, flag))
		{
			result = object_index;
		}
	}
	else
	{
		vector3f candidate;
		vector3f current;
		bool candidate_inside;
		bool current_inside;

		biped_measure_melee_target(unit_index, object_index, &unit->aiming_direction, (point3f *)&candidate);
		biped_measure_melee_target(unit_index, previous_index, &unit->aiming_direction, (point3f *)&current);
		candidate_inside = biped_melee_target_is_reachable(&candidate, flag);
		current_inside = biped_melee_target_is_reachable(&current, flag);
		if (candidate_inside && current_inside)
		{
			if (candidate.k < 0.6f && current.k < 0.6f)
			{
				real candidate_yaw = candidate.i >= 0.0f ? candidate.i : 0.0f - candidate.i;
				real current_yaw = current.i >= 0.0f ? current.i : 0.0f - current.i;

				if (candidate_yaw < current_yaw)
				{
					result = object_index;
				}
				else
				{
					result = previous_index;
				}
			}
			else if (candidate.k < current.k)
			{
				result = object_index;
			}
			else
			{
				result = previous_index;
			}
		}
		else if (candidate_inside)
		{
			result = object_index;
		}
		else if (current_inside)
		{
			result = previous_index;
		}
	}
	return result;
}
