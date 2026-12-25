/* port: the voice engine: who can talk, the order of a remote talker's frames,
   and voice mail (README.md, "The native families"). */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* ---- voice: the engine ------------------------------------------------

   The game creates one engine (voice_xhv_create 0x55810) once the sound
   layer has its effects image, and from then on runs it every frame
   (voice_do_work 0x53580, from the voice update voice_run_frame 0x53610).
   Natively the engine keeps what the game tells it and makes the game's
   callbacks; the headset itself is the host side's (online_host.h). What
   the callers named here need, and get:

   - A port with a headset reports "inserted" (voice_xhv_create reads it
     once into communicator_present; a later change comes through the
     game's CommunicatorStatusUpdate callback, 0x555b0, made from DoWork).
     The game then marks its player as one that can talk
     (voice_port_can_talk 0x536b0, voice_update_local_talker 0x541a0) and publishes
     that with the player's properties; without a headset nothing below
     happens, as offline.
   - Every other machine then registers that player as a remote talker
     (voice_update_remote_talker 0x54410, by the player's index as the id)
     after asking for the list (voice_xhv_has_remote_talker 0x55130: up to
     30 ids, compared with XOnlineAreUsersIdentical). The list is what was
     registered, whole ids. Registering fails when the list is full (the
     count the game gave at creation, 15, or 30); unregistering never
     fails.
   - DoWork hands the game each frame the headset has ready, one call of
     LocalChatDataReady (0x555f0) a frame, 10 bytes each: the game takes no
     other size (voice_channels_add_packet 0x56130). The game routes it to
     the members its player talks to and queues it on the player's channel
     (voice_send_local_chat_data 0x53a20); its own network sends it. At most
     port_voice_frames_a_call frames go in one DoWork, since the game's
     queue for a channel holds 15 between two sends and empties itself at
     the 16th (voice_channel_add_packet 0x55b40).
   - The 10 bytes are the engine's own: the game copies them whole and
     sends nothing with them that counts (a packet holds, for each frame,
     one byte of the game's, a two-byte mask on the way to the host, and
     the 10 bytes: voice_channel_write_entries 0x55c40). The first byte is the engine's
     running number for the port (it wraps at 256); the other nine are the
     headset's (PORT_VOICE_HEADSET_SIZE).
   - The far end's game hands each frame to SubmitIncomingVoicePacket
     (voice_xhv_submit_packet 0x553b0, from voice_channel_read_entries 0x55e10), only
     for a registered talker. The engine passes the headset's nine bytes
     on in the talker's order and succeeds; for an unknown talker or
     another size it fails, which the game only notes.
   - The order. With three machines or more the game sends some members'
     frames itself and leaves others to the host to relay, and a few of a
     talker's frames come after later ones (measured with three and four
     machines: up to 7 numbers and 84 ms behind, the time of one of the
     game's sends, about 12 a second). So the engine keeps, for each remote
     talker, the number the headset plays next. A frame that comes early
     waits, at most port_voice_hold - 1 of them (room for a whole queue of
     the game's), until the ones before it have come, or until one of them
     has waited port_voice_wait_milliseconds (about two sends) or the
     headset has less than port_voice_left_least milliseconds of the talk
     left to play; then the missing numbers are given up, and the headset
     is told of each. Frames that come in order never wait.
     A frame whose place has gone is dropped. The first frame, the first
     after port_voice_silence_milliseconds without one, and a frame the
     game's out-of-sync distance or more away from the expected number
     (dwOutOfSyncThreshold, 32 from voice_xhv_get_runtime_parameters
     0x55780; the port's reading of it) begin a new run: a talker's game
     sends a listener only the frames meant for it, in a game only while
     the listener is in reach, so the numbers jump.
   - IsTalking (voice_xhv_is_talking 0x551c0, behind the game's talker
     marks, voice_player_is_speaking 0x53750) is true while a talker's last frame
     came no more than port_voice_talking_milliseconds ago.
   - The speakers are port 4: the game turns a talker on them
     with playback priority 0 and off with -1, and gives the talker's mix
     bins for them (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix 0x58590). The
     engine passes both to the host side (port_voice_speakers_enable,
     port_voice_speakers_route), which feeds every frame of speech it is
     handed (port_voice_play) to the sound device's voice source; that
     plays a talker only while it is on. The headsets are ports 0 to 3,
     turned on and off in the same way (voice_talker_set_headset_listeners
     0x583c0, port_voice_headset_enable): in a map a talker near by comes from
     the speakers alone, and one by radio from the headset alone.
   - The processing modes are the game's own table (g_voice_processing_mode_table), four
     pointers the engine only gets back. The console's library has an
     object of its own behind each; a build from source fills the table
     with four that only stand for them (src/view_limits.cpp). So the
     engine reads nothing behind a mode: it keeps every one as given,
     succeeds, and leaves the decision to the game, which drops a port's
     frames itself when the port is off or not allowed (voice_send_local_chat_data
     tests the player's flags before it routes).
   - Voice mail, for the voice message screen (record 0x2c9532,
     stop_recording 0x2c95ac, play 0x2c961d). VoiceMailRecord takes the
     port's headset frames into the game's buffer (0x499a bytes, the
     message's) in place of chat, up to the longest time the game gives
     (15000 ms) of frames or the buffer's end, or until that time and
     port_voice_mail_grace_milliseconds more have gone by (a headset that
     gives nothing while nobody talks). Then, or at VoiceMailStop, it writes
     the buffer's header and makes VoiceMailDataReady (0x55640) with the
     time recorded in milliseconds (the screen's bar is that time over
     15000, update_progress 0x2c9482) and the size; that clears
     voice_mail_active. The game sets the pointers that callback writes
     through only after VoiceMailRecord returns
     (voice_xhv_record_voice_mail 0x55520), so the callback never comes
     from VoiceMailRecord itself. At a stop the game clears the flag
     itself before it waits (voice_mail_stop_if_present 0x539e0) and then
     plays the size the callback wrote, so that callback comes from
     within VoiceMailStop.
     The buffer is a RIFF file, since the game checks "RIFF", "WAVE" and
     "fmt " at 0, 8 and 12 before it plays or sends one
     (voice_data_is_wave 0x53db0, voice_xhv_play_voice_mail 0x554c0): a
     fmt chunk that names the port's own frame format, then a data chunk
     of the headset's nine-byte frames, one for every 20 ms.
     VoiceMailPlay hands such a buffer's frames to the host side, one for
     every 20 ms from DoWork, on the port's headset or, when the game
     forces it (a port that cannot talk, voice_play_voice_mail 0x538e0),
     on the speakers, and makes VoiceMailStopped (0x55680) at the end or
     at VoiceMailStop. A buffer in any other format (a message made
     elsewhere) fails, as offline, and the game then never marks the port
     as playing. */

const int port_voice_remote_room = 30;
const unsigned int port_voice_talking_milliseconds = 250;
const int port_voice_frames_a_call = 8;
const int port_voice_hold = 16;
const unsigned int port_voice_wait_milliseconds = 200;
const int port_voice_left_least = 60;
const unsigned int port_voice_silence_milliseconds = 500;
const int port_voice_sync_default = 32;
/* a talker's frames are 20 ms apart, but a datagram holds about 46 of them
   and each costs the host's decoder its time, so a talker gets no more
   played than one for each 20 ms that went by, with this many saved up (a
   little over 10 seconds: a long stop of the game loses nothing the
   headset would still play) */
const int port_voice_burst = 512;

/* the voice mail buffer: a RIFF file of PORT_VOICE_HEADSET_SIZE-byte
   frames, one for every PORT_VOICE_FRAME_MILLISECONDS; the format word
   is the port's own and names that frame format */
const unsigned int port_voice_mail_format = 0x7076;
const DWORD port_voice_mail_header = 44;
/* a recording also ends when its longest time and this much more have
   gone by, with what it has: a headset gives frames only while someone
   talks */
const unsigned int port_voice_mail_grace_milliseconds = 250;

enum port_voice_mail_state
{
	port_voice_mail_none,
	port_voice_mail_recording,
	port_voice_mail_playing
};

struct port_voice_mail
{
	port_voice_mail_state state;
	BYTE *buffer;              /* recording: the game's buffer */
	DWORD limit;               /* recording: the most frames it may take */
	DWORD timeout;             /* recording time with grace, in milliseconds */
	const BYTE *frames;        /* playing: the first frame of the buffer */
	DWORD count;               /* frames recorded, or frames to play */
	DWORD played;
	unsigned int start;        /* the host's clock when it began */
	int speakers;
};

struct port_voice_local
{
	bool registered;
	bool headset;              /* what the game was last told */
	unsigned char number;      /* the running number of the port's next frame */
	port_voice_mail mail;
};

struct port_voice_remote
{
	bool used;
	bool heard;                /* a frame has come since it was registered */
	bool running;              /* next is the number the headset plays next */
	unsigned char next;
	XUID xuid;
	unsigned int last_frame;   /* the host's clock at its last frame */
	int credit;                /* frames it may still have played now (port_voice_burst) */
	unsigned int credit_time;  /* the host's clock up to which they are counted */
	int held;                  /* frames that wait for an earlier one */
	bool waiting[port_voice_hold];   /* by number, modulo port_voice_hold */
	unsigned char number[port_voice_hold];
	unsigned int since[port_voice_hold];
	unsigned char frame[port_voice_hold][PORT_VOICE_HEADSET_SIZE];
	port_voice_order order;
};

struct port_voice_state
{
	ITitleXHV *callback;
	DWORD remote_room;
	int sync;
	port_voice_local local[PORT_VOICE_PORTS];
	port_voice_remote remote[port_voice_remote_room];
};

static port_voice_state port_voice;
static XHVEngine port_voice_engine;

static port_voice_remote *port_voice_find(const XUID *xuid)
{
	for (int i = 0; i < port_voice_remote_room; i++)
	{
		if (port_voice.remote[i].used && XOnlineAreUsersIdentical(&port_voice.remote[i].xuid, xuid))
			return &port_voice.remote[i];
	}
	return NULL;
}

/* whether a talker's next frame may be played (port_voice_burst) */
static bool port_voice_credit(port_voice_remote *entry, unsigned int now)
{
	unsigned int earned = (now - entry->credit_time) / PORT_VOICE_FRAME_MILLISECONDS;
	if (earned >= (unsigned int)(port_voice_burst - entry->credit))
	{
		entry->credit = port_voice_burst;
		entry->credit_time = now;
	}
	else
	{
		entry->credit += (int)earned;
		entry->credit_time += earned * PORT_VOICE_FRAME_MILLISECONDS;
	}
	if (entry->credit <= 0)
		return false;
	entry->credit--;
	return true;
}

/* ---- the order of a remote talker's frames ---- */

/* frame NULL: the number was given up */
static void port_voice_out(port_voice_remote *entry, const unsigned char *frame)
{
	port_voice_play((unsigned int)entry->xuid.qwUserID, frame);
}

/* the frames that wait from the next number on go out while they follow
   each other */
static void port_voice_follow(port_voice_remote *entry)
{
	for (;;)
	{
		int slot = entry->next % port_voice_hold;
		if (!entry->waiting[slot] || entry->number[slot] != entry->next)
			return;
		entry->waiting[slot] = false;
		entry->held--;
		port_voice_out(entry, entry->frame[slot]);
		entry->next++;
	}
}

/* the numbers missing before the first frame that waits are given up, and
   the frames from there go out while they follow each other */
static void port_voice_skip(port_voice_remote *entry)
{
	for (int i = 0; entry->held > 0 && i < port_voice_hold; i++)
	{
		int slot = entry->next % port_voice_hold;
		if (entry->waiting[slot] && entry->number[slot] == entry->next)
			break;
		entry->order.given_up++;
		port_voice_out(entry, NULL);
		entry->next++;
	}
	port_voice_follow(entry);
}

/* everything that waits goes out in order (before a new run) */
static void port_voice_drain(port_voice_remote *entry)
{
	for (int i = 0; entry->held > 0 && i < port_voice_hold; i++)
		port_voice_skip(entry);
}

/* frames that have waited long enough for a missing one stop waiting: when
   the headset is about to run out of the talk's sound, so a lost frame
   makes no pause, or, when it plays none, after the fixed time */
static void port_voice_wait_out(port_voice_remote *entry, unsigned int now)
{
	while (entry->held > 0)
	{
		int left = port_voice_left((unsigned int)entry->xuid.qwUserID);
		if (left >= 0 && left < port_voice_left_least)
		{
			port_voice_skip(entry);
			continue;
		}
		unsigned int longest = 0;
		for (int slot = 0; slot < port_voice_hold; slot++)
		{
			if (entry->waiting[slot] && now - entry->since[slot] > longest)
				longest = now - entry->since[slot];
		}
		if (longest < port_voice_wait_milliseconds)
			return;
		port_voice_skip(entry);
	}
}

static void port_voice_take(port_voice_remote *entry, unsigned char number, const unsigned char *frame, unsigned int now)
{
	int distance = (signed char)(unsigned char)(number - entry->next);
	if (!entry->running || now - entry->last_frame > port_voice_silence_milliseconds ||
		distance >= port_voice.sync || -distance >= port_voice.sync)
	{
		port_voice_drain(entry);
		entry->running = true;
		entry->next = number;
		entry->order.runs++;
		distance = 0;
	}
	if (distance < 0)
	{
		/* its place has gone */
		entry->order.late++;
		return;
	}
	while (distance >= port_voice_hold)
	{
		/* too early to wait: the oldest place goes, played or given up */
		int slot = entry->next % port_voice_hold;
		if (entry->waiting[slot] && entry->number[slot] == entry->next)
		{
			entry->waiting[slot] = false;
			entry->held--;
			port_voice_out(entry, entry->frame[slot]);
		}
		else
		{
			entry->order.given_up++;
			port_voice_out(entry, NULL);
		}
		entry->next++;
		distance--;
	}
	if (distance == 0)
	{
		port_voice_out(entry, frame);
		entry->next++;
		port_voice_follow(entry);
		return;
	}
	int slot = number % port_voice_hold;
	if (entry->waiting[slot])
	{
		/* the same number again */
		entry->order.late++;
		return;
	}
	entry->waiting[slot] = true;
	entry->number[slot] = number;
	entry->since[slot] = now;
	memcpy(entry->frame[slot], frame, PORT_VOICE_HEADSET_SIZE);
	entry->held++;
	entry->order.held++;
	port_voice_follow(entry);
}

/* ---- voice mail ---- */

static void port_voice_put16(BYTE *out, unsigned int value)
{
	out[0] = (BYTE)value;
	out[1] = (BYTE)(value >> 8);
}

static unsigned int port_voice_get16(const BYTE *in)
{
	return in[0] | (unsigned int)in[1] << 8;
}

/* the recording ends: the header goes in and the game hears how long and
   how big it is */
static void port_voice_mail_finish(DWORD port)
{
	port_voice_mail *mail = &port_voice.local[port].mail;
	BYTE *out = mail->buffer;
	DWORD data = mail->count * PORT_VOICE_HEADSET_SIZE;
	memcpy(out, "RIFF", 4);
	port_put32(out + 4, port_voice_mail_header - 8 + data);
	memcpy(out + 8, "WAVE", 4);
	memcpy(out + 12, "fmt ", 4);
	port_put32(out + 16, 16);
	port_voice_put16(out + 20, port_voice_mail_format);
	port_voice_put16(out + 22, 1);
	port_put32(out + 24, 1000 / PORT_VOICE_FRAME_MILLISECONDS);
	port_put32(out + 28, PORT_VOICE_HEADSET_SIZE * (1000 / PORT_VOICE_FRAME_MILLISECONDS));
	port_voice_put16(out + 32, PORT_VOICE_HEADSET_SIZE);
	port_voice_put16(out + 34, 0);
	memcpy(out + 36, "data", 4);
	port_put32(out + 40, data);
	DWORD count = mail->count;
	memset(mail, 0, sizeof(*mail));
	if (port_voice.callback)
		port_voice.callback->VoiceMailDataReady(port, count * PORT_VOICE_FRAME_MILLISECONDS, port_voice_mail_header + data);
}

/* the frames of a buffer in the port's own format: false for any other */
static bool port_voice_mail_read(const BYTE *data, DWORD size, const BYTE **frames, DWORD *count)
{
	if (size < port_voice_mail_header || memcmp(data, "RIFF", 4) || memcmp(data + 8, "WAVE", 4) || memcmp(data + 12, "fmt ", 4))
		return false;
	DWORD format_size = port_get32(data + 16);
	if (format_size < 16 || format_size > size - 20 ||
		port_voice_get16(data + 20) != port_voice_mail_format || port_voice_get16(data + 32) != PORT_VOICE_HEADSET_SIZE)
		return false;
	DWORD at = 20 + format_size + (format_size & 1);
	while (at <= size - 8 && size >= 8)
	{
		DWORD chunk = port_get32(data + at + 4);
		if (!memcmp(data + at, "data", 4))
		{
			if (chunk > size - at - 8)
				chunk = size - at - 8;
			*frames = data + at + 8;
			*count = chunk / PORT_VOICE_HEADSET_SIZE;
			return true;
		}
		if (chunk > size - at - 8)
			return false;
		at += 8 + chunk + (chunk & 1);
	}
	return false;
}

/* a playback ends, and the game hears so */
static void port_voice_mail_stopped(DWORD port)
{
	memset(&port_voice.local[port].mail, 0, sizeof(port_voice.local[port].mail));
	if (port_voice.callback)
		port_voice.callback->VoiceMailStopped(port);
}

/* the frames of a playback that are due go out */
static void port_voice_mail_play(DWORD port, unsigned int now)
{
	port_voice_mail *mail = &port_voice.local[port].mail;
	unsigned int elapsed = now - mail->start;
	while (mail->played < mail->count && elapsed >= mail->played * PORT_VOICE_FRAME_MILLISECONDS)
	{
		port_voice_play_mail((int)port, mail->speakers, mail->frames + mail->played * PORT_VOICE_HEADSET_SIZE);
		mail->played++;
	}
	if (mail->played >= mail->count && elapsed >= mail->count * PORT_VOICE_FRAME_MILLISECONDS)
		port_voice_mail_stopped(port);
}

extern "C" int PORT_NET_CALL port_voice_order_of(unsigned int talker, port_voice_order *order)
{
	XUID xuid;
	memset(&xuid, 0, sizeof(xuid));
	xuid.qwUserID = talker;
	port_voice_remote *entry = port_voice_find(&xuid);
	if (!entry)
		return -1;
	*order = entry->order;
	return 0;
}

HRESULT __stdcall XHVEngineCreate(XHV_RUNTIME_PARAMS *parameters, XHVEngine **engine)
{
	memset(&port_voice, 0, sizeof(port_voice));
	port_voice.sync = port_voice_sync_default;
	for (int port = 0; port < PORT_VOICE_PORTS; port++)
		port_voice_mask(port, XHV_VOICE_MASK_PARAM_DISABLED, XHV_VOICE_MASK_PARAM_DISABLED);
	if (parameters)
	{
		port_voice.remote_room = parameters->dwMaxRemoteTalkers;
		if (parameters->dwOutOfSyncThreshold >= (DWORD)port_voice_hold && parameters->dwOutOfSyncThreshold <= 128)
			port_voice.sync = (int)parameters->dwOutOfSyncThreshold;
	}
	if (port_voice.remote_room > (DWORD)port_voice_remote_room)
		port_voice.remote_room = port_voice_remote_room;
	*engine = &port_voice_engine;
	return S_OK;
}

HRESULT __stdcall XHVEngine::EnableProcessingMode(XHV_PROCESSING_MODE mode) { (void)mode; return S_OK; }

HRESULT __stdcall XHVEngine::SetCallbackInterface(ITitleXHV *callback)
{
	port_voice.callback = callback;
	return S_OK;
}

HRESULT __stdcall XHVEngine::SetMaxPlaybackStreamsCount(DWORD count)
{
	(void)count;
	return S_OK;
}

HRESULT __stdcall XHVEngine::RegisterLocalTalker(DWORD port)
{
	if (port >= PORT_VOICE_PORTS)
		return E_FAIL;
	port_voice.local[port].registered = true;
	port_voice.local[port].headset = port_voice_headset((int)port) != 0;
	return S_OK;
}

HRESULT __stdcall XHVEngine::UnregisterLocalTalker(DWORD port)
{
	if (port >= PORT_VOICE_PORTS)
		return E_FAIL;
	port_voice.local[port].registered = false;
	return S_OK;
}

HRESULT __stdcall XHVEngine::SetProcessingMode(DWORD port, XHV_PROCESSING_MODE mode)
{
	if (port >= PORT_VOICE_PORTS)
		return E_FAIL;
	(void)mode;
	return S_OK;
}

HRESULT __stdcall XHVEngine::GetLocalTalkerStatus(DWORD port, XHV_LOCAL_TALKER_STATUS *status)
{
	bool headset = port < PORT_VOICE_PORTS && port_voice_headset((int)port) != 0;
	if (port < PORT_VOICE_PORTS)
		port_voice.local[port].headset = headset;
	status->communicatorStatus = headset ? XHV_VOICE_COMMUNICATOR_STATUS_INSERTED : XHV_VOICE_COMMUNICATOR_STATUS_REMOVED;
	return S_OK;
}

HRESULT __stdcall XHVEngine::GetRemoteTalkers(DWORD *count, XUID *talkers)
{
	DWORD found = 0;
	for (int i = 0; i < port_voice_remote_room; i++)
	{
		if (port_voice.remote[i].used)
			talkers[found++] = port_voice.remote[i].xuid;
	}
	*count = found;
	return S_OK;
}

HRESULT __stdcall XHVEngine::RegisterRemoteTalker(XUID xuid)
{
	if (port_voice_find(&xuid))
		return S_OK;
	DWORD used = 0;
	port_voice_remote *free_entry = NULL;
	for (int i = 0; i < port_voice_remote_room; i++)
	{
		if (port_voice.remote[i].used)
			used++;
		else if (!free_entry)
			free_entry = &port_voice.remote[i];
	}
	if (!free_entry || used >= port_voice.remote_room)
		return E_FAIL;
	memset(free_entry, 0, sizeof(*free_entry));
	free_entry->used = true;
	free_entry->xuid = xuid;
	free_entry->credit = port_voice_burst;
	free_entry->credit_time = port_net_milliseconds();
	port_voice_headset_anew((unsigned int)xuid.qwUserID);
	return S_OK;
}

HRESULT __stdcall XHVEngine::UnregisterRemoteTalker(XUID xuid)
{
	/* what still waits is not played */
	port_voice_remote *entry = port_voice_find(&xuid);
	if (entry)
		entry->used = false;
	return S_OK;
}

BOOL __stdcall XHVEngine::IsTalking(XUID xuid)
{
	port_voice_remote *entry = port_voice_find(&xuid);
	return entry && entry->heard &&
		port_net_milliseconds() - entry->last_frame <= port_voice_talking_milliseconds;
}

HRESULT __stdcall XHVEngine::SetVoiceMask(DWORD port, const XHV_VOICE_MASK *mask)
{
	if (port >= PORT_VOICE_PORTS || !mask)
		return E_FAIL;
	port_voice_mask((int)port, mask->fPitchScale, mask->fWhisperValue);
	return S_OK;
}

/* the speakers are port 4 (PORT_VOICE_SPEAKERS): the game gives a
   talker's mix bins for them (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix
   0x58590, voice_talker_set_headset_listeners), and the host side passes them on to the
   sound device's voice source; a headset's port has no bins of its own.
   The talker is the id's low dword, the player's index (voice_xuid) */
HRESULT __stdcall XHVEngine::SetMixBinMapping(XUID xuid, DWORD port, const void *bins)
{
	if (port == PORT_VOICE_SPEAKERS)
		port_voice_speakers_route((unsigned int)xuid.qwUserID, bins);
	return S_OK;
}

/* the game turns a talker on with priority 0 and off with -1, on a
   headset's port or on the speakers (port 4); the speakers' word goes to
   the sound device's voice source, and a headset's to the earpiece: each
   plays the talker only while it is on there */
HRESULT __stdcall XHVEngine::SetPlaybackPriority(XUID xuid, DWORD port, XHV_PLAYBACK_PRIORITY priority)
{
	bool on = priority != (XHV_PLAYBACK_PRIORITY)-1;
	if (port == PORT_VOICE_SPEAKERS)
		port_voice_speakers_enable((unsigned int)xuid.qwUserID, on);
	else
		port_voice_headset_enable((unsigned int)xuid.qwUserID, (int)port, on);
	return S_OK;
}

HRESULT __stdcall XHVEngine::SubmitIncomingVoicePacket(XUID xuid, void *data, DWORD size)
{
	port_voice_remote *entry = port_voice_find(&xuid);
	if (!entry || !data || size != PORT_VOICE_FRAME_SIZE)
		return E_FAIL;
	unsigned int now = port_net_milliseconds();
	const unsigned char *frame = (const unsigned char *)data;
	if (!port_voice_credit(entry, now))
		return S_OK;                       /* taken, and not played */
	port_voice_wait_out(entry, now);
	port_voice_take(entry, frame[0], frame + 1, now);
	entry->heard = true;
	entry->last_frame = now;
	return S_OK;
}

HRESULT __stdcall XHVEngine::VoiceMailPlay(DWORD port, DWORD size, const BYTE *data, BOOL force)
{
	const BYTE *frames;
	DWORD count;
	if (port >= PORT_VOICE_PORTS || !data || (!force && !port_voice_headset((int)port)) ||
		!port_voice_mail_read(data, size, &frames, &count))
		return E_FAIL;
	port_voice_mail *mail = &port_voice.local[port].mail;
	if (mail->state == port_voice_mail_recording)
		return E_FAIL;
	if (mail->state == port_voice_mail_playing)
		port_voice_mail_stopped(port);     /* a new playback ends the one under way */
	mail->state = port_voice_mail_playing;
	mail->frames = frames;
	mail->count = count;
	mail->played = 0;
	mail->start = port_net_milliseconds();
	mail->speakers = force != FALSE;
	return S_OK;
}

HRESULT __stdcall XHVEngine::VoiceMailRecord(DWORD port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer)
{
	if (port >= PORT_VOICE_PORTS || !buffer || buffer_size < port_voice_mail_header + PORT_VOICE_HEADSET_SIZE ||
		!port_voice_headset((int)port) || port_voice.local[port].mail.state != port_voice_mail_none)
		return E_FAIL;
	port_voice_mail *mail = &port_voice.local[port].mail;
	DWORD room = (buffer_size - port_voice_mail_header) / PORT_VOICE_HEADSET_SIZE;
	memset(mail, 0, sizeof(*mail));
	mail->state = port_voice_mail_recording;
	mail->buffer = buffer;
	mail->limit = maximum_time / PORT_VOICE_FRAME_MILLISECONDS;
	if (mail->limit > room)
		mail->limit = room;
	mail->timeout = maximum_time;
	if (maximum_time <= 0xffffffffu - port_voice_mail_grace_milliseconds)
		mail->timeout += port_voice_mail_grace_milliseconds;
	mail->start = port_net_milliseconds();
	return S_OK;
}

HRESULT __stdcall XHVEngine::VoiceMailStop(DWORD port)
{
	if (port >= PORT_VOICE_PORTS)
		return S_OK;
	port_voice_mail *mail = &port_voice.local[port].mail;
	if (mail->state == port_voice_mail_recording)
		port_voice_mail_finish(port);
	else if (mail->state == port_voice_mail_playing)
		port_voice_mail_stopped(port);
	return S_OK;
}

HRESULT __stdcall XHVEngine::DoWork(void)
{
	unsigned int now = port_net_milliseconds();
	for (int port = 0; port < PORT_VOICE_PORTS; port++)
	{
		port_voice_local *local = &port_voice.local[port];
		if (local->registered)
		{
			bool headset = port_voice_headset(port) != 0;
			if (headset != local->headset)
			{
				local->headset = headset;
				if (port_voice.callback)
					port_voice.callback->CommunicatorStatusUpdate(port, headset ?
						XHV_VOICE_COMMUNICATOR_STATUS_INSERTED : XHV_VOICE_COMMUNICATOR_STATUS_REMOVED);
			}
			unsigned char frame[PORT_VOICE_FRAME_SIZE];
			for (int i = 0; headset && i < port_voice_frames_a_call && port_voice_capture(port, frame + 1); i++)
			{
				port_voice_mail *mail = &local->mail;
				if (mail->state == port_voice_mail_recording)
				{
					if (mail->count >= mail->limit)
						break;
					memcpy(mail->buffer + port_voice_mail_header + mail->count * PORT_VOICE_HEADSET_SIZE, frame + 1, PORT_VOICE_HEADSET_SIZE);
					mail->count++;
					if (mail->count >= mail->limit)
						port_voice_mail_finish((DWORD)port);
					continue;
				}
				frame[0] = local->number++;
				if (port_voice.callback)
					port_voice.callback->LocalChatDataReady(port, PORT_VOICE_FRAME_SIZE, frame);
			}
		}
		if (local->mail.state == port_voice_mail_recording && (local->mail.count >= local->mail.limit ||
			now - local->mail.start >= local->mail.timeout))
			port_voice_mail_finish((DWORD)port);
		if (local->mail.state == port_voice_mail_playing)
			port_voice_mail_play((DWORD)port, now);
	}
	for (int i = 0; i < port_voice_remote_room; i++)
	{
		if (port_voice.remote[i].used)
			port_voice_wait_out(&port_voice.remote[i], now);
	}
	return S_OK;
}

unsigned long __stdcall XHVEngine::Release(void)
{
	memset(&port_voice, 0, sizeof(port_voice));
	return 0;
}

#endif
