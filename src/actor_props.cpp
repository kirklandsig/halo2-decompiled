// @flags /O2 /arch:SSE /Gr
/* ACTOR_PROPS.CPP: the ai's props: the "prop", "prop_ref"
   and "tracking" data arrays (include/props.h) */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "hud_messages.h"
#include "props.h"
#include "ai_clumps.h"
#include "ai_actor_traversal.h"
#include <string.h>
#include "squads.h"
#include "object_markers.h"
#include "object_queries.h"
#include "prop_tracking_samples.h"

s_prop_type_entry g_ai_prop_types_table[9] =
{
	{0, 0, -1, -1, -1, {0, 0, 0}},
	{1, 5, 2, 2, 2, {0, 0, 0}},
	{2, 2, 2, 1, 0, {0, 0, 0}},
	{3, 5, 2, 1, 0, {0, 0, 0}},
	{4, 1, 1, 0, 0, {0, 0, 0}},
	{5, 1, 1, 0, 0, {0, 0, 0}},
	{6, 1, 1, 0, 0, {0, 0, 0}},
	{7, 1, 1, 0, 0, {0, 0, 0}},
	{8, 1, 1, 0, 0, {0, 0, 0}},
};

/* the actor types: a name, then the type that leads this one */
struct s_actor_type_definition
{
	char const *name;
	short unknown4;
	short leader_type;
};

extern char const g_actor_type_brute_name[] = "brute";
s_actor_type_definition g_actor_type_brute = {g_actor_type_brute_name, 0, 17};
extern char const g_actor_type_flood_carrier_name[] = "flood carrier";
s_actor_type_definition g_ai_archetype_flood_carrier = {g_actor_type_flood_carrier_name, 0, NONE};
extern char const g_ai_crew_class_label[] = "crew";
s_actor_type_definition g_ai_archetype_crew = {g_ai_crew_class_label, 0, NONE};
extern char const g_ai_elite_class_label[] = "elite";
s_actor_type_definition g_ai_archetype_elite = {g_ai_elite_class_label, 0, NONE};
extern char const g_ai_engineer_class_label[] = "engineer";
s_actor_type_definition g_ai_archetype_engineer = {g_ai_engineer_class_label, 0, NONE};
extern char const g_ai_flood_class_label[] = "flood";
s_actor_type_definition g_ai_archetype_flood = {g_ai_flood_class_label, 0, NONE};
extern char const g_ai_grunt_class_label[] = "grunt";
s_actor_type_definition g_ai_archetype_grunt = {g_ai_grunt_class_label, 0, 0};
extern char const g_ai_hunter_class_label[] = "hunter";
s_actor_type_definition g_ai_archetype_hunter = {g_ai_hunter_class_label, 0, NONE};
extern char const g_actor_infection_label[] = "infection";
s_actor_type_definition g_ai_archetype_infection = {g_actor_infection_label, 1, NONE};
extern char const g_ai_jackal_class_label[] = "jackal";
s_actor_type_definition g_ai_archetype_jackal = {g_ai_jackal_class_label, 0, NONE};
extern char const g_ai_marine_class_label[] = "marine";
s_actor_type_definition g_ai_archetype_marine = {g_ai_marine_class_label, 0, NONE};
extern char const g_ai_mounted_weapon_class_label[] = "mounted_weapon";
s_actor_type_definition g_ai_archetype_mounted_weapon = {g_ai_mounted_weapon_class_label, 0, NONE};
extern char const g_actor_type_prophet_name[] = "prophet";
s_actor_type_definition g_actor_type_prophet = {g_actor_type_prophet_name, 0, NONE};
extern char const g_actor_type_bugger_name[] = "bugger";
s_actor_type_definition g_ai_archetype_bugger = {g_actor_type_bugger_name, 0, NONE};
extern char const g_ai_sentinel_class_label[] = "sentinel";
s_actor_type_definition g_ai_archetype_sentinel = {g_ai_sentinel_class_label, 0, NONE};
s_actor_type_definition g_actor_type_juggernaut = {"juggernaut", 0, NONE};

s_actor_type_definition *g_actor_types_table[] =
{
	&g_ai_archetype_elite, &g_ai_archetype_jackal, &g_ai_archetype_grunt, &g_ai_archetype_hunter, &g_ai_archetype_engineer, &g_ai_archetype_elite, &g_ai_archetype_marine, &g_ai_archetype_marine,
	&g_ai_archetype_crew, &g_ai_archetype_flood, &g_ai_archetype_infection, &g_ai_archetype_flood_carrier, &g_ai_archetype_sentinel, &g_ai_archetype_sentinel, &g_ai_archetype_grunt, &g_ai_archetype_mounted_weapon,
	&g_actor_type_brute, &g_actor_type_prophet, &g_ai_archetype_bugger, &g_actor_type_juggernaut
};

bool actor_behavior_queue_request(long index, short a, short b, long unknown, short c, short d, short e);
bool __stdcall actor_update_object_knowledge(long actor_index, long prop_ref_index, long a, long b, long c, long d);
bool ai_dialogue_request_actor_line(short type, long actor_index, s_ai_event_payload const *data, long target_index, long unknown);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);
void prop_tracking_release(long actor_index, long prop_ref_index);
void prop_search_reset(long prop_ref_index);
real vector3f_normalize_get_length(vector3f *v);
point3f *object_get_world_position(long object_index, point3f *result);

/* the clumps of g_clumps (0x50 bytes) as the props see them */
struct s_clump_prop_view
{
	byte unknown00[0x30];
	bool has_spotted_enemy;
	byte unknown31[0x50 - 0x31];
};

/* the view of a prop_ref's tracking, if it has one (prop_view_get_from_node inlined) */
inline s_prop_tracking_view *prop_ref_view(s_prop_datum *datum)
{
	s_prop_tracking_view *result = NULL;
	if (datum->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(datum->tracking_index);
		if (tracking)
		{
			result = &tracking->view;
		}
	}
	return result;
}

/* clears what a prop view remembers of its last update */
inline void prop_view_reset(s_prop_tracking_view *view)
{
	view->is_joint_search_complete = false;
	view->is_search_complete = false;
	view->has_search_failed = false;
	view->search_mode = 0;
	view->needs_search_restart = true;
	view->needs_joint_search_restart = true;
	view->is_last_position_checked = false;
	view->position_check_ticks = 0;
	view->last_position_detection = 0;
}

// Requests a line about an alliance change once the affected unit is close or has attacked the actor.
// @retail 0x25ac00
void prop_announce_allegiance_change(long prop_ref_index, long actor_index)
{
	if (actor_get(actor_index)->unit_index != NONE)
	{
		s_prop_datum *datum = prop_ref_get(prop_ref_index);
		s_ai_prop *prop = prop_get(datum->prop_index);

		if (!prop_state_get_from_ref(datum)->has_depleted_body && prop->has_been_friendly && prop->is_allegiance_announcement_pending)
		{
			s_prop_tracking_view *view = prop_view_get_from_node((s_prop_node *)datum);
			real range;

			if (prop->is_hostile)
			{
				range = 15.f;
			}
			else if (view && view->facing_category <= 2)
			{
				range = 10.f;
			}
			else
			{
				range = 3.f;
			}

			bool close = range > datum->distance;
			if ((prop->is_hostile && view && view->is_recent_attacker) || close)
			{
				ai_dialogue_request_actor_line(0xc2, actor_index, NULL, datum->object_index, NONE);
				prop->is_allegiance_announcement_pending = false;
			}
		}
	}
}

short actor_behavior_find_level(long owner_index, short type);
bool clump_can_announce_reacquisition(long clump_index, long actor_index, long prop_index);
bool __stdcall vocalization_request(short type, long unit_index, long target_index, long unknown, short unknown2, s_ai_event_payload const *data);
real normalize2d(point2f *v);
bool actor_request_animation(long actor_index, long animation, long const *target);

// Records a stronger surprise and may trigger retreat, a callout and a directional animation.
// @retail 0x25ace0
void actor_raise_surprise_level(short arg_2, long arg_0, long arg_1, vector3f const *arg_3)
{
	s_actor_view *local_0 = actor_get(arg_0);
	if (arg_2 > local_0->surprise_level)
	{
		local_0->surprise_level = arg_2;
		local_0->surprise_prop_index = arg_1;
		if (arg_2 >= 3)
		{
			actor_behavior_queue_request(arg_0, 0x43, 1, 3, 1, 0x38, 3);
			long local_1 = NONE;
			if (arg_1 != NONE)
			{
				local_1 = prop_ref_get(arg_1)->object_index;
			}
			long local_2 = actor_get(arg_0)->unit_index;
			if (local_2 != NONE)
			{
				vocalization_request(0x27, local_2, local_1, NONE, NONE, NULL);
			}
			if (arg_3 && local_0->unit_index != NONE && !unit_animation_blocks_new_action(local_0->unit_index))
			{
				point2f local_3 = *(point2f const *)arg_3;
				if (normalize2d(&local_3) != 0.f)
				{
					real local_4 = local_0->forward.i * local_3.x + local_0->forward.j * local_3.y;
					if (local_4 > 0.7071067690849304f)
					{
						actor_request_animation(arg_0, 0xe00002a, (long const *)&local_3);
					}
					else if (local_4 < -0.7071067690849304f)
					{
						local_3.x *= -1.f;
						local_3.y *= -1.f;
						actor_request_animation(arg_0, 0xd00002b, (long const *)&local_3);
					}
				}
			}
		}
	}
}

// Directs attention to the attacker and can trigger surprise from the tracked bearing or the damage direction.
// @retail 0x25b9f0
void actor_react_to_attacker(long arg_0, long arg_1, vector3f const *arg_2)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_prop_datum *local_1 = NULL;
	vector3f const *local_2 = NULL;
	vector3f local_3;
	s_prop_tracking_view *local_4 = NULL;
	if (arg_1 != NONE)
	{
		local_1 = prop_ref_get(arg_1);
		local_4 = prop_ref_view(local_1);
	}
	if (local_4)
	{
		local_2 = (vector3f *)&local_4->direction_to_object[1];
	}
	else if (arg_2)
	{
		real local_5 = length_sq3f(arg_2);
		if (local_5 > 0.25f)
		{
			real local_6 = -1.f / (real)sqrt(local_5);
			local_3.i = (real)(local_6 * arg_2->i);
			local_3.j = (real)(local_6 * arg_2->j);
			local_3.k = (real)(local_6 * arg_2->k);
			local_2 = &local_3;
		}
	}
	if ((!local_1 || prop_get(local_1->prop_index)->is_hostile) && local_0->activity_mode < 4)
	{
		actor_raise_surprise_level(5, arg_0, arg_1, local_2);
	}
	if (local_1 && prop_get(local_1->prop_index)->is_hostile)
	{
		actor_get(arg_0)->is_close_approach_enabled = false;
	}
	s_actor_prop_view *local_7 = (s_actor_prop_view *)local_0;
	if (arg_1 != NONE && local_7->override_priority <= 0)
	{
		local_7->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.f);
		local_7->override_direction_type = 1;
		local_7->override_target_index = arg_1;
		local_7->override_priority = 0;
	}
}

// Selects a callout when the current target returns to view after more than two seconds out of sight.
// @retail 0x25af70
void actor_announce_target_reacquired(long arg_0, long arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_prop_datum *local_1 = prop_ref_get(arg_1);
	s_prop_tracking_view *local_2 = prop_ref_view(local_1);
	if ((g_game_time_globals->game_time - local_2->contact_lost_time) * g_game_time_globals->rate > 2.f &&
		arg_1 == *(long *)((byte *)local_0 + 0x338))
	{
		if (actor_behavior_find_level(arg_0, 0x2b) != NONE)
		{
			if (local_2->facing_category <= 2)
			{
				ai_dialogue_request_actor_line(0x1a, arg_0, NULL, local_1->object_index, NONE);
			}
		}
		else if (actor_behavior_find_level(arg_0, 0x38) != NONE)
		{
			if (local_2->facing_category <= 2)
			{
				ai_dialogue_request_actor_line(0x1b, arg_0, NULL, local_1->object_index, NONE);
			}
		}
		else if (clump_can_announce_reacquisition(local_0->clump_object_index, arg_0, local_1->prop_index))
		{
			if (local_2->is_search_complete)
			{
				ai_dialogue_request_actor_line(0x19, arg_0, NULL, local_1->object_index, NONE);
			}
			else if (actor_behavior_find_level(arg_0, 0x1b) != NONE)
			{
				ai_dialogue_request_actor_line(0x18, arg_0, NULL, local_1->object_index, NONE);
			}
			else if (local_2->search_mode == 0)
			{
				ai_dialogue_request_actor_line(0x17, arg_0, NULL, local_1->object_index, NONE);
			}
			else
			{
				ai_dialogue_request_actor_line(0x19, arg_0, NULL, local_1->object_index, NONE);
			}
		}
	}
}

// Requests a look at the contacted prop for 1.5 seconds unless a higher priority override is active.
// @retail 0x25bba0
void actor_look_at_contact(long actor_index, long unknown)
{
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);

	if (actor->override_priority <= 0)
	{
		actor->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 1.5f);
		actor->override_direction_type = 1;
		actor->override_target_index = unknown;
		actor->override_priority = 0;
	}
}

// Requests a look at the event object for four seconds unless a higher priority override is active.
// @retail 0x25bc20
void actor_look_at_event_source(long actor_index, long unknown)
{
	if (actor_prop_view_get(actor_index)->override_priority <= 0)
	{
		actor_prop_view_get(actor_index)->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 4.f);
		actor_prop_view_get(actor_index)->override_direction_type = 6;
		actor_prop_view_get(actor_index)->override_target_index = unknown;
		actor_prop_view_get(actor_index)->override_priority = 0;
	}
}

// Updates what the actor knows about an exploding projectile and lifts the restriction on target searches.
// @retail 0x25bcb0
void actor_on_projectile_detonation(long actor_index, long prop_ref_index)
{
	actor_update_object_knowledge(actor_index, prop_ref_index, 2, NONE, NONE, NONE);
	actor_get(actor_index)->is_close_approach_enabled = false;
}

// Queues reactions to a nearby leader or peer dying and a separate response for any dead peer.
// @retail 0x25bf10
void actor_on_ally_death(long actor_index, long other_index, long prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_view *other = actor_get(other_index);
	bool friendly;

	if (prop_ref_index != NONE)
	{
		friendly = prop_get(prop_ref_get(prop_ref_index)->prop_index)->is_hostile;
	}
	else
	{
		friendly = game_is_team_hostile(actor->team, other->team);
	}

	if (friendly)
	{
		return;
	}

	vector3f delta;

	vector3d_from_points3d(&other->position, &actor->position, &delta);
	real local_0 = delta.k * delta.k;
	local_0 += delta.i * delta.i;
	local_0 += delta.j * delta.j;
	if (64.f > local_0)
	{
		if (!other)
		{
			return;
		}
		if (other->behavior_class == g_actor_types_table[actor->behavior_class]->leader_type)
		{
			actor_behavior_queue_request(actor_index, 0x3e, 1, 3, 1, 0x2f, 3);
		}
		else if (other->behavior_class == actor->behavior_class)
		{
			actor_behavior_queue_request(actor_index, 0x3f, 1, 3, 1, 0x2f, 3);
		}
	}

	if (other && other->behavior_class == actor->behavior_class)
	{
		actor_behavior_queue_request(actor_index, 0x18, 1, 3, 1, NONE, 0);
	}
}

// Creates the pools for shared props, individual actor references and tracking records.
// @retail 0x25c170
void prop_pools_initialize(void)
{
	g_props = data_new_inlined("prop", 0x100, sizeof(s_ai_prop), 0, g_game_state_allocator);
	g_prop_references = data_new_inlined("prop_ref", 0x400, sizeof(s_prop_datum), 0, g_game_state_allocator);
	g_prop_trackings = data_new_inlined("tracking", 0x64, sizeof(s_prop_tracking), 0, g_game_state_allocator);
}

// @retail 0x25c3e0
void prop_state_initialize(s_actor_object_observation *state)
{
	state->excluded_object_index = NONE;
	state->drives_collision_hazard = false;
	state->has_combat_behavior = false;
	state->has_depleted_body = false;
	state->is_flying = false;
	state->is_engaged_in_combat = false;
	state->has_just_died = false;
	state->sample_ticks = NONE;
	state->is_below_combat_stance = true;
	state->has_fired_recently = false;
	state->is_submerged = false;
	state->is_vehicle_gunner = false;
	state->vehicle_index = NONE;
	state->has_target_priority_bonus = false;
	state->path_point = *g_real_math_origin3d;
	state->output_index = NONE;
	state->sector_index = NONE;
	state->is_path_location_valid = false;
}

// @retail 0x25c440
void prop_view_initialize(s_prop_tracking_view *view)
{
	view->last_seen_time = NONE;
	view->first_seen_time = NONE;
	view->unreachable_time = NONE;
	view->last_position_detection = 0;
	view->visibility = 4;
	view->last_position_visibility = 4;
	view->enemy_attention = 0.f;
	view->weighted_damage_taken = 0.f;
	view->unknown5c = 0.f;
	view->strength_advantage = 0.f;
	view->has_remembered_position = false;
	view->search_direction = *g_real_math_zero_vector3d;
	view->contact_lost_time = NONE;
	view->is_approaching = false;
	view->approach_ticks = 0;
	prop_view_reset(view);
}

// Resets the tracking view and clears shared search callouts for a new remembered position.
// @retail 0x25c4e0
void prop_search_reset(long prop_ref_index)
{
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	s_prop_tracking_view *view = prop_ref_view(datum);

	if (view)
	{
		prop_view_reset(view);
	}

	s_ai_prop *prop = prop_get(datum->prop_index);
	prop->was_search_start_announced = false;
	prop->was_report_announced = false;
	prop->was_search_outcome_announced = false;
}

// Frees a tracking record, clears its actor slot and adjusts the perception state for the prop type.
// @retail 0x25c780
void prop_tracking_release(long actor_index, long prop_ref_index)
{
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	record_pool_release(g_prop_trackings, datum->tracking_index);
	datum->tracking_index = NONE;

	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	for (short i = 0; i < 8; i++)
	{
		if (actor->tracked_prop_indices[i] == prop_ref_index)
		{
			actor->tracked_prop_indices[i] = NONE;
			break;
		}
	}

	if (g_ai_prop_types_table[datum->type].tracking_mode == 2)
	{
		datum->state = 0;
	}
	else if (datum->state >= 3 || datum->state == 2)
	{
		datum->state = 1;
	}
}

// Releases any tracking record and clears both the perception state and accumulated notice level.
// @retail 0x25c820
void actor_forget_prop(long prop_ref_index, long actor_index)
{
	s_prop_datum *datum = prop_ref_get(prop_ref_index);

	if (datum->tracking_index != NONE)
	{
		prop_tracking_release(actor_index, prop_ref_index);
	}
	datum->state = 0;
	datum->notice_progress = 0.f;
}

// Returns a detection priority of three for a level three event and zero for other events.
// @retail 0x25cca0
short prop_ref_get_event_priority(long prop_ref_index)
{
	short result = 0;
	if (prop_ref_get(prop_ref_index)->recent_event_type == 3)
	{
		result = 3;
	}
	return result;
}

#pragma inline_depth(0)
// Marks the search complete and requests a callout for the outcome if the clump permits it.
// @retail 0x25d420
void prop_search_finish(long prop_ref_index, short type, long actor_index)
{
	long const *local_0 = &actor_index;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (*local_0 & 0xffff) * sizeof(s_actor_view));

	if (prop_ref_index != NONE)
	{
		s_prop_datum *datum = (s_prop_datum *)(g_prop_references->data + (prop_ref_index & 0xffff) * sizeof(s_prop_datum));
		s_prop_tracking_view *view = prop_view_get_by_index(prop_ref_index);

		if (view)
		{
			view->is_search_complete = true;
			if (type == 3)
			{
				view->has_search_failed = true;
			}

			if (clump_can_announce_search(datum->prop_index, actor_index, actor->clump_object_index))
			{
				bool started;

				switch (type)
				{
				case 1:
					started = ai_dialogue_request_actor_line(0x33, actor_index, NULL, datum->object_index, NONE);
					break;
				case 2:
					started = ai_dialogue_request_actor_line(0x32, actor_index, NULL, datum->object_index, NONE);
					break;
				case 3:
					started = ai_dialogue_request_actor_line(0x35, actor_index, NULL, datum->object_index, NONE) ||
						ai_dialogue_request_actor_line(0x3b, actor_index, NULL, datum->object_index, NONE);
					break;
				default:
					return;
				}

				if (started)
				{
					((s_ai_prop *)(g_props->data + (datum->prop_index & 0xffff) * sizeof(s_ai_prop)))->was_search_outcome_announced = true;
				}
			}
		}
	}
}

#pragma inline_depth(255)

static __forceinline s_prop_datum *actor_prop_iterator_advance(s_iterator *iterator)
{
	s_prop_datum *datum = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		datum = prop_ref_get(index);
		iterator->index = index;
		iterator->next = datum->next_index;
	}
	return datum;
}

// Marks the search complete for each remembered prop with a tracking view.
// @retail 0x25d510
void actor_end_prop_searches(long actor_index)
{
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_index;
	s_prop_datum *datum;

	while ((datum = actor_prop_iterator_advance(&iterator)) != NULL)
	{
		if (datum->state >= 3)
		{
			s_prop_tracking_view *view = prop_ref_view(datum);
			if (view)
			{
				view->is_search_complete = true;
			}
		}
	}
}

// Forgets all props the actor remembers without disturbing those it still perceives.
// @retail 0x25d580
void actor_forget_remembered_props(long actor_index)
{
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_index;
	s_prop_datum *datum;

	while ((datum = actor_prop_iterator_advance(&iterator)) != NULL)
	{
		if (datum->state >= 3)
		{
			actor_forget_prop(iterator.index, actor_index);
		}
	}
}

// Returns the perceived state for a prop reference index.
// @retail 0x25d670
s_actor_object_observation *prop_state_get_by_index(long prop_ref_index)
{
	return prop_state_get_from_ref(prop_ref_get(prop_ref_index));
}

// Returns the private tracking state when the prop type uses one and the shared state otherwise.
// @retail 0x25d690
s_actor_object_observation *prop_state_get_from_ref(s_prop_datum *datum)
{
	if (g_ai_prop_types_table[datum->type].kind == 1)
	{
		return &prop_get(datum->prop_index)->state;
	}
	if (datum->tracking_index != NONE)
	{
		return &tracking_get(datum->tracking_index)->state;
	}
	return &prop_get(datum->prop_index)->state;
}

// Returns the tracking view for a prop reference index or null when there is no tracking record.
// @retail 0x25d700
s_prop_tracking_view *prop_view_get_by_index(long index)
{
	long tmp0 = index & 0xffff;
	s_prop_tracking_view *result = NULL;
	s_prop_datum *datum = (s_prop_datum *)(g_prop_references->data + tmp0 * sizeof(s_prop_datum));
	if (datum->tracking_index != NONE)
	{
		byte *base = g_prop_trackings->data + (datum->tracking_index & 0xffff) * sizeof(s_prop_tracking);
		if (base)
		{
			result = (s_prop_tracking_view *)(base + 0x70);
		}
	}
	return result;
}

// Returns the tracking view linked from a prop node or null when the node is untracked.
// @retail 0x25d740
s_prop_tracking_view *prop_view_get_from_node(s_prop_node *node)
{
	s_prop_tracking_view *result = NULL;
	if (node->tracking_index != NONE)
	{
		byte *base = g_prop_trackings->data + (node->tracking_index & 0xffff) * sizeof(s_prop_tracking);
		if (base)
		{
			result = (s_prop_tracking_view *)(base + 0x70);
		}
	}
	return result;
}

// Checks whether a tracked prop is remembered and its last known position remains unchecked.
// @retail 0x25d970
bool prop_has_unchecked_position(s_prop_datum *datum)
{
	if (datum->state >= 3)
	{
		s_prop_tracking_view *view = prop_ref_view(datum);
		if (view)
		{
			return !view->is_last_position_checked;
		}
	}
	return false;
}

__declspec(noinline) bool prop_is_marked_unreachable(long prop_index);

// Checks whether the tracking view still records a failed attempt to reach the target.
// @retail 0x25d9b0
bool prop_is_marked_unreachable(long prop_index)
{
	bool result = false;
	s_prop_tracking_view *view = prop_view_get_by_index(prop_index);

	if (view)
	{
		result = view->unreachable_time != NONE;
	}
	return result;
}

// Checks whether the actor has already examined the remembered position of a lost prop.
// @retail 0x25da00
bool prop_is_last_position_checked(s_prop_node_view *node)
{
	s_prop_datum *datum = (s_prop_datum *)node;

	if (datum->state >= 3)
	{
		s_prop_tracking_view *view = prop_ref_view(datum);
		if (view)
		{
			return view->is_last_position_checked;
		}
	}
	return false;
}

PRIVATE __forceinline s_ai_prop *prop_get_by_index(long arg_0)
{
	return (s_ai_prop *)(g_props->data + (arg_0 & 0xffff) * sizeof(s_ai_prop));
}

// Tests whether tracking, vehicle role or friendly player status allows the actor to remember a lost prop.
// @retail 0x25da40
bool prop_ref_can_be_remembered(s_prop_datum *datum)
{
	s_ai_prop *prop = prop_get_by_index(datum->prop_index);
	long local_1 = datum->tracking_index;
	bool local_0;

	if (local_1 != NONE)
	{
		local_0 = true;
		if (prop->actor_index != NONE)
		{
			s_actor_view *actor = actor_get(prop->actor_index);
			if (actor->behavior_class == 15 || (actor->is_passenger && !actor->is_gunner))
			{
				local_0 = false;
			}
		}
	}
	else
	{
		local_0 = prop->is_player_controlled && !prop->is_hostile;
	}
	return local_0;
}

// Forgets every prop with a tracking record for this actor and returns the number released.
// @retail 0x25dac0
short actor_forget_tracked_props(long actor_index)
{
	short count = 0;
	s_iterator iterator;
	iterator.next = actor_get(actor_index)->first_prop_index;
	s_prop_datum *datum;

	while ((datum = actor_prop_iterator_advance(&iterator)) != NULL)
	{
		if (datum->tracking_index != NONE)
		{
			actor_forget_prop(iterator.index, actor_index);
			count++;
		}
	}
	return count;
}

/* the actor as the props' cleanup sees it */
struct s_actor_prop_cleanup_view
{
	byte unknown00[9];
	bool active;
	byte unknown0a[0x10 - 0xa];
	long deactivation_time;
	byte unknown14[0x3e - 0x14];
	short bsp_index;
};

/* forgets the props of inactive actors, in up to three passes until five are
   forgotten: those away for 15 seconds outside g_scenario_loaded_structure, then those away 15
   seconds or outside it, then all; true if any was forgotten */
// @retail 0x25db60
bool prop_tracking_reclaim_inactive()
{
	long game_time = g_game_time_globals->game_time;
	short count = 0;

	if (g_ai_shared_state->next_prop_reclaim_time < game_time)
	{
		s_actor_iterator iterator;
		s_actor_prop_cleanup_view *actor;

		actor_iterator_initialize(&iterator, false);
		while ((actor = (s_actor_prop_cleanup_view *)actor_iterator_advance(&iterator)) != NULL)
		{
			if (!actor->active && actor->bsp_index != g_scenario_loaded_structure &&
				game_time - actor->deactivation_time > real_to_long(g_game_time_globals->ticks_per_second * 15.0f))
			{
				count += actor_forget_tracked_props(iterator.actor_index);
			}
		}
		if (count < 5)
		{
			actor_iterator_initialize(&iterator, false);
			while ((actor = (s_actor_prop_cleanup_view *)actor_iterator_advance(&iterator)) != NULL)
			{
				if (!actor->active && (actor->bsp_index != g_scenario_loaded_structure ||
					game_time - actor->deactivation_time > real_to_long(g_game_time_globals->ticks_per_second * 15.0f)))
				{
					count += actor_forget_tracked_props(iterator.actor_index);
				}
			}
			if (count < 5)
			{
				actor_iterator_initialize(&iterator, false);
				while ((actor = (s_actor_prop_cleanup_view *)actor_iterator_advance(&iterator)) != NULL)
				{
					if (!actor->active)
					{
						count += actor_forget_tracked_props(iterator.actor_index);
					}
				}
			}
		}
	}
	return count > 0;
}

/* starts tracking the prop: takes a free slot of the actor's eight, or the
   one of its lowest priority below this one (the oldest of equal ones);
   returns the tracking, or NONE */
// @retail 0x25c570
long prop_tracking_allocate(long actor_index, long prop_ref_index, short priority)
{
	long tracking_index = NONE;
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	short slot_index = NONE;
	long best_time = NONE;
	short best_priority = NONE;
	short i;

	for (i = 0; i < 8; i++)
	{
		long *tracked = &actor->tracked_prop_indices[i];

		if (*tracked == NONE)
		{
			slot_index = i;
			break;
		}

		s_prop_datum *datum = (s_prop_datum *)datum_get_inlined(g_prop_references, *tracked);

		if (!datum)
		{
			*tracked = NONE;
			slot_index = i;
			break;
		}

		short datum_priority = datum->tracking_priority;

		if (datum_priority < priority &&
			(slot_index == NONE || datum_priority < best_priority ||
			(datum_priority == best_priority && prop_state_get_from_ref(datum)->sample_ticks < best_time)))
		{
			slot_index = i;
			best_priority = datum_priority;
			best_time = prop_state_get_from_ref(datum)->sample_ticks;
		}
	}
	if (slot_index != NONE)
	{
		long *tracked = &actor->tracked_prop_indices[slot_index];
		long old_index = *tracked;

		if (old_index != NONE)
		{
			actor_forget_prop(old_index, prop_ref_get(old_index)->actor_index);
		}
		tracking_index = record_pool_allocate(g_prop_trackings);
		if (tracking_index == NONE && prop_tracking_reclaim_inactive())
		{
			tracking_index = record_pool_allocate(g_prop_trackings);
		}
		if (tracking_index != NONE)
		{
			prop_ref_get(prop_ref_index)->tracking_index = tracking_index;
			*tracked = prop_ref_index;

			s_prop_tracking *tracking = tracking_get(tracking_index);

			prop_state_initialize(&tracking->state);
			prop_view_initialize(&tracking->view);
		}
		else
		{
			*tracked = NONE;
		}
	}
	return tracking_index;
}

// Requests different lines for a new or familiar sound source before the clump has spotted an enemy.
// @retail 0x25b620
void actor_announce_heard_prop(long prop_ref_index, long actor_index, bool unknown)
{
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_object_index != NONE && !((s_clump_prop_view *)element_502420_get(actor->clump_object_index))->has_spotted_enemy)
	{
		if (unknown)
		{
			ai_dialogue_request_actor_line(0xd, actor_index, NULL, datum->object_index, NONE);
		}
		else
		{
			ai_dialogue_request_actor_line(0xf, actor_index, NULL, datum->object_index, NONE);
		}
	}
}

// Marks a prop as remembered and starts a memory timer with its last known position, direction and time.
// @retail 0x25c860
void actor_remember_prop(long prop_ref_index)
{
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	s_actor_object_observation *state = prop_state_get_from_ref(datum);
	s_prop_tracking_view *view = prop_ref_view(datum);
	bool tracked = datum->state >= 3;

	datum->state = 3;
	if (view && !tracked)
	{
		point3f const *local_0 = &state->position;

		view->position_check_ticks = 0;
		view->has_remembered_position = true;
		view->remembered_position = *local_0;
		view->last_position_detection = datum->visual_detection_level;
		view->last_position_visibility = view->visibility;
		prop_search_reset(prop_ref_index);

		view->memory_remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 30.f);
		view->contact_lost_time = g_game_time_globals->game_time;
		view->is_approaching = false;
		view->approach_ticks = 0;

		if (view->last_seen_time >= 0)
		{
			point3f origin;

			object_get_world_position(datum->object_index, &origin);
			vector3d_from_points3d(local_0, &origin, &view->search_direction);
			vector3f_normalize_get_length(&view->search_direction);
		}
		else
		{
			view->search_direction = *g_real_math_zero_vector3d;
		}
	}
}

// Checks whether this reference needs perception tests given the shared state, prop type and player status.
// @retail 0x25d610
bool prop_ref_can_test_perception(s_prop_datum *datum)
{
	bool result = false;
	s_prop_type_entry *entry = &g_ai_prop_types_table[datum->type];
	s_ai_prop *prop = prop_get_by_index(datum->prop_index);
	short type = prop->awareness_state;

	if (type != 1 || (entry->kind && (type != prop->awareness_state || entry->tracking_mode >= 2 || prop->is_player_controlled)))
	{
		result = true;
	}
	return result;
}

long actor_get_for_object(long object_index);
long clump_ensure_actor_prop_reference(long object_index, long actor_index, short type);
struct s_node_view;
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
s_node_view *actor_advance_contact_walk(s_iterator *iterator);

/* the actor's prop_ref of an object: the object itself, or the actor that
   controls it */
// @retail 0x25d770
long actor_find_known_prop(long actor_index, long object_index)
{
	long object_actor_index = actor_get_for_object(object_index);
	s_iterator iterator;
	s_prop_datum *datum;

	actor_prop_iterator_begin(actor_index, &iterator);
	while ((datum = (s_prop_datum *)actor_advance_contact_walk(&iterator)) != NULL)
	{
		s_ai_prop *prop = prop_get(datum->prop_index);

		if (datum->state >= 1)
		{
			if (datum->object_index == object_index)
			{
				return iterator.index;
			}
			if (prop->is_swarm && prop->actor_index != NONE && prop->actor_index == object_actor_index)
			{
				return iterator.index;
			}
		}
	}
	return NONE;
}

/* the same lookup over all of the actor's prop_refs, creating the prop_ref
   if asked */
// @retail 0x25d810
long actor_resolve_object_prop(long object_index, long actor_index, bool create)
{
	long result = NONE;

	if (object_index != NONE)
	{
		s_actor_prop_view *actor = actor_prop_view_get(actor_index);
		long object_actor_index = actor_get_for_object(object_index);

		if (object_actor_index != actor_index)
		{
			s_iterator iterator;
			s_prop_datum *datum;

			actor_prop_iterator_begin(actor_index, &iterator);
			while ((datum = (s_prop_datum *)actor_advance_contact_walk(&iterator)) != NULL)
			{
				s_ai_prop *prop = prop_get(datum->prop_index);

				if (datum->object_index == object_index ||
					prop->is_swarm && prop->actor_index != NONE && prop->actor_index == object_actor_index)
				{
					result = iterator.index;
					break;
				}
			}
			if (result == NONE && create && actor->can_update_perception && actor->clump_index != NONE)
			{
				result = clump_ensure_actor_prop_reference(object_index, actor_index, 3);
				if (result != NONE)
				{
					prop_get(prop_ref_get(result)->prop_index)->priority_override_end_time = g_game_time_globals->game_time + g_game_time_globals->ticks_per_second * 60;
				}
			}
		}
	}
	return result;
}

bool __stdcall actor_notice_prop(long actor_index, long prop_ref_index, short unknown);
long prop_tracking_allocate(long actor_index, long prop_ref_index, short priority);

// Notices an unknown prop or allocates tracking for a known one and returns the tracking index.
// @retail 0x25c3a0
long prop_tracking_ensure(long actor_index, long prop_ref_index, short unknown)
{
	s_prop_datum *datum = prop_ref_get(prop_ref_index);

	if (datum->state < 1)
	{
		actor_notice_prop(actor_index, prop_ref_index, unknown);
		return datum->tracking_index;
	}
	return prop_tracking_allocate(actor_index, prop_ref_index, unknown);
}

/* the unit as actor_yield_vehicle_seat reads it: the object it sits in and its seat */
struct s_seated_unit_view
{
	byte unknown000[0x14];
	long parent_index;
	byte unknown018[0x1fc - 0x18];
	short seat_index;
};

bool __stdcall vocalization_request(short type, long unit_index, long target_index, long unknown, short unknown2, s_ai_event_payload const *data);
s_ai_player *ai_player_get(long player_index);

/* the actor leaves the vehicle it rides in, and its player remembers the
   seat */
// @retail 0x25c050
void actor_yield_vehicle_seat(long player_index, long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long target_index = actor->vehicle_index;

	if (target_index != NONE)
	{
		s_seated_unit_view *unit = (s_seated_unit_view *)object_get(actor->unit_index);
		long parent_index = unit->parent_index;
		long seat_index = unit->seat_index;
		s_unit_request request;

		if (actor->is_driver)
		{
			if (actor_get(actor_index)->unit_index != NONE)
			{
				vocalization_request(0x6a, actor_get(actor_index)->unit_index, target_index, NONE, NONE, NULL);
			}
		}
		else
		{
			if (actor->is_gunner)
				ai_dialogue_request_actor_line(0x6b, actor_index, NULL, target_index, NONE);
			else
				ai_dialogue_request_actor_line(0x6c, actor_index, NULL, target_index, NONE);
		}
		memset(&request, 0, sizeof(request));
		request.type = 0x1d;
		if (unit_request_dispatch(actor->unit_index, &request))
		{
			actor->seat_reentry_delay_ticks = g_game_time_globals->ticks_per_second * 15;
			if (player_index != NONE)
			{
				s_ai_player *player = ai_player_get(player_index);

				if (player)
				{
					player->unit_index = parent_index;
					player->reserved_seat_index = (short)seat_index;
					player->seat_reservation_ticks = g_game_time_globals->ticks_per_second * 5;
				}
			}
		}
	}
}

/* the actor fields of its current prop's reaction */
struct s_actor_prop_reaction_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x54 - 0x1c];
	long character_index;
	byte unknown058[0x358 - 0x58];
	short hazard_type;
	short hazard_allegiance;
	bool can_dive;
	byte unknown35d;
	bool is_hazard_attached;
	byte unknown35f[0x368 - 0x35f];
	long prop_ref_index;
	byte unknown36c[0x888 - 0x36c];
};

/* the character's chance at +0xc */
struct s_character_prop_view
{
	byte unknown00[0xc];
	real chance;
};

long character_movement_settings_get(long index);
real random_draw_fraction(dword *seed);

struct s_object;
s_object *object_try_get(long arg_0, dword arg_1);
struct s_perception_origin_view;
struct s_object_motion_view;
short actor_rate_audibility(long actor_index, s_perception_origin_view const *origin, point3f const *point,
	s_location const *location, short type, short mode);
short actor_rate_visual_detection(point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture, short mode, bool use_facing, bool *out_of_range);
void prop_sample_object_motion(long object_index, s_object_motion_view *result);

// Rates how well the actor hears a unit or its vehicle, accounting for squad settings and recent events.
// @retail 0x25cb60
short prop_rate_audibility(long arg_0, long arg_1, short arg_2, void *arg_3, void *arg_4, s_location const *arg_5, short arg_6)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_squad_datum *local_1 = local_0->squad_index != NONE ? squad_get(local_0->squad_index) : NULL;
	short result = 0;
	if (local_1 && local_1->is_deaf)
	{
		result = 0;
	}
	else if (arg_2 == 1 || arg_2 == 2)
	{
		result = 3;
	}
	else
	{
		long local_2 = arg_1;
		s_slot_object_view *local_3 = (s_slot_object_view *)object_try_get(arg_1, 3);
		if (local_3)
		{
			if (local_3->actor_index != NONE && actor_get(local_3->actor_index)->behavior_class == 15)
				local_2 = NONE;
			else if (local_3->parent_index != NONE && object_get(local_3->parent_index)->type == 1)
				local_2 = local_3->parent_index;
		}
		local_3 = (s_slot_object_view *)object_try_get(local_2, 3);
		if (local_3)
		{
			byte *local_4 = g_tag_instances[local_3->tag_index & 0xffff].bytes;
			short local_5 = g_current_game_options->state == 1 && g_campaign_modifiers_active[14] ? 2 : *(short *)(local_4 + 0xc2);
			result = actor_rate_audibility(arg_0, (s_perception_origin_view const *)arg_3, (point3f const *)arg_4, arg_5, local_5, arg_6);
		}
	}
	return result;
}

// Rates visual detection of the prop using the target state, sight line, distance and actor facing.
// @retail 0x25c9d0
short prop_rate_visibility(long arg_0, long arg_1, bool arg_2, short arg_3, void *arg_4, byte *arg_5, long arg_6)
{
	short result;
	s_squad_datum *local_1 = actor_get(arg_0)->squad_index != NONE ? squad_get(actor_get(arg_0)->squad_index) : NULL;
	s_prop_datum *local_2 = prop_ref_get(arg_1);
	byte *local_3 = (byte *)object_try_get(local_2->object_index, 3);
	bool local_4 = local_2->type == 1;
	bool local_5 = (local_1 && local_1->is_blind) || actor_get(arg_0)->activity_mode == 1 || actor_get(arg_0)->is_perception_suppressed;
	if (local_3 && (arg_2 ? *(real *)(local_3 + 0x2b0) > 0.05f : *(real *)(local_3 + 0x2b0) > 0.8f))
	{
		if (local_4)
			local_5 = true;
		else
			local_5 |= arg_2 && local_2->distance > 4.f;
	}
	if (local_5)
		result = 0;
	else
	{
		bool local_6 = true;
		if (actor_get(arg_0)->steering_mode == 4 || actor_get(arg_0)->behavior_class == 15 ||
			(!local_4 && local_2->type != 3) ||
			(local_2->state >= 1 && local_2->state <= 2) || actor_get(arg_0)->is_close_approach_enabled)
			local_6 = false;
		volatile long local_7;
		if (actor_get(arg_0)->alert_state >= 3)
			local_7 = 2;
		else
			local_7 = actor_get(arg_0)->activity_mode >= 4;
		result = actor_rate_visual_detection((point3f const *)arg_4, arg_0, (point3f const *)arg_5, (point3f const *)(arg_5 + 0xc), 2, (short)arg_3, local_6, (bool *)arg_6);
	}
	return result;
}

/* decides whether the actor reacts to its current prop */
// @retail 0x25b910
void actor_set_dive_eligibility(long actor_index, long prop_ref_index)
{
	s_actor_prop_reaction_view *actor = (s_actor_prop_reaction_view *)actor_prop_view_get(actor_index);
	long object_index = prop_ref_get(prop_ref_index)->object_index;
	long current_index = actor->prop_ref_index;

	if (prop_ref_index == current_index)
	{
		if (actor->is_hazard_attached)
		{
			actor->can_dive = false;
			long unit_index = ((s_actor_prop_reaction_view *)actor_prop_view_get(actor_index))->unit_index;

			if (unit_index != NONE)
			{
				vocalization_request(0xae, unit_index, object_index, NONE, NONE, NULL);
			}
		}
		else if (actor->hazard_allegiance == 0 && actor->hazard_type != 1 && actor->hazard_type != 4)
		{
			s_character_prop_view *character = (s_character_prop_view *)character_movement_settings_get(actor->character_index);

			actor->can_dive = character->chance > random_draw_fraction(&g_random_seeds->deterministic_seed);
		}
		else
		{
			actor->can_dive = true;
		}
	}
}

bool location_point_is_submerged(s_location const *arg_0, point3f const *arg_1, short *arg_2);
long ai_resolve_vehicle_parent(long arg_0);
bool vehicle_is_ai_collision_hazard(long arg_0);
bool path_can_use_ground_contact(long arg_0);
struct s_location_target_view;
void path_get_target_location(long arg_1, s_location_target_view *arg_0);
long object_get_root(long arg_0);
bool actor_is_engaged_in_combat(long arg_0);

// Refreshes position, motion, vehicle and actor state once per tick and reports whether it ran the update.
// @retail 0x25ccd0
bool prop_state_update_from_object(s_actor_object_observation *arg_0, long arg_1, short arg_2, s_prop_motion_sample *arg_3)
{
	bool updated = true;
	long local_1 = g_game_time_globals->game_time;
	if (arg_0->sample_ticks == local_1)
		updated = false;
	else
	{
		s_slot_object_view *local_2 = object_get(arg_1);
		long local_3 = 0;
		long local_4 = NONE;
		if ((1 << local_2->type) & 3)
		{
			long local_12 = local_2->actor_index;
			local_3 = (long)local_2;
			if (local_2->actor_index != NONE)
				local_4 = local_2->actor_index;
		}
		union
		{
			s_prop_motion_sample motion_sample;
			s_object_marker unit_marker;
		} local_5;
		if (!arg_3)
		{
			prop_sample_object_motion(arg_1, (s_object_motion_view *)&local_5.motion_sample);
			arg_3 = &local_5.motion_sample;
		}
		*(point3f *)((byte *)arg_0 + 0x30) = arg_3->sight_point;
		arg_0->position = arg_3->position;
		*(s_location *)((byte *)arg_0 + 0x28) = arg_3->location;
		*(vector3f *)((byte *)arg_0 + 0x1c) = arg_3->velocity;
		if (local_3)
		{
			object_find_markers(arg_1, 0x40000bd, &local_5.unit_marker, 1, false);
			*(point3f *)((byte *)arg_0 + 0x10) = local_5.unit_marker.matrix.position;
			arg_0->has_target_priority_bonus = ((*(dword *)((byte *)local_3 + 0x134) >> 8) & 1) != 0;
		}
		else
		{
			*(point3f *)((byte *)arg_0 + 0x10) = arg_0->position;
		}
		arg_0->is_submerged = location_point_is_submerged((s_location *)((byte *)arg_0 + 0x28), (point3f *)((byte *)arg_0 + 0x10), NULL);
		arg_0->vehicle_index = NONE;
		arg_0->is_vehicle_gunner = false;
		arg_0->drives_collision_hazard = false;
		arg_0->excluded_object_index = NONE;
		arg_0->has_fired_recently = arg_2 == 1;
		if (local_2->parent_index != NONE)
		{
			s_slot_object_view *local_7 = object_get(local_2->parent_index);
			if (local_3 && local_7->type == 1)
			{
				arg_0->vehicle_index = ai_resolve_vehicle_parent(((s_slot_object_view *)local_3)->parent_index);
				arg_0->is_vehicle_gunner = *(long *)((byte *)local_7 + 0x24c) == arg_1 || ((s_slot_object_view *)local_3)->type == 15;
				arg_0->drives_collision_hazard = *(long *)((byte *)local_7 + 0x248) == arg_1 && vehicle_is_ai_collision_hazard(arg_0->vehicle_index);
			}
			else if ((1 << local_7->type) & 3)
			{
				arg_0->excluded_object_index = local_2->parent_index;
			}
		}
		if (path_can_use_ground_contact(arg_1))
			path_get_target_location(arg_1, (s_location_target_view *)arg_0);
		else
			arg_0->is_path_location_valid = false;
		s_slot_object_view *local_8 = object_get(object_get_root(arg_1));
		switch ((char)local_8->type)
		{
		case 0:
			arg_0->is_flying = *((byte *)local_8 + 0x3dc) == 2;
			break;
		case 1:
			arg_0->is_flying = ((*(dword *)(g_tag_instances[local_8->tag_index & 0xffff].bytes + 0x1ec) >> 12) & 1) != 0;
			break;
		case 12:
			arg_0->is_flying = *((byte *)local_8 + 0x17c) == 2;
			break;
		default:
			arg_0->is_flying = false;
			break;
		}
		bool local_9 = ((*((byte *)local_2 + 0x10a) >> 2) & 1) != 0;
		arg_0->has_just_died = local_9 && arg_0->has_depleted_body == 0;
		arg_0->has_depleted_body = local_9;
		bool local_6 = false;
		bool local_10;
		bool local_11;
		if (local_4 == NONE)
		{
			local_10 = false;
			local_11 = !local_9;
		}
		else
		{
			local_6 = actor_get(local_4)->activity_mode < 4;
			local_10 = actor_is_engaged_in_combat(local_4);
			local_11 = actor_behavior_find_level(local_4, 14) != NONE;
		}
		arg_0->is_below_combat_stance = local_6;
		arg_0->has_combat_behavior = local_11;
		arg_0->is_engaged_in_combat = local_10;
		arg_0->sample_ticks = local_1;
	}
	return updated;
}


void actor_on_prop_noticed(long arg_0, long arg_1, bool arg_2);

// Marks a prop as perceived, raises its priority, sets up required tracking and triggers notice reactions.
// @retail 0x25c230
bool __stdcall actor_notice_prop(long arg_0, long arg_1, short arg_2)
{
	s_prop_datum *local_0 = prop_ref_get(arg_1);
	s_ai_prop *local_1 = prop_get(local_0->prop_index);
	local_0->type = *(short *)((byte *)local_1 + 2);
	short local_2 = *(short *)((byte *)local_1 + 0xc);
	local_0->tracking_priority = arg_2 > (local_2 > local_0->tracking_priority ? local_2 : local_0->tracking_priority) ? arg_2 :
		(local_2 > local_0->tracking_priority ? local_2 : local_0->tracking_priority);
	bool local_3 = local_0->state == 0;
	bool local_4 = local_0->state >= 1 && local_0->state <= 2;
	local_0->state = 1;
	if (g_ai_prop_types_table[local_0->type].tracking_mode == 2 && local_0->tracking_index == NONE)
		prop_tracking_allocate(arg_0, arg_1, local_0->tracking_priority);
	if (!local_4)
	{
		prop_state_get_from_ref(local_0)->has_perception_update = 1;
		if (local_1->awareness_state <= 0 && g_ai_prop_types_table[*(short *)((byte *)local_1 + 2)].awareness_sharing_mode == 1)
		{
			local_1->awareness_state = 1;
			prop_state_update_from_object(&local_1->state, *(long *)((byte *)local_1 + 8), NONE, NULL);
		}
		s_prop_motion_sample local_5;
		s_actor_perception_origin local_6;
		prop_sample_object_motion(local_0->object_index, (s_object_motion_view *)&local_5);
		if (actor_get_perception_origin(arg_0, &local_6, &local_5.position))
			prop_ref_update_tracking(arg_0, arg_1, &local_6, &local_5, false);
		actor_on_prop_noticed(arg_0, arg_1, local_3);
	}
	return true;
}

void __stdcall prop_update_path_location(long arg_0);
void actor_set_alert_state(long arg_0, short arg_1);

// Uses a fallen ally as a possible enemy location or raises the alert level if no enemy can be assigned.
// @retail 0x25b440
void __stdcall actor_on_finding_ally_body(long arg_0, long arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	if (local_0->alert_state >= 3)
		return;
	s_prop_datum *local_1 = prop_ref_get(arg_1);
	long local_2 = NONE;
	s_iterator local_3;
	actor_prop_iterator_begin(arg_0, &local_3);
	s_prop_datum *local_4;
	while ((local_4 = actor_prop_iterator_advance(&local_3)) != NULL)
	{
		if (local_4->type == 1)
		{
			if (prop_get(local_4->prop_index)->is_player_controlled)
			{
				local_2 = local_3.index;
				break;
			}
			if (local_4->distance < 3.402823466e38f)
				local_2 = local_3.index;
		}
	}
	if (local_2 != NONE)
	{
		s_prop_datum *local_6 = prop_ref_get(local_2);
		if (actor_update_object_knowledge(arg_0, local_6->object_index, 0, local_2, NONE, NONE))
		{
			s_actor_object_observation *local_7 = prop_state_get_from_ref(local_1);
			s_actor_object_observation *local_8 = prop_state_get_from_ref(local_6);
			if (local_7 && local_8)
			{
				prop_update_path_location(arg_1);
				*(point3f *)((byte *)local_8 + 0x30) = *(point3f *)((byte *)local_7 + 0x30);
				local_8->position = local_7->position;
				*(long *)((byte *)local_8 + 0x28) = *(long *)((byte *)local_7 + 0x28);
				*(long *)((byte *)local_8 + 0x2c) = *(long *)((byte *)local_7 + 0x2c);
				local_8->sector_index = local_7->sector_index;
				*(s_path_node_position *)&local_8->path_point = *(s_path_node_position *)&local_7->path_point;
				long local_9 = real_to_long(g_game_time_globals->ticks_per_second * 2.f);
				actor_behavior_queue_request(arg_0, 0x64, (short)local_9, 3, 0xe, 0x51, 3);
				return;
			}
		}
	}
	actor_set_alert_state(arg_0, 3);
	long local_10 = real_to_long(g_game_time_globals->ticks_per_second * 2.f);
	actor_behavior_queue_request(arg_0, 0x64, (short)local_10, 3, 0x68, NONE, 0);
}

long pathfinding_get_current_block(void);
long __stdcall path_find_sector_below(point3f const *arg_0, s_path_node_position *arg_1, long arg_2);

/* out = vector * scale */
PRIVATE inline void actor_projectile_scale_velocity(vector3f const *vector, real scale, vector3f *out)
{
	out->i = vector->i * scale;
	out->j = vector->j * scale;
	out->k = vector->k * scale;
}

// Reports a visible projectile and uses its position and reverse flight direction to locate the shooter.
// @retail 0x25b6b0
void actor_on_projectile_noticed(long arg_0, long arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_prop_datum *local_1 = prop_ref_get(arg_1);
	long local_2 = local_1->object_index;
	s_slot_object_view *local_3 = object_get(local_2);
	if (local_3->type == 5 && local_1->visual_detection_level > 0 && actor_get(arg_0)->unit_index != NONE)
		vocalization_request(6, actor_get(arg_0)->unit_index, local_2, NONE, NONE, NULL);
	if (local_3->type == 5)
	{
		long local_4 = *(long *)((byte *)local_3 + 0xc8);
		if (local_4 != NONE && object_try_get(local_4, NONE) &&
			game_is_team_hostile(local_0->team, *(short *)((byte *)local_3 + 0xc2)))
		{
			long local_5 = actor_resolve_object_prop(local_4, arg_0, false);
			if (local_5 != NONE)
			{
				s_prop_datum *local_6 = prop_ref_get(local_5);
				s_prop_tracking_view *local_7 = prop_view_get_from_node((s_prop_node *)local_6);
				bool local_12;
				if (local_6->state < 1)
					local_12 = true;
				else if (!local_7)
					local_12 = false;
				else
					local_12 = *(long *)((byte *)local_7 + 0xc) + 3 * g_game_time_globals->ticks_per_second < g_game_time_globals->game_time;
				if (local_12)
				{
					if (actor_update_object_knowledge(arg_0, local_4, 0, local_5, NONE, NONE))
					{
						s_actor_object_observation *local_8 = prop_state_get_from_ref(local_6);
						if (local_8)
						{
							point3f local_9;
							object_get_world_position(local_2, &local_9);
							*(point3f *)((byte *)local_8 + 0x30) = local_9;
							local_8->position = local_9;
							s_slot_object_view *local_10 = object_get(object_get_root(local_2));
							*(s_location *)((byte *)local_8 + 0x28) = *(s_location const *)((byte *)local_10 + 0x28);
							s_path_node_position local_11;
							local_8->sector_index = path_find_sector_below(&local_9, &local_11, pathfinding_get_current_block());
							*(s_path_node_position *)&local_8->path_point = local_11;
						}
						if (local_7 && local_3->parent_index == NONE)
						{
							actor_projectile_scale_velocity(&local_3->velocity, -1.f, &local_7->search_direction);
							local_7->search_direction.k = 0.f;
							vector3f_normalize_get_length(&local_7->search_direction);
						}
					}
				}
			}
		}
	}
}

bool prop_has_strong_actor(long arg_0);
bool prop_has_powerful_weapon(long arg_0);
void clump_record_enemy_sighting(long prop_index, long clump_index, bool immediate, bool *available, bool *first, bool *notify);

// Updates squad and clump awareness and selects reactions for new sightings and returning targets.
// @retail 0x25b120
void __stdcall actor_on_prop_sighted(long arg_0, long arg_1, bool arg_2)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_prop_datum *local_1 = prop_ref_get(arg_1);
	s_actor_object_observation *local_2 = prop_state_get_from_ref(local_1);
	s_prop_tracking_view *local_3 = prop_ref_view(local_1);
	s_ai_prop *local_4 = prop_get(local_1->prop_index);
	if (local_3 && local_3->first_seen_time == NONE)
	{
		local_3->first_seen_time = g_game_time_globals->game_time;
		arg_2 = true;
	}
	if (local_4->is_player_controlled && local_0->squad_index != NONE)
	{
		s_squad_datum *local_12 = squad_get(local_0->squad_index);
		*(word *)((byte *)local_12 + 2) |= 8;
	}
	if (arg_2)
	{
		if (local_1->type == 7)
		{
			actor_on_finding_ally_body(arg_0, arg_1);
			return;
		}
		bool local_5 = false;
		arg_2 = false;
		bool local_6 = false;
		if (local_1->type == 1 && ((1 << object_header_get(local_1->object_index)->type) & 3) &&
			object_get(local_1->object_index)->seat_index != NONE)
		{
			local_5 = true;
		}
		else if (!prop_get(local_1->prop_index)->is_player_controlled)
		{
			if (local_1->type == 1 && prop_has_strong_actor(arg_1))
				local_6 = true;
			else if (local_1->type == 1 && local_2->vehicle_index == NONE && prop_has_powerful_weapon(arg_1))
				arg_2 = true;
			else if (local_0->alert_state >= 6)
				return;
		}
		bool local_8, local_9, local_10;
		clump_record_enemy_sighting(local_1->prop_index, local_0->clump_object_index, local_6 || arg_2, &local_8, &local_9, &local_10);
		if (local_8 && !prop_state_get_from_ref(local_1)->has_depleted_body && local_10)
		{
			if (arg_2 && ai_dialogue_request_actor_line(0xb, arg_0, NULL, local_1->object_index, NONE))
				return;
			if (local_5)
				ai_dialogue_request_actor_line(6, arg_0, NULL, local_1->object_index, NONE);
			else if (local_9)
				ai_dialogue_request_actor_line(0xa, arg_0, NULL, local_1->object_index, NONE);
			else if (local_6)
				ai_dialogue_request_actor_line(7, arg_0, NULL, local_1->object_index, NONE);
			else
				ai_dialogue_request_actor_line(6, arg_0, NULL, local_1->object_index, NONE);
		}
	}
	else if (local_3)
	{
		s_actor_prop_view *local_11 = (s_actor_prop_view *)local_0;
		if (local_11->override_priority <= 0)
		{
			local_11->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.f);
			local_11->override_direction_type = 1;
			local_11->override_target_index = arg_1;
			local_11->override_priority = 0;
		}
		actor_announce_target_reacquired(arg_0, arg_1);
	}
}

void *actor_get_character_situation_entry(long arg_0);

// Selects a reaction to a projectile, a sighting or an unseen contact and tests for a nearby surprise.
// @retail 0x25ae40
void actor_on_prop_noticed(long arg_0, long arg_1, bool arg_2)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_prop_datum *local_1 = prop_ref_get(arg_1);
	if (arg_2 && local_1->type == 3)
		actor_on_projectile_noticed(arg_0, arg_1);
	else if (local_1->visual_detection_level > 0)
		actor_on_prop_sighted(arg_0, arg_1, arg_2);
	else
	{
		s_actor_prop_view *local_2 = (s_actor_prop_view *)local_0;
		if (local_2->override_priority <= 0)
		{
			local_2->override_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
			local_2->override_direction_type = 1;
			local_2->override_target_index = arg_1;
			local_2->override_priority = 0;
		}
	}
	if (local_1->type == 1 && arg_2)
	{
		byte *local_3 = (byte *)actor_get_character_situation_entry(arg_0);
		if (local_3 && *(real *)(local_3 + 0x30) > local_1->distance)
		{
			vector3f local_4;
			vector3d_from_points3d(&local_0->position, &prop_state_get_from_ref(local_1)->position, &local_4);
			actor_raise_surprise_level(3, arg_0, arg_1, &local_4);
		}
	}
}

// Updates knowledge of a hostile shooter or infers an enemy from the recent target of a friendly shooter.
// @retail 0x25bcf0
void actor_on_hearing_gunfire(long arg_0, long arg_1, long arg_2)
{
	s_prop_datum *local_0 = NULL;
	if (arg_1 != NONE)
		local_0 = prop_ref_get(arg_1);
	actor_get(arg_0)->is_close_approach_enabled = false;
	if (local_0 && prop_get(local_0->prop_index)->is_hostile)
	{
		actor_update_object_knowledge(arg_0, local_0->object_index, 2, arg_1, NONE, NONE);
		return;
	}
	s_actor_view *local_1 = NULL;
	if (arg_2 != NONE)
		local_1 = actor_get(arg_2);
	s_slot_object_view *local_3;
	if (local_0)
		local_3 = object_get(local_0->object_index);
	else if (local_1)
		local_3 = object_get(local_1->unit_index);
	else
		return;
	if (local_3)
	{
		if (local_3->player_index != NONE)
		{
			byte *local_4 = g_player_records->data + (local_3->player_index & 0xffff) * 0x21c;
			if (*(long *)(local_4 + 0x174) != NONE &&
				*(long *)(local_4 + 0x178) + real_to_long(g_game_time_globals->ticks_per_second * 3.f) >= g_game_time_globals->game_time)
			{
				s_object_header_view *local_5 = object_header_get(*(long *)(local_4 + 0x174));
				if ((1 << local_5->type) & 3)
				{
					s_slot_object_view *unit = (s_slot_object_view *)local_5->object;
					s_actor_view *actor = actor_get(arg_0);
					if (game_is_team_hostile(actor->team, unit->team))
						actor_update_object_knowledge(arg_0, *(long *)(local_4 + 0x174), 2, NONE, NONE, NONE);
				}
			}
		}
		else if (local_3->actor_index != NONE)
		{
			long local_6 = local_3->actor_index;
			if (!local_1)
				local_1 = actor_get(local_6);
			if (local_1->alert_state >= 6 && local_1->prop_index != NONE)
			{
				long local_7 = local_1->prop_index;
				actor_update_object_knowledge(arg_0, prop_ref_get(local_7)->object_index, 2, NONE, local_6, local_7);
			}
		}
	}
}
