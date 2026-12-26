/* g_game_results holds recording flags and event tracking data followed by the multiplayer results
   starting at valid. The host sends changes to other machines. The final results supply the postgame
   statistics screen and can be uploaded. */

#ifndef GAME_RESULTS_OBJECT_H
#define GAME_RESULTS_OBJECT_H

#include "globals.h"
#include "languages.h"
#include "game_results_snapshot.h"
#include "layout_checks.h"

struct s_game_results
{
	byte enabled;                         /* the game is being recorded */
	byte locked;                          /* blocks counter changes and new events between rounds */
	byte is_receiving_from_host;          /* the host sends this machine the running results */
	byte unknown03;
	dword sample_index;                   /* the next place in samples */
	dword event_time;                     /* start time or last attempt to log a holder, in seconds */
	byte unknown0c[0x10 - 0xc];
	byte valid;                           /* set once game_results_start has filled in the record */
	byte final;                           /* the results are ready for postgame queries */
	byte is_incomplete;                   /* the map was left before the game ended */
	byte unknown13;
	long variant_index;                   /* the matchmaking hopper the game was started from, or -1 */
	word names[k_language_count][0x10];   /* the hopper's name in each language */
	bool is_party_limited;                /* matchmaking_hopper_is_party_limited of the hopper */
	bool hopper_has_teams;                /* matchmaking_hopper_has_teams of the hopper */
	bool uses_team_parties;               /* the hopper takes parties up to the size of a team */
	byte team_mode;                       /* set in a team game */
	byte unknown013c[0x140 - 0x13c];
	long round_id_low;                            /* the two halves of the id of the online round */
	long round_id_high;
	union
	{
		struct
		{
			byte unknown0148[0x18c - 0x148];
			/* 1 capture the flag, 2 slayer, 3 oddball, 4 king of the hill, 7 juggernaut, 8 territories, 9
			   assault */
			dword game_type;
			dword variant_flags;          /* bit 0 marks a team game */
			byte unknown0194[0x360 - 0x194];
			s_game_results_player_records player_records; /* the start and end times and the players */
		};
		/* The same bytes as game_results_start fills them in. The name runs into the first 0x20 bytes of
		   player_records. */
		struct
		{
			byte options[0x130];          /* the game variant, from the options of the game */
			long map_id;              /* the map's identifier */
			char map_path[0x104];             /* the map's path */
			byte unknown0380[0x394 - 0x380];
			s_game_results_player_view players[16];
		};
	};
	s_game_results_team_entry teams[16];              /* whether each team took part, its standing and its score */
	s_game_results_counters counters;            /* the statistics of each player, pair of players and team */
	byte samples[0xdc34 - 0x4f94];        /* the last 1000 events, 0x24 bytes each */
	/* The machines: 6 bytes of address, then a byte each for a used place, a connected machine, the host of
	   the game and the host at its start, and one unknown byte. */
	s_game_results_machine addresses[16];
	byte unknowndce4[0xdce8 - 0xdce4];
};
CHECK_OFFSET(s_game_results, sample_index, 4);
CHECK_OFFSET(s_game_results, event_time, 8);
CHECK_OFFSET(s_game_results, valid, 0x10);
CHECK_OFFSET(s_game_results, final, 0x11);
CHECK_OFFSET(s_game_results, is_incomplete, 0x12);
CHECK_OFFSET(s_game_results, team_mode, 0x13b);
CHECK_OFFSET(s_game_results, round_id_low, 0x140);
CHECK_OFFSET(s_game_results, round_id_high, 0x144);
CHECK_OFFSET(s_game_results, game_type, 0x18c);
CHECK_OFFSET(s_game_results, variant_flags, 0x190);
CHECK_OFFSET(s_game_results, player_records, 0x360);
CHECK_OFFSET(s_game_results, options, 0x148);
CHECK_LAYOUT(offsetof(s_game_results, players) == 0x10 + 0x384);
CHECK_OFFSET(s_game_results, teams, 0xdd4);
CHECK_OFFSET(s_game_results, counters, 0xf54);
CHECK_OFFSET(s_game_results, samples, 0x4f94);
CHECK_OFFSET(s_game_results, addresses, 0xdc34);
CHECK_SIZE(s_game_results, 0xdce8);

extern s_game_results g_game_results;


#if GAME_BUILD // the PC version keeps the players in the object, which is cleared and filled as one block
#define g_game_results_player_records (g_game_results.player_records)
#else
/* a variable of its own, so that game_results_rearrange_players matches the original's code */
extern s_game_results_player_records g_game_results_player_records;
#endif

/* the results of one player, by index from 0 to 15 */
inline s_game_results_player_view *game_results_get_player_view(long index)
{
	return (s_game_results_player_view *)((byte *)g_game_results_player_records.entries + 4) + index;
}

#endif
