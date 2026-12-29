/* Views of the physics world for island membership and merges. The world tracks which bodies belong
   to each island, a group of bodies simulated together. Constraints, overlapping pairs and actions
   (per-step callbacks on bodies) can queue a pair of bodies whose islands must merge. */

#ifndef PHYSLIB_ISLAND_MEMBERSHIP_H
#define PHYSLIB_ISLAND_MEMBERSHIP_H

#include "physlib_growable_array.h"
#include "layout_checks.h"
#include "physlib_overlap_pair.h"

class c_physlib_entity_island;
class c_physlib_indexed_island_entity;
class c_physlib_world_action;

PHYSLIB_GROWABLE_ARRAY(s_physlib_indexed_island_array, c_physlib_entity_island *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_pending_entity_cleanup, void *);

/* The world detaches bodies and assigns actions to the first movable body's island.
   An action with only fixed bodies joins no island. The world still takes a reference
   and sends the insertion event.
   Removing the last body also removes its island, except for the fixed island, which holds immovable bodies.
   pending_compactions holds entities whose lists of listeners, constraints and actions can have gaps. The queue
   keeps a reference to each. physlib_entity_detach_from_island also closes those gaps, drops the references and
   empties the queue, as the end of a step and the world's destructor do. */
class c_physlib_world_island_membership
{
public:
	char unknown0[8];
	s_physlib_indexed_island_array active_islands;
	s_physlib_indexed_island_array inactive_islands;
	char unknown20[0x114 - 0x20];
	s_physlib_pending_entity_cleanup pending_compactions;

	void physlib_entity_detach_from_island(c_physlib_indexed_island_entity *entity);
	c_physlib_world_action *physlib_world_add_action(c_physlib_world_action *action);
};
CHECK_OFFSET(c_physlib_world_island_membership, active_islands, 8);
CHECK_OFFSET(c_physlib_world_island_membership, inactive_islands, 0x14);
CHECK_OFFSET(c_physlib_world_island_membership, pending_compactions, 0x114);

PHYSLIB_GROWABLE_ARRAY(s_physlib_island_merge_requests, s_physlib_pending_island_merge);

/* The world's queue of pairs whose islands must merge. */
class c_physlib_island_merge_queue
{
public:
	char unknown0[0x20];
	s_physlib_island_merge_requests pairs;

	/* Queues the body addresses. Earlier merges can change their islands before this pair is processed. */
	void physlib_world_queue_island_merge(long first_body_address, long second_body_address);
};
CHECK_OFFSET(c_physlib_island_merge_queue, pairs, 0x20);

class c_physlib_body_group_merge_view;
struct s_physlib_queued_entity_pair;

PHYSLIB_GROWABLE_ARRAY(s_physlib_active_island_list, c_physlib_body_group_merge_view *);

/* physlib_world_merge_islands moves the second island's bodies, actions, constraints and collision
   pairs into the first island and returns the first island. The world removes the second island
   from the active list and deletes it. If both arguments name the same island, nothing changes.
   physlib_world_flush_island_merges looks up the current islands of each queued pair of bodies.
   It skips pairs already in one island, merges the others and clears the queue. */
class c_physlib_island_merger
{
public:
	char unknown0[8];
	s_physlib_active_island_list active_islands;
	char unknown14[0x20 - 0x14];
	s_physlib_queued_entity_pair *pending;
	int pending_count;

	void *physlib_world_merge_islands(void *island, void *other);
	void physlib_world_flush_island_merges();
};
CHECK_OFFSET(c_physlib_island_merger, active_islands, 8);
CHECK_OFFSET(c_physlib_island_merger, pending, 0x20);
CHECK_OFFSET(c_physlib_island_merger, pending_count, 0x24);

#endif
