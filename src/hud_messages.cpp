// @flags /O2 /arch:SSE /Gr
/* A script enables a campaign modifier by requesting its one-time HUD message. */

#include "base_definitions.h"
#include "globals.h"
#include "hud_messages.h"
#include "hud_message_display.h"
#include "player_lifecycle.h"
#include "camera_effects.h"
#include "sound_play_requests.h"
#include "layout_checks.h"

/* The flash of a new message: how long the white takes to fade, in ticks. */
enum { k_hud_message_flash_ticks = 20 };

/* The last modifier has no text but still triggers the flash and any configured sound. */
long const g_hud_message_string_ids[k_campaign_modifier_message_count] =
{
	0x100006f6, 0x100006f7, 0x100006f8, 0x100006f9, 0x100006fa, 0x100006fb, 0x100006fc, 0x100006fd,
	0x100006fe, 0x110006ff, 0x11000700, 0x11000701, 0x11000702, 0x11000703, 0
};

/* The globals tag supplies a single sound for all the messages. */
struct s_hud_message_sounds
{
	byte unknown000[0x118];
	long message_sound_index;
};

struct s_hud_message_globals
{
	byte unknown000[0x134];
	s_hud_message_sounds *sounds;
};
CHECK_SIZE(s_hud_message_globals, 0x138);

/* Turns on a campaign modifier. The first request clears all local queues, sends the message to the first
   active local player and lets the screen fade in from white. */
// @retail 0x1df3e0
void hud_message_show_once(long message_index)
{
	if (message_index >= 0 && message_index < k_campaign_modifier_message_count && !g_campaign_modifiers_active[message_index])
	{
		long sound_index;

		g_campaign_modifiers_active[message_index] = true;
		hud_messages_clear_all();
		hud_message_queue_string_id(players_first_active_local_player(), g_hud_message_string_ids[message_index]);
		screen_fade_from_color(1.0f, k_hud_message_flash_ticks, 1.0f, 1.0f);
		sound_index = ((s_hud_message_globals *)g_globals_tag)->sounds->message_sound_index;
		if (sound_index != NONE)
		{
			sound_play_nonspatial(1.0f, sound_index);
		}
	}
}
