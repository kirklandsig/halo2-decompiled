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

/* Engine mode 1 supports voice mail only. Mode 2 also supports chat with remote players.
   Each of the four controller ports uses port_modes to index g_voice_processing_mode_table.
   Mode 0 turns processing off, 2 selects chat and 3 selects voice mail. */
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
	long processing_mode_mask;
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
extern XHV_PROCESSING_MODE g_voice_processing_mode_table[4];

#endif
