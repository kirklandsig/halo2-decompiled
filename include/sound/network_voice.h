/* Voice chat and recorded messages share one engine. Controller ports 0 to 3 handle local speech.
   The game selects listeners by session player and can relay speech to other machines.
   This file also defines the sound driver's speaker settings and effect usage records. */

#ifndef NETWORK_VOICE_H
#define NETWORK_VOICE_H

#include "base_definitions.h"
#include "network_voice_state.h"
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include "loop_allocator.h"
#include "sound_effects_image.h"
#include "sound_speaker_gains.h"

#define k_default_voice_range 8.0f      /* world units */
#define k_voice_range_margin 1.5f

enum
{
	k_speaker_settings_words = 2                   /* saved per speaker in the effects image */
};

/* Each port mode selects an entry in g_voice_processing_mode_table. */
enum e_voice_port_mode
{
	_voice_port_off,
	_voice_port_unused,        /* nothing chooses it */
	_voice_port_chat,
	_voice_port_voice_mail,
	k_voice_port_mode_count
};

/* The game keeps one set of port settings and receives the voice engine's callbacks here. */
class c_voice_xhv : public ITitleXHV
{
public:
	/* For nonempty packets, marks the port as speaking and passes the data to chat, even without recipients.
	   Ignores empty packets. */
	STDMETHOD(LocalChatDataReady)(DWORD port, DWORD size, VOID *data);

	/* Tracks headset insertion and removal. */
	STDMETHOD(CommunicatorStatusUpdate)(DWORD port, XHV_VOICE_COMMUNICATOR_STATUS status);

	/* The game ignores recognition results and returns E_NOTIMPL. */
	STDMETHOD(SpeechRecognized)(DWORD port, XHV_SR_ITEM *items, DWORD item_count);

	/* Receives the finished recording's size and duration. Writes bytes and milliseconds to any saved outputs,
	   then clears the busy flag. */
	STDMETHOD(VoiceMailDataReady)(DWORD port, DWORD duration, DWORD size);

	/* Clears the busy flag shared by playback and recording. */
	STDMETHOD(VoiceMailStopped)(DWORD port);

	/* Returns E_NOTIMPL without reading the samples or setting voice_detected. */
	STDMETHOD(MicrophoneRawDataReady)(DWORD port, DWORD size, VOID *samples, BOOL *voice_detected);

	bool initialized;
	byte unknown05[3];
	long mode;                      /* e_voice_pool_mode */
	long processing_mode_mask;      /* one bit per e_voice_port_mode available to this pool */
	XHVEngine *engine;
	XHV_VOICE_MASK masks[k_voice_controller_slots];
	long port_modes[k_voice_controller_slots];
	bool communicator_present[k_voice_controller_slots];
	DWORD *voice_mail_sizes[k_voice_controller_slots];      /* recorded bytes */
	DWORD *voice_mail_durations[k_voice_controller_slots];  /* recorded milliseconds */
	bool voice_mail_active[k_voice_controller_slots];       /* shared recording and playback busy flag */
	bool chat_data_ready[k_voice_controller_slots];         /* local speech since voice_do_work began */
};

/* The sound driver's record of the effects image, the program that the sound processor runs.
   Voice chat takes only the description from it.
   The driver saves the four corner speakers' settings only on the first successful image load.
   At frame end it restores speaker effects used last frame but unused this frame. */
struct s_voice_effects
{
	LPDSEFFECTIMAGEDESC description;
	short buffer_indices[k_image_effect_count]; /* requested buffer per effect, initially NONE */
	word used_this_frame;               /* even if settings stayed the same */
	word used_last_frame;
	byte unknown26[2];
	dword speaker_settings[k_sound_corner_speaker_count][k_speaker_settings_words]; /* by e_sound_speaker */
};

extern s_voice_effects *g_sound_effects_image;
extern c_voice_xhv g_voice_xhv;
extern XHV_PROCESSING_MODE g_voice_processing_mode_table[k_voice_port_mode_count];

/* Resets the saved masks to no disguise before creating the engine. */
void __fastcall voice_xhv_reset_masks(c_voice_xhv *xhv);

/* Presets all ports to chat unless the pool is reserved for voice mail. */
void __fastcall voice_xhv_reset_port_modes(c_voice_xhv *xhv);

/* Tries to create the engine, enable the pool's modes and register local talkers.
   Requires a nonnull g_sound_effects_image. Returns true if its description exists,
   even if engine creation or setup fails. */
bool __fastcall voice_xhv_create(c_voice_xhv *xhv);

/* Unregisters local talkers and any remote talkers listed for chat, then releases the engine.
   An initialized instance must have a valid engine. */
void __fastcall voice_xhv_dispose(c_voice_xhv *xhv);

/* Tries to start the engine for chat or, in campaign only, for a voice mail pool.
   Skips the attempt if the engine's initialized flag is already set.
   A failed creation can still set that flag. */
void __fastcall voice_start_engine(void);

/* Releases the running engine and clears the mask of players with voice enabled. */
void __fastcall voice_stop_engine(void);

/* Allocates a pool for the online menu in voice mail mode.
   If allocation succeeds, the menu tries to start the engine. */
void __fastcall voice_initialize_menu_pool(void);

/* Releases the menu pool in voice mail mode. Stops the engine before returning the pool. */
void __fastcall voice_dispose_menu_pool(void);

/* Clears local speaking flags before giving the engine a frame to process voice. */
void __fastcall voice_do_work(void);

/* Returns true if the voice globals and engine are initialized and the chat mode is not off. */
bool __fastcall voice_is_enabled(void);

/* Returns the port's e_voice_port_mode, or _voice_port_off before engine initialization. */
long __fastcall voice_get_port_mode(long port);

/* Changes the port's saved mode only if the engine accepts the new e_voice_port_mode. */
void __fastcall voice_set_port_mode(long port, long mode);

/* Saves the controller's e_voice_output when voice is available. */
void __fastcall voice_set_port_output(long controller_index, long output);

/* Requests the player's natural voice or the anonymous disguise (e_voice_disguise).
   Saves the mask only if the engine accepts it. */
void __fastcall voice_apply_player_voice_mask(long voice_mask, long controller_index);

/* Returns true if the controller's user can talk.
   Voice must be available, a headset must be present and voice output must be enabled.
   A signed-in online user also needs permission to use voice unless the game uses system link. */
bool __fastcall voice_port_can_talk(long port);

/* Returns true if the buffer has more than 16 bytes and the first 16 contain the 'RIFF',
   'WAVE' and 'fmt ' tags in their expected positions. Checks nothing else. */
bool __fastcall voice_data_is_wave(const long *wave_file, long size);

/* Requests playback of a WAVE message of size bytes in voice mail mode with output on.
   Selecting speakers or being unable to talk, even for lack of a headset, bypasses the headset check.
   The port becomes busy if the engine accepts the request. */
void __fastcall voice_play_voice_mail(long port, const long *wave_file, long size);

/* Requests a voice mail recording with a headset in voice mail mode. maximum_time is in milliseconds.
   When voice is available, the call clears buffer_size bytes and both required outputs before trying.
   If recording starts, keep all three valid until the callback writes size in bytes and duration in
   milliseconds. Success sets g_voice_xhv.voice_mail_active[port]. Failure leaves that flag unchanged. */
void __fastcall voice_record_voice_mail(
	long port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer, DWORD *size, DWORD *duration);

/* Requests a stop in voice mail mode even without a headset.
   When voice is available, both stop calls clear the busy flag in any port mode. */
void __fastcall voice_mail_stop(long port);

/* Requests a stop only in voice mail mode with a headset plugged in.
   When voice is available, it clears the busy flag even without a headset. */
void __fastcall voice_mail_stop_if_present(long port);

/* Returns a pointer to the party's or match's s_network_session_membership.
   Returns NULL when chat is disabled or the session has no current roster. */
void *__fastcall voice_get_membership(void);

/* Returns a mask with one bit set for each session player on this machine.
   Returns zero without a roster. */
dword __fastcall voice_get_local_player_mask(void);

/* Finds the session player using this controller, or NONE. */
long __fastcall voice_find_player(long controller_index);

/* Returns the controller player's voice state for the session.
   The low word holds the mute mask and the high word holds e_voice_player_flag bits.
   Returns zero if the controller has no player. */
dword __fastcall voice_get_controller_voice_state(long controller_index);

/* Returns true if the listener has muted the talker's session player index.
   Returns false when voice is unavailable. */
bool __fastcall voice_player_is_muted(long listener_player, long talker_player);

/* Returns true if the player has turned voice off.
   Returns false without the engine or a player in this slot. */
bool __fastcall voice_player_has_disabled_voice(long player_index);

/* Returns true if the session player's can-talk flag is set and voice output is enabled. */
bool __fastcall voice_player_can_talk(long player_index);

/* Returns true if the player's port supplies speech this frame or the engine reports
   that the remote player is talking. */
bool __fastcall voice_player_is_speaking(long player_slot);

/* Returns true if voice is available and the running simulation has a confirmed record for this player. */
bool __fastcall voice_player_is_in_world(long player_index);

/* Returns that player's s_player_datum, or NULL if voice_player_is_in_world fails. */
byte *__fastcall voice_get_world_player(long player_index);

/* Returns true if a player in the world counts as alive for voice chat.
   A player with a unit or no previous unit counts as alive.
   After death, the previous unit keeps the player in live chat for up to one second. */
bool __fastcall voice_player_is_alive(long player_index);

/* Returns true if the first session player is local, the second is remote and voice treats
   them as allies. They must share an assigned team, both oppose the Juggernaut or play
   a game without sides. */
bool __fastcall voice_players_on_same_side(long local_player, long remote_player);

/* Returns true if the member is a direct voice destination, false without a roster.
   A member is one machine. The relay targets every member. Other machines check
   the routes of local players with voice on and unrestricted. A player who cannot talk has
   no listeners and adds no target. */
bool __fastcall voice_member_is_route_target(long member);

/* True when chat is enabled and at least one channel has speech queued for the member with this index. */
bool __fastcall voice_member_has_channel(long member_index);

/* Returns the byte count for all speech queued for this member, including headers and any relay masks.
   Returns zero with chat disabled or nothing queued. */
long __fastcall voice_member_get_packet_size(long member_index);

/* Packs as many whole entries as fit in capacity bytes, removing this member from their destinations.
   Returns the byte count, or zero if chat is disabled or no entry could be sent.
   The packet and each channel have a 2-byte header. Each entry takes 11 bytes, or 13 for the relay.
   A packet with one entry needs 15 bytes, or 17 for the relay.
   A short relay packet can change the header and return zero. */
long __stdcall voice_write_packet(long member_index, byte *output, long capacity);

#endif
