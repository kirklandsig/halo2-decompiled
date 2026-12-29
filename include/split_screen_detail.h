/* Lets a PC player keep single-player wall detail in every split-screen window. The player asks for it with the
   port's setting HALO2_PORT_SPLIT_SCREEN_DETAIL. Object detail and drawing passes still follow the split-screen
   settings. Nothing here is in the original game or in its matching build. */

#ifndef SPLIT_SCREEN_DETAIL_H
#define SPLIT_SCREEN_DETAIL_H

#if GAME_BUILD

#include "base_definitions.h"

/* Returns nonzero if the player asked for full detail in split screen. The port reads the setting
   (port/runtime/console.c). A program without the port always gets zero, and draws as the original does. */
#ifdef PORT_SPLIT_SCREEN_DETAIL
extern "C" long __cdecl port_split_screen_full_detail(void) PORT_C_LABEL("port_split_screen_full_detail");
#else
inline long port_split_screen_full_detail(void) { return 0; }
#endif

extern byte g_render_split_screen_active;

/* the player's setting, or NONE before the file that includes this has read it */
static long g_split_screen_full_detail = NONE;

/* Returns true while the screen is split and the player asked for full detail. A single view always gives false. Each of
   the two files that include this reads the setting once, at its first call.
   render_set_split_screen_detail then keeps the detail of walls at the scale of a single view, but still limits the
   detail of objects and leaves out the same drawing passes. light_transfer_light_object lights an object anew where a
   window shows it at another level of detail than an earlier window did. */
static inline bool split_screen_has_full_detail()
{
	if (g_split_screen_full_detail == NONE)
		g_split_screen_full_detail = port_split_screen_full_detail();
	return g_render_split_screen_active && g_split_screen_full_detail;
}

#endif

#endif
