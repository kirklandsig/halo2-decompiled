#ifndef HAVOK_AGENT_TABLE_H
#define HAVOK_AGENT_TABLE_H
// Havok (third-party physics library): the table of handlers for pairs of
// shape types (0x2e5990 resets it). Registering a set of four handlers for a
// pair drops any earlier registration of the same pair, records the new one
// (with the flag 0x2e5a10 sets) and then installs it (havok_agent_table_install_pair).
#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "physics_allocator.h"

struct s_havok_agent_override_check
{
 unsigned char checks_overrides;
 s_havok_agent_override_check(bool value) : checks_overrides(value) {}
 s_havok_agent_override_check(s_havok_agent_override_check const &other) : checks_overrides(other.checks_overrides) {}
};

typedef void (__cdecl *s_havok_agent_callback)(void);

// the four handlers registered together for a pair of shape types
struct s_havok_agent_callbacks
{
	s_havok_agent_callback handler[4];
};

struct s_havok_agent_registration
{
	long first_type;
	long second_type;
	unsigned char flag;
	s_havok_agent_callbacks handlers;
};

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

// a shape type handled as another one where it has no handlers of its own
// (havok_dispatcher_add_alternate_type records them)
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

// the collision dispatcher (retail table 0x412704 over the reference base
// 0x452c30): an 8 by 8 table of reference-counted objects for pairs of
// response types at +0xc, the handler tables, the alternate shape types and
// the registrations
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

	void havok_agent_table_check_overrides(s_havok_agent_override_check arg_0);
	void havok_agent_table_install_pair(s_havok_agent_callbacks const *handlers, long first_type, long second_type, long first_type_again,
		long second_type_again, long level);
	void havok_agent_table_register_pair(s_havok_agent_callbacks const *handlers, long first_type, long second_type);
	// records that shape type `type` is handled as `alternate`
	void havok_dispatcher_add_alternate_type(long type, long alternate);
};

typedef char assert_dispatcher_2e5fd0_size[sizeof(s_havok_collision_dispatcher) == 0x4da8 ? 1 : -1];

#endif
