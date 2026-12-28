/* The game rules announce events such as a captured flag or a new leader to one player
   or to everyone. Each local recipient's part in the event determines which response the
   game looks for. A response can include text, sound or both. */

#ifndef GAME_ENGINE_EVENTS_H
#define GAME_ENGINE_EVENTS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "game_loop.h"
#include "player_datum.h"
#include "game_engine_event_responses.h"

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

/* One event of a match. The cause is the player or team that acted. The effect is the player or team that
   the event affects. The game rules give this record to the announcer (game_engine_event_dispatch) and the
   simulation (simulation_event_send_game_engine). A missing player or team
   on either side is NONE. A team can act without a particular player. */
struct s_event
{
	long type;  /* e_game_event_group */
	long subtype;  /* event within the group, as in ctf_assault.h or, for group 0, game_engine_shared_rules.cpp */
	long recipient_player_index;  /* NONE announces it to everyone */
	long cause_player_index;
	long cause_team;
	long effect_player_index;
	long effect_team;
	long display_count;  /* added to the HUD message count, which selects the plural above one */
	short territory_index;  /* territory 0 to 7 or NONE in Territories. Other groups decode this as zero. */
};
CHECK_OFFSET(s_event, territory_index, 0x20);
CHECK_SIZE(s_event, 0x24);

/* Records the affected player and that player's current team. */
void game_engine_event_set_effect_player(s_event *event, long player_index);

/* Sends the event from the host with the player indices reduced to slot numbers. */
void simulation_event_send_game_engine(s_event *event);

/* Presents the event on this machine to its recipient, or to every player if the recipient is NONE.
   For each intended recipient, tries the two players' responses, then their teams', then the
   general response. Only local players see it. Once the finish countdown starts, only game over
   gets through. */
void game_engine_event_dispatch(s_event *event);

/* Returns the player record at the slot in player_index. The caller must supply a valid player.
   The lookup does not check the identifier. */
static inline s_player_datum *event_player_get(long player_index)
{
	return (s_player_datum *)(g_player_records->data +
		(player_index & k_player_slot_mask) * sizeof(s_player_datum));
}

/* Initializes a broadcast event with no participants, no territory and a count of zero.
   This function and the next two are inline copies of game_engine_event_initialize,
   game_engine_event_set_effect_player and game_engine_event_send for the places where
   the original's code has no call. */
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

/* Announces the event locally and forwards it from the host.
   A distributed client gets its announcements from the host and does nothing here. */
inline void game_engine_event_send_inline(s_event *event)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		simulation_event_send_game_engine(event);
		game_engine_event_dispatch(event);
	}
}

#endif
