/* Two views of the collision dispatcher set up shape pair handlers and contact factories. */

#ifndef PHYSLIB_DISPATCHER_VIEWS_H
#define PHYSLIB_DISPATCHER_VIEWS_H
#include "physlib_agent_table.h"
#include "physlib_referenced_objects.h"

enum
{
	k_dispatch_reference_bytes = 8,
	k_dispatch_base_bytes = 0xc,
	k_dispatch_handler_offset = 0x18c,
	k_dispatch_shape_count = s_physlib_collision_dispatcher::k_physlib_shape_type_count,
	k_dispatch_response_count = s_physlib_collision_dispatcher::k_physlib_response_type_count
};

/* Each ordered pair of shape types has a function that supplies its collision agent and three queries.
   An exact match has level 0. Each alternate type or wildcard adds one.
   Reset restores the four default handlers and sets each level to 100 without changing the registered types. */
struct s_physlib_agent_reset_view
{
	char reference_header[k_dispatch_reference_bytes];
	void *default_agent_factory; /* Creates the default agent. */
	char factories_and_masks[k_dispatch_handler_offset - k_dispatch_base_bytes];
	void *create[k_dispatch_shape_count][k_dispatch_shape_count];
	s_physlib_agent_callback penetration[k_dispatch_shape_count][k_dispatch_shape_count];
	s_physlib_agent_callback closest[k_dispatch_shape_count][k_dispatch_shape_count];
	s_physlib_agent_callback linear_cast[k_dispatch_shape_count][k_dispatch_shape_count];
	s_physlib_agent_pair_record pair_records[k_dispatch_shape_count][k_dispatch_shape_count];

	/* Restore the default creator, empty queries and lowest priority for every pair. */
	void reset();
};

/* The dispatcher selects a contact factory by the two bodies' collision response types.
   The factory supplies the pair's contact manager. Each occupied slot holds one reference.
   Each shape mask includes the type itself and all the types whose handlers it can use, directly or indirectly. */
class c_physlib_contact_factory_table
{
public:
	char dispatcher_base[k_dispatch_base_bytes]; /* Reference header and default agent creator. */
	c_physlib_referenced_object *entry[k_dispatch_response_count][k_dispatch_response_count];
	unsigned long masks[k_dispatch_shape_count];
	char pair_tables_and_registration_flags[k_dispatch_alternate_types_offset - k_dispatch_handler_offset];
	s_physlib_substitutions alternate_types;

	/* Replace the row and column for response_type (0 through 7).
	   Each slot retains the new factory and releases the old one. Both must be non-null. */
	void set_contact_factory_for_response_type(c_physlib_referenced_object *factory, long response_type);

	/* Merge the source mask into the target and pass the combined mask to each type that uses the target.
	   Start at depth zero. The recursion counts steps but never tests depth. */
	void physlib_agent_table_merge_masks(long target, long source, long depth);
};

#endif
