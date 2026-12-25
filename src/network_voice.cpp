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

c_voice_xhv g_voice_xhv;
s_voice_globals g_voice_globals;

XHV_PROCESSING_MODE g_voice_processing_mode_table[4];

/* Players can use their own voice or disguise it. */
const XHV_VOICE_MASK g_voice_port_mask_table[2] = { XHV_VOICE_MASK_NONE, XHV_VOICE_MASK_ANONYMOUS };

static inline bool voice_available(void)
{
	return *(volatile bool *)&g_voice_globals.initialized && *(volatile bool *)&g_voice_xhv.initialized;
}

/* Session membership starts at membership_version in c_network_game_session. Its player list
   includes a count, a bit for each occupied slot and the player records. */
struct s_voice_session_players
{
	long player_count;
	dword player_mask;
	s_network_session_player players[16];
};

/* Returns the player list or NULL. The callers already check for membership.
   The repeated check matches the original's code. */
static inline s_voice_session_players *voice_membership_get_players(void *membership)
{
	if (membership)
		return (s_voice_session_players *)((byte *)membership + 0x10cc);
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
	if (port >= 0 && port < 3)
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

// Gives every port its first mode: voice mail (3) when only voice mail is used, otherwise chat (2).
// @retail 0x55720
void voice_xhv_reset_port_modes(c_voice_xhv *xhv)
{
	long mode = 2;
	switch (xhv->mode)
	{
	case 1:
		mode = 3;
		break;
	}
	for (long port = 0; port != NONE; port = voice_port_next(port))
	{
		xhv->port_modes[port] = mode;
	}
}

// Returns false if the effects image is missing. Full chat reserves 15 remote talkers and five
// compressed buffers. Voice mail alone reserves neither.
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
		if ((*reference)->mode == 2)
		{
			remote_talkers = 15;
			compressed_buffers = 5;
		}
		parameters->dwMaxRemoteTalkers = remote_talkers;
		parameters->dwMaxLocalTalkers = 4;
		parameters->dwMaxCompressedBuffers = compressed_buffers;
		parameters->dwFlags = 0;
		parameters->pEffectImageDesc = effects;
		parameters->dwEffectsStartIndex = 11;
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
        case 1:
            xhv->processing_mode_mask = 0xb;
            break;
        default:
            xhv->processing_mode_mask = 0xf;
            break;
        }
        for (DWORD mode = 0; mode < 4; mode++)
        {
            if (xhv->processing_mode_mask & (1 << mode))
                error = (*engine)->EnableProcessingMode(g_voice_processing_mode_table[mode]);
        }
        if (SUCCEEDED(error))
        {
            error = (*engine)->SetCallbackInterface(xhv);
            if (xhv->processing_mode_mask & 4)
                (*engine)->SetMaxPlaybackStreamsCount(15);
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
	if (xhv->initialized && (xhv->processing_mode_mask & 4))
	{
		DWORD count;
		XUID talkers[30];
		if (SUCCEEDED(xhv->engine->GetRemoteTalkers(&count, talkers)))
		{
			for (DWORD i = 0; i < count; i++)
			{
				if (xhv->initialized && (xhv->processing_mode_mask & 4))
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
		if (xhv->processing_mode_mask & 4)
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
	if (xhv->initialized && (xhv->processing_mode_mask & 4))
	{
		DWORD count;
		XUID talkers[30];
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
	if (xhv->initialized && (xhv->processing_mode_mask & 4))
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
	if (xhv->initialized && (xhv->processing_mode_mask & 4))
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
	if (xhv->initialized && xhv->port_modes[port] == 3 && size > 16 && data[0] == 'FFIR' && data[2] == 'EVAW' && data[3] == ' tmf')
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
	if (xhv->initialized && xhv->port_modes[port] == 3 && xhv->communicator_present[port])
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

// Sets a controller's voice output: 0 headset or speakers as available, 1 speakers, 2 headset, 3 off.
// @retail 0x54fc0
void voice_set_port_state(long controller_index, long voice_through_tv)
{
	if (voice_available())
		g_voice_globals.port_states[controller_index] = voice_through_tv;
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
		result = g_voice_globals.mode != 0;
	return result;
}

// Tells if voice follows the rules of a running game.
// @retail 0x54ef0
bool voice_mode_is_1(void)
{
	bool result = false;
	if (voice_available())
		result = g_voice_globals.mode == 1;
	return result;
}

// Tells if data begins with the header of a sound file ('RIFF', 'WAVE', 'fmt ').
// @retail 0x53db0
bool voice_data_is_wave(const long *data, long size)
{
	bool result = false;
	if (size > 16 && data[0] == 'FFIR' && data[2] == 'EVAW' && data[3] == ' tmf')
		result = true;
	return result;
}

// Masks floating point exceptions for the voice engine. voice_fpu_leave clears pending exceptions
// and resets the floating point control word. It leaves the vector exception masks set.
// @retail 0x53f50
void voice_fpu_enter(void)
{
	_control87(0x9001f, 0x8001f);
	_mm_setcsr(_mm_getcsr() | 0x1f80);
}

// @retail 0x53f80
void voice_fpu_leave(void)
{
	_mm_setcsr(_mm_getcsr() & ~0x3f);
	_clearfp();
	_control87(0x9001f, 0xfffff);
}

// @retail 0x53940
void voice_mail_stop(long port)
{
	if (voice_available())
	{
		if (g_voice_xhv.port_modes[port] == 3)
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
		if (g_voice_xhv.port_modes[port] == 3 && g_voice_xhv.communicator_present[port])
			g_voice_xhv.engine->VoiceMailStop(port);
		g_voice_xhv.voice_mail_active[port] = false;
	}
}

// Switches a port between off (0), chat (2) and voice mail (3).
// @retail 0x537b0
void voice_set_port_mode(long port, long mode)
{
	if (voice_available())
	{
		if (SUCCEEDED(g_voice_xhv.engine->SetProcessingMode(port, g_voice_processing_mode_table[mode])))
			g_voice_xhv.port_modes[port] = mode;
	}
}

// Applies one of the voice masks, none (0) or anonymous (1), to a controller's port.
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
		case 1:
			result = network_session_manager_get_party(session);
			break;
		case 2:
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

static inline long voice_session_get_member_index(c_network_game_session *session)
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

// Gets the voice flags of a session player: 1 can talk, 2 has voice turned off, 4 may not use voice. Zero
// for a player that does not exist.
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
		result = (voice_get_session_player_flags(player_index) >> 1) & 1;
	return result;
}

// Tells if a player may not use voice.
// @retail 0x53bb0
bool voice_player_is_restricted(long player_index)
{
	bool result = false;
	if (voice_available())
		result = (voice_get_session_player_flags(player_index) >> 2) & 1;
	return result;
}

// Tells if a player can talk and does not have voice turned off.
// @retail 0x53b40
bool voice_player_can_talk(long player_index)
{
	bool result = false;
	if (voice_available())
	{
		if ((voice_get_session_player_flags(player_index) & 1) && !voice_player_has_disabled_voice(player_index))
			result = true;
		else
			return false;
	}
	return result;
}

// Finds out which session voice uses: none (0), the party (1) or the match (2).
// @retail 0x547e0
void voice_update_session_kind(void)
{
	c_network_game_session *session;
	g_voice_globals.session_kind = 0;
	if (network_session_manager_get_session(&session))
		g_voice_globals.session_kind = (session->session_kind == 2) + 1;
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
long voice_get_member_index(void)
{
	long result = NONE;
	if (voice_available())
	{
		c_network_game_session *session = NULL;
		if (voice_get_session(&session))
			result = voice_session_get_member_index(session);
	}
	return result;
}

// Tells if this machine is the member that relays voice for the others.
// @retail 0x549d0
bool voice_current_member_is_unknown00(void)
{
	bool result = false;
	if (voice_available())
	{
		long member = voice_get_current_member();
		if (member == NONE)
			return false;
		long unknown00 = 0;
		if (voice_available())
			unknown00 = g_voice_globals.relay_member_index;
		if (member == unknown00)
			result = true;
		else
			return false;
	}
	return result;
}

// Gets the mask of the members this machine has a direct connection to.
// @retail 0x54ac0
long voice_get_current_member_value(void)
{
	long result = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		long member = voice_get_current_member();
		if (membership && member != NONE)
			result = *(long *)(membership + member * 0x10c + 0xa8);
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
// A request for zero bytes allocates 0x200 bytes. The attributes are ignored.
// @retail 0x53290
void *voice_allocate(long size, long attributes)
{
	void *result = NULL;
	long const *unused = &attributes;
	if (!size)
		size = 0x200;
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

// Creates the voice engine if it does not exist: always for the full voice chat, and for voice mail only
// while the state in the game options is 1.
// @retail 0x53510
void voice_start_engine(void)
{
	if (g_voice_globals.initialized)
	{
		long mode = g_voice_globals.pool_mode;
		if (mode == 2 || g_current_game_options->state == 1 && mode == 1)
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
	s_loop_allocator *pool = (s_loop_allocator *)source->allocate(size + 0x50);
	if (pool)
		loop_allocator_initialize(pool, size, name, source);
	return pool;
}

// In voice mail mode the online menu allocates its own pool and calls voice_start_engine
// if the allocation succeeds.
// @retail 0x53420
void voice_initialize_menu_pool(void)
{
	if (g_voice_globals.type == 1)
	{
		g_voice_globals.use_pool2 = true;
		g_voice_globals.pool2 = voice_pool_allocate(g_voice_menu_pool_memory_source, 0x61800, "voice y menu pool");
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
	if (g_voice_globals.type == 1)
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
		_control87(0x9001f, 0x8001f);
		_mm_setcsr(_mm_getcsr() | 0x1f80);
		if (g_voice_xhv.initialized)
		{
			memset(g_voice_xhv.chat_data_ready, 0, sizeof(g_voice_xhv.chat_data_ready));
			g_voice_xhv.engine->DoWork();
		}
		_mm_setcsr(_mm_getcsr() & ~0x3f);
		_clearfp();
		_control87(0x9001f, 0xfffff);
	}
}

// Forgets the players of the voice session with their mutes and voice flags.
// @retail 0x53fb0
void voice_reset_talkers(void)
{
	g_voice_globals.voice_enabled_mask = 0;
	g_voice_globals.previous_player_mask = 0;
	memset(g_voice_globals.previous_player_ids, 0, sizeof(g_voice_globals.previous_player_ids));
	memset(g_voice_globals.mute_masks, 0, 0x20);
	memset(g_voice_globals.player_voice_flags, 0, 0x20);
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
		not_muted = g_voice_globals.port_states[port] != 3;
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
		if (state == 1 || !voice_port_can_talk(port))
			force = true;
		if (state != 3 && data && size > 0)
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
				for (long i = 0; i < 16; i++)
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
			for (long i = 0; i < 16; i++)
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
bool voice_unknown00_valid(void)
{
	bool result = false;
	if (voice_available() && !voice_current_member_is_unknown00())
		result = voice_get_relay_member_index() != NONE;
	return result;
}

// Gets how many members this machine may send voice to directly in the current voice mode. The network
// observer sets the two limits from the estimated bandwidth.
// @retail 0x54cc0
long voice_get_mode_value(void)
{
	long result = 0;
	if (g_voice_globals.initialized)
	{
		if (!g_voice_xhv.initialized)
			return 0;
		switch (g_voice_globals.mode)
		{
		case 1:
			result = g_voice_globals.active_recipient_limit;
			break;
		case 2:
		case 3:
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

// Formats text into a buffer of 128 characters.
// @retail 0x55060
char *voice_sprintf(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, 0x7f, format, arguments);
	buffer[0x7f] = 0;
	return buffer;
}

// Adds formatted text to the end of a buffer of 128 characters.
// @retail 0x55920
char *voice_append(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	dword length;
	const char *s = buffer;
	for (length = 0; *s++ && ++length < 0x7f;)
		;
	long size = 0x80 - length;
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
			char description[128];
			description[0] = 0;
			crc = 0xffffffff;
			crc32_add_bytes(&crc, data, size);
			strncpy(description, "voice_modes:", sizeof(description));
			description[127] = 0;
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

/* Each player has a mask. In g_voice_recipient_mask_table its bits identify potential listeners. */
struct s_voice_player_values
{
	bool enabled;
	byte unknown01[3];
	long values[16];
};

// Returns the player's mask, or zero for a remote player or a disabled table.
// @retail 0x55960
long voice_player_values_get(s_voice_player_values *values, long index)
{
	long result = 0;
	if (values->enabled && (voice_get_local_player_mask() & (1 << index)))
		result = values->values[index];
	return result;
}

/* ---- the voice channels (g_voice_channels) ---- */

/* Each channel queues one session player's voice. The data array has space for 16 entries,
   but the queue resets before a 16th entry is added. The member_mask bits identify destination
   machines, and member_counts counts the entries waiting for each machine. */
struct s_voice_channel
{
	bool active;
	byte unknown01[3];
	long queued_entry_count;
	word member_mask;
	byte unknown0a[2];
	long index;
	dword data[0x48];
	long member_counts[16];
};

struct s_voice_channels
{
	bool initialized;
	byte unknown01[3];
	s_voice_channel channels[16];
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
	for (long i = 0; i < 16; i++)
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
		for (long i = 0; i < 16; i++)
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
		for (long i = 0; i < 16; i++)
		{
			result = voice_channel_has_member(&channels->channels[i], member_index);
			if (result)
				break;
		}
	}
	return result;
}

/* Counts two header bytes and 11 bytes per entry for the destination member. A relay mask adds
   two bytes per entry. Returns false when nothing is queued for this member. */
static inline bool voice_channel_get_bandwidth(const s_voice_channel *channel, long member_index, bool include_mask,
	long *bandwidth)
{
	bool result = false;
	if (channel->active && voice_channel_has_member(channel, member_index))
	{
		long count = channel->member_counts[member_index];
		long entry_size;
		if (include_mask)
			entry_size = 13;
		else
			entry_size = 11;
		*bandwidth = count * entry_size + 2;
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
		total = 2;
		for (long i = 0; i < 16; i++)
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

/* The packet writer views each queued voice entry as 0x12 bytes. */
#pragma pack(push, 2)
struct s_voice_entry
{
	dword data[4];
	word unknown10;
};
#pragma pack(pop)

struct s_voice_queue
{
	long active;
	long count;
	byte member_mask_and_index[8];
	s_voice_entry entries[16];
	long member_counts[16];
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
			else if (member_index > 15)
				clamped = 15;
			if (clamped != member_index)
				result = NONE;
			else
			{
				long entry_size = 11;
				dword kept = (1 << queue->count) - 1;
				long written = 0;
				capacity -= 2;
				entry_size += 2 * (include_mask != 0);
				if (capacity >= entry_size)
				{
					for (long i = 0; i < queue->count; i++)
					{
						byte *entry = (byte *)&queue->entries[i];
						if (*(word *)(entry + 6) & member_bit)
						{
							if (capacity < entry_size)
								break;
							/* The radio flag precedes ten voice bytes. Relay entries put a destination mask
							   between them, defaulting to the relay itself. */
							if (include_mask)
							{
								*cursor = entry[4];
								*(word *)(cursor + 1) = *(word *)(entry + 2);
								if (!*(word *)(cursor + 1))
									*(word *)(cursor + 1) = (word)(1 << member_index);
								cursor += 3;
							}
							else
							{
								*cursor = entry[4];
								cursor++;
							}
							memcpy(cursor, entry + 8, 10);
							cursor += 10;
							*(word *)(entry + 6) &= ~(1 << member_index);
							queue->member_counts[member_index]--;
							if (!*(word *)(entry + 6))
								kept &= ~(1 << i);
							written++;
							capacity -= entry_size;
						}
					}
					/* Drop fully sent entries. The order matches the original's code. */
					result = written * entry_size + 2;
					output[1] = (byte)written;
					output[0] = queue->member_mask_and_index[4];
					if ((word)kept != (1 << queue->count) - 1)
						voice_queue_compact(queue, (word)kept);
					*(word *)queue->member_mask_and_index = 0;
					for (long i = 0; i < queue->count; i++)
						*(word *)queue->member_mask_and_index |= *(word *)((byte *)&queue->entries[i] + 6);
				}
			}
		}
	}
	return result;
}

// Packs as many queued entries as fit for one member and returns the byte count. Bit 0 of the first
// byte marks packets for the relay, even if only the relay listens. The second byte counts channels.
// @retail 0x56380
long voice_channels_write_packet(byte *output, s_voice_channels *channels, long member_index, long capacity)
{
	long result = 0;
	long original_capacity = capacity;
	if (channels->initialized && voice_channels_have_member(channels, member_index) && capacity >= 15)
	{
		long count = 0;
		bool include_mask = voice_get_relay_member_index() == member_index;
		capacity -= 2;
		byte *packet = output;
		if (include_mask)
			packet[0] |= 1;
		else
			packet[0] &= ~1;
		output += 2;
		byte *header = output;
		for (long i = 0; i < 16; i++)
		{
			s_voice_channel *channel = &channels->channels[i];
			if (voice_channel_has_member(channel, member_index) && capacity > 0)
			{
				output += 2;
				long written = voice_channel_write_entries((s_voice_queue *)channel, output, member_index, header, capacity, include_mask);
				if (written <= 0)
					break;
				count++;
				output += written - 2;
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

s_voice_player_values g_voice_recipient_mask_table;
s_voice_channels g_voice_channels;
s_voice_routing g_voice_routing;

long voice_player_settings_get_active_value(s_voice_player_settings *settings, long player);
dword voice_player_settings_get_passive_value(s_voice_player_settings *settings, long player);

static __forceinline bool voice_player_has_muted(long player, long other);

/* Active mode (1) uses game rules. Passive modes allow everyone (2) or only teammates (3). */
static inline bool voice_mode_is_active(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = voice_get_mode() == 1;
	return result;
}

static inline bool voice_mode_is_passive(void)
{
	bool result = false;
	if (g_voice_globals.initialized && g_voice_xhv.initialized)
		result = g_voice_globals.mode == 2 || g_voice_globals.mode == 3;
	return result;
}

static inline dword voice_get_player_mask_inlined(void);

// Builds a recipient mask for each local player who can talk. Either player's mute blocks delivery.
// Remote listeners need voice enabled and permitted, but can listen without a microphone.
// @retail 0x55990
void voice_player_values_update(s_voice_player_values *values)
{
	if (values->enabled)
	{
		dword players = voice_get_player_mask_inlined();
		dword local = voice_get_local_player_mask();
		dword remote = players & ~local;
		dword active = 0;
		if (voice_available())
			active = g_voice_globals.voice_enabled_mask;
		memset(values->values, 0, sizeof(values->values));
		for (long i = 0; i < 16; i++)
		{
			dword bit = 1 << i;
			if ((local & bit) && (active & bit))
			{
				dword muted = 0;
				if (g_voice_globals.initialized && g_voice_xhv.initialized)
					muted = g_voice_globals.mute_masks[i];
				dword mask = remote & ~muted;
				if (voice_mode_is_active())
					mask &= voice_player_settings_get_active_value(&g_voice_routing.settings, i);
				else if (voice_mode_is_passive())
					mask &= voice_player_settings_get_passive_value(&g_voice_routing.settings, i);
				/* Players who muted the talker, have voice turned off or may not use it are left out.
				   Written this way to match the original's code: the last test repeats voice_player_is_restricted. */
				for (long j = 0; j < 16; j++)
				{
					if (mask & (1 << j))
					{
						bool blocked = voice_player_has_muted(j, i) || voice_player_has_disabled_voice(j);
						if (!blocked)
						{
							bool result = false;
							if (voice_available())
								result = (voice_get_session_player_flags(j) >> 2) & 1;
							blocked = result;
						}
						if (blocked)
							mask &= ~(1 << j);
					}
				}
				values->values[i] = mask;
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
	memset(g_voice_recipient_mask_table.values, 0, sizeof(g_voice_recipient_mask_table.values));
	g_voice_globals.relay_member_index = NONE;
	g_voice_globals.routing_restriction = 0;
	g_voice_globals.mode = 0;
	g_voice_globals.session_kind = 0;
	g_voice_globals.pool_mode = 0;
	g_voice_globals.type = 0;
	g_voice_globals.pool = NULL;
	g_voice_globals.pool2 = NULL;
	g_voice_globals.use_pool2 = false;
	g_voice_recipient_mask_table.enabled = true;
	g_voice_routing.enabled = true;
	voice_channels_initialize(&g_voice_channels);
	voice_player_settings_initialize(&g_voice_routing.settings);
	g_voice_globals.initialized = true;
}

/* The first mask selects direct destinations. The second tells the relay which members should
   receive the entry, possibly including the relay itself. */
struct s_voice_packet_header
{
	word member_mask;
	word unknown02;
};

/* Each entry holds ten bytes of voice. The flag marks radio talk. The member_mask bits track
   which direct destinations still need this entry. */
#pragma pack(push, 2)
struct s_voice_packet
{
	s_voice_packet_header header;
	bool flag;
	byte unknown05;
	word member_mask;
	byte data[10];
};
#pragma pack(pop)

// Adds an entry to a channel. When it would be the 16th, everything that waits in the channel is dropped
// first.
// @retail 0x55b40
void voice_channel_add_packet(s_voice_channel *channel, const s_voice_packet_header *header, const void *data, long size, const bool *flag)
{
	if (channel->active)
	{
		voice_get_current_member();
		if (channel->queued_entry_count + 1 >= 16)
		{
			channel->queued_entry_count = 0;
			channel->member_mask = 0;
			memset(channel->data, 0, sizeof(channel->data));
			memset(channel->member_counts, 0, sizeof(channel->member_counts));
		}
		s_voice_packet *packet = &((s_voice_packet *)channel->data)[channel->queued_entry_count];
		packet->member_mask = header->member_mask;
		for (long i = 0; i < 16; i++)
		{
			if (header->member_mask & (1 << i))
				channel->member_counts[i]++;
		}
		packet->header = *header;
		packet->flag = *flag;
		memcpy(packet->data, data, size);
		channel->member_mask |= header->member_mask;
		channel->queued_entry_count++;
	}
}

// Adds ten bytes of voice to a player's channel. Other sizes are ignored.
// @retail 0x56130
void voice_channels_add_packet(s_voice_channels *channels, long channel_index, const s_voice_packet_header *header, const void *data, long size, const bool *flag)
{
	if (channels->initialized && size == 10)
		voice_channel_add_packet(&channels->channels[channel_index], header, data, 10, flag);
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
		for (long i = 0; i < 16; i++)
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
		if (voice_current_member_is_unknown00())
		{
			result = true;
			goto done;
		}
		dword local_voice_players = voice_get_local_player_mask();
		for (long i = 0; i < 16; i++)
		{
			if ((local_voice_players & (1 << i)) && !voice_player_has_disabled_voice(i) && !voice_player_is_restricted(i))
			{
				dword players = voice_player_values_get(&g_voice_recipient_mask_table, i);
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
	g_voice_globals.mute_masks[player] = *(word *)((byte *)&players[player] + 0x138);
	g_voice_globals.player_voice_flags[player] = *(word *)((byte *)&players[player] + 0x13a);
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
			dword players = voice_player_values_get(&g_voice_recipient_mask_table, player);
			if (players)
			{
				s_voice_route route;
				bool flag;
				route.members = 0;
				route.deferred_members = 0;
				flag = false;
				voice_routing_get_route(&g_voice_routing, players, &route);
				if (route.members)
				{
					long channel = voice_find_player(port);
					if (channel != NONE)
					{
						if (g_voice_routing.settings.initialized && g_voice_routing.settings.radio_recipient_masks[channel])
							flag = true;
						voice_channels_add_packet(&g_voice_channels, channel, (s_voice_packet_header *)&route, data, size, &flag);
					}
				}
			}
		}
	}
}

/* The member list describes the machines in a session. */
struct s_voice_membership
{
	long value4c;
	long value50;
	long member_count;
	s_session_member members[16];
};

// When voice uses the match, returns a mask of match members who also belong to the party.
// @retail 0x53c70
dword voice_get_shared_session_members(void)
{
	dword mask = 0;
	if (voice_available() && g_voice_globals.session_kind == 2)
	{
		c_network_game_session *session;
		c_network_game_session *other;
		other = NULL;
		session = NULL;
		if (network_session_manager_get_match(&session) && network_session_manager_get_party(&other))
		{
			s_voice_membership *membership = NULL;
			if (session->state && session->membership_version != NONE)
				membership = (s_voice_membership *)&session->membership_version;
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
	if (data && *(long *)(data + 0x44) == 7)
		return true;
	return false;
}

// Tells if the game splits its players into sides: a team game or juggernaut.
// @retail 0x53d40
bool voice_game_has_sides(void)
{
	bool flag = false;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		flag = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
	bool other = voice_game_is_juggernaut();
	if (flag || other)
		return true;
	return false;
}

// Checks whether the running simulation has a confirmed record for this player.
// @retail 0x54df0
bool voice_player_is_in_world(long player_index)
{
	bool result = false;
	if (voice_available() && g_current_game_options && g_current_game_options->is_running)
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
		result = g_player_records->data + (datum_index & 0xffff) * 0x21c;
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
				real seconds = (real)elapsed * g_game_time_globals->rate;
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
long voice_player_settings_get_active_value(s_voice_player_settings *settings, long player)
{
	long result = 0;
	if (settings->initialized)
	{
		bool active = false;
		if (voice_available())
			active = g_voice_globals.mode == 1;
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

// States 3 and 8 use active chat only while both the game loop and simulation run.
// State 7 and inactive state 8 use team chat if the variant enables teams. Other passive
// states allow everyone to talk together. Unrecognized states disable chat.
// @retail 0x544e0
void voice_update_mode(void)
{
	long state = 0;
	if (g_session_lifecycle_state.initialized)
		state = g_session_lifecycle_state.state;
	switch (state)
	{
	case 3:
		if (!game_loop_running() || !simulation_is_running())
		{
			g_voice_globals.mode = 2;
			break;
		}
set_active_mode:
		g_voice_globals.mode = 1;
		break;
	case 1:
	case 2:
	case 4:
	case 5:
	case 6:
	case 9:
		g_voice_globals.mode = 2;
		break;
	case 8:
		if (game_loop_running() && simulation_is_running())
		{
			goto set_active_mode;
		}
	case 7:
		{
			byte *data = network_session_interface_get_game_variant();
			if (data && (data[0x48] & 1))
				g_voice_globals.mode = 3;
			else
				g_voice_globals.mode = 2;
		}
		break;
	default:
		g_voice_globals.mode = 0;
		break;
	}
}

// Tells if two players may hear each other outside a game: always, but in team voice only on the same team.
// @retail 0x57b60
long voice_players_share_team(long other, long player)
{
	bool early = !voice_available() || g_voice_globals.mode != 3;
	if (!early)
	{
		s_network_session_player *players = NULL;
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = voice_membership_get_players(membership)->players;
		dword mask = voice_get_player_mask_inlined();
		if ((mask & (1 << other)) && (mask & (1 << player)))
		{
			long other_team = (char)players[other].assigned_properties[0x7c];
			long team = (char)players[player].assigned_properties[0x7c];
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
// Passive chat includes all session players in mode 2 and only other assigned teammates in mode 3.
// @retail 0x56c60
dword voice_player_settings_get_passive_value(s_voice_player_settings *settings, long player)
{
	dword result = 0;
	if (settings->initialized && g_voice_globals.initialized && g_voice_xhv.initialized)
	{
		if (g_voice_globals.mode == 2 || g_voice_globals.mode == 3)
		{
			long mode = g_voice_globals.mode;
			dword mask = 0;
			/* Written this way to match the original's code. */
			_ReadWriteBarrier();
			byte *membership = (byte *)voice_get_membership();
			if (membership)
				mask = voice_membership_get_players(membership)->player_mask;
			if (mode == 3)
			{
				s_network_session_player *players = voice_player_records(voice_get_players());
				if (mask & (1 << player))
				{
					long team = (char)players[player].assigned_properties[0x7c];
					for (long i = 0; i < 16; i++)
					{
						if (i != player && (mask & (1 << i)))
						{
							long other_team = (char)players[i].assigned_properties[0x7c];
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
			long team = (char)players[player].assigned_properties[0x7c];
			long other_team = (char)players[other].assigned_properties[0x7c];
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
			if (*(long *)(datum + 0x2c) != NONE)
				unit = *(long *)(datum + 0x2c);
			else if (*(long *)(datum + 0x30) != NONE)
				unit = *(long *)(datum + 0x30);
			if (unit != NONE)
			{
				unit_get_body_marker_position(unit, &first);
				if (voice_player_is_in_world(other))
				{
					datum = voice_get_world_player(other);
					if (datum && *(long *)(datum + 0x2c) != NONE)
					{
						unit_get_body_marker_position(*(long *)(datum + 0x2c), &second);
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
			long host = voice_get_member_index();
			if (membership && current != NONE && host != NONE)
			{
				if (current == host)
				{
					long best = 0;
					long selected = NONE;
					long count = *(long *)(membership + 8);
					for (long i = 0; i < count; i++)
					{
						byte *member = membership + 0xc + i * 0x10c;
						if (current != i && *(long *)(member + 0x98) != 3 &&
							*(long *)(member + 0x90) >= g_network_configuration.minimum_relay_download &&
							*(long *)(member + 0x94) >= g_network_configuration.minimum_relay_upload &&
							*(dword *)(member + 0x9c) == (1U << count) - 1 && *(long *)(member + 0x94) > best)
						{
							selected = i;
							best = *(long *)(member + 0x94);
						}
					}
					if (selected == NONE && !voice_mode_is_1())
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

// Chooses how a player hears another in a game: 0 not at all, 1 by radio, 2 as fellow dead, 3 from nearby.
// `mode` is 1 when the other one is talking by radio.
// @retail 0x57c20
long voice_player_settings_choose_route(s_voice_player_settings *settings, long player, long other, long mode)
{
	long result = 0;
	s_network_session_player *players = voice_get_players_inlined();
	if (players)
	{
		dword mask = 0;
		if (settings->initialized)
			mask = settings->proximity_masks[player];
		if (!voice_player_is_alive(player) && !voice_player_is_alive(other))
			result = 2;
		else if (voice_player_is_alive(other))
		{
			if (mode == 1)
			{
				if (!voice_game_has_sides())
					{ result = 1; goto done; }
				if (voice_game_is_juggernaut())
				{
					if (!juggernaut_is((short)player) && !juggernaut_is((short)other))
						{ result = 1; goto done; }
				}
				else
				{
					long team = (char)players[player].assigned_properties[0x7c];
					long other_team = (char)players[other].assigned_properties[0x7c];
					if (team != NONE && other_team != NONE && team == other_team)
						{ result = 1; goto done; }
				}
			}
			if (mask & (1 << other))
				result = 3;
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
    if (result == 2 || result == 3)
    {
        dword local_mask = voice_get_local_player_mask();
        for (long local = 0; local < 16; local++)
            if ((local_mask & (1 << local)) && voice_player_is_muted_inlined(local, other))
            {
                result = 0;
                return result;
            }
    }
    return result;
}

// Turns the way a player hears a talker (voice_player_settings_choose_route) into the way it is played: 0
// not at all, 1 on the headset, 2 on the speakers, 3 on the speakers from the talker's position. Mutes, the
// headset and the voice output setting of the controller decide.
// @retail 0x57d60
long voice_route_apply_port_state(long mode, long player, long other)
{
	long result = 0;
	if (voice_player_has_muted(player, other) || voice_player_has_muted(other, player)) goto failed;
	{
		switch (mode)
		{
		case 0: { result = 0; goto done; }
		case 1: result = (voice_read_enabled_mask() & (1 << player)) ? 1 : 2; break;
		case 2: result = 2; break;
		case 3: result = 3; break;
		default: goto done;
		}
		long controller = voice_get_player_controller_index(player);
		if (controller == NONE)
			{ result = 0; goto done; }
		switch (voice_get_port_state(controller))
		{
		case 1: if (result == 3) { __assume(result == 3); } else result = 2; break;
		case 2: { result = 1; goto done; }
		case 3: { result = 0; goto done; }
		}
		result = voice_route_drop_if_muted(other, result);
	}
	goto done;
failed:
	result = 0;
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
		for (long local = 0; local < 16; local++)
		{
			if ((local_mask & (1 << local)) && voice_player_is_in_world(local) && !voice_player_is_alive(local))
			{
				for (long other = 0; other < 16; other++)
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
							long team = (char)players[local].assigned_properties[0x7c];
							long other_team = (char)players[other].assigned_properties[0x7c];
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
	for (long player = 0; player < 16; player++)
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
			pair.dwMixBin = 2;
			pair.lVolume = 0;
			if (g_voice_xhv.initialized)
				g_voice_xhv.engine->SetMixBinMapping(voice_xuid(talker), 4, &bins);
			if (g_voice_xhv.initialized)
				g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), port, (XHV_PLAYBACK_PRIORITY)0);
		}
		else if (g_voice_xhv.initialized)
			g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), port, (XHV_PLAYBACK_PRIORITY)-1);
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

// Finds remote players within the motion sensor range plus 1.5 units of each local player.
// The base range defaults to 8 without HUD settings. The two position calls stay out of line
// to match the original's code.
// @retail 0x57080
void __stdcall voice_player_settings_update_proximity(s_voice_player_values *values)
{
	dword players = 0;
	if (voice_available())
	{
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = voice_membership_get_players(membership)->player_mask;
	}
	dword local = voice_get_local_player_mask();
	memset(values->values, 0, sizeof(values->values));
	for (long i = 0; i < 16; i++)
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
				for (long j = 0; j < 16; j++)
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
							real range = 8.0f;
							if (g_hud_tag_settings)
								range = g_hud_tag_settings->motion_sensor_range;
							if (sqrtf(squared) <= range + 1.5f)
								values->values[i] |= bit;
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
	for (long i = 0; i < 16; i++)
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

// Direct routes favor party members in a match. A reachable relay takes the last slot if needed.
// Restrictions 1 and 2 send everything through that relay. Without one, restriction 2 allows
// at most one direct destination.
// @retail 0x565c0
void __stdcall voice_routing_build_route(s_voice_routing *routing, dword remaining, s_voice_route *output)
{
 output->members = output->deferred_members = 0;
 if (routing->enabled == 0 || !remaining)
  return;
 long capacity = voice_get_mode_value();
 if (capacity <= 0)
  return;
 bool preserve = voice_unknown00_valid();
 long preferred = voice_get_relay_member_index();
 long mode = 0;
 if (g_voice_globals.initialized)
  mode = g_voice_globals.routing_restriction;
 dword eligible = voice_get_current_member_value();
 word selected = output->members;
 bool blocked = false;
 word deferred = output->deferred_members;
 if (!voice_route_take_members(eligible, preferred))
  preserve = false;
 else if (preserve && (mode == 1 || mode == 2))
 {
  blocked = true;
  goto finish;
 }
 if (mode == 2)
  capacity = 1;
 {
  long kind = voice_get_session_kind();
  deferred = (word)(remaining & ~eligible);
  remaining &= eligible;
  if (deferred)
   blocked = true;
  dword allowed = kind == 2 ? voice_get_shared_session_members() : 0;
  if (kind == 2)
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
 char reason[0x80];
 reason[0] = 0;
 dword empty[3];
 memset(empty, 0, sizeof(empty));
 if ((dword)g_voice_globals.previous_player_mask != mask)
 {
  strncpy(reason, "session player mask change", sizeof(reason));
  reason[sizeof(reason) - 1] = 0;
 }
 else
 {
  bool changed = false;
  for (long i = 0; i < 16; i++)
  {
   const long *previous = &g_voice_globals.previous_player_ids[i * 3];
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
 for (long i = 0; i < 16; i++)
 {
  if (mask & (1 << i))
   memcpy(&g_voice_globals.previous_player_ids[i * 3], &players[i], sizeof(empty));
  else
   memcpy(&g_voice_globals.previous_player_ids[i * 3], empty, sizeof(empty));
 }
 voice_channels_reset(&g_voice_channels);
}

struct s_online_mutelist_globals
{
 long startup_task;
 long tasks[4];
 XONLINE_MUTELISTUSER users[4][MAX_MUTELISTUSERS];
 long user_counts[4];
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
  bool disabled = g_voice_globals.port_states[port] == 3;
  bool allowed = true;
  long mode = g_voice_xhv.initialized ? g_voice_xhv.port_modes[port] : 0;
  if (TEST_FIELD_BIT(g_player_slots[port].is_live_user))
   allowed = player_slot_can_use_voice(port);
  talking = voice_port_can_talk(port) && !disabled && allowed;
  if (!disabled && allowed)
  {
   if (!mode)
    voice_set_port_mode(port, 2);
  }
  else if (mode == 2)
   voice_set_port_mode(port, 0);
  if (disabled)
   g_voice_globals.player_voice_flags[player] |= 2;
  else
   g_voice_globals.player_voice_flags[player] &= ~2;
  if (talking)
   g_voice_globals.player_voice_flags[player] |= 1;
  else
   g_voice_globals.player_voice_flags[player] &= ~1;
  if (!allowed)
   g_voice_globals.player_voice_flags[player] |= 4;
  else
   g_voice_globals.player_voice_flags[player] &= ~4;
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
    for (long other = 0; other < 16; other++)
    {
     if ((player_mask & (1 << other)) && !(local_mask & (1 << other)))
     {
      bool muted = false;
      for (long i = 0; i < count; i++)
       if (!memcmp(&users[i], &players[other], 12))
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
  for (long i = 0; i < 16; i++)
  {
   if (players & (1 << i))
   {
    if (local & (1 << i))
    {
     if (voice_has_remote_talker_inlined(i) &&
      g_voice_xhv.initialized && (g_voice_xhv.processing_mode_mask & 4))
      g_voice_xhv.engine->UnregisterRemoteTalker(voice_xuid(i));
     voice_update_local_talker(i);
    }
    else
     voice_update_remote_talker(i);
   }
   else
   {
    if (voice_has_remote_talker_inlined(i) &&
     g_voice_xhv.initialized && (g_voice_xhv.processing_mode_mask & 4))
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
void voice_talker_set_speaker_mix(long talker, long mode, c_voice_observer *observer, long player)
{
	if (mode == 0)
	{
		if (g_voice_xhv.initialized)
			g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), 4, (XHV_PLAYBACK_PRIORITY)-1);
		return;
	}
	if (mode == 2)
	{
		DSMIXBINVOLUMEPAIR pairs[4] = {0};
		DSMIXBINS bins = {0};
		bins.dwMixBinCount = 3;
		bins.lpMixBinVolumePairs = pairs;
		pairs[0].dwMixBin = 0;
		pairs[1].dwMixBin = 1;
		pairs[0].lVolume = 0;
		pairs[1].lVolume = 0;
		pairs[2].dwMixBin = 2;
		pairs[2].lVolume = 0;
		voice_xhv_set_mix_bins(&g_voice_xhv, talker, 4, &bins);
	}
	else if (mode == 3)
	{
		point3f position = {0};
		if (voice_player_is_in_world(talker))
		{
			s_player_datum *world_player = (s_player_datum *)voice_get_world_player(talker);
			if (world_player && world_player->unit_index != NONE)
			{
				unit_get_body_marker_position(world_player->unit_index, &position);
				DSMIXBINS bins = {0};
				DSMIXBINVOLUMEPAIR pairs[4] = {0};
				bins.lpMixBinVolumePairs = pairs;
				voice_observer_compute_mix_bins(player, observer, (long *)&bins.dwMixBinCount, pairs, &position);
				voice_xhv_set_mix_bins(&g_voice_xhv, talker, 4, &bins);
			}
		}
	}
	if (g_voice_xhv.initialized)
		g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), 4, (XHV_PLAYBACK_PRIORITY)0);
}

/* Each choice records a listener's output mode and, for positional sound, the talker's distance. */
struct s_voice_route_choice
{
	long player;
	long mode;
	real distance;
};

// Plays a talker on the headsets and speakers that the routes chosen for the local players ask for. On the
// speakers an even mix wins over a position, and among positions the nearest listener counts.
// @retail 0x57eb0
void voice_talker_apply_routes(s_voice_player_settings *settings, long talker,
	const s_voice_route_choice *choices, long count)
{
	bool radio = false;
	long nearest = NONE;
	dword headset = 0;
	for (long i = 0; i < count; i++)
	{
		const s_voice_route_choice *choice = &choices[i];
		if (choice->mode == 1)
			headset |= 1 << choice->player;
		else
			headset &= ~(1 << choice->player);
		if (choice->mode == 2 || choice->mode == 3)
		{
			settings->speaker_talker_masks[choice->player] |= 1 << talker;
			if (choice->mode == 2)
				radio = true;
			else if (!radio && choice->mode == 3 &&
				(nearest == NONE || choices[nearest].distance > choice->distance))
				nearest = i;
		}
		else
			settings->speaker_talker_masks[choice->player] &= ~(1 << talker);
	}
	voice_talker_set_headset_listeners(settings, headset, talker);
	if (radio)
	{
		DSMIXBINVOLUMEPAIR pairs[4] = {0};
		DSMIXBINS bins = {0};
		bins.dwMixBinCount = 3;
		bins.lpMixBinVolumePairs = pairs;
		pairs[0].dwMixBin = 0;
		pairs[1].dwMixBin = 1;
		pairs[2].dwMixBin = 2;
		pairs[0].lVolume = 0;
		pairs[1].lVolume = 0;
		pairs[2].lVolume = 0;
		if (g_voice_xhv.initialized)
			g_voice_xhv.engine->SetMixBinMapping(voice_xuid(talker), 4, &bins);
		if (g_voice_xhv.initialized)
			g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), 4, (XHV_PLAYBACK_PRIORITY)0);
	}
	else if (nearest != NONE)
		voice_talker_set_speaker_mix(talker, 3, (c_voice_observer *)settings, choices[nearest].player);
	else if (g_voice_xhv.initialized)
		g_voice_xhv.engine->SetPlaybackPriority(voice_xuid(talker), 4, (XHV_PLAYBACK_PRIORITY)-1);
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
	for (long talker = 0; talker < 16; talker++)
	{
		dword bit = 1 << talker;
		if (!(local & bit) && (enabled & bit) && voice_available() &&
			voice_xhv_has_remote_talker(&g_voice_xhv, talker))
		{
			s_voice_route_choice choices[16] = {0};
			long *mode_cursor = &choices[0].mode;
			for (long player = 0; player < 16;)
			{
				long mode = 0;
				if (local & (1 << player))
				{
					mode = voice_players_share_team(player, talker);
					_ReadWriteBarrier();
					mode = voice_route_apply_port_state(mode, player, talker);
					if (mode) settings->routed_talker_mask |= bit;
				}
				mode_cursor[-1] = player;
				mode_cursor[0] = mode;
				mode_cursor += 3;
				player++;
			}
			voice_talker_apply_routes(settings, talker, choices, 16);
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
		active = voice_get_mode() == 1;
	if (active && voice_xhv_has_remote_talker(&g_voice_xhv, talker))
	{
		dword local = voice_get_local_player_mask();
		bool valid = voice_player_is_in_world(talker);
		s_voice_route_choice choices[16] = {0};
		s_voice_route_choice *choice = choices;
		for (long player = 0; player < 16; player++)
		{
			long route = 0;
			if ((local & (1 << player)) && voice_player_is_in_world(player) && valid)
			{
				long requested = voice_player_settings_choose_route(settings, player, talker, mode);
				long result = voice_route_apply_port_state(requested, player, talker);
				if (requested == 1) settings->last_radio_time[talker] = g_game_time_globals->game_time;
				if (result == 3) choice->distance = voice_get_player_distance(player, talker);
				route = result;
				if (route) settings->routed_talker_mask |= 1 << talker;
			}
			choice->player = player;
			choice->mode = route;
			choice++;
		}
		voice_talker_apply_routes(settings, talker, choices, 16);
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
			voice_player_settings_update_proximity((s_voice_player_values *)settings);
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
		if (g_voice_globals.pool_mode == 2)
		{
			voice_update_session_kind();
			voice_update_mode();
			long kind = 0;
			if (voice_available()) kind = g_voice_globals.session_kind;
			if (!kind) g_voice_globals.mode = 0;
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
				if (g_voice_recipient_mask_table.enabled) voice_player_values_update(&g_voice_recipient_mask_table);
			}
		}
	}
}


static inline long voice_packet_clamp_count(byte count, long minimum, long maximum)
{
 if (count < minimum) return minimum;
 if (count > maximum) return maximum;
 return count;
}

// Plays entries addressed to this machine for registered talkers. The relay queues copies for
// the remaining destinations. Returns the bytes consumed or NONE if an entry fails validation.
// @retail 0x55e10
long __stdcall voice_channel_read_entries(s_voice_channel *channel, byte *data, long size, bool relay)
{
	long consumed;
	if (voice_packet_clamp_count(data[1], 1, 16) != data[1])
	{
		consumed = NONE;
	}
	else
	{
		byte *packet = data + 2;
		consumed = 2;
		size -= consumed;
		long packet_size = relay ? 13 : 11;
		for (long i = 0; i < data[1]; i++)
		{
			if (size < packet_size) { consumed = NONE; break; }
			if (relay)
			{
				long member = voice_get_current_member();
				if (member == NONE || packet[0] >= 2) { consumed = NONE; break; }
				word members = *(word *)(packet + 1);
				if (!members) { consumed = NONE; break; }
				if (members & (1 << member))
				{
					if (voice_has_remote_talker(channel->index))
					{
						voice_talker_update_active_routes(&g_voice_routing.settings, channel->index, packet[0]);
						voice_submit_incoming_packet(channel->index, packet + 3, 10);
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
						packet + 3, 10, (const bool *)packet);
				}
			}
			else
			{
				if (packet[0] >= 2) { consumed = NONE; break; }
				if (voice_has_remote_talker_inlined(channel->index))
				{
					voice_talker_update_active_routes(&g_voice_routing.settings, channel->index, packet[0]);
					voice_submit_incoming_packet(channel->index, packet + 1, 10);
				}
			}
			size -= packet_size;
			consumed += packet_size;
			packet += packet_size;
		}
	}
	return consumed;
}

// Only the selected relay accepts packets with destination masks. The reader expects 1 to 15
// channels with 1 to 15 entries each and reads each header before checking the entry sizes.
// @retail 0x564c0
void voice_channels_read_packet(s_voice_channels *channels, byte *data, long size)
{
 if (channels->initialized)
 {
  bool relay = (data[0] & 1) != 0;
  size -= 2;
  if (relay && !voice_current_member_is_unknown00()) return;
  if (voice_packet_clamp_count(data[1], 1, 15) != data[1]) return;
  byte *packet = data + 2;
  for (long i = 0; i < data[1]; i++)
  {
   if (voice_packet_clamp_count(packet[0], 0, 15) != packet[0]) return;
   if (voice_packet_clamp_count(packet[1], 1, 15) == packet[1])
   {
    long consumed = voice_channel_read_entries(&channels->channels[packet[0]], packet, size, relay);
    if (consumed <= 0) return;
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
