// @flags /O2 /Ob1 /Gr
// The AI walks the actors of a squad and the squads of a squad group. It visits subgroups before their parent.

#include "squads.h"

// Starts a walk over the actors of a squad, or over the unassigned actors for NONE.
// Inactive AI leaves the iterator untouched.
// @retail 0x204d30
void squad_begin_member_walk(s_squad_actor_iterator *iterator, long squad_index)
{
	squad_actors_begin(iterator, squad_index);
}

// Returns the next actor of the walk, or NULL at the end or while AI is inactive.
// It saves the next index before returning, so the current actor may leave the list before the next step.
// @retail 0x204d70
s_actor_datum *squad_advance_member_cursor(s_squad_actor_iterator *iterator)
{
	return squad_actors_next(iterator);
}

// Starts a walk over the squads of a group and its subgroups, beginning at the first leaf of the group tree.
// @retail 0x204db0
void squad_group_begin_subtree_walk(s_squad_group_iterator *iterator, long squad_group_index)
{
	s_squad_group_datum *group = squad_group_get(squad_group_index);
	iterator->group = group;
	iterator->root = group;
	iterator->previous_squad_index = NONE;
	iterator->squad_index = NONE;
	for (long child_index = group->first_child_index; child_index != NONE; child_index = iterator->group->first_child_index)
		iterator->group = squad_group_get(child_index);
	iterator->next_squad_index = iterator->group->first_squad_index;
}

// Returns the next squad of the walk, or NULL at the end. The squads of each subgroup come before
// the parent group's own squads.
// @retail 0x204e10
s_squad_datum *squad_group_advance_subtree_cursor(s_squad_group_iterator *iterator)
{
	while (iterator->group)
	{
		if (iterator->next_squad_index == NONE)
		{
			if (iterator->group == iterator->root)
			{
				iterator->group = NULL;
				return NULL;
			}
			long sibling_or_child_index = iterator->group->next_sibling_index;
			if (sibling_or_child_index == NONE)
			{
				iterator->group = squad_group_get(iterator->group->parent_index);
				iterator->next_squad_index = iterator->group->first_squad_index;
			}
			else
			{
				do
				{
					iterator->group = squad_group_get(sibling_or_child_index);
					sibling_or_child_index = iterator->group->first_child_index;
				}
				while (sibling_or_child_index != NONE);
				iterator->next_squad_index = iterator->group->first_squad_index;
			}
		}
		else
		{
			long squad_index = iterator->next_squad_index;
			s_squad_datum *squad = squad_get(squad_index);
			iterator->previous_squad_index = iterator->squad_index;
			iterator->squad_index = squad_index;
			iterator->next_squad_index = squad->next_squad_index;
			return squad;
		}
	}
	return NULL;
}
