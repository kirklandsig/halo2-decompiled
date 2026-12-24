// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair
// of shapes.
#include "havok_transform_agent.h"

// Creates the agent for a transform shape against another shape.
// @retail 0x2ed170
c_havok_transform_agent *__cdecl havok_transform_agent_create(s_havok_transform_agent_side const *description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_transform_agent(description, other, dispatcher, arg_3);
}

#include "havok_buffered_writer.h"

struct s_havok_transform_query_side;
class c_havok_transform_overlap_view
{
public:
	void havok_transform_agent_penetrations(void const *a, void const *b, void const *input, void *out);
};
class c_havok_transform_distance_view
{
public:
	void havok_transform_agent_closest_points(void const *a, void const *b, void const *input, void *out);
};
class c_havok_transform_agent_view
{
public:
	void havok_transform_agent_linear_cast(s_havok_transform_query_side const *a, long b, long input, long collector, long start);
	void havok_transform_agent_collect_contacts(s_havok_transform_query_side const *a, long b, long input, long hits);
};
class c_havok_single_child_owner
{
public:
	void havok_transform_agent_cleanup();
};
class c_havok_transform_filter_view
{
public:
	void havok_transform_agent_update_filter(void const *a, void const *b, void *out);
};

void c_havok_transform_agent::get_penetrations(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_transform_overlap_view *)this)->havok_transform_agent_penetrations(a, b, input, collector);
}


void c_havok_transform_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	((c_havok_transform_distance_view *)this)->havok_transform_agent_closest_points(a, b, input, collector);
}


void c_havok_transform_agent::cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
{
	((c_havok_transform_agent_view *)this)->havok_transform_agent_linear_cast((s_havok_transform_query_side const *)a, (long)b, (long)input, (long)collector, (long)start);
}


void c_havok_transform_agent::process_contacts(void const *a, void const *b, void const *input, void *hits)
{
	((c_havok_transform_agent_view *)this)->havok_transform_agent_collect_contacts((s_havok_transform_query_side const *)a, (long)b, (long)input, (long)hits);
}


void c_havok_transform_agent::cleanup()
{
	((c_havok_single_child_owner *)this)->havok_transform_agent_cleanup();
}


void c_havok_transform_agent::is_symmetric(bool *result)
{
	((c_havok_stream_writer *)this)->c_havok_stream_writer::query(result);
}


void c_havok_transform_agent::update_filter(void const *a, void const *b, void *input)
{
	((c_havok_transform_filter_view *)this)->havok_transform_agent_update_filter(a, b, input);
}
