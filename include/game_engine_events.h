/* The events of a multiplayer game, such as a captured flag or a new leader. The rules of the game types fill
   one in and send it, and game_engine_event_responses.cpp shows and plays what belongs to it. */

#ifndef GAME_ENGINE_EVENTS_H
#define GAME_ENGINE_EVENTS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

/* An event has a cause and an effect, each a player and a team, or NONE. Type 0 covers general events and
   type 1 includes multiple kills and streaks. The other types are 2 for Slayer, 3 for Capture the Flag,
   4 for Oddball, 6 for King of the Hill, 8 for Juggernaut, 9 for Territories and 10 for Assault.
   subtype identifies the event within its type. Field a selects one recipient or NONE for all players.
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

/* A player, as the events see it. local_index is NONE for a player of another machine. respawn_ticks holds
   seconds, in spite of its name. */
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
	long respawn_ticks;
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
	if (g_current_game_options->mode != 4)
	{
		simulation_event_send_game_engine(event);
		game_engine_event_dispatch(event);
	}
}

s_event *game_engine_event_initialize(long type, long subtype, s_event *event);
void game_engine_event_set_cause_player(long player_index, s_event *event);
void game_engine_event_set_effect_player(s_event *event, long player_index);
void game_engine_event_send(s_event *event);

#endif
