// @flags /O2 /GL- /GX
// Puts an entity into the broad phase, the coarse search that finds pairs of objects whose bounding boxes overlap.
// The new pairs go to simulation islands, the groups of bodies that the physics solves together.
// A movable entity sends all new pairs to its island. A fixed entity can overlap several islands,
// so a temporary callback queues accepted body pairs on the other body's island. It skips fixed partners.

#include "placed_query_shape.h"
#include "pair_island_recorder.h"
#include "physlib_query_transform.h"

// This view of c_shape_query_base in shape_query_base.h needs only get_bounds. The empty slots
// stand for the methods of the base class and keep the others in their places in the virtual table.
class c_physlib_broadphase_insertion_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_query_volume_bounds *bounds) {}
};

// This view of s_physlib_collidable_body in physlib_collidable_body.h has the broad phase's handle behind it.
struct s_physlib_broadphase_insertion_body
{
	c_physlib_broadphase_insertion_shape *shape;
	long key;
	s_physlib_query_placement const *placement; // Starts at the previous center in the body's motion.
	long parent;
	s_physlib_volume_broadphase_entry handle;

	c_physlib_broadphase_insertion_shape *get_shape() const { return shape; }
};

// The entity as the broad phase sees it: with its shape, its motion and its island.
#define s_physlib_collidable_entity_view s_physlib_world_entity
struct s_physlib_collidable_entity_view
{
	char unknown0[0xc];
	s_physlib_broadphase_insertion_body collidable;
	char unknown20[0x40 - 0x20];
	bool fixed;
	char unknown41[0x44 - 0x41];
	c_physlib_island_pair_collector *island;

	s_physlib_broadphase_insertion_body *get_collidable() { return &collidable; }
	bool immovable() const { return fixed; }
	c_physlib_island_pair_collector *owner_collector() const { return island; }
};
#undef s_physlib_collidable_entity_view

// This view of c_physlib_entity_inserter in physlib_entity_reinsertion.h has the world's broad phase as its base.
#define c_physlib_broadphase_insertion_view c_physlib_entity_inserter
class c_physlib_broadphase_insertion_view : public s_physlib_volume_overlap_world
{
public:
	void physlib_broadphase_insert_entity(s_physlib_world_entity *entity);
};
#undef c_physlib_broadphase_insertion_view

// Selects the listener that receives overlap changes from the dispatcher.
static inline void physlib_broadphase_set_pair_callback(c_physlib_overlap_dispatcher *dispatcher, s_physlib_pair_callback_interface *listener)
{
	dispatcher->body_pair_listener = listener;
}

// Puts the entity's bounding box into the broad phase and sends the new overlaps to the islands they affect.
// An entity without a shape has no box and stays out.
// The shape expands its transformed bounds by half the world tolerance.
// After callbacks run, the code reads the dispatcher again to restore its default listener.
// @retail 0x30df80
void c_physlib_entity_inserter::physlib_broadphase_insert_entity(s_physlib_world_entity *entity)
{
	s_physlib_broadphase_insertion_body *const collidable = entity->get_collidable();
	if (collidable->get_shape() == 0)
	{
		return;
	}
	s_physlib_stack_pair_array added(broadphase_pair_capacity);
	s_physlib_query_volume_bounds bounds;
	c_physlib_broadphase_insertion_shape *const shape = collidable->get_shape();
	float const tolerance_value = tolerance->value;
	shape->get_bounds(&collidable->placement->transform, tolerance_value * 0.5f, &bounds);
	pair_finder->physlib_sweep_add_box(&collidable->handle, &bounds, &added);
	if (added.size > 0)
	{
		if (entity->immovable())
		{
			// The dispatcher sees just the callback table at the start of the recorder.
			c_physlib_pair_island_recorder recorder(collidable);
			physlib_broadphase_set_pair_callback(dispatcher, (s_physlib_pair_callback_interface *)&recorder);
			dispatcher->physlib_broadphase_dispatch_pair_changes(added.data, added.size, 0, 0, collision_filter);
			physlib_broadphase_set_pair_callback(dispatcher, &dispatcher->default_listener);

			// The recorder lists each affected island once, even if it received several pairs.
			// Each queued pair holds pointers to two broad phase handles. The update reads the same addresses as words.
			for (int i = 0; i < recorder.islands.size; i++)
			{
				s_physlib_island_pair_queue *island = recorder.islands.data[i];
				long const pair_count = island->pairs.size;
				((c_physlib_island_pair_collector *)island)->physlib_island_update_pairs(
					(s_physlib_overlap_pair *)island->pairs.data, pair_count, 0, 0);
				island->pairs.resize(0);
			}
		}
		else
		{
			c_physlib_island_pair_collector *island = entity->owner_collector();
			island->physlib_island_update_pairs(added.data, added.size, 0, 0);
		}
	}
}
