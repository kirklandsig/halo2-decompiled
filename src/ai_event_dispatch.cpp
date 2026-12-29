// @flags /O2 /arch:SSE /Gr
/* Routes shots, explosions and messages to actors and handles physical contact with units.
   Start at ai_event_dispatch near the end. The delivery mode selects the recipients.
   An optional hearing test filters out actors that cannot hear the event.
   A joint behavior is one that actors invite others to join.
   A clump is a group of teammates that share sightings. Contact goes directly to ai_event_on_unit_contact. */

#include "object_kinds.h"
#include "object_datum.h"
#include "unit_record.h"
#include "object_queries.h"
#include "player_queries.h"
#include "squads.h"
#include <math.h>
#include "base_definitions.h"
#include "props.h"
#include "actor_datum.h"
#include "globals.h"
#include "sound_cluster_audibility.h"
#include "prop_tracking_samples.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "ai_clumps.h"
#include <string.h>
#include "ai_event_dispatch.h"
#include "ai.h"
#include "actor_threat_assessment.h"
#include "game_allegiances.h"
#include "actor_object_knowledge.h"
#include "ai_joint_behaviors.h"
#include "actor_props.h"
#include "simulation_entity_create.h"
#include "scenario_flocks.h"

enum { k_squad_deaf_bit = 1 };

#define k_maximum_sound_path 40.0f
#define k_message_radius 30.0f
#define k_stimulus_radius 40.0f

/* A cluster is a region of the map. Each bit marks one that can hear events from
   g_ai_event_audible_source_cluster. The mask is reused until the source cluster changes
   or ai.cpp resets the source index. */
dword g_ai_event_audible_clusters[k_game_cluster_mask_words];

// Returns a shared bit mask of clusters that sound can reach from cluster_index.
// The path must be unblocked and shorter than 40 units. A different source cluster
// or a reset of the source index causes the next call to rebuild the mask.
// @retail 0x1fb940
dword *ai_event_get_audible_clusters(short cluster_index)
{
	if (cluster_index != g_ai_event_audible_source_cluster)
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		short listener_cluster;

		memset(g_ai_event_audible_clusters, 0, (long)sizeof(dword) *
			((bsp->cluster_count + k_cluster_bit_mask) >> k_cluster_word_shift));
		for (listener_cluster = 0; listener_cluster < bsp->cluster_count; listener_cluster++)
		{
			if (!sound_cluster_pair_is_blocked(bsp, cluster_index, listener_cluster) &&
				sound_cluster_pair_distance(bsp, cluster_index, listener_cluster) < k_maximum_sound_path)
				g_ai_event_audible_clusters[listener_cluster >> (long)k_cluster_word_shift] |=
					1 << (listener_cluster & (long)k_cluster_bit_mask);
		}
		g_ai_event_audible_source_cluster = cluster_index;
	}

	return g_ai_event_audible_clusters;
}

// Tests whether an actor can hear the event. The listener must receive updates, have a cluster in
// the loaded structure and differ from the source. A NULL clusters mask skips only the mask test.
// The actor still has to hear the sound.
// @retail 0x1fba10
bool ai_event_actor_can_hear(long actor_index, long source_actor_index, s_location const *location,
	s_ai_unit_event const *event, dword const *clusters, point3f const *point)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (actor_index != source_actor_index && actor->is_awake && actor->object_location.cluster_index != NONE &&
		actor->bsp_index == g_scenario_loaded_structure)
	{
		if (!clusters || (clusters[actor->object_location.cluster_index >> (long)k_cluster_word_shift] &
			(1 << (actor->object_location.cluster_index & (long)k_cluster_bit_mask))))
		{
			s_actor_perception_origin origin;
			if (actor_get_perception_origin(actor_index, &origin, point))
				result = actor_rate_audibility(actor_index, &origin,
					point, location, event->sound_type, _perception_full) >= _detection_faint;
		}
	}
	return result;
}

// Has an actor react to a message and returns whether it handled the message.
// The hostility test uses the listener's own team on both sides.
// Two message types count as handled without changing the actor.
// @retail 0x1fc160
bool ai_event_apply_message(long actor_index, long source_actor_index, s_ai_event_payload const *message)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (!game_is_team_hostile(actor_get(actor_index)->team, actor->team))
	{
		switch (message->message_type)
		{
		case _ai_message_team_incident:
			result = false;
			break;
		case _ai_message_handled_no_change_2:
			result = true;
			break;
		case _ai_message_report_object:
			actor_update_object_knowledge(actor_index, message->target_index, NONE, NONE, NONE, NONE);
			result = true;
			break;
		case _ai_message_handled_no_change_4:
			result = true;
			break;
		case _ai_message_joint_invitation:
			// The invitation header occupies the last 12 bytes of the message.
			joint_on_invitation_event(actor_index, &((s_joint_invitation_request const *)message)->invitation);
			result = true;
			break;
		case _ai_message_ally_death:
			actor_on_ally_death(actor_index, source_actor_index, NONE);
			result = true;
			break;
		}
	}
	return result;
}

// Treats contact as a close sighting and requests a look at the unit if the actor has
// a prop reference (its link to the group's record of the unit). A stronger event keeps its timer.
// @retail 0x1fc210
void __stdcall ai_event_on_unit_contact(long object_index, long actor_index)
{
	long prop_ref_index = actor_resolve_object_prop(object_index, actor_index, false);
	if (prop_ref_index != NONE)
	{
		s_prop_ref *node = prop_ref_get(prop_ref_index);
		s_actor_object_observation *observation = prop_observation_get_from_ref(node);
		short *recent_event_type = &node->recent_event_type;
		if (*recent_event_type == NONE || *recent_event_type <= _prop_event_contact)
		{
			*recent_event_type = _prop_event_contact;
			node->event_remaining_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
		}
		actor_update_object_knowledge(actor_index, object_index, _knowledge_contact, prop_ref_index, NONE, NONE);
		s_prop_tracking_view *tracking = prop_view_get_from_ref(node);
		if (tracking)
			tracking->event_detection_level = _detection_high;
		actor_look_at_contact(actor_index, prop_ref_index);
		node->detection_level = _detection_high;
		node->visual_detection_level = _detection_high;
		observation->has_perception_update = true;
	}
}

// Has an awake actor in the loaded structure react to an event unless its squad is deaf.
// Deaf squads ignore even unfiltered messages. A projectile impact alone causes no reaction here.
// @retail 0x1fbff0
void ai_event_deliver_to_actor(long actor_index, long source_actor_index, long object_index, long prop_ref_index,
	s_ai_unit_event const *event)
{
	// Taking the address preserves the argument passing for the gunfire callback.
	long const *prop_reference = &prop_ref_index;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_ref *node = NULL;

	if (*prop_reference != NONE)
		node = prop_ref_get(*prop_reference);
	// Deaf squads ignore even messages that bypass the hearing test.
	// Keep pool lookups written out for the original compiler. The low 16 bits select a slot.
	bool blocked = false;
	if (actor->squad_index != NONE)
	{
		s_squad_datum *squad = (s_squad_datum *)(g_squads->data +
			(actor->squad_index & k_record_pool_index_mask) * sizeof(s_squad_datum));
		blocked = (bool)(((dword)squad->signed_flags_low >> (long)k_squad_deaf_bit) & 1);
	}
	if (actor->is_awake && !blocked && actor->bsp_index == g_scenario_loaded_structure)
	{
		switch (event->stimulus_kind)
		{
		case _ai_stimulus_message:
			ai_event_apply_message(actor_index, source_actor_index, &event->data);
			break;
		case _ai_stimulus_gunfire:
			if (node)
			{
				s_actor_object_observation *observation = prop_observation_get_from_ref(node);
				s_prop_tracking_view *tracking = prop_view_get_from_ref(node);
				node->detection_level = _detection_high;
				observation->has_fired_recently = true;
				observation->has_perception_update = true;
				if (tracking)
					tracking->auditory_detection_level = _detection_high;
				// A stronger event keeps its own timer.
				short *recent_event_type = &node->recent_event_type;
				if (*recent_event_type == NONE || *recent_event_type <= _prop_event_fired)
				{
					*recent_event_type = _prop_event_fired;
					node->event_remaining_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second);
				}
			}
			// Gunfire ends a close approach even without a known shooter.
			actor_on_hearing_gunfire(actor_index, *prop_reference, source_actor_index);
			break;
		case _ai_stimulus_projectile_impact:
			break;
		case _ai_stimulus_detonation:
			actor_on_projectile_detonation(actor_index, object_index);
			break;
		case _ai_stimulus_look_at_source:
			actor_look_at_event_source(actor_index, object_index);
			break;
		}
	}
}

// Delivers an event to awake members of a clump, a group of actors that share targets.
// If the clump has a record (prop) for the source, only actors linked to it qualify.
// An ignored prop excludes everyone. Remaining listeners may still have to pass a hearing test.
// Team incidents go straight to the allegiance system, before any hearing test.
// @retail 0x1fbe00
void __stdcall ai_event_notify_clump(long clump_index, long source_actor_index, long object_index,
	bool test_hearing, dword const *clusters, s_ai_unit_event const *event)
{
	s_clump *clump = clump_get_by_index(clump_index);
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_common_datum *object = headers[object_index & k_record_pool_index_mask].object;
	if (event->stimulus_kind == _ai_stimulus_message && (event->data.message_type - (long)_ai_message_team_incident) == 0)
	{
		game_allegiance_apply_team_provocation(event->data.attacker_team, event->data.victim_team,
			event->data.incident_type);
		return;
	}

	point3f position;
	object_get_world_position(object_index, &position);
	s_location const *location = &object->location;
	if (object->parent_index != NONE)
		location = &headers[object_get_root(object_index) & k_record_pool_index_mask].object->location;

	// A known but ignored source never falls back to a clump broadcast.
	long prop_index = clump_find_object_prop(clump_index, object_index);
	if (prop_index != NONE)
	{
		s_ai_prop *prop = (s_ai_prop *)(g_props->data +
			(prop_index & k_record_pool_index_mask) * sizeof(s_ai_prop));
		if (!prop->ignored_flag)
		{
			long node_index = prop->first_ref_index;
			while (node_index != NONE)
			{
				// The original uses this lookup. The full record exposes next_for_prop.
				s_prop_ref *node = (s_prop_ref *)prop_node_get(node_index);
				long actor_index = node->actor_index;
				if (actor_get(actor_index)->is_awake &&
					(!test_hearing || ai_event_actor_can_hear(actor_index, source_actor_index, location, event, clusters, &position)))
					ai_event_deliver_to_actor(node->actor_index, source_actor_index, object_index, node_index, event);
				node_index = node->next_for_prop;
			}
		}
	}
	else
	{
		// With no prop, follow the clump's member list instead.
		struct s_actor_step
		{
			static inline s_actor_view *next(long *next_index, long *current_index)
			{
				long index = *next_index;
				if (index == NONE)
					return NULL;
				s_actor_view *actor = actor_get(index);
				*current_index = index;
				*next_index = actor->next_clump_actor_index;
				return actor;
			}
		};
		long next_index = clump->first_actor_index;
		long current_index;
		s_actor_view *actor;
		while ((actor = s_actor_step::next(&next_index, &current_index)) != NULL)
		{
			if (actor->is_awake &&
				(!test_hearing || ai_event_actor_can_hear(current_index, source_actor_index, location, event, clusters, &position)))
				ai_event_deliver_to_actor(current_index, source_actor_index, object_index, NONE, event);
		}
	}
}

// Starts a walk over the clump pool if the AI is active.
static inline void clump_walk_begin(s_clump_datum_walk *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->iterator.data = g_clumps;
		iterator->iterator.index = NONE;
		iterator->iterator.datum_index = NONE;
	}
}

// Returns the next clump, or NULL at the end or while the AI is off.
static inline s_clump *clump_walk_step(s_clump_datum_walk *iterator)
{
	s_clump *clump = NULL;

	if (g_ai_shared_state->active)
	{
		if (data_datum_iterator_next(&iterator->iterator))
			clump = (s_clump *)iterator->iterator.datum;
		iterator->clump_index = iterator->iterator.datum_index;
	}
	return clump;
}

// Deliver to invitees, the sender's clump or nearby clumps. Only an actor sender
// can exclude hostile clumps from a nearby broadcast.
// @retail 0x1fbac0
void __stdcall ai_event_dispatch(long actor_index, long source_object_index, short dispatch_mode, bool test_hearing,
	s_ai_unit_event *event)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_unit_record *source_object =
		(s_unit_record *)headers[source_object_index & k_record_pool_index_mask].object;
	short team = NONE;
	s_actor_view *actor = NULL;
	point3f position;

	// An attached source uses its own position and the root object's cluster.
	object_get_world_position(source_object_index, &position);
	s_location const *location = &source_object->location;
	if (source_object->parent_index != NONE)
		location = &headers[object_get_root(source_object_index) & k_record_pool_index_mask].object->location;

	// Only units have a controlling player. Other sources use just the common object fields.
	// The player's team found here goes unused. Only an actor sender tests clumps for hostility below.
	// A biped's shot updates its player's timer before the hearing test.
	if (actor_index != NONE)
	{
		actor = actor_get(actor_index);
		team = actor->team;
	}
	else if (source_object->object_type == _object_kind_biped && source_object->controlling_player != NONE)
	{
		s_player_datum *player = (s_player_datum *)(g_player_records->data +
			(source_object->controlling_player & k_record_pool_index_mask) * sizeof(s_player_datum));
		team = player->team;
	}

	if (event->stimulus_kind == _ai_stimulus_gunfire && source_object->object_type == _object_kind_biped && source_object->controlling_player != NONE)
	{
		s_ai_player *ai_player = ai_player_get(source_object->controlling_player);
		if (ai_player)
			ai_player->last_shot_time = g_game_time_globals->game_time;
	}

	// All listeners share the same coarse cluster test.
	dword const *clusters = NULL;
	if (test_hearing && location->cluster_index != NONE)
		clusters = ai_event_get_audible_clusters(location->cluster_index);

	real radius = event->stimulus_kind == _ai_stimulus_message ? k_message_radius : k_stimulus_radius;

	// Invited actors and the sender's clump bypass the center distance test.
	if (dispatch_mode == _ai_dispatch_invited)
	{
		// The entries of s_joint_control_view are the joint state's participants. They are read through it to match the
		// original's code.
		s_joint_control_view *joint = (s_joint_control_view *)joint_state_get(event->data.joint_index);
		for (long i = 0; i < k_maximum_joint_participants; i++)
		{
			s_joint_participant_view *entry = &joint->entries[i];
			long member_index = entry->actor_index;
			if (member_index != NONE && entry->status == _participant_invited &&
				(!test_hearing || ai_event_actor_can_hear(member_index, actor_index, location, event, clusters, &position)))
				ai_event_deliver_to_actor(member_index, actor_index, source_object_index, NONE, event);
		}
	}
	else if (dispatch_mode == _ai_dispatch_own_clump)
	{
		/* The clump is read a second time to match the original's code. */
		if (actor && actor->clump_index != NONE)
			ai_event_notify_clump(*(long volatile *)&actor->clump_index, actor_index, source_object_index, test_hearing, clusters, event);
	}
	else if (dispatch_mode >= _ai_dispatch_nearby_nonhostile)
	{
		// Allow for members up to one clump radius beyond the center.
		s_clump_datum_walk iterator;
		s_clump *clump;

		clump_walk_begin(&iterator);
		while ((clump = clump_walk_step(&iterator)) != NULL)
		{
			if (actor_index != NONE && dispatch_mode < _ai_dispatch_nearby_all && team != clump->team &&
				game_is_team_hostile(team, clump->team))
				continue;

			point3f const *center = &clump->center;
			real dx = position.x - center->x;
			real dy = position.y - center->y;
			real dz = position.z - center->z;
			if (sqrt(dx * dx + dy * dy + dz * dz) < radius + k_clump_outer_radius)
				ai_event_notify_clump(iterator.clump_index, actor_index, source_object_index, test_hearing, clusters, event);
		}
	}

	// Explosions disturb flocks and player shots update the global shot time even if no actor heard them.
	if (event->stimulus_kind == _ai_stimulus_detonation)
		flock_on_nearby_event(&position);
	else if (event->stimulus_kind == _ai_stimulus_gunfire &&
		((1 << source_object->object_type) & k_object_unit_mask) && source_object->controlling_player != NONE)
		g_ai_shared_state->last_player_shot_time = g_game_time_globals->game_time;
}
