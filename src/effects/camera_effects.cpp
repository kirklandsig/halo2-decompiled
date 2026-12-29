// @flags /O2 /Ob1 /arch:SSE /Gr
/* Handles screen fades, flashes, damage indicators, camera kicks, shakes and controller rumble.
   Start at camera_effects_update for each tick and camera_effects_on_damage for a hit.
   camera_effects_apply_motion moves the view for a hit, a teleporter warning or a scripted shake.
   This file also holds seven camera names in g_camera_mode_name_table. */

#include "angles.h"
#include "object_kinds.h"
#include "projection_storage.h"
#include "player_datum.h"
#include "unit_record.h"

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "damage.h"
#include "damage_report.h"
#include "tag_links.h"
#include <stddef.h>
#include <math.h>
#include <string.h>
#include "sound_sources.h"
#include "vector_angles.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "axis_rotation.h"

#include "camera_effects.h"
#include "damage_screen_response.h"
#include "curve_tables.h"
#include "vector_magnitudes.h"
#include "random_numbers.h"
#include "random_fraction.h"
#include "vector_angle_and_perpendicular.h"
#include "object_queries.h"
#include "simulation_entity_create.h"
#include "unit_object_type.h"
#include "local_player_lookup.h"
#include "sound_play_requests.h"
#include "gamepad_rumble.h"
#include "sound_effect_tracks.h"
#include "frame_storage.h"
#include "character_physics_walking.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "game_loop.h"
#include "local_players.h"
#include "port_differences.h"

enum
{
	k_damage_indicator_full = 0xff,
	k_hit_flash_priority = 1,
	k_teleporter_warning_flash_priority = 2,

	/* g_scenario->flags: a campaign map starts out of white and not out of black */
	k_scenario_starts_white_flag = 0x80,

	/* With this hit_rules bit, a hit that lights the damage indicators lights only the lower one. */
	k_damage_shows_from_below_flag = 0x100,

	/* s_player_camera_effects::flags. A new effect sets its flag, and the next camera_effects_update clears it.
	   A new flash can show even with zero ticks left. A new kick (a push of the view) or shake
	   skips the fade and priority scaling. The wave still scales a new shake. */
	k_camera_new_flash_flag = 1 << 0,
	k_camera_new_kick_flag = 1 << 1,
	k_camera_new_shake_flag = 1 << 2,

	/* Scripted rotations in shake_angles, in the order camera_shake_set_angles writes them. */
	_camera_shake_yaw = 0,
	_camera_shake_pitch,
	_camera_shake_roll
};

/* Scripts give the time of a screen fade in thirtieths of a second. */
#define k_seconds_per_thirtieth (1.0f / 30.0f)

/* True from the start of a campaign map to its first fade from a color. The fade is then white or black, as the
   scenario says. Otherwise it has the color in g_screen_fade_color. */
byte g_screen_fade_uses_scenario_color;
/* the e_screen_flash_blend of each type of flash; type 0 is no flash */
short g_camera_effects_flash_type_table[_screen_flash_tint + 1] =
{
	_screen_flash_off,
	_screen_flash_alpha,
	_screen_flash_subtract,
	_screen_flash_maximum,
	_screen_flash_minimum,
	_screen_flash_invert,
	_screen_flash_tint
};

/* These seven camera names are stored in this way to match the original's data.
   Their order differs from both e_camera_control_mode and e_camera_view_type in camera_modes.h.
   Nothing in the game reads this table. */
extern __declspec(align(4)) char const g_camera_following_mode_name[] = "following";

struct s_camera_mode_names
{
	char synchronized_camera[16];
	char camera[8];
	char player_view[16];
	char editor[8];
	char flying[8];
	char orbiting[12];
};

extern s_camera_mode_names const g_camera_mode_name_storage =
{
	"xsync_camera",
	"camera",
	"first person",
	"editor",
	"flying",
	"orbiting",
};

char const *g_camera_mode_name_table[] =
{
	g_camera_following_mode_name,
	g_camera_mode_name_storage.orbiting,
	g_camera_mode_name_storage.flying,
	g_camera_mode_name_storage.editor,
	g_camera_mode_name_storage.player_view,
	g_camera_mode_name_storage.camera,
	g_camera_mode_name_storage.synchronized_camera,
};

// Tests whether a local slot has an assigned player. NONE counts as empty.
static __forceinline bool local_player_present(long index)
{
	bool result = false;

	if (index != NONE)
	{
		result = g_local_player_assignments->players_by_user[index] != NONE;
	}
	return result;
}

#define k_damage_indicator_seconds 0.25f

// Runs the effects for one tick. The damage indicators of each local player fade in about a quarter second,
// and players who are not there lose their effects. damage_direction_intensity is a byte that can wrap around
// below zero, as in the original.
// @retail 0x153950
void camera_effects_update(void)
{
	s_camera_effects_globals *camera_effects = g_camera_effects_globals;
	long index;

	/* the end of the screen fade, then one tick of the scripted shake */
	if (camera_effects->screen_fade_ticks != NONE &&
		g_game_time_globals->game_time - camera_effects->screen_fade_start_time > camera_effects->screen_fade_ticks &&
		!camera_effects->screen_fade_holds_color)
	{
		camera_effects->screen_fade_ticks = NONE;
	}
	if (camera_effects->shake_flags & k_camera_shake_active_flag)
	{
		if (camera_effects->shake_fade_ticks_left > 0)
		{
			camera_effects->shake_fade_ticks_left--;
		}
		else if (camera_effects->shake_flags & k_camera_shake_fading_out_flag)
		{
			camera_effects->shake_flags &= ~k_camera_shake_active_flag;
			g_rumble_state->shake_scale = 0.0f;
			g_rumble_state->shake_left_motor = 0.0f;
			g_rumble_state->shake_right_motor = 0.0f;
		}
	}

	/* the effects of each player */
	for (index = 0; index < k_local_player_limit; index++)
	{
		if (local_player_present(index))
		{
			s_player_camera_effects *slot = camera_effects->slots + index;
			long decay =
				k_damage_indicator_full / real_to_long((real)g_game_time_globals->ticks_per_second * k_damage_indicator_seconds);
			long i;

			i = 0;
			do
			{
				if (slot->damage_indicators[i] > 0)
				{
					slot->damage_indicators[i] = (byte)(slot->damage_indicators[i] - decay < 0 ? 0 :
						slot->damage_indicators[i] - decay);
				}
				i++;
			}
			while (i < k_damage_indicator_count);
			if (slot->damage_direction_intensity > 0)
			{
				slot->damage_direction_intensity -= decay;
			}

			// Each effect loses its first-tick flag even if its duration came to zero ticks.
			slot->has_new_flash = 0;
			if (slot->flash_ticks > 0)
			{
				slot->flash_ticks--;
			}
			slot->has_new_kick = 0;
			if (slot->kick_ticks > 0)
			{
				slot->kick_ticks--;
			}
			slot->has_new_shake = 0;
			if (slot->shake_ticks > 0)
			{
				slot->shake_ticks--;
			}
			if (slot->extra_shake_ticks > 0)
			{
				slot->extra_shake_ticks--;
				if (slot->extra_shake_ticks == 0)
				{
					g_rumble_state->entries[index].base_left_motor = 0.0f;
					g_rumble_state->entries[index].base_right_motor = 0.0f;
					/* The extra shake is over. Clear its two motor levels, its distance and its angle.
					   The end of camera_effects_apply_motion explains the extra shake. */
					memset(&slot->extra_shake_left_motor, 0,
						offsetof(s_player_camera_effects, extra_shake_ticks) - offsetof(s_player_camera_effects, extra_shake_left_motor));
				}
			}
		}
		else
		{
			long i;

			memset(&camera_effects->slots[index], 0, sizeof(s_player_camera_effects));
			memset(&g_rumble_state->entries[index], 0, sizeof(s_player_rumble_state));
			for (i = 0; i < (long)NUMBEROF(g_rumble_state->entries[index].items); i++)
			{
				g_rumble_state->entries[index].items[i].definition_index = NONE;
				g_rumble_state->entries[index].items[i].effect_index = NONE;
				g_rumble_state->entries[index].items[i].scale = 1.0f;
			}
		}
	}
}

void screen_fade_to_color(short duration_in_thirtieths, real red, real green, real blue);

// Resets camera effects for a new map. Rumble resets separately.
// Campaign starts with a black screen unless the scenario calls for white.
// @retail 0x1538b0
void camera_effects_initialize(void)
{
	s_camera_effects_globals *camera_effects = g_camera_effects_globals;

	memset(camera_effects, 0, sizeof(*camera_effects));
	camera_effects->screen_fade_ticks = NONE;
	camera_effects->initialization_tick = g_game_time_globals->game_time;
	g_screen_fade_uses_scenario_color = false;
	g_screen_fade_color = *g_color_rgb_black;
	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		if (g_scenario->flags & k_scenario_starts_white_flag)
		{
			screen_fade_to_color(0, 1.0f, 1.0f, 1.0f);
		}
		else
		{
			screen_fade_to_color(0, 0.0f, 0.0f, 0.0f);
		}
		g_screen_fade_uses_scenario_color = true;
	}
}

// Ends the flash of a local player at once.
// @retail 0x153b80
void camera_effects_clear_flash(long local_index)
{
	if (local_index != NONE)
	{
		s_player_camera_effects *slot = (g_camera_effects_globals)->slots + local_index;

		memset(&slot->flash, 0, sizeof(s_screen_flash_request));
		slot->flash_ticks = 0;
		slot->has_new_flash = 0;
	}
}

void camera_effects_request_shake(s_camera_shake_settings *settings, s_player_camera_effects *slot, real priority);

#define k_teleporter_warning_shake_world_units 0.01
#define k_teleporter_warning_shake_seconds 1.0f
#define k_teleporter_warning_wave_period_seconds 1.0f
#define k_teleporter_warning_flash_seconds 1.0f

// Warns a local player blocking a teleporter each tick until the counter reaches three seconds.
// The game then applies fatal damage unless death is pending or this machine is a distributed client.
// The white flash, shake and steady rumble grow with scale, the fraction of that time on the counter.
// The steady rumble lasts until cleared separately.
// @retail 0x153bd0
void camera_effects_warn_of_damage(long local_index, real scale)
{
	if (local_index != NONE)
	{
		s_player_camera_effects *slot = &g_camera_effects_globals->slots[local_index];
		s_screen_flash_request request;
		s_camera_shake_settings shake;

		memset(&request, 0, sizeof(request));
		memset(&shake, 0, sizeof(shake));

		shake.distance = scale * k_teleporter_warning_shake_world_units;
		shake.duration = k_teleporter_warning_shake_seconds;
		shake.wave_period = k_teleporter_warning_wave_period_seconds;

		request.type = _screen_flash_alpha;
		request.priority = k_teleporter_warning_flash_priority;	/* above the flash of a hit */
		request.duration = k_teleporter_warning_flash_seconds;
		// camera_effects_request_flash multiplies by scale again, so the flash grows as its square.
		request.amount = scale;
		// Both color records store alpha followed by red, green and blue.
		request.color = *(s_screen_flash_color const *)g_color_argb_white;

		s_player_rumble_state *entry = &g_rumble_state->entries[local_index];
		entry->base_left_motor = scale;
		entry->base_right_motor = scale;
		camera_effects_request_flash(&request, slot, scale);
		camera_effects_request_shake(&shake, slot, scale);
	}
}

// Stops the steady rumble of a player, which camera_effects_warn_of_damage starts.
// @retail 0x153cd0
void rumble_reset_motor_levels(long player_index)
{
	long index = PLAYER_DATUM_AT(player_index)->user_index;

	if (index != NONE)
	{
		s_player_rumble_state *entry = g_rumble_state->entries + index;

		entry->base_left_motor = 0.0f;
		entry->base_right_motor = 0.0f;
	}
}

// Fades from a color over the given number of thirtieths of a second.
// @retail 0x154220
void screen_fade_from_color(real red, short duration_in_thirtieths, real green, real blue)
{
	s_game_time_globals *time = g_game_time_globals;
	s_camera_effects_globals *camera_effects;
	real scaled;

	g_screen_fade_color.x = red;
	g_screen_fade_color.y = green;
	g_screen_fade_color.z = blue;
	scaled = (real)duration_in_thirtieths * k_seconds_per_thirtieth;
	scaled = scaled * (real)time->ticks_per_second;
	long ticks = real_to_long(scaled);
	camera_effects = g_camera_effects_globals;
	camera_effects->screen_fade_ticks = (short)ticks;
	camera_effects->screen_fade_holds_color = false;
	camera_effects->screen_fade_start_time = time->game_time;
	g_screen_fade_uses_scenario_color = false;
}

// Fades to a color and stays there. The duration in thirtieths of a second comes before the RGB values.
// A map that still uses the scenario color keeps that color until screen_fade_from_color clears the flag.
// @retail 0x1542a0
void screen_fade_to_color(short duration_in_thirtieths, real red, real green, real blue)
{
	s_game_time_globals *time = g_game_time_globals;
	s_camera_effects_globals *camera_effects;
	real scaled;

	g_screen_fade_color.x = red;
	g_screen_fade_color.y = green;
	g_screen_fade_color.z = blue;
	scaled = (real)duration_in_thirtieths * k_seconds_per_thirtieth;
	scaled = scaled * (real)time->ticks_per_second;
	long ticks = real_to_long(scaled);
	camera_effects = g_camera_effects_globals;
	camera_effects->screen_fade_ticks = (short)ticks;
	camera_effects->screen_fade_holds_color = true;
	camera_effects->screen_fade_start_time = time->game_time;
}

// Gets the color over a local player's screen and its strength. A whole-screen fade hides the player's flash
// even when the fade amount is zero. With neither effect, only result->amount is set.
// @retail 0x154310
void screen_fade_evaluate(long local_index, s_screen_fade_result *result)
{
	s_camera_effects_globals *camera_effects = g_camera_effects_globals;

	result->amount = 0.0f;
	if (camera_effects->screen_fade_ticks != NONE)
	{
		real t;

		result->type = _screen_flash_alpha;
		// The map's opening color can override the requested fade color.
		if (g_screen_fade_uses_scenario_color)
		{
			if (g_scenario->flags & k_scenario_starts_white_flag)
			{
				result->color.rgb.xyz = *g_color_rgb_white;
			}
			else
			{
				result->color.rgb.xyz = *g_color_rgb_black;
			}
		}
		else
		{
			result->color.rgb.xyz = g_screen_fade_color;
		}
		result->color.alpha = 1.0f;
		// Ease both ends of the fade with a cosine curve.
		if (camera_effects->screen_fade_ticks > 0)
		{
			t = (real)(g_game_time_globals->game_time - camera_effects->screen_fade_start_time) /
				(real)camera_effects->screen_fade_ticks;
			if (0.0f > t)
			{
				t = 0.0f;
			}
			else if (t > 1.0f)
			{
				t = 1.0f;
			}
			t = curve_evaluate_transition(t, _transition_curve_cosine);
		}
		else
		{
			t = 1.0f;
		}
		// For a fade from color, use the fraction remaining.
		result->amount = t;
		if (!camera_effects->screen_fade_holds_color)
		{
			result->amount = 1.0f - t;
		}
		result->amount = (0.0f > result->amount) ? 0.0f : ((result->amount > 1.0f) ? 1.0f : result->amount);
	}
	else if (local_index != NONE)
	{
		s_player_camera_effects *slot = camera_effects->slots + local_index;

		// A new flash counts even with no ticks left.
		if (slot->flash_ticks > 0 || (slot->flags & k_camera_new_flash_flag))
		{
			result->type = g_camera_effects_flash_type_table[slot->flash.type];
			result->color = slot->flash.color;
			if (slot->flash.duration > 0.0f)
			{
				result->amount = curve_evaluate_transition((real)slot->flash_ticks / slot->flash.duration,
					slot->flash.curve) * slot->flash.amount;
			}
			else
			{
				result->amount = slot->flash.amount;
			}
			result->amount = (0.0f > result->amount) ? 0.0f : ((result->amount > 1.0f) ? 1.0f : result->amount);
		}
	}
}

// Turns and moves a matrix at random, for one frame of a camera shake. A nonzero angle sets a rotation by that angle
// about a random axis, resets scale to one and clears the position. An angle of zero leaves all of them alone.
// A nonzero distance then sets the position to a random point that far away, and one of zero leaves it alone.
// @retail 0x1544e0
void camera_shake_randomize_transform(transform4x3f *matrix, real distance, real angle)
{
	s_random_globals *random = g_random_seeds;

	if (angle != 0.0f)
	{
		vector3f axis;

		random_unit_vector(&random->local_seed, &axis);

		real s = (real)sin(angle);
		real c = (real)cos(angle);
		real ii = axis.i * axis.i;
		real jj = axis.j * axis.j;
		real kk = axis.k * axis.k;
		vector3f sine_axis;
		sine_axis.i = axis.i * s;
		sine_axis.j = axis.j * s;
		sine_axis.k = axis.k * s;
		matrix->scale = 1.0f;
		matrix->forward.i = (1.0f - ii) * c + ii;
		real t = 1.0f - c;
		real tij = (t * axis.i) * axis.j;
		matrix->left.i = tij - sine_axis.k;
		matrix->forward.j = tij + sine_axis.k;
		matrix->left.j = (1.0f - jj) * c + jj;
		real tk = t * axis.k;
		real tki = tk * axis.i;
		matrix->up.i = tki + sine_axis.j;
		matrix->forward.k = tki - sine_axis.j;
		matrix->up.k = (1.0f - kk) * c + kk;
		real tkj = tk * axis.j;
		matrix->up.j = tkj - sine_axis.i;
		matrix->left.k = tkj + sine_axis.i;
		matrix->position.z = 0.0f;
		matrix->position.y = 0.0f;
		matrix->position.x = 0.0f;
	}
	if (distance != 0.0f)
	{
		vector3f v;

		random_unit_vector(&random->local_seed, &v);
		matrix->position.x = v.i * distance;
		matrix->position.y = v.j * distance;
		matrix->position.z = v.k * distance;
	}
}

// Starts a screen flash for a local player, with its strength multiplied by scale. It does nothing for type
// 0, or while a flash of higher priority has more time left than the new one lasts.
// @retail 0x154d70
void camera_effects_request_flash(s_screen_flash_request *request, s_player_camera_effects *slot, real scale)
{
	s_game_time_globals *time = g_game_time_globals;

	if (slot->flash.priority > request->priority &&
		(real)slot->flash_ticks * time->seconds_per_tick > request->duration)
	{
		return;
	}
	if (g_camera_effects_flash_type_table[request->type] == _screen_flash_off)
	{
		return;
	}
	slot->flash = *request;
	slot->flash.duration = (real)time->ticks_per_second * slot->flash.duration;
	slot->flash_ticks = (short)slot->flash.duration;
	slot->flash.amount = slot->flash.amount * scale;
	slot->flags |= k_camera_new_flash_flag;
}

#define k_camera_kick_length_squared_tolerance 0.0001f

// Starts a kick, a short push of a local player's view by a hit. A higher priority wins. At equal priority,
// a new kick wins if it lasts longer than the time left on the old one.
// The first test compares the new duration in seconds with the remaining tick count, as in the original.
// If the duration exceeds that count, even a lower priority wins. This also admits a kick of positive
// duration once the old one ends.
// The push follows the horizontal hit direction relative to the player's facing, with a random
// perpendicular offset. Both horizontal vectors must normalize to nearly unit length.
// @retail 0x154df0
void camera_effects_request_kick(long local_index, s_camera_kick_settings *settings, s_player_camera_effects *slot,
	vector3f *direction, real priority)
{
	real remaining_ticks = (real)slot->kick_ticks;

	if (settings->duration > remaining_ticks || priority > slot->kick_priority ||
		(priority >= slot->kick_priority && settings->duration > g_game_time_globals->seconds_per_tick * remaining_ticks))
	{
		vector3f horizontal_facing;
		vector3f horizontal_hit_direction;

		horizontal_hit_direction = *direction;
		horizontal_hit_direction.k = 0.0f;
		vector3f_normalize_get_length(&horizontal_hit_direction);

		s_player_control_view *view = g_player_control_globals->entries + local_index;
		s_view_angles angles = view->angles;

		direction_from_angles(&horizontal_facing, angles.yaw, angles.pitch);
		horizontal_facing.k = 0.0f;
		vector3f_normalize_get_length(&horizontal_facing);

		if (fabs(length_sq3f(&horizontal_hit_direction) - 1.0f) < k_camera_kick_length_squared_tolerance &&
			fabs(length_sq3f(&horizontal_facing) - 1.0f) < k_camera_kick_length_squared_tolerance)
		{
			// The signed angle uses only the first two components of each horizontal vector.
			real angle = vector2f_signed_angle_between(
				(vector2f const *)&horizontal_facing, (vector2f const *)&horizontal_hit_direction);

			slot->kick = *settings;
			slot->kick_priority = priority;
			real duration = (real)g_game_time_globals->ticks_per_second * slot->kick.duration;
			slot->kick.duration = duration;
			slot->kick_ticks = (short)duration;
			slot->kick_direction.i = (real)cos(angle);
			slot->kick_direction.j = (real)sin(angle);
			slot->kick_direction.k = 0.0f;

			real scale = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, slot->kick.smallest_offset,
				slot->kick.largest_offset);
			real rotation = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, 0.0f, k_radians_per_turn);
			cross3f_staged(&slot->kick_direction, g_real_math_up3d, &slot->kick_side_offset);
			vector3f_normalize_get_length(&slot->kick_side_offset);

			vector3f_rotate_about_axis(&slot->kick_side_offset, &slot->kick_direction, (real)sin(rotation),
				(real)cos(rotation));
			vector3f_scale(&slot->kick_side_offset, scale, &slot->kick_side_offset);
			slot->flags |= k_camera_new_kick_flag;
		}
	}
}

// Starts a shake of a local player's view. It replaces the shake in slot if it lasts longer than the time left
// or has higher priority.
// The duration test repeats to match the original's code. A longer shake can replace one of higher priority.
// @retail 0x155240
void camera_effects_request_shake(s_camera_shake_settings *settings, s_player_camera_effects *slot, real priority)
{
	s_game_time_globals *time = g_game_time_globals;

	if (settings->duration > time->seconds_per_tick * (real)slot->shake_ticks || priority > slot->shake_priority ||
		(priority >= slot->shake_priority && settings->duration > time->seconds_per_tick * (real)slot->shake_ticks))
	{
		slot->shake = *settings;
		slot->shake_priority = priority;
		slot->shake_ticks = (short)real_to_long((real)time->ticks_per_second * slot->shake.duration);
		slot->flags |= k_camera_new_shake_flag;
	}
}

// Returns the local player's last view, or NULL if the index is NONE or no level part is loaded.
// The original makes a separate call to look up the player's view here.
__declspec(noinline) s_camera_observer_view *camera_observer_player_get_view_state(long index);

/* s_damage_screen_response::type. Any other type is for all players. */
enum
{
	_damage_response_with_shields = 0,
	_damage_response_without_shields
};

/* Radians from the right toward the front. Neither side lights within 45 degrees of forward. */
#define k_damage_from_front_right 0.7853982f
#define k_damage_from_front 1.5707964f
#define k_damage_from_front_left 2.3561945f

/* The upper or lower indicator lights beyond 30 degrees above or below the view's horizontal plane. This is the sine
   of that angle. */
#define k_damage_from_above_or_below 0.5f

/* Both the flash amount and the duration in seconds must exceed this threshold. */
#define k_hit_flash_threshold 0.05f

#define k_long_hit_flash_threshold 0.5f
#define k_long_hit_flash_seconds 0.8f
#define k_long_hit_flash_amount 0.6f
#define k_shield_hit_flash_green 0.6f
#define k_shield_hit_flash_blue 0.8f
#define k_shield_hit_flash_seconds 0.2f
#define k_body_hit_flash_seconds 0.3f
#define k_short_hit_flash_amount 0.3f

// Shows a hit to a local player with a flash, rumble, a kick, a shake, sounds and the damage indicators.
// Does nothing for user_index NONE.
// The first response matching the unit's shields supplies rumble, a sound track and an optional
// flash, blue for shields and red otherwise. The kick, shake and impact sound need no match.
// flash_scale controls the flash. feedback_scale scales rumble and sets kick and shake priority,
// which also scales motion once the new flags clear.
// direction points to a vector3f for the kick, which uses it even if lights_indicators is false.
// lights_indicators asks for the damage indicators, the edges of the heads-up display that light up to show
// where a hit came from. owner then points to an s_damage_owner. The indicators require an
// owner object index other than NONE.
// @retail 0x153d10
void __stdcall camera_effects_on_damage(long user_index, long tag_index, void *owner, void *direction, long unused,
	real flash_scale, real feedback_scale, bool lights_indicators)
{
	long local_index = user_index;
	if (local_index == NONE)
	{
		return;
	}
	// The tag index selects the map record that defines this hit's effects.
	s_damage_definition *definition =
		(s_damage_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	s_player_camera_effects *slot = &g_camera_effects_globals->slots[local_index];

	/* the flash and the rumble */
	if (local_player_is_active(local_index))
	{
		long player_index = player_get_index(local_index);
		long unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
		if (unit_index != NONE)
		{
			s_unit_record *unit = UNIT_RECORD_AT(unit_index);
			bool has_shields = unit->shield_vitality > 0.0f;
			for (long i = 0; i < definition->response_count; i++)
			{
				s_damage_screen_response *effect = &definition->responses[i];
				if ((has_shields && effect->type != _damage_response_without_shields) ||
					(!has_shields && effect->type != _damage_response_with_shields))
				{
					if (effect->request.duration > k_hit_flash_threshold &&
						effect->request.amount > k_hit_flash_threshold)
					{
						s_screen_flash_request request = effect->request;
						if (has_shields)
						{
							request.color.alpha = 1.0f;
							request.color.rgb.i = 0.0f;
							request.color.rgb.j = k_shield_hit_flash_green;
							request.color.rgb.k = k_shield_hit_flash_blue;
						}
						else
						{
							request.color.alpha = 1.0f;
							request.color.rgb.i = 1.0f;
							request.color.rgb.j = 0.0f;
							request.color.rgb.k = 0.0f;
						}
						/* Seated players get the short flash. Otherwise a requested duration over 0.5 seconds
						   gives a 0.8-second flash at twice the short flash's initial strength.
						   The short flash lasts 0.2 seconds with shields or 0.3 without.
						   All hit flashes have priority 1, below teleporter warnings. */
						if (request.duration > k_long_hit_flash_threshold && unit->parent_seat_index == NONE)
						{
							request.duration = k_long_hit_flash_seconds;
							request.amount = k_long_hit_flash_amount;
							request.priority = k_hit_flash_priority;
							request.type = _screen_flash_alpha;
							request.curve = _transition_curve_square_root;
						}
						else
						{
							request.duration = has_shields ? k_shield_hit_flash_seconds : k_body_hit_flash_seconds;
							request.amount = k_short_hit_flash_amount;
							request.priority = k_hit_flash_priority;
							request.type = _screen_flash_alpha;
							request.curve = _transition_curve_linear;
						}
						camera_effects_request_flash(&request, slot,
							curve_evaluate_transition(flash_scale, _transition_curve_fourth_root));
					}
					rumble_player_play_effect(local_index, tag_index, i, feedback_scale);
					sound_effect_start_damage_track(tag_index, i);
					break;
				}
			}
		}
	}

	/* the kick, the shake and the sound */
	camera_effects_request_kick(local_index, &definition->kick, slot, (vector3f *)direction, feedback_scale);
	camera_effects_request_shake(&definition->shake, slot, feedback_scale);
	if (definition->impact_sound_index != NONE)
	{
		s_sound_request request;
		request.location.distance_mode = _sound_distance_from_point;
		request.location.flags = 0;
		/* One byte after distance_mode holds both spatialization and requested_spatialization.
		   A single store clears both four-bit fields. */
		((byte *)&request.location)[(long)offsetof(s_sound_source_location, distance_mode) + 1] = 0;
		request.location.scale = 1.0f;
		request.location.gain = 0;
		request.object_index = NONE;
		request.platform_playback = NONE;
		request.marker = NULL;
		request.source = NULL;
		request.variant = NULL;
		sound_play_request(&request, definition->impact_sound_index);
	}

	/* A hit can force the lower indicator. Otherwise the indicators point toward the owner
	   object's current position, which can be far from a projectile's explosion. */
	if (lights_indicators && ((s_damage_owner const *)owner)->object_index != NONE)
	{
		if (definition->hit_rules & k_damage_shows_from_below_flag)
		{
			slot->damage_indicators[_damage_indicator_below] = k_damage_indicator_full;
			return;
		}
		long unit_index;
		if (local_player_is_active(local_index))
		{
			long player = player_get_index(local_index);
			unit_index = PLAYER_DATUM_AT(player)->unit_index;
		}
		else
		{
			unit_index = NONE;
		}
		if (object_try_get(unit_index, k_object_unit_mask) &&
			object_try_get(((s_damage_owner const *)owner)->object_index, (dword)NONE))
		{
			s_camera_observer_view *state = camera_observer_player_get_view_state(local_index);
			if (state)
			{
				point3f player_head, owner_position;
				unit_locate_head(unit_index, &player_head);
				object_get_world_position(((s_damage_owner const *)owner)->object_index, &owner_position);
				s_camera_observer_view *axes = state;
				vector3f const *forward = &axes->forward;
				vector3f const *up = &axes->up;
				vector3f delta =
				{
					owner_position.x - player_head.x,
					owner_position.y - player_head.y,
					owner_position.z - player_head.z
				};
				vector3f cross;
				vector3f relative;
				/* Project the vector from the player's head to the owner's current position onto right, forward and
				   up to match the original's code. */
				cross.i = axes->forward.j * axes->up.k - axes->forward.k * axes->up.j;
				cross.j = axes->forward.k * axes->up.i - axes->up.k * axes->forward.i;
				cross.k = (axes->forward.i * axes->up.j) - (forward->j * axes->up.i);
				relative.i = cross.k * delta.k + cross.j * delta.j + cross.i * delta.i;
				relative.j = forward->k * delta.k + forward->j * delta.j;
				relative.j += forward->i * delta.i;
				relative.k = up->k * delta.k + up->j * delta.j + up->i * delta.i;

				/* Save the full displacement in side, up, forward order before normalizing it for the indicators.
				   The addresses are written out to match the original's code. */
				*(real *)((byte *)slot + offsetof(s_player_camera_effects, damage_direction_side)) = relative.i;
				*(real *)((byte *)slot + offsetof(s_player_camera_effects, damage_direction_up)) = relative.k;
				*(real *)((byte *)slot + offsetof(s_player_camera_effects, damage_direction_forward)) = relative.j;
				slot->damage_direction_intensity = k_damage_indicator_full;
				if (vector3f_normalize_get_length(&relative) != 0.0f)
				{
					/* The upper or lower indicator can light up together with the left or right one. */
					if (fabs(relative.k) > k_damage_from_above_or_below)
					{
						if (relative.k > 0.0f)
						{
							slot->damage_indicators[_damage_indicator_above] = k_damage_indicator_full;
						}
						else
						{
							slot->damage_indicators[_damage_indicator_below] = k_damage_indicator_full;
						}
					}
					real angle = (real)atan2(relative.j, relative.i);
					real absolute = (real)fabs(angle);
					if (angle < k_damage_from_front_right || angle > k_damage_from_front_left)
					{
						if (absolute > k_damage_from_front)
						{
							slot->damage_indicators[_damage_indicator_left] = k_damage_indicator_full;
						}
						else
						{
							slot->damage_indicators[_damage_indicator_right] = k_damage_indicator_full;
						}
					}
				}
			}
		}
	}
}

/* How much of an extra shake is left, per second of its remaining time: full strength at half a second. */
#define k_extra_shake_share_per_second 2.0f

/* Returns a random fraction from 0 to 1 by scaling a 16-bit random value.
   The cast is there to match the original's code. */
static inline real camera_shake_random_fraction(dword *seed)
{
	return (real)(_random(seed, 0, 0) * (1.f / k_random_word_maximum_real));
}

/* Draws a number from -1 to 1. */
#define SHAKE_DRAW (camera_shake_random_fraction(&random->local_seed) * 2.0f - 1.0f)

/* The number for one shake axis. The original's compiler draws the numbers of all three axes before it uses any, and
   each axis then gets the third. The PC version draws three ahead and keeps the third in a variable, shake. */
#define SHAKE_FRACTION PORT_OR_CONSOLE(shake, SHAKE_DRAW)
/* Draws three numbers. Each comma drops the one before it, so the third remains. */
#define SHAKE_THIRD_DRAW (SHAKE_DRAW, SHAKE_DRAW, SHAKE_DRAW)

// Sets the position in z, y, x order.
static inline void point3f_set_coordinates(point3f *point, real x, real y, real z)
{
	point->z = z;
	point->y = y;
	point->x = x;
}

/* Builds a rotation about a unit axis with no translation. */
static __forceinline void matrix4x3_from_axis_angle(transform4x3f *matrix, vector3f const *axis, real angle)
{
	real s = (real)sin(angle);
	real c = (real)cos(angle);
	vector3f squares;
	squares.i = axis->i * axis->i;
	squares.j = axis->j * axis->j;
	squares.k = axis->k * axis->k;
	vector3f sine_axis;
	sine_axis.i = axis->i * s;
	sine_axis.j = axis->j * s;
	sine_axis.k = axis->k * s;
	matrix->scale = 1.0f;
	matrix->forward.i = (1.0f - squares.i) * c + squares.i;
	matrix->left.i = (1.0f - c) * axis->j * axis->i - sine_axis.k;
	matrix->forward.j = (1.0f - c) * axis->j * axis->i + sine_axis.k;
	matrix->left.j = (1.0f - squares.j) * c + squares.j;
	matrix->up.i = (1.0f - c) * axis->k * axis->i + sine_axis.j;
	matrix->forward.k = (1.0f - c) * axis->k * axis->i - sine_axis.j;
	matrix->up.k = (1.0f - squares.k) * c + squares.k;
	matrix->up.j = (1.0f - c) * axis->k * axis->j - sine_axis.i;
	matrix->left.k = (1.0f - c) * axis->k * axis->j + sine_axis.i;
	matrix->position.z = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.x = 0.0f;
}

// Adds the motion of a scripted shake, a hit or a teleporter warning to matrix. The matrix is an adjustment of
// the local player's view in the view's own axes: x forward, y left, z up. Does nothing for local_index NONE.
// A scripted shake takes the place of the player's kick and shake. New kicks and shakes skip the fade
// and priority scaling. The wave still scales a new shake. The script's distances for x and y change
// places, as in the original.
// @retail 0x1546f0
void __stdcall camera_effects_apply_motion(long local_index, transform4x3f *matrix)
{
	if (local_index == NONE)
	{
		return;
	}
	s_camera_effects_globals *camera_effects = g_camera_effects_globals;
	dword flags = camera_effects->shake_flags;
	if (flags & k_camera_shake_active_flag)
	{
		/* the shake that a script started */
		real amount = *(real *)&camera_effects->shake_strength; /* the long holds the bits of a real */
		transform4x3f transform = *g_real_math_identity_matrix4x3;
		if (camera_effects->shake_fade_ticks_left > 0)
		{
			if (flags & k_camera_shake_fading_out_flag)
			{
				amount *= (real)camera_effects->shake_fade_ticks_left / (real)camera_effects->shake_fade_duration_ticks;
			}
			else
			{
				amount *= 1.0f - (real)camera_effects->shake_fade_ticks_left / (real)camera_effects->shake_fade_duration_ticks;
			}
		}
		if (0.0f > amount)
		{
			amount = 0.0f;
		}
		else if (amount > 1.0f)
		{
			amount = 1.0f;
		}

		s_random_globals *random = g_random_seeds;
		g_rumble_state->shake_scale = amount;
		// The three angles share the third draw and the three offsets below share the sixth (see SHAKE_FRACTION).
		// Another compiler can give each axis a separate draw when it compiles the console form.
		PORT_ONLY(real shake = SHAKE_THIRD_DRAW;)
		matrix4x3_from_euler_angles(
			SHAKE_FRACTION * camera_effects->shake_angles[_camera_shake_yaw] * amount,
			SHAKE_FRACTION * camera_effects->shake_angles[_camera_shake_pitch] * amount,
			SHAKE_FRACTION * camera_effects->shake_angles[_camera_shake_roll] * amount,
			&transform);
		point3f pos_offset;
		PORT_SET(shake, SHAKE_THIRD_DRAW);
		point3f_set_coordinates(&pos_offset,
			SHAKE_FRACTION * camera_effects->shake_distance.y * amount,
			SHAKE_FRACTION * camera_effects->shake_distance.x * amount,
			SHAKE_FRACTION * camera_effects->shake_distance.z * amount);
		real_point3d_set(&transform.position, pos_offset.x, pos_offset.y, pos_offset.z);
		matrix4x3_concatenate(matrix, &transform, matrix);
	}
	else
	{
		s_player_camera_effects *slot = &camera_effects->slots[local_index];
		/* the kick of a hit */
		if (slot->kick_ticks > 0 || (slot->flags & k_camera_new_kick_flag))
		{
			s_camera_kick_settings *kick = &slot->kick;
			real amount;
			if (slot->flags & k_camera_new_kick_flag)
			{
				amount = 1.0f;
			}
			else
			{
				real duration = kick->duration;
				real age = duration - (real)slot->kick_ticks;
				real priority = slot->kick_priority;
				short curve_type = kick->fade_curve;
				real curve_val = curve_evaluate_transition(1.0f - age / duration, curve_type);
				amount = curve_val * priority;
			}
			transform4x3f transform;
			vector3f axis;
			cross3f(g_real_math_up3d, &slot->kick_direction, &axis);
			matrix4x3_from_axis_angle(&transform, &axis, amount * kick->angle);
			real distance = kick->distance * amount;
			vector3f offset;
			offset.i = slot->kick_direction.i * distance;
			offset.j = slot->kick_direction.j * distance;
			offset.k = slot->kick_direction.k * distance;
			transform.position.x = slot->kick_side_offset.i * amount + offset.i;
			transform.position.y = slot->kick_side_offset.j * amount + offset.j;
			transform.position.z = slot->kick_side_offset.k * amount + offset.k;
			matrix4x3_concatenate(matrix, &transform, matrix);
		}

		/* the shake of a hit or a teleporter warning */
		if (slot->shake_ticks > 0 || (slot->flags & k_camera_new_shake_flag))
		{
			transform4x3f transform = *g_real_math_identity_matrix4x3;
			s_game_time_globals *time = g_game_time_globals;
			real amount;
			if (slot->flags & k_camera_new_shake_flag)
			{
				amount = 1.0f;
			}
			else
			{
				real duration = slot->shake.duration;
				real age = duration - (real)slot->shake_ticks * time->seconds_per_tick;
				real priority = slot->shake_priority;
				short curve_type = slot->shake.fade_curve;
				real curve_val = curve_evaluate_transition(1.0f - age / duration, curve_type);
				amount = curve_val * priority;
			}
			real elapsed_periods =
				(slot->shake.duration - (real)slot->shake_ticks * time->seconds_per_tick) / slot->shake.wave_period;
			real curve = curve_evaluate_periodic(slot->shake.wave_curve, elapsed_periods);
			real scale = (slot->shake.wave_share * curve + (1.0f - slot->shake.wave_share)) * amount;
			real raw_distance = slot->shake.distance * scale;
			real distance = raw_distance > 0.0f ? raw_distance : 0.0f;
			real raw_angle = slot->shake.angle * scale;
			real angle = raw_angle > 0.0f ? raw_angle : 0.0f;
			/* An extra shake rides on a player shake. Its motion fades but its rumble stays
			   steady until the timer expires. Nothing in the game starts one. */
			if (slot->extra_shake_ticks > 0)
			{
				real fade = (real)slot->extra_shake_ticks * time->seconds_per_tick * k_extra_shake_share_per_second;
				distance += slot->extra_shake_distance * fade;
				angle += slot->extra_shake_angle * fade;
				real left_motor = slot->extra_shake_left_motor;
				real right_motor = slot->extra_shake_right_motor;
				s_player_rumble_state *entry = &g_rumble_state->entries[local_index];
				entry->base_left_motor = left_motor;
				entry->base_right_motor = right_motor;
			}
			camera_shake_randomize_transform(&transform, distance, angle);
			matrix4x3_concatenate(matrix, &transform, matrix);
		}
	}
}
