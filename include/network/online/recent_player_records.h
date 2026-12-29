/* The records of the player cache. It keeps the names, appearances and highest levels of local players,
   players met recently and players requested by a screen. The cache is saved as one file, and the
   recent players list in the menu is read from it. The online service exchanges the same details
   as a name and three numbers.
   Start at s_recent_players_file. The functions are in recent_players_cache.cpp. */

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
	k_offline_account_mark_shift = 48,
	k_offline_account_mark = 0xfefe
};

/* s_player_configuration_cache_entry::flags */
enum e_recent_player_flags
{
	k_recent_player_changed_flag = 1 << 0, /* a local update changed data that needs a statistics write */
	k_recent_player_due_flag = 1 << 1,     /* to be read from the statistics */
	k_recent_player_local_flag = 1 << 2,
	k_recent_player_unknown_flag = 1 << 3, /* only the identifier is known */
	k_recent_player_met_flag = 1 << 4
};

/* s_cache_property::type, the online service's numbers for the types of a value (XONLINE_STAT_LONG is 1) */
enum e_cache_property_type
{
	_cache_property_none = 0,
	_cache_property_number = 1,
	_cache_property_text = 4
};

/* One statistics board holds the player's name and the three numbers starting at s_recent_player::colors. */
enum
{
	k_recent_player_statistics_board = 0x61,
	k_recent_player_name_statistic = -3,
	k_recent_player_first_number_statistic = 2,
	k_recent_player_number_count = 3,
	k_recent_player_statistic_count = 1 + k_recent_player_number_count
};

/* Identifies a player by the online account ID and, after it, the account's flags. The low two flag bits
   give the guest number. */
struct s_cached_player_identity
{
	dword values[sizeof(XUID) / sizeof(dword)];
};

/* What the game remembers of a player. The cache copies these details from session properties or a
   complete statistics reply. */
#pragma pack(push, 4)
struct s_recent_player
{
	union
	{
		s_cached_player_identity identity;
		struct
		{
			unsigned __int64 xuid;
			dword xuid_flags;
		};
	};
	word name[k_cached_player_name_length];
	/* The colors, the model, the emblem and the level go to the statistics as three numbers. */
	dword colors; /* Four one-byte palette indices, in the order of s_player_appearance::colors. */
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
	byte unknown54[2];
	union
	{
		signed char highest_level; /* Highest level across ranked playlists, NONE when unknown. */
		byte highest_level_byte;
	};
	byte unknown57;
};
#pragma pack(pop)
CHECK_SIZE(s_recent_player, 0x58);
CHECK_OFFSET(s_recent_player, xuid_flags, 0x8);
CHECK_OFFSET(s_recent_player, name, 0xc);
CHECK_OFFSET(s_recent_player, colors, 0x4c);
CHECK_OFFSET(s_recent_player, highest_level, 0x56);

/* The cache keeps two chains of entries. One orders players by last use, newest first.
   The other puts a new entry at the end and moves a player to the front on every player update,
   even when the update does not mark the player as recently met.
   The recent players list follows this second chain and skips players without k_recent_player_met_flag.
   A previous link leads toward the front, a next link toward the end. NONE ends either chain. */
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

/* A statistic to read or write (XONLINE_STAT) */
struct s_cache_property
{
	word id; /* The name statistic stores the bits of the signed short -3 here. */
	word unknown02;
	long type; /* an e_cache_property_type */
	long value; /* a number or the address of a text */
	long unknown0c;
};
CHECK_SIZE(s_cache_property, 0x10);

/* The statistics of a player or a team on one board (XONLINE_STAT_SPEC) */
struct s_cache_property_record
{
	union
	{
		byte identity[sizeof(s_cached_player_identity)];
		XUID xuid;
	};
	long board; /* k_recent_player_statistics_board, or for the ratings the identifier of the hopper (the
	               settings of a matchmaking playlist) */
	dword count;
	s_cache_property *properties;
};
CHECK_SIZE(s_cache_property_record, 0x18);

/* The player cache saves this record as a single file. The entries stay sorted by player identifier.
   One list orders entries by last use for eviction. The other orders the recent-player menu.
   Both include players without the met flag. NONE marks the ends of an empty list. */
struct s_recent_players_file
{
	long format_version;
	long checksum; /* covers everything from entry_count on */
	long entry_count;
	long newest_used_index;
	long oldest_used_index; /* a full cache evicts this entry first */
	long newest_met_index;
	long oldest_met_index;
	byte entries[k_recent_player_limit * sizeof(s_player_configuration_cache_entry)]; /* see RECENT_PLAYER_ENTRIES */
};

CHECK_LAYOUT(offsetof(s_recent_players_file, entry_count) == 0x8 &&
	offsetof(s_recent_players_file, entries) == 0x1c &&
	sizeof(s_recent_players_file) == 0x8e4c);

extern s_recent_players_file g_recent_players_file;

/* The entries of the cache as an array of records. The first entry_count are in use, sorted by the bytes
   of player.identity. The links in each entry give the two chains. */
#define RECENT_PLAYER_ENTRIES \
	(*(s_player_configuration_cache_entry (*)[k_recent_player_limit])g_recent_players_file.entries)

#endif
