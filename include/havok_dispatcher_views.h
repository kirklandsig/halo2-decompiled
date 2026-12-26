/* Two views of the collision dispatcher set up shape pair handlers and contact factories. */

#ifndef HAVOK_DISPATCHER_VIEWS_H
#define HAVOK_DISPATCHER_VIEWS_H
#include "havok_agent_table.h"
#include "havok_referenced_objects.h"

enum
{
	k_dispatch_reference_bytes = 8,
	k_dispatch_base_bytes = 0xc,
	k_dispatch_pair_size = 2,
	k_dispatch_handler_offset = 0x18c,
	k_dispatch_shape_count = 32,
	k_dispatch_response_count = 8
};

typedef void (__cdecl *s_havok_dispatch_query_callback)(void);

/* Reset sets weight to 100 and leaves the registered types alone. An exact match has weight zero.
   Each substitution or wildcard adds one. A higher weight can trigger a warning but never blocks replacement. */
struct s_havok_agent_priority_cell
{
	char registered_types[k_dispatch_pair_size]; /* First and second shape types from the registration. */
	char weight;
};

/* The dispatcher keeps one creation function and three queries for each ordered pair of shape types. */
struct s_havok_agent_reset_view
{
	char reference_header[k_dispatch_reference_bytes];
	void *default_entry; /* Creates the default agent. */
	char factories_and_masks[k_dispatch_handler_offset - k_dispatch_base_bytes];
	void *entry[k_dispatch_shape_count][k_dispatch_shape_count];
	s_havok_dispatch_query_callback first[k_dispatch_shape_count][k_dispatch_shape_count]; /* Penetrations. */
	s_havok_dispatch_query_callback second[k_dispatch_shape_count][k_dispatch_shape_count]; /* Closest points. */
	s_havok_dispatch_query_callback third[k_dispatch_shape_count][k_dispatch_shape_count]; /* Linear casts. */
	s_havok_agent_priority_cell cell[k_dispatch_shape_count][k_dispatch_shape_count];

	/* Restore the default creator, empty queries and lowest priority for every pair. */
	void reset();
};

/* The dispatcher holds one reference per occupied response pair.
   Each shape mask includes the type itself and all its direct and indirect alternatives. */
class c_havok_contact_factory_table
{
public:
	char dispatcher_base[k_dispatch_base_bytes]; /* Reference header and default agent creator. */
	c_havok_referenced_object *entry[k_dispatch_response_count][k_dispatch_response_count];
	unsigned long masks[k_dispatch_shape_count];
	char unknown18c[0x4d90 - k_dispatch_handler_offset]; /* Skip the pair tables and registration flags. */
	s_havok_substitutions alternate_types;

	/* Replace the row and column for response_type (0 through 7).
	   Each slot retains the new factory and releases the old one. Both must be non-null. */
	void set_contact_factory_for_response_type(c_havok_referenced_object *factory, long response_type);

	/* Merge the source mask into the target and pass the combined mask to each type that uses the target.
	   Start at depth zero. The recursion counts steps but never tests depth. */
	void havok_agent_table_merge_masks(long target, long source, long depth);
};

#endif
