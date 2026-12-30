/* The port's HALO2_PORT_SPLIT_SCREEN_DETAIL setting lets a PC player keep the single-player scale for material
   detail in every split-screen window. It is off by default. Object models and drawing passes still use the
   split-screen settings. Nothing here is in the original game or in its matching build. */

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

/* Returns true when the player asks for full material detail and the game uses its split-screen drawing rules.
   A single view also uses those rules when HALO2_PORT_MODEL_DETAIL is "three" or "four".
   Each of the two files that include this reads the setting once, at its first call.
   render_set_split_screen_detail then restores the single-view scale for material detail on the level and on objects.
   It still limits the detail of object models and leaves out the same drawing passes.
   light_transfer_light_object lights an object anew where a window shows it at another level of detail than an
   earlier window did. */
static inline bool split_screen_has_full_detail()
{
	if (g_split_screen_full_detail == NONE)
		g_split_screen_full_detail = port_split_screen_full_detail();
	return g_render_split_screen_active && g_split_screen_full_detail;
}

#endif

#endif
