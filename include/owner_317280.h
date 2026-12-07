#ifndef OWNER_317280_H
#define OWNER_317280_H
// Havok (third-party physics library): an object built on two interfaces that
// owns seven arrays (of 4-, 16- and 8-byte elements), keeps usage figures and
// an ordered list of entities. Retail's tables are 0x414fd0 (the first
// interface: the destructor and the five virtuals below, in this order) and
// 0x414fc4 (the second interface, at +0x1c).
#include "reference_counted_2d88a0.h"
#include <stddef.h>

class entity_316000;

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

// an array whose capacity's top bit says it does not own its storage
#define OWNED_ARRAY_317280(name, T) \
	struct name \
	{ \
		T *data; \
		long size; \
		unsigned long capacity_and_flags; \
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

// the ordered entity list (owned like the arrays above, with 4-byte elements)
struct entities_317280
{
	entity_316000 **data;
	long size;
	unsigned long capacity_and_flags;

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

class first_base_317280 : public referenced_2d88a0
{
public:
	virtual ~first_base_317280() {}

	long peak;
	long field_c;
	long field_10;
	long field_14;
	long field_18;
};

class second_base_317280
{
public:
	virtual ~second_base_317280() {}

	char unknown20[8];
	bool dirty;
	char unknown29[0x13];
};

class owner_317280 : public first_base_317280, public second_base_317280
{
public:
	REFERENCED_NEW_2D88A0(0x2d)

	virtual ~owner_317280();
	virtual void function_316060(entity_316000 *entity);
	virtual void add(long unused, const s_315f60 *amount);
	virtual void remove(long unused, const s_315f60 *amount);
	virtual void add_14(long amount);
	virtual void remove_14(long amount);

	longs_317280 longs_3c;
	long field_48;
	longs_317280 longs_4c;
	entities_317280 ordered;
	long field_64;
	vectors_317280 vectors_68;
	pairs_317280 pairs_74;
	pairs_317280 pairs_80;
	pairs_317280 pairs_8c;
};

typedef char assert_owner_317280_peak[(offsetof(owner_317280, peak) == 0x8) ? 1 : -1];
typedef char assert_owner_317280_field_18[(offsetof(owner_317280, field_18) == 0x18) ? 1 : -1];
typedef char assert_owner_317280_dirty[(offsetof(owner_317280, dirty) == 0x28) ? 1 : -1];
typedef char assert_owner_317280_longs_3c[(offsetof(owner_317280, longs_3c) == 0x3c) ? 1 : -1];
typedef char assert_owner_317280_ordered[(offsetof(owner_317280, ordered) == 0x58) ? 1 : -1];
typedef char assert_owner_317280_pairs_8c[(offsetof(owner_317280, pairs_8c) == 0x8c) ? 1 : -1];
typedef char assert_owner_317280_size[(sizeof(owner_317280) == 0x98) ? 1 : -1];

#endif
