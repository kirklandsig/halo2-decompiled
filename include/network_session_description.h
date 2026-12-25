/* The host builds a 0x714-byte session description in network_session_build_browser_summary.
   Search replies and quality of service probes carry its packed form. */

#ifndef NETWORK_SESSION_DESCRIPTION_H
#define NETWORK_SESSION_DESCRIPTION_H

#include "base_definitions.h"
#include "player_team_colors.h"
#include <stddef.h>
#include <xtl.h>
#include "layout_checks.h"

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
	union { bool teams; byte teams_byte; };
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

CHECK_SIZE(s_session_player_identifier, 12);
CHECK_SIZE(s_session_description, 0x714);
CHECK_OFFSET(s_session_description, version, 0x0);
CHECK_OFFSET(s_session_description, unlisted, 0x2);
CHECK_OFFSET(s_session_description, protocol, 0x4);
CHECK_OFFSET(s_session_description, build, 0x8);
CHECK_OFFSET(s_session_description, compatible_build, 0xc);
CHECK_OFFSET(s_session_description, type, 0x10);
CHECK_OFFSET(s_session_description, local, 0x12);
CHECK_OFFSET(s_session_description, mode, 0x14);
CHECK_OFFSET(s_session_description, name, 0x18);
CHECK_OFFSET(s_session_description, session_id, 0x58);
CHECK_OFFSET(s_session_description, key, 0x60);
CHECK_OFFSET(s_session_description, host_address, 0x70);
CHECK_OFFSET(s_session_description, public_open, 0x94);
CHECK_OFFSET(s_session_description, private_open, 0x96);
CHECK_OFFSET(s_session_description, public_used, 0x98);
CHECK_OFFSET(s_session_description, private_used, 0x9a);
CHECK_OFFSET(s_session_description, variant, 0x9c);
CHECK_OFFSET(s_session_description, state, 0x9e);
CHECK_OFFSET(s_session_description, game_type, 0xa0);
CHECK_OFFSET(s_session_description, map, 0xa4);
CHECK_OFFSET(s_session_description, option, 0xa8);
CHECK_OFFSET(s_session_description, map_variant, 0xac);
CHECK_OFFSET(s_session_description, teams, 0xb0);
CHECK_OFFSET(s_session_description, scoring_kind, 0xb4);
CHECK_OFFSET(s_session_description, score_limit, 0xb8);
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

bool session_description_valid(const s_session_description *description);
bool __stdcall session_description_decode(s_bitstream *stream, void *description);
bool session_description_decode_buffer(long size, const byte *data, void *description);

#endif
