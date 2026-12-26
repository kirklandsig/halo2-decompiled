/* The recorder keeps the rules, roster, scores and last thousand events of a multiplayer match.
   The upload starts at valid. The host sends changes to the roster, scores and times to the other machines. */

#ifndef GAME_RESULTS_OBJECT_H
#define GAME_RESULTS_OBJECT_H

#include "globals.h"
#include "languages.h"
#include "matchmaking_hopper.h"
#include "game_results_snapshot.h"
#include "layout_checks.h"

enum
{
	k_results_map_path_capacity = 0x104,
	k_results_event_capacity = 1000,
	k_results_event_bytes = 0x24,
	k_results_player_view_offset = 4
};

/* g_game_results keeps recording state before the block shared with postgame statistics and uploads. */
struct s_game_results
{
	byte enabled;                              /* the game is being recorded */
	byte locked;                               /* blocks counter changes and new events between rounds */
	byte is_receiving_from_host;               /* the host sends this machine the running results */
	byte unknown03;
	dword sample_index;                        /* next event slot, wrapping back to zero */
	dword event_time;                          /* time(NULL) at setup or the last attempt to log an objective holder */
	byte unknown0c[0x10 - 0xc];
	byte valid;                                /* set once game_results_start has filled in the record */
	byte final;                                /* the results are ready for postgame queries */
	byte is_incomplete;                        /* the map was left before the game ended */
	byte unknown13;
	long variant_index;                        /* the matchmaking hopper the game was started from, or NONE */
	word names[k_language_count][k_matchmaking_hopper_name_length];  /* the hopper's name in each language */
	bool is_party_limited;                     /* the hopper restricts party size */
	bool hopper_has_teams;                     /* matchmaking puts players into teams */
	bool uses_team_parties;                    /* a party forms a team of its own */
	byte team_mode;                            /* the match itself uses teams */
	byte unknown013c[0x140 - 0x13c];
	long round_id_low;                         /* the two halves of the id of the online round */
	long round_id_high;
	union
	{
		struct
		{
			byte unknown0148[0x18c - 0x148];
			dword game_type;                           /* e_match_engine */
			dword variant_flags;                       /* bit 0 marks a team game */
			byte unknown0194[0x360 - 0x194];
			s_game_results_player_records player_records;  /* the start and end times and the players */
		};
		/* The same bytes as game_results_start fills them in. The map path runs into the first 0x20 bytes of
		   player_records. */
		struct
		{
			byte options[k_game_variant_size];         /* the game variant, from the options of the game */
			long map_id;                               /* the map's identifier */
			char map_path[k_results_map_path_capacity];  /* the map's path */
			byte unknown0380[0x394 - 0x380];
			s_game_results_player_view players[k_results_slot_count];
		};
	};
	s_game_results_team_entry teams[k_results_slot_count];  /* includes unused team slots */
	s_game_results_counters counters;          /* the statistics of each player, pair of players and team */
	/* Circular log of kills, objective holders and scores. Each s_result_event in game_results_recording.cpp
	   records seconds since the match began. */
	byte samples[k_results_event_capacity * k_results_event_bytes];
	s_game_results_machine addresses[k_results_slot_count];  /* machine slots, indexed by each player's address_index */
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

/* Player views begin four bytes into entries. The last uses the four bytes after the last entry.
   Pass a slot from 0 through 15, without the player identifier's high bits. */
inline s_game_results_player_view *game_results_get_player_view(long index)
{
	return (s_game_results_player_view *)((byte *)g_game_results_player_records.entries
		+ (long)k_results_player_view_offset) + index;
}

#endif
