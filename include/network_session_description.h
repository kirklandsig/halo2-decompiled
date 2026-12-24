/* The host builds a 0x714-byte session description in network_session_build_browser_summary.
   Search replies and quality of service probes carry its packed form. The joining code reads
   the same layout through the shorter s_session_description in party_and_match_sessions.h. */

#ifndef NETWORK_SESSION_DESCRIPTION_H
#define NETWORK_SESSION_DESCRIPTION_H

#include "base_definitions.h"
#include "player_team_colors.h"
#include <stddef.h>
#include <xtl.h>

struct s_bitstream;

enum
{
	k_session_description_maximum_players = 16,
	k_session_description_maximum_teams = 8
};

/* The first 12 bytes of a session player record identify that player. */
struct s_session_player_identifier
{
	word words[6];
};

struct s_session_description
{
	short version;
	short unlisted;          /* Online searches list the session only when this is zero. */
	long protocol;
	/* Valid build numbers on the wire decode to 1 through 0xfffe or NONE.
	   In memory, session_description_valid checks the upper bound only for build. */
	long build;
	long compatible_build;
	short type;
	short local;
	short mode;              /* Mode 0 is public, 1 is private and 2 is private and closed. */
	byte unknown16[2];
	wchar_t name[32];
	XNKID session_id;
	XNKEY key;
	XNADDR host_address;
	short public_open;
	short private_open;
	short public_used;
	short private_used;
	short variant;
	short state;
	long game_type;
	long map;
	long option;             /* The difficulty ranges from 0 to 3 or is NONE. */
	long map_variant;
	bool teams;
	byte unknownb1[3];
	/* The round clock counts seconds played in mode 1 and seconds left in mode 2. */
	long scoring_kind;
	long score_limit;
	short player_count;
	s_session_player_identifier player_id_list[k_session_description_maximum_players];
	wchar_t player_names[k_session_description_maximum_players][32];
	byte unknown57e[2];
	long player_scores[k_session_description_maximum_players];
	short player_teams[k_session_description_maximum_players];
	s_player_appearance player_appearances[k_session_description_maximum_players];
	dword team_mask;         /* Each set bit selects a team score. */
	long team_scores[k_session_description_maximum_teams];
	bool optional_data_present;
	byte optional_data[12];  /* The flag controls transmission. The host leaves both fields zero. */
};

typedef char assert_session_player_identifier_size[(sizeof(s_session_player_identifier) == 12) ? 1 : -1];
typedef char assert_session_description_size[(sizeof(s_session_description) == 0x714) ? 1 : -1];
typedef char assert_session_description_layout[(
	offsetof(s_session_description, name) == 0x18 &&
	offsetof(s_session_description, session_id) == 0x58 &&
	offsetof(s_session_description, key) == 0x60 &&
	offsetof(s_session_description, host_address) == 0x70 &&
	offsetof(s_session_description, public_open) == 0x94 &&
	offsetof(s_session_description, game_type) == 0xa0 &&
	offsetof(s_session_description, teams) == 0xb0 &&
	offsetof(s_session_description, scoring_kind) == 0xb4 &&
	offsetof(s_session_description, player_count) == 0xbc &&
	offsetof(s_session_description, player_id_list) == 0xbe &&
	offsetof(s_session_description, player_names) == 0x17e &&
	offsetof(s_session_description, player_scores) == 0x580 &&
	offsetof(s_session_description, player_teams) == 0x5c0 &&
	offsetof(s_session_description, player_appearances) == 0x5e0 &&
	offsetof(s_session_description, team_mask) == 0x6e0 &&
	offsetof(s_session_description, team_scores) == 0x6e4 &&
	offsetof(s_session_description, optional_data_present) == 0x704 &&
	offsetof(s_session_description, optional_data) == 0x705) ? 1 : -1];

bool session_description_valid(const s_session_description *description);
void __stdcall session_description_encode(s_bitstream *stream, void *description);
bool __stdcall session_description_decode(s_bitstream *stream, void *description);
bool session_description_decode_buffer(long size, const byte *data, void *description);

#endif
