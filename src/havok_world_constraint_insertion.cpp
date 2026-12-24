// @flags /O2 /GL-
// A constraint joins two bodies. The world assigns it to one simulation island and
// queues a merge if the bodies belong to different islands and neither is fixed.

class c_havok_owned_island_constraint;
class c_havok_body_group;
struct s_havok_event_listener_groups;

void __cdecl havok_world_notify_constraint_inserted(s_havok_event_listener_groups *world, void *event);

class c_havok_island_membership
{
public:
	char unknown0[0x29];
	bool active;

	void havok_island_add_constraint(c_havok_owned_island_constraint *member);
};

class hkWorld
{
public:
	void havok_world_activate_island(c_havok_body_group *island);
};

class c_havok_island_merge_queue
{
public:
	void havok_world_queue_island_merge(long first, long second);
};

struct s_havok_constraint_body_island
{
	char unknown0[0x44];
	c_havok_island_membership *group;
};

struct s_havok_world_constraint_link
{
	char unknown0[0xc];
	s_havok_constraint_body_island *first;
	s_havok_constraint_body_island *second;
};

struct s_havok_world_constraint_view
{
	void *havok_world_add_constraint(void *constraint);
};

struct s_havok_constraint_world_islands
{
	char unknown0[0x2c];
	c_havok_island_membership *fixed_group;
};

// The first body's island takes the constraint unless it is the fixed island. In that case
// the second body's island takes it. The world wakes the owning island if needed, notifies
// listeners and returns the same constraint.
// @retail 0x30d2b0
void *s_havok_world_constraint_view::havok_world_add_constraint(void *constraint)
{
	s_havok_world_constraint_link *link = (s_havok_world_constraint_link *)constraint;
	c_havok_island_membership *first_group = link->first->group;
	c_havok_island_membership *second_group = link->second->group;
	if (first_group == ((s_havok_constraint_world_islands *)this)->fixed_group)
	{
		second_group->havok_island_add_constraint((c_havok_owned_island_constraint *)link);
		if (!second_group->active)
		{
			((hkWorld *)this)->havok_world_activate_island((c_havok_body_group *)second_group);
		}
	}
	else
	{
		if (second_group != ((s_havok_constraint_world_islands *)this)->fixed_group && first_group != second_group)
		{
			((c_havok_island_merge_queue *)this)->havok_world_queue_island_merge((long)link->first, (long)link->second);
		}
		first_group->havok_island_add_constraint((c_havok_owned_island_constraint *)link);
		if (!first_group->active)
		{
			((hkWorld *)this)->havok_world_activate_island((c_havok_body_group *)first_group);
		}
	}
	havok_world_notify_constraint_inserted((s_havok_event_listener_groups *)this, link);
	return link;
}
