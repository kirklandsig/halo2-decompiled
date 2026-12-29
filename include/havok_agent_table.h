/* The collision dispatcher chooses the code that tests two bodies for contact. It looks up four handlers by
   the two shape types. The first creates an agent, the object that tests this pair of bodies. The other three
   find penetrations, closest points and hits along a path. It looks up a contact factory by the two response
   types. The factory creates the manager of the pair's contacts.
   A shape can also use the handlers registered for an alternate type.
   Start with s_havok_collision_dispatcher near the end of this file. */

#ifndef HAVOK_AGENT_TABLE_H
#define HAVOK_AGENT_TABLE_H

#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "physics_allocator.h"
#include "layout_checks.h"
#include "havok_shape_type_names.h"

/* The dispatcher saves this warning switch with each registration. The copy constructor
   preserves the original code for passing the switch by value. */
struct s_havok_agent_override_check
{
	unsigned char checks_overrides;
	s_havok_agent_override_check(bool enabled) : checks_overrides(enabled) {}
	s_havok_agent_override_check(s_havok_agent_override_check const &other)
		: checks_overrides(other.checks_overrides) {}
};

/* A handler of any of the four kinds. The tables hold them all as this type, and each caller knows the real one. */
typedef void (__cdecl *s_havok_agent_callback)(void);

enum e_havok_agent_handler_slot
{
	_havok_agent_handler_create = 0,
	_havok_agent_handler_penetrations = 1,
	_havok_agent_handler_closest_points = 2,
	_havok_agent_handler_linear_cast = 3
};

/* Each pair supplies handlers for creation, penetration, closest points and linear casts, in that order. */
struct s_havok_agent_callbacks
{
	enum { k_havok_agent_handler_count = 4 };

	s_havok_agent_callback handler[k_havok_agent_handler_count];
};

/* A saved registration for an ordered pair. Type -1 matches types 1 through 31. */
struct s_havok_agent_registration
{
	long first_type;
	long second_type;
	unsigned char checks_overrides;
	s_havok_agent_callbacks handlers;
};

/* The type fields identify the registered pair. An exact match has level 0. Each alternate type step
   and each wildcard adds one to the level. Pairs with the default handlers start at level 100. */
struct s_havok_agent_pair_record
{
	char first_type;
	char second_type;
	char level;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_registrations, s_havok_agent_registration);

/* The dispatcher walks this list to reinstall handlers. Registering a pair again moves it to the
   end, so the walk can skip registrations and visit others twice. The shift can also replace
   the handlers at the address passed to havok_agent_table_register_pair. */
struct s_havok_agent_registration_list : s_havok_registrations
{

	s_havok_agent_registration_list()
	{
		data = 0;
		size = 0;
		capacity_and_flags = k_havok_array_unowned_flag;
	}

	~s_havok_agent_registration_list()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			s_havok_agent_registration *storage = data;
			havok_allocator()->release(storage,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_agent_registration),
				k_havok_array_block_tag);
		}
	}
};

/* The dispatcher can handle type using the handlers for alternate. */
struct s_havok_alternate_shape_type
{
	long type;
	long alternate;
};

HAVOK_GROWABLE_ARRAY(s_havok_substitutions, s_havok_alternate_shape_type);

/* Direct substitutions from which the dispatcher builds its type masks. */
struct s_havok_alternate_type_list : s_havok_substitutions
{
	s_havok_alternate_type_list()
	{
		data = 0;
		size = 0;
		capacity_and_flags = k_havok_array_unowned_flag;
	}

	~s_havok_alternate_type_list()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
			havok_allocator()->release(data,
				(capacity_and_flags & k_havok_array_capacity_mask) *
					sizeof(s_havok_alternate_shape_type),
				k_havok_array_block_tag);
	}
};

/* The start of the dispatcher: its reference count and the function that creates the default agent.
   Resetting the dispatcher installs that function for every shape pair. */
class c_havok_dispatcher_base : public c_sized_reference_base
{
public:
	c_havok_dispatcher_base(void *factory) : default_agent_factory(factory) {}
	void *default_agent_factory;
};

/* Where the lists that follow the tables start in the dispatcher. havok_dispatcher_views.h uses it too. */
#define k_dispatch_alternate_types_offset 0x4d90

/* The collision dispatcher. contact_factories has a contact factory for each pair of collision response types.
   response_objects is the same table as the destructor reads it.
   type_mask has one bit for each type that a shape type is handled as, its own included. The handler tables
   have one function for each pair of the 32 shape types. When checks_overrides is set, replacing a more
   specific registration formats a warning but still installs the new handlers. */
struct s_havok_collision_dispatcher : c_havok_dispatcher_base
{
	enum
	{
		k_havok_response_type_count = 8,
		k_havok_shape_type_count = 32
	};

	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	s_havok_collision_dispatcher(void *default_agent_factory, c_havok_referenced_object *default_contact_factory);
	virtual ~s_havok_collision_dispatcher();

	/* The constructor retains each reference and the destructor releases it. */
	union
	{
		c_havok_referenced_object *contact_factories[k_havok_response_type_count][k_havok_response_type_count];
		c_sized_reference_base *response_objects[k_havok_response_type_count][k_havok_response_type_count];
	};
	unsigned long type_mask[k_havok_shape_type_count];
	/* s_havok_agent_reset_view separates the default creator from the three query tables. */
	s_havok_agent_callback handler_tables[s_havok_agent_callbacks::k_havok_agent_handler_count]
		[k_havok_shape_type_count][k_havok_shape_type_count];
	s_havok_agent_pair_record pair_records[k_havok_shape_type_count][k_havok_shape_type_count];
	unsigned char has_installed_agents;
	unsigned char checks_overrides;
	char unknown4d8e[k_dispatch_alternate_types_offset - 0x4d8e];
	s_havok_alternate_type_list alternate_types;
	s_havok_agent_registration_list registrations;

	/* Enable or suppress warnings for subsequent registrations. */
	void havok_agent_table_check_overrides(s_havok_agent_override_check override_check);

	/* Install the handlers for this pair and for types that use either member of the pair as an alternate.
	   The function installs those other types first by calling itself with level increased by one.
	   Registration starts at level 0. Each pair records the registered types for override warnings.
	   The level counts substitutions and wildcards so the dispatcher can detect a less specific override. */
	void havok_agent_table_install_pair(
		s_havok_agent_callbacks const *handlers, long first_type, long second_type, long registered_first_type,
		long registered_second_type, long level);

	/* Replace earlier registrations of this ordered pair, append it to the list and install its handlers. */
	void havok_agent_table_register_pair(
		s_havok_agent_callbacks const *handlers, long first_type, long second_type);

	/* Register an alternate type and merge its mask into this type and all types that use it.
	   If agents are installed, reset their tables and revisit the registrations before adding
	   the new alternative. */
	void havok_dispatcher_add_alternate_type(long type, long alternate);
};

CHECK_SIZE(s_havok_collision_dispatcher, 0x4da8);

#endif
