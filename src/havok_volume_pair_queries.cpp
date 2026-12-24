// @flags /O2 /GL-
#include "havok_transform_query_volume.h"
// Havok (third-party physics library): passing an object paired with each
// entry of its list, from the last, to the dispatcher's second or first
// handler for the two kinds.

class c_havok_volume_query_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long kind() const { return 0; }
};

struct s_havok_volume_query_body
{
	c_havok_volume_query_shape *object;
};

struct s_havok_volume_query_input;

typedef void (__cdecl *s_havok_volume_query_callback)(s_havok_volume_query_body const *first, s_havok_volume_query_body const *second,
	s_havok_volume_query_input const *input, long arg_3);

struct s_havok_volume_query_dispatcher
{
	char unknown0[0x118c];
	s_havok_volume_query_callback first[32][32];
	s_havok_volume_query_callback second[32][32];
};

struct s_havok_volume_query_input
{
	s_havok_volume_query_dispatcher *dispatcher;
};

struct s_havok_volume_query_world
{
	char unknown0[0xcc];
	s_havok_volume_query_input *input;
};

class c_havok_volume_pair_query
{
public:
	char unknown0[8];
	s_havok_volume_query_world *world;
	s_havok_volume_query_body item;
	char unknown10[0x44];
	long kind;
	char unknown58[0x68];
	s_havok_volume_query_body **items;
	int item_count;

	void havok_volume_query_closest_points(long arg_3);
	void havok_volume_query_penetrations(long arg_3);
};

// Queries the closest points between the volume shape and each body overlapping its bounds.
// @retail 0x30b940
void c_havok_volume_pair_query::havok_volume_query_closest_points(long arg_3)
{
	s_havok_volume_query_input *input = world->input;
	s_havok_volume_query_dispatcher *dispatcher = input->dispatcher;
	for (int i = item_count - 1; i >= 0; i--)
	{
		s_havok_volume_query_body *const &entry = items[i];
		long other = entry->object->kind();
		dispatcher->second[kind][other](&item, entry, input, arg_3);
	}
}

// Tests the volume shape for penetration against each body overlapping its bounds.
// @retail 0x30b9b0
void c_havok_volume_pair_query::havok_volume_query_penetrations(long arg_3)
{
	s_havok_volume_query_input *input = world->input;
	s_havok_volume_query_dispatcher *dispatcher = input->dispatcher;
	for (int i = item_count - 1; i >= 0; i--)
	{
		s_havok_volume_query_body *const &entry = items[i];
		long other = entry->object->kind();
		dispatcher->first[kind][other](&item, entry, input, arg_3);
	}
}

void c_contact_query_transform_volume::query_second(long collector)
{
	((c_havok_volume_pair_query *)this)->havok_volume_query_closest_points(collector);
}

void c_contact_query_transform_volume::query_first(long collector)
{
	((c_havok_volume_pair_query *)this)->havok_volume_query_penetrations(collector);
}
