#ifndef MANIFOLD_PAIR_2EF2F0_H
#define MANIFOLD_PAIR_2EF2F0_H
// Havok (third-party physics library): the object kept for a pair of small
// boxes, holding a manifold of up to eight contacts. Retail's table is
// 0x412c90; slots 1, 2, 4 and 5 are the class's own (0x2ef6e0, 0x2ef4b0,
// 0x2ef3b0 and 0x2ef220), and slots 3, 6 and 7 are the shared ones the pair
// agents' base gives (c_shape_pair_queries). The factory is in
// unknown_2ef2f0.cpp.
#include "pair_agent_2ed170.h"
#include <stddef.h>

struct s_308180_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short field_4;
};

// a manifold of up to eight contacts
class class_308180
{
public:
	char unknown0[0x20];
	s_308180_entry entries[8];
	long field_50;
	int count;
	bool changed;

	class_308180();
};

struct input_2ef2f0
{
	long field_0;
	long field_4;
	float tolerance;
};

class collector_2ef4b0;
class pair_collector_2ef6e0;

class manifold_pair_2ef2f0 : public sized_2ed170
{
public:
	long field_c;
	class_308180 manifold;
	long field_6c;

	__forceinline manifold_pair_2ef2f0(long value) : sized_2ed170(value) {}

	virtual void function_2ef6e0(description_2ed170 const *a, description_2ed170 const *b, input_2ef2f0 const *input, pair_collector_2ef6e0 *collector);
	virtual void function_2ef4b0(description_2ed170 const *a, description_2ed170 const *b, input_2ef2f0 const *input, collector_2ef4b0 *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		function_2fec10(a, b, input, collector, start);
	}
	virtual void function_2ef3b0(description_2ed170 const *a, description_2ed170 const *b, input_2ef2f0 const *input, long arg_3);
	virtual void function_2ef220();
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input) { function_2dae30(a, b, input); }
};

typedef char assert_manifold_pair_2ef2f0_manifold[(offsetof(manifold_pair_2ef2f0, manifold) == 0x10) ? 1 : -1];
typedef char assert_manifold_pair_2ef2f0_entries[(offsetof(manifold_pair_2ef2f0, manifold.entries) == 0x30) ? 1 : -1];
typedef char assert_manifold_pair_2ef2f0_count[(offsetof(manifold_pair_2ef2f0, manifold.count) == 0x64) ? 1 : -1];
typedef char assert_manifold_pair_2ef2f0_size[(sizeof(manifold_pair_2ef2f0) == 0x70) ? 1 : -1];
#endif
