#ifndef OWNER_317280_H
#define OWNER_317280_H
// Havok (third-party physics library): an object built on two interfaces that
// owns seven arrays (of 4-, 16- and 8-byte elements), keeps usage figures and
// an ordered list of entities. Retail's tables are 0x414fd0 (the first
// interface: the destructor and the five virtuals below, in this order) and
// 0x414fc4 (the second interface, at +0x1c). Its constructor (0x3171a0) is
// in unknown_3171a0.cpp.
#include "holder_30dc80.h"
#include <stddef.h>

class entity_316000;
struct s_30c110;
void __cdecl function_30c110(s_30c110 *object);

// a one-byte boolean with a constructor
struct flag_3171a0
{
	char value;

	flag_3171a0(bool value_) : value((char)value_) {}
};

// usage figures added and taken away (0x315f60, 0x315fb0)
struct s_315f60
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

// storage given back to the allocator
inline void release_317280(void *data, long size)
{
	g_memory_2d88a0->release_block(data, size, 0x12);
}

// an array whose capacity's top bit says it does not own its storage; it
// starts empty
#define OWNED_ARRAY_317280(name, T) \
	struct name \
	{ \
		T *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(0x80000000) {} \
		~name() \
		{ \
			if ((capacity_and_flags & 0x80000000) == 0) \
			{ \
				release_317280(data, (capacity_and_flags & 0x7fffffff) * sizeof(T)); \
			} \
		} \
	};

struct pair_317280
{
	long first;
	long second;
};

struct vector_317280
{
	float terms[4];
};

OWNED_ARRAY_317280(longs_317280, long)
OWNED_ARRAY_317280(vectors_317280, vector_317280)
OWNED_ARRAY_317280(pairs_317280, pair_317280)

// an array of four-byte values whose storage starts as one value inside the
// object
struct inline_longs_317280
{
	long *data;
	long size;
	unsigned long capacity_and_flags;
	long storage[1];

	inline_longs_317280()
	{
		data = storage;
		size = 0;
		capacity_and_flags = 1 | 0x80000000;
	}

	~inline_longs_317280()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			release_317280(data, (capacity_and_flags & 0x7fffffff) * sizeof(long));
		}
	}
};

// the ordered entity list (owned like the arrays above, with 4-byte elements,
// its storage starting as one entity inside the object)
struct entities_317280
{
	entity_316000 **data;
	long size;
	unsigned long capacity_and_flags;
	entity_316000 *storage[1];

	entities_317280()
	{
		data = storage;
		size = 0;
		capacity_and_flags = 1 | 0x80000000;
	}

	~entities_317280()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			release_317280(data, (capacity_and_flags & 0x7fffffff) * sizeof(entity_316000 *));
		}
	}

	int index_of(entity_316000 *entity) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == entity)
			{
				return i;
			}
		}
		return -1;
	}

	void remove_at_ordered(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

// the constructor leaves the allocation word and reference count alone
class first_base_317280 : public referenced_2d88a0
{
public:
	first_base_317280()
		: referenced_2d88a0(preserve_reference()), peak(0), field_c(0), field_10(0), field_14(0), field_18(0)
	{
	}
	virtual ~first_base_317280() {}

	long peak;
	long field_c;
	long field_10;
	long field_14;
	long field_18;
};

// The pair callbacks receive this secondary interface at offset 0x1c.
class __declspec(novtable) second_base_317280 : public pair_handler_30dc80
{
public:
	virtual void slot_1(void const *pair);
	virtual void slot_2(void const *pair);
};

class owner_317280 : public first_base_317280, public second_base_317280
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x2d, s_30c110, function_30c110)

	owner_317280(long value);
	virtual ~owner_317280();
	virtual void function_316060(entity_316000 *entity);
	virtual void add(entity_316000 *entity, const s_315f60 *amount);
	virtual void remove(entity_316000 *entity, const s_315f60 *amount);
	virtual void add_14(long amount);
	virtual void remove_14(long amount);

	long field_20;
	long field_24;
	flag_3171a0 dirty;
	flag_3171a0 flag_29;
	char unknown2a[2];
	flag_3171a0 flag_2c;
	char unknown2d[3];
	flag_3171a0 flag_30;
	char unknown31[3];
	long field_34;
	long field_38;
	inline_longs_317280 longs_3c;
	longs_317280 longs_4c;
	entities_317280 ordered;
	vectors_317280 vectors_68;
	pairs_317280 pairs_74;
	pairs_317280 pairs_80;
	pairs_317280 pairs_8c;
	char unknown98[0x10];
	long field_a8;
	short field_ac;
	char flag_ae;
};

typedef char assert_owner_317280_peak[(offsetof(owner_317280, peak) == 0x8) ? 1 : -1];
typedef char assert_owner_317280_field_18[(offsetof(owner_317280, field_18) == 0x18) ? 1 : -1];
typedef char assert_owner_317280_field_20[(offsetof(owner_317280, field_20) == 0x20) ? 1 : -1];
typedef char assert_owner_317280_dirty[(offsetof(owner_317280, dirty) == 0x28) ? 1 : -1];
typedef char assert_owner_317280_flag_30[(offsetof(owner_317280, flag_30) == 0x30) ? 1 : -1];
typedef char assert_owner_317280_longs_3c[(offsetof(owner_317280, longs_3c) == 0x3c) ? 1 : -1];
typedef char assert_owner_317280_ordered[(offsetof(owner_317280, ordered) == 0x58) ? 1 : -1];
typedef char assert_owner_317280_pairs_8c[(offsetof(owner_317280, pairs_8c) == 0x8c) ? 1 : -1];
typedef char assert_owner_317280_field_a8[(offsetof(owner_317280, field_a8) == 0xa8) ? 1 : -1];
typedef char assert_owner_317280_flag_ae[(offsetof(owner_317280, flag_ae) == 0xae) ? 1 : -1];
typedef char assert_owner_317280_size[(sizeof(owner_317280) == 0xb0) ? 1 : -1];

#endif
