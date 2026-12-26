// @flags /O2 /arch:SSE /Gr
// White or D-pad up opens the team radio. Nearby voices also play through
// the speakers according to the talker's position relative to the listener.

#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "network_voice.h"
#include "network_configuration_records.h"
#include "local_cameras.h"
#include "matrix_products.h"
#include <math.h>
#include "voice_radio_effects.h"
#include "sound_play_requests.h"
#include "player_slot_state.h"
#include "window_manager.h"
#include "render_light_setup.h"
#include "sound_speaker_gains.h"
#include "sound_mixbins.h"
#include "network_session_records.h"
#include "multiplayer_starting_weapons.h"
#include "input_gamepads.h"
#include <string.h>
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
	k_minimum_volume = -10000, // Hundredths of a decibel
	/* the labels of the playback settings for the headset of each controller, as string handles */
	_platform_playback_headset_1 = 0x14000140,
	_platform_playback_headset_2 = 0x14000141,
	_platform_playback_headset_3 = 0x14000142,
	_platform_playback_headset_4 = 0x14000143
};
#define k_datum_index_mask 0xffff
#define k_radio_cutoff_seconds 0.3f
#define k_default_voice_range 8.f
#define k_voice_range_margin 1.5f
#define k_voice_attenuation_beyond_range 150.f

/* the controller of a session player, or NONE */
long voice_get_player_controller_index(long index);

/* The radio sounds of the multiplayer globals. */
enum e_voice_radio_sound
{
	_voice_radio_sound_start,
	_voice_radio_sound_end,
	_voice_radio_sound_cut_off      /* by the death of the talker */
};

// The voice router passes its player settings to the observer. Talk times
// are game ticks, with zero marking an idle timer.
class c_voice_observer : public s_voice_player_settings
{
public:
	void play_sound(long player_index, long tag_index);
	void play_radio_effect(long player_index, long radio_effect_index);
};
CHECK_SIZE(c_voice_observer, sizeof(s_voice_player_settings));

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
		long output = _voice_output_automatic;
		if (voice_available())
			output = g_voice_globals.port_states[controller_index];
		long enabled_mask = 0;
		if (voice_available())
			enabled_mask = g_voice_globals.voice_enabled_mask;
		if (output != _voice_output_off && player_slot_can_use_voice(controller_index))
		{
			if (output != _voice_output_speakers && (enabled_mask & (1 << player_index)))
			{
				long label;
				// Keep the second lookup separate for the original compiler.
				long headset_port = voice_get_player_controller_index(player_index);
				if (headset_port == NONE)
					return;
				switch (headset_port)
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
	s_multiplayer_globals_data *settings =
		((s_multiplayer_globals_tag *)g_tag_instances[g_globals_tag->index & k_datum_index_mask].bytes)->data;

	if (radio_effect_index < settings->radio_sound_count)
	{
		long sound_index = settings->radio_sounds[radio_effect_index].tag_index;
		if (sound_index != NONE)
			play_sound(player_index, sound_index);
	}
}

// Speaking extends the silence timer but never the overall time limit.
// @retail 0x57790
bool voice_observer_talked_recently(c_voice_observer *observer, long player_index)
{
	long start_tick = observer->talk_start_time[player_index];

	if (start_tick)
	{
		s_game_time_globals *game_time = g_game_time_globals;
		real seconds = (real)(dword)(game_time->game_time - start_tick) * game_time->seconds_per_tick;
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
	// Taking the address keeps the controller argument on the stack.
	short const *controller_reference = &controller;
	s_input_state *input = 0;
	if (g_input_globals.gamepads[*controller_reference])
		input = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state :
			&g_input_globals.gamepad_states[*controller_reference];
	if (input)
	{
		bool unavailable = !voice_player_is_alive(player);
		long start = observer->talk_start_time[player];
		long now = g_game_time_globals->game_time;
		bool started = start != 0;
		// Read White and D-pad up directly, independently of the player's button layout.
		bool pressed = input->values[_gamepad_button_white] > 0 || input->values[_gamepad_button_pad_up] > 0;
		if (!started)
		{
			if (pressed && !unavailable)
			{
				observer->play_radio_effect(player, _voice_radio_sound_start);
				observer->talk_start_time[player] = now;
				observer->last_talk_time[player] = now;
			}
		}
		else if ((real)(now - start) * g_game_time_globals->seconds_per_tick >=
			g_network_configuration.maximum_radio_talk_time || unavailable)
		{
			if (observer->last_talk_time[player])
			{
				observer->play_radio_effect(player, _voice_radio_sound_end);
				observer->last_talk_time[player] = 0;
			}
			if (!pressed)
				observer->talk_start_time[player] = 0;
		}
		else if (pressed || voice_player_is_speaking(player))
			observer->last_talk_time[player] = now;
		else if ((real)(now - observer->last_talk_time[player]) * g_game_time_globals->seconds_per_tick >=
			g_network_configuration.radio_silence_time)
		{
			observer->play_radio_effect(player, _voice_radio_sound_end);
			observer->talk_start_time[player] = 0;
			observer->last_talk_time[player] = 0;
		}
	}
}

// When voice chat considers a remote player dead, play the cutoff sound for local players on the
// same side if the last radio request was less than 0.3 seconds ago. A mute in either direction suppresses
// the sound. A cleared timestamp also passes during the first 0.3 seconds of play.
// @retail 0x56f60
void __stdcall voice_observer_play_death_cutoff(c_voice_observer *observer)
{
	dword player_mask = 0;
	if (voice_available())
	{
		s_network_session_membership *membership = (s_network_session_membership *)voice_get_membership();
		if (membership)
			player_mask = membership->player_mask;
	}
	dword local_mask = voice_get_local_player_mask();
	for (long player = 0; player < MAXIMUM_PLAYERS_PER_SESSION; player++)
	{
		if ((player_mask & (1 << player)) && !(local_mask & (1 << player)) &&
			voice_player_is_in_world(player) && !voice_player_is_alive(player) &&
			k_radio_cutoff_seconds > (g_game_time_globals->game_time - observer->last_radio_time[player]) *
				g_game_time_globals->seconds_per_tick)
		{
			for (long local = 0; local < MAXIMUM_PLAYERS_PER_SESSION; local++)
			{
				if ((player_mask & (1 << local)) && (local_mask & (1 << local)) &&
					voice_player_is_in_world(local) && voice_players_on_same_side(local, player) &&
					!voice_player_is_muted(local, player) && !voice_player_is_muted(player, local))
					observer->play_radio_effect(local, _voice_radio_sound_cut_off);
			}
			observer->last_radio_time[player] = 0;
		}
	}
}

// Builds each local talker's mask of remote radio listeners on the same side. While the user interface
// has focus, leave that mask empty and skip the buttons. Nearby chat has its own mask.
// @retail 0x57360
void __stdcall voice_observer_update_local_talkers(c_voice_observer *observer)
{
	dword local_mask = voice_get_local_player_mask();
	// If the player array pointer is null, the recipient masks stay clear and the talk buttons are skipped.
	byte *players = 0;
	if (voice_available())
	{
		s_network_session_membership *membership = (s_network_session_membership *)voice_get_membership();
		if (membership)
			players = (byte *)membership + offsetof(s_network_session_membership, players);
	}
	memset(observer->radio_recipient_masks, 0, sizeof(observer->radio_recipient_masks));
	if (players)
	{
		dword player_mask = 0;
		if (voice_available())
		{
			s_network_session_membership *membership = (s_network_session_membership *)voice_get_membership();
			if (membership)
				player_mask = membership->player_mask;
		}
		dword enabled_mask = 0;
		if (voice_available())
			enabled_mask = g_voice_globals.voice_enabled_mask;
		for (long local = 0; local < MAXIMUM_PLAYERS_PER_SESSION; local++)
		{
			if ((local_mask & (1 << local)) && (enabled_mask & (1 << local)) && voice_player_is_in_world(local))
			{
				s_player_datum *player = (s_player_datum *)voice_get_world_player(local);
				if (player)
				{
					long controller = player->controller_index;
					if (controller != NONE)
					{
						short user_index = player->user_index;
						if (user_index != NONE && !session_user_has_ui_focus(user_index))
						{
							voice_observer_update_talk_button(observer, local, (short)controller);
							// In games without sides, every remote player in the world qualifies.
							if (voice_observer_talked_recently(observer, local))
							{
								for (long other = 0; other < MAXIMUM_PLAYERS_PER_SESSION; other++)
								{
									if ((player_mask & (1 << other)) && !(local_mask & (1 << other)) &&
										voice_player_is_in_world(other))
									{
										if (voice_players_on_same_side(local, other))
											observer->radio_recipient_masks[local] |= 1 << other;
										else
											observer->radio_recipient_masks[local] &= ~(1 << other);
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
	real result = k_default_voice_range;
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
void voice_observer_compute_mix_bins(long listener_index, c_voice_observer *observer, long *count,
	DSMIXBINVOLUMEPAIR *bins, const point3f *talker_position)
{
	s_player_datum *world_player = (s_player_datum *)voice_get_world_player(listener_index);
	if (world_player && world_player->user_index != NONE)
	{
		s_local_camera *camera = local_camera_get(world_player->user_index);
		if (camera && camera->active)
		{
			// Locate the talker in the listener's camera coordinates.
			long quietest_speaker = _sound_speaker_front_left;
			long bin_count = 0;
			point3f local;
			// Keep the byte address here. Taking the member address changes the generated code.
			matrix4x3_unapply_point((const transform4x3f *)((const byte *)camera +
				(long)offsetof(s_local_camera, matrix)), talker_position, &local);
			point3f direction = point3f_duplicate(&local);
			real distance = vector_length_from_components(direction.z, direction.y, direction.x);
			real range = voice_get_proximity_range();

			// Volume falls much faster outside the motion sensor's range.
			// Separate range reads preserve the compiler's evaluation order.
			real attenuation;
			if (distance > range)
			{
				real beyond = distance - voice_get_proximity_range();
				real base_range = voice_get_proximity_range();
				real extra_range = voice_get_proximity_range();
				attenuation = ((real)observer->distance_volume * distance) / (base_range + k_voice_range_margin) +
					((real)observer->distance_volume / extra_range) * beyond * k_voice_attenuation_beyond_range;
			}
			else
				attenuation = ((real)observer->distance_volume * distance) / (voice_get_proximity_range() + k_voice_range_margin);

			// One of the five speakers has to drop out of the four-bin mix.
			vector3f_normalize_get_length((vector3f *)&direction);
			real gains[k_sound_speaker_count];
			sound_get_five_speaker_gains(&direction, gains, observer->uses_linear_gain);
			real selected_gains[k_sound_speaker_count - 1];
			real lowest_gain = gains[_sound_speaker_front_left];
			for (long i = 0; i < k_sound_speaker_count; i++)
			{
				if (lowest_gain > gains[i])
				{
					lowest_gain = gains[i];
					quietest_speaker = i;
				}
			}

			// Each gain shares its output bin's index so the volume loop applies it to the right speaker.
			if (quietest_speaker != _sound_speaker_front_left)
			{
				selected_gains[bin_count] = gains[_sound_speaker_front_left];
				bins[bin_count++].dwMixBin = _mixbin_direct_front_left;
			}
			if (quietest_speaker != _sound_speaker_front_right)
			{
				selected_gains[bin_count] = gains[_sound_speaker_front_right];
				bins[bin_count++].dwMixBin = _mixbin_direct_front_right;
			}
			if (quietest_speaker != _sound_speaker_rear_left)
			{
				selected_gains[bin_count] = gains[_sound_speaker_rear_left];
				bins[bin_count++].dwMixBin = _mixbin_direct_rear_left;
			}
			if (quietest_speaker != _sound_speaker_rear_right)
			{
				selected_gains[bin_count] = gains[_sound_speaker_rear_right];
				bins[bin_count++].dwMixBin = _mixbin_direct_rear_right;
			}
			if (quietest_speaker != _sound_speaker_center)
			{
				selected_gains[bin_count] = gains[_sound_speaker_center];
				bins[bin_count++].dwMixBin = _mixbin_center;
			}

			// Combine the directional loss with distance and cap the result at full volume.
			for (long j = 0; j < (long)NUMBEROF(selected_gains); j++)
			{
				long directional = (long)((1.f - selected_gains[j]) * (real)observer->directional_volume);
				long volume = (long)((real)directional + attenuation);
				if (volume < k_minimum_volume)
					volume = k_minimum_volume;
				else
					volume &= (long)(volume > 0) - 1;       /* Clamp positive volumes to zero. */
				bins[j].lVolume = volume;
			}
			*count = (long)NUMBEROF(selected_gains);
			return;
		}
	}

	bins[0].lVolume = 0;
	bins[0].dwMixBin = _mixbin_center;
	*count = 1;
}
