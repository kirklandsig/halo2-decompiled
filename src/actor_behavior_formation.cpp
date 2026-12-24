// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "vector_magnitudes.h"
#include "vector2f_products.h"
#include "ai_script_commands.h"

/* slot type 0x7e: the actors of a group take the positions of a formation
   around their leader */

struct s_slot_7e
{
	s_slot_header header;
	bool leads_group;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	short position_index;
	short mode;
	long invite_ai_index;
	bool is_scripted;
	byte unknown25[3];
	long start_point_index;
	long end_point_index;
	byte unknown30[0x40 - 0x30];
};

bool __stdcall actor_hold_position(long actor_index);
real normalize2d(point2f *v);

/* the points command_script_point_is_valid validates: g_scenario + 0x1dc */
struct s_point_block
{
	byte unknown00[0x24];
	byte *points;
	byte unknown28[0x30 - 0x28];
};

struct s_point_globals
{
	long count;
	s_point_block *blocks;
};

struct s_scenario_formation_points
{
	byte unknown000[0x1dc];
	s_point_globals *points;
};

struct s_point_entry
{
	byte unknown00[0x20];
	s_path_node_position location;
	long sector_index;
	byte unknown34[0x3c - 0x34];
};

__forceinline s_point_entry *point_entry_get(long reference)
{
	s_point_block *block = &((s_scenario_formation_points *)g_scenario)->points->blocks[(reference >> 16) & 0xffff];

	return (s_point_entry *)block->points + (reference & 0xffff);
}

__forceinline point2f *point_get(long reference)
{
	return (point2f *)&point_entry_get(reference)->location;
}

vector2f *g_real_math_unit_i2d = (vector2f *)&g_matrix4x3_identity_transform.forward;

static inline real distance2d(point2f const *a, point2f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real distance = dx * dx;

	distance += dy * dy;
	return (real)sqrt(distance);
}

short __stdcall actor_behavior_formation_priority(long actor_index);
bool __stdcall actor_behavior_formation_move(long actor_index, s_slot *slot, long index);

// Returns priority three when the actor has a formation invitation.
// @retail 0x1b0cd0
short __stdcall actor_behavior_formation_priority(long actor_index)
{
	s_slot_entry_iterator iterator;
	long result = 0;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = 0x7e;
	iterator.reference.entry_index = NONE;
	if (joint_next_unexpired_invitation(&iterator))
		result = 3;
	return result;
}

// Ends the formation behavior when the leader is gone.
// @retail 0x1b0d10
short __stdcall actor_behavior_formation_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_7e *state = (s_slot_7e *)slot;
	short result = g_actor_behavior_result_continue;

	if (element_502424_get(state->element_index)->leader_index == NONE)
		result = g_actor_behavior_result_none;
	return result;
}

/* returns the element index the slot keeps: the remembered entry's, or the
   newly chosen one (NONE when there is none) */
// @retail 0x1b0d50
long __stdcall actor_behavior_formation_join(long actor_index, s_slot *slot)
{
	s_slot_7e *state = (s_slot_7e *)slot;
	s_slot_entry_iterator iterator;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = 0x7e;
	iterator.reference.entry_index = NONE;
	for (s_slot_memory_entry *entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
	{
		if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
		{
			long entry_value = entry->joint_index;
			state->position_index = NONE;
			if (entry_value != NONE)
				return entry_value;
			break;
		}
	}

	long element_index = joint_create(actor_index);

	if (element_index != NONE)
	{
		state->leads_group = true;
		state->element_index = element_index;

		s_slot_target_list *list = (s_slot_target_list *)element_502424_get(element_index);

		state->position_index = 0;
		if (state->is_scripted)
		{
			list->mode = state->mode;
			list->start_point_index = state->start_point_index;
			list->end_point_index = state->end_point_index;
			list->is_ready_to_advance = false;
		}
		else
		{
			state->invite_ai_index = NONE;
			list->mode = 5;
			list->start_point_index = NONE;
			list->is_ready_to_advance = false;
		}
	}
	return element_index;
}


PRIVATE __forceinline void actor_formation_wedge_position(short arg_0, vector2f const *arg_1,
    vector2f const *arg_2, point2f const *arg_3, point2f *arg_4)
{
	real row = (real)(short)((arg_0 + 1) / 2);
	real distance = row * -0.225f;

	arg_4->x = arg_2->i * distance + arg_3->x;
	arg_4->y = arg_2->j * distance + arg_3->y;

	real side = (arg_0 % 2 - 0.5) * (row * 0.9f);

	arg_4->x += side * arg_1->i;
	arg_4->y += side * arg_1->j;
}

/* the position of a formation slot: in a line behind the leader, or (mode 5)
   in two staggered lines */
// @retail 0x1b0e40
bool actor_formation_place_member(short index, point2f const *origin, vector2f const *forward, point2f *point,
	short mode, vector2f const *left)
{
	switch (mode)
	{
	case 0:
	{
		real distance = index * 0.45f;

		point->x = forward->i * distance + origin->x;
		point->y = forward->j * distance + origin->y;
		break;
	}
	case 5:
		actor_formation_wedge_position(index, left, forward, origin, point);
		break;
	}
	return true;
}

// Gets the heading from the route points or leader and falls back to the default if the vector is zero.
// @retail 0x1b0f20
void actor_formation_get_direction(s_slot_target_list *list, vector2f *direction)
{
	if (command_script_point_is_valid(list->start_point_index) && command_script_point_is_valid(list->end_point_index))
	{
		point2f *end = point_get(*(long volatile *)&list->end_point_index);
		point2f *start = point_get(*(long volatile *)&list->start_point_index);

		direction->i = end->x - start->x;
		direction->j = end->y - start->y;
		if (normalize2d((point2f *)direction) != 0.0f)
			return;
	}
	else
	{
		s_actor_view *leader = actor_get(list->entries[0].actor_index);

		*direction = *(vector2f *)&leader->forward;
		if (normalize2d_fast(direction) != 0.0f)
			return;
	}
	*direction = *g_real_math_unit_i2d;
}

// Returns the current behavior slot of an accepted participant, or null if unavailable.
// @retail 0x1b1080
s_slot *actor_formation_get_member_slot(short index, s_slot_target_list *list)
{
	s_slot *result = NULL;

	if (index >= 0 && index < list->entry_count)
	{
		s_slot_target_entry *entry = &list->entries[index];

		if (entry->actor_index != NONE && entry->type == 3)
		{
			s_actor_view *actor = actor_get(entry->actor_index);

			if (actor->current >= 0 && actor->current < 4)
				result = &actor->slots[actor->current];
		}
	}
	return result;
}

// Returns the formation place assigned to a member, or -1 if it has no active slot.
// @retail 0x1b10e0
short actor_formation_get_place_index(short index, s_slot_target_list *list)
{
	short result = NONE;
	s_slot_7e *state = (s_slot_7e *)actor_formation_get_member_slot(index, list);

	if (state)
		result = state->position_index;
	return result;
}

/* chooses the free formation position nearest the actor */
// @retail 0x1b1100
short actor_formation_choose_position(long actor_index, s_slot_7e *state, s_slot_target_list *list, point2f const *origin,
	vector2f const *forward, vector2f const *left, point2f *position)
{
	s_actor_view *actor = actor_get(actor_index);
	short result;

	if (state->leads_group)
	{
		result = 0;
	}
	else
	{
		real distances[10];
		point2f points[10];
		real best_distance = 3.4028235e38f;
		short best_index = NONE;
		short count = list->entry_count;

		for (short i = 1; i < count; i++)
		{
			if (actor_formation_place_member(i, origin, forward, &points[i], list->mode, left))
			{
				vector2f delta;

				delta.i = actor->position.x - points[i].x;
				delta.j = actor->position.y - points[i].y;

				real distance = magnitude2d(&delta);

				distances[i] = distance;
				if (best_distance > distance)
				{
					best_index = i;
					best_distance = distance;
				}
			}
			else
			{
				distances[i] = 3.4028235e38f;
			}
		}
		bool done = false;

		while (!done && best_index != NONE)
		{
			short other_index = NONE;

			for (short j = 0; j < 10; j++)
			{
				s_slot_7e *other = (s_slot_7e *)actor_formation_get_member_slot(j, list);

				if (other && other->position_index == best_index)
				{
					other_index = j;
					break;
				}
			}
			if (other_index == NONE)
			{
				done = true;
			}
			else
			{
				s_actor_view *other_actor = actor_get(list->entries[other_index].actor_index);

				if (distance2d((point2f *)&other_actor->position, &points[best_index]) + 0.1f > distances[best_index])
				{
					/* the other actor is not nearer to it by more than 0.1: take its position */
					((s_slot_7e *)&other_actor->slots[other_actor->current])->position_index = NONE;
					done = true;
				}
				else
				{
					distances[best_index] = 3.4028235e38f;
					best_index = NONE;
					best_distance = 3.4028235e38f;
					for (short k = 1; k < count; k++)
					{
						if (best_distance > distances[k])
						{
							best_distance = distances[k];
							best_index = k;
						}
					}
				}
			}
		}
		if (best_index >= 0 && best_index < 10 && position)
			*position = points[best_index];
		state->position_index = best_index;
		result = best_index;
	}
	return result;
}

/* whether the actor stands on the right side of its formation position */
// @retail 0x1b1970
bool actor_formation_can_fire(long actor_index, short index, short mode, vector2f const *forward,
	vector2f const *left)
{
	bool result = false;

	switch (mode)
	{
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
		result = true;
		break;
	case 5:
		if (index == 0)
		{
			result = true;
		}
		else
		{
			s_actor_view *actor = actor_get(actor_index);
			point3f *target = &prop_node_state(prop_node_get(actor->prop_index))->position;
			point2f direction;

			direction.x = target->x - actor->position.x;
			direction.y = target->y - actor->position.y;
			if (normalize2d(&direction) != 0.0f)
			{
				real forward_dot = forward->i * direction.x + forward->j * direction.y;

				if (index % 2 == 0)
					result = !(left->i * direction.x + left->j * direction.y > 0.0f) || forward_dot >= 0.9f;
				else
					result = !(left->i * direction.x + left->j * direction.y < 0.0f) || forward_dot >= 0.9f;
			}
		}
		break;
	}
	return result;
}

// Aligns members with the formation and limits their fire according to target direction.
// @retail 0x1b1a90
void __stdcall actor_behavior_formation_steer_and_aim(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_actor_view *actor = actor_get(actor_index);

	if (list->entries[0].actor_index == NONE)
		return;

	s_slot_7e *state = (s_slot_7e *)slot;
	s_actor_view *leader = actor_get(list->entries[0].actor_index);
	point2f const *origin = (point2f const *)&leader->position;
	vector2f forward;
	vector2f left;

	forward.i = leader->forward.i;
	forward.j = leader->forward.j;
	normalize2d_fast(&forward);
	left.i = 0.0f - forward.j;
	left.j = forward.i;
	if (list->is_ready_to_advance)
	{
		if (!state->leads_group)
		{
			if (actor->has_valid_path)
				actor_hold_position(actor_index);
			if (leader->is_moving)
			{
				point3f point;

				if (actor_formation_place_member(state->position_index, origin, &forward, (point2f *)&point,
					list->mode, &left))
				{
					point2f direction;

					direction.x = point.x - actor->position.x;
					direction.y = point.y - actor->position.y;
					normalize2d(&direction);
					if (dot_product2d((vector2f const *)&leader->forward, (vector2f const *)&direction) < 0.5f)
					{
						actor_hold_position(actor_index);
					}
					else
					{
						vector3f *facing = &actor->direct_movement_vector;

						actor->has_direct_movement = true;
						facing->i = direction.x;
						facing->j = direction.y;
						facing->k = 0.0f;
					}
				}
			}
		}
		if (actor->alert_state >= 7)
		{
			if (state->position_index != NONE)
				actor->wants_to_fire = actor_formation_can_fire(actor_index, state->position_index, list->mode, &forward, &left);
			else
				actor->wants_to_fire = false;
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 2;
		}
		actor->should_crouch_while_moving = true;
		actor->should_crouch_at_rest = true;
	}
	else
	{
		actor->arrival_radius_override = 0.2f;
		if (actor_get(actor_index)->route_status == 2)
		{
			vector3f direction;

			actor_formation_get_direction(list, (vector2f *)&direction);
			direction.k = 0.0f;
			actor->aiming_direction_type = 4;
			actor->aiming_target.vector = direction;
			actor->requests_precise_facing = true;
			actor->aiming_mode = 3;
		}
		else if (actor->alert_state >= 7)
		{
			actor->wants_to_fire = false;
			actor->aiming_direction_type = 2;
			actor->aiming_mode = 3;
		}
	}
}

/* invites the actors of the actor's group (or squad) of the same team */
// @retail 0x1b1d90
short __stdcall actor_behavior_formation_invite(long actor_index, long leader_index, s_slot *slot, long unknown)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_7e *state = (s_slot_7e *)slot;
	s_ai_actor_iterator group_iterator;

	if (state->invite_ai_index != NONE)
	{
		ai_actor_iterator_new(state->invite_ai_index, &group_iterator);
		for (s_actor_view *other = (s_actor_view *)ai_actor_iterator_next(&group_iterator); other;
			other = (s_actor_view *)ai_actor_iterator_next(&group_iterator))
		{
			if (other != actor && actor->behavior_class == other->behavior_class &&
				joint_add_candidate(leader_index, group_iterator.actor_index, 3, 1.0f))
			{
				count++;
			}
		}
	}
	else if (actor->squad_index != NONE)
	{
		s_squad_actor_iterator squad_walk;

		squad_begin_member_walk(&squad_walk, actor->squad_index);
		s_actor_view *other;

		while ((other = (s_actor_view *)squad_actors_next(&squad_walk)) != NULL)
		{
			long index = squad_walk.actor_index;
			if (other != actor && actor->behavior_class == other->behavior_class &&
				joint_add_candidate(leader_index, index, 3, 1.0f))
			{
				count++;
			}
		}
	}
	return (short)count;
}

s_slot_handler_2x g_actor_behavior_formation =
{
	{
		{
			0x7e, 2, 0, -2, 0,
			actor_behavior_formation_priority, actor_behavior_formation_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, 0, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_formation_join, 0, (t_slot_release)actor_behavior_formation_move, 0, actor_behavior_formation_steer_and_aim, (t_slot_proc4)actor_behavior_formation_invite,
	3, 10, 1.0f, 0
};

#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "actor_movement_goals.h"
bool actor_has_arrived(long arg_0);
long pathfinding_get_current_block(void);
long __stdcall path_find_sector_below(point3f const *arg_0, s_path_node_position *arg_1, long arg_2);
void path_point_vector_between(s_path_node_position const *arg_0, s_path_node_position const *arg_1, vector3f *arg_2);

// Moves members into place and sends the leader ahead once everyone is in position and facing forward.
// @retail 0x1b13b0
bool __stdcall actor_behavior_formation_move(long arg_0, s_slot *arg_1, long arg_2)
{
    bool local_3 = true;
    {
        s_actor_view *local_0 = actor_get(arg_0);
        s_slot_7e *local_1 = (s_slot_7e *)arg_1;
        s_slot_target_list *local_2 = (s_slot_target_list *)arg_2;
        long local_4 = local_2->entries[0].actor_index;
        if (local_4 == NONE)
            { local_3 = false; goto done; }
        if (local_2->count != 1)
            goto done;
        if (local_2->is_ready_to_advance)
        {
            if (!local_1->leads_group || !local_0->can_update_path)
                goto done;
            if (command_script_point_is_valid(local_2->end_point_index))
            {
                s_point_entry *local_5 = point_entry_get(local_2->end_point_index);
                if (!actor_set_point_goal(arg_0, &local_5->location, local_5->sector_index, NONE, false))
                    local_3 = false;
                goto done;
            }
            if (!REFERENCE_EQUAL(local_0->claimed_firing_position, g_firing_position_none) && actor_has_arrived(arg_0))
                actor_remember_firing_position(arg_0, local_0->claimed_firing_position, false);
            s_firing_position_request local_6;
            memset(&local_6, 0, sizeof(local_6));
            local_6.type = 4;
            local_6.allows_random_fallback = true;
            local_6.prefers_forward_positions = true;
            *(real *)((byte *)&local_6 + 0x1c) = 50.0f;
            byte *local_7 = ai_scratch_buffer_get();
            long local_8;
            bool local_9;
            s_reference local_10 = actor_find_firing_position(arg_0, &local_6, 0, &local_8, local_7, &local_9);
            local_10 = actor_adopt_firing_position(arg_0, local_10, local_8, local_7, local_9, true);
            if (REFERENCE_EQUAL(local_10, g_firing_position_none))
                local_3 = false;
            ai_scratch_buffer_release(local_7);
            goto done;
        }
        else
        {
            s_actor_view *local_11 = actor_get(local_4);
            s_path_node_position local_12;
            vector2f local_13;
            long local_14;
            bool local_15 = false;
            if (local_2->start_point_index != NONE && command_script_point_is_valid(local_2->start_point_index) &&
                command_script_point_is_valid(local_2->end_point_index))
            {
                s_point_entry *local_16 = point_entry_get(local_2->start_point_index);
                s_path_node_position *local_17 = (s_path_node_position *)point_get(local_2->end_point_index);
                vector3f local_18;
                path_point_vector_between(&local_16->location, local_17, &local_18);
                local_13.i = local_18.i;
                local_13.j = local_18.j;
                if (normalize2d((point2f *)&local_13) == 0.0f)
                    local_13 = *g_real_math_unit_i2d;
                /* as in retail, this path leaves local_12 unfilled */
#if GAME_BUILD
                /* retail keeps the vector between the two points in local_12's memory, so that is the place it goes on
                   with; nothing sets the place's frame */
                *(vector3f *)&local_12.point = local_18;
                local_12.output_index = NONE;
#endif
                local_14 = local_16->sector_index;
                local_15 = true;
            }
            else
            {
                actor_update_path_location(local_4);
                local_12 = local_11->location.point;
                local_13.i = local_11->forward.i;
                local_13.j = local_11->forward.j;
                if (normalize2d((point2f *)&local_13) == 0.0f)
                    local_13 = *g_real_math_unit_i2d;
                local_14 = NONE;
            }
            point3f local_19;
            path_point_get_world_position(&local_12, &local_19);
            vector2f local_20;
            local_20.i = 0.0f - local_13.j;
            local_20.j = local_13.i;
            if (local_1->leads_group)
            {
                bool local_21 = true;
                if (local_15)
                {
                    real local_22 = local_11->position.x - local_19.x;
                    real local_23 = local_11->position.y - local_19.y;
                    if (local_23 * local_23 + local_22 * local_22 > 0.2f ||
                        1.0 - dot_product2d(&local_13, (vector2f const *)&local_11->forward) > 0.05f)
                    {
                        local_21 = false;
                        if (local_0->can_update_path && !actor_set_point_goal(arg_0, &local_12, local_14, NONE, false))
                            local_3 = false;
                    }
                }
                if (local_21)
                {
                    for (short local_24 = 0; local_24 < 10; ++local_24)
                    {
                        s_slot_target_entry *local_25 = &local_2->entries[local_24];
                        if (local_25->type == 3 && local_25->actor_index != arg_0)
                        {
                            short local_26 = actor_formation_get_place_index(local_24, local_2);
                            if (local_26 == NONE)
                            {
                                local_21 = false;
                                break;
                            }
                            s_actor_view *local_27 = actor_get(local_25->actor_index);
                            point2f local_28;
                            if (actor_formation_place_member(local_26, (point2f *)&local_19, &local_13, &local_28,
                                local_2->mode, &local_20))
                            {
                                real local_29 = local_27->position.x - local_28.x;
                                real local_30 = local_27->position.y - local_28.y;
                                if (local_30 * local_30 + local_29 * local_29 > 0.2f ||
                                    1.0 - dot_product2d(&local_13, (vector2f const *)&local_27->forward) > 0.05f)
                                {
                                    local_21 = false;
                                    break;
                                }
                            }
                        }
                    }
                }
                local_2->is_ready_to_advance = local_21;
                goto done;
            }
            if (!local_0->can_update_path)
                goto done;
            {
                point3f local_31;
                bool local_34 = false;
                if (local_1->position_index == NONE)
                {
                    if (actor_formation_choose_position(arg_0, local_1, local_2, (point2f *)&local_19, &local_13,
                        &local_20, (point2f *)&local_31) != NONE)
                        local_34 = true;
                }
                else
                    local_34 = actor_formation_place_member(local_1->position_index, (point2f *)&local_19, &local_13,
                        (point2f *)&local_31, local_2->mode, &local_20);
                if (!local_34)
                    { local_3 = false; goto done; }
                local_31.z = local_0->position.z;
                s_path_node_position local_32;
                long local_33 = path_find_sector_below(&local_31, &local_32, pathfinding_get_current_block());
                if (local_33 == NONE)
                    { local_3 = false; goto done; }
                if (!actor_set_point_goal(arg_0, &local_32, local_33, NONE, false))
                    local_3 = false;
                goto done;
            }
        }
    }
done:
    return local_3;
}
