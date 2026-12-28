/* The record of a multiplayer match (s_game_results, kept in g_game_results): the rules, roster, scores,
   statistics, machines and last thousand events. The fields before valid are the recorder's own state.
   The block that is uploaded starts at the field valid. The host sends changes to the roster, scores,
   statistics and times to the other machines. */

#ifndef GAME_RESULTS_OBJECT_H
#define GAME_RESULTS_OBJECT_H

#include "globals.h"
#include "languages.h"
#include "matchmaking_hopper.h"
#include "game_results_snapshot.h"
#include "layout_checks.h"

enum
{
	k_results_event_capacity = 1000,
	k_event_player_count = 2,
	k_results_player_view_offset = offsetof(s_game_results_player_record, active)
};

// One entry in the log of the match: a kill, an objective held or a flag score.
// A kill stores both positions. An objective event uses the second position for objective_index
// (team slot, 8 for neutral, ball slot, or NONE for a hill) and objective_type (1 flag, 2 bomb,
// 3 ball, 4 hill). Time is in seconds since the match began.
struct s_result_event
{
	byte type;  /* 1 a kill, 2 an objective held, 3 a flag score (_result_event_* in game_results_recording.cpp) */
	union
	{
		struct
		{
			byte player_index;
			byte other_player_index;
		};
		char players[k_event_player_count];  /* roster changes use NONE for a departed player */
	};
	byte unknown03;
	point3f position;
	union
	{
		point3f other_position;
		struct
		{
			long objective_index;
			long objective_type;
		};
	};
	long damage_category;
	long time_seconds;
};
CHECK_SIZE(s_result_event, 0x24);
CHECK_OFFSET(s_result_event, player_index, 1);

// Copy every event as whole words, including the unused bytes of the union.
struct s_game_results_event_words
{
	dword data[sizeof(s_result_event) / sizeof(dword)];
};
CHECK_SIZE(s_game_results_event_words, sizeof(s_result_event));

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
	long hopper_index;                        /* the matchmaking playlist (hopper) the game was started from, or NONE */
	word names[k_language_count][k_matchmaking_hopper_name_length];  /* the hopper's name in each language */
	byte is_party_limited;                     /* the hopper restricts party size */
	byte hopper_has_teams;                     /* matchmaking puts players into teams */
	bool uses_team_parties;                    /* a party forms a team of its own */
	byte team_mode;                            /* the match itself uses teams */
	byte unknown013c[0x140 - 0x13c];
	long round_id_low;                         /* the game ID used to match results */
	long round_id_high;
	union
	{
		struct
		{
			byte variant_header[k_game_variant_engine_offset];
			dword game_type;                           /* e_match_engine */
			dword variant_flags;                       /* bit 0 marks a team game */
			byte variant_settings[k_game_variant_size - k_game_variant_rule_flags_offset - sizeof(dword)];
		};
		byte options[k_game_variant_size];  /* the variant copied from the game options */
	};
	long map_id;
	union
	{
		struct
		{
			char map_path_prefix[k_map_path_length - k_results_start_time_offset];
			s_game_results_player_records player_records;  /* the start and end times and the players */
		};
		/* The same bytes as game_results_start fills them in. The map path runs into the first 0x20 bytes of
		   player_records. */
		struct
		{
			char map_path[k_map_path_length];
			s_flagged_value start_time;
			s_flagged_value end_time;
			byte first_record_prefix[k_results_player_view_offset];
			s_game_results_player_view players[k_results_slot_count];
		};
	};
	s_game_results_team_entry teams[k_results_slot_count];  /* includes unused team slots */
	s_game_results_counters counters;          /* the statistics of each player, pair of players and team */
	/* Circular log of kills, objective holders and scores. */
	byte samples[k_results_event_capacity * sizeof(s_result_event)];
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
CHECK_OFFSET(s_game_results, map_id, 0x278);
CHECK_OFFSET(s_game_results, start_time, offsetof(s_game_results, player_records) + k_results_start_time_offset);
CHECK_OFFSET(s_game_results, end_time, offsetof(s_game_results, player_records) + k_results_end_time_offset);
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

/* Returns a player's recorded results, from the active flag through the score. Pass a slot from 0 through 15,
   without the player identifier's high bits. Each view begins four bytes into its entry and is as long as an
   entry, so its standing and score lie in the first four bytes of the next entry. Those of the last player lie
   in the four bytes after the last entry. */
inline s_game_results_player_view *game_results_get_player_view(long index)
{
	return (s_game_results_player_view *)((byte *)g_game_results_player_records.entries
		+ (long)k_results_player_view_offset) + index;
}

#endif
