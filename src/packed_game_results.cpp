// @flags /O2 /Ob1 /Gr
/* Packs the results of a game (the 'grs' record) and of a finished campaign level (the 'clc' record) for
   upload to the online service. The packed fields have no padding. Matching begin and end tags enclose
   each upload and many of its sections. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "packed_game_results.h"

#define MAXIMUM_LOCAL_PROFILES 4
#define k_player_slot_signed_in_flag 0x10

enum
{
	k_packed_record_fill_byte = 0xcd,
	k_packed_clc_version = 1,
	k_packed_grs_version = 6,
	k_packed_build_number = 0x2651,
	k_packed_hopper_language_count = 9,
	k_packed_player_count = 16,
	k_packed_team_count = 16,
	k_packed_machine_count = 16,
	k_mac_address_size = 6,
	k_game_statistic_count = 45,
	k_medal_count = 32,
	k_damage_category_count = 45,
	k_damage_category_statistic_count = 7,
	k_player_pair_statistic_count = 2,
	k_packed_statistic_capacity = 64,
	k_packed_medal_capacity = 48,
	k_packed_damage_category_capacity = 64,
	k_packed_damage_category_statistic_capacity = 16
};

struct s_block40
{
	dword unknown[0x10];
};

struct s_vr_source
{
	long unknown00;
	s_block40 variant_title;
	long game_type;
	byte unknown48[4];
	long round_limit;
	long score_limit;
	long round_time_limit;
	byte unknown58[0x74 - 0x58];
	long unknown74;
	byte unknown78[0x80 - 0x78];
	long respawn_time;
	byte unknown84[0xd4 - 0x84];
	byte map_weapon_selection;
	byte unknownd5;
	byte starting_weapon;
	byte secondary_weapon;
};

struct s_pap_source
{
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
};

struct s_con_source
{
	long controller_flags;
	byte button_layout;
	byte thumbstick_layout;
	byte look_sensitivity;
};

struct s_block10
{
	dword unknown[4];
};

struct s_block0c
{
	dword unknown[3];
};

struct s_block20
{
	dword unknown[8];
};

/* The 12 bytes that identify a player, as shorts because they start at offset 2 of s_pgd_source. */
struct s_shorts6
{
	short unknown[6];
};

struct s_pcn_source
{
	s_block40 display_name;
	s_pap_source appearance;
	byte unknown48[8];
	s_block20 group_title;
	s_block0c group_identifier;
	byte team_index;
	byte handicap;
	byte lobby_level;
	byte highest_level;
	byte has_reached_betrayal_limit;
	byte voice_setting;
	byte unknown82[2];
	long rated_playlist_index;
	short adjusted_level;
	short matchmaking_level;
	long matchmaking_rating;
};

struct s_pgd_source
{
	byte has_player;
	byte machine_index;
	s_shorts6 identity;
	byte unknown0e[2];
	s_pcn_source configuration;
	byte standing;
	byte unknowna1;
	short score;
};

struct s_ppr_source
{
	byte unknown00[8];
	s_block40 display_name;
	s_block10 gamertag;
	byte unknown58[0xec - 0x58];
	s_block10 levels_by_difficulty;
	s_con_source controller_settings;
	byte unknown104[0x118 - 0x104];
	s_pap_source appearance;
	byte unknown120[0x1e0 - 0x120];
};

struct s_block104
{
	dword unknown[0x41];
};

/* Nine hopper names of 0x20 bytes, one per language. packed_grs_write copies all nine, nine times over,
   to match the original's code. */
struct s_block20x9
{
	s_block20 entries[k_packed_hopper_language_count];
};

struct s_block8ca0
{
	dword unknown[0x2328];
};

#pragma pack(push, 1)

struct s_packed_vr
{
	dword begin;
	s_block40 variant_title;
	long game_type;
	dword inner_begin;
	long round_limit;
	long score_limit;
	long round_time_limit;
	long unknown58;
	long respawn_time;
	byte map_weapon_selection;
	byte starting_weapon;
	byte secondary_weapon;
	dword inner_end;
	dword end;
};

struct s_packed_pap
{
	dword begin;
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
	dword end;
};

struct s_packed_con
{
	dword begin;
	long controller_flags;
	byte button_layout;
	byte thumbstick_layout;
	byte look_sensitivity;
	dword end;
};

struct s_packed_pcn
{
	dword begin;
	s_block40 display_name;
	s_packed_pap appearance;
	s_block20 group_title;
	s_block0c online_group_id;
	byte team_index;
	byte handicap;
	byte lobby_level;
	byte highest_level;
	byte has_reached_betrayal_limit;
	byte voice_setting;
	long playlist_slot;
	short adjusted_level;
	short matchmaking_level;
	long matchmaking_rating;
	dword end;
};

struct s_packed_pgd
{
	dword begin;
	byte has_player;
	byte machine_index;
	s_shorts6 identity;
	s_packed_pcn configuration;
	byte standing;
	byte unknowna9;
	short score;
	dword end;
};

struct s_packed_ppr
{
	dword begin;
	s_block40 display_name;
	s_block10 gamertag;
	s_block10 levels_by_difficulty;
	s_packed_con controller_settings;
	s_packed_pap appearance;
	dword end;
};

struct s_packed_clc
{
	dword begin;
	long version;
	long size;
	long campaign_id;
	long map_id;
	s_block104 map_path;
	short challenge_level;
	byte is_cooperative;
	s_packed_ppr profiles[MAXIMUM_LOCAL_PROFILES];
	dword end;
};

#pragma pack(pop)

/* The next two make empty records, as packed_con_write and packed_pap_write do without a source. */
static inline void packed_con_clear(s_packed_con *packed)
{
	memset(packed, 0, sizeof(s_packed_con));
	packed->begin = 'bcon';
	packed->end = 'econ';
}

static inline void packed_pap_clear(s_packed_pap *packed)
{
	memset(packed, 0, sizeof(s_packed_pap));
	packed->begin = 'bpap';
	packed->end = 'epap';
}

/* Packs the rules of the game's variant; the limits, respawn time and weapons have a record of their own
   inside, 'uvr'. */
// @retail 0x1c5e10
void packed_vr_write(s_vr_source const *source, s_packed_vr *packed)
{
	packed->begin = 'bgvr';
	packed->variant_title = source->variant_title;
	packed->game_type = source->game_type;
	packed->inner_begin = 'buvr';
	packed->round_limit = source->round_limit;
	packed->score_limit = source->score_limit;
	packed->round_time_limit = source->round_time_limit;
	packed->unknown58 = source->unknown74;
	packed->respawn_time = source->respawn_time;
	packed->map_weapon_selection = source->map_weapon_selection;
	packed->starting_weapon = source->starting_weapon;
	packed->secondary_weapon = source->secondary_weapon;
	packed->inner_end = 'euvr';
	packed->end = 'egvr';
}

/* Packs a player's colors, model and emblem. Without a source the record is empty but has its tags. */
// @retail 0x1c5e80
void packed_pap_write(s_pap_source const *source, s_packed_pap *packed)
{
	if (!source)
	{
		memset(packed, 0, sizeof(s_packed_pap));
	}
	else
	{
		packed->colors = source->colors;
		packed->model = source->model;
		packed->emblem_foreground = source->emblem_foreground;
		packed->emblem_background = source->emblem_background;
		packed->emblem_flags = source->emblem_flags;
	}
	packed->begin = 'bpap';
	packed->end = 'epap';
}

/* Packs a player's controller settings. Without a source the record is empty but has its tags. */
// @retail 0x1c61c0
void packed_con_write(s_con_source const *source, s_packed_con *packed)
{
	if (!source)
	{
		memset(packed, 0, sizeof(s_packed_con));
	}
	else
	{
		packed->controller_flags = source->controller_flags;
		packed->button_layout = source->button_layout;
		packed->thumbstick_layout = source->thumbstick_layout;
		packed->look_sensitivity = source->look_sensitivity;
	}
	packed->begin = 'bcon';
	packed->end = 'econ';
}

/* Packs what a session knows of a player: name, appearance, clan, team and levels. */
// @retail 0x1c5ed0
void packed_pcn_write(s_pcn_source const *source, s_packed_pcn *packed)
{
	packed->begin = 'bpcn';
	packed->display_name = source->display_name;
	packed_pap_write(&source->appearance, &packed->appearance);
	packed->group_title = source->group_title;
	packed->online_group_id = source->group_identifier;
	packed->team_index = source->team_index;
	packed->handicap = source->handicap;
	packed->lobby_level = source->lobby_level;
	packed->highest_level = source->highest_level;
	packed->has_reached_betrayal_limit = source->has_reached_betrayal_limit;
	packed->voice_setting = source->voice_setting;
	packed->playlist_slot = source->rated_playlist_index;
	packed->adjusted_level = source->adjusted_level;
	packed->matchmaking_level = source->matchmaking_level;
	packed->matchmaking_rating = source->matchmaking_rating;
	packed->end = 'epcn';
}

/* Packs a player of the game with the place and score the player reached. */
// @retail 0x1c5fa0
void packed_pgd_write(s_pgd_source const *source, s_packed_pgd *packed)
{
	packed->begin = 'bgpd';
	packed->has_player = source->has_player;
	packed->machine_index = source->machine_index;
	packed->identity = source->identity;
	packed_pcn_write(&source->configuration, &packed->configuration);
	packed->standing = source->standing;
	packed->unknowna9 = source->unknowna1;
	packed->score = source->score;
	packed->end = 'egpd';
}

/* Packs a player profile. Without a source the record is empty but has its tags. */
// @retail 0x1c6210
void packed_ppr_write(s_ppr_source const *source, s_packed_ppr *packed)
{
	if (!source)
	{
		memset(packed, 0, sizeof(s_packed_ppr));
		packed_con_clear(&packed->controller_settings);
		packed_pap_clear(&packed->appearance);
	}
	else
	{
		packed->display_name = source->display_name;
		packed->gamertag = source->gamertag;
		packed->levels_by_difficulty = source->levels_by_difficulty;
		packed_con_write(&source->controller_settings, &packed->controller_settings);
		packed_pap_write(&source->appearance, &packed->appearance);
	}
	packed->begin = 'bppr';
	packed->end = 'eppr';
}

/* The start of an entry of g_player_slots, with the profile of its player. k_player_slot_signed_in_flag
   is set while the player is signed in. */
struct s_player_slot_profile
{
	dword flags;
	byte unknown004[0x14];
	s_ppr_source profile;
	long profile_index;
};

struct s_clc_source
{
	byte unknown000[0x14];
	long campaign_id;
	long map_id;
	s_block104 map_path;
	byte unknown120[0x12a - 0x120];
	short challenge_level;
	byte is_cooperative;
};

inline long local_profile_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < MAXIMUM_LOCAL_PROFILES - 1)
	{
		next = index + 1;
	}
	return next;
}

static inline void packed_ppr_clear(s_packed_ppr *packed)
{
	memset(packed, 0, sizeof(s_packed_ppr));
	packed_con_clear(&packed->controller_settings);
	packed_pap_clear(&packed->appearance);
	packed->begin = 'bppr';
	packed->end = 'eppr';
}

inline s_player_slot_profile *local_profile_slot_get(long index)
{
	s_player_slot_profile *slot = NULL;

	if (index != NONE)
	{
		slot = (s_player_slot_profile *)&g_player_slots[index];
	}
	return slot;
}

/* Copies the profile only if this slot is signed in. Returns the stored profile index or NONE if
   the slot is missing or signed out. */
PRIVATE __forceinline long player_slot_copy_active_profile(s_player_slot_profile const *slot, s_ppr_source *destination)
{
	long copied_index = NONE;
	if (slot && (slot->flags & k_player_slot_signed_in_flag))
	{
		*destination = slot->profile;
		copied_index = slot->profile_index;
	}
	return copied_index;
}

/* Packs a campaign level completion with four profiles. A missing profile index gives an empty
   tagged record. Both this record and packed_grs_write store the build number (0x2651) in size,
   though their actual sizes are 0x33b and 0x150bc bytes respectively. */
// @retail 0x1c5ca0
void packed_clc_write(s_clc_source const *source, s_packed_clc *packed)
{
	long slot_index;

	memset(packed, k_packed_record_fill_byte, sizeof(s_packed_clc));
	packed->begin = 'bclc';
	packed->version = k_packed_clc_version;
	packed->size = k_packed_build_number;
	packed->campaign_id = source->campaign_id;
	packed->map_id = source->map_id;
	packed->map_path = source->map_path;
	/* The repeated assignment matches the original code. */
	packed->campaign_id = source->campaign_id;
	packed->challenge_level = source->challenge_level;
	packed->is_cooperative = source->is_cooperative;
	for (slot_index = 0; slot_index != NONE; slot_index = local_profile_next(slot_index))
	{
		s_player_slot_profile *slot = local_profile_slot_get(slot_index);

		s_ppr_source profile;
		long profile_index = player_slot_copy_active_profile(slot, &profile);
		if (profile_index == NONE)
			packed_ppr_clear(&packed->profiles[slot_index]);
		else
			packed_ppr_write(&profile, &packed->profiles[slot_index]);
	}
	packed->end = 'eclc';
}

/* Each player has 45 damage categories, followed by player pairs and team statistics.
   The original copies 45 shorts per category despite having only seven in the source and sixteen in
   the destination, so successive copies overlap. */
struct s_damage_category_stats_source
{
	byte flag;
	byte unknown1;
	short statistics[k_damage_category_statistic_count];
};

struct s_pst_source
{
	short statistics[k_game_statistic_count];
	short medal_counts[k_medal_count];
	s_damage_category_stats_source damage_categories[k_damage_category_count];
};

struct s_sta_source
{
	s_pst_source entries[k_packed_player_count];
	short pairs[k_packed_player_count][k_packed_player_count][k_player_pair_statistic_count];
	short team_statistics[k_packed_team_count][k_game_statistic_count];
};

#pragma pack(push, 1)

struct s_packed_damage_category_stats
{
	byte flag;
	long count;
	short statistics[k_packed_damage_category_statistic_capacity];
};

struct s_packed_pst
{
	dword begin;
	long statistic_count;
	short statistics[k_packed_statistic_capacity];
	long medal_count;
	short medal_counts[k_packed_medal_capacity];
	long damage_category_count;
	s_packed_damage_category_stats damage_categories[k_packed_damage_category_capacity];
	dword end;
};

struct s_packed_sta_pair
{
	long count;
	short values[k_player_pair_statistic_count];
};

struct s_packed_team_statistics
{
	long count;
	short statistics[k_packed_statistic_capacity];
};

struct s_packed_sta
{
	dword begin;
	s_packed_pst entries[k_packed_player_count];
	s_packed_sta_pair pairs[k_packed_player_count][k_packed_player_count];
	s_packed_team_statistics team_statistics[k_packed_team_count];
	dword end;
};

#pragma pack(pop)

/* Writes a count and then that many shorts. */
static inline void packed_shorts_write(long *packed_count, short *packed, short const *source, long count)
{
	long i;

	*packed_count = count;
	for (i = 0; i < count; i++)
	{
		packed[i] = source[i];
	}
}

/* Packs player statistics and medals, two values per ordered player pair and 45 statistics per team. */
// @retail 0x1c6010
void packed_sta_write(s_sta_source const *source, s_packed_sta *packed)
{
	long i;
	long j;

	packed->begin = 'bsta';
	for (i = 0; i < k_packed_player_count; i++)
	{
		packed->entries[i].begin = 'bpst';
		packed_shorts_write(&packed->entries[i].statistic_count, packed->entries[i].statistics, source->entries[i].statistics, k_game_statistic_count);
		packed_shorts_write(&packed->entries[i].medal_count, packed->entries[i].medal_counts, source->entries[i].medal_counts, k_medal_count);
		packed->entries[i].damage_category_count = k_damage_category_count;
		for (j = 0; j < k_damage_category_count; j++)
		{
			packed->entries[i].damage_categories[j].flag = source->entries[i].damage_categories[j].flag;
			/* Passes 45 instead of k_damage_category_statistic_count (7) to match the original's code. */
			packed_shorts_write(&packed->entries[i].damage_categories[j].count, packed->entries[i].damage_categories[j].statistics, source->entries[i].damage_categories[j].statistics, 45);
		}
		packed->entries[i].end = 'epst';
	}
	for (i = 0; i < k_packed_player_count; i++)
	{
		for (j = 0; j < k_packed_player_count; j++)
		{
			packed_shorts_write(&packed->pairs[i][j].count, packed->pairs[i][j].values, source->pairs[i][j], k_player_pair_statistic_count);
		}
	}
	for (i = 0; i < k_packed_team_count; i++)
	{
		packed_shorts_write(&packed->team_statistics[i].count, packed->team_statistics[i].statistics, source->team_statistics[i], k_game_statistic_count);
	}
	packed->end = 'esta';
}

/* The result of one team. */
struct s_grs_entry_source
{
	byte has_participants;
	byte standing;
	short score;
	short matchmaking_level;
	byte unknown06[2];
	long matchmaking_rating;
	s_block0c team_identity;
};

struct s_mac_address
{
	byte address[k_mac_address_size];
};

/* One machine of the session. */
struct s_grs_mac_source
{
	s_mac_address mac;
	byte is_used;
	byte has_connection;
	byte hosts_game;
	byte was_initial_host;
	byte unknowna;
};

/* The results of a game, as online_result_upload_game_results gets them. */
struct s_grs_source
{
	byte unknown0000[4];
	long playlist_slot;
	s_block20x9 hopper_names;
	byte is_party_limited;
	byte hopper_has_teams;
	byte uses_team_parties;
	byte unknown012b[5];
	long game_id_low;
	long game_id_high;
	s_vr_source multiplayer_rules;
	byte unknown0210[0x268 - 0x210];
	long map_id;
	s_block104 map_path;
	byte has_start_time;
	byte unknown0371[3];
	long start_time;
	byte has_end_time;
	byte unknown0379[3];
	long end_time;
	byte unknown0380;
	byte unknown0381;
	byte unknown0382;
	byte unknown0383;
	s_pgd_source players[k_packed_player_count];
	s_grs_entry_source teams[k_packed_team_count];
	s_sta_source statistics;
	s_block8ca0 events;
	s_grs_mac_source machines[k_packed_machine_count];
};

#pragma pack(push, 1)

struct s_packed_grs_entry
{
	byte has_participants;
	byte standing;
	short score;
	short matchmaking_level;
	long matchmaking_rating;
	s_block0c team_identity;
};

struct s_packed_mac
{
	dword begin;
	s_mac_address mac;
	byte is_used;
	byte has_connection;
	byte hosts_game;
	byte was_initial_host;
	byte unknowne;
	dword end;
};

struct s_packed_grs
{
	dword begin;
	long version;
	long size;
	long playlist_slot;
	s_block20x9 hopper_names;
	byte is_party_limited;
	byte hopper_has_teams;
	byte uses_team_parties;
	byte unknown0133;
	long game_id_low;
	long game_id_high;
	s_packed_vr multiplayer_rules;
	long map_id;
	s_block104 map_path;
	byte has_start_time;
	long start_time;
	byte has_end_time;
	long end_time;
	byte unknown02b9;
	byte unknown02ba;
	byte unknown02bb;
	s_packed_pgd players[k_packed_player_count];
	s_packed_grs_entry teams[k_packed_team_count];
	s_packed_sta statistics;
	dword eve_begin;
	s_block8ca0 events;
	dword eve_end;
	s_packed_con controller_settings[MAXIMUM_LOCAL_PROFILES];
	s_packed_mac machines[k_packed_machine_count];
	dword end;
};

#pragma pack(pop)

/* Packs the results of a game: the playlist, the rules, the players, the teams, the statistics, the events,
   the controller settings of the local players and the machines. The record has 0x150bc bytes, and those
   that no field writes stay 0xcd. */
// @retail 0x1c59a0
void packed_grs_write(s_grs_source const *source, s_packed_grs *packed)
{
	long i;
	long slot_index;

	memset(packed, k_packed_record_fill_byte, sizeof(s_packed_grs));
	packed->begin = 'bgrs';
	packed->version = k_packed_grs_version;
	packed->size = k_packed_build_number;
	/* The original writes the end time here and again with the other times. */
	packed->end_time = source->end_time;
	packed->playlist_slot = source->playlist_slot;
	i = 0;
	do
	{
		packed->hopper_names = source->hopper_names;
		i++;
	}
	while (i < k_packed_hopper_language_count);
	packed->is_party_limited = source->is_party_limited;
	packed->hopper_has_teams = source->hopper_has_teams;
	packed->uses_team_parties = source->uses_team_parties;
	packed->game_id_low = source->game_id_low;
	packed->game_id_high = source->game_id_high;
	packed_vr_write(&source->multiplayer_rules, &packed->multiplayer_rules);
	packed->map_id = source->map_id;
	packed->map_path = source->map_path;
	packed->has_start_time = source->has_start_time;
	packed->start_time = source->start_time;
	packed->has_end_time = source->has_end_time;
	packed->end_time = source->end_time;
	packed->unknown02b9 = source->unknown0380;
	packed->unknown02ba = source->unknown0381;
	packed->unknown02bb = source->unknown0382;
	for (i = 0; i < k_packed_player_count; i++)
	{
		packed_pgd_write(&source->players[i], &packed->players[i]);
	}
	for (i = 0; i < k_packed_team_count; i++)
	{
		s_packed_grs_entry *packed_entry = &packed->teams[i];
		s_grs_entry_source const *entry = &source->teams[i];

		packed_entry->has_participants = entry->has_participants;
		packed_entry->standing = entry->standing;
		packed_entry->score = entry->score;
		packed_entry->matchmaking_level = entry->matchmaking_level;
		packed_entry->matchmaking_rating = entry->matchmaking_rating;
		packed_entry->team_identity = entry->team_identity;
	}
	packed_sta_write(&source->statistics, &packed->statistics);
	packed->eve_begin = 'beve';
	packed->events = source->events;
	packed->eve_end = 'eeve';
	for (slot_index = 0; slot_index != NONE; slot_index = local_profile_next(slot_index))
	{
		s_player_slot_profile *slot = local_profile_slot_get(slot_index);
		s_ppr_source profile;
		s_packed_con *packed_con;

		if (slot && (slot->flags & k_player_slot_signed_in_flag))
		{
			profile = slot->profile;
		}
		else
		{
			memset(&profile, 0, sizeof(profile));
		}
		packed_con = &packed->controller_settings[slot_index];
		packed_con->controller_flags = profile.controller_settings.controller_flags;
		packed_con->button_layout = profile.controller_settings.button_layout;
		packed_con->thumbstick_layout = profile.controller_settings.thumbstick_layout;
		packed_con->look_sensitivity = profile.controller_settings.look_sensitivity;
		packed_con->begin = 'bcon';
		packed_con->end = 'econ';
	}
	for (i = 0; i < k_packed_machine_count; i++)
	{
		s_grs_mac_source const *mac_source;
		s_packed_mac *mac;

		packed->machines[i].begin = 'bmac';
		mac = &packed->machines[i];
		mac_source = &source->machines[i];
		mac->mac = mac_source->mac;
		mac->is_used = mac_source->is_used;
		mac->has_connection = mac_source->has_connection;
		mac->hosts_game = mac_source->hosts_game;
		mac->was_initial_host = mac_source->was_initial_host;
		mac->unknowne = mac_source->unknowna;
		mac->end = 'emac';
	}
	packed->end = 'egrs';
}
