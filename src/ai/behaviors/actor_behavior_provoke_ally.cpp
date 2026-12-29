// @flags /O2 /arch:SSE /Gr
// A Grunt approaches a nearby Elite and requests a retreat when the Elite faces it and accepts
// the request for _animation_flinch. No hit triggers this animation here.
// The pair share a behavior (a joint) and their group (the clump) shares a cooldown.
// In the names below, leader and initiator mean the Grunt, and partner_index means the Elite it chose.
// Start at actor_behavior_provoke_ally_create_joint for partner selection and
// actor_behavior_provoke_ally_evaluate for the flinch and retreat.

#include "string_handles.h"
#include "base_definitions.h"
#include "actor_behavior.h"
#include "ai_joint_behaviors.h"
#include "actor_behavior_provoke_ally.h"
#include "vector_magnitudes.h"
#include "view_projection_and_weather.h"
#include "actor_movement_goals.h"
#include "actor_path_maneuvers.h"
#include "ai_path_locations.h"

enum
{
	k_provoke_states = 0x402, // Baseline alertness on foot.
	k_provoke_retreat_seconds = 3
};

#define k_provoke_cooldown_seconds 30.f
#define k_provoke_facing_cosine 0.8
#define k_provoke_partner_distance 1.f
#define k_initial_partner_distance 3.4028235e38f
#define k_provoke_invitation_seconds 1.0f
#define k_provoke_invitation_score 1.0f

// The flinch flag occupies the first byte of the space other joints use for a prop reference.
struct s_provoke_joint
{
	byte unknown00[0x88];
	bool flinch_started;
};
CHECK_OFFSET(s_provoke_joint, flinch_started, 0x88);

short g_actor_behavior_provoke_ally_done = NONE;
short g_actor_behavior_provoke_ally_continue = k_actor_result_continue;

short __stdcall actor_behavior_provoke_ally_priority(long actor_index);
short __stdcall actor_behavior_provoke_ally_evaluate(long actor_index, s_slot *slot, s_slot *candidate_slot);
void __stdcall actor_behavior_provoke_ally_forget_actor(long actor_index, s_slot *slot, long removed_actor_index);
long __stdcall actor_behavior_provoke_ally_create_joint(long actor_index, s_slot *slot);
void __stdcall actor_behavior_provoke_ally_leave_joint(long actor_index, s_slot *slot, long joint_address);
bool __stdcall actor_behavior_provoke_ally_update_joint(long actor_index, s_slot *slot, s_actor_joint_state *joint);
void __stdcall actor_behavior_provoke_ally_face_partner(long actor_index, s_slot *slot, s_joint_control_view *shared_joint);
short __stdcall actor_behavior_provoke_ally_gather_partner(long actor_index, long joint_index, s_slot *slot,
	long invitation_request_address);

long g_actor_behavior_provoke_ally_mask = k_provoke_states;

s_slot_joint_action_handler g_actor_behavior_provoke_ally =
{
	{
		{
			_behavior_provoke_ally, _slot_action, 0, k_initial_decision_stamp, 0,
			actor_behavior_provoke_ally_priority, (t_slot_evaluate)actor_behavior_provoke_ally_evaluate, joint_initiate,
				joint_leave, NONE, {0},
			actor_behavior_provoke_ally_forget_actor, 0, 0, 0, 0, 0, k_behavior_is_joint
		},
		joint_update, joint_tick, joint_update_controls
	},
	(t_slot_proc)actor_behavior_provoke_ally_create_joint, actor_behavior_provoke_ally_leave_joint,
	(t_slot_release)actor_behavior_provoke_ally_update_joint, 0, actor_behavior_provoke_ally_face_partner,
	(t_slot_proc4)actor_behavior_provoke_ally_gather_partner,
	k_joint_pair_size, k_joint_pair_size, k_provoke_invitation_seconds, 0
};
static c_slot_mask_initializer actor_provoke_ally_initialize_mask(g_actor_behavior_provoke_ally.base.head.mask,
	g_actor_behavior_provoke_ally_mask);

// Look up the actor and its clump by their pool indices. The priority check forces both lookups inline.
PRIVATE __forceinline s_actor_view *actor_record_get_inlined(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));
}

PRIVATE __forceinline s_clump *clump_record_get_inlined(long clump_index)
{
	return (s_clump *)(g_clumps->data + (clump_index & k_record_pool_index_mask) * sizeof(s_clump));
}

// Gives provocation high priority for a Grunt outside the clump's shared cooldown.
// Other clump members get high priority on invitation even during the cooldown.
// @retail 0x257630
short __stdcall actor_behavior_provoke_ally_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_record_get_inlined(actor_index);

	if (actor->clump_index != NONE)
	{
		s_clump *clump = clump_record_get_inlined(actor->clump_index);

		if (actor->behavior_class == _behavior_class_grunt)
		{
			if (clump->last_provocation_time == NONE ||
				(g_game_time_globals->game_time - clump->last_provocation_time) *
					g_game_time_globals->seconds_per_tick > k_provoke_cooldown_seconds)
			{
				result = k_actor_priority_high;
			}
		}
		else if (actor_has_joint_invitation(actor_index, _behavior_provoke_ally))
		{
			result = k_actor_priority_high;
		}
	}
	return result;
}

// Decides whether each actor continues the encounter, ends it or switches to retreat.
// Losing either partner ends the encounter. The Elite ends its part when it faces the Grunt
// and its flinch request succeeds. On its next evaluation the Grunt requests three seconds
// of retreat. The retreat can still end early if no position is found.
// @retail 0x2576c0
short __stdcall actor_behavior_provoke_ally_evaluate(long actor_index, s_slot *slot, s_slot *candidate_slot)
{
	short result = g_actor_behavior_provoke_ally_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_joint_behavior_state *state = (s_joint_behavior_state *)slot;
	s_actor_joint_state *joint = joint_state_get(state->joint_index);
	long leader_index = joint->target.object_or_leader_index;

	// Losing either partner ends the encounter.
	if (leader_index == NONE)
	{
		result = g_actor_behavior_provoke_ally_done;
		goto done;
	}
	long partner_index = joint->target.partner_or_object_index;
	if (partner_index == NONE)
	{
		result = g_actor_behavior_provoke_ally_done;
		goto done;
	}

	if (state->is_initiator)
	{
		// The Grunt flees from the Elite that flinched.
		if (((s_provoke_joint *)joint)->flinch_started)
		{
			s_retreat_slot_state *request = (s_retreat_slot_state *)candidate_slot;
			long retreat_ticks = g_game_time_globals->ticks_per_second * k_provoke_retreat_seconds;

			request->route.is_initialized = true;
			request->route.threat_actor_index = partner_index;
			request->route.forced_retreat_ticks = (short)retreat_ticks;
			result = _behavior_retreat;
			goto done;
		}
	}
	else
	{
		// The Elite must face the Grunt before flinching.
		point3f *leader_position = &actor_get(leader_index)->position;
		point2f direction;

		direction.x = leader_position->x - actor->position.x;
		direction.y = leader_position->y - actor->position.y;
		normalize2d(&direction);
		// The animation request copies the two horizontal components as two 32-bit values.
		if (direction.y * actor->forward.j + direction.x * actor->forward.i > k_provoke_facing_cosine &&
			actor_request_animation(actor_index, _animation_flinch, (long const *)&direction))
		{
			((s_provoke_joint *)joint)->flinch_started = true;
			result = g_actor_behavior_provoke_ally_done;
			goto done;
		}
	}
done:
	return result;
}

// A walk over the members of the clump while the Grunt looks for a partner. index is the last actor found.
struct s_joint_partner_iterator
{
	long index;
	long next;
};

// Returns the next member of the clump, or NULL at the end. The advance is forced inline and keeps the index in a
// local, unlike clump_next_member in slot_handler.h.
static __forceinline s_actor_view *actor_provoke_next_member(s_joint_partner_iterator *iterator)
{
	s_actor_view *result = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		result = actor_get(index);
		iterator->index = index;
		iterator->next = result->next_clump_actor_index;
	}
	return result;
}

// Creates or joins the shared behavior and returns its joint index, or NONE on failure.
// The Grunt chooses the nearest Elite in the clump less than one unit away.
// The Elite accepts an invitation. Creating the joint starts the clump's cooldown.
// @retail 0x257870
long __stdcall actor_behavior_provoke_ally_create_joint(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->behavior_class == _behavior_class_grunt)
	{
		if (actor->clump_index != NONE)
		{
			s_clump *clump = clump_get_by_index(actor->clump_index);
			real best_distance = k_initial_partner_distance;
			long best_index = NONE;
			s_joint_partner_iterator iterator;
			s_actor_view *other;

			// Pick the closest Elite in this clump within reach.
			iterator.next = clump->first_actor_index;
			while ((other = actor_provoke_next_member(&iterator)) != NULL)
			{
				if (other != actor && other->behavior_class == _behavior_class_elite)
				{
					vector3f delta;
					real distance;

					vector3d_from_points3d(&actor->position, &other->position, &delta);
					distance = (real)sqrt(delta.j * delta.j + delta.i * delta.i + delta.k * delta.k);
					if (distance < k_provoke_partner_distance && distance < best_distance)
					{
						best_distance = distance;
						best_index = iterator.index;
					}
				}
			}

			// Record both actors before inviting the partner.
			if (best_index != NONE)
			{
				long joint_index = joint_create(actor_index);

				if (joint_index != NONE)
				{
					s_joint_behavior_state *state = (s_joint_behavior_state *)slot;
					s_actor_joint_state *joint;

					state->is_initiator = true;
					state->joint_index = joint_index;
					joint = joint_state_get(joint_index);
					joint->target.partner_or_object_index = best_index;
					joint->target.object_or_leader_index = actor_index;
					clump->last_provocation_time = g_game_time_globals->game_time;
				}
				result = joint_index;
			}
		}
	}
	else if (actor->behavior_class == _behavior_class_elite)
	{
		s_slot_entry_iterator iterator;

		// The Elite accepts the first live invitation it can join.
		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = _behavior_provoke_ally;
		iterator.reference.entry_index = NONE;
		for (s_joint_invitation *entry = joint_next_unexpired_invitation(&iterator); entry; entry =
			joint_next_unexpired_invitation(&iterator))
		{
			if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
			{
				result = entry->joint_index;
				break;
			}
		}
	}
	return result;
}

// Restarts the clump's cooldown when an actor leaves the encounter.
// @retail 0x257a40
void __stdcall actor_behavior_provoke_ally_leave_joint(long actor_index, s_slot *slot, long joint_address)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_index != NONE)
	{
		clump_get_by_index(actor->clump_index)->last_provocation_time = g_game_time_globals->game_time;
	}
}

// Updates the pair's movement and returns true if the encounter can continue.
// The Grunt approaches the Elite while the Elite holds position.
// Missing partner indices, a failed actor lookup or a failed movement request give false.
// @retail 0x257a90
bool __stdcall actor_behavior_provoke_ally_update_joint(long actor_index, s_slot *slot, s_actor_joint_state *joint)
{
	bool result = true;

	if (joint->target.object_or_leader_index == NONE || joint->target.partner_or_object_index == NONE)
	{
		result = false;
	}
	else if (((s_joint_behavior_state *)slot)->is_initiator)
	{
		if (actor_get(actor_index)->can_update_path)
		{
			s_actor_view *partner = (s_actor_view *)record_pool_lookup(g_actors, joint->target.partner_or_object_index);

			if (partner)
			{
				actor_update_path_location(joint->target.partner_or_object_index);
				result = actor_set_point_goal(actor_index, &partner->path_location.point,
					partner->path_location.sector_index, NONE, false);
			}
			else
			{
				result = false;
			}
		}
	}
	else
	{
		s_actor_view *leader = (s_actor_view *)record_pool_lookup(g_actors, joint->target.object_or_leader_index);

		actor_hold_position(actor_index);
		if (!leader)
		{
			result = false;
		}
	}
	return result;
}

// Aims along the direction from the actor's head to its partner's head.
// shared_joint is the pair's joint record. The callback type declares it as a participant list, so the code
// casts it to s_actor_joint_state, which holds the indices of the two actors.
// @retail 0x257b60
void __stdcall actor_behavior_provoke_ally_face_partner(long actor_index, s_slot *slot, s_joint_control_view *shared_joint)
{
	s_joint_behavior_state *state = (s_joint_behavior_state *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_actor_joint_state *joint = (s_actor_joint_state *)shared_joint;
	long target_index = state->is_initiator ? joint->target.partner_or_object_index : joint->target.object_or_leader_index;
	s_actor_view *target = (s_actor_view *)datum_get_inlined(g_actors, target_index);

	if (target)
	{
		vector3f direction;

		direction.i = target->head_position.x - actor->head_position.x;
		direction.j = target->head_position.y - actor->head_position.y;
		direction.k = target->head_position.z - actor->head_position.z;
		vector3f_normalize_get_length(&direction);
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_vector;
		actor->aiming_target.vector = direction;
	}
}

// Tries to add the chosen Elite as a candidate for the joint and returns the number added.
// joint_initiate sends the invitation.
// @retail 0x257c60
short __stdcall actor_behavior_provoke_ally_gather_partner(long actor_index, long joint_index, s_slot *slot,
	long invitation_request_address)
{
	s_actor_joint_state *joint = joint_state_get(joint_index);
	short result = 0;

	if (joint_add_candidate(joint_index, joint->target.partner_or_object_index, k_joint_invitation_priority,
		k_provoke_invitation_score))
	{
		result = 1;
	}
	return result;
}

// Clears both actors of the joint when one of them is the given index.
// @retail 0x257cb0
void __stdcall actor_behavior_provoke_ally_forget_actor(long actor_index, s_slot *slot, long removed_actor_index)
{
	s_joint_behavior_state *state = (s_joint_behavior_state *)slot;
	s_actor_joint_state *joint = joint_state_get(state->joint_index);

	if (joint->target.object_or_leader_index == removed_actor_index ||
		joint->target.partner_or_object_index == removed_actor_index)
	{
		joint->target.object_or_leader_index = NONE;
		joint->target.partner_or_object_index = NONE;
	}
}
