// @flags /O2 /Ob1 /arch:SSE /Gr
/* GAME_ALLEGIANCES.CPP: alliances between teams

LTCG dropped the last argument of game_allegiance_set (always false) and
the bool * of game_allegiance_apply_team_provocation.

Two team-by-team bit vectors hold the alliances: ally_bits (read by
game_has_team_alliance) and peace_bits (game_is_team_hostile is its inverse). A
broken alliance keeps its ally bit but loses its peace bit until enough
time passes without incidents. */

#include "base_definitions.h"
#include "globals.h"
#include "game_state_memory.h"
#include <string.h>

enum
{
	k_maximum_game_teams = 16,
	k_maximum_game_allegiances = 8
};

enum
{
	_game_mode_campaign = 1,
	_game_mode_multiplayer = 2
};

struct s_team_alliance
{
	short team_a;
	short team_b;
	short incident_threshold;
	short incident_decay_ticks;
	bool team_b_provokes;
	bool team_a_provokes;
	bool broken;
	bool changed;
	short incidents;
	short decay_timer;
	long last_incident_time;
};

struct s_game_allegiance_globals
{
	short allegiance_count;
	byte unknown02[2];
	s_team_alliance allegiances[k_maximum_game_allegiances];
	dword ally_bits[k_maximum_game_teams * k_maximum_game_teams / 32];
	dword peace_bits[k_maximum_game_teams * k_maximum_game_teams / 32];
};

s_game_allegiance_globals *g_game_allegiance_globals;

bool bit_vector_has_bit(const dword *flags, long bit);
bool game_engine_is_opposing_team(short a, short b);
void __stdcall ai_on_allegiance_changed(short team_a, short team_b, bool broken, bool removed);

PRIVATE void __stdcall game_allegiance_apply_change(s_team_alliance *allegiance, bool broken, bool removed);

// Allocates and clears the game state that holds team alliances.
// @retail 0x1df460
void game_allegiance_globals_allocate(void)
{
	g_game_allegiance_globals = (s_game_allegiance_globals *)game_state_reserve_block("game allegiance globals", "game_allegiance_globals",
		sizeof(s_game_allegiance_globals));
	memset(g_game_allegiance_globals, 0, sizeof(s_game_allegiance_globals));
}

// Clears alliances for a new map and puts each team at peace with itself.
// @retail 0x1df4b0
void game_allegiances_reset_for_map(void)
{
	memset(g_game_allegiance_globals, 0, sizeof(s_game_allegiance_globals));
	for (short team = 0; team < k_maximum_game_teams; team++)
	{
		long bit = team * k_maximum_game_teams + team;
		g_game_allegiance_globals->peace_bits[bit >> 5] |= 1 << (bit & 31);
	}
}

// Counts down incident timers and restores peace when the last incident expires.
// @retail 0x1df500
void game_allegiances_update(void)
{
	s_team_alliance *allegiance = g_game_allegiance_globals->allegiances;

	for (short i = 0; i < g_game_allegiance_globals->allegiance_count; i++, allegiance++)
	{
		if (allegiance->decay_timer > 0 && --allegiance->decay_timer == 0)
		{
			if (--allegiance->incidents == 0)
				game_allegiance_apply_change(allegiance, false, false);
			else
				allegiance->decay_timer = allegiance->incident_decay_ticks;
		}
	}
}

// Checks whether two teams are enemies under the current game rules, including broken alliances.
// @retail 0x1df560
bool game_is_team_hostile(short team_a, short team_b)
{
	bool result = true;

	if (team_a == NONE || team_b == NONE)
		return true;

	long mode = g_current_game_options->state;

	if (mode == _game_mode_campaign)
	{
		if (team_a >= 0 && team_a < k_maximum_game_teams && team_b >= 0 && team_b < k_maximum_game_teams)
		{
			long bit = team_a * k_maximum_game_teams + team_b;
			result = !bit_vector_has_bit(g_game_allegiance_globals->peace_bits, bit);
		}
	}
	else if (mode == _game_mode_multiplayer)
	{
		result = game_engine_is_opposing_team(team_a, team_b);
	}
	else
	{
		result = team_a != team_b;
	}
	return result;
}

// Checks whether two teams are allies, including campaign allies who are temporarily hostile.
// @retail 0x1df5d0
bool game_has_team_alliance(short team_a, short team_b)
{
	bool result = false;

	if (team_a == NONE || team_b == NONE)
		return false;

	long mode = g_current_game_options->state;

	if (mode == _game_mode_campaign)
	{
		if (team_a >= 0 && team_a < k_maximum_game_teams && team_b >= 0 && team_b < k_maximum_game_teams)
		{
			long bit = team_a * k_maximum_game_teams + team_b;
			result = bit_vector_has_bit(g_game_allegiance_globals->ally_bits, bit);
		}
	}
	else if (mode == _game_mode_multiplayer)
	{
		result = !game_engine_is_opposing_team(team_a, team_b);
	}
	else
	{
		result = team_a == team_b;
	}
	return result;
}

/* allies whose alliance is broken */
// @retail 0x1df640
bool game_allegiance_has_hostile_allies(short team_a, short team_b)
{
	bool result = false;

	if (team_a == NONE || team_b == NONE || team_a == team_b)
		return false;

	if (g_current_game_options->state == _game_mode_campaign &&
		team_a >= 0 && team_a < k_maximum_game_teams && team_b >= 0 && team_b < k_maximum_game_teams)
	{
		if (!bit_vector_has_bit(g_game_allegiance_globals->ally_bits, team_a * k_maximum_game_teams + team_b) ||
			bit_vector_has_bit(g_game_allegiance_globals->peace_bits, team_a * k_maximum_game_teams + team_b))
			return false;
		result = true;
	}
	return result;
}

// Creates or renews a campaign alliance, sets its incident rules and restores peace.
// @retail 0x1df6c0
void game_allegiance_set(short team_a, short team_b, bool team_b_provokes, bool team_a_provokes,
	short incident_threshold, short incident_decay_ticks)
{
	if (g_current_game_options->state != _game_mode_campaign)
		return;

	s_game_allegiance_globals *globals = g_game_allegiance_globals;
	short count = globals->allegiance_count;
	short i;

	s_team_alliance *allegiance = globals->allegiances;

	for (i = 0; i < globals->allegiance_count; i++, allegiance++)
	{
		if (allegiance->team_a == team_a && allegiance->team_b == team_b ||
			allegiance->team_b == team_a && allegiance->team_a == team_b)
			break;
	}

	if (i >= count && count < k_maximum_game_allegiances)
		i = count++, globals->allegiance_count = count;

	if (i < globals->allegiance_count)
	{
		allegiance = &g_game_allegiance_globals->allegiances[i];

		allegiance->team_b_provokes = team_b_provokes;
		allegiance->team_a_provokes = team_a_provokes;
		allegiance->team_a = team_a;
		allegiance->team_b = team_b;
		allegiance->incident_threshold = incident_threshold;
		allegiance->incident_decay_ticks = incident_decay_ticks;
		allegiance->incidents = 0;
		allegiance->decay_timer = 0;
		allegiance->broken = true;
		game_allegiance_apply_change(allegiance, false, false);
		allegiance->changed = false;
	}
}

// Removes a campaign alliance between two teams and reports whether it existed.
// @retail 0x1df770
bool game_allegiance_disband_team_alliance(short team_a, short team_b)
{
	bool result = false;

	if (g_current_game_options->state == _game_mode_campaign)
	{
		s_team_alliance *allegiance = g_game_allegiance_globals->allegiances;

		for (short i = 0; i < g_game_allegiance_globals->allegiance_count; i++, allegiance++)
		{
			if (allegiance->team_a == team_a && allegiance->team_b == team_b ||
				allegiance->team_b == team_a && allegiance->team_a == team_b)
			{
				game_allegiance_apply_change(allegiance, true, true);
				g_game_allegiance_globals->allegiance_count--;
				if (g_game_allegiance_globals->allegiance_count > i)
					g_game_allegiance_globals->allegiances[i] = g_game_allegiance_globals->allegiances[g_game_allegiance_globals->allegiance_count];
				result = true;
				break;
			}
		}
	}
	return result;
}

// Adjusts the incident count after a short cooldown and breaks the alliance at its threshold.
// @retail 0x1df820
bool __stdcall game_allegiance_apply_team_provocation(short team_a, short team_b, short incident_type)
{
	bool local_4 = false;
	if (g_current_game_options->state == _game_mode_campaign)
	{
		s_game_allegiance_globals *globals = g_game_allegiance_globals;
		s_team_alliance *allegiance = globals->allegiances;

		for (short i = 0; i < globals->allegiance_count; i++, allegiance++)
		{
			if (allegiance->team_a == team_a && allegiance->team_b == team_b && allegiance->team_a_provokes ||
				allegiance->team_b == team_a && allegiance->team_a == team_b && allegiance->team_b_provokes)
			{
				s_game_time_globals *game_time = g_game_time_globals;
				long local_3 = game_time->game_time;
				short delta = 0;
				real seconds = game_time->ticks_per_second * 0.2f;
				long ticks;

				__asm
				{
					fld seconds
					fistp ticks
				}

				if (local_3 - allegiance->last_incident_time > ticks)
				{
					allegiance->last_incident_time = local_3;
					switch (incident_type)
					{
					case 0: delta = 1; break;
					case 1: delta = 3; break;
					case 2: delta = -1; break;
					}
					allegiance->incidents += delta;
					if (allegiance->incident_decay_ticks != NONE)
						allegiance->decay_timer = allegiance->incident_decay_ticks;
					if (allegiance->incident_threshold != NONE && allegiance->incidents >= allegiance->incident_threshold)
					{
						game_allegiance_apply_change(allegiance, true, false);
						ai_on_allegiance_changed(allegiance->team_a, allegiance->team_b, true, false);
						local_4 = true;
						goto local_5;
					}
					goto local_5;
				}
			}
		}
	}
local_5:
	return local_4;
}

/* an incident between the teams restarts the decay of their grudge */
// @retail 0x1df950
void game_allegiance_restart_decay(short team_a, short team_b)
{
	if (g_current_game_options->state != _game_mode_campaign)
		return;

	s_team_alliance *allegiance = g_game_allegiance_globals->allegiances;

	for (short i = 0; i < g_game_allegiance_globals->allegiance_count; i++, allegiance++)
	{
		if (allegiance->team_a == team_a && allegiance->team_b == team_b && allegiance->team_a_provokes ||
			allegiance->team_b == team_a && allegiance->team_a == team_b && allegiance->team_b_provokes)
		{
			if (allegiance->incidents > 0 && allegiance->incident_decay_ticks != NONE)
				allegiance->decay_timer = allegiance->incident_decay_ticks;
			return;
		}
	}
}

// Sets or clears one bit in a bit vector according to the supplied value.
// @retail 0x1dfaa0
PRIVATE void bit_vector_assign_bit(dword *vector, long bit, bool value)
{
	if (value)
		vector[bit >> 5] |= 1 << (bit & 31);
	else
		vector[bit >> 5] &= ~(1 << (bit & 31));
}

/* All 213 bytes match with the standard convention. Without this marker,
   the same body takes the pointer in a register and returns ret 8.
   Retail has no absolute reference to this address; its four callers
   (game_allegiances_update, game_allegiance_set, game_allegiance_disband_team_alliance,
   game_allegiance_apply_team_provocation) push all three arguments. Direct pointer copies, parameter references
   and a force-inline helper all used ret 8. Keeping the earlier guard held ret 12 but gave 217 bytes. */
// @retail 0x1df9c0 standard
PRIVATE void __stdcall game_allegiance_apply_change(s_team_alliance *allegiance, bool broken, bool removed)
{
	if (!removed && allegiance->broken == broken)
		return;

	allegiance->broken = broken;
	if (allegiance->team_a < k_maximum_game_teams && allegiance->team_b < k_maximum_game_teams)
	{
		bit_vector_assign_bit(g_game_allegiance_globals->ally_bits, allegiance->team_a * k_maximum_game_teams + allegiance->team_b, !removed);
		bit_vector_assign_bit(g_game_allegiance_globals->ally_bits, allegiance->team_b * k_maximum_game_teams + allegiance->team_a, !removed);
		bit_vector_assign_bit(g_game_allegiance_globals->peace_bits, allegiance->team_a * k_maximum_game_teams + allegiance->team_b, !broken);
		bit_vector_assign_bit(g_game_allegiance_globals->peace_bits, allegiance->team_b * k_maximum_game_teams + allegiance->team_a, !broken);
	}
	allegiance->changed = true;
	ai_on_allegiance_changed(allegiance->team_a, allegiance->team_b, broken, removed);
}

#include "data_array.h"
#include "ai_dialogue_requests.h"
#include "ai_clumps.h"
#include "props.h"

real __stdcall actor_score_target(long actor_index, long prop_index);

/* the iterators of ai_clumps.cpp (clump_next_prop and clump_next_node
   are copies of its own); this one also keeps the clump's datum index */
struct s_indexed_clump_walk
{
	s_clump *clump;
	s_record_pool_iterator pool;
	long clump_index;
};

PRIVATE __forceinline bool indexed_clump_walk_next(s_indexed_clump_walk *iterator)
{
	s_clump *result = NULL;
	if (g_ai_shared_state->active)
	{
		byte *datum = data_iterator_next_calling(&iterator->pool);
		if (datum)
			result = (s_clump *)datum;
		iterator->clump_index = iterator->pool.datum_index;
	}
	iterator->clump = result;
	return result != NULL;
}

PRIVATE __forceinline s_ai_prop *clump_next_prop(s_iterator *iterator)
{
	s_ai_prop *prop = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		prop = prop_get(index);
		iterator->index = index;
		iterator->next = *(long *)((byte *)prop + 0x14);
	}
	return prop;
}

PRIVATE __forceinline s_clump_node *clump_next_node(s_iterator *iterator)
{
	s_clump_node *node = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		node = (s_clump_node *)(g_prop_references->data + (index & 0xffff) * sizeof(s_clump_node));
		iterator->index = index;
		iterator->next = node->next;
	}
	return node;
}

/* passes a change in the alliance of two teams on to the props each team's
   clumps hold of the other team */
// @retail 0x1c9830
void __stdcall ai_on_allegiance_changed(short team_a, short team_b, bool broken, bool removed)
{
	if (!g_ai_shared_state->active)
		return;

	s_indexed_clump_walk clumps;
	clumps.pool.data = g_clumps;
	clumps.pool.index = NONE;
	while (indexed_clump_walk_next(&clumps))
	{
		short other_team;
		if (clumps.clump->team == team_a)
			other_team = team_b;
		else if (clumps.clump->team == team_b)
			other_team = team_a;
		else
			continue;
		if (other_team == NONE)
			continue;

		s_iterator props;
		props.next = ((s_clump *)(g_clumps->data + (clumps.clump_index & 0xffff) * sizeof(s_clump)))->first_prop;
		s_ai_prop *prop;
		while ((prop = clump_next_prop(&props)) != NULL)
		{
			if (prop->team != other_team)
				continue;
			if (!removed)
				prop->has_been_friendly = true;
			prop->is_hostile = broken;
			prop->is_allegiance_announcement_pending = true;
			if (!broken && !removed)
				vocalization_request(0xc4, prop->object_index, NONE, NONE, NONE, NULL);
			if (prop->is_hostile)
			{
				s_iterator nodes;
				nodes.next = prop_get(props.index)->first_node_index;
				s_clump_node *node;
				while ((node = clump_next_node(&nodes)) != NULL)
				{
					s_prop_tracking *tracking = node->tracking_index == NONE ? NULL : tracking_get(node->tracking_index);
					s_prop_tracking_view *view = tracking ? &tracking->view : NULL;
					if (view && prop->is_hostile)
						view->target_score = actor_score_target(node->actor_index, nodes.index);
				}
			}
		}
	}
}
