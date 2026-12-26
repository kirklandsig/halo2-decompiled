/* The events of a multiplayer game, such as a captured flag or a new leader. The rules of the game types fill
   one in and send it, and game_engine_event_responses.cpp shows and plays what belongs to it. */

#ifndef GAME_ENGINE_EVENTS_H
#define GAME_ENGINE_EVENTS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "game_engine_event_responses.h"

// Each group selects a block of responses in the multiplayer globals.
enum e_game_event_group
{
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

/* An event has a cause and an effect, each a player and a team, or NONE. Group zero covers general events.
   The subtype selects a response within the group. Field a selects one recipient or NONE for all players.
   Field f supplies the count for plural messages and g identifies a territory. */
struct s_event
{
	long type;
	long subtype;
	long a;
	long cause_player_index;
	long cause_team;
	long effect_player_index;
	long effect_team;
	long f;
	short g;
};

/* The local index is NONE for a player on another machine. */
struct s_event_player
{
	short unknown00;
	word flags;
	byte unknown04[0x28 - 0x4];
	short local_index;
	byte unknown2a[0x44 - 0x2a];
	word name[0x10];
	byte unknown64[0xc0 - 0x64];
	char team;
	byte unknownc1[0x170 - 0xc1];
	long respawn_seconds;
	byte unknown174[0x1ac - 0x174];
	short lives;
	byte unknown1ae[0x21c - 0x1ae];
};

static inline s_event_player *event_player_get(long player_index)
{
	return (s_event_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_event_player));
}

void simulation_event_send_game_engine(s_event *event);
void game_engine_event_dispatch(s_event *event);

/* Inline copies of game_engine_event_initialize, game_engine_event_set_effect_player and
   game_engine_event_send, for the places where the original's code has no call. */
inline void game_engine_event_initialize_inline(s_event *event, long type, long subtype)
{
	event->type = type;
	event->subtype = subtype;
	event->a = NONE;
	event->cause_player_index = NONE;
	event->cause_team = NONE;
	event->effect_player_index = NONE;
	event->effect_team = NONE;
	event->f = 0;
	event->g = NONE;
}

inline void game_engine_event_set_effect_player_inline(s_event *event, long player_index)
{
	event->effect_player_index = player_index;
	event->effect_team = event_player_get(player_index)->team;
}

/* A client (mode 4) sends nothing; it gets the events from the host. */
inline void game_engine_event_send_inline(s_event *event)
{
	if (g_current_game->simulation_mode != 4)
	{
		simulation_event_send_game_engine(event);
		game_engine_event_dispatch(event);
	}
}

void game_engine_event_set_effect_player(s_event *event, long player_index);

#endif
