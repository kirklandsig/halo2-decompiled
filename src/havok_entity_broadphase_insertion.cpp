// @flags /O2 /GL- /GX
// Havok (third-party physics library): a member's new pairs after it was
// placed: the broad phase gives the pairs its new bounds begin; a member in a
// group hands them to its group, and a fixed member has the dispatcher run
// them with a handler that notes the groups they reach, each of which then
// takes its own pending pairs.
#include "placed_query_shape.h"
#include "pair_island_recorder.h"

// a shape: its seventh slot gives its bounds under a transform, grown by a
// tolerance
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

// a group's pairs waiting to be run, each a pair of words
struct s_havok_new_collision_pair
{
	long first;
	long second;
};

ELEMENTS_2D91D0(s_havok_added_pair_array, s_havok_new_collision_pair);

// a group: the pairs it gathers come before its own pending pairs
class c_havok_island_pair_collector
{
public:
	void havok_island_update_pairs(s_havok_stack_pair_entry *added, long added_count, s_havok_stack_pair_entry *removed, long removed_count);
};

struct s_havok_island_pending_additions
{
	char unknown0[0x80];
	s_havok_added_pair_array pending;

	long pending_count() const { return pending.size; }
};

// the member's shape, its motion, and the broad phase's handle for it
struct s_havok_broadphase_insertion_body
{
	c_havok_broadphase_insertion_shape *shape;
	long field_4;
	s_havok_insertion_motion const *motion;
	long field_c;
	s_havok_volume_broadphase_entry handle;

	c_havok_broadphase_insertion_shape *get_shape() const { return shape; }
};

struct s_havok_world_entity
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

class c_havok_entity_inserter : public s_havok_volume_overlap_world
{
public:
	void havok_broadphase_insert_entity(s_havok_world_entity *member);
};

static inline void havok_broadphase_set_pair_callback(c_havok_overlap_dispatcher *dispatcher, s_havok_pair_callback_interface *handler)
{
	dispatcher->handler = handler;
}

// Install the recorder on the current dispatcher, then reload the dispatcher
// after callbacks before restoring its normal handler.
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
			dispatcher->havok_broadphase_dispatch_pair_changes(added.data, added.size, 0, 0, pair_listener);
			havok_broadphase_set_pair_callback(dispatcher, &dispatcher->own_handler);
			for (int i = 0; i < recorder.values.size; i++)
			{
				s_havok_island_pending_additions *group = recorder.values.data[i];
				((c_havok_island_pair_collector *)group)->havok_island_update_pairs((s_havok_stack_pair_entry *)group->pending.data, group->pending_count(), 0, 0);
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
