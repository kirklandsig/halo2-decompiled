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

/* The text of each e_campaign_modifier in the HUD's string list. The last one has none but still triggers the flash
   and any configured sound. */
long const g_hud_message_string_ids[k_campaign_modifier_message_count] =
{
	0x100006f6, /* camouflage for players */
	0x100006f7, /* grenade on a lethal hit */
	0x100006f8, /* hidden enemies */
	0x100006f9, /* force substitution */
	0x100006fa, /* half ammunition */
	0x100006fb, /* rare sounds */
	0x100006fc, /* no HUD */
	0x100006fd, /* no hard reactions */
	0x100006fe, /* shields by melee */
	0x110006ff, /* grenades without pause */
	0x11000700, /* triple impulse */
	0x11000701, /* no cooperative respawn */
	0x11000702, /* double vitality */
	0x11000703, /* double enemy fire rate */
	0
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
	if (message_index >= 0 && message_index < k_campaign_modifier_message_count &&
		!g_campaign_modifiers_active[message_index])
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
