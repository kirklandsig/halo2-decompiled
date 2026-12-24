// @flags /O2 /GL- /GX
// Havok (third-party physics library): makes a new list of child objects for
// a pair of shapes given the other way round.
#include "child_list_2edd00.h"
#include "agent_table_2e5d50.h"
#include "pair_symmetry.h"
#include <stddef.h>

class class_2eda00_object;
class class_2eda00
{
public:
	virtual void slot0(int flags) = 0;
	long field_4;
	long field_8;
	class_2eda00_object **objects;
	int count;
	void function_2eda00();
};

// the list with the two shapes the other way round
class swapped_list_2ee1d0 : public list_2eda30
{
public:
	swapped_list_2ee1d0(typed_2edd00 **other, description_2edd00 const *description, context_2edd00 const *context, long arg_3) :
		list_2eda30(description, other, context, arg_3)
	{
	}

	// Retail 0x412c28. Each query receives the collection in its second argument.
	virtual void get_penetrations(void const *other, description_2eda30 const *description, void const *input, void *collector)
	{
		function_2eded0((long)other, description, (long)input, (long)collector);
	}
	virtual void get_closest_points(void const *other, description_2eda30 const *description, void const *input, void *collector)
	{
		function_2edf30((long)other, description, (long)input, (long)collector);
	}
	virtual void cast_pair(void const *other, description_2eda30 const *description, query_2ee0a0 const *query, void *collector, void *start)
	{
		function_2ee0a0((long)other, description, query, (long)collector, (long)start);
	}
	virtual void process_contacts(void const *other, description_2eda30 const *description, void const *input, hits_2edf90 **hits)
	{
		function_2edf90((long)other, description, (long)input, hits);
	}
	virtual void cleanup()
	{
		((class_2eda00 *)this)->function_2eda00();
	}
	virtual void is_symmetric(bool *result)
	{
		query_31bc80::function_31bc80(result);
	}
	virtual void update_filter(typed_2edbd0 **other, description_2eda30 const *description, context_2edbd0 const *context)
	{
		function_2edff0(other, description, context);
	}
};

typedef char assert_child_list_data_offset[(offsetof(swapped_list_2ee1d0, children) ==
	offsetof(class_2eda00, objects)) ? 1 : -1];
typedef char assert_child_list_count_offset[(offsetof(swapped_list_2ee1d0, children) +
	offsetof(children_2edd00, size) == offsetof(class_2eda00, count)) ? 1 : -1];

// its destructor and deleting destructor: the list's, as it adds nothing
// @retail 0x2ee1c0 destructor swapped_list_2ee1d0
// @retail 0x2ee190 deleting swapped_list_2ee1d0

// @retail 0x2ee1d0
sized_2edd00 *__cdecl function_2ee1d0(typed_2edd00 **other, description_2edd00 const *description, context_2edd00 const *context, long arg_3)
{
	return new swapped_list_2ee1d0(other, description, context, arg_3);
}

struct body_2ebc80;
struct collector_2ebc80;
struct context_2edd00;
struct description_2edd00;
struct input_2ebe40;
struct query_2ec580;
class sized_2edd00;
struct typed_2edd00;
sized_2edd00 *__cdecl function_2ee010(description_2edd00 const *description, typed_2edd00 **other, context_2edd00 const *context, long arg_3);
void __cdecl function_2ec200(body_2ebc80 const *a, body_2ebc80 const *b, input_2ebe40 const *input, collector_2ebc80 *collector);
void __cdecl function_2ebe40(body_2ebc80 const *a, body_2ebc80 const *b, input_2ebe40 const *input, void *collector);
void __cdecl function_2ec020(body_2ebc80 const *a, body_2ebc80 const *b, input_2ebe40 const *input, void *arg_3, void *arg_4);
sized_2edd00 *__cdecl function_2ee1d0(typed_2edd00 **other, description_2edd00 const *description, context_2edd00 const *context, long arg_3);
void __cdecl function_2ec310(body_2ebc80 const *b, body_2ebc80 const *a, input_2ebe40 const *input, collector_2ebc80 *collector);
void __cdecl function_2ec370(body_2ebc80 const *b, body_2ebc80 const *a, input_2ebe40 const *input, void *collector);
void __cdecl function_2ec580(body_2ebc80 const *b, body_2ebc80 const *a, query_2ec580 const *query, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2ee240
void __cdecl function_2ee240(s_1c3a40 *table)
{
	handlers_2e5d50 handlers;
	handlers.handler[0] = (handler_2e5d50)function_2ee010;
	handlers.handler[1] = (handler_2e5d50)function_2ec200;
	handlers.handler[2] = (handler_2e5d50)function_2ebe40;
	handlers.handler[3] = (handler_2e5d50)function_2ec020;
	table->function_2e5d50(&handlers, 10, -1);
	handlers.handler[0] = (handler_2e5d50)function_2ee1d0;
	handlers.handler[1] = (handler_2e5d50)function_2ec310;
	handlers.handler[2] = (handler_2e5d50)function_2ec370;
	handlers.handler[3] = (handler_2e5d50)function_2ec580;
	table->function_2e5d50(&handlers, -1, 10);
}
