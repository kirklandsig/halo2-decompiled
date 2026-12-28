/* Views of the physics world for island membership and merges. The world tracks which bodies belong
   to each island, a group of bodies simulated together. Constraints, overlapping pairs and actions
   (per-step callbacks on bodies) can queue a pair of bodies whose islands must merge. */

#ifndef HAVOK_ISLAND_MEMBERSHIP_H
#define HAVOK_ISLAND_MEMBERSHIP_H

#include "havok_growable_array.h"
#include "layout_checks.h"
#include "havok_overlap_pair.h"

/* The deleting destructor also frees storage for the island or constraint. */
enum { k_havok_island_destructor_free_flag = 1 };

class c_havok_entity_island;
class c_havok_indexed_island_entity;
class c_havok_world_action;

HAVOK_GROWABLE_ARRAY(s_havok_indexed_island_array, c_havok_entity_island *);
HAVOK_GROWABLE_ARRAY(s_havok_pending_entity_cleanup, void *);

/* The world detaches bodies and assigns actions to the first movable body's island.
   An action with only fixed bodies joins no island. The world still takes a reference
   and sends the insertion event.
   Removing the last body also removes its island, except for the fixed island, which holds immovable bodies.
   pending_compactions holds entities whose lists of listeners, constraints and actions can have gaps. The queue
   keeps a reference to each. havok_entity_detach_from_island also closes those gaps, drops the references and
   empties the queue, as the end of a step and the world's destructor do. */
class c_havok_world_island_membership
{
public:
	char unknown0[8];
	s_havok_indexed_island_array active_islands;
	s_havok_indexed_island_array inactive_islands;
	char unknown20[0x114 - 0x20];
	s_havok_pending_entity_cleanup pending_compactions;

	void havok_entity_detach_from_island(c_havok_indexed_island_entity *entity);
	c_havok_world_action *havok_world_add_action(c_havok_world_action *action);
};
CHECK_OFFSET(c_havok_world_island_membership, active_islands, 8);
CHECK_OFFSET(c_havok_world_island_membership, inactive_islands, 0x14);
CHECK_OFFSET(c_havok_world_island_membership, pending_compactions, 0x114);

HAVOK_GROWABLE_ARRAY(s_havok_island_merge_requests, s_havok_pending_island_merge);

/* The world's queue of pairs whose islands must merge. */
class c_havok_island_merge_queue
{
public:
	char unknown0[0x20];
	s_havok_island_merge_requests pairs;

	/* Queues the body addresses. Earlier merges can change their islands before this pair is processed. */
	void havok_world_queue_island_merge(long first_body_address, long second_body_address);
};
CHECK_OFFSET(c_havok_island_merge_queue, pairs, 0x20);

class c_havok_body_group_merge_view;
struct s_havok_queued_entity_pair;

HAVOK_GROWABLE_ARRAY(s_havok_active_island_list, c_havok_body_group_merge_view *);

/* havok_world_merge_islands moves the second island's bodies, actions, constraints and collision
   pairs into the first island and returns the first island. The world removes the second island
   from the active list and deletes it. If both arguments name the same island, nothing changes.
   havok_world_flush_island_merges looks up the current islands of each queued pair of bodies.
   It skips pairs already in one island, merges the others and clears the queue. */
class c_havok_island_merger
{
public:
	char unknown0[8];
	s_havok_active_island_list active_islands;
	char unknown14[0x20 - 0x14];
	s_havok_queued_entity_pair *pending;
	int pending_count;

	void *havok_world_merge_islands(void *island, void *other);
	void havok_world_flush_island_merges();
};
CHECK_OFFSET(c_havok_island_merger, active_islands, 8);
CHECK_OFFSET(c_havok_island_merger, pending, 0x20);
CHECK_OFFSET(c_havok_island_merger, pending_count, 0x24);

#endif
