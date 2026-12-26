// @flags /O2 /Ob1 /arch:SSE /Gr
/* Voice chat and voice mail share the voice engine. Chat routes packets between machines in a session
   and plays each talker through headsets or speakers. Nearby voices can sound as if they come from
   the talker's position. */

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
#include "record_pool.h"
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
#include "game_loop.h"
#include "online_tasks.h"

enum
{
	k_voice_port_count = 4,         /* the controllers */
	k_voice_speakers_port = 4,      /* the engine's number for the speakers, after those of the headsets */
	k_maximum_voice_members = 16,
	k_maximum_remote_talkers = 15,
	k_all_voice_port_modes = (1 << k_voice_port_mode_count) - 1,
	k_first_voice_image_effect = 11,        /* of the sound processor's effects image */
	k_wave_header_size = 16,
	k_player_id_words = 3,          /* the user's id and flags at the head of a player's record */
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
#define k_default_voice_range 8.0f      /* world units */
#define k_voice_range_margin 1.5f
#define k_voice_playback_first ((XHV_PLAYBACK_PRIORITY)0)
#define k_voice_playback_muted ((XHV_PLAYBACK_PRIORITY)-1)

/* where a member's record has a property that the machine has published */
#define MEMBER_PROPERTY_OFFSET(field) (offsetof(s_session_member, properties.field))

c_voice_xhv g_voice_xhv;
s_voice_globals g_voice_globals;

XHV_PROCESSING_MODE g_voice_processing_mode_table[k_voice_port_mode_count];

/* Players can use their own voice or disguise it. */
const XHV_VOICE_MASK g_voice_port_mask_table[2] = { XHV_VOICE_MASK_NONE, XHV_VOICE_MASK_ANONYMOUS };

static inline bool voice_available(void)
{
	return *(volatile bool *)&g_voice_globals.initialized && *(volatile bool *)&g_voice_xhv.initialized;
}

/* The player list of a session's membership (s_network_session_membership): a count, a bit for each occupied
   slot and the player records. */
struct s_voice_session_players
{
	long player_count;
	dword player_mask;
	s_network_session_player players[k_maximum_voice_players];
};

/* Returns the player list or NULL. The callers already check for membership.
   The repeated check matches the original's code. */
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

/* Returns zero when voice is unavailable. */
static inline long voice_get_mode(void)
{
	long result = 0;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.mode;
	return result;
}

/* Passing NONE starts at port 0. The last port returns NONE. */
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

static inline long voice_port_next_index(long port)
{
	long next = NONE;
	if (port >= 0 && port < k_voice_port_count - 1)
		next = port + 1;
	return next;
}

/* The voice engine identifies a remote talker by the session player index. */
static inline XUID voice_xuid(long id)
{
	XUID xuid;
	memset(&xuid, 0, sizeof(xuid));
	xuid.qwUserID = id;
	return xuid;
}

/* ---- the voice engine ---- */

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

// Gives every port its first mode: voice mail when only voice mail is used, otherwise chat.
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

// Returns false if the effects image is missing. Only full chat reserves remote talkers and compressed buffers.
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
		c_voice_xhv *const *reference = &xhv;
		if ((*reference)->mode == _voice_pool_chat)
		{
			remote_talkers = k_maximum_remote_talkers;
			compressed_buffers = 5;
		}
		parameters->dwMaxRemoteTalkers = remote_talkers;
		parameters->dwMaxLocalTalkers = k_voice_port_count;
		parameters->dwMaxCompressedBuffers = compressed_buffers;
		parameters->dwFlags = 0;
		parameters->pEffectImageDesc = effects;
		parameters->dwEffectsStartIndex = k_first_voice_image_effect;
		parameters->dwOutOfSyncThreshold = 32;
		parameters->bCustomVADProvided = FALSE;
		parameters->bHeadphoneAlwaysOn = FALSE;
		result = true;
	}
	return result;
}

// Creates the voice engine, enables its processing modes and registers the four local ports.
// Once the runtime parameters are available, even a failed creation returns true.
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
		XUID talkers[2 * k_maximum_remote_talkers];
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

// Looks up the session player among registered remote talkers only when chat is enabled.
// @retail 0x55130
bool voice_xhv_has_remote_talker(c_voice_xhv *xhv, long id)
{
	bool found = false;
	if (xhv->initialized && (xhv->processing_mode_mask & (1 << _voice_port_chat)))
	{
		DWORD count;
		XUID talkers[2 * k_maximum_remote_talkers];
		if (SUCCEEDED(xhv->engine->GetRemoteTalkers(&count, talkers)))
		{
			XUID xuid = voice_xuid(id);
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
bool voice_xhv_is_talking(c_voice_xhv *xhv, long id)
{
	bool result = false;
	if (xhv->initialized && (xhv->processing_mode_mask & (1 << _voice_port_chat)))
	{
		XUID xuid = voice_xuid(id);
		result = xhv->engine->IsTalking(xuid) != FALSE;
	}
	return result;
}

// @retail 0x55210
void voice_xhv_set_voice_mask(c_voice_xhv *xhv, long port, const XHV_VOICE_MASK *mask)
{
	if (xhv->initialized)
	{
		if (SUCCEEDED(xhv->engine->SetVoiceMask(port, mask)))
			xhv->masks[port] = *mask;
	}
}

// @retail 0x55250
void voice_xhv_set_mix_bins(c_voice_xhv *xhv, long id, DWORD port, const DSMIXBINS *bins)
{
	if (xhv->initialized)
	{
		XUID xuid = voice_xuid(id);
		xhv->engine->SetMixBinMapping(xuid, port, bins);
	}
}

// Registers or unregisters a remote talker with the engine, and tells if it worked.
// @retail 0x55330
bool voice_xhv_set_remote_talker(c_voice_xhv *xhv, long id, bool registered)
{
	bool result = false;
	if (xhv->initialized && (xhv->processing_mode_mask & (1 << _voice_port_chat)))
	{
		if (registered)
		{
			XUID xuid = voice_xuid(id);
			if (SUCCEEDED(xhv->engine->RegisterRemoteTalker(xuid)))
				result = true;
		}
		else
		{
			XUID xuid = voice_xuid(id);
			if (SUCCEEDED(xhv->engine->UnregisterRemoteTalker(xuid)))
				result = true;
		}
	}
	return result;
}

// Plays a voice mail on a port that is in voice mail mode. The data must be a sound file: its header is
// tested for 'RIFF', 'WAVE' and 'fmt '. With `force` it plays without a headset too.
// @retail 0x554c0
void voice_xhv_play_voice_mail(DWORD port, c_voice_xhv *controller, const long *data, long size, bool force)
{
	c_voice_xhv *const *controller_reference = &controller;
	c_voice_xhv *xhv = *controller_reference;
	if (xhv->initialized && xhv->port_modes[port] == _voice_port_voice_mail && size > k_wave_header_size && data[0] == 'FFIR' && data[2] == 'EVAW' && data[3] == ' tmf')
	{
		if (force || xhv->communicator_present[port])
		{
			if (SUCCEEDED(xhv->engine->VoiceMailPlay(port, size, (const BYTE *)data, force)))
				xhv->voice_mail_active[port] = true;
		}
	}
}

// Clears the buffer and starts recording in voice mail mode if a headset is present.
// The recording callback writes the final size and duration through the supplied pointers.
// @retail 0x55520
void voice_xhv_record_voice_mail(DWORD port, c_voice_xhv *xhv, DWORD maximum_time, BYTE *buffer, DWORD buffer_size, DWORD *size, DWORD *duration)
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

// Notes that a headset was plugged in or taken out.
// @retail 0x555b0
HRESULT c_voice_xhv::CommunicatorStatusUpdate(DWORD port, XHV_VOICE_COMMUNICATOR_STATUS status)
{
	if (status == XHV_VOICE_COMMUNICATOR_STATUS_INSERTED)
		communicator_present[port] = true;
	else if (status == XHV_VOICE_COMMUNICATOR_STATUS_REMOVED)
		communicator_present[port] = false;
	return S_OK;
}

// Stores the results of a finished recording where voice_xhv_record_voice_mail was told to.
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

// @retail 0x55680
HRESULT c_voice_xhv::VoiceMailStopped(DWORD port)
{
	voice_mail_active[port] = false;
	return S_OK;
}

// @retail 0x55630
HRESULT c_voice_xhv::SpeechRecognized(DWORD port, XHV_SR_ITEM *items, DWORD item_count)
{
	return E_NOTIMPL;
}

// @retail 0x55620
HRESULT c_voice_xhv::MicrophoneRawDataReady(DWORD port, DWORD size, VOID *data, BOOL *voice_detected)
{
	return E_NOTIMPL;
}

/* ---- the voice globals ---- */

// @retail 0x537f0
long voice_get_port_mode(long port)
{
	if (g_voice_xhv.initialized)
		return g_voice_xhv.port_modes[port];
	return 0;
}

// @retail 0x54f20
long voice_get_session_kind(void)
{
	long result = 0;
	if (voice_available())
		result = g_voice_globals.session_kind;
	return result;
}

// Gets the mask of the session players whose voice can be used, local or remote.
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

// @retail 0x54f90
long voice_get_port_state(long port)
{
	long result = 0;
	if (voice_available())
		result = g_voice_globals.port_states[port];
	return result;
}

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

// Tells if data begins with the header of a sound file ('RIFF', 'WAVE', 'fmt ').
// @retail 0x53db0
bool voice_data_is_wave(const long *data, long size)
{
	bool result = false;
	if (size > k_wave_header_size && data[0] == 'FFIR' && data[2] == 'EVAW' && data[3] == ' tmf')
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

// @retail 0x53f80
void voice_fpu_leave(void)
{
	_mm_setcsr(_mm_getcsr() & ~k_sse_exception_flags);
	_clearfp();
	_control87(k_voice_fpu_exceptions, k_fpu_all_control_bits);
}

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

// Stops the voice mail of a port like voice_mail_stop, but leaves the engine alone when there is no headset.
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

// Test the talker bit in the listening player's mute mask.
// @retail 0x53850
bool voice_player_is_muted(long listener_player, long talker_player)
{
	bool result = false;
	if (voice_available())
		result = (g_voice_globals.mute_masks[listener_player] & (1 << talker_player)) != 0;
	return result;
}

// @retail 0x53720
bool voice_has_remote_talker(long id)
{
	bool result = false;
	if (voice_available())
		result = voice_xhv_has_remote_talker(&g_voice_xhv, id);
	return result;
}

// Gets the session whose voice is used, the party or the match, while voice is enabled.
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

static inline void *voice_session_get_membership(c_network_game_session *session)
{
	void *result = NULL;
	if (session->state && session->membership_version != NONE)
		result = &session->membership_version;
	return result;
}

static inline long voice_session_get_current_member(c_network_game_session *session)
{
	long result = NONE;
	if (session->state && session->membership_version != NONE)
		result = session->local_member_index;
	return result;
}

static inline long voice_session_get_host_member(c_network_game_session *session)
{
	long result = NONE;
	if (session->state && session->membership_version != NONE)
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

// Tells if a player may not use voice.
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
		if ((voice_get_session_player_flags(player_index) & _voice_player_can_talk_flag) && !voice_player_has_disabled_voice(player_index))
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

// Gets the mask of the members this machine has a direct connection to.
// @retail 0x54ac0
long voice_get_connected_members(void)
{
	long result = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		long member = voice_get_current_member();
		if (membership && member != NONE)
			result = *(long *)(membership + member * (long)sizeof(s_session_member) + offsetof(s_network_session_membership, members[0].properties.member_latency));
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

/* ---- the memory of the voice engine ---- */

#include "texture_cache_memory_source.h"

c_memory_source *g_voice_menu_pool_memory_source = (c_memory_source *)&g_texture_cache_memory_source;

// Uses the menu pool when use_pool2 is set and the regular voice pool otherwise.
// A request for zero bytes gets a small block. The attributes are ignored.
// @retail 0x53290
void *voice_allocate(long size, long attributes)
{
	void *result = NULL;
	long const *unused = &attributes;
	if (!size)
		size = k_empty_voice_allocation_size;
	if (g_voice_globals.use_pool2)
		loop_allocate(g_voice_globals.pool2, &result, size, NULL, 0);
	else
		loop_allocate(g_voice_globals.pool, &result, size, NULL, 0);
	return result;
}

// @retail 0x532e0
void voice_free(void *pointer, long attributes)
{
	long const *unused = &attributes;
	if (pointer)
	{
		if (g_voice_globals.use_pool2)
			loop_free(g_voice_globals.pool2, &pointer);
		else
			loop_free(g_voice_globals.pool, &pointer);
	}
}

// Creates the voice engine if it does not exist: always for the full voice chat, and for voice mail only in
// the campaign.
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

// @retail 0x53550
inline void voice_stop_engine(void)
{
	if (voice_available())
	{
		voice_xhv_dispose(&g_voice_xhv);
		g_voice_globals.voice_enabled_mask = 0;
	}
}

PRIVATE __forceinline s_loop_allocator *voice_pool_allocate(c_memory_source *source, long size, const char *name)
{
	if (!source)
		source = (c_memory_source *)g_memory_virtual_allocator;
	s_loop_allocator *pool = (s_loop_allocator *)source->allocate(size + k_loop_allocator_overhead);
	if (pool)
		loop_allocator_initialize(pool, size, name, source);
	return pool;
}

// In voice mail mode the online menu allocates its own pool and calls voice_start_engine
// if the allocation succeeds.
// @retail 0x53420
void voice_initialize_menu_pool(void)
{
	if (g_voice_globals.type == _voice_pool_mail)
	{
		g_voice_globals.use_pool2 = true;
		g_voice_globals.pool2 = voice_pool_allocate(g_voice_menu_pool_memory_source, k_voice_menu_pool_size, "voice y menu pool");
		if (g_voice_globals.pool2)
		{
			g_voice_globals.pool2->disables_compaction = true;
			g_voice_globals.pool2->reuses_gaps = true;
			g_voice_globals.pool2->field3e = true;
			voice_start_engine();
		}
	}
}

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
	if (g_voice_globals.type == _voice_pool_mail)
	{
		if (g_voice_globals.pool2)
		{
			voice_stop_engine();
			voice_menu_pool_release(g_voice_globals.pool2);
			g_voice_globals.pool2 = NULL;
		}
		g_voice_globals.use_pool2 = false;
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

// Tells if the user of a controller can talk: a headset is plugged in, voice is not off and the online
// account allows it.
// @retail 0x536b0
bool voice_port_can_talk(long port)
{
	bool present = false;
	bool not_muted = false;
	bool allowed = true;
	if (voice_available())
	{
		present = g_voice_xhv.communicator_present[port];
		not_muted = g_voice_globals.port_states[port] != _voice_output_off;
		if (TEST_FIELD_BIT(g_player_slots[port].is_live_user))
			allowed = player_slot_can_use_voice(port);
	}
	return present && not_muted && allowed;
}

// Skips playback when voice is off. Selecting speakers or being unable to talk bypasses the
// headset requirement for voice mail.
// @retail 0x538e0
void voice_play_voice_mail(long port, const long *data, long size)
{
	if (voice_available())
	{
		long state = g_voice_globals.port_states[port];
		bool force = false;
		if (state == _voice_output_speakers || !voice_port_can_talk(port))
			force = true;
		if (state != _voice_output_off && data && size > 0)
			voice_xhv_play_voice_mail(port, &g_voice_xhv, data, size, force);
	}
}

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
				for (long i = 0; i < k_maximum_voice_players; i++)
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
			for (long i = 0; i < k_maximum_voice_players; i++)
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

// Tells if another member relays voice for this machine.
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
		long index = voice_find_player(controller_index);
		word high = 0;
		word low = 0;
		if (index != NONE)
		{
			low = g_voice_globals.mute_masks[index];
			high = g_voice_globals.player_voice_flags[index];
		}
		result = (high << 16) | low;
	}
	return result;
}

// Formats text into a buffer of k_voice_text_size characters.
// @retail 0x55060
char *voice_sprintf(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, k_voice_text_size - 1, format, arguments);
	buffer[k_voice_text_size - 1] = 0;
	return buffer;
}

// Adds formatted text to the end of a buffer of k_voice_text_size characters.
// @retail 0x55920
char *voice_append(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	dword length;
	const char *s = buffer;
	for (length = 0; *s++ && ++length < k_voice_text_size - 1;)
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
void voice_xhv_submit_packet(c_voice_xhv *xhv, long id, void *data, long size)
{
	if (xhv->initialized)
	{
		XUID xuid = voice_xuid(id);
		if (FAILED(xhv->engine->SubmitIncomingVoicePacket(xuid, data, size)))
		{
			dword crc;
			char description[k_voice_text_size];
			description[0] = 0;
			crc = 0xffffffff;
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
					mode = 0;
				voice_append(description, "(c#%d %d)", port, mode);
				port = voice_port_next(port);
			} while (port != NONE);
		}
	}
}

// @retail 0x53890
void voice_submit_incoming_packet(long id, void *data, long size)
{
	if (voice_is_enabled() && voice_has_remote_talker(id))
	{
		voice_fpu_enter();
		voice_xhv_submit_packet(&g_voice_xhv, id, data, size);
		voice_fpu_leave();
	}
}

/* A mask of players for each player. In g_voice_recipient_mask_table its bits identify potential listeners. */
struct s_voice_player_masks
{
	bool enabled;
	byte unknown01[3];
	long masks[k_maximum_voice_players];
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

/* A packet starts with a byte of flags and the number of channels in it. Each channel then has a byte with its
   index, a byte with the number of its entries, and the entries: a byte that marks radio talk, for the relay a
   word with the members that the voice is for, and the voice. */
enum
{
	_voice_packet_for_relay_flag = 0x1,
	k_voice_header_size = 2,        /* of the packet, and of each channel */
	k_voice_data_size = 10,
	k_voice_entry_size = 1 + k_voice_data_size,
	k_voice_relay_entry_size = k_voice_entry_size + sizeof(word),
	k_smallest_voice_packet_size = 2 * k_voice_header_size + k_voice_entry_size,
	k_maximum_voice_queue_entries = 16
};

/* Each channel queues one session player's voice. The queue resets before its last place is taken. The
   member_mask bits identify destination machines, and member_counts counts the entries waiting for each
   machine. */
struct s_voice_channel
{
	bool active;
	byte unknown01[3];
	long queued_entry_count;
	word member_mask;
	byte unknown0a[2];
	long index;
	dword data[k_maximum_voice_queue_entries * 18 / 4];     /* s_voice_entry */
	long member_counts[k_maximum_voice_members];
};

struct s_voice_channels
{
	bool initialized;
	byte unknown01[3];
	s_voice_channel channels[k_maximum_voice_players];
};

static inline bool voice_channel_has_member(const s_voice_channel *channel, long member_index)
{
	bool result = false;
	if (channel->active)
		result = (channel->member_mask & (1 << member_index)) != 0;
	return result;
}

// @retail 0x56080
void voice_channels_initialize(s_voice_channels *channels)
{
	for (long i = 0; i < k_maximum_voice_players; i++)
	{
		s_voice_channel *channel = &channels->channels[i];
		channel->index = i;
		channel->active = true;
		channel->queued_entry_count = 0;
		channel->member_mask = 0;
		memset(channel->data, 0, sizeof(channel->data));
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
		for (long i = 0; i < k_maximum_voice_players; i++)
		{
			s_voice_channel *channel = &channels->channels[i];
			channel->queued_entry_count = 0;
			channel->member_mask = 0;
			memset(channel->data, 0, sizeof(channel->data));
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
		for (long i = 0; i < k_maximum_voice_players; i++)
		{
			result = voice_channel_has_member(&channels->channels[i], member_index);
			if (result)
				break;
		}
	}
	return result;
}

/* Counts the bytes of the header and the entries for the destination member. Returns false when nothing is
   queued for this member. */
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
		*bandwidth = count * entry_size + k_voice_header_size;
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
		for (long i = 0; i < k_maximum_voice_players; i++)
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

/* An entry of a queue (s_voice_packet), as the packet writer moves it. */
#pragma pack(push, 2)
struct s_voice_entry
{
	dword data[4];
	word unknown10;
};
#pragma pack(pop)

enum
{
	/* the fields of s_voice_packet, which the writer reads as bytes to match the original's code */
	k_voice_entry_relay_members_offset = 2,
	k_voice_entry_radio_offset = 4,
	k_voice_entry_members_offset = 6,
	k_voice_entry_data_offset = 8,
	k_voice_queue_index_offset = 4  /* of s_voice_channel::index in member_mask_and_index */
};

struct s_voice_queue
{
	long active;
	long count;
	byte member_mask_and_index[8];
	s_voice_entry entries[k_maximum_voice_queue_entries];
	long member_counts[k_maximum_voice_members];
};

// Removes the entries of a queue whose bits are not in the mask, keeping the order of the others.
// @retail 0x56000
void voice_queue_compact(s_voice_queue *queue, word mask)
{
	long kept = 0;
	for (long i = 0; i < queue->count; i++)
	{
		if (mask & (1 << i))
		{
			if (i != kept)
				queue->entries[kept] = queue->entries[i];
			kept++;
		}
	}
	queue->count = kept;
}

// Writes the channel index and count to output and the member's entries at cursor.
// Returns bytes including the header, zero if inactive or short of space, or NONE for an invalid
// member or one with no pending entries in an active channel.
// @retail 0x55c40
long voice_channel_write_entries(s_voice_queue *queue, byte *cursor, long member_index, byte *output, long capacity, bool include_mask)
{
	long result = 0;
	if (*(bool *)&queue->active)
	{
		dword member_bit = 1 << member_index;
		if (!voice_channel_has_member((s_voice_channel const *)queue, member_index))
			result = NONE;
		else
		{
			long clamped = member_index;
			if (member_index < 0)
				clamped = 0;
			else if (member_index > k_maximum_voice_members - 1)
				clamped = k_maximum_voice_members - 1;
			if (clamped != member_index)
				result = NONE;
			else
			{
				long entry_size = k_voice_entry_size;
				dword kept = (1 << queue->count) - 1;
				long written = 0;
				capacity -= k_voice_header_size;
				entry_size += 2 * (include_mask != 0);	/* k_voice_relay_entry_size */
				if (capacity >= entry_size)
				{
					for (long i = 0; i < queue->count; i++)
					{
						byte *entry = (byte *)&queue->entries[i];
						if (*(word *)(entry + k_voice_entry_members_offset) & member_bit)
						{
							if (capacity < entry_size)
								break;
							/* The radio flag precedes the voice. Relay entries put a destination mask
							   between them, defaulting to the relay itself. */
							if (include_mask)
							{
								*cursor = entry[k_voice_entry_radio_offset];
								*(word *)(cursor + 1) = *(word *)(entry + k_voice_entry_relay_members_offset);
								if (!*(word *)(cursor + 1))
									*(word *)(cursor + 1) = (word)(1 << member_index);
								cursor += k_voice_relay_entry_size - k_voice_data_size;
							}
							else
							{
								*cursor = entry[k_voice_entry_radio_offset];
								cursor++;
							}
							memcpy(cursor, entry + k_voice_entry_data_offset, k_voice_data_size);
							cursor += k_voice_data_size;
							*(word *)(entry + k_voice_entry_members_offset) &= ~(1 << member_index);
							queue->member_counts[member_index]--;
							if (!*(word *)(entry + k_voice_entry_members_offset))
								kept &= ~(1 << i);
							written++;
							capacity -= entry_size;
						}
					}
					/* Drop fully sent entries. The order matches the original's code. */
					result = written * entry_size + k_voice_header_size;
					output[1] = (byte)written;
					output[0] = queue->member_mask_and_index[k_voice_queue_index_offset];
					if ((word)kept != (1 << queue->count) - 1)
						voice_queue_compact(queue, (word)kept);
					*(word *)queue->member_mask_and_index = 0;
					for (long i = 0; i < queue->count; i++)
						*(word *)queue->member_mask_and_index |= *(word *)((byte *)&queue->entries[i] + k_voice_entry_members_offset);
				}
			}
		}
	}
	return result;
}

// Packs as many queued entries as fit for one member and returns the byte count. A packet to the relay is
// marked as such even if only the relay listens.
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
		byte *packet = output;
		if (include_mask)
			packet[0] |= _voice_packet_for_relay_flag;
		else
			packet[0] &= ~_voice_packet_for_relay_flag;
		output += k_voice_header_size;
		byte *header = output;
		for (long i = 0; i < k_maximum_voice_players; i++)
		{
			s_voice_channel *channel = &channels->channels[i];
			if (voice_channel_has_member(channel, member_index) && capacity > 0)
			{
				output += k_voice_header_size;
				long written = voice_channel_write_entries((s_voice_queue *)channel, output, member_index, header, capacity, include_mask);
				if (written <= 0)
					break;
				count++;
				output += written - k_voice_header_size;
				capacity -= written;
				header = output;
			}
		}
		if (count > 0)
		{
			packet[1] = (byte)count;
			result = original_capacity - capacity;
		}
		else
			packet[1] = 0;
	}
	return result;
}

/* ---- who hears whom ---- */

s_voice_player_masks g_voice_recipient_mask_table;
s_voice_channels g_voice_channels;
s_voice_routing g_voice_routing;

long voice_player_settings_get_game_recipients(s_voice_player_settings *settings, long player);
dword voice_player_settings_get_lobby_recipients(s_voice_player_settings *settings, long player);

static __forceinline bool voice_player_has_muted(long player, long other);

/* In a game its rules say who hears whom. The lobby modes allow everyone or only teammates. */
static inline bool voice_mode_is_active(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = voice_get_mode() == _voice_mode_in_game;
	return result;
}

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
		dword players = voice_get_player_mask_inlined();
		dword local = voice_get_local_player_mask();
		dword remote = players & ~local;
		dword active = 0;
		if (voice_available())
			active = g_voice_globals.voice_enabled_mask;
		memset(table->masks, 0, sizeof(table->masks));
		for (long i = 0; i < k_maximum_voice_players; i++)
		{
			dword bit = 1 << i;
			if ((local & bit) && (active & bit))
			{
				dword muted = 0;
				if (g_voice_globals.initialized && g_voice_xhv.initialized)
					muted = g_voice_globals.mute_masks[i];
				dword mask = remote & ~muted;
				if (voice_mode_is_active())
					mask &= voice_player_settings_get_game_recipients(&g_voice_routing.settings, i);
				else if (voice_mode_is_passive())
					mask &= voice_player_settings_get_lobby_recipients(&g_voice_routing.settings, i);
				/* Players who muted the talker, have voice turned off or may not use it are left out.
					Written this way to match the original's code: the last test repeats voice_player_is_restricted. */
					for (long j = 0; j < k_maximum_voice_players; j++)
				{
					if (mask & (1 << j))
					{
						bool blocked = voice_player_has_muted(j, i) || voice_player_has_disabled_voice(j);
						if (!blocked)
						{
							bool result = false;
							if (voice_available())
								result = (voice_get_session_player_flags(j) >> _voice_player_restricted_bit) & 1;
							blocked = result;
						}
						if (blocked)
							mask &= ~(1 << j);
					}
				}
				table->masks[i] = mask;
			}
		}
	}
}

// Clears the masks and times of the players and sets the volumes for a talker's distance and direction, in
// hundredths of a decibel.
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
	settings->directional_volume = -1000;
	settings->distance_volume = -80;
	settings->uses_linear_gain = true;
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
	g_voice_globals.type = _voice_pool_none;
	g_voice_globals.pool = NULL;
	g_voice_globals.pool2 = NULL;
	g_voice_globals.use_pool2 = false;
	g_voice_recipient_mask_table.enabled = true;
	g_voice_routing.enabled = true;
	voice_channels_initialize(&g_voice_channels);
	voice_player_settings_initialize(&g_voice_routing.settings);
	g_voice_globals.initialized = true;
}

/* member_mask selects direct destinations. relay_members tells the relay which members should receive the
   entry, possibly including the relay itself. */
struct s_voice_packet_header
{
	word member_mask;
	word relay_members;
};

/* An entry of a channel's queue. The member_mask bits track which direct
   destinations still need this entry. */
#pragma pack(push, 2)
struct s_voice_packet
{
	s_voice_packet_header header;
	bool talks_by_radio;
	byte unknown05;
	word member_mask;
	byte data[k_voice_data_size];
};
#pragma pack(pop)

// Adds an entry to a channel. When it would take the last place, everything that waits in the channel is dropped
// first.
// @retail 0x55b40
void voice_channel_add_packet(s_voice_channel *channel, const s_voice_packet_header *header, const void *data, long size, const bool *talks_by_radio)
{
	if (channel->active)
	{
		voice_get_current_member();
		if (channel->queued_entry_count + 1 >= k_maximum_voice_queue_entries)
		{
			channel->queued_entry_count = 0;
			channel->member_mask = 0;
			memset(channel->data, 0, sizeof(channel->data));
			memset(channel->member_counts, 0, sizeof(channel->member_counts));
		}
		s_voice_packet *packet = &((s_voice_packet *)channel->data)[channel->queued_entry_count];
		packet->member_mask = header->member_mask;
		for (long i = 0; i < k_maximum_voice_members; i++)
		{
			if (header->member_mask & (1 << i))
				channel->member_counts[i]++;
		}
		packet->header = *header;
		packet->talks_by_radio = *talks_by_radio;
		memcpy(packet->data, data, size);
		channel->member_mask |= header->member_mask;
		channel->queued_entry_count++;
	}
}

// Adds an entry of voice to a player's channel. Other sizes than that of an entry are ignored.
// @retail 0x56130
void voice_channels_add_packet(s_voice_channels *channels, long channel_index, const s_voice_packet_header *header, const void *data, long size, const bool *talks_by_radio)
{
	if (channels->initialized && size == k_voice_data_size)
		voice_channel_add_packet(&channels->channels[channel_index], header, data, k_voice_data_size, talks_by_radio);
}

/* These inline versions of voice_get_players, voice_get_player_mask and voice_has_remote_talker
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

static inline bool voice_has_remote_talker_inlined(long id)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = voice_xhv_has_remote_talker(&g_voice_xhv, id);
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
		for (long i = 0; i < k_maximum_voice_players; i++)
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

/* Direct destinations receive the packet. The relay reads deferred_members to decide who hears it. */
struct s_voice_route
{
	word members;
	word deferred_members;
};

void __stdcall voice_routing_build_route(s_voice_routing *routing, dword members, s_voice_route *route);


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

// Tells if this machine has to send voice to a member directly. For the relay member that is every member.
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
		for (long i = 0; i < k_maximum_voice_players; i++)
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

// Takes over the mutes and voice flags that a remote player has published, and registers the player as a
// talker with the engine while the player can talk.
// @retail 0x54410
void voice_update_remote_talker(long player)
{
	s_network_session_player *players = voice_get_players_inlined();
	g_voice_globals.mute_masks[player] = *(word *)((byte *)&players[player] + offsetof(s_network_session_player, voice_flags));
	g_voice_globals.player_voice_flags[player] = *(word *)((byte *)&players[player] + offsetof(s_network_session_player, voice_flags) + 2);
	bool desired = voice_player_can_talk(player);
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
bool voice_player_is_speaking(long player)
{
	bool result = false;
	if (voice_available())
	{
		if (voice_get_local_player_mask() & (1 << player))
		{
			long port = voice_get_player_controller_index(player);
			if (port != NONE)
				result = voice_xhv_chat_data_ready(&g_voice_xhv, port);
		}
		else
		{
			result = voice_xhv_is_talking(&g_voice_xhv, player);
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
			dword players = voice_player_masks_get(&g_voice_recipient_mask_table, player);
			if (players)
			{
				s_voice_route route;
				bool talks_by_radio;
				route.members = 0;
				route.deferred_members = 0;
				talks_by_radio = false;
				voice_routing_get_route(&g_voice_routing, players, &route);
				if (route.members)
				{
					long channel = voice_find_player(port);
					if (channel != NONE)
					{
						if (g_voice_routing.settings.initialized && g_voice_routing.settings.radio_recipient_masks[channel])
							talks_by_radio = true;
						voice_channels_add_packet(&g_voice_channels, channel, (s_voice_packet_header *)&route, data, size, &talks_by_radio);
					}
				}
			}
		}
	}
}

// When voice uses the match, returns a mask of match members who also belong to the party.
// @retail 0x53c70
dword voice_get_shared_session_members(void)
{
	dword mask = 0;
	if (voice_available() && g_voice_globals.session_kind == _network_session_kind_match)
	{
		c_network_game_session *session;
		c_network_game_session *other;
		other = NULL;
		session = NULL;
		if (network_session_manager_get_match(&session) && network_session_manager_get_party(&other))
		{
			s_network_session_membership *membership = NULL;
			if (session->state && session->membership_version != NONE)
				membership = (s_network_session_membership *)&session->membership_version;
			for (long i = 0; i < membership->member_count; i++)
			{
				if (network_session_find_member(other, (const s_session_member_identity *)membership->members[i].words) != NONE)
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
	byte *data = network_session_interface_get_game_variant();
	if (data && *(long *)(data + k_game_variant_engine_offset) == _match_engine_juggernaut)
		return true;
	return false;
}

// Tells if the game splits its players into sides: a team game or juggernaut.
// @retail 0x53d40
bool voice_game_has_sides(void)
{
	bool played_in_teams = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		played_in_teams = TEST_FIELD_BIT(g_current_game->variant_flags.bit0);
	bool is_juggernaut = voice_game_is_juggernaut();
	if (played_in_teams || is_juggernaut)
		return true;
	return false;
}

// Checks whether the running simulation has a confirmed record for this player.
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
			byte *datum = g_player_records->data + g_player_records->size * player_index;
			datum_index = (*(short *)datum << 16) | player_index;
		}
		result = g_player_records->data + (datum_index & 0xffff) * sizeof(s_player_datum);
	}
	return result;
}

// Voice treats a player in the world as alive if they have a unit or no previous unit.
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
				if (1.0f >= seconds)
					result = true;
			}
		}
	}
	return result;
}

// Returns the players someone talks to in a running game: the fellow dead when dead, otherwise the players
// nearby and those reached by radio.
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
				long first = 0;
				if (g_voice_routing.settings.initialized)
					first = g_voice_routing.settings.proximity_masks[player];
				long second = 0;
				if (g_voice_routing.settings.initialized)
					second = g_voice_routing.settings.radio_recipient_masks[player];
				result = first | second;
			}
		}
	}
	return result;
}

// Chooses the voice mode by the state of the session manager. A game or match uses its own rules only while both
// the game loop and the simulation run. Around a match teams are kept apart if the variant has them. In the
// other states everyone talks together, and without a session nobody does.
// @retail 0x544e0
void voice_update_mode(void)
{
	long state = 0;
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
	case _session_manager_state_start_match:
	{
		byte *data = network_session_interface_get_game_variant();
		if (data && (data[k_game_variant_rule_flags_offset] & 1))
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

// Tells if two players may hear each other outside a game: always, but in team voice only on the same team.
// @retail 0x57b60
long voice_players_share_team(long other, long player)
{
	bool early = !voice_available() || g_voice_globals.mode != _voice_mode_lobby_by_team;
	if (!early)
	{
		s_network_session_player *players = NULL;
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = voice_membership_get_players(membership)->players;
		dword mask = voice_get_player_mask_inlined();
		if ((mask & (1 << other)) && (mask & (1 << player)))
		{
			long other_team = (char)players[other].assigned_properties[offsetof(s_player_properties, team)];
			long team = (char)players[player].assigned_properties[offsetof(s_player_properties, team)];
			if (other_team != NONE && team != NONE && other_team == team)
				return true;
		}
	}
	if (early)
		return true;
	return false;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Outside a game a player talks to all session players, or in team voice only to other players of the same team.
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
			/* Written this way to match the original's code. */
			_ReadWriteBarrier();
			byte *membership = (byte *)voice_get_membership();
			if (membership)
				mask = voice_membership_get_players(membership)->player_mask;
			if (mode == _voice_mode_lobby_by_team)
			{
				s_network_session_player *players = voice_player_records(voice_get_players());
				if (mask & (1 << player))
				{
					long team = (char)players[player].assigned_properties[offsetof(s_player_properties, team)];
					for (long i = 0; i < k_maximum_voice_players; i++)
					{
						if (i != player && (mask & (1 << i)))
						{
							long other_team = (char)players[i].assigned_properties[offsetof(s_player_properties, team)];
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
bool voice_players_on_same_side(long player, long other)
{
	bool result = false;
	s_network_session_player *players = voice_get_players_inlined();
	dword local_mask = voice_get_local_player_mask();
	dword mask = voice_get_player_mask_inlined();
	if ((mask & (1 << player)) && (mask & (1 << other)) &&
		(local_mask & (1 << player)) && !(local_mask & (1 << other)))
	{
		if (!voice_game_has_sides())
			result = true;
		else if (voice_game_is_juggernaut())
		{
			if (!juggernaut_is((short)player) && !juggernaut_is((short)other))
				result = true;
		}
		else
		{
			long team = (char)players[player].assigned_properties[offsetof(s_player_properties, team)];
			long other_team = (char)players[other].assigned_properties[offsetof(s_player_properties, team)];
			if (team != NONE && other_team != NONE && team == other_team)
				result = true;
		}
	}
	return result;
}

// Measures from the listener's current or previous unit to the talker's current unit.
// Returns -1 if either position is unavailable.
// @retail 0x57a80
real voice_get_player_distance(long player, long other)
{
	point3f first = { 0 };
	point3f second = { 0 };
	real result = -1.0f;
	if (voice_player_is_in_world(player))
	{
		byte *datum = voice_get_world_player(player);
		if (datum)
		{
			long unit = NONE;
			if (*(long *)(datum + offsetof(s_player_datum, unit_index)) != NONE)
				unit = *(long *)(datum + offsetof(s_player_datum, unit_index));
			else if (*(long *)(datum + offsetof(s_player_datum, previous_unit_index)) != NONE)
				unit = *(long *)(datum + offsetof(s_player_datum, previous_unit_index));
			if (unit != NONE)
			{
				unit_get_body_marker_position(unit, &first);
				if (voice_player_is_in_world(other))
				{
					datum = voice_get_world_player(other);
					if (datum && *(long *)(datum + offsetof(s_player_datum, unit_index)) != NONE)
					{
						unit_get_body_marker_position(*(long *)(datum + offsetof(s_player_datum, unit_index)), &second);
						double x = (double)second.x - first.x;
						double y = (double)second.y - first.y;
						double z = (double)second.z - first.z;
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

#include "network_configuration_records.h"

/* The call inside is not expanded, to match the original's code. */
#pragma inline_depth(0)
static __forceinline long voice_session_get_relay_member(c_network_game_session *session)
{
	return session->get_voice_relay_index();
}
#pragma inline_depth(255)

// The host picks the other eligible member with the highest upload rate. Candidates must reach
// every member and meet both bandwidth limits. If none qualify, the host relays only in passive
// mode. Other machines use the host's choice.
// @retail 0x53e30
void voice_choose_relay_member(void)
{
	g_voice_globals.relay_member_index = NONE;
	if (voice_available())
	{
		c_network_game_session *session = 0;
		if (voice_get_session(&session))
		{
			byte *membership = (byte *)voice_get_membership();
			long current = voice_get_current_member();
			long host = voice_get_host_member();
			if (membership && current != NONE && host != NONE)
			{
				if (current == host)
				{
					long best = 0;
					long selected = NONE;
					long count = *(long *)(membership + offsetof(s_network_session_membership, member_count));
					for (long i = 0; i < count; i++)
					{
						byte *member = membership + offsetof(s_network_session_membership, members) + i * (long)sizeof(s_session_member);
						if (current != i && *(long *)(member + MEMBER_PROPERTY_OFFSET(address_translation_mode)) != _online_nat_type_strict &&
							*(long *)(member + MEMBER_PROPERTY_OFFSET(downstream_bandwidth)) >= g_network_configuration.minimum_relay_download &&
							*(long *)(member + MEMBER_PROPERTY_OFFSET(estimated_bandwidth)) >= g_network_configuration.minimum_relay_upload &&
							*(dword *)(member + MEMBER_PROPERTY_OFFSET(member_latency)) == (1U << count) - 1 && *(long *)(member + MEMBER_PROPERTY_OFFSET(estimated_bandwidth)) > best)
						{
							selected = i;
							best = *(long *)(member + MEMBER_PROPERTY_OFFSET(estimated_bandwidth));
						}
					}
					if (selected == NONE && !voice_mode_is_in_game())
						selected = current;
					if (voice_session_get_relay_member(session) != selected)
						session->set_voice_relay_index(selected);
					g_voice_globals.relay_member_index = selected;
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

// Chooses how a player hears another in a game (e_voice_route). talks_by_radio comes with the packet.
// @retail 0x57c20
long voice_player_settings_choose_route(s_voice_player_settings *settings, long player, long other, long talks_by_radio)
{
	long result = _voice_route_none;
	s_network_session_player *players = voice_get_players_inlined();
	if (players)
	{
		dword mask = 0;
		if (settings->initialized)
			mask = settings->proximity_masks[player];
		if (!voice_player_is_alive(player) && !voice_player_is_alive(other))
			result = _voice_route_fellow_dead;
		else if (voice_player_is_alive(other))
		{
			if (talks_by_radio == 1)
			{
				if (!voice_game_has_sides())
				{
					result = _voice_route_radio;
					goto done;
				}
				if (voice_game_is_juggernaut())
				{
					if (!juggernaut_is((short)player) && !juggernaut_is((short)other))
					{
						result = _voice_route_radio;
						goto done;
					}
				}
				else
				{
					long team = (char)players[player].assigned_properties[offsetof(s_player_properties, team)];
					long other_team = (char)players[other].assigned_properties[offsetof(s_player_properties, team)];
					if (team != NONE && other_team != NONE && team == other_team)
					{
						result = _voice_route_radio;
						goto done;
					}
				}
			}
			if (mask & (1 << other))
				result = _voice_route_nearby;
		}
	}
done:
	return result;
}

static __forceinline bool voice_player_is_muted_inlined(long player, long other)
{
	bool result = false;
	if (voice_available())
		result = (g_voice_globals.mute_masks[player] & (1 << other)) != 0;
	return result;
}

static __forceinline bool voice_player_has_muted(long player, long other)
{
	bool is_muted = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		is_muted = (g_voice_globals.mute_masks[player] & (1 << other)) != 0;
	return is_muted;
}

/* All players of this machine hear the speakers, so a voice for them is dropped when any of these players has
   muted the talker. */
static __forceinline long voice_route_drop_if_muted(long other, long result)
{
	if (result == _voice_playback_speakers || result == _voice_playback_at_position)
	{
		dword local_mask = voice_get_local_player_mask();
		for (long local = 0; local < k_maximum_voice_players; local++)
			if ((local_mask & (1 << local)) && voice_player_is_muted_inlined(local, other))
			{
			result = _voice_playback_none;
			return result;
			}
	}
	return result;
}

// Turns the way a player hears a talker (e_voice_route) into the way it is played (e_voice_playback). Mutes, the
// headset and the voice output setting of the controller decide.
// @retail 0x57d60
long voice_route_apply_port_state(long route, long player, long other)
{
	long result = _voice_playback_none;
	if (voice_player_has_muted(player, other) || voice_player_has_muted(other, player))
		goto failed;
	{
		switch (route)
		{
		case _voice_route_none:
			result = _voice_playback_none;
			goto done;
		case _voice_route_radio:
			result = (voice_read_enabled_mask() & (1 << player)) ? _voice_playback_headset : _voice_playback_speakers;
			break;
		case _voice_route_fellow_dead:
			result = _voice_playback_speakers;
			break;
		case _voice_route_nearby:
			result = _voice_playback_at_position;
			break;
		default:
			goto done;
		}
		long controller = voice_get_player_controller_index(player);
		if (controller == NONE)
		{
			result = _voice_playback_none;
			goto done;
		}
		switch (voice_get_port_state(controller))
		{
		case _voice_output_speakers:
			if (result == _voice_playback_at_position)
			{
				__assume(result == _voice_playback_at_position);
			}
			else
				result = _voice_playback_speakers;
			break;
		case _voice_output_headset:
			result = _voice_playback_headset;
			goto done;
		case _voice_output_off:
			result = _voice_playback_none;
			goto done;
		}
		result = voice_route_drop_if_muted(other, result);
	}
	goto done;
failed:
	result = _voice_playback_none;
done:
	return result;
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
		for (long local = 0; local < k_maximum_voice_players; local++)
		{
			if ((local_mask & (1 << local)) && voice_player_is_in_world(local) && !voice_player_is_alive(local))
			{
				for (long other = 0; other < k_maximum_voice_players; other++)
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
							long team = (char)players[local].assigned_properties[offsetof(s_player_properties, team)];
							long other_team = (char)players[other].assigned_properties[offsetof(s_player_properties, team)];
							if (team != NONE && other_team != NONE && team == other_team)
								settings->dead_recipient_masks[local] |= 1 << other;
						}
					}
				}
			}
		}
	}
}

// Sets the headsets a talker plays on from the players listening by headset, and mutes the others.
// @retail 0x583c0
void voice_talker_set_headset_listeners(s_voice_player_settings *settings, dword players, long talker)
{
	dword ports = 0;
	for (long player = 0; player < k_maximum_voice_players; player++)
	{
		long port = NONE;
		if (voice_available() && (voice_get_local_player_mask() & (1 << player)))
		{
			s_network_session_player *session_players = voice_get_players_inlined();
			if (session_players)
				port = session_players[player].controller_index;
		}
		if (players & (1 << player))
		{
			settings->headset_talker_masks[player] |= 1 << talker;
			if (port != NONE)
				ports |= 1 << port;
		}
		else
			settings->headset_talker_masks[player] &= ~(1 << talker);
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

/* Uses the player's previous unit for proximity when there is no current unit. */
static __forceinline long voice_proximity_object(long player_index)
{
	long object_index = NONE;
	if (voice_player_is_in_world(player_index))
	{
		byte *player = voice_get_world_player(player_index);
		if (player)
		{
			if (((s_player_datum *)player)->unit_index != NONE)
				object_index = ((s_player_datum *)player)->unit_index;
			else if (((s_player_datum *)player)->previous_unit_index != NONE)
				object_index = ((s_player_datum *)player)->previous_unit_index;
		}
	}
	return object_index;
}

// Finds remote players within the motion sensor range and a margin of each local player. The two position calls stay out of line
// to match the original's code.
// @retail 0x57080
void __stdcall voice_player_settings_update_proximity(s_voice_player_masks *table)
{
	dword players = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = voice_membership_get_players(membership)->player_mask;
	}
	dword local = voice_get_local_player_mask();
	memset(table->masks, 0, sizeof(table->masks));
	for (long i = 0; i < k_maximum_voice_players; i++)
	{
		if ((local & (1 << i)) && voice_player_is_in_world(i))
		{
			long object = voice_proximity_object(i);
			if (object != NONE)
			{
				point3f position;
#pragma inline_depth(0)
				unit_get_body_marker_position(object, &position);
#pragma inline_depth()
				for (long j = 0; j < k_maximum_voice_players; j++)
				{
					dword bit = 1 << j;
					if ((players & bit) && !(local & bit) && voice_player_is_in_world(j))
					{
						long other = voice_proximity_object(j);
						if (other != NONE)
						{
							point3f other_position;
#pragma inline_depth(0)
							unit_get_body_marker_position(other, &other_position);
#pragma inline_depth()
							real x = other_position.x - position.x;
							real y = other_position.y - position.y;
							real z = other_position.z - position.z;
							real squared = z * z;
							squared += x * x;
							squared += y * y;
							real range = k_default_voice_range;
							if (g_hud_tag_settings)
								range = g_hud_tag_settings->motion_sensor_range;
							if (sqrtf(squared) <= range + k_voice_range_margin)
								table->masks[i] |= bit;
						}
					}
				}
			}
		}
	}
}

static __forceinline bool voice_route_take_members(dword members, long member_index)
{
	dword tested_members = members;
	dword member_bit = 1 << member_index;
	return (bool)(tested_members & member_bit);
}

// Takes eligible members in index order. When preserving a relay slot, skips the relay and leaves
// the last slot free unless a single direct delivery would finish the route.
// @retail 0x56790
void voice_route_take_members(dword *remaining, long *capacity, dword allowed, word *selected,
	bool preserve_one, long excluded, bool *blocked)
{
	for (long i = 0; i < k_maximum_voice_members; i++)
	{
		dword bit = 1 << i;
		if (voice_route_take_members(*remaining, i) && (allowed & bit) && *capacity > 0 &&
			(!preserve_one || excluded != i))
		{
			if (*capacity == 1 && preserve_one)
			{
				*blocked = *blocked || bit != *remaining;
				if (*blocked)
					break;
			}
			*selected |= (word)(1 << i);
			*remaining &= ~bit;
			(*capacity)--;
		}
	}
}

// Writes the waiting voice data for a member into a buffer while voice is enabled, and returns its size.
// @retail 0x53b00
long __stdcall voice_write_packet(long member_index, byte *output, long capacity)
{
	long result = 0;
	if (voice_is_enabled())
		result = voice_channels_write_packet(output, &g_voice_channels, member_index, capacity);
	return result;
}

// Direct routes favor party members in a match. A reachable relay takes the last slot if needed, or everything
// under a restriction (e_voice_routing_restriction).
// @retail 0x565c0
void __stdcall voice_routing_build_route(s_voice_routing *routing, dword remaining, s_voice_route *output)
{
	output->members = output->deferred_members = 0;
	if (routing->enabled == 0 || !remaining)
		return;
	long capacity = voice_get_recipient_limit();
	if (capacity <= 0)
		return;
	bool preserve = voice_is_relayed();
	long preferred = voice_get_relay_member_index();
	long restriction = _voice_routing_unrestricted;
	if (g_voice_globals.initialized)
		restriction = g_voice_globals.routing_restriction;
	dword eligible = voice_get_connected_members();
	word selected = output->members;
	bool blocked = false;
	word deferred = output->deferred_members;
	if (!voice_route_take_members(eligible, preferred))
		preserve = false;
	else if (preserve && (restriction == _voice_routing_by_relay || restriction == _voice_routing_by_relay_or_to_one))
	{
		blocked = true;
		goto finish;
	}
	if (restriction == _voice_routing_by_relay_or_to_one)
		capacity = 1;
	{
		long kind = voice_get_session_kind();
		deferred = (word)(remaining & ~eligible);
		remaining &= eligible;
		if (deferred)
			blocked = true;
		dword allowed = kind == _network_session_kind_match ? voice_get_shared_session_members() : 0;
		if (kind == _network_session_kind_match)
			voice_route_take_members(&remaining, &capacity, allowed, &selected, preserve, preferred, &blocked);
		if (capacity != 1 || !preserve || !blocked)
			voice_route_take_members(&remaining, &capacity, (dword)-1, &selected, preserve, preferred, &blocked);
	}
finish:
	if (preserve)
	{
		if (blocked)
		{
			word_flags_set(&selected, preferred, true);
			deferred |= (word)remaining;
		}
		else if (voice_route_take_members(remaining, preferred))
		{
			word_flags_set(&selected, preferred, true);
			word_flags_set(&deferred, preferred, true);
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
	s_network_session_player *players = voice_player_records(session_players);
	char reason[k_voice_text_size];
	reason[0] = 0;
	dword empty[k_player_id_words];
	memset(empty, 0, sizeof(empty));
	if ((dword)g_voice_globals.previous_player_mask != mask)
	{
		strncpy(reason, "session player mask change", sizeof(reason));
		reason[sizeof(reason) - 1] = 0;
	}
	else
	{
		bool changed = false;
		for (long i = 0; i < k_maximum_voice_players; i++)
		{
			const long *previous = &g_voice_globals.previous_player_ids[i * k_player_id_words];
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
	g_voice_globals.previous_player_mask = mask;
	for (long i = 0; i < k_maximum_voice_players; i++)
	{
		if (mask & (1 << i))
			memcpy(&g_voice_globals.previous_player_ids[i * k_player_id_words], &players[i], sizeof(empty));
		else
			memcpy(&g_voice_globals.previous_player_ids[i * k_player_id_words], empty, sizeof(empty));
	}
	voice_channels_reset(&g_voice_channels);
}

struct s_online_mutelist_globals
{
 long startup_task;
 long tasks[k_voice_port_count];
 XONLINE_MUTELISTUSER users[k_voice_port_count][MAX_MUTELISTUSERS];
 long user_counts[k_voice_port_count];
};

// Updates the local port mode and checks the online mute list for remote players.
// The session receives the player's voice flags and mute mask.
// @retail 0x541a0
void __stdcall voice_update_local_talker(long player)
{
	long port = voice_get_player_controller_index(player);
	bool talking = false;
	if (port != NONE)
	{
		s_network_session_player *players = voice_get_players_inlined();
		bool disabled = g_voice_globals.port_states[port] == _voice_output_off;
		bool allowed = true;
		long mode = g_voice_xhv.initialized ? g_voice_xhv.port_modes[port] : 0;
		if (TEST_FIELD_BIT(g_player_slots[port].is_live_user))
			allowed = player_slot_can_use_voice(port);
		talking = voice_port_can_talk(port) && !disabled && allowed;
		if (!disabled && allowed)
		{
			if (!mode)
				voice_set_port_mode(port, _voice_port_chat);
		}
		else if (mode == _voice_port_chat)
			voice_set_port_mode(port, _voice_port_off);
		if (disabled)
			g_voice_globals.player_voice_flags[player] |= _voice_player_turned_off_flag;
		else
			g_voice_globals.player_voice_flags[player] &= ~_voice_player_turned_off_flag;
		if (talking)
			g_voice_globals.player_voice_flags[player] |= _voice_player_can_talk_flag;
		else
			g_voice_globals.player_voice_flags[player] &= ~_voice_player_can_talk_flag;
		if (!allowed)
			g_voice_globals.player_voice_flags[player] |= _voice_player_restricted_flag;
		else
			g_voice_globals.player_voice_flags[player] &= ~_voice_player_restricted_flag;
		if (TEST_FIELD_BIT(g_player_slots[port].is_live_user))
		{
			XONLINE_MUTELISTUSER *users = 0;
			long count = g_online_mutelist_globals.user_counts[port];
			if (count != NONE)
			{
				users = g_online_mutelist_globals.users[port];
				if (!users)
					goto publish_properties;
				dword player_mask = voice_get_player_mask();
				dword local_mask = voice_get_local_player_mask();
				for (long other = 0; other < k_maximum_voice_players; other++)
				{
					if ((player_mask & (1 << other)) && !(local_mask & (1 << other)))
					{
						bool muted = false;
						for (long i = 0; i < count; i++)
							if (!memcmp(&users[i], &players[other], k_player_id_words * sizeof(dword)))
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
	if (talking)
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
		for (long i = 0; i < k_maximum_voice_players; i++)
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
void voice_observer_compute_mix_bins(long player, c_voice_observer *observer, long *count,
	DSMIXBINVOLUMEPAIR *bins, const point3f *position);

// Plays a talker on the speakers evenly or from its unit's position, or mutes it there.
// @retail 0x58590
void voice_talker_set_speaker_mix(long talker, long playback, c_voice_observer *observer, long player)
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
		bins.dwMixBinCount = 3;	/* the front speakers and the center */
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
				voice_observer_compute_mix_bins(player, observer, (long *)&bins.dwMixBinCount, pairs, &position);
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
	long player;
	long mode;                      /* an e_voice_playback */
	real distance;
};

// Plays a talker on the headsets and speakers that the routes chosen for the local players ask for. On the
// speakers an even mix wins over a position, and among positions the nearest listener counts.
// @retail 0x57eb0
void voice_talker_apply_routes(s_voice_player_settings *settings, long talker,
	const s_voice_route_choice *choices, long count)
{
	bool evenly = false;
	long nearest = NONE;
	dword headset = 0;
	for (long i = 0; i < count; i++)
	{
		const s_voice_route_choice *choice = &choices[i];
		if (choice->mode == _voice_playback_headset)
			headset |= 1 << choice->player;
		else
			headset &= ~(1 << choice->player);
		if (choice->mode == _voice_playback_speakers || choice->mode == _voice_playback_at_position)
		{
			settings->speaker_talker_masks[choice->player] |= 1 << talker;
			if (choice->mode == _voice_playback_speakers)
				evenly = true;
			else if (!evenly && choice->mode == _voice_playback_at_position &&
				(nearest == NONE || choices[nearest].distance > choice->distance))
				nearest = i;
		}
		else
			settings->speaker_talker_masks[choice->player] &= ~(1 << talker);
	}
	voice_talker_set_headset_listeners(settings, headset, talker);
	if (evenly)
	{
		DSMIXBINVOLUMEPAIR pairs[k_voice_mixbin_count] = {0};
		DSMIXBINS bins = {0};
		bins.dwMixBinCount = 3;	/* the front speakers and the center */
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
	else if (nearest != NONE)
		voice_talker_set_speaker_mix(talker, _voice_playback_at_position, (c_voice_observer *)settings, choices[nearest].player);
	else if (g_voice_xhv.initialized)
		g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), k_voice_speakers_port, k_voice_playback_muted);
}

extern "C" void _ReadWriteBarrier(void);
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
	for (long talker = 0; talker < k_maximum_voice_players; talker++)
	{
		dword bit = 1 << talker;
		if (!(local & bit) && (enabled & bit) && voice_available() &&
			voice_xhv_has_remote_talker(&g_voice_xhv, talker))
		{
			s_voice_route_choice choices[k_maximum_voice_players] = {0};
			long *mode_cursor = &choices[0].mode;
			for (long player = 0; player < k_maximum_voice_players;)
			{
				long mode = 0;
				if (local & (1 << player))
				{
					/* true is _voice_route_radio */
					mode = voice_players_share_team(player, talker);
					_ReadWriteBarrier();
					mode = voice_route_apply_port_state(mode, player, talker);
					if (mode)
						settings->routed_talker_mask |= bit;
				}
				mode_cursor[-1] = player;
				mode_cursor[0] = mode;
				mode_cursor += sizeof(s_voice_route_choice) / sizeof(long);
				player++;
			}
			voice_talker_apply_routes(settings, talker, choices, k_maximum_voice_players);
		}
	}
}
#pragma function(_ReadWriteBarrier)

// Chooses how each local player hears a talker whose voice has just arrived in a running game.
// @retail 0x56df0
void __stdcall voice_talker_update_active_routes(s_voice_player_settings *settings, long talker, long mode)
{
	bool active = false;
	if (settings->initialized && g_voice_globals.initialized && g_voice_xhv.initialized)
		active = voice_get_mode() == _voice_mode_in_game;
	if (active && voice_xhv_has_remote_talker(&g_voice_xhv, talker))
	{
		dword local = voice_get_local_player_mask();
		bool valid = voice_player_is_in_world(talker);
		s_voice_route_choice choices[k_maximum_voice_players] = {0};
		s_voice_route_choice *choice = choices;
		for (long player = 0; player < k_maximum_voice_players; player++)
		{
			long route = 0;
			if ((local & (1 << player)) && voice_player_is_in_world(player) && valid)
			{
				long requested = voice_player_settings_choose_route(settings, player, talker, mode);
				long result = voice_route_apply_port_state(requested, player, talker);
				if (requested == _voice_route_radio)
					settings->last_radio_time[talker] = g_game_time_globals->game_time;
				if (result == _voice_playback_at_position)
					choice->distance = voice_get_player_distance(player, talker);
				route = result;
				if (route)
					settings->routed_talker_mask |= 1 << talker;
			}
			choice->player = player;
			choice->mode = route;
			choice++;
		}
		voice_talker_apply_routes(settings, talker, choices, k_maximum_voice_players);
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
			voice_observer_play_death_cutoff((c_voice_observer *)settings);
			voice_player_settings_update_proximity((s_voice_player_masks *)settings);
			voice_observer_update_local_talkers((c_voice_observer *)settings);
			voice_player_settings_update_dead(settings);
		}
		else if (voice_mode_is_passive())
			voice_player_settings_update_passive(settings);
	}
}

// Runs voice chat for a frame: engine work, mode, talkers, relay member and talk targets.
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
			long kind = 0;
			if (voice_available())
				kind = g_voice_globals.session_kind;
			if (!kind)
				g_voice_globals.mode = _voice_mode_off;
			voice_channels_reset_on_player_change();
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


static inline long voice_packet_clamp_count(byte count, long minimum, long maximum)
{
	if (count < minimum)
		return minimum;
	if (count > maximum)
		return maximum;
	return count;
}

// Plays entries addressed to this machine for registered talkers. The relay queues copies for
// the remaining destinations. Returns the bytes consumed or NONE if an entry fails validation.
// @retail 0x55e10
long __stdcall voice_channel_read_entries(s_voice_channel *channel, byte *data, long size, bool relay)
{
	long consumed;
	if (voice_packet_clamp_count(data[1], 1, k_maximum_voice_queue_entries) != data[1])
	{
		consumed = NONE;
	}
	else
	{
		byte *packet = data + k_voice_header_size;
		consumed = k_voice_header_size;
		size -= consumed;
		long packet_size = relay ? k_voice_relay_entry_size : k_voice_entry_size;
		for (long i = 0; i < data[1]; i++)
		{
			if (size < packet_size)
			{
				consumed = NONE;
				break;
			}
			if (relay)
			{
				long member = voice_get_current_member();
				if (member == NONE || packet[0] >= 2)
				{
					consumed = NONE;
					break;
				}
				word members = *(word *)(packet + 1);
				if (!members)
				{
					consumed = NONE;
					break;
				}
				if (members & (1 << member))
				{
					if (voice_has_remote_talker(channel->index))
					{
						voice_talker_update_active_routes(&g_voice_routing.settings, channel->index, packet[0]);
						voice_submit_incoming_packet(channel->index, packet + k_voice_relay_entry_size - k_voice_data_size, k_voice_data_size);
					}
					members &= ~(1 << member);
				}
				if (members)
				{
					s_voice_route route;
					route.members = 0;
					route.deferred_members = 0;
					voice_routing_build_route(&g_voice_routing, members, &route);
					voice_channel_add_packet(channel, (const s_voice_packet_header *)&route,
						packet + k_voice_relay_entry_size - k_voice_data_size, k_voice_data_size, (const bool *)packet);
				}
			}
			else
			{
				if (packet[0] >= 2)
				{
					consumed = NONE;
					break;
				}
				if (voice_has_remote_talker_inlined(channel->index))
				{
					voice_talker_update_active_routes(&g_voice_routing.settings, channel->index, packet[0]);
					voice_submit_incoming_packet(channel->index, packet + k_voice_entry_size - k_voice_data_size, k_voice_data_size);
				}
			}
			size -= packet_size;
			consumed += packet_size;
			packet += packet_size;
		}
	}
	return consumed;
}

// Only the selected relay accepts packets with destination masks. The reader reads each header before checking the entry sizes.
// @retail 0x564c0
void voice_channels_read_packet(s_voice_channels *channels, byte *data, long size)
{
	if (channels->initialized)
	{
		bool relay = (data[0] & _voice_packet_for_relay_flag) != 0;
		size -= k_voice_header_size;
		if (relay && !voice_current_member_is_relay())
			return;
		if (voice_packet_clamp_count(data[1], 1, k_maximum_voice_players - 1) != data[1])
			return;
		byte *packet = data + k_voice_header_size;
		for (long i = 0; i < data[1]; i++)
		{
			if (voice_packet_clamp_count(packet[0], 0, k_maximum_voice_players - 1) != packet[0])
				return;
			if (voice_packet_clamp_count(packet[1], 1, k_maximum_voice_queue_entries - 1) == packet[1])
			{
				long consumed = voice_channel_read_entries(&channels->channels[packet[0]], packet, size, relay);
				if (consumed <= 0)
					return;
				size -= consumed;
				packet += consumed;
			}
		}
	}
}

// Passes voice data from the network to the voice channels while voice is enabled.
// @retail 0x54810
void __stdcall voice_receive_packet(void const *data, long size)
{
	if (voice_is_enabled())
		voice_channels_read_packet(&g_voice_channels, (byte *)data, size);
}
