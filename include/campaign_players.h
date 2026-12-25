/* How many players one screen's campaign takes. The original game takes two at most; a player on a PC can ask for
   three or four (HALO2_PORT_CAMPAIGN_PLAYERS). Nothing here is in the matching build. port/runtime/console.c
   answers; in a program without the port the answer is the original's. */

#ifndef CAMPAIGN_PLAYERS_H
#define CAMPAIGN_PLAYERS_H

#if GAME_BUILD

#define MAXIMUM_CAMPAIGN_PLAYERS 4

#ifdef PORT_CAMPAIGN_PLAYERS
/* 2 unless the setting says 3 or 4 */
extern "C" long __cdecl port_campaign_players(void) PORT_C_LABEL("port_campaign_players");
#else
inline long port_campaign_players(void) { return 2; }
#endif

#endif

#endif
