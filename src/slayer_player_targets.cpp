#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"

// @flags /O2 /arch:SSE /Gr

/* SLAYER_PLAYER_TARGETS.CPP: the first slots of the game engine whose vtable is at
   0x45c6d8 (the first engine object at g_kill_scoring_engine_object). multiplayer_mode_classes.h numbers the
   slots from 0x45c750, so this engine's slots 0..28 are v22..v50 there; its
   slots from 30 on are in game_engine_defaults.cpp. The engine keeps a player index
   in each player (+0x1b8) and four longs of state in the multiplayer
   globals at +0xfc. */

struct s_slayer_player_view
{
	byte unknown00[0x1b8];
	long target_player_index;
	byte unknown1bc[0x21c - 0x1bc];
};

/* the engine's state in the multiplayer globals (+0xfc) */
struct s_slayer_state
{
	long l0;
	long l4;
	long l8;
	long lc;
};

s_slayer_state *g_slayer_game_state;

/* the engine object (g_kill_scoring_engine_object; the engine pointer array at g_kill_scoring_mode_engine
   points at it) */
c_kill_scoring_engine g_kill_scoring_engine_object;
/* the engine pointer that start-up (0x378500) copies into g_game_engine_table */
c_game_engine *g_kill_scoring_mode_engine = &g_kill_scoring_engine_object;

static inline s_slayer_player_view *player_get_2bbf(long player_index)
{
	return (s_slayer_player_view *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_slayer_player_view));
}

// @retail 0x2bbf50
bool c_kill_scoring_engine::v23()
{
	s_slayer_state *state = (s_slayer_state *)&g_multiplayer_match_state->stats;

	state->l0 = 0;
	state->l4 = 0;
	state->l8 = 0;
	g_slayer_game_state = state;
	state->lc = 0;
	return true;
}

// @retail 0x2bbf70
void c_kill_scoring_engine::v27(long player_index)
{
	player_get_2bbf(player_index)->target_player_index = NONE;
}

// @retail 0x2bbfa0
void c_kill_scoring_engine::v28(long a)
{
	if (g_current_game_options->mode != 4)
	{
		s_event event;

		event.type = 2;
		event.subtype = 0;
		event.cause_player_index = NONE;
		event.cause_team = NONE;
		event.effect_player_index = NONE;
		event.effect_team = NONE;
		event.f = 0;
		event.g = NONE;
		event.a = a;
		simulation_event_send_game_engine(&event);
		game_engine_event_dispatch(&event);
	}
}

// @retail 0x2bc110
void c_kill_scoring_engine::v31(long old_player_index, long new_player_index)
{
	s_record_pool_iterator iterator;

	iterator.data = g_player_records;
	iterator.datum_index = NONE;
	iterator.index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		s_slayer_player_view *player = player_get_2bbf(iterator.datum_index);

		if (player->target_player_index == old_player_index)
			player->target_player_index = new_player_index;
	}
}
