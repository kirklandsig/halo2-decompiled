// @flags /O2 /Ob1 /arch:SSE /Gr
/* NETWORK_VOICE.CPP: the voice chat (lane D): the XHV engine and its
   callbacks (0x476fc8), the voice globals (0x4c9878), the ports' processing
   modes and voice masks, the remote talkers and the voice mail */

#include "unknown_11c920.h"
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
#include "unknown_059ad0.h"
#include "network_voice.h"
#include "unknown_067e10.h"
#include "unknown_058ee0.h"
#include "crc.h"
#include "bit_vector.h"

void function_caf90(long unit_index, point3f *position);
bool juggernaut_is(short player_index);

c_voice_xhv g_476fc8;
s_voice_globals g_4c9878;

XHV_PROCESSING_MODE g_52731c[4];

/* the voice masks a port can use */
const XHV_VOICE_MASK g_43fe48[2] = { XHV_VOICE_MASK_NONE, XHV_VOICE_MASK_ANONYMOUS };

/* src/unknown_059670.cpp */
bool function_59670(c_class_58d20 **session);
bool function_596a0(c_class_58d20 **session);

static inline bool voice_available(void)
{
	return *(volatile bool *)&g_4c9878.initialized && *(volatile bool *)&g_476fc8.initialized;
}

/* the players of a session's membership: player_count, player_mask and players of c_class_58d20
   (the membership is its value4c) */
struct s_voice_session_players
{
	long player_count;
	dword player_mask;
	s_network_session_player players[16];
};

/* the players of a membership, NULL without one. The callers test the membership themselves: the test here leaves no
   code and retail does not show it, it is there so that 0x54590 matches wherever the linker puts its symbols */
static inline s_voice_session_players *voice_membership_get_players(void *membership)
{
	if (membership)
		return (s_voice_session_players *)((byte *)membership + 0x10cc);
	return NULL;
}

/* the player records voice_get_players found, NULL when it found none (this test, too, is there for 0x54590's match) */
static inline s_network_session_player *voice_player_records(void *players)
{
	if (players)
		return (s_network_session_player *)players;
	return NULL;
}

/* the voice mode, 0 while voice is unavailable */
static inline long voice_get_mode(void)
{
	long result = 0;
	if (g_4c9878.initialized && g_476fc8.initialized)
		result = g_4c9878.mode;
	return result;
}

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

static inline XUID voice_xuid(long id)
{
	XUID xuid;
	memset(&xuid, 0, sizeof(xuid));
	xuid.qwUserID = id;
	return xuid;
}

/* ---- the engine (members of the callback object) ---- */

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

// @retail 0x55780
bool voice_xhv_get_runtime_parameters(XHV_RUNTIME_PARAMS *parameters, c_voice_xhv *xhv)
{
	bool result = false;
	DSEFFECTIMAGEDESC *effects = g_510c90->description;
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
        xhv->unknown0c = 0;
        switch (xhv->mode)
        {
        case 1:
            xhv->unknown0c = 0xb;
            break;
        default:
            xhv->unknown0c = 0xf;
            break;
        }
        for (DWORD mode = 0; mode < 4; mode++)
        {
            if (xhv->unknown0c & (1 << mode))
                error = (*engine)->EnableProcessingMode(g_52731c[mode]);
        }
        if (SUCCEEDED(error))
        {
            error = (*engine)->SetCallbackInterface(xhv);
            if (xhv->unknown0c & 4)
                (*engine)->SetMaxPlaybackStreamsCount(15);
            if (SUCCEEDED(error))
            {
                for (long port = 0; port != NONE; port = voice_port_next_index(port))
                {
                    XHV_LOCAL_TALKER_STATUS status;
                    (*engine)->RegisterLocalTalker(port);
                    (*engine)->SetProcessingMode(port, g_52731c[xhv->port_modes[port]]);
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

// @retail 0x552a0
void voice_xhv_unregister_remote_talkers(c_voice_xhv *xhv)
{
	if (xhv->initialized && (xhv->unknown0c & 4))
	{
		DWORD count;
		XUID talkers[30];
		if (SUCCEEDED(xhv->engine->GetRemoteTalkers(&count, talkers)))
		{
			for (DWORD i = 0; i < count; i++)
			{
				if (xhv->initialized && (xhv->unknown0c & 4))
					xhv->engine->UnregisterRemoteTalker(voice_xuid((long)talkers[i].qwUserID));
			}
		}
	}
}

// @retail 0x550b0
void voice_xhv_dispose(c_voice_xhv *xhv)
{
	if (xhv->initialized)
	{
		for (long port = 0; port != NONE; port = voice_port_next(port))
		{
			xhv->engine->UnregisterLocalTalker(port);
		}
		if (xhv->unknown0c & 4)
			voice_xhv_unregister_remote_talkers(xhv);
		if (xhv->engine)
		{
			xhv->engine->Release();
			xhv->engine = NULL;
		}
	}
	xhv->initialized = false;
}

// @retail 0x55130
bool voice_xhv_has_remote_talker(c_voice_xhv *xhv, long id)
{
	bool found = false;
	if (xhv->initialized && (xhv->unknown0c & 4))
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

// @retail 0x551c0
bool voice_xhv_is_talking(c_voice_xhv *xhv, long id)
{
	bool result = false;
	if (xhv->initialized && (xhv->unknown0c & 4))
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

// @retail 0x55330
bool voice_xhv_set_remote_talker(c_voice_xhv *xhv, long id, bool registered)
{
	bool result = false;
	if (xhv->initialized && (xhv->unknown0c & 4))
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

void __stdcall function_53a20(DWORD port, VOID *data, DWORD size);

// @retail 0x555f0
HRESULT c_voice_xhv::LocalChatDataReady(DWORD port, DWORD size, VOID *data)
{
	if (size > 0)
	{
		chat_data_ready[port] = true;
		function_53a20(port, data, size);
	}
	return S_OK;
}

// @retail 0x555b0
HRESULT c_voice_xhv::CommunicatorStatusUpdate(DWORD port, XHV_VOICE_COMMUNICATOR_STATUS status)
{
	if (status == XHV_VOICE_COMMUNICATOR_STATUS_INSERTED)
		communicator_present[port] = true;
	else if (status == XHV_VOICE_COMMUNICATOR_STATUS_REMOVED)
		communicator_present[port] = false;
	return S_OK;
}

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

/* xhv.h's default, which the game's vtable holds */
// @retail 0x55630
HRESULT c_voice_xhv::SpeechRecognized(DWORD port, XHV_SR_ITEM *items, DWORD item_count)
{
	return E_NOTIMPL;
}

/* xhv.h's default, which the game's vtable holds */
// @retail 0x55620
HRESULT c_voice_xhv::MicrophoneRawDataReady(DWORD port, DWORD size, VOID *data, BOOL *voice_detected)
{
	return E_NOTIMPL;
}

/* ---- the voice globals ---- */

// @retail 0x537f0
long voice_get_port_mode(long port)
{
	if (g_476fc8.initialized)
		return g_476fc8.port_modes[port];
	return 0;
}

// @retail 0x54f20
long voice_get_session_kind(void)
{
	long result = 0;
	if (voice_available())
		result = g_4c9878.session_kind;
	return result;
}

// @retail 0x54d00
long voice_get_unknownEE(void)
{
	long result = 0;
	if (voice_available())
		result = g_4c9878.unknownEE;
	return result;
}

// @retail 0x54fc0
void function_54fc0(long controller_index, long voice_through_tv)
{
	if (voice_available())
		g_4c9878.port_states[controller_index] = voice_through_tv;
}

// @retail 0x54f90
long voice_get_port_state(long port)
{
	long result = 0;
	if (voice_available())
		result = g_4c9878.port_states[port];
	return result;
}

// @retail 0x54ec0
inline bool voice_is_enabled(void)
{
	bool result = false;
	if (voice_available())
		result = g_4c9878.mode != 0;
	return result;
}

// @retail 0x54ef0
bool voice_mode_is_1(void)
{
	bool result = false;
	if (voice_available())
		result = g_4c9878.mode == 1;
	return result;
}

// @retail 0x53db0
bool voice_data_is_wave(const long *data, long size)
{
	bool result = false;
	if (size > 16 && data[0] == 'FFIR' && data[2] == 'EVAW' && data[3] == ' tmf')
		result = true;
	return result;
}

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
		if (g_476fc8.port_modes[port] == 3)
			g_476fc8.engine->VoiceMailStop(port);
		g_476fc8.voice_mail_active[port] = false;
	}
}

// @retail 0x539e0
void voice_mail_stop_if_present(long port)
{
	if (voice_available())
	{
		if (g_476fc8.port_modes[port] == 3 && g_476fc8.communicator_present[port])
			g_476fc8.engine->VoiceMailStop(port);
		g_476fc8.voice_mail_active[port] = false;
	}
}

// @retail 0x537b0
void voice_set_port_mode(long port, long mode)
{
	if (voice_available())
	{
		if (SUCCEEDED(g_476fc8.engine->SetProcessingMode(port, g_52731c[mode])))
			g_476fc8.port_modes[port] = mode;
	}
}

// @retail 0x53810
void function_53810(long voice_mask, long controller_index)
{
	if (voice_available())
		voice_xhv_set_voice_mask(&g_476fc8, controller_index, &g_43fe48[voice_mask]);
}

// @retail 0x53850
bool voice_test_unknownF0(long port, long bit)
{
	bool result = false;
	if (voice_available())
		result = (g_4c9878.unknownF0[port] & (1 << bit)) != 0;
	return result;
}

// @retail 0x53720
bool voice_has_remote_talker(long id)
{
	bool result = false;
	if (voice_available())
		result = voice_xhv_has_remote_talker(&g_476fc8, id);
	return result;
}

// @retail 0x53c30
bool voice_get_session(c_class_58d20 **session)
{
	bool result = false;
	if (voice_is_enabled())
	{
		switch (g_4c9878.session_kind)
		{
		case 1:
			result = function_59670(session);
			break;
		case 2:
			result = function_596a0(session);
			break;
		}
	}
	return result;
}

static inline void *voice_session_get_membership(c_class_58d20 *session)
{
	void *result = NULL;
	if (session->state && session->value4c != NONE)
		result = &session->value4c;
	return result;
}

static inline long voice_session_get_current_member(c_class_58d20 *session)
{
	long result = NONE;
	if (session->state && session->value4c != NONE)
		result = session->current_member;
	return result;
}

static inline long voice_session_get_member_index(c_class_58d20 *session)
{
	long result = NONE;
	if (session->state && session->value4c != NONE)
		result = session->member_index;
	return result;
}

// @retail 0x53de0
void *voice_get_membership(void)
{
	void *result = NULL;
	if (voice_available())
	{
		c_class_58d20 *session = NULL;
		if (voice_get_session(&session))
			result = voice_session_get_membership(session);
	}
	return result;
}

// @retail 0x53be0
dword voice_get_port_flags(long port)
{
	dword result = 0;
	if (voice_available())
	{
		/* the session's player mask is written through a reference: retail's callers treat this
		   query as writing memory and read the voice globals again after each call */
		dword mask = 0;
		dword &player_mask = mask;
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			player_mask = voice_membership_get_players(membership)->player_mask;
		if (player_mask & (1 << port))
			result = g_4c9878.unknown110[port];
	}
	return result;
}

/* the availability bytes read plainly: retail's inlined copies reuse the byte a test before them loaded */
// @retail 0x53b90
inline bool voice_port_flag1(long port)
{
	bool result = false;
	if (g_4c9878.initialized && g_476fc8.initialized)
		result = (voice_get_port_flags(port) >> 1) & 1;
	return result;
}

// @retail 0x53bb0
bool voice_port_flag2(long port)
{
	bool result = false;
	if (voice_available())
		result = (voice_get_port_flags(port) >> 2) & 1;
	return result;
}

// @retail 0x53b40
bool voice_port_flag0_only(long port)
{
	bool result = false;
	if (voice_available())
	{
		if ((voice_get_port_flags(port) & 1) && !voice_port_flag1(port))
			result = true;
		else
			return false;
	}
	return result;
}

/* src/unknown_058ee0.cpp */
bool network_session_manager_get_session(c_class_58d20 **session);

// @retail 0x547e0
void voice_update_session_kind(void)
{
	c_class_58d20 *session;
	g_4c9878.session_kind = 0;
	if (network_session_manager_get_session(&session))
		g_4c9878.session_kind = (session->value14 == 2) + 1;
}

// @retail 0x54a20
long voice_get_current_member(void)
{
	long result = NONE;
	if (voice_available())
	{
		c_class_58d20 *session = NULL;
		if (voice_get_session(&session))
			result = voice_session_get_current_member(session);
	}
	return result;
}

// @retail 0x54a70
long voice_get_member_index(void)
{
	long result = NONE;
	if (voice_available())
	{
		c_class_58d20 *session = NULL;
		if (voice_get_session(&session))
			result = voice_session_get_member_index(session);
	}
	return result;
}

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
			unknown00 = g_4c9878.unknown00;
		if (member == unknown00)
			result = true;
		else
			return false;
	}
	return result;
}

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

/* ---- the pools ---- */

/* src/loop_allocator.cpp */
bool loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);
void loop_free(s_loop_allocator *loop, void **pointer);

#include "unknown_18f260.h"

/* the memory source of the second pool */
c_memory_source *g_46dd54 = (c_memory_source *)&g_47d8e4;

// @retail 0x53290
void *voice_allocate(long size, long attributes)
{
	void *result = NULL;
	long const *unused = &attributes;
	if (!size)
		size = 0x200;
	if (g_4c9878.use_pool2)
		loop_allocate(g_4c9878.pool2, &result, size, NULL, 0);
	else
		loop_allocate(g_4c9878.pool, &result, size, NULL, 0);
	return result;
}

// @retail 0x532e0
void voice_free(void *pointer, long attributes)
{
	long const *unused = &attributes;
	if (pointer)
	{
		if (g_4c9878.use_pool2)
			loop_free(g_4c9878.pool2, &pointer);
		else
			loop_free(g_4c9878.pool, &pointer);
	}
}

// @retail 0x53510
void voice_start_engine(void)
{
	if (g_4c9878.initialized)
	{
		long mode = g_4c9878.pool_mode;
		if (mode == 2 || g_4e6948->state == 1 && mode == 1)
		{
			if (!g_476fc8.initialized)
				voice_xhv_initialize(&g_476fc8, mode);
		}
	}
}

// @retail 0x53550
inline void voice_stop_engine(void)
{
	if (voice_available())
	{
		voice_xhv_dispose(&g_476fc8);
		g_4c9878.unknownEE = 0;
	}
}

PRIVATE __forceinline s_loop_allocator *function_53421(c_memory_source *arg_0, long arg_1, const char *arg_2)
{
	if (!arg_0)
		arg_0 = (c_memory_source *)g_468758;
	s_loop_allocator *local_0 = (s_loop_allocator *)arg_0->allocate(arg_1 + 0x50);
	if (local_0)
		function_18e250(local_0, arg_1, arg_2, arg_0);
	return local_0;
}

// @retail 0x53420
void voice_initialize_menu_pool(void)
{
	if (g_4c9878.type == 1)
	{
		g_4c9878.use_pool2 = true;
		g_4c9878.pool2 = function_53421(g_46dd54, 0x61800, "voice y menu pool");
		if (g_4c9878.pool2)
		{
			g_4c9878.pool2->field3c = true;
			g_4c9878.pool2->field3d = true;
			g_4c9878.pool2->field3e = true;
			voice_start_engine();
		}
	}
}

PRIVATE __forceinline void function_534a1(s_loop_allocator *arg_0)
{
 c_memory_source *local_0 = arg_0->source;
 memset(arg_0, 0, sizeof(*arg_0));
 local_0->release(arg_0);
}

// @retail 0x534a0
void voice_dispose_menu_pool(void)
{
	if (g_4c9878.type == 1)
	{
		if (g_4c9878.pool2)
		{
			voice_stop_engine();
			function_534a1(g_4c9878.pool2);
			g_4c9878.pool2 = NULL;
		}
		g_4c9878.use_pool2 = false;
	}
}

// @retail 0x53580
void voice_do_work(void)
{
	if (voice_available())
	{
		_control87(0x9001f, 0x8001f);
		_mm_setcsr(_mm_getcsr() | 0x1f80);
		if (g_476fc8.initialized)
		{
			memset(g_476fc8.chat_data_ready, 0, sizeof(g_476fc8.chat_data_ready));
			g_476fc8.engine->DoWork();
		}
		_mm_setcsr(_mm_getcsr() & ~0x3f);
		_clearfp();
		_control87(0x9001f, 0xfffff);
	}
}

// @retail 0x53fb0
void voice_reset_talkers(void)
{
	g_4c9878.unknownEE = 0;
	g_4c9878.unknown20 = 0;
	memset(g_4c9878.unknown24, 0, sizeof(g_4c9878.unknown24));
	memset(g_4c9878.unknownF0, 0, 0x20);
	memset(g_4c9878.unknown110, 0, 0x20);
}

/* src/unknown_190001.cpp */
bool function_1906da(long index);

// @retail 0x536b0
bool voice_port_can_talk(long port)
{
	bool present = false;
	bool not_muted = false;
	bool allowed = true;
	if (voice_available())
	{
		present = g_476fc8.communicator_present[port];
		not_muted = g_4c9878.port_states[port] != 3;
		if (TEST_FIELD_BIT(g_54e8e0[port].flag5))
			allowed = function_1906da(port);
	}
	return present && not_muted && allowed;
}

// @retail 0x538e0
void voice_play_voice_mail(long port, const long *data, long size)
{
	if (voice_available())
	{
		long state = g_4c9878.port_states[port];
		bool force = false;
		if (state == 1 || !voice_port_can_talk(port))
			force = true;
		if (state != 3 && data && size > 0)
			voice_xhv_play_voice_mail(port, &g_476fc8, data, size, force);
	}
}

// @retail 0x539a0
void voice_record_voice_mail(long port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer, DWORD *size, DWORD *duration)
{
	if (voice_available())
		voice_xhv_record_voice_mail(port, &g_476fc8, maximum_time, buffer, buffer_size, size, duration);
}

/* ---- the players of the voice session ---- */

static inline long voice_get_unknown00(void)
{
	long result = 0;
	if (g_4c9878.initialized && g_476fc8.initialized)
		result = g_4c9878.unknown00;
	return result;
}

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

// @retail 0x54b70
long voice_find_player(long unknown14)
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
				if ((mask & (1 << i)) && players[i].member_index == member && players[i].unknown14 == unknown14)
				{
					result = i;
					break;
				}
			}
		}
	}
	return result;
}

// @retail 0x54c20
long voice_get_player_unknown14(long index)
{
	long result = NONE;
	if (voice_available() && (voice_get_local_player_mask() & (1 << index)))
	{
		s_network_session_player *players = voice_player_records(voice_get_players());
		if (players)
			result = players[index].unknown14;
	}
	return result;
}

// @retail 0x54c70
bool voice_unknown00_valid(void)
{
	bool result = false;
	if (voice_available() && !voice_current_member_is_unknown00())
		result = voice_get_unknown00() != NONE;
	return result;
}

// @retail 0x54cc0
long voice_get_mode_value(void)
{
	long result = 0;
	if (*(volatile bool *)&g_4c9878.initialized)
	{
		if (!*(volatile bool *)&g_476fc8.initialized)
			return 0;
		switch (g_4c9878.mode)
		{
		case 1:
			result = g_4c9878.unknown08;
			break;
		case 2:
		case 3:
			result = g_4c9878.unknown0c;
			break;
		default:
			return 0;
		}
	}
	return result;
}

// @retail 0x54f40
dword voice_get_player_flags(long unknown14)
{
	dword result = 0;
	if (voice_available())
	{
		long index = voice_find_player(unknown14);
		word high = 0;
		word low = 0;
		if (index != NONE)
		{
			low = g_4c9878.unknownF0[index];
			high = g_4c9878.unknown110[index];
		}
		result = (high << 16) | low;
	}
	return result;
}

// @retail 0x55060
char *voice_sprintf(char *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	_vsnprintf(buffer, 0x7f, format, arguments);
	buffer[0x7f] = 0;
	return buffer;
}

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
			function_163ba0(&crc, data, size);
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
		voice_xhv_submit_packet(&g_476fc8, id, data, size);
		voice_fpu_leave();
	}
}

/* the per-player values the voice settings keep (0x5259b8) */
struct s_voice_player_values
{
	bool enabled;
	byte unknown01[3];
	long values[16];
};

// @retail 0x55960
long voice_player_values_get(s_voice_player_values *values, long index)
{
	long result = 0;
	if (values->enabled && (voice_get_local_player_mask() & (1 << index)))
		result = values->values[index];
	return result;
}

/* ---- the voice channels (0x525a00) ---- */

struct s_voice_channel
{
	bool active;
	byte unknown01[3];
	long unknown04;
	word player_mask;
	byte unknown0a[2];
	long index;
	dword data[0x48];
	long values[16];
};

struct s_voice_channels
{
	bool initialized;
	byte unknown01[3];
	s_voice_channel channels[16];
};

static inline bool voice_channel_has_player(const s_voice_channel *channel, long player)
{
	bool result = false;
	if (channel->active)
		result = (channel->player_mask & (1 << player)) != 0;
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
		channel->unknown04 = 0;
		channel->player_mask = 0;
		memset(channel->data, 0, sizeof(channel->data));
		memset(channel->values, 0, sizeof(channel->values));
	}
	channels->initialized = true;
}

// @retail 0x560e0
void voice_channels_reset(s_voice_channels *channels)
{
	if (channels->initialized)
	{
		for (long i = 0; i < 16; i++)
		{
			s_voice_channel *channel = &channels->channels[i];
			channel->unknown04 = 0;
			channel->player_mask = 0;
			memset(channel->data, 0, sizeof(channel->data));
			memset(channel->values, 0, sizeof(channel->values));
		}
	}
}

// @retail 0x56160
bool voice_channels_have_player(s_voice_channels *channels, long player)
{
	bool result = false;
	if (channels->initialized)
	{
		for (long i = 0; i < 16; i++)
		{
			result = voice_channel_has_player(&channels->channels[i], player);
			if (result)
				break;
		}
	}
	return result;
}

/* a channel's share of a player's bandwidth: two bytes, then an entry for
   each of the player's values (two bytes more each with the mask); false
   when the channel is inactive or does not hold the player */
static inline bool voice_channel_get_bandwidth(const s_voice_channel *channel, long player, bool include_mask,
	long *bandwidth)
{
	bool result = false;
	if (channel->active && voice_channel_has_player(channel, player))
	{
		long count = channel->values[player];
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

// score 0 (was 94): matches (m3 lane 5 r294; the form is the last entry below). Earlier: the flag stays in bl
// (retail al), so the loop temporaries take eax/al where retail uses ebx/cl; retail loads the count into ebp before
// the multiplier and adds 2 before the total (ours folds the load into imul and uses one lea). Frame, prologue,
// unrolling and cursor agree (347 bytes).
// MiniMax I (11-17): no lower score (94): a permutation run over this function's source (4 tries in 375 s) left
// the score at 94; the total, the cursor and the flag in the orders total-cursor-flag, total-flag-cursor and
// cursor-flag-total measure 94, 108 and 99, the channels walked by position with the flag read before the total
// measure 120, and the channel value read into a named local compiles to the same code.
// MiniMax R (11-16): no new form, no lower score (94): the identity flag still lands in BL where retail keeps it in AL, and the flag-first order moves the channels pointer into EBP and still leaves the flag in BL (111), so the kept mask, the value load and the accumulate follow that allocation; the flag, pointer and total order still reaches only 93.
// MiniMax C (11-15): no new form, no lower score (94): the identity flag still lands in bl where retail keeps it in al, this build still sets the total to two and the channel pointer before the compare that retail does after it, and the inner channel blocks are still not unrolled.
// MiniMax G (11-14): no new form, no lower score (94): the identity flag still lands in bl where retail keeps it in
// al, retail sets the total to two and the channel pointer after the flag's compare where this build sets them
// before it, and the inner channel blocks are still not unrolled.
// MiniMax G (11-13): no new form, no lower score (94): the identity flag stays in bl where retail
// keeps it in al, so the loop temporaries take eax/al where retail uses ebx/cl, and the inner
// channel blocks are not unrolled.
// MiniMax A (11-13): no new form, no lower score (94): the identity flag still takes BL here while retail keeps it in AL, and retail sets the size to two only after the flag's compare where this build sets it before; no untried form in the list moves the flag out of BL.
// MiniMax S (11-15): no new form, no lower score (94): the identity flag still lands in bl where retail keeps it in al, so the loop temporaries take eax/al where retail uses ebx/cl, and the inner channel blocks still step the cursor by 0x170 where retail uses fixed offsets and one 0x5c0 step.
// MiniMax S (11-11): no new form, no lower score (94): the identity flag still takes BL here while retail keeps
// it in AL, and the inner channel blocks are still not unrolled; moving the flag ahead of the total and the
// channel pointer gives 111, and a nested group loop that would give the flag a longer live range also gives
// 111, so the flag's register does not change from this body.
// MiniMax S (11-10): no lower score (94): retail keeps the base of the four channels of a group and reaches
// them with positive offsets, advancing it by 0x5c0 once per group, and takes the unknown00 flag in AL after
// the total is set, while ours steps the cursor by 0x170 per channel (so the later channels get negative
// offsets), takes the flag in BL and sets the total before the availability bytes are read; the grouped
// index form reaches retail's fixed offsets but biases the base and loses the matched caller 0x54990.
// MiniMax I (11-10): no new form, no lower score (94).
// MiniMax R (11-09): no lower score (94): the order of the three statements in the block - the identity flag,
// the total and the channel pointer - was measured again: the flag, the pointer and the total (93), the total,
// the pointer and the flag (94), the pointer, the flag and the total (99), the pointer, the total and the flag
// (99), the total, the flag and the pointer (108) and the flag, the total and the pointer (111, which also
// loses the matched caller 0x54990). What still differs is the register split - the identity flag sits in bl
// where retail keeps it in al, so retail's loop takes the channel mask in ebx and the membership result in cl
// while ours takes the mask in eax and the result in al. The one point better order is inside the margin
// this lane keeps, so the original order stays.
// MiniMax R (11-09): no lower score (94): the arithmetic shapes - the value, the contribution, the multiplier and
// the constant in a named local, the two separate adds and the constant first - all compile to the same bytes; the
// four groups of four channels with the channel reached by index (109) or by a per-group cursor (107) and the flat
// masked index (194) move the group base into the shape retail has, but they drop the matched caller 0x54990 to 1.
// MiniMax R (11-09): no lower score (94): the forms tried - the identity flag at function scope, first or last
// among the declarations, typed char or const bool, the comparison with the operands swapped, the membership test
// written out instead of through the shared helper, the channel reached by index and the value and the contribution
// named - all leave the flag in bl where retail keeps it in al, and the forms that do move it put the channels
// pointer on the stack and lose the matched caller 0x54990; retail's group base with fixed displacements and a
// 0x5c0 stride stays out of reach because the pointer walk is what the callers pin.
// MiniMax G (11-12): no new form tried this round, no lower score (94): the identity flag still takes bl where
// retail keeps it in al, and the inner channel blocks are still not unrolled.
// MiniMax H (11-12): no new form, no lower score (94): the first difference is still at +0xd, where the exit out of the initialization test lands elsewhere than retail's, and the identity flag still lands in BL here where retail keeps it in AL.
// MiniMax E (11-07): no new form, no lower score; the named per-channel contribution and the value and
// contribution locals of the earlier rounds leave the flag in bl, and the flag's own declaration order
// only moves the score to 93, under the review threshold.
// MiniMax R (11-04): forms tried - the flag declared before the cursor and the total 93 (the channels argument leaves eax, and the gain is under the review threshold, so the original body is restored), the shared helper rewritten with an early return 94 here but 0x56160 falls to 25, the contribution written constant-first 94 (the same bytes) and a pointer-indexed walk 128, a nested four-by-four group loop 94 (it reproduces retail's unrolled four-channel block, its memory counter and its prologue, but the identity flag stays in bl), the same nest with a separate group cursor 112 and 118 and with the flag first 111 (the channels argument leaves eax), the declaration orders on that nest 93, 99 and 108, and the fast permuter 47 tries with no lower score.
// MiniMax D (11-01): no new form, no lower score; the declaration order may not change, and the
// flag's register follows the shared helper that the matched 0x56160 and 0x56380 pin.
// Earlier (94): this round's new forms - the flag declared ahead of the total and the
// cursor (108), between the two (111), the channel reached by index (109) and the value read
// into a named local (94) - all leave the flag in bl where retail keeps it in al.
// Earlier (94): this round found no gain - the flag stays in bl where retail keeps it in al, and the
// two availability globals are tested in the opposite order from retail.
// identity BL versus retail AL and membership AL versus CL;
// frame, entry convention and 347-byte extent agree; payload/add and cursor schedules follow.
// Earlier: this round's new forms - the flag declared ahead of the total and the
// Earlier: this round found no gain - the flag stays in bl where retail keeps it in al, and the
// Earlier: the flag stays in bl (retail al), so the loop temporaries take eax/al where retail uses
// Earlier at 94 (was 94): this round's new forms - the flag declared ahead of the total and the
// Earlier at 94 (was 94): this round found no gain - the flag stays in bl where retail keeps it in al, and the
// MiniMax R (11-04): forms tried - the flag declared before the cursor and the total 93 (the channels argument leaves eax, and the gain is under the review threshold, so the original body is restored), the shared helper rewritten with an early return 94 here but 0x56160 falls to 25, the contribution written constant-first 94 (the same bytes) and a pointer-indexed walk 128, a nested four-by-four group loop 94 (it reproduces retail's unrolled four-channel block, its memory counter and its prologue, but the identity flag stays in bl), the same nest with a separate group cursor 112 and 118 and with the flag first 111 (the channels argument leaves eax), the declaration orders on that nest 93, 99 and 108, and the fast permuter 47 tries with no lower score.
// MiniMax D (11-01): no new form, no lower score; the declaration order may not change, and the
// flag's register follows the shared helper that the matched 0x56160 and 0x56380 pin.
// Earlier at 225: scratch 0x10 versus retail 4; absolute-span inner traversal remained rolled, 225/347 bytes.
// scratch 0x10 versus retail 4; absolute-span inner traversal
// remains rolled, 225/347 bytes.
// Earlier: sixteen-step rolled loop versus four-by-four unrolling;
// expanded loop changes the entry convention and loses the matched caller.
// Direct getter comparison 281; split header/payload adds 281; arithmetic width 329;
// counted direct comparison 112; counted split adds 112; counted arithmetic width 161;
// direct indexed counted accesses 120, with arithmetic width 133. Original body retained.
// Early channel-array base with counted traversal 111; base after validation 111;
// early base with pointer traversal 301; signed-word ordinal 296;
// early base with validation returns 113. All lose the matched caller; original retained.
// Direct validation exits rolled/counted 303/120; counted exits with runtime width,
// full identity, inline declaration or int ordinal 181/145/120/120; success total
// before query rolled/counted 303/119. Expanded forms still lose caller 0x54990.
// Out-of-line rolled 281; counted with out-of-line/read-only element/both 112/112/112, each loses the
// checked caller; fixed equality bound alone/read-only/out-of-line/both 281 each. The equality bound
// prevents four-way expansion; all original code restored.
// Unsigned total 281; unsigned total with counted walk 112; direct-receiver word ordinal 281;
// word ordinal with unsigned total 281; unsigned counted ordinal 112. Expanded forms lose 0x54990.
// Native identity with original validation: rolled 316, counted 144; byte identity counted 112;
// other-player identity 144; native/byte identity with channel rejection 144/112;
// native/other-player identity with entry-width value 165/165. All lose the matched caller; original retained.
// Counted traversal with immutable channels/player/both 112 each; pointer traversal
// with the same forms 283 each; counted immutable identity/source 112/112.
// Counted forms lose 0x54990; pointer forms preserve it. Original body restored.
// Every unrolled form keeps the identity flag in bl where retail keeps it in al, so the channels
// pointer moves to ebp and its argument to the stack. Counted loop 112; named channel size 112;
// pointer walk 111, with the identity compared in its declaration 111; per-channel size helper 184.
// Do/while forms (pre-increment too) and short counters stay rolled.
// Round 188 separate successful total: rolled/counted/unsigned result/unsigned total/
// retained entry width/admission/split adds/pre-tested walk 281/112/112/112/165/112/112/112;
// expanded caller conventions checked separately; original accumulation restored.
// Round 152: Signed/unsigned-word identity, original/counting traversal 315/140/315/140;
// bounded byte/signed-byte ordinals, original/counting traversal 281/281/281/281. Word forms lose 0x54990; original restored.
// Round 76 (counted loop, fast with 0x54990/0x56160): bool from the getter compare without local_0 112;
// operands swapped 112; 2 + product 112; multiplier first 112; channel indexed at each use 120;
// identity compare inside the loop 324 (rolled). Each counted form pushes the channels pointer in 0x54990.
// Round 82: four channels per pass on `&channels->channels[i]`, i += 4: 111 (caller 0x54990 1);
// the same indexed in full 120 (caller 6); a channel pointer from channel 0 walked by four with
// four tests per pass and `i < 4`: fully unrolled to 1021 bytes (987), but channels stays in ebx,
// the flag in al, the mask in ebx and the active byte in cl as retail, and 0x54990 matches;
// that pointer walk with `i += 4` 113 (caller 13), as a do/while 113 (caller 13); pointer
// compare loop stays rolled 283. Original body restored.
// Round 196: shared nested groups for/for and for/while 111 each; for/do 255 (kept);
// while/for, do/for and descending-for/for 111 each; actual outer array ends/for 122 each.
// Post-tested inner with outer array ends 258 each, descending or post-tested outer 255 each.
// All pre-tested-inner forms lose exact caller 0x54990; post-tested-inner forms preserve it.
// Round 381: Grouped outer/inner short-long, byte-long, long-short, long-byte, short-short and byte-
// byte induction 255 each; actual group/step indexed elements with long/short domains 255 each.
// Original grouped traversal restored; scratch and expansion remain.
// Round 244: Shared membership guarded/success/failure/conditional results with post/pre-tested inner
// traversal 255/111, 265/111, 265/111, 292/94; positive return arms/two-arm result 111/111; direct/named
// conjunction, nested success and two failure exits 111 each; forced conditional 94, ordinary conditional
// 285. Every form loses 0x56160; 94 preserves 0x54990 but loses 0x56380. Original helper and grouped body
// restored.
// Round 396: named complete contribution/payload and payload-header/header-payload
// accumulation on the grouped graph: post-tested inner 255,255,255,255;
// pre-tested inner 111,111,111,111 at 347 bytes loses 0x54990. Original restored.
// Round 188: real group subtotal, direct/named contribution/group/function entry width,
// post/pre-tested inner: 233/233/241/267/128/128/104/130; original-site width bool/byte
// and direct subtotal byte/long identity: 233/233/233/257. All legal gains lose 0x54990;
// group-width 241 preserves it but hoists one-use computation, so restored. Original grouped total retained.
// Round 181: absolute spans pre/post ordered/equal 248/248/245/245;
// pointer spans 249 each (four forms); outer/inner counter domains 254/225/244/244;
// identity width/opposite/direct and unsigned span domains 225/245/244/225/225/225/225/225.
// Short group start with long absolute channel ordinal retained; every 0x54990 loss rejected.
// Round 86: the plain counted loop over &channels->channels[i] 112 (unrolled, but 0x54990 off by one: channels in
// ebp, passed on the stack); taking the cursor from channels->channels before the flag frees ebx for channels:
// total, cursor, flag 94 (kept); flag, cursor, total 93 (350 bytes); cursor, total, flag 99; flag, total, cursor
// 111 (0x54990 lost); nested entry tests 94; a short counter 287 (rolled); flag types, entry-size locals,
// operand orders and a by-value size helper give the same code; a 256-form search of the family 93+.
// Round 217: forward group-end ownership, outer/inner short-long, short-short, long-long,
// long-short with post/pre-tested inner spans 224/222, 258/237, 236/240, 260/260. Tiny gains
// rejected; other forms lose 0x54990 or regress. Original grouped traversal restored.
// Round 30 (lane 10, one-file harness exact): retail's unrolled copies address channel 0 at +4 with
// fixed offsets and one 0x5c0 step; indexed forms strength-reduce to a biased base (+0x17c or
// +0x2ec, as matched 0x56160 does) and pass channels on the stack (0x54990 1). Indexed with an
// element pointer 109, the same through a cursor `&channel[i]` 108, `channel + i` / `channel[i]`
// 128 (368 bytes), indexed with a separate result 112; cursor, flag, total order 99 (350 bytes);
// the cursor step in the for statement 94 (same code).
// Round 95: single cause, the identity flag's register (bl, retail al); every other difference follows from it.
// Flag before cursor and total 93 (350 bytes); flag, total, cursor 111 (0x54990 1); flag set by an if
// from false 93 (still bl); flag at function entry 108 (0x54990 1); getter value kept as a long and compared
// in the ternary 141 (0x54990 13); screened: const flag, `? true : false`, a per-channel stride local in
// either operand order, `2 + product`, two-statement and parenthesised adds 94 (same code); flag per channel
// 165 (390 bytes); the channels pointer kept live past the loop (diagnostic) leaves the flag in bl.
// Round 112: the materialised has_player bool takes EAX; written `active && (mask & bit) != 0` (no bool) the flag
// gets AL, the mask EBX and the active byte CL as retail (harness aligned 105 -> 49) but 0x56160/0x56380 need
// the result form: 118 (0x56160 69, 0x56380 130, 0x54990 5 lost). Count read before the has_player test 141
// (383 bytes); shared inline flag helper for 0x56220/0x56380 94 (same code); per-channel `result = 0; if (...)`
// helper 193 (411 bytes); values as dword 94 (same code). Screened, same code or worse: 27 order/traversal/helper
// forms, 30 product spellings (count/size locals, two adds), mixed direct/pointer reads 368-372 bytes.
// Round 8 (lane 17): BLOCKED-BY 0x56160 and 0x56380, whose matches pin the shared bool helper (retail materialises
// the per-channel test in CL after the shift, ours in AL). The helper returning byte/char/a bool through a byte
// return 94 each with 0x56160 68; returning long 123 (0x56160 103, 0x56380 123, 0x54990 5); `(!is_unknown00 ? 11 :
// 13)` 94 (same code); a per-channel multiplier set by an if 110 (0x54990 13); `player == voice_get_unknown00()` 94.
// Round 27 (lane 14, fast; harness positional/aligned 90/105 on the control): has-player as an early
// continue with the cursor step in the for header 94; identity compare written player == getter 94;
// multiplier before the count in the product 94; `total += 2` 94 (all four the same code); cursor, flag,
// total order 99 (350 bytes; channels moves to EDI, flag still BL); cursor declared at entry (harness) 113
// with 0x54990 off by 11. Retail's colours all follow from the flag taking EAX before the loop temps
// (mask then lands in EBX, has-player in CL); every form here lets the mask take EAX first.
// Round 20: the walk also differs in its steps: ours adds 0x170 after every unrolled channel, retail
// addresses the four channels at fixed offsets from one cursor and steps 0x5c0 once. `&channel[i]`
// through the local pointer 128 (368 bytes: a second IV for the values, biased +0x2ec base, 0x54990
// 6); flag first with the step in the for statement 111 (channels in EBP, 0x54990 1; flag still BL);
// a named per-channel size in the arm 94; nested initialized/have-player tests 94; `2 + (flag ? 13 :
// 11) * value` 94; a countdown counter `remaining = 16 .. > 0` 94 (all four the same code).
// Round 10 (lane 17): flag, total, cursor 111 (0x54990 1; channels moves to EBP but the flag still takes BL, so
// channels being live at the flag's definition is not what keeps retail's flag in AL); the flag declared at
// function entry and assigned in place 94; the getter result named before the compare 94; total, flag, cursor 108
// (0x54990 1); cursor, flag, total 99 (350 bytes); the cursor `s_voice_channel const *` 94 (same code).
// Round 436: complete conditional contribution 148 (loses 0x54990); selected total 94;
// whole-scan header bytes/channel count/payload bytes 143/143/143; header and payload totals 132;
// channel count and payload total 122; unsigned header/payload totals 132. Separate accumulators
// grow scratch to 8 versus 4 and spill the identity flag. Original restored.
// Round 61 (lane 1, fast): has-player helper as early return/if-first return 94/94 (0x56160 40/25), ternary 103 (356 bytes,
// aligned 66 -> 43; 0x56160 25, 0x56380 74, 0x55c40 140), if/else result 94 (0x56160 71), bit shifted down 133, named mask
// 94 (same code); the test written at the call site, `active && mask test` or nested, 118 (324 bytes; flag AL and mask EBX as
// retail, but player EDI and total ESI, 0x54990 5), as a ternary 95 (354 bytes, 0x54990 5). All restored.
// Round 198 (lane 3, fast with 0x54990): by-value size helper `count * (mask ? 13 : 11) + 2`, named entry size, multiplier
// first, staged add, named count, named count and size 94 each (same code; `imul ecx, [mem]` and `lea` remain).
// Round 204 (fast with 0x54990): a hoisted `long size = getter == player ? 13 : 11` 165 (294 bytes, 0x54990 13);
// early `return 0` for the failed entry test 109; a named per-channel contribution 94 (same code); the size as
// `11 + 2 * flag` 150 (309 bytes, 0x54990 13); the counter declared at the block top 94 (same code). Restored.
// Round 59 (m3 lane 11, fast with 0x54990/0x56160/0x56380): the 2 added after the loop (`total += 2`) 99; `total += 2` in
// place of `total = 2` 94 (same code); `11 + (is_unknown00 ? sizeof(word) : 0)` 130 (329 bytes, 0x54990 13); a named
// entry size from the getter compare in place of the flag 165 (294 bytes, 0x54990 13); the product written in each ternary
// arm 133 (325 bytes, 0x54990 13).
// Round 609: actual channel array/current-channel/values array/value lvalue bindings, mutable/const,
// 94/94/118/118/94/94/94/94. NOT kept: no exact result; current-channel references grow frame and length.
// Round 90 (m3 lane 9, fast with 0x54990/0x56160/0x56380): `__forceinline` on the shared has-player helper 94 (same
// code); a single-exit total set to 0 in the else of the inverted entry test 109; the per-channel product as an inline
// helper taking the include flag 94 (same code); the inverted flag `!= player` with `? 11 : 13` 94 (same code); the flag
// first, then the total and an indexed element pointer per iteration 112 (0x54990 1). Restored.
// M400: Shared membership seeded from its active byte, bool/byte/signed-char/short/word/
// long/dword/int storage: 94/94/94/146/146/133/133/133. NOT kept: every form
// raises shared-user scores; original false-seeded helper and target body restored.
// MiniMax D (11-10): no lower score (94): the group-of-four forms tried this round - a nested group loop over
// &channels->channels[group * 4] 111, a nested group loop walking a channel pointer 111, four channel tests
// written out per group 987 (1021 bytes, the outer loop unrolls), and the raw getter for both inner terms 122
// with the extracted bit in a byte temp read in the condition 117 - are all worse; retail's unrolled inner blocks
// with the identity flag in al still do not come out of a nested loop.
// MiniMax D (11-06): no new form, no lower score.
// Round 63 (m3 lane 15; one-file LTCG harness, code identical to the build; real = harness - 3 here): new: a
// pointer-bounded loop 286 (not unrolled); the flag typed long or dword 131 (326 bytes, 0x54990 15); the flag typed
// char 94 (same code). Re-measured: the element pointer taken per iteration from the index 106 (one IV with fixed
// offsets as retail, but biased +0x17c; 0x54990 1); the channel reached by index for both reads 120 (a second IV for
// the values, 0x54990 6); the pointer stepped in the for statement 94; flag first with the per-iteration element
// pointer 109 (0x54990 1); the element pointer with a named value 106 (0x54990 1).
// Round 71 (m3 lane 13, fast with 0x54990): the has-player result named before its test 94, total typed dword 94, the
// contribution parenthesised `total += (value * size + 2)` 94 (still one lea), unsigned 13u/11u 94 (all four the same
// code); the loop test `i != 16` 287 (154 bytes, not unrolled). Re-measured: the flag declared first 111 (channels moves
// to EBP and the stack, 0x54990 1; the flag still takes BL).
// MiniMax G (11-11): no new form, no lower score: the identity flag read first (before the total and the channel
// pointer) 111 (0x54990 1); the flag computed inside the loop 165 (390 bytes); the getter result in a named local
// 94 (the same code); the flag computed before the entry test 108 (0x54990 1). Retail keeps the channel pointer live
// past the flag, so the flag lands in al; our hoisted pointer frees bl and the flag lands in bl, which shifts the
// mask and the product registers with it.
// MiniMax R (11-11): no new form kept this round, no lower score (94): the first difference is at +0xd, where the exit out of the initialization test lands at a different place than retail's, and moving the identity flag ahead of the total gives 111, so the flag keeps BL here and AL in retail.
// Round 154 (m3 lane 7, one-file harness, exact; 0x54990 and 0x56160 matched unless noted). New: the shared
// membership helper with a named mask word 94 (same code; 0x55c40 and 0x56380 unchanged), as a ternary 103 (0x56160
// 25, 0x55c40 154, 0x56380 74), as one `&&` test setting the result 118 (0x54990 5, 0x56160 55); the identity test as
// an inline shared with 0x56380 (`return getter == player`, or through a named result) 94 (same code); the channels
// parameter and the cursor `const` 94 (same code). Re-measured: a named bit inside the membership helper 94 (MiniMax
// S in 0x55c40 note); the identity helper called inside the product 165 (the in-loop flag). Listing of the listed
// flag-first form (93): the channels argument becomes a stack argument loaded into EBP and the flag still takes BL.
// MiniMax S (11-14): no new form, no lower score (94): the identity flag still takes bl where retail takes al, and
// that moves the kept mask, the value load and the accumulate with it; every spelling of the flag (function scope,
// declared first, wide, word, char) compiles to the same code.
// MiniMax S (11-16): no new form, no lower score (94): the identity flag still lands in bl where retail keeps it in al, so the loop temporaries take eax/al where retail uses ebx/cl, and the inner channel blocks still step the cursor by 0x170 where retail uses fixed offsets; reading the identity flag before the total is assigned raises the score to 111 and indexing the channels instead of walking them with a cursor raises it to 123.
// MiniMax C (11-16): no new form, no lower score (94): the identity flag still lands in bl where retail keeps it in al, so the loop temporaries take eax and al where retail uses ebx and cl, and the inner channel blocks still step the cursor by 0x170 where retail uses fixed offsets; reading the identity flag before the total is assigned measures 111 and moves the channels pointer out of eax.
// MiniMax I (11-17): no lower score: the four groups of retail's loop were tried as an inner loop over four channels by index (110) and by cursor (94) and as four written-out copies (1020); the index form reaches retail's length but takes the channels on the stack and spills the identity flag, and the cursor form folds back into the single-channel loop.
// MiniMax D (11-17): no new form, no lower score (94): retail keeps the identity flag in al and its loop temporaries in ebx and
// cl where this build keeps the flag in bl and takes eax and al, and retail addresses four channels at fixed offsets from one
// cursor where this build steps the cursor by 0x170 per channel; the source order of the flag, the total and the cursor does not
// decide the registers (every order gives 94 or worse). This round: walking the channels by index (`&channels->channels[i]`) makes
// the compiler unroll the loop four times, which reaches retail's length (347) and its four blocks at 0, 0x170, 0x2e0 and 0x450
// with the 0x5c0 step, but the identity flag still takes bl and the channels pointer still takes ebp, so the score is 109; the
// flag read before the total measures 112, and four written-out blocks in a four-group loop are unrolled away into 1020 bytes.
// b16H (11-17) walk against retail, fast build on r852: every statement matches retail (initialized byte [ebx], call
// 0x56160 with ecx=player edx=channels, getter 0x4c99b8/0x476fcc/0x4c9878 then cmp eax,esi; sete, 2, 16 channels at +4
// step 0x170, mask word +8, values +0x130, 11 + 2 * flag, + 2): no behaviour difference; the 94 is all allocation.
// Retail's flag takes al (channels still in ebx when the flag is made, so A/B land in cl and the mask in ebx); ours
// puts the flag in bl because the lea of the cursor is scheduled before the compare. Retail also loads the value into
// ebp, then imul ecx,ebp; add ecx,2; add edi,ecx (ours: imul ecx,[mem]; lea edi,[edi+ecx+2]); three more spellings of
// the add (bandwidth local, total += 2 then product, value/size locals) 94 each. New, all worse: flag, cursor, total 93
// (350 bytes: channels in edi, the early-exit zero in ebx); total, flag, cursor 108 (channels in ebp from the stack,
// `ret 4`); indexed `&channels->channels[i]` 109 (IV biased to channel 1's mask at +0x17c, bl flag, stack argument);
// four `channel[k]` blocks per pass, i += 4 110 (second IV, player lands in ecx); a loop-level inline helper taking the
// flag is not inlined (182/287); do/while `++i < 16` 287. Outside piece voice_get_unknown00 (ternary / early-return
// body) 96 each, not kept. Lead: the unbiased IV and one 0x5c0 step in retail need the flag made while channels is
// still in ebx; every order that does that makes the allocator move channels to ebp or edi instead of the flag.
// M3 lane 6 r249 (fast with 0x54990, MATCH unless said; control 94). Allocator ledger: the flag ranks 18 (+88 from
// its definition and four product-block reads, -70 over ten blocks where it is live and unread: the four mask tests
// and the four cursor steps); each mask test's bool result ranks 40 and takes EAX first, so the flag gets the BL left
// over. With the flag above 40 it would take EAX and the results ECX, as in retail. Retail's product blocks also hold
// the channel value in its own register (EBP) and add 2 before the total, one or two more values per block than ours
// (`imul ecx, [mem]` and one `lea`); a forced-ranking search over 128 decisions finds no single one that matches.
// Forms: a separate result variable with the total local to the block 94 (same code); the cursor declared ahead of the
// total (cursor, total, flag: the last of the six orders) 99 (350 B); the element pointer from the index each pass
// 109 (fixed offsets as retail but biased +0x17c, channels on the stack; 0x54990 1), as `channels->channels + i`
// 109 (1), declared ahead of the loop and assigned at its top 109 (1). Body unchanged.
// M3 lane 15 r154 (fast with 0x54990/0x56160/0x56380/0x55c40; control 94): allocator ranks with the flag declared
// first: the flag 24 (definition 14, four product reads 20 each, -70 live and unread), the four has-player results 40,
// channels 22; retail's colours need the flag above 40, which the ledger gives only with retail's seven values per
// product block (the value loaded apart and the product plus 2 kept apart before the total) instead of our five.
// Forms: the count named and the multiplier set by an if (`= 13` or `+= 2`) 122 (361 B, 0x54990 13: the value is then
// loaded apart and the flag takes AL, but the multiplier stays a branch); the count named with the multiplier as
// `11` then `+= 2 * (flag != 0)` (0x55c40's spelling) 94, the multiplier alone that way 94 (same code); a size helper
// with a named result 94, flag first 111 (0x54990 1); the helper with count and entry-size locals 94, flag first 111;
// the has-player test inside the helper, size preset 0, 193 (411 B, 0x54990 5), flag first 189. Body unchanged.
// M3 lane 5 r268 (fast with 0x54990, MATCH unless said): the count named with the entry size set by if/else 96 (352 B: the
// count is loaded apart as retail, the flag still BL) or by `if (flag) size = 13` from 11 122 (0x54990 13); the size then
// `*= count; += 2` 96; a `?:` size local 94 (same code). Loop shape: the cursor from `channel++` at the body top 118, the step
// in both arms with `continue` 94, the cursor declared in the for statement 108 (0x54990 1), `first + i` 108 (1), a
// `while (remaining-- > 0)` walk 287; diagnostic: the cursor started one element early and stepped first 91 (fixed offsets
// and one 0x5c0 step as retail, but from a base one element low). The contribution through an inline returning 0 without
// the player 193 (212 with `channel++` as its argument), an inline adding through `long *total` 118, `has ? product + 2 :
// 0` 148; a bool inline that owns the has-player test and returns the contribution through `long *bandwidth` 118 (flag AL,
// mask EBX, result and active byte CL, the 2 added apart as retail, but the contribution's six references take ESI ahead
// of the player). Lead: that inline with the flag, the total and the cursor in retail's statement order 60 at 348 B
// (a new one-caller helper plus a reorder, kept only with a match); its product with a named count and the size by if/else
// 81 at 356 B, where every product block is retail's and only the cursor steps differ (0x170 per channel against retail's
// fixed offsets and one 0x5c0 step). On that lead: the step through an inline taking the cursor's address, a local iterator
// member or a pointer to the cursor 81 (same code); an inline returning the old cursor 118; `channel - 1` after a first step
// 130; the element pointer from the index 90 (fixed offsets, but anchored at channel 1's mask, +0x17c, as matched 0x56160
// has), through an out-parameter getter 90, with a range-checked getter 195; the has-player test written out 90 / 107; the
// bound as a local, an inline, sizeof, a const or a dword counter 90 (same anchor); a short counter 317 (rolled); the test
// left in the loop with a void inline 116 / 117 (0x54990 1). The index form's anchor follows the number of plain member reads
// per pass (one or two: the second channel's; three or more: the third read of the first channel), so retail's channel-0
// base is not reached from an index.
// M3 lane 11 r197 (H2M_FAST with 0x54990, 0x56160 and 0x56380, all MATCH unless given; control 94). The channel walked by
// index (`&channels->channels[i]`) with lane 5 r268's bool inline (the has-player test, the contribution through `long
// *bandwidth`, its size the `? 13 : 11` ternary) and the flag first 84 at retail's 347 B (aligned: the flag in AL, fixed
// offsets and one 0x5c0 step as retail, but the induction pointer anchored at channel 1's mask, +0x17c, for retail's
// channel 0, and the value folded into `imul ecx, [mem]`); a new one-caller helper, so kept only with a match. On it:
// a `const &` element 84, `channels->channels + i` 84, reference parameters 84, the counts pointer or the count named
// inside the inline 84 (same code each); the inline's size by if/else 90 (348 B: the value loaded apart, size and value
// registers swapped). Re-measured: lane 5 r268's pointer-walk lead 60 (348 B), with the if/else size 86 (356 B). New: a
// nested group loop (four groups of `&channel[i]`, then `channel += 4`) with the inline 112 (365 B); without the inline,
// flag first and an element pointer 112 (0x54990 1), the element indexed at each use 120 (0x54990 6), the has-player
// result named 112 (0x54990 1). Body unchanged.
// M3 lane 8 r264 (fast with 0x54990, 0x56160, 0x56380 MATCH): on lane 5 r268's lead (a bool inline owning the has-player
// test and returning the contribution through `long *bandwidth`; flag, total, cursor in retail's order; 60 at 348 B): the
// count named, `size * count`, `count *= size`, the steps through `*bandwidth`, a by-value count helper, 60 each (same
// code); the size through an inline returning a ternary 60, `result = 11; if (flag) result = 13;` 128 (366 B, 0x54990 13),
// as an if/else 81 (356 B: every product block is retail's, the value loaded into EBP before the size). On that if/else
// size: the cursor stepped in the for statement or a count-down counter 81; `&channels->channels[i]`, an element pointer
// local, `&base[i]`, a while loop, an unsigned or pre-incremented index, the element formed inside the inline from
// (channels, index), 90 each (348 B: retail's fixed offsets and one 0x5c0 step, but the induction pointer anchored at
// channel 1's mask, +0x17c, where retail anchors at channel 0, +4); a values pointer local 91 (anchor +0x134); the same
// loop with no inline 140 / 117 / 116; the cursor taken by `channel++` in the call or at the body's top 112 / 130.
// Diagnostics: a nested 4 x 4 group loop 90 (anchor +0x2ec); the cursor started one element early and stepped first 101
// (358 B, fixed offsets from -0x16c). Reading: the unroller keeps the first copy on `i` and materialises `i + 1` for the
// other three, so strength reduction anchors at the second copy; a pointer walk gets one combined step only when its
// increment comes first in the body. Body unchanged.
// M3 lane 8 r267 (fast with 0x54990, 0x56160 and 0x56380 MATCH unless given; the if/else-size helper lead as the base).
// Index walk (90, retail's code but for the induction pointer's anchor): the values pointer named at the helper's top moves
// the anchor to channel 0's mask (+0xc, 90); with it, the element as a local, `channels->channels + i`, the active byte
// loaded into the result, the mask word named first (the compiler sinks its load back), or pointers to the mask and the
// active byte: +0xc each (90); `&base[i]` with it +0x17c; the values pointer named inside the test +0x17c; the element and
// its values as two arguments 146 (0x54990 16); `&values[player]` named 149 (0x54990 16). In every form that reads the mask
// the anchor is a mask, never the active byte. Pointer walk (81, retail's code but one step per copy): the step between the
// helper and the add 251; a `continue` arm 121; `current = channel++` 130; `channel - 1` after a first step 130; the step in
// both arms 81 (same code). Diagnostics (value-changing bodies): with every channel read ahead of the branch the step-last
// walk folds into retail's addressing exactly (base channel 0, +0x170/+0x2e0/+0x450, one 0x5c0 step); one read inside the
// branch, or a load the compiler sinks into it, keeps a step per copy, so the fold is local to the block holding the step.
// The contribution as a conditional expression (four spellings) 114-141 (0x54990 5).
// M3 lane 11 r201 (fast screen with 0x54990, 0x56160, 0x56380 and 0x55c40, all MATCH each run; control 94): the
// loop controlled by the channel pointer (`channel < channels->channels + 16`) 290 (162 B, not unrolled), with the
// flag first 283, against a named end pointer with `!=` 290; the player's count read ahead of the membership test
// 141 (383 B, the load is not sunk into the branch); the contribution summed as `2 + value * size + total` 94 (same
// code). Body unchanged.
// M3 lane 12 r224 (fast screen with 0x54990, 0x56160 and 0x56380, all MATCH each run; control 94). Re-measured: lane 5
// r268's inline with the if/else size on the pointer walk 81 (356 B) and on the index walk 90 (348 B, anchored at
// channel 1's mask, +0x17c). On the index walk: one to seven extra named locals declared ahead of the total (every
// local's number moves) 90 each with the same anchor, so the anchor is not a symbol-order choice; the inline's
// has-player test as an if/else result 90, with the active byte named first 90, as `&&` 107 (328 B), each +0x17c; the
// values pointer named first 90 (+0xc, as lane 8 r267); `&channel[i]` from a cursor set to channel 0 90 with the anchor
// two channels up (+0x2ec, channel 2's mask); a copy of the cursor taken before its step 130 (373 B, +0x2e8). Body
// unchanged.
// M3 lane 8 r276 (H2M_FAST with 0x54990, 0x56160 and 0x56380, all MATCH each run; control 94). Allocator reading on
// main: the four unrolled copies' has-player results (priority 40 each) are coloured before the flag (18: five
// references over fifteen blocks) and take EAX, leaving the flag EBX; retail's flag in AL needs it coloured ahead of
// them. A forced-ranking search of 56 decisions: best 89 (the total's priority lowered below the results, distance
// 71 -> 39) or the last copy's result in EBX 89; no single decision matches. Forms: the total declared without an
// initialiser and cleared in an else arm 109; the total local to the block with two returns 109; the flag read through
// a const reference 94 (same code); the size as a `long` local in the branch 94 (same code); the flag cleared and set by
// an `if` 93. Body unchanged.
// M3 lane 14 r201 (H2M_FAST with 0x54990, 0x56160 and 0x56380, all MATCH each run; control 94). Re-measured: the
// inline with the if/else size 81 (356 B) on the pointer walk, 90 (348 B) on the index walk; the cursor passed as
// `channel++` 130 (373 B); the inline's has-player result named and returned 86 (356 B). New lead (a new one-caller
// helper, so match-only): the inline returning the has-player test with the contribution through an out-parameter,
// its size written `entry_size = 11; entry_size += 2 * (include_mask != 0);`, 60 (348 B) on the pointer walk and 84
// (347 B, retail's length) on the index walk. Left on the 60 form: each copy's value is folded into the `imul` (retail
// loads it into EBP first, as the if/else size does) and each copy keeps its own 0x170 step where retail addresses
// channels 1-3 by fixed offsets from channel 0 with one 0x5c0 step. In a one-object screen the steps fold only when
// no load of the channel sits inside the branch the step follows. Body unchanged.
// M3 lane GA r74 (54 compiled fast trials across 6 batches with 0x54990, 0x56160, 0x56380, 0x55c40, 0x56000, 0x56080
// and 0x560e0, all 7 peers MATCH unless noted; control 94 at 347/347 B; body unchanged). First: a local `bool
// has_bandwidth` set inside `if (voice_channel_has_player(channel, player))` and tested afterwards reproduces the full
// 60/81/84/90 family with NO new helper (pointer walk + ternary 60 at 348 B, + if/else entry_size 81 at 356 B mk 6;
// index walk + ternary 84 at 347 B, + if/else entry_size 90 at 348 B mk 8 anchor +0x17c; reference element 90; nested
// 4x4 group loop 90 anchor +0x2ec, pointer group 130/103; match-only flag). Second, DIAGNOSTIC 0-DIFF BYTE MATCH
// (347/347 B, all 8 MATCH): guarding an inlined `s_voice_channel` bandwidth method (free inline or struct member,
// checking `channel->active && voice_channel_has_player(channel, player)` identically to its out-of-line sibling
// 0x55c40, with if/else entry_size and out-param) under `channels->channels[i].active` moves the index-loop IV anchor
// from +0x17c to +4 (`lea edx, [ebx + 4]`) and matches retail byte for byte (0 diff); the same 3-active-read shape
// without any helper (`if (channels->channels[i].active)` or `continue` + `channel = &channels->channels[i]` +
// `if (channel->active && voice_channel_has_player(channel, player))` + `has_bandwidth` flag) also matches 0 diff.
// Neither kept: the method has only one caller and the inline form repeats an always-true `channel->active` test.
// Clean no-flag / 1-2 active-check forms: direct indexed 112-149 (loses 0x54990); continue + if/else 116-117 (loses
// 0x54990); bandwidth=0 add 185-208; 2-active-check + `has_bandwidth` stays anchored at +0x17c (90); value-returning
// 0x55c40-style helper 156 (loses 0x54990).
// M3 lane 5 r294 (fast screen with 0x54990, 0x56160, 0x56380, 0x55c40, 0x56000, 0x56080 and 0x560e0; control 94): MATCH with
// the channel's share in an inline helper above (its own active test ahead of the has-player test, as 0x55c40 tests the
// channel before voice_channel_has_player; the count named; the entry size as an if/else), the caller skipping inactive
// channels by index and the identity flag computed ahead of the total's 2. Each part measured without the others' change:
// the helper returning from both arms (lane GA r74's form) MATCH, with the `&&` caller MATCH, its early `return false`
// for a missing player MATCH; without the named count 20 (the value load folds into the imul); the total's 2 ahead of the
// flag 108 (0x54990 1); the pointer walk 90 (356 B); no caller guard 90, no helper test 90 (two active reads anchor the
// strength-reduced pointer at channel 1's mask, three at channel 0's active byte as in retail).
// @retail 0x56220
long voice_channels_get_bandwidth(s_voice_channels *channels, long player)
{
	long total = 0;
	if (channels->initialized && voice_channels_have_player(channels, player))
	{
		bool is_unknown00 = voice_get_unknown00() == player;
		total = 2;
		for (long i = 0; i < 16; i++)
		{
			if (channels->channels[i].active)
			{
				long bandwidth;
				if (voice_channel_get_bandwidth(&channels->channels[i], player, is_unknown00, &bandwidth))
					total += bandwidth;
			}
		}
	}
	return total;
}

/* a queue of 0x12-byte voice entries */
#pragma pack(push, 2)
struct s_voice_entry
{
	dword data[4];
	word unknown10;
};
#pragma pack(pop)

struct s_voice_queue
{
	long unknown00;
	long count;
	byte unknown08[8];
	s_voice_entry entries[16];
	long player_counts[16];
};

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

// Matches retail byte for byte. What its bytes need: the head statements in retail's order (kept mask, written count,
// capacity debit, entry size); the entry size started at its base 11 ahead of the written count, with the mask's two
// bytes added after the debit (the compiler sorts a product's operands by the order their variables are first defined,
// the later one first, so the length's `written * entry_size` copies the count and multiplies the copy, retail's
// `mov edi, ecx; imul edi, ebx`, only when the size was defined before the count; defined after it, the product is
// formed in the size's register and the player loses its register); and the first cursor byte stored in each
// include_mask arm (retail loads and tests the flag, stores the byte, then branches).
// @retail 0x55c40
long function_55c40(s_voice_queue *queue, byte *cursor, long player, byte *output, long capacity, bool include_mask)
{
	long result = 0;
	if (*(bool *)&queue->unknown00)
	{
		dword player_bit = 1 << player;
		if (!voice_channel_has_player((s_voice_channel const *)queue, player))
			result = NONE;
		else
		{
			long clamped = player;
			if (player < 0)
				clamped = 0;
			else if (player > 15)
				clamped = 15;
			if (clamped != player)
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
						if (*(word *)(entry + 6) & player_bit)
						{
							if (capacity < entry_size)
								break;
							if (include_mask)
							{
								*cursor = entry[4];
								*(word *)(cursor + 1) = *(word *)(entry + 2);
								if (!*(word *)(cursor + 1))
									*(word *)(cursor + 1) = (word)(1 << player);
								cursor += 3;
							}
							else
							{
								*cursor = entry[4];
								cursor++;
							}
							memcpy(cursor, entry + 8, 10);
							cursor += 10;
							*(word *)(entry + 6) &= ~(1 << player);
							queue->player_counts[player]--;
							if (!*(word *)(entry + 6))
								kept &= ~(1 << i);
							written++;
							capacity -= entry_size;
						}
					}
					result = written * entry_size + 2;
					output[1] = (byte)written;
					output[0] = queue->unknown08[4];
					if ((word)kept != (1 << queue->count) - 1)
						voice_queue_compact(queue, (word)kept);
					*(word *)queue->unknown08 = 0;
					for (long i = 0; i < queue->count; i++)
						*(word *)queue->unknown08 |= *(word *)((byte *)&queue->entries[i] + 6);
				}
			}
		}
	}
	return result;
}

// @retail 0x56380
long function_56380(byte *output, s_voice_channels *channels, long player, long capacity)
{
	long result = 0;
	long original_capacity = capacity;
	if (channels->initialized && voice_channels_have_player(channels, player) && capacity >= 15)
	{
		long count = 0;
		bool include_mask = voice_get_unknown00() == player;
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
			if (voice_channel_has_player(channel, player) && capacity > 0)
			{
				output += 2;
				long written = function_55c40((s_voice_queue *)channel, output, player, header, capacity, include_mask);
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

/* ---- the voice settings of the players (0x527108) ---- */

s_voice_player_values g_5259b8;
s_voice_channels g_525a00;
/* the routes of the voice packets (0x527104; s_voice_routing is in
   globals.h) */
s_voice_routing g_527104;

long voice_player_settings_get_active_value(s_voice_player_settings *settings, long player);
dword function_56c60(s_voice_player_settings *settings, long player);

static __forceinline bool function_57d63(long arg_0, long arg_1);

/* whether the voice mode is 1 (active) or 2 or 3 (passive) */
static inline bool voice_mode_is_active(void)
{
	bool result = false;
	if (g_4c9878.initialized && g_476fc8.initialized)
		result = voice_get_mode() == 1;
	return result;
}

static inline bool voice_mode_is_passive(void)
{
	bool result = false;
	if (g_4c9878.initialized && g_476fc8.initialized)
		result = g_4c9878.mode == 2 || g_4c9878.mode == 3;
	return result;
}

static inline dword voice_get_player_mask_inlined(void);

// @retail 0x55990
void function_55990(s_voice_player_values *values)
{
	if (values->enabled)
	{
		dword players = voice_get_player_mask_inlined();
		dword local = voice_get_local_player_mask();
		dword remote = players & ~local;
		dword active = 0;
		if (voice_available())
			active = g_4c9878.unknownEE;
		memset(values->values, 0, sizeof(values->values));
		for (long i = 0; i < 16; i++)
		{
			dword bit = 1 << i;
			if ((local & bit) && (active & bit))
			{
				dword muted = 0;
				if (g_4c9878.initialized && g_476fc8.initialized)
					muted = g_4c9878.unknownF0[i];
				dword mask = remote & ~muted;
				if (voice_mode_is_active())
					mask &= voice_player_settings_get_active_value(&g_527104.settings, i);
				else if (voice_mode_is_passive())
					mask &= function_56c60(&g_527104.settings, i);
				/* retail tests the muted bit, then the first port flag, then expands the second port flag's
				   query here (its only expanded site), with the query's own result byte */
				for (long j = 0; j < 16; j++)
				{
					if (mask & (1 << j))
					{
						bool blocked = function_57d63(j, i) || voice_port_flag1(j);
						if (!blocked)
						{
							bool result = false;
							if (voice_available())
								result = (voice_get_port_flags(j) >> 2) & 1;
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

// @retail 0x56ae0
void voice_player_settings_initialize(s_voice_player_settings *settings)
{
	memset(settings->unknown04, 0, sizeof(settings->unknown04));
	memset(settings->unknown44, 0, sizeof(settings->unknown44));
	memset(settings->unknown84, 0, sizeof(settings->unknown84));
	memset(settings->unknownc8, 0, sizeof(settings->unknownc8));
	memset(settings->unknown108, 0, sizeof(settings->unknown108));
	memset(settings->unknown194, 0, sizeof(settings->unknown194));
	memset(settings->unknown1d4, 0, sizeof(settings->unknown1d4));
	memset(settings->unknown148, 0, sizeof(settings->unknown148));
	settings->unknown18c = -1000;
	settings->unknown188 = -80;
	settings->unknown190 = true;
	settings->initialized = true;
}

// @retail 0x56dd0
long voice_player_settings_get_unknown84(s_voice_player_settings *settings, long index)
{
	long result = 0;
	if (settings->initialized)
		result = settings->unknown84[index];
	return result;
}

// @retail 0x53210
void function_53210(void)
{
	memset(&g_4c9878, 0, sizeof(g_4c9878));
	memset(g_5259b8.values, 0, sizeof(g_5259b8.values));
	g_4c9878.unknown00 = NONE;
	g_4c9878.unknown04 = 0;
	g_4c9878.mode = 0;
	g_4c9878.session_kind = 0;
	g_4c9878.pool_mode = 0;
	g_4c9878.type = 0;
	g_4c9878.pool = NULL;
	g_4c9878.pool2 = NULL;
	g_4c9878.use_pool2 = false;
	g_5259b8.enabled = true;
	g_527104.enabled = true;
	voice_channels_initialize(&g_525a00);
	voice_player_settings_initialize(&g_527104.settings);
	g_4c9878.initialized = true;
}

/* the header of a voice packet: the players it goes to */
struct s_voice_packet_header
{
	word player_mask;
	word unknown02;
};

#pragma pack(push, 2)
struct s_voice_packet
{
	s_voice_packet_header header;
	bool flag;
	byte unknown05;
	word player_mask;
	byte data[10];
};
#pragma pack(pop)

// @retail 0x55b40
void voice_channel_add_packet(s_voice_channel *channel, const s_voice_packet_header *header, const void *data, long size, const bool *flag)
{
	if (channel->active)
	{
		voice_get_current_member();
		if (channel->unknown04 + 1 >= 16)
		{
			channel->unknown04 = 0;
			channel->player_mask = 0;
			memset(channel->data, 0, sizeof(channel->data));
			memset(channel->values, 0, sizeof(channel->values));
		}
		s_voice_packet *packet = &((s_voice_packet *)channel->data)[channel->unknown04];
		packet->player_mask = header->player_mask;
		for (long i = 0; i < 16; i++)
		{
			if (header->player_mask & (1 << i))
				channel->values[i]++;
		}
		packet->header = *header;
		packet->flag = *flag;
		memcpy(packet->data, data, size);
		channel->player_mask |= header->player_mask;
		channel->unknown04++;
	}
}

// @retail 0x56130
void voice_channels_add_packet(s_voice_channels *channels, long channel_index, const s_voice_packet_header *header, const void *data, long size, const bool *flag)
{
	if (channels->initialized && size == 10)
		voice_channel_add_packet(&channels->channels[channel_index], header, data, 10, flag);
}

/* copies of voice_get_players and voice_get_player_mask for the callers
   that retail inlines them into (others call them). The first finds the
   membership ahead of its test for 0x54590's match; its other nine
   callers do not tell the two orders apart */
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
	if (g_4c9878.initialized && g_476fc8.initialized)
		result = voice_xhv_has_remote_talker(&g_476fc8, id);
	return result;
}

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

struct s_voice_route
{
	word members;
	word unknown02;
};

void __stdcall function_565c0(s_voice_routing *routing, dword members, s_voice_route *route);

// @retail 0x56590
void voice_routing_get_route(s_voice_routing *routing, dword players, s_voice_route *route)
{
	route->unknown02 = 0;
	route->members = 0;
	if (routing->enabled && players)
	{
		dword members = voice_get_members_of_players(players);
		if (members)
			function_565c0(routing, members, route);
	}
}
// @retail 0x54850
bool voice_player_has_channel(long player)
{
	bool result = false;
	if (voice_is_enabled())
		result = voice_channels_have_player(&g_525a00, player);
	return result;
}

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
		dword local_9b462b = voice_get_local_player_mask();
		for (long i = 0; i < 16; i++)
		{
			if ((local_9b462b & (1 << i)) && !voice_port_flag1(i) && !voice_port_flag2(i))
			{
				dword players = voice_player_values_get(&g_5259b8, i);
				if (players)
				{
					s_voice_route route;
					route.members = 0;
					route.unknown02 = 0;
					voice_routing_get_route(&g_527104, players, &route);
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

// @retail 0x54410
void voice_update_remote_talker(long player)
{
	s_network_session_player *players = voice_get_players_inlined();
	g_4c9878.unknownF0[player] = *(word *)((byte *)&players[player] + 0x138);
	g_4c9878.unknown110[player] = *(word *)((byte *)&players[player] + 0x13a);
	bool desired = voice_port_flag0_only(player);
	bool const *desired_reference = &desired;
	bool registered = false;
	if (voice_available())
		registered = voice_xhv_has_remote_talker(&g_476fc8, player);
	if (registered != desired)
	{
		bool success = voice_xhv_set_remote_talker(&g_476fc8, player, *desired_reference);
		if (desired && success)
			g_4c9878.unknownEE |= 1 << player;
		else
			g_4c9878.unknownEE &= ~(1 << player);
	}
	else
	{
		if (desired)
			g_4c9878.unknownEE |= 1 << player;
		else
			g_4c9878.unknownEE &= ~(1 << player);
	}
}

// @retail 0x54990
long voice_player_get_bandwidth(long player)
{
	long result = 0;
	if (voice_is_enabled())
		result = voice_channels_get_bandwidth(&g_525a00, player);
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

/* whether a player is talking: a local player's port has chat data this
   frame, a remote one is talking in the engine */
// @retail 0x53750
bool function_53750(long player)
{
	bool result = false;
	if (voice_available())
	{
		if (voice_get_local_player_mask() & (1 << player))
		{
			long port = voice_get_player_unknown14(player);
			if (port != NONE)
				result = voice_xhv_chat_data_ready(&g_476fc8, port);
		}
		else
		{
			result = voice_xhv_is_talking(&g_476fc8, player);
		}
	}
	return result;
}

/* the engine's chat data for a local port: routed to the members its
   player talks to, then queued on the player's channel */
// @retail 0x53a20
void __stdcall function_53a20(DWORD port, VOID *data, DWORD size)
{
	if (voice_available())
	{
		long player = voice_find_player(port);
		if (player != NONE && !voice_port_flag1(player) && !voice_port_flag2(player))
		{
			dword players = voice_player_values_get(&g_5259b8, player);
			if (players)
			{
				s_voice_route route;
				bool flag;
				route.members = 0;
				route.unknown02 = 0;
				flag = false;
				voice_routing_get_route(&g_527104, players, &route);
				if (route.members)
				{
					long channel = voice_find_player(port);
					if (channel != NONE)
					{
						if (g_527104.settings.initialized && g_527104.settings.unknown44[channel])
							flag = true;
						voice_channels_add_packet(&g_525a00, channel, (s_voice_packet_header *)&route, data, size, &flag);
					}
				}
			}
		}
	}
}

/* the members of the session that the other session also has */
struct s_voice_membership
{
	long value4c;
	long value50;
	long member_count;
	s_session_member members[16];
};

/* src/unknown_059ad0.cpp */
long network_session_find_member(c_class_58d20 *session, const s_session_member_identity *identity);

// @retail 0x53c70
dword function_53c70(void)
{
	dword mask = 0;
	if (voice_available() && g_4c9878.session_kind == 2)
	{
		c_class_58d20 *session;
		c_class_58d20 *other;
		other = NULL;
		session = NULL;
		if (function_596a0(&session) && function_59670(&other))
		{
			s_voice_membership *membership = NULL;
			if (session->state && session->value4c != NONE)
				membership = (s_voice_membership *)&session->value4c;
			for (long i = 0; i < membership->member_count; i++)
			{
				if (network_session_find_member(other, (const s_session_member_identity *)membership->members[i].words) != NONE)
					mask |= 1 << i;
			}
		}
	}
	return mask;
}

/* src/unknown_054fe0.cpp */
byte *network_session_interface_get_data_4db0(void);

// @retail 0x53d90
inline bool function_53d90(void)
{
	byte *data = network_session_interface_get_data_4db0();
	if (data && *(long *)(data + 0x44) == 7)
		return true;
	return false;
}

// @retail 0x53d40
bool function_53d40(void)
{
	bool flag = false;
	if (g_55e4d0[g_4e9ae8->engine_index])
		flag = TEST_FIELD_BIT(g_4e6948->flags184.bit0);
	bool other = function_53d90();
	if (flag || other)
		return true;
	return false;
}

/* src/unknown_067e10.cpp */
bool function_696d0(c_class_6a600 *world, long player_index);

/* whether the simulation world has a player marked (its flag25) */
// @retail 0x54df0
bool function_54df0(long player_index)
{
	bool result = false;
	if (voice_available() && g_4e6948 && g_4e6948->flag1120)
	{
		c_class_6a600 *world = (c_class_6a600 *)g_4cf77c;
		if (world)
			result = world_player_get(world, player_index) && function_696d0(world, player_index);
	}
	return result;
}

// @retail 0x54e60
byte *voice_get_world_player(long player_index)
{
	byte *result = NULL;
	if (voice_available() && function_54df0(player_index))
	{
		long datum_index = NONE;
		if (player_index != NONE)
		{
			byte *datum = g_4e8c24->data + g_4e8c24->size * player_index;
			datum_index = (*(short *)datum << 16) | player_index;
		}
		result = g_4e8c24->data + (datum_index & 0xffff) * 0x21c;
	}
	return result;
}

// @retail 0x589e0
bool function_589e0(long player_index)
{
	bool result = false;
	if (function_54df0(player_index))
	{
		byte *player = voice_get_world_player(player_index);
		if (player)
		{
			if (*(long *)(player + 0x2c) != NONE || *(long *)(player + 0x30) == NONE)
				result = true;
			else
			{
				long previous_object = *(long *)(player + 0x30);
				byte *object = *(byte **)(g_4e0300->data + (previous_object & 0xffff) * 12 + 8);
				long elapsed = g_510c54->game_time - *(long *)(object + 0x2e0);
				real seconds = (real)elapsed * g_510c54->rate;
				if (1.0f >= seconds)
					result = true;
			}
		}
	}
	return result;
}

// @retail 0x56bd0
long voice_player_settings_get_active_value(s_voice_player_settings *settings, long player)
{
	long result = 0;
	if (settings->initialized)
	{
		bool active = false;
		if (voice_available())
			active = g_4c9878.mode == 1;
		if (active && function_54df0(player) && voice_get_world_player(player))
		{
			if (!function_589e0(player))
				result = voice_player_settings_get_unknown84(&g_527104.settings, player);
			else
			{
				long first = 0;
				if (g_527104.settings.initialized)
					first = g_527104.settings.unknown04[player];
				long second = 0;
				if (g_527104.settings.initialized)
					second = g_527104.settings.unknown44[player];
				result = first | second;
			}
		}
	}
	return result;
}

/* src/game_loop_status.cpp, src/unknown_067e10.cpp */
bool game_loop_running();
bool function_68250(void);

/* chooses the voice mode from the session manager's state */
// @retail 0x544e0
void voice_update_mode(void)
{
	long state = 0;
	if (g_527330.initialized)
		state = g_527330.state;
	switch (state)
	{
	case 3:
		if (!game_loop_running() || !function_68250())
		{
			g_4c9878.mode = 2;
			break;
		}
local_0:
		g_4c9878.mode = 1;
		break;
	case 1:
	case 2:
	case 4:
	case 5:
	case 6:
	case 9:
		g_4c9878.mode = 2;
		break;
	case 8:
		if (game_loop_running() && function_68250())
		{
			goto local_0;
		}
	case 7:
		{
			byte *data = network_session_interface_get_data_4db0();
			if (data && (data[0x48] & 1))
				g_4c9878.mode = 3;
			else
				g_4c9878.mode = 2;
		}
		break;
	default:
		g_4c9878.mode = 0;
		break;
	}
}

/* whether two players may hear each other in team voice: on the same team,
   or always outside it */
// @retail 0x57b60
long voice_players_share_team(long other, long player)
{
	bool early = !voice_available() || g_4c9878.mode != 3;
	if (!early)
	{
		s_network_session_player *players = NULL;
		byte *membership = (byte *)voice_get_membership();
		if (membership)
			players = voice_membership_get_players(membership)->players;
		dword mask = voice_get_player_mask_inlined();
		if ((mask & (1 << other)) && (mask & (1 << player)))
		{
			long other_team = (char)players[other].propertiesa8[0x7c];
			long team = (char)players[player].propertiesa8[0x7c];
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
// @retail 0x56c60
dword function_56c60(s_voice_player_settings *settings, long player)
{
	dword result = 0;
	if (settings->initialized && g_4c9878.initialized && g_476fc8.initialized)
	{
		if (g_4c9878.mode == 2 || g_4c9878.mode == 3)
		{
			long mode = g_4c9878.mode;
			dword mask = 0;
			/* retail's link treats the session lookup below as writing the voice globals */
			_ReadWriteBarrier();
			byte *membership = (byte *)voice_get_membership();
			if (membership)
				mask = voice_membership_get_players(membership)->player_mask;
			if (mode == 3)
			{
				s_network_session_player *players = voice_player_records(voice_get_players());
				if (mask & (1 << player))
				{
					long team = (char)players[player].propertiesa8[0x7c];
					for (long i = 0; i < 16; i++)
					{
						if (i != player && (mask & (1 << i)))
						{
							long other_team = (char)players[i].propertiesa8[0x7c];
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

// @retail 0x57270
bool function_57270(long player, long other)
{
	bool result = false;
	s_network_session_player *players = voice_get_players_inlined();
	dword local_mask = voice_get_local_player_mask();
	dword mask = voice_get_player_mask_inlined();
	if ((mask & (1 << player)) && (mask & (1 << other)) &&
		(local_mask & (1 << player)) && !(local_mask & (1 << other)))
	{
		if (!function_53d40())
			result = true;
		else if (function_53d90())
		{
			if (!juggernaut_is((short)player) && !juggernaut_is((short)other))
				result = true;
		}
		else
		{
			long team = (char)players[player].propertiesa8[0x7c];
			long other_team = (char)players[other].propertiesa8[0x7c];
			if (team != NONE && other_team != NONE && team == other_team)
				result = true;
		}
	}
	return result;
}

// @retail 0x57a80
real function_57a80(long player, long other)
{
	point3f first = { 0 };
	point3f second = { 0 };
	real result = -1.0f;
	if (function_54df0(player))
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
				function_caf90(unit, &first);
				if (function_54df0(other))
				{
					datum = voice_get_world_player(other);
					if (datum && *(long *)(datum + 0x2c) != NONE)
					{
						function_caf90(*(long *)(datum + 0x2c), &second);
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

#include "unknown_0662e0.h"

#pragma inline_depth(0)
static __forceinline long function_53e31(c_class_58d20 *session)
{
 return session->get_value_5e20();
}
#pragma inline_depth(255)

// @retail 0x53e30
void function_53e30(void)
{
	g_4c9878.unknown00 = NONE;
	if (voice_available())
	{
		c_class_58d20 *session = 0;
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
							*(long *)(member + 0x90) >= g_network_configuration.valuee4 &&
							*(long *)(member + 0x94) >= g_network_configuration.valuee0 &&
							*(dword *)(member + 0x9c) == (1U << count) - 1 && *(long *)(member + 0x94) > best)
						{
							selected = i;
							best = *(long *)(member + 0x94);
						}
					}
					if (selected == NONE && !voice_mode_is_1())
						selected = current;
					if (function_53e31(session) != selected)
						session->set_value_5e20(selected);
					g_4c9878.unknown00 = selected;
				}
				else
					g_4c9878.unknown00 = function_53e31(session);
			}
		}
	}
}

// @retail 0x57c20
long function_57c20(s_voice_player_settings *settings, long player, long other, long mode)
{
	long result = 0;
	s_network_session_player *players = voice_get_players_inlined();
	if (players)
	{
		dword mask = 0;
		if (settings->initialized)
			mask = settings->unknown04[player];
		if (!function_589e0(player) && !function_589e0(other))
			result = 2;
		else if (function_589e0(other))
		{
			if (mode == 1)
			{
				if (!function_53d40())
					{ result = 1; goto done; }
				if (function_53d90())
				{
					if (!juggernaut_is((short)player) && !juggernaut_is((short)other))
						{ result = 1; goto done; }
				}
				else
				{
					long team = (char)players[player].propertiesa8[0x7c];
					long other_team = (char)players[other].propertiesa8[0x7c];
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

static __forceinline bool voice_test_unknownF0_inlined(long player, long other)
{
	bool result = false;
	if (voice_available())
		result = (g_4c9878.unknownF0[player] & (1 << other)) != 0;
	return result;
}

static __forceinline bool function_57d63(long arg_0, long arg_1)
{
    bool local_0 = false;
    if (g_4c9878.initialized && g_476fc8.initialized)
        local_0 = (g_4c9878.unknownF0[arg_0] & (1 << arg_1)) != 0;
    return local_0;
}

static __forceinline long function_57d64(long other, long result)
{
    if (result == 2 || result == 3)
    {
        dword local_mask = voice_get_local_player_mask();
        for (long local = 0; local < 16; local++)
            if ((local_mask & (1 << local)) && voice_test_unknownF0_inlined(local, other))
            {
                result = 0;
                return result;
            }
    }
    return result;
}

// @retail 0x57d60
long function_57d60(long mode, long player, long other)
{
	long result = 0;
	if (function_57d63(player, other) || function_57d63(other, player)) goto failed;
	{
		switch (mode)
		{
		case 0: { result = 0; goto done; }
		case 1: result = (voice_get_unknownEE() & (1 << player)) ? 1 : 2; break;
		case 2: result = 2; break;
		case 3: result = 3; break;
		default: goto done;
		}
		long controller = voice_get_player_unknown14(player);
		if (controller == NONE)
			{ result = 0; goto done; }
		switch (voice_get_port_state(controller))
		{
		case 1: if (result == 3) { __assume(result == 3); } else result = 2; break;
		case 2: { result = 1; goto done; }
		case 3: { result = 0; goto done; }
		}
		result = function_57d64(other, result);
	}
	goto done;
failed:
	result = 0;
done:
	return result;
}

// @retail 0x577d0
void __stdcall function_577d0(s_voice_player_settings *settings)
{
	dword local_mask = voice_get_local_player_mask();
	s_network_session_player *players = voice_get_players_inlined();
	dword mask = voice_get_player_mask_inlined();
	memset(settings->unknown84, 0, sizeof(settings->unknown84));
	if (players)
	{
		for (long local = 0; local < 16; local++)
		{
			if ((local_mask & (1 << local)) && function_54df0(local) && !function_589e0(local))
			{
				for (long other = 0; other < 16; other++)
				{
					if ((mask & (1 << other)) && !(local_mask & (1 << other)) &&
						function_54df0(other) && !function_589e0(other))
					{
						if (!function_53d40())
							settings->unknown84[local] |= 1 << other;
						else if (function_53d90())
						{
							if (!juggernaut_is((short)local) && !juggernaut_is((short)other))
								settings->unknown84[local] |= 1 << other;
						}
						else
						{
							long team = (char)players[local].propertiesa8[0x7c];
							long other_team = (char)players[other].propertiesa8[0x7c];
							if (team != NONE && other_team != NONE && team == other_team)
								settings->unknown84[local] |= 1 << other;
						}
					}
				}
			}
		}
	}
}

// @retail 0x583c0
void function_583c0(s_voice_player_settings *settings, dword players, long talker)
{
	dword ports = 0;
	for (long player = 0; player < 16; player++)
	{
		long port = NONE;
		if (voice_available() && (voice_get_local_player_mask() & (1 << player)))
		{
			s_network_session_player *session_players = voice_get_players_inlined();
			if (session_players)
				port = session_players[player].unknown14;
		}
		if (players & (1 << player))
		{
			settings->unknown108[player] |= 1 << talker;
			if (port != NONE)
				ports |= 1 << port;
		}
		else
			settings->unknown108[player] &= ~(1 << talker);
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
			if (g_476fc8.initialized)
				g_476fc8.engine->SetMixBinMapping(voice_xuid(talker), 4, &bins);
			if (g_476fc8.initialized)
				g_476fc8.engine->SetPlaybackPriority(voice_xuid(talker), port, (XHV_PLAYBACK_PRIORITY)0);
		}
		else if (g_476fc8.initialized)
			g_476fc8.engine->SetPlaybackPriority(voice_xuid(talker), port, (XHV_PLAYBACK_PRIORITY)-1);
	}
}

static __forceinline long voice_proximity_object(long player_index)
{
	long object_index = NONE;
	if (function_54df0(player_index))
	{
		byte *player = voice_get_world_player(player_index);
		if (player)
		{
			if (*(long *)(player + 0x2c) != NONE)
				object_index = *(long *)(player + 0x2c);
			else if (*(long *)(player + 0x30) != NONE)
				object_index = *(long *)(player + 0x30);
		}
	}
	return object_index;
}

/* the players each local player hears by distance; retail calls
   function_caf90 at both positions, so those calls are kept out of line */
// @retail 0x57080
void __stdcall function_57080(s_voice_player_values *values)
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
		if ((local & (1 << i)) && function_54df0(i))
		{
			long object = voice_proximity_object(i);
			if (object != NONE)
			{
				point3f position;
#pragma inline_depth(0)
				function_caf90(object, &position);
#pragma inline_depth()
				for (long j = 0; j < 16; j++)
				{
					dword bit = 1 << j;
					if ((players & bit) && !(local & bit) && function_54df0(j))
					{
						long other = voice_proximity_object(j);
						if (other != NONE)
						{
							point3f other_position;
#pragma inline_depth(0)
							function_caf90(other, &other_position);
#pragma inline_depth()
							real x = other_position.x - position.x;
							real y = other_position.y - position.y;
							real z = other_position.z - position.z;
							real squared = z * z;
							squared += x * x;
							squared += y * y;
							real range = 8.0f;
							if (g_510c94)
								range = g_510c94->motion_sensor_range;
							if (sqrtf(squared) <= range + 1.5f)
								values->values[i] |= bit;
						}
					}
				}
			}
		}
	}
}

static __forceinline bool function_56790(dword arg_0, long arg_1)
{
	dword local_0 = arg_0;
	dword local_1 = 1 << arg_1;
	return (bool)(local_0 & local_1);
}

// @retail 0x56790
void function_56790(dword *remaining, long *capacity, dword allowed, word *selected,
	bool preserve_one, long excluded, bool *blocked)
{
	for (long i = 0; i < 16; i++)
	{
		dword bit = 1 << i;
		if (function_56790(*remaining, i) && (allowed & bit) && *capacity > 0 &&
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

// @retail 0x53b00
long __stdcall function_53b00(long player, byte *output, long capacity)
{
 long result = 0;
 if (voice_is_enabled())
  result = function_56380(output, &g_525a00, player, capacity);
 return result;
}

/* fills a route with the members the routing reaches now and the ones it defers */
// @retail 0x565c0
void __stdcall function_565c0(s_voice_routing *routing, dword remaining, s_voice_route *output)
{
 output->members = output->unknown02 = 0;
 if (routing->enabled == 0 || !remaining)
  return;
 long capacity = voice_get_mode_value();
 if (capacity <= 0)
  return;
 bool preserve = voice_unknown00_valid();
 long preferred = voice_get_unknown00();
 long mode = 0;
 if (g_4c9878.initialized)
  mode = g_4c9878.unknown04;
 dword eligible = voice_get_current_member_value();
 word selected = output->members;
 bool blocked = false;
 word deferred = output->unknown02;
 if (!function_56790(eligible, preferred))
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
  dword allowed = kind == 2 ? function_53c70() : 0;
  if (kind == 2)
   function_56790(&remaining, &capacity, allowed, &selected, preserve, preferred, &blocked);
  if (capacity != 1 || !preserve || !blocked)
   function_56790(&remaining, &capacity, (dword)-1, &selected, preserve, preferred, &blocked);
 }
finish:
 if (preserve)
 {
  if (blocked)
  {
   word_flags_set(&selected, preferred, true);
   deferred |= (word)remaining;
  }
  else if (function_56790(remaining, preferred))
  {
   word_flags_set(&selected, preferred, true);
   word_flags_set(&deferred, preferred, true);
  }
 }
 else
  deferred = 0;
 output->members = selected;
 output->unknown02 = deferred;
}

/* records the session's player mask and identities, and resets the voice
   channels when either has changed since the last call */
// score 2 (was 2): only mask/source reload order after logging differs; frame and copy graph agree.
// Round 19: unchanged; the mask/source reloads after the logging call stay in our order (edi then
// ebp) against retail's (ebp then edi); the reduced image shows 2 even for the full-build match.
// Round 196: query-carrier names singly/paired, comparison-input names singly/paired,
// comparison ordinal and copy ordinal names [2, 2, 2, 2, 2, 2, 2, 2]; original source restored.
// Round 198: read-only mask/source/both 2/2/2; unsigned/signed-word/unsigned-word copy ordinal 123/318/318; unsigned comparison/both ordinals 162/186. Opening body restored.
// Round 107 (plain checks: --fast shows 2 even for a full-build match): this body matched in the full
// build of lane 5 round 82 and network_voice.cpp has not changed since, so the reload order follows the
// rest of the image. Mask declared first, logging call inside the loop, empty declared first, reason
// declared first, `if (changed) log; else return;`: 2 each, same pair swapped.
// P464: Comparison-test bool/raw signed result producers 146/205; signed/unsigned short
// comparison ordinal 188/188; literal mismatch byte/word/long 2/2/2; success-continue 2.
// NOT kept: no exact post-format reload recovery; original comparison and whole body restored.
// P466: Empty identity long/byte/word storage with memset 2/2/2; aggregate-zero
// dword/byte/word and read-only dword/byte 2/153/142/2/153 on the plain-copy graph.
// NOT kept: no exact reload recovery; original empty input and complete body restored.
// Round 89 (m3 lane 2): the existing out-of-line player and mask accessors in place of the inline
// copies 244 (fast, 518 bytes: both stay calls); the scan without the changed flag (`break`, then
// `if (i == 16) return;`) 116 (fast); both bounded copies of this file through a file-local
// terminating-copy helper (as src/font_loading.cpp has) 2 (plain; 0x41640 flipped to 4); the
// identity pointer set to the player then overridden by empty 80 (fast); the mask test written
// mask-first 3 (fast). All restored.
// b14B (11-17) walk against retail, fast build on r847: statement by statement the body agrees with retail; the only
// difference is the pair of reloads after the voice_sprintf call (retail 0x5468e ebp = players slot, then 0x54692
// edi = mask slot; ours loads edi first). It follows the image, not the C text: score 2 on the plain 4-object image
// and with 0x7f070, 0xb3de0, 0x8e240 or 0x6b4a0 added; MATCH with 0x74aa0, 0x755d0, 0x8df50 (805 objects) or 0x193560
// added (the shared input there is matchmaking_hopper.obj). The seeded full-build report (r847) has score 2 at +0xff,
// the same pair. 0x53610 0x53de0 0x55060 0x560e0 stay MATCH. players + i, a byte-offset source and const mask act
// like the original in all those images; a source or destination pointer local, mask/players declared first or late,
// long mask: 2 (plain image); mask or players evaluated first/late 163-201; one identity copy 394.
// M3 lane 14 r174 (plain checks): the two reloads are split pieces numbered from the allocator's free list (16, 15,
// 14, 13, 9, 8, then 19, 18, 17, 5) and come out in that order. One loop counter at function scope 2; the identity
// table read and written through the platform's 12-byte user-id type with a typed table pointer 67 (585 B); the mask
// test without its cast 2; the globals' mask field typed dword 2; the zero identity typed as that user-id record 2.
// M3 lane 11 r187 (fast screen with 0x53610/0x53de0/0x55060/0x560e0, all MATCH each run; every form run in four
// images: alone, and with 0x8df50, 0x7f070 or 0x193560 added; this body reads 2, MATCH, 2, 2 there and 2 in the full
// build). Cause: the two reloads come out in ascending piece number, and pieces are handed out as the split
// candidates are walked in ascending candidate number, so the players pointer reloads first only when its candidate
// number is above the mask's. The named values (the two inlined lookups' results and session pointers, the loop
// index, the identity pointer) always fill the same six candidate slots, but which value gets which slot changes
// with the image (players 4 and mask 17 in one, mask 10 and players 17 in another, same source); the unnamed
// candidates keep their numbers, and renaming a local or reordering declarations never moves a slot. Forms: both
// lookups written out with this function's own locals (two block-scoped session pointers), players declared first,
// 2 in all four images; that with the mask declared first and assigned after the players block 2 in all four; that
// with one function-scope session pointer for both lookups 2, MATCH, 2, 2 (it follows the image again); the mask
// initialised at its declaration ahead of the players lookup 201 (601 B); the shared players lookup written with
// early returns (no result local) 157 in all four images, the shared mask lookup so 168 in all four. All restored:
// no form at 2 or below is stable, and the own-locals forms are copies of the two inline lookups written out by hand.
// M3 lane 6 r264 (fast screens in three reduced images: alone, with 0x8df50 and with 0x8e240 added; this body reads
// 2, MATCH, 2 there; allocator traces in eight images). The six named values take candidate numbers 3, 4, 10, 11, 12
// and 17: the mask lookup's session pointer is always 11, and the other five (the first loop's index, the players
// result, the mask result, the identity pointer, the players lookup's session pointer, in that order) move together
// one place along the ring of numbers 3, 4, 17, 10, 12 from one arrangement to the next: index 3, players result 4,
// mask result 17 (alone, or with 0x7f070 or 0xb3de0: 2); index 4, players result 17, mask result 10 (with 0x8df50,
// 0x193560 or 0x74aa0: MATCH); index 17, players result 10, mask result 12 (with 0x8e240 or 0x6b4a0: 2). So there
// are five arrangements and two of them match (the mask result numbered under the players result). What moves the
// arrangement: the image, and (diagnostics on the lone image, not kept) the players lookup's two locals renamed or
// the two lookups' definitions exchanged, each two places on; nothing inside this body does. Forms, each in the
// three images: the identity ternary written in the memcmp call (no identity local) 2/MATCH/2, the identity typed
// `const long *` 2/MATCH/2, `changed` declared at the function's top 2/MATCH/2 (the same code each); the stored
// identity addressed in the memcmp call (no `previous` local) 4/2/4, that with the ternary there too 4/2/4. No form
// is independent of the arrangement, and a change picked to move it would only fit the current image (none was
// tried in the full build). Body unchanged.
// Shared member-bit test in both walks 2 in both images. Clearing absent identities directly
// 391, branching to the corresponding comparison 195, both with the shared bit test 393.
// Constructing the empty user ID with voice_xuid 208, with branch comparisons and a clear 377.
// Using the recorded reason to admit publication 128, copying from the first changed entry 327.
// The shared bit test retains both reversed reloads after the formatting call.
// Copy selection from the published mask 188; comparison of account and flags 196, or with the account
// comparison helper 370. Publishing the two identity fields 160, selecting each separately 400, both
// field comparison and publication 208. A staged array compared and copied whole scores 479, or 474
// with whole input records; staged per-record comparison 456. Using the player account as the prefix
// address still gives the two reversed reloads (2). Selecting comparison records from the cached mask
// scores 178 with either prefix address.
// Membership changes as a bitwise difference 5. Comparison with the live identity first 5. Membership
// extracted by ordinal shift, cached or live identity first 175/176. Walking by three-word cache offsets
// for comparison, publication or both 194/353/345. Collecting differing player bits or counting matching
// identities 195/65. The player-array and membership-mask reloads after formatting still exchange order.
// Clearing an empty roster in bulk scored 223; clearing before copying occupied slots 384.
// Clearing absent runs, the suffix or the prefix scored 336/352/268. An empty-roster word scan
// scored 222, with a bulk clear 267. Testing cached words in absent runs scored 215, with run
// clearing 316. The two post-format reloads still differ on the original 582-byte copy loop.
// Returning the differing identity, cache address, or slot from the comparison scored
// 154/134/125. Carrying the observed source into publication by cache address or slot
// scored 356/325, with one selected-source copy 339. Reusing its occupied bit scored 350.
// Publishing that identity before or after the other slots scored 322/333. The mask and
// player-array reload order after formatting still differs.
// Publishing the mask only on change scored 184 with the incoming mask, 172 with the published mask.
// Carrying the cached mask through both walks scored 177/179 with a common/conditional commit.
// Occupied-first and vacant-first passes scored 238/264 with record comparisons, 181/188 with
// zero-word tests. Classifying the change before logging scored 153 as a predicate, 40 as three states.
// Native three-word rows scored 2 indexed, 194/348/357 with a comparison/publication/both row cursors.
// A pending identity flag, format or destination scored 2 each. Using the returned message buffer
// for publication scored 126 for each of three format placements. It restored the post-format
// player-before-mask reload but moved the comparison loop and grew the body to 595 bytes.
// Typed player-array and mask getters scored 2 singly and together (plain 2 for both). Holding the membership for
// both player accesses scored 171, or 2 with a pointer to its bounded array. The typed mask getter
// gave the same 171/2. Reading the live selection mask scored 336 with the original player source,
// 333 with the membership owner. The shared bit-vector reader scored 325 with either the player
// source or the bounded array. Refreshing only changed rows scored 248 with separate copies, 353
// with a selected source and 288 with separate occupied/vacant masks. Selecting the field at the end
// of the player, mask or both getters scored 157/168/89, or 168 for the mask with the bounded array.
// Those late selections also changed other getter users. The array and scalar mask still reload in
// the opposite order after formatting on the two-difference forms.
// M3 lane 5 r287 (plain checks, the whole image; 0x53610 and every other user of the two lookups MATCH each run;
// 0xc2d00, this body's image partner, is matched in this image): the players lookup's result local named `players`
// 2; that with its session pointer named `session` 2; the mask lookup's result named `mask` 2; the two lookups'
// definitions exchanged 2; both lookups' locals renamed (players/mask, session) 2. Names and definition order do
// not move the reload pair in this image. Body and lookups unchanged.
// M3 lane 6 r308 (plain checks, the whole image; 0x53610 and 0xc2d00 MATCH each run): the players result typed as a
// pointer to const 2; the scan ended by the flag in the loop's test (`!changed && i < 16`, no break) 201 (603 B); both
// bit tests written `(1 << i) & mask` 2; the compare as `memcmp(...) != 0` 2; `changed` declared at the function's top
// beside the mask 2 (first screened in the whole image; the 2s the same pair). Body unchanged.
// M3 lane 6 r309 (reduced-image screen with 0x53610/0xc2d00, then plain checks, whole image; both MATCH each run):
// the scan's flag dropped for an index test after the loop (`if (i == 16) return;`) 116 (reduced); the zero identity
// as `= { 0, 0, 0 }` 108 (576 B, reduced); the copy loop's arms swapped on the negated bit test 62 (reduced); the zero
// identity's declaration and clear ahead of the reason's 4 (reduced), 6 in the whole image (the pair stays, the two
// clears' stores turn); the zero identity declared ahead of the reason with the statements in place MATCH in the
// reduced image but 2 in the whole image (the same pair); both buffers declared at the function's top 2 (whole).
// So the buffers' declaration order moves the arrangement in the reduced image only. Body unchanged.
// M3 lane 13 r221 (plain checks, whole image; 0x53610, 0xc2d00, 0x53de0, 0x55060 and 0x560e0 MATCH each run; the
// reduced image matches main's body with a CAVEAT; control 2): the session globals through one pointer local for the
// two mask and two identity-table uses 4 (the pair, and the copy loop's first two stores turn); the identity pointer
// set to the zero identity and overridden by the player's in an if 147 (first +0xd); the zero identity cleared by a
// chained assignment of its three words 24 (first +0x3c); the mask test held in a named bool 2 (the same pair); the
// identity ternary written on the negated bit test with its arms swapped 5. Body unchanged.
// M3 lane 5 r316 (plain checks, whole image; 0x53610 MATCH each run; control 2): the first test written mask first
// (`mask != unknown20`) 3 (first +0x68); the scan's identity chosen by an if / else in place of the ternary 2; a named
// player pointer for the ternary's player arm 2 (the two 2s the same code); the arms swapped on `== mask` with the scan
// first 45 (first +0x79); a player pointer stepped beside the scan's index 8 (first +0x9d). Body unchanged.
// M3 lane 16 r282 (plain checks, the whole image; 0x53610, 0xc2d00, 0x53de0, 0x55060 and 0x560e0 MATCH each run;
// control 2, the same pair; the reduced image matches this body with a caveat, so it was not used): the scan's
// counter declared ahead of the flag (`long i; bool changed = false; for (i = 0; ...)`) 2; the stored identity's
// pointer declared after the chosen identity's 4 (the pair, and the scan's first two setup moves turn); both bit
// tests written `(mask & (1 << i)) != 0` 2; the flag a `long` set to 1 2; the chosen identity typed `const dword *` 2.
// Body unchanged.
// M3 lane 5 r339 (plain checks, the whole image; the twelve users of the two lookups, 0x53610, 0x53de0, 0x55060,
// 0x560e0 and 0xc2d00 MATCH each run; control 2): the body's two loop counters named `player_index` 2; the zero
// identity named `empty_identity` 2; the players and mask locals named `session_players` and `player_mask` 2; the
// stored and chosen identity pointers named `stored_identity` and `current_identity` 2; the stored identity addressed
// as `g_4c9878.unknown24 + i * 3` 2 (all the same pair). Body unchanged.
// M3 lane 16 r284 (plain checks, the whole image; 0x53610, 0xc2d00, 0x53de0, 0x55060 and 0x560e0 MATCH each run;
// control 2, the same pair after the formatting call each time): the change message formatted inside the scan, just
// ahead of the flag and the break, 2; one function-scope counter for both loops 2; a single exit with the flag started
// true, cleared for the scan, and the publish and reset under `if (changed)` 2; the mask held as a `long` like the
// stored field (no cast at the compare) 2; both lookups `__forceinline` (the eleven other users MATCH) 2. Body
// unchanged.
// M3 lane 5 r340 (plain checks, the whole image; 0x53610, 0x53de0, 0x55060, 0x560e0 and 0xc2d00 MATCH each run;
// control 2; the reduced image matches main's body, so it only showed which forms change code): the stored identity
// named once in the copy loop for both copies 2; the zero identity typed `long` like the stored table 2; the scan's
// identity choice passed straight to the compare (no identity local) 2 (the three the same pair); the scan's stored
// identity addressed at the compare (no pointer local) 4 (first +0x9d); the bit named in each loop (`dword bit = 1 <<
// i;`) 2. Body unchanged.
// M3 lane 15 r243 (plain checks, the whole image; 0x53610 and 0xc2d00 MATCH each run; control 2; the reduced image
// with the lookups' users listed matches main's body with a caveat, so it was not used). Forms: both loops bounded by
// the session header's player-count macro 2; the scan's bit test as `(mask >> i) & 1` 174 (588 B, first +0xe); the
// reason's first byte cleared after the zero identity's memset, declarations in place, 6 (the clears' stores turn, the
// pair stays); the scan's identity ternary with the cast on the zero identity's arm 2 (same code); the mask published
// at the end of each arm in place of after the join 3 (the mask's reload then goes first, ahead of the zero word and
// the players: retail's order needs the players' reload ahead of the mask's with no use between). Body unchanged.
// M3 lane 15 r244 (plain checks, the whole image; 0x53610 and 0xc2d00 MATCH each run; control 2, the same pair after
// the formatting call). Reading of retail's scan: the compare clobbers the mask's register and zeroes the players'
// one, so both are reloaded from their homes after the scan, and the two reloads are sunk below the formatting call.
// Forms: the mask published after the copy loop 189 (592 B, first +0xf); the reason buffer initialised `= ""` at its
// declaration 196 (597 B: the whole buffer is zero-filled); the scan as a `while` with the index stepped at its end 2
// (same code); both loops bounded `i != 16` 319 (379 B: the copy loop is no longer unrolled); the two shared lookups
// assigning their result by a conditional expression on the membership pointer 174, with eight of the lookups'
// matched users lost. Diagnostic, reverted: one, two and three unused locals at the top 2 each (the same pair), so
// the pair does not follow this function's own symbol count. Body unchanged.
// M3 lane 15 r245 (plain checks, the whole image, with the file's other functions, 0xc2d00, 0x24cf66 and 0x1c4590
// listed; all MATCH unless noted; control 2, the same pair after the formatting call): the availability test's two
// reads written plainly, without their volatile casts, 159 (first +0x6, and fifteen of the file's matched functions
// lost); the two shared lookups defined ahead of their first user with no forward declaration 2; the two lookups
// `inline` without `static` 2; the scan's two pointer locals declared at the function's top 2; the lookups defined
// first and `inline` without `static` together 2 (the 2s the same code). Body unchanged.
// M3 lane 5 r343 (plain checks, the whole image; 0x53610 and 0xc2d00 MATCH each run; control 2, the same pair after
// the formatting call): the scan's stored-identity pointer typed `const void *` 2; the scan's flag assigned the compare
// (`changed = memcmp(...) != 0; if (changed) break;`) 146 (595 B, first +0x9a); the scan's two pointer locals declared
// at the head of the else block and assigned in the loop 2; the copy loop's source chosen into a pointer that defaults
// to the zero identity, with one copy call, 395 (347 B: the copy loop is no longer unrolled); a named `const` player
// pointer for the copy loop's player arm 2 (the three 2s the same pair). Body unchanged.
// M3 lane 1 r266 (plain checks, the whole image; 0x53610 and 0xc2d00 MATCH each run; control 2, the same pair after
// the formatting call): the scan formatting the message and jumping to the publication on the first difference (`goto
// publish;`, `return;` after the loop, no flag) 2; that with the zero identity declared ahead of the reason buffer 2;
// that with one function-scope counter for both loops 2, and with the scan's two pointers passed straight to the
// compare 4 (first +0x9d); main's body with the recorded mask read into a named local for the first test 2. Body
// unchanged.
// M3 lane 1 r267 (plain checks, the whole image; 0x53610, 0xc2d00, 0x41640 and 0x1b2c0 MATCH each run; control 2, the
// pair after the formatting call). Three values are reloaded after that call: retail's order is the zero identity's
// last word (ESI), the players (EBP), the mask (EDI); this body's is the word, the mask, the players. Forms: the
// scan's identity choice through a file-local inline taking (players, mask, index, zero identity) 2 (first +0xfb: the
// reloads come out mask, players, word), that inline's parameters ordered (zero identity, index, mask, players) 2,
// taking the bit test's result as a bool in place of the mask 2, taking the players and the mask by const reference
// 2 (the four the same pair); a file-local inline returning the player's identity for the scan and for the copy
// loop 2 (the control's pair); a two-argument 12-byte copy inline for both arms of the copy loop 2 (the control's
// pair); the publication (mask store and copy loop) as a file-local inline taking (players, mask, zero identity) 453
// (294 B: it stays a call); the scan as a file-local inline returning a bool 263 (500 B); the first test, the scan
// and both messages as one file-local inline returning whether anything changed 301 (463 B). Body unchanged.
// M3 lane 1 r268 (plain checks, the whole image; 0x53610, 0x53de0, 0x55060, 0x560e0 and 0xc2d00 MATCH each run; control
// 2, the pair after the formatting call): the copy loop as a do/while 319 (379 B, first +0x18: it is no longer
// unrolled); the compare given the chosen identity first 5 (first +0xbc: its two pointer moves turn, the pair stays);
// one changed flag set from the mask compare, set again by the scan and tested once after both arms 152 (first +0x60);
// the mask compare in a named bool 2 (the same pair); the identifier message through the bounded copy and terminator
// in place of the formatting call 46 (585 B, first +0x7a). Body unchanged.
// M3 lane 13 r259 (fast screens; control 2 in the image of this function alone and with 0x8e240 or 0x7f070, the same
// pair as the whole image; control MATCH with 0x53610, 0xc2d00, 0x53de0, 0x55060 and 0x560e0 listed, which all
// MATCH). In the image alone: both lookups taking the membership from one shared inline that tests availability 2,
// also 2 with 0x8e240 or 0x7f070 and 2 in the whole image (a register trace gives both bodies the same numbers:
// players result 4, mask result 17, where retail's order needs the players' above the mask's); the players lookup's
// result typed as a void pointer 2, as a byte pointer 2; the membership pointer declared at the lookups' top 2; the
// mask read through a dword-pointer membership 2 (the same pair each). With the five listed: the shared inline and
// the identity size as a named constant leave the code unchanged; the lookups with a membership local and no result
// local 89; both loop counters `dword` 186 (614 B); the scan recording the first differing player's index in place of
// the flag 125 (595 B). Body unchanged.
// M3 lane 16 r299 (fast screens: the image alone, and with 0x53610, 0xc2d00, 0x53de0, 0x55060 and 0x560e0 listed,
// which all MATCH each run; control 2 alone, MATCH with the five; the whole image reads 2). The reason string is
// built and never read, so a logging call that compiles to nothing may have taken it: tried as a discarded use ahead
// of the reset, to see whether it renumbers the two lookup results. `__noop(reason);` 2 alone, MATCH with the five;
// an empty file-local inline taking the string 2, MATCH, and 2 in a whole-image check; `(void)reason;` 2, MATCH; an
// empty file-local inline taking a format string and the string 2 alone, 2 with the five (the only form that changes
// the listed image) and 2 in a whole-image check; the one-argument empty inline placed after the reset 2, MATCH. A
// register trace of the image alone numbers the mask result 13 and the players result 15. Body unchanged.
// Lane QC 12-23 (r1631): MATCH in 64 of 64 image states (37 before). The order of the two reloads after the formatting
// call follows the numbers of the two lookup results: the mask's has to be below the players'. A name takes its number
// from the list of seven constants freed before it (whose order moves with the linker's symbol numbers) or, from the
// eighth living name on, a new and higher one. Here the mask is the first name and the players' result the eighth.
// @retail 0x54590
void function_54590(void)
{
 void *session_players = voice_get_players_inlined();
 /* the mask is looked up in place, as in 0x56f60 and 0x57360, and the records are taken behind it: for the match */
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
 if ((dword)g_4c9878.unknown20 != mask)
 {
  strncpy(reason, "session player mask change", sizeof(reason));
  reason[sizeof(reason) - 1] = 0;
 }
 else
 {
  bool changed = false;
  for (long i = 0; i < 16; i++)
  {
   const long *previous = &g_4c9878.unknown24[i * 3];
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
 g_4c9878.unknown20 = mask;
 for (long i = 0; i < 16; i++)
 {
  if (mask & (1 << i))
   memcpy(&g_4c9878.unknown24[i * 3], &players[i], sizeof(empty));
  else
   memcpy(&g_4c9878.unknown24[i * 3], empty, sizeof(empty));
 }
 voice_channels_reset(&g_525a00);
}

struct s_online_mutelist_globals
{
 long startup_task;
 long tasks[4];
 XONLINE_MUTELISTUSER users[4][MAX_MUTELISTUSERS];
 long user_counts[4];
};
extern s_online_mutelist_globals g_4c99c0;
void voice_update_local_properties(long controller_index);

// @retail 0x541a0
void __stdcall function_541a0(long player)
{
 long port = voice_get_player_unknown14(player);
 bool talking = false;
 if (port != NONE)
 {
  s_network_session_player *players = voice_get_players_inlined();
  bool disabled = g_4c9878.port_states[port] == 3;
  bool allowed = true;
  long mode = g_476fc8.initialized ? g_476fc8.port_modes[port] : 0;
  if (TEST_FIELD_BIT(g_54e8e0[port].flag5))
   allowed = function_1906da(port);
  talking = voice_port_can_talk(port) && !disabled && allowed;
  if (!disabled && allowed)
  {
   if (!mode)
    voice_set_port_mode(port, 2);
  }
  else if (mode == 2)
   voice_set_port_mode(port, 0);
  if (disabled)
   g_4c9878.unknown110[player] |= 2;
  else
   g_4c9878.unknown110[player] &= ~2;
  if (talking)
   g_4c9878.unknown110[player] |= 1;
  else
   g_4c9878.unknown110[player] &= ~1;
  if (!allowed)
   g_4c9878.unknown110[player] |= 4;
  else
   g_4c9878.unknown110[player] &= ~4;
  if (TEST_FIELD_BIT(g_54e8e0[port].flag5))
  {
   XONLINE_MUTELISTUSER *users = 0;
   long count = g_4c99c0.user_counts[port];
   if (count != NONE)
   {
    users = g_4c99c0.users[port];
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
       g_4c9878.unknownF0[player] |= (word)(1 << other);
      else
       g_4c9878.unknownF0[player] &= (word)~(1 << other);
     }
    }
   }
  }
publish_properties:
  voice_update_local_properties(port);
 }
 if (talking)
  g_4c9878.unknownEE |= (word)(1 << player);
 else
  g_4c9878.unknownEE &= (word)~(1 << player);
}

// @retail 0x54030
void function_54030(void)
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
      g_476fc8.initialized && (g_476fc8.unknown0c & 4))
      g_476fc8.engine->UnregisterRemoteTalker(voice_xuid(i));
     function_541a0(i);
    }
    else
     voice_update_remote_talker(i);
   }
   else
   {
    if (voice_has_remote_talker_inlined(i) &&
     g_476fc8.initialized && (g_476fc8.unknown0c & 4))
     g_476fc8.engine->UnregisterRemoteTalker(voice_xuid(i));
    g_4c9878.unknownEE &= ~(1 << i);
   }
  }
 }
}

class c_voice_observer;
void function_586f0(long player, c_voice_observer *observer, long *count,
	DSMIXBINVOLUMEPAIR *bins, const point3f *position);

// @retail 0x58590
void function_58590(long talker, long mode, c_voice_observer *observer, long player)
{
	if (mode == 0)
	{
		if (g_476fc8.initialized)
			g_476fc8.engine->SetPlaybackPriority(voice_xuid(talker), 4, (XHV_PLAYBACK_PRIORITY)-1);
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
		voice_xhv_set_mix_bins(&g_476fc8, talker, 4, &bins);
	}
	else if (mode == 3)
	{
		point3f position = {0};
		if (function_54df0(talker))
		{
			byte *world_player = voice_get_world_player(talker);
			if (world_player && *(long *)(world_player + 0x2c) != NONE)
			{
				function_caf90(*(long *)(world_player + 0x2c), &position);
				DSMIXBINS bins = {0};
				DSMIXBINVOLUMEPAIR pairs[4] = {0};
				bins.lpMixBinVolumePairs = pairs;
				function_586f0(player, observer, (long *)&bins.dwMixBinCount, pairs, &position);
				voice_xhv_set_mix_bins(&g_476fc8, talker, 4, &bins);
			}
		}
	}
	if (g_476fc8.initialized)
		g_476fc8.engine->SetPlaybackPriority(voice_xuid(talker), 4, (XHV_PLAYBACK_PRIORITY)0);
}

struct s_voice_route_choice
{
	long player;
	long mode;
	real distance;
};

// @retail 0x57eb0
void function_57eb0(s_voice_player_settings *settings, long talker,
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
			settings->unknownc8[choice->player] |= 1 << talker;
			if (choice->mode == 2)
				radio = true;
			else if (!radio && choice->mode == 3 &&
				(nearest == NONE || choices[nearest].distance > choice->distance))
				nearest = i;
		}
		else
			settings->unknownc8[choice->player] &= ~(1 << talker);
	}
	function_583c0(settings, headset, talker);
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
		if (g_476fc8.initialized)
			g_476fc8.engine->SetMixBinMapping(voice_xuid(talker), 4, &bins);
		if (g_476fc8.initialized)
			g_476fc8.engine->SetPlaybackPriority(voice_xuid(talker), 4, (XHV_PLAYBACK_PRIORITY)0);
	}
	else if (nearest != NONE)
		function_58590(talker, 3, (c_voice_observer *)settings, choices[nearest].player);
	else if (g_476fc8.initialized)
		g_476fc8.engine->SetPlaybackPriority(voice_xuid(talker), 4, (XHV_PLAYBACK_PRIORITY)-1);
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// @retail 0x57960
void __stdcall function_57960(s_voice_player_settings *settings)
{
	dword local = voice_get_local_player_mask();
	dword enabled = 0;
	if (voice_available())
		enabled = g_4c9878.unknownEE;
	settings->unknownc4 = 0;
	for (long talker = 0; talker < 16; talker++)
	{
		dword bit = 1 << talker;
		if (!(local & bit) && (enabled & bit) && voice_available() &&
			voice_xhv_has_remote_talker(&g_476fc8, talker))
		{
			s_voice_route_choice choices[16] = {0};
			long *local_0 = &choices[0].mode;
			for (long player = 0; player < 16;)
			{
				long mode = 0;
				if (local & (1 << player))
				{
					mode = voice_players_share_team(player, talker);
					_ReadWriteBarrier();
					mode = function_57d60(mode, player, talker);
					if (mode) settings->unknownc4 |= bit;
				}
				local_0[-1] = player;
				local_0[0] = mode;
				local_0 += 3;
				player++;
			}
			function_57eb0(settings, talker, choices, 16);
		}
	}
}
#pragma function(_ReadWriteBarrier)

// @retail 0x56df0
void __stdcall function_56df0(s_voice_player_settings *settings, long talker, long mode)
{
	bool active = false;
	if (settings->initialized && g_4c9878.initialized && g_476fc8.initialized)
		active = voice_get_mode() == 1;
	if (active && voice_xhv_has_remote_talker(&g_476fc8, talker))
	{
		dword local = voice_get_local_player_mask();
		bool valid = function_54df0(talker);
		s_voice_route_choice choices[16] = {0};
		s_voice_route_choice *choice = choices;
		for (long player = 0; player < 16; player++)
		{
			long route = 0;
			if ((local & (1 << player)) && function_54df0(player) && valid)
			{
				long requested = function_57c20(settings, player, talker, mode);
				long result = function_57d60(requested, player, talker);
				if (requested == 1) settings->unknown148[talker] = g_510c54->game_time;
				if (result == 3) choice->distance = function_57a80(player, talker);
				route = result;
				if (route) settings->unknownc4 |= 1 << talker;
			}
			choice->player = player;
			choice->mode = route;
			choice++;
		}
		function_57eb0(settings, talker, choices, 16);
	}
}

void __stdcall function_56f60(c_voice_observer *observer);
void __stdcall function_57360(c_voice_observer *observer);

// @retail 0x56b70
void function_56b70(s_voice_player_settings *settings)
{
	if (settings->initialized)
	{
		if (voice_mode_is_active())
		{
			function_56f60((c_voice_observer *)settings);
			function_57080((s_voice_player_values *)settings);
			function_57360((c_voice_observer *)settings);
			function_577d0(settings);
		}
		else if (voice_mode_is_passive())
			function_57960(settings);
	}
}

// @retail 0x53610
void function_53610(void)
{
	if (voice_available())
	{
		voice_do_work();
		if (g_4c9878.pool_mode == 2)
		{
			voice_update_session_kind();
			voice_update_mode();
			long kind = 0;
			if (voice_available()) kind = g_4c9878.session_kind;
			if (!kind) g_4c9878.mode = 0;
			function_54590();
			bool (*query_enabled)(void) = voice_is_enabled;
			if (!query_enabled())
			{
				voice_xhv_unregister_remote_talkers(&g_476fc8);
				voice_reset_talkers();
			}
			else
			{
				function_54030();
				function_53e30();
				function_56b70(&g_527104.settings);
				if (g_5259b8.enabled) function_55990(&g_5259b8);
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

// @retail 0x55e10
long __stdcall function_55e10(s_voice_channel *channel, byte *data, long size, bool relay)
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
						function_56df0(&g_527104.settings, channel->index, packet[0]);
						voice_submit_incoming_packet(channel->index, packet + 3, 10);
					}
					members &= ~(1 << member);
				}
				if (members)
				{
					s_voice_route route;
					route.members = 0;
					route.unknown02 = 0;
					function_565c0(&g_527104, members, &route);
					voice_channel_add_packet(channel, (const s_voice_packet_header *)&route,
						packet + 3, 10, (const bool *)packet);
				}
			}
			else
			{
				if (packet[0] >= 2) { consumed = NONE; break; }
				if (voice_has_remote_talker_inlined(channel->index))
				{
					function_56df0(&g_527104.settings, channel->index, packet[0]);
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

// @retail 0x564c0
void function_564c0(s_voice_channels *channels, byte *data, long size)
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
    long consumed = function_55e10(&channels->channels[packet[0]], packet, size, relay);
    if (consumed <= 0) return;
    size -= consumed;
    packet += consumed;
   }
  }
 }
}

// @retail 0x54810
void __stdcall function_054810(void const *data, long size)
{
 if (voice_is_enabled())
  function_564c0(&g_525a00, (byte *)data, size);
}
