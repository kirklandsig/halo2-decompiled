/* One player's detail in every window of a split screen, which a player on a PC can ask for
   (HALO2_PORT_SPLIT_SCREEN_DETAIL). Nothing here is in the original game or in its matching build. */

#ifndef SPLIT_SCREEN_DETAIL_H
#define SPLIT_SCREEN_DETAIL_H

#if GAME_BUILD

/* Whether the player asks for it. port/runtime/console.c answers; in a program without the port the answer is the
   original's. */
#ifdef PORT_SPLIT_SCREEN_DETAIL
extern "C" long __cdecl port_split_screen_full_detail(void) PORT_C_LABEL("port_split_screen_full_detail");
#else
inline long port_split_screen_full_detail(void) { return 0; }
#endif

/* Whether this split screen has one player's detail (render_lights_shadows_sky.cpp): never with one player, and asked
   once. Walls then get one player's forms (render_set_split_screen_detail), and each window the light for the objects
   as it shows them (light_transfer_light_object). */
bool __fastcall split_screen_has_full_detail();

#endif

#endif
