// @flags /O2 /GL- /GX
// Havok (third-party physics library): a member's ended pairs as it leaves:
// the broad phase gives the pairs its removal ends; a member in a group hands
// them to its group, and a fixed member has the dispatcher run them with a
// handler that notes the groups they reach, each of which then takes its own
// pending ended pairs.
#include "placed_query_shape.h"
#include "pair_island_recorder.h"

// a group's ended pairs waiting to be run, each a pair of words
struct s_havok_ended_collision_pair
{
	long first;
	long second;
};

ELEMENTS_2D91D0(s_havok_ended_pair_batch, s_havok_ended_collision_pair);

// a group: the pairs it gathers come before its own pending pairs
class c_havok_island_pair_collector
{
public:
	void havok_island_update_pairs(s_havok_stack_pair_entry *added, long added_count, s_havok_stack_pair_entry *removed, long removed_count);
};

struct s_havok_island_pending_removals
{
	char unknown0[0x8c];
	s_havok_ended_pair_batch pending;
};

// the member's shape, and the broad phase's handle for it
struct s_havok_broadphase_removal_body
{
	void *shape;
	char unknown4[0x10 - 0x4];
	char handle[4];
};

struct s_havok_departing_world_entity
{
	char unknown0[0xc];
	s_havok_broadphase_removal_body collidable;
	char unknown20[0x40 - 0x20];
	bool fixed;
	char unknown41[0x44 - 0x41];
	c_havok_island_pair_collector *group;
};

class c_havok_indexed_island_entity;

class c_havok_entity_remover : public s_havok_volume_overlap_world
{
public:
	void havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity);
};

// Removes the entity from the broadphase and sends ended overlap pairs to the affected islands.
// @retail 0x30e140
void c_havok_entity_remover::havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity)
{
	s_havok_departing_world_entity *member = (s_havok_departing_world_entity *)entity;
	s_havok_stack_pair_array removed(broadphase_pair_capacity);
	s_havok_broadphase_removal_body *collidable = &member->collidable;
	if (collidable->shape == 0)
	{
		return;
	}
	pair_finder->slot_3(collidable->handle, &removed);
	if (removed.size > 0)
	{
		if (member->fixed)
		{
			c_havok_pair_island_recorder recorder(collidable);
			c_havok_overlap_dispatcher *const runner = dispatcher;
			runner->handler = (s_havok_pair_callback_interface *)&recorder;
			dispatcher->havok_broadphase_dispatch_pair_changes(0, 0, removed.data, removed.size, pair_listener);
			c_havok_overlap_dispatcher *const restored = dispatcher;
			s_havok_pair_callback_interface *const own = &restored->own_handler;
			restored->handler = own;
			for (int i = 0; i < recorder.values.size; i++)
			{
				s_havok_island_pending_removals *group = (s_havok_island_pending_removals *)recorder.values.data[i];
				long const waiting = group->pending.size;
				((c_havok_island_pair_collector *)group)->havok_island_update_pairs(0, 0, (s_havok_stack_pair_entry *)group->pending.data, waiting);
				group->pending.resize(0);
			}
		}
		else
		{
			member->group->havok_island_update_pairs(0, 0, removed.data, removed.size);
		}
	}
}
