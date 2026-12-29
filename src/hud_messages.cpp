// @flags /O2 /arch:SSE /Gr
/* Enables the campaign modifiers, listed as skulls in docs/README.md. A script enables one by requesting its one-time
   HUD message. The message queue itself is in hud_message_display.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "hud_messages.h"
#include "hud_message_display.h"
#include "player_lifecycle.h"
#include "camera_effects.h"
#include "sound_play_requests.h"
#include "layout_checks.h"

/* The white flash fades over this many thirtieths of a second. */
enum { k_hud_message_flash_thirtieths = 20 };

/* HUD string IDs in e_campaign_modifier order. The flash and sound are independent of the text lookup. */
long const g_hud_message_string_ids[k_campaign_modifier_message_count] =
{
	0x100006f6, /* camouflage for players */
	0x100006f7, /* grenade on a lethal region hit */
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
	0 /* same noise has no message text */
};

/* The player information block of the globals tag, as far as this file reads it: a single sound for all the
   messages. */
struct s_hud_message_sounds
{
	byte unknown000[0x118];
	long message_sound_index;
};

/* Enables a campaign modifier and announces it once. Invalid indices and repeat requests do nothing.
   Clears all local message queues and fades the screen in from white.
   The first active local player gets the message if the HUD finds nonempty text.
   The configured sound plays even if the message has no text. */
// @retail 0x1df3e0
void campaign_modifier_enable(long modifier_index)
{
	if (modifier_index >= 0 && modifier_index < k_campaign_modifier_message_count &&
		!g_campaign_modifiers_active[modifier_index])
	{
		long sound_index;

		g_campaign_modifiers_active[modifier_index] = true;
		hud_messages_clear_all();
		hud_message_queue_string_id(first_user_with_a_player(), g_hud_message_string_ids[modifier_index]);
		screen_fade_from_color(1.0f, k_hud_message_flash_thirtieths, 1.0f, 1.0f);
		sound_index = ((s_hud_message_sounds *)g_globals_tag->player_information)->message_sound_index;
		if (sound_index != NONE)
		{
			sound_play_nonspatial(1.0f, sound_index);
		}
	}
}
