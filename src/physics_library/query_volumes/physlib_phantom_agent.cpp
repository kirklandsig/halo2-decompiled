// @flags /O2 /GL- /GX
// The collision agent for phantoms, volumes that report overlaps without generating contacts.
// A phantom joins a shape that supplies its bounds with a listener. To the collision code the listener is a shape
// too, of type _physlib_shape_type_contact_listener (shape_contact_listener.h). The agent here handles a pair with
// such a listener on one side or both, after the bounding shape reports an overlap or a cast hit.
// "Phantom shape" below means the listener.
// Start with physlib_phantom_agent_register, which installs the query handlers. A one-time penetration query
// reports the pair without testing the shapes. Closest point queries and linear casts report no hits.
// physlib_phantom_agent_create starts an overlap. The agent keeps both root collidables
// so each phantom receives the same pair when the overlap ends. Each root is the outermost
// body in a chain of child shapes.
#include "physlib_referenced_objects.h"
#include "physlib_reference.h"
#include "physlib_agent_table.h"
#include "physlib_phantom_agent.h"
#include "physlib_shape_type_names.h"
#include "physlib_virtual_methods.h"

// Only the end notification is called through this view of the shape.
// Slots 5 and 10 are shape_kind and pair_added in c_physlib_phantom_shape_view.
class c_physlib_phantom_overlap_listener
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

// This view of c_physlib_phantom_agent has the same fields in the same order. Cleanup uses it to call
// the phantom shapes as listeners and to call the deleting destructor.
class c_physlib_phantom_agent_view
{
public:
	// The deleting destructor uses bit 0 of the flags to release the agent's storage.
	virtual void destroy(int free_storage_flags) = 0;

	long reference_header; // Allocation size and reference count share this word.
	long contact_manager;
	long root_a;
	long root_b;
	c_physlib_phantom_overlap_listener *listener_a;
	c_physlib_phantom_overlap_listener *listener_b;
	long type_a;
	long type_b;

	void physlib_phantom_agent_cleanup();
};

// Tells each phantom shape of the pair that the overlap has ended and destroys the agent.
// @retail 0x2ed770
void c_physlib_phantom_agent_view::physlib_phantom_agent_cleanup()
{
	if (type_a == _physlib_shape_type_contact_listener)
	{
		listener_a->pair_removed(root_a, root_b);
	}
	if (type_b == _physlib_shape_type_contact_listener)
	{
		listener_b->pair_removed(root_b, root_a);
	}
	destroy(k_physlib_destroy_free_storage_flag);
}

// The collector of a penetration query. It takes each pair that overlaps.
class c_physlib_body_pair_listener
{
public:
	virtual void destructor_slot() = 0;
	virtual void add_pair(long first_body, long second_body) = 0;
};

// Reports the pair to the collector without testing the shapes.
// @retail 0x2ed7b0
void c_physlib_pair_query_defaults::physlib_phantom_agent_penetrations(long first_body, long second_body,
	long collision_input, c_physlib_body_pair_listener *listener)
{
	listener->add_pair(first_body, second_body);
}

// A one-time query reports the pair without creating an agent or testing the shapes.
// @retail 0x2ed7d0
void __cdecl physlib_phantom_query_penetrations(long first_body, long second_body,
	long collision_input, c_physlib_body_pair_listener *listener)
{
	listener->add_pair(first_body, second_body);
}

// Ignores the query or collision step and leaves the output untouched.
// Phantoms use this for closest point queries and collision steps.
// Empty and multiray agents also use it for penetration queries.
// @retail 0x2ed7f0
void c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_query(long first_body, long second_body,
	long collision_input, long output)
{
}

// Neither collector receives a hit during a linear cast.
// @retail 0x2ed800
void c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_cast(long first_body, long second_body,
	long collision_input, long collector, long start_collector)
{
}

struct s_physlib_collidable_view;

// The phantom shape as the creation sees it, with the method that tells it of a new overlap.
class c_physlib_phantom_shape_view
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
	virtual void pair_added(s_physlib_collidable_view const *own, s_physlib_collidable_view const *other, long collision_input) {}
};

// One side of the pair, with the fields of s_physlib_collidable_body in physlib_collidable_body.h.
struct s_physlib_collidable_view
{
	c_physlib_phantom_shape_view *shape;
	long key;
	long placement;
	s_physlib_collidable_view *parent;
};

// What every collision agent starts with. The constructor leaves the reference header alone.
class c_physlib_phantom_agent_base
{
public:
	c_physlib_phantom_agent_base(long manager) : contact_manager(manager) {}
	virtual ~c_physlib_phantom_agent_base() {}

	long reference_header; // Allocation size and reference count share this word.
	long contact_manager;
};

// The agent of one pair. It lives until the enclosing agent calls cleanup.
class c_physlib_phantom_agent : public c_physlib_phantom_agent_base
{
public:
	s_physlib_collidable_view const *root_a;
	s_physlib_collidable_view const *root_b;
	// The phantom shape on each side, which hears of the overlap's end. The field stays unset if that side's
	// shape is not a phantom.
	void *listener_a;
	void *listener_b;
	long type_a;
	long type_b;

	c_physlib_phantom_agent(s_physlib_collidable_view const *first_body,
		s_physlib_collidable_view const *second_body, long manager);

	PHYSLIB_REFERENCED_NEW(k_physlib_pair_agent_memory_class)

	PHYSLIB_AGENT_METHODS
};

// The agent's table, in the order of the original's at 0x412be4. A phantom hears of bodies that come and go and nothing
// else, so most of the calls do nothing.
DEFINE_PHYSLIB_AGENT_METHODS(c_physlib_phantom_agent,
	((c_physlib_pair_query_defaults *)this)->c_physlib_pair_query_defaults::physlib_phantom_agent_penetrations(
		(long)a, (long)b, (long)input, (c_physlib_body_pair_listener *)collector),
	((c_physlib_pair_query_defaults *)this)->c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_query(
		(long)a, (long)b, (long)input, (long)collector),
	((c_physlib_pair_query_defaults *)this)->c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_cast(
		(long)a, (long)b, (long)input, (long)collector, (long)start_collector),
	((c_physlib_pair_query_defaults *)this)->c_physlib_pair_query_defaults::physlib_phantom_agent_ignore_query(
		(long)a, (long)b, (long)input, (long)output),
	((c_physlib_phantom_agent_view *)this)->physlib_phantom_agent_cleanup(),
	(void)0)

// Follows parent links to the outermost body that the phantom listener receives.
inline s_physlib_collidable_view const *physlib_collidable_get_root(s_physlib_collidable_view const *collidable)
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
c_physlib_phantom_agent::c_physlib_phantom_agent(
	s_physlib_collidable_view const *first_body, s_physlib_collidable_view const *second_body, long manager)
	: c_physlib_phantom_agent_base(manager)
{
	root_a = physlib_collidable_get_root(first_body);
	root_b = physlib_collidable_get_root(second_body);
	type_a = first_body->shape->shape_kind();
	type_b = second_body->shape->shape_kind();
}

// Creates and returns the agent that tracks this overlap.
// Each phantom receives the new pair and becomes the listener for its side.
// @retail 0x2ed8b0
c_physlib_phantom_agent *__cdecl physlib_phantom_agent_create(
	s_physlib_collidable_view const *first_body, s_physlib_collidable_view const *second_body,
	long collision_input, long manager)
{
	c_physlib_phantom_agent *pair = new c_physlib_phantom_agent(first_body, second_body, manager);
	if (pair->type_a == _physlib_shape_type_contact_listener)
	{
		c_physlib_phantom_shape_view *shape = first_body->shape;
		shape->pair_added(
			physlib_collidable_get_root(first_body), physlib_collidable_get_root(second_body), collision_input);
		pair->listener_a = shape;
	}
	if (pair->type_b == _physlib_shape_type_contact_listener)
	{
		c_physlib_phantom_shape_view *shape = second_body->shape;
		shape->pair_added(
			physlib_collidable_get_root(second_body), physlib_collidable_get_root(first_body), collision_input);
		pair->listener_b = shape;
	}
	return pair;
}

// These registered handlers report no closest points or linear cast hits for phantom shapes.
static void __cdecl physlib_phantom_ignore_closest_points(void)
{
}

static void __cdecl physlib_phantom_ignore_linear_cast(void)
{
}

// Registers the phantom agent for a phantom on either side of a pair with any shape type the wildcard covers.
// @retail 0x2ed9b0
void __cdecl physlib_phantom_agent_register(s_physlib_collision_dispatcher *dispatcher)
{
	// The dispatcher stores all four handlers in one array of callback addresses.
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_phantom_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_phantom_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = physlib_phantom_ignore_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = physlib_phantom_ignore_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_contact_listener,
		_physlib_shape_type_all);
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_all,
		_physlib_shape_type_contact_listener);
}
