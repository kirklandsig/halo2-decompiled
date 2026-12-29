// @flags /O2 /Ob1 /arch:SSE /Gr
/* Keeps the campaign alliances and tells whether two teams are allies or enemies.
   An alliance, which the names here call an allegiance, affects how actors treat members of the other team.
   In multiplayer the active game engine decides which teams oppose each other. A game engine is the rules
   of one multiplayer game type, such as Slayer.
   Start with game_has_team_alliance and game_is_team_hostile. The first reads ally_bits for a team pair.
   The second tests for a missing bit in peace_bits. Incidents such as an ally's death can break the peace
   while leaving the alliance in place. If incident decay is enabled, peace returns when the last incident expires.
   See ai_on_allegiance_changed for how actors update their records of the other team and score new enemies. */

#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "game_state_memory.h"
#include <string.h>
#include "game_allegiances.h"
#include "actor_threat_assessment.h"

#include "data_array.h"
#include "ai_dialogue_requests.h"
#include "ai_clumps.h"
#include "props.h"
#include "game_engine_interface.h"

#define k_incident_interval_seconds 0.2f

s_game_allegiance_globals *g_game_allegiance_globals;

void __stdcall ai_on_allegiance_changed(short team_a, short team_b, bool broken, bool removed);

PRIVATE void __stdcall game_allegiance_apply_change(s_team_alliance *allegiance, bool broken, bool removed);

// Allocates and clears the game state that holds team alliances.
// @retail 0x1df460
void game_allegiance_globals_allocate(void)
{
	g_game_allegiance_globals = (s_game_allegiance_globals *)game_state_reserve_block(
		"game allegiance globals", "game_allegiance_globals", sizeof(s_game_allegiance_globals));
	memset(g_game_allegiance_globals, 0, sizeof(s_game_allegiance_globals));
}

// Clears alliances for a new map and puts each team at peace with itself.
// @retail 0x1df4b0
void game_allegiances_reset_for_map(void)
{
	memset(g_game_allegiance_globals, 0, sizeof(s_game_allegiance_globals));
	for (short team = 0; team < k_allegiance_team_count; team++)
	{
		long bit = team * k_allegiance_team_count + team;
		g_game_allegiance_globals->peace_bits[bit >> k_bit_vector_dword_shift] |= 1 << (bit & k_bit_vector_dword_mask);
	}
}

// Lets one incident of each alliance expire when its timer runs out. Peace returns with the last one.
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

// Tells whether two teams are enemies, which includes allies whose alliance is broken. The game engine
// decides it in multiplayer. A team that is NONE is everyone's enemy.
// @retail 0x1df560
bool game_is_team_hostile(short team_a, short team_b)
{
	bool result = true;

	if (team_a == NONE || team_b == NONE)
		return true;

	long game_mode = g_current_game->game_mode;

	if (game_mode == _game_mode_campaign_level)
	{
		if (team_a >= 0 && team_a < k_allegiance_team_count && team_b >= 0 && team_b < k_allegiance_team_count)
		{
			long bit = team_a * k_allegiance_team_count + team_b;
			result = !bit_vector_has_bit(g_game_allegiance_globals->peace_bits, bit);
		}
	}
	else if (game_mode == _game_mode_multiplayer)
	{
		result = game_engine_is_opposing_team(team_a, team_b);
	}
	else
	{
		result = team_a != team_b;
	}
	return result;
}

// Tells whether two teams are allies, also while their alliance is broken. In multiplayer all teams that do not
// oppose each other are allies. A team that is NONE has no allies.
// @retail 0x1df5d0
bool game_has_team_alliance(short team_a, short team_b)
{
	bool result = false;

	if (team_a == NONE || team_b == NONE)
		return false;

	long game_mode = g_current_game->game_mode;

	if (game_mode == _game_mode_campaign_level)
	{
		if (team_a >= 0 && team_a < k_allegiance_team_count && team_b >= 0 && team_b < k_allegiance_team_count)
		{
			long bit = team_a * k_allegiance_team_count + team_b;
			result = bit_vector_has_bit(g_game_allegiance_globals->ally_bits, bit);
		}
	}
	else if (game_mode == _game_mode_multiplayer)
	{
		result = !game_engine_is_opposing_team(team_a, team_b);
	}
	else
	{
		result = team_a == team_b;
	}
	return result;
}

// Tells whether two campaign teams are allies whose alliance is broken at the moment.
// @retail 0x1df640
bool game_allegiance_has_hostile_allies(short team_a, short team_b)
{
	bool result = false;

	if (team_a == NONE || team_b == NONE || team_a == team_b)
		return false;

	if (g_current_game->game_mode == _game_mode_campaign_level &&
		team_a >= 0 && team_a < k_allegiance_team_count && team_b >= 0 && team_b < k_allegiance_team_count)
	{
		if (!bit_vector_has_bit(g_game_allegiance_globals->ally_bits, team_a * k_allegiance_team_count + team_b) ||
			bit_vector_has_bit(g_game_allegiance_globals->peace_bits, team_a * k_allegiance_team_count + team_b))
			return false;
		result = true;
	}
	return result;
}

// Creates or renews the alliance of two campaign teams and puts them at peace. A ninth alliance is ignored.
// Resets the incident count and decay timer but leaves the last incident time in the slot unchanged.
// @retail 0x1df6c0
void game_allegiance_set(short team_a, short team_b, bool team_b_provokes, bool team_a_provokes,
	short incident_threshold, short incident_decay_ticks)
{
	if (g_current_game->game_mode != _game_mode_campaign_level)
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
	{
		i = count++;
		globals->allegiance_count = count;
	}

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
		// The alliance counts as broken here, so that the change to peace below also happens when one at peace is renewed.
		allegiance->broken = true;
		game_allegiance_apply_change(allegiance, false, false);
		allegiance->changed = false;
	}
}

// Ends a campaign alliance, so that the teams are enemies again. Returns false if they had none.
// @retail 0x1df770
bool game_allegiance_disband_team_alliance(short team_a, short team_b)
{
	bool result = false;

	if (g_current_game->game_mode == _game_mode_campaign_level)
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
					g_game_allegiance_globals->allegiances[i] =
						g_game_allegiance_globals->allegiances[g_game_allegiance_globals->allegiance_count];
				result = true;
				break;
			}
		}
	}
	return result;
}

// Counts an act of team_a against its ally team_b as an incident. Returns true if the act counts and the incidents
// reach an enabled threshold, which breaks the peace. More than a fifth of a second, rounded to ticks, must pass
// between incidents in either direction. A count at or above the threshold qualifies even if peace
// was already broken.
// @retail 0x1df820
bool __stdcall game_allegiance_apply_team_provocation(short team_a, short team_b, short incident_type)
{
	bool threshold_reached = false;
	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		s_game_allegiance_globals *globals = g_game_allegiance_globals;
		s_team_alliance *allegiance = globals->allegiances;

		for (short i = 0; i < globals->allegiance_count; i++, allegiance++)
		{
			if (allegiance->team_a == team_a && allegiance->team_b == team_b && allegiance->team_a_provokes ||
				allegiance->team_b == team_a && allegiance->team_a == team_b && allegiance->team_b_provokes)
			{
				s_game_time_globals *game_time = g_game_time_globals;
				long current_time = game_time->game_time;
				short incident_change = 0;
				real interval_ticks = game_time->ticks_per_second * k_incident_interval_seconds;
				long ticks;

				__asm
				{
					fld interval_ticks
					fistp ticks
				}

				if (current_time - allegiance->last_incident_time > ticks)
				{
					allegiance->last_incident_time = current_time;
					switch (incident_type)
					{
					case _incident_single:
						incident_change = 1;
						break;
					case _incident_triple:
						incident_change = 3;
						break;
					case _incident_subtract_one:
						incident_change = -1;
						break;
					}
					allegiance->incidents += incident_change;
					if (allegiance->incident_decay_ticks != NONE)
						allegiance->decay_timer = allegiance->incident_decay_ticks;
					if (allegiance->incident_threshold != NONE && allegiance->incidents >= allegiance->incident_threshold)
					{
						game_allegiance_apply_change(allegiance, true, false);
						// Notify the AI every time the threshold is met, twice if peace just broke.
						ai_on_allegiance_changed(allegiance->team_a, allegiance->team_b, true, false);
						threshold_reached = true;
						goto done;
					}
					goto done;
				}
			}
		}
	}
done:
	return threshold_reached;
}

// Restarts the decay timer when a unit on team_a hurts an allied actor on team_b.
// This can postpone the next decrease even if the hit adds no incident.
// @retail 0x1df950
void game_allegiance_restart_decay(short team_a, short team_b)
{
	if (g_current_game->game_mode != _game_mode_campaign_level)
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

// Sets or clears one team pair in the alliance or peace table.
// @retail 0x1dfaa0
PRIVATE void bit_vector_assign_bit(dword *vector, long bit, bool enabled)
{
	if (enabled)
		vector[bit >> k_bit_vector_dword_shift] |= 1 << (bit & k_bit_vector_dword_mask);
	else
		vector[bit >> k_bit_vector_dword_shift] &= ~(1 << (bit & k_bit_vector_dword_mask));
}

// Breaks, restores or removes an alliance: sets its bits in both directions and tells the actors.
// @retail 0x1df9c0 standard
PRIVATE void __stdcall game_allegiance_apply_change(s_team_alliance *allegiance, bool broken, bool removed)
{
	if (!removed && allegiance->broken == broken)
		return;

	allegiance->broken = broken;
	if (allegiance->team_a < k_allegiance_team_count && allegiance->team_b < k_allegiance_team_count)
	{
		bit_vector_assign_bit(g_game_allegiance_globals->ally_bits,
			allegiance->team_a * k_allegiance_team_count + allegiance->team_b, !removed);
		bit_vector_assign_bit(g_game_allegiance_globals->ally_bits,
			allegiance->team_b * k_allegiance_team_count + allegiance->team_a, !removed);
		bit_vector_assign_bit(g_game_allegiance_globals->peace_bits,
			allegiance->team_a * k_allegiance_team_count + allegiance->team_b, !broken);
		bit_vector_assign_bit(g_game_allegiance_globals->peace_bits,
			allegiance->team_b * k_allegiance_team_count + allegiance->team_a, !broken);
	}
	allegiance->changed = true;
	ai_on_allegiance_changed(allegiance->team_a, allegiance->team_b, broken, removed);
}

/* A walk over all clumps that also keeps the index of the current one. A clump is a group of nearby actors on one
   team who share their records of known objects, called props. clump_next_prop and clump_next_node below are
   copies of the functions in ai_clumps.cpp. */
struct s_indexed_clump_walk
{
	s_clump *clump;
	s_record_pool_iterator pool;
	long clump_index;
};

// Advances to the next clump and saves its pool index. Returns false at the end or when AI is inactive.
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

// Returns the next object known to the clump, or NULL at the end.
PRIVATE __forceinline s_ai_prop *clump_next_prop(s_iterator *iterator)
{
	s_ai_prop *prop = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		prop = prop_get(index);
		iterator->index = index;
		iterator->next = prop->next_index;
	}
	return prop;
}

// Returns the next actor's reference to the object, or NULL at the end.
PRIVATE __forceinline s_prop_ref *clump_next_node(s_iterator *iterator)
{
	s_prop_ref *node = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		// The lookup stays here to match the original inlining.
		node = (s_prop_ref *)(g_prop_references->data + (index & k_record_pool_index_mask) * sizeof(s_prop_ref));
		iterator->index = index;
		iterator->next = node->next_for_prop;
	}
	return node;
}

// Updates what each team knows about members of the other team when an alliance changes.
// Making or restoring an alliance requests a voice line for each matching prop. Breaking or
// removing it makes those props hostile and updates their target scores for actors tracking them.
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
		// The original looks up the clump again by index before walking its props.
		props.next = ((s_clump *)(g_clumps->data + (clumps.clump_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_prop;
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
				vocalization_request(_dialogue_alliance_at_peace, prop->object_index, NONE, NONE, NONE, NULL);

			// Each observer scores the new enemy from its own tracking record.
			if (prop->is_hostile)
			{
				s_iterator nodes;
				nodes.next = prop_get(props.index)->first_ref_index;
				s_prop_ref *node;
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

// Asks the active game engine whether two teams are enemies. False if no engine is active.
// @retail 0x15e020
bool game_engine_is_opposing_team(short team, short other_team)
{
	bool result = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	if (engine)
		result = engine->teams_are_hostile(team, other_team);
	return result;
}
