// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair
// of shapes.
#include "pair_agent_2ed170.h"

// @retail 0x2ed170
pair_agent_2ed170 *__cdecl function_2ed170(description_2ed170 const *description, typed_2ed170 **other, dispatcher_2ed170 **dispatcher, long arg_3)
{
	return new pair_agent_2ed170(description, other, dispatcher, arg_3);
}

#include "buffered_writer_2d9e40.h"

struct description_2ecc80;
class class_2ecf20
{
public:
	void function_2ecf20(void const *a, void const *b, void const *input, void *out);
};
class class_2ece10
{
public:
	void function_2ece10(void const *a, void const *b, void const *input, void *out);
};
class class_2ecc80
{
public:
	void function_2ecd00(description_2ecc80 const *a, long b, long input, long collector, long start);
	void function_2ecc80(description_2ecc80 const *a, long b, long input, long hits);
};
class class_2ecc60
{
public:
	void function_2ecc60();
};
class class_2ed030
{
public:
	void function_2ed030(void const *a, void const *b, void *out);
};

void pair_agent_2ed170::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((class_2ecf20 *)this)->function_2ecf20(a, b, input, collector);
}


void pair_agent_2ed170::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	((class_2ece10 *)this)->function_2ece10(a, b, input, collector);
}


void pair_agent_2ed170::cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
{
	((class_2ecc80 *)this)->function_2ecd00((description_2ecc80 const *)a, (long)b, (long)input, (long)collector, (long)start);
}


void pair_agent_2ed170::process_contacts(void const *a, void const *b, void const *input, void *hits)
{
	((class_2ecc80 *)this)->function_2ecc80((description_2ecc80 const *)a, (long)b, (long)input, (long)hits);
}


void pair_agent_2ed170::cleanup()
{
	((class_2ecc60 *)this)->function_2ecc60();
}


void pair_agent_2ed170::is_symmetric(bool *result)
{
	((stream_writer_2d9e40 *)this)->stream_writer_2d9e40::query(result);
}


void pair_agent_2ed170::update_filter(void const *a, void const *b, void *input)
{
	((class_2ed030 *)this)->function_2ed030(a, b, input);
}
