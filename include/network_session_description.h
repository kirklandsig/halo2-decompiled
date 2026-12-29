/* A party advertises its name, map, open slots, players and scores to the session browser.
   The host sends the same listing in replies to searches and quality of service probes. */

#ifndef NETWORK_SESSION_DESCRIPTION_H
#define NETWORK_SESSION_DESCRIPTION_H

#include "base_definitions.h"
#include "player_team_colors.h"
#include <stddef.h>
#include <xtl.h>
#include "layout_checks.h"
#include "network_session_records.h"

enum
{
	k_session_description_version = 2,
	k_session_description_maximum_build = 0xfffe,
	k_session_description_party_purpose_limit = 5,
	k_session_description_name_length = k_session_player_name_length,
	k_session_description_maximum_players = MAXIMUM_PLAYERS_PER_SESSION,
	k_session_description_maximum_teams = 8,
	k_session_description_optional_bytes = 12,

	/* Bit widths shared with the matchmaking probe reply in s_session_description_payload. */
	k_description_version_bits = 8,
	k_description_local_key_bits = 2,          /* unlisted here, uses_local_transport in the probe reply */
	k_description_protocol_bits = 3,
	k_description_build_bits = 16              /* a build number plus one */
};

/* What clock_seconds counts in s_session_description. Without a running game,
   clock_kind and clock_seconds are both zero. */
enum e_session_clock_kind
{
	_session_clock_none,
	_session_clock_time_played,
	_session_clock_time_left,       /* in a round with a time limit */

	k_session_clock_kind_count
};

struct s_bitstream;

/* The online ID of a player, an XUID, in words. The list of these IDs below starts at 0xbe, an address that suits
   only words. Matchmaking uses dwords in s_message_identity. */
struct s_session_player_identifier
{
	word words[sizeof(XUID) / sizeof(word)];
};

/* The listing of one session. XNKID, XNKEY and XNADDR are the console's types for the ID and the key of a session
   and the address of a machine. The host fills the parallel player lists in display order. Only player_count
   entries are in use. */
struct s_session_description
{
	short version;           /* the host sends k_session_description_version, the decoder accepts any version */
	short unlisted;          /* a nonzero value hides the listing and selects a local key when joining */
	long protocol;           /* the decoder accepts 0 through k_network_session_protocol */
	/* Valid build numbers on the wire decode to 1 through k_session_description_maximum_build or NONE.
	   In memory, session_description_valid checks the upper bound only for build. */
	long build;
	long compatible_build;
	short network_type;      /* an e_network_session_type */
	short session_kind;      /* an e_network_session_kind */
	short privacy;           /* an e_network_session_privacy */
	byte padding_before_name[2];
	wchar_t name[k_session_description_name_length];
	XNKID session_id;
	XNKEY key;
	XNADDR host_address;
	short public_open;
	short private_open;
	short public_used;
	short private_used;
	short party_purpose;     /* an e_party_purpose, own game or matchmaking. The decoder accepts 0 through 4. */
	short state;             /* an e_session_manager_state */
	long engine_type;        /* s_game_variant::engine_type */
	long campaign_id;        /* NONE for a multiplayer game */
	long difficulty;         /* 0 through 3, or NONE */
	long map_id;             /* NONE if the party has no map selected */
	union
	{
		bool teams;
		byte teams_byte;
	};
	byte padding_before_clock_kind[3];
	long clock_kind;         /* an e_session_clock_kind */
	long clock_seconds;
	short player_count;
	s_session_player_identifier player_id_list[k_session_description_maximum_players];
	wchar_t player_names[k_session_description_maximum_players][k_session_description_name_length];
	byte padding_before_player_scores[2];
	long player_scores[k_session_description_maximum_players];
	short player_teams[k_session_description_maximum_players];  /* NONE for no team */
	s_player_appearance player_appearances[k_session_description_maximum_players];
	dword team_mask;         /* Each set bit selects a team score. */
	/* The host gives an inactive team the score NONE. The stream holds team_mask first, then a mask
	   of the teams whose scores follow. The decoder stores scores for teams in both masks and
	   leaves the others as they were. */
	long team_scores[k_session_description_maximum_teams];
	bool optional_data_present;  /* the host leaves this clear */
	/* Omitted when the flag is clear. Only the encoder and the decoder touch it, so its content is unknown. */
	byte optional_data[k_session_description_optional_bytes];
};

CHECK_SIZE(s_session_player_identifier, 12);
CHECK_SIZE(s_session_description, 0x714);
CHECK_OFFSET(s_session_description, version, 0x0);
CHECK_OFFSET(s_session_description, unlisted, 0x2);
CHECK_OFFSET(s_session_description, protocol, 0x4);
CHECK_OFFSET(s_session_description, build, 0x8);
CHECK_OFFSET(s_session_description, compatible_build, 0xc);
CHECK_OFFSET(s_session_description, network_type, 0x10);
CHECK_OFFSET(s_session_description, session_kind, 0x12);
CHECK_OFFSET(s_session_description, privacy, 0x14);
CHECK_OFFSET(s_session_description, name, 0x18);
CHECK_OFFSET(s_session_description, session_id, 0x58);
CHECK_OFFSET(s_session_description, key, 0x60);
CHECK_OFFSET(s_session_description, host_address, 0x70);
CHECK_OFFSET(s_session_description, public_open, 0x94);
CHECK_OFFSET(s_session_description, private_open, 0x96);
CHECK_OFFSET(s_session_description, public_used, 0x98);
CHECK_OFFSET(s_session_description, private_used, 0x9a);
CHECK_OFFSET(s_session_description, party_purpose, 0x9c);
CHECK_OFFSET(s_session_description, state, 0x9e);
CHECK_OFFSET(s_session_description, engine_type, 0xa0);
CHECK_OFFSET(s_session_description, campaign_id, 0xa4);
CHECK_OFFSET(s_session_description, difficulty, 0xa8);
CHECK_OFFSET(s_session_description, map_id, 0xac);
CHECK_OFFSET(s_session_description, teams, 0xb0);
CHECK_OFFSET(s_session_description, clock_kind, 0xb4);
CHECK_OFFSET(s_session_description, clock_seconds, 0xb8);
CHECK_OFFSET(s_session_description, player_count, 0xbc);
CHECK_OFFSET(s_session_description, player_id_list, 0xbe);
CHECK_OFFSET(s_session_description, player_names, 0x17e);
CHECK_OFFSET(s_session_description, player_scores, 0x580);
CHECK_OFFSET(s_session_description, player_teams, 0x5c0);
CHECK_OFFSET(s_session_description, player_appearances, 0x5e0);
CHECK_OFFSET(s_session_description, team_mask, 0x6e0);
CHECK_OFFSET(s_session_description, team_scores, 0x6e4);
CHECK_OFFSET(s_session_description, optional_data_present, 0x704);
CHECK_OFFSET(s_session_description, optional_data, 0x705);
CHECK_OFFSET(s_session_description, teams_byte, 0xb0);

/* Return true if the settings, slot counts, roster size and team mask are in range.
   Each slot count has its own limit, with no check on their sum. */
bool session_description_valid(const s_session_description *description);

/* Pack the browser listing for a search or probe reply. */
void __stdcall session_description_encode(s_bitstream *stream, void *description_data);

/* Unpack a listing and return true if the counts and settings are valid and the stream does not overflow.
   The stream holds the player count and the team mask twice each, first what to keep and then what follows. The
   second count must cover the first. Store a team score only if both masks include that team. Ignore appearance
   errors. */
bool __stdcall session_description_decode(s_bitstream *stream, void *description_data);

/* Unpack a probe reply and return true if a valid listing fits in size bytes.
   The listing can end before the buffer does. A missing or empty buffer returns false. */
bool session_description_decode_buffer(long size, const byte *data, void *description);

#endif
