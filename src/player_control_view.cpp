// @flags /O2 /Ob1 /arch:SSE /Gr
/* The control state of the local players (g_player_control_globals): which unit each one controls, where it
   looks and aims, how far it may look up and down, and the flags by which scripts see and block the players'
   actions. */

#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include <math.h>
#include <string.h>
#include "player_control_view.h"
#include "player_control_gamepad_input.h"
#include "local_players.h"
#include "gamepad_preferences.h"
#include "object_markers.h"
#include "unit_record.h"
#include "object_tag_definitions.h"
#include "unit_object_type.h"
#include "unit_eye_position.h"
#include "view_limits.h"
#include "unit_view_scaling.h"
#include "object_baked_lighting.h"
#include "vector_angle_and_perpendicular.h"
#include "fullscreen_passes.h"

#define k_view_pitch_limit 1.4922565f
#define k_pitch_limit_step 0.012271847f
#define k_minimum_zoomed_angle 0.031415928f
#define k_maximum_zoomed_angle 3.1101768f
#define k_view_right_angle 1.5707964f
#define k_inverse_right_angle 0.63661975f
#define k_minimum_vehicle_up_z 0.2f
#define k_camera_auto_level_rate 0.08f

enum { k_player_identifier_shift = 16 };

// Scripts see the actions recorded across all local players.
enum
{
	_script_interaction_bit = 0,
	_script_jump_bit = 1,
	_script_confirm_bit = 2,
	_script_cancel_bit = 3,
	_script_fire_bit = 4,
	_script_grenade_bit = 5,
	_script_melee_bit = 6,
	_script_switch_weapon_bit = 7,
	_script_switch_grenade_bit = 8,
	_script_zoom_bit = 9,
	_script_look_up_bit = 10,
	_script_look_down_bit = 11,
	_script_turn_left_bit = 12,
	_script_turn_right_bit = 13,
	_script_move_forward_bit = 14,
	_script_move_backward_bit = 15,
	_script_move_left_bit = 16,
	_script_move_right_bit = 17,
	_script_start_bit = 18,
	_script_back_bit = 19,
	_script_flashlight_bit = 20,
	_script_stick_up_bit = 23,
	_script_stick_down_bit = 24
};

// The player_index parameters in this file select local user slots in entries.
// A stored aim_target.player_index is a player handle and includes the slot's salt.
struct s_player_control_globals
{
	bool initialized;
	byte unknown01[3];
	dword recorded_actions;
	dword blocked_actions;
	dword input_restrictions;
	dword look_restrictions;
	s_player_control_action_state entries[k_local_player_limit];
};

CHECK_SIZE(s_player_control_globals, sizeof(s_player_control_globals_view));
CHECK_OFFSET(s_player_control_globals, entries, offsetof(s_player_control_globals_view, entries));

static inline s_player_control_globals *player_control_globals(void)
{
	return (s_player_control_globals *)g_player_control_globals;
}

// A stored aim target can outlive the player. Check the salt before using its slot again.
static inline s_player_datum *player_control_lookup_player(s_record_pool *pool, long datum_index)
{
	s_player_datum *result = 0;

	if (datum_index != NONE)
	{
		long index = datum_index & 0xffff;

		if (index < pool->high_water_index)
		{
			s_player_datum *datum = (s_player_datum *)(pool->data + pool->size * index);
			short salt = datum->identifier;

			if (salt != 0 && salt == (datum_index >> k_player_identifier_shift))
			{
				result = datum;
			}
		}
	}

	return result;
}

static inline void player_control_direction_to_angles(s_view_angles *angles, vector3f const *vector)
{
	angles->yaw = (real)atan2(vector->j, vector->i);
	angles->pitch = (real)atan2(vector->k, sqrt(vector->i * vector->i + vector->j * vector->j));
}

static __forceinline void player_control_entry_set_facing(s_player_control_action_state *entry, vector3f const *forward)
{
	player_control_direction_to_angles(&entry->facing, forward);
	if (entry->facing.yaw < 0.0f)
	{
		entry->facing.yaw += k_unit_full_turn;
	}
}

// Turns the view of a local player to a direction. The yaw is kept from 0 to a full turn.
// @retail 0x1874b0
void player_control_point_view(long player_index, vector3f const *forward)
{
	player_control_entry_set_facing(&player_control_globals()->entries[player_index], forward);
}

static inline s_player_control_action_state *player_control_local_state(long player_index)
{
	return &player_control_globals()->entries[player_index];
}

static inline void player_control_aim_reset(s_aim_target *aim)
{
	aim->primary_score = 0.0f;
	aim->secondary_score = 0.0f;
	aim->object_index = NONE;
	aim->marker_index = NONE;
	aim->player_index = NONE;
	aim->flags = 0;
}

static inline void player_control_target_reset(s_player_action_target *target)
{
	memset(target, 0, sizeof(target->reference));
	target->reference.index = NONE;
}

// Initialize the interaction and melee targets separately, keeping both clears.
static inline void player_control_target_new(s_player_action_target *target)
{
	memset(target, 0, sizeof(*target));
	player_control_target_reset(target);
	target->melee_target_index = NONE;
}

// Gives a local player another unit to control, or none. The control state starts anew: no targets and pitch
// limits of 85.5 degrees, with the view and the equipment choices taken from the unit.
// @retail 0x1872d0
void player_control_set_unit(long player_index, long unit_index)
{
	if (player_index != NONE)
	{
		s_player_control_action_state *entry = player_control_local_state(player_index);

		if (!player_control_globals()->initialized || entry->unit_index != unit_index)
		{
			memset(entry, 0, sizeof(*entry));
			entry->maximum_pitch = k_view_pitch_limit;
			entry->zoom_held_byte = 0;
			entry->is_crouch_held = 0;
			entry->can_recenter_pitch_byte = 0;
			entry->minimum_pitch = -k_view_pitch_limit;
			entry->signed_blocked_buttons = 0;
			entry->signed_blocked_until_release = 0;
			entry->unit_index = unit_index;
			entry->weapon_set_identifier = NONE;
			entry->main_hand_slot = NONE;
			entry->offhand_slot = NONE;
			entry->next_grenade_index = NONE;
			entry->desired_zoom_level = NONE;
			player_control_aim_reset(&entry->aim_target);
			player_control_target_new(&entry->interaction_targets);

			if (unit_index != NONE)
			{
				s_unit_record *unit = UNIT_RECORD_AT(unit_index);

				player_control_entry_set_facing(entry, &unit->facing_goal);
				// The selection version and both hand slots travel in one store.
				*(long *)&entry->weapon_set_identifier = unit->desired_weapon_set;
				entry->next_grenade_index = unit->next_grenade_index;
				entry->desired_zoom_level = unit->desired_zoom_level;
			}
		}
	}
}

/* The unit a player looks from, its seat, the camera definition it looks through and the point it looks from.
   In a seat the unit is the vehicle. */
struct s_player_control_camera
{
	long unit_index;
	short seat_index;
	byte unknown06[2];
	void *camera;
	point3f position;
};

#define PLAYER_CONTROL_UNIT_DEFINITION(index) ((s_unit_definition *)g_tag_instances[(index) & 0xffff].data)

// Finds what a local player looks from: its own unit's camera, or its seat's when it rides. The point is the
// eye of its unit, or the vehicle's center of mass for a driver's seat with that flag.
// @retail 0x1871e0
void player_control_get_camera(long player_index, s_player_control_camera *camera)
{
	camera->camera = NULL;
	camera->unit_index = player_control_local_state(player_index)->unit_index;
	camera->seat_index = NONE;

	if (camera->unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(camera->unit_index);

		unit_get_eye_position(camera->unit_index, &camera->position);
		if (unit->parent_seat_index != NONE)
		{
			s_unit_record *parent = UNIT_RECORD_AT(unit->parent_index);
			s_unit_seat_definition *seat = &((s_unit_seat_definition *)
				PLAYER_CONTROL_UNIT_DEFINITION(parent->definition_index)->unit.seats.address)[unit->parent_seat_index];

			camera->unit_index = unit->parent_index;
			camera->camera = &seat->camera_settings;
			camera->seat_index = unit->parent_seat_index;
			if (TEST_FIELD_BIT(seat->flags.uses_vehicle_center) && TEST_FIELD_BIT(seat->flags.can_steer))
			{
				object_get_center_of_mass(camera->unit_index, &camera->position);
			}
		}
		else
		{
			camera->camera = &PLAYER_CONTROL_UNIT_DEFINITION(unit->definition_index)->unit.camera_settings;
		}
	}
}

/* the field of view of a player's unit at its zoom level */
struct s_player_control_fov
{
	real base_angle;
	real effective_angle;
};

// Returns the field of view of a local player at its zoom level, in radians. A zoomed angle that is not
// between 1.8 and 178.2 degrees is ignored. Without a unit the result is the camera's default.
// @retail 0x187130
real player_control_zoomed_view_angle(long player_index)
{
	s_player_control_action_state *entry = player_control_local_state(player_index);
	s_player_control_fov view_angles;
	view_angles.effective_angle = g_camera_default_fov;

	if (entry->unit_index != NONE)
	{
		short zoom_level = entry->desired_zoom_level;
		s_unit_record *unit = UNIT_RECORD_AT(entry->unit_index);
		view_angles.base_angle = PLAYER_CONTROL_UNIT_DEFINITION(unit->definition_index)->unit.camera_view_angle;
		real magnification;

		view_angles.effective_angle = view_angles.base_angle;
		magnification = unit_zoom_level_scale(entry->unit_index, zoom_level);
		if (magnification != 1.0f)
		{
			real zoomed = view_angles.base_angle / magnification;

			if (zoomed > k_minimum_zoomed_angle && k_maximum_zoomed_angle > zoomed)
			{
				view_angles.effective_angle = zoomed;
			}
		}
	}
	return view_angles.effective_angle;
}

// Clears the script flags and the units of all local players, and marks the control state as set up.
// @retail 0x185b00
void player_control_reset_users(void)
{
	s_player_control_globals *globals = player_control_globals();

	globals->blocked_actions = 0;
	globals->recorded_actions = 0;
	globals->input_restrictions = 0;
	globals->look_restrictions = 0;
	for (long i = 0; i < k_local_player_limit; i++)
	{
		player_control_set_unit(i, NONE);
	}
	globals->initialized = true;
}

// Maps a stick position from -1 to 1 through a response curve of evenly spaced values, keeping its sign.
// @retail 0x185b30
real player_control_sample_response_curve(short count, real const *samples, real deflection)
{
	bool negative = deflection < 0.0f;
	long last = count - 1;
	real position = (real)(fabs(deflection) * last);

	if (0.0f > position)
	{
		position = 0.0f;
	}
	else if (position > (real)count - 1.0f)
	{
		position = (real)count - 1.0f;
	}

	short index = (short)position;
	index = (short)(index < 0 ? 0 : (index > last ? last : index));

	short next = (short)(index + 1 <= last ? index + 1 : last);
	real result = (samples[next] - samples[index]) * (position - index) + samples[index];

	if (negative)
	{
		result = 0.0f - result;
	}
	return result;
}

// Returns the higher of the two scores of a local player's aim target.
// @retail 0x187420
real player_control_get_aim_score(long player_index)
{
	s_player_control_globals *globals = player_control_globals();

	return globals->entries[player_index].aim_target.primary_score > globals->entries[player_index].aim_target.secondary_score ?
		globals->entries[player_index].aim_target.primary_score : globals->entries[player_index].aim_target.secondary_score;
}

// Returns the player a local player aims at, or -1 if there is none or that player has no unit any more.
// @retail 0x187450
long player_control_find_aimed_player(long player_index)
{
	s_player_control_action_state *entry = &player_control_globals()->entries[player_index];
	// The caller supplies a local slot. Keep the compiler from adding an empty-entry check.
	__assume(entry != NULL);
	long result = NONE;
	long target_player_index = entry->aim_target.player_index;

	if (target_player_index != NONE)
	{
		s_player_datum *player = player_control_lookup_player(g_player_records, target_player_index);
		if (player && player->unit_index != NONE)
		{
			result = target_player_index;
		}
	}
	return result;
}

// Returns the zoom level of a local player, or -1 when it is not zoomed or the index is -1.
// @retail 0x187a40
short player_control_current_magnification_index(long player_index)
{
	short result = NONE;

	if (player_index != NONE)
	{
		result = player_control_globals()->entries[player_index].desired_zoom_level;
	}
	return result;
}

// Makes the local players that aim at an object which is being deleted forget it.
// @retail 0x187a60
void player_control_on_object_deleted(long datum_index)
{
	for (long i = 0; i < k_local_player_limit; i++)
	{
		s_player_control_action_state *entry = &player_control_globals()->entries[i];

		if (entry->aim_target.object_index == datum_index)
		{
			entry->aim_target.primary_score = 0.0f;
			entry->aim_target.secondary_score = 0.0f;
			entry->aim_target.object_index = NONE;
			entry->aim_target.marker_index = NONE;
			entry->aim_target.player_index = NONE;
			entry->aim_target.flags = 0;
		}
	}
}

// Read the button states separately when updating the script locks.
struct s_menu_request_flags
{
	dword : 4;
	dword is_confirm_down : 1;
	dword is_cancel_down : 1;
	dword : 26;
};

struct s_primary_interaction_flags
{
	word : 2;
	word primary_pressed : 1;
	word : 13;
};

// Script filters use the prefix of s_player_input_sample up to, but excluding, the aim target.
struct s_player_input_sample_view
{
	real move_forward;
	real move_left;
	real main_fire_pressure;
	real offhand_fire_pressure;
	real yaw_delta;
	real pitch_delta;
	dword action_buttons;
	union
	{
		dword request_flags;
		s_menu_request_flags request_bits;
	};
	union
	{
		word interaction_flags;
		s_primary_interaction_flags interaction_bits;
	};
	byte unknown22[2];
	real uninverted_pitch;
};

CHECK_SIZE(s_player_input_sample_view, offsetof(s_player_input_sample, aim_target));
CHECK_OFFSET(s_player_input_sample_view, request_flags, offsetof(s_player_input_sample, request_flags));
CHECK_OFFSET(s_player_input_sample_view, interaction_flags, offsetof(s_player_input_sample, interaction_flags));

struct s_player_menu_buttons
{
	byte unknown00[_gamepad_action_start];
	byte start_frames_down;
	byte back_frames_down;
};

CHECK_OFFSET(s_player_menu_buttons, back_frames_down, _gamepad_action_back);

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// Records input in action_mask before applying script restrictions. Once suppression ends, each lock
// clears when its tested bit is off (interaction press, confirm down or cancel down). Scripts can
// reverse vertical input to force its sign and block turns in any of the four directions.
// @retail 0x187b30
void player_control_update_action_flags(s_player_input_sample_view *action, s_player_menu_buttons const *menu_buttons)
{
	// Remember each request before scripts can suppress it.
	if (action->interaction_flags & FLAG((long)_interaction_use_pressed_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_interaction_bit);
	}
	if (action->action_buttons & FLAG((long)_input_jump_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_jump_bit);
	}
	if (action->action_buttons & FLAG((long)_input_throw_grenade_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_grenade_bit);
	}
	if (action->action_buttons & FLAG((long)_input_light_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_flashlight_bit);
	}
	if (action->action_buttons & FLAG((long)_input_melee_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_melee_bit);
	}
	if (action->request_flags & FLAG((long)_input_confirm_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_confirm_bit);
	}
	if (action->request_flags & FLAG((long)_input_cancel_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_cancel_bit);
	}
	if (action->request_flags & FLAG((long)_input_zoom_press_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_zoom_bit);
	}
	if (action->request_flags & FLAG((long)_input_switch_weapon_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_switch_weapon_bit);
	}
	if (action->request_flags & FLAG((long)_input_switch_grenade_bit))
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_switch_grenade_bit);
	}
	if (action->main_fire_pressure > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_fire_bit);
	}
	if (menu_buttons->start_frames_down > 0)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_start_bit);
	}
	if (menu_buttons->back_frames_down > 0)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_back_bit);
	}

	// Record both the resulting look direction and the original vertical stick direction.
	if (action->pitch_delta > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_look_up_bit);
	}
	else if (action->pitch_delta < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_look_down_bit);
	}
	if (action->yaw_delta > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_turn_left_bit);
	}
	else if (action->yaw_delta < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_turn_right_bit);
	}
	if (action->move_forward > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_move_forward_bit);
	}
	else if (action->move_forward < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_move_backward_bit);
	}
	if (action->move_left > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_move_left_bit);
	}
	else if (action->move_left < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_move_right_bit);
	}
	if (action->uninverted_pitch > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_stick_up_bit);
	}
	else if (action->uninverted_pitch < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG((long)_script_stick_down_bit);
	}

	// Suppression forces a release but leaves the down bit alone. After suppression ends,
	// the lock tests the press bit, which the gamepad sample has not yet set.
	s_player_control_globals_view *globals = g_player_control_globals;
	if (TEST_FIELD_BIT(globals->suppression_flags.has_requested_interaction))
	{
		action->interaction_flags = (action->interaction_flags &
			~(FLAG((long)_interaction_use_held_bit) | FLAG((long)_interaction_use_pressed_bit))) |
			FLAG((long)_interaction_use_released_bit);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->input_lock_flags.has_requested_interaction))
	{
		SET_FLAG(globals->input_lock_mask, (long)_script_interaction_bit,
			TEST_FIELD_BIT(action->interaction_bits.primary_pressed));
		action->interaction_flags = (action->interaction_flags &
			~(FLAG((long)_interaction_use_held_bit) | FLAG((long)_interaction_use_pressed_bit))) |
			FLAG((long)_interaction_use_released_bit);
	}

	// Confirm and cancel stay locked until their buttons come up.
	if (TEST_FIELD_BIT(globals->suppression_flags.has_confirmed))
	{
		action->request_flags &= ~FLAG((long)_input_confirm_bit);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->input_lock_flags.has_confirmed))
	{
		SET_FLAG(globals->input_lock_mask, (long)_script_confirm_bit, TEST_FIELD_BIT(action->request_bits.is_confirm_down));
		action->request_flags &= ~FLAG((long)_input_confirm_bit);
	}

	if (TEST_FIELD_BIT(globals->suppression_flags.has_cancelled))
	{
		action->request_flags &= ~FLAG((long)_input_cancel_bit);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->input_lock_flags.has_cancelled))
	{
		SET_FLAG(globals->input_lock_mask, (long)_script_cancel_bit, TEST_FIELD_BIT(action->request_bits.is_cancel_down));
		action->request_flags &= ~FLAG((long)_input_cancel_bit);
	}

	// Force the pitch direction first, then discard turns in locked directions.
	s_player_control_flags actions = globals->action_flags;
	if (TEST_FIELD_BIT(actions.forces_upward_look))
	{
		action->pitch_delta = (real)fabs(action->pitch_delta);
	}
	else if (TEST_FIELD_BIT(actions.forces_downward_look))
	{
		action->pitch_delta = -(real)fabs(action->pitch_delta);
	}

	if (TEST_FIELD_BIT(globals->input_lock_flags.has_turned_left))
	{
		action->yaw_delta = action->yaw_delta > 0.0f ? 0.0f : action->yaw_delta;
	}
	if (TEST_FIELD_BIT(globals->input_lock_flags.has_turned_right))
	{
		action->yaw_delta = action->yaw_delta > 0.0f ? action->yaw_delta : 0.0f;
	}
	if (TEST_FIELD_BIT(globals->input_lock_flags.has_looked_up))
	{
		action->pitch_delta = action->pitch_delta > 0.0f ? 0.0f : action->pitch_delta;
	}
	if (TEST_FIELD_BIT(globals->input_lock_flags.has_looked_down))
	{
		action->pitch_delta = action->pitch_delta > 0.0f ? action->pitch_delta : 0.0f;
	}
}

// Shortest signed turn from the reference heading to the requested heading.
PRIVATE inline real control_turn_difference(real heading, real reference)
{
	real difference = heading - reference;
	if (difference >= g_angle_wrap_limit)
		difference -= g_angle_wrap_period;
	if (-g_angle_wrap_limit >= difference)
		difference += g_angle_wrap_period;
	return difference;
}

PRIVATE inline real control_pitch_pin(real pitch, real minimum, real maximum)
{
	return minimum > pitch ? minimum : (pitch > maximum ? maximum : pitch);
}

PRIVATE inline void player_control_angles_to_direction(vector3f *direction, real yaw, real pitch)
{
	direction->i = (real)(cos(yaw) * cos(pitch));
	direction->j = (real)(sin(yaw) * cos(pitch));
	direction->k = (real)sin(pitch);
}

PRIVATE inline void player_control_ease_pitch_limit(real target, real *limit)
{
	*limit += control_pitch_pin(target - *limit, -k_pitch_limit_step, k_pitch_limit_step);
}

// Limits yaw relative to the seat marker and moves each pitch limit by at most 1/512 turn per call.
// Motion pulls pitch toward a nonzero camera target, or toward level if the target is zero and
// recentering is enabled. The pull grows with speed and angular error.
// @retail 0x187510
void __stdcall player_control_apply_look_delta(long player_index, real yaw_delta, real pitch_delta)
{
	s_player_control_action_state *entry = player_control_local_state(player_index);
	real minimum = -k_view_pitch_limit;
	s_player_look_settings const *settings = (s_player_look_settings const *)g_globals_tag->player_control;
	real maximum = k_view_pitch_limit;
	s_player_control_camera camera;
	s_object_marker marker;
	player_control_get_camera(player_index, &camera);
	entry->facing.yaw += yaw_delta;

	// Measure yaw from the seat marker so the allowed arc turns with the vehicle.
	if (camera.seat_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(camera.unit_index);
		s_unit_seat_definition *seat = &((s_unit_seat_definition *)
			PLAYER_CONTROL_UNIT_DEFINITION(unit->definition_index)->unit.seats.address)[camera.seat_index];
		if (seat->minimum_yaw != 0.0f || seat->maximum_yaw != 0.0f)
		{
			object_find_markers(camera.unit_index, seat->marker_name, &marker, 1, false);
			s_view_angles angles;
			player_control_direction_to_angles(&angles, &marker.matrix.forward);
			real lower = seat->minimum_yaw + angles.yaw;
			real upper = seat->maximum_yaw + angles.yaw;
			real range = control_turn_difference(upper, lower);
			real to_upper = control_turn_difference(upper, entry->facing.yaw);
			real from_lower = control_turn_difference(entry->facing.yaw, lower);
			if (range < 0.0f)
				range += k_unit_full_turn;
			// The empty branch is written this way to match the original's code. Outside it, choose the nearer limit.
			if ((to_upper >= 0.0f && range > to_upper) ||
				(from_lower >= 0.0f && range > from_lower))
			{
			}
			else
			{
				if (fabs(from_lower) < fabs(to_upper))
					entry->facing.yaw = lower;
				else
					entry->facing.yaw = upper;
			}
		}
	}

	// Keep the heading within one turn before measuring the slope.
	while (entry->facing.yaw < 0.0f)
		entry->facing.yaw += k_unit_full_turn;
	while (entry->facing.yaw > k_unit_full_turn)
		entry->facing.yaw -= k_unit_full_turn;

	// A camera can supply tighter pitch limits and a resting angle.
	if (camera.camera)
	{
		s_unit_definition_camera *definition = (s_unit_definition_camera *)camera.camera;
		s_unit_record *unit = UNIT_RECORD_AT(camera.unit_index);
		real target = definition->pitch_auto_level;
		if (definition->vertical_aim_bounds.hi != 0.0f || definition->vertical_aim_bounds.lo != 0.0f)
		{
			minimum = definition->vertical_aim_bounds.lo;
			maximum = definition->vertical_aim_bounds.hi;
			// Tilt both limits and the resting pitch with the vehicle along the view heading.
			// Ignore the tilt when the vehicle is nearly sideways or overturned.
			if (camera.seat_index != NONE && unit->up.k > k_minimum_vehicle_up_z)
			{
				vector3f direction;
				player_control_angles_to_direction(&direction, entry->facing.yaw, 0.0f);
				real angle = k_view_right_angle - vector3f_angle_between(&direction, &unit->up);
				minimum -= angle;
				maximum -= angle;
				target -= angle;
			}
			minimum = control_pitch_pin(minimum, -k_view_pitch_limit, k_view_pitch_limit);
			maximum = control_pitch_pin(maximum, -k_view_pitch_limit, k_view_pitch_limit);
		}

		// Scale the pull by one tick's travel at the current speed and by pitch error in right angles.
		if (target != 0.0f || entry->can_recenter_pitch_byte)
		{
			real pitch_error = (real)fabs(entry->facing.pitch - target) * k_inverse_right_angle;
			real distance = magnitude3d(&unit->linear_velocity) * g_game_time_globals->seconds_per_tick;
			if (target != 0.0f)
			{
				real rate = distance * pitch_error * k_camera_auto_level_rate;
				entry->facing.pitch += control_pitch_pin(target - entry->facing.pitch, -rate, rate);
			}
			else
			{
				real rate = settings->pitch_recenter_rate * distance * pitch_error;
				entry->facing.pitch += control_pitch_pin(target - entry->facing.pitch, -rate, rate);
			}
		}
	}

	// Ease into new limits before adding the player's pitch input.
	player_control_ease_pitch_limit(minimum, &entry->minimum_pitch);
	player_control_ease_pitch_limit(maximum, &entry->maximum_pitch);
	entry->facing.pitch += pitch_delta;
	entry->facing.pitch = entry->minimum_pitch > entry->facing.pitch ? entry->minimum_pitch :
		(entry->facing.pitch > entry->maximum_pitch ? entry->maximum_pitch : entry->facing.pitch);
}
