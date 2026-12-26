// @flags /O2 /GL- /GX
// The broad phase finds new overlaps when an entity enters the world.
// A movable entity sends all new pairs to its island. A fixed entity can overlap several islands,
// so a temporary callback queues accepted body pairs on the other body's island. It skips fixed partners.

#include "placed_query_shape.h"
#include "pair_island_recorder.h"

class c_havok_broadphase_insertion_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void get_bounds(void const *transform, float tolerance, s_havok_query_volume_bounds *bounds) {}
};

struct s_havok_insertion_motion
{
	char unknown0[0x20];
	char transform[0x40];
};

struct s_havok_new_collision_pair
{
	long first;
	long second;
};

HAVOK_GROWABLE_ARRAY(s_havok_added_pair_array, s_havok_new_collision_pair);

// The insertion pass reads the links in s_havok_island_pair_queue as pairs of longs.
struct s_havok_island_pending_additions
{
	char unknown0[0x80];
	s_havok_added_pair_array pending;

	long pending_count() const { return pending.size; }
};

struct s_havok_broadphase_insertion_body
{
	c_havok_broadphase_insertion_shape *shape;
	long field_4;
	s_havok_insertion_motion const *motion;
	long field_c;
	s_havok_volume_broadphase_entry handle;

	c_havok_broadphase_insertion_shape *get_shape() const { return shape; }
};

// The entity as the broad phase sees it: with its shape, its motion and its island.
#define s_havok_collidable_entity_view s_havok_world_entity
struct s_havok_collidable_entity_view
{
	char unknown0[0xc];
	s_havok_broadphase_insertion_body collidable;
	char unknown20[0x40 - 0x20];
	bool fixed;
	char unknown41[0x44 - 0x41];
	c_havok_island_pair_collector *group;

	s_havok_broadphase_insertion_body *get_collidable() { return &collidable; }
	bool immovable() const { return fixed; }
	c_havok_island_pair_collector *owner_collector() const { return group; }
};
#undef s_havok_collidable_entity_view

// This view of c_havok_entity_inserter in havok_entity_reinsertion.h has the world's broad phase as its base.
#define c_havok_broadphase_insertion_view c_havok_entity_inserter
class c_havok_broadphase_insertion_view : public s_havok_volume_overlap_world
{
public:
	void havok_broadphase_insert_entity(s_havok_world_entity *member);
};
#undef c_havok_broadphase_insertion_view

static inline void havok_broadphase_set_pair_callback(c_havok_overlap_dispatcher *dispatcher, s_havok_pair_callback_interface *handler)
{
	dispatcher->handler = handler;
}

// The shape expands its transformed bounds by half the world tolerance.
// After callbacks run, the code reads the dispatcher again to restore its own handler.
// @retail 0x30df80
void c_havok_entity_inserter::havok_broadphase_insert_entity(s_havok_world_entity *member)
{
	s_havok_broadphase_insertion_body *const collidable = member->get_collidable();
	if (collidable->get_shape() == 0)
	{
		return;
	}
	s_havok_stack_pair_array added(broadphase_pair_capacity);
	s_havok_query_volume_bounds bounds;
	c_havok_broadphase_insertion_shape *const shape = collidable->get_shape();
	float const tolerance_value = tolerance->value;
	shape->get_bounds(collidable->motion->transform, tolerance_value * 0.5f, &bounds);
	pair_finder->slot_1(&collidable->handle, &bounds, &added);
	if (added.size > 0)
	{
		if (member->immovable())
		{
			c_havok_pair_island_recorder recorder(collidable);
			havok_broadphase_set_pair_callback(dispatcher, (s_havok_pair_callback_interface *)&recorder);
			dispatcher->havok_broadphase_dispatch_pair_changes(added.data, added.size, 0, 0, pair_filter);
			havok_broadphase_set_pair_callback(dispatcher, &dispatcher->own_handler);

			// The recorder lists each affected island once, even if it received several pairs.
			for (int i = 0; i < recorder.values.size; i++)
			{
				s_havok_island_pending_additions *group = (s_havok_island_pending_additions *)recorder.values.data[i];
				((c_havok_island_pair_collector *)group)->havok_island_update_pairs(
					(s_havok_stack_pair_entry *)group->pending.data, group->pending_count(), 0, 0);
				group->pending.resize(0);
			}
		}
		else
		{
			c_havok_island_pair_collector *group = member->owner_collector();
			group->havok_island_update_pairs(added.data, added.size, 0, 0);
		}
	}
}
