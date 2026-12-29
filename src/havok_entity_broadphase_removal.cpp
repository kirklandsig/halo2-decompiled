// @flags /O2 /GL- /GX
// Takes an entity out of the broad phase, the coarse search that finds pairs of objects whose bounding boxes
// overlap. The broad phase reports which overlaps end with it.
// A movable entity sends these pairs to its simulation island, the group of bodies that the physics solves
// together with it. For a fixed entity, a temporary callback skips fixed partners and queues body pair
// removals on the other body's island.

#include "placed_query_shape.h"
#include "pair_island_recorder.h"

HAVOK_GROWABLE_ARRAY(s_havok_ended_pair_batch, s_havok_overlap_pair);

// The removal queue follows the additions in s_havok_island_pair_queue.
struct s_havok_island_pending_removals
{
	char unknown0[0x8c];
	s_havok_ended_pair_batch pending;
};

// This view of s_havok_collidable_body in havok_collidable_body.h has the broad phase's handle behind it.
struct s_havok_broadphase_removal_body
{
	void *shape;
	char unknown4[0x10 - 0x4]; /* Key, placement and parent. */
	s_havok_volume_broadphase_entry handle;
};

// The entity as the removal sees it: with its shape and its island.
struct s_havok_departing_world_entity
{
	char unknown0[0xc];
	s_havok_broadphase_removal_body collidable;
	char unknown20[0x40 - 0x20];
	bool fixed;
	char unknown41[0x44 - 0x41];
	c_havok_island_pair_collector *island;
};

class c_havok_indexed_island_entity;

// This view of c_havok_entity_remover in havok_entity_reinsertion.h has the world's broad phase as its base.
#define c_havok_broadphase_removal_view c_havok_entity_remover
class c_havok_broadphase_removal_view : public s_havok_volume_overlap_world
{
public:
	void havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity);
};
#undef c_havok_broadphase_removal_view

// Takes the entity's bounding box out of the broad phase and sends the ended overlaps to the islands they affect.
// An entity without a shape has no box there.
// After callbacks run, the code reads the dispatcher again to restore its default listener.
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
	pair_finder->havok_sweep_remove_box(&collidable->handle, &removed);
	if (removed.size > 0)
	{
		if (member->fixed)
		{
			c_havok_pair_island_recorder recorder(collidable);
			c_havok_overlap_dispatcher *const active_dispatcher = dispatcher;
			active_dispatcher->body_pair_listener = (s_havok_pair_callback_interface *)&recorder;
			dispatcher->havok_broadphase_dispatch_pair_changes(0, 0, removed.data, removed.size, collision_filter);
			c_havok_overlap_dispatcher *const restored_dispatcher = dispatcher;
			s_havok_pair_callback_interface *const default_listener = &restored_dispatcher->default_listener;
			restored_dispatcher->body_pair_listener = default_listener;

			// The recorder lists each affected island once. Drain its removal queue as one batch.
			for (int i = 0; i < recorder.islands.size; i++)
			{
				s_havok_island_pending_removals *island = (s_havok_island_pending_removals *)recorder.islands.data[i];
				long const pending_count = island->pending.size;
				((c_havok_island_pair_collector *)island)->havok_island_update_pairs(
					0, 0, (s_havok_overlap_pair *)island->pending.data, pending_count);
				island->pending.resize(0);
			}
		}
		else
		{
			member->island->havok_island_update_pairs(0, 0, removed.data, removed.size);
		}
	}
}
