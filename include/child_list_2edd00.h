#ifndef CHILD_LIST_2EDD00_H
#define CHILD_LIST_2EDD00_H
// Havok (third-party physics library): a list of child objects for a shape
// holding children (constructor 0x2edd00) and the types it reads.
#include "pair_agent_allocation.h"
#include "growable_array_2d91d0.h"
#include "sized_reference_a9ef0.h"

struct key_entry_2edd00
{
	long key;
	long value;
};

class shape_2edd00
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual long child_count() const { return 0; }

	long field_4;
	long field_8;
	key_entry_2edd00 *entries;
};

struct description_2edd00
{
	shape_2edd00 const *shape;
	long field_4;
	long field_8;
};

struct child_description_2edd00
{
	long key;
	long index;
	long field_8;
	description_2edd00 const *parent;
};

struct typed_2edd00
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

class child_2edd00;
struct context_2edd00;

typedef child_2edd00 *(__cdecl *handler_2edd00)(child_description_2edd00 const *child, typed_2edd00 **other, context_2edd00 const *context, long arg_3);

struct dispatcher_2edd00
{
	char unknown0[0x18c];
	handler_2edd00 handlers[1][32];
};

struct bool_result_2edd00
{
	bool value;
};

class filter_2edd00
{
public:
	virtual bool_result_2edd00 accept(context_2edd00 const *context, typed_2edd00 **other, description_2edd00 const *parent, shape_2edd00 const *shape, long index) = 0;
};

struct context_2edd00
{
	dispatcher_2edd00 *dispatcher;
	filter_2edd00 *filter;
};

// an array that starts out in the room for four children held inside it
struct children_2edd00
{
	ELEMENTS_2D91D0_MEMBERS(child_2edd00 *)
	child_2edd00 *embedded[4];

	children_2edd00()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}
	~children_2edd00()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_memory_2d88a0->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(child_2edd00 *), 0x12);
		}
	}
};

// sized by its allocator, but with no reference count of its own
class sized_2edd00 : public c_sized_reference_a9ef0
{
public:
	PAIR_AGENT_ALLOCATION()

	long field_8;

	sized_2edd00(long field_8_) : c_sized_reference_a9ef0(referenced_2d88a0::preserve_reference()), field_8(field_8_) {}
};

struct description_2eda30;
struct hits_2edf90;
struct query_2ee0a0;
struct collector_2edb60;
struct query_2ee0a0;
struct typed_2edbd0;
struct context_2edbd0;

class list_2eda30 : public sized_2edd00
{
public:
	children_2edd00 children;

	virtual void get_penetrations(void const *a, description_2eda30 const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, description_2eda30 const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, description_2eda30 const *b, query_2ee0a0 const *query, void *collector, void *start);
	virtual void process_contacts(void const *a, description_2eda30 const *b, void const *input, hits_2edf90 **hits);
	virtual void cleanup();
	virtual void is_symmetric(bool *result);
	virtual void update_filter(typed_2edbd0 **a, description_2eda30 const *b, context_2edbd0 const *context);

	void function_2edb60(description_2eda30 const *a, long b, long input, collector_2edb60 *collector);
	void function_2eda90(description_2eda30 const *a, long b, long input, long collector);
	void function_2edaf0(description_2eda30 const *a, long b, long input, long collector, long start);
	void function_2eda30(description_2eda30 const *a, long b, long input, long hits);
	void function_2edbd0(description_2eda30 const *a, typed_2edbd0 **b, context_2edbd0 const *context);


	list_2eda30(description_2edd00 const *description, typed_2edd00 **other, context_2edd00 const *context, long arg_3);

	// The existing query methods for a collection supplied as the second body.
	void function_2eded0(long other, description_2eda30 const *description, long input, long collector);
	void function_2edf30(long other, description_2eda30 const *description, long input, long collector);
	void function_2ee0a0(long other, description_2eda30 const *description, query_2ee0a0 const *query, long collector, long start);
	void function_2edf90(long other, description_2eda30 const *description, long input, hits_2edf90 **hits);
	void function_2edff0(typed_2edbd0 **other, description_2eda30 const *description, context_2edbd0 const *context);
};

#endif
