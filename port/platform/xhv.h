/* port: the voice chat engine header, as the game uses it: the engine the
   game creates and drives, the callback interface the game implements for
   it (c_voice_xhv), its startup parameters, voice masks, processing modes
   and talker status. The engine is port/online/voice_engine.cpp. A build
   without the port's native network has a stand-in instead
   (port/online/online_offline.cpp), whose answers let the game carry on
   without voice. The notes at XHVEngineCreate, below, have both, method by
   method.

   A hexadecimal number after a function's name is the function's address in
   the console's program (the @retail line above it in src/).

   Every layout and constant here was read from the game's own code: the
   matched voice functions named beside them (in our own build, which is
   byte-identical to retail for those functions) and the game's own voice
   tables. Types the game only passes through by pointer are opaque. */
#ifndef PORT_XHV_H
#define PORT_XHV_H

#include "xonline.h"

/* ---- startup ---------------------------------------------------------- */

/* What the game asks of the engine when it creates it. Mode 2 is full voice
   chat (_voice_pool_chat). The other modes have no talkers of other machines.
   voice_xhv_get_runtime_parameters (0x55780) clears it as nine dwords and
   fills every field: 0x24 bytes */
typedef struct port_xhv_runtime_params
{
	DWORD dwMaxRemoteTalkers;     /* +0x00: 15 in mode 2, else 0 */
	DWORD dwMaxLocalTalkers;      /* +0x04: 4 */
	DWORD dwMaxCompressedBuffers; /* +0x08: 5 in mode 2, else 0 */
	DWORD dwFlags;                /* +0x0c: 0 */
	void *pEffectImageDesc;       /* +0x10: the sound effect image description
	                                 (the sound layer's type; passed through) */
	DWORD dwEffectsStartIndex;    /* +0x14: 11 */
	DWORD dwOutOfSyncThreshold;   /* +0x18: 32 */
	BOOL bCustomVADProvided;      /* +0x1c: FALSE */
	BOOL bHeadphoneAlwaysOn;      /* +0x20: FALSE */
} XHV_RUNTIME_PARAMS;

/* ---- voice masks ------------------------------------------------------ */

/* A voice mask says how a player's voice is changed before others hear it.
   XHV_VOICE_MASK_PARAM_DISABLED turns a field off.
   c_voice_xhv holds four masks from +0x14 to +0x54. Each mask holds
   four floats in 0x10 bytes. The game copies whole masks and sets all
   four fields to the same value in voice_xhv_reset_masks (0x556a0).
   Neither operation depends on field order. The native engine reads the
   first three fields one by one, so their positions matter.
   The layout follows the stores in voice_xhv_reset_masks, which writes
   the fields at +0x0c, +0x08, +0x04, +0x00 in the order its source
   names them. */
typedef struct port_xhv_voice_mask
{
	float fSpecEnergyWeight; /* +0x00 */
	float fPitchScale;       /* +0x04 */
	float fWhisperValue;     /* +0x08 */
	float fRoboticValue;     /* +0x0c */
} XHV_VOICE_MASK;

/* voice_xhv_reset_masks loads 0xbf800000 */
#define XHV_VOICE_MASK_PARAM_DISABLED (-1.0f)

/* the game's mask table (voice_apply_player_voice_mask, 0x53810, indexes it at
   0x85efb8 in our build): the first entry is four 0xbf800000, the second
   0x3f733333 0x3f000000 0x3eb33333 0xbf800000, in field order */
#define XHV_VOICE_MASK_NONE { -1.0f, -1.0f, -1.0f, -1.0f }
#define XHV_VOICE_MASK_ANONYMOUS { 0.95f, 0.5f, 0.35f, -1.0f }

/* ---- processing modes and talkers ------------------------------------- */

/* the game's table of four modes (g_voice_processing_mode_table) is an array of void pointers;
   the game only passes its entries back to the engine */
typedef void *XHV_PROCESSING_MODE;

/* c_voice_xhv::CommunicatorStatusUpdate (0x555b0) tests 0 then 1;
   voice_xhv_create (0x55810) tests the local status against 0 */
typedef enum port_xhv_voice_communicator_status
{
	XHV_VOICE_COMMUNICATOR_STATUS_INSERTED = 0,
	XHV_VOICE_COMMUNICATOR_STATUS_REMOVED = 1
} XHV_VOICE_COMMUNICATOR_STATUS;

/* voice_xhv_create reads only the first dword */
typedef struct port_xhv_local_talker_status
{
	XHV_VOICE_COMMUNICATOR_STATUS communicatorStatus; /* +0x00 */
} XHV_LOCAL_TALKER_STATUS;

/* Whether a talker is played on a headset or on the speakers: 0 turns the
   talker on there, -1 off. The game passes only these two (pushed as a
   dword). */
typedef DWORD XHV_PLAYBACK_PRIORITY;

/* only passed to the game by pointer (c_voice_xhv::SpeechRecognized,
   which returns E_NOTIMPL without reading it) */
typedef struct port_xhv_sr_item XHV_SR_ITEM;

/* ---- the callback interface ------------------------------------------- */

/* c_voice_xhv derives from it; the game's vtable for c_voice_xhv
   (0x45095c) has exactly these six slots in this order, with no slots
   before them */
class ITitleXHV
{
public:
	virtual HRESULT __stdcall LocalChatDataReady(DWORD port, DWORD size, void *data) = 0;
	virtual HRESULT __stdcall CommunicatorStatusUpdate(DWORD port, XHV_VOICE_COMMUNICATOR_STATUS status) = 0;
	virtual HRESULT __stdcall SpeechRecognized(DWORD port, XHV_SR_ITEM *items, DWORD item_count) = 0;
	virtual HRESULT __stdcall MicrophoneRawDataReady(DWORD port, DWORD size, void *data, BOOL *voice_detected) = 0;
	virtual HRESULT __stdcall VoiceMailDataReady(DWORD port, DWORD duration, DWORD size) = 0;
	virtual HRESULT __stdcall VoiceMailStopped(DWORD port) = 0;
};

/* ---- the engine ------------------------------------------------------- */

/* The voice engine. What each method does and must answer is in the notes
   at XHVEngineCreate, below.
   The game keeps only a pointer to it (c_voice_xhv +0x10) and calls these
   methods through it; in the game's compiled code each one is a direct
   call, not a virtual one, so they are plain member functions here. Each
   call pushes its arguments and then the engine pointer, and the caller
   never takes them off the stack again, so each method is __stdcall (the
   engine pointer is the first stack argument, as in a __stdcall member
   function). Results the game tests are HRESULTs (sign-tested) except
   IsTalking, which it compares with FALSE. */
struct XHVEngine
{
	HRESULT __stdcall EnableProcessingMode(XHV_PROCESSING_MODE mode);             /* voice_xhv_create */
	HRESULT __stdcall SetCallbackInterface(ITitleXHV *callback);                  /* voice_xhv_create */
	HRESULT __stdcall SetMaxPlaybackStreamsCount(DWORD count);                    /* 15, result unused */
	HRESULT __stdcall RegisterLocalTalker(DWORD port);                            /* result unused */
	HRESULT __stdcall UnregisterLocalTalker(DWORD port);                          /* result unused */
	HRESULT __stdcall SetProcessingMode(DWORD port, XHV_PROCESSING_MODE mode);    /* voice_set_port_mode */
	HRESULT __stdcall GetLocalTalkerStatus(DWORD port, XHV_LOCAL_TALKER_STATUS *status);
	HRESULT __stdcall GetRemoteTalkers(DWORD *count, XUID *talkers);              /* the game passes room for 30 */
	HRESULT __stdcall RegisterRemoteTalker(XUID xuid);
	HRESULT __stdcall UnregisterRemoteTalker(XUID xuid);
	BOOL __stdcall IsTalking(XUID xuid);
	HRESULT __stdcall SetVoiceMask(DWORD port, const XHV_VOICE_MASK *mask);
	HRESULT __stdcall SetMixBinMapping(XUID xuid, DWORD port, const void *bins);  /* the sound layer's mix bins */
	HRESULT __stdcall SetPlaybackPriority(XUID xuid, DWORD port, XHV_PLAYBACK_PRIORITY priority);
	HRESULT __stdcall SubmitIncomingVoicePacket(XUID xuid, void *data, DWORD size);
	HRESULT __stdcall VoiceMailPlay(DWORD port, DWORD size, const BYTE *data, BOOL force);
	HRESULT __stdcall VoiceMailRecord(DWORD port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer);
	HRESULT __stdcall VoiceMailStop(DWORD port);                                  /* result unused */
	HRESULT __stdcall DoWork(void);                                               /* result unused */
	unsigned long __stdcall Release(void);                                        /* result unused */
};

/* XHVEngineCreate returns S_OK and writes the engine pointer to *engine.
   The native implementation resets its one engine each time. The
   offline implementation gives the game a stand-in.

   ---- Without the native network (port/online/online_offline.cpp) ----
   The game tries to create the engine at the main menu even without
   sign-in. There the voice pool's mode is 2, full chat
   (voice_memory_initialize 0x53310, stage 1 from game_memory_select_stage 0x18eeb0), and
   voice_memory_initialize calls voice_xhv_create if still uninitialized.
   voice_start_engine 0x53510 runs after an effects image download attempt
   during a reload (sound_effects_image.cpp), on sign-in failure or
   sign-out and when online logon reaches the user refresh.
   voice_xhv_create 0x55810 calls XHVEngineCreate only when the sound
   layer gave an effects image description (voice_xhv_get_runtime_parameters
   0x55780); without one, voice stays uninitialized and nothing below is
   called.
   With one, XHVEngineCreate must succeed and hand back a stand-in engine
   (any non-NULL object). A failure does not leave voice off: retail's
   voice_xhv_create (matched) then still returns true, so voice is marked
   initialized with no engine, and voice_do_work 0x53580 (from the voice
   update, voice_run_frame 0x53610) then calls DoWork through the null
   pointer. The stand-in returns S_OK from its HRESULT methods except
   VoiceMailPlay and VoiceMailRecord, which return E_FAIL.
   GetLocalTalkerStatus reports XHV_VOICE_COMMUNICATOR_STATUS_REMOVED
   because there is no headset, so communicator_present stays false.
   GetRemoteTalkers reports a count of 0. IsTalking returns FALSE.
   Release returns 0.

   The stand-in never needs to call the game's ITitleXHV callbacks.
   That is why both voice mail requests must return a negative HRESULT.
   On success the game sets voice_mail_active (voice_xhv_play_voice_mail 0x554c0,
   voice_xhv_record_voice_mail 0x55520), which the VoiceMailStopped
   and VoiceMailDataReady callbacks or an explicit stop clear, and the voice message screen
   (c_voice_message_record_screen::update_tree 0x2c93ca) waits for it to clear
   before it leaves its playing state.

   ---- With the native network (PORT_ONLINE_NATIVE, port/online/voice_engine.cpp) ----
   The same callers make the calls, and so do the ones that only a headset
   brings into play. The headset is the port's own
   (port/online/online_host.h: settings name the controller ports that
   have one, and whether it carries numbered frames for a test or sound.
   Without those settings no local headset is present).
   - GetLocalTalkerStatus reports INSERTED for a port with a headset.
     voice_xhv_create keeps it in communicator_present. With chat enabled, the game
     marks a player with a headset as able to talk if voice output is on
     and the account allows voice (voice_port_can_talk 0x536b0,
     voice_update_local_talker 0x541a0). It publishes that with the player's
     properties. A headset put in or taken out later reaches the
     game through CommunicatorStatusUpdate (0x555b0), made from DoWork.
   - RegisterRemoteTalker and UnregisterRemoteTalker keep a list; the
     game registers each other player that can talk, under the player's
     index as the id (voice_update_remote_talker 0x54410), after looking
     for it in GetRemoteTalkers (voice_xhv_has_remote_talker 0x55130,
     which compares user ids and guest numbers). Registering a talker
     already on the list succeeds. Adding a new one fails when the list
     reaches dwMaxRemoteTalkers or the limit of 30 the game has room for.
   - On each registered port, DoWork takes up to 8 frames from the headset.
     Frames go to a recording while one is active. With callbacks set, each
     chat frame goes to LocalChatDataReady (0x555f0) as 10 bytes, the only
     size the game queues (voice_channels_add_packet 0x56130) and the size
     it hands back at the far end (voice_channel_read_entries 0x55e10).
     A channel holds up to 15 frames (voice_channel_add_packet 0x55b40).
   - The engine puts a sequence number for the port in the first byte
     of each chat frame. The headset supplies the other nine bytes. The
     game copies all 10 bytes without adding a sequence number of its own
     (voice_channel_write_entries 0x55c40).
   - SubmitIncomingVoicePacket accepts a 10-byte frame from a registered
     talker. It returns E_FAIL for an unknown talker, a null data pointer
     or the wrong size. The game only notes the failure
     (voice_xhv_submit_packet 0x553b0).
     The game can send frames directly or through a relay chosen by the
     host. Frames can arrive out of order. The engine uses the sequence
     number to put each talker's frames in order for playback. It holds
     an early frame until the missing frames arrive or it stops waiting
     (voice_engine.cpp gives the time limit). It can discard a late frame.
     S_OK means the engine accepts the frame, even if it waits or drops it.
   - IsTalking uses the estimated end of playback for a registered talker
     (port_voice_speech_goes_on in voice_engine.cpp). For remote players
     voice_player_is_speaking 0x53750 calls voice_xhv_is_talking 0x551c0.
   - EnableProcessingMode accepts any mode. SetProcessingMode accepts
     any mode on a valid controller port and fails on an invalid port.
     Both ignore the mode. The game's table of modes
     (g_voice_processing_mode_table) holds the library's
     own objects on the console and stays empty in a build from source
     (src/sound/network_voice.cpp), so the engine never dereferences a mode
     pointer. The game skips chat for players whose voice is disabled
     or restricted (voice_send_local_chat_data 0x53a20).
   - SetVoiceMask saves two controls from the player's mask
     (g_voice_port_mask_table) for the microphone. The first field moves
     the resonances of the voice. The whisper then takes part of its tone
     away, and the pitch counts only while the whisper is off
     (port_voice_source, voice_codec.h). The last field is off in both masks
     and has no effect here. The listener's side needs nothing.
   - SetMaxPlaybackStreamsCount succeeds and ignores the count.
     A headset can play several talkers at once. SetCallbackInterface
     keeps the callbacks.
   - SetPlaybackPriority turns a talker on or off separately for each
     headset (ports 0 to 3) and the speakers (port 4). The game uses
     only 0 for on and -1 for off. The headset
     setting for the first port with a headset controls playback
     through the one sound earpiece.
     SetMixBinMapping supplies the talker's speaker mix. The game passes
     a count and a pointer to pairs of a sound destination, called a mix
     bin, and a volume. Both calls succeed
     (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix 0x58590,
     voice_talker_set_headset_listeners). The sound device's voice source
     receives the speaker mix and each decoded speech frame. The speaker
     priority tells it whether to play the talker. Voice mail the game
     forces onto the speakers goes the same way.
     When the game turns a talker on there (measured
     in the game test): in the lobby, for a listener with no headset
     (voice_player_settings_update_passive 0x57960, radio route 1,
     playback mode 2, bins 0 to 2). In a game, nearby speech uses
     positional playback when the route, mutes and output settings allow it
     (voice_talker_update_active_routes 0x56df0, route 3, playback mode 3,
     bins from the talker's place).
   - Voice mail (the voice message screen, voice_message_record_screen.cpp, through
     voice_xhv_record_voice_mail 0x55520 and voice_xhv_play_voice_mail
     0x554c0). VoiceMailRecord requires a port with a headset and no
     voice mail playing or recording on that port. The game must supply a buffer
     with room for the header and at least one frame. The engine
     directs the port's frames into that buffer instead of chat until it
     holds the longest time it was given (15000 ms from the screen), the
     buffer is full, or that time and a quarter of a second have gone by;
     then, or at VoiceMailStop, the engine makes VoiceMailDataReady
     (0x55640) with the time in milliseconds and the size. That callback
     never comes from VoiceMailRecord itself: the game sets the pointers
     it writes through only after VoiceMailRecord returns. At a stop it
     comes from within VoiceMailStop, since the game clears the flag
     itself before it waits (voice_mail_stop_if_present 0x539e0) and then
     plays the size it was given (0x2c961d). The buffer is a RIFF file,
     which the game checks before it plays or sends one ("RIFF", "WAVE",
     "fmt " at 0, 8 and 12: voice_data_is_wave 0x53db0), with the port's
     own frame format. VoiceMailPlay keeps the buffer until playback ends.
     Forced playback goes to the speakers. Only the first port with a
     headset can play through the earpiece.
     VoiceMailStopped (0x55680) comes at the end, at VoiceMailStop or when
     another playback on that port replaces it. A buffer in another format
     fails, as offline. VoiceMailStop with nothing under way makes no callback.
   - Release clears the engine's state and returns 0. Headset and speaker
     settings live outside the engine. */
extern "C" HRESULT __stdcall XHVEngineCreate(XHV_RUNTIME_PARAMS *parameters, XHVEngine **engine);

#endif
