// @flags /O2 /arch:SSE /Gr
/* AI_EVENT_DISPATCH.CPP: the clusters an event in one cluster reaches (with
   event_dispatch_group's 0x1fbac0..0x1fc210) */

#include "base_definitions.h"
#include "globals.h"
#include "sound_cluster_audibility.h"
#include "prop_tracking_samples.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "ai_clumps.h"
#include <string.h>

/* the clusters near the last cluster asked about, one bit each */
dword g_ai_event_audible_clusters[0x10];
extern short g_ai_event_audible_source_cluster; /* ai.cpp resets it */

#define MACRO_46A44D(count) (((count) + 31) >> 5)
#define BIT_VECTOR_SIZE_IN_BYTES(count) (4 * MACRO_46A44D(count))

/* the clusters that hear the cluster: not cut off from it, and nearer than
   40 world units */
// @retail 0x1fb940
dword *ai_event_get_audible_clusters(short cluster_index)
{
	if (cluster_index != g_ai_event_audible_source_cluster)
	{
		s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
		short i;

		memset(g_ai_event_audible_clusters, 0, BIT_VECTOR_SIZE_IN_BYTES(bsp->cluster_count));
		for (i = 0; i < bsp->cluster_count; i++)
		{
			if (!sound_cluster_pair_is_blocked(bsp, cluster_index, i) && sound_cluster_pair_distance(bsp, cluster_index, i) < 40.0f)
				g_ai_event_audible_clusters[i >> 5] |= 1 << (i & 31);
		}
		g_ai_event_audible_source_cluster = cluster_index;
	}

	return g_ai_event_audible_clusters;
}

struct s_perception_origin_view;
struct s_joint_header;

short actor_rate_audibility(long actor_index, s_perception_origin_view const *origin, point3f const *point,
	s_location const *location, short type, short mode);
bool game_is_team_hostile(short team_a, short team_b);
bool __stdcall actor_update_object_knowledge(long actor_index, long object_index, long type,
	long prop_index, long unknown, long unknown2);
void joint_on_invitation_event(long actor_index, s_joint_header const *behavior);
void actor_on_ally_death(long actor_index, long other_index, long prop_index);

// Checks whether an actor other than the source can hear an event from its location.
// @retail 0x1fba10
bool ai_event_actor_can_hear(long actor_index, long source_index, s_location const *location,
	s_ai_unit_event const *event, dword const *clusters, point3f const *point)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor_index != source_index && actor->receives_updates && (*(short *)((byte *)actor + 0x254)) != NONE &&
		*(short *)((byte *)actor + 0x3e) == g_scenario_loaded_structure)
	{
		if (!clusters || (clusters[(*(short *)((byte *)actor + 0x254)) >> 5] & (1 << ((*(short *)((byte *)actor + 0x254)) & 31))))
		{
			s_actor_perception_origin origin;
			if (actor_get_perception_origin(actor_index, &origin, point))
				result = actor_rate_audibility(actor_index, (s_perception_origin_view const *)&origin,
					point, location, event->sound_type, 0) >= 1;
		}
	}
	return result;
}

struct s_actor_event_request
{
	long type;
	long unknown4;
	long target_index;
};

// Responds to target reports, invitations to joint behaviors and notifications of a nearby death.
// @retail 0x1fc160
bool ai_event_apply_message(long actor_index, long source_index, s_actor_event_request const *request)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (!game_is_team_hostile(actor_get(actor_index)->team, actor->team))
	{
		switch (request->type)
		{
		case 1:
			result = false;
			break;
		case 2:
			result = true;
			break;
		case 3:
			actor_update_object_knowledge(actor_index, request->target_index, NONE, NONE, NONE, NONE);
			result = true;
			break;
		case 4:
			result = true;
			break;
		case 5:
			joint_on_invitation_event(actor_index, (s_joint_header const *)&request->target_index);
			result = true;
			break;
		case 6:
			actor_on_ally_death(actor_index, source_index, NONE);
			result = true;
			break;
		}
	}
	return result;
}

long actor_resolve_object_prop(long object_index, long actor_index, bool create);
void actor_look_at_contact(long actor_index, long prop_index);

// Updates the prop for a unit in physical contact and asks the actor to look at it.
// @retail 0x1fc210
void __stdcall ai_event_on_unit_contact(long object_index, long actor_index)
{
	long prop_index = actor_resolve_object_prop(object_index, actor_index, false);
	if (prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(prop_index);
		s_actor_object_observation *state = (s_actor_object_observation *)prop_node_state(node);
		short *counter = (short *)((byte *)node + 0x1c);
		if (*counter == NONE || *counter <= 0)
		{
			*counter = 0;
			*(short *)((byte *)node + 0x1e) = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
		}
		actor_update_object_knowledge(actor_index, object_index, 4, prop_index, NONE, NONE);
		s_prop_view_fields *view = prop_node_view(node);
		if (view)
			*(short *)((byte *)view + 4) = 3;
		actor_look_at_contact(actor_index, prop_index);
		node->perception_priority = 3;
		node->visibility = 3;
		state->has_perception_update = true;
	}
}

struct s_event_squad
{
	byte unknown0[2];
	char flags;
	byte unknown3[0x98 - 3];
};

void actor_look_at_event_source(long actor_index, long object_index);
void actor_on_projectile_detonation(long actor_index, long prop_index);
void actor_on_hearing_gunfire(long actor_index, long prop_index, long source_index);

// Applies the event to an eligible actor, updating prop awareness or passing along a message.
// @retail 0x1fbff0
void ai_event_deliver_to_actor(long actor_index, long source_index, long object_index, long prop_index,
	s_ai_unit_event const *event)
{
	long const *prop_reference = &prop_index;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = NULL;

	if (*prop_reference != NONE)
		node = prop_node_get(*prop_reference);
	bool blocked = false;
	if (actor->squad_index != NONE)
	{
		s_event_squad *squad = (s_event_squad *)(g_squads->data +
			(actor->squad_index & 0xffff) * sizeof(s_event_squad));
		blocked = (bool)(((dword)squad->flags >> 1) & 1);
	}
	if (actor->receives_updates && !blocked && *(short *)((byte *)actor + 0x3e) == g_scenario_loaded_structure)
	{
		switch (event->stimulus_kind)
		{
		case 0:
			ai_event_apply_message(actor_index, source_index, (s_actor_event_request const *)&event->data);
			break;
		case 1:
			if (node)
			{
				s_actor_object_observation *state = (s_actor_object_observation *)prop_node_state(node);
				s_prop_view_fields *view = prop_node_view(node);
				node->perception_priority = 3;
				state->has_fired_recently = true;
				state->has_perception_update = true;
				if (view)
					*(short *)((byte *)view + 2) = 3;
				short *counter = (short *)((byte *)node + 0x1c);
				if (*counter == NONE || *counter <= 1)
				{
					*counter = 1;
					*(short *)((byte *)node + 0x1e) = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
				}
			}
			actor_on_hearing_gunfire(actor_index, *prop_reference, source_index);
			break;
		case 2:
			break;
		case 3:
			actor_on_projectile_detonation(actor_index, object_index);
			break;
		case 4:
			actor_look_at_event_source(actor_index, object_index);
			break;
		}
	}
}

bool __stdcall game_allegiance_apply_team_provocation(short team_a, short team_b, short incident_type);
point3f *object_get_world_position(long object_index, point3f *result);
long object_get_root(long object_index);

// Routes an event through a clump using its prop listeners or member list, or reports a team incident.
// @retail 0x1fbe00
void __stdcall ai_event_notify_clump(long clump_index, long source_index, long object_index,
	bool filter, dword const *clusters, s_ai_unit_event const *event)
{
	s_actor_clump *clump = element_502420_get(clump_index);
	s_object_header_view *local_0 = (s_object_header_view *)g_object_headers->data;
	s_slot_object_view *object = (s_slot_object_view *)local_0[object_index & 0xffff].object;
	if (event->stimulus_kind == 0 && (event->data.message_type - 1) == 0)
	{
		game_allegiance_apply_team_provocation(*(short const *)((byte const *)event + 0xc),
			*(short const *)((byte const *)event + 0xe),
			*(short const *)((byte const *)event + 0x10));
		return;
	}

	point3f position;
	object_get_world_position(object_index, &position);
	s_location const *location = (s_location const *)((byte *)object + 0x28);
	if (object->parent_index != NONE)
		location = (s_location const *)((byte *)(s_slot_object_view *)local_0[object_get_root(object_index) & 0xffff].object + 0x28);

	long prop_index = clump_find_object_prop(clump_index, object_index);
	if (prop_index != NONE)
	{
		s_clump_prop *prop = (s_clump_prop *)(g_props->data +
			(prop_index & 0xffff) * sizeof(s_clump_prop));
		if (!*(byte *)((byte *)prop + 0x26))
		{
			long node_index = prop->first_node;
			while (node_index != NONE)
			{
				s_clump_node *node = (s_clump_node *)prop_node_get(node_index);
				long actor_index = node->actor_index;
				if (actor_get(actor_index)->receives_updates &&
					(!filter || ai_event_actor_can_hear(actor_index, source_index, location, event, clusters, &position)))
					ai_event_deliver_to_actor(node->actor_index, source_index, object_index, node_index, event);
				node_index = node->next;
			}
		}
	}
	else
	{
		struct actor_step
		{
			static inline s_actor_view *next(long *next_index, long *current_index)
			{
				long index = *next_index;
				if (index == NONE)
					return NULL;
				s_actor_view *actor = actor_get(index);
				*current_index = index;
				*next_index = actor->next_index;
				return actor;
			}
		};
		long next_index = clump->first_actor_index;
		long current_index;
		s_actor_view *actor;
		while ((actor = actor_step::next(&next_index, &current_index)) != NULL)
		{
			if (actor->receives_updates &&
				(!filter || ai_event_actor_can_hear(current_index, source_index, location, event, clusters, &position)))
				ai_event_deliver_to_actor(current_index, source_index, object_index, NONE, event);
		}
	}
}

// ai_event_dispatch (below) is live in every build with the signature retail reads, (long actor_index, long unit_index, short mode,
// bool filter, event), in all declarations (ai_unit_death.cpp, 1ca130, 1ca690, 1fb7e0, 20d570); its callers no longer cast.
// The body closes the call cycle ai_dialogue_request_actor_line -> ai_event_dispatch -> ai_event_deliver_to_actor -> ai_event_apply_message -> actor_update_object_knowledge -> actor_announce_heard_prop -> ai_dialogue_request_actor_line; the link's
// walk entered it at ai_dialogue_request_actor_line, which then took /Gr's default convention and cost its callers (#578, r182/r184). It is now
// listed first in tools/build.py's ENTRY_FIRST, so the walk enters the cycle here. MATCH: plain forms of mode 1's second
// read of the actor's clump (separate ifs, a local, a bool, a ternary, a switch, casts, helpers) all keep the tested value.
#include "player_queries.h"
#include "object_queries.h"
#include <math.h>

s_ai_player *ai_player_get(long player_index);
void flock_on_nearby_event(point3f const *point);

/* the clumps an event reaches: a data iteration over g_clumps that runs only
   while the ai is active */
struct s_clump_walk
{
	s_data_datum_iterator iterator;
	long clump_index;
};

static inline void clump_walk_begin(s_clump_walk *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->iterator.data = g_clumps;
		iterator->iterator.index = NONE;
		iterator->iterator.datum_index = NONE;
	}
}

static inline s_actor_clump *clump_walk_step(s_clump_walk *iterator)
{
	s_actor_clump *clump = NULL;

	if (g_ai_shared_state->active)
	{
		if (data_datum_iterator_next(&iterator->iterator))
			clump = (s_actor_clump *)iterator->iterator.datum;
		iterator->clump_index = iterator->iterator.datum_index;
	}
	return clump;
}

/* a unit (and its actor, when it has one) makes an event: mode 0 tells the
   members of the event's joint, mode 1 the actor's own clump, mode 2 and up
   every clump within reach (30 units, 40 for events other than type 0, plus
   6), skipping clumps of other teams below mode 3. With filter set, only
   actors that can perceive the event from where they are hear it. */
// @retail 0x1fbac0
void __stdcall ai_event_dispatch(long actor_index, long unit_index, short mode, bool filter,
	s_ai_unit_event *event)
{
	s_object_header_view *headers = (s_object_header_view *)g_object_headers->data;
	s_slot_object_view *unit = (s_slot_object_view *)headers[unit_index & 0xffff].object;
	short team = NONE;
	s_actor_view *actor = NULL;
	point3f position;

	object_get_world_position(unit_index, &position);
	s_location const *location = (s_location const *)((byte *)unit + 0x28);
	if (unit->parent_index != NONE)
		location = (s_location const *)(headers[object_get_root(unit_index) & 0xffff].object + 0x28);

	if (actor_index != NONE)
	{
		actor = actor_get(actor_index);
		team = actor->team;
	}
	else if (unit->type == 0 && unit->player_index != NONE)
	{
		s_player_datum *player = (s_player_datum *)(g_player_records->data + (unit->player_index & 0xffff) * sizeof(s_player_datum));
		team = player->team;
	}

	if (event->stimulus_kind == 1 && unit->type == 0 && unit->player_index != NONE)
	{
		s_ai_player *ai_player = ai_player_get(unit->player_index);
		if (ai_player)
			ai_player->last_shot_time = g_game_time_globals->game_time;
	}

	dword const *clusters = NULL;
	if (filter && location->cluster_index != NONE)
		clusters = ai_event_get_audible_clusters(location->cluster_index);

	real radius = event->stimulus_kind == 0 ? 30.0f : 40.0f;

	if (mode == 0)
	{
		s_slot_target_list *joint = (s_slot_target_list *)element_502424_get(event->data.joint_index);
		for (long i = 0; i < 10; i++)
		{
			s_slot_target_entry *entry = &joint->entries[i];
			long member_index = entry->actor_index;
			if (member_index != NONE && entry->type == 0 &&
				(!filter || ai_event_actor_can_hear(member_index, actor_index, location, event, clusters, &position)))
				ai_event_deliver_to_actor(member_index, actor_index, unit_index, NONE, event);
		}
	}
	else if (mode == 1)
	{
		/* retail reads the actor's clump again for the call (volatile read); with the test's value
		   kept instead, the actor pointer loses its register to the headers */
		if (actor && actor->clump_object_index != NONE)
			ai_event_notify_clump(*(long volatile *)&actor->clump_object_index, actor_index, unit_index, filter, clusters, event);
	}
	else if (mode >= 2)
	{
		s_clump_walk iterator;
		s_actor_clump *clump;

		clump_walk_begin(&iterator);
		while ((clump = clump_walk_step(&iterator)) != NULL)
		{
			if (actor_index != NONE && mode < 3 && team != *(short *)((byte *)clump + 0x12) &&
				game_is_team_hostile(team, *(short *)((byte *)clump + 0x12)))
				continue;

			point3f const *center = (point3f const *)((byte *)clump + 4);
			real dx = position.x - center->x;
			real dy = position.y - center->y;
			real dz = position.z - center->z;
			if (sqrt(dx * dx + dy * dy + dz * dz) < radius + 6.0)
				ai_event_notify_clump(iterator.clump_index, actor_index, unit_index, filter, clusters, event);
		}
	}

	if (event->stimulus_kind == 3)
		flock_on_nearby_event(&position);
	else if (event->stimulus_kind == 1 && ((1 << unit->type) & 3) && unit->player_index != NONE)
		g_ai_shared_state->last_player_shot_time = g_game_time_globals->game_time;
}
