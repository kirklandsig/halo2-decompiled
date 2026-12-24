// @flags /O2 /arch:SSE /Gr
/* What actors know of the objects around them. A prop is an object as a group of actors knows it, a
   prop_ref is one actor's own knowledge of a prop, and a tracking is the detailed record of a prop that an
   actor follows closely. This file makes and frees these records and holds the reactions of an actor to a
   prop that it notices, sees, hears, loses or finds again. */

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

/* The prop types: 1 enemy, 2 ally, 3 projectile, 4 vehicle without an actor, 6 body of an enemy, 7 body of an
   ally. Only the enemy type demands a tracking (mode 2). */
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

/* An actor type: its name and the type of its leaders, whose death nearby can make it retreat, or NONE. */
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

/* The actor types, indexed by an actor's behavior_class. */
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

/* the view of a prop_ref's tracking, or NULL if it has none */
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

/* forgets the progress of the search for a lost prop, so that the search starts over */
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

// Requests a line (0xc2) about an alliance change. The unit has to be within 15 units if it is hostile now,
// 10 if it faces the actor, else 3. A hostile unit that has just attacked the actor counts at any distance.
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

// Records a surprise that is stronger than the current one. From level 3 on the actor may retreat (behavior
// 0x43) and calls out (line 0x27). It also plays one of two animations if direction, which points to the
// source, lies within 45 degrees of straight ahead or straight behind.
// @retail 0x25ace0
void actor_raise_surprise_level(short level, long actor_index, long prop_ref_index, vector3f const *direction)
{
	s_actor_view *actor = actor_get(actor_index);
	if (level > actor->surprise_level)
	{
		actor->surprise_level = level;
		actor->surprise_prop_index = prop_ref_index;
		if (level >= 3)
		{
			actor_behavior_queue_request(actor_index, 0x43, 1, 3, 1, 0x38, 3);
			long source_object_index = NONE;
			if (prop_ref_index != NONE)
			{
				source_object_index = prop_ref_get(prop_ref_index)->object_index;
			}
			long speaker_index = actor_get(actor_index)->unit_index;
			if (speaker_index != NONE)
			{
				vocalization_request(0x27, speaker_index, source_object_index, NONE, NONE, NULL);
			}
			if (direction && actor->unit_index != NONE && !unit_animation_blocks_new_action(actor->unit_index))
			{
				point2f planar_direction = *(point2f const *)direction;
				if (normalize2d(&planar_direction) != 0.f)
				{
					real facing_cosine = actor->forward.i * planar_direction.x + actor->forward.j * planar_direction.y;
					if (facing_cosine > 0.7071067690849304f)
					{
						actor_request_animation(actor_index, 0xe00002a, (long const *)&planar_direction);
					}
					else if (facing_cosine < -0.7071067690849304f)
					{
						planar_direction.x *= -1.f;
						planar_direction.y *= -1.f;
						actor_request_animation(actor_index, 0xd00002b, (long const *)&planar_direction);
					}
				}
			}
		}
	}
}

// Reacts to damage. An actor below activity mode 4 that an enemy or an unknown source has hit gets a
// surprise of level 5, from the tracked direction of the attacker or else from where the damage came. The
// actor looks at the attacker for two seconds, and a hostile attacker ends its close approach.
// @retail 0x25b9f0
void actor_react_to_attacker(long actor_index, long prop_ref_index, vector3f const *damage_direction)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *datum = NULL;
	vector3f const *source_direction = NULL;
	vector3f reversed_direction;
	s_prop_tracking_view *view = NULL;
	if (prop_ref_index != NONE)
	{
		datum = prop_ref_get(prop_ref_index);
		view = prop_ref_view(datum);
	}
	if (view)
	{
		source_direction = (vector3f *)&view->direction_to_object[1];
	}
	else if (damage_direction)
	{
		real length_squared = length_sq3f(damage_direction);
		if (length_squared > 0.25f)
		{
			real scale = -1.f / (real)sqrt(length_squared);
			reversed_direction.i = (real)(scale * damage_direction->i);
			reversed_direction.j = (real)(scale * damage_direction->j);
			reversed_direction.k = (real)(scale * damage_direction->k);
			source_direction = &reversed_direction;
		}
	}
	if ((!datum || prop_get(datum->prop_index)->is_hostile) && actor->activity_mode < 4)
	{
		actor_raise_surprise_level(5, actor_index, prop_ref_index, source_direction);
	}
	if (datum && prop_get(datum->prop_index)->is_hostile)
	{
		actor_get(actor_index)->is_close_approach_enabled = false;
	}
	s_actor_prop_view *look_override = (s_actor_prop_view *)actor;
	if (prop_ref_index != NONE && look_override->override_priority <= 0)
	{
		look_override->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.f);
		look_override->override_direction_type = 1;
		look_override->override_target_index = prop_ref_index;
		look_override->override_priority = 0;
	}
}

// Calls out when the current target returns to view more than two seconds after contact was lost. In cover
// (0x2b) or on the retreat (0x38) the target also has to face the actor. Otherwise no other actor of the
// clump's side may have contact with it, and the line depends on how far the search had come.
// @retail 0x25af70
void actor_announce_target_reacquired(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	s_prop_tracking_view *view = prop_ref_view(datum);
	if ((g_game_time_globals->game_time - view->contact_lost_time) * g_game_time_globals->rate > 2.f &&
		prop_ref_index == *(long *)((byte *)actor + 0x338))
	{
		if (actor_behavior_find_level(actor_index, 0x2b) != NONE)
		{
			if (view->facing_category <= 2)
			{
				ai_dialogue_request_actor_line(0x1a, actor_index, NULL, datum->object_index, NONE);
			}
		}
		else if (actor_behavior_find_level(actor_index, 0x38) != NONE)
		{
			if (view->facing_category <= 2)
			{
				ai_dialogue_request_actor_line(0x1b, actor_index, NULL, datum->object_index, NONE);
			}
		}
		else if (clump_can_announce_reacquisition(actor->clump_object_index, actor_index, datum->prop_index))
		{
			if (view->is_search_complete)
			{
				ai_dialogue_request_actor_line(0x19, actor_index, NULL, datum->object_index, NONE);
			}
			else if (actor_behavior_find_level(actor_index, 0x1b) != NONE)
			{
				ai_dialogue_request_actor_line(0x18, actor_index, NULL, datum->object_index, NONE);
			}
			else if (view->search_mode == 0)
			{
				ai_dialogue_request_actor_line(0x17, actor_index, NULL, datum->object_index, NONE);
			}
			else
			{
				ai_dialogue_request_actor_line(0x19, actor_index, NULL, datum->object_index, NONE);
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

// Updates what the actor knows about an exploding projectile and ends its close approach. prop_ref_index is
// the object index of the projectile, despite its name.
// @retail 0x25bcb0
void actor_on_projectile_detonation(long actor_index, long prop_ref_index)
{
	actor_update_object_knowledge(actor_index, prop_ref_index, 2, NONE, NONE, NONE);
	actor_get(actor_index)->is_close_approach_enabled = false;
}

// Reacts to the death of another actor, unless that was an enemy (friendly is true for an enemy, despite
// its name). Within 8 units, the death of a leader queues behavior 0x3e and that of an actor of the same
// type 0x3f, which may start a retreat. One of the same type also queues behavior 0x18 at any distance.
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
	real distance_squared = delta.k * delta.k;
	distance_squared += delta.i * delta.i;
	distance_squared += delta.j * delta.j;
	if (64.f > distance_squared)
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

// Creates the pools for 256 shared props, 1024 references of single actors and 100 tracking records.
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

// Starts the search for a prop over and allows its search callouts to be made again.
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

// Frees a prop's tracking record and its slot in the actor. An enemy becomes unknown to the actor again; any
// other prop that was out of sight or remembered counts as perceived.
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

// Returns a detection level of three for a recent event of type 3 and zero for any other.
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
// Marks the search for a prop as complete and has the actor call out its outcome if the clump permits it:
// type 1, the time ran out (line 0x33); 2, there is no new place to search (0x32); 3, the last known
// position cannot be reached (0x35 or 0x3b), which makes the search a failure. Other types have no line.
// The lookups and the pragma are written this way to match the original's code.
// @retail 0x25d420
void prop_search_finish(long prop_ref_index, short type, long actor_index)
{
	long const *actor_reference = &actor_index;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (*actor_reference & 0xffff) * sizeof(s_actor_view));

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

// Returns a prop's state as the actor knows it: the shared one for prop types of kind 1 (allies and
// projectiles), otherwise the private one of its tracking, or the shared one if it is not tracked.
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
	long slot_index = index & 0xffff;
	s_prop_tracking_view *result = NULL;
	s_prop_datum *datum = (s_prop_datum *)(g_prop_references->data + slot_index * sizeof(s_prop_datum));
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

PRIVATE __forceinline s_ai_prop *prop_get_by_index(long prop_index)
{
	return (s_ai_prop *)(g_props->data + (prop_index & 0xffff) * sizeof(s_ai_prop));
}

// Tests whether the actor can remember a prop after losing it. A tracked prop can be remembered unless it
// is a mounted weapon (behavior class 15) or a passenger without a gun, an untracked one only if it is a
// friendly player.
// @retail 0x25da40
bool prop_ref_can_be_remembered(s_prop_datum *datum)
{
	s_ai_prop *prop = prop_get_by_index(datum->prop_index);
	long record_index = datum->tracking_index;
	bool result;

	if (record_index != NONE)
	{
		result = true;
		if (prop->actor_index != NONE)
		{
			s_actor_view *actor = actor_get(prop->actor_index);
			if (actor->behavior_class == 15 || (actor->is_passenger && !actor->is_gunner))
			{
				result = false;
			}
		}
	}
	else
	{
		result = prop->is_player_controlled && !prop->is_hostile;
	}
	return result;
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

/* the part of an actor that prop_tracking_reclaim_inactive reads */
struct s_actor_prop_cleanup_view
{
	byte unknown00[9];
	bool active;
	byte unknown0a[0x10 - 0xa];
	long deactivation_time;
	byte unknown14[0x3e - 0x14];
	short bsp_index;
};

/* Makes inactive actors forget their tracked props to free tracking records. First come the actors that
   have been inactive for more than 15 seconds and are outside the loaded structure bsp, then those that
   meet one of the two conditions, then all inactive ones; it stops once five props are forgotten. Returns
   whether any was. */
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

/* Starts to track a prop. It takes a free slot of the actor's eight, or the slot with the lowest priority
   below the given one (of equal ones the one sampled longest ago), whose prop the actor then forgets.
   Returns the tracking record, or NONE. */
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

// Has the actor call out something it heard while its clump has not spotted an enemy yet: line 0xd if it
// did not know of the prop before, 0xf if it did.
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

// Marks a prop as remembered. For a tracked prop this saves the last known position and starts a memory of 30
// seconds. If the actor has ever seen the prop, the search direction points from there to where the object
// really is now.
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
		point3f const *last_known_position = &state->position;

		view->position_check_ticks = 0;
		view->has_remembered_position = true;
		view->remembered_position = *last_known_position;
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
			vector3d_from_points3d(last_known_position, &origin, &view->search_direction);
			vector3f_normalize_get_length(&view->search_direction);
		}
		else
		{
			view->search_direction = *g_real_math_zero_vector3d;
		}
	}
}

// Checks whether the actor has to perceive the prop itself. It does not once the clump shares the awareness
// of it (awareness_state 1), except for an enemy or a living player. The test of type against the value it
// was read from is never true; it is written this way to match the original's code.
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

/* Returns the actor's reference to a prop it has noticed, for an object or for the swarm the object belongs
   to, or NONE. */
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

/* Returns the actor's reference to the prop of an object or of its swarm, noticed or not, and NONE for the
   actor's own object. With create set, an active actor that belongs to a clump gets a missing one, and for
   60 seconds the distance of the object does not count when the clump rates it. */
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

// Notices an unknown prop or allocates tracking for a known one and returns the tracking index. The last
// parameter is the priority.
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

/* the part of a unit that actor_yield_vehicle_seat reads: the object it sits in and its seat */
struct s_seated_unit_view
{
	byte unknown000[0x14];
	long parent_index;
	byte unknown018[0x1fc - 0x18];
	short seat_index;
};

bool __stdcall vocalization_request(short type, long unit_index, long target_index, long unknown, short unknown2, s_ai_event_payload const *data);
s_ai_player *ai_player_get(long player_index);

/* Makes the actor leave its vehicle so that a friendly player can take the seat, with line 0x6a as driver,
   0x6b as gunner or 0x6c as passenger. The actor does not get in again for 15 seconds, and the seat stays
   reserved for the player for 5. */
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

/* the actor fields that actor_set_dive_eligibility uses: the hazard that the actor has to avoid */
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

/* the part of the character's movement settings used here: the chance to dive */
struct s_character_prop_view
{
	byte unknown00[0xc];
	real chance;
};

long character_movement_settings_get(long index);
real random_draw_fraction(dword *seed);

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
struct s_perception_origin_view;
struct s_object_motion_view;
short actor_rate_audibility(long actor_index, s_perception_origin_view const *origin, point3f const *point,
	s_location const *location, short type, short mode);
short actor_rate_visual_detection(point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture, short mode, bool use_facing, bool *out_of_range);
void prop_sample_object_motion(long object_index, s_object_motion_view *result);

// Rates how well the actor hears a unit: 0 not at all, else 2 or 3. A deaf squad hears nothing, and a
// recent event of type 1 (gunfire) or 2 is always heard. A unit in a vehicle sounds like the vehicle, and a
// mounted weapon (behavior class 15) makes no sound. With campaign modifier 14 every unit has the loudest
// sound type, 2.
// @retail 0x25cb60
short prop_rate_audibility(long listener_index, long object_index, short event_type, void *origin, void *point, s_location const *location, short line_of_sight)
{
	s_actor_view *listener = actor_get(listener_index);
	s_squad_datum *squad = listener->squad_index != NONE ? squad_get(listener->squad_index) : NULL;
	short result = 0;
	if (squad && squad->is_deaf)
	{
		result = 0;
	}
	else if (event_type == 1 || event_type == 2)
	{
		result = 3;
	}
	else
	{
		long source_index = object_index;
		s_slot_object_view *source = (s_slot_object_view *)object_try_get(object_index, 3);
		if (source)
		{
			if (source->actor_index != NONE && actor_get(source->actor_index)->behavior_class == 15)
				source_index = NONE;
			else if (source->parent_index != NONE && object_get(source->parent_index)->type == 1)
				source_index = source->parent_index;
		}
		source = (s_slot_object_view *)object_try_get(source_index, 3);
		if (source)
		{
			byte *definition = g_tag_instances[source->tag_index & 0xffff].bytes;
			short sound_type = g_current_game_options->state == 1 && g_campaign_modifiers_active[14] ? 2 : *(short *)(definition + 0xc2);
			result = actor_rate_audibility(listener_index, (s_perception_origin_view const *)origin, (point3f const *)point, location, sound_type, line_of_sight);
		}
	}
	return result;
}

// Rates how well the actor sees a prop, from 0 (not at all) to 3. An actor of a blind squad, in activity
// mode 1 or with suppressed perception sees nothing. Camouflage above a strength of 0.05 for a player and
// 0.8 for others hides an enemy at any distance and a friendly player beyond 4 units. Where the actor faces
// matters only for an enemy or a projectile that it does not perceive already.
// @retail 0x25c9d0
short prop_rate_visibility(long actor_index, long prop_ref_index, bool is_player, short line_of_sight, void *origin, byte *motion, long out_of_range)
{
	short result;
	s_squad_datum *squad = actor_get(actor_index)->squad_index != NONE ? squad_get(actor_get(actor_index)->squad_index) : NULL;
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	byte *object = (byte *)object_try_get(datum->object_index, 3);
	bool is_enemy = datum->type == 1;
	bool is_unseen = (squad && squad->is_blind) || actor_get(actor_index)->activity_mode == 1 || actor_get(actor_index)->is_perception_suppressed;
	if (object && (is_player ? *(real *)(object + 0x2b0) > 0.05f : *(real *)(object + 0x2b0) > 0.8f))
	{
		if (is_enemy)
			is_unseen = true;
		else
			is_unseen |= is_player && datum->distance > 4.f;
	}
	if (is_unseen)
		result = 0;
	else
	{
		bool use_facing = true;
		if (actor_get(actor_index)->steering_mode == 4 || actor_get(actor_index)->behavior_class == 15 ||
			(!is_enemy && datum->type != 3) ||
			(datum->state >= 1 && datum->state <= 2) || actor_get(actor_index)->is_close_approach_enabled)
			use_facing = false;
		/* The tier is computed but not used, as in the original. */
		volatile long detection_tier;
		if (actor_get(actor_index)->alert_state >= 3)
			detection_tier = 2;
		else
			detection_tier = actor_get(actor_index)->activity_mode >= 4;
		result = actor_rate_visual_detection((point3f const *)origin, actor_index, (point3f const *)motion, (point3f const *)(motion + 0xc), 2, (short)line_of_sight, use_facing, (bool *)out_of_range);
	}
	return result;
}

/* Decides whether the actor may dive out of the way if the prop is its current hazard. It may not when the
   hazard is attached to it, and cries out instead (line 0xae). It always may for a unit (type 1), a wreck
   (type 4) or a friendly hazard, and otherwise by the character's chance. */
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

bool location_point_is_submerged(s_location const *location, point3f const *point, short *zone_index);
long ai_resolve_vehicle_parent(long object_index);
bool vehicle_is_ai_collision_hazard(long vehicle_index);
bool path_can_use_ground_contact(long object_index);
struct s_location_target_view;
void path_get_target_location(long object_index, s_location_target_view *target);
long object_get_root(long object_index);
bool actor_is_engaged_in_combat(long actor_index);

// Refreshes the state of a prop from its object, at most once per tick, and reports whether it did.
// event_type 1 means that the object has fired. The second test for a gunner never holds, because it
// compares the object type, 0 or 1 for a unit, with 15.
// @retail 0x25ccd0
bool prop_state_update_from_object(s_actor_object_observation *state, long object_index, short event_type, s_prop_motion_sample *motion)
{
	bool updated = true;
	long current_time = g_game_time_globals->game_time;
	if (state->sample_ticks == current_time)
		updated = false;
	else
	{
		s_slot_object_view *object = object_get(object_index);
		long unit = 0;
		long controlling_actor_index = NONE;
		if ((1 << object->type) & 3)
		{
			long unused_actor_index = object->actor_index;
			unit = (long)object;
			if (object->actor_index != NONE)
				controlling_actor_index = object->actor_index;
		}
		union
		{
			s_prop_motion_sample motion_sample;
			s_object_marker unit_marker;
		} sample;
		if (!motion)
		{
			prop_sample_object_motion(object_index, (s_object_motion_view *)&sample.motion_sample);
			motion = &sample.motion_sample;
		}
		*(point3f *)((byte *)state + 0x30) = motion->sight_point;
		state->position = motion->position;
		*(s_location *)((byte *)state + 0x28) = motion->location;
		*(vector3f *)((byte *)state + 0x1c) = motion->velocity;
		if (unit)
		{
			object_find_markers(object_index, 0x40000bd, &sample.unit_marker, 1, false);
			*(point3f *)((byte *)state + 0x10) = sample.unit_marker.matrix.position;
			state->has_target_priority_bonus = ((*(dword *)((byte *)unit + 0x134) >> 8) & 1) != 0;
		}
		else
		{
			*(point3f *)((byte *)state + 0x10) = state->position;
		}
		state->is_submerged = location_point_is_submerged((s_location *)((byte *)state + 0x28), (point3f *)((byte *)state + 0x10), NULL);
		state->vehicle_index = NONE;
		state->is_vehicle_gunner = false;
		state->drives_collision_hazard = false;
		state->excluded_object_index = NONE;
		state->has_fired_recently = event_type == 1;
		if (object->parent_index != NONE)
		{
			s_slot_object_view *parent = object_get(object->parent_index);
			if (unit && parent->type == 1)
			{
				state->vehicle_index = ai_resolve_vehicle_parent(((s_slot_object_view *)unit)->parent_index);
				state->is_vehicle_gunner = *(long *)((byte *)parent + 0x24c) == object_index || ((s_slot_object_view *)unit)->type == 15;
				state->drives_collision_hazard = *(long *)((byte *)parent + 0x248) == object_index && vehicle_is_ai_collision_hazard(state->vehicle_index);
			}
			else if ((1 << parent->type) & 3)
			{
				state->excluded_object_index = object->parent_index;
			}
		}
		if (path_can_use_ground_contact(object_index))
			path_get_target_location(object_index, (s_location_target_view *)state);
		else
			state->is_path_location_valid = false;
		s_slot_object_view *root = object_get(object_get_root(object_index));
		switch ((char)root->type)
		{
		case 0:
			state->is_flying = *((byte *)root + 0x3dc) == 2;
			break;
		case 1:
			state->is_flying = ((*(dword *)(g_tag_instances[root->tag_index & 0xffff].bytes + 0x1ec) >> 12) & 1) != 0;
			break;
		case 12:
			state->is_flying = *((byte *)root + 0x17c) == 2;
			break;
		default:
			state->is_flying = false;
			break;
		}
		bool is_body_depleted = ((*((byte *)object + 0x10a) >> 2) & 1) != 0;
		state->has_just_died = is_body_depleted && state->has_depleted_body == 0;
		state->has_depleted_body = is_body_depleted;
		bool below_combat_stance = false;
		bool is_in_combat;
		bool runs_combat_behavior;
		if (controlling_actor_index == NONE)
		{
			is_in_combat = false;
			runs_combat_behavior = !is_body_depleted;
		}
		else
		{
			below_combat_stance = actor_get(controlling_actor_index)->activity_mode < 4;
			is_in_combat = actor_is_engaged_in_combat(controlling_actor_index);
			runs_combat_behavior = actor_behavior_find_level(controlling_actor_index, 14) != NONE;
		}
		state->is_below_combat_stance = below_combat_stance;
		state->has_combat_behavior = runs_combat_behavior;
		state->is_engaged_in_combat = is_in_combat;
		state->sample_ticks = current_time;
	}
	return updated;
}

void actor_on_prop_noticed(long actor_index, long prop_ref_index, bool is_new);

// Marks a prop as perceived, raises its tracking priority to the given or the shared one and starts to
// track an enemy. If the actor did not perceive the prop before, it is examined at once and the actor
// reacts to it. Always returns true.
// @retail 0x25c230
bool __stdcall actor_notice_prop(long actor_index, long prop_ref_index, short priority)
{
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	s_ai_prop *prop = prop_get(datum->prop_index);
	datum->type = *(short *)((byte *)prop + 2);
	short shared_priority = *(short *)((byte *)prop + 0xc);
	datum->tracking_priority = priority > (shared_priority > datum->tracking_priority ? shared_priority : datum->tracking_priority) ? priority :
		(shared_priority > datum->tracking_priority ? shared_priority : datum->tracking_priority);
	bool was_unknown = datum->state == 0;
	bool was_perceived = datum->state >= 1 && datum->state <= 2;
	datum->state = 1;
	if (g_ai_prop_types_table[datum->type].tracking_mode == 2 && datum->tracking_index == NONE)
		prop_tracking_allocate(actor_index, prop_ref_index, datum->tracking_priority);
	if (!was_perceived)
	{
		prop_state_get_from_ref(datum)->has_perception_update = 1;
		if (prop->awareness_state <= 0 && g_ai_prop_types_table[*(short *)((byte *)prop + 2)].awareness_sharing_mode == 1)
		{
			prop->awareness_state = 1;
			prop_state_update_from_object(&prop->state, *(long *)((byte *)prop + 8), NONE, NULL);
		}
		s_prop_motion_sample motion;
		s_actor_perception_origin origin;
		prop_sample_object_motion(datum->object_index, (s_object_motion_view *)&motion);
		if (actor_get_perception_origin(actor_index, &origin, &motion.position))
			prop_ref_update_tracking(actor_index, prop_ref_index, &origin, &motion, false);
		actor_on_prop_noticed(actor_index, prop_ref_index, was_unknown);
	}
	return true;
}

void __stdcall prop_update_path_location(long prop_index);
void actor_set_alert_state(long actor_index, short mode);

// Reacts to the body of an ally at alert states below 3. The actor takes an enemy it knows of to be where
// the body lies, a player if there is one, else the last enemy of its list: the original compares distances
// but never keeps the best one. Without an enemy the actor goes to alert state 3. Either way it may visit
// the body (behavior 0x64) within the next two seconds.
// @retail 0x25b440
void __stdcall actor_on_finding_ally_body(long actor_index, long body_prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->alert_state >= 3)
		return;
	s_prop_datum *body = prop_ref_get(body_prop_ref_index);
	long enemy_prop_ref_index = NONE;
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	s_prop_datum *datum;
	while ((datum = actor_prop_iterator_advance(&iterator)) != NULL)
	{
		if (datum->type == 1)
		{
			if (prop_get(datum->prop_index)->is_player_controlled)
			{
				enemy_prop_ref_index = iterator.index;
				break;
			}
			if (datum->distance < 3.402823466e38f)
				enemy_prop_ref_index = iterator.index;
		}
	}
	if (enemy_prop_ref_index != NONE)
	{
		s_prop_datum *enemy = prop_ref_get(enemy_prop_ref_index);
		if (actor_update_object_knowledge(actor_index, enemy->object_index, 0, enemy_prop_ref_index, NONE, NONE))
		{
			s_actor_object_observation *body_state = prop_state_get_from_ref(body);
			s_actor_object_observation *enemy_state = prop_state_get_from_ref(enemy);
			if (body_state && enemy_state)
			{
				prop_update_path_location(body_prop_ref_index);
				*(point3f *)((byte *)enemy_state + 0x30) = *(point3f *)((byte *)body_state + 0x30);
				enemy_state->position = body_state->position;
				*(long *)((byte *)enemy_state + 0x28) = *(long *)((byte *)body_state + 0x28);
				*(long *)((byte *)enemy_state + 0x2c) = *(long *)((byte *)body_state + 0x2c);
				enemy_state->sector_index = body_state->sector_index;
				*(s_path_node_position *)&enemy_state->path_point = *(s_path_node_position *)&body_state->path_point;
				long combat_request_ticks = real_to_long(g_game_time_globals->ticks_per_second * 2.f);
				actor_behavior_queue_request(actor_index, 0x64, (short)combat_request_ticks, 3, 0xe, 0x51, 3);
				return;
			}
		}
	}
	actor_set_alert_state(actor_index, 3);
	long default_request_ticks = real_to_long(g_game_time_globals->ticks_per_second * 2.f);
	actor_behavior_queue_request(actor_index, 0x64, (short)default_request_ticks, 3, 0x68, NONE, 0);
}

long pathfinding_get_current_block(void);
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, long unused);

PRIVATE inline void actor_projectile_scale_velocity(vector3f const *vector, real scale, vector3f *out)
{
	out->i = vector->i * scale;
	out->j = vector->j * scale;
	out->k = vector->k * scale;
}

// Calls out a visible projectile (line 6). If a known enemy fired it and the actor has not noticed that
// enemy, or not perceived it for three seconds, the enemy is taken to be where the projectile is now. The
// search for it then goes back along the flight, unless the projectile is attached to something.
// @retail 0x25b6b0
void actor_on_projectile_noticed(long actor_index, long prop_ref_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	long projectile_index = datum->object_index;
	s_slot_object_view *projectile = object_get(projectile_index);
	if (projectile->type == 5 && datum->visual_detection_level > 0 && actor_get(actor_index)->unit_index != NONE)
		vocalization_request(6, actor_get(actor_index)->unit_index, projectile_index, NONE, NONE, NULL);
	if (projectile->type == 5)
	{
		long shooter_index = *(long *)((byte *)projectile + 0xc8);
		if (shooter_index != NONE && object_try_get(shooter_index, NONE) &&
			game_is_team_hostile(actor->team, *(short *)((byte *)projectile + 0xc2)))
		{
			long shooter_prop_ref_index = actor_resolve_object_prop(shooter_index, actor_index, false);
			if (shooter_prop_ref_index != NONE)
			{
				s_prop_datum *shooter_datum = prop_ref_get(shooter_prop_ref_index);
				s_prop_tracking_view *shooter_view = prop_view_get_from_node((s_prop_node *)shooter_datum);
				bool is_out_of_date;
				if (shooter_datum->state < 1)
					is_out_of_date = true;
				else if (!shooter_view)
					is_out_of_date = false;
				else
					is_out_of_date = *(long *)((byte *)shooter_view + 0xc) + 3 * g_game_time_globals->ticks_per_second < g_game_time_globals->game_time;
				if (is_out_of_date)
				{
					if (actor_update_object_knowledge(actor_index, shooter_index, 0, shooter_prop_ref_index, NONE, NONE))
					{
						s_actor_object_observation *shooter_state = prop_state_get_from_ref(shooter_datum);
						if (shooter_state)
						{
							point3f projectile_position;
							object_get_world_position(projectile_index, &projectile_position);
							*(point3f *)((byte *)shooter_state + 0x30) = projectile_position;
							shooter_state->position = projectile_position;
							s_slot_object_view *root = object_get(object_get_root(projectile_index));
							*(s_location *)((byte *)shooter_state + 0x28) = *(s_location const *)((byte *)root + 0x28);
							s_path_node_position ground_point;
							shooter_state->sector_index = path_find_sector_below(&projectile_position, &ground_point, pathfinding_get_current_block());
							*(s_path_node_position *)&shooter_state->path_point = ground_point;
						}
						if (shooter_view && projectile->parent_index == NONE)
						{
							actor_projectile_scale_velocity(&projectile->velocity, -1.f, &shooter_view->search_direction);
							shooter_view->search_direction.k = 0.f;
							vector3f_normalize_get_length(&shooter_view->search_direction);
						}
					}
				}
			}
		}
	}
}

bool prop_has_strong_actor(long node_index);
bool prop_has_powerful_weapon(long node_index);
void clump_record_enemy_sighting(long prop_index, long clump_index, bool immediate, bool *available, bool *first, bool *notify);

// Reacts to the sight of a prop. The first sight of an ally's body starts a visit to it. The first sight of
// an enemy is recorded in the clump and may be called out: line 0xb for a powerful weapon, 6 for a unit in
// a seat, 0xa for the first enemy of the clump, 7 for a strong character, else 6. A tracked prop seen again
// gets a look of two seconds. The sight of a player sets bit 3 of the squad's flags.
// @retail 0x25b120
void __stdcall actor_on_prop_sighted(long actor_index, long prop_ref_index, bool is_new)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	s_actor_object_observation *state = prop_state_get_from_ref(datum);
	s_prop_tracking_view *view = prop_ref_view(datum);
	s_ai_prop *prop = prop_get(datum->prop_index);
	if (view && view->first_seen_time == NONE)
	{
		view->first_seen_time = g_game_time_globals->game_time;
		is_new = true;
	}
	if (prop->is_player_controlled && actor->squad_index != NONE)
	{
		s_squad_datum *squad = squad_get(actor->squad_index);
		*(word *)((byte *)squad + 2) |= 8;
	}
	if (is_new)
	{
		if (datum->type == 7)
		{
			actor_on_finding_ally_body(actor_index, prop_ref_index);
			return;
		}
		bool is_seated = false;
		/* From here on is_new tells whether the enemy has a powerful weapon. */
		is_new = false;
		bool is_strong = false;
		if (datum->type == 1 && ((1 << object_header_get(datum->object_index)->type) & 3) &&
			object_get(datum->object_index)->seat_index != NONE)
		{
			is_seated = true;
		}
		else if (!prop_get(datum->prop_index)->is_player_controlled)
		{
			if (datum->type == 1 && prop_has_strong_actor(prop_ref_index))
				is_strong = true;
			else if (datum->type == 1 && state->vehicle_index == NONE && prop_has_powerful_weapon(prop_ref_index))
				is_new = true;
			else if (actor->alert_state >= 6)
				return;
		}
		bool is_enemy, is_first, should_announce;
		clump_record_enemy_sighting(datum->prop_index, actor->clump_object_index, is_strong || is_new, &is_enemy, &is_first, &should_announce);
		if (is_enemy && !prop_state_get_from_ref(datum)->has_depleted_body && should_announce)
		{
			if (is_new && ai_dialogue_request_actor_line(0xb, actor_index, NULL, datum->object_index, NONE))
				return;
			if (is_seated)
				ai_dialogue_request_actor_line(6, actor_index, NULL, datum->object_index, NONE);
			else if (is_first)
				ai_dialogue_request_actor_line(0xa, actor_index, NULL, datum->object_index, NONE);
			else if (is_strong)
				ai_dialogue_request_actor_line(7, actor_index, NULL, datum->object_index, NONE);
			else
				ai_dialogue_request_actor_line(6, actor_index, NULL, datum->object_index, NONE);
		}
	}
	else if (view)
	{
		s_actor_prop_view *look_override = (s_actor_prop_view *)actor;
		if (look_override->override_priority <= 0)
		{
			look_override->override_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.f);
			look_override->override_direction_type = 1;
			look_override->override_target_index = prop_ref_index;
			look_override->override_priority = 0;
		}
		actor_announce_target_reacquired(actor_index, prop_ref_index);
	}
}

void *actor_get_character_situation_entry(long actor_index);

// Chooses the reaction to a prop that the actor has noticed: a new projectile, something it sees, or
// something it does not see, at which it looks for one second. A new enemy closer than the distance in the
// character's situation settings is a surprise of level 3.
// @retail 0x25ae40
void actor_on_prop_noticed(long actor_index, long prop_ref_index, bool is_new)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_datum *datum = prop_ref_get(prop_ref_index);
	if (is_new && datum->type == 3)
		actor_on_projectile_noticed(actor_index, prop_ref_index);
	else if (datum->visual_detection_level > 0)
		actor_on_prop_sighted(actor_index, prop_ref_index, is_new);
	else
	{
		s_actor_prop_view *look_override = (s_actor_prop_view *)actor;
		if (look_override->override_priority <= 0)
		{
			look_override->override_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
			look_override->override_direction_type = 1;
			look_override->override_target_index = prop_ref_index;
			look_override->override_priority = 0;
		}
	}
	if (datum->type == 1 && is_new)
	{
		byte *settings = (byte *)actor_get_character_situation_entry(actor_index);
		if (settings && *(real *)(settings + 0x30) > datum->distance)
		{
			vector3f to_prop;
			vector3d_from_points3d(&actor->position, &prop_state_get_from_ref(datum)->position, &to_prop);
			actor_raise_surprise_level(3, actor_index, prop_ref_index, &to_prop);
		}
	}
}

// Reacts to gunfire and ends the close approach of the listener. It learns where a hostile shooter is. A
// friendly one gives away its target instead: what a player shot at in the last three seconds, or the
// target of an actor at alert state 6 or more. source_index is the actor that fired, or NONE.
// @retail 0x25bcf0
void actor_on_hearing_gunfire(long listener_index, long prop_ref_index, long source_index)
{
	s_prop_datum *datum = NULL;
	if (prop_ref_index != NONE)
		datum = prop_ref_get(prop_ref_index);
	actor_get(listener_index)->is_close_approach_enabled = false;
	if (datum && prop_get(datum->prop_index)->is_hostile)
	{
		actor_update_object_knowledge(listener_index, datum->object_index, 2, prop_ref_index, NONE, NONE);
		return;
	}
	s_actor_view *shooter_actor = NULL;
	if (source_index != NONE)
		shooter_actor = actor_get(source_index);
	s_slot_object_view *shooter;
	if (datum)
		shooter = object_get(datum->object_index);
	else if (shooter_actor)
		shooter = object_get(shooter_actor->unit_index);
	else
		return;
	if (shooter)
	{
		if (shooter->player_index != NONE)
		{
			byte *player = g_player_records->data + (shooter->player_index & 0xffff) * 0x21c;
			if (*(long *)(player + 0x174) != NONE &&
				*(long *)(player + 0x178) + real_to_long(g_game_time_globals->ticks_per_second * 3.f) >= g_game_time_globals->game_time)
			{
				s_object_header_view *target_header = object_header_get(*(long *)(player + 0x174));
				if ((1 << target_header->type) & 3)
				{
					s_slot_object_view *unit = (s_slot_object_view *)target_header->object;
					s_actor_view *actor = actor_get(listener_index);
					if (game_is_team_hostile(actor->team, unit->team))
						actor_update_object_knowledge(listener_index, *(long *)(player + 0x174), 2, NONE, NONE, NONE);
				}
			}
		}
		else if (shooter->actor_index != NONE)
		{
			long shooter_index = shooter->actor_index;
			if (!shooter_actor)
				shooter_actor = actor_get(shooter_index);
			if (shooter_actor->alert_state >= 6 && shooter_actor->prop_index != NONE)
			{
				long target_prop_ref_index = shooter_actor->prop_index;
				actor_update_object_knowledge(listener_index, prop_ref_get(target_prop_ref_index)->object_index, 2, NONE, shooter_index, target_prop_ref_index);
			}
		}
	}
}
