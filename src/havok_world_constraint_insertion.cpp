// @flags /O2 /GL-
// Havok (third-party physics library): an owner taking in an object that
// links two members: the link joins the group of its first member, or of its
// second when the first is fixed, after the two members' groups are merged;
// a group left inactive is handed on, and listeners hear of the link.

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

// a member: the group it belongs to at +0x44
struct s_havok_constraint_body_island
{
	char unknown0[0x44];
	c_havok_island_membership *group;
};

// the object linking two members
struct s_havok_world_constraint_link
{
	char unknown0[0xc];
	s_havok_constraint_body_island *first;
	s_havok_constraint_body_island *second;
};

// the owner, as the game's callers declare it, and its layout
struct s_havok_world_constraint_view
{
	void *havok_world_add_constraint(void *arg_0);
};

struct s_havok_constraint_world_islands
{
	char unknown0[0x2c];
	c_havok_island_membership *fixed_group;
};

// it returns the link
// @retail 0x30d2b0
void *s_havok_world_constraint_view::havok_world_add_constraint(void *arg_0)
{
	s_havok_world_constraint_link *link = (s_havok_world_constraint_link *)arg_0;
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
