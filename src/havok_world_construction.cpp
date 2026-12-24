// @flags /O2 /GL- /GX
// Havok (third-party physics library): the constructor of the simulated
// world. It warns when the code using the library was built against another
// version, takes its settings from a description, and makes the objects it
// keeps: the table of empty slots, the object that dispatches pair queries
// (with the empty object it starts from), the settings the solver steps
// with, the fixed body every other body can be joined to, and the stepping
// values.
#include "havok_default_filter_construction.cpp"
#include "world_3101c0.h"
#include "owner_317280.h"
#include "world_pair_filter.h"
#include "stream_holder_2d8e70.h"
#include "tagged_objects_2e4ff0.h"
#include "owned_reference_318b90.h"
#include "motion_description_3115a0.h"
#include "slot_table_372a40.h"
#include "pair_notifications_315e70.h"
#include "havok_reference.h"
#include "havok_components.h"
#include <xmmintrin.h>
#include <new>

class_2e4ff0 *__cdecl havok_axis_sweep_create(long arg_0, long arg_1, int count);
struct s_havok_empty_agent_storage;
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

// the game's error handler; its third slot reports a message
class c_havok_error_handler_interface
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void report(char const *title, unsigned long id, char const *message, char const *file, long line) {}
};

extern c_havok_error_handler_interface *g_havok_error_handler;

// the dispatcher of pair queries (0x2e5fd0)
#include "agent_table_2e5d50.h"

struct s_havok_entity_allocation_header;
void __cdecl havok_entity_free_block(s_havok_entity_allocation_header *block);
typedef s_havok_collision_dispatcher dispatcher_2e5fd0;

// the world's settings for the bodies it steps (0x30c770)
class c_havok_pair_factory_setup
{
public:
	void havok_world_register_contact_factories();
};

// a body's description as it is built (0x311340)
struct s_havok_body_description : s_havok_body_motion_description
{
	s_havok_body_description();
};

// the description of the fixed body, which gives its pairs back when it goes
struct s_havok_fixed_body_description : s_havok_body_description
{
	~s_havok_fixed_body_description()
	{
		if ((pairs.capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(pairs.data, (pairs.capacity_and_flags & 0x7fffffff) * sizeof(s_havok_description_property), 0x12);
		}
	}
};

// a body built from a description (0x311ba0)
class c_havok_rigid_body : public hkEntity
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x28, s_havok_entity_allocation_header, havok_entity_free_block)

	char unknown3c[0xa0 - sizeof(hkEntity)];

	c_havok_rigid_body(s_havok_body_description const *description);
};

// blocks from the allocator with a tag, not recording their size
#define BLOCK_NEW_3101C0(tag) \
	static void *operator new(unsigned int size) \
	{ \
		return g_havok_block_allocator->allocate_block(size, tag); \
	} \
	static void operator delete(void *block, unsigned int size) \
	{ \
		g_havok_block_allocator->release_block(block, size, tag); \
	}

// The world's pair notification handler for its special matrix entries.
typedef c_havok_volume_pair_notifier empty_entry_3101c0;

// the parts of the solver settings that answer queries
// the values the solver steps with
struct s_havok_collision_step_settings
{
	BLOCK_NEW_3101C0(0x1a)

	bool field_0;
	float field_4;
	float field_8;
	long field_c;
	long field_10;
	bool field_14;
	float field_18;
	long field_1c;

	s_havok_collision_step_settings()
	{
		field_0 = true;
		field_4 = 0.1f;
		field_8 = 0.1f;
		field_c = 0;
		field_14 = true;
		field_18 = 0.01f;
		field_1c = 20;
	}
};

struct s_havok_world_option
{
	unsigned char field_0;
};

// the world's description
struct s_havok_world_settings
{
	__m128 field_0;
	bool field_10;
	char unknown11[3];
	long field_14;
	char unknown18[8];
	__m128 field_20;
	__m128 field_30;
	long field_40;
	float field_44;
	float field_48;
	long field_4c;
	bool field_50;
	s_havok_world_option field_51;
	char unknown52[2];
	float field_54;
	float field_58;
	long field_5c;
	long field_60;
	bool field_64;
	char unknown65[3];
	float field_68;
	float field_6c;
	long field_70;
	long field_74;
	bool field_78;
	char unknown79[3];
	float field_7c;
	long field_80;
	bool field_84;
	char unknown85[3];
	long field_88;
	long field_8c;
};

// Owns the simulation islands, fixed body, collision dispatcher, broad phase, filters and listeners.
// @retail 0x3101c0
c_havok_world::c_havok_world(s_havok_world_settings const &description, long version) : c_a(1)
{
	if (version != 0x4f4c)
	{
		char buffer[0x200];
		c_havok_text_stream stream(buffer, sizeof(buffer), s_havok_boolean_flag(true));
		stream.havok_text_stream_write_string("** Havok libs built with version [")
			->havok_text_stream_write_integer(0x4f4c)
			->havok_text_stream_write_string("], used with code built with [")
			->havok_text_stream_write_unsigned(version)
			->havok_text_stream_write_string("]. **");
		g_havok_error_handler->report("Error", 0x53c94b42, buffer, ".\\world\\hkWorld.cpp", 0xa74);
	}
	field_130 = 1;
	field_134 = 0xfffffff;
	field_e0 = description.field_0;
	field_23c = description.field_10;
	field_23d = description.field_84;
	field_30 = description.field_88;
	field_34 = description.field_8c;
	field_210 = description.field_20;
	field_220 = description.field_30;
	field_230 = description.field_40;
	field_c4 = havok_axis_sweep_create((long)&field_210, (long)&field_220, description.field_40);
	field_234 = description.field_14;
	field_238 = field_234 / 2;
	slots = new c_havok_pair_dispatch_table();
	empty_entry = new empty_entry_3101c0();
	slots->store_slot_372a40(10, empty_entry);
	slots->store_slot_372a40(17, empty_entry);
	slots->store_slot_372a40(18, empty_entry);
	c_havok_contact_constraint_factory *empty = new c_havok_contact_constraint_factory(this);
	dispatcher = new dispatcher_2e5fd0(havok_get_empty_pair_agent, (c_havok_referenced_object *)empty);
	havok_reference_remove((c_havok_reference_counted *)empty);
	settings_owner = new settings_owner_3101c0();
	settings = new s_havok_collision_query_settings();
	settings->dispatcher = dispatcher;
	settings->field_8 = description.field_60;
	settings->values = new s_havok_collision_step_settings();
	settings->values->field_4 = description.field_68;
	settings->values->field_8 = description.field_6c;
	settings->values->field_c = description.field_70;
	settings->values->field_10 = description.field_74;
	settings->values->field_0 = description.field_64;
	settings->values->field_14 = description.field_78;
	settings->values->field_18 = description.field_7c;
	settings->values->field_1c = description.field_80;
	settings->owner = settings_owner;
	((c_havok_pair_factory_setup *)this)->havok_world_register_contact_factories();
	field_2c = new c_havok_simulation_island((long)this);
	field_2c->field_24 = -1;
	field_2c->flag_29.s_havok_island_state_flag::s_havok_island_state_flag(false);
	field_2c->flag_30.s_havok_island_state_flag::s_havok_island_state_flag(true);
	{
		s_havok_fixed_body_description fixed;
		fixed.field_b4 = 7;
		fixed.field_a0 = 0.0f;
		fixed_body = new c_havok_rigid_body(&fixed);
		((hkWorld *)this)->entity_world_insert((hkEntity *)fixed_body);
	}
	settings_copy = *(s_havok_collision_input_fields *)settings;
	s_havok_solver_step_parameters &steps = field_160;
	steps.field_0 = 1.0f;
	steps.field_4 = description.field_44;
	steps.field_8 = description.field_48;
	steps.field_c = description.field_44 * 0.5f;
	steps.field_1c = description.field_4c;
	steps.field_20 = 1.0f / description.field_4c;
	steps.field_18 = 0.99f;
	s_havok_solver_iteration_factors &pair = field_1a8;
	pair.field_4 = steps.field_20;
	pair.field_0 = steps.field_18;
	field_150 = 0;
	field_254 = 0;
	field_23e = false;
	field_240 = false;
	if (description.field_50)
	{
		havok_world_enable_contact_threshold(description.field_51);
	}
	field_248 = (field_244 = description.field_54) * description.field_58;
	field_24c = description.field_5c;
	field_250 = new last_object_3101c0();
	field_c0 = 0;
	field_12c = state_3101c0_clear;
	field_12d = state_3101c0_clear;
}
