/* port: the voice engine, which the game makes as needed (voice_xhv_create 0x55810)
   and runs in each network update while active (voice_do_work 0x53580): which ports can talk, the
   talkers of other PCs and the order of their frames, and voice mail. The sound
   itself is the host side's (online_host.h, "the headset" and "the speakers").
   port/platform/xhv.h says what the game needs of each answer.

   Start with XHVEngine::DoWork for local chat, headset changes and voice
   mail. For a frame from another PC, follow SubmitIncomingVoicePacket
   into port_voice_take to see how the engine puts frames in order.

   A frame is 10 bytes for 20 ms of talk: the one size that the game queues
   (voice_channels_add_packet 0x56130), and it sends them whole. The first byte
   is the engine's running number for the port, which comes round at 256. The
   other nine are the headset's (PORT_VOICE_HEADSET_SIZE). The game supplies no
   sequence number of its own. voice_channel_write_entries (0x55c40) puts only
   a radio flag and, for packets to the relay, a two-byte destination mask
   before each frame. */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"
#include "voice_codec.h"

/* ---- the numbers the engine goes by ---- */

/* the most talkers of other PCs: the game's lists of them have room for 30 ids
   (voice_xhv_has_remote_talker 0x55130) */
const int port_voice_remote_room = 30;
/* the most frames of a port that go to the game in one DoWork. The game's queue
   for a channel holds 15 between two sends and empties itself at the 16th
   (voice_channel_add_packet 0x55b40) */
const int port_voice_frames_a_call = 8;

/* These constants control the order of a remote talker's frames.
   The queue has room for a frame up to 15 numbers ahead of the next one.
   The game's own queue holds at most 15 frames. */
const int port_voice_hold = 16;
/* Once a frame waits this long for an earlier frame, the engine skips
   the gap at its next check. It checks when a frame arrives and in DoWork.
   The game sends about twice in that time. */
const unsigned int port_voice_wait_milliseconds = 200;
/* Stop waiting sooner if the active talk has fewer than this many
   milliseconds left to play. */
const int port_voice_left_least = 60;
/* A pause in arrivals and a jump in frame numbers are separate cases. */
const unsigned int port_voice_silence_milliseconds = 500;
const int port_voice_sync_range = 500 / PORT_VOICE_FRAME_MILLISECONDS;
const DWORD port_voice_default_sync_threshold = 32;

/* A datagram holds about 46 frames, and each costs the host's decoder its time,
   as does each number that is given up. So a talker has no more played than one
   for each 20 ms that went by, with this many saved up: a little over 10
   seconds, more than the headset would still play after a long stop of the
   game */
const unsigned int port_voice_burst = 512;
/* The earpiece waits for six frames before a talk begins to play, and keeps 40
   at most (port_voice_lead_least and EAR_QUEUE_BLOCKS, voice_sound.c). */
const unsigned int port_voice_lead_milliseconds = 6 * PORT_VOICE_FRAME_MILLISECONDS;
const unsigned int port_voice_queue_milliseconds = 40 * PORT_VOICE_FRAME_MILLISECONDS;

/* a message's file: the format word that names the port's own frames, and the
   bytes in front of the first one */
const unsigned int port_voice_mail_format = 0x7076;
const DWORD port_voice_mail_format_size = 16;
const DWORD port_voice_mail_header = 44;
/* so much longer than its longest time a recording may take: a headset gives
   frames only while someone talks */
const unsigned int port_voice_mail_grace_milliseconds = 250;

/* ---- what the engine keeps ---- */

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
	DWORD timeout;             /* recording: the milliseconds after which it ends, whatever it has */
	const BYTE *frames;        /* playing: the first frame of the buffer */
	DWORD count;               /* frames recorded, or frames to play */
	DWORD played;
	unsigned int start;        /* the host's clock when it began */
	int speakers;              /* playing: on the speakers, not the port's headset */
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
	unsigned char next;        /* expected frame number once heard is true */
	XUID xuid;
	unsigned int last_frame;   /* the host's clock at the last arrival, even a discarded one */
	DWORD arrivals_out_of_step; /* consecutive arrivals outside port_voice_sync_range */
	bool talking;              /* decoded speech may still be heard, until speech_ends */
	unsigned int speech_ends;  /* when the last decoded frame has been heard (port_voice_speech_goes_on) */
	port_allowance played;     /* its frames and the numbers given up (port_voice_burst) */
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
	DWORD remote_limit;        /* the most remote talkers the game asked for, up to port_voice_remote_room */
	DWORD sync_threshold;      /* how many out-of-sync frames to discard before starting over */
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

/* ---- the order of a remote talker's frames ----
   With three machines or more the game can send some members a talker's frames
   itself and leave others to a relay, so a few come after later ones
   (measured with three and four machines: up to 7 numbers and 84 ms behind, the
   time of one of the game's sends, about 12 a second). So the engine keeps for
   each talker the number that is played next.
   - A frame with that number is played at once, and then those that waited for
     it, as far as they follow each other.
   - An early frame waits for the missing frames before it. If its number
     falls beyond the queue's 16 places, the engine first advances through
     the oldest places until the frame fits. It plays any frames there
     and gives up the missing numbers.
   - The engine also gives up missing numbers when a frame has waited
     port_voice_wait_milliseconds or active playback has less than
     port_voice_left_least milliseconds left. It tells the host side
     about each missing number within the talker's allowance.
   - A frame whose place has gone is dropped.
   - The first frame and the first after a long pause begin a new run.
     The console also starts over after more than dwOutOfSyncThreshold
     consecutive frames over 500 ms early or late. The game sets the count
     to 32 in voice_xhv_get_runtime_parameters. */

/* The game sends about four frames in one packet, twelve times a second, and
   the engine decodes them at once. The console's sound chip took 20 ms for each,
   so its library could say that a player talks for 20 ms after a decoded frame.
   Here that would switch the mark beside the name off between two packets. So
   the talk lasts until the last decoded frame has been heard. The first one is
   heard after port_voice_lead_milliseconds, and the others follow it. */
static void port_voice_speech_goes_on(port_voice_remote *entry)
{
	unsigned int now = port_net_milliseconds();
	if (!entry->talking || (int)(entry->speech_ends - now) <= 0)
		entry->speech_ends = now + port_voice_lead_milliseconds;
	entry->speech_ends += PORT_VOICE_FRAME_MILLISECONDS;
	if (entry->speech_ends - now > port_voice_queue_milliseconds)
		entry->speech_ends = now + port_voice_queue_milliseconds;
	entry->talking = true;
}

/* one frame goes out to be played, unless the talker has had its share
   (port_voice_burst); frame NULL: the number was given up */
static void port_voice_out(port_voice_remote *entry, const unsigned char *frame)
{
	if (port_allowed(&entry->played, port_voice_burst, PORT_VOICE_FRAME_MILLISECONDS))
	{
		port_voice_play((unsigned int)entry->xuid.qwUserID, frame);
		if (frame)
			port_voice_speech_goes_on(entry);
	}
}

/* whether the frame of the next number is there, and waits */
static bool port_voice_next_waits(const port_voice_remote *entry)
{
	int slot = entry->next % port_voice_hold;
	return entry->waiting[slot] && entry->number[slot] == entry->next;
}

/* the next number has its turn: its frame goes out, or it is given up */
static void port_voice_next(port_voice_remote *entry)
{
	if (port_voice_next_waits(entry))
	{
		int slot = entry->next % port_voice_hold;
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
}

/* the frames that wait from the next number on go out while they follow
   each other */
static void port_voice_follow(port_voice_remote *entry)
{
	while (port_voice_next_waits(entry))
		port_voice_next(entry);
}

/* the numbers missing before the first frame that waits are given up, and
   the frames from there go out while they follow each other */
static void port_voice_skip(port_voice_remote *entry)
{
	for (int i = 0; entry->held > 0 && i < port_voice_hold && !port_voice_next_waits(entry); i++)
		port_voice_next(entry);
	port_voice_follow(entry);
}

/* everything that waits goes out in order (before a new run) */
static void port_voice_drain(port_voice_remote *entry)
{
	for (int i = 0; entry->held > 0 && i < port_voice_hold; i++)
		port_voice_skip(entry);
}

/* Skips gaps and sends the waiting frames that follow each gap in order.
   It skips a gap when playback runs low or runs dry in a word, to avoid
   a pause. Even while playback is idle, it skips a gap once any frame
   has waited port_voice_wait_milliseconds. */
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

/* a frame has come: it is played, waits or is dropped */
static void port_voice_take(port_voice_remote *entry, unsigned char number, const unsigned char *frame, unsigned int now)
{
	int distance = (signed char)(unsigned char)(number - entry->next);
	bool restart = !entry->heard || now - entry->last_frame > port_voice_silence_milliseconds;
	if (!restart && (distance > port_voice_sync_range || distance < -port_voice_sync_range))
	{
		if (entry->arrivals_out_of_step < port_voice.sync_threshold)
		{
			entry->arrivals_out_of_step++;
			entry->order.late++;
			return;
		}
		restart = true;
	}
	entry->arrivals_out_of_step = 0;
	if (restart)
	{
		port_voice_drain(entry);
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
	for (; distance >= port_voice_hold; distance--)
		port_voice_next(entry);         /* too early to wait: the oldest place goes */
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

/* ---- voice mail ----
   For the game's voice message screens (record 0x2c9532, stop_recording
   0x2c95ac, play 0x2c961d), which belong to the online service.

   Recording. VoiceMailRecord takes the port's frames into the game's buffer in
   place of chat. The recording ends at VoiceMailStop, or by itself: when it has
   the longest time the game gives (15 seconds) or the buffer is full, or once
   that time and port_voice_mail_grace_milliseconds have gone by. Then the buffer
   gets its header, and the game hears the time and the size by
   VoiceMailDataReady (0x55640). Never from VoiceMailRecord itself: only after it
   does the game set the pointers which that callback writes through
   (voice_xhv_record_voice_mail 0x55520). At a stop it comes from within
   VoiceMailStop: the game waits for nothing after it
   (voice_mail_stop_if_present 0x539e0) and plays the message by that size.

   The buffer is a RIFF file: before it plays or sends one the game looks for
   "RIFF", "WAVE" and "fmt " at 0, 8 and 12 (voice_data_is_wave 0x53db0). A fmt
   chunk names the port's own format, and a data chunk has the headset's frames of
   nine bytes, one for every 20 ms.

   Playing. DoWork hands the host side all frames due so far. The first is due
   at the start and another every 20 ms. The frames are for
   the port's headset, or for the speakers when the game forces it
   (voice_play_voice_mail 0x538e0: the player chose them or cannot talk).
   The engine calls VoiceMailStopped (0x55680) when playback ends, when
   VoiceMailStop stops it or when another playback replaces it. A buffer
   in another format fails, as it does offline. The game then never marks
   the port as playing. */

/* the recording ends: the header goes in and the game hears how long and
   how big it is */
static void port_voice_mail_finish(DWORD port)
{
	port_voice_mail *mail = &port_voice.local[port].mail;
	BYTE *out = mail->buffer;
	const unsigned int channels = 1;
	const unsigned int frames_per_second = 1000 / PORT_VOICE_FRAME_MILLISECONDS;
	const unsigned int block_bytes = PORT_VOICE_HEADSET_SIZE;
	const unsigned int bytes_per_second = block_bytes * frames_per_second;
	const unsigned int bits_per_sample = 0;  /* the codec packs whole frames */
	DWORD data = mail->count * block_bytes;
	memcpy(out, "RIFF", 4);
	port_write_le32(out + 4, port_voice_mail_header - 8 + data);
	memcpy(out + 8, "WAVE", 4);
	memcpy(out + 12, "fmt ", 4);
	port_write_le32(out + 16, port_voice_mail_format_size);
	port_write_le16(out + 20, port_voice_mail_format);
	port_write_le16(out + 22, channels);
	port_write_le32(out + 24, frames_per_second);
	port_write_le32(out + 28, bytes_per_second);
	port_write_le16(out + 32, block_bytes);
	port_write_le16(out + 34, bits_per_sample);
	memcpy(out + 36, "data", 4);
	port_write_le32(out + 40, data);
	DWORD count = mail->count;
	memset(mail, 0, sizeof(*mail));
	if (port_voice.callback)
		port_voice.callback->VoiceMailDataReady(port, count * PORT_VOICE_FRAME_MILLISECONDS, port_voice_mail_header + data);
}

/* Finds the voice mail frames in the port's own format. Returns true
   with *frames pointing into the caller's buffer and *count set to the
   number of complete frames. If the data chunk extends past the buffer,
   only the complete frames in the buffer count. Returns false for
   another format or if it cannot find the data chunk.
   Each chunk starts with 8 bytes for its name and size. The fmt chunk
   starts at 12, so its fields begin at 20. If a chunk has an odd number
   of data bytes, skip one padding byte before the next chunk. */
static bool port_voice_mail_read(const BYTE *data, DWORD size, const BYTE **frames, DWORD *count)
{
	if (size < port_voice_mail_header || memcmp(data, "RIFF", 4) || memcmp(data + 8, "WAVE", 4) || memcmp(data + 12, "fmt ", 4))
		return false;
	DWORD format_size = port_read_le32(data + 16);
	if (format_size < port_voice_mail_format_size || format_size > size - 20 ||
		port_read_le16(data + 20) != port_voice_mail_format || port_read_le16(data + 32) != PORT_VOICE_HEADSET_SIZE)
		return false;
	DWORD at = 20 + format_size + (format_size & 1);
	while (at <= size - 8)
	{
		DWORD chunk = port_read_le32(data + at + 4);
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

/* ---- the engine itself ---- */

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

/* Gives the game the one engine, and always succeeds. Making it again clears its
   state and turns off every port's voice mask.
   The game supplies the talker limit and how many consecutive frames
   outside the 500 ms range to tolerate. */
HRESULT __stdcall XHVEngineCreate(XHV_RUNTIME_PARAMS *parameters, XHVEngine **engine)
{
	memset(&port_voice, 0, sizeof(port_voice));
	port_voice.sync_threshold = port_voice_default_sync_threshold;
	for (int port = 0; port < PORT_VOICE_PORTS; port++)
		port_voice_mask(port, XHV_VOICE_MASK_PARAM_DISABLED, XHV_VOICE_MASK_PARAM_DISABLED);
	if (parameters)
	{
		port_voice.remote_limit = parameters->dwMaxRemoteTalkers;
		if (parameters->dwOutOfSyncThreshold)
			port_voice.sync_threshold = parameters->dwOutOfSyncThreshold;
	}
	if (port_voice.remote_limit > (DWORD)port_voice_remote_room)
		port_voice.remote_limit = port_voice_remote_room;
	*engine = &port_voice_engine;
	return S_OK;
}

/* Accepts every processing mode and ignores it.
   The modes are pointers from the game's g_voice_processing_mode_table.
   Each points to an object in the console's library. A build from source
   leaves the table empty (src/cameras/view_limits.cpp). The game itself drops
   the frames of a player whose voice is off or not allowed
   (voice_send_local_chat_data 0x53a20). */
HRESULT __stdcall XHVEngine::EnableProcessingMode(XHV_PROCESSING_MODE mode) { (void)mode; return S_OK; }

HRESULT __stdcall XHVEngine::SetCallbackInterface(ITitleXHV *callback)
{
	port_voice.callback = callback;
	return S_OK;
}

/* succeeds without setting a limit */
HRESULT __stdcall XHVEngine::SetMaxPlaybackStreamsCount(DWORD count)
{
	(void)count;
	return S_OK;
}

/* ---- this PC's ports ----
   A port with a headset reports "inserted". The game reads that once, as it makes
   the engine, and hears of a later change by CommunicatorStatusUpdate (0x555b0),
   which DoWork calls. While chat is enabled, the game marks the port's player
   as able to talk if a headset is present, voice output is on and the account
   allows voice (voice_port_can_talk 0x536b0). It shares the flags through
   the player's session record. */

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

/* ---- the talkers of other PCs ----
   The game registers each player elsewhere that can talk, by the player's index
   as the id (voice_update_remote_talker 0x54410), after it has looked for the id
   in the list, which gives the ids back whole. Registering a talker
   already on the list succeeds. Adding a new one fails when the list
   reaches the limit the game requests, 15 in mode 2, or the engine's
   limit of 30. Unregistering always succeeds. */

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
	if (!free_entry || used >= port_voice.remote_limit)
		return E_FAIL;
	memset(free_entry, 0, sizeof(*free_entry));
	free_entry->used = true;
	free_entry->xuid = xuid;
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
	if (entry && entry->talking && (int)(entry->speech_ends - port_net_milliseconds()) <= 0)
		entry->talking = false;
	return entry && entry->talking;
}

HRESULT __stdcall XHVEngine::SetVoiceMask(DWORD port, const XHV_VOICE_MASK *mask)
{
	if (port >= PORT_VOICE_PORTS || !mask)
		return E_FAIL;
	port_voice_mask((int)port, mask->fSpecEnergyWeight, port_voice_source(mask->fPitchScale, mask->fWhisperValue));
	return S_OK;
}

/* ---- where a talker is played ----
   The headsets are ports 0 to 3 and the speakers port 4 (PORT_VOICE_SPEAKERS). The
   game turns a talker on and off on each of them (voice_talker_apply_routes
   0x57eb0): in a map one near by normally comes from the speakers, one by radio
   from the headset or speakers. The host side gets the frames within the talker's
   allowance and plays them only where the talker is on. */

/* Passes the talker's speaker mix to the host (voice_talker_set_speaker_mix).
   Each entry pairs a sound destination, called a mix bin, with a volume
   in hundredths of a decibel. A headset has no mix bins of its own. */
HRESULT __stdcall XHVEngine::SetMixBinMapping(XUID xuid, DWORD port, const void *bins)
{
	if (port == PORT_VOICE_SPEAKERS)
		port_voice_speakers_route((unsigned int)xuid.qwUserID, bins);
	return S_OK;
}

/* Turns a talker on or off for one headset or for the speakers.
   The game gives priority 0 for on and -1 for off. */
HRESULT __stdcall XHVEngine::SetPlaybackPriority(XUID xuid, DWORD port, XHV_PLAYBACK_PRIORITY priority)
{
	bool on = priority != (XHV_PLAYBACK_PRIORITY)-1;
	if (port == PORT_VOICE_SPEAKERS)
		port_voice_speakers_enable((unsigned int)xuid.qwUserID, on);
	else
		port_voice_headset_enable((unsigned int)xuid.qwUserID, (int)port, on);
	return S_OK;
}

/* Processes one frame from another PC (voice_xhv_submit_packet 0x553b0).
   Returns E_FAIL for an unknown talker, missing data or the wrong frame
   size. Otherwise returns S_OK even if the frame waits or is dropped.
   The game only notes a failure. */
HRESULT __stdcall XHVEngine::SubmitIncomingVoicePacket(XUID xuid, void *data, DWORD size)
{
	port_voice_remote *entry = port_voice_find(&xuid);
	if (!entry || !data || size != PORT_VOICE_FRAME_SIZE)
		return E_FAIL;
	unsigned int now = port_net_milliseconds();
	const unsigned char *frame = (const unsigned char *)data;
	port_voice_wait_out(entry, now);
	port_voice_take(entry, frame[0], frame + 1, now);
	entry->heard = true;
	entry->last_frame = now;
	return S_OK;
}

/* Plays a recorded voice mail to the player at PORT: into the headset, or by FORCE from the
   speakers. DATA is the game's buffer, which must stay valid until playback ends. */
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

/* Processes one network update. Reports headset changes and sends captured
   frames to the game or records them in a voice message. Advances voice mail
   playback and ends recordings that reach their limit. Releases remote
   frames when playback runs low or the wait for missing frames expires. */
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
