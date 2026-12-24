#ifndef HAVOK_AGENT_QUERIES_H
#define HAVOK_AGENT_QUERIES_H
// Havok (third-party physics library): objects that run a query between two
// sides of a pair (each side a shape, a key, a placement and a parent side)
// through a method, and their methods that run the same query with the two
// sides given the other way round, or with one side replaced by the child
// of the shape that wraps it.
#include <xmmintrin.h>

class c_havok_transform_child_agent;

class c_havok_part_agent;

// a part's key, and the agent that runs queries against that part
struct s_havok_part_agent_entry
{
	long key;
	long field_4;
	c_havok_part_agent *agent;
};

// the agents of the parts of a pair's container side
class c_havok_part_agent_list
{
public:
	char unknown0[0xc];
	s_havok_part_agent_entry *entries;
	long entry_count;
};

// runs a query between two sides through the dispatcher's function for
// their kinds
typedef c_havok_part_agent *(__cdecl *s_havok_pair_agent_factory)(void const *a, void const *b, void const *input, void *collector);
c_havok_part_agent *__cdecl havok_create_pair_agent(void const *a, void const *b, void const *input, void *collector);

// bring the agent list up to date with the parts the sides overlap
class c_havok_tree_overlap_updater
{
public:
	void havok_tree_agent_update_overlaps(void const *a, void const *b, void const *input, s_havok_pair_agent_factory query);
};

class c_havok_tree_swept_updater
{
public:
	void havok_tree_agent_update_swept_overlaps(void const *a, void const *b, void const *input, s_havok_pair_agent_factory query);
};

class c_havok_tree_penetration_query
{
public:
	void havok_tree_agent_penetrations(void const *a, void const *b, void const *input, void *collector);
	void havok_reversed_convex_welder_penetrations(void const *a, void const *b, void const *input, void *collector);
	void havok_welder_agent_penetrations(void const *a, void const *b, void const *input, void *collector);
	void havok_reversed_sphere_welder_penetrations(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_tree_linear_cast : public c_havok_part_agent_list
{
public:
	void havok_tree_agent_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
	void havok_welder_agent_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
	void havok_reversed_convex_welder_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
	void havok_reversed_sphere_welder_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
};

class c_havok_tree_closest_points : public c_havok_part_agent_list
{
public:
	void havok_tree_agent_closest_points(void const *a, void const *b, void const *input, void *collector);
	void havok_reversed_convex_welder_proximity(void const *a, void const *b, void const *input, void *collector);
	void havok_welder_agent_closest_points(void const *a, void const *b, void const *input, void *collector);
	void havok_reversed_sphere_welder_proximity(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_transform_overlap_view
{
public:
	char field_0[0xc];
	c_havok_transform_child_agent *collector;

	void havok_transform_agent_penetrations(void const *a, void const *b, void const *input, void *collector);
	void havok_transform_agent_penetrations_swapped(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_capsule_triangle_overlap
{
public:
	void havok_capsule_triangle_agent_penetrations(void const *a, void const *b, void const *input, void *collector);
};

// holds the terms that solve for a point's weights in a triangle's plane
class c_havok_capsule_capsule_overlap_view
{
public:
	void havok_capsule_capsule_agent_penetrations(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_transform_filter_view
{
public:
	char field_0[0xc];
	c_havok_transform_child_agent *collector;

	void havok_transform_agent_update_filter(void const *a, void const *b, void *collector);
	void havok_transform_agent_update_filter_swapped(void const *a, void const *b, void *collector);
};

// a collector of hits, each a point and a normal, in an array it points to
struct s_havok_swapped_contact
{
	__m128 point;
	__m128 normal;
	char unknown20[0x30 - 0x20];
};

struct s_havok_swapped_contact_array
{
	s_havok_swapped_contact *data;
	int size;
};

struct s_havok_swapped_contact_collector
{
	s_havok_swapped_contact_array *hits;
};

class c_havok_multisphere_contact_owner;

// keeps the ids its owner hands out for each sphere of a shape of several, and
// the terms that solve for a point's weights in a triangle's plane
class c_havok_multisphere_update_view
{
public:
	char unknown0[8];
	c_havok_multisphere_contact_owner *owner;
	float terms[4];
	unsigned short ids[8];

	void havok_multisphere_triangle_agent_update(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_multiray_contact_owner;

struct s_havok_ray_contact_validity
{
	char value;

	s_havok_ray_contact_validity() {}
	s_havok_ray_contact_validity(bool state) : value((char)state) {}
	__forceinline void operator=(bool state)
	{
		value = (char)state;
	}
	__forceinline s_havok_ray_contact_validity operator==(bool state) const
	{
		return s_havok_ray_contact_validity(value == (char)state);
	}
	__forceinline operator bool() const
	{
		return value != 0;
	}
};

// whether a ray of the pair has a contact point, and its id
struct s_havok_multiray_contact_entry
{
	s_havok_ray_contact_validity valid;
	char unknown1;
	unsigned short id;
};

struct s_havok_multiray_contact_array
{
	s_havok_multiray_contact_entry *data;
	long size;
	long capacity;

	__forceinline s_havok_multiray_contact_entry &operator[](int index)
	{
		return data[index];
	}
};

typedef char assert_ray_flag[(sizeof(s_havok_ray_contact_validity) == 1) ? 1 : -1];
typedef char assert_multiray_entry[(sizeof(s_havok_multiray_contact_entry) == 4) ? 1 : -1];
typedef char assert_multiray_array[(sizeof(s_havok_multiray_contact_array) == 0xc) ? 1 : -1];

class c_havok_multiray_update_view
{
public:
	char unknown0[8];
	c_havok_multiray_contact_owner *manager;
	s_havok_multiray_contact_array entries;
	s_havok_multiray_contact_entry inline_entries[4];

	void havok_multiray_convex_agent_update(void const *a, void const *b, void const *input, void *collector);
	void havok_convex_multiray_agent_update(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

class c_havok_sphere_contact_welder
{
public:
	void havok_sphere_welder_update_contacts(void const *a, void const *b, void const *input, void *collector);
	void havok_reversed_sphere_welder_update(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

class c_havok_transform_distance_view
{
public:
	char field_0[0xc];
	c_havok_transform_child_agent *collector;

	void havok_transform_agent_closest_points(void const *a, void const *b, void const *input, void *collector);
	void havok_transform_agent_closest_points_swapped(void const *a, void const *b, void const *input, void *collector);
};



class c_havok_sphere_box_closest_view
{
public:
	void havok_sphere_box_agent_closest(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_capsule_triangle_distance
{
public:
	void havok_capsule_triangle_agent_closest(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_tree_contact_view : public c_havok_part_agent_list
{
public:
	void havok_tree_agent_collect_contacts(void const *a, void const *b, void const *input, void *collector);
};



class c_havok_sphere_box_contact_owner;

class c_havok_sphere_box_update
{
public:
	char unknown0[8];
	c_havok_sphere_box_contact_owner *owner;
	unsigned short id;

	void havok_sphere_box_agent_update(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_capsule_triangle_update
{
public:
	void havok_capsule_triangle_agent_update(void const *a, void const *b, void const *input, void *collector);
};

class c_havok_convex_contact_welder
{
public:
	void havok_convex_welder_update_contacts(void const *a, void const *b, void const *input, void *collector);
	void havok_reversed_convex_welder_update(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

#include "pair_agent_base.h"


#endif
