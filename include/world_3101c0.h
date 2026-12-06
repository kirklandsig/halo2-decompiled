#ifndef WORLD_3101C0_H
#define WORLD_3101C0_H

#include "reference_counted_2d88a0.h"
#include "unknown_1cec30.h"
#include "unknown_1efac0.h"

struct s_311120;
void __cdecl function_311120(s_311120 *block);

class c_311ba0;
class object_3171a0;
class class_2e1090;
typedef class_2e1090 class_2e4ff0;
struct s_1c3a40;
class slot_table_372a40;
class dispatcher_315e70;
class listener_b_30d1b0;
class listeners_30d1b0;
typedef listener_b_30d1b0 settings_part_b_3101c0;
typedef listeners_30d1b0 settings_owner_3101c0;
class class_30cea0;
typedef class_30cea0 last_object_3101c0;
class c_2dfbf0;
struct s_30cb70;
struct s_3111d0;
struct step_values_3101c0;
struct solver_settings_3101c0;

// the deleting destructor, first in the vtable
class deletable_310a70
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

#define ARRAY_310A70(name, type) \
	struct name \
	{ \
		type *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(0x80000000) {} \
		~name() \
		{ \
			if ((capacity_and_flags & 0x80000000) == 0) \
			{ \
				type *block = data; \
				g_memory_2d88a0->release_block(block, (capacity_and_flags & 0x7fffffff) * sizeof(type), 0x12); \
			} \
		} \
	};

struct pair_310a70
{
	long first;
	long second;
};

ARRAY_310A70(groups_310a70, c_havok_body_group *)
ARRAY_310A70(pairs_310a70, pair_310a70)
ARRAY_310A70(pointers_310a70, void *)
ARRAY_310A70(counted_310a70, referenced_2d88a0 *)

// the solver's settings
struct settings_values_3101c0
{
	void *dispatcher;
	settings_part_b_3101c0 *owner;
	long field_8;
	union { step_values_3101c0 *values; void *block; };
};

struct solver_settings_3101c0 : settings_values_3101c0
{
	static void *operator new(unsigned int size)
	{
		return g_memory_2d88a0->allocate_block(size, 0x1a);
	}
	static void operator delete(void *block, unsigned int size)
	{
		g_memory_2d88a0->release_block(block, size, 0x1a);
	}
};

typedef solver_settings_3101c0 settings_310a70;

struct s_steps_3101c0
{
	float field_0;
	float field_4;
	float field_8;
	float field_c;
	char unknown10[8];
	float field_18;
	long field_1c;
	float field_20;
};

struct s_pair_3101c0
{
	float field_0;
	float field_4;
};

enum state_3101c0 { state_3101c0_clear = 0 };

class c_3101c0 : public c_a
{
public:
	groups_310a70 active_groups;
	groups_310a70 inactive_groups;
	pairs_310a70 pending;
	union { object_3171a0 *field_2c; c_havok_body_group *fixed_group; };
	long field_30;
	long field_34;
	hkEntity *fixed_body;
	pointers_310a70 array_3c;
	pointers_310a70 array_48;
	pointers_310a70 array_54;
	pointers_310a70 array_60;
	pointers_310a70 array_6c;
	pointers_310a70 array_78;
	pointers_310a70 array_84;
	pointers_310a70 array_90;
	pointers_310a70 array_9c;
	pointers_310a70 array_a8;
	pointers_310a70 array_b4;
	long field_c0;
	union { class_2e4ff0 *field_c4; referenced_2d88a0 *counted_c4; };
	union { s_1c3a40 *dispatcher; referenced_2d88a0 *counted_c8; };
	solver_settings_3101c0 *settings;
	union { settings_owner_3101c0 *settings_owner; referenced_2d88a0 *counted_d0; };
	char unknownd4[0xe0 - 0xd4];
	__m128 field_e0;
	counted_310a70 waiting;
	pointers_310a70 array_fc;
	pointers_310a70 array_108;
	counted_310a70 released;
	pointers_310a70 volumes;
	union
	{
		struct { state_3101c0 field_12c : 8; state_3101c0 field_12d : 8; };
		bool locked;
	};
	long field_130;
	long field_134;
	union { slot_table_372a40 *slots; slot_table_372a40 *helper; };
	union { dispatcher_315e70 *empty_entry; deletable_310a70 *owned_13c; };
	settings_values_3101c0 settings_copy;
	long field_150;
	char unknown154[0x160 - 0x154];
	s_steps_3101c0 field_160;
	char unknown184[0x1a8 - 0x184];
	s_pair_3101c0 field_1a8;
	char unknown1b0[0x210 - 0x1b0];
	__m128 field_210;
	__m128 field_220;
	long field_230;
	long field_234;
	long field_238;
	bool field_23c;
	bool field_23d;
	bool field_23e;
	char unknown23f;
	bool field_240;
	char unknown241[3];
	float field_244;
	float field_248;
	long field_24c;
	union { last_object_3101c0 *field_250; referenced_2d88a0 *counted_250; };
	union { long field_254; deletable_310a70 *owned_254; };

	REFERENCED_NEW_WITH_RELEASE(0x2a, s_311120, function_311120)
	c_3101c0(s_3111d0 const &description, long version);
	virtual ~c_3101c0();
	virtual void *v3();
	virtual void v4(dword object);
	void function_310900(c_2dfbf0 *filter, s_30cb70 mode);
	void function_30cb70(s_30cb70 arg_0);
};

#endif
