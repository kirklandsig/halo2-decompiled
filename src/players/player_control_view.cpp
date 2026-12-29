// @flags /O2 /Ob1 /arch:SSE /Gr
/* The control state of the local players (g_player_control_globals), including their units, cameras,
   aim, zoom, stick response and the flags by which scripts see and block their actions.
   Yaw turns the view left or right. Pitch tilts it up or down.
   Start at player_control_apply_look_delta, at the end, for how the game turns and limits the view.
   player_control_update_action_flags, before it, records input for scripts and applies their restrictions. */

#include "data_array.h"
#include "angles.h"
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
#include "vector_magnitudes.h"
#include "main_messages.h"

#define k_view_pitch_limit 1.4922565f
#define k_pitch_limit_step 0.012271847f
#define k_minimum_zoomed_angle 0.03141593f
#define k_maximum_zoomed_angle 3.1101768f
#define k_inverse_right_angle 0.63661975f
#define k_minimum_vehicle_up_z 0.2f
#define k_camera_auto_level_rate 0.08f

// The user_index parameters in this file select local user slots in entries.
// aim_target.player_index is a player handle. Its salt distinguishes successive uses of a slot until it wraps.
// s_player_control_globals_view shows only the view and zoom fields of an entry.
CHECK_SIZE(s_player_control_action_state, sizeof(s_player_control_view));

// Returns the full action state stored in the local user's view entry.
static inline s_player_control_action_state *player_control_local_state(long user_index)
{
	return (s_player_control_action_state *)&g_player_control_globals->entries[user_index];
}

// Returns the player record for this handle, or NULL if the handle is no longer valid.
// A stored aim target can outlive the player. Check the salt before using its slot again.
static inline s_player_datum *player_control_lookup_player(s_record_pool *pool, long datum_index)
{
	s_player_datum *result = 0;

	if (datum_index != NONE)
	{
		long index = datum_index & k_record_pool_index_mask;

		if (index < pool->high_water_index)
		{
			s_player_datum *datum = (s_player_datum *)(pool->data + pool->size * index);
			short salt = datum->identifier;

			if (salt != 0 && salt == (datum_index >> k_record_pool_salt_shift))
			{
				result = datum;
			}
		}
	}

	return result;
}

// Converts a direction to yaw and pitch in radians.
static inline void player_control_direction_to_angles(s_view_angles *angles, vector3f const *vector)
{
	angles->yaw = (real)atan2(vector->j, vector->i);
	angles->pitch = (real)atan2(vector->k, sqrt(vector->i * vector->i + vector->j * vector->j));
}

// Sets the view direction with yaw measured from zero to one full turn.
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
void player_control_point_view(long user_index, vector3f const *forward)
{
	player_control_entry_set_facing(player_control_local_state(user_index), forward);
}

// Clears both aim scores and all references to the target.
static inline void player_control_aim_reset(s_aim_target *aim)
{
	aim->primary_score = 0.0f;
	aim->secondary_score = 0.0f;
	aim->object_index = NONE;
	aim->marker_index = NONE;
	aim->player_index = NONE;
	aim->flags = 0;
}

// Clears the interaction alone. The melee target follows it in the same record.
static inline void player_control_target_reset(s_player_action_target *target)
{
	memset(&target->reference, 0, sizeof(target->reference));
	target->reference.index = NONE;
}

// Sets both targets to NONE. Keep the separate clears of the record and the interaction.
static inline void player_control_target_new(s_player_action_target *target)
{
	memset(target, 0, sizeof(*target));
	player_control_target_reset(target);
	target->melee_target_index = NONE;
}

// Assigns a unit or NONE to a local player. Skips a NONE user and, after initialization,
// an unchanged assignment. A new assignment clears the targets and sets the pitch limits
// to 85.5 degrees up and down. If there is a unit, it supplies the view and equipment choices.
// @retail 0x1872d0
void player_control_set_unit(long user_index, long unit_index)
{
	if (user_index != NONE)
	{
		s_player_control_action_state *entry = player_control_local_state(user_index);

		if (!g_player_control_globals->initialized || entry->unit_index != unit_index)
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
				// One store takes the selection version and both hand slots, the bits of an s_unit_weapon_set.
				// It stays a cast because a union in the record changes the code of player_control_build_action.
				*(long *)&entry->weapon_set_identifier = unit->desired_weapon_set;
				entry->next_grenade_index = unit->next_grenade_index;
				entry->desired_zoom_level = unit->desired_zoom_level;
			}
		}
	}
}

// Gives the unit definition at a tag index. A tag keeps its data and the addresses of its blocks without a type,
// so the code here casts them, as it does with player_control_bytes in the globals tag.
#define PLAYER_CONTROL_UNIT_DEFINITION(index) ((s_unit_definition *)g_tag_instances[(index) & k_tag_index_mask].bytes)

// Finds the local player's camera and eye position. A rider uses the seat's camera.
// A third-person steering seat uses the root body's center of mass or the parent unit's position.
// Without a unit, both indices are NONE, the camera is NULL and the position is untouched.
// @retail 0x1871e0
void player_control_get_camera(long user_index, s_player_control_camera *camera)
{
	camera->camera = NULL;
	camera->unit_index = player_control_local_state(user_index)->unit_index;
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
			if (TEST_FIELD_BIT(seat->flags.uses_third_person_camera) && TEST_FIELD_BIT(seat->flags.can_steer))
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

/* Field of view in radians, unzoomed and at the requested zoom. */
struct s_player_control_fov
{
	real base_angle;
	real effective_angle;
};

// Returns the local player's field of view in radians at the requested zoom level.
// A zoomed angle must lie strictly between 1.8 and 178.2 degrees. Otherwise the unit's
// base angle applies. Without a unit the result is the camera's default.
// @retail 0x187130
real player_control_zoomed_view_angle(long user_index)
{
	s_player_control_action_state *entry = player_control_local_state(user_index);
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
	s_player_control_globals_view *globals = g_player_control_globals;

	globals->suppression_mask = 0;
	globals->action_mask = 0;
	globals->input_lock_mask = 0;
	globals->look_restrictions = 0;
	for (long i = 0; i < k_local_player_limit; i++)
	{
		player_control_set_unit(i, NONE);
	}
	globals->initialized = true;
}

// Maps stick deflection from -1 to 1 through a response curve, negating the result for negative input.
// Supply at least one sample, evenly spaced from center to full deflection.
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
real player_control_get_aim_score(long user_index)
{
	// Each score looks the entry up again to match the original's code.
	return player_control_local_state(user_index)->aim_target.primary_score >
			player_control_local_state(user_index)->aim_target.secondary_score ?
		player_control_local_state(user_index)->aim_target.primary_score :
		player_control_local_state(user_index)->aim_target.secondary_score;
}

// Returns the handle of the player the local player aims at.
// Returns NONE if there is no target, the handle fails lookup or the player has no unit.
// @retail 0x187450
long player_control_find_aimed_player(long user_index)
{
	s_player_control_action_state *entry = player_control_local_state(user_index);
	// The caller supplies a local slot. Keep the compiler from adding a null pointer check.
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

// Returns the requested zoom level of a local player, or -1 for no zoom request or an index of -1.
// @retail 0x187a40
short player_control_requested_magnification_index(long user_index)
{
	short result = NONE;

	if (user_index != NONE)
	{
		result = player_control_local_state(user_index)->desired_zoom_level;
	}
	return result;
}

// Makes the local players that aim at an object which is being deleted forget it.
// @retail 0x187a60
void player_control_on_object_deleted(long object_index)
{
	for (long i = 0; i < k_local_player_limit; i++)
	{
		s_player_control_action_state *entry = player_control_local_state(i);

		if (entry->aim_target.object_index == object_index)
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

// Script locks test whether Confirm and Cancel are down and whether Use was pressed.
struct s_menu_request_flags
{
	dword : 4;
	dword is_confirm_down : 1;
	dword is_cancel_down : 1;
	dword : 26;
};

struct s_use_interaction_flags
{
	word : 2;
	word use_pressed : 1;
	word : 13;
};

// The input that scripts can watch and restrict: s_player_input_sample up to, but excluding, the aim target.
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
		s_use_interaction_flags interaction_bits;
	};
	byte pad_22[2];
	real uninverted_pitch;
};

CHECK_SIZE(s_player_input_sample_view, offsetof(s_player_input_sample, aim_target));
CHECK_OFFSET(s_player_input_sample_view, request_flags, offsetof(s_player_input_sample, request_flags));
CHECK_OFFSET(s_player_input_sample_view, interaction_flags, offsetof(s_player_input_sample, interaction_flags));

// The part of s_player_control_gamepad_state with the frame counts of the Start and Back buttons.
struct s_player_menu_buttons
{
	byte button_frame_counts_before_start[_gamepad_action_start];
	byte start_frames_down;
	byte back_frames_down;
};

CHECK_OFFSET(s_player_menu_buttons, back_frames_down, _gamepad_action_back);

#define FLAG(bit) (1 << (bit))

// Records input in action_mask for scripts, then suppresses buttons and restricts turns as directed.
// A lock is a bit in input_lock_mask, shared by all local players. After suppression ends, a button lock
// still filters the sample. It leaves the recorded requests and the Use down bit intact.
// A direction lock discards turns in one direction.
// After suppression, the shared Use lock clears when the press bit is off. Confirm and Cancel
// unlock when their buttons are up. All four direction locks stay in place.
// @retail 0x187b30
void player_control_update_action_flags(s_player_input_sample_view *action, s_player_menu_buttons const *menu_buttons)
{
	// Record requests before suppression. The simulation tick detects gamepad Use presses later.
	// The press bit is always clear here for gamepad input, so scripts miss those presses.
	if (action->interaction_flags & FLAG((long)_interaction_use_pressed_bit))
	{
		g_player_control_globals->action_flags.has_requested_interaction = true;
	}
	if (action->action_buttons & FLAG((long)_input_jump_bit))
	{
		g_player_control_globals->action_flags.has_requested_jump = true;
	}
	if (action->action_buttons & FLAG((long)_input_throw_grenade_bit))
	{
		g_player_control_globals->action_flags.has_requested_grenade = true;
	}
	if (action->action_buttons & FLAG((long)_input_light_bit))
	{
		g_player_control_globals->action_flags.has_requested_flashlight = true;
	}
	if (action->action_buttons & FLAG((long)_input_melee_bit))
	{
		g_player_control_globals->action_flags.has_requested_melee = true;
	}
	if (action->request_flags & FLAG((long)_input_confirm_bit))
	{
		g_player_control_globals->action_flags.has_confirmed = true;
	}
	if (action->request_flags & FLAG((long)_input_cancel_bit))
	{
		g_player_control_globals->action_flags.has_cancelled = true;
	}
	if (action->request_flags & FLAG((long)_input_zoom_press_bit))
	{
		g_player_control_globals->action_flags.has_requested_zoom = true;
	}
	if (action->request_flags & FLAG((long)_input_switch_weapon_bit))
	{
		g_player_control_globals->action_flags.has_requested_weapon_switch = true;
	}
	if (action->request_flags & FLAG((long)_input_switch_grenade_bit))
	{
		g_player_control_globals->action_flags.has_requested_grenade_switch = true;
	}
	// Scripts count any positive pressure on the main trigger as firing.
	if (action->main_fire_pressure > 0.0f)
	{
		g_player_control_globals->action_flags.has_trigger_input = true;
	}
	if (menu_buttons->start_frames_down > 0)
	{
		g_player_control_globals->action_flags.has_pressed_start = true;
	}
	if (menu_buttons->back_frames_down > 0)
	{
		g_player_control_globals->action_flags.has_pressed_back = true;
	}

	// Record turns and movement, including vertical stick direction before look inversion.
	if (action->pitch_delta > 0.0f)
	{
		g_player_control_globals->action_flags.has_looked_up = true;
	}
	else if (action->pitch_delta < 0.0f)
	{
		g_player_control_globals->action_flags.has_looked_down = true;
	}
	if (action->yaw_delta > 0.0f)
	{
		g_player_control_globals->action_flags.has_turned_left = true;
	}
	else if (action->yaw_delta < 0.0f)
	{
		g_player_control_globals->action_flags.has_turned_right = true;
	}
	if (action->move_forward > 0.0f)
	{
		g_player_control_globals->action_flags.has_moved_forward = true;
	}
	else if (action->move_forward < 0.0f)
	{
		g_player_control_globals->action_flags.has_moved_backward = true;
	}
	if (action->move_left > 0.0f)
	{
		g_player_control_globals->action_flags.has_moved_left = true;
	}
	else if (action->move_left < 0.0f)
	{
		g_player_control_globals->action_flags.has_moved_right = true;
	}
	if (action->uninverted_pitch > 0.0f)
	{
		g_player_control_globals->action_flags.was_stick_pushed_up = true;
	}
	else if (action->uninverted_pitch < 0.0f)
	{
		g_player_control_globals->action_flags.was_stick_pushed_down = true;
	}

	// The first gamepad sample after suppression clears the Use lock but still gets a release.
	// The simulation tick recomputes press and release from the untouched down bit.
	s_player_control_globals_view *globals = g_player_control_globals;
	if (TEST_FIELD_BIT(globals->suppression_flags.has_requested_interaction))
	{
		action->interaction_flags = (action->interaction_flags &
			~(FLAG((long)_interaction_use_held_bit) | FLAG((long)_interaction_use_pressed_bit))) |
			FLAG((long)_interaction_use_released_bit);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->input_lock_flags.has_requested_interaction))
	{
		if (TEST_FIELD_BIT(action->interaction_bits.use_pressed))
			globals->input_lock_flags.has_requested_interaction = true;
		else
			globals->input_lock_flags.has_requested_interaction = false;
		action->interaction_flags = (action->interaction_flags &
			~(FLAG((long)_interaction_use_held_bit) | FLAG((long)_interaction_use_pressed_bit))) |
			FLAG((long)_interaction_use_released_bit);
	}

	// After suppression, any local player's button-up sample clears the shared lock.
	if (TEST_FIELD_BIT(globals->suppression_flags.has_confirmed))
	{
		action->request_flags &= ~FLAG((long)_input_confirm_bit);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->input_lock_flags.has_confirmed))
	{
		if (TEST_FIELD_BIT(action->request_bits.is_confirm_down))
			globals->input_lock_flags.has_confirmed = true;
		else
			globals->input_lock_flags.has_confirmed = false;
		action->request_flags &= ~FLAG((long)_input_confirm_bit);
	}

	if (TEST_FIELD_BIT(globals->suppression_flags.has_cancelled))
	{
		action->request_flags &= ~FLAG((long)_input_cancel_bit);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->input_lock_flags.has_cancelled))
	{
		if (TEST_FIELD_BIT(action->request_bits.is_cancel_down))
			globals->input_lock_flags.has_cancelled = true;
		else
			globals->input_lock_flags.has_cancelled = false;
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

// Returns the signed turn from the reference heading to the requested heading.
// Adjusts the difference by at most one full turn.
PRIVATE inline real control_turn_difference(real heading, real reference)
{
	real difference = heading - reference;
	if (difference >= g_angle_wrap_limit)
		difference -= g_angle_wrap_period;
	if (-g_angle_wrap_limit >= difference)
		difference += g_angle_wrap_period;
	return difference;
}

// Limits a pitch, or a step of one, to the range from minimum to maximum.
PRIVATE inline real control_pitch_pin(real pitch, real minimum, real maximum)
{
	return minimum > pitch ? minimum : (pitch > maximum ? maximum : pitch);
}

// Writes the unit vector pointing along the view.
PRIVATE inline void player_control_angles_to_direction(vector3f *direction, real yaw, real pitch)
{
	direction->i = (real)(cos(yaw) * cos(pitch));
	direction->j = (real)(sin(yaw) * cos(pitch));
	direction->k = (real)sin(pitch);
}

// Moves a pitch limit toward its target by at most one step.
PRIVATE inline void player_control_ease_pitch_limit(real target, real *limit)
{
	*limit += control_pitch_pin(target - *limit, -k_pitch_limit_step, k_pitch_limit_step);
}

// Turns the view by the given angles in radians. Seat yaw limits follow the seat marker,
// a named position and orientation on the vehicle. Pitch limits move at most 1/512 turn per call.
// Motion pulls pitch toward the tilt-adjusted resting angle, or toward zero only if recentering is enabled.
// The pull increases with speed and the size of the pitch error.
// @retail 0x187510
void __stdcall player_control_apply_look_delta(long user_index, real yaw_delta, real pitch_delta)
{
	s_player_control_action_state *entry = player_control_local_state(user_index);
	real minimum = -k_view_pitch_limit;
	s_player_look_settings const *settings = (s_player_look_settings const *)g_globals_tag->player_control_bytes;
	real maximum = k_view_pitch_limit;
	s_player_control_camera camera;
	s_object_marker marker;
	player_control_get_camera(user_index, &camera);
	entry->facing.yaw += yaw_delta;

	// Measure yaw from the seat marker or the vehicle's first node so the allowed arc turns with the vehicle.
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
		s_unit_definition_camera *definition = camera.camera;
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
				real angle = k_half_pi - vector3f_angle_between(&direction, &unit->up);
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

// Returns the first local player's general vertical look inversion setting, or false without a controller.
// It ignores the separate flight setting.
// @retail 0x187ec0
bool player_control_is_look_inverted(void)
{
	bool result = false;
	long local_player_index = local_player_first_index();

	if (local_player_index != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[local_player_index];
		// Keep the index addressable and copy the whole settings record for the original compiler.
		long const &player_index_ref = player_index;
		long controller_index = PLAYER_DATUM_AT(player_index_ref)->controller_index;
		if (controller_index != NONE)
		{
			// g_input_gamepad_globals is declared as bytes and holds an s_player_gamepad_storage.
			s_gamepad_preferences preferences;
			preferences = ((s_player_gamepad_storage *)g_input_gamepad_globals)->preferences[controller_index];
			result = preferences.is_look_inverted;
		}
	}
	return result;
}

// Returns the first local player's look pitch in radians, positive above horizontal.
// Returns zero without a player or unit.
// @retail 0x187f30
real player_control_get_look_pitch(void)
{
	real result = 0.0f;
	long local_player_index = local_player_first_index();

	if (local_player_index != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[local_player_index];
		// Keep the test and the three vector components as references for the original compiler.
		bool const &has_player = player_index != NONE;
		if (has_player)
		{
			long unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
			if (unit_index != NONE)
			{
				vector3f look_vector = UNIT_RECORD_AT(unit_index)->look_vector;
				real const &i = look_vector.i;
				real const &j = look_vector.j;
				real const &k = look_vector.k;
				result = (real)atan2(k, sqrt(i * i + j * j));
			}
		}
	}
	return result;
}
