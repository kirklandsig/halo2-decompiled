/* Multiplayer names and team colors come from the first block of the globals tag. */

#ifndef MULTIPLAYER_GLOBALS_H
#define MULTIPLAYER_GLOBALS_H

#include "tag_links.h"

struct color3f;
struct s_event_globals;
struct s_multiplayer_globals_data;

struct s_multiplayer_globals_element
{
	s_tag_reference player_names;
	s_tag_reference team_names;
	long team_color_count;
	color3f *team_colors;
	byte unknown18[4];
	long string_list_tag_index;
};
CHECK_OFFSET(s_multiplayer_globals_element, player_names.tag_index, 0x4);
CHECK_OFFSET(s_multiplayer_globals_element, team_names.tag_index, 0xc);
CHECK_OFFSET(s_multiplayer_globals_element, team_color_count, 0x10);
CHECK_OFFSET(s_multiplayer_globals_element, team_colors, 0x14);
CHECK_OFFSET(s_multiplayer_globals_element, string_list_tag_index, 0x1c);

struct s_multiplayer_globals
{
	long universal_count;
	s_multiplayer_globals_element *universal;
	long runtime_count;
	/* The first runtime block. Item placement reads its lists and the announcements its event responses. */
	union
	{
		s_multiplayer_globals_data *data; /* multiplayer_starting_weapons.h */
		s_event_globals *globals; /* game_engine_event_responses.cpp */
	};
};
CHECK_OFFSET(s_multiplayer_globals, universal, 0x4);
CHECK_OFFSET(s_multiplayer_globals, globals, 0xc);

#endif
