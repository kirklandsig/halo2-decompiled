// @flags /O2 /Ob1 /arch:SSE /Gr
/* The effects that change what a player sees: the fade of the whole screen to or from a color, the flash of
   color, the kick and the shake of the camera with damage, and the shake that scripts start, with their
   rumble. The global s_game_speed holds one s_speed_slot per local player. */

#include "projection_storage.h"

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include <math.h>
#include <string.h>
#include "sound_sources.h"
#include "vector_angles.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "axis_rotation.h"

/* The settings of a kick (s_speed_bounds) in kick_parameters: 0 is the curve of the fade, 1 the angle and 2
   the distance along the direction of the kick; lower and upper are the bounds of the random offset to the
   side. The settings of a shake (s_speed_values): value 0 is the duration in seconds, 1 the curve of the
   fade, 2 the distance, 3 the angle, 4 the curve of the wave, 5 the period of the wave in seconds and 6 the
   share of the wave in the strength. The damage indicators (decay): 0 above, 1 left, 2 below, 3 right. */

/* The color that lies over the screen now. amount is its strength from 0 to 1, and shake the color: scale is
   alpha and vector red, green and blue. */
struct s_speed_result
{
	long type;
	real amount;
	s_speed_shake shake;
};

byte g_screen_fade_uses_scenario_color;
short g_camera_effects_flash_type_table[7] = { 0, 1, 2, 3, 4, 5, 6 };

/* The names of the seven camera modes. They are stored in this way to match the original's data. */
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

char const *g_camera_mode_name_table[7] =
{
	g_camera_following_mode_name,
	g_camera_mode_name_storage.orbiting,
	g_camera_mode_name_storage.flying,
	g_camera_mode_name_storage.editor,
	g_camera_mode_name_storage.player_view,
	g_camera_mode_name_storage.camera,
	g_camera_mode_name_storage.synchronized_camera,
};

real curve_evaluate_transition(real x, short curve);
real vector3f_normalize_get_length(vector3f *v);
vector3f *random_unit_vector(dword *seed, vector3f *result);

static __forceinline bool local_player_present(long index)
{
	bool result = false;

	if (index != NONE)
		result = g_local_player_assignments->entries[index] != NONE;
	return result;
}

// Runs the effects for one tick. The damage indicators of each local player fade in about a quarter second,
// and players who are not there lose their effects. damage_direction_intensity is a byte that can wrap around
// below zero, as in the original.
// @retail 0x153950
void camera_effects_update(void)
{
	s_game_speed *speed = g_camera_effects_globals;
	long index;

	if (speed->duration != NONE && g_game_time_globals->game_time - speed->start_time > speed->duration && !speed->reverse)
	{
		speed->duration = NONE;
	}
	if (speed->flags & 1)
	{
		if (speed->remaining_fade_ticks > 0)
		{
			speed->remaining_fade_ticks--;
		}
		else if (speed->flags & 2)
		{
			speed->flags &= ~1;
			g_rumble_state->shake_scale = 0.0f;
			g_rumble_state->shake_left_motor = 0.0f;
			g_rumble_state->shake_right_motor = 0.0f;
		}
	}

	for (index = 0; index < 4; index++)
	{
		if (local_player_present(index))
		{
			s_speed_slot *slot = speed->slots + index;
			long decay = 255 / real_to_long((real)g_game_time_globals->ticks_per_second * 0.25f);
			long i;

			i = 0;
			do
			{
				if (slot->decay[i] > 0)
				{
					slot->decay[i] = (byte)(slot->decay[i] - decay < 0 ? 0 : slot->decay[i] - decay);
				}
				i++;
			}
			while (i < 4);
			if (slot->damage_direction_intensity > 0)
			{
				slot->damage_direction_intensity -= decay;
			}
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
			if (slot->shake_fade_ticks > 0)
			{
				slot->shake_fade_ticks--;
				if (slot->shake_fade_ticks == 0)
				{
					g_rumble_state->entries[index].base_left_motor = 0.0f;
					g_rumble_state->entries[index].base_right_motor = 0.0f;
					memset(slot->rumble_and_shake, 0, sizeof(slot->rumble_and_shake));
				}
			}
		}
		else
		{
			long i;

			memset(&speed->slots[index], 0, sizeof(s_speed_slot));
			memset(&g_rumble_state->entries[index], 0, sizeof(s_speed_table_entry));
			for (i = 0; i < 8; i++)
			{
				g_rumble_state->entries[index].items[i].a = NONE;
				g_rumble_state->entries[index].items[i].b = NONE;
				g_rumble_state->entries[index].items[i].scale = 1.0f;
			}
		}
	}
}

void screen_fade_to_color(short seconds, real x, real y, real z);

// Clears all effects for a new map. A campaign map starts with the screen all white if flag 0x80 of
// the scenario is set, or else all black.
// @retail 0x1538b0
void camera_effects_initialize(void)
{
	s_game_speed *speed = g_camera_effects_globals;

	memset(speed, 0, sizeof(*speed));
	speed->duration = NONE;
	speed->time2c = g_game_time_globals->game_time;
	g_screen_fade_uses_scenario_color = false;
	g_screen_fade_color = *g_color_rgb_black;
	if (g_current_game_options->state == 1)
	{
		if (g_scenario->flags & 0x80)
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

// @retail 0x153b80
void camera_effects_clear_flash(long index)
{
	if (index != NONE)
	{
		s_speed_slot *slot = (g_camera_effects_globals)->slots + index;

		memset(&slot->request, 0, sizeof(s_speed_request));
		slot->flash_ticks = 0;
		slot->has_new_flash = 0;
	}
}

void camera_effects_request_flash(s_speed_request *request, s_speed_slot *slot, real scale);
void camera_effects_request_shake(s_speed_values *values, s_speed_slot *slot, real priority);

// Warns a player who blocks a teleporter, before the damage that follows after three seconds: a white flash,
// a shake and rumble that grow with scale, the part of that time that has passed. It is called each tick.
// @retail 0x153bd0
void camera_effects_warn_of_damage(long index, real scale)
{
	if (index != NONE)
	{
		s_speed_slot *slot = &g_camera_effects_globals->slots[index];
		s_speed_request request;
		s_speed_values values;

		memset(&request, 0, sizeof(request));
		memset(&values, 0, sizeof(values));

		values.value[2] = scale * 0.01;
		values.value[0] = 1.0f;
		values.value[5] = 1.0f;
		request.type = 1;
		request.priority = 2;
		request.duration = 1.0f;
		request.amount = scale;
		request.shake = *(s_speed_shake const *)g_color_argb_white;
		s_speed_table_entry *entry = &g_rumble_state->entries[index];
		entry->base_left_motor = scale;
		entry->base_right_motor = scale;
		camera_effects_request_flash(&request, slot, scale);
		camera_effects_request_shake(&values, slot, scale);
	}
}

// Stops the steady rumble of a player, which camera_effects_warn_of_damage starts.
// @retail 0x153cd0
void rumble_reset_motor_levels(long player_index)
{
	long index = *(short *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x28);

	if (index != NONE)
	{
		s_speed_table_entry *entry = g_rumble_state->entries + index;

		entry->base_left_motor = 0.0f;
		entry->base_right_motor = 0.0f;
	}
}

// Fades from a color back to the game. x, y and z are red, green and blue, and seconds is in thirtieths of a
// second.
// @retail 0x154220
void screen_fade_from_color(real x, short seconds, real y, real z)
{
	s_game_time_globals *time = g_game_time_globals;
	s_game_speed *speed;
	real scaled;

	g_screen_fade_color.x = x;
	g_screen_fade_color.y = y;
	g_screen_fade_color.z = z;
	scaled = (real)seconds * (1.0f / 30.0f);
	scaled = scaled * (real)time->ticks_per_second;
	long ticks = real_to_long(scaled);
	speed = g_camera_effects_globals;
	speed->duration = (short)ticks;
	speed->reverse = false;
	speed->start_time = time->game_time;
	g_screen_fade_uses_scenario_color = false;
}

// Fades to a color and stays there. The duration in thirtieths of a second comes before the RGB values.
// A map that still uses the scenario color keeps that color until screen_fade_from_color clears the flag.
// @retail 0x1542a0
void screen_fade_to_color(short seconds, real x, real y, real z)
{
	s_game_time_globals *time = g_game_time_globals;
	s_game_speed *speed;
	real scaled;

	g_screen_fade_color.x = x;
	g_screen_fade_color.y = y;
	g_screen_fade_color.z = z;
	scaled = (real)seconds * (1.0f / 30.0f);
	scaled = scaled * (real)time->ticks_per_second;
	long ticks = real_to_long(scaled);
	speed = g_camera_effects_globals;
	speed->duration = (short)ticks;
	speed->reverse = true;
	speed->start_time = time->game_time;
}

// Gets the color over the screen of a local player and its strength. The fade of the whole screen goes before
// the flash of the player.
// @retail 0x154310
void screen_fade_evaluate(long index, s_speed_result *result)
{
	s_game_speed *speed = g_camera_effects_globals;

	result->amount = 0.0f;
	if (speed->duration != NONE)
	{
		real t;

		result->type = 1;
		if (g_screen_fade_uses_scenario_color)
		{
			if (g_scenario->flags & 0x80)
			{
				*(point3f *)&result->shake.vector = *g_color_rgb_white;
			}
			else
			{
				*(point3f *)&result->shake.vector = *g_color_rgb_black;
			}
		}
		else
		{
			*(point3f *)&result->shake.vector = g_screen_fade_color;
		}
		result->shake.scale = 1.0f;
		if (speed->duration > 0)
		{
			t = (real)(g_game_time_globals->game_time - speed->start_time) / (real)speed->duration;
			if (0.0f > t)
				t = 0.0f;
			else if (t > 1.0f)
				t = 1.0f;
			t = curve_evaluate_transition(t, 5);
		}
		else
		{
			t = 1.0f;
		}
		result->amount = t;
		if (!speed->reverse)
		{
			result->amount = 1.0f - t;
		}
		result->amount = (0.0f > result->amount) ? 0.0f : ((result->amount > 1.0f) ? 1.0f : result->amount);
	}
	else if (index != NONE)
	{
		s_speed_slot *slot = speed->slots + index;

		if (slot->flash_ticks > 0 || (slot->flags & 1))
		{
			result->type = g_camera_effects_flash_type_table[slot->request.type];
			result->shake = slot->request.shake;
			if (slot->request.duration > 0.0f)
			{
				result->amount = curve_evaluate_transition((real)slot->flash_ticks / slot->request.duration, slot->request.curve) * slot->request.amount;
			}
			else
			{
				result->amount = slot->request.amount;
			}
			result->amount = (0.0f > result->amount) ? 0.0f : ((result->amount > 1.0f) ? 1.0f : result->amount);
		}
	}
}

// A nonzero angle sets a rotation about a random axis, resets scale to one and clears the position.
// A nonzero distance then sets the position along a random unit vector, even if the angle is zero.
// @retail 0x1544e0
void camera_shake_randomize_transform(transform4x3f *matrix, real distance, real angle)
{
	s_random_globals *random = g_random_seeds;

	if (angle != 0.0f)
	{
		vector3f axis;

		random_unit_vector(&random->seed, &axis);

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

		random_unit_vector(&random->seed, &v);
		matrix->position.x = v.i * distance;
		matrix->position.y = v.j * distance;
		matrix->position.z = v.k * distance;
	}
}

union vector2f;
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);

// Starts a screen flash for a local player, with its strength multiplied by scale. It does nothing for type
// 0, or while a flash of higher priority has more time left than the new one lasts.
// @retail 0x154d70
void camera_effects_request_flash(s_speed_request *request, s_speed_slot *slot, real scale)
{
	s_game_time_globals *time = g_game_time_globals;

	if (slot->request.priority > request->priority && (real)slot->flash_ticks * time->rate > request->duration)
	{
		return;
	}
	if (g_camera_effects_flash_type_table[request->type] == 0)
	{
		return;
	}
	slot->request = *request;
	slot->request.duration = (real)time->ticks_per_second * slot->request.duration;
	slot->flash_ticks = (short)slot->request.duration;
	slot->request.amount = slot->request.amount * scale;
	slot->flags |= 1;
}

// Uses the horizontal angle from the player's facing to the hit direction and adds a random perpendicular
// offset. Higher priority wins, as does a longer duration at equal priority. The first test also accepts
// any duration in seconds greater than the remaining tick count, as in the original.
// @retail 0x154df0
void camera_effects_request_kick(long index, s_speed_bounds *bounds, s_speed_slot *slot, vector3f *direction, real priority)
{
	real timer = (real)slot->kick_ticks;

	if (bounds->duration > timer || priority > slot->kick_priority || (priority >= slot->kick_priority && bounds->duration > g_game_time_globals->rate * timer))
	{
		vector3f w;
		vector3f v;

		v = *direction;
		v.k = 0.0f;
		vector3f_normalize_get_length(&v);

		s_player_control_view *view = g_player_control_globals->entries + index;
		s_view_angles angles = view->angles;

		direction_from_angles(&w, angles.yaw, angles.pitch);
		w.k = 0.0f;
		vector3f_normalize_get_length(&w);

		if (fabs(length_sq3f(&v) - 1.0f) < 0.0001f && fabs(length_sq3f(&w) - 1.0f) < 0.0001f)
		{
			real angle = vector2f_signed_angle_between((vector2f const *)&w, (vector2f const *)&v);

			slot->bounds = *bounds;
			slot->kick_priority = priority;
			real duration = (real)g_game_time_globals->ticks_per_second * slot->bounds.duration;
			slot->bounds.duration = duration;
			slot->kick_ticks = (short)duration;
			slot->forward.i = (real)cos(angle);
			slot->forward.j = (real)sin(angle);
			slot->forward.k = 0.0f;

			real scale = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, slot->bounds.lower, slot->bounds.upper);
			real rotation = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, 0.0f, 6.2831855f);
			cross3f_staged(&slot->forward, g_real_math_up3d, &slot->vector);
			vector3f_normalize_get_length(&slot->vector);

			vector3f_rotate_about_axis(&slot->vector, &slot->forward, (real)sin(rotation), (real)cos(rotation));
			vector3f_scale(&slot->vector, scale, &slot->vector);
			slot->flags |= 2;
		}
	}
}

// Replaces the shake if the new one lasts longer than the time left or has higher priority.
// The duration test repeats to match the original's code.
// @retail 0x155240
void camera_effects_request_shake(s_speed_values *values, s_speed_slot *slot, real priority)
{
	s_game_time_globals *time = g_game_time_globals;

	if (values->value[0] > time->rate * (real)slot->shake_ticks || priority > slot->shake_priority || (priority >= slot->shake_priority && values->value[0] > time->rate * (real)slot->shake_ticks))
	{
		slot->shake_settings = *values;
		slot->shake_priority = priority;
		slot->shake_ticks = (short)real_to_long((real)time->ticks_per_second * slot->shake_settings.value[0]);
		slot->flags |= 4;
	}
}

struct s_object;
s_object *object_try_get(long index, dword mask);
point3f *object_get_world_position(long index, point3f *point);
void unit_locate_head(long index, point3f *point);
__declspec(noinline) s_player_state *camera_observer_player_get_view_state(long index);
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);
long sound_play_request(s_sound_request const *request, long tag_index);
void rumble_player_play_effect(long player_index, long definition_index, long effect_index, real scale);
void sound_effect_start_damage_track(long tag_index, long entry_index);

/* The flash and rumble that a damage effect gives a player. type says for whom: 0 a player with shields, 1
   one without, others both. */
struct s_damage_screen_response
{
    short type;
    short unknown02;
    s_speed_request request;
    byte unknown24[0x4c - 0x24];
};
/* the damage effect tag: its screen responses, camera kick, camera shake and sound */
struct s_damage_feedback_definition
{
    byte unknown00[0x14];
    dword flags;
    byte unknown18[0x6c - 0x18];
    long count;
    s_damage_screen_response *effects;
    s_speed_bounds bounds;
    s_speed_values values;
    byte unknowna8[4];
    long sound_index;
};

struct s_player_view_axes
{
	byte unknown00[0x20];
	vector3f forward;
	vector3f up;
};

// The first response matching the shields supplies rumble and sound. Flash color and timing are set
// here, with a blue flash for shields and red otherwise. Directional hits use the object in the second
// long of owner. Flag 0x100 lights only the lower indicator when that index is present.
// @retail 0x153d10
void __stdcall camera_effects_on_damage(long user_index, long tag_index, void *owner, void *direction, long unused, real scale, real priority, bool directional)
{
    long local_index = user_index;
    if (local_index == NONE)
        return;
    s_damage_feedback_definition *definition = (s_damage_feedback_definition *)g_tag_instances[tag_index & 0xffff].bytes;
    s_speed_slot *slot = &g_camera_effects_globals->slots[local_index];
    if (local_player_is_active(local_index))
    {
        long player_index = player_get_index(local_index);
        long unit_index = *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);
        if (unit_index != NONE)
        {
            byte *unit = *(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8);
            bool active = *(real *)(unit + 0xf0) > 0.0f;
            for (long i = 0; i < definition->count; i++)
            {
                s_damage_screen_response *effect = &definition->effects[i];
                if ((active && effect->type != 1) || (!active && effect->type != 0))
                {
                    if (effect->request.duration > 0.05f && effect->request.amount > 0.05f)
                    {
                        s_speed_request request = effect->request;
                        if (active)
                        {
                            request.shake.scale = 1.0f;
                            request.shake.vector.i = 0.0f;
                            request.shake.vector.j = 0.6f;
                            request.shake.vector.k = 0.8f;
                        }
                        else
                        {
                            request.shake.scale = 1.0f;
                            request.shake.vector.i = 1.0f;
                            request.shake.vector.j = 0.0f;
                            request.shake.vector.k = 0.0f;
                        }
                        if (request.duration > 0.5f && *(short *)(unit + 0x1fc) == NONE)
                        {
                            request.duration = 0.8f;
                            request.amount = 0.6f;
                            request.priority = 1;
                            request.type = 1;
                            request.curve = 1;
                        }
                        else
                        {
                            request.duration = active ? 0.2f : 0.3f;
                            request.amount = 0.3f;
                            request.priority = 1;
                            request.type = 1;
                            request.curve = 0;
                        }
                        camera_effects_request_flash(&request, slot, curve_evaluate_transition(scale, 2));
                    }
                    rumble_player_play_effect(local_index, tag_index, i, priority);
                    sound_effect_start_damage_track(tag_index, i);
                    break;
                }
            }
        }
    }
    camera_effects_request_kick(local_index, &definition->bounds, slot, (vector3f *)direction, priority);
    camera_effects_request_shake(&definition->values, slot, priority);
    if (definition->sound_index != NONE)
    {
        s_sound_request request;
        request.location.distance_mode = 0;
        request.location.flags = 0;
        ((byte *)&request.location)[3] = 0;
        request.location.scale = 1.0f;
        request.location.gain = 0;
        request.object_index = NONE;
        request.platform_playback = NONE;
        request.marker = NULL;
        request.source = NULL;
        request.variant = NULL;
        sound_play_request(&request, definition->sound_index);
    }
    if (directional && ((long *)owner)[1] != NONE)
    {
        if (definition->flags & 0x100)
        {
            slot->decay[2] = 0xff;
            return;
        }
        long unit_index;
        if (local_player_is_active(local_index))
        {
            long player = player_get_index(local_index);
            unit_index = *(long *)(g_player_records->data + (player & 0xffff) * 0x21c + 0x2c);
        }
        else
        {
            unit_index = NONE;
        }
        if (object_try_get(unit_index, 3) && object_try_get(((long *)owner)[1], (dword)NONE))
        {
            s_player_state *state = camera_observer_player_get_view_state(local_index);
            if (state)
            {
                point3f origin, target;
                unit_locate_head(unit_index, &origin);
                object_get_world_position(((long *)owner)[1], &target);
                s_player_view_axes *axes = (s_player_view_axes *)state;
                vector3f const *forward = &axes->forward;
                vector3f const *up = &axes->up;
                vector3f delta = { target.x - origin.x, target.y - origin.y, target.z - origin.z };
                vector3f cross;
                vector3f relative;
                /* The cross and dot products are written this way to match the original's code. */
                cross.i = axes->forward.j * axes->up.k - axes->forward.k * axes->up.j;
                cross.j = axes->forward.k * axes->up.i - axes->up.k * axes->forward.i;
                cross.k = (axes->forward.i * axes->up.j) - (forward->j * axes->up.i);
                relative.i = cross.k * delta.k + cross.j * delta.j + cross.i * delta.i;
                relative.j = forward->k * delta.k + forward->j * delta.j;
                relative.j += forward->i * delta.i;
                relative.k = up->k * delta.k + up->j * delta.j + up->i * delta.i;
                *(real *)((byte *)slot + 0x8c) = relative.i;
                *(real *)((byte *)slot + 0x90) = relative.k;
                *(real *)((byte *)slot + 0x94) = relative.j;
                slot->damage_direction_intensity = 0xff;
                if (vector3f_normalize_get_length(&relative) != 0.0f)
                {
                    if (fabs(relative.k) > 0.5f)
                    {
                        if (relative.k > 0.0f) slot->decay[0] = 0xff;
                        else slot->decay[2] = 0xff;
                    }
                    real angle = (real)atan2(relative.j, relative.i);
                    real absolute = (real)fabs(angle);
                    if (angle < 0.785398185f || angle > 2.356194496f)
                    {
                        if (absolute > 1.570796371f) slot->decay[1] = 0xff;
                        else slot->decay[3] = 0xff;
                    }
                }
            }
        }
    }
}

extern transform4x3f *g_real_math_identity_matrix4x3;
void matrix4x3_from_euler_angles(real a, real b, real c, transform4x3f *out);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
real curve_evaluate_periodic(short curve, real input);

/* A random number from 0 to 1. The cast is there to match the original's code. */
static inline real camera_shake_random_fraction(dword *seed)
{
	return (real)(_random(seed, 0, 0) * (1.f / 65535.f));
}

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

struct s_flag_word_bits
{
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word bit3 : 1;
	word bit4 : 1;
	word bit5 : 1;
	word bit6 : 1;
	word bit7 : 1;
	word bit8 : 1;
	word bit9 : 1;
	word bit10 : 1;
	word bit11 : 1;
	word bit12 : 1;
	word bit13 : 1;
	word bit14 : 1;
	word bit15 : 1;
};

// Moves the camera of a local player by its effects. While a script shakes the camera, the player's kick and
// shake are left out. New kicks and shakes use a multiplier of one. The script's strengths for x and
// y change places, as in the original.
// @retail 0x1546f0
void __stdcall camera_effects_apply_motion(long local_index, transform4x3f *matrix)
{
    if (local_index == NONE)
        return;
    s_game_speed *speed = g_camera_effects_globals;
    dword flags = speed->flags;
    if (flags & 1)
    {
        real amount = *(real *)&speed->shake_strength;
        transform4x3f transform = *g_real_math_identity_matrix4x3;
        if (speed->remaining_fade_ticks > 0)
        {
            if (flags & 2)
                amount *= (real)speed->remaining_fade_ticks / (real)speed->fade_duration_ticks;
            else
                amount *= 1.0f - (real)speed->remaining_fade_ticks / (real)speed->fade_duration_ticks;
        }
        if (0.0f > amount)
            amount = 0.0f;
        else if (amount > 1.0f)
            amount = 1.0f;
        s_random_globals *random = g_random_seeds;
        g_rumble_state->shake_scale = amount;
#if GAME_BUILD
        /* The original draws three random numbers before it reads any of them, so the three angles share the
           last one, and so do the three offsets. The PC version keeps that; the code below would give each
           axis a number of its own when built for the PC. */
        _random(&random->seed, 0, 0);
        _random(&random->seed, 0, 0);
        real shake = camera_shake_random_fraction(&random->seed) * 2.0f - 1.0f;
        matrix4x3_from_euler_angles(shake * speed->angles[0] * amount, shake * speed->angles[1] * amount,
            shake * speed->angles[2] * amount, &transform);
        point3f pos_offset;
        _random(&random->seed, 0, 0);
        _random(&random->seed, 0, 0);
        shake = camera_shake_random_fraction(&random->seed) * 2.0f - 1.0f;
        point3f_set_coordinates(&pos_offset, shake * speed->point.y * amount, shake * speed->point.x * amount,
            shake * speed->point.z * amount);
#else
        matrix4x3_from_euler_angles((camera_shake_random_fraction(&random->seed) * 2.0f - 1.0f) * speed->angles[0] * amount,
            (camera_shake_random_fraction(&random->seed) * 2.0f - 1.0f) * speed->angles[1] * amount,
            (camera_shake_random_fraction(&random->seed) * 2.0f - 1.0f) * speed->angles[2] * amount, &transform);
        point3f pos_offset;
        point3f_set_coordinates(&pos_offset, (camera_shake_random_fraction(&random->seed) * 2.0f - 1.0f) * speed->point.y * amount,
            (camera_shake_random_fraction(&random->seed) * 2.0f - 1.0f) * speed->point.x * amount,
            (camera_shake_random_fraction(&random->seed) * 2.0f - 1.0f) * speed->point.z * amount);
#endif
        real_point3d_set(&transform.position, pos_offset.x, pos_offset.y, pos_offset.z);
        matrix4x3_concatenate(matrix, &transform, matrix);
    }
    else
    {
        s_speed_slot *slot = &speed->slots[local_index];
        if (slot->kick_ticks > 0 || (slot->flags & 2))
        {
            s_speed_bounds *bounds = &slot->bounds;
            real amount;
            if (slot->flags & 2)
                amount = 1.0f;
            else
            {
                real duration = bounds->duration;
                real age = duration - (real)slot->kick_ticks;
                real priority = slot->kick_priority;
                word curve_type = *(word *)&bounds->kick_parameters[0];
                real curve_val = curve_evaluate_transition(1.0f - age / duration, (short)curve_type);
                amount = curve_val * priority;
            }
            transform4x3f transform;
            vector3f axis;
            cross3f(g_real_math_up3d, &slot->forward, &axis);
            matrix4x3_from_axis_angle(&transform, &axis, amount * bounds->kick_parameters[1]);
            real distance = bounds->kick_parameters[2] * amount;
            vector3f offset;
            offset.i = slot->forward.i * distance;
            offset.j = slot->forward.j * distance;
            offset.k = slot->forward.k * distance;
            transform.position.x = slot->vector.i * amount + offset.i;
            transform.position.y = slot->vector.j * amount + offset.j;
            transform.position.z = slot->vector.k * amount + offset.k;
            matrix4x3_concatenate(matrix, &transform, matrix);
        }
        if (slot->shake_ticks > 0 || (slot->flags & 4))
        {
            transform4x3f transform = *g_real_math_identity_matrix4x3;
            s_game_time_globals *time = g_game_time_globals;
            real amount;
            if (slot->flags & 4)
                amount = 1.0f;
            else
            {
                real duration = slot->shake_settings.value[0];
                real age = duration - (real)slot->shake_ticks * time->rate;
                real priority = slot->shake_priority;
                word curve_type = *(word *)&slot->shake_settings.value[1];
                real curve_val = curve_evaluate_transition(1.0f - age / duration, (short)curve_type);
                amount = curve_val * priority;
            }
            real elapsed = (slot->shake_settings.value[0] - (real)slot->shake_ticks * time->rate) / slot->shake_settings.value[5];
            real curve = curve_evaluate_periodic(*(short *)&slot->shake_settings.value[4], elapsed);
            real scale = (slot->shake_settings.value[6] * curve + (1.0f - slot->shake_settings.value[6])) * amount;
            real raw_distance = slot->shake_settings.value[2] * scale;
            real distance = raw_distance > 0.0f ? raw_distance : 0.0f;
            real raw_angle = slot->shake_settings.value[3] * scale;
            real angle = raw_angle > 0.0f ? raw_angle : 0.0f;
            if (slot->shake_fade_ticks > 0)
            {
                real fade = (real)slot->shake_fade_ticks * time->rate * 2.0f;
                distance += slot->rumble_and_shake[2] * fade;
                angle += slot->rumble_and_shake[3] * fade;
                real value80 = slot->rumble_and_shake[0];
                real value84 = slot->rumble_and_shake[1];
                s_speed_table_entry *entry = &g_rumble_state->entries[local_index];
                entry->base_left_motor = value80;
                entry->base_right_motor = value84;
            }
            camera_shake_randomize_transform(&transform, distance, angle);
            matrix4x3_concatenate(matrix, &transform, matrix);
        }
    }
}
