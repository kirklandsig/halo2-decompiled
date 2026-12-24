#ifndef HAVOK_AGENT_TABLE_H
#define HAVOK_AGENT_TABLE_H
// Havok (third-party physics library): the collision dispatcher, which finds the handlers for a pair of
// shapes by their two types. Handlers are registered for a pair of types and then installed for every type
// that is handled as one of the two.
#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "physics_allocator.h"

// a flag in a struct with a copy constructor, passed by value; written this way to match the original's code
struct s_havok_agent_override_check
{
 unsigned char checks_overrides;
 s_havok_agent_override_check(bool value) : checks_overrides(value) {}
 s_havok_agent_override_check(s_havok_agent_override_check const &other) : checks_overrides(other.checks_overrides) {}
};

typedef void (__cdecl *s_havok_agent_callback)(void);

// The four handlers of a pair of shape types: the first creates the agent of the pair, the others look for
// penetrations, for closest points and for hits along a path.
struct s_havok_agent_callbacks
{
	s_havok_agent_callback handler[4];
};

// A registered pair, where the type -1 stands for all types. flag is what checks_overrides was at the time.
struct s_havok_agent_registration
{
	long first_type;
	long second_type;
	unsigned char flag;
	s_havok_agent_callbacks handlers;
};

// The registration that the installed handlers of a pair come from. level is 0 for the registered pair itself
// and one more for each step to a type handled as another and for each -1; a pair without handlers has level
// 100.
struct s_havok_agent_pair_record
{
	char first_type;
	char second_type;
	char level;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_registrations, s_havok_agent_registration);

// the registrations, owning their storage unless its top bit says otherwise
struct s_havok_agent_registration_list : s_havok_registrations
{
	s_havok_agent_registration_list()
	{
		data = 0;
		size = 0;
		capacity_and_flags = 0x80000000;
	}

	~s_havok_agent_registration_list()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			s_havok_agent_registration *storage = data;
			havok_allocator()->release(storage, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_agent_registration), 0x12);
		}
	}
};

// a shape type that is handled as another one (havok_dispatcher_add_alternate_type)
struct s_havok_alternate_shape_type
{
	long type;
	long alternate;
};

ELEMENTS_2D91D0(s_havok_substitutions, s_havok_alternate_shape_type);

struct s_havok_alternate_type_list : s_havok_substitutions
{
	s_havok_alternate_type_list()
	{
		data = 0;
		size = 0;
		capacity_and_flags = 0x80000000;
	}

	~s_havok_alternate_type_list()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
			havok_allocator()->release(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_alternate_shape_type), 0x12);
	}
};

class c_havok_dispatcher_base : public c_sized_reference_base
{
public:
	c_havok_dispatcher_base(void *entry) : default_entry(entry) {}
	void *default_entry;
};

// The collision dispatcher. response_objects has a contact factory for each pair of collision response types.
// type_mask has one bit for each type that a shape type is handled as, its own included. The handler tables
// have one function for each pair of the 32 shape types. While checks_overrides is set, installing checks
// whether handlers replace those of a more special registration.
struct s_havok_collision_dispatcher : c_havok_dispatcher_base
{
	REFERENCED_NEW_2D88A0(0x22)

	s_havok_collision_dispatcher(void *default_entry, c_havok_referenced_object *empty);
	virtual ~s_havok_collision_dispatcher();

	// The constructor retains each reference and the destructor releases it.
	union
	{
		c_havok_referenced_object *shared[8][8];
		c_sized_reference_base *response_objects[8][8];
	};
	unsigned long type_mask[32];
	s_havok_agent_callback handler_tables[4][32][32];
	s_havok_agent_pair_record pair_records[32][32];
	unsigned char has_installed_agents;
	unsigned char checks_overrides;
	char unknown4d8e[0x4d90 - 0x4d8e];
	s_havok_alternate_type_list alternate_types;
	s_havok_agent_registration_list registrations;

	void havok_agent_table_check_overrides(s_havok_agent_override_check override_check);
	void havok_agent_table_install_pair(s_havok_agent_callbacks const *handlers, long first_type, long second_type, long first_type_again,
		long second_type_again, long level);
	void havok_agent_table_register_pair(s_havok_agent_callbacks const *handlers, long first_type, long second_type);
	// records that shape type `type` is handled as `alternate`
	void havok_dispatcher_add_alternate_type(long type, long alternate);
};

typedef char assert_dispatcher_2e5fd0_size[sizeof(s_havok_collision_dispatcher) == 0x4da8 ? 1 : -1];

#endif
