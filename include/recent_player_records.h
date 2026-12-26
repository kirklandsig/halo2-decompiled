/* The players that the cache of recently met players remembers, and the statistics by which the online service keeps
   them (recent_players_cache.cpp). */

#ifndef RECENT_PLAYER_RECORDS_H
#define RECENT_PLAYER_RECORDS_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_recent_player_limit = 350,
	k_cached_player_name_length = 32,

	/* the highest 16 bits of the id of an account that exists only on this console */
	k_offline_account_mark = 0xfefe
};

/* An online account: its id, then its flags, of which the low two bits are the number of a guest. */
struct s_cached_player_identity
{
	dword values[3];
};

struct s_recent_player
{
	union
	{
		s_cached_player_identity identity;
		struct
		{
			dword xuid[2];
			dword xuid_flags;
		};
	};
	word name[k_cached_player_name_length];
	/* The colors, the model, the emblem and the level go to the statistics as three numbers. */
	dword colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
	byte unknown54[2];
	union { signed char highest_level; byte highest_level_byte; }; /* -1 when unknown */
	byte unknown57;
};
CHECK_SIZE(s_recent_player, 0x58);
CHECK_OFFSET(s_recent_player, name, 0xc);
CHECK_OFFSET(s_recent_player, colors, 0x4c);
CHECK_OFFSET(s_recent_player, highest_level, 0x56);

/* s_player_configuration_cache_entry::flags */
enum e_recent_player_flags
{
	k_recent_player_changed_flag = 1 << 0, /* a local player whose changes must be written to the statistics */
	k_recent_player_due_flag = 1 << 1,     /* to be read from the statistics */
	k_recent_player_local_flag = 1 << 2,
	k_recent_player_unknown_flag = 1 << 3, /* only the identifier is known */
	k_recent_player_met_flag = 1 << 4
};

/* An entry of the cache. Two chains run through the entries, one in the order in which the players were met and one in
   the order in which their entries were used, the newest first; -1 ends a chain. */
struct s_player_configuration_cache_entry
{
	s_recent_player player;
	short previous_met;
	short next_met;
	short previous_used;
	short next_used;
	dword flags;
	dword last_refresh_time; /* in units of six minutes */
};
CHECK_SIZE(s_player_configuration_cache_entry, 0x68);
CHECK_OFFSET(s_player_configuration_cache_entry, flags, 0x60);

/* The entries of g_recent_players_file, sorted by the players' identifiers */
#define RECENT_PLAYER_ENTRIES (*(s_player_configuration_cache_entry (*)[k_recent_player_limit])g_recent_players_file.entries)

/* s_cache_property::type, the online service's numbers for the types of a value (XONLINE_STAT_LONG is 1) */
enum e_cache_property_type
{
	_cache_property_none = 0,
	_cache_property_number = 1,
	_cache_property_text = 4
};

/* The statistics that the service keeps of a player, all on one board: the name and the three numbers that lie in
   s_recent_player from colors on. */
enum
{
	k_recent_player_statistics_board = 0x61,
	k_recent_player_name_statistic = -3,
	k_recent_player_first_number_statistic = 2,
	k_recent_player_number_count = 3,
	k_recent_player_statistic_count = 1 + k_recent_player_number_count
};

/* A statistic to read or write (XONLINE_STAT) */
struct s_cache_property
{
	word id;
	word unknown02;
	long type; /* an e_cache_property_type */
	long value; /* a number or the address of a text */
	long unknown0c;
};
CHECK_SIZE(s_cache_property, 0x10);

/* The statistics of a player or a team on one board (XONLINE_STAT_SPEC) */
struct s_cache_property_record
{
	union { byte identity[12]; XUID xuid; };
	long board; /* k_recent_player_statistics_board, or for the ratings the identifier of the hopper */
	dword count;
	s_cache_property *properties;
};
CHECK_SIZE(s_cache_property_record, 0x18);

#endif
