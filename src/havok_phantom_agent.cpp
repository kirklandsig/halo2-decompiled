// @flags /O2 /GL- /GX
// Phantoms are shapes that report overlaps without generating contacts. havok_phantom_agent_register
// installs the query handlers. A one-time penetration query reports the pair without testing
// the shapes. Closest point queries and linear casts report no hits.
// havok_phantom_agent_create starts an overlap. The agent keeps both root collidables
// so each phantom receives the same pair when the overlap ends. Each root is the outermost
// body in a chain of child shapes.
#include "havok_referenced_objects.h"
#include "havok_reference.h"
#include "havok_agent_table.h"
#include "havok_phantom_agent.h"
#include "havok_shape_type_names.h"

// Only the end notification is called through this view of the shape.
// Slots 5 and 10 are shape_kind and pair_added in c_havok_phantom_shape_view.
class c_havok_phantom_overlap_listener
{
public:
	virtual void destructor_slot() = 0;
	virtual void copy_name_slot() = 0;
	virtual void set_name_slot() = 0;
	virtual void get_type_descriptor_slot() = 0;
	virtual void add_referenced_object_slot() = 0;
	virtual void shape_kind_slot() = 0;
	virtual void get_bounds_slot() = 0;
	virtual void reach_slot() = 0;
	virtual void clear_hit_slot() = 0;
	virtual void collect_hits_slot() = 0;
	virtual void pair_added_slot() = 0;
	virtual void pair_removed(long own, long other) = 0;
};

class c_havok_phantom_agent_view
{
public:
	// The deleting destructor uses bit 0 of the flags to release the agent's storage.
	virtual void destroy(int free_storage_flags) = 0;

	long reference_header; // Allocation size and reference count share this word.
	long contact_manager;
	long root_a;
	long root_b;
	c_havok_phantom_overlap_listener *side_a;
	c_havok_phantom_overlap_listener *side_b;
	long type_a;
	long type_b;

	void havok_phantom_agent_cleanup();
};

// Tells each phantom shape of the pair that the overlap has ended and destroys the agent.
// @retail 0x2ed770
void c_havok_phantom_agent_view::havok_phantom_agent_cleanup()
{
	if (type_a == _havok_shape_type_contact_listener)
	{
		side_a->pair_removed(root_a, root_b);
	}
	if (type_b == _havok_shape_type_contact_listener)
	{
		side_b->pair_removed(root_b, root_a);
	}
	destroy(k_havok_destroy_free_storage_flag);
}

class c_havok_body_pair_listener
{
public:
	virtual void destructor_slot() = 0;
	virtual void add_pair(long first_body, long second_body) = 0;
};

// Reports the pair to the collector without testing the shapes.
// @retail 0x2ed7b0
void c_havok_pair_query_defaults::havok_phantom_agent_penetrations(long first_body, long second_body,
	long collision_input, c_havok_body_pair_listener *listener)
{
	listener->add_pair(first_body, second_body);
}

// A one-time query reports the pair without creating an agent or testing the shapes.
// @retail 0x2ed7d0
void __cdecl havok_phantom_query_penetrations(long first_body, long second_body,
	long collision_input, c_havok_body_pair_listener *listener)
{
	listener->add_pair(first_body, second_body);
}

// Ignores the query or collision step and leaves the output untouched.
// Phantoms use this for closest point queries and collision steps.
// Empty and multiray agents also use it for penetration queries.
// @retail 0x2ed7f0
void c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(long first_body, long second_body,
	long collision_input, long output)
{
}

// Neither collector receives a hit during a linear cast.
// @retail 0x2ed800
void c_havok_pair_query_defaults::havok_phantom_agent_ignore_cast(long first_body, long second_body,
	long collision_input, long collector, long start_collector)
{
}

struct s_havok_collidable_view;

class c_havok_phantom_shape_view
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() const { return 0; }
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual void clear_hit_slot() {}
	virtual void collect_hits_slot() {}
	// Each phantom receives its own root first. pair_removed uses the same order when the pair separates.
	virtual void pair_added(s_havok_collidable_view const *own, s_havok_collidable_view const *other, long collision_input) {}
};

struct s_havok_collidable_view
{
	c_havok_phantom_shape_view *shape;
	long key;
	long placement;
	s_havok_collidable_view *parent;
};

class c_havok_phantom_agent_base
{
public:
	c_havok_phantom_agent_base(long manager) : contact_manager(manager) {}
	virtual ~c_havok_phantom_agent_base() {}

	long reference_header; // Allocation size and reference count share this word.
	long contact_manager;
};

class c_havok_phantom_agent : public c_havok_phantom_agent_base
{
public:
	s_havok_collidable_view const *root_a;
	s_havok_collidable_view const *root_b;
	void *side_a;
	void *side_b;
	long type_a;
	long type_b;

	c_havok_phantom_agent(s_havok_collidable_view const *first_body,
		s_havok_collidable_view const *second_body, long manager);

	HAVOK_REFERENCED_NEW(k_havok_pair_agent_memory_class)

#if GAME_BUILD
	// These functions handle overlap queries, ignore contact calculations and end the overlap.
	// The PC build supplies the virtual calls in the order of the original table at 0x412be4.
	// The casts select the shared query handlers and the cleanup view of this agent.
	// The destructor comes first. The last two entries keep the original body order and ignore filter updates.
	virtual void get_penetrations(long first_body, long second_body,
		long collision_input, c_havok_body_pair_listener *listener)
	{
		((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_penetrations(
			first_body, second_body, collision_input, listener);
	}
	virtual void get_closest_points(long first_body, long second_body, long collision_input, long collector)
	{
		((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(
			first_body, second_body, collision_input, collector);
	}
	virtual void linear_cast(long first_body, long second_body,
		long collision_input, long collector, long start_collector)
	{
		((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_cast(
			first_body, second_body, collision_input, collector, start_collector);
	}
	virtual void process_collision(long first_body, long second_body,
		long collision_input, long collision_output)
	{
		((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(
			first_body, second_body, collision_input, collision_output);
	}
	virtual void cleanup() { ((c_havok_phantom_agent_view *)this)->havok_phantom_agent_cleanup(); }
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(long first_body, long second_body, long collision_input) {}
#endif
};

// Follows parent links to the outermost body that the phantom listener receives.
inline s_havok_collidable_view const *havok_collidable_get_root(s_havok_collidable_view const *collidable)
{
	while (collidable->parent)
	{
		collidable = collidable->parent;
	}
	return collidable;
}

// Saves both root collidables and the kinds of the two shapes under test.
// Cleanup uses those kinds to decide which sides receive an end notification.
// @retail 0x2ed810
c_havok_phantom_agent::c_havok_phantom_agent(
	s_havok_collidable_view const *first_body, s_havok_collidable_view const *second_body, long manager)
	: c_havok_phantom_agent_base(manager)
{
	root_a = havok_collidable_get_root(first_body);
	root_b = havok_collidable_get_root(second_body);
	type_a = first_body->shape->shape_kind();
	type_b = second_body->shape->shape_kind();
}

// Creates and returns the agent that tracks this overlap.
// Each phantom receives the new pair and becomes the listener for its side.
// @retail 0x2ed8b0
c_havok_phantom_agent *__cdecl havok_phantom_agent_create(
	s_havok_collidable_view const *first_body, s_havok_collidable_view const *second_body,
	long collision_input, long manager)
{
	c_havok_phantom_agent *pair = new c_havok_phantom_agent(first_body, second_body, manager);
	if (pair->type_a == _havok_shape_type_contact_listener)
	{
		c_havok_phantom_shape_view *shape = first_body->shape;
		shape->pair_added(
			havok_collidable_get_root(first_body), havok_collidable_get_root(second_body), collision_input);
		pair->side_a = shape;
	}
	if (pair->type_b == _havok_shape_type_contact_listener)
	{
		c_havok_phantom_shape_view *shape = second_body->shape;
		shape->pair_added(
			havok_collidable_get_root(second_body), havok_collidable_get_root(first_body), collision_input);
		pair->side_b = shape;
	}
	return pair;
}

// Phantom shapes supply neither closest points nor linear cast hits.
static void __cdecl havok_phantom_ignore_closest_points(void)
{
}

static void __cdecl havok_phantom_ignore_linear_cast(void)
{
}

// Registers the phantom agent for a phantom on either side of a pair with any shape type the wildcard covers.
// @retail 0x2ed9b0
void __cdecl havok_phantom_agent_register(s_havok_collision_dispatcher *table)
{
	// The dispatcher stores all four handlers in one array of callback addresses.
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_phantom_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_phantom_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = havok_phantom_ignore_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = havok_phantom_ignore_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_contact_listener, _havok_shape_type_all);
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_all, _havok_shape_type_contact_listener);
}
