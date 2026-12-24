/* NETWORK_VOICE.H: the voice chat of the game: the XHV callback
   object (g_voice_xhv, vtable 0x45095c) and the voice globals (g_voice_globals) */

#ifndef NETWORK_VOICE_H
#define NETWORK_VOICE_H

#include "base_definitions.h"
#include "network_voice_state.h"
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include "loop_allocator.h"

/* the title's XHV callbacks and the engine they serve */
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

/* the voice effect settings: four blocks of effect data, the effects changed
   since the last update and the ones changed before it */
struct s_voice_effects
{
	LPDSEFFECTIMAGEDESC description;
	short indices[15];
	word changed;
	word previous_changed;
	byte unknown26[2];
	dword effects[4][2];
};

/* sound_effects_image.cpp */
extern s_voice_effects *g_sound_effects_image;

extern c_voice_xhv g_voice_xhv;
extern XHV_PROCESSING_MODE g_voice_processing_mode_table[4];

#endif
