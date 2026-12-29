// @flags /O2 /arch:SSE /Gr
// Actors searching for one object exchange investigation points and search directions.
// The exchange is a joint behavior shared by members of a clump, a group of nearby teammates.
// The clump keeps a shared record of the object (a prop). Each actor tracks its own sightings.
// The latest detection supplies the point. An earlier detection can supply the last nonzero direction.
// Start at actor_behavior_share_sightings_join to see how actors contribute reports.
// actor_behavior_share_sightings_evaluate ends the exchange and copies the results to each actor.

#include "actor_behavior.h"
#include "props.h"
#include "ai_joint_behaviors.h"
#include "data_array.h"
#include "actor_behavior_share_sightings.h"
#include "ai_clumps.h"
#include "x87_round.h"
#include "actor_behavior_command_script.h"

enum
{
	k_minimum_sighting_participants = 2,
	k_invitation_wait_seconds = 10,
	_dialogue_wait_for_sightings = 0x4d,
	_dialogue_join_exchange = 0x4e,
	_dialogue_report_sighting = 0x4f
};

#define k_sighting_invitation_seconds 150.0f
#define k_maximum_exit_delay_seconds 3.0f
#define k_no_sighting_time -1.0f

struct s_share_sightings_slot
{
	s_joint_behavior_state participation;
	short exit_delay_ticks;
	byte unknown1e[sizeof(s_slot) - 0x1e];
};
CHECK_OFFSET(s_share_sightings_slot, exit_delay_ticks, 0x1c);
CHECK_SIZE(s_share_sightings_slot, sizeof(s_slot));

// Where to look for the object: an investigation point with its place on the ground, and the mode that says
// whether to use that point or the last known position. One copy moves the whole record.
struct s_prop_sighting
{
	short search_mode;
	short investigation_cluster_index;
	long investigation_sector_index;
	s_path_node_position investigation_destination;
};

/* Groups the search fields of s_prop_tracking_view so a single copy transfers the sighting. */
struct s_sighting_view
{
	byte unknown00[0xc];
	long last_detection_time;
	byte unknown10[0x70 - 0x10];
	s_prop_sighting search_target;
	byte unknown88[0x94 - 0x88];
	vector3f search_direction;
};

CHECK_SIZE(s_prop_sighting, 0x18);
CHECK_OFFSET(s_sighting_view, search_target, 0x70);
CHECK_OFFSET(s_sighting_view, search_direction, 0x94);

// What the actors in one exchange share. The record lies over a joint_state. Some functions below read the same
// bytes through s_actor_joint_state. There object_index is target.partner_or_object_index and
// search_target.search_mode is target.search_mode.
// The sighting and direction have separate times because a newer report may have no direction.
struct s_shared_sighting_joint
{
	short salt;
	short state;
	joint_participant participants[k_maximum_joint_participants];
	byte unknown7c[0x80 - 0x7c];
	bool is_exchange_complete;
	bool has_announced_wait;
	byte unknown82[2];
	long object_index;
	long last_invitation_check_time;
	short invitation_wait_ticks;
	byte unknown8e[2];
	real last_detection_time;
	s_prop_sighting search_target;
	real search_direction_time;
	vector3f search_direction;
};

CHECK_SIZE(s_shared_sighting_joint, sizeof(joint_state));
CHECK_OFFSET(s_shared_sighting_joint, search_target, 0x94);

// Returns the index of the first exchange the actor joins or starts for this target, or NONE on failure.
// Each actor contributes what it knows and chooses how long to linger after the exchange.
// @retail 0x1b6120
long __stdcall actor_behavior_share_sightings_join(long actor_index, s_slot *slot)
{
	long joint_index = NONE;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node;

	if (actor->current_target_prop_ref_index != NONE)
	{
		node = prop_node_get(actor->current_target_prop_ref_index);
		s_sighting_view *view = (s_sighting_view *)prop_node_view(node);

		if (view)
		{
			s_slot_entry_iterator iterator;
			s_joint_invitation *entry;

			// Decline every unexpired sighting invitation except the first one accepted for this object.
			iterator.actor_index = actor_index;
			iterator.reference.block_or_type = _behavior_share_sightings;
			iterator.reference.entry_index = NONE;
			for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
			{
				s_reference invitation = iterator.reference;
				if (joint_index == NONE &&
					joint_state_get(entry->joint_index)->target.partner_or_object_index == node->object_index &&
					joint_accept_invitation(actor_index, invitation.entry_index, &((s_share_sightings_slot *)slot)->participation))
				{
					joint_index = entry->joint_index;
				}
				else
				{
					joint_decline(actor_index, invitation.entry_index);
				}
			}

			// Without a match the actor leads a new exchange.
			if (joint_index == NONE)
			{
				long allocated_index = joint_create(actor_index);
				if (allocated_index != NONE)
				{
					((s_share_sightings_slot *)slot)->participation.is_initiator = true;
					((s_share_sightings_slot *)slot)->participation.joint_index = allocated_index;
				}
				joint_index = allocated_index;
			}

			if (joint_index != NONE)
			{
				s_shared_sighting_joint *joint = (s_shared_sighting_joint *)joint_state_get(joint_index);

				if (((s_share_sightings_slot *)slot)->participation.is_initiator)
				{
					joint->is_exchange_complete = false;
					joint->has_announced_wait = false;
					joint->invitation_wait_ticks = 0;
					joint->object_index = node->object_index;
					joint->last_detection_time = k_no_sighting_time;
					joint->search_direction_time = k_no_sighting_time;
				}
				else if (clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
				{
					ai_dialogue_request_actor_line(_dialogue_join_exchange, actor_index, NULL, node->object_index, NONE);
				}

				// Compare position and direction independently.
				if (joint->last_detection_time == k_no_sighting_time ||
					(real)view->last_detection_time > joint->last_detection_time)
				{
					joint->last_detection_time = (real)view->last_detection_time;
					joint->search_target = view->search_target;
				}
				if (length_sq3f(&view->search_direction) > 0.0f)
				{
					if (joint->search_direction_time == k_no_sighting_time ||
						(real)view->last_detection_time > joint->search_direction_time)
					{
						joint->search_direction_time = (real)view->last_detection_time;
						joint->search_direction = view->search_direction;
					}
				}

				// Stagger departures so the group does not move off all at once.
				real random_fraction = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
				real delay_seconds = random_fraction * k_maximum_exit_delay_seconds;
				long delay_ticks = real_to_long(delay_seconds * g_game_time_globals->ticks_per_second);
				((s_share_sightings_slot *)slot)->exit_delay_ticks = (short)delay_ticks;
			}
		}
	}
	return joint_index;
}

// Returns the target's shared record, called a prop, so the caller can check for an earlier announcement.
// Passing the index to an inline function keeps its load ahead of the pool lookup.
inline s_ai_prop *prop_get_search_callout_view(long prop_index)
{
	return prop_get(prop_index);
}

// Decides how long the actor stays in the exchange. Returns continue while waiting for eligible invitees or
// counting down the exit delay, then NONE.
// Each actor takes the latest available sighting and direction when it leaves.
// The actor that ends the exchange skips its exit delay.
// @retail 0x1b6450
short __stdcall actor_behavior_share_sightings_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
	s_share_sightings_slot *state = (s_share_sightings_slot *)slot;
	s_shared_sighting_joint *joint = (s_shared_sighting_joint *)joint_state_get(state->participation.joint_index);

	bool finished = false;

	// Losing the shared object cancels even the individual exit delays.
	if (joint->object_index == NONE)
		finished = true;
	else if (joint->is_exchange_complete)
	{
		if (--state->exit_delay_ticks <= 0)
			finished = true;
	}
	else if (joint->last_invitation_check_time < g_game_time_globals->game_time)
	{
		// Only one member checks outstanding invitations per tick.
		bool waiting_for_reply = false;

		joint->last_invitation_check_time = g_game_time_globals->game_time;
		for (short i = 0; i < k_maximum_joint_participants; i++)
		{
			joint_participant *participant = &joint->participants[i];

			if (participant->actor_index != NONE && participant->status == _participant_invited)
			{
				s_actor_view *other = (s_actor_view *)record_pool_lookup(g_actors, participant->actor_index);

				// The invitee must still be able to share. The actor checking for replies must be awake.
				if (other && other->can_share_sightings && actor->is_awake)
				{
					waiting_for_reply = true;
					break;
				}
			}
		}

		// Announce a report once per prop, or keep waiting for replies.
		if (!waiting_for_reply)
		{
			s_prop_view_fields *view = prop_node_view(node);

			if (view && view->search_mode == _search_last_known_position &&
				clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
			{
				s_ai_prop *prop = prop_get_search_callout_view(node->prop_index);

				if (!prop->was_report_announced)
					prop->was_report_announced = ai_dialogue_request_actor_line(_dialogue_report_sighting, actor_index,
						NULL, joint->object_index, NONE);
			}
			finished = true;
		}
		else
		{
			if (joint->invitation_wait_ticks > k_invitation_wait_seconds * g_game_time_globals->ticks_per_second)
				finished = true;
			else
			{
				joint->invitation_wait_ticks++;
				if (joint->state == _joint_active && !joint->has_announced_wait &&
					clump_can_announce_search(node->prop_index, actor_index, actor->clump_index) &&
					ai_dialogue_request_actor_line(_dialogue_wait_for_sightings, actor_index, NULL, joint->object_index, NONE))
				{
					joint->has_announced_wait = true;
				}
			}
		}
	}

	// The member that closes the exchange can use the results immediately.
	if (finished)
	{
		result = g_actor_behavior_result_none;
		joint->is_exchange_complete = true;
		if (actor->current_target_prop_ref_index != NONE)
		{
			s_sighting_view *view = (s_sighting_view *)prop_node_view(node);

			if (view)
			{
				if (joint->last_detection_time != k_no_sighting_time)
					view->search_target = joint->search_target;
				if (joint->search_direction_time != k_no_sighting_time)
					view->search_direction = joint->search_direction;
			}
		}
	}
	return result;
}

// Adds clump members as invitation candidates and returns the number added.
// They must be able to share sightings and be searching for the same object.
// Checking candidates can displace existing invitations.
// @retail 0x1b6740
short __stdcall actor_behavior_share_sightings_gather_candidates(long actor_index, long joint_index, long behavior_address,
	long invitation_request_address)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_index != NONE && actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_clump_member_iterator iterator;
		s_actor_view *other;

		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((other = clump_next_member(&iterator)) != 0)
		{
			long other_index = iterator.index;

			if (other != actor && other->can_share_sightings)
			{
				short slot_index = actor_behavior_find_level(other_index, _behavior_target_search);

				if (slot_index != NONE)
				{
					s_target_search_slot *state = (s_target_search_slot *)&other->slots[slot_index];

					if (state->prop_ref_index != NONE)
					{
						s_prop_node_view *other_node = (s_prop_node_view *)record_pool_lookup(g_prop_references,
							state->prop_ref_index);

						if (other_node && node->object_index == other_node->object_index &&
							joint_add_candidate(joint_index, other_index, k_joint_invitation_priority, k_joint_default_invitation_score))
						{
							count++;
						}
					}
				}
			}
		}
	}
	return (short)count;
}

// Requests that the actor lower its weapon while it waits.
// A request to fire takes precedence.
// @retail 0x1b6880
void __stdcall actor_behavior_share_sightings_control(long actor_index, s_slot *slot, s_joint_control_view *joint)
{
	actor_get(actor_index)->wants_weapon_lowered = true;
}

// Clears the shared target when that object is deleted.
// @retail 0x1b68b0
void __stdcall actor_behavior_share_sightings_release(long actor_index, s_slot *slot, long object_index)
{
	s_share_sightings_slot *state = (s_share_sightings_slot *)slot;
	s_actor_joint_state *joint = joint_state_get(state->participation.joint_index);

	if (joint->target.partner_or_object_index == object_index)
		joint->target.partner_or_object_index = NONE;
}

// Clears the shared target if the shared sighting is an investigation point. Each member then ends the exchange
// at its next evaluation. actor_clear_bsp_locations calls this when it clears the actor's locations in the
// loaded section of the level.
// @retail 0x1b68f0
void __stdcall actor_behavior_share_sightings_reset(long actor_index, s_slot *slot)
{
	s_share_sightings_slot *state = (s_share_sightings_slot *)slot;
	s_actor_joint_state *joint = joint_state_get(state->participation.joint_index);

	if (joint->target.search_mode == _search_investigation_point)
		joint->target.partner_or_object_index = NONE;
}

// The handler of the exchange. Its mask is 0 here and is set at startup to alert states 2 to 9 on foot.
// The PC version sets the startup mask in port_startup_values.h, included by view_limits.cpp.
// Invitations last 150 seconds. The exchange waits for outstanding replies only until
// its own ten-second counter expires.
s_slot_joint_action_handler g_actor_behavior_share_sightings =
{
	{
		{
			_behavior_share_sightings, _slot_action, 0, k_initial_decision_stamp, 0,
			actor_behavior_priority_high, actor_behavior_share_sightings_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, actor_behavior_share_sightings_release, actor_behavior_share_sightings_reset, 0, 0, k_behavior_is_joint
		},
		joint_update, joint_tick, joint_update_controls
	},
	(t_slot_proc)actor_behavior_share_sightings_join, 0, 0, 0, actor_behavior_share_sightings_control,
		(t_slot_proc4)actor_behavior_share_sightings_gather_candidates,
	k_minimum_sighting_participants, k_maximum_joint_participants, k_sighting_invitation_seconds, 0
};
