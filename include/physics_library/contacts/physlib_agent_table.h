/* The collision dispatcher chooses the code that tests two bodies for contact. It looks up four handlers by
   the two shape types. The first creates an agent, the object that tests this pair of bodies. The other three
   find penetrations, closest points and hits along a path. It looks up a contact factory by the two response
   types. The factory supplies the manager of the pair's contacts. Pairs that ignore contacts share one manager.
   A shape can also use the handlers registered for an alternate type.
   Start with s_physlib_collision_dispatcher near the end of this file. */

#ifndef PHYSLIB_AGENT_TABLE_H
#define PHYSLIB_AGENT_TABLE_H

#include "physlib_growable_array.h"
#include "physlib_sized_reference.h"
#include "physics_allocator.h"
#include "layout_checks.h"
#include "physlib_shape_type_names.h"

/* The dispatcher saves this warning switch with each registration. The copy constructor
   preserves the original code for passing the switch by value. */
struct s_physlib_agent_override_check
{
	unsigned char checks_overrides;
	s_physlib_agent_override_check(bool enabled) : checks_overrides(enabled) {}
	s_physlib_agent_override_check(s_physlib_agent_override_check const &other)
		: checks_overrides(other.checks_overrides) {}
};

/* A handler of any of the four kinds. The tables hold them all as this type, and each caller knows the real one. */
typedef void (__cdecl *s_physlib_agent_callback)(void);

enum e_physlib_agent_handler_slot
{
	_physlib_agent_handler_create = 0,
	_physlib_agent_handler_penetrations = 1,
	_physlib_agent_handler_closest_points = 2,
	_physlib_agent_handler_linear_cast = 3
};

/* Each pair supplies handlers for creation, penetration, closest points and linear casts, in that order. */
struct s_physlib_agent_callbacks
{
	enum { k_physlib_agent_handler_count = 4 };

	s_physlib_agent_callback handler[k_physlib_agent_handler_count];
};

/* A saved registration for an ordered pair. Type -1 matches types 1 through 31. */
struct s_physlib_agent_registration
{
	long first_type;
	long second_type;
	unsigned char checks_overrides;
	s_physlib_agent_callbacks handlers;
};

/* The type fields identify the registered pair. An exact match has level 0. Each alternate type step
   and each wildcard adds one to the level. Pairs with the default handlers start at level 100. */
struct s_physlib_agent_pair_record
{
	char first_type;
	char second_type;
	char level;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_registrations, s_physlib_agent_registration);

/* The dispatcher walks this list to reinstall handlers. Registering a pair again moves it to the
   end, so the walk can skip registrations and visit others twice. The shift can also replace
   the handlers at the address passed to physlib_agent_table_register_pair. */
struct s_physlib_agent_registration_list : s_physlib_registrations
{

	s_physlib_agent_registration_list()
	{
		data = 0;
		size = 0;
		capacity_and_flags = k_physlib_array_unowned_flag;
	}

	~s_physlib_agent_registration_list()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			s_physlib_agent_registration *storage = data;
			physlib_allocator()->release(storage,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_agent_registration),
				k_physlib_array_block_tag);
		}
	}
};

/* The dispatcher can handle type using the handlers for alternate. */
struct s_physlib_alternate_shape_type
{
	long type;
	long alternate;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_substitutions, s_physlib_alternate_shape_type);

/* Direct substitutions from which the dispatcher builds its type masks. */
struct s_physlib_alternate_type_list : s_physlib_substitutions
{
	s_physlib_alternate_type_list()
	{
		data = 0;
		size = 0;
		capacity_and_flags = k_physlib_array_unowned_flag;
	}

	~s_physlib_alternate_type_list()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
			physlib_allocator()->release(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) *
					sizeof(s_physlib_alternate_shape_type),
				k_physlib_array_block_tag);
	}
};

/* The start of the dispatcher: its reference count and the function that creates the default agent.
   Resetting the dispatcher installs that function for every shape pair. */
class c_physlib_dispatcher_base : public c_sized_reference_base
{
public:
	c_physlib_dispatcher_base(void *factory) : default_agent_factory(factory) {}
	void *default_agent_factory;
};

/* Where the lists that follow the tables start in the dispatcher. physlib_dispatcher_views.h uses it too. */
#define k_dispatch_alternate_types_offset 0x4d90

/* The collision dispatcher. contact_factories has a contact factory for each pair of collision response types.
   response_objects is the same table as the destructor reads it.
   type_mask has one bit for each type that a shape type is handled as, its own included. The handler tables
   have one function for each pair of the 32 shape types. When checks_overrides is set, replacing a more
   specific registration formats a warning but still installs the new handlers. */
struct s_physlib_collision_dispatcher : c_physlib_dispatcher_base
{
	enum
	{
		k_physlib_response_type_count = 8,
		k_physlib_shape_type_count = 32
	};

	PHYSLIB_REFERENCED_NEW(k_physlib_shape_memory_tag)

	s_physlib_collision_dispatcher(void *default_agent_factory, c_physlib_referenced_object *default_contact_factory);
	virtual ~s_physlib_collision_dispatcher();

	/* The constructor retains each reference and the destructor releases it. */
	union
	{
		c_physlib_referenced_object *contact_factories[k_physlib_response_type_count][k_physlib_response_type_count];
		c_sized_reference_base *response_objects[k_physlib_response_type_count][k_physlib_response_type_count];
	};
	unsigned long type_mask[k_physlib_shape_type_count];
	/* s_physlib_agent_reset_view separates the default creator from the three query tables. */
	s_physlib_agent_callback handler_tables[s_physlib_agent_callbacks::k_physlib_agent_handler_count]
		[k_physlib_shape_type_count][k_physlib_shape_type_count];
	s_physlib_agent_pair_record pair_records[k_physlib_shape_type_count][k_physlib_shape_type_count];
	unsigned char has_installed_agents;
	unsigned char checks_overrides;
	char unknown4d8e[k_dispatch_alternate_types_offset - 0x4d8e];
	s_physlib_alternate_type_list alternate_types;
	s_physlib_agent_registration_list registrations;

	/* Enable or suppress warnings for subsequent registrations. */
	void physlib_agent_table_check_overrides(s_physlib_agent_override_check override_check);

	/* Install the handlers for this pair and for types that use either member of the pair as an alternate.
	   The function installs those other types first by calling itself with level increased by one.
	   Registration starts at level 0. Each pair records the registered types for override warnings.
	   The level counts substitutions and wildcards so the dispatcher can detect a less specific override. */
	void physlib_agent_table_install_pair(
		s_physlib_agent_callbacks const *handlers, long first_type, long second_type, long registered_first_type,
		long registered_second_type, long level);

	/* Replace earlier registrations of this ordered pair, append it to the list and install its handlers. */
	void physlib_agent_table_register_pair(
		s_physlib_agent_callbacks const *handlers, long first_type, long second_type);

	/* Register an alternate type and merge its mask into this type and all types that use it.
	   If agents are installed, reset their tables and revisit the registrations before adding
	   the new alternative. */
	void physlib_dispatcher_add_alternate_type(long type, long alternate);
};

CHECK_SIZE(s_physlib_collision_dispatcher, 0x4da8);

#endif
