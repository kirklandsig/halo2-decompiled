/* What a placed machine, such as a door or a lift, is for characters that look for a path: something to go around,
   ground with sectors (patches of navigable surface) of its own, or neither.
   The machine tag and the code that places machines number the policies in opposite orders. */

#ifndef MACHINE_PATHFINDING_POLICY_H
#define MACHINE_PATHFINDING_POLICY_H

/* pathfinding_policy in the machine tag */
enum e_machine_tag_pathfinding_policy
{
	_machine_tag_pathfinding_obstacle = 0,
	_machine_tag_pathfinding_object,
	_machine_tag_pathfinding_skip_obstacle
};

/* The same policies as the code applies them. _scenery_pathfinding_... in scenery.h has the same order for scenery. */
enum e_machine_pathfinding_policy
{
	_machine_pathfinding_skip_obstacle = 0,
	/* Paths use the machine's own sectors, if it has any in the current structure. The machine is no obstacle. */
	_machine_pathfinding_object,
	_machine_pathfinding_obstacle,
	/* For a machine without a tag, or with a policy in the tag that is none of the three. Skips the obstacle too. */
	_machine_pathfinding_default
};

#endif
