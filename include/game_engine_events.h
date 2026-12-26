/* Multiplayer announcements such as a captured flag or a new leader. The game rules fill in an event
   and send it. Each local player hears the response for their part in it. */

#ifndef GAME_ENGINE_EVENTS_H
#define GAME_ENGINE_EVENTS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "game_engine_event_responses.h"

enum
{
	k_event_player_name_length = 0x10,
	k_event_player_index_mask = 0xffff
};

/* Each group selects a block of responses in the multiplayer globals. Groups 5 and 7 have no
   lookup case. k_game_event_group_count includes those gaps. */
enum e_game_event_group
{
	_game_event_group_general = 0,
	_game_event_group_kill_bonus = 1,
	_game_event_group_slayer = 2,
	_game_event_group_ctf = 3,
	_game_event_group_oddball = 4,
	_game_event_group_king_of_the_hill = 6,
	_game_event_group_juggernaut = 8,
	_game_event_group_territories = 9,
	_game_event_group_assault = 10,
	k_game_event_group_count
};

/* The game rules give this record to the announcer and the simulation. A missing player or team
   on either side is NONE. A team can act without a particular player. */
struct s_event
{
	long type;  /* e_game_event_group */
	long subtype;  /* event within the group */
	long recipient_player_index;  /* NONE announces it to everyone */
	long cause_player_index;
	long cause_team;
	long effect_player_index;
	long effect_team;
	long display_count;  /* added to the HUD message count, which selects the plural above one */
	short territory_index;  /* territory 0 to 7 or NONE in Territories. Other groups decode this as zero. */
};

/* The parts of s_player_datum the announcer reads from the player array. The name here covers
   the first 16 characters of the name in the player settings. */
struct s_event_player
{
	short identifier;
	word flags;
	byte unknown04[0x28 - 0x4];
	short local_index;  /* local user, or NONE on another machine */
	byte unknown2a[0x44 - 0x2a];
	word name[k_event_player_name_length];
	byte unknown64[0xc0 - 0x64];
	char team;  /* NONE for no team */
	byte unknownc1[0x170 - 0xc1];
	long respawn_seconds;
	byte unknown174[0x1ac - 0x174];
	short lives;  /* remaining lives, or NONE for unlimited lives */
	byte unknown1ae[0x21c - 0x1ae];
};

/* Records the affected player and that player's current team. */
void game_engine_event_set_effect_player(s_event *event, long player_index);

/* Sends the event from the host with the player indices reduced to slot numbers. */
void simulation_event_send_game_engine(s_event *event);

/* For each intended recipient, tries the two players' responses, then their teams', then the
   general response. Only local players see it. Once the finish countdown starts, only game over
   gets through. */
void game_engine_event_dispatch(s_event *event);

/* Requires a valid player. The lookup uses the slot without checking its identifier. */
static inline s_event_player *event_player_get(long player_index)
{
	return (s_event_player *)(g_player_records->data +
		(player_index & k_event_player_index_mask) * sizeof(s_event_player));
}

/* Inline copies of game_engine_event_initialize, game_engine_event_set_effect_player and
   game_engine_event_send, for the places where the original's code has no call. */
inline void game_engine_event_initialize_inline(s_event *event, long type, long subtype)
{
	event->type = type;
	event->subtype = subtype;
	event->recipient_player_index = NONE;
	event->cause_player_index = NONE;
	event->cause_team = NONE;
	event->effect_player_index = NONE;
	event->effect_team = NONE;
	event->display_count = 0;
	event->territory_index = NONE;
}

inline void game_engine_event_set_effect_player_inline(s_event *event, long player_index)
{
	event->effect_player_index = player_index;
	event->effect_team = event_player_get(player_index)->team;
}

/* A distributed client gets its announcements from the host. */
inline void game_engine_event_send_inline(s_event *event)
{
	enum { _simulation_distributed_client = 4 };
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		simulation_event_send_game_engine(event);
		game_engine_event_dispatch(event);
	}
}

#endif
