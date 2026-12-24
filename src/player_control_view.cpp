// @flags /O2 /Ob1 /arch:SSE /Gr
/* The control state of the local players (g_player_control_globals): which unit each one controls, where it
   looks and aims, how far it may look up and down, and the flags by which scripts see and block the players'
   actions. */

#include "base_definitions.h"
#include "globals.h"
#include <math.h>
#include <string.h>

#define k_maximum_local_players 4

struct yaw_pitch2f
{
	real yaw;
	real pitch;
};

/* what a local player aims at (0x24 bytes at +0x44 of an entry), with the scores of the choice */
struct s_player_control_aim
{
	long object_index;
	long marker_index;
	long player_index;
	byte unknown50[0xc];
	short flags;
	byte unknown5e[2];
	real primary_score;
	real secondary_score;
};

/* the interaction target of a local player */
struct s_player_control_target
{
	long a;
	long b;
	long c;
};

/* the control state of one local player (0x94 bytes) */
struct s_player_control_entry
{
	long unit_index;
	byte unknown04[8];
	short blocked_buttons;
	short blocked_until_release;
	yaw_pitch2f facing;
	byte unknown18[0x10];
	short weapon_set_identifier;
	char main_hand_slot;
	char offhand_slot;
	short next_grenade_index;
	short desired_zoom_level;
	byte can_recenter_pitch;
	byte unknown31[0x13];
	s_player_control_aim aim;
	byte unknown68[4];
	s_player_control_target target;
	byte unknown78[8];
	real minimum_pitch;
	real maximum_pitch;
	byte is_crouch_held;
	byte is_zoom_held;
	byte unknown8a[0xa];
};

struct s_player_control_globals
{
	bool initialized;
	byte unknown01[3];
	dword recorded_actions;
	dword blocked_actions;
	dword input_restrictions;
	dword look_restrictions;
	s_player_control_entry entries[k_maximum_local_players];
};

struct s_player_control_globals_view;
extern s_player_control_globals_view *g_player_control_globals;

struct s_player_datum
{
	short salt;
	byte unknown02[0x2a];
	long unit_index;
};

struct s_control_object
{
	byte unknown00[0x150];
	vector3f forward;
	byte unknown15c[0x214 - 0x15c];
	byte desired_weapons[4];
	byte unknown218[0x23d - 0x218];
	char next_grenade_index;
	byte unknown23e[3];
	char desired_zoom_level;
};

struct s_object_header
{
	byte unknown00[8];
	s_control_object *object;
};

static inline s_player_control_globals *player_control_globals(void)
{
	return (s_player_control_globals *)g_player_control_globals;
}

/* the record a handle stands for, or NULL if the slot is empty or holds another record by now */
static inline byte *record_pool_lookup_checked(s_record_pool *data, long datum_index)
{
	byte *result = 0;

	if (datum_index != NONE)
	{
		long index = datum_index & 0xffff;

		if (index < data->high_water_index)
		{
			byte *datum = data->data + data->size * index;
			short salt = *(short *)datum;

			if (salt != 0 && salt == (datum_index >> 16))
			{
				result = datum;
			}
		}
	}

	return result;
}

static inline void player_control_direction_to_angles(yaw_pitch2f *angles, vector3f const *vector)
{
	angles->yaw = (real)atan2(vector->j, vector->i);
	angles->pitch = (real)atan2(vector->k, sqrt(vector->i * vector->i + vector->j * vector->j));
}

static __forceinline void player_control_entry_set_facing(s_player_control_entry *entry, vector3f const *forward)
{
	player_control_direction_to_angles(&entry->facing, forward);
	if (entry->facing.yaw < 0.0f)
	{
		entry->facing.yaw += 6.2831855f;
	}
}

// Turns the view of a local player to a direction. The yaw is kept from 0 to a full turn.
// @retail 0x1874b0
void player_control_point_view(long player_index, vector3f const *forward)
{
	player_control_entry_set_facing(&player_control_globals()->entries[player_index], forward);
}

static inline s_player_control_entry *player_control_local_state(long player_index)
{
	return &player_control_globals()->entries[player_index];
}

static inline void player_control_aim_reset(s_player_control_aim *aim)
{
	aim->primary_score = 0.0f;
	aim->secondary_score = 0.0f;
	aim->object_index = NONE;
	aim->marker_index = NONE;
	aim->player_index = NONE;
	aim->flags = 0;
}

static inline void player_control_target_reset(s_player_control_target *target)
{
	memset(target, 0, 8);
	target->b = NONE;
}

static inline void player_control_target_new(s_player_control_target *target)
{
	memset(target, 0, sizeof(*target));
	player_control_target_reset(target);
	target->c = NONE;
}

// Gives a local player another unit to control, or none. The control state starts anew: no targets and pitch
// limits of 85.5 degrees, with the view and the equipment choices taken from the unit.
// @retail 0x1872d0
void player_control_set_unit(long player_index, long unit_index)
{
	if (player_index != NONE)
	{
		s_player_control_entry *entry = player_control_local_state(player_index);

		if (!player_control_globals()->initialized || entry->unit_index != unit_index)
		{
			memset(entry, 0, sizeof(*entry));
			entry->maximum_pitch = 1.4922565f;
			entry->is_zoom_held = 0;
			entry->is_crouch_held = 0;
			entry->can_recenter_pitch = 0;
			entry->minimum_pitch = -1.4922565f;
			entry->blocked_buttons = 0;
			entry->blocked_until_release = 0;
			entry->unit_index = unit_index;
			entry->weapon_set_identifier = NONE;
			entry->main_hand_slot = NONE;
			entry->offhand_slot = NONE;
			entry->next_grenade_index = NONE;
			entry->desired_zoom_level = NONE;
			player_control_aim_reset(&entry->aim);
			player_control_target_new(&entry->target);

			if (unit_index != NONE)
			{
				s_control_object *object = ((s_object_header *)g_object_headers->data)[unit_index & 0xffff].object;

				player_control_entry_set_facing(entry, &object->forward);
				*(long *)&entry->weapon_set_identifier = *(long *)object->desired_weapons;
				entry->next_grenade_index = object->next_grenade_index;
				entry->desired_zoom_level = object->desired_zoom_level;
			}
		}
	}
}

/* a unit's seat in its tag (0xb0 bytes) */
struct s_player_control_seat
{
	dword : 2;
	dword is_driver : 1;
	dword : 1;
	dword uses_vehicle_center : 1;
	dword : 27;
	byte unknown04[0x60 - 4];
	byte camera[0xb0 - 0x60];
};

/* a unit's tag */
struct s_player_control_unit_definition
{
	byte unknown00[0xd4];
	byte camera[0x1c8 - 0xd4];
	long seat_count;
	s_player_control_seat *seats;
};

struct s_player_control_unit
{
	long definition_index;
	byte unknown04[0x14 - 4];
	long parent_index;
	byte unknown18[0x1fc - 0x18];
	short seat_index;
};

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

#define PLAYER_CONTROL_UNIT(index) ((s_player_control_unit *)((s_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define PLAYER_CONTROL_UNIT_DEFINITION(index) ((s_player_control_unit_definition *)g_tag_instances[(index) & 0xffff].data)

void unit_get_eye_position(long unit_index, point3f *position);
point3f *object_get_center_of_mass(long object_index, point3f *result);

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
		s_player_control_unit *unit = PLAYER_CONTROL_UNIT(camera->unit_index);

		unit_get_eye_position(camera->unit_index, &camera->position);
		if (unit->seat_index != NONE)
		{
			s_player_control_unit *parent = PLAYER_CONTROL_UNIT(unit->parent_index);
			s_player_control_seat *seat = &PLAYER_CONTROL_UNIT_DEFINITION(parent->definition_index)->seats[unit->seat_index];

			camera->unit_index = unit->parent_index;
			camera->camera = seat->camera;
			camera->seat_index = unit->seat_index;
			if (TEST_FIELD_BIT(seat->uses_vehicle_center) && TEST_FIELD_BIT(seat->is_driver))
			{
				object_get_center_of_mass(camera->unit_index, &camera->position);
			}
		}
		else
		{
			camera->camera = PLAYER_CONTROL_UNIT_DEFINITION(unit->definition_index)->camera;
		}
	}
}

/* a unit's tag, as the field of view reads it */
struct s_player_control_fov_definition
{
	byte unknown00[0xcc];
	real field_of_view;
};

extern real g_camera_default_fov;
real unit_zoom_level_scale(long unit_index, short field_240);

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
	s_player_control_entry *entry = player_control_local_state(player_index);
	s_player_control_fov view_angles;
	view_angles.effective_angle = g_camera_default_fov;

	if (entry->unit_index != NONE)
	{
		short field_240 = entry->desired_zoom_level;
		s_player_control_unit *unit = PLAYER_CONTROL_UNIT(entry->unit_index);
		view_angles.base_angle = ((s_player_control_fov_definition *)g_tag_instances[unit->definition_index & 0xffff].data)->field_of_view;
		real magnification;

		view_angles.effective_angle = view_angles.base_angle;
		magnification = unit_zoom_level_scale(entry->unit_index, field_240);
		if (magnification != 1.0f)
		{
			real zoomed = view_angles.base_angle / magnification;

			if (zoomed > 0.031415928f && 3.1101768f > zoomed)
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
	for (long i = 0; i < k_maximum_local_players; i++)
	{
		player_control_set_unit(i, NONE);
	}
	globals->initialized = true;
}

// Maps a stick position from -1 to 1 through a response curve of evenly spaced values, keeping its sign.
// @retail 0x185b30
real player_control_sample_response_curve(short count, real const *values, real t)
{
	bool negative = t < 0.0f;
	long last = count - 1;
	real position = (real)(fabs(t) * last);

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
	real result = (values[next] - values[index]) * (position - index) + values[index];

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

	return globals->entries[player_index].aim.primary_score > globals->entries[player_index].aim.secondary_score ? globals->entries[player_index].aim.primary_score : globals->entries[player_index].aim.secondary_score;
}

// Returns the player a local player aims at, or -1 if there is none or that player has no unit any more.
// @retail 0x187450
long player_control_find_aimed_player(long player_index)
{
	s_player_control_entry *entry = &player_control_globals()->entries[player_index];
	__assume(entry != NULL);
	long result = NONE;
	long datum_index = entry->aim.player_index;

	if (datum_index != NONE)
	{
		s_player_datum *player = (s_player_datum *)record_pool_lookup_checked(g_player_records, datum_index);
		if (player && player->unit_index != NONE)
		{
			result = datum_index;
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
	for (long i = 0; i < k_maximum_local_players; i++)
	{
		s_player_control_entry *entry = &player_control_globals()->entries[i];

		if (entry->aim.object_index == datum_index)
		{
			entry->aim.primary_score = 0.0f;
			entry->aim.secondary_score = 0.0f;
			entry->aim.object_index = NONE;
			entry->aim.marker_index = NONE;
			entry->aim.player_index = NONE;
			entry->aim.flags = 0;
		}
	}
}

/* the bits of request_flags */
struct s_player_action_flags1c
{
	dword bit0 : 1;
	dword bit1 : 1;
	dword bit2 : 1;
	dword bit3 : 1;
	dword is_confirm_down : 1;
	dword is_cancel_down : 1;
	dword unknown : 26;
};

/* the bits of interaction_flags */
struct s_player_action_flags20
{
	word bit0 : 1;
	word bit1 : 1;
	word primary_pressed : 1;
	word bit3 : 1;
	word unknown : 12;
};

/* The input of a local player for a frame, as player_control_read_gamepad fills it. Here pitch is the turn to
   the left or right, yaw the turn up or down, and zoom the vertical look stick without the player's inversion
   setting. */
struct s_player_action
{
	real throttle_i;
	real throttle_j;
	real trigger;
	byte unknown0c[4];
	real pitch;
	real yaw;
	dword unit_commands;
	union
	{
		dword request_flags;
		s_player_action_flags1c request_bits;
	};
	union
	{
		word interaction_flags;
		s_player_action_flags20 interaction_bits;
	};
	byte unknown22[2];
	real zoom;
};

/* the frames the start (left) and back (right) buttons have been down */
struct s_player_action_triggers
{
	byte unknown00[8];
	byte left;
	byte right;
};

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// Records input in action_mask before applying script restrictions. Once suppression ends, each lock
// clears when its tested bit is off (interaction press, confirm down or cancel down). Scripts can
// reverse vertical input to force its sign and block turns in any of the four directions.
// @retail 0x187b30
void player_control_update_action_flags(s_player_action *action, s_player_action_triggers const *triggers)
{
	if (action->interaction_flags & FLAG(2))
	{
		g_player_control_globals->action_mask |= FLAG(0);
	}
	if (action->unit_commands & FLAG(1))
	{
		g_player_control_globals->action_mask |= FLAG(1);
	}
	if (action->unit_commands & FLAG(26))
	{
		g_player_control_globals->action_mask |= FLAG(5);
	}
	if (action->unit_commands & FLAG(2))
	{
		g_player_control_globals->action_mask |= FLAG(20);
	}
	if (action->unit_commands & FLAG(5))
	{
		g_player_control_globals->action_mask |= FLAG(6);
	}
	if (action->request_flags & FLAG(4))
	{
		g_player_control_globals->action_mask |= FLAG(2);
	}
	if (action->request_flags & FLAG(5))
	{
		g_player_control_globals->action_mask |= FLAG(3);
	}
	if (action->request_flags & FLAG(2))
	{
		g_player_control_globals->action_mask |= FLAG(9);
	}
	if (action->request_flags & FLAG(0))
	{
		g_player_control_globals->action_mask |= FLAG(7);
	}
	if (action->request_flags & FLAG(1))
	{
		g_player_control_globals->action_mask |= FLAG(8);
	}
	if (action->trigger > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(4);
	}
	if (triggers->left > 0)
	{
		g_player_control_globals->action_mask |= FLAG(18);
	}
	if (triggers->right > 0)
	{
		g_player_control_globals->action_mask |= FLAG(19);
	}
	if (action->yaw > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(10);
	}
	else if (action->yaw < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(11);
	}
	if (action->pitch > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(12);
	}
	else if (action->pitch < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(13);
	}
	if (action->throttle_i > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(14);
	}
	else if (action->throttle_i < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(15);
	}
	if (action->throttle_j > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(16);
	}
	else if (action->throttle_j < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(17);
	}
	if (action->zoom > 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(23);
	}
	else if (action->zoom < 0.0f)
	{
		g_player_control_globals->action_mask |= FLAG(24);
	}

	s_player_control_globals_view *globals = g_player_control_globals;
	if (TEST_FIELD_BIT(globals->suppression_flags.has_requested_interaction))
	{
		action->interaction_flags = (action->interaction_flags & ~(FLAG(1) | FLAG(2))) | FLAG(3);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->bitsc.has_requested_interaction))
	{
		SET_FLAG(globals->input_lock_mask, 0, TEST_FIELD_BIT(action->interaction_bits.primary_pressed));
		action->interaction_flags = (action->interaction_flags & ~(FLAG(1) | FLAG(2))) | FLAG(3);
	}

	if (TEST_FIELD_BIT(globals->suppression_flags.has_confirmed))
	{
		action->request_flags &= ~FLAG(4);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->bitsc.has_confirmed))
	{
		SET_FLAG(globals->input_lock_mask, 2, TEST_FIELD_BIT(action->request_bits.is_confirm_down));
		action->request_flags &= ~FLAG(4);
	}

	if (TEST_FIELD_BIT(globals->suppression_flags.has_cancelled))
	{
		action->request_flags &= ~FLAG(5);
	}
	else if (TEST_FIELD_BIT(g_player_control_globals->bitsc.has_cancelled))
	{
		SET_FLAG(globals->input_lock_mask, 3, TEST_FIELD_BIT(action->request_bits.is_cancel_down));
		action->request_flags &= ~FLAG(5);
	}

	s_player_control_flags bits = globals->action_flags;
	if (TEST_FIELD_BIT(bits.forces_upward_look))
	{
		action->yaw = (real)fabs(action->yaw);
	}
	else if (TEST_FIELD_BIT(bits.forces_downward_look))
	{
		action->yaw = -(real)fabs(action->yaw);
	}

	if (TEST_FIELD_BIT(globals->bitsc.has_turned_left))
	{
		action->pitch = action->pitch > 0.0f ? 0.0f : action->pitch;
	}
	if (TEST_FIELD_BIT(globals->bitsc.has_turned_right))
	{
		action->pitch = action->pitch > 0.0f ? action->pitch : 0.0f;
	}
	if (TEST_FIELD_BIT(globals->bitsc.has_looked_up))
	{
		action->yaw = action->yaw > 0.0f ? 0.0f : action->yaw;
	}
	if (TEST_FIELD_BIT(globals->bitsc.has_looked_down))
	{
		action->yaw = action->yaw > 0.0f ? action->yaw : 0.0f;
	}
}

#include "object_markers.h"

extern real g_angle_wrap_period;
extern real g_angle_wrap_limit;
real vector3f_angle_between(vector3f const *a, vector3f const *b);

/* the pitch settings of a camera definition: the angle the view returns to, and its limits */
struct s_control_pitch_camera
{
	byte field_0[8];
	real target;
	real minimum;
	real maximum;
};

/* a seat's limits of turning, as angles from the direction of its marker */
struct s_control_turn_seat
{
	byte field_0[8];
	long marker_name;
	byte field_c[0x88 - 0xc];
	real minimum;
	real maximum;
	byte field_90[0xb0 - 0x90];
};

struct s_control_pitch_unit
{
	byte field_0[0x7c];
	vector3f up;
	vector3f linear_velocity;
};

real magnitude3d(vector3f const *v);

/* the angle from b to a, wrapped to within half a turn */
PRIVATE inline real control_turn_difference(real a, real b)
{
	real difference = a - b;
	if (difference >= g_angle_wrap_limit) difference -= g_angle_wrap_period;
	if (-g_angle_wrap_limit >= difference) difference += g_angle_wrap_period;
	return difference;
}

PRIVATE inline real control_pitch_pin(real value, real minimum, real maximum)
{
	return minimum > value ? minimum : (value > maximum ? maximum : value);
}

PRIVATE inline void player_control_angles_to_direction(vector3f *direction, real yaw, real pitch)
{
	direction->i = (real)(cos(yaw) * cos(pitch));
	direction->j = (real)(sin(yaw) * cos(pitch));
	direction->k = (real)sin(pitch);
}

/* moves the value toward the target by at most one step */
PRIVATE inline void player_control_ease_pitch_limit(real target, real *value)
{
	*value += control_pitch_pin(target - *value, -0.012271847f, 0.012271847f);
}

// Limits yaw relative to the seat marker and moves each pitch limit by at most 1/512 turn per call.
// Motion pulls pitch toward a nonzero camera target, or toward level if the target is zero and
// recentering is enabled. The pull grows with speed and angular error.
// @retail 0x187510
void __stdcall player_control_apply_look_delta(long player_index, real yaw_delta, real pitch_delta)
{
	s_player_control_entry *entry = player_control_local_state(player_index);
	real minimum = -1.4922565f;
	byte *settings = *(byte **)((byte *)g_globals_tag + 0xf4);
	real maximum = 1.4922565f;
	s_player_control_camera camera;
	s_object_marker marker;
	player_control_get_camera(player_index, &camera);
	entry->facing.yaw += yaw_delta;
	if (camera.seat_index != NONE)
	{
		s_player_control_unit *unit = PLAYER_CONTROL_UNIT(camera.unit_index);
		s_control_turn_seat *seat = &((s_control_turn_seat *)PLAYER_CONTROL_UNIT_DEFINITION(unit->definition_index)->seats)[camera.seat_index];
		if (seat->minimum != 0.0f || seat->maximum != 0.0f)
		{
			object_find_markers(camera.unit_index, seat->marker_name, &marker, 1, false);
			yaw_pitch2f angles;
			player_control_direction_to_angles(&angles, &marker.matrix.forward);
			real lower = seat->minimum + angles.yaw;
			real upper = seat->maximum + angles.yaw;
			real range = control_turn_difference(upper, lower);
			real to_upper = control_turn_difference(upper, entry->facing.yaw);
			real from_lower = control_turn_difference(entry->facing.yaw, lower);
			if (range < 0.0f) range += 6.2831855f;
			/* A yaw outside the range goes to the nearer limit. The empty branch is written this way to match
			   the original's code. */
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
	while (entry->facing.yaw < 0.0f) entry->facing.yaw += 6.2831855f;
	while (entry->facing.yaw > 6.2831855f) entry->facing.yaw -= 6.2831855f;
	if (camera.camera)
	{
		s_control_pitch_camera *definition = (s_control_pitch_camera *)camera.camera;
		s_control_pitch_unit *unit = (s_control_pitch_unit *)PLAYER_CONTROL_UNIT(camera.unit_index);
		real target = definition->target;
		if (definition->maximum != 0.0f || definition->minimum != 0.0f)
		{
			minimum = definition->minimum;
			maximum = definition->maximum;
			/* Adjust the limits and target for the slope along the view while the vehicle is upright
			   enough for its up vector to have a vertical component above 0.2. */
			if (camera.seat_index != NONE && unit->up.k > 0.2f)
			{
				vector3f direction;
				player_control_angles_to_direction(&direction, entry->facing.yaw, 0.0f);
				real angle = 1.5707964f - vector3f_angle_between(&direction, &unit->up);
				minimum -= angle;
				maximum -= angle;
				target -= angle;
			}
			minimum = control_pitch_pin(minimum, -1.4922565f, 1.4922565f);
			maximum = control_pitch_pin(maximum, -1.4922565f, 1.4922565f);
		}
		if (target != 0.0f || entry->can_recenter_pitch)
		{
			real amount = (real)fabs(entry->facing.pitch - target) * 0.63661975f;
			real movement = magnitude3d(&unit->linear_velocity) * g_game_time_globals->rate;
			if (target != 0.0f)
			{
				real rate = movement * amount * 0.08f;
				entry->facing.pitch += control_pitch_pin(target - entry->facing.pitch, -rate, rate);
			}
			else
			{
				real rate = *(real *)(settings + 0x5c) * movement * amount;
				entry->facing.pitch += control_pitch_pin(target - entry->facing.pitch, -rate, rate);
			}
		}
	}
	player_control_ease_pitch_limit(minimum, &entry->minimum_pitch);
	player_control_ease_pitch_limit(maximum, &entry->maximum_pitch);
	entry->facing.pitch += pitch_delta;
	entry->facing.pitch = entry->minimum_pitch > entry->facing.pitch ? entry->minimum_pitch :
		(entry->facing.pitch > entry->maximum_pitch ? entry->maximum_pitch : entry->facing.pitch);
}
