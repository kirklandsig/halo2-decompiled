// @flags /O2 /Gr /arch:SSE
// Nearby actors on the same team form a clump and share what they know about objects.
// A prop is the clump's shared record of one object (s_ai_prop). It can exist before anyone notices the object.
// A swarm is a group of creatures controlled by one actor. One prop can represent the whole swarm.
// As space allows, each member gets a reference to each prop (s_prop_ref, called node in the names here).
// A reference stands in two lists, the actor's list of props and the prop's list of observers.
// Start at clump_update_all, which schedules the rest: clump_regroup_all forms the groups and cleans up,
// clump_update_prop_list chooses what a clump keeps track of and clump_evaluate_alertness sets its state.
// clump_on_object_deleted repairs references when an object disappears. The announcement
// and casualty checks can span several teams on the same side (the players' side or the other side).
// Pool lookups and helpers are written out to match the original's code.
// The casts give each pool's raw storage the record type used by that walk.

#include "object_kinds.h"
#include "actor_threat_assessment.h"
#include "projectile_datum.h"
#include "unit_record.h"
#include <limits.h>
#include "object_search_marks.h"
#include "player_datum.h"
#include "actor_datum.h"
#include "object_datum.h"
#include "base_definitions.h"
#include "props.h"
#include <float.h>
#include "ai_clumps.h"
#include "globals.h"
#include "data_array.h"
#include "data_iterator.h"
#include "real_math_types.h"
#include "slot_handler.h"
#include "ai_team_sides.h"
#include "ai_object_iterators.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "object_iterator.h"
#include "ai_actor_traversal.h"
#include "unit_accessors.h"

#include "actor_lifecycle.h"
#include "object_attachment.h"
#include "object_deletion.h"
#include "swarm.h"
#include "creature_datum.h"
#include "object_queries.h"
#include "simulation_entity_create.h"
#include "x87_round.h"
#include "record_pool.h"
#include "actor_props.h"
#include "ai.h"
#include "actor_unit_management.h"
#include "object_memory_and_update.h"
#include "bitset.h"
#include "game_loop.h"
#include "character_tag_accessors.h"
#include "value_limits.h"
#include "port_differences.h"

enum
{
	k_clump_candidate_limit = 100,
	k_clump_regular_prop_limit = 20,
	k_clump_exhausted_priority = 4,
	k_object_had_prop_flag = 2
};

#define k_clump_update_slice_seconds 0.1f
#define k_clump_cleanup_delay_seconds 10.0f
#define k_clump_keep_distance_squared 225.0f
#define k_clump_postcombat_seconds 30.0f
#define k_clump_sighting_gap_seconds 5.0f
#define k_clump_inner_radius 2.5
#define k_clump_member_weight 10.0
#define k_light_loss_fraction 0.2f
#define k_heavy_loss_fraction 0.8f
#define k_clump_default_range 50.0f
#define k_prop_distance_limit_squared 2500.0
#define k_known_prop_range_fraction 0.6666667f
#define k_unnoticed_prop_range_fraction 0.33333334f
#define k_priority_pruning_weight 5.0f
#define k_inactive_pruning_base 8.0f
#define k_inactive_pruning_weight 10.1f
#define k_inactive_pruning_rate 0.0033333334f
#define k_alertness_pruning_scale 0.33333334f
#define k_alertness_pruning_weight 2.0f

void clump_release_group(long clump_index);
void clump_refresh_activity(long clump_index);
void clump_recalculate_center(long clump_index);
void clump_assign_awake_actors();
__declspec(noinline) void clump_cull_marked_actors();
void clump_remove_invalid_props(long clump_index);
void clump_update_prop_list(long clump_index);
void clump_refresh_prop_states(long clump_index);
__declspec(noinline) void clump_regroup_all();

// Returns the next member or NULL at the end, saving the link to its successor.
// Declare the member walk here so the original compiler can inline it before its definition.
PRIVATE __forceinline s_actor_view *clump_next_actor(s_iterator *iterator);

/* Returns the next clump, or NULL at the end or while the AI is inactive.
   The three versions of this step inline different amounts of the iterator code
   to match the original's code. */
PRIVATE __forceinline byte *clump_datum_walk_next(s_clump_datum_walk *iterator, bool active)
{
	byte *clump = NULL;

	if (active)
	{
		if (data_datum_iterator_next_inlined(&iterator->iterator))
			clump = iterator->iterator.datum;
		iterator->clump_index = iterator->iterator.datum_index;
	}
	return clump;
}

/* Returns the next clump, or NULL at the end or while the AI is inactive.
   This version calls the index scan. */
PRIVATE __forceinline byte *clump_datum_walk_next_calling(s_clump_datum_walk *iterator, bool active)
{
	byte *clump = NULL;

	if (active)
	{
		if (data_datum_iterator_next_called(&iterator->iterator))
			clump = iterator->iterator.datum;
		iterator->clump_index = iterator->iterator.datum_index;
	}
	return clump;
}

/* Returns the next clump, or NULL at the end or while the AI is inactive.
   This version calls the whole iterator step. */
PRIVATE __forceinline byte *clump_datum_walk_step(s_clump_datum_walk *iterator, bool active)
{
	byte *clump = NULL;

	if (active)
	{
		if (data_datum_iterator_next(&iterator->iterator))
			clump = iterator->iterator.datum;
		iterator->clump_index = iterator->iterator.datum_index;
	}
	return clump;
}

// Updates clump membership, shared props and alertness. Active clumps drop invalid props each tick.
// Once a second the AI regroups actors. On other tenth-second ticks, the first active clump
// whose wait count matches the previous maximum updates its props and state.
// @retail 0x268510
void clump_update_all()
{
	short interval = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
	short slice_interval = (short)real_to_long((real)g_game_time_globals->ticks_per_second * k_clump_update_slice_seconds);
	s_clump_datum_walk clumps;
	s_clump *clump;

	// Drop references to deleted objects before the scheduled work.
	clump_datum_walk_new(&clumps);
	while ((clump = (s_clump *)clump_datum_walk_next(&clumps, g_ai_shared_state->active)) != NULL)
	{
		if (clump->active_flag)
			clump_remove_invalid_props(clumps.clump_index);
	}
	long time = g_game_time_globals->game_time;
	if (time % interval == 0)
		clump_regroup_all();
	else if (time % slice_interval == 0)
	{
		// Give this slice to the first active clump that matches the previous maximum wait.
		short maximum = 0;
		bool updated = false;

		clump_datum_walk_new(&clumps);
		while ((clump = (s_clump *)clump_datum_walk_step(&clumps, g_ai_shared_state->active)) != NULL)
		{
			if (clump->active_flag)
			{
				if (clump->update_wait_count == g_ai_shared_state->maximum_clump_wait_count && !updated)
				{
					clump_update_prop_list(clumps.clump_index);
					clump_refresh_prop_states(clumps.clump_index);
					clump_evaluate_alertness(clumps.clump_index);
					clump->update_wait_count = 0;
					updated = true;
				}
				else
				{
					short count = ++clump->update_wait_count;
					if (count > maximum)
						maximum = count;
				}
			}
			else
				clump->update_wait_count = 0;
		}
		g_ai_shared_state->maximum_clump_wait_count = maximum;
	}
}

// Updates the activity and the center of each active clump, tries to put every awake actor into the clump
// that fits it best, then checks marked actors for cleanup and removes empty clumps.
// @retail 0x268840
void clump_regroup_all()
{
	s_clump_datum_walk clumps;
	clump_datum_walk_new(&clumps);
	s_clump *clump;
	while ((clump = (s_clump *)clump_datum_walk_next(&clumps, g_ai_shared_state->active)) != NULL)
	{
		if (clump->active_flag)
		{
			clump_refresh_activity(clumps.clump_index);
			clump_recalculate_center(clumps.clump_index);
		}
	}
	clump_assign_awake_actors();
	clump_cull_marked_actors();
}

// Frees empty clumps and removes marked actors after more than 10 seconds without player contact.
// An actor is marked while its is_cleanup_eligible is set, which a script can do.
// A clump with no recorded contact skips the delay. An awake actor stays if less than 15 units from
// a player or if its unit may be visible to one. Removal counts as a casualty, frees the unit or swarm
// and requests deletion of any separate vehicle with no biped riders.
// @retail 0x268c90
void clump_cull_marked_actors()
{
	s_clump_datum_walk clumps;
	clump_datum_walk_new(&clumps);
	s_clump *clump;
	while ((clump = (s_clump *)clump_datum_walk_next(&clumps, g_ai_shared_state->active)) != NULL)
	{
		// Wait until player contact has lapsed before removing any marked member.
		if (clump->has_marked_actors && (clump->last_player_contact_time == NONE ||
			clump->last_player_contact_time + real_to_long((real)g_game_time_globals->ticks_per_second *
				k_clump_cleanup_delay_seconds) < g_game_time_globals->game_time))
		{
			clump->has_marked_actors = 0;
			s_iterator actors;
			actors.next = clump->first_actor_index;
			s_actor_view *actor;
			while ((actor = clump_next_actor(&actors)) != NULL)
			{
				if (!actor->is_cleanup_eligible)
					continue;
				bool remove_actor = true;

				// Spare awake actors near a player or potentially visible to one.
				if (actor->awake_flag)
				{
					bool near_or_visible = false;
					s_record_pool_iterator players;
					players.data = g_player_records;
					players.index = NONE;
					byte *player;
					while ((player = data_iterator_next_inlined(&players)) != NULL)
					{
						long unit_index = ((s_player_datum *)player)->unit_index;
						if (unit_index != NONE)
						{
							point3f point;
							object_get_world_position(unit_index, &point);
							real x = point.x - actor->position.x;
							real y = point.y - actor->position.y;
							real z = point.z - actor->position.z;
							if (k_clump_keep_distance_squared > z * z + y * y + x * x)
							{
								near_or_visible = true;
								break;
							}
						}
					}
					if (!near_or_visible && actor->unit_index != NONE)
						near_or_visible = object_is_seen_by_player(actor->unit_index);
					remove_actor = !near_or_visible;
				}

				// Save the unit, swarm and vehicle before releasing the actor.
				if (remove_actor)
				{
					long vehicle_index = NONE;
					if (actor->vehicle_index != NONE && actor->vehicle_index != actor->unit_index)
						vehicle_index = actor->vehicle_index;
					s_actor_view *current = actor_get(actors.index);
					long unit_index = current->unit_index;
					long swarm_index = current->swarm_index;
					actor_remove_and_adjust_drops(actors.index);
					if (unit_index != NONE)
					{
						object_prepare_for_freeing(unit_index, true);
						object_free_with_children(unit_index, true);
					}
					else if (swarm_index != NONE)
						swarm_delete(swarm_index);

					// Leave the vehicle behind if another biped still rides in it.
					if (vehicle_index != NONE)
					{
						byte *object = (byte *)object_try_get(vehicle_index, (dword)NONE);
						if (object)
						{
							s_object_child_iterator children;
							unit_rider_iterator_begin(&children, vehicle_index);
							bool remove_vehicle = true;
							while (unit_rider_iterator_next(&children))
							{
								s_object_common_datum *child = OBJECT_DATUM_AT(children.child_index);
								if (child->object_type == _object_kind_biped)
								{
									remove_vehicle = false;
									break;
								}
							}
							if (remove_vehicle)
								object_request_deletion(vehicle_index);
						}
					}
				}
				else
					clump->has_marked_actors = 1;
			}
		}

		// Empty clumps can be freed even during the contact delay.
		if (!clump->member_count)
			clump_release_group(clumps.clump_index);
	}
}

// A test can promote a clump from any lower state. Otherwise the current state's update
// chooses a fallback state or returns NONE to stay. Both receive two arrays indexed by threat level.
// The first holds the fraction of members at that level, the second the fraction at that level or higher.
typedef bool (__stdcall *t_transition_test)(long, real *, real *);
typedef short (__stdcall *t_state_update)(long, real *, real *);

struct s_clump_state_entry
{
	long state;
	t_transition_test test;
	t_state_update update;
};

short __stdcall clump_idle_update(long clump_index, real *at_level, real *at_or_above);
short __stdcall clump_postcombat_update(long clump_index, real *at_level, real *at_or_above);
short __stdcall clump_alert_update(long clump_index, real *at_level, real *at_or_above);
bool __stdcall clump_can_enter_alert(long clump_index, real *at_level, real *at_or_above);

short __stdcall clump_combat_update(long clump_index, real *at_level, real *at_or_above);
bool __stdcall clump_can_enter_combat(long clump_index, real *at_level, real *at_or_above);

s_clump_state_entry g_ai_clump_states_table[k_clump_state_count] =
{
	{ _clump_idle, NULL, clump_idle_update },
	{ _clump_postcombat, NULL, clump_postcombat_update },
	{ _clump_alert, clump_can_enter_alert, clump_alert_update },
	{ _clump_combat, clump_can_enter_combat, clump_combat_update },
};

// Returns the clump's prop index for this exact object or NONE.
// @retail 0x26b230
long clump_find_object_prop(long clump_index, long object_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	long result = NONE;
	long index = clump->first_prop;

	while (index != NONE)
	{
		s_ai_prop *prop = (s_ai_prop *)(g_props->data + (index & k_record_pool_index_mask) * sizeof(s_ai_prop));
		if (prop->object_index == object_index)
		{
			result = index;
			break;
		}
		index = prop->next_index;
	}

	return result;
}

// Updates the clump's alertness from the threat levels of its members.
// Tries higher states first, starting with combat. If none qualifies, the current state decides whether to fall back.
// @retail 0x26b290
void clump_evaluate_alertness(long clump_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	real at_or_above[k_prop_threat_level_count];
	real at_level[k_prop_threat_level_count];
	s_iterator members;
	long i;

	for (i = 0; i < k_prop_threat_level_count; i++)
	{
		at_level[i] = 0.0f;
		at_or_above[i] = 0.0f;
	}

	// Count each member at its own threat level and towards every lower threshold.
	clump_actor_iterator_begin(clump_index, &members);
	s_actor_view *actor;
	while ((actor = clump_next_actor(&members)) != NULL)
	{
		short threat_level = actor->threat_level;

		for (i = 0; i <= threat_level; i++)
		{
			at_or_above[i] += 1.0;
		}
		at_level[threat_level] += 1.0;
	}

	if (clump->member_count > 0)
	{
		for (i = 0; i < k_prop_threat_level_count; i++)
		{
			at_level[i] /= clump->member_count;
			at_or_above[i] /= clump->member_count;
		}
	}

	// Try higher states first, starting with combat.
	long state;
	short new_state = NONE;
	for (state = _clump_combat; state > clump->state; state--)
	{
		t_transition_test test = g_ai_clump_states_table[state].test;
		if (test && test(clump_index, at_level, at_or_above))
		{
			new_state = state;
			break;
		}
	}
	if (new_state == NONE)
	{
		new_state = g_ai_clump_states_table[clump->state].update(clump_index, at_level, at_or_above);
	}

	if (new_state != NONE && new_state != clump->state)
	{
		clump->state_time = g_game_time_globals->game_time;
		clump->state = new_state;
	}
}

// Clears the clump's casualty count and returns NONE to keep it idle.
// @retail 0x26b630
short __stdcall clump_idle_update(long clump_index, real *at_level, real *at_or_above)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	clump->casualty_count = 0;
	return NONE;
}

// Returns _clump_idle after more than 30 seconds in postcombat, or NONE to stay there.
// Going idle clears the clump's first enemy flag but preserves each prop's sighting record.
// A merge can set the flag again.
// @retail 0x26b660
short __stdcall clump_postcombat_update(long clump_index, real *at_level, real *at_or_above)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	if ((real)(g_game_time_globals->game_time - clump->state_time) *
		g_game_time_globals->seconds_per_tick > k_clump_postcombat_seconds)
	{
		clump->has_seen_enemy = 0;
		return _clump_idle;
	}
	return NONE;
}

// Falls back to postcombat when no member is at the search-complete threat level or higher.
// Otherwise NONE keeps the clump alert.
// The clump can stay alert below the level that first put it on alert.
// @retail 0x26b6b0
short __stdcall clump_alert_update(long clump_index, real *at_level, real *at_or_above)
{
	short result = NONE;
	if (at_or_above[_threat_search_complete] == 0.0f)
	{
		result = _clump_postcombat;
	}
	return result;
}

// Returns true if at least one member is at the checked-position threat level or higher.
// @retail 0x26b6e0
bool __stdcall clump_can_enter_alert(long clump_index, real *at_level, real *at_or_above)
{
	return at_or_above[_threat_position_checked] > 0.0;
}

// Returns the next reference on a prop's list of observers, or NULL at the end.
PRIVATE __forceinline s_prop_ref *clump_next_node(s_iterator *iterator)
{
	s_prop_ref *node = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		node = (s_prop_ref *)(g_prop_references->data + (index & k_record_pool_index_mask) * sizeof(s_prop_ref));
		iterator->index = index;
		iterator->next = node->next_for_prop;
	}
	return node;
}

// Returns true if an actor other than actor_index perceives the prop or has just lost it.
// @retail 0x26b8a0
bool clump_prop_has_other_observer(long prop_index, long actor_index)
{
	bool result = false;
	s_ai_prop *prop = (s_ai_prop *)(g_props->data + (prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
	s_iterator iterator;
	iterator.next = prop->first_ref_index;
	s_prop_ref *node;

	while ((node = clump_next_node(&iterator)) != NULL)
	{
		if (node->state < _prop_perceived || node->state > _prop_just_lost || node->actor_index == actor_index)
			continue;

		result = true;
		break;
	}

	return result;
}

/* a walk over all clumps, with the current one */
struct s_clump_pool_iterator
{
	s_clump *current;
	s_record_pool_iterator pool;
};

// Returns 1 if another actor perceives the prop or has just lost it, otherwise 0.
// While the AI is active, also checks the exact object in other clumps on the same side.
// @retail 0x26b900
long clump_side_has_other_observer(long prop_index, long actor_index, long clump_index)
{
	bool result = clump_prop_has_other_observer(prop_index, actor_index);
	if (!result)
	{
		s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
		__assume(clump != NULL);
		short team = clump->team;
		short side = (short)ai_team_get_side(team);
		s_ai_prop *prop = (s_ai_prop *)(g_props->data + (prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
		s_clump_datum_walk iterator;
		clump_datum_walk_new(&iterator);
		s_clump *other_clump;
		while ((other_clump = (s_clump *)clump_datum_walk_next_calling(&iterator, g_ai_shared_state->active)) != NULL)
		{
			if (clump_index != iterator.clump_index && side == (short)ai_team_get_side(other_clump->team))
			{
				long other_prop_index = clump_find_object_prop(iterator.clump_index, prop->object_index);
				if (other_prop_index != NONE && clump_prop_has_other_observer(other_prop_index, NONE))
				{
					result = true;
					break;
				}
			}
		}
	}
	return result;
}

// Returns true if the actor may announce a search or its outcome. The actor needs a clump, a target whose body
// is not marked depleted and an unannounced outcome. For enemies of the players, no other actor on their side may
// have contact with the object. Other clumps need a second since each player's last recorded shot and no member
// in contact with its target.
// @retail 0x26ba60
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index)
{
	bool result = false;
	s_ai_prop *prop = (s_ai_prop *)(g_props->data + (prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));

	if (!prop->was_search_outcome_announced)
	{
		if (TEST_FIELD_BIT(OBJECT_DATUM_AT(prop->object_index)->body_depleted))
			result = false;
		else if (clump_index != NONE)
		{
			s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
			if (!team_is_enemy(clump->team, k_ai_player_team))
			{
				// Player shots delay announcements for a second, even the initial shot time of zero.
				s_game_time_globals *game_time_globals = g_game_time_globals;
				long game_time = game_time_globals->game_time;
				s_data_datum_iterator players;

				result = true;
				players.data = g_player_records;
				players.index = NONE;
				players.datum_index = NONE;
				while (data_datum_iterator_next(&players))
				{
					s_ai_player *player = ai_player_get(players.datum_index);
					if (player && game_time - player->last_shot_time < game_time_globals->ticks_per_second)
						result = false;
				}

				// Members who just lost their targets still count as having contact.
				if (result)
				{
					s_iterator actors;
					s_actor_view *actor;

					clump_actor_iterator_begin(clump_index, &actors);
					while ((actor = clump_next_actor(&actors)) != NULL)
					{
						if (actor->current_target_prop_ref_index != NONE)
						{
							s_prop_ref *node = (s_prop_ref *)(g_prop_references->data +
								(actor->current_target_prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_ref));
							if (node->state < _prop_perceived || node->state > _prop_just_lost)
								continue;

							result = false;
							break;
						}
					}
				}
			}
			else
				// Enemies check for other observers on their side.
				result = !clump_side_has_other_observer(prop_index, actor_index, clump_index);
		}
	}

	return result;
}

// Returns the next member or NULL at the end, saving the link to its successor.
PRIVATE __forceinline s_actor_view *clump_next_actor(s_iterator *iterator)
{
	s_actor_view *actor = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		actor = actor_get(index);
		iterator->index = index;
		iterator->next = actor->next_clump_actor_index;
	}
	return actor;
}

// Adds one member's position to the sum used to find the clump center.
PRIVATE __forceinline void clump_add_position(point3f const *position, point3f const *sum, point3f *result)
{
	result->x = position->x + sum->x;
	result->y = position->y + sum->y;
	result->z = position->z + sum->z;
}

// Updates an active clump's activity time. If no member is awake, deactivates
// the clump and records the previous tick as its last active time.
// @retail 0x2687a0
void clump_refresh_activity(long clump_index)
{
	s_clump *clump = &((s_clump *)g_clumps->data)[clump_index & k_record_pool_index_mask];
	if (clump->active)
	{
		s_iterator iterator;
		iterator.next = ((s_clump *)(g_clumps->data +
			(clump_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_actor_index;
		s_actor_view *actor;
		while ((actor = clump_next_actor(&iterator)) != NULL)
		{
			if (actor->is_awake)
				break;
		}
		if (!actor)
		{
			clump->active = false;
			clump->active_time = g_game_time_globals->game_time - 1;
		}
		else
		{
			clump->active_time = g_game_time_globals->game_time;
		}
	}
}

// Activates the clump and lets it keep props of priority 1 and above again.
// @retail 0x268810
void clump_wake(long clump_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	clump->active = true;
	clump->minimum_prop_priority = k_prop_default_priority;
}

// Recounts members and centers the clump at their mean position, or the origin if empty.
// @retail 0x268900
void clump_recalculate_center(long clump_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	clump->center.x = 0.0f;
	clump->center.y = 0.0f;
	clump->center.z = 0.0f;
	clump->member_count = 0;
	s_iterator iterator;
	iterator.next = ((s_clump *)(g_clumps->data +
		(clump_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_actor_index;
	s_actor_view *actor;
	while ((actor = clump_next_actor(&iterator)) != NULL)
	{
		clump_add_position(&actor->position, &clump->center, &clump->center);
		clump->member_count++;
	}
	if (clump->member_count > 0)
	{
		real scale = (real)(1.0 / clump->member_count);
		clump->center.x = scale * clump->center.x;
		clump->center.y = scale * clump->center.y;
		clump->center.z = scale * clump->center.z;
	}
}

// Records player contact so clump_cull_marked_actors waits more than 10 seconds before cleanup.
// A player less than 25 units away counts if a member has full or partial sight of the player
// or tracks the player at threat level _threat_remembered or higher.
// @retail 0x268c60
void clump_record_player_contact(long clump_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	clump->last_player_contact_time = g_game_time_globals->game_time;
}

// Removes a prop reference from the actor's list and tells the actor.
// @retail 0x26abd0
void clump_unlink_actor_reference(s_prop_ref *node)
{
	s_actor_view *actor = actor_get(node->actor_index);
	long removed;
	// The link to replace is actor->first_prop_ref_index at the head, otherwise previous->next_index.
	// Byte offsets locate the actor's list head and the preceding node's next link to match the original's code.
	if (node->previous_index == NONE)
	{
		removed = *(long *)((byte *)actor + (long)offsetof(s_actor_view, first_prop_ref_index));
		*(long *)((byte *)actor + (long)offsetof(s_actor_view, first_prop_ref_index)) = node->next_index;
	}
	else
	{
		s_prop_ref *previous = (s_prop_ref *)(g_prop_references->data +
			(node->previous_index & k_record_pool_index_mask) * sizeof(s_prop_ref));
		removed = *(long *)((byte *)previous + (long)offsetof(s_prop_ref, next_index));
		*(long *)((byte *)previous + (long)offsetof(s_prop_ref, next_index)) = node->next_index;
	}
	if (node->next_index != NONE)
	{
		s_prop_ref *next = (s_prop_ref *)(g_prop_references->data +
			(node->next_index & k_record_pool_index_mask) * sizeof(s_prop_ref));
		next->previous_index = node->previous_index;
	}
	actor_on_prop_reference_removed(node->actor_index, removed);
	node->actor_index = NONE;
	node->previous_index = NONE;
	node->next_index = NONE;
}

// Removes the reference from the prop's observer list only.
// @retail 0x26ac60
void clump_unlink_prop_reference(s_prop_ref *node)
{
	if (node->previous_for_prop == NONE)
	{
		s_ai_prop *prop = (s_ai_prop *)(g_props->data +
			(node->prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
		prop->first_ref_index = node->next_for_prop;
	}
	else
	{
		s_prop_ref *previous = (s_prop_ref *)(g_prop_references->data +
			(node->previous_for_prop & k_record_pool_index_mask) * sizeof(s_prop_ref));
		previous->next_for_prop = node->next_for_prop;
	}
	if (node->next_for_prop != NONE)
	{
		s_prop_ref *next = (s_prop_ref *)(g_prop_references->data +
			(node->next_for_prop & k_record_pool_index_mask) * sizeof(s_prop_ref));
		next->previous_for_prop = node->previous_for_prop;
	}
	node->prop_index = NONE;
	node->previous_for_prop = NONE;
	node->next_for_prop = NONE;
}

// Returns the next prop reference on an actor's list, or NULL at the end.
// These declarations let the compiler inline both walks before their definitions to match the original's code.
PRIVATE __forceinline s_prop_node_view *clump_member_prop_next(s_iterator *iterator);
// Returns the next shared prop or NULL at the end, saving the link to its successor.
PRIVATE __forceinline s_ai_prop *clump_next_prop(s_iterator *iterator);

/* a walk over the props of a clump, with the current prop */
struct s_clump_prop_walk
{
	s_ai_prop *prop;
	s_iterator iterator;
};

// Frees the actor's references to props it has not noticed before it joins a clump.
// These references must already be off their old props' observer lists.
// @retail 0x26b1d0
void clump_prune_unnoticed_references(long actor_index)
{
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_ref_index;
	s_prop_node_view *node;
	while ((node = clump_member_prop_next(&iterator)) != NULL)
	{
		if (node->state <= _prop_unnoticed)
		{
			clump_unlink_actor_reference((s_prop_ref *)node);
			record_pool_release(g_prop_references, iterator.index);
		}
	}
}

// Removes a prop from the clump and frees it. First unlinks and frees its references and any tracking records.
// The object itself stays.
// This and later functions take parameter addresses to match the original's code.
// @retail 0x26aaf0
void clump_release_prop(s_clump *clump, long prop_index)
{
	s_clump *const *clump_reference = &clump;
	long const *prop_index_address = &prop_index;
	long slot = prop_index & k_record_pool_index_mask;
	long index = prop_get(prop_index)->first_ref_index;
	while (index != NONE)
	{
		s_prop_ref *node = (s_prop_ref *)(g_prop_references->data +
			(index & k_record_pool_index_mask) * sizeof(s_prop_ref));
		long next = node->next_for_prop;
		clump_unlink_actor_reference(node);
		clump_unlink_prop_reference(node);
		long tracking = node->tracking_index;
		if (tracking != NONE)
			record_pool_release(g_prop_trackings, tracking);
		record_pool_release(g_prop_references, index);
		index = next;
	}
	long *link = &(*clump_reference)->first_prop;
	while (*link != NONE)
	{
		long current = *link & k_record_pool_index_mask;
		s_ai_prop *prop = (s_ai_prop *)(g_props->data + current * sizeof(s_ai_prop));
		if (current == slot)
		{
			*link = prop->next_index;
			break;
		}
		link = &prop->next_index;
	}
	record_pool_release(g_props, *prop_index_address);
}

// Returns the clump at a known live index. The lookup skips the salt check that
// distinguishes successive occupants of the same pool slot.
PRIVATE inline s_clump *clump_get(long clump_index)
{
	return (s_clump *)((clump_index & k_record_pool_index_mask) * (long)sizeof(s_clump) + g_clumps->data);
}

// Removes the props whose priority is below the minimum and returns how many there were.
// @retail 0x26a480
short clump_prune_low_priority_props(long clump_index, short minimum)
{
	short const *minimum_reference = &minimum;
	s_iterator iterator;
	iterator.next = clump_get(clump_index)->first_prop;
	s_clump *clump = clump_get(clump_index);
	short count = 0;
	s_ai_prop *prop;
	while ((prop = clump_next_prop(&iterator)) != NULL)
	{
		if (prop->shared_priority < *minimum_reference)
		{
			clump_release_prop(clump, iterator.index);
			count++;
		}
	}
	return count;
}

// Removes the props whose object no longer exists.
// @retail 0x268700
void clump_remove_invalid_props(long clump_index)
{
	s_iterator iterator;
	iterator.next = clump_get(clump_index)->first_prop;
	s_clump *clump = clump_get(clump_index);
	s_ai_prop *prop;
	while ((prop = clump_next_prop(&iterator)) != NULL)
	{
		long object_index = prop->object_index;
		byte *object = NULL;
		if (object_index != NONE && (object_index & k_object_pool_index_mask) < g_object_headers->high_water_index)
		{
			s_object_header_view *header = (s_object_header_view *)(g_object_headers->data +
				g_object_headers->size * (object_index & k_object_pool_index_mask));
			// The salt identifies the occupant of a reused slot and must still match. NONE as a type mask accepts every object type.
			if (header->salt && header->salt == (object_index >> k_record_pool_salt_shift) && ((1 << header->type) & NONE))
				object = header->object;
		}
		if (!object)
			clump_release_prop(clump, iterator.index);
	}
}

// Frees the clump with all its props. Its actors are left without a clump.
// @retail 0x2691b0
void clump_release_group(long clump_index)
{
	long const *clump_reference = &clump_index;
	s_iterator props;
	props.next = clump_get(clump_index)->first_prop;
	s_clump *clump = clump_get(clump_index);
	while (clump_next_prop(&props) != NULL)
		clump_release_prop(clump, props.index);
	s_iterator actors;
	actors.next = ((s_clump *)(g_clumps->data +
		(clump_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_actor_index;
	while (clump_next_actor(&actors) != NULL)
		clump_detach_member(*clump_reference, actors.index);
	record_pool_release(g_clumps, *clump_reference);
}

bool clump_prop_is_known(long prop_index);

/* An object scored for the clump. prop_index is NONE for a new candidate.
   The scorer writes only type, object_index, priority and prop_index. */
struct s_prop_candidate_view
{
	short type;
	short unused02;
	long object_index;
	short priority;
	short unused0a;
	long prop_index;
};

// Returns the object's priority for this clump and fills the optional candidate unless the switch rejects its type.
// During collection each object counts once. The first creature scored within range marks its whole swarm.
// With force set, the score skips the 50-unit cutoff and the distance penalty.
// For an existing prop its priority override timer decides this, whatever the caller passes.
// @retail 0x269e60
short clump_score_prop_candidate(long object_index, s_clump const *clump, long prop_index,
	s_prop_candidate_view *candidate, bool force)
{
	// The pointers to parameters preserve the original argument loads.
	long const *object_reference = &object_index;
	s_clump const *const *clump_reference = &clump;
	long const *prop_index_address = &prop_index;
	s_prop_candidate_view *const *candidate_reference = &candidate;
	bool const *force_reference = &force;
	short type;
	short priority;
	bool unsupported;
	// Zero is the lowest priority and also stands for no prop type.
	type = priority = k_prop_no_priority;
	unsupported = false;
	s_slot_object_view *object = (s_slot_object_view *)object_try_get(object_index, (dword)NONE);
	if (object)
	{
		// During collection each object gets one chance per pass.
		// The search stamp identifies slots already visited or excluded from the search.
		if (candidate)
		{
			long object_slot = object_index & k_object_pool_index_mask;
			if (g_object_search_marks.marks[object_slot] == g_object_search_marks.stamp)
				goto done;
			g_object_search_marks.marks[object_slot] = g_object_search_marks.stamp;
		}

		// An existing prop uses its own timed priority override.
		if (prop_index != NONE)
			force = prop_get(prop_index)->priority_override_end_time > g_game_time_globals->game_time;
		point3f point;
		object_get_world_position(*object_reference, &point);
		vector3f delta;
		delta.i = point.x - clump->center.x;
		delta.j = point.y - clump->center.y;
		delta.k = point.z - clump->center.z;
		real distance_squared = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k;
		// Objects at least 50 units away normally score zero.
		if (*force_reference || distance_squared < k_prop_distance_limit_squared)
		{
			// Score the living, the dead and nearby hazards before discounting by distance.
			switch ((char)object->type)
			{
			case _object_kind_vehicle:
				if (object->actor_index == NONE)
				{
					priority = k_prop_default_priority;
					type = _prop_vehicle_without_actor;
					break;
				}
			case _object_kind_biped:
				{
					// The slot view omits the flags. Scoring reads the low byte of the word containing body_depleted.
					bool body_depleted = (bool)((((s_object_common_datum *)object)->vitality_flags >> _prop_body_depleted_bit) & 1);
					bool player_controlled = false;
					short team;
					if (object->actor_index != NONE)
						team = actor_get(object->actor_index)->team;
					else if (object->player_index != NONE)
					{
						team = PLAYER_DATUM_AT(object->player_index)->team;
						player_controlled = true;
					}
					else
						team = object->team;
					bool enemy = team == clump->team ? false : game_is_team_hostile(team, clump->team);
					if (body_depleted)
					{
						priority = k_prop_default_priority;
						type = enemy ? _prop_enemy_body : _prop_ally_body;
					}
					else if (enemy)
					{
						priority = k_prop_high_priority;
						type = _prop_enemy;
					}
					else
					{
						type = _prop_ally;
						if (player_controlled)
							priority = k_prop_high_priority;
					}
				}
				break;
			case _object_kind_creature:
				// Use ai_offset to find the swarm handle and mark the whole swarm so later creatures are skipped.
				// Scoring reads creature fields by byte offset to match the original's code.
				if (*(long *)((byte *)object + (long)offsetof(s_creature_datum, controller_type)) == _creature_controller_swarm)
				{
					byte *creature_ai = (byte *)object + *(short *)((byte *)object + (long)offsetof(s_creature_datum, ai_offset));
					if (game_is_team_hostile(*(short *)((byte *)object + (long)offsetof(s_creature_datum, team)), clump->team))
					{
						type = _prop_enemy;
						priority = k_prop_high_priority;
					}
					else
					{
						type = _prop_ally;
						priority = k_prop_no_priority;
					}
					long swarm_index = *(long *)(creature_ai + (long)offsetof(s_object_ai_data, swarm_handle));
					if (swarm_index != NONE)
					{
						s_swarm_creature_iterator iterator;
						iterator.index = NONE;
						iterator.next_index = swarm_get(swarm_index)->first_creature_index;
						while (swarm_creature_iterator_next(&iterator))
							object_mark_once(iterator.index);
					}
				}
				break;
			case _object_kind_projectile:
				{
					s_projectile_definition const *definition =
						(s_projectile_definition const *)g_tag_instances[object->tag_index & k_tag_index_mask].bytes;
					if (definition->hazard_radius > 0.0f &&
						(object->parent_index == NONE ||
						(bool)((s_projectile *)object)->flags.timer_started))
					{
						priority = k_prop_high_priority;
						type = _prop_projectile;
					}
				}
				break;
			default:
				unsupported = true;
				break;
			}
			// Even an existing prop loses a point per third of the range until the clump
			// or a member notices it. After that the penalty is one point per two thirds.
			if (!*force_reference && priority > k_prop_no_priority)
			{
				real distance = (real)sqrt(distance_squared);
				if (*prop_index_address != NONE && clump_prop_is_known(prop_index))
					priority -= (long)(distance / ((*clump_reference)->prop_priority_range * k_known_prop_range_fraction));
				else
					priority -= (long)(distance / ((*clump_reference)->prop_priority_range * k_unnoticed_prop_range_fraction));
				priority = priority > k_prop_no_priority ? priority : k_prop_no_priority;
			}
		}
	}
done:

	// Write even a zero score unless the switch rejected the object type.
	if (*candidate_reference && !unsupported)
	{
		candidate->type = type;
		candidate->prop_index = prop_index;
		candidate->object_index = object_index;
		candidate->priority = priority;
	}
	return priority;
}

// Collects objects that meet the clump's minimum priority, up to 100 candidates total.
// Visits the object and its following siblings, descending into each before moving on.
// @retail 0x269de0
void __stdcall clump_collect_prop_candidates(long object_index, s_clump const *clump, s_prop_candidate_view *candidates, short *count)
{
	// The pointers to parameters preserve the original argument loads.
	long const *object_reference = &object_index;
	s_clump const *const *clump_reference = &clump;
	s_prop_candidate_view *const *candidates_reference = &candidates;
	short *const *count_reference = &count;
	while (*object_reference != NONE)
	{
		if (**count_reference >= k_clump_candidate_limit)
			break;
		s_slot_object_view *object = object_get(object_index);
		if (clump_score_prop_candidate(object_index, *clump_reference, NONE, &(*candidates_reference)[*count], false) >=
			(*clump_reference)->minimum_prop_priority)
			++*count;
		if (object->first_child_index != NONE)
			clump_collect_prop_candidates(object->first_child_index, *clump_reference, candidates, count);
		object_index = object->next_sibling_index;
	}
}

// Tells whether the clump itself or any of its actors has noticed the prop.
// @retail 0x26add0
bool clump_prop_is_known(long prop_index)
{
	bool result = false;
	// The table is read through a pointer to its address to match the original's code.
	s_ai_prop *const props = (s_ai_prop *)g_props->data;
	s_ai_prop *const *props_reference = &props;
	s_ai_prop *prop = &(*props_reference)[prop_index & k_record_pool_index_mask];
	if (prop->awareness_state >= _prop_perceived)
	{
		result = true;
	}
	else
	{
		s_iterator iterator;
		iterator.next = prop->first_ref_index;
		s_prop_ref *node;
		while ((node = clump_next_node(&iterator)) != NULL)
		{
			if (node->state >= _prop_perceived)
			{
				result = true;
				goto done;
			}
		}
	}
done:
	return result;
}

// Returns the clump's next state in combat, or NONE to stay in combat.
// Return postcombat if no member reaches the search-complete threat level.
// Otherwise return alert if no member reaches the recently-seen level.
// @retail 0x26b700
short __stdcall clump_combat_update(long clump_index, real *at_level, real *at_or_above)
{
	short result = NONE;
	if (at_or_above[_threat_search_complete] == 0.0)
		result = _clump_postcombat;
	else if (at_or_above[_threat_recently_seen] == 0.0f)
		result = _clump_alert;
	return result;
}

// Returns true if at least one member is at the recently-seen threat level or higher.
// @retail 0x26b750
bool __stdcall clump_can_enter_combat(long clump_index, real *at_level, real *at_or_above)
{
	return at_or_above[_threat_recently_seen] > 0.0;
}

// Notes the time at which a member starts a grenade throw.
// @retail 0x26b770
void clump_record_grenade_throw(long clump_index)
{
	if (clump_index != NONE)
	{
		s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
		clump->last_grenade_throw_time = g_game_time_globals->game_time;
	}
}

// Returns true if the actor may report finding its target again.
// An actor without a clump always may. Otherwise no other actor on its side may have
// contact with the target. Other clumps count only while AI is active.
// @retail 0x26ba40
bool clump_can_announce_reacquisition(long clump_index, long actor_index, long prop_index)
{
	bool result = true;
	if (clump_index != NONE)
		result = !clump_side_has_other_observer(prop_index, actor_index, clump_index);
	return result;
}

// Returns the next reference on an actor's list, or NULL at the end. Unlinking needs
// the full s_prop_ref for its backward links and its links to other observers.
PRIVATE __forceinline s_prop_node_view *clump_member_prop_next(s_iterator *iterator)
{
	s_prop_node_view *node = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		node = prop_node_get(index);
		iterator->index = index;
		iterator->next = node->next_index;
	}
	return node;
}

// Takes an actor out of the clump. The actor keeps its prop references, but they no longer belong to the
// props of the clump.
// @retail 0x2694d0
void clump_detach_member(long clump_index, long actor_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	long *link = &clump->first_actor_index;
	while (*link != NONE)
	{
		long index = *link;
		s_actor_view *actor = actor_get(index);
		if (index == actor_index)
		{
			*link = actor->next_clump_actor_index;
			actor->clump_index = NONE;
			s_iterator iterator;
			iterator.next = actor_get(actor_index)->first_prop_ref_index;
			s_prop_node_view *node;
			while ((node = clump_member_prop_next(&iterator)) != NULL)
				clump_unlink_prop_reference((s_prop_ref *)node);
			clump->member_count--;
			return;
		}
		link = &actor->next_clump_actor_index;
	}
}

// The same record as s_ai_prop, for handing what one clump knows about an object to another clump.
// It copies damage and current_area as 32-bit integers and the history counters as bytes.
// The whole record is saved before allocation, but the fields marked unused never pass to the new prop.
struct s_prop_copy_view
{
	short salt;
	short type;
	short awareness_state;
	short unused06;
	long object_index;
	short shared_priority;
	short unused0e;
	long priority_override_end_time;
	long next_index;
	long first_ref_index;
	long actor_index;
	short team;
	bool is_swarm;
	bool is_hostile;
	bool has_been_friendly;
	bool is_player_controlled;
	bool is_ignored;
	byte unused27;
	long damage_from_clump;
	long damage_to_clump;
	byte was_enemy_seen;
	byte was_gaze_acknowledged;
	byte was_search_start_announced;
	byte was_report_announced;
	byte was_search_outcome_announced;
	byte was_attacker_callout_requested;
	byte is_body_claimed;
	byte unused37;
	long last_attack_callout_time;
	bool is_allegiance_announcement_pending;
	byte unused3d;
	s_prop_search_history history;
	byte history_index;
	byte history_count;
	long current_area;
	s_actor_object_observation state;
};
CHECK_SIZE(s_prop_copy_view, sizeof(s_ai_prop));
CHECK_OFFSET(s_prop_copy_view, is_ignored, 0x26);
CHECK_OFFSET(s_prop_copy_view, is_allegiance_announcement_pending, 0x3c);
CHECK_OFFSET(s_prop_copy_view, history, 0x3e);
CHECK_OFFSET(s_prop_copy_view, current_area, 0x54);
CHECK_OFFSET(s_prop_copy_view, state, 0x58);

// Sets up the clump's prop for an object with its type, priority, controller and team allegiance.
// The clump has no observations to share yet, but prop types that share immediately count as noticed.
// @retail 0x26a310
void clump_prop_initialize(s_ai_prop *prop, short type, long object_index, s_clump *clump, short priority)
{
	prop->type = type;
	prop->object_index = object_index;
	prop->next_index = NONE;
	prop->shared_priority = priority;
	prop->awareness_state = g_ai_prop_types_table[type].awareness_sharing_mode == _prop_share_immediately;
	prop->priority_override_end_time = NONE;
	prop->first_ref_index = NONE;
	// Prop initialization reads the object's fields separately to match the original's code.
	s_slot_object_view volatile *object = object_get(object_index);
	object->ai_flags |= (long)k_object_had_prop_flag;

	// Record the actor, team and player control flag.
	unsigned long type_mask = 1 << object->type;
	if (type_mask & k_object_unit_mask)
	{
		long actor_index = object->actor_index;
		prop->actor_index = actor_index;
		prop->team = object->team;
		prop->is_hostile = game_is_team_hostile(clump->team, prop->team);
		prop->has_been_friendly = !prop->is_hostile;
		prop->is_player_controlled = NONE != object->player_index;
		prop->is_swarm = false;
	}
	else if (type_mask & k_object_creature_flag)
	{
		// The creature view adds the controller type and offset of its AI data.
		s_creature_datum const *creature = (s_creature_datum const *)object;
		switch (creature->controller_type)
		{
		case _creature_controller_swarm:
		{
			s_object_ai_data *creature_ai = (s_object_ai_data *)((byte *)object + creature->ai_offset);
			prop->actor_index = creature_ai->actor_index;
			prop->team = creature->team;
			prop->is_hostile = game_is_team_hostile(clump->team, prop->team);
			prop->has_been_friendly = !prop->is_hostile;
			prop->is_player_controlled = false;
			prop->is_swarm = creature_ai->swarm_handle != NONE;
			break;
		}
		case _creature_controller_flock:
			prop->actor_index = NONE;
			prop->team = NONE;
			prop->is_hostile = false;
			prop->has_been_friendly = false;
			prop->is_player_controlled = false;
			prop->is_swarm = false;
			break;
		}
	}
	else
	{
		prop->actor_index = NONE;
		prop->team = NONE;
		prop->is_hostile = false;
		prop->has_been_friendly = false;
		prop->is_player_controlled = false;
		prop->is_swarm = false;
	}

	// The clump has no search area, damage or previous callouts for this object.
	prop_observation_initialize(&prop->observation);
	prop->current_area.entry_index = NONE;
	prop->current_area.block_or_type = NONE;
	prop->last_attack_callout_time = NONE;
	prop->damage_to_clump = 0.0f;
	prop->damage_from_clump = 0.0f;
	prop->is_body_claimed = false;
	prop->history_count = 0;
	prop->history_index = 0;
	prop->is_allegiance_announcement_pending = false;
	prop->was_enemy_seen = false;
	prop->was_search_start_announced = false;
	prop->was_report_announced = false;
	prop->was_search_outcome_announced = false;
	prop->was_attacker_callout_requested = false;
}

// Copies what was observed and announced from one prop to another. The object, type, priority, team and
// links of the destination stay.
// @retail 0x26a7d0
void clump_prop_copy_observations(s_prop_copy_view *destination, s_prop_copy_view const *source)
{
	destination->awareness_state = source->awareness_state;
	destination->damage_to_clump = source->damage_to_clump;
	destination->damage_from_clump = source->damage_from_clump;
	destination->state = source->state;
	destination->history_index = source->history_index;
	destination->history_count = source->history_count;
	destination->current_area = source->current_area;
	destination->history = source->history;
	destination->was_enemy_seen = source->was_enemy_seen;
	destination->was_search_start_announced = source->was_search_start_announced;
	destination->was_report_announced = source->was_report_announced;
	destination->was_search_outcome_announced = source->was_search_outcome_announced;
	destination->was_attacker_callout_requested = source->was_attacker_callout_requested;
	destination->was_gaze_acknowledged = source->was_gaze_acknowledged;
	destination->is_body_claimed = source->is_body_claimed;
	destination->last_attack_callout_time = source->last_attack_callout_time;
}

// Creates a prop reference and returns its index, or NONE when the pool is full.
// The new reference belongs to neither the actor's list nor the prop's list yet.
// @retail 0x26a8d0
long clump_create_prop_reference(long prop_index)
{
	s_prop_copy_view *prop = (s_prop_copy_view *)(g_props->data +
		(prop_index & k_record_pool_index_mask) * sizeof(s_prop_copy_view));
	long index = record_pool_allocate(g_prop_references);
	if (index != NONE)
	{
		s_prop_ref *node = prop_ref_get(index);
		node->notice_progress = 0.0f;
		node->sight_check_priority = k_prop_no_priority;
		node->tracking_index = NONE;
		node->recent_event_type = NONE;
		node->object_index = prop->object_index;
		node->type = prop->type;
		node->state = prop->awareness_state;
		node->prop_index = NONE;
		node->actor_index = NONE;
		node->distance = FLT_MAX;
		node->visual_detection_level = _detection_none;
		node->next_index = NONE;
		node->previous_index = NONE;
		node->next_for_prop = NONE;
		node->previous_for_prop = NONE;
	}
	return index;
}

// Puts a prop reference at the head of the actor's list and notes the distance to the object.
// @retail 0x26aa40
void clump_link_actor_reference(long actor_index, long node_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *node = prop_ref_get(node_index);
	if (actor->first_prop_ref_index != NONE)
		prop_ref_get(actor->first_prop_ref_index)->previous_index = node_index;
	node->next_index = actor->first_prop_ref_index;
	actor->first_prop_ref_index = node_index;
	node->actor_index = actor_index;
	point3f position;
	object_get_world_position(node->object_index, &position);
	vector3f delta;
	vector3d_from_points3d(&position, &actor->position, &delta);
	node->distance = (real)sqrt(delta.j * delta.j + (delta.i * delta.i + delta.k * delta.k));
}

// Returns the actor index from a swarm creature's AI data, or NONE for any other object.
PRIVATE __forceinline long clump_swarm_creature_actor_index(long object_index)
{
	s_creature_datum *object = (s_creature_datum *)OBJECT_DATUM_AT(object_index);
	long result = NONE;
	if (object->object_type == _object_kind_creature)
	{
		s_object_ai_data *creature_ai = object->controller_type == _creature_controller_swarm
			? (s_object_ai_data *)((byte *)object + object->ai_offset) : NULL;
		if (creature_ai)
			result = creature_ai->actor_index;
	}
	return result;
}

// Returns the next shared prop or NULL at the end, saving the link to its successor.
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

// Returns the first matching prop index or NONE. A swarm creature also matches
// a swarm prop with the same controlling actor.
// @retail 0x26b120
long clump_find_prop_including_swarm(long clump_index, long object_index)
{
	long result = NONE;
	long actor_index = clump_swarm_creature_actor_index(object_index);
	s_iterator iterator;
	iterator.next = ((s_clump *)(g_clumps->data +
		(clump_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_prop;
	s_ai_prop *prop;
	while ((prop = clump_next_prop(&iterator)) != NULL)
	{
		if (prop->object_index == object_index ||
			(prop->is_swarm && actor_index != NONE && actor_index == prop->actor_index))
		{
			result = iterator.index;
			break;
		}
	}
	return result;
}

// Reports hostility and whether a newly seen enemy is the clump's first and merits a callout.
// Players and immediate sightings bypass the combat and timing tests.
// Each new enemy sighting restarts the wait between announcements.
// @retail 0x26b7a0
void clump_record_enemy_sighting(long prop_index, long clump_index, bool immediate,
	bool *is_enemy, bool *first_enemy, bool *should_announce)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	s_ai_prop *prop = prop_get(prop_index);
	long time = g_game_time_globals->game_time;
	*is_enemy = prop->is_hostile;
	if (prop->is_hostile && !prop->was_enemy_seen)
	{
		*first_enemy = !clump->has_seen_enemy;
		if (prop->is_player_controlled || immediate)
			*should_announce = true;
		else if (clump->last_enemy_sighting_time == NONE ||
			(real)(time - clump->last_enemy_sighting_time) * g_game_time_globals->seconds_per_tick > k_clump_sighting_gap_seconds)
			*should_announce = clump->state < _clump_combat;
		else
			*should_announce = false;
		clump->last_enemy_sighting_time = time;
		clump->has_seen_enemy = true;
		prop->was_enemy_seen = true;
	}
	else
	{
		*should_announce = false;
		*first_enemy = false;
	}
}

// Scores how well the actor fits the clump by its distance from the center, as either 1 or 0.
// A nonempty clump scores 1 within 6 units, an empty one at less than 2.5 units.
// The calculation truncates the fit before limiting it to 1.
// @retail 0x268bb0
real clump_score_actor_fit(s_clump const *clump, s_actor_view const *actor)
{
	vector3f delta;
	vector3d_from_points3d(&actor->position, &clump->center, &delta);
	real distance = (real)sqrt(delta.k * delta.k + (delta.j * delta.j + delta.i * delta.i));
	if (distance > k_clump_outer_radius)
		return 0.0f;
	if (distance < k_clump_inner_radius)
		return 1.0f;
	double fit = (short)(clump->member_count * k_clump_member_weight / distance);
	if (fit > 1.0)
		fit = 1.0;
	return (real)fit;
}

// Puts a prop at the head of the clump's list and gives each member a reference to it, as far as the pool
// has room.
// @retail 0x26a960
void clump_share_object_with_members(s_clump *clump, long prop_index)
{
	s_ai_prop *prop = (s_ai_prop *)(g_props->data + (prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
	prop->next_index = clump->first_prop;
	clump->first_prop = prop_index;
	s_iterator iterator;
	iterator.next = clump->first_actor_index;
	while (clump_next_actor(&iterator))
	{
		long node_index = clump_create_prop_reference(prop_index);
		if (node_index != NONE)
		{
			prop = (s_ai_prop *)(g_props->data + (prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
			s_prop_ref *node = prop_ref_get(node_index);
			long previous = prop->first_ref_index;
			if (previous != NONE)
				prop_ref_get(previous)->previous_for_prop = node_index;
			node->next_for_prop = previous;
			prop->first_ref_index = node_index;
			node->prop_index = prop_index;
			clump_link_actor_reference(iterator.index, node_index);
		}
	}
}

// Classifies losses across all clumps on this side. Casualties below a fifth of the current
// membership count as light (1), below four fifths as moderate (0) and the rest as heavy (2).
// With AI inactive or no members the result is heavy losses.
// @retail 0x26bc60
long clump_classify_side_losses(long clump_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
	__assume(clump != NULL);
	struct
	{
		real members;
		real casualties;
		s_clump_pool_iterator iterator;
		long team;
	} state;
	state.members = 0.0f;
	state.casualties = 0.0f;
	state.team = clump->team;
	long side = ai_team_get_side((short)state.team);
	if (g_ai_shared_state->active)
	{
		state.iterator.pool.data = g_clumps;
		state.iterator.pool.index = NONE;
	}
	for (;;)
	{
		s_clump *other = NULL;
		if (g_ai_shared_state->active)
			other = (s_clump *)data_iterator_next_inlined(&state.iterator.pool);
		state.iterator.current = other;
		if (!other)
			break;
		long other_side = ai_team_get_side(other->team);
		if ((short)other_side == (short)side)
		{
			state.members += other->member_count;
			state.casualties += other->signed_casualty_count;
		}
	}
	if (state.members * k_light_loss_fraction > state.casualties)
		return _clump_light_losses;
	if (state.members * k_heavy_loss_fraction > state.casualties)
		return _clump_moderate_losses;
	return _clump_heavy_losses;
}

// Creates an empty, active clump at the center and returns its index or NONE on failure.
// If the pool is full and AI is active, tries to free the least recently active clump.
// @retail 0x269040
long clump_create(point3f const *center, short team)
{
	long result = record_pool_allocate(g_clumps);
	if (result == NONE)
	{
		s_clump_datum_walk clumps;
		clump_datum_walk_new(&clumps);
		long oldest = NONE;
		long oldest_time = INT_MAX;
		s_clump *clump;
		while ((clump = (s_clump *)clump_datum_walk_next_calling(&clumps, g_ai_shared_state->active)) != NULL)
		{
			if (clump->active_time < oldest_time)
			{
				oldest_time = clump->active_time;
				oldest = clumps.clump_index;
			}
		}
		if (oldest != NONE)
		{
			clump_release_group(oldest);
			result = record_pool_allocate(g_clumps);
		}
	}
	if (result != NONE)
	{
		s_clump *clump = (s_clump *)(g_clumps->data + (result & k_record_pool_index_mask) * sizeof(s_clump));
		real_point3d_set(&clump->center, center->x, center->y, center->z);
		clump->team = team;
		clump->member_count = 0;
		clump->first_actor_index = NONE;
		clump->first_prop = NONE;
		clump->active = true;
		clump->update_wait_count = 0;
		clump->active_time = g_game_time_globals->game_time;
		clump->state = _clump_idle;
		clump->state_time = g_game_time_globals->game_time;
		clump->has_seen_enemy = false;
		clump->last_enemy_sighting_time = NONE;
		clump->last_player_contact_time = NONE;
		clump->has_marked_actors = false;
		clump->prop_priority_range = k_clump_default_range;
		clump->minimum_prop_priority = k_prop_default_priority;
		clump->signed_casualty_count = 0;
		clump->last_provocation_time = NONE;
	}
	return result;
}

// Allocates a shared prop and returns its index, or NONE if the priority is below the clump's minimum or space runs
// out.
// If the pool is full, repeatedly raise the highest scoring clump's minimum and prune props below it until a slot opens
// or no score is positive. Low minimums raise scores. Active clumps score higher for low alertness.
// Inactive clumps score higher for inactivity, up to 300 seconds.
// The caller's clump qualifies only for a priority at least two above its minimum.
// @retail 0x26a4f0
long clump_prop_allocate(s_clump *clump, short priority)
{
	long result = NONE;
	if (priority >= clump->minimum_prop_priority)
	{
		result = record_pool_allocate(g_props);
		if (result == NONE)
		{
			long time = g_game_time_globals->game_time;
			short removed = 0;
			long selected;
			do
			{
				s_clump_datum_walk iterator;
				// Prefer a low priority threshold and a long period of inactivity.
				real best_score = 0.0f;
				selected = NONE;
				clump_datum_walk_new(&iterator);
				s_clump *other;
				while ((other = (s_clump *)clump_datum_walk_next(&iterator, g_ai_shared_state->active)) != NULL)
				{
					if (other->minimum_prop_priority >= k_clump_exhausted_priority ||
						(other == clump && priority <= other->minimum_prop_priority + 1))
						continue;
					real score = (real)(k_prop_high_priority - other->minimum_prop_priority) * k_priority_pruning_weight +
						(!other->active
							? (PIN((real)(time - other->active_time) * g_game_time_globals->seconds_per_tick *
								k_inactive_pruning_rate, 0.0f, 1.0f) * k_inactive_pruning_weight + k_inactive_pruning_base)
							: (PIN((real)(_clump_combat - other->state) * k_alertness_pruning_scale, 0.0f, 1.0f) *
								k_alertness_pruning_weight));
					if (score > best_score)
					{
						best_score = score;
						selected = iterator.clump_index;
					}
				}
				if (selected != NONE)
				{
					s_clump *other = (s_clump *)(g_clumps->data +
						(selected & k_record_pool_index_mask) * sizeof(s_clump));

					// Raise one threshold and try again if it frees nothing.
					other->minimum_prop_priority++;
					removed = clump_prune_low_priority_props(selected, other->minimum_prop_priority);
				}
			} while (selected != NONE && removed <= 0);
			if (removed > 0)
				result = record_pool_allocate(g_props);
		}
	}
	return result;
}

// Creates a prop from a candidate and returns its index, or NONE if allocation fails.
// The new prop is not in the clump's list yet.
// @retail 0x26a780
long clump_create_prop_from_candidate(s_clump *clump, s_prop_candidate_view const *candidate)
{
	long result = clump_prop_allocate(clump, candidate->priority);
	if (result != NONE)
	{
		s_ai_prop *prop = (s_ai_prop *)(g_props->data + (result & k_record_pool_index_mask) * sizeof(s_ai_prop));
		clump_prop_initialize(prop, candidate->type, candidate->object_index, clump, candidate->priority);
	}
	return result;
}

// Copies a prop and its observations for another clump and returns the new index, or NONE if allocation fails.
// Save the source before allocating the new prop because making room may free the source.
// @retail 0x26a860
long clump_prop_clone(s_clump *clump, s_prop_copy_view const *source)
{
	s_prop_copy_view copy = *source;
	long result = clump_prop_allocate(clump, source->shared_priority);
	if (result != NONE)
	{
		s_ai_prop *prop = (s_ai_prop *)(g_props->data + (result & k_record_pool_index_mask) * sizeof(s_ai_prop));
		clump_prop_initialize(prop, copy.type, copy.object_index, clump, copy.shared_priority);
		clump_prop_copy_observations((s_prop_copy_view *)prop, &copy);
	}
	return result;
}

// Tries to create a prop regardless of distance. Returns its index or NONE if the priority
// is too low or allocation fails. The caller must supply a biped, vehicle, projectile or
// creature. For other object types the scoring function leaves the candidate unwritten.
// @retail 0x26a740
long clump_create_object_prop(long object_index, s_clump *clump)
{
	s_prop_candidate_view candidate;
	g_object_search_marks.stamp++;
	g_object_search_marks.active = true;
	clump_score_prop_candidate(object_index, clump, NONE, &candidate, true);
	g_object_search_marks.active = false;
	return clump_create_prop_from_candidate(clump, &candidate);
}

// Tries to copy missing props from the source clump to the destination clump.
// The destination keeps the greater range, the later enemy sighting and the higher state.
// It marks the objects it already knows first, including whole swarms. A copy can fail
// if its priority is below the destination's minimum or no slot is available.
// Making room may free props in either clump.
// @retail 0x269580
void clump_merge_knowledge(long destination_index, long source_index)
{
	s_clump *destination = (s_clump *)(g_clumps->data +
		(destination_index & k_record_pool_index_mask) * sizeof(s_clump));
	s_clump *source = (s_clump *)(g_clumps->data + (source_index & k_record_pool_index_mask) * sizeof(s_clump));

	// Mark everything the destination already knows, including whole swarms.
	g_object_search_marks.stamp++;
	g_object_search_marks.active = true;
	s_iterator iterator;
	iterator.next = ((s_clump *)(g_clumps->data +
		(destination_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_prop;
	s_ai_prop *prop;
	while ((prop = clump_next_prop(&iterator)) != NULL)
	{
		long object_index = prop->object_index;
		s_object_common_datum *object = (s_object_common_datum *)object_try_get(object_index, (dword)NONE);
		if (!object)
			continue;
		s_creature_datum const *creature = (s_creature_datum const *)object;
		if (object->signed_object_type == _object_kind_creature && creature->controller_type == _creature_controller_swarm)
		{
			s_object_ai_data *creature_ai = (s_object_ai_data *)((byte *)object + creature->ai_offset);
			if (creature_ai && creature_ai->swarm_handle != NONE)
			{
				s_swarm_creature_iterator members;
				members.next_index = swarm_get(creature_ai->swarm_handle)->first_creature_index;
				while (swarm_creature_iterator_next(&members) != NULL)
				{
					long member_slot = members.index & k_object_pool_index_mask;
					if (g_object_search_marks.marks[member_slot] != g_object_search_marks.stamp)
						g_object_search_marks.marks[member_slot] = g_object_search_marks.stamp;
				}
				continue;
			}
		}
		long object_slot = object_index & k_object_pool_index_mask;
		if (g_object_search_marks.marks[object_slot] != g_object_search_marks.stamp)
			g_object_search_marks.marks[object_slot] = g_object_search_marks.stamp;
	}

	// Save the source indices before allocating copies can evict props.
	long indices[k_clump_prop_limit];
	short count = 0;
	iterator.next = ((s_clump *)(g_clumps->data +
		(source_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_prop;
	while (clump_next_prop(&iterator))
		indices[count++] = iterator.index;

	// Check that each source prop and its object still exist before sharing it.
	short remaining = count;
	if (remaining > 0)
	{
		long *cursor = indices;
		for (; remaining > 0; --remaining)
		{
			long index = *cursor;
			if (index != NONE && (index & k_record_pool_index_mask) < g_props->high_water_index)
			{
				s_prop_copy_view *source_prop = (s_prop_copy_view *)(g_props->data +
					g_props->size * (index & k_record_pool_index_mask));
				if (source_prop->salt && source_prop->salt == (index >> k_record_pool_salt_shift))
				{
					long object_index = source_prop->object_index;
					if (object_try_get(object_index, (dword)NONE))
					{
						long object_slot = object_index & k_object_pool_index_mask;
						if (g_object_search_marks.marks[object_slot] != g_object_search_marks.stamp)
						{
							g_object_search_marks.marks[object_slot] = g_object_search_marks.stamp;
							long added = clump_prop_clone(destination, source_prop);
							if (added != NONE)
								clump_share_object_with_members(destination, added);
						}
					}
				}
			}
			++cursor;
		}
	}
	g_object_search_marks.active = false;

	// Keep the wider range, more recent sighting and higher alert state.
	if (source->prop_priority_range > destination->prop_priority_range)
		destination->prop_priority_range = source->prop_priority_range;
	destination->has_seen_enemy |= source->has_seen_enemy;
	if (source->last_enemy_sighting_time > destination->last_enemy_sighting_time)
		destination->last_enemy_sighting_time = source->last_enemy_sighting_time;
	if (source->state > destination->state)
	{
		destination->state = source->state;
		destination->state_time = source->state_time;
	}
}

// Returns the index of the actor's reference to the object or its swarm, or NONE if none is available.
// The caller must supply a biped, vehicle, projectile or creature. If the clump lacks the prop,
// this function tries to create and share it. It applies the supplied priority after allocation.
// If the prop already exists, it only looks for the actor's reference. It does not create a missing one.
// @retail 0x26ace0
long clump_ensure_actor_prop_reference(long object_index, long actor_index, short priority)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;
	if (actor->clump_index != NONE)
	{
		s_clump *clump = (s_clump *)(g_clumps->data +
			(actor->clump_index & k_record_pool_index_mask) * sizeof(s_clump));
		long prop_index = clump_find_prop_including_swarm(actor->clump_index, object_index);
		if (prop_index == NONE)
		{
			prop_index = clump_create_object_prop(object_index, clump);
			if (prop_index != NONE)
			{
				((s_prop_copy_view *)(g_props->data +
					(prop_index & k_record_pool_index_mask) * sizeof(s_prop_copy_view)))->shared_priority = priority;
				clump_share_object_with_members(clump, prop_index);
			}
			else
			{
				return NONE;
			}
		}
		s_iterator nodes;
		nodes.next = ((s_ai_prop *)(g_props->data +
			(prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop)))->first_ref_index;
		s_prop_ref *node;
		while ((node = clump_next_node(&nodes)) != NULL)
		{
			if (node->actor_index == actor_index)
			{
				result = nodes.index;
				break;
			}
		}
	}
	return result;
}

// Assigns each awake actor to the first team clump that fits or tries to create one.
// A nonempty clump fits within 6 units, an empty one at less than 2.5 units.
// Creation can free the old clump. Otherwise a move tries to copy missing props and
// keeps the greater scoring range, later enemy sighting and higher alert state.
// @retail 0x2689d0
void clump_assign_awake_actors(void)
{
	s_actor_iterator actors;
	actor_iterator_initialize(&actors, true);
	s_actor_view *actor;
	while ((actor = (s_actor_view *)actor_iterator_advance(&actors)) != NULL)
	{
		// An empty clump less than 2.5 units away ties with a nonempty one up to 6 units away.
		// Keep the first clump with the highest score.
		s_clump_datum_walk clumps;
		clump_datum_walk_new(&clumps);
		bool active = g_ai_shared_state->active;
		long selected = NONE;
		real best = 0.0f;
		s_clump *clump;
		while ((clump = (s_clump *)clump_datum_walk_next(&clumps, active)) != NULL)
		{
			if (clump->team == actor->team)
			{
				real score = clump_score_actor_fit(clump, actor);
				if (score > best)
				{
					best = score;
					selected = clumps.clump_index;
				}
			}
		}
		// Try to merge the old clump's knowledge before moving the actor.
		if (selected != NONE)
		{
			if (selected != actor->clump_index)
			{
				if (actor->clump_index != NONE)
				{
					clump_merge_knowledge(selected, actor->clump_index);
					clump_detach_member(actor->clump_index, actors.actor_index);
				}
				clump_enroll_member(selected, actors.actor_index);
			}
		}
		else
		{
			// An isolated actor can start a clump where it stands.
			long created = clump_create(&actor->position, actor->team);
			if (created != NONE)
			{
				if (actor->clump_index != NONE)
				{
					s_clump *created_clump = clump_get(created);
					created_clump->center = actor->position;
					clump_merge_knowledge(created, actor->clump_index);
					clump_detach_member(actor->clump_index, actors.actor_index);
				}
				clump_enroll_member(created, actors.actor_index);
			}
		}
	}
}

// Adds an actor to the clump. Detach it from any previous clump first.
// The actor keeps references to noticed objects with matching props, drops the rest and gets missing references as
// space allows. An awake actor wakes the clump. A cleanup mark also marks the clump for review.
// @retail 0x269250
void clump_enroll_member(long clump_index, long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));

	// Link the new member and carry over its wake and cleanup flags.
	clump->member_count++;
	clump_prune_unnoticed_references(actor_index);
	actor->clump_index = clump_index;
	actor->next_clump_actor_index = clump->first_actor_index;
	clump->first_actor_index = actor_index;
	if (actor->is_awake && !clump->active)
	{
		s_clump *updated = (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
		updated->active = true;
		updated->minimum_prop_priority = k_prop_default_priority;
	}
	if (actor->is_cleanup_eligible)
		clump->has_marked_actors = true;
	g_object_search_marks.stamp++;
	g_object_search_marks.active = true;

	// Reconnect remembered objects to the new clump and discard unmatched references.
	s_iterator nodes;
	nodes.next = actor_get(actor_index)->first_prop_ref_index;
	s_prop_node_view *node;
	while ((node = clump_member_prop_next(&nodes)) != NULL)
	{
		long object_slot = node->object_index & k_object_pool_index_mask;
		if (g_object_search_marks.marks[object_slot] != g_object_search_marks.stamp)
			g_object_search_marks.marks[object_slot] = g_object_search_marks.stamp;
		long prop_index = clump_find_prop_including_swarm(clump_index, node->object_index);
		if (prop_index != NONE)
		{
			s_ai_prop *prop = (s_ai_prop *)(g_props->data +
				(prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
			s_prop_ref *link = prop_ref_get(nodes.index);
			long first = prop->first_ref_index;
			if (first != NONE)
				prop_ref_get(first)->previous_for_prop = nodes.index;
			link->next_for_prop = first;
			prop->first_ref_index = nodes.index;
			link->prop_index = prop_index;
		}
		else
		{
			clump_unlink_actor_reference((s_prop_ref *)node);
			if (node->tracking_index != NONE)
				record_pool_release(g_prop_trackings, node->tracking_index);
			record_pool_release(g_prop_references, nodes.index);
		}
	}

	// Add references to the props whose objects are still unmarked. If the actor kept a reference that names
	// another creature of a swarm, it can get a second reference to the same swarm prop.
	s_clump_prop_walk props;
	props.iterator.next = ((s_clump *)(g_clumps->data +
		(clump_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_prop;
	while ((props.prop = clump_next_prop(&props.iterator)) != NULL)
	{
		long slot = props.prop->object_index & k_object_pool_index_mask;
		if (g_object_search_marks.marks[slot] != g_object_search_marks.stamp)
		{
			g_object_search_marks.marks[slot] = g_object_search_marks.stamp;
			long index = clump_create_prop_reference(props.iterator.index);
			if (index != NONE)
			{
				s_ai_prop *current = (s_ai_prop *)(g_props->data +
					(props.iterator.index & k_record_pool_index_mask) * sizeof(s_ai_prop));
				s_prop_ref *link = prop_ref_get(index);
				long first = current->first_ref_index;
				if (first != NONE)
					prop_ref_get(first)->previous_for_prop = index;
				link->next_for_prop = first;
				current->first_ref_index = index;
				link->prop_index = props.iterator.index;
				clump_link_actor_reference(actor_index, index);
			}
		}
	}
	g_object_search_marks.active = false;
}

// Removes or repairs props and references before the object record is freed.
// The first other creature in the swarm replaces a deleted creature if available.
// The walk stops after the first affected prop per clump for objects other than units.
// Props and tracking records forget a deleted vehicle.
// @retail 0x26ae30
void clump_on_object_deleted(long object_index)
{
	bool has_creature_ai = false;
	bool is_unit = false;
	long replacement_index = NONE;
	s_slot_object_view *object = object_get(object_index);
	short type = (char)object->type;

	// A surviving member can stand in for the deleted creature.
	if (type == _object_kind_creature)
	{
		s_creature_datum const *creature = (s_creature_datum const *)object;
		if (creature->controller_type == _creature_controller_swarm)
		{
			s_object_ai_data *creature_ai = (s_object_ai_data *)((byte *)object + creature->ai_offset);
			if (creature_ai)
			{
				long swarm_index = creature_ai->swarm_handle;
				has_creature_ai = true;
				if (swarm_index != NONE)
				{
					s_swarm_creature_iterator members;
					members.next_index = swarm_get(swarm_index)->first_creature_index;
					while (swarm_creature_iterator_next(&members) != NULL)
					{
						if (members.index != object_index)
						{
							replacement_index = members.index;
							break;
						}
					}
				}
			}
		}
	}
	else if ((1 << type) & k_object_unit_mask)
		is_unit = true;

	// A swarm prop and its references can name different creatures.
	s_clump_datum_walk clumps;
	byte *clump;
	clump_datum_walk_new(&clumps);
	while ((clump = clump_datum_walk_next(&clumps, g_ai_shared_state->active)) != NULL)
	{
		bool changed = false;
		s_iterator props;
		props.next = ((s_clump *)(g_clumps->data +
			(clumps.clump_index & k_record_pool_index_mask) * sizeof(s_clump)))->first_prop;
		s_ai_prop *prop;
		while ((prop = clump_next_prop(&props)) != NULL)
		{
			if (prop->object_index == object_index)
			{
				changed = true;
				if (replacement_index != NONE)
					prop->object_index = replacement_index;
				else
				{
					clump_release_prop((s_clump *)clump, props.index);
					prop = NULL;
				}
			}
			else if (prop->observation.vehicle_index == object_index)
			{
				prop->observation.vehicle_index = NONE;
				prop->observation.drives_collision_hazard = false;
				prop->observation.is_vehicle_gunner = false;
			}
			if (prop && has_creature_ai && prop->is_swarm)
			{
				s_iterator nodes;
				nodes.next = ((s_ai_prop *)(g_props->data +
					(props.index & k_record_pool_index_mask) * sizeof(s_ai_prop)))->first_ref_index;
				s_prop_ref *node;
				while ((node = clump_next_node(&nodes)) != NULL)
				{
					if (node->object_index == object_index)
					{
						node->object_index = replacement_index;
						changed = true;
					}
				}
			}
			if (changed && !is_unit)
				break;
		}
	}
	if (object->type == _object_kind_vehicle)
	{
		// A deleted vehicle may also appear in an actor's private tracking record.
		s_record_pool_iterator trackings;
		trackings.data = g_prop_trackings;
		trackings.index = NONE;
		s_prop_tracking *tracking;
		while ((tracking = (s_prop_tracking *)data_iterator_next_inlined(&trackings)) != NULL)
		{
			if (tracking->observation.vehicle_index == object_index)
				tracking->observation.vehicle_index = NONE;
		}
	}
}

// Copies two unit flags that scripts can set to the clump's props. One makes the AI ignore the unit.
// The other gives it a bonus as a target. Only hostile units get the priority bonus.
// For perceived props that share observations, refreshes the shared sighting at most once per tick.
// @retail 0x26a210
void clump_refresh_prop_states(long clump_index)
{
	s_iterator iterator;
	iterator.next = clump_get(clump_index)->first_prop;
	s_ai_prop *prop;
	while ((prop = clump_next_prop(&iterator)) != NULL)
	{
		long object_index = prop->object_index;
		s_unit_record *object = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
		if (object)
		{
			prop->ignored_flag = (bool)((object->state_flags >> _unit_ignored_by_ai_bit) & 1);
			if (prop->is_hostile)
				prop->observation.has_target_priority_bonus = (bool)((object->state_flags >> _unit_target_priority_bonus_bit) & 1);
		}
		if (g_ai_prop_types_table[prop->type].observation_mode == _prop_shared_observation && prop->awareness_state == _prop_perceived)
			prop_observation_update_from_object(&prop->observation, object_index, NONE, NULL);
	}
}

int __cdecl clump_prop_compare_priority(void const *first, void const *second);

// Selects the props the clump keeps or adds in order of priority. Scores existing props and looks for
// new ones in visible clusters (regions of the map) and among objects without a cluster.
// Once the regular places fill, only high priority props qualify.
// @retail 0x269870
void clump_update_prop_list(long clump_index)
{
	s_clump *clump = clump_get(clump_index);
	s_structure_bsp_tag *structure = g_loaded_level_section;
	short count = 0;
	short cursor = 0;
	short selected = 0;

	// Scale the distance penalty by the longest forward sight range, at least 50 units.
	real distance = k_clump_default_range;
	s_iterator actors;
	actors.next = clump->first_actor_index;
	while (clump_next_actor(&actors) != NULL)
	{
		s_sight_range_settings *settings = (s_sight_range_settings *)actor_get_character_perception_settings(actors.index);
		if (settings && settings->forward_range > distance)
			distance = settings->forward_range;
	}
	clump->prop_priority_range = distance;

	// Combine the clusters visible to any member.
	dword clusters[k_game_cluster_mask_words];
	memset(clusters, 0, ((structure->cluster_count + k_cluster_bit_mask) >> k_cluster_word_shift) * (long)sizeof(dword));
	actors.next = clump_get(clump_index)->first_actor_index;
	s_actor_view *actor;
	while ((actor = clump_next_actor(&actors)) != NULL)
	{
		short cluster = actor->object_location.cluster_index;
		if (cluster >= 0 && cluster < structure->cluster_count)
		{
			bitset_or(clusters, structure->cluster_visibility +
				((structure->cluster_count + k_cluster_bit_mask) >> k_cluster_word_shift) * cluster,
				clusters, structure->cluster_count);
		}
		else
		{
			actor->object_location.leaf_index = NONE;
			actor->object_location.cluster_index = NONE;
			actor->object_location.bsp_index = g_scenario_loaded_structure;
		}
	}

	// Exclude the clump's own units and all creatures in their swarms.
	++g_object_search_marks.stamp;
	g_object_search_marks.active = true;
	actors.next = clump_get(clump_index)->first_actor_index;
	while ((actor = clump_next_actor(&actors)) != NULL)
	{
		if (actor->is_swarm)
		{
			s_swarm_creature_iterator members;
			members.next_index = swarm_get(actor->swarm_index)->first_creature_index;
			while (swarm_creature_iterator_next(&members) != NULL)
			{
				long member_slot = members.index & k_object_pool_index_mask;
				if (g_object_search_marks.marks[member_slot] != g_object_search_marks.stamp)
					g_object_search_marks.marks[member_slot] = g_object_search_marks.stamp;
			}
		}
		else
		{
			long object_slot = actor->unit_index & k_object_pool_index_mask;
			if (g_object_search_marks.marks[object_slot] != g_object_search_marks.stamp)
				g_object_search_marks.marks[object_slot] = g_object_search_marks.stamp;
		}
	}

	// Rescore all existing props first and free those below the current threshold.
	s_prop_candidate_view candidates[k_clump_candidate_limit];
	s_iterator props;
	props.next = clump_get(clump_index)->first_prop;
	s_ai_prop *prop;
	while ((prop = clump_next_prop(&props)) != NULL)
	{
		long object_index = prop->object_index;
		if (clump_score_prop_candidate(object_index, clump, props.index, &candidates[count], false) < clump->minimum_prop_priority)
			clump_release_prop(clump, props.index);
		else
			++count;
	}

	// Start each walk at an object in a visible cluster or no cluster.
	// Visit its children and following siblings without checking their clusters.
	s_object_table_cursor iterator;
	iterator.signature = k_object_iterator_signature;
	iterator.type_mask = (k_object_unit_mask | k_object_projectile_flag | k_object_creature_flag);
	iterator.flags = 0;
	iterator.index = 0;
	iterator.object_index = NONE;
	s_object_common_datum *object;
	while ((object = (s_object_common_datum *)object_advance_walk(&iterator)) != NULL)
	{
		short cluster = object->location.cluster_index;
		// For NONE the console reads the high bit of the iterator signature just before the mask.
		if (PORT_OR_FIRST(cluster == NONE) clusters[cluster >> k_cluster_word_shift] & (1 << (cluster & k_cluster_bit_mask)))
			clump_collect_prop_candidates(iterator.object_index, clump, candidates, &count);
	}
	g_object_search_marks.active = false;

	// Fill the regular places first and reserve the rest for high priority props.
	qsort(candidates, count, sizeof(*candidates), clump_prop_compare_priority);
	s_prop_candidate_view *candidate = candidates;
	while (selected < k_clump_prop_limit && cursor < count)
	{
		if (candidate->priority < k_prop_high_priority && selected >= k_clump_regular_prop_limit)
			break;
		if (candidate->prop_index == NONE)
		{
			long index = clump_prop_allocate(clump, candidate->priority);
			if (index != NONE)
			{
				s_ai_prop *new_prop = prop_get(index);
				clump_prop_initialize(new_prop, candidate->type, candidate->object_index, clump, candidate->priority);
				clump_share_object_with_members(clump, index);
				++selected;
			}
		}
		else
		{
			s_prop_copy_view *existing = (s_prop_copy_view *)datum_get_inlined(g_props, candidate->prop_index);
			if (existing)
			{
				existing->shared_priority = candidate->priority;
				// On a type change, immediate sharing samples the object. Sharing on notice
				// requires a reference at _prop_perceived or higher. Without one, the type changes
				// but the shared awareness and observation stay the same.
				// Use the first qualifying reference's observation if it has tracking.
				// Otherwise the clump samples the object.
				if (existing->type != candidate->type)
				{
					s_actor_object_observation *observation = NULL;
					short sharing_mode = g_ai_prop_types_table[candidate->type].awareness_sharing_mode;
					if (sharing_mode != _prop_share_immediately)
					{
						if (sharing_mode != _prop_share_on_notice)
							goto type_ready;
						s_iterator nodes;
						nodes.next = prop_get(candidate->prop_index)->first_ref_index;
						s_prop_ref *node;
						while ((node = clump_next_node(&nodes)) != NULL)
						{
							if (node->state >= _prop_perceived)
							{
								if (node->tracking_index != NONE)
									observation = prop_observation_get_from_ref(node);
								break;
							}
						}
						if (!node)
							goto type_ready;
					}
					existing->awareness_state = _prop_perceived;
					if (observation)
						existing->state = *observation;
					else
						prop_observation_update_from_object(&existing->state, existing->object_index, NONE, NULL);
				type_ready:
					existing->type = candidate->type;
				}
				++selected;
			}
		}
		++cursor;
		candidate = &candidates[cursor];
	}

	// Release old props that lost their place in the sorted list.
	while (cursor < count)
	{
		long index = candidate->prop_index;
		if (index != NONE && datum_get_inlined(g_props, index))
			clump_release_prop(clump, index);
		++cursor;
		candidate = &candidates[cursor];
	}
}

// Returns -1 if the first candidate has higher priority or wins a tie as an existing prop
// against a new one. Returns 1 in every other case, even when both candidates have the
// same priority and both are old or both are new.
// @retail 0x269da0
int __cdecl clump_prop_compare_priority(void const *first, void const *second)
{
	s_prop_candidate_view const *left = (s_prop_candidate_view const *)first;
	s_prop_candidate_view const *right = (s_prop_candidate_view const *)second;
	if (left->priority > right->priority)
		return -1;
	if (left->priority >= right->priority && left->prop_index != NONE && right->prop_index == NONE)
		return -1;
	// Ties between two old or two new props return 1 in either order, as in the original.
	return 1;
}
