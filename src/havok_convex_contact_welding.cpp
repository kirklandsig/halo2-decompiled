// @flags /O2 /GL- /GX
// Havok (third-party physics library): a query against a container's parts
// that welds their contacts: each part's convex contact is gathered, the
// contacts are taken closest first, and a contact's surface hides the
// contacts behind it; each part's kept points are then brought up to date.
#include "stack_array_storage.h"
#include "welded_contact_entries.h"
#include "havok_agent_queries.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_referenced_objects.h"
#include "havok_timer_marks.h"
#include <xmmintrin.h>

// a mark in the timing stream, when there is room for it
__forceinline void havok_welder_mark_time(char const *label)
{
	s_havok_timer_mark *mark = (s_havok_timer_mark *)g_havok_timing_buffer_cursor;
	bool const room = (char *)mark < g_havok_timing_buffer_limit;
	if (room)
	{
		mark->label = label;
		unsigned long time;
		__asm
		{
			rdtsc
			mov time, eax
		}
		mark->time = time;
		g_havok_timing_buffer_cursor = (char *)(mark + 1);
	}
}

// three axes and a position
struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// where a body sits: two vectors, then its transform
struct s_havok_weld_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

// a vector, copied a lane group at a time (its assignment returns nothing),
// with its lanes as floats; it can be a direction turned back by a
// transform's axes (src/havok_transform_points.cpp)
struct s_havok_turned_direction
{
	__m128 value;

	s_havok_turned_direction() {}
	s_havok_turned_direction(s_havok_turned_direction const &other) : value(other.value) {}
	void operator=(s_havok_turned_direction const &other)
	{
		value = other.value;
	}
	float &operator()(int index)
	{
		return value.m128_f32[index];
	}
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

// a shape: its kind, and for a container, its parts; a shape that wraps
// another holds it in its fourth word
class c_havok_weld_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long kind() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	// a container's part, built in the buffer given when it must be
	virtual c_havok_weld_shape const *part(long key, char *buffer) const { return 0; }

	char unknown4[8];
	c_havok_weld_shape const *child;
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_weld_body
{
	c_havok_weld_shape const *shape;
	long key;
	s_havok_weld_placement const *placement;
	s_havok_weld_body const *parent;

	s_havok_weld_body() {}
	void set_shape(c_havok_weld_shape const *shape_, long key_)
	{
		shape = shape_;
		key = key_;
	}
};

// whether a dispatcher's table has a convex handler for a pair of kinds
// (src/havok_swept_pair_queries.cpp)
struct s_havok_pair_test_result
{
	char value;

	s_havok_pair_test_result(bool value_) : value((char)value_) {}
};

struct s_havok_pair_create_table;
typedef s_havok_pair_test_result (__cdecl *t_havok_pair_test_callback)(s_havok_pair_create_table const *dispatcher, long first, long second);
extern t_havok_pair_test_callback g_havok_convex_pair_test_callback;

struct s_havok_weld_limits;

struct s_havok_weld_input
{
	s_havok_pair_create_table const *dispatcher;
	long field_4;
	float tolerance;
	s_havok_weld_limits const *limits;
};

// a part's contact as its agent finds it
struct s_havok_convex_part_contact
{
	s_havok_turned_direction field_0;
	s_havok_turned_direction field_10;
	float distance;
	float field_24;
	s_havok_turned_direction local_point;
	s_havok_turned_direction world_normal;
};

// a ray: a point and a direction (src/havok_weld_contact_culling.cpp)
struct s_havok_welding_surface_ray
{
	__m128 start;
	__m128 direction;
};

struct s_havok_weld_surface
{
	s_havok_turned_direction point;
	s_havok_turned_direction direction;
};

class c_havok_weld_part_agent;

// a part's contact as the welding keeps it: the contact, its surface in the
// container's frame, the part's agent, shape and key, whether it is a
// surface that hides others, and whether it was found
struct s_havok_weld_candidate
{
	s_havok_convex_part_contact contact;
	s_havok_weld_surface surface;
	c_havok_weld_part_agent *agent;
	c_havok_weld_shape const *shape;
	long key;
	char state;
	char found;
};

struct s_havok_weld_range
{
	s_havok_weld_candidate *data;
};

class c_havok_contact_welding_test
{
public:
	int havok_weld_cull_hidden_contacts(s_havok_welding_surface_ray const *ray, s_havok_weld_range *entries, int first, int end, s_havok_weld_limits const *limits);
};

typedef char assert_welded_contact_entry[sizeof(s_havok_weld_candidate) == 0x80 ? 1 : -1];


// a kept point of a pair: its points in the two bodies' frames and the normal
// (src/havok_contact_manifold_refresh.cpp)
struct s_havok_retained_contact
{
	__m128 first;
	__m128 second;
	__m128 normal;
};

// whether a part's agent found a contact: the flag in the first of the
// answer's four bytes (the caller keeps a four-byte cell for it)
struct s_havok_contact_found_flag
{
	char value;
	char unknown1[3];

	s_havok_contact_found_flag(bool value_) : value((char)value_) {}
};

// the agent kept for a part: its kind, and the points it keeps
class c_havok_weld_part_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4(void const *a, void const *b, void const *input, void *collector) {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual s_havok_contact_found_flag slot_8(void const *a, void const *b, void const *input, s_havok_convex_part_contact *contact) { return false; }

	char unknown4[0x11];
	char kind;
	char unknown16[2];
	int count;
	char unknown1c[0x14];
	// up to four kept points, the first at 0x30
	char points[4 * sizeof(s_havok_retained_contact)];
};

struct s_havok_weld_agent_entry
{
	long key;
	long field_4;
	c_havok_weld_part_agent *agent;
};

class c_havok_manifold_contact_owner;

// the agents of the parts: an array, and its size
struct s_havok_weld_agent_array
{
	s_havok_weld_agent_entry *data;
	long size;
	long capacity_and_flags;

	long count() const { return size; }
};

class c_havok_weld_agent_set
{
public:
	char unknown0[8];
	c_havok_manifold_contact_owner *owner;
	s_havok_weld_agent_array entries;
};

// the agent that stands for none (src/havok_empty_agent_singleton.cpp)
struct s_havok_empty_agent_storage;
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

struct s_havok_contact_candidate;
struct s_havok_contact_manifold_point;
struct s_havok_manifold_body;
struct s_havok_manifold_refresh_input;
struct s_havok_manifold_contact;
struct s_havok_world_contact_list;
class c_havok_contact_id_owner;

void __cdecl havok_contact_manifold_insert(void const *a, void const *b, void const *input, s_havok_contact_candidate const *candidate, c_havok_manifold_contact_owner *owner, s_havok_contact_manifold_point *points, int *count);
void __cdecl havok_contact_manifold_refresh(s_havok_manifold_body const *a, s_havok_manifold_body const *b, s_havok_manifold_refresh_input const *input, float minimum,
	s_havok_manifold_contact *contacts, int *count, s_havok_world_contact_list **out_list, c_havok_contact_id_owner *ids);

inline void havok_weld_swap_candidates(s_havok_weld_candidate &first, s_havok_weld_candidate &second)
{
	s_havok_weld_candidate const held = first;
	first = second;
	second = held;
}

// Collects contacts from convex parts, removes hidden contacts and updates each part manifold.
// @retail 0x2fa2f0
void c_havok_convex_contact_welder::havok_convex_welder_update_contacts(void const *a_, void const *b_, void const *input_, void *collector)
{
	havok_welder_mark_time("TtConvexWelder");
	s_havok_weld_body const *a = (s_havok_weld_body const *)a_;
	s_havok_weld_body const *b = (s_havok_weld_body const *)b_;
	s_havok_weld_input const *input = (s_havok_weld_input const *)input_;
	c_havok_weld_agent_set *agents = (c_havok_weld_agent_set *)this;
	s_havok_child_query_body container_side((s_havok_child_query_body const *)b, b->placement, (s_havok_child_shape_wrapper const *)b->shape);
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(a, &container_side, input, havok_create_pair_agent);
	s_havok_inline_weld_array welded;
	s_havok_part_buffer_stack buffers(agents->entries.count());
	buffers.size = agents->entries.count();

	// each part's contact through its agent, or the part passed on
	{
	s_havok_weld_body part;
	part.parent = b;
	part.placement = b->placement;
	c_havok_weld_shape const *container = (c_havok_weld_shape const *)container_side.shape;
	for (long i = 0; i < agents->entries.count(); i++)
	{
		s_havok_weld_agent_entry const *entry = &agents->entries.data[i];
		if ((s_havok_empty_agent_storage *)entry->agent == havok_get_empty_pair_agent())
		{
			continue;
		}
		c_havok_weld_shape const *shape = container->child->part(entry->key, buffers.data[i].bytes);
		part.set_shape(shape, entry->key);
		if (g_havok_convex_pair_test_callback(input->dispatcher, a->shape->kind(), shape->kind()).value)
		{
			c_havok_weld_part_agent *agent = entry->agent;
			s_havok_convex_part_contact contact;
			s_havok_contact_found_flag const found = agent->slot_8(a, &part, input, &contact);
			welded.havok_weld_entry_append();
			welded.data[welded.size - 1].agent = agent;
			long const key = entry->key;
			welded.data[welded.size - 1].shape = shape;
			welded.data[welded.size - 1].key = key;
			welded.data[welded.size - 1].found = found.value;
			if (found.value)
			{
				welded.data[welded.size - 1].contact = contact;
				s_havok_turned_direction direction;
				direction.inverse_rotate(&part.placement->transform, &contact.world_normal.value);
				s_havok_weld_surface *surface = &welded.data[welded.size - 1].surface;
				float const separation = contact.distance;
				surface->point = contact.local_point;
				surface->direction = direction;
				surface->point(3) = separation;
				char const kind = agent->kind;
				welded.data[welded.size - 1].state = kind == 1 || kind == 2;
			}
		}
		else
		{
			entry->agent->slot_4(a, &part, input, collector);
		}
	}
	}

	// closest first; the contacts behind a closer one's surface are dropped
	// to the end
	long count = welded.size;
	for (long i = 0; i < count; i++)
	{
		s_havok_weld_candidate *first = &welded.data[i];
		float closest_distance = first->contact.distance;
		long closest = i;
		for (long j = i; j < count; j++)
		{
			if (welded.data[j].contact.distance < closest_distance)
			{
				closest_distance = welded.data[j].contact.distance;
				closest = j;
			}
		}
		havok_weld_swap_candidates(welded.data[closest], *first);
		s_havok_weld_surface const *surface = &welded.data[i].surface;
		if (welded.data[i].found)
		{
			count = ((c_havok_contact_welding_test *)this)->havok_weld_cull_hidden_contacts((s_havok_welding_surface_ray const *)surface,
				(s_havok_weld_range *)&welded, i + 1, count, input->limits);
		}
	}

	// and those behind each part's kept points
	long const total = welded.size;
	for (long k = 0; k < total; k++)
	{
		c_havok_weld_part_agent *agent = welded.data[k].agent;
		s_havok_retained_contact const *point = (s_havok_retained_contact const *)agent->points;
		for (int remaining = agent->count; remaining > 0; remaining--)
		{
			float const distance = point->normal.m128_f32[3];
			s_havok_welding_surface_ray ray;
			ray.start = point->second;
			ray.start.m128_f32[3] = distance;
			s_havok_turned_direction direction;
			direction.inverse_rotate(&b->placement->transform, &point->normal);
			ray.direction = direction.value;
			count = ((c_havok_contact_welding_test *)this)->havok_weld_cull_hidden_contacts(&ray, (s_havok_weld_range *)&welded, 0, count, input->limits);
			point++;
		}
	}

	// the contacts kept added to each part's points, and its points brought
	// up to date
	for (long k = 0; k < total; k++)
	{
		s_havok_weld_body part;
		part.parent = b;
		part.placement = b->placement;
		s_havok_weld_candidate const *entry = &welded.data[k];
		part.set_shape(entry->shape, entry->key);
		c_havok_weld_part_agent *agent = entry->agent;
		if (k < count && entry->found)
		{
			havok_contact_manifold_insert(a, &part, input, (s_havok_contact_candidate const *)entry, agents->owner,
				(s_havok_contact_manifold_point *)agent->points, &agent->count);
		}
		float const minimum = welded.data[k].contact.distance - 0.001f;
		havok_contact_manifold_refresh((s_havok_manifold_body const *)a, (s_havok_manifold_body const *)&part, (s_havok_manifold_refresh_input const *)input,
			minimum, (s_havok_manifold_contact *)agent->points, &agent->count,
			(s_havok_world_contact_list **)collector, (c_havok_contact_id_owner *)agents->owner);
	}
	havok_welder_mark_time("Et");
}
