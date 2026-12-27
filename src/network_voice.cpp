// @flags /O2 /Ob1 /arch:SSE /Gr
/* Voice chat and voice mail share the voice engine. Chat routes packets between machines in a session
   and plays each talker through headsets or speakers. Nearby voices can sound as if they come from
   the talker's position. A member is one machine, possibly with several players. A relay forwards
   speech to members the talker cannot reach directly or has no room to send to directly.
   A routing restriction can also send all speech through the relay.
   The voice engine identifies remote talkers by Xbox user ID (XUID). For chat the game
   builds that ID from the player's slot in the session.
   voice_run_frame updates chat and voice_receive_packet handles incoming speech. The entry points
   for recorded messages are voice_play_voice_mail and voice_record_voice_mail. */

#include "data_array.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include <float.h>
#include <xmmintrin.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include <stddef.h>
#include "globals.h"
#include "network_session_records.h"
#include "network_voice.h"
#include "simulation_view_records.h"
#include "party_and_match_sessions.h"
#include "crc.h"
#include "bit_vector.h"
#include "unit_object_type.h"
#include "juggernaut.h"
#include "loop_allocator.h"
#include "player_slot_state.h"
#include "network_session_host_and_peers.h"
#include "session_local_users.h"
#include "simulation_world_and_updates.h"
#include "game_loop_status.h"
#include "online_mutelist.h"
#include "voice_radio_effects.h"
#include "sound_mixbins.h"
#include "saved_game_variant_types.h"
#include "online_tasks.h"
#include "texture_cache_memory_source.h"
#include "network_configuration_records.h"
#include "game_variant_validation.h"
#include "settings_menu_rows.h"
#include "layout_checks.h"
#include "port_differences.h"

// Voice mail checks only riff, wave and format in the 16-byte WAVE header.
struct s_voice_wave_header
{
	long riff;
	long riff_chunk_size;  // Bytes following this field. Playback uses the supplied buffer size.
	long wave;
	long format;
};
CHECK_SIZE(s_voice_wave_header, 16);

// A little-endian load puts the first letter of each file tag in the low byte.
#define k_voice_riff_tag 'FFIR'
#define k_voice_wave_tag 'EVAW'
#define k_voice_format_tag ' tmf'

// Each player publishes these two words together in s_network_session_player::voice_flags.
struct s_voice_player_state
{
	word mute_mask;
	word flags;
};
CHECK_SIZE(s_voice_player_state, 4);
CHECK_SIZE(XUID, k_voice_identity_words * sizeof(dword));

enum
{
	k_voice_speakers_port = k_voice_controller_slots,     /* the engine's number for the speakers, after those of the headsets */
	k_maximum_voice_members = NUMBEROF(((s_network_session_membership *)0)->members),
	k_maximum_remote_talkers = k_voice_player_slots - 1,
	k_voice_talker_list_capacity = 2 * k_maximum_remote_talkers,
	k_voice_compressed_buffer_count = 5,
	k_voice_out_of_sync_threshold = 32,
	k_all_voice_port_modes = (1 << k_voice_port_mode_count) - 1,
	k_voice_flags_shift = 16,
	k_voice_front_mixbin_count = 3,
	k_voice_directional_volume = -1000,
	k_voice_distance_volume = -80,
	k_voice_text_size = 128,
	k_voice_mixbin_count = 4,
	k_empty_voice_allocation_size = 0x200,
	k_voice_menu_pool_size = 0x61800,
	/* the control words of the processor with all floating point exceptions masked */
	k_voice_fpu_exceptions = 0x9001f,
	k_fpu_control_mask = 0x8001f,
	k_fpu_all_control_bits = 0xfffff,
	k_sse_exception_masks = 0x1f80,
	k_sse_exception_flags = 0x3f
};
#define k_all_voice_members ((dword)-1)
#define k_voice_crc_seed 0xffffffff
#define k_voice_death_grace_seconds 1.0f
#define k_voice_distance_unavailable -1.0f
#define k_voice_playback_first ((XHV_PLAYBACK_PRIORITY)0)
#define k_voice_playback_muted ((XHV_PLAYBACK_PRIORITY)-1)

c_voice_xhv g_voice_xhv;
s_voice_globals g_voice_globals;

XHV_PROCESSING_MODE g_voice_processing_mode_table[k_voice_port_mode_count];

/* Players can use their own voice or disguise it. */
const XHV_VOICE_MASK g_voice_port_mask_table[k_voice_mask_count] = { XHV_VOICE_MASK_NONE, XHV_VOICE_MASK_ANONYMOUS };

// Returns whether both the chat state and the voice engine have been initialized.
static inline bool voice_available(void)
{
	// Volatile keeps the original compiler from reusing an earlier initialization check.
	return *(volatile bool *)&g_voice_globals.initialized && *(volatile bool *)&g_voice_xhv.initialized;
}

/* The player list of a session's membership (s_network_session_membership): a count, a bit for each occupied
   slot and the player records. The original uses player_count inside the membership as the base
   for the mask and the array. */
struct s_voice_session_players
{
	long player_count;
	dword player_mask;
	s_network_session_player players[k_voice_player_slots];
};

CHECK_OFFSET(s_voice_session_players, player_mask, offsetof(s_network_session_membership, player_mask) -
	offsetof(s_network_session_membership, player_count));
CHECK_OFFSET(s_voice_session_players, players, offsetof(s_network_session_membership, players) -
	offsetof(s_network_session_membership, player_count));

/* Returns the player list or NULL. The callers already check for membership.
   The repeated check matches the original's code. In the port, taking the field's address
   directly changes the code in callers that inline this lookup. */
static inline s_voice_session_players *voice_membership_get_players(void *membership)
{
	if (membership)
		return (s_voice_session_players *)((byte *)membership + offsetof(s_network_session_membership, player_count));
	return NULL;
}

/* Returns the player records or NULL. Written this way to match the original's code. */
static inline s_network_session_player *voice_player_records(void *players)
{
	if (players)
		return (s_network_session_player *)players;
	return NULL;
}

// Returns the current chat mode or off while the engine or voice state is unavailable.
static inline long voice_get_mode(void)
{
	long result = _voice_mode_off;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.mode;
	return result;
}

/* Returns the next controller port. Passing NONE starts at port 0. The last port returns NONE. */
static inline long voice_port_next(long port)
{
	long next;
	switch (port)
	{
	case NONE:
		next = 0;
		break;
	case 0:
		next = 1;
		break;
	case 1:
		next = 2;
		break;
	case 2:
		next = 3;
		break;
	default:
		next = NONE;
		break;
	}
	return next;
}

// Returns the next controller port or NONE after the last port.
// Start with a valid port. Unlike voice_port_next, this function returns NONE for NONE.
static inline long voice_port_next_index(long port)
{
	long next = NONE;
	if (port >= 0 && port < k_voice_controller_slots - 1)
		next = port + 1;
	return next;
}

/* Builds the voice engine's identifier for a remote talker.
   The session player index supplies the user ID in the returned XUID. The other fields are zero. */
static inline XUID voice_xuid(long player_index)
{
	XUID xuid;
	memset(&xuid, 0, sizeof(xuid));
	xuid.qwUserID = player_index;
	return xuid;
}

/* ---- the voice engine ---- */

// Turns off every voice disguise effect on all four ports.
// @retail 0x556a0
void voice_xhv_reset_masks(c_voice_xhv *xhv)
{
	for (long port = 0; port != NONE; port = voice_port_next(port))
	{
		xhv->masks[port].fRoboticValue = XHV_VOICE_MASK_PARAM_DISABLED;
		xhv->masks[port].fWhisperValue = XHV_VOICE_MASK_PARAM_DISABLED;
		xhv->masks[port].fPitchScale = XHV_VOICE_MASK_PARAM_DISABLED;
		xhv->masks[port].fSpecEnergyWeight = XHV_VOICE_MASK_PARAM_DISABLED;
	}
}

// Start every port in chat mode unless the pool is reserved for voice mail.
// @retail 0x55720
void voice_xhv_reset_port_modes(c_voice_xhv *xhv)
{
	long mode = _voice_port_chat;
	switch (xhv->mode)
	{
	case _voice_pool_mail:
		mode = _voice_port_voice_mail;
		break;
	}
	for (long port = 0; port != NONE; port = voice_port_next(port))
	{
		xhv->port_modes[port] = mode;
	}
}

// Returns true if it fills in the parameters for creating the voice engine.
// Requires g_sound_effects_image and returns false without its description.
// Only full chat reserves remote talkers and compressed buffers.
// @retail 0x55780
bool voice_xhv_get_runtime_parameters(XHV_RUNTIME_PARAMS *parameters, c_voice_xhv *xhv)
{
	bool result = false;
	DSEFFECTIMAGEDESC *effects = g_sound_effects_image->description;
	if (effects)
	{
		DWORD remote_talkers = 0;
		DWORD compressed_buffers = 0;
		memset(parameters, 0, sizeof(*parameters));
		// Taking the address keeps the engine parameter on the stack.
		c_voice_xhv *const *reference = &xhv;
		if ((*reference)->mode == _voice_pool_chat)
		{
			remote_talkers = k_maximum_remote_talkers;
			compressed_buffers = k_voice_compressed_buffer_count;
		}
		parameters->dwMaxRemoteTalkers = remote_talkers;
		parameters->dwMaxLocalTalkers = k_voice_controller_slots;
		parameters->dwMaxCompressedBuffers = compressed_buffers;
		parameters->dwFlags = 0;
		parameters->pEffectImageDesc = effects;
		parameters->dwEffectsStartIndex = k_first_voice_image_effect;
		parameters->dwOutOfSyncThreshold = k_voice_out_of_sync_threshold;
		parameters->bCustomVADProvided = FALSE;
		parameters->bHeadphoneAlwaysOn = FALSE;
		result = true;
	}
	return result;
}

// Tries to create the voice engine and returns true if the runtime parameters are available.
// Even a failed creation then returns true. On success it enables the processing modes
// and registers the four local ports.
// @retail 0x55810
bool voice_xhv_create(c_voice_xhv *xhv)
{
	XHV_RUNTIME_PARAMS parameters;
	bool result = voice_xhv_get_runtime_parameters(&parameters, xhv);
	if (result)
	{
		XHVEngine **engine = &xhv->engine;
		HRESULT error = XHVEngineCreate(&parameters, engine);
		if (!SUCCEEDED(error))
			return result;

		// Mail reserves no processing mode for live chat.
		xhv->processing_mode_mask = 0;
		switch (xhv->mode)
		{
		case _voice_pool_mail:
			xhv->processing_mode_mask = k_all_voice_port_modes & ~(1 << _voice_port_chat);
			break;
		default:
			xhv->processing_mode_mask = k_all_voice_port_modes;
			break;
		}
		for (DWORD mode = 0; mode < k_voice_port_mode_count; mode++)
		{
			if (xhv->processing_mode_mask & (1 << mode))
				error = (*engine)->EnableProcessingMode(g_voice_processing_mode_table[mode]);
		}
		if (SUCCEEDED(error))
		{
			error = (*engine)->SetCallbackInterface(xhv);
			if (xhv->processing_mode_mask & (1 << _voice_port_chat))
				(*engine)->SetMaxPlaybackStreamsCount(k_maximum_remote_talkers);
			if (SUCCEEDED(error))
			{
				for (long port = 0; port != NONE; port = voice_port_next_index(port))
				{
					XHV_LOCAL_TALKER_STATUS status;
					(*engine)->RegisterLocalTalker(port);
					(*engine)->SetProcessingMode(port, g_voice_processing_mode_table[xhv->port_modes[port]]);
					(*engine)->GetLocalTalkerStatus(port, &status);
					xhv->communicator_present[port] = status.communicatorStatus == XHV_VOICE_COMMUNICATOR_STATUS_INSERTED;
					xhv->chat_data_ready[port] = false;
					xhv->voice_mail_active[port] = false;
				}
				result = true;
			}
		}
	}
	return result;
}

// Sets the requested pool mode and tries to create the engine if voice is uninitialized.
// With runtime parameters available, even a failed creation sets initialized.
// @retail 0x55080
void voice_xhv_initialize(c_voice_xhv *xhv, long mode)
{
	if (!xhv->initialized)
	{
		xhv->engine = NULL;
		xhv->mode = mode;
		voice_xhv_reset_masks(xhv);
		voice_xhv_reset_port_modes(xhv);
		xhv->initialized = voice_xhv_create(xhv);
	}
}

// Removes registered remote talkers when chat processing is enabled.
// @retail 0x552a0
void voice_xhv_unregister_remote_talkers(c_voice_xhv *xhv)
{
	if (xhv->initialized && (xhv->processing_mode_mask & (1 << _voice_port_chat)))
	{
		DWORD count;
		XUID talkers[k_voice_talker_list_capacity];
		if (SUCCEEDED(xhv->engine->GetRemoteTalkers(&count, talkers)))
		{
			for (DWORD i = 0; i < count; i++)
			{
				if (xhv->initialized && (xhv->processing_mode_mask & (1 << _voice_port_chat)))
					xhv->engine->UnregisterRemoteTalker(voice_xuid((long)talkers[i].qwUserID));
			}
		}
	}
}

// Unregisters local and remote talkers before releasing the engine.
// @retail 0x550b0
void voice_xhv_dispose(c_voice_xhv *xhv)
{
	if (xhv->initialized)
	{
		for (long port = 0; port != NONE; port = voice_port_next(port))
		{
			xhv->engine->UnregisterLocalTalker(port);
		}
		if (xhv->processing_mode_mask & (1 << _voice_port_chat))
			voice_xhv_unregister_remote_talkers(xhv);
		if (xhv->engine)
		{
			xhv->engine->Release();
			xhv->engine = NULL;
		}
	}
	xhv->initialized = false;
}

// Returns true if the initialized engine supports chat processing and lists this player as a remote talker.
// @retail 0x55130
bool voice_xhv_has_remote_talker(c_voice_xhv *xhv, long player_index)
{
	bool found = false;
	if (xhv->initialized && (xhv->processing_mode_mask & (1 << _voice_port_chat)))
	{
		DWORD count;
		XUID talkers[k_voice_talker_list_capacity];
		if (SUCCEEDED(xhv->engine->GetRemoteTalkers(&count, talkers)))
		{
			XUID xuid = voice_xuid(player_index);
			for (DWORD i = 0; !found && i < count; i++)
			{
				found = XOnlineAreUsersIdentical(&xuid, &talkers[i]);
			}
		}
	}
	return found;
}

// Tells if the engine is playing the voice of a remote talker at the moment.
// @retail 0x551c0
bool voice_xhv_is_talking(c_voice_xhv *xhv, long player_index)
{
	bool result = false;
	if (xhv->initialized && (xhv->processing_mode_mask & (1 << _voice_port_chat)))
	{
		XUID xuid = voice_xuid(player_index);
		result = xhv->engine->IsTalking(xuid) != FALSE;
	}
	return result;
}

// Applies a disguise to one port and saves it if the engine accepts it.
// @retail 0x55210
void voice_xhv_set_voice_mask(c_voice_xhv *xhv, long port, const XHV_VOICE_MASK *mask)
{
	if (xhv->initialized)
	{
		if (SUCCEEDED(xhv->engine->SetVoiceMask(port, mask)))
			xhv->masks[port] = *mask;
	}
}

// Assigns a remote talker to mix bins, the audio channels that feed the selected output.
// @retail 0x55250
void voice_xhv_set_mix_bins(c_voice_xhv *xhv, long player_index, DWORD port, const DSMIXBINS *bins)
{
	if (xhv->initialized)
	{
		XUID xuid = voice_xuid(player_index);
		xhv->engine->SetMixBinMapping(xuid, port, bins);
	}
}

// Registers or unregisters a remote talker with the engine, and tells if it worked.
// @retail 0x55330
bool voice_xhv_set_remote_talker(c_voice_xhv *xhv, long player_index, bool registered)
{
	bool result = false;
	if (xhv->initialized && (xhv->processing_mode_mask & (1 << _voice_port_chat)))
	{
		if (registered)
		{
			XUID xuid = voice_xuid(player_index);
			if (SUCCEEDED(xhv->engine->RegisterRemoteTalker(xuid)))
				result = true;
		}
		else
		{
			XUID xuid = voice_xuid(player_index);
			if (SUCCEEDED(xhv->engine->UnregisterRemoteTalker(xuid)))
				result = true;
		}
	}
	return result;
}

// Plays a sound file on a port in voice mail mode. A forced message can play without a headset.
// Keep the same header tests as voice_data_is_wave inline here for the original compiler.
// @retail 0x554c0
void voice_xhv_play_voice_mail(DWORD port, c_voice_xhv *voice_engine, const long *wave_file, long size, bool force)
{
	// The extra pointer keeps the voice engine argument on the stack in the original compiler.
	c_voice_xhv *const *engine_reference = &voice_engine;
	c_voice_xhv *xhv = *engine_reference;
	if (xhv->initialized && xhv->port_modes[port] == _voice_port_voice_mail &&
		size > (long)sizeof(s_voice_wave_header) &&
		((s_voice_wave_header const *)wave_file)->riff == k_voice_riff_tag &&
		((s_voice_wave_header const *)wave_file)->wave == k_voice_wave_tag &&
		((s_voice_wave_header const *)wave_file)->format == k_voice_format_tag)
	{
		if (force || xhv->communicator_present[port])
		{
			if (SUCCEEDED(xhv->engine->VoiceMailPlay(port, size, (const BYTE *)wave_file, force)))
				xhv->voice_mail_active[port] = true;
		}
	}
}

// Starts recording voice mail on a port in voice mail mode with a headset present.
// Clears the buffer and both outputs even if recording cannot start.
// The recording callback writes the final size and duration through the supplied pointers.
// @retail 0x55520
void voice_xhv_record_voice_mail(DWORD port, c_voice_xhv *xhv, DWORD maximum_time, BYTE *buffer,
	DWORD buffer_size, DWORD *size, DWORD *duration)
{
	*size = 0;
	*duration = 0;
	memset(buffer, 0, buffer_size);
	if (xhv->initialized && xhv->port_modes[port] == _voice_port_voice_mail && xhv->communicator_present[port])
	{
		xhv->voice_mail_sizes[port] = NULL;
		xhv->voice_mail_durations[port] = NULL;
		if (SUCCEEDED(xhv->engine->VoiceMailRecord(port, maximum_time, buffer_size, buffer)))
		{
			xhv->voice_mail_sizes[port] = size;
			xhv->voice_mail_durations[port] = duration;
			xhv->voice_mail_active[port] = true;
		}
	}
}

/* ---- the callbacks ---- */

void __stdcall voice_send_local_chat_data(DWORD port, VOID *data, DWORD size);

// Marks this port as speaking when chat data arrives and passes the data to the voice channels.
// Returns S_OK even for an empty packet, which it ignores.
// @retail 0x555f0
HRESULT c_voice_xhv::LocalChatDataReady(DWORD port, DWORD size, VOID *data)
{
	if (size > 0)
	{
		chat_data_ready[port] = true;
		voice_send_local_chat_data(port, data, size);
	}
	return S_OK;
}

// Notes that a headset was plugged in or taken out and returns S_OK even for other status changes.
// @retail 0x555b0
HRESULT c_voice_xhv::CommunicatorStatusUpdate(DWORD port, XHV_VOICE_COMMUNICATOR_STATUS status)
{
	if (status == XHV_VOICE_COMMUNICATOR_STATUS_INSERTED)
		communicator_present[port] = true;
	else if (status == XHV_VOICE_COMMUNICATOR_STATUS_REMOVED)
		communicator_present[port] = false;
	return S_OK;
}

// Stores the size and duration of a finished recording, clears the busy flag and returns S_OK.
// voice_xhv_record_voice_mail requires both output pointers. It saves them only if recording starts.
// This callback skips either output whose saved pointer is NULL.
// @retail 0x55640
HRESULT c_voice_xhv::VoiceMailDataReady(DWORD port, DWORD duration, DWORD size)
{
	if (voice_mail_sizes[port])
		*voice_mail_sizes[port] = size;
	if (voice_mail_durations[port])
		*voice_mail_durations[port] = duration;
	voice_mail_active[port] = false;
	return S_OK;
}

// Clears the port's busy flag when playback or recording stops and returns S_OK.
// @retail 0x55680
HRESULT c_voice_xhv::VoiceMailStopped(DWORD port)
{
	voice_mail_active[port] = false;
	return S_OK;
}

// Returns E_NOTIMPL because the game ignores speech recognition.
// @retail 0x55630
HRESULT c_voice_xhv::SpeechRecognized(DWORD port, XHV_SR_ITEM *items, DWORD item_count)
{
	return E_NOTIMPL;
}

// Returns E_NOTIMPL without examining the microphone samples or setting voice_detected.
// @retail 0x55620
HRESULT c_voice_xhv::MicrophoneRawDataReady(DWORD port, DWORD size, VOID *samples, BOOL *voice_detected)
{
	return E_NOTIMPL;
}

/* ---- the voice globals ---- */

// Returns the port's processing mode or off if the engine is unavailable.
// @retail 0x537f0
long voice_get_port_mode(long port)
{
	if (g_voice_xhv.initialized)
		return g_voice_xhv.port_modes[port];
	return _voice_port_off;
}

// Returns the kind of session carrying voice or none if voice is unavailable.
// @retail 0x54f20
long voice_get_session_kind(void)
{
	long result = _network_session_kind_none;
	if (voice_available())
		result = g_voice_globals.session_kind;
	return result;
}

// Returns a mask of local players who can talk and remote players enabled for chat.
// A remote player loses the bit when the game requests removal, even if the engine refuses.
// @retail 0x54d00
long voice_read_enabled_mask(void)
{
	long result = 0;
	if (voice_available())
		result = g_voice_globals.voice_enabled_mask;
	return result;
}

// Sets a controller's voice output, an e_voice_output.
// @retail 0x54fc0
void voice_set_port_state(long controller_index, long output)
{
	if (voice_available())
		g_voice_globals.port_states[controller_index] = output;
}

// Returns the port's output setting, defaulting to automatic when voice is unavailable.
// @retail 0x54f90
long voice_get_port_state(long port)
{
	long result = _voice_output_automatic;
	if (voice_available())
		result = g_voice_globals.port_states[port];
	return result;
}

// Returns true when the engine and voice globals are ready and chat is on.
// @retail 0x54ec0
inline bool voice_is_enabled(void)
{
	bool result = false;
	if (voice_available())
		result = g_voice_globals.mode != _voice_mode_off;
	return result;
}

// Tells if voice follows the rules of a running game.
// @retail 0x54ef0
bool voice_mode_is_in_game(void)
{
	bool result = false;
	if (voice_available())
		result = g_voice_globals.mode == _voice_mode_in_game;
	return result;
}

// Returns true if wave_file has more than 16 bytes and its first 16 bytes contain
// the 'RIFF', 'WAVE' and 'fmt ' tags in their expected positions.
// @retail 0x53db0
bool voice_data_is_wave(const long *wave_file, long size)
{
	bool result = false;
	if (size > (long)sizeof(s_voice_wave_header) &&
		((s_voice_wave_header const *)wave_file)->riff == k_voice_riff_tag &&
		((s_voice_wave_header const *)wave_file)->wave == k_voice_wave_tag &&
		((s_voice_wave_header const *)wave_file)->format == k_voice_format_tag)
		result = true;
	return result;
}

// Masks floating point exceptions for the voice engine. voice_fpu_leave clears pending exceptions
// and resets the floating point control word. It leaves the vector exception masks set.
// @retail 0x53f50
void voice_fpu_enter(void)
{
	_control87(k_voice_fpu_exceptions, k_fpu_control_mask);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_masks);
}

// Clears pending exceptions and resets the floating point control word after voice processing.
// @retail 0x53f80
void voice_fpu_leave(void)
{
	_mm_setcsr(_mm_getcsr() & ~k_sse_exception_flags);
	_clearfp();
	_control87(k_voice_fpu_exceptions, k_fpu_all_control_bits);
}

// Stops voice mail even without a headset. Any active port mode loses its busy flag.
// @retail 0x53940
void voice_mail_stop(long port)
{
	if (voice_available())
	{
		if (g_voice_xhv.port_modes[port] == _voice_port_voice_mail)
			g_voice_xhv.engine->VoiceMailStop(port);
		g_voice_xhv.voice_mail_active[port] = false;
	}
}

// Stops the voice mail of a port like voice_mail_stop. Without a headset it still clears the busy flag
// but leaves the engine alone.
// @retail 0x539e0
void voice_mail_stop_if_present(long port)
{
	if (voice_available())
	{
		if (g_voice_xhv.port_modes[port] == _voice_port_voice_mail && g_voice_xhv.communicator_present[port])
			g_voice_xhv.engine->VoiceMailStop(port);
		g_voice_xhv.voice_mail_active[port] = false;
	}
}

// Switches a port between off, chat and voice mail (e_voice_port_mode).
// @retail 0x537b0
void voice_set_port_mode(long port, long mode)
{
	if (voice_available())
	{
		if (SUCCEEDED(g_voice_xhv.engine->SetProcessingMode(port, g_voice_processing_mode_table[mode])))
			g_voice_xhv.port_modes[port] = mode;
	}
}

// Applies one of the voice masks of g_voice_port_mask_table, none or anonymous, to a controller's port.
// @retail 0x53810
void voice_apply_player_voice_mask(long voice_mask, long controller_index)
{
	if (voice_available())
		voice_xhv_set_voice_mask(&g_voice_xhv, controller_index, &g_voice_port_mask_table[voice_mask]);
}

// Returns whether this listener has muted the talker. Unavailable voice returns false.
// @retail 0x53850
bool voice_player_is_muted(long listener_player, long talker_player)
{
	bool result = false;
	if (voice_available())
		result = (g_voice_globals.mute_masks[listener_player] & (1 << talker_player)) != 0;
	return result;
}

// Returns whether the voice engine has registered this remote player.
// @retail 0x53720
bool voice_has_remote_talker(long player_index)
{
	bool result = false;
	if (voice_available())
		result = voice_xhv_has_remote_talker(&g_voice_xhv, player_index);
	return result;
}

// Returns true if chat is enabled and the session manager supplies the party or match used for voice.
// @retail 0x53c30
bool voice_get_session(c_network_game_session **session)
{
	bool result = false;
	if (voice_is_enabled())
	{
		switch (g_voice_globals.session_kind)
		{
		case _network_session_kind_party:
			result = network_session_manager_get_party(session);
			break;
		case _network_session_kind_match:
			result = network_session_manager_get_match(session);
			break;
		}
	}
	return result;
}

// Returns the roster starting at its version number, or NULL until the session has one.
static inline void *voice_session_get_membership(c_network_game_session *session)
{
	void *result = NULL;
	if (session->state != _network_session_state_none && session->membership_version != NONE)
		result = &session->membership_version;
	return result;
}

// Returns this machine's member index or NONE without a roster.
static inline long voice_session_get_current_member(c_network_game_session *session)
{
	long result = NONE;
	if (session->state != _network_session_state_none && session->membership_version != NONE)
		result = session->local_member_index;
	return result;
}

// Returns the host's member index or NONE without a roster.
static inline long voice_session_get_host_member(c_network_game_session *session)
{
	long result = NONE;
	if (session->state != _network_session_state_none && session->membership_version != NONE)
		result = session->host_member_index;
	return result;
}

// Gets the membership of the voice session, or NULL without one.
// @retail 0x53de0
void *voice_get_membership(void)
{
	void *result = NULL;
	if (voice_available())
	{
		c_network_game_session *session = NULL;
		if (voice_get_session(&session))
			result = voice_session_get_membership(session);
	}
	return result;
}

// Gets the voice flags of a session player (e_voice_player_flag), or 0 for a player that does not exist.
// @retail 0x53be0
dword voice_get_session_player_flags(long player_index)
{
	dword result = 0;
	if (voice_available())
	{
		/* Written this way to match the original's code: the mask is stored through a reference. */
		dword mask = 0;
		dword &player_mask = mask;
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			player_mask = voice_membership_get_players(membership)->player_mask;
		if (player_mask & (1 << player_index))
			result = g_voice_globals.player_voice_flags[player_index];
	}
	return result;
}

// Tells if a player has voice turned off. The two flags are read directly to match the original's code.
// @retail 0x53b90
inline bool voice_player_has_disabled_voice(long player_index)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = (voice_get_session_player_flags(player_index) >> _voice_player_turned_off_bit) & 1;
	return result;
}

// Tells if the player's account forbids voice, independently of the player's voice setting.
// @retail 0x53bb0
bool voice_player_is_restricted(long player_index)
{
	bool result = false;
	if (voice_available())
		result = (voice_get_session_player_flags(player_index) >> _voice_player_restricted_bit) & 1;
	return result;
}

// Tells if a player can talk and does not have voice turned off.
// @retail 0x53b40
bool voice_player_can_talk(long player_index)
{
	bool result = false;
	if (voice_available())
	{
		if ((voice_get_session_player_flags(player_index) & _voice_player_can_talk_flag) &&
			!voice_player_has_disabled_voice(player_index))
			result = true;
		else
			return false;
	}
	return result;
}

// Finds out which session voice uses (e_network_session_kind).
// @retail 0x547e0
void voice_update_session_kind(void)
{
	c_network_game_session *session;
	g_voice_globals.session_kind = _network_session_kind_none;
	if (network_session_manager_get_session(&session))
		g_voice_globals.session_kind = (session->session_kind == _network_session_kind_match) + (long)_network_session_kind_party;
}

// Gets the index of this machine in the voice session, or NONE.
// @retail 0x54a20
long voice_get_current_member(void)
{
	long result = NONE;
	if (voice_available())
	{
		c_network_game_session *session = NULL;
		if (voice_get_session(&session))
			result = voice_session_get_current_member(session);
	}
	return result;
}

// Gets the index of the host in the voice session, or NONE.
// @retail 0x54a70
long voice_get_host_member(void)
{
	long result = NONE;
	if (voice_available())
	{
		c_network_game_session *session = NULL;
		if (voice_get_session(&session))
			result = voice_session_get_host_member(session);
	}
	return result;
}

// Tells if this machine is the member that relays voice for the others.
// @retail 0x549d0
bool voice_current_member_is_relay(void)
{
	bool result = false;
	if (voice_available())
	{
		long member = voice_get_current_member();
		if (member == NONE)
			return false;
		long relay_member_index = 0;
		if (voice_available())
			relay_member_index = g_voice_globals.relay_member_index;
		if (member == relay_member_index)
			result = true;
		else
			return false;
	}
	return result;
}

// Gets the mask of this machine and the other members with valid probe results.
// @retail 0x54ac0
long voice_get_connected_members(void)
{
	long result = 0;
	if (voice_available())
	{
		s_network_session_membership *membership = (s_network_session_membership *)voice_get_membership();
		long member = voice_get_current_member();
		// The latency bytes start with a 32-bit mask of reachable machines.
		if (membership && member != NONE)
			result = ((long *)membership->members[member].properties.member_latency)[_reachable_member_mask];
	}
	return result;
}

// Gets the mask of the players in the voice session.
// @retail 0x54b10
dword voice_get_player_mask(void)
{
	dword result = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			result = voice_membership_get_players(membership)->player_mask;
	}
	return result;
}

// Gets the player records of the voice session, or NULL without one.
// @retail 0x54b40
void *voice_get_players(void)
{
	void *result = NULL;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			result = voice_membership_get_players(membership)->players;
	}
	return result;
}

/* ---- voice engine memory ---- */

c_memory_source *g_voice_menu_pool_memory_source = (c_memory_source *)&g_texture_cache_memory_source;

// Allocates memory for the voice engine from the menu pool when use_menu_pool is set and from the chat pool otherwise.
// Voice mail in the online menu borrows memory from the texture cache.
// A request for zero bytes gets a small block. The attributes are ignored.
// @retail 0x53290
void *voice_allocate(long size, long attributes)
{
	void *result = NULL;
	// Taking its address keeps the unused attributes argument on the stack.
	long const *unused = &attributes;
	if (!size)
		size = k_empty_voice_allocation_size;
	if (g_voice_globals.use_menu_pool)
		loop_allocate(g_voice_globals.menu_pool, &result, size, NULL, 0);
	else
		loop_allocate(g_voice_globals.chat_pool, &result, size, NULL, 0);
	return result;
}

// Frees a voice allocation from the currently selected pool.
// @retail 0x532e0
void voice_free(void *pointer, long attributes)
{
	// The unused attributes argument stays on the stack as in voice_allocate to match the original's code.
	long const *unused = &attributes;
	if (pointer)
	{
		if (g_voice_globals.use_menu_pool)
			loop_free(g_voice_globals.menu_pool, &pointer);
		else
			loop_free(g_voice_globals.chat_pool, &pointer);
	}
}

// Tries to start the engine with the chat pool, or with the voice mail pool during the campaign.
// @retail 0x53510
void voice_start_engine(void)
{
	if (g_voice_globals.initialized)
	{
		long mode = g_voice_globals.pool_mode;
		if (mode == _voice_pool_chat || g_current_game->game_type == _game_state_campaign && mode == _voice_pool_mail)
		{
			if (!g_voice_xhv.initialized)
				voice_xhv_initialize(&g_voice_xhv, mode);
		}
	}
}

// Releases the voice engine and clears the mask of enabled talkers.
// @retail 0x53550
inline void voice_stop_engine(void)
{
	if (voice_available())
	{
		voice_xhv_dispose(&g_voice_xhv);
		g_voice_globals.voice_enabled_mask = 0;
	}
}

// Creates a voice pool or returns NULL. Without a memory source it uses the virtual allocator.
PRIVATE __forceinline s_loop_allocator *voice_pool_allocate(c_memory_source *source, long size, const char *name)
{
	if (!source)
		source = (c_memory_source *)g_memory_virtual_allocator;
	s_loop_allocator *pool = (s_loop_allocator *)source->allocate(size + k_loop_allocator_overhead);
	if (pool)
		loop_allocator_initialize(pool, size, name, source);
	return pool;
}

// Selects and allocates the online menu's own pool for voice mail.
// This runs only in voice mail mode. Success calls voice_start_engine.
// Even on failure the menu pool stays selected.
// @retail 0x53420
void voice_initialize_menu_pool(void)
{
	if (g_voice_globals.stage_pool_mode == _voice_pool_mail)
	{
		g_voice_globals.use_menu_pool = true;
		g_voice_globals.menu_pool = voice_pool_allocate(g_voice_menu_pool_memory_source, k_voice_menu_pool_size, "voice y menu pool");
		if (g_voice_globals.menu_pool)
		{
			g_voice_globals.menu_pool->disables_compaction = true;
			g_voice_globals.menu_pool->reuses_gaps = true;
			g_voice_globals.menu_pool->voice_pool_flag = true;
			voice_start_engine();
		}
	}
}

// Clears the pool header and returns the allocation to its original source.
PRIVATE __forceinline void voice_menu_pool_release(s_loop_allocator *pool)
{
	c_memory_source *memory_source = pool->source;
	memset(pool, 0, sizeof(*pool));
	memory_source->release(pool);
}

// Stops the voice mail engine before returning the menu pool to its memory source.
// @retail 0x534a0
void voice_dispose_menu_pool(void)
{
	if (g_voice_globals.stage_pool_mode == _voice_pool_mail)
	{
		if (g_voice_globals.menu_pool)
		{
			voice_stop_engine();
			voice_menu_pool_release(g_voice_globals.menu_pool);
			g_voice_globals.menu_pool = NULL;
		}
		g_voice_globals.use_menu_pool = false;
	}
}

// Lets the voice engine work for a frame, with the floating point modes of voice_fpu_enter around it.
// @retail 0x53580
void voice_do_work(void)
{
	if (voice_available())
	{
		_control87(k_voice_fpu_exceptions, k_fpu_control_mask);
		_mm_setcsr(_mm_getcsr() | k_sse_exception_masks);
		if (g_voice_xhv.initialized)
		{
			memset(g_voice_xhv.chat_data_ready, 0, sizeof(g_voice_xhv.chat_data_ready));
			g_voice_xhv.engine->DoWork();
		}
		_mm_setcsr(_mm_getcsr() & ~k_sse_exception_flags);
		_clearfp();
		_control87(k_voice_fpu_exceptions, k_fpu_all_control_bits);
	}
}

// Forgets the players of the voice session with their mutes and voice flags.
// @retail 0x53fb0
void voice_reset_talkers(void)
{
	g_voice_globals.voice_enabled_mask = 0;
	g_voice_globals.previous_player_mask = 0;
	memset(g_voice_globals.previous_player_ids, 0, sizeof(g_voice_globals.previous_player_ids));
	memset(g_voice_globals.mute_masks, 0, sizeof(g_voice_globals.mute_masks));
	memset(g_voice_globals.player_voice_flags, 0, sizeof(g_voice_globals.player_voice_flags));
}

// Tells if the user of a controller can talk. Talking requires a headset, voice turned on
// and permission from any online account. System link skips the account check.
// @retail 0x536b0
bool voice_port_can_talk(long port)
{
	bool present = false;
	bool output_enabled = false;
	bool allowed = true;
	if (voice_available())
	{
		present = g_voice_xhv.communicator_present[port];
		output_enabled = g_voice_globals.port_states[port] != _voice_output_off;
		if (TEST_FIELD_BIT(g_player_slots[port].live))
			allowed = player_slot_can_use_voice(port);
	}
	return present && output_enabled && allowed;
}

// Plays a voice mail message on the controller's port unless voice output is off.
// Selecting speakers or being unable to talk bypasses the headset requirement.
// @retail 0x538e0
void voice_play_voice_mail(long port, const long *wave_file, long size)
{
	if (voice_available())
	{
		long output = g_voice_globals.port_states[port];
		bool force = false;
		if (output == _voice_output_speakers || !voice_port_can_talk(port))
			force = true;
		if (output != _voice_output_off && wave_file && size > 0)
			voice_xhv_play_voice_mail(port, &g_voice_xhv, wave_file, size, force);
	}
}

// Requests a voice mail recording when voice is available. Recording needs a headset in mail mode.
// The caller supplies storage until the callback.
// @retail 0x539a0
void voice_record_voice_mail(long port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer, DWORD *size, DWORD *duration)
{
	if (voice_available())
		voice_xhv_record_voice_mail(port, &g_voice_xhv, maximum_time, buffer, buffer_size, size, duration);
}

/* ---- the players of the voice session ---- */

/* Returns the relay member index or NONE if no relay is selected. Unavailable voice returns zero. */
static inline long voice_get_relay_member_index(void)
{
	long result = 0;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.relay_member_index;
	return result;
}

// Gets the mask of the session players that play on this machine.
// @retail 0x54d20
dword voice_get_local_player_mask(void)
{
	dword mask = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
		{
			s_network_session_player *players = voice_membership_get_players(membership)->players;
			if (players)
			{
				dword player_mask = voice_get_player_mask();
				long member = voice_get_current_member();
				for (long i = 0; i < k_voice_player_slots; i++)
				{
					if ((player_mask & (1 << i)) && players[i].member_index == member)
						mask |= 1 << i;
				}
			}
		}
	}
	return mask;
}

// Finds the session player who uses a controller of this machine, or NONE.
// @retail 0x54b70
long voice_find_player(long controller_index)
{
	long result = NONE;
	if (voice_available())
	{
		s_network_session_player *players = NULL;
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = voice_membership_get_players(membership)->players;
		long member = voice_get_current_member();
		dword mask = 0;
		if (voice_available())
		{
			membership = (byte *)voice_get_membership();
			if (membership)
				mask = voice_membership_get_players(membership)->player_mask;
		}
		if (member != NONE && players && mask)
		{
			for (long i = 0; i < k_voice_player_slots; i++)
			{
				if ((mask & (1 << i)) && players[i].member_index == member && players[i].controller_index == controller_index)
				{
					result = i;
					break;
				}
			}
		}
	}
	return result;
}

// Gets the controller of a session player on this machine, or NONE for the others.
// @retail 0x54c20
long voice_get_player_controller_index(long index)
{
	long result = NONE;
	if (voice_available() && (voice_get_local_player_mask() & (1 << index)))
	{
		s_network_session_player *players = voice_player_records(voice_get_players());
		if (players)
			result = players[index].controller_index;
	}
	return result;
}

// Tells if another member is selected to relay voice for this machine.
// @retail 0x54c70
bool voice_is_relayed(void)
{
	bool result = false;
	if (voice_available() && !voice_current_member_is_relay())
		result = voice_get_relay_member_index() != NONE;
	return result;
}

// Gets how many members this machine may send voice to directly in the current voice mode. The network
// observer sets the two limits from the estimated bandwidth.
// @retail 0x54cc0
long voice_get_recipient_limit(void)
{
	long result = 0;
	if (g_voice_globals.initialized)
	{
		if (!g_voice_xhv.initialized)
			return 0;
		switch (g_voice_globals.mode)
		{
		case _voice_mode_in_game:
			result = g_voice_globals.active_recipient_limit;
			break;
		case _voice_mode_lobby:
		case _voice_mode_lobby_by_team:
			result = g_voice_globals.passive_recipient_limit;
			break;
		default:
			return 0;
		}
	}
	return result;
}

// Gets the voice state of a controller's player that is published to the session: the mask of the players
// muted in the low word, the flags of voice_get_session_player_flags in the high word.
// @retail 0x54f40
dword voice_get_controller_voice_state(long controller_index)
{
	dword result = 0;
	if (voice_available())
	{
		long player = voice_find_player(controller_index);
		word flags = 0;
		word mute_mask = 0;
		if (player != NONE)
		{
			mute_mask = g_voice_globals.mute_masks[player];
			flags = g_voice_globals.player_voice_flags[player];
		}
		result = (flags << k_voice_flags_shift) | mute_mask;
	}
	return result;
}

// Formats text into a buffer of k_voice_text_size characters and returns the buffer.
// @retail 0x55060
char *voice_sprintf(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, k_voice_text_size - 1, format, arguments);
	buffer[k_voice_text_size - 1] = 0;
	return buffer;
}

// Adds formatted text to the end of a buffer of k_voice_text_size characters and returns the buffer.
// @retail 0x55920
char *voice_append(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	dword length;
	const char *cursor = buffer;
	for (length = 0; *cursor++ && ++length < k_voice_text_size - 1;)
		;
	long size = k_voice_text_size - length;
	char *end = buffer + length;
	_vsnprintf(end, size - 1, format, arguments);
	end[size - 1] = 0;
	return buffer;
}

// Submits received voice data to the engine. On failure the game computes a packet checksum
// and formats the port modes as text, then discards both results.
// @retail 0x553b0
void voice_xhv_submit_packet(c_voice_xhv *xhv, long player_index, void *data, long size)
{
	if (xhv->initialized)
	{
		XUID xuid = voice_xuid(player_index);
		if (FAILED(xhv->engine->SubmitIncomingVoicePacket(xuid, data, size)))
		{
			dword crc;
			char description[k_voice_text_size];
			description[0] = 0;
			crc = k_voice_crc_seed;
			crc32_add_bytes(&crc, data, size);
			strncpy(description, "voice_modes:", sizeof(description));
			description[k_voice_text_size - 1] = 0;
			long port = 0;
			do
			{
				long mode;
				if (xhv->initialized)
					mode = xhv->port_modes[port];
				else
					mode = _voice_port_off;
				voice_append(description, "(c#%d %d)", port, mode);
				port = voice_port_next(port);
			}
			while (port != NONE);
		}
	}
}

// Passes incoming speech to the engine for a registered talker while chat is enabled.
// @retail 0x53890
void voice_submit_incoming_packet(long player_index, void *data, long size)
{
	if (voice_is_enabled() && voice_has_remote_talker(player_index))
	{
		voice_fpu_enter();
		voice_xhv_submit_packet(&g_voice_xhv, player_index, data, size);
		voice_fpu_leave();
	}
}

/* A mask of players for each player. In g_voice_recipient_mask_table its bits identify potential listeners. */
struct s_voice_player_masks
{
	bool enabled;
	byte unknown01[3];
	long masks[k_voice_player_slots];
};

// Returns the mask of a player on this machine, or zero for a remote player or a disabled table.
// @retail 0x55960
long voice_player_masks_get(s_voice_player_masks *table, long index)
{
	long result = 0;
	if (table->enabled && (voice_get_local_player_mask() & (1 << index)))
		result = table->masks[index];
	return result;
}

/* ---- the voice channels (g_voice_channels) ---- */

// One packet can carry several players' voices. Each channel starts with its player's index.
// Only packets to the relay include destination masks.
struct s_voice_wire_header
{
	byte flags;
	byte channel_count;
};

struct s_voice_channel_header
{
	byte player_index;
	byte entry_count;
};

enum
{
	_voice_packet_for_relay_flag = 0x1,
	_voice_not_radio = 0,
	_voice_radio,
	k_voice_radio_flag_count,
	k_voice_data_size = 10,
	k_maximum_voice_queue_entries = 16
};

// A relay reads the destination word immediately after the radio byte.
#pragma pack(push, 1)
struct s_voice_direct_entry
{
	byte talks_by_radio;
	byte data[k_voice_data_size];
};

struct s_voice_relay_entry
{
	byte talks_by_radio;
	word members;
	byte data[k_voice_data_size];
};
#pragma pack(pop)

// The radio byte is common to both forms. Only a validated value can be queued as a bool.
union u_voice_wire_entry
{
	byte talks_by_radio;
	s_voice_direct_entry direct;
	s_voice_relay_entry relay;
};

CHECK_SIZE(s_voice_wire_header, 2);
CHECK_SIZE(s_voice_channel_header, 2);
CHECK_SIZE(s_voice_direct_entry, 11);
CHECK_SIZE(s_voice_relay_entry, 13);
CHECK_OFFSET(s_voice_relay_entry, members, 1);
CHECK_OFFSET(s_voice_relay_entry, data, 3);

enum
{
	k_voice_header_size = sizeof(s_voice_wire_header),
	k_voice_channel_header_size = sizeof(s_voice_channel_header),
	k_voice_entry_size = sizeof(s_voice_direct_entry),
	k_voice_relay_entry_size = sizeof(s_voice_relay_entry),
	k_smallest_voice_packet_size = k_voice_header_size + k_voice_channel_header_size + k_voice_entry_size
};

// Members receive the packet directly. The relay delivers it to the deferred members, which can include itself.
struct s_voice_route
{
	word members;
	word deferred_members;
};

// The queue keeps the original route while pending_members shrinks with each send.
#pragma pack(push, 2)
struct s_voice_packet
{
	s_voice_route route;
	bool talks_by_radio;
	byte unknown05;
	word pending_members;
	byte data[k_voice_data_size];
};
#pragma pack(pop)
CHECK_SIZE(s_voice_route, 4);
CHECK_SIZE(s_voice_packet, 18);
CHECK_OFFSET(s_voice_packet, talks_by_radio, 4);
CHECK_OFFSET(s_voice_packet, pending_members, 6);
CHECK_OFFSET(s_voice_packet, data, 8);

// Each player has one channel. The mask and counts track the entries waiting for each machine.
struct s_voice_channel
{
	bool active;
	byte unknown01[3];
	long queued_entry_count;
	word member_mask;
	byte unknown0a[2];
	long index;
	s_voice_packet entries[k_maximum_voice_queue_entries];
	long member_counts[k_maximum_voice_members];
};

CHECK_OFFSET(s_voice_channel, entries, 0x10);
CHECK_OFFSET(s_voice_channel, member_counts, 0x130);
CHECK_SIZE(s_voice_channel, 0x170);

struct s_voice_channels
{
	bool initialized;
	byte unknown01[3];
	s_voice_channel channels[k_voice_player_slots];
};

// Returns true if the channel is active and has voice queued for the given member.
static inline bool voice_channel_has_member(const s_voice_channel *channel, long member_index)
{
	bool result = false;
	if (channel->active)
		result = (channel->member_mask & (1 << member_index)) != 0;
	return result;
}

// Opens one empty channel per player slot and clears the per-machine delivery counts.
// @retail 0x56080
void voice_channels_initialize(s_voice_channels *channels)
{
	for (long i = 0; i < k_voice_player_slots; i++)
	{
		s_voice_channel *channel = &channels->channels[i];
		channel->index = i;
		channel->active = true;
		channel->queued_entry_count = 0;
		channel->member_mask = 0;
		memset(channel->entries, 0, sizeof(channel->entries));
		memset(channel->member_counts, 0, sizeof(channel->member_counts));
	}
	channels->initialized = true;
}

// Drops the voice that waits in all channels.
// @retail 0x560e0
void voice_channels_reset(s_voice_channels *channels)
{
	if (channels->initialized)
	{
		for (long i = 0; i < k_voice_player_slots; i++)
		{
			s_voice_channel *channel = &channels->channels[i];
			channel->queued_entry_count = 0;
			channel->member_mask = 0;
			memset(channel->entries, 0, sizeof(channel->entries));
			memset(channel->member_counts, 0, sizeof(channel->member_counts));
		}
	}
}

// Tells if voice waits in any channel for a member.
// @retail 0x56160
bool voice_channels_have_member(s_voice_channels *channels, long member_index)
{
	bool result = false;
	if (channels->initialized)
	{
		for (long i = 0; i < k_voice_player_slots; i++)
		{
			result = voice_channel_has_member(&channels->channels[i], member_index);
			if (result)
				break;
		}
	}
	return result;
}

/* Returns true if this channel has entries for the member and writes their byte count to bandwidth.
   The count includes the channel header. Returns false when nothing is queued for this member. */
static inline bool voice_channel_get_bandwidth(const s_voice_channel *channel, long member_index, bool include_mask,
	long *bandwidth)
{
	bool result = false;
	if (channel->active && voice_channel_has_member(channel, member_index))
	{
		long count = channel->member_counts[member_index];
		long entry_size;
		if (include_mask)
			entry_size = k_voice_relay_entry_size;
		else
			entry_size = k_voice_entry_size;
		*bandwidth = count * entry_size + k_voice_channel_header_size;
		result = true;
	}
	return result;
}

// Gets the bytes needed to send a member all the voice that waits for it, or 0. Only the entries for the
// relay member carry a mask.
// @retail 0x56220
long voice_channels_get_bandwidth(s_voice_channels *channels, long member_index)
{
	long total = 0;
	if (channels->initialized && voice_channels_have_member(channels, member_index))
	{
		bool is_relay = voice_get_relay_member_index() == member_index;
		total = k_voice_header_size;
		for (long i = 0; i < k_voice_player_slots; i++)
		{
			if (channels->channels[i].active)
			{
				long bandwidth;
				if (voice_channel_get_bandwidth(&channels->channels[i], member_index, is_relay, &bandwidth))
					total += bandwidth;
			}
		}
	}
	return total;
}

// The writer reads the queue as bytes to match the original's code.
enum
{
	k_voice_entry_deferred_members_offset = offsetof(s_voice_packet, route.deferred_members),
	k_voice_entry_talks_by_radio_offset = offsetof(s_voice_packet, talks_by_radio),
	k_voice_entry_pending_members_offset = offsetof(s_voice_packet, pending_members),
	k_voice_entry_data_offset = offsetof(s_voice_packet, data)
};

// Removes the entries of a queue whose bits are not in the mask, keeping the order of the others.
// @retail 0x56000
void voice_queue_compact(s_voice_channel *queue, word mask)
{
	long kept = 0;
	for (long i = 0; i < queue->queued_entry_count; i++)
	{
		if (mask & (1 << i))
		{
			if (i != kept)
				queue->entries[kept] = queue->entries[i];
			kept++;
		}
	}
	queue->queued_entry_count = kept;
}

// Writes the channel index and count to output and the member's entries at cursor.
// Returns bytes including the header, zero if inactive or short of space, or NONE for an invalid
// member or one with no pending entries in an active channel.
// @retail 0x55c40
long voice_channel_write_entries(s_voice_channel *queue, byte *cursor, long member_index, byte *output,
	long capacity, bool include_mask)
{
	long result = 0;
	if (queue->active)
	{
		dword member_bit = 1 << member_index;
		if (!voice_channel_has_member(queue, member_index))
			result = NONE;
		else
		{
			// Reject out-of-range member indices before indexing member_counts.
			long clamped = member_index;
			if (member_index < 0)
				clamped = 0;
			else if (member_index > k_maximum_voice_members - 1)
				clamped = k_maximum_voice_members - 1;
			if (clamped != member_index)
				result = NONE;
			else
			{
				// Reserve the channel header before counting whole entries that fit.
				long entry_size = k_voice_entry_size;
				dword kept = (1 << queue->queued_entry_count) - 1;
				long written = 0;
				capacity -= k_voice_channel_header_size;
				entry_size += (long)sizeof(word) * (include_mask != 0);
				if (capacity >= entry_size)
				{
					for (long i = 0; i < queue->queued_entry_count; i++)
					{
						// pending_members tracks direct sends. route.deferred_members goes to the relay.
						// The radio flag is copied as a byte even though talks_by_radio is a bool.
						byte *entry = (byte *)&queue->entries[i];
						if (*(word *)(entry + k_voice_entry_pending_members_offset) & member_bit)
						{
							if (capacity < entry_size)
								break;
							/* The radio flag precedes the voice. Relay entries put a destination mask
							   between them, defaulting to the relay itself. */
							if (include_mask)
							{
								((s_voice_relay_entry *)cursor)->talks_by_radio = entry[k_voice_entry_talks_by_radio_offset];
								((s_voice_relay_entry *)cursor)->members =
									*(word *)(entry + k_voice_entry_deferred_members_offset);
								if (!((s_voice_relay_entry *)cursor)->members)
									((s_voice_relay_entry *)cursor)->members = (word)(1 << member_index);
								cursor += (long)offsetof(s_voice_relay_entry, data);
							}
							else
							{
								((s_voice_direct_entry *)cursor)->talks_by_radio = entry[k_voice_entry_talks_by_radio_offset];
								cursor++;
							}
							memcpy(cursor, entry + k_voice_entry_data_offset, k_voice_data_size);
							cursor += k_voice_data_size;

							// The entry stays queued while any direct destination remains.
							*(word *)(entry + k_voice_entry_pending_members_offset) &= ~(1 << member_index);
							queue->member_counts[member_index]--;
							if (!*(word *)(entry + k_voice_entry_pending_members_offset))
								kept &= ~(1 << i);
							written++;
							capacity -= entry_size;
						}
					}

					/* Drop fully sent entries. The order matches the original's code. */
					result = written * entry_size + k_voice_channel_header_size;
					((s_voice_channel_header *)output)->entry_count = (byte)written;
					// Only the low byte of the channel index goes on the wire.
					((s_voice_channel_header *)output)->player_index = *(byte *)&queue->index;
					if ((word)kept != (1 << queue->queued_entry_count) - 1)
						voice_queue_compact(queue, (word)kept);

					// Rebuild the destination mask from the entries still waiting.
					queue->member_mask = 0;
					for (long i = 0; i < queue->queued_entry_count; i++)
						queue->member_mask |=
							*(word *)((byte *)&queue->entries[i] + k_voice_entry_pending_members_offset);
				}
			}
		}
	}
	return result;
}

// Packs as many queued entries as fit for one member, clears that destination and returns the byte count.
// A packet to the relay is marked as such even if only the relay listens.
// @retail 0x56380
long voice_channels_write_packet(byte *output, s_voice_channels *channels, long member_index, long capacity)
{
	long result = 0;
	long original_capacity = capacity;
	if (channels->initialized && voice_channels_have_member(channels, member_index) && capacity >= k_smallest_voice_packet_size)
	{
		long count = 0;
		bool include_mask = voice_get_relay_member_index() == member_index;
		capacity -= k_voice_header_size;
		s_voice_wire_header *packet = (s_voice_wire_header *)output;
		if (include_mask)
			packet->flags |= (long)_voice_packet_for_relay_flag;
		else
			packet->flags &= ~(long)_voice_packet_for_relay_flag;
		output += k_voice_header_size;
		byte *header = output;
		for (long i = 0; i < k_voice_player_slots; i++)
		{
			s_voice_channel *channel = &channels->channels[i];
			if (voice_channel_has_member(channel, member_index) && capacity > 0)
			{
				output += k_voice_channel_header_size;
				long written = voice_channel_write_entries(channel, output, member_index, header, capacity, include_mask);
				if (written <= 0)
					break;
				count++;
				output += written - k_voice_channel_header_size;
				capacity -= written;
				header = output;
			}
		}
		if (count > 0)
		{
			packet->channel_count = (byte)count;
			result = original_capacity - capacity;
		}
		else
			packet->channel_count = 0;
	}
	return result;
}

/* ---- who hears whom ---- */

s_voice_player_masks g_voice_recipient_mask_table;
s_voice_channels g_voice_channels;
s_voice_routing g_voice_routing;

long voice_player_settings_get_game_recipients(s_voice_player_settings *settings, long player);
dword voice_player_settings_get_lobby_recipients(s_voice_player_settings *settings, long player);

// Returns true if player has muted other.
// This declaration lets the original compiler inline the mute check in the recipient loop.
static __forceinline bool voice_player_has_muted(long player, long other);

// Returns true when voice uses the rules of a running game.
// Distance, radio and death determine who can hear a talker.
static inline bool voice_mode_is_active(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = voice_get_mode() == _voice_mode_in_game;
	return result;
}

// Returns true when voice uses either lobby mode.
// Everyone can listen in one mode. Only teammates can listen in the other.
static inline bool voice_mode_is_passive(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.mode == _voice_mode_lobby || g_voice_globals.mode == _voice_mode_lobby_by_team;
	return result;
}

static inline dword voice_get_player_mask_inlined(void);

// Builds a recipient mask for each local player who can talk. Either player's mute blocks delivery.
// Remote listeners need voice enabled and permitted, but can listen without a microphone.
// @retail 0x55990
void voice_recipient_masks_update(s_voice_player_masks *table)
{
	if (table->enabled)
	{
		// Start with remote listeners and the local players who can talk.
		dword players = voice_get_player_mask_inlined();
		dword local = voice_get_local_player_mask();
		dword remote = players & ~local;
		dword enabled = 0;
		if (voice_available())
			enabled = g_voice_globals.voice_enabled_mask;
		memset(table->masks, 0, sizeof(table->masks));
		for (long talker = 0; talker < k_voice_player_slots; talker++)
		{
			dword bit = 1 << talker;
			if ((local & bit) && (enabled & bit))
			{
				// Apply the talker's mutes and the rules of the current game or lobby.
				dword muted_players = 0;
				if (g_voice_globals.initialized && g_voice_xhv.initialized)
					muted_players = g_voice_globals.mute_masks[talker];
				dword listeners = remote & ~muted_players;
				if (voice_mode_is_active())
					listeners &= voice_player_settings_get_game_recipients(&g_voice_routing.settings, talker);
				else if (voice_mode_is_passive())
					listeners &= voice_player_settings_get_lobby_recipients(&g_voice_routing.settings, talker);

				// Check the listener's mutes, preferences and account permission too.
				// The last test repeats voice_player_is_restricted to match the original's code.
				for (long listener = 0; listener < k_voice_player_slots; listener++)
				{
					if (listeners & (1 << listener))
					{
						bool blocked = voice_player_has_muted(listener, talker) || voice_player_has_disabled_voice(listener);
						if (!blocked)
						{
							bool restricted = false;
							if (voice_available())
								restricted = (voice_get_session_player_flags(listener) >> _voice_player_restricted_bit) & 1;
							blocked = restricted;
						}
						if (blocked)
							listeners &= ~(1 << listener);
					}
				}
				table->masks[talker] = listeners;
			}
		}
	}
}

// Initializes the player settings for voice chat. Clears the recipient masks, speaker and headset
// masks and talk timers. Leaves routed_talker_mask unchanged. Sets the volume losses for distance
// and direction in hundredths of a decibel.
// @retail 0x56ae0
void voice_player_settings_initialize(s_voice_player_settings *settings)
{
	memset(settings->proximity_masks, 0, sizeof(settings->proximity_masks));
	memset(settings->radio_recipient_masks, 0, sizeof(settings->radio_recipient_masks));
	memset(settings->dead_recipient_masks, 0, sizeof(settings->dead_recipient_masks));
	memset(settings->speaker_talker_masks, 0, sizeof(settings->speaker_talker_masks));
	memset(settings->headset_talker_masks, 0, sizeof(settings->headset_talker_masks));
	memset(settings->talk_start_time, 0, sizeof(settings->talk_start_time));
	memset(settings->last_talk_time, 0, sizeof(settings->last_talk_time));
	memset(settings->last_radio_time, 0, sizeof(settings->last_radio_time));
	settings->directional_volume = k_voice_directional_volume;
	settings->distance_volume = k_voice_distance_volume;
	settings->uses_squared_distance_gain = true;
	settings->initialized = true;
}

// Gets the dead players that a dead player on this machine can talk to.
// @retail 0x56dd0
long voice_player_settings_get_dead_recipient_mask(s_voice_player_settings *settings, long index)
{
	long result = 0;
	if (settings->initialized)
		result = settings->dead_recipient_masks[index];
	return result;
}

// Clears the voice globals and initializes the channels, routing and player settings.
// @retail 0x53210
void voice_reset_globals(void)
{
	memset(&g_voice_globals, 0, sizeof(g_voice_globals));
	memset(g_voice_recipient_mask_table.masks, 0, sizeof(g_voice_recipient_mask_table.masks));
	g_voice_globals.relay_member_index = NONE;
	g_voice_globals.routing_restriction = _voice_routing_unrestricted;
	g_voice_globals.mode = _voice_mode_off;
	g_voice_globals.session_kind = _network_session_kind_none;
	g_voice_globals.pool_mode = _voice_pool_none;
	g_voice_globals.stage_pool_mode = _voice_pool_none;
	g_voice_globals.chat_pool = NULL;
	g_voice_globals.menu_pool = NULL;
	g_voice_globals.use_menu_pool = false;
	g_voice_recipient_mask_table.enabled = true;
	g_voice_routing.enabled = true;
	voice_channels_initialize(&g_voice_channels);
	voice_player_settings_initialize(&g_voice_routing.settings);
	g_voice_globals.initialized = true;
}

// Queues a voice packet and its route on an active channel.
// If the new entry would fill the queue, the channel discards its backlog first.
// @retail 0x55b40
void voice_channel_add_packet(s_voice_channel *channel, const s_voice_route *route,
	const void *data, long size, const bool *talks_by_radio)
{
	if (channel->active)
	{
		// The game queries the current member here and discards the result.
		voice_get_current_member();
		if (channel->queued_entry_count + 1 >= k_maximum_voice_queue_entries)
		{
			channel->queued_entry_count = 0;
			channel->member_mask = 0;
			memset(channel->entries, 0, sizeof(channel->entries));
			memset(channel->member_counts, 0, sizeof(channel->member_counts));
		}
		// Find &channel->entries[channel->queued_entry_count].
		// Index from the storage base to keep the compiler's address calculation.
		s_voice_packet *packet = &((s_voice_packet *)((byte *)channel +
			(long)offsetof(s_voice_channel, entries)))[channel->queued_entry_count];
		packet->pending_members = route->members;
		for (long i = 0; i < k_maximum_voice_members; i++)
		{
			if (route->members & (1 << i))
				channel->member_counts[i]++;
		}
		packet->route = *route;
		packet->talks_by_radio = *talks_by_radio;
		memcpy(packet->data, data, size);
		channel->member_mask |= route->members;
		channel->queued_entry_count++;
	}
}

// Adds a block of compressed voice to a player's channel. Ignores blocks of the wrong size.
// @retail 0x56130
void voice_channels_add_packet(s_voice_channels *channels, long channel_index, const s_voice_route *route,
	const void *data, long size, const bool *talks_by_radio)
{
	if (channels->initialized && size == k_voice_data_size)
		voice_channel_add_packet(&channels->channels[channel_index], route, data, k_voice_data_size, talks_by_radio);
}

/* Returns the voice session's player records or NULL without a roster.
   These inline versions of voice_get_players, voice_get_player_mask and voice_has_remote_talker
   match the original's code. */
static inline s_network_session_player *voice_get_players_inlined(void)
{
	byte *membership = NULL;
	s_network_session_player *result = NULL;
	if (voice_available())
		membership = (byte *)voice_get_membership();
	if (membership)
		result = voice_membership_get_players(membership)->players;
	return result;
}

// Returns the occupied player slots as a bit mask, or zero without a roster.
static inline dword voice_get_player_mask_inlined(void)
{
	dword result = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			result = voice_membership_get_players(membership)->player_mask;
	}
	return result;
}

// Returns true if the voice engine has registered the remote player.
static inline bool voice_has_remote_talker_inlined(long player_index)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = voice_xhv_has_remote_talker(&g_voice_xhv, player_index);
	return result;
}

// Converts a player mask to a mask of the remote machines those players use.
// @retail 0x56990
dword voice_get_members_of_players(dword players_wanted)
{
	dword members = 0;
	s_network_session_player *players = voice_get_players_inlined();
	dword player_mask = voice_get_player_mask_inlined();
	long member = voice_get_current_member();
	if (players && player_mask && member != NONE)
	{
		for (long i = 0; i < k_voice_player_slots; i++)
		{
			if ((players_wanted & (1 << i)) && (player_mask & (1 << i)))
			{
				long other = players[i].member_index;
				if (other != member && other != NONE)
					members |= 1 << other;
			}
		}
	}
	return members;
}

void __stdcall voice_routing_build_route(s_voice_routing *routing, dword remaining, s_voice_route *output);

// Finds direct and relayed destinations for the selected players on other machines.
// @retail 0x56590
void voice_routing_get_route(s_voice_routing *routing, dword players, s_voice_route *route)
{
	route->deferred_members = 0;
	route->members = 0;
	if (routing->enabled && players)
	{
		dword members = voice_get_members_of_players(players);
		if (members)
			voice_routing_build_route(routing, members, route);
	}
}

// Tells if voice waits to be sent to a member, while voice is enabled.
// @retail 0x54850
bool voice_member_has_channel(long member_index)
{
	bool result = false;
	if (voice_is_enabled())
		result = voice_channels_have_member(&g_voice_channels, member_index);
	return result;
}

// Tells if a member is a direct voice route target for this machine.
// The relay treats every member as a target. Other machines check their local players' routes.
// @retail 0x54890
bool voice_member_is_route_target(long member)
{
	bool result = false;
	if (voice_get_players_inlined())
	{
		if (voice_current_member_is_relay())
		{
			result = true;
			goto done;
		}
		dword local_voice_players = voice_get_local_player_mask();
		for (long i = 0; i < k_voice_player_slots; i++)
		{
			if ((local_voice_players & (1 << i)) && !voice_player_has_disabled_voice(i) && !voice_player_is_restricted(i))
			{
				dword players = voice_player_masks_get(&g_voice_recipient_mask_table, i);
				if (players)
				{
					s_voice_route route;
					route.members = 0;
					route.deferred_members = 0;
					voice_routing_get_route(&g_voice_routing, players, &route);
					if (route.members & (1 << member))
					{
						result = true;
						goto done;
					}
				}
			}
		}
	}
done:
	return result;
}

// Copies the remote player's published mute mask and voice flags and updates the player's
// registration with the voice engine according to whether the player can talk.
// @retail 0x54410
void voice_update_remote_talker(long player)
{
	s_network_session_player *players = voice_get_players_inlined();
	g_voice_globals.mute_masks[player] = ((s_voice_player_state *)&players[player].voice_flags)->mute_mask;
	g_voice_globals.player_voice_flags[player] = ((s_voice_player_state *)&players[player].voice_flags)->flags;
	bool desired = voice_player_can_talk(player);
	// The requested talker state stays on the stack across the engine query to match the original's code.
	bool const *desired_reference = &desired;
	bool registered = false;
	if (voice_available())
		registered = voice_xhv_has_remote_talker(&g_voice_xhv, player);
	if (registered != desired)
	{
		bool success = voice_xhv_set_remote_talker(&g_voice_xhv, player, *desired_reference);
		if (desired && success)
			g_voice_globals.voice_enabled_mask |= 1 << player;
		else
			g_voice_globals.voice_enabled_mask &= ~(1 << player);
	}
	else
	{
		if (desired)
			g_voice_globals.voice_enabled_mask |= 1 << player;
		else
			g_voice_globals.voice_enabled_mask &= ~(1 << player);
	}
}

// Gets the bytes needed to send a member the voice that waits for it, while voice is enabled.
// @retail 0x54990
long voice_member_get_bandwidth(long member_index)
{
	long result = 0;
	if (voice_is_enabled())
		result = voice_channels_get_bandwidth(&g_voice_channels, member_index);
	return result;
}

/* ---- talking and the outgoing chat data ---- */

// Returns true if the port has supplied chat data this frame.
static inline bool voice_xhv_chat_data_ready(c_voice_xhv *xhv, long port)
{
	bool result = false;
	if (xhv->initialized)
		result = xhv->chat_data_ready[port];
	return result;
}

// Tells if a session player is talking: the port of a local player has given voice in this frame, or the
// engine is playing the voice of a remote one.
// @retail 0x53750
bool voice_player_is_speaking(long player_slot)
{
	bool result = false;
	if (voice_available())
	{
		if (voice_get_local_player_mask() & (1 << player_slot))
		{
			long port = voice_get_player_controller_index(player_slot);
			if (port != NONE)
				result = voice_xhv_chat_data_ready(&g_voice_xhv, port);
		}
		else
		{
			result = voice_xhv_is_talking(&g_voice_xhv, player_slot);
		}
	}
	return result;
}

// Takes the voice a local port has recorded, works out the members it goes to and adds it to the channel of
// the port's player. It is marked as radio talk while the player has radio recipients.
// @retail 0x53a20
void __stdcall voice_send_local_chat_data(DWORD port, VOID *data, DWORD size)
{
	if (voice_available())
	{
		long player = voice_find_player(port);
		if (player != NONE && !voice_player_has_disabled_voice(player) && !voice_player_is_restricted(player))
		{
			dword listeners = voice_player_masks_get(&g_voice_recipient_mask_table, player);
			if (listeners)
			{
				s_voice_route route;
				bool talks_by_radio;
				route.members = 0;
				route.deferred_members = 0;
				talks_by_radio = false;
				voice_routing_get_route(&g_voice_routing, listeners, &route);
				if (route.members)
				{
					// Look up the channel again after routing to preserve the second session read.
					long channel = voice_find_player(port);
					if (channel != NONE)
					{
						if (g_voice_routing.settings.initialized && g_voice_routing.settings.radio_recipient_masks[channel])
							talks_by_radio = true;
						voice_channels_add_packet(&g_voice_channels, channel, &route, data, size, &talks_by_radio);
					}
				}
			}
		}
	}
}

// Returns a mask of match members who also belong to the party.
// Returns zero unless voice uses the match and both sessions exist.
// Requires a valid match membership when both sessions exist.
// @retail 0x53c70
dword voice_get_shared_session_members(void)
{
	dword mask = 0;
	if (voice_available() && g_voice_globals.session_kind == _network_session_kind_match)
	{
		c_network_game_session *match;
		c_network_game_session *party;
		party = NULL;
		match = NULL;
		if (network_session_manager_get_match(&match) && network_session_manager_get_party(&party))
		{
			// The cast below preserves the original's way of reading match->member_count
			// and match->members through the roster that starts at match->membership_version.
			// Without an open match and a roster the loop below would dereference NULL.
			s_network_session_membership *membership = NULL;
			if (match->state != _network_session_state_none && match->membership_version != NONE)
				membership = (s_network_session_membership *)&match->membership_version;
			for (long i = 0; i < membership->member_count; i++)
			{
				if (network_session_find_member(party, &membership->members[i].identity) != NONE)
					mask |= 1 << i;
			}
		}
	}
	return mask;
}

// Tells if the session's game variant is juggernaut.
// @retail 0x53d90
inline bool voice_game_is_juggernaut(void)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
	if (variant && variant->engine_type == _match_engine_juggernaut)
		return true;
	return false;
}

// Tells if the game splits its players into sides: a team game or juggernaut.
// @retail 0x53d40
bool voice_game_has_sides(void)
{
	bool uses_teams = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		uses_teams = TEST_FIELD_BIT(g_current_game->variant_flags.teams_enabled);
	bool is_juggernaut = voice_game_is_juggernaut();
	if (uses_teams || is_juggernaut)
		return true;
	return false;
}

// Checks whether the simulation has a confirmed record for this player while the game runs.
// @retail 0x54df0
bool voice_player_is_in_world(long player_index)
{
	bool result = false;
	if (voice_available() && g_current_game && g_current_game->is_running)
	{
		c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
		if (world)
			result = world_player_get(world, player_index) && simulation_world_player_is_confirmed(world, player_index);
	}
	return result;
}

// Gets the record of a player that is in the world of a running game, or NULL.
// @retail 0x54e60
byte *voice_get_world_player(long player_index)
{
	byte *result = NULL;
	if (voice_available() && voice_player_is_in_world(player_index))
	{
		long datum_index = NONE;
		if (player_index != NONE)
		{
			s_player_datum *player = (s_player_datum *)(g_player_records->data + g_player_records->size * player_index);
			datum_index = (player->identifier << k_record_pool_salt_shift) | player_index;
		}
		result = (byte *)PLAYER_DATUM_AT(datum_index);
	}
	return result;
}

// Returns true if a player in the world still counts as alive for voice chat.
// A player with a unit or no previous unit counts as alive.
// After death, the previous unit keeps the player in live chat for up to one second.
// @retail 0x589e0
bool voice_player_is_alive(long player_index)
{
	bool result = false;
	if (voice_player_is_in_world(player_index))
	{
		s_player_datum *player = (s_player_datum *)voice_get_world_player(player_index);
		if (player)
		{
			if (player->unit_index != NONE || player->previous_unit_index == NONE)
				result = true;
			else
			{
				long previous_object = player->previous_unit_index;
				s_unit_record *object = UNIT_RECORD_AT(previous_object);
				long elapsed = g_game_time_globals->game_time - object->death_time;
				real seconds = (real)elapsed * g_game_time_globals->seconds_per_tick;
				if (k_voice_death_grace_seconds >= seconds)
					result = true;
			}
		}
	}
	return result;
}

// Returns the mask of potential listeners for a player in a running game.
// Dead players reach other dead players on their side, or all other dead players in games without sides.
// Live players reach nearby and radio listeners. The recipient masks come from the global settings.
// @retail 0x56bd0
long voice_player_settings_get_game_recipients(s_voice_player_settings *settings, long player)
{
	long result = 0;
	if (settings->initialized)
	{
		bool active = false;
		if (voice_available())
			active = g_voice_globals.mode == _voice_mode_in_game;
		if (active && voice_player_is_in_world(player) && voice_get_world_player(player))
		{
			if (!voice_player_is_alive(player))
				result = voice_player_settings_get_dead_recipient_mask(&g_voice_routing.settings, player);
			else
			{
				long nearby = 0;
				if (g_voice_routing.settings.initialized)
					nearby = g_voice_routing.settings.proximity_masks[player];
				long radio = 0;
				if (g_voice_routing.settings.initialized)
					radio = g_voice_routing.settings.radio_recipient_masks[player];
				result = nearby | radio;
			}
		}
	}
	return result;
}

// Sets the voice mode from the session state. Game chat requires both the game loop and the simulation to run.
// A team match splits lobby chat by team while starting or not running.
// After the match everyone shares one lobby.
// @retail 0x544e0
void voice_update_mode(void)
{
	long state = _session_manager_state_none;
	if (g_session_lifecycle_state.initialized)
		state = g_session_lifecycle_state.state;
	switch (state)
	{
	case _session_manager_state_in_game:
		if (!game_loop_running() || !simulation_is_running())
		{
			g_voice_globals.mode = _voice_mode_lobby;
			break;
		}
	set_active_mode:
		g_voice_globals.mode = _voice_mode_in_game;
		break;
	case _session_manager_state_pre_game:
	case _session_manager_state_start_game:
	case _session_manager_state_post_game:
	case _session_manager_state_joining:
	case _session_manager_state_matchmaking:
	case _session_manager_state_post_match:
		g_voice_globals.mode = _voice_mode_lobby;
		break;
	case _session_manager_state_in_match:
		if (game_loop_running() && simulation_is_running())
		{
			goto set_active_mode;
		}
		// Until play starts, the match uses lobby chat.
	case _session_manager_state_start_match:
		{
			s_game_variant *variant = (s_game_variant *)network_session_interface_get_game_variant();
			if (variant && (variant->rule_flags & k_variant_teams_flag))
				g_voice_globals.mode = _voice_mode_lobby_by_team;
			else
				g_voice_globals.mode = _voice_mode_lobby;
		}
		break;
	default:
		g_voice_globals.mode = _voice_mode_off;
		break;
	}
}

// Returns true if the lobby allows the listener to hear the talker.
// Only a team lobby requires the same assigned team.
// The caller uses true as _voice_route_radio and false as _voice_route_none.
// @retail 0x57b60
long voice_lobby_allows_talker(long listener, long talker)
{
	bool skip_team_check = !voice_available() || g_voice_globals.mode != _voice_mode_lobby_by_team;
	if (!skip_team_check)
	{
		s_network_session_player *players = NULL;
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = voice_membership_get_players(membership)->players;
		dword mask = voice_get_player_mask_inlined();
		if ((mask & (1 << listener)) && (mask & (1 << talker)))
		{
			// Each player stores the assigned properties as bytes. The team is signed so NONE stays negative.
			long listener_team = ((s_player_properties *)players[listener].assigned_properties)->team;
			long talker_team = ((s_player_properties *)players[talker].assigned_properties)->team;
			if (listener_team != NONE && talker_team != NONE && listener_team == talker_team)
				return true;
		}
	}
	if (skip_team_check)
		return true;
	return false;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Returns the mask of potential listeners for a player in the lobby.
// The ordinary lobby includes every session player, including the talker.
// A team lobby includes only other players on the talker's assigned team.
// @retail 0x56c60
dword voice_player_settings_get_lobby_recipients(s_voice_player_settings *settings, long player)
{
	dword result = 0;
	if (settings->initialized && g_voice_globals.initialized && g_voice_xhv.initialized)
	{
		if (g_voice_globals.mode == _voice_mode_lobby || g_voice_globals.mode == _voice_mode_lobby_by_team)
		{
			long mode = g_voice_globals.mode;
			dword mask = 0;
			// Keep the mode read before the membership lookup in the original compiler.
			_ReadWriteBarrier();
			byte *membership = (byte *)voice_get_membership();
			if (membership)
				mask = voice_membership_get_players(membership)->player_mask;
			if (mode == _voice_mode_lobby_by_team)
			{
				s_network_session_player *players = voice_player_records(voice_get_players());
				if (mask & (1 << player))
				{
					long team = ((s_player_properties *)players[player].assigned_properties)->team;
					for (long i = 0; i < k_voice_player_slots; i++)
					{
						if (i != player && (mask & (1 << i)))
						{
							long other_team = ((s_player_properties *)players[i].assigned_properties)->team;
							if (team != NONE && other_team != NONE && team == other_team)
								result |= 1 << i;
						}
					}
				}
			}
			else
				result = mask;
		}
	}
	return result;
}
#pragma function(_ReadWriteBarrier)

// Tells if a local and a remote player are on the same side, or the game has no sides.
// @retail 0x57270
bool voice_players_on_same_side(long local_player, long remote_player)
{
	bool result = false;
	s_network_session_player *players = voice_get_players_inlined();
	dword local_mask = voice_get_local_player_mask();
	dword mask = voice_get_player_mask_inlined();
	if ((mask & (1 << local_player)) && (mask & (1 << remote_player)) &&
		(local_mask & (1 << local_player)) && !(local_mask & (1 << remote_player)))
	{
		if (!voice_game_has_sides())
			result = true;
		else if (voice_game_is_juggernaut())
		{
			if (!juggernaut_is((short)local_player) && !juggernaut_is((short)remote_player))
				result = true;
		}
		else
		{
			long team = ((s_player_properties *)players[local_player].assigned_properties)->team;
			long other_team = ((s_player_properties *)players[remote_player].assigned_properties)->team;
			if (team != NONE && other_team != NONE && team == other_team)
				result = true;
		}
	}
	return result;
}

// Measures from the listener's current or previous unit to the talker's current unit.
// Returns -1 if either position is unavailable.
// @retail 0x57a80
real voice_get_player_distance(long listener, long talker)
{
	point3f listener_position = { 0 };
	point3f talker_position = { 0 };
	real result = k_voice_distance_unavailable;
	if (voice_player_is_in_world(listener))
	{
		s_player_datum *world_player = (s_player_datum *)voice_get_world_player(listener);
		if (world_player)
		{
			long listener_unit = NONE;
			if (world_player->unit_index != NONE)
				listener_unit = world_player->unit_index;
			else if (world_player->previous_unit_index != NONE)
				listener_unit = world_player->previous_unit_index;
			if (listener_unit != NONE)
			{
				unit_get_body_marker_position(listener_unit, &listener_position);
				if (voice_player_is_in_world(talker))
				{
					world_player = (s_player_datum *)voice_get_world_player(talker);
					if (world_player && world_player->unit_index != NONE)
					{
						unit_get_body_marker_position(world_player->unit_index, &talker_position);
						double x = (double)talker_position.x - listener_position.x;
						double y = (double)talker_position.y - listener_position.y;
						double z = (double)talker_position.z - listener_position.z;
						double sum = z * z + x * x;
						sum += y * y;
						double const &distance = sqrt(sum);
						result = (real)distance;
					}
				}
			}
		}
	}
	return result;
}

/* Returns the member index of the session's voice relay.
   The call inside is not expanded, to match the original's code. */
#pragma inline_depth(0)
static __forceinline long voice_session_get_relay_member(c_network_game_session *session)
{
	return session->get_voice_relay_index();
}
#pragma inline_depth(255)

// Selects the voice relay on the host and uses the host's choice on other machines.
// The host picks the peer with the highest upload rate that reaches every member, meets both bandwidth
// limits and has no strict network address translation (NAT). In the lobby the host is the fallback.
// @retail 0x53e30
void voice_choose_relay_member(void)
{
	g_voice_globals.relay_member_index = NONE;
	if (voice_available())
	{
		c_network_game_session *session = NULL;
		if (voice_get_session(&session))
		{
			s_network_session_membership *membership = (s_network_session_membership *)voice_get_membership();
			long current = voice_get_current_member();
			long host = voice_get_host_member();
			if (membership && current != NONE && host != NONE)
			{
				if (current == host)
				{
					long best_upload = 0;
					long relay = NONE;
					long count = membership->member_count;
					for (long i = 0; i < count; i++)
					{
						s_session_member *member = &membership->members[i];
						// The first word of the latency report needs one bit set for every machine.
						if (current != i && member->properties.address_translation_mode != _online_nat_type_strict &&
							member->properties.downstream_bandwidth >= g_network_configuration.minimum_relay_download &&
							member->properties.estimated_bandwidth >= g_network_configuration.minimum_relay_upload &&
							((dword *)member->properties.member_latency)[_reachable_member_mask] == (1U << count) - 1 &&
							member->properties.estimated_bandwidth > best_upload)
						{
							relay = i;
							best_upload = member->properties.estimated_bandwidth;
						}
					}
					if (relay == NONE && !voice_mode_is_in_game())
						relay = current;
					if (voice_session_get_relay_member(session) != relay)
						session->set_voice_relay_index(relay);
					g_voice_globals.relay_member_index = relay;
				}
				else
					g_voice_globals.relay_member_index = voice_session_get_relay_member(session);
			}
		}
	}
}

/* How a player hears another. */
enum e_voice_route
{
	_voice_route_none,
	_voice_route_radio,             /* also outside a game */
	_voice_route_fellow_dead,
	_voice_route_nearby
};

/* How the voice of a talker is played for a player. */
enum e_voice_playback
{
	_voice_playback_none,
	_voice_playback_headset,
	_voice_playback_speakers,
	_voice_playback_at_position     /* on the speakers, from where the talker is */
};

// Chooses how a listener can hear a talker in a game (e_voice_route).
// Radio lets a live talker reach players on the same side regardless of distance.
// In games without sides, every remote player in the world qualifies.
// The White button or D-pad up starts a transmission. In voice_radio_effects.cpp,
// voice_observer_update_local_talkers builds the list of radio recipients.
// The sender sets talks_by_radio when that list has recipients. The same packet can
// reach nearby opponents. Those in range qualify for nearby chat.
// voice_route_apply_port_state then checks mutes and output settings.
// @retail 0x57c20
long voice_player_settings_choose_route(s_voice_player_settings *settings, long listener, long talker, long talks_by_radio)
{
	long result = _voice_route_none;
	s_network_session_player *players = voice_get_players_inlined();
	if (players)
	{
		dword nearby = 0;
		if (settings->initialized)
			nearby = settings->proximity_masks[listener];
		if (!voice_player_is_alive(listener) && !voice_player_is_alive(talker))
			result = _voice_route_fellow_dead;
		else if (voice_player_is_alive(talker))
		{
			// Prefer radio when the listener is on the talker's side.
			if (talks_by_radio == _voice_radio)
			{
				if (!voice_game_has_sides())
				{
					result = _voice_route_radio;
					goto done;
				}
				if (voice_game_is_juggernaut())
				{
					if (!juggernaut_is((short)listener) && !juggernaut_is((short)talker))
					{
						result = _voice_route_radio;
						goto done;
					}
				}
				else
				{
					long team = ((s_player_properties *)players[listener].assigned_properties)->team;
					long talker_team = ((s_player_properties *)players[talker].assigned_properties)->team;
					if (team != NONE && talker_team != NONE && team == talker_team)
					{
						result = _voice_route_radio;
						goto done;
					}
				}
			}

			// Nearby chat still works across team lines.
			if (nearby & (1 << talker))
				result = _voice_route_nearby;
		}
	}
done:
	return result;
}

// Returns true if player has muted other.
// This speaker check rereads the volatile initialization flags.
// The per-player check below uses ordinary loads.
static __forceinline bool voice_player_is_muted_inlined(long player, long other)
{
	bool result = false;
	if (voice_available())
		result = (g_voice_globals.mute_masks[player] & (1 << other)) != 0;
	return result;
}

// Returns true if player has muted other. This check uses the ordinary initialization flags.
static __forceinline bool voice_player_has_muted(long player, long other)
{
	bool is_muted = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		is_muted = (g_voice_globals.mute_masks[player] & (1 << other)) != 0;
	return is_muted;
}

/* Returns the requested playback mode, or silence for speaker playback if any local player
   has muted the talker. All players on this machine hear the speakers. */
static __forceinline long voice_route_drop_if_muted(long talker, long playback)
{
	if (playback == _voice_playback_speakers || playback == _voice_playback_at_position)
	{
		dword local_mask = voice_get_local_player_mask();
		for (long local = 0; local < k_voice_player_slots; local++)
			if ((local_mask & (1 << local)) && voice_player_is_muted_inlined(local, talker))
			{
				playback = _voice_playback_none;
				return playback;
			}
	}
	return playback;
}

// Chooses how a listener hears a talker from the voice route and the controller's output setting.
// Either player can mute the conversation. Any local player's mute also blocks speaker playback.
// The result selects silence, the headset, even speaker playback or sound from the talker's position.
// @retail 0x57d60
long voice_route_apply_port_state(long route, long listener, long talker)
{
	long playback = _voice_playback_none;
	if (voice_player_has_muted(listener, talker) || voice_player_has_muted(talker, listener))
		goto failed;
	{
		// Choose the default output for this route.
		switch (route)
		{
		case _voice_route_none:
			playback = _voice_playback_none;
			goto done;
		case _voice_route_radio:
			playback = (voice_read_enabled_mask() & (1 << listener)) ? _voice_playback_headset : _voice_playback_speakers;
			break;
		case _voice_route_fellow_dead:
			playback = _voice_playback_speakers;
			break;
		case _voice_route_nearby:
			playback = _voice_playback_at_position;
			break;
		default:
			goto done;
		}

		// The controller can force a particular output or silence the voice.
		long controller = voice_get_player_controller_index(listener);
		if (controller == NONE)
		{
			playback = _voice_playback_none;
			goto done;
		}
		switch (voice_get_port_state(controller))
		{
		case _voice_output_speakers:
			if (playback == _voice_playback_at_position)
			{
				// Preserve the positional mix and make that branch explicit to the compiler.
				__assume(playback == _voice_playback_at_position);
			}
			else
				playback = _voice_playback_speakers;
			break;
		case _voice_output_headset:
			playback = _voice_playback_headset;
			goto done;
		case _voice_output_off:
			playback = _voice_playback_none;
			goto done;
		}

		// Everyone on this machine can hear the speakers.
		playback = voice_route_drop_if_muted(talker, playback);
	}
	goto done;
failed:
	playback = _voice_playback_none;
done:
	return playback;
}

// Finds the dead remote players on the same side that each dead local player may talk to.
// @retail 0x577d0
void __stdcall voice_player_settings_update_dead(s_voice_player_settings *settings)
{
	dword local_mask = voice_get_local_player_mask();
	s_network_session_player *players = voice_get_players_inlined();
	dword mask = voice_get_player_mask_inlined();
	memset(settings->dead_recipient_masks, 0, sizeof(settings->dead_recipient_masks));
	if (players)
	{
		for (long local = 0; local < k_voice_player_slots; local++)
		{
			if ((local_mask & (1 << local)) && voice_player_is_in_world(local) && !voice_player_is_alive(local))
			{
				for (long other = 0; other < k_voice_player_slots; other++)
				{
					if ((mask & (1 << other)) && !(local_mask & (1 << other)) &&
						voice_player_is_in_world(other) && !voice_player_is_alive(other))
					{
						if (!voice_game_has_sides())
							settings->dead_recipient_masks[local] |= 1 << other;
						else if (voice_game_is_juggernaut())
						{
							if (!juggernaut_is((short)local) && !juggernaut_is((short)other))
								settings->dead_recipient_masks[local] |= 1 << other;
						}
						else
						{
							long team = ((s_player_properties *)players[local].assigned_properties)->team;
							long other_team = ((s_player_properties *)players[other].assigned_properties)->team;
							if (team != NONE && other_team != NONE && team == other_team)
								settings->dead_recipient_masks[local] |= 1 << other;
						}
					}
				}
			}
		}
	}
}

// Sets the headsets a talker plays on and mutes the others. Selecting a headset also resets the speaker mix to center.
// @retail 0x583c0
void voice_talker_set_headset_listeners(s_voice_player_settings *settings, dword players, long talker)
{
	dword ports = 0;
	for (long listener = 0; listener < k_voice_player_slots; listener++)
	{
		long port = NONE;
		if (voice_available() && (voice_get_local_player_mask() & (1 << listener)))
		{
			s_network_session_player *session_players = voice_get_players_inlined();
			if (session_players)
				port = session_players[listener].controller_index;
		}
		if (players & (1 << listener))
		{
			settings->headset_talker_masks[listener] |= 1 << talker;
			if (port != NONE)
				ports |= 1 << port;
		}
		else
			settings->headset_talker_masks[listener] &= ~(1 << talker);
	}
	for (long port = 0; port != NONE; port = voice_port_next_index(port))
	{
		if (ports & (1 << port))
		{
			DSMIXBINVOLUMEPAIR pair = {0};
			DSMIXBINS bins = {0};
			bins.dwMixBinCount = 1;
			bins.lpMixBinVolumePairs = &pair;
			pair.dwMixBin = _mixbin_center;
			pair.lVolume = 0;
			if (g_voice_xhv.initialized)
				g_voice_xhv.engine->SetMixBinMapping(voice_xuid(talker), k_voice_speakers_port, &bins);
			if (g_voice_xhv.initialized)
				g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), port, k_voice_playback_first);
		}
		else if (g_voice_xhv.initialized)
			g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), port, k_voice_playback_muted);
	}
}

/* Returns the unit index used to measure the player's distance for nearby chat.
   Uses the current unit first, then the previous unit. Returns NONE if neither is available. */
static __forceinline long voice_proximity_object(long player_index)
{
	long object_index = NONE;
	if (voice_player_is_in_world(player_index))
	{
		s_player_datum *player = (s_player_datum *)voice_get_world_player(player_index);
		if (player)
		{
			if (player->unit_index != NONE)
				object_index = player->unit_index;
			else if (player->previous_unit_index != NONE)
				object_index = player->previous_unit_index;
		}
	}
	return object_index;
}

// Finds the remote players within range of each local player for nearby chat. The range extends a little
// beyond that of the motion sensor.
// The two position calls stay out of line to match the original's code.
// @retail 0x57080
void __stdcall voice_player_settings_update_proximity(s_voice_player_settings *settings)
{
	dword players = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = voice_membership_get_players(membership)->player_mask;
	}
	dword local = voice_get_local_player_mask();
	// Each local player gets a fresh list of nearby voices.
	memset(settings->proximity_masks, 0, sizeof(settings->proximity_masks));
	for (long local_player = 0; local_player < k_voice_player_slots; local_player++)
	{
		if ((local & (1 << local_player)) && voice_player_is_in_world(local_player))
		{
			long local_unit = voice_proximity_object(local_player);
			if (local_unit != NONE)
			{
				point3f local_position;
#pragma inline_depth(0)
				unit_get_body_marker_position(local_unit, &local_position);
#pragma inline_depth()
				// Players on the same console stay off the list.
				for (long remote_player = 0; remote_player < k_voice_player_slots; remote_player++)
				{
					dword bit = 1 << remote_player;
					if ((players & bit) && !(local & bit) && voice_player_is_in_world(remote_player))
					{
						long remote_unit = voice_proximity_object(remote_player);
						if (remote_unit != NONE)
						{
							point3f remote_position;
#pragma inline_depth(0)
							unit_get_body_marker_position(remote_unit, &remote_position);
#pragma inline_depth()
							// Height counts toward the distance between players.
							real x = remote_position.x - local_position.x;
							real y = remote_position.y - local_position.y;
							real z = remote_position.z - local_position.z;
							real squared = z * z;
							squared += x * x;
							squared += y * y;
							real range = k_default_voice_range;
							if (g_hud_tag_settings)
								range = g_hud_tag_settings->motion_sensor_range;
							if (sqrtf(squared) <= range + k_voice_range_margin)
								settings->proximity_masks[local_player] |= bit;
						}
					}
				}
			}
		}
	}
}

// Returns whether the route includes the given machine.
static __forceinline bool voice_route_contains_member(dword members, long member_index)
{
	dword tested_members = members;
	dword member_bit = 1 << member_index;
	return (bool)(tested_members & member_bit);
}

// Moves allowed members from remaining, those still without voice, to selected, those who get it directly.
// They go in index order, and each takes one of the direct deliveries that capacity counts.
// With reserve_relay_slot the relay is skipped and the last delivery is kept for it. A member gets that one only
// if it is the last to remain and nobody before it needed the relay. Otherwise needs_relay becomes true.
// @retail 0x56790
void voice_route_take_members(dword *remaining, long *capacity, dword allowed, word *selected,
	bool reserve_relay_slot, long relay, bool *needs_relay)
{
	for (long i = 0; i < k_maximum_voice_members; i++)
	{
		dword bit = 1 << i;
		if (voice_route_contains_member(*remaining, i) && (allowed & bit) && *capacity > 0 &&
			(!reserve_relay_slot || relay != i))
		{
			if (*capacity == 1 && reserve_relay_slot)
			{
				*needs_relay = *needs_relay || bit != *remaining;
				if (*needs_relay)
					break;
			}
			*selected |= (word)(1 << i);
			*remaining &= ~bit;
			(*capacity)--;
		}
	}
}

// Writes queued voice for a member while voice is enabled and returns the byte count.
// Written entries no longer wait for this member.
// @retail 0x53b00
long __stdcall voice_write_packet(long member_index, byte *output, long capacity)
{
	long result = 0;
	if (voice_is_enabled())
		result = voice_channels_write_packet(output, &g_voice_channels, member_index, capacity);
	return result;
}

// Chooses which members receive voice directly and which receive it through the relay. Direct routes favor
// party members in a match. A reachable relay takes the last slot if needed, or everything under a routing
// restriction. Where no relay can be used, members out of reach or beyond the limit of direct deliveries get no
// voice.
// @retail 0x565c0
void __stdcall voice_routing_build_route(s_voice_routing *routing, dword remaining, s_voice_route *output)
{
	output->members = output->deferred_members = 0;
	if (routing->enabled == 0 || !remaining)
		return;
	long capacity = voice_get_recipient_limit();
	if (capacity <= 0)
		return;
	bool reserve_relay_slot = voice_is_relayed();
	long relay = voice_get_relay_member_index();
	long restriction = _voice_routing_unrestricted;
	if (g_voice_globals.initialized)
		restriction = g_voice_globals.routing_restriction;
	dword reachable = voice_get_connected_members();
	word selected = output->members;
	bool needs_relay = false;
	word deferred = output->deferred_members;

	// A reachable relay takes over every delivery when routing is restricted.
	if (!voice_route_contains_member(reachable, relay))
		reserve_relay_slot = false;
	else if (reserve_relay_slot &&
		(restriction == _voice_routing_by_relay || restriction == _voice_routing_by_relay_or_to_one))
	{
		needs_relay = true;
		goto finish;
	}
	if (restriction == _voice_routing_by_relay_or_to_one)
		capacity = 1;
	{
		// Set aside unreachable machines. Give party members first choice of direct slots.
		long kind = voice_get_session_kind();
		deferred = (word)(remaining & ~reachable);
		remaining &= reachable;
		if (deferred)
			needs_relay = true;
		dword party_members = kind == _network_session_kind_match ? voice_get_shared_session_members() : 0;
		if (kind == _network_session_kind_match)
			voice_route_take_members(&remaining, &capacity, party_members, &selected,
				reserve_relay_slot, relay, &needs_relay);
		if (capacity != 1 || !reserve_relay_slot || !needs_relay)
			voice_route_take_members(&remaining, &capacity, k_all_voice_members, &selected,
				reserve_relay_slot, relay, &needs_relay);
	}
finish:
	// Use the reserved slot for outstanding deliveries, including the relay's own copy.
	if (reserve_relay_slot)
	{
		if (needs_relay)
		{
			word_flags_set(&selected, relay, true);
			deferred |= (word)remaining;
		}
		else if (voice_route_contains_member(remaining, relay))
		{
			word_flags_set(&selected, relay, true);
			word_flags_set(&deferred, relay, true);
		}
	}
	else
		deferred = 0;
	output->members = selected;
	output->deferred_members = deferred;
}

// Records the players of the session, and drops the voice waiting in the channels when they have changed
// since the last call. `reason` says what has changed, but nothing reads it.
// @retail 0x54590
void voice_channels_reset_on_player_change(void)
{
	void *session_players = voice_get_players_inlined();
	/* Written this way to match the original's code: the mask is looked up here, not with
	   voice_get_player_mask. */
	dword mask = 0;
	if (voice_available())
	{
		void *membership = voice_get_membership();
		if (membership)
		{
			s_voice_session_players *collection = voice_membership_get_players(membership);
			mask = collection->player_mask;
		}
	}

	// A new user can occupy an old slot without changing the player mask. The identity compared here and saved
	// below is the XUID that a player record starts with (user_id and user_flags), or zeros for an empty slot.
	s_network_session_player *players = voice_player_records(session_players);
	char reason[k_voice_text_size];
	reason[0] = 0;
	dword empty[k_voice_identity_words];
	memset(empty, 0, sizeof(empty));
	if ((dword)g_voice_globals.previous_player_mask != mask)
	{
		strncpy(reason, "session player mask change", sizeof(reason));
		reason[sizeof(reason) - 1] = 0;
	}
	else
	{
		bool changed = false;
		for (long i = 0; i < k_voice_player_slots; i++)
		{
			const long *previous = &g_voice_globals.previous_player_ids[i * k_voice_identity_words];
			const void *identity = mask & (1 << i) ? (const void *)&players[i] : empty;
			if (memcmp(previous, identity, sizeof(empty)))
			{
				changed = true;
				break;
			}
		}
		if (!changed)
			return;
		voice_sprintf(reason, "player identifier change");
	}

	// Save the new identities before dropping voice queued for the old ones.
	g_voice_globals.previous_player_mask = mask;
	for (long i = 0; i < k_voice_player_slots; i++)
	{
		if (mask & (1 << i))
			memcpy(&g_voice_globals.previous_player_ids[i * k_voice_identity_words], &players[i], sizeof(empty));
		else
			memcpy(&g_voice_globals.previous_player_ids[i * k_voice_identity_words], empty, sizeof(empty));
	}
	voice_channels_reset(&g_voice_channels);
}

// Updates the local port mode and checks the online mute list for remote players.
// It saves the player's voice flags and mute mask in the local user record for the session.
// @retail 0x541a0
void __stdcall voice_update_local_talker(long player)
{
	long port = voice_get_player_controller_index(player);
	bool can_talk = false;
	if (port != NONE)
	{
		s_network_session_player *players = voice_get_players_inlined();
		bool voice_off = g_voice_globals.port_states[port] == _voice_output_off;
		bool account_allows_voice = true;
		long mode = g_voice_xhv.initialized ? g_voice_xhv.port_modes[port] : (long)_voice_port_off;
		if (TEST_FIELD_BIT(g_player_slots[port].live))
			account_allows_voice = player_slot_can_use_voice(port);
		can_talk = voice_port_can_talk(port) && !voice_off && account_allows_voice;

		// Switch chat on or off without interrupting voice mail.
		if (!voice_off && account_allows_voice)
		{
			if (mode == _voice_port_off)
				voice_set_port_mode(port, _voice_port_chat);
		}
		else if (mode == _voice_port_chat)
			voice_set_port_mode(port, _voice_port_off);

		// Report whether voice is off, ability to talk and account restriction separately.
		if (voice_off)
			g_voice_globals.player_voice_flags[player] |= _voice_player_turned_off_flag;
		else
			g_voice_globals.player_voice_flags[player] &= ~_voice_player_turned_off_flag;
		if (can_talk)
			g_voice_globals.player_voice_flags[player] |= _voice_player_can_talk_flag;
		else
			g_voice_globals.player_voice_flags[player] &= ~_voice_player_can_talk_flag;
		if (!account_allows_voice)
			g_voice_globals.player_voice_flags[player] |= _voice_player_restricted_flag;
		else
			g_voice_globals.player_voice_flags[player] &= ~_voice_player_restricted_flag;

		// Match online identities to remote slots once the mute list has arrived.
		if (TEST_FIELD_BIT(g_player_slots[port].live))
		{
			XONLINE_MUTELISTUSER *users = NULL;
			long count = g_online_mutelist_globals.user_counts[port];
			if (count != NONE)
			{
				users = g_online_mutelist_globals.users[port];
				if (!users)
					goto publish_properties;
				dword player_mask = voice_get_player_mask();
				dword local_mask = voice_get_local_player_mask();
				for (long other = 0; other < k_voice_player_slots; other++)
				{
					if ((player_mask & (1 << other)) && !(local_mask & (1 << other)))
					{
						bool muted = false;
						for (long i = 0; i < count; i++)
							if (!memcmp(&users[i], &players[other], sizeof(XUID)))
							{
								muted = true;
								break;
							}
						if (muted)
							g_voice_globals.mute_masks[player] |= (word)(1 << other);
						else
							g_voice_globals.mute_masks[player] &= (word)~(1 << other);
					}
				}
			}
		}
	publish_properties:
		voice_update_local_properties(port);
	}

	// A player without a controller also loses the ability to talk.
	if (can_talk)
		g_voice_globals.voice_enabled_mask |= (word)(1 << player);
	else
		g_voice_globals.voice_enabled_mask &= (word)~(1 << player);
}

// Updates each session player as a local or remote talker, and unregisters the talkers that have left.
// @retail 0x54030
void voice_update_talkers(void)
{
	if (voice_get_players_inlined())
	{
		dword local = voice_get_local_player_mask();
		dword players = voice_get_player_mask_inlined();
		for (long i = 0; i < k_voice_player_slots; i++)
		{
			if (players & (1 << i))
			{
				if (local & (1 << i))
				{
					if (voice_has_remote_talker_inlined(i) &&
						g_voice_xhv.initialized && (g_voice_xhv.processing_mode_mask & (1 << _voice_port_chat)))
						g_voice_xhv.engine->UnregisterRemoteTalker(voice_xuid(i));
					voice_update_local_talker(i);
				}
				else
					voice_update_remote_talker(i);
			}
			else
			{
				if (voice_has_remote_talker_inlined(i) &&
					g_voice_xhv.initialized && (g_voice_xhv.processing_mode_mask & (1 << _voice_port_chat)))
					g_voice_xhv.engine->UnregisterRemoteTalker(voice_xuid(i));
				g_voice_globals.voice_enabled_mask &= ~(1 << i);
			}
		}
	}
}

class c_voice_observer;
void voice_observer_compute_mix_bins(long listener_index, c_voice_observer *observer, long *count,
	DSMIXBINVOLUMEPAIR *bins, const point3f *talker_position);

// Plays a talker evenly or from its unit's position, or mutes it on the speakers.
// Without a unit, positional playback keeps the existing mix.
// @retail 0x58590
void voice_talker_set_speaker_mix(long talker, long playback, c_voice_observer *observer, long listener_index)
{
	if (playback == _voice_playback_none)
	{
		if (g_voice_xhv.initialized)
			g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), k_voice_speakers_port, k_voice_playback_muted);
		return;
	}
	if (playback == _voice_playback_speakers)
	{
		DSMIXBINVOLUMEPAIR pairs[k_voice_mixbin_count] = {0};
		DSMIXBINS bins = {0};
		bins.dwMixBinCount = k_voice_front_mixbin_count;
		bins.lpMixBinVolumePairs = pairs;
		pairs[0].dwMixBin = _mixbin_direct_front_left;
		pairs[1].dwMixBin = _mixbin_direct_front_right;
		pairs[0].lVolume = 0;
		pairs[1].lVolume = 0;
		pairs[2].dwMixBin = _mixbin_center;
		pairs[2].lVolume = 0;
		voice_xhv_set_mix_bins(&g_voice_xhv, talker, k_voice_speakers_port, &bins);
	}
	else if (playback == _voice_playback_at_position)
	{
		point3f position = {0};
		if (voice_player_is_in_world(talker))
		{
			s_player_datum *world_player = (s_player_datum *)voice_get_world_player(talker);
			if (world_player && world_player->unit_index != NONE)
			{
				unit_get_body_marker_position(world_player->unit_index, &position);
				DSMIXBINS bins = {0};
				DSMIXBINVOLUMEPAIR pairs[k_voice_mixbin_count] = {0};
				bins.lpMixBinVolumePairs = pairs;
				// The mix routine writes a signed count into the audio driver's 32-bit count field.
				voice_observer_compute_mix_bins(listener_index, observer, (long *)&bins.dwMixBinCount, pairs, &position);
				voice_xhv_set_mix_bins(&g_voice_xhv, talker, k_voice_speakers_port, &bins);
			}
		}
	}
	if (g_voice_xhv.initialized)
		g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), k_voice_speakers_port, k_voice_playback_first);
}

/* Each choice records a listener's output mode and, for positional sound, the talker's distance. */
struct s_voice_route_choice
{
	long listener_player_index;
	long mode;                      /* an e_voice_playback */
	real distance;
};

// Plays a talker on the headsets and speakers that the routes chosen for the local players ask for. On the
// speakers an even mix wins over a position, and among positions the nearest listener counts. A distance
// of -1 for an unknown position counts as the nearest.
// @retail 0x57eb0
void voice_talker_apply_routes(s_voice_player_settings *settings, long talker,
	const s_voice_route_choice *choices, long count)
{
	bool evenly = false;
	long nearest_choice = NONE;
	dword headset = 0;
	for (long i = 0; i < count; i++)
	{
		const s_voice_route_choice *choice = &choices[i];
		if (choice->mode == _voice_playback_headset)
			headset |= 1 << choice->listener_player_index;
		else
			headset &= ~(1 << choice->listener_player_index);
		if (choice->mode == _voice_playback_speakers || choice->mode == _voice_playback_at_position)
		{
			settings->speaker_talker_masks[choice->listener_player_index] |= 1 << talker;
			if (choice->mode == _voice_playback_speakers)
				evenly = true;
			else if (!evenly && choice->mode == _voice_playback_at_position &&
				(nearest_choice == NONE || choices[nearest_choice].distance > choice->distance))
				nearest_choice = i;
		}
		else
			settings->speaker_talker_masks[choice->listener_player_index] &= ~(1 << talker);
	}

	// Headsets are independent. The speakers share one mix for all local listeners.
	voice_talker_set_headset_listeners(settings, headset, talker);
	if (evenly)
	{
		DSMIXBINVOLUMEPAIR pairs[k_voice_mixbin_count] = {0};
		DSMIXBINS bins = {0};
		bins.dwMixBinCount = k_voice_front_mixbin_count;
		bins.lpMixBinVolumePairs = pairs;
		pairs[0].dwMixBin = _mixbin_direct_front_left;
		pairs[1].dwMixBin = _mixbin_direct_front_right;
		pairs[2].dwMixBin = _mixbin_center;
		pairs[0].lVolume = 0;
		pairs[1].lVolume = 0;
		pairs[2].lVolume = 0;
		if (g_voice_xhv.initialized)
			g_voice_xhv.engine->SetMixBinMapping(voice_xuid(talker), k_voice_speakers_port, &bins);
		if (g_voice_xhv.initialized)
			g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), k_voice_speakers_port, k_voice_playback_first);
	}
	else if (nearest_choice != NONE)
		voice_talker_set_speaker_mix(talker, _voice_playback_at_position, (c_voice_observer *)settings,
			choices[nearest_choice].listener_player_index);
	else if (g_voice_xhv.initialized)
		g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), k_voice_speakers_port, k_voice_playback_muted);
}

#pragma intrinsic(_ReadWriteBarrier)
// Routes every remote talker to the local players while no game is running, by team in team voice.
// @retail 0x57960
void __stdcall voice_player_settings_update_passive(s_voice_player_settings *settings)
{
	dword local = voice_get_local_player_mask();
	dword enabled = 0;
	if (voice_available())
		enabled = g_voice_globals.voice_enabled_mask;
	settings->routed_talker_mask = 0;
	for (long talker = 0; talker < k_voice_player_slots; talker++)
	{
		dword bit = 1 << talker;
		if (!(local & bit) && (enabled & bit) && voice_available() &&
			voice_xhv_has_remote_talker(&g_voice_xhv, talker))
		{
			s_voice_route_choice choices[k_voice_player_slots] = {0};
			// The original compiler walks the array from the mode field inside each choice.
			// The subtraction below reaches choices[listener].listener_player_index from that field.
			long *mode_cursor = &choices[0].mode;
			for (long listener = 0; listener < k_voice_player_slots;)
			{
				long playback = _voice_playback_none;
				if (local & (1 << listener))
				{
					// A true team check doubles as the radio route.
					long requested_route = voice_lobby_allows_talker(listener, talker);
					_ReadWriteBarrier();
					// Apply mutes and output settings after the lobby team check.
					playback = voice_route_apply_port_state(requested_route, listener, talker);
					if (playback != _voice_playback_none)
						settings->routed_talker_mask |= bit;
				}
				((s_voice_route_choice *)((byte *)mode_cursor -
					(long)offsetof(s_voice_route_choice, mode)))->listener_player_index = listener;
				*mode_cursor = playback;
				mode_cursor += sizeof(s_voice_route_choice) / sizeof(long);
				listener++;
			}
			voice_talker_apply_routes(settings, talker, choices, k_voice_player_slots);
		}
	}
}
#pragma function(_ReadWriteBarrier)

// Chooses how each local player hears a talker whose voice has just arrived in a running game.
// @retail 0x56df0
void __stdcall voice_talker_update_active_routes(s_voice_player_settings *settings, long talker, long talks_by_radio)
{
	bool active = false;
	if (settings->initialized && g_voice_globals.initialized && g_voice_xhv.initialized)
		active = voice_get_mode() == _voice_mode_in_game;
	if (active && voice_xhv_has_remote_talker(&g_voice_xhv, talker))
	{
		dword local = voice_get_local_player_mask();
		bool talker_in_world = voice_player_is_in_world(talker);
		s_voice_route_choice choices[k_voice_player_slots] = {0};
		s_voice_route_choice *choice = choices;
		for (long listener = 0; listener < k_voice_player_slots; listener++)
		{
			long playback = _voice_playback_none;
			if ((local & (1 << listener)) && voice_player_is_in_world(listener) && talker_in_world)
			{
				long requested = voice_player_settings_choose_route(settings, listener, talker, talks_by_radio);
				long listener_output = voice_route_apply_port_state(requested, listener, talker);
				if (requested == _voice_route_radio)
					settings->last_radio_time[talker] = g_game_time_globals->game_time;
				if (listener_output == _voice_playback_at_position)
					choice->distance = voice_get_player_distance(listener, talker);
				playback = listener_output;
				if (playback != _voice_playback_none)
					settings->routed_talker_mask |= 1 << talker;
			}
			choice->listener_player_index = listener;
			choice->mode = playback;
			choice++;
		}
		voice_talker_apply_routes(settings, talker, choices, k_voice_player_slots);
	}
}

// Updates which players hear each other, by the rules of a running game or of the lobby.
// @retail 0x56b70
void voice_player_settings_update(s_voice_player_settings *settings)
{
	if (settings->initialized)
	{
		if (voice_mode_is_active())
		{
			// c_voice_observer inherits these settings and adds functions but no fields.
			// The radio and death cutoff routines use the same settings through that class.
			voice_observer_play_death_cutoff((c_voice_observer *)settings);
			voice_player_settings_update_proximity(settings);
			voice_observer_update_local_talkers((c_voice_observer *)settings);
			voice_player_settings_update_dead(settings);
		}
		else if (voice_mode_is_passive())
			voice_player_settings_update_passive(settings);
	}
}

// Runs voice chat for a frame, updating the mode, talkers, relay and routes. In mail mode it still
// services the voice engine.
// @retail 0x53610
void voice_run_frame(void)
{
	if (voice_available())
	{
		voice_do_work();
		if (g_voice_globals.pool_mode == _voice_pool_chat)
		{
			voice_update_session_kind();
			voice_update_mode();
			long kind = _network_session_kind_none;
			if (voice_available())
				kind = g_voice_globals.session_kind;
			if (kind == _network_session_kind_none)
				g_voice_globals.mode = _voice_mode_off;
			voice_channels_reset_on_player_change();
			// Keep the inline query as a function pointer for the original compiler.
			bool (*query_enabled)(void) = voice_is_enabled;
			if (!query_enabled())
			{
				voice_xhv_unregister_remote_talkers(&g_voice_xhv);
				voice_reset_talkers();
			}
			else
			{
				voice_update_talkers();
				voice_choose_relay_member();
				voice_player_settings_update(&g_voice_routing.settings);
				if (g_voice_recipient_mask_table.enabled)
					voice_recipient_masks_update(&g_voice_recipient_mask_table);
			}
		}
	}
}

// Returns the packet's count or player index clamped to the caller's range.
static inline long voice_packet_clamp_value(byte value, long minimum, long maximum)
{
	if (value < minimum)
		return minimum;
	if (value > maximum)
		return maximum;
	return value;
}

// Plays entries addressed to this machine for registered talkers. The relay queues copies for
// the remaining destinations it can reach directly within its limit. Returns the bytes consumed
// or NONE if an entry fails validation.
// @retail 0x55e10
long __stdcall voice_channel_read_entries(s_voice_channel *channel,
	byte *channel_data, long size, bool relay)
{
	long consumed;
	// The outer packet reader accepts 1 to 15 entries per channel. This check accepts 1 to 16.
// The outgoing queue has 16 slots. voice_channel_add_packet clears it before the 16th entry.
	if (voice_packet_clamp_value(((s_voice_channel_header *)channel_data)->entry_count, 1,
		k_maximum_voice_queue_entries) != ((s_voice_channel_header *)channel_data)->entry_count)
	{
		consumed = NONE;
	}
	else
	{
		u_voice_wire_entry *entry = (u_voice_wire_entry *)(channel_data + k_voice_channel_header_size);
		consumed = k_voice_channel_header_size;
		size -= consumed;
		long entry_size = relay ? k_voice_relay_entry_size : k_voice_entry_size;
		for (long i = 0; i < ((s_voice_channel_header *)channel_data)->entry_count; i++)
		{
			if (size < entry_size)
			{
				consumed = NONE;
				break;
			}

			if (relay)
			{
				// A relay entry must name at least one destination.
				long member = voice_get_current_member();
				if (member == NONE || entry->talks_by_radio >= k_voice_radio_flag_count)
				{
					consumed = NONE;
					break;
				}
				word members = entry->relay.members;
				if (!members)
				{
					consumed = NONE;
					break;
				}

				// Play our copy once and remove this machine from the forwarding mask.
				if (members & (1 << member))
				{
					if (voice_has_remote_talker(channel->index))
					{
						voice_talker_update_active_routes(&g_voice_routing.settings, channel->index, entry->talks_by_radio);
						voice_submit_incoming_packet(channel->index, entry->relay.data, k_voice_data_size);
					}
					members &= ~(1 << member);
				}

				// Queue the remaining copies on the original talker's channel.
				if (members)
				{
					s_voice_route route;
					route.members = 0;
					route.deferred_members = 0;
					voice_routing_build_route(&g_voice_routing, members, &route);
					// The validated radio byte can only be false or true.
					voice_channel_add_packet(channel, &route,
						entry->relay.data, k_voice_data_size, (const bool *)&entry->talks_by_radio);
				}
			}
			else
			{
				// A direct entry carries only the radio byte and compressed voice data.
				if (entry->talks_by_radio >= k_voice_radio_flag_count)
				{
					consumed = NONE;
					break;
				}
				if (voice_has_remote_talker_inlined(channel->index))
				{
					voice_talker_update_active_routes(&g_voice_routing.settings, channel->index, entry->talks_by_radio);
					voice_submit_incoming_packet(channel->index, entry->direct.data, k_voice_data_size);
				}
			}

			size -= entry_size;
			consumed += entry_size;
			entry = (u_voice_wire_entry *)((byte *)entry + entry_size);
		}
	}
	return consumed;
}

// Reads an incoming voice packet one talker's channel at a time for playback or forwarding.
// Only the selected relay accepts packets with destination masks. The PC version checks for
// a complete channel header before reading it. The entry reader checks the space for each entry.
// @retail 0x564c0
void voice_channels_read_packet(s_voice_channels *channels, byte *packet, long size)
{
	if (channels->initialized)
	{
		bool relay = (((s_voice_wire_header *)packet)->flags & _voice_packet_for_relay_flag) != 0;
		size -= k_voice_header_size;
		if (relay && !voice_current_member_is_relay())
			return;
		if (voice_packet_clamp_value(((s_voice_wire_header *)packet)->channel_count, 1, k_voice_player_slots - 1) !=
			((s_voice_wire_header *)packet)->channel_count)
			return;

		// An invalid player ends the packet. Only a valid entry count advances the cursor.
		s_voice_channel_header *header = (s_voice_channel_header *)(packet + k_voice_header_size);
		for (long i = 0; i < ((s_voice_wire_header *)packet)->channel_count; i++)
		{
			PORT_LEAVE_IF(size < k_voice_channel_header_size); // the count can name more talkers than the packet holds
			if (voice_packet_clamp_value(header->player_index, 0, k_voice_player_slots - 1) != header->player_index)
				return;
			if (voice_packet_clamp_value(header->entry_count, 1, k_maximum_voice_queue_entries - 1) == header->entry_count)
			{
				long consumed = voice_channel_read_entries(&channels->channels[header->player_index],
					(byte *)header, size, relay);
				if (consumed <= 0)
					return;
				size -= consumed;
				header = (s_voice_channel_header *)((byte *)header + consumed);
			}
		}
	}
}

// Passes voice data from the network to the voice channels while voice is enabled.
// @retail 0x54810
void __stdcall voice_receive_packet(void const *packet, long size)
{
	if (voice_is_enabled())
		voice_channels_read_packet(&g_voice_channels, (byte *)packet, size);
}
