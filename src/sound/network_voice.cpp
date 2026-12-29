// @flags /O2 /Ob1 /arch:SSE /Gr
/* Voice chat and voice mail. Both use one voice engine, the console's XHV library, through g_voice_xhv.
   voice_run_frame, near the end, is the place to begin: it updates chat each frame. voice_receive_packet
   takes the speech that arrives from other machines. The file goes in this order:
     - the engine and its callbacks
     - the settings of the controller ports and players, and the party or match whose members hear each other
     - the engine's memory: a pool for chat and one for voice mail in the online menu
     - the players of that session on this machine and their voice state
     - the channels, which queue each player's outgoing speech, and the layout of a voice packet
     - who hears whom: by side, distance, radio and death in a game, all together or by team in the lobby
     - how a voice is played: on a headset, on the speakers or not at all
     - the routes to other machines
     - the update of each frame, and the reading of the packets that arrive

   Nearby voices can sound as if they come from the talker's position. Chat in a running game is called
   active here and chat in the lobby passive. A session's roster (s_network_session_membership) lists its
   members and players. A member is one machine, possibly with several players.
   A relay can forward speech to members the sender cannot reach directly or has no room to send to, as far
   as the relay itself reaches them and has room. Routing restrictions can send all speech through the relay.
   Chat builds each remote talker's Xbox user ID (XUID) from the player's session slot. */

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
	/* k_voice_fpu_exceptions gives the x87 settings in Microsoft's format: 53-bit precision, round to nearest
	   and all exceptions masked. The two masks after it choose the bits that a call changes: the exception
	   masks or all of them. */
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

// Returns true when both voice initialization flags are set.
// The engine flag can be set even if engine creation fails.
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

// Resets all four saved masks to no disguise.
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

// Saves the mode that each port starts in: chat, or voice mail if the pool is reserved for it.
// voice_xhv_create passes the saved modes to the engine.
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

// Fills in the parameters for creating the voice engine and returns true.
// Returns false without a description in g_sound_effects_image, which has to exist itself.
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

// Tries to create the engine, enable the pool's processing modes and register the four local ports.
// Returns true if the runtime parameters are available, even if creation or a later step fails.
// Only the last attempt to enable a mode decides whether the callbacks are set up, and the ports follow only
// if that succeeds. The return codes for each port are ignored. The status supplies the headset state.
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

// Asks the engine to remove every remote talker it lists. This needs chat processing and a list from the
// engine. The result of each removal is ignored.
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

// Unregisters the four local ports, and the remote talkers if chat processing is enabled, then releases the
// engine. The engine is used before it is compared with NULL, so an initialized instance needs a valid one,
// although voice_xhv_initialize also sets the flag when creation fails.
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

// Returns true if chat processing is enabled and the initialized engine reports
// that this remote player is talking.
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
// Without chat processing it does nothing and returns false.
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

// Requests playback of a WAVE message on a port in voice mail mode.
// If force is true, playback needs no headset. Success sets the port's busy flag.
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

// Requests recording in voice mail mode with a headset. Clears the buffer and both outputs even on failure.
// Keep all three valid until the callback writes the size in bytes and duration in milliseconds.
// Success sets the busy flag. maximum_time is in milliseconds.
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

// Takes compressed speech from a local port. Nonempty data marks the port as speaking and goes to
// voice_send_local_chat_data, which drops it if voice is off or nobody is to hear it.
// Always returns S_OK.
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

// Ignores the results of speech recognition, which the game does not use, and returns E_NOTIMPL.
// @retail 0x55630
HRESULT c_voice_xhv::SpeechRecognized(DWORD port, XHV_SR_ITEM *items, DWORD item_count)
{
	return E_NOTIMPL;
}

// Ignores the microphone samples and returns E_NOTIMPL. Leaves *voice_detected unchanged.
// @retail 0x55620
HRESULT c_voice_xhv::MicrophoneRawDataReady(DWORD port, DWORD size, VOID *samples, BOOL *voice_detected)
{
	return E_NOTIMPL;
}

/* ---- the voice globals ---- */

// Returns the port's saved mode, or off if the engine initialization flag is clear.
// @retail 0x537f0
long voice_get_port_mode(long port)
{
	if (g_voice_xhv.initialized)
		return g_voice_xhv.port_modes[port];
	return _voice_port_off;
}

// Returns the selected session kind even with chat off, or none if voice is unavailable.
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

// Saves where the controller's user wants to hear voices (e_voice_output), if voice is available.
// The engine is not told. voice_route_apply_port_output reads the setting if the listener has a controller,
// there is a playback route and neither player has muted the other.
// @retail 0x54fc0
void voice_set_port_output(long controller_index, long output)
{
	if (voice_available())
		g_voice_globals.port_outputs[controller_index] = output;
}

// Returns the port's output setting, defaulting to automatic when voice is unavailable.
// @retail 0x54f90
long voice_get_port_output(long port)
{
	long result = _voice_output_automatic;
	if (voice_available())
		result = g_voice_globals.port_outputs[port];
	return result;
}

// Returns true when both voice initialization flags are set and the chat mode is not off.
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

// Masks floating point exceptions for the voice engine and for two of the physics queries.
// fpu_clear_exceptions clears pending exceptions and resets the floating point control word. It leaves the
// vector exception masks set.
// @retail 0x53f50
void fpu_mask_exceptions(void)
{
	_control87(k_voice_fpu_exceptions, k_fpu_control_mask);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_masks);
}

// Clears pending exceptions and resets the floating point control word after voice processing or a physics query.
// @retail 0x53f80
void fpu_clear_exceptions(void)
{
	_mm_setcsr(_mm_getcsr() & ~k_sse_exception_flags);
	_clearfp();
	_control87(k_voice_fpu_exceptions, k_fpu_all_control_bits);
}

// Stops the port's voice mail and clears its busy flag, if voice is available. The engine is asked only in
// voice mail mode, with or without a headset. The flag clears in any mode.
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

// Like voice_mail_stop, but the engine is asked only if a headset is plugged in as well.
// The busy flag clears in any case while voice is available.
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

// Asks the engine to switch a port between off, chat and voice mail (e_voice_port_mode).
// The saved mode changes only if voice is available and the engine accepts.
// @retail 0x537b0
void voice_set_port_mode(long port, long mode)
{
	if (voice_available())
	{
		if (SUCCEEDED(g_voice_xhv.engine->SetProcessingMode(port, g_voice_processing_mode_table[mode])))
			g_voice_xhv.port_modes[port] = mode;
	}
}

// Asks the engine for the controller's natural voice or the anonymous disguise, if voice is available.
// The disguise is saved only if the engine accepts it.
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

// Returns true if voice is available and the engine, with chat processing enabled, lists this player as a
// remote talker. A failed query returns false.
// @retail 0x53720
bool voice_has_remote_talker(long player_index)
{
	bool result = false;
	if (voice_available())
		result = voice_xhv_has_remote_talker(&g_voice_xhv, player_index);
	return result;
}

// Gets the party or match whose members hear each other. Returns false with chat off or without that session.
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

// Saves whether voice follows the party or the match (e_network_session_kind), or none without a session.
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

// Allocates voice engine memory from the selected menu or chat pool, or returns NULL on failure.
// The menu pool exists only in stages with memory for voice mail alone, where the online menu borrows it
// from the texture cache. A request for zero bytes asks for 512. The attributes are ignored.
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
		if (mode == _voice_pool_chat || g_current_game->game_mode == _game_mode_campaign_level && mode == _voice_pool_mail)
		{
			if (!g_voice_xhv.initialized)
				voice_xhv_initialize(&g_voice_xhv, mode);
		}
	}
}

// Releases the engine and clears the mask of enabled talkers if voice is available.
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

// Selects and allocates the online menu's pool when memory is reserved for voice mail alone.
// Success calls voice_start_engine. Failure leaves the menu pool selected.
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

// Gives the online menu's voice mail pool back, after stopping the engine that uses it.
// Only in a stage reserved for voice mail. There the pool is deselected even if its allocation had failed.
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

// Lets the voice engine work for a frame, with the floating point modes of fpu_mask_exceptions around it.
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

// Returns true if voice is available, a headset is present, output is on and the account allows voice.
// Only a user signed in to Xbox Live has the account checked: it has to be valid, unrestricted and no guest.
// System link skips this check.
// @retail 0x536b0
bool voice_port_can_talk(long port)
{
	bool present = false;
	bool output_enabled = false;
	bool allowed = true;
	if (voice_available())
	{
		present = g_voice_xhv.communicator_present[port];
		output_enabled = g_voice_globals.port_outputs[port] != _voice_output_off;
		if (TEST_FIELD_BIT(g_player_slots[port].live))
			allowed = player_slot_can_use_voice(port);
	}
	return present && output_enabled && allowed;
}

// Asks the engine to play a voice mail message, unless voice output is off. The port has to be in voice mail
// mode and the message has to start like a WAVE file (voice_xhv_play_voice_mail). A user who chose the
// speakers or is unable to talk, even for lack of a headset, skips the headset check.
// @retail 0x538e0
void voice_play_voice_mail(long port, const long *wave_file, long size)
{
	if (voice_available())
	{
		long output = g_voice_globals.port_outputs[port];
		bool force = false;
		if (output == _voice_output_speakers || !voice_port_can_talk(port))
			force = true;
		if (output != _voice_output_off && wave_file && size > 0)
			voice_xhv_play_voice_mail(port, &g_voice_xhv, wave_file, size, force);
	}
}

// Asks the engine to record a voice mail message, if voice is available. This needs a headset and a port in
// voice mail mode. The buffer and both outputs are cleared first, so all three are required even if recording
// cannot start. They have to stay valid until the callback writes the outputs.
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

// Returns the current mode's limit on direct recipients before routing restrictions.
// The network observer sets separate game and lobby limits from estimated bandwidth.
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
		fpu_mask_exceptions();
		voice_xhv_submit_packet(&g_voice_xhv, player_index, data, size);
		fpu_clear_exceptions();
	}
}

/* A mask of players for each player. In g_voice_recipient_mask_table its bits identify potential listeners. */
struct s_voice_player_masks
{
	bool enabled;
	byte padding_after_enabled[3];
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
	k_voice_queue_capacity = 16     /* slots, of which a channel keeps at most 15 filled */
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

// Where a block of speech goes, as two masks of machines. The sender reaches those in members itself and asks
// the relay to pass the speech on to those in deferred_members, which can include the relay. The relay drops
// the ones that it cannot reach or has no room for.
struct s_voice_route
{
	word members;
	word deferred_members;
};

// One block of speech in a channel's queue. A packet on the wire can hold many of them.
// The queue keeps the original route while pending_members shrinks with each send.
#pragma pack(push, 2)
struct s_voice_packet
{
	s_voice_route route;
	bool talks_by_radio;
	byte padding_after_talks_by_radio;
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
	byte padding_after_active[3];
	long queued_entry_count;
	word member_mask;
	byte padding_after_member_mask[2];
	long index;
	s_voice_packet entries[k_voice_queue_capacity];
	long member_counts[k_maximum_voice_members];
};

CHECK_OFFSET(s_voice_channel, entries, 0x10);
CHECK_OFFSET(s_voice_channel, member_counts, 0x130);
CHECK_SIZE(s_voice_channel, 0x170);

struct s_voice_channels
{
	bool initialized;
	byte padding_after_initialized[3];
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

/* Returns true if the active channel has entries for the member. Only then writes
   their size to byte_count, including the header and any destination masks. */
static inline bool voice_channel_get_byte_count(const s_voice_channel *channel, long member_index, bool include_mask,
	long *byte_count)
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
		*byte_count = count * entry_size + k_voice_channel_header_size;
		result = true;
	}
	return result;
}

// Returns the size in bytes of a packet with all the voice that waits for a member, or 0 if none does.
// Only the entries for the relay carry a mask.
// @retail 0x56220
long voice_channels_get_packet_size(s_voice_channels *channels, long member_index)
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
				long channel_bytes;
				if (voice_channel_get_byte_count(&channels->channels[i], member_index, is_relay, &channel_bytes))
					total += channel_bytes;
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

// Removes the entries whose bits are not set in kept_entries. The others keep their order.
// @retail 0x56000
void voice_channel_compact(s_voice_channel *channel, word kept_entries)
{
	long kept_count = 0;
	for (long i = 0; i < channel->queued_entry_count; i++)
	{
		if (kept_entries & (1 << i))
		{
			if (i != kept_count)
				channel->entries[kept_count] = channel->entries[i];
			kept_count++;
		}
	}
	channel->queued_entry_count = kept_count;
}

// Writes as many of the member's waiting entries as fit at cursor, and the player and count to channel_header.
// Returns the bytes written including the header, zero if the channel is inactive or space is short, or NONE
// if nothing waits for the member or its index is out of range. The range check comes after a shift by the
// index, so callers have to pass a valid one.
// @retail 0x55c40
long voice_channel_write_entries(s_voice_channel *channel, byte *cursor, long member_index, byte *channel_header,
	long capacity, bool include_mask)
{
	long result = 0;
	if (channel->active)
	{
		dword member_bit = 1 << member_index;
		if (!voice_channel_has_member(channel, member_index))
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
				dword kept_entries = (1 << channel->queued_entry_count) - 1;
				long written = 0;
				capacity -= k_voice_channel_header_size;
				entry_size += (long)sizeof(word) * (include_mask != 0);
				if (capacity >= entry_size)
				{
					for (long i = 0; i < channel->queued_entry_count; i++)
					{
						// pending_members tracks direct sends. route.deferred_members goes to the relay.
						// The radio flag is copied as a byte even though talks_by_radio is a bool.
						byte *entry = (byte *)&channel->entries[i];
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
							channel->member_counts[member_index]--;
							if (!*(word *)(entry + k_voice_entry_pending_members_offset))
								kept_entries &= ~(1 << i);
							written++;
							capacity -= entry_size;
						}
					}

					/* Drop fully sent entries. The order matches the original's code. */
					result = written * entry_size + k_voice_channel_header_size;
					((s_voice_channel_header *)channel_header)->entry_count = (byte)written;
					// Only the low byte of the channel index goes on the wire.
					((s_voice_channel_header *)channel_header)->player_index = *(byte *)&channel->index;
					if ((word)kept_entries != (1 << channel->queued_entry_count) - 1)
						voice_channel_compact(channel, (word)kept_entries);

					// Rebuild the destination mask from the entries still waiting.
					channel->member_mask = 0;
					for (long i = 0; i < channel->queued_entry_count; i++)
						channel->member_mask |=
							*(word *)((byte *)&channel->entries[i] + k_voice_entry_pending_members_offset);
				}
			}
		}
	}
	return result;
}

// Packs whole entries for one member, clears that destination on each entry written and returns the bytes.
// Sets the relay flag even if only the relay listens. A 15 or 16 byte buffer can receive
// a relay header even though the call returns zero.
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

// Returns true when voice uses the rules of a running game to select listeners by distance, radio and death.
// This is the same test as voice_mode_is_in_game.
static inline bool voice_mode_is_active(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = voice_get_mode() == _voice_mode_in_game;
	return result;
}

// Returns true in either lobby mode. Only team chat requires a shared assigned team.
static inline bool voice_mode_is_passive(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.mode == _voice_mode_lobby || g_voice_globals.mode == _voice_mode_lobby_by_team;
	return result;
}

static inline dword voice_get_player_mask_inlined(void);

// Builds a remote listener mask for each local player who can talk unless the table is disabled.
// Either player's mute excludes the listener. Speech is sent to whole machines, so another listener there can
// still bring it to that machine. Listeners need voice enabled and permitted, but no microphone.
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

// Returns the dead local player's mask of potential dead remote listeners, or zero before initialization.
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

// Queues a block of compressed voice and its route on an active channel.
// If the new entry would fill the queue, the channel discards its backlog first.
// @retail 0x55b40
void voice_channel_add_packet(s_voice_channel *channel, const s_voice_route *route,
	const void *data, long size, const bool *talks_by_radio)
{
	if (channel->active)
	{
		// The game queries the current member here and discards the result.
		voice_get_current_member();
		if (channel->queued_entry_count + 1 >= k_voice_queue_capacity)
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

// Returns true if voice is available and the engine lists this player as a remote talker.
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

// Returns true if this machine sends voice to the member directly, or false without a roster.
// The relay counts every member as a destination. Other machines check their local players' routes.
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
				dword listeners = voice_player_masks_get(&g_voice_recipient_mask_table, i);
				if (listeners)
				{
					s_voice_route route;
					route.members = 0;
					route.deferred_members = 0;
					voice_routing_get_route(&g_voice_routing, listeners, &route);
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

// Copies the remote player's mute mask and voice flags and updates engine registration.
// Pass an occupied remote slot. Only registered players who can talk get the enabled bit.
// The bit clears even if removal fails.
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

// Returns the size in bytes of a packet with all the voice that waits for a member, or 0 if none does or chat
// is off.
// @retail 0x54990
long voice_member_get_packet_size(long member_index)
{
	long result = 0;
	if (voice_is_enabled())
		result = voice_channels_get_packet_size(&g_voice_channels, member_index);
	return result;
}

/* ---- talking and the outgoing chat data ---- */

// Returns true if the engine is initialized and the port has supplied nonempty
// chat data since the latest call to voice_do_work began.
static inline bool voice_xhv_chat_data_ready(c_voice_xhv *xhv, long port)
{
	bool result = false;
	if (xhv->initialized)
		result = xhv->chat_data_ready[port];
	return result;
}

// Returns true if voice is available and the session player is speaking.
// A local player's port must have supplied speech since the last engine update began.
// For a remote player, the engine reports whether the player is talking.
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

// Routes speech from a local port to the destination machines and queues it on the player's channel.
// Each block counts as radio speech if the player's radio mask names anybody. This holds even if mutes or
// voice settings have removed all of those players from the listeners.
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

/* ---- sides, the chat mode and the relay ---- */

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

// Returns true if voice is available and the running simulation confirms this player.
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

// Returns the player's record, or NULL if voice_player_is_in_world fails.
// Pass a slot index without the record identifier.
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

// Returns a local player's mask of potential remote listeners in a running game from the global settings.
// Dead players reach dead remote players in the world on their side, or all of those in games without sides.
// Live players reach nearby and radio listeners.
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

// Returns true if the lobby allows the listener to hear the talker, or if voice is unavailable.
// Only a team lobby requires both players to share an assigned team.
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

// Returns true if two session players, the first on this machine and the second on another, are on one side.
// Without sides every such pair is. In Juggernaut everyone but the juggernaut is on one side.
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

/* Returns the voice relay's member index, or NONE if the session is not live or has no relay.
   The call inside is not expanded, to match the original's code. */
#pragma inline_depth(0)
static __forceinline long voice_session_get_relay_member(c_network_game_session *session)
{
	return session->get_voice_relay_index();
}
#pragma inline_depth(255)

// Selects the voice relay on the host and uses its choice elsewhere. The host picks the first peer
// with the highest positive upload estimate that reaches everyone, meets both bandwidth limits
// and has no strict network address translation (NAT). Without such a peer the host relays outside a game,
// and nobody does in one.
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
						// The first latency word must match the current member mask exactly.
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

/* ---- how a voice is played, and the dead and nearby listeners ---- */

/* How a player hears another. This is not the route to other machines, which is s_voice_route. */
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

// Chooses how a listener hears a talker in a game (e_voice_route). A dead talker reaches only dead listeners. Their
// sides are not compared here, because the sender has done it (voice_player_settings_update_dead). A live talker's
// radio packet reaches allies at any distance. Without sides, everyone is an ally. Any other speech of a live talker,
// and the radio of an opponent, reaches a listener nearby. voice_observer_update_local_talkers builds the sender's
// list of radio listeners. voice_route_apply_port_output checks mutes and output settings afterward.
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

// Returns true if voice is available and player has muted other.
// The speaker check reads the initialization flags as volatile.
static __forceinline bool voice_player_is_muted_inlined(long player, long other)
{
	bool result = false;
	if (voice_available())
		result = (g_voice_globals.mute_masks[player] & (1 << other)) != 0;
	return result;
}

// Returns true if voice is available and player has muted other.
// This check uses ordinary reads of both initialization flags.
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
// The result is an e_voice_playback: silence, the headset, evenly on the speakers, or on the speakers from
// the talker's position.
// @retail 0x57d60
long voice_route_apply_port_output(long route, long listener, long talker)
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
		switch (voice_get_port_output(controller))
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

// Finds the dead remote allies that each dead local player can talk to. Both must be in the world.
// Without sides, every such pair qualifies. In Juggernaut, every pair without the juggernaut does.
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

// Plays the talker on the headsets of the listeners in listener_mask and mutes the talker on the other ports.
// The masks of the settings are saved even for a listener without a controller. The engine is asked only while
// it is initialized. Each headset that plays the talker also resets the talker's speaker mix to the center.
// @retail 0x583c0
void voice_talker_set_headset_listeners(s_voice_player_settings *settings, dword listener_mask, long talker)
{
	dword port_mask = 0;
	for (long listener = 0; listener < k_voice_player_slots; listener++)
	{
		long port = NONE;
		if (voice_available() && (voice_get_local_player_mask() & (1 << listener)))
		{
			s_network_session_player *session_players = voice_get_players_inlined();
			if (session_players)
				port = session_players[listener].controller_index;
		}
		if (listener_mask & (1 << listener))
		{
			settings->headset_talker_masks[listener] |= 1 << talker;
			if (port != NONE)
				port_mask |= 1 << port;
		}
		else
			settings->headset_talker_masks[listener] &= ~(1 << talker);
	}
	for (long port = 0; port != NONE; port = voice_port_next_index(port))
	{
		if (port_mask & (1 << port))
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

// Finds nearby remote players for each local player. Chat extends 1.5 world units
// beyond the motion sensor range, which defaults to 8 world units without HUD settings.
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

/* ---- the routes to other machines ---- */

// Returns true if a mask of machines includes the given one.
static __forceinline bool voice_route_contains_member(dword members, long member_index)
{
	dword tested_members = members;
	dword member_bit = 1 << member_index;
	return (bool)(tested_members & member_bit);
}

// Selects direct voice destinations from remaining in index order, using only members in allowed.
// Each member added to selected uses one slot of
// capacity. When reserving a slot for the relay, skips the relay and gives the last slot to a member only if that
// member alone remains and needs_relay is false. Otherwise sets needs_relay and stops.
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

// Chooses direct and relayed destinations for the members in remaining, favoring party members in a match.
// If another machine is the relay and can be reached, it takes the last direct slot when needed, or handles
// all deliveries under either routing restriction. Otherwise only direct deliveries work, and the restriction
// _voice_routing_by_relay_or_to_one allows just one.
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

	// Either restriction sends all voice through a reachable remote relay. Without a relay its index is NONE,
	// whose bit no reachable machine has.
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

/* ---- the update of each frame ---- */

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

// Updates a local player's chat mode, voice flags and enabled bit, and the mutes from the online mute list.
// The list counts only for a user signed in to Xbox Live, once it has arrived. The flags and mutes are saved for
// the other machines if the session has a record of the local user. Without a controller, only the player's
// enabled bit clears.
// @retail 0x541a0
void __stdcall voice_update_local_talker(long player)
{
	long port = voice_get_player_controller_index(player);
	bool can_talk = false;
	if (port != NONE)
	{
		s_network_session_player *players = voice_get_players_inlined();
		bool voice_off = g_voice_globals.port_outputs[port] == _voice_output_off;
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
		// The entries of the list and the player records both start with the XUID.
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

// Updates every player of the session as a talker and unregisters remote talkers whose slots are now empty or
// local. Without a roster it does nothing.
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

// An s_voice_player_settings under another type, with functions added but no fields (voice_radio_effects.cpp).
class c_voice_observer;
void voice_observer_compute_mix_bins(long listener_index, c_voice_observer *observer, long *count,
	DSMIXBINVOLUMEPAIR *bins, const point3f *talker_position);

// Plays the talker evenly, from the current unit's position or not at all on speakers.
// Positional playback keeps the existing mix without a unit and uses only the center
// speaker with a unit but no active camera.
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
	dword headset_listeners = 0;
	for (long i = 0; i < count; i++)
	{
		const s_voice_route_choice *choice = &choices[i];
		if (choice->mode == _voice_playback_headset)
			headset_listeners |= 1 << choice->listener_player_index;
		else
			headset_listeners &= ~(1 << choice->listener_player_index);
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
	voice_talker_set_headset_listeners(settings, headset_listeners, talker);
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
// Routes enabled, registered remote talkers to local listeners in the lobby.
// In a team lobby, the listener and talker must share an assigned team.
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
					playback = voice_route_apply_port_output(requested_route, listener, talker);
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

// Chooses how each local player hears a talker whose voice has just arrived in a running game, and sets up the
// playback. Nothing changes unless the engine lists the talker.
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
				long listener_output = voice_route_apply_port_output(requested, listener, talker);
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

// Applies lobby playback routes or updates nearby, radio and dead listener masks in play.
// In a game, incoming speech determines playback. This update also handles the radio cutoff sound.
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

/* ---- reading a voice packet ---- */

// Returns the packet's count or player index clamped to the caller's range.
static inline long voice_packet_clamp_value(byte value, long minimum, long maximum)
{
	if (value < minimum)
		return minimum;
	if (value > maximum)
		return maximum;
	return value;
}

// Reads one talker's entries from a packet. Plays the copies meant for this machine if the talker is registered
// and, as the relay, queues the rest for the machines within reach and capacity.
// Returns the bytes read including the header, or NONE for an invalid count or entry.
// An invalid entry does not undo earlier submissions or queue changes.
// @retail 0x55e10
long __stdcall voice_channel_read_entries(s_voice_channel *channel,
	byte *channel_data, long size, bool relay)
{
	long consumed;
	// The outer packet reader accepts 1 to 15 entries per channel. This check accepts 1 to 16.
	// The outgoing queue has 16 slots. voice_channel_add_packet clears it before the 16th entry.
	if (voice_packet_clamp_value(((s_voice_channel_header *)channel_data)->entry_count, 1,
		k_voice_queue_capacity) != ((s_voice_channel_header *)channel_data)->entry_count)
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

				// Play our copy if the talker is registered and clear our forwarding bit either way.
				if (members & (1 << member))
				{
					if (voice_has_remote_talker(channel->index))
					{
						voice_talker_update_active_routes(&g_voice_routing.settings, channel->index, entry->talks_by_radio);
						voice_submit_incoming_packet(channel->index, entry->relay.data, k_voice_data_size);
					}
					members &= ~(1 << member);
				}

				// Queue the relay copy on the original talker's active channel even if the route is empty.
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

		// An invalid player ends the packet. An invalid count leaves this header for the next iteration, if any.
		s_voice_channel_header *header = (s_voice_channel_header *)(packet + k_voice_header_size);
		for (long i = 0; i < ((s_voice_wire_header *)packet)->channel_count; i++)
		{
			PORT_LEAVE_IF(size < k_voice_channel_header_size); // the count can name more talkers than the packet holds
			if (voice_packet_clamp_value(header->player_index, 0, k_voice_player_slots - 1) != header->player_index)
				return;
			if (voice_packet_clamp_value(header->entry_count, 1, k_voice_queue_capacity - 1) == header->entry_count)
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
