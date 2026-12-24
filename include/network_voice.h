/* The voice chat of the game: the object that owns the voice engine and receives its callbacks (g_voice_xhv),
   and the settings of the voice effects. The voice globals are in network_voice_state.h. */

#ifndef NETWORK_VOICE_H
#define NETWORK_VOICE_H

#include "base_definitions.h"
#include "network_voice_state.h"
#include <xtl.h>
#include <xonline.h>
#include <xhv.h>
#include "loop_allocator.h"

/* the voice engine, its callbacks and what is known about the four controller ports. `mode` is 1 when only
   voice mail is used and 2 for the full voice chat. `port_modes` index g_voice_processing_mode_table: 0 is
   off, 2 is chat and 3 is voice mail. */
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

/* the effects image of the sound processor: its description, four blocks of effect data, the effects changed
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

/* src/sound_effects_image.cpp */
extern s_voice_effects *g_sound_effects_image;

extern c_voice_xhv g_voice_xhv;
extern XHV_PROCESSING_MODE g_voice_processing_mode_table[4];

#endif
