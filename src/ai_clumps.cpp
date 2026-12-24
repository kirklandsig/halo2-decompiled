// @flags /O2 /Gr /arch:SSE
// Clumps: groups of actors of one team that stand near each other and share what they know. This file
// forms, merges and frees clumps and moves actors between them. It also keeps the props of each clump (the
// objects it knows of), its combat state, and the rules for what its members may announce.

#include "object_masks_storage.h"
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
#include "object_surface_lighting.h"

void actor_remove_and_adjust_drops(long actor_index);
void __stdcall object_prepare_for_freeing(long object_index, bool flag);
void __stdcall object_free_with_children(long object_index, bool flag);
void __stdcall object_request_deletion(long object_index);
void __stdcall swarm_delete(long index);
bool object_is_seen_by_player(long object_index);
s_object *object_try_get(long object_index, dword type_mask);
point3f *object_get_world_position(long object_index, point3f *position);
void clump_release_group(long clump_index);
void clump_refresh_activity(long clump_index);
void clump_recalculate_center(long clump_index);
void clump_assign_active_actors();
__declspec(noinline) void clump_cull_marked_actors();
void clump_remove_invalid_props(long clump_index);
void clump_update_prop_list(long clump_index);
void clump_refresh_prop_states(long clump_index);
void clump_evaluate_alertness(long clump_index);
__declspec(noinline) void clump_regroup_all();

static __forceinline long real_to_long(real value);
PRIVATE __forceinline s_actor_view *clump_next_actor(s_iterator *iterator);

/* a walk over all clumps, which finds none while the ai is inactive; clump_index is the current clump */
struct s_clump_datum_walk
{
	s_data_datum_iterator iterator;
	long clump_index;
};

static inline void clump_datum_walk_new(s_clump_datum_walk *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->iterator.data = g_clumps;
		iterator->iterator.index = NONE;
		iterator->iterator.datum_index = NONE;
	}
}

/* The next clump, or NULL at the end or while the ai is inactive. The same step stands here three times,
   with more or less of it inlined, to match the original's code. */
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

/* the same step, with the index scan called */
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

/* the same step, with the whole iterator step called */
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

// Drops the props of deleted objects every tick. Once a second all clumps are regrouped; otherwise, ten
// times a second, the active clump that has waited longest gets its props and its state updated.
// @retail 0x268510
void clump_update_all()
{
	short interval = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
	short slice_interval = (short)real_to_long((real)g_game_time_globals->ticks_per_second * 0.1f);
	s_clump_datum_walk clumps;
	byte *clump;

	clump_datum_walk_new(&clumps);
	while ((clump = clump_datum_walk_next(&clumps, g_ai_shared_state->active)) != NULL)
	{
		if (clump[0x1c])
			clump_remove_invalid_props(clumps.clump_index);
	}
	long time = g_game_time_globals->game_time;
	if (time % interval == 0)
		clump_regroup_all();
	else if (time % slice_interval == 0)
	{
		short maximum = 0;
		bool updated = false;

		clump_datum_walk_new(&clumps);
		while ((clump = clump_datum_walk_step(&clumps, g_ai_shared_state->active)) != NULL)
		{
			if (clump[0x1c])
			{
				if (*(short *)(clump + 0x1e) == *(long *)((byte *)g_ai_shared_state + 0x18) && !updated)
				{
					clump_update_prop_list(clumps.clump_index);
					clump_refresh_prop_states(clumps.clump_index);
					clump_evaluate_alertness(clumps.clump_index);
					*(short *)(clump + 0x1e) = 0;
					updated = true;
				}
				else
				{
					short count = ++*(short *)(clump + 0x1e);
					if (count > maximum)
						maximum = count;
				}
			}
			else
				*(short *)(clump + 0x1e) = 0;
		}
		*(long *)((byte *)g_ai_shared_state + 0x18) = maximum;
	}
}

// Updates the activity and the center of each active clump, puts every active actor into the clump that
// fits it best, then removes marked actors and empty clumps.
// @retail 0x268840
void clump_regroup_all()
{
	s_clump_datum_walk clumps;
	clump_datum_walk_new(&clumps);
	byte *clump;
	while ((clump = clump_datum_walk_next(&clumps, g_ai_shared_state->active)) != NULL)
	{
		if (clump[0x1c])
		{
			clump_refresh_activity(clumps.clump_index);
			clump_recalculate_center(clumps.clump_index);
		}
	}
	clump_assign_active_actors();
	clump_cull_marked_actors();
}

// Removes the actors marked for cleanup from clumps that have had no player near them for 10 seconds. A
// marked actor that still receives updates stays while a player is within 15 units of it or sees its unit.
// The vehicle of a removed actor goes too, unless a biped is still in it. Clumps without members are freed.
// @retail 0x268c90
void clump_cull_marked_actors()
{
	s_clump_datum_walk clumps;
	clump_datum_walk_new(&clumps);
	byte *clump;
	while ((clump = clump_datum_walk_next(&clumps, g_ai_shared_state->active)) != NULL)
	{
		if (clump[0x3c] && (*(long *)(clump + 0x38) == NONE ||
			*(long *)(clump + 0x38) + real_to_long((real)g_game_time_globals->ticks_per_second * 10.0f) < g_game_time_globals->game_time))
		{
			clump[0x3c] = 0;
			s_iterator actors;
			actors.next = *(long *)(clump + 0x18);
			byte *actor;
			while ((actor = (byte *)clump_next_actor(&actors)) != NULL)
			{
				if (!actor[0xc]) continue;
				bool remove = true;
				if (actor[9])
				{
					bool keep = false;
					s_record_pool_iterator players;
					players.data = g_player_records;
					players.index = NONE;
					byte *player;
					while ((player = data_iterator_next_inlined(&players)) != NULL)
					{
						long unit = *(long *)(player + 0x2c);
						if (unit != NONE)
						{
							point3f point;
							object_get_world_position(unit, &point);
							real x = point.x - *(real *)(actor + 0x238);
							real y = point.y - *(real *)(actor + 0x23c);
							real z = point.z - *(real *)(actor + 0x240);
							if (225.0f > z * z + y * y + x * x) { keep = true; break; }
						}
					}
					if (!keep && *(long *)(actor + 0x18) != NONE)
						keep = object_is_seen_by_player(*(long *)(actor + 0x18));
					remove = !keep;
				}
				if (remove)
				{
					long extra = NONE;
					if (*(long *)(actor + 0x26c) != NONE && *(long *)(actor + 0x26c) != *(long *)(actor + 0x18))
						extra = *(long *)(actor + 0x26c);
					s_actor_view *current = actor_get(actors.index);
					long unit = current->unit_index;
					long proxy = *(long *)((byte *)current + 0x1c);
					actor_remove_and_adjust_drops(actors.index);
					if (unit != NONE)
					{
						object_prepare_for_freeing(unit, true);
						object_free_with_children(unit, true);
					}
					else if (proxy != NONE) swarm_delete(proxy);
					if (extra != NONE)
					{
						byte *object = (byte *)object_try_get(extra, (dword)NONE);
						if (object)
						{
							s_object_child_iterator children;
							unit_rider_iterator_begin(&children, extra);
							bool delete_extra = true;
							while (unit_rider_iterator_next(&children))
							{
								byte *child = *(byte **)(g_object_headers->data + (children.child_index & 0xffff) * 12 + 8);
								if (!child[0xaa])
								{
									delete_extra = false;
									break;
								}
							}
							if (delete_extra) object_request_deletion(extra);
						}
					}
				}
				else clump[0x3c] = 1;
			}
		}
		if (!*(short *)(clump + 0x10)) clump_release_group(clumps.clump_index);
	}
}

/* The states of a clump: 0 idle, 1 postcombat, 2 alert, 3 combat. test tells whether a clump in a lower state
   may enter this one; update gives the state to change to, or NONE to stay. In all of these callbacks b[i] is
   the share of the members at threat level i and a[i] the share at level i or above. */
typedef bool (__stdcall *t_transition_test)(long, real *, real *);
typedef short (__stdcall *t_state_update)(long, real *, real *);

struct s_clump_state_entry
{
	long state;
	t_transition_test test;
	t_state_update update;
};

short __stdcall clump_idle_update(long clump_index, real *b, real *a);
short __stdcall clump_postcombat_update(long clump_index, real *b, real *a);
short __stdcall clump_alert_update(long clump_index, real *b, real *a);
bool __stdcall clump_can_enter_alert(long clump_index, real *b, real *a);

short __stdcall clump_combat_update(long clump_index, real *b, real *a);
bool __stdcall clump_can_enter_combat(long clump_index, real *b, real *a);

s_clump_state_entry g_ai_clump_states_table[4] =
{
	{0, 0, clump_idle_update},
	{1, 0, clump_postcombat_update},
	{2, clump_can_enter_alert, clump_alert_update},
	{3, clump_can_enter_combat, clump_combat_update},
};

// Returns the clump's prop for an object, or NONE. prop_index is the index of the object, and so is the
// type field of s_clump_prop.
// @retail 0x26b230
long clump_find_object_prop(long clump_index, long prop_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	long result = NONE;
	long index = clump->first_prop;

	while (index != NONE)
	{
		s_clump_prop *prop = (s_clump_prop *)(g_props->data + (index & 0xffff) * sizeof(s_clump_prop));
		if (prop->type == prop_index)
		{
			result = index;
			break;
		}
		index = prop->next;
	}

	return result;
}

PRIVATE __forceinline s_actor_view *clump_next_actor(s_iterator *iterator);

// Works out how many members are at each threat level and changes the clump's state. The highest state
// whose test passes is entered; if no higher one can be, the update of the current state decides.
// @retail 0x26b290
void clump_evaluate_alertness(long clump_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	real a[13];
	real b[13];
	s_iterator objects;
	long i;

	for (i = 0; i < 13; i++)
	{
		b[i] = 0.0f;
		a[i] = 0.0f;
	}

	clump_actor_iterator_begin(clump_index, &objects);
	s_actor_view *actor;
	while ((actor = clump_next_actor(&objects)) != NULL)
	{
		short count = ((s_clump_object *)actor)->count;

		for (i = 0; i <= count; i++)
		{
			a[i] += 1.0;
		}
		b[count] += 1.0;
	}

	if (clump->divisor > 0)
	{
		for (i = 0; i < 13; i++)
		{
			b[i] /= clump->divisor;
			a[i] /= clump->divisor;
		}
	}

	long state;
	short new_state = NONE;
	for (state = 3; state > clump->state; state--)
	{
		t_transition_test test = g_ai_clump_states_table[state].test;
		if (test && test(clump_index, b, a))
		{
			new_state = state;
			break;
		}
	}
	if (new_state == NONE)
	{
		new_state = g_ai_clump_states_table[clump->state].update(clump_index, b, a);
	}

	if (new_state != NONE && new_state != clump->state)
	{
		clump->state_time = g_game_time_globals->game_time;
		clump->state = new_state;
	}
}

// An idle clump forgets its casualties and stays idle.
// @retail 0x26b630
short __stdcall clump_idle_update(long clump_index, real *b, real *a)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	clump->casualty_count = 0;
	return NONE;
}

// Returns to idle after 30 seconds. The next enemy that the clump sees then counts as its first again.
// @retail 0x26b660
short __stdcall clump_postcombat_update(long clump_index, real *b, real *a)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	if ((real)(g_game_time_globals->game_time - clump->state_time) * g_game_time_globals->rate > 30.0f)
	{
		clump->has_seen_enemy = 0;
		return 0;
	}
	return NONE;
}

// Falls back to postcombat when no member is at threat level 2 or above.
// @retail 0x26b6b0
short __stdcall clump_alert_update(long clump_index, real *b, real *a)
{
	short result = NONE;
	if (a[2] == 0.0f)
	{
		result = 1;
	}
	return result;
}

// A clump becomes alert when a member is at threat level 3 or above.
// @retail 0x26b6e0
bool __stdcall clump_can_enter_alert(long clump_index, real *b, real *a)
{
	return a[3] > 0.0;
}

/* the object of a prop, as clump_can_announce_search reads it */
struct s_clump_prop_object
{
	byte unknown000[0x10a];
	word unknown10a_0 : 2;
	word is_body_depleted : 1;
	word unknown10a_3 : 13;
};

struct s_clump_prop_object_header
{
	byte unknown00[8];
	s_clump_prop_object *object;
};

s_ai_player *ai_player_get(long player_index);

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

// Tells whether an actor of the clump other than actor_index has contact with the prop now (reference state
// 1 or 2).
// @retail 0x26b8a0
bool clump_prop_has_other_observer(long prop_index, long actor_index)
{
	bool result = false;
	s_clump_prop *prop = (s_clump_prop *)(g_props->data + (prop_index & 0xffff) * sizeof(s_clump_prop));
	s_iterator iterator;
	iterator.next = prop->first_node;
	s_clump_node *node;

	while ((node = clump_next_node(&iterator)) != NULL)
	{
		if (node->state < 1 || node->state > 2 || node->actor_index == actor_index)
			continue;

		result = true;
		break;
	}

	return result;
}

struct s_clump_pool_iterator
{
	s_clump *current;
	s_record_pool_iterator pool;
};

PRIVATE __forceinline bool next_clump_in_pool(s_clump_pool_iterator *iterator)
{
	s_clump *result = NULL;
	if (g_ai_shared_state->active)
		result = (s_clump *)data_iterator_next_calling(&iterator->pool);
	iterator->current = result;
	return result != NULL;
}

// Tells whether another actor has contact with the prop's object, in this clump or in any other clump on
// the same side.
// @retail 0x26b900
long clump_side_has_other_observer(long prop_index, long actor_index, long clump_index)
{
	bool result = clump_prop_has_other_observer(prop_index, actor_index);
	if (!result)
	{
		s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
		__assume(clump != NULL);
		short team = clump->team;
		short side = (short)ai_team_get_side(team);
		s_clump_prop *prop = (s_clump_prop *)(g_props->data + (prop_index & 0xffff) * sizeof(s_clump_prop));
		s_clump_datum_walk iterator;
		clump_datum_walk_new(&iterator);
		s_clump *other_clump;
		while ((other_clump = (s_clump *)clump_datum_walk_next_calling(&iterator, g_ai_shared_state->active)) != NULL)
		{
			if (clump_index != iterator.clump_index && side == (short)ai_team_get_side(other_clump->team))
			{
				long other_prop_index = clump_find_object_prop(iterator.clump_index, prop->type);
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

// Tells whether a search for the prop may be announced: once for each prop, and never for a body. In a
// clump friendly to the players (team 1), no player may have fired in the last second and no member may
// have contact with its target. In a clump hostile to them, nobody else on its side may have contact with
// the object.
// @retail 0x26ba60
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index)
{
	bool result = false;
	s_clump_prop *prop = (s_clump_prop *)(g_props->data + (prop_index & 0xffff) * sizeof(s_clump_prop));

	if (!prop->was_search_result_announced)
	{
		if (TEST_FIELD_BIT(((s_clump_prop_object_header *)g_object_headers->data)[prop->type & 0xffff].object->is_body_depleted))
			result = false;
		else if (clump_index != NONE)
		{
			s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
			if (!team_is_enemy(clump->team, 1))
			{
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

				if (result)
				{
					s_iterator actors;
					s_actor_view *actor;

					clump_actor_iterator_begin(clump_index, &actors);
					while ((actor = clump_next_actor(&actors)) != NULL)
					{
						if (actor->prop_index != NONE)
						{
							s_clump_node *node = (s_clump_node *)(g_prop_references->data + (actor->prop_index & 0xffff) * sizeof(s_clump_node));
							if (node->state < 1 || node->state > 2)
								continue;

							result = false;
							break;
						}
					}
				}
			}
			else
				result = !clump_side_has_other_observer(prop_index, actor_index, clump_index);
		}
	}

	return result;
}

/* Other views of a clump (s_clump) and of a prop reference (s_clump_node). update_state is the lowest
   priority of a prop that the clump still keeps. */
struct s_clump_activity_view
{
	byte unknown00[4];
	point3f center;
	short count;
	short team;
	long first_prop;
	long first_actor;
	bool active;
	byte unknown1d[3];
	long active_time;
	short update_state;
	short state;
	long state_time;
	byte unknown2c[0xc];
	long last_player_contact_time;
	byte unknown3c[4];
	long last_grenade_throw_time;
	byte unknown44[0xc];
};

struct s_clump_link_view
{
	byte unknown00[4];
	long actor_index;
	long prop_index;
	byte unknown0c[0x28];
	long next;
	long previous;
};

PRIVATE __forceinline s_actor_view *clump_next_actor(s_iterator *iterator)
{
	s_actor_view *actor = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		actor = actor_get(index);
		iterator->index = index;
		iterator->next = actor->next_index;
	}
	return actor;
}

PRIVATE __forceinline void clump_add_position(point3f const *a, point3f const *b, point3f *result)
{
	result->x = a->x + b->x;
	result->y = a->y + b->y;
	result->z = a->z + b->z;
}

// Notes the time at which the clump is active, or deactivates it when no member receives updates any more.
// @retail 0x2687a0
void clump_refresh_activity(long clump_index)
{
	s_clump_activity_view *clump = &((s_clump_activity_view *)g_clumps->data)[clump_index & 0xffff];
	if (clump->active)
	{
		s_iterator iterator;
		iterator.next = ((s_clump_activity_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_activity_view)))->first_actor;
		s_actor_view *actor;
		while ((actor = clump_next_actor(&iterator)) != NULL)
		{
			if (actor->receives_updates)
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
	s_clump_activity_view *clump = (s_clump_activity_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_activity_view));
	clump->active = true;
	clump->update_state = 1;
}

// Counts the members again and puts the center of the clump at the mean of their positions.
// @retail 0x268900
void clump_recalculate_center(long clump_index)
{
	s_clump_activity_view *clump = (s_clump_activity_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_activity_view));
	clump->center.x = 0.0f;
	clump->center.y = 0.0f;
	clump->center.z = 0.0f;
	clump->count = 0;
	s_iterator iterator;
	iterator.next = ((s_clump_activity_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_activity_view)))->first_actor;
	s_actor_view *actor;
	while ((actor = clump_next_actor(&iterator)) != NULL)
	{
		clump_add_position(&actor->position, &clump->center, &clump->center);
		clump->count++;
	}
	if (clump->count > 0)
	{
		real scale = (real)(1.0 / clump->count);
		clump->center.x = scale * clump->center.x;
		clump->center.y = scale * clump->center.y;
		clump->center.z = scale * clump->center.z;
	}
}

// Notes that a member has a player in view within 25 units. clump_cull_marked_actors leaves the clump alone
// for 10 seconds after that.
// @retail 0x268c60
void clump_record_player_contact(long clump_index)
{
	s_clump_activity_view *clump = (s_clump_activity_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_activity_view));
	clump->last_player_contact_time = g_game_time_globals->game_time;
}

void actor_on_prop_removed(long actor_index, long object_index);

// Takes a prop reference out of the list of its actor (next at +0x2c, previous at +0x30) and tells the
// actor.
// @retail 0x26abd0
void clump_unlink_actor_reference(s_clump_link_view *node)
{
	s_actor_view *actor = actor_get(node->actor_index);
	long removed;
	if (*(long *)((byte *)node + 0x30) == NONE)
	{
		removed = *(long *)((byte *)actor + 0x58);
		*(long *)((byte *)actor + 0x58) = *(long *)((byte *)node + 0x2c);
	}
	else
	{
		s_clump_link_view *previous = (s_clump_link_view *)(g_prop_references->data + (*(long *)((byte *)node + 0x30) & 0xffff) * sizeof(s_clump_link_view));
		removed = *(long *)((byte *)previous + 0x2c);
		*(long *)((byte *)previous + 0x2c) = *(long *)((byte *)node + 0x2c);
	}
	if (*(long *)((byte *)node + 0x2c) != NONE)
	{
		s_clump_link_view *next = (s_clump_link_view *)(g_prop_references->data + (*(long *)((byte *)node + 0x2c) & 0xffff) * sizeof(s_clump_link_view));
		*(long *)((byte *)next + 0x30) = *(long *)((byte *)node + 0x30);
	}
	actor_on_prop_removed(node->actor_index, removed);
	node->actor_index = NONE;
	*(long *)((byte *)node + 0x30) = NONE;
	*(long *)((byte *)node + 0x2c) = NONE;
}

// Takes a prop reference out of the list of its prop, which runs through next and previous.
// @retail 0x26ac60
void clump_unlink_prop_reference(s_clump_link_view *node)
{
	if (node->previous == NONE)
	{
		s_clump_prop *prop = (s_clump_prop *)(g_props->data + (node->prop_index & 0xffff) * sizeof(s_clump_prop));
		prop->first_node = node->next;
	}
	else
	{
		s_clump_link_view *previous = (s_clump_link_view *)(g_prop_references->data + (node->previous & 0xffff) * sizeof(s_clump_link_view));
		previous->next = node->next;
	}
	if (node->next != NONE)
	{
		s_clump_link_view *next = (s_clump_link_view *)(g_prop_references->data + (node->next & 0xffff) * sizeof(s_clump_link_view));
		next->previous = node->previous;
	}
	node->prop_index = NONE;
	node->previous = NONE;
	node->next = NONE;
}

PRIVATE __forceinline s_prop_node_view *clump_member_prop_next(s_iterator *iterator);
PRIVATE __forceinline s_ai_prop *clump_next_prop(s_iterator *iterator);

/* a walk over the props of a clump, with the current prop */
struct s_clump_prop_walk
{
	s_ai_prop *prop;
	s_iterator iterator;
};

// Frees the actor's references to props it has not noticed (state 0), before it joins a clump.
// @retail 0x26b1d0
void clump_prune_unnoticed_references(long actor_index)
{
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_index;
	s_prop_node_view *node;
	while ((node = clump_member_prop_next(&iterator)) != NULL)
	{
		if (node->state <= 0)
		{
			clump_unlink_actor_reference((s_clump_link_view *)node);
			record_pool_release(g_prop_references, iterator.index);
		}
	}
}

// Removes a prop from the clump and frees it, along with the references of the actors to it and their
// tracking records. This and some later functions take addresses of their parameters to match the
// original's code.
// @retail 0x26aaf0
void clump_prop_release_tracked_object(s_clump *clump, long prop_index)
{
	s_clump *const *clump_reference = &clump;
	long const *prop_reference = &prop_index;
	long slot = prop_index & 0xffff;
	long index = *(long *)((byte *)prop_get(prop_index) + 0x18);
	while (index != NONE)
	{
		s_clump_link_view *node = (s_clump_link_view *)(g_prop_references->data + (index & 0xffff) * sizeof(s_clump_link_view));
		long next = node->next;
		clump_unlink_actor_reference(node);
		clump_unlink_prop_reference(node);
		long tracking = ((s_prop_datum *)node)->tracking_index;
		if (tracking != NONE) record_pool_release(g_prop_trackings, tracking);
		record_pool_release(g_prop_references, index);
		index = next;
	}
	long *link = &(*clump_reference)->first_prop;
	while (*link != NONE)
	{
		long current = *link & 0xffff;
		s_clump_prop *prop = (s_clump_prop *)(g_props->data + current * sizeof(s_clump_prop));
		if (current == slot)
		{
			*link = prop->next;
			break;
		}
		link = &prop->next;
	}
	record_pool_release(g_props, *prop_reference);
}

void clump_detach_member(long clump_index, long actor_index);

PRIVATE inline s_clump *clump_get(long clump_index)
{
	return (s_clump *)((clump_index & 0xffff) * 0x50 + g_clumps->data);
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
		if (*(short *)((byte *)prop + 0xc) < *minimum_reference)
		{
			clump_prop_release_tracked_object(clump, iterator.index);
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
		long object_index = *(long *)((byte *)prop + 8);
		byte *object = NULL;
		if (object_index != NONE && (object_index & 0xffff) < g_object_headers->high_water_index)
		{
			s_object_header_view *header = (s_object_header_view *)(g_object_headers->data + g_object_headers->size * (object_index & 0xffff));
			if (header->salt && header->salt == (object_index >> 16) && ((1 << header->type) & -1))
				object = header->object;
		}
		if (!object) clump_prop_release_tracked_object(clump, iterator.index);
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
		clump_prop_release_tracked_object(clump, props.index);
	s_iterator actors;
	actors.next = ((s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump)))->first_object;
	while (clump_next_actor(&actors) != NULL)
		clump_detach_member(*clump_reference, actors.index);
	record_pool_release(g_clumps, *clump_reference);
}

struct s_object;
point3f *object_get_world_position(long object_index, point3f *result);
bool object_mark_once(long object_index);
bool clump_prop_is_known(long prop_index);

/* an object that may become a prop; prop_index is NONE when the clump has no prop for it yet */
struct s_prop_candidate_view
{
	short type;
	short unknown02;
	long object_index;
	short priority;
	short unknown0a;
	long prop_index;
};

// Decides what an object means to the clump (type) and how much (priority), and fills in the candidate if
// one is given. The types are 1 enemy, 2 friend, 3 dangerous projectile, 4 vehicle without an actor, 6 dead
// enemy and 7 dead friend. Enemies, players and projectiles have priority 3, bodies and empty vehicles 1,
// other friends 0. The priority falls by one for each third of the clump's range (+0x2c) to the object, or
// for each two thirds if the clump knows the prop. Beyond 50 units it is 0. force switches off both limits,
// and so does a prop whose priority override has not ended. An object already marked in this search gets
// priority 0; the creatures of a swarm are all marked with the first one, so that a swarm makes one
// candidate.
// @retail 0x269e60
short clump_score_prop_candidate(long object_index, s_clump_activity_view const *clump, long prop_index,
	s_prop_candidate_view *candidate, bool force)
{
	long const *object_reference = &object_index;
	s_clump_activity_view const *const *clump_reference = &clump;
	long const *prop_reference = &prop_index;
	s_prop_candidate_view *const *candidate_reference = &candidate;
	bool const *force_reference = &force;
	short type;
	short priority;
	bool unsupported;
	type = priority = 0;
	unsupported = false;
	s_slot_object_view *object = (s_slot_object_view *)object_try_get(object_index, (dword)NONE);
	if (object)
	{
		if (candidate)
		{
			long object_slot = object_index & 0xffff;
			if (g_object_masks_storage.marks[object_slot] == g_object_masks_storage.stamp)
				goto done;
			g_object_masks_storage.marks[object_slot] = g_object_masks_storage.stamp;
		}
		if (prop_index != NONE)
			force = prop_get(prop_index)->priority_override_end_time > g_game_time_globals->game_time;
		point3f point;
		object_get_world_position(*object_reference, &point);
		vector3f delta;
		delta.i = point.x - clump->center.x;
		delta.j = point.y - clump->center.y;
		delta.k = point.z - clump->center.z;
		real distance_squared = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k;
		if (*force_reference || distance_squared < 2500.0)
		{
			switch ((char)object->type)
			{
			case 1:
				if (object->actor_index == NONE)
				{
					priority = 1;
					type = 4;
					break;
				}
			case 0:
				{
					bool flag = (bool)((*(byte *)((byte *)object + 0x10a) >> 2) & 1);
					bool player = false;
					short team;
					if (object->actor_index != NONE)
						team = actor_get(object->actor_index)->team;
					else if (object->player_index != NONE)
					{
						team = *(char *)(g_player_records->data + (object->player_index & 0xffff) * 0x21c + 0xc0);
						player = true;
					}
					else
						team = object->team;
					bool enemy = team == clump->team ? false : game_is_team_hostile(team, clump->team);
					if (flag)
					{
						priority = 1;
						type = enemy ? 6 : 7;
					}
					else if (enemy)
					{
						priority = 3;
						type = 1;
					}
					else
					{
						type = 2;
						if (player) priority = 3;
					}
				}
				break;
			case 12:
				if (*(long *)((byte *)object + 0x134) == 0)
				{
					byte *data = (byte *)object + *(short *)((byte *)object + 0x13a);
					if (game_is_team_hostile(*(short *)((byte *)object + 0x12e), clump->team))
					{
						type = 1;
						priority = 3;
					}
					else
					{
						type = 2;
						priority = 0;
					}
					long index = *(long *)(data + 8);
					if (index != NONE)
					{
						s_ai_object_iterator iterator;
						iterator.index = NONE;
						iterator.next_index = perception_get(index)->object_index;
						while (swarm_creature_iterator_next(&iterator))
							object_mark_once(iterator.index);
					}
				}
				break;
			case 5:
				{
					byte *tag = g_tag_instances[object->tag_index & 0xffff].bytes;
					if (*(real *)(tag + 0xd0) > 0.0f &&
						(object->parent_index == NONE || (bool)((*(dword *)((byte *)object + 0x12c) >> 5) & 1)))
					{
						priority = 3;
						type = 3;
					}
				}
				break;
			default:
				unsupported = true;
				break;
			}
			if (!*force_reference && priority > 0)
			{
				real distance = (real)sqrt(distance_squared);
				if (*prop_reference != NONE && clump_prop_is_known(prop_index))
					priority -= (long)(distance / (*(real *)((byte *)*clump_reference + 0x2c) * 0.6666666865348816f));
				else
					priority -= (long)(distance / (*(real *)((byte *)*clump_reference + 0x2c) * 0.3333333432674408f));
				priority = priority > 0 ? priority : 0;
			}
		}
	}
done:
	if (*candidate_reference && !unsupported)
	{
		candidate->type = type;
		candidate->prop_index = prop_index;
		candidate->object_index = object_index;
		candidate->priority = priority;
	}
	return priority;
}

// Scores an object, the objects after it in its chain and all their children. Keeps those that reach the
// lowest priority of the clump, up to one hundred.
// @retail 0x269de0
void __stdcall clump_collect_prop_candidates(long object_index, s_clump_activity_view const *clump, s_prop_candidate_view *candidates, short *count)
{
	long const *object_reference = &object_index;
	s_clump_activity_view const *const *clump_reference = &clump;
	s_prop_candidate_view *const *candidates_reference = &candidates;
	short *const *count_reference = &count;
	while (*object_reference != NONE)
	{
		if (**count_reference >= 100) break;
		s_slot_object_view *object = object_get(object_index);
		if (clump_score_prop_candidate(object_index, *clump_reference, NONE, &(*candidates_reference)[*count], false) >= (*clump_reference)->update_state)
			++*count;
		if (object->first_child_index != NONE)
			clump_collect_prop_candidates(object->first_child_index, *clump_reference, candidates, count);
		object_index = object->next_object_index;
	}
}

// Tells whether the clump itself or any of its actors has noticed the prop.
// @retail 0x26add0
bool clump_prop_is_known(long prop_index)
{
	bool result = false;
	s_clump_prop *const props = (s_clump_prop *)g_props->data;
    s_clump_prop *const *props_reference = &props;
    s_clump_prop *prop = &(*props_reference)[prop_index & 0xffff];
	if (*(short *)((byte *)prop + 4) >= 1)
	{
		result = true;
	}
	else
	{
		s_iterator iterator;
		iterator.next = prop->first_node;
		s_clump_node *node;
		while ((node = clump_next_node(&iterator)) != NULL)
		{
			if (node->state >= 1)
			{
				result = true;
				goto done;
			}
		}
	}
done:
	return result;
}

// Falls back to postcombat when no member is at threat level 2 or above, or to alert when none is at 5 or
// above.
// @retail 0x26b700
short __stdcall clump_combat_update(long clump_index, real *b, real *a)
{
	short result = NONE;
	if (a[2] == 0.0)
		result = 1;
	else if (a[5] == 0.0f)
		result = 2;
	return result;
}

// A clump goes into combat when a member is at threat level 5 or above.
// @retail 0x26b750
bool __stdcall clump_can_enter_combat(long clump_index, real *b, real *a)
{
	return a[5] > 0.0;
}

// Notes the time at which a member starts a grenade throw.
// @retail 0x26b770
void clump_record_grenade_throw(long clump_index)
{
	if (clump_index != NONE)
	{
		s_clump_activity_view *clump = (s_clump_activity_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_activity_view));
		clump->last_grenade_throw_time = g_game_time_globals->game_time;
	}
}

// Tells whether an actor may report that it has found a target again: only if nobody else on its side has
// contact with it.
// @retail 0x26ba40
bool clump_can_announce_reacquisition(long clump_index, long actor_index, long prop_index)
{
	bool result = true;
	if (clump_index != NONE)
		result = !clump_side_has_other_observer(prop_index, actor_index, clump_index);
	return result;
}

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
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	long *link = &clump->first_object;
	while (*link != NONE)
	{
		long index = *link;
		s_actor_view *actor = actor_get(index);
		if (index == actor_index)
		{
			*link = actor->next_index;
			actor->clump_object_index = NONE;
			s_iterator iterator;
			iterator.next = actor_get(actor_index)->first_prop_index;
			s_prop_node_view *node;
			while ((node = clump_member_prop_next(&iterator)) != NULL)
				clump_unlink_prop_reference((s_clump_link_view *)node);
			clump->divisor--;
			return;
		}
		link = &actor->next_index;
	}
}

/* a prop (s_ai_prop) field by field, for setting up and copying one */
struct s_prop_notice_view
{
	short fields[10];
};

struct s_prop_copy_view
{
	short salt;
	short type;
	short state;
	short unknown06;
	long object_index;
	short priority;
	short unknown0e;
	long forced_priority_end_time;
	long next_index;
	long first_node_index;
	long actor_index;
	short team;
	bool is_swarm_member;
	bool is_hostile;
	bool was_friendly;
	bool is_player;
	short unknown26;
	long damage_received;
	long damage_dealt;
	byte was_enemy_seen;
	byte was_gaze_acknowledged;
	byte was_search_start_announced;
	byte was_group_search_announced;
	byte was_search_result_announced;
	byte was_attacker_reported;
	byte is_body_claimed;
	byte unknown37;
	long last_attack_call_time;
	short has_pending_allegiance_change;
	s_prop_notice_view notice;
	byte history_index;
	byte visited_area_count;
	long current_area;
	s_actor_object_observation observed;
};

void prop_state_initialize(s_actor_object_observation *state);

// Sets up a prop for an object: its type and priority (value), the actor and the team behind the object and
// how the clump stands to them. Nothing has been observed yet, but a prop of a type with awareness sharing
// mode 0 counts as noticed at once.
// @retail 0x26a310
void clump_prop_initialize(s_prop_copy_view *prop, short type, long object_index, s_clump *clump, short value)
{
	prop->type = type;
	prop->object_index = object_index;
	prop->next_index = NONE;
	prop->priority = value;
	prop->state = g_ai_prop_types_table[type].awareness_sharing_mode == 0;
	prop->forced_priority_end_time = NONE;
	prop->first_node_index = NONE;
	s_slot_object_view volatile *object = object_get(object_index);
	object->ai_flags |= 2;
	unsigned long type_mask = 1 << object->type;
	if (type_mask & 3)
	{
		long actor_index = object->actor_index;
		prop->actor_index = actor_index;
		prop->team = object->team;
		prop->is_hostile = game_is_team_hostile(clump->team, prop->team);
		prop->was_friendly = !prop->is_hostile;
		prop->is_player = NONE != object->player_index;
		prop->is_swarm_member = false;
	}
	else if (type_mask & 0x1000)
	{
		switch (*(long *)((byte *)object + 0x134))
		{
		case 0:
		{
			byte *extra = (byte *)object + *(short *)((byte *)object + 0x13a);
			prop->actor_index = *(long *)(extra + 4);
			prop->team = *(short *)((byte *)object + 0x12e);
			prop->is_hostile = game_is_team_hostile(clump->team, prop->team);
			prop->was_friendly = !prop->is_hostile;
			prop->is_player = false;
			prop->is_swarm_member = *(long *)(extra + 8) != NONE;
			break;
		}
		case 1:
			prop->actor_index = NONE;
			prop->team = NONE;
			prop->is_hostile = false;
			prop->was_friendly = false;
			prop->is_player = false;
			prop->is_swarm_member = false;
			break;
		}
	}
	else
	{
		prop->actor_index = NONE;
		prop->team = NONE;
		prop->is_hostile = false;
		prop->was_friendly = false;
		prop->is_player = false;
		prop->is_swarm_member = false;
	}
	prop_state_initialize(&prop->observed);
	*(short *)&prop->current_area = NONE;
	*((short *)&prop->current_area + 1) = NONE;
	prop->last_attack_call_time = NONE;
	*(real *)&prop->damage_dealt = 0.0f;
	*(real *)&prop->damage_received = 0.0f;
	prop->is_body_claimed = false;
	prop->visited_area_count = false;
	prop->history_index = false;
	*(bool *)&prop->has_pending_allegiance_change = false;
	prop->was_enemy_seen = false;
	prop->was_search_start_announced = false;
	prop->was_group_search_announced = false;
	prop->was_search_result_announced = false;
	prop->was_attacker_reported = false;
}

// Copies what was observed and announced from one prop to another. The object, type, priority, team and
// links of the destination stay.
// @retail 0x26a7d0
void clump_prop_copy_observations(s_prop_copy_view *destination, s_prop_copy_view const *source)
{
	destination->state = source->state;
	destination->damage_dealt = source->damage_dealt;
	destination->damage_received = source->damage_received;
	destination->observed = source->observed;
	destination->history_index = source->history_index;
	destination->visited_area_count = source->visited_area_count;
	destination->current_area = source->current_area;
	destination->notice = source->notice;
	destination->was_enemy_seen = source->was_enemy_seen;
	destination->was_search_start_announced = source->was_search_start_announced;
	destination->was_group_search_announced = source->was_group_search_announced;
	destination->was_search_result_announced = source->was_search_result_announced;
	destination->was_attacker_reported = source->was_attacker_reported;
	destination->was_gaze_acknowledged = source->was_gaze_acknowledged;
	destination->is_body_claimed = source->is_body_claimed;
	destination->last_attack_call_time = source->last_attack_call_time;
}

// Creates a reference to the prop that belongs to no list yet. Returns NONE when the pool is full.
// @retail 0x26a8d0
long clump_create_prop_reference(long prop_index)
{
	s_prop_copy_view *prop = (s_prop_copy_view *)(g_props->data + (prop_index & 0xffff) * sizeof(s_prop_copy_view));
	long index = record_pool_allocate(g_prop_references);
	if (index != NONE)
	{
		s_prop_datum *node = prop_ref_get(index);
		node->notice_progress = 0.0f;
		node->sight_check_priority = 0;
		node->tracking_index = NONE;
		node->recent_event_type = NONE;
		node->object_index = *(long *)((byte *)prop + 8);
		node->type = prop->type;
		node->state = prop->state;
		node->prop_index = NONE;
		node->actor_index = NONE;
		node->distance = FLT_MAX;
		node->visual_detection_level = 0;
		node->next_index = NONE;
		*(long *)((byte *)node + 0x30) = NONE;
		*(long *)((byte *)node + 0x34) = NONE;
		*(long *)((byte *)node + 0x38) = NONE;
	}
	return index;
}

point3f *object_get_world_position(long object_index, point3f *position);

// Puts a prop reference at the head of the actor's list and notes the distance to the object.
// @retail 0x26aa40
void clump_link_actor_reference(long actor_index, long node_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *node = prop_ref_get(node_index);
	if (actor->first_prop_index != NONE)
		*(long *)((byte *)prop_ref_get(actor->first_prop_index) + 0x30) = node_index;
	node->next_index = actor->first_prop_index;
	actor->first_prop_index = node_index;
	node->actor_index = actor_index;
	point3f position;
	object_get_world_position(node->object_index, &position);
	vector3f delta;
	vector3d_from_points3d(&position, &actor->position, &delta);
	node->distance = (real)sqrt(delta.j * delta.j + (delta.i * delta.i + delta.k * delta.k));
}

struct s_clump_owner_object_view
{
	byte unknown00[0xaa];
	byte type;
	byte unknownab[0x134 - 0xab];
	long owner_kind;
	short unknown138;
	short owner_offset;
};

/* the actor that drives a creature, or NONE for any other object */
PRIVATE __forceinline long clump_object_actor_index(long object_index)
{
	s_clump_owner_object_view *object = (s_clump_owner_object_view *)((s_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	long result = NONE;
	if (object->type == 0xc)
	{
		byte *owner = object->owner_kind == 0 ? (byte *)object + object->owner_offset : NULL;
		if (owner)
			result = *(long *)(owner + 4);
	}
	return result;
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

// Finds the clump's prop for an object. For any creature of a swarm it finds the prop of the swarm.
// @retail 0x26b120
long clump_find_prop_including_swarm(long clump_index, long object_index)
{
	long result = NONE;
	long actor_index = clump_object_actor_index(object_index);
	s_iterator iterator;
	iterator.next = ((s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump)))->first_prop;
	s_ai_prop *prop;
	while ((prop = clump_next_prop(&iterator)) != NULL)
	{
		if (*(long *)((byte *)prop + 8) == object_index ||
			(prop->is_swarm && actor_index != NONE && actor_index == prop->actor_index))
		{
			result = iterator.index;
			break;
		}
	}
	return result;
}

// Notes that the clump has seen an enemy. available tells that the prop is hostile, first that it is the
// clump's first enemy, notify that it is worth announcing. Each prop counts once. A player or an immediate
// sighting is always announced; others only when the clump is not in combat and saw no new enemy in the
// last 5 seconds.
// @retail 0x26b7a0
void clump_record_enemy_sighting(long prop_index, long clump_index, bool immediate, bool *available, bool *first, bool *notify)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	s_ai_prop *prop = prop_get(prop_index);
	long time = g_game_time_globals->game_time;
	*available = prop->is_hostile;
	if (prop->is_hostile && !((s_prop_copy_view *)prop)->was_enemy_seen)
	{
		*first = !clump->has_seen_enemy;
		if (prop->is_player_controlled || immediate)
			*notify = true;
		else if (*(long *)((byte *)clump + 0x34) == NONE || (real)(time - *(long *)((byte *)clump + 0x34)) * g_game_time_globals->rate > 5.0f)
			*notify = clump->state < 3;
		else
			*notify = false;
		*(long *)((byte *)clump + 0x34) = time;
		clump->has_seen_enemy = true;
		((s_prop_copy_view *)prop)->was_enemy_seen = true;
	}
	else
	{
		*notify = false;
		*first = false;
	}
}

// Scores how well an actor fits into a clump: 1 within 2.5 units of the center, 0 beyond 6 units. In
// between the result is cut to a whole number before it is limited to 1, so any clump with members scores 1
// there too.
// @retail 0x268bb0
real clump_score_actor_fit(s_clump_activity_view const *clump, s_actor_view const *actor)
{
	vector3f delta;
	vector3d_from_points3d(&actor->position, &clump->center, &delta);
	real distance = (real)sqrt(delta.k * delta.k + (delta.j * delta.j + delta.i * delta.i));
	if (distance > 6.0)
		return 0.0f;
	if (distance < 2.5)
		return 1.0f;
	double value = (short)(clump->count * 10.0 / distance);
	if (value > 1.0)
		value = 1.0;
	return (real)value;
}

// Puts a prop at the head of the clump's list and gives each member a reference to it, as far as the pool
// has room.
// @retail 0x26a960
void clump_share_object_with_members(s_clump *clump, long prop_index)
{
	s_clump_prop *prop = (s_clump_prop *)(g_props->data + (prop_index & 0xffff) * sizeof(s_clump_prop));
	prop->next = clump->first_prop;
	clump->first_prop = prop_index;
	s_iterator iterator;
	iterator.next = clump->first_object;
	while (clump_next_actor(&iterator))
	{
		long node_index = clump_create_prop_reference(prop_index);
		if (node_index != NONE)
		{
			prop = (s_clump_prop *)(g_props->data + (prop_index & 0xffff) * sizeof(s_clump_prop));
			s_prop_datum *node = prop_ref_get(node_index);
			long previous = prop->first_node;
			if (previous != NONE)
				*(long *)((byte *)prop_ref_get(previous) + 0x38) = node_index;
			*(long *)((byte *)node + 0x34) = previous;
			prop->first_node = node_index;
			node->prop_index = prop_index;
			clump_link_actor_reference(iterator.index, node_index);
		}
	}
}

// Compares the casualties of all clumps on the clump's side with the number of their members. Returns 1
// when they are below a fifth, 2 from four fifths on, and 0 in between.
// @retail 0x26bc60
long clump_classify_side_losses(long clump_index)
{
	s_clump *clump = (s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump));
	__assume(clump != NULL);
	struct
	{
		real count;
		real value;
		s_clump_pool_iterator iterator;
		long team;
	} state;
	state.count = 0.0f;
	state.value = 0.0f;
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
			state.count += other->divisor;
			state.value += (short)other->casualty_count;
		}
	}
	if (state.count * 0.2f > state.value)
		return 1;
	if (state.count * 0.8f > state.value)
		return 0;
	return 2;
}

// Creates an empty, active clump at the center. When the pool is full, the clump whose last activity is the
// oldest is freed first.
// @retail 0x269040
long clump_create(point3f const *center, short team)
{
	long result = record_pool_allocate(g_clumps);
	if (result == NONE)
	{
		s_clump_datum_walk clumps;
		clump_datum_walk_new(&clumps);
		long oldest = NONE;
		long oldest_time = 0x7fffffff;
		s_clump_activity_view *clump;
		while ((clump = (s_clump_activity_view *)clump_datum_walk_next_calling(&clumps, g_ai_shared_state->active)) != NULL)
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
		s_clump_activity_view *clump = (s_clump_activity_view *)(g_clumps->data + (result & 0xffff) * sizeof(s_clump_activity_view));
		real_point3d_set(&clump->center, center->x, center->y, center->z);
		clump->team = team;
		clump->count = 0;
		clump->first_actor = NONE;
		clump->first_prop = NONE;
		clump->active = true;
		*(short *)((byte *)clump + 0x1e) = 0;
		clump->active_time = g_game_time_globals->game_time;
		clump->state = 0;
		clump->state_time = g_game_time_globals->game_time;
		*(bool *)((byte *)clump + 0x30) = false;
		*(long *)((byte *)clump + 0x34) = NONE;
		clump->last_player_contact_time = NONE;
		*(bool *)((byte *)clump + 0x3c) = false;
		*(real *)((byte *)clump + 0x2c) = 50.0f;
		clump->update_state = 1;
		*(short *)((byte *)clump + 0x3e) = 0;
		*(long *)((byte *)clump + 0x4c) = NONE;
	}
	return result;
}

#ifndef PIN
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
#endif

// Allocates a prop if its priority reaches the lowest that the clump keeps (update_state). When the pool is
// full, that limit is raised in one clump after another, which drops props there, until one is free. Clumps
// with a low limit give way first, then inactive ones (more so for up to 5 minutes), then those in a low
// state. The clump itself gives way only to a prop at least two above its limit.
// @retail 0x26a4f0
long clump_prop_allocate(s_clump_activity_view *clump, short priority)
{
	long result = NONE;
	if (priority >= clump->update_state)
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
				real best_score = 0.0f;
				selected = NONE;
				clump_datum_walk_new(&iterator);
				s_clump_activity_view *other;
				while ((other = (s_clump_activity_view *)clump_datum_walk_next(&iterator, g_ai_shared_state->active)) != NULL)
				{
					if (other->update_state >= 4 || (other == clump && priority <= other->update_state + 1))
						continue;
					real score = (real)(3 - other->update_state) * 5.0f + (!other->active
						? (PIN((real)(time - other->active_time) * g_game_time_globals->rate * 0.0033333334140479565f, 0.0f, 1.0f) * 10.100000381469727f + 8.0f)
						: (PIN((real)(3 - other->state) * 0.3333333432674408f, 0.0f, 1.0f) * 2.0f));
					if (score > best_score)
					{
						best_score = score;
						selected = iterator.clump_index;
					}
				}
				if (selected != NONE)
				{
					s_clump_activity_view *other = (s_clump_activity_view *)(g_clumps->data + (selected & 0xffff) * sizeof(s_clump_activity_view));
					other->update_state++;
					removed = clump_prune_low_priority_props(selected, other->update_state);
				}
			} while (selected != NONE && removed <= 0);
			if (removed > 0) result = record_pool_allocate(g_props);
		}
	}
	return result;
}

// Creates a prop from a candidate. It is not in the list of the clump yet.
// @retail 0x26a780
long clump_create_prop_from_candidate(s_clump_activity_view *clump, s_prop_candidate_view const *candidate)
{
	long result = clump_prop_allocate(clump, candidate->priority);
	if (result != NONE)
	{
		s_prop_copy_view *prop = (s_prop_copy_view *)(g_props->data + (result & 0xffff) * sizeof(s_prop_copy_view));
		clump_prop_initialize(prop, candidate->type, candidate->object_index, (s_clump *)clump, candidate->priority);
	}
	return result;
}

// Creates a copy of a prop, with its observations, for another clump. The source is copied first, since
// making room for the new prop may free it.
// @retail 0x26a860
long clump_prop_clone(s_clump_activity_view *clump, s_prop_copy_view const *source)
{
	s_prop_copy_view copy = *source;
	long result = clump_prop_allocate(clump, source->priority);
	if (result != NONE)
	{
		s_prop_copy_view *prop = (s_prop_copy_view *)(g_props->data + (result & 0xffff) * sizeof(s_prop_copy_view));
		clump_prop_initialize(prop, copy.type, copy.object_index, (s_clump *)clump, copy.priority);
		clump_prop_copy_observations(prop, &copy);
	}
	return result;
}

// Creates a prop for a given object, however far away it is.
// @retail 0x26a740
long clump_create_object_prop(long object_index, s_clump_activity_view *clump)
{
	s_prop_candidate_view candidate;
	g_object_masks_storage.stamp++;
	g_object_masks_storage.active = true;
	clump_score_prop_candidate(object_index, clump, NONE, &candidate, true);
	g_object_masks_storage.active = false;
	return clump_create_prop_from_candidate(clump, &candidate);
}

// Gives the destination clump copies of the props it lacks from the source clump. It also takes over the
// greater range (+0x2c), the later enemy sighting (+0x34) and the higher state. The objects the destination
// already knows are marked first, whole swarms included.
// @retail 0x269580
void clump_merge_knowledge(long destination_index, long source_index)
{
	s_clump_activity_view *destination = (s_clump_activity_view *)(g_clumps->data + (destination_index & 0xffff) * sizeof(s_clump_activity_view));
	s_clump_activity_view *source = (s_clump_activity_view *)(g_clumps->data + (source_index & 0xffff) * sizeof(s_clump_activity_view));
	g_object_masks_storage.stamp++;
	g_object_masks_storage.active = true;
	s_iterator iterator;
	iterator.next = ((s_clump_activity_view *)(g_clumps->data + (destination_index & 0xffff) * sizeof(s_clump_activity_view)))->first_prop;
	s_ai_prop *prop;
	while ((prop = clump_next_prop(&iterator)) != NULL)
	{
		long object_index = *(long *)((byte *)prop + 8);
		byte *object = (byte *)object_try_get(object_index, (dword)NONE);
		if (!object) continue;
		if (*(char *)(object + 0xaa) == 12 && *(long *)(object + 0x134) == 0)
		{
			byte *extra = object + *(short *)(object + 0x13a);
			if (extra && *(long *)(extra + 8) != NONE)
			{
				s_ai_object_iterator members;
				members.next_index = perception_get(*(long *)(extra + 8))->object_index;
				while (swarm_creature_iterator_next(&members) != NULL)
				{
					long member_slot = members.index & 0xffff;
					if (g_object_masks_storage.marks[member_slot] != g_object_masks_storage.stamp)
						g_object_masks_storage.marks[member_slot] = g_object_masks_storage.stamp;
				}
				continue;
			}
		}
		long object_slot = object_index & 0xffff;
		if (g_object_masks_storage.marks[object_slot] != g_object_masks_storage.stamp)
			g_object_masks_storage.marks[object_slot] = g_object_masks_storage.stamp;
	}
	long indices[50];
	short count = 0;
	iterator.next = ((s_clump_activity_view *)(g_clumps->data + (source_index & 0xffff) * sizeof(s_clump_activity_view)))->first_prop;
	while (clump_next_prop(&iterator)) indices[count++] = iterator.index;
	short remaining = count;
	if (remaining > 0)
	{
		long *cursor = indices;
		for (; remaining > 0; --remaining)
		{
			long index = *cursor;
			if (index != NONE && (index & 0xffff) < g_props->high_water_index)
			{
				s_prop_copy_view *copy = (s_prop_copy_view *)(g_props->data + g_props->size * (index & 0xffff));
				if (copy->salt && copy->salt == (index >> 16))
				{
					long object_index = copy->object_index;
					if (object_try_get(object_index, (dword)NONE))
					{
						long object_slot = object_index & 0xffff;
						if (g_object_masks_storage.marks[object_slot] != g_object_masks_storage.stamp)
						{
							g_object_masks_storage.marks[object_slot] = g_object_masks_storage.stamp;
							long added = clump_prop_clone(destination, copy);
							if (added != NONE) clump_share_object_with_members((s_clump *)destination, added);
						}
					}
				}
			}
			++cursor;
		}
	}
	g_object_masks_storage.active = false;
	if (*(real *)((byte *)source + 0x2c) > *(real *)((byte *)destination + 0x2c))
		*(real *)((byte *)destination + 0x2c) = *(real *)((byte *)source + 0x2c);
	*(byte *)((byte *)destination + 0x30) |= *(byte *)((byte *)source + 0x30);
	if (*(long *)((byte *)source + 0x34) > *(long *)((byte *)destination + 0x34))
		*(long *)((byte *)destination + 0x34) = *(long *)((byte *)source + 0x34);
	if (source->state > destination->state)
	{
		destination->state = source->state;
		destination->state_time = source->state_time;
	}
}

// Finds the actor's reference to an object. If the clump has no prop for the object, one is created and
// shared with all members; type is the priority it gets. Returns NONE if the actor has no clump or no prop
// is free.
// @retail 0x26ace0
long clump_ensure_actor_prop_reference(long object_index, long actor_index, short type)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;
	if (actor->clump_object_index != NONE)
	{
		s_clump_activity_view *clump = (s_clump_activity_view *)(g_clumps->data + (actor->clump_object_index & 0xffff) * sizeof(s_clump_activity_view));
		long prop_index = clump_find_prop_including_swarm(actor->clump_object_index, object_index);
		if (prop_index == NONE)
		{
			prop_index = clump_create_object_prop(object_index, clump);
			if (prop_index != NONE)
			{
				((s_prop_copy_view *)(g_props->data + (prop_index & 0xffff) * sizeof(s_prop_copy_view)))->priority = type;
				clump_share_object_with_members((s_clump *)clump, prop_index);
			}
			else
			{
				return NONE;
			}
		}
		s_iterator nodes;
		nodes.next = ((s_clump_prop *)(g_props->data + (prop_index & 0xffff) * sizeof(s_clump_prop)))->first_node;
		s_clump_node *node;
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

void clump_enroll_member(long clump_index, long actor_index);

// Puts every active actor into the clump of its team that fits it best, or into a new clump if none is
// near. The props of the clump that it leaves are copied to the one it joins.
// @retail 0x2689d0
void clump_assign_active_actors(void)
{
	s_actor_iterator actors;
	actor_iterator_initialize(&actors, true);
	s_actor_view *actor;
	while ((actor = (s_actor_view *)actor_iterator_advance(&actors)) != NULL)
	{
		s_clump_datum_walk groups;
		clump_datum_walk_new(&groups);
		bool active = g_ai_shared_state->active;
		long selected = NONE;
		real best = 0.0f;
		s_clump_activity_view *group;
		while ((group = (s_clump_activity_view *)clump_datum_walk_next(&groups, active)) != NULL)
		{
			if (group->team == actor->team)
			{
				real score = clump_score_actor_fit(group, actor);
				if (score > best)
				{
					best = score;
					selected = groups.clump_index;
				}
			}
		}
		if (selected != NONE)
		{
			if (selected != actor->clump_object_index)
			{
				if (actor->clump_object_index != NONE)
				{
					clump_merge_knowledge(selected, actor->clump_object_index);
					clump_detach_member(actor->clump_object_index, actors.actor_index);
				}
				clump_enroll_member(selected, actors.actor_index);
			}
		}
		else
		{
			long created = clump_create(&actor->position, actor->team);
			if (created != NONE)
			{
				if (actor->clump_object_index != NONE)
				{
					s_clump_activity_view *group = (s_clump_activity_view *)clump_get(created);
					group->center = actor->position;
					clump_merge_knowledge(created, actor->clump_object_index);
					clump_detach_member(actor->clump_object_index, actors.actor_index);
				}
				clump_enroll_member(created, actors.actor_index);
			}
		}
	}
}

// Adds an actor to the clump. Its references to objects that the clump knows are linked to the clump's
// props, its other references are freed, and it gets a reference to each prop it lacks. An actor that
// receives updates wakes the clump; one marked for cleanup marks the clump for clump_cull_marked_actors
// (+0x3c).
// @retail 0x269250
void clump_enroll_member(long clump_index, long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_clump_activity_view *clump = (s_clump_activity_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_activity_view));
	clump->count++;
	clump_prune_unnoticed_references(actor_index);
	actor->clump_object_index = clump_index;
	actor->next_index = clump->first_actor;
	clump->first_actor = actor_index;
	if (actor->receives_updates && !clump->active)
	{
		s_clump_activity_view *updated = (s_clump_activity_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump_activity_view));
		updated->active = true;
		updated->update_state = 1;
	}
	if (*(bool *)((byte *)actor + 0xc))
		*(bool *)((byte *)clump + 0x3c) = true;
	g_object_masks_storage.stamp++;
	g_object_masks_storage.active = true;
	s_iterator nodes;
	nodes.next = actor_get(actor_index)->first_prop_index;
	s_prop_node_view *node;
	while ((node = clump_member_prop_next(&nodes)) != NULL)
	{
		long object_slot = node->object_index & 0xffff;
		if (g_object_masks_storage.marks[object_slot] != g_object_masks_storage.stamp)
			g_object_masks_storage.marks[object_slot] = g_object_masks_storage.stamp;
		long prop_index = clump_find_prop_including_swarm(clump_index, node->object_index);
		if (prop_index != NONE)
		{
			s_clump_prop *prop = (s_clump_prop *)(g_props->data + (prop_index & 0xffff) * sizeof(s_clump_prop));
			s_clump_link_view *link = (s_clump_link_view *)prop_ref_get(nodes.index);
			long first = prop->first_node;
			if (first != NONE)
				((s_clump_link_view *)prop_ref_get(first))->previous = nodes.index;
			link->next = first;
			prop->first_node = nodes.index;
			link->prop_index = prop_index;
		}
		else
		{
			clump_unlink_actor_reference((s_clump_link_view *)node);
			if (node->view_index != NONE) record_pool_release(g_prop_trackings, node->view_index);
			record_pool_release(g_prop_references, nodes.index);
		}
	}
	s_clump_prop_walk props;
	props.iterator.next = ((s_clump *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_clump)))->first_prop;
	while ((props.prop = clump_next_prop(&props.iterator)) != NULL)
	{
		long slot = *(long *)((byte *)props.prop + 8) & 0xffff;
		if (g_object_masks_storage.marks[slot] != g_object_masks_storage.stamp)
		{
			g_object_masks_storage.marks[slot] = g_object_masks_storage.stamp;
			long index = clump_create_prop_reference(props.iterator.index);
			if (index != NONE)
			{
				s_clump_prop *current = (s_clump_prop *)(g_props->data + (props.iterator.index & 0xffff) * sizeof(s_clump_prop));
				s_clump_link_view *link = (s_clump_link_view *)prop_ref_get(index);
				long first = current->first_node;
				if (first != NONE)
					((s_clump_link_view *)prop_ref_get(first))->previous = index;
				link->next = first;
				current->first_node = index;
				link->prop_index = props.iterator.index;
				clump_link_actor_reference(actor_index, index);
			}
		}
	}
	g_object_masks_storage.active = false;
}

// Clears an object that is being deleted from the props. The prop of a swarm passes to another creature of
// that swarm; any other prop of the object is removed. Props and tracking records that name the object as a
// vehicle forget it.
// @retail 0x26ae30
void clump_on_object_deleted(long object_index)
{
	bool group_object = false;
	bool unit = false;
	long replacement = NONE;
	s_slot_object_view *object = object_get(object_index);
	short type = (char)object->type;
	if (type == 12)
	{
		if (*(long *)((byte *)object + 0x134) == 0)
		{
			byte *data = (byte *)object + *(short *)((byte *)object + 0x13a);
			if (data)
			{
				long perception = *(long *)(data + 8);
				group_object = true;
				if (perception != NONE)
				{
					s_ai_object_iterator members;
					members.next_index = perception_get(perception)->object_index;
					while (swarm_creature_iterator_next(&members) != NULL)
					{
						if (members.index != object_index)
						{
							replacement = members.index;
							break;
						}
					}
				}
			}
		}
	}
	else if ((1 << type) & 3)
		unit = true;
	s_clump_datum_walk groups;
	byte *group;
	clump_datum_walk_new(&groups);
	while ((group = clump_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
	{
		bool changed = false;
		s_iterator props;
		props.next = ((s_clump *)(g_clumps->data + (groups.clump_index & 0xffff) * sizeof(s_clump)))->first_prop;
		s_ai_prop *prop;
		while ((prop = clump_next_prop(&props)) != NULL)
		{
			if (*(long *)((byte *)prop + 8) == object_index)
			{
				changed = true;
				if (replacement != NONE)
					*(long *)((byte *)prop + 8) = replacement;
				else
				{
					clump_prop_release_tracked_object((s_clump *)group, props.index);
					prop = NULL;
				}
			}
			else if (prop->state.vehicle_index == object_index)
			{
				prop->state.vehicle_index = NONE;
				prop->state.drives_collision_hazard = false;
				prop->state.is_vehicle_gunner = false;
			}
			if (prop && group_object && prop->is_swarm)
			{
				s_iterator nodes;
				nodes.next = ((s_clump_prop *)(g_props->data + (props.index & 0xffff) * sizeof(s_clump_prop)))->first_node;
				s_clump_node *node;
				while ((node = clump_next_node(&nodes)) != NULL)
				{
					if (((s_prop_datum *)node)->object_index == object_index)
					{
						((s_prop_datum *)node)->object_index = replacement;
						changed = true;
					}
				}
			}
			if (changed && !unit) break;
		}
	}
	if (object->type == 1)
	{
		s_record_pool_iterator trackings;
		trackings.data = g_prop_trackings;
		trackings.index = NONE;
		byte *tracking;
		while ((tracking = data_iterator_next_inlined(&trackings)) != NULL)
		{
			if (*(long *)(tracking + 0x40) == object_index)
				*(long *)(tracking + 0x40) = NONE;
		}
	}
}

struct s_prop_motion_sample;
bool prop_state_update_from_object(s_actor_object_observation *state, long object_index, short value, s_prop_motion_sample *motion);

// Copies two flags of each unit into its prop: that the ai ignores it and, for hostile units, the target
// bonus. Also updates the observations of noticed props whose type has kind 0 (4 and up: vehicles and
// bodies).
// @retail 0x26a210
void clump_refresh_prop_states(long clump_index)
{
    s_iterator iterator;
    iterator.next = clump_get(clump_index)->first_prop;
    s_ai_prop *prop;
    while ((prop = clump_next_prop(&iterator)) != NULL)
    {
        long object_index = *(long *)((byte *)prop + 8);
        s_object *object = object_try_get(object_index, 3);
        if (object)
        {
            prop->is_ignored[0] = (bool)((*(dword *)((byte *)object + 0x134) >> 7) & 1);
            if (prop->is_hostile)
                *((bool *)prop + 0xbf) = (bool)((*(dword *)((byte *)object + 0x134) >> 8) & 1);
        }
        if (g_ai_prop_types_table[*(short *)((byte *)prop + 2)].kind == 0 && prop->awareness_state == 1)
            prop_state_update_from_object(&prop->state, object_index, NONE, NULL);
    }
}

int __cdecl clump_prop_compare_priority(void const *a, void const *b);
void bitset_or(dword const *a, dword const *b, dword *destination, long bit_count);
void *actor_get_character_situation_entry(long actor_index);

// Renews the props of the clump. Its range becomes 50 units, or more if the settings of a member say so.
// Then it scores the props it has, and all bipeds, vehicles, projectiles and creatures in clusters that can
// be seen from those of its members. The best 50 stay or become props; after the first 20 only those of
// priority 3 or above.
// @retail 0x269870
void clump_update_prop_list(long clump_index)
{
    s_clump_activity_view *clump = (s_clump_activity_view *)clump_get(clump_index);
    byte *structure = (byte *)g_loaded_level_section;
    short count = 0, cursor = 0, selected = 0;
    real distance = 50.0f;
    s_iterator actors;
    actors.next = clump->first_actor;
    while (clump_next_actor(&actors) != NULL)
    {
        byte *settings = (byte *)actor_get_character_situation_entry(actors.index);
        if (settings && *(real *)(settings + 4) > distance)
            distance = *(real *)(settings + 4);
    }
    *(real *)((byte *)clump + 0x2c) = distance;
    dword clusters[16];
    memset(clusters, 0, ((*(long *)(structure + 0x9c) + 31) >> 5) * 4);
    actors.next = clump_get(clump_index)->first_object;
    s_actor_view *actor;
    while ((actor = clump_next_actor(&actors)) != NULL)
    {
        short cluster = *(short *)((byte *)actor + 0x254);
        if (cluster >= 0 && cluster < *(long *)(structure + 0x9c))
        {
            bitset_or(clusters, *(dword **)(structure + 0x58) + ((*(long *)(structure + 0x9c) + 31) >> 5) * cluster,
                clusters, *(long *)(structure + 0x9c));
        }
        else
        {
            *(long *)((byte *)actor + 0x250) = NONE;
            *(short *)((byte *)actor + 0x254) = NONE;
            *(short *)((byte *)actor + 0x256) = g_scenario_loaded_structure;
        }
    }
    ++g_object_masks_storage.stamp;
    g_object_masks_storage.active = true;
    actors.next = clump_get(clump_index)->first_object;
    while ((actor = clump_next_actor(&actors)) != NULL)
    {
        if (*((bool *)actor + 7))
        {
            s_ai_object_iterator members;
            members.next_index = perception_get(*(long *)((byte *)actor + 0x1c))->object_index;
            while (swarm_creature_iterator_next(&members) != NULL)
            {
                long member_slot = members.index & 0xffff;
                if (g_object_masks_storage.marks[member_slot] != g_object_masks_storage.stamp)
                    g_object_masks_storage.marks[member_slot] = g_object_masks_storage.stamp;
            }
        }
        else
        {
            long object_slot = actor->unit_index & 0xffff;
            if (g_object_masks_storage.marks[object_slot] != g_object_masks_storage.stamp)
                g_object_masks_storage.marks[object_slot] = g_object_masks_storage.stamp;
        }
    }
    s_prop_candidate_view candidates[100];
    s_iterator props;
    props.next = clump_get(clump_index)->first_prop;
    s_ai_prop *prop;
    while ((prop = clump_next_prop(&props)) != NULL)
    {
        long object_index = prop->object_index;
        if (clump_score_prop_candidate(object_index, clump, props.index, &candidates[count], false) < clump->update_state)
            clump_prop_release_tracked_object((s_clump *)clump, props.index);
        else
            ++count;
    }
    s_object_table_cursor iterator;
    iterator.signature = 0x86868686;
    iterator.type_mask = 0x1023;
    iterator.flags = 0;
    iterator.index = 0;
    iterator.object_index = NONE;
    s_slot_object_view *object;
    while ((object = (s_slot_object_view *)object_advance_walk(&iterator)) != NULL)
    {
        short cluster = *(short *)((byte *)object + 0x2c);
#if GAME_BUILD
        /* An object in no cluster (-1) is always taken. On the console it reads the word in front of the
           table, which is the signature of the iterator with its top bit set; the PC version tests for it. */
        if (cluster == NONE || clusters[cluster >> 5] & (1 << (cluster & 31)))
#else
        if (clusters[cluster >> 5] & (1 << (cluster & 31)))
#endif
            clump_collect_prop_candidates(iterator.object_index, clump, candidates, &count);
    }
    g_object_masks_storage.active = false;
    qsort(candidates, count, sizeof(*candidates), clump_prop_compare_priority);
    s_prop_candidate_view *candidate = candidates;
    while (selected < 50 && cursor < count)
    {
        if (candidate->priority < 3 && selected >= 20)
            break;
        if (candidate->prop_index == NONE)
        {
            long index = clump_prop_allocate(clump, candidate->priority);
            if (index != NONE)
            {
                s_prop_copy_view *new_prop = (s_prop_copy_view *)prop_get(index);
                clump_prop_initialize(new_prop, candidate->type, candidate->object_index, (s_clump *)clump, candidate->priority);
                clump_share_object_with_members((s_clump *)clump, index);
                ++selected;
            }
        }
        else
        {
            s_prop_copy_view *existing = (s_prop_copy_view *)datum_get_inlined(g_props, candidate->prop_index);
            if (existing)
            {
                existing->priority = candidate->priority;
                /* When the type changes, sharing mode 0 of the new type makes the prop noticed at once,
                   mode 1 does so if a member has noticed it, and any other mode changes nothing. */
                if (existing->type != candidate->type)
                {
                    s_actor_object_observation *state = NULL;
                    short operation = g_ai_prop_types_table[candidate->type].awareness_sharing_mode;
                    if (operation != 0)
                    {
                        if (operation != 1)
                            goto type_ready;
                        s_iterator nodes;
                        nodes.next = ((s_clump_prop *)prop_get(candidate->prop_index))->first_node;
                        s_clump_node *node;
                        while ((node = clump_next_node(&nodes)) != NULL)
                        {
                            if (node->state >= 1)
                            {
                                if (*(long *)((byte *)node + 0x14) != NONE)
                                    state = prop_state_get_from_ref((s_prop_datum *)node);
                                break;
                            }
                        }
                        if (!node)
                            goto type_ready;
                    }
                    existing->state = 1;
                    if (state)
                        existing->observed = *state;
                    else
                        prop_state_update_from_object(&existing->observed, existing->object_index, NONE, NULL);
                type_ready:
                    existing->type = candidate->type;
                }
                ++selected;
            }
        }
        ++cursor;
        candidate = &candidates[cursor];
    }
    while (cursor < count)
    {
        long index = candidate->prop_index;
        if (index != NONE && datum_get_inlined(g_props, index))
            clump_prop_release_tracked_object((s_clump *)clump, index);
        ++cursor;
        candidate = &candidates[cursor];
    }
}

// Sorts candidates by falling priority; at the same priority, props the clump already has come before new
// ones.
// @retail 0x269da0
int __cdecl clump_prop_compare_priority(void const *first, void const *second)
{
    s_prop_candidate_view const *a = (s_prop_candidate_view const *)first;
    s_prop_candidate_view const *b = (s_prop_candidate_view const *)second;
    if (a->priority > b->priority)
        return -1;
    if (a->priority >= b->priority && a->prop_index != NONE && b->prop_index == NONE)
        return -1;
    return 1;
}
