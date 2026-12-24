#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "real_math_types.h"
#include "map_marker_lists.h"
#include <string.h>

// @flags /O2 /arch:SSE /Gr

/* JUGGERNAUT.CPP: the juggernaut game engine, the static engine object at
   g_juggernaut_engine whose vtable is at 0x453d38. The juggernauts are a mask of
   players (g_juggernaut_globals, kept in the multiplayer globals at +0xfc), together with
   the mask of their teams. Killing a juggernaut makes the killer the next
   one; when a juggernaut dies otherwise, a random player takes over.

   The class derives from c_game_engine and overrides retail's slots; the v
   numbers are c_game_engine's. */

struct s_juggernaut_globals
{
	word players;
	word teams;
};

s_juggernaut_globals *g_juggernaut_globals;

/* the players (0x21c bytes each), as these functions see them */
struct s_juggernaut_player
{
	byte unknown00[2];
	word flags;
	byte unknown04[0x2c - 0x04];
	long unit_index;
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x1ac - 0xc1];
	short s1ac;
	byte unknown1ae[0x21c - 0x1ae];
};

/* the iterator over the players of 0x19f240 */
struct s_player_iterator
{
	s_juggernaut_player *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

/* the state the engine sends to the clients: the common part, then the
   juggernauts */
struct s_juggernaut_update
{
	byte common[0x24];
	word players;
};

bool player_iterator_next(long *iterator);
void simulation_entity_mark_changed(long index, dword mask);
bool game_engine_add_player_score(long a, long b);
bool player_respawn_is_queued(long player_index);
bool player_is_out_of_lives(long player_index);
void game_results_add_statistic(long a, long c, long b, long delta);

extern s_game_time_globals *g_game_time_globals;

class c_juggernaut_engine : public c_game_engine
{
public:
	virtual long v22() { return 7; }
	virtual bool v23();
	virtual void v27(long player_index);
	virtual void v28(long a);
	virtual void v29(long player_index);
	virtual bool v4(long a);
	virtual void v36(long local_index);
	virtual void v37(long player_index);
	virtual void v40();
	virtual real v41(long player_index);
	virtual bool v49(short team_a, short team_b);
	virtual void v0(long killer, long victim, bool, long);
	virtual bool v5(long player_index, long type);
	virtual long v7(long player_index, byte *flag);
	virtual long v9() { return 5; }
	virtual void v14(long, s_stats *update);
	virtual void v15(dword *flags, long, long update);
	virtual bool v16(dword flags, long, long update);
};

// 2026-12-08: the engine's slots 7 and 34 were the base's empty body and `return false`; retail's are 0x1921f0 (the same
// body as slot 5, v27) and 0x2bc1a0 (whether the argument is 1). v29 and v4 now have those bodies, so the game image's
// vtable folds to the same functions as retail's. Each alone keeps every match; both together flip voice_channels_reset_on_player_change (a layout
// flipper, see src/network_voice.cpp) whatever their order or form, so it is the size they add, not how they are written.
/* Retail stores this engine object at g_juggernaut_engine. */
c_juggernaut_engine g_juggernaut_engine;
/* the engine pointer that start-up (0x378500) copies into g_game_engine_table */
c_game_engine *g_juggernaut_game_engine = &g_juggernaut_engine;

static inline s_juggernaut_player *juggernaut_player_get(long player_index)
{
	return (s_juggernaut_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_juggernaut_player));
}

static inline void juggernaut_globals_changed()
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, 0x20);
}

void juggernaut_choose_random(long excluded_player_index);

// @retail 0x192b20
void juggernaut_update_teams()
{
	s_player_iterator iterator;

	iterator.data = g_player_records;
	g_juggernaut_globals->teams = 0;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		if (g_juggernaut_globals->players & (1 << (char)iterator.index))
			g_juggernaut_globals->teams |= 1 << iterator.player->team;
	}
}

// @retail 0x192950
bool juggernaut_is(short player_index)
{
	return (bool)(g_juggernaut_globals->players & (1 << player_index));
}

// @retail 0x192970
void juggernaut_set(long player_index, bool juggernaut)
{
	long absolute_index = player_index & 0xffff;

	if (juggernaut)
	{
		s_event event;

		event.type = 8;
		event.subtype = 1;
		event.a = NONE;
		event.cause_player_index = player_index;
		event.cause_team = NONE;
		event.effect_player_index = NONE;
		event.effect_team = NONE;
		event.f = 0;
		event.g = NONE;
		if (g_current_game_options->mode != 4)
		{
			simulation_event_send_game_engine(&event);
			game_engine_event_dispatch(&event);
		}
		g_juggernaut_globals->players |= 1 << absolute_index;
	}
	else
	{
		g_juggernaut_globals->players &= ~(1 << absolute_index);
	}

	juggernaut_globals_changed();
	juggernaut_update_teams();
}

// Makes a random player the juggernaut, other than the given one and those who are juggernaut already.
// @retail 0x192a30
void juggernaut_choose_random(long excluded_player_index)
{
	s_player_iterator iterator;
	long candidates[16];
	long count = 0;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long player_index = iterator.index;

		if (!(g_juggernaut_globals->players & (1 << (player_index & 0xffff))) && excluded_player_index != player_index)
		{
			s_juggernaut_player *player = iterator.player;
			bool waiting = player_respawn_is_queued(player_index) || player_is_out_of_lives(player_index);

			if (!waiting && player->unit_index != NONE || !(player->flags & 1) && !(player->flags & 2))
				candidates[count++] = player_index;
		}
	}

	if (count > 0)
		juggernaut_set(candidates[(long)_random(&g_random_seeds->deterministic_seed, __FILE__, __LINE__) % count], true);
}

// @retail 0x1921d0
bool c_juggernaut_engine::v23()
{
	g_juggernaut_globals = (s_juggernaut_globals *)&g_multiplayer_match_state->stats;
	memset(g_juggernaut_globals, 0, sizeof(s_juggernaut_globals));
	return true;
}

// @retail 0x1921f0
void c_juggernaut_engine::v27(long player_index_)
{
	short player_index = (short)player_index_;

	if (g_current_game_options->mode != 4)
	{
		g_juggernaut_globals->players &= ~(1 << player_index);
		juggernaut_globals_changed();
		juggernaut_update_teams();
	}
}

/* retail's slot 7 is the same body as slot 5 (v27), folded to 0x1921f0 */
void c_juggernaut_engine::v29(long player_index_)
{
	short player_index = (short)player_index_;

	if (g_current_game_options->mode != 4)
	{
		g_juggernaut_globals->players &= ~(1 << player_index);
		juggernaut_globals_changed();
		juggernaut_update_teams();
	}
}

/* retail's slot 34 is 0x2bc1a0: whether the argument is 1 */
bool c_juggernaut_engine::v4(long a)
{
	bool result = false;

	switch (a)
	{
	case 1:
		result = true;
		break;
	}
	return result;
}

// @retail 0x192240
void c_juggernaut_engine::v28(long a)
{
	if (g_current_game_options->mode != 4)
	{
		s_event event;

		event.type = 8;
		event.subtype = 0;
		event.a = NONE;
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

// @retail 0x192420
void c_juggernaut_engine::v37(long player_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->round_state == 1 &&
		(g_current_game_options->mode == 4 || g_multiplayer_match_state->requested_round_state == 1) &&
		g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0)
	{
		long absolute_index = player_index & 0xffff;

		if (g_juggernaut_globals->players & (1 << absolute_index) &&
			juggernaut_player_get(player_index)->unit_index != NONE)
		{
			game_results_add_statistic(absolute_index, NONE, 0x28, 1);
		}
	}
}

// @retail 0x192530
void c_juggernaut_engine::v40()
{
	if (g_current_game_options->mode != 4)
	{
		s_player_iterator iterator;
		word players = 0;
		long count = 0;

		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long player_index = iterator.index;
			long absolute_index = player_index & 0xffff;

			if (g_juggernaut_globals->players & (1 << absolute_index))
			{
				word flags = iterator.player->flags;

				bool remove = flags & 2 || flags & 1 && (player_respawn_is_queued(player_index) || player_is_out_of_lives(player_index));
				if (remove)
				{
					juggernaut_set(player_index, false);
				}
				else
				{
					players |= 1 << absolute_index;
					count++;
				}
			}
		}

		word difference = g_juggernaut_globals->players ^ players;
		if (difference)
		{
			g_juggernaut_globals->players = players;
			juggernaut_globals_changed();
		}

		if (count == 0)
			juggernaut_choose_random(NONE);
	}
}

// @retail 0x1924c0
real c_juggernaut_engine::v41(long player_index_)
{
	short player_index = (short)player_index_;

	real result = 1.0f;

	if (g_juggernaut_globals->players & (1 << player_index))
	{
		switch (g_current_game_options->mode_setting)
		{
		case 0:
			result = 0.75f;
			break;
		case 1:
			result = 1.0f;
			break;
		case 2:
			result = 1.5f;
			break;
		}
	}

	return result;
}

// @retail 0x192670
bool c_juggernaut_engine::v49(short team_a, short team_b)
{
	if (team_a == team_b)
		return false;

	word teams = g_juggernaut_globals->teams;
	if (!teams)
		return true;

	bool result = (bool)(teams & (1 << team_a));
	result |= (bool)(teams & (1 << team_b));
	return result;
}

// @retail 0x1922a0
void c_juggernaut_engine::v0(long killer, long victim, bool, long)
{
	if (g_current_game_options->mode != 4)
	{
		if (killer != victim && victim != NONE && g_juggernaut_globals->players & (1 << (char)victim))
		{
			s_event event;

			event.type = 8;
			event.subtype = 2;
			event.a = NONE;
			event.cause_player_index = NONE;
			event.cause_team = NONE;
			event.effect_player_index = NONE;
			event.effect_team = NONE;
			event.f = 0;
			event.g = NONE;
			event.cause_player_index = killer;
			event.effect_player_index = victim;
			game_engine_event_send(&event);
			juggernaut_set(victim, false);
			if (killer != NONE)
			{
				juggernaut_set(killer, true);
				game_results_add_statistic(killer & 0xffff, NONE, 0x26, 1);
			}
		}
		else if (killer != NONE && g_juggernaut_globals->players & (1 << (killer & 0xffff)) &&
			killer != victim && victim != NONE)
		{
			game_engine_add_player_score(1, killer);
			game_results_add_statistic(killer & 0xffff, NONE, 0x27, 1);
		}
		else if (g_current_game_options->flags22c_bits.bit3 && killer != NONE && victim != NONE && killer != victim &&
			!juggernaut_is(killer) && !juggernaut_is(victim))
		{
			game_engine_add_player_score(NONE, killer);
		}
		else if (victim != NONE && g_juggernaut_globals->players & (1 << (char)victim))
		{
			juggernaut_set(victim, false);
			juggernaut_choose_random(victim);
		}
	}
}

// @retail 0x1926c0
bool c_juggernaut_engine::v5(long player_index, long type)
{
	bool result = false;

	if (juggernaut_is((short)player_index))
	{
		if (type == 1)
			result = g_current_game_options->flags22c_bits.grants_combat_trait;
		else if (type == 2)
			result = g_current_game_options->flags22c_bits.bit4;
		else if (type == 3)
			result = g_current_game_options->flags22c_bits.juggernaut_resists_damage;
	}
	else
	{
		/* the base engine's handler (multiplayer_mode_classes.h numbers it v5) */
		result = ((c_game_engine *)this)->c_game_engine::v5(player_index, type);
	}

	return result;
}

// @retail 0x192750
long c_juggernaut_engine::v7(long player_index_, byte *flag)
{
	short player_index = (short)player_index_;

	long result = NONE;

	*flag = 1;
	if (g_juggernaut_globals->players & (1 << player_index))
		result = 0xf;

	return result;
}

// @retail 0x192870
void c_juggernaut_engine::v14(long, s_stats *update_)
{
	s_juggernaut_update *update = (s_juggernaut_update *)update_;

	memset(update, 0, sizeof(s_juggernaut_update));
	((c_engine_peer *)this)->p41(update_);
}

// @retail 0x1928b0
void c_juggernaut_engine::v15(dword *flags, long, long update_)
{
	s_juggernaut_update *update = (s_juggernaut_update *)update_;
	dword changed = 0;
	dword mask = *flags & 0x1f;

	if (mask)
		((c_engine_peer *)this)->p42(mask, (long *)&changed, update_);

	if (*flags & 0x20)
	{
		word players = g_juggernaut_globals->players;

		if (update->players != players)
		{
			update->players = players;
			changed |= 0x20;
		}
	}

	*flags = changed;
}

// @retail 0x192900
bool c_juggernaut_engine::v16(dword flags, long, long update_)
{
	s_juggernaut_update *update = (s_juggernaut_update *)update_;
	bool result = true;
	dword mask = flags & 0x1f;

	if (mask)
		result = ((c_engine_peer *)this)->p43(mask, update_) != false;

	if (flags & 0x20)
	{
		word players = update->players;

		if (g_juggernaut_globals->players != players)
		{
			g_juggernaut_globals->players = players;
			juggernaut_update_teams();
		}
	}

	return result;
}

static inline bool game_engine_teams_p27(short team_a, short team_b)
{
	c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	return engine && engine->p27(team_a, team_b);
}

// @retail 0x192780
void c_juggernaut_engine::v36(long local_index)
{
	if (local_index != NONE)
	{
		long player_index = g_local_player_assignments->entries[local_index];

		if (player_index != NONE && !(g_juggernaut_globals->players & (1 << (player_index & 0xffff))))
		{
			s_juggernaut_player *player = juggernaut_player_get(player_index);

			if (player->unit_index != NONE)
			{
				s_player_iterator iterator;

				iterator.data = g_player_records;
				iterator.absolute_index = NONE;
				iterator.index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					long other = iterator.index;

					if (other != player_index)
					{
						if (!game_engine_teams_p27(iterator.player->team, player->team))
						{
							s_marker_list list;

							if (player_marker_build(other, &list))
								hud_marker_draw_list(&list);
						}
					}
				}
			}
		}
	}
}