/* The record of a multiplayer match (s_game_results, kept in g_game_results): the rules, roster, scores,
   statistics, machines and last thousand events. The fields before valid are the recorder's own state.
   The block that is uploaded starts at the field valid. The host sends the other machines changes to the
   roster, scores, statistics, machine records and times. */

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

enum e_result_event_type
{
	_result_event_kill = 1,
	_result_event_objective_holder = 2, /* a player holds a flag, bomb, ball or hill */
	_result_event_flag_score = 3
};

// One entry in the log of the match: a kill, an objective held or a flag score.
// A kill stores both positions. An objective event uses the second position for objective_index
// (team slot, 8 for neutral, ball slot, or NONE for a hill) and objective_type (e_result_objective_type in
// game_results_recording.h). Time is in seconds since the match began.
struct s_result_event
{
	byte type;  /* e_result_event_type */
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

// One event as whole words. Events are copied in this form, with the unused bytes of the union.
struct s_game_results_event_words
{
	dword data[sizeof(s_result_event) / sizeof(dword)];
};
CHECK_SIZE(s_game_results_event_words, sizeof(s_result_event));

/* The results of a multiplayer match. The fields before valid are the recorder's own state. From valid on it is the
   block that the postgame statistics and the upload read. */
struct s_game_results
{
	byte enabled;                              /* the game is being recorded */
	byte locked;                               /* blocks counter changes and new events between rounds */
	byte is_receiving_from_host;               /* the host sends this machine the running results */
	byte unknown03;
	dword next_event_index;                    /* the entry of events to fill next, wrapping back to zero */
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
	s_result_event events[k_results_event_capacity];
	s_game_results_machine machines[k_results_slot_count];  /* machine slots, indexed by each player's machine_slot */
	byte unknowndce4[0xdce8 - 0xdce4];
};
CHECK_OFFSET(s_game_results, next_event_index, 4);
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
CHECK_OFFSET(s_game_results, events, 0x4f94);
CHECK_OFFSET(s_game_results, machines, 0xdc34);
CHECK_SIZE(s_game_results, 0xdce8);

extern s_game_results g_game_results;

#if GAME_BUILD // the PC version keeps the players in the object, which is cleared and filled as one block
#define g_game_results_player_records (g_game_results.player_records)
#else
/* This variable must refer to the same bytes as g_game_results.player_records. The separate
   declaration lets game_results_rearrange_players match the original's code. */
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
