// @flags /O2 /GL-
// A query volume tests its shape against the bodies overlapping its bounds, starting with
// the last body in the list. The two shape kinds select the handler for each pair.
#include "havok_transform_query_volume.h"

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
	s_havok_volume_query_input const *input, long collector);

struct s_havok_volume_query_dispatcher
{
	char unknown0[0x118c];
	s_havok_volume_query_callback penetration_handlers[32][32];
	s_havok_volume_query_callback closest_point_handlers[32][32];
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

	void havok_volume_query_closest_points(long collector);
	void havok_volume_query_penetrations(long collector);
};

// Handlers in the second table send the closest points for each pair to the same collector.
// @retail 0x30b940
void c_havok_volume_pair_query::havok_volume_query_closest_points(long collector)
{
	s_havok_volume_query_input *input = world->input;
	s_havok_volume_query_dispatcher *dispatcher = input->dispatcher;
	for (int i = item_count - 1; i >= 0; i--)
	{
		s_havok_volume_query_body *const &entry = items[i];
		long other_kind = entry->object->kind();
		dispatcher->closest_point_handlers[kind][other_kind](&item, entry, input, collector);
	}
}

// Handlers in the first table report penetrating body pairs to the collector.
// @retail 0x30b9b0
void c_havok_volume_pair_query::havok_volume_query_penetrations(long collector)
{
	s_havok_volume_query_input *input = world->input;
	s_havok_volume_query_dispatcher *dispatcher = input->dispatcher;
	for (int i = item_count - 1; i >= 0; i--)
	{
		s_havok_volume_query_body *const &entry = items[i];
		long other_kind = entry->object->kind();
		dispatcher->penetration_handlers[kind][other_kind](&item, entry, input, collector);
	}
}

void c_contact_query_transform_volume::query_closest_points(long collector)
{
	((c_havok_volume_pair_query *)this)->havok_volume_query_closest_points(collector);
}

void c_contact_query_transform_volume::query_penetrations(long collector)
{
	((c_havok_volume_pair_query *)this)->havok_volume_query_penetrations(collector);
}
