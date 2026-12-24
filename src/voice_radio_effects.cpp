// @flags /O2 /arch:SSE /Gr
/* The radio of the voice chat: a local player talks to the rest of the team over it after pressing a talk
   button. This file starts and ends the talks, plays the radio sounds, finds who receives a talk, and works
   out how loud a voice in the world is at each speaker. */

#include "base_definitions.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include "network_voice.h"
#include "network_configuration_records.h"
#include "local_cameras.h"
#include "matrix_products.h"
#include <math.h>

/* a sound to play with a label, which is a string handle */
struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	char const *variant;
};

long sound_play_nonspatial_with_label(s_sound_label_play const *play);
long sound_play_nonspatial(real scale, long tag_index);

/* the controller of a session player, or NONE */
long voice_get_player_unknown14(long index);

bool player_slot_can_use_voice(long index);

/* The multiplayer globals supply sound 0 for the start of a transmission, 1 for the end and 2 for
   a transmission cut short by death. */
struct s_voice_radio_effect
{
	long unknown0;
	long sound_index;
};

struct s_voice_radio_effects
{
	byte unknown00[0x90];
	long count;
	s_voice_radio_effect *effects;
};

/* This is the same object as s_voice_player_settings in globals.h. Each local_masks entry marks the
   remote recipients of one local player's radio transmission. Each recent_times entry records the last
   tick a radio route was requested for that talker. The two talk timers record the start and the last
   button or speech activity in game ticks. Zero means the timer is clear. */
class c_voice_observer
{
public:
	void play_sound(long player_index, long tag_index);
	void play_radio_effect(long player_index, long radio_effect_index);

	byte unknown000[0x44];
	dword local_masks[16];
	byte unknown084[0x148 - 0x84];
	long recent_times[16];
	long distance_volume;
	long directional_volume;
	bool linear_gain;
	byte unknown191[3];
	long talk_times[16];
	long last_talk_times[16];
};

static inline bool voice_available(void)
{
	return g_voice_globals.initialized && g_voice_xhv.initialized;
}

// A local player needs voice permission and an output setting other than 3 (off).
// The sound uses the controller label if the player's voice bit is set and output is not forced to
// the speakers (state 1). Otherwise it plays without a label.
// @retail 0x57530
void c_voice_observer::play_sound(long player_index, long tag_index)
{
	long controller_index = voice_get_player_unknown14(player_index);

	if (controller_index != NONE)
	{
		long state = 0;
		if (voice_available())
			state = g_voice_globals.port_states[controller_index];
		long mask = 0;
		if (voice_available())
			mask = g_voice_globals.voice_enabled_mask;
		if (state != 3 && player_slot_can_use_voice(controller_index))
		{
			if (state != 1 && (mask & (1 << player_index)))
			{
				long label;
				long index = voice_get_player_unknown14(player_index);
				if (index == NONE)
					return;
				switch (index)
				{
				case 0:
					label = 0x14000140;
					break;
				case 1:
					label = 0x14000141;
					break;
				case 2:
					label = 0x14000142;
					break;
				case 3:
					label = 0x14000143;
					break;
				default:
					__assume(0);
				}
				s_sound_label_play play;
				play.tag_index = tag_index;
				play.scale = 1.0f;
				play.variant = NULL;
				play.label = label;
				sound_play_nonspatial_with_label(&play);
			}
			else
			{
				sound_play_nonspatial(1.0f, tag_index);
			}
		}
	}
}

// Plays one of the radio sounds of the multiplayer globals for a local player, if there is one.
// @retail 0x574e0
void c_voice_observer::play_radio_effect(long player_index, long radio_effect_index)
{
	s_voice_radio_effects *effects = *(s_voice_radio_effects **)(g_tag_instances[g_globals_tag->index & 0xffff].bytes + 0xc);

	if (radio_effect_index < effects->count)
	{
		long sound_index = effects->effects[radio_effect_index].sound_index;
		if (sound_index != NONE)
			play_sound(player_index, sound_index);
	}
}

/* The radio time limit runs from the start of the transmission and defaults to 10 seconds. */
// @retail 0x57790
bool voice_observer_talked_recently(c_voice_observer *observer, long player_index)
{
	long time = observer->talk_times[player_index];

	if (time)
	{
		s_game_time_globals *game_time = g_game_time_globals;
		real seconds = (real)(dword)(game_time->game_time - time) * game_time->rate;
		if (g_network_configuration.maximum_radio_talk_time > seconds)
			return true;
	}
	return false;
}

bool voice_player_is_alive(long player_index);
bool voice_player_is_speaking(long player);

// Either button starts a transmission. Holding it or speaking resets the silence timer.
// Silence, the time limit or a failed voice_player_is_alive check ends the transmission.
// At the time limit the player must release both buttons before starting again.
// @retail 0x57620
void voice_observer_update_talk_button(c_voice_observer *observer, long player, short controller)
{
	short const *controller_reference = &controller;
	s_input_state *input = 0;
	if (g_input_globals.gamepads[*controller_reference])
		input = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state : &g_input_globals.gamepad_states[*controller_reference];
	if (input)
	{
		bool unavailable = !voice_player_is_alive(player);
		long start = observer->talk_times[player];
		long now = g_game_time_globals->game_time;
		bool started = start != 0;
		bool pressed = input->values[5] > 0 || input->values[8] > 0;
		if (!started)
		{
			if (pressed && !unavailable)
			{
				observer->play_radio_effect(player, 0);
				observer->talk_times[player] = now;
				observer->last_talk_times[player] = now;
			}
		}
		else if ((real)(now - start) * g_game_time_globals->rate >= g_network_configuration.maximum_radio_talk_time || unavailable)
		{
			if (observer->last_talk_times[player])
			{
				observer->play_radio_effect(player, 1);
				observer->last_talk_times[player] = 0;
			}
			if (!pressed)
				observer->talk_times[player] = 0;
		}
		else if (pressed || voice_player_is_speaking(player))
			observer->last_talk_times[player] = now;
		else if ((real)(now - observer->last_talk_times[player]) * g_game_time_globals->rate >= g_network_configuration.radio_silence_time)
		{
			observer->play_radio_effect(player, 1);
			observer->talk_times[player] = 0;
			observer->last_talk_times[player] = 0;
		}
	}
}

void *voice_get_membership(void);
dword voice_get_local_player_mask(void);
bool voice_player_is_in_world(long player_index);
bool voice_players_on_same_side(long player, long other);
bool voice_test_mute_mask(long port, long bit);

// When voice chat considers a remote player dead, play the cutoff sound for local players on the
// same side if the last radio request was less than 0.3 seconds ago. A mute in either direction
// suppresses the sound. The test also accepts a cleared timestamp in the first 0.3 seconds of play.
// @retail 0x56f60
void __stdcall voice_observer_play_death_cutoff(c_voice_observer *observer)
{
	dword mask = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			mask = *(dword *)(membership + 0x10d0);
	}
	dword local_mask = voice_get_local_player_mask();
	for (long player = 0; player < 16; player++)
	{
		if ((mask & (1 << player)) && !(local_mask & (1 << player)) &&
			voice_player_is_in_world(player) && !voice_player_is_alive(player) &&
			0.3f > (g_game_time_globals->game_time - observer->recent_times[player]) * g_game_time_globals->rate)
		{
			for (long local = 0; local < 16; local++)
			{
				if ((mask & (1 << local)) && (local_mask & (1 << local)) &&
					voice_player_is_in_world(local) && voice_players_on_same_side(local, player) &&
					!voice_test_mute_mask(local, player) && !voice_test_mute_mask(player, local))
					observer->play_radio_effect(local, 2);
			}
			observer->recent_times[player] = 0;
		}
	}
}

#include <string.h>

byte *voice_get_world_player(long player_index);
bool session_user_has_ui_focus(long controller_id);

// Updates the radio talk of each local player and finds the remote players on the same side who receive it.
// Nobody receives the talk of a player who is in the user interface, and the talk buttons are not read then.
// @retail 0x57360
void __stdcall voice_observer_update_local_talkers(c_voice_observer *observer)
{
	dword local_mask = voice_get_local_player_mask();
	byte *players = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = membership + 0x10d4;
	}
	memset(observer->local_masks, 0, sizeof(observer->local_masks));
	if (players)
	{
		dword mask = 0;
		if (voice_available())
		{
			byte *membership = (byte *)voice_get_membership();
			if (membership)
				mask = *(dword *)(membership + 0x10d0);
		}
		dword enabled = 0;
		if (voice_available())
			enabled = g_voice_globals.voice_enabled_mask;
		for (long local = 0; local < 16; local++)
		{
			if ((local_mask & (1 << local)) && (enabled & (1 << local)) && voice_player_is_in_world(local))
			{
				byte *player = voice_get_world_player(local);
				if (player)
				{
					long controller = *(long *)(player + 0x24);
					if (controller != NONE)
					{
					short slot = *(short *)(player + 0x28);
					if (slot != NONE && !session_user_has_ui_focus(slot))
					{
						voice_observer_update_talk_button(observer, local, (short)controller);
						if (voice_observer_talked_recently(observer, local))
						{
							for (long other = 0; other < 16; other++)
							{
								if ((mask & (1 << other)) && !(local_mask & (1 << other)) && voice_player_is_in_world(other))
								{
									if (voice_players_on_same_side(local, other))
										observer->local_masks[local] |= 1 << other;
									else
										observer->local_masks[local] &= ~(1 << other);
								}
							}
						}
					}
					}
				}
			}
		}
	}
}

byte *voice_get_world_player(long player_index);
real vector3f_normalize_get_length(vector3f *vector);
void sound_get_five_speaker_gains(point3f const *direction, real *gains, bool linear);

// Gets how far voices carry in the world: the range of the motion sensor, or 8 units without its settings.
static __forceinline real voice_get_proximity_range(void)
{
 real result = 8.f;
 if (g_hud_tag_settings)
  result = g_hud_tag_settings->motion_sensor_range;
 return result;
}

static __forceinline point3f point3f_duplicate(const point3f *source)
{
 point3f result = *source;
 return result;
}

static __forceinline real vector_length_from_components(real z, real y, real x)
{
 return sqrtf(z * z + y * y + x * x);
}

// Keeps the four strongest speaker gains and clamps volumes to -10000 through 0 hundredths of a decibel.
// Without an active camera only the center speaker plays at full volume.
// @retail 0x586f0
void voice_observer_compute_mix_bins(long player, c_voice_observer *observer, long *count, DSMIXBINVOLUMEPAIR *bins, const point3f *position)
{
 byte *world_player = voice_get_world_player(player);
 if (world_player && *(short *)(world_player + 0x28) != NONE)
 {
  s_local_camera *camera = local_camera_get(*(short *)(world_player + 0x28));
  if (camera && camera->active)
  {
   long smallest = 0;
   long used = 0;
   point3f local;
   matrix4x3_unapply_point((const transform4x3f *)((const byte *)camera + 8), position, &local);
   point3f direction = point3f_duplicate(&local);
   real distance = vector_length_from_components(direction.z, direction.y, direction.x);
   real range = voice_get_proximity_range();
   // The base volume change per unit is distance_volume / (range + 1.5).
   // Beyond the range each extra unit also adds 150 * distance_volume / range.
   real attenuation;
   if (distance > range)
   {
    real beyond = distance - (voice_get_proximity_range());
    real divisor = voice_get_proximity_range();
    real extra_divisor = voice_get_proximity_range();
    attenuation = ((real)observer->distance_volume * distance) / (divisor + 1.5f) + ((real)observer->distance_volume / extra_divisor) * beyond * 150.f;
   }
   else
    attenuation = ((real)observer->distance_volume * distance) / ((voice_get_proximity_range()) + 1.5f);
   vector3f_normalize_get_length((vector3f *)&direction);
   real gains[5];
   sound_get_five_speaker_gains(&direction, gains, observer->linear_gain);
   real compact[4];
   real minimum = gains[0];
   for (long i = 0; i < 5; i++)
   {
    if (minimum > gains[i])
    {
     minimum = gains[i];
     smallest = i;
    }
   }
   if (smallest != 0) { compact[used] = gains[0]; bins[used++].dwMixBin = 0; }
   if (smallest != 1) { compact[used] = gains[1]; bins[used++].dwMixBin = 1; }
   if (smallest != 2) { compact[used] = gains[2]; bins[used++].dwMixBin = 4; }
   if (smallest != 3) { compact[used] = gains[3]; bins[used++].dwMixBin = 5; }
   if (smallest != 4) { compact[used] = gains[4]; bins[used++].dwMixBin = 2; }
   for (long j = 0; j < 4; j++)
   {
    long directional = (long)((1.f - compact[j]) * (real)observer->directional_volume);
    long volume = (long)((real)directional + attenuation);
    if (volume < -10000) volume = -10000;
    else volume &= (long)(volume > 0) - 1;
    bins[j].lVolume = volume;
   }
   *count = 4;
   return;
  }
 }
 bins[0].lVolume = 0;
 bins[0].dwMixBin = 2;
 *count = 1;
}
