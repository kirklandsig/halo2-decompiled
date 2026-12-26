// @flags /O2 /arch:SSE /Gr
/* The radio of the voice chat: a local player talks to the rest of the team over it after pressing a talk
   button. This file starts and ends the talks, plays the radio sounds, finds who receives a talk, and works
   out how loud a voice in the world is at each speaker. */

#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include "network_voice.h"
#include "network_configuration_records.h"
#include "local_cameras.h"
#include "matrix_products.h"
#include <math.h>
#include "voice_radio_effects.h"
#include "sound_play_requests.h"
#include "player_slot_state.h"
#include "record_pool.h"
#include "window_manager.h"
#include "render_light_setup.h"
#include "sound_speaker_gains.h"
#include "sound_mixbins.h"
#include "network_session_records.h"
#include <stddef.h>

/* a sound to play with a label, which is a string handle */
struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	char const *variant;
};

enum
{
	/* Read White and D-pad up directly, independently of the player's button layout. */
	k_talk_button = 5,
	k_alternate_talk_button = 8,
	k_local_camera_matrix_offset = 8,       /* s_local_camera_matrix_view in sound_script_playback.cpp */
	/* the labels of the playback settings for the headset of each controller, as string handles */
	_platform_playback_headset_1 = 0x14000140,
	_platform_playback_headset_2 = 0x14000141,
	_platform_playback_headset_3 = 0x14000142,
	_platform_playback_headset_4 = 0x14000143
};
#define k_radio_cutoff_seconds 0.3f

/* the controller of a session player, or NONE */
long voice_get_player_controller_index(long index);

/* The radio sounds of the multiplayer globals. */
enum e_voice_radio_sound
{
	_voice_radio_sound_start,
	_voice_radio_sound_end,
	_voice_radio_sound_cut_off      /* by the death of the talker */
};

struct s_voice_radio_effect
{
	long unknown00;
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
	dword local_masks[k_maximum_voice_players];
	byte unknown084[0x148 - 0x84];
	long recent_times[k_maximum_voice_players];
	long distance_volume;
	long directional_volume;
	bool linear_gain;
	byte unknown191[3];
	long talk_times[k_maximum_voice_players];
	long last_talk_times[k_maximum_voice_players];
};

static inline bool voice_available(void)
{
	return g_voice_globals.initialized && g_voice_xhv.initialized;
}

// Skip the sound if voice is off or the controller lacks permission. Use the controller's headset label
// when the player's voice is enabled and the output is not set to speakers. Otherwise use the speakers.
// @retail 0x57530
void c_voice_observer::play_sound(long player_index, long tag_index)
{
	long controller_index = voice_get_player_controller_index(player_index);

	if (controller_index != NONE)
	{
		long state = 0;
		if (voice_available())
			state = g_voice_globals.port_states[controller_index];
		long mask = 0;
		if (voice_available())
			mask = g_voice_globals.voice_enabled_mask;
		if (state != _voice_output_off && player_slot_can_use_voice(controller_index))
		{
			if (state != _voice_output_speakers && (mask & (1 << player_index)))
			{
				long label;
				long index = voice_get_player_controller_index(player_index);
				if (index == NONE)
					return;
				switch (index)
				{
				case 0:
					label = _platform_playback_headset_1;
					break;
				case 1:
					label = _platform_playback_headset_2;
					break;
				case 2:
					label = _platform_playback_headset_3;
					break;
				case 3:
					label = _platform_playback_headset_4;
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
		real seconds = (real)(dword)(game_time->game_time - time) * game_time->seconds_per_tick;
		if (g_network_configuration.maximum_radio_talk_time > seconds)
			return true;
	}
	return false;
}

// Either button starts a transmission. Holding it or speaking resets the silence timer.
// Silence, the time limit or a failed voice_player_is_alive check ends the transmission.
// At the time limit the player must release both buttons before starting again.
// @retail 0x57620
void voice_observer_update_talk_button(c_voice_observer *observer, long player, short controller)
{
	short const *controller_reference = &controller;
	s_input_state *input = 0;
	if (g_input_globals.gamepads[*controller_reference])
		input = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state :
			&g_input_globals.gamepad_states[*controller_reference];
	if (input)
	{
		bool unavailable = !voice_player_is_alive(player);
		long start = observer->talk_times[player];
		long now = g_game_time_globals->game_time;
		bool started = start != 0;
		bool pressed = input->values[k_talk_button] > 0 || input->values[k_alternate_talk_button] > 0;
		if (!started)
		{
			if (pressed && !unavailable)
			{
				observer->play_radio_effect(player, _voice_radio_sound_start);
				observer->talk_times[player] = now;
				observer->last_talk_times[player] = now;
			}
		}
		else if ((real)(now - start) * g_game_time_globals->seconds_per_tick >=
			g_network_configuration.maximum_radio_talk_time || unavailable)
		{
			if (observer->last_talk_times[player])
			{
				observer->play_radio_effect(player, _voice_radio_sound_end);
				observer->last_talk_times[player] = 0;
			}
			if (!pressed)
				observer->talk_times[player] = 0;
		}
		else if (pressed || voice_player_is_speaking(player))
			observer->last_talk_times[player] = now;
		else if ((real)(now - observer->last_talk_times[player]) * g_game_time_globals->seconds_per_tick >=
			g_network_configuration.radio_silence_time)
		{
			observer->play_radio_effect(player, _voice_radio_sound_end);
			observer->talk_times[player] = 0;
			observer->last_talk_times[player] = 0;
		}
	}
}

// When voice chat considers a remote player dead, play the cutoff sound for local players on the
// same side if the last radio request was less than 0.3 seconds ago. A mute in either direction suppresses
// the sound. A cleared timestamp also passes during the first 0.3 seconds of play.
// @retail 0x56f60
void __stdcall voice_observer_play_death_cutoff(c_voice_observer *observer)
{
	dword mask = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			mask = *(dword *)(membership + offsetof(s_network_session_membership, player_mask));
	}
	dword local_mask = voice_get_local_player_mask();
	for (long player = 0; player < k_maximum_voice_players; player++)
	{
		if ((mask & (1 << player)) && !(local_mask & (1 << player)) &&
			voice_player_is_in_world(player) && !voice_player_is_alive(player) &&
			k_radio_cutoff_seconds > (g_game_time_globals->game_time - observer->recent_times[player]) *
				g_game_time_globals->seconds_per_tick)
		{
			for (long local = 0; local < k_maximum_voice_players; local++)
			{
				if ((mask & (1 << local)) && (local_mask & (1 << local)) &&
					voice_player_is_in_world(local) && voice_players_on_same_side(local, player) &&
					!voice_player_is_muted(local, player) && !voice_player_is_muted(player, local))
					observer->play_radio_effect(local, _voice_radio_sound_cut_off);
			}
			observer->recent_times[player] = 0;
		}
	}
}

#include <string.h>

// Builds each local talker's mask of remote radio listeners on the same side. While the user interface
// has focus, leave that mask empty and skip the buttons. Nearby chat has its own mask.
// @retail 0x57360
void __stdcall voice_observer_update_local_talkers(c_voice_observer *observer)
{
	dword local_mask = voice_get_local_player_mask();
	byte *players = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = membership + offsetof(s_network_session_membership, players);
	}
	memset(observer->local_masks, 0, sizeof(observer->local_masks));
	if (players)
	{
		dword mask = 0;
		if (voice_available())
		{
			byte *membership = (byte *)voice_get_membership();
			if (membership)
				mask = *(dword *)(membership + offsetof(s_network_session_membership, player_mask));
		}
		dword enabled = 0;
		if (voice_available())
			enabled = g_voice_globals.voice_enabled_mask;
		for (long local = 0; local < k_maximum_voice_players; local++)
		{
			if ((local_mask & (1 << local)) && (enabled & (1 << local)) && voice_player_is_in_world(local))
			{
				s_player_datum *player = (s_player_datum *)voice_get_world_player(local);
				if (player)
				{
					long controller = player->controller_index;
					if (controller != NONE)
					{
						short slot = player->user_index;
						if (slot != NONE && !session_user_has_ui_focus(slot))
						{
							voice_observer_update_talk_button(observer, local, (short)controller);
							if (voice_observer_talked_recently(observer, local))
							{
								for (long other = 0; other < k_maximum_voice_players; other++)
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

// Voices fade much faster beyond the motion sensor range, which defaults to 8 world units.
// voice_player_settings_update_proximity allows listeners another 1.5 units beyond that range.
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
void voice_observer_compute_mix_bins(long listener_index, c_voice_observer *observer, long *count, DSMIXBINVOLUMEPAIR *bins, const point3f *talker_position)
{
	s_player_datum *world_player = (s_player_datum *)voice_get_world_player(listener_index);
	if (world_player && world_player->user_index != NONE)
	{
		s_local_camera *camera = local_camera_get(world_player->user_index);
		if (camera && camera->active)
		{
			long smallest = 0;
			long used = 0;
			point3f local;
			matrix4x3_unapply_point((const transform4x3f *)((const byte *)camera + k_local_camera_matrix_offset), talker_position, &local);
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
				attenuation = ((real)observer->distance_volume * distance) / (divisor + 1.5f) +
					((real)observer->distance_volume / extra_divisor) * beyond * 150.f;
			}
			else
				attenuation = ((real)observer->distance_volume * distance) / ((voice_get_proximity_range()) + 1.5f);
			vector3f_normalize_get_length((vector3f *)&direction);
			real gains[k_sound_speaker_count];
			sound_get_five_speaker_gains(&direction, gains, observer->linear_gain);
			real compact[k_sound_speaker_count - 1];
			real minimum = gains[0];
			for (long i = 0; i < k_sound_speaker_count; i++)
			{
				if (minimum > gains[i])
				{
					minimum = gains[i];
					smallest = i;
				}
			}
			if (smallest != _sound_speaker_front_left)
			{
				compact[used] = gains[_sound_speaker_front_left];
				bins[used++].dwMixBin = _mixbin_direct_front_left;
			}
			if (smallest != _sound_speaker_front_right)
			{
				compact[used] = gains[_sound_speaker_front_right];
				bins[used++].dwMixBin = _mixbin_direct_front_right;
			}
			if (smallest != _sound_speaker_rear_left)
			{
				compact[used] = gains[_sound_speaker_rear_left];
				bins[used++].dwMixBin = _mixbin_direct_rear_left;
			}
			if (smallest != _sound_speaker_rear_right)
			{
				compact[used] = gains[_sound_speaker_rear_right];
				bins[used++].dwMixBin = _mixbin_direct_rear_right;
			}
			if (smallest != _sound_speaker_center)
			{
				compact[used] = gains[_sound_speaker_center];
				bins[used++].dwMixBin = _mixbin_center;
			}
			for (long j = 0; j < k_sound_speaker_count - 1; j++)
			{
				long directional = (long)((1.f - compact[j]) * (real)observer->directional_volume);
				long volume = (long)((real)directional + attenuation);
				if (volume < -10000)
					volume = -10000;
				else
					volume &= (long)(volume > 0) - 1;       /* Clamp positive volumes to zero. */
				bins[j].lVolume = volume;
			}
			*count = k_sound_speaker_count - 1;
			return;
		}
	}
	bins[0].lVolume = 0;
	bins[0].dwMixBin = _mixbin_center;
	*count = 1;
}
