/* The game uses g_voice_xhv to manage the voice engine and receive its callbacks.
   The engine uses the sound processor's effects image. The voice globals are in network_voice_state.h. */

#ifndef NETWORK_VOICE_H
#define NETWORK_VOICE_H

#include "base_definitions.h"
#include "network_voice_state.h"
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include "loop_allocator.h"

/* Voice chat has a channel for each of the 16 players of a session. */
enum { k_maximum_voice_players = 16 };

/* What the voice engine does with a controller port. The numbers are places in g_voice_processing_mode_table. */
enum e_voice_port_mode
{
	_voice_port_off,
	_voice_port_unused,        /* nothing chooses it */
	_voice_port_chat,
	_voice_port_voice_mail,
	k_voice_port_mode_count
};

/* The voice engine with what the game keeps about it. mode is an e_voice_pool_mode. */
class c_voice_xhv : public ITitleXHV
{
public:
	STDMETHOD(LocalChatDataReady)(DWORD port, DWORD size, VOID *data);
	STDMETHOD(CommunicatorStatusUpdate)(DWORD port, XHV_VOICE_COMMUNICATOR_STATUS status);
	STDMETHOD(SpeechRecognized)(DWORD port, XHV_SR_ITEM *items, DWORD item_count);
	STDMETHOD(VoiceMailDataReady)(DWORD port, DWORD duration, DWORD size);
	STDMETHOD(VoiceMailStopped)(DWORD port);
	STDMETHOD(MicrophoneRawDataReady)(DWORD port, DWORD size, VOID *data, BOOL *voice_detected);

	bool initialized;
	byte unknown05[3];
	long mode;
	long processing_mode_mask;      /* a bit for each e_voice_port_mode */
	XHVEngine *engine;
	XHV_VOICE_MASK masks[4];
	long port_modes[4];
	bool communicator_present[4];
	DWORD *voice_mail_sizes[4];
	DWORD *voice_mail_durations[4];
	bool voice_mail_active[4];
	bool chat_data_ready[4];
};

/* The sound driver saves four blocks of speaker settings from the effects image.
   It uses the change masks to restore effects changed in the previous frame but unused in this one. */
struct s_voice_effects
{
	LPDSEFFECTIMAGEDESC description;
	short indices[15];
	word changed;
	word previous_changed;
	byte unknown26[2];
	dword effects[4][2];
};

extern s_voice_effects *g_sound_effects_image;

extern c_voice_xhv g_voice_xhv;
extern XHV_PROCESSING_MODE g_voice_processing_mode_table[k_voice_port_mode_count];

void __fastcall voice_xhv_reset_masks(c_voice_xhv *xhv);

/* Gives every port its first mode: voice mail when only voice mail is used, otherwise chat. */
void __fastcall voice_xhv_reset_port_modes(c_voice_xhv *xhv);

/* Creates the voice engine, enables its processing modes and registers the four local ports. Once the
   runtime parameters are available, even a failed creation returns true. */
bool __fastcall voice_xhv_create(c_voice_xhv *xhv);

/* Unregisters local and remote talkers before releasing the engine. */
void __fastcall voice_xhv_dispose(c_voice_xhv *xhv);

long __fastcall voice_get_port_mode(long port);

/* Sets a controller's voice output: 0 headset or speakers as available, 1 speakers, 2 headset, 3 off. */
void __fastcall voice_set_port_state(long controller_index, long output);

bool __fastcall voice_is_enabled(void);

/* Tells if data begins with the header of a sound file ('RIFF', 'WAVE', 'fmt '). */
bool __fastcall voice_data_is_wave(const long *data, long size);

void __fastcall voice_mail_stop(long port);

/* Switches a port to an e_voice_port_mode. */
void __fastcall voice_set_port_mode(long port, long mode);

/* Records a voice message into a buffer, for at most a time in milliseconds. The size and the time that
   were recorded are stored through the last two pointers when it ends. */
void __fastcall voice_record_voice_mail(
	long port, DWORD maximum_time, DWORD buffer_size, BYTE *buffer, DWORD *size, DWORD *duration);

/* Stops the voice mail of a port like voice_mail_stop, but leaves the engine alone when there is no
   headset. */
void __fastcall voice_mail_stop_if_present(long port);

/* Lets the voice engine work for a frame. */
void __fastcall voice_do_work(void);

/* Applies one of the voice masks, none (0) or anonymous (1), to a controller's port. */
void __fastcall voice_apply_player_voice_mask(long voice_mask, long controller_index);

bool __fastcall voice_player_is_muted(long listener_player, long talker_player);

/* Gets the membership of the voice session, or NULL without one. */
void *__fastcall voice_get_membership(void);

bool __fastcall voice_player_has_disabled_voice(long player_index);

/* Tells if a player can talk and does not have voice turned off. */
bool __fastcall voice_player_can_talk(long player_index);

/* Creates the voice engine if it does not exist: always for the full voice chat, and for voice mail only
   while the state in the game options is 1. */
void __fastcall voice_start_engine(void);

void __fastcall voice_stop_engine(void);

/* In voice mail mode the online menu allocates its own pool and calls voice_start_engine if the allocation
   succeeds. */
void __fastcall voice_initialize_menu_pool(void);

/* Stops the voice mail engine before returning the menu pool to its memory source. */
void __fastcall voice_dispose_menu_pool(void);

/* Tells if the user of a controller can talk: a headset is plugged in, voice is not off and the online
   account allows it. */
bool __fastcall voice_port_can_talk(long port);

/* Skips playback when voice is off. Selecting speakers or being unable to talk bypasses the headset
   requirement for voice mail. */
void __fastcall voice_play_voice_mail(long port, const long *data, long size);

/* Gets the mask of the session players that play on this machine. */
dword __fastcall voice_get_local_player_mask(void);

/* Finds the session player who uses a controller of this machine, or NONE. */
long __fastcall voice_find_player(long controller_index);

/* Gets the voice state of a controller's player that is published to the session: the mask of the players
   muted in the low word, the flags of voice_get_session_player_flags in the high word. */
dword __fastcall voice_get_controller_voice_state(long controller_index);

/* Tells if voice waits to be sent to a member, while voice is enabled. */
bool __fastcall voice_member_has_channel(long member_index);

/* Tells if this machine has to send voice to a member directly. */
bool __fastcall voice_member_is_route_target(long member);

/* Gets the bytes needed to send a member the voice that waits for it, while voice is enabled. */
long __fastcall voice_member_get_bandwidth(long member_index);

/* Tells if a session player is talking: the port of a local player has given voice in this frame, or the
   engine is playing the voice of a remote one. */
bool __fastcall voice_player_is_speaking(long player);

/* Checks whether the running simulation has a confirmed record for this player. */
bool __fastcall voice_player_is_in_world(long player_index);

/* Gets the record of a player that is in the world of a running game, or NULL. */
byte *__fastcall voice_get_world_player(long player_index);

/* Voice treats a player in the world as alive if they have a unit or no previous unit. After death, the
   previous unit keeps the player in live chat for up to one second. */
bool __fastcall voice_player_is_alive(long player_index);

/* Tells if a local and a remote player are on the same side, or the game has no sides. */
bool __fastcall voice_players_on_same_side(long player, long other);

/* Writes the waiting voice data for a member into a buffer while voice is enabled, and returns its size. */
long __stdcall voice_write_packet(long member_index, byte *output, long capacity);

#endif
