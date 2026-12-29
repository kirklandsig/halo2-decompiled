// @flags /O2 /Ob1 /Gr
/* Packs game results and campaign level completions for upload to the online service. The fields have no
   padding. Matching begin and end tags enclose each upload and many of its sections. Start at packed_grs_write
   at the end for game results or packed_clc_write for a campaign level completion. */

#include "base_definitions.h"
#include "languages.h"
#include "globals.h"
#include <string.h>
#include "packed_game_results.h"
#include "game_results_object.h"
#include "player_slots.h"
#include "network_session_codecs.h"
#include "network_session_records.h"

enum
{
	k_packed_record_fill_byte = 0xcd,
	k_packed_clc_version = 1,
	k_packed_grs_version = 6,
	k_packed_statistic_capacity = 64,
	k_packed_medal_capacity = 48,
	k_packed_damage_category_capacity = 64,
	k_packed_damage_category_statistic_capacity = 16,
	// The upload copies 45 shorts starting at the first of seven counters.
	// The destination reserves space for only 16 shorts per category.
	k_packed_damage_category_copy_count = 45
};

/* Where the layout of the upload differs from the game's, two records describe a section.
   s_..._source is this file's view of a record the game keeps elsewhere, such as s_game_results.
   s_packed_... is the section of the upload written from it. The short names identify the sections.
     clc  a campaign level completion, with a ppr section for each controller
     grs  the results of a multiplayer game, with all the sections below except ppr
     vr   the rules of the game variant (tags 'bgvr' and 'egvr')
     pgd  a player slot with its identity, place and score (tags 'bgpd' and 'egpd')
     pcn  the player's settings, including name, appearance, clan, team, levels and rating
     pap  a player's colors, model and emblem
     con  a controller's settings
     ppr  a player profile
     sta  statistics for players, pairs of players and teams
     pst  the statistics, medals and damage categories of one player
     mac  a machine's hardware address, connection and current and initial host flags
     eve  the circular event buffer in grs, with no record of its own
   The other sections stand between tags made of a b or an e and the name, as in 'bpap' and 'epap'. */

// The packer copies each s_result_ block whole. Their sizes and alignment preserve the source field offsets.
struct s_result_name
{
	dword words[sizeof(((s_player_profile *)0)->name) / sizeof(dword)];
};

// The rules of the game variant (s_game_variant). Of the named fields the upload leaves out the header, the rule
// flags, the player and life limits and the weapon respawn rate. What menu setting 0x0e controls is unknown.
struct s_vr_source
{
	long variant_header;
	s_result_name variant_title;
	long game_type;
	dword rule_flags;
	long round_limit;
	long score_limit;
	long round_time_limit;
	byte skipped_menu_setting_0e_and_gap[0x74 - 0x58];
	long menu_setting_0f;                      /* 0 through 16, default 16. What it sets is unknown. */
	long living_player_limit;
	long starting_lives;
	long respawn_time;
	byte skipped_respawn_shield_team_and_vehicle_settings[0xd4 - 0x84];
	byte map_pickup_palette;
	byte weapon_respawn_rate;
	byte primary_starting_weapon;
	byte secondary_starting_weapon;
};

// The part of a player's appearance (s_player_appearance) that the upload keeps: the model, the emblem and
// four palette indices of one byte each, held together in colors.
struct s_pap_source
{
	long colors;
	byte model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
};

// How a profile sets up its controller. s_player_profile holds these fields from controller_flags on.
struct s_con_source
{
	long controller_flags;
	byte button_layout;
	byte thumbstick_layout;
	byte look_sensitivity;
};

struct s_result_gamertag
{
	dword words[sizeof(((s_player_profile *)0)->gamertag) / sizeof(dword)];
};

struct s_result_campaign_levels
{
	dword levels[NUMBEROF(((s_player_profile *)0)->furthest_levels)];
};

struct s_result_clan_name
{
	dword words[sizeof(((s_player_properties *)0)->clan_name) / sizeof(dword)];
};

/* The 12 bytes that identify a player (s_message_identity), as shorts because they start at offset 2 of
   s_pgd_source. */
struct s_result_unaligned_identity
{
	short words[sizeof(s_message_identity) / sizeof(short)];
};

// A player's settings in the results, with the layout of s_player_properties. They come from the starting roster.
// During play the recorder copies the player's current settings over them.
struct s_pcn_source
{
	s_result_name display_name;
	s_pap_source appearance;
	byte remaining_appearance[sizeof(s_player_appearance) - sizeof(s_pap_source)];
	s_result_clan_name clan_name;
	s_message_identity clan_id;
	byte team_index;
	byte handicap;
	byte lobby_level;
	byte highest_level;
	byte has_reached_betrayal_limit;
	byte playlist_access_level;
	byte padding_before_rated_playlist_index[2];
	long rated_playlist_index;
	short adjusted_skill_level;
	short hopper_skill_level;
	long matchmaking_rating;
};

// A player slot of the results (s_game_results_player_view), with its settings, place and score.
struct s_pgd_source
{
	byte has_player;
	byte machine_index;
	s_result_unaligned_identity identity;
	byte padding_before_configuration[2];
	s_pcn_source configuration;
	byte standing;
	byte spare_result_byte;  /* Full player updates carry this byte unchanged. */
	short score;
};

// A saved profile (s_player_profile). The upload copies the name, the 16-byte gamertag, the furthest campaign
// levels at each difficulty, the controls and the appearance. It skips the last campaign level and last playlist.
struct s_ppr_source
{
	byte skipped_profile_header[8];  // Includes the profile flags.
	s_result_name name;
	s_result_gamertag gamertag;
	byte skipped_campaign_and_playlist_settings[0xec - 0x58];
	s_result_campaign_levels furthest_levels;
	s_con_source controller_settings;
	byte skipped_bytes_before_appearance[0x118 - 0x104];  // What they hold is unknown.
	s_pap_source appearance;
	byte remaining_profile[sizeof(s_player_profile) - 0x120];
};

struct s_result_map_path
{
	dword words[sizeof(g_game_results.map_path) / sizeof(dword)];
};

/* The name of the matchmaking playlist (hopper) in nine languages. The results keep 0x20 bytes of UTF-16 for each.
   The recorder converts them from the playlist's own names, which are 0x10 bytes of UTF-8. */
struct s_result_hopper_names
{
	dword names[k_language_count][sizeof(g_game_results.names[0]) / sizeof(dword)];
};

struct s_result_event_buffer
{
	dword words[sizeof(g_game_results.events) / sizeof(dword)];
};

#pragma pack(push, 1)

struct s_packed_vr
{
	dword begin;
	s_result_name variant_title;
	long game_type;
	dword inner_begin;
	long round_limit;
	long score_limit;
	long round_time_limit;
	long menu_setting_0f;
	long respawn_time;
	byte map_pickup_palette;
	byte primary_starting_weapon;
	byte secondary_starting_weapon;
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
	s_result_name display_name;
	s_packed_pap appearance;
	s_result_clan_name clan_name;
	s_message_identity clan_id;
	byte team_index;
	byte handicap;
	byte lobby_level;
	byte highest_level;
	byte has_reached_betrayal_limit;
	byte playlist_access_level;
	long rated_playlist_index;
	short adjusted_skill_level;
	short hopper_skill_level;
	long matchmaking_rating;
	dword end;
};

struct s_packed_pgd
{
	dword begin;
	byte has_player;
	byte machine_index;
	s_result_unaligned_identity identity;
	s_packed_pcn configuration;
	byte standing;
	byte spare_result_byte;
	short score;
	dword end;
};

struct s_packed_ppr
{
	dword begin;
	s_result_name name;
	s_result_gamertag gamertag;
	s_result_campaign_levels furthest_levels;
	s_packed_con controller_settings;
	s_packed_pap appearance;
	dword end;
};

struct s_packed_clc
{
	dword begin;
	long version;
	long build_number;
	long campaign_id;
	long map_id;
	s_result_map_path map_path;
	short difficulty;
	byte is_cooperative;
	s_packed_ppr profiles[k_player_slot_count];
	dword end;
};

#pragma pack(pop)

CHECK_SIZE(s_pcn_source, sizeof(s_player_properties));
CHECK_OFFSET(s_pcn_source, playlist_access_level, offsetof(s_player_properties, access_level));
CHECK_SIZE(s_pgd_source, sizeof(s_game_results_player_view));
CHECK_SIZE(s_ppr_source, sizeof(s_player_profile));
CHECK_OFFSET(s_ppr_source, controller_settings, offsetof(s_player_profile, controller_flags));
CHECK_SIZE(s_packed_clc, (int)k_packed_level_result_size);

/* Clears a record of controller settings and gives it its tags, as packed_con_write does with a null source. */
static inline void packed_con_clear(s_packed_con *packed)
{
	memset(packed, 0, sizeof(s_packed_con));
	packed->begin = 'bcon';
	packed->end = 'econ';
}

/* Clears an appearance record and gives it its tags, as packed_pap_write does with a null source. */
static inline void packed_pap_clear(s_packed_pap *packed)
{
	memset(packed, 0, sizeof(s_packed_pap));
	packed->begin = 'bpap';
	packed->end = 'epap';
}

// Packs the rules of the game variant. Round limits, respawning and weapons have a separate 'uvr' section.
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
	packed->menu_setting_0f = source->menu_setting_0f;
	packed->respawn_time = source->respawn_time;
	packed->map_pickup_palette = source->map_pickup_palette;
	packed->primary_starting_weapon = source->primary_starting_weapon;
	packed->secondary_starting_weapon = source->secondary_starting_weapon;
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

/* Packs the settings that the results keep for a player: name, appearance, clan, team, handicap, levels,
   whether the player has reached the betrayal limit, playlist access and matchmaking rating. */
// @retail 0x1c5ed0
void packed_pcn_write(s_pcn_source const *source, s_packed_pcn *packed)
{
	packed->begin = 'bpcn';
	packed->display_name = source->display_name;
	packed_pap_write(&source->appearance, &packed->appearance);
	packed->clan_name = source->clan_name;
	packed->clan_id = source->clan_id;
	packed->team_index = source->team_index;
	packed->handicap = source->handicap;
	packed->lobby_level = source->lobby_level;
	packed->highest_level = source->highest_level;
	packed->has_reached_betrayal_limit = source->has_reached_betrayal_limit;
	packed->playlist_access_level = source->playlist_access_level;
	packed->rated_playlist_index = source->rated_playlist_index;
	packed->adjusted_skill_level = source->adjusted_skill_level;
	packed->hopper_skill_level = source->hopper_skill_level;
	packed->matchmaking_rating = source->matchmaking_rating;
	packed->end = 'epcn';
}

/* Packs a slot's identity, settings, place and score even if the slot is unused. */
// @retail 0x1c5fa0
void packed_pgd_write(s_pgd_source const *source, s_packed_pgd *packed)
{
	packed->begin = 'bgpd';
	packed->has_player = source->has_player;
	packed->machine_index = source->machine_index;
	packed->identity = source->identity;
	packed_pcn_write(&source->configuration, &packed->configuration);
	packed->standing = source->standing;
	packed->spare_result_byte = source->spare_result_byte;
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
		packed->name = source->name;
		packed->gamertag = source->gamertag;
		packed->furthest_levels = source->furthest_levels;
		packed_con_write(&source->controller_settings, &packed->controller_settings);
		packed_pap_write(&source->appearance, &packed->appearance);
	}
	packed->begin = 'bppr';
	packed->end = 'eppr';
}

// A controller slot (s_player_slot_view) with its profile divided into the blocks the upload copies.
struct s_profile_slot_source
{
	dword flags;
	byte skipped_slot_identity[0x14];
	s_ppr_source profile;
	long profile_index;
};

CHECK_OFFSET(s_profile_slot_source, profile, offsetof(s_player_slot_view, profile));
CHECK_OFFSET(s_profile_slot_source, profile_index, offsetof(s_player_slot_view, profile_index));

// The options of the finished campaign level. campaign_advance_to_next_map copies the s_game_options part of
// s_current_game starting at game_mode and passes that copy.
struct s_clc_source
{
	byte skipped_game_mode_through_random_state[0x14];
	long campaign_id;
	long map_id;
	s_result_map_path map_path;
	byte skipped_starting_bsp_and_flags[0x12a - 0x120];
	short difficulty;
	byte is_cooperative;
};

CHECK_OFFSET(s_clc_source, difficulty, offsetof(s_current_game, difficulty) - offsetof(s_current_game, game_mode));

// Returns the next controller slot, or NONE after the last slot or for an invalid index.
// The caller starts with slot zero. NONE ends the walk and does not restart it.
inline long local_profile_next(long index)
{
	long next = NONE;

	if (index >= 0 && index < k_player_slot_count - 1)
	{
		next = index + 1;
	}
	return next;
}

// Writes an empty tagged profile, including the tags for controls and appearance.
static inline void packed_ppr_clear(s_packed_ppr *packed)
{
	memset(packed, 0, sizeof(s_packed_ppr));
	packed_con_clear(&packed->controller_settings);
	packed_pap_clear(&packed->appearance);
	packed->begin = 'bppr';
	packed->end = 'eppr';
}

// Returns a view of the controller slot with its profile divided into the blocks the upload copies.
// Returns null for NONE.
inline s_profile_slot_source *local_profile_slot_get(long index)
{
	s_profile_slot_source *slot = NULL;

	if (index != NONE)
	{
		slot = (s_profile_slot_source *)&g_player_slots[index];
	}
	return slot;
}

/* Copies a signed-in slot's profile and returns its index, even if NONE.
   A missing or signed-out slot returns NONE without copying. */
PRIVATE __forceinline long player_slot_copy_active_profile(s_profile_slot_source const *slot, s_ppr_source *destination)
{
	long copied_index = NONE;
	if (slot && (slot->flags & _player_slot_flag_signed_in))
	{
		*destination = slot->profile;
		copied_index = slot->profile_index;
	}
	return copied_index;
}

// Packs a campaign level completion with a tagged profile for every controller, even an empty slot.
// @retail 0x1c5ca0
void packed_clc_write(s_clc_source const *source, s_packed_clc *packed)
{
	long slot_index;

	memset(packed, k_packed_record_fill_byte, sizeof(s_packed_clc));
	packed->begin = 'bclc';
	packed->version = k_packed_clc_version;
	packed->build_number = k_game_build_number;
	packed->campaign_id = source->campaign_id;
	packed->map_id = source->map_id;
	packed->map_path = source->map_path;
	/* The campaign ID is written a second time to match the original's code. */
	packed->campaign_id = source->campaign_id;
	packed->difficulty = source->difficulty;
	packed->is_cooperative = source->is_cooperative;

	// A signed-in slot without a profile index also gets an empty record.
	for (slot_index = 0; slot_index != NONE; slot_index = local_profile_next(slot_index))
	{
		s_profile_slot_source *slot = local_profile_slot_get(slot_index);

		s_ppr_source profile;
		long profile_index = player_slot_copy_active_profile(slot, &profile);
		if (profile_index == NONE)
			packed_ppr_clear(&packed->profiles[slot_index]);
		else
			packed_ppr_write(&profile, &packed->profiles[slot_index]);
	}
	packed->end = 'eclc';
}

/* What the results count for a player in one damage category. The counters follow a flag word, of which the upload
   keeps the low byte. The packer copies 45 shorts from the first of the seven counters on, including the
   flag words of later categories. The copy can reach the next player's statistics or, in the last row,
   the player pairs. */
struct s_damage_category_stats_source
{
	byte category_flag;
	byte skipped_category_flag_high_byte;
	short statistics[k_results_category_statistics];
};

/* A player's row of counters: statistics, medals and damage categories. */
struct s_pst_source
{
	short statistics[k_results_statistic_count];
	short medal_counts[k_game_medal_count];
	s_damage_category_stats_source damage_categories[k_results_damage_categories];
};

/* All counters of the results (s_game_results_counters): the player rows, then kills and deaths for each pair of
   players, then team statistics. */
struct s_sta_source
{
	s_pst_source player_rows[k_results_slot_count];
	short pairs[k_results_slot_count][k_results_slot_count][k_results_pair_statistics];
	short team_statistics[k_results_slot_count][k_results_statistic_count];
};
CHECK_SIZE(s_pst_source, k_results_player_stride * sizeof(short));
CHECK_SIZE(s_sta_source, sizeof(s_game_results_counters));

#pragma pack(push, 1)

struct s_packed_damage_category_stats
{
	byte category_flag;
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
	short values[k_results_pair_statistics];
};

struct s_packed_team_statistics
{
	long count;
	short statistics[k_packed_statistic_capacity];
};

struct s_packed_sta
{
	dword begin;
	s_packed_pst player_rows[k_results_slot_count];
	s_packed_sta_pair pairs[k_results_slot_count][k_results_slot_count];
	s_packed_team_statistics team_statistics[k_results_slot_count];
	dword end;
};

#pragma pack(pop)

// Copies a run of 16-bit words and records its length in the upload.
// For damage categories the run includes bytes from later records.
static inline void packed_shorts_write(long *packed_count, short *packed, short const *source, long count)
{
	long i;

	*packed_count = count;
	for (i = 0; i < count; i++)
	{
		packed[i] = source[i];
	}
}

// Packs player statistics and medals, kills and deaths for each pair of players, and team statistics.
// Copies each counter as a whole short, including its top bit (has_new_value in s_game_results_counter),
// and records how many shorts were copied.
// @retail 0x1c6010
void packed_sta_write(s_sta_source const *source, s_packed_sta *packed)
{
	long i;
	long j;

	packed->begin = 'bsta';

	// Each player has a row of statistics, medals and damage categories.
	for (i = 0; i < k_results_slot_count; i++)
	{
		packed->player_rows[i].begin = 'bpst';
		packed_shorts_write(&packed->player_rows[i].statistic_count, packed->player_rows[i].statistics,
			source->player_rows[i].statistics, k_results_statistic_count);
		packed_shorts_write(&packed->player_rows[i].medal_count, packed->player_rows[i].medal_counts,
			source->player_rows[i].medal_counts, k_game_medal_count);
		packed->player_rows[i].damage_category_count = k_results_damage_categories;
		for (j = 0; j < k_results_damage_categories; j++)
		{
			packed->player_rows[i].damage_categories[j].category_flag =
				source->player_rows[i].damage_categories[j].category_flag;
			/* As in the original, the game copies 45 shorts from a row of seven into space for sixteen.
			   The excess runs into the next two packed categories. The next pass writes over it, so each
			   category ends up with its first sixteen shorts, although its count says 45. The excess of
			   the last category stays in the two spare slots after it.
			   For the last category of the last player, 38 of the shorts come from the player pairs. */
			packed_shorts_write(&packed->player_rows[i].damage_categories[j].count,
				packed->player_rows[i].damage_categories[j].statistics,
				source->player_rows[i].damage_categories[j].statistics, k_packed_damage_category_copy_count);
		}
		packed->player_rows[i].end = 'epst';
	}

	// Record kills and deaths in both directions for each pair of players.
	for (i = 0; i < k_results_slot_count; i++)
	{
		for (j = 0; j < k_results_slot_count; j++)
		{
			packed_shorts_write(&packed->pairs[i][j].count, packed->pairs[i][j].values,
				source->pairs[i][j], k_results_pair_statistics);
		}
	}

	// Team totals use the same statistic order as player totals.
	for (i = 0; i < k_results_slot_count; i++)
	{
		packed_shorts_write(&packed->team_statistics[i].count, packed->team_statistics[i].statistics,
			source->team_statistics[i], k_results_statistic_count);
	}
	packed->end = 'esta';
}

/* A team's place, score, level, rating and identity (s_game_results_team_entry). If the playlist makes each
   party a team, each team in the starting roster gets its first active player's clan ID. Other teams have
   a zero identity. The upload copies it as a single s_message_identity. */
struct s_grs_team_source
{
	byte active;
	byte standing;
	short score;
	short matchmaking_level;
	byte padding_before_matchmaking_rating[2];
	long matchmaking_rating;
	s_message_identity identity;
};

/* A machine of the game (s_game_results_machine). The upload copies the six bytes of its hardware address
   together. */
struct s_grs_mac_source
{
	s_machine_address hardware_address;
	byte used;
	byte connected;
	byte is_hosting;
	byte was_initial_host;
	byte extra_machine_flag;  /* The host sends one bit after the two host flags. The upload stores a byte. */
};

// The results of a game as packed_grs_write reads them, from g_game_results.valid on. The upload omits the
// valid, final and is_incomplete flags. s_match_player_rating_collection in online_session_and_ratings.cpp
// starts at the same place but does without the events and machine addresses.
struct s_grs_source
{
	byte valid;
	byte final;
	byte is_incomplete;
	byte padding_before_hopper_index;
	long hopper_index;
	s_result_hopper_names hopper_names;
	byte is_party_limited;
	byte hopper_has_teams;
	byte uses_team_parties;
	byte team_mode;
	byte unused_before_round_id[4];
	long round_id_low;
	long round_id_high;
	s_vr_source multiplayer_rules;
	byte remaining_rules[sizeof(g_game_results.options) - sizeof(s_vr_source)];
	long map_id;
	s_result_map_path map_path;
	byte has_start_time;
	byte padding_before_start_time[3];
	long start_time;
	byte has_end_time;
	byte padding_before_end_time[3];
	long end_time;
	byte first_record_prefix_0;
	byte first_record_prefix_1;
	byte first_record_prefix_2;
	byte first_record_prefix_3;  /* The upload omits this byte. */
	s_pgd_source players[k_results_slot_count];
	s_grs_team_source teams[k_results_slot_count];
	s_sta_source statistics;
	s_result_event_buffer events;
	s_grs_mac_source machines[k_results_slot_count];
};

#pragma pack(push, 1)

struct s_packed_grs_team
{
	byte active;
	byte standing;
	short score;
	short matchmaking_level;
	long matchmaking_rating;
	s_message_identity identity;
};

struct s_packed_mac
{
	dword begin;
	s_machine_address hardware_address;
	byte used;
	byte connected;
	byte is_hosting;
	byte was_initial_host;
	byte extra_machine_flag;
	dword end;
};

struct s_packed_grs
{
	dword begin;
	long version;
	long build_number;
	long hopper_index;
	s_result_hopper_names hopper_names;
	byte is_party_limited;
	byte hopper_has_teams;
	byte uses_team_parties;
	byte unwritten_team_mode;  /* The packer skips the source's team_mode and leaves the fill byte here. */
	long round_id_low;
	long round_id_high;
	s_packed_vr multiplayer_rules;
	long map_id;
	s_result_map_path map_path;
	byte has_start_time;
	long start_time;
	byte has_end_time;
	long end_time;
	byte first_record_prefix_0;
	byte first_record_prefix_1;
	byte first_record_prefix_2;
	s_packed_pgd players[k_results_slot_count];
	s_packed_grs_team teams[k_results_slot_count];
	s_packed_sta statistics;
	dword eve_begin;
	s_result_event_buffer events;
	dword eve_end;
	s_packed_con controller_settings[k_player_slot_count];
	s_packed_mac machines[k_results_slot_count];
	dword end;
};

#pragma pack(pop)

CHECK_SIZE(s_grs_team_source, sizeof(s_game_results_team_entry));
CHECK_SIZE(s_grs_mac_source, sizeof(s_game_results_machine));
CHECK_OFFSET(s_grs_source, players, offsetof(s_game_results, players) - offsetof(s_game_results, valid));
CHECK_OFFSET(s_grs_source, statistics, offsetof(s_game_results, counters) - offsetof(s_game_results, valid));
CHECK_OFFSET(s_grs_source, events, offsetof(s_game_results, events) - offsetof(s_game_results, valid));
CHECK_OFFSET(s_grs_source, machines, offsetof(s_game_results, machines) - offsetof(s_game_results, valid));
CHECK_SIZE(s_packed_grs, k_packed_grs_size);

// Packs the results of a game for upload, including the playlist, rules, players, teams, statistics, events,
// local controller settings and machines. Spare statistic slots retain the fill pattern except where the
// damage category copies overwrite them.
// @retail 0x1c59a0
void packed_grs_write(s_grs_source const *source, s_packed_grs *packed)
{
	long index;
	long slot_index;

	memset(packed, k_packed_record_fill_byte, sizeof(s_packed_grs));
	packed->begin = 'bgrs';
	packed->version = k_packed_grs_version;
	packed->build_number = k_game_build_number;
	/* end_time is written here and again alongside start_time below to match the original's code. */
	packed->end_time = source->end_time;

	// Copy the playlist's index and names, then whether it limits the party size, has teams and makes each
	// party a team.
	packed->hopper_index = source->hopper_index;
	index = 0;
	do
	{
		// The loop copies the whole table on each pass to match the original's code.
		// All nine names are copied nine times.
		packed->hopper_names = source->hopper_names;
		index++;
	}
	while (index < k_language_count);
	packed->is_party_limited = source->is_party_limited;
	packed->hopper_has_teams = source->hopper_has_teams;
	packed->uses_team_parties = source->uses_team_parties;

	// Copy the game ID, rules, map and times.
	packed->round_id_low = source->round_id_low;
	packed->round_id_high = source->round_id_high;
	packed_vr_write(&source->multiplayer_rules, &packed->multiplayer_rules);
	packed->map_id = source->map_id;
	packed->map_path = source->map_path;
	packed->has_start_time = source->has_start_time;
	packed->start_time = source->start_time;
	packed->has_end_time = source->has_end_time;
	packed->end_time = source->end_time;

	// The first player view starts four bytes into the first player record.
	// The upload keeps the first three of those bytes and skips the fourth.
	packed->first_record_prefix_0 = source->first_record_prefix_0;
	packed->first_record_prefix_1 = source->first_record_prefix_1;
	packed->first_record_prefix_2 = source->first_record_prefix_2;

	// Keep every player and team slot so the statistics still refer to the same participants.
	for (index = 0; index < k_results_slot_count; index++)
	{
		packed_pgd_write(&source->players[index], &packed->players[index]);
	}
	for (index = 0; index < k_results_slot_count; index++)
	{
		s_packed_grs_team *packed_team = &packed->teams[index];
		s_grs_team_source const *team = &source->teams[index];

		packed_team->active = team->active;
		packed_team->standing = team->standing;
		packed_team->score = team->score;
		packed_team->matchmaking_level = team->matchmaking_level;
		packed_team->matchmaking_rating = team->matchmaking_rating;
		packed_team->identity = team->identity;
	}

	// Copy all event slots in storage order, omitting the next event index.
	packed_sta_write(&source->statistics, &packed->statistics);
	packed->eve_begin = 'beve';
	packed->events = source->events;
	packed->eve_end = 'eeve';

	// Pack the controller settings of every controller slot. A signed-out slot gives zeros.
	// Unlike packed_clc_write, this does not check the profile index. A signed-in slot gives its settings
	// even if that index is NONE.
	for (slot_index = 0; slot_index != NONE; slot_index = local_profile_next(slot_index))
	{
		s_profile_slot_source *slot = local_profile_slot_get(slot_index);
		s_ppr_source profile;
		s_packed_con *packed_con;

		if (slot && (slot->flags & _player_slot_flag_signed_in))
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

	// Include each machine's connection status and both host flags.
	for (index = 0; index < k_results_slot_count; index++)
	{
		s_grs_mac_source const *mac_source;
		s_packed_mac *mac;

		packed->machines[index].begin = 'bmac';
		mac = &packed->machines[index];
		mac_source = &source->machines[index];
		mac->hardware_address = mac_source->hardware_address;
		mac->used = mac_source->used;
		mac->connected = mac_source->connected;
		mac->is_hosting = mac_source->is_hosting;
		mac->was_initial_host = mac_source->was_initial_host;
		mac->extra_machine_flag = mac_source->extra_machine_flag;
		mac->end = 'emac';
	}
	packed->end = 'egrs';
}
