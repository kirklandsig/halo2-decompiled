// @flags /O2 /GL- /GX
// Contact welding combines the contacts from a container's convex parts. A closer surface can hide
// a contact on another part, and points already in the manifolds can hide new contacts too.
#include "stack_array_storage.h"
#include "welded_contact_entries.h"
#include "havok_agent_queries.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_referenced_objects.h"
#include "havok_timer_marks.h"
#include <xmmintrin.h>
#include "havok_empty_agent_singleton.h"
#include "havok_contact_manifold_insertion.h"
#include "havok_contact_manifold_refresh.h"
#include "layout_checks.h"

#define k_havok_contact_manifold_capacity 4
#define k_havok_manifold_refresh_margin 0.001f

enum e_havok_feature_kind
{
	_havok_feature_kind_vertex = 1,
	_havok_feature_kind_edge = 2
};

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

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_weld_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

// Inverse rotation expresses the world normal in the container's frame.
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

// A wrapper stores its child in the fourth word.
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
	// The container can build a temporary part in the supplied buffer.
	virtual c_havok_weld_shape const *part(long key, char *buffer) const { return 0; }

	char unknown4[8];
	c_havok_weld_shape const *child;
};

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

// The dispatcher reports whether the two shape kinds have a convex pair handler.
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

// The prefix matches s_havok_contact_candidate for manifold insertion. field_10 is
// the point on the first body, field_24 its blend weight and local_point the point on the part.
struct s_havok_convex_part_contact
{
	s_havok_turned_direction field_0;
	s_havok_turned_direction field_10;
	float distance;
	float field_24;
	s_havok_turned_direction local_point;
	s_havok_turned_direction world_normal;
};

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

// The surface uses the container's frame. Only vertex or edge contacts on the child part
// (one or two feature vertices) are marked weldable and can be removed by the visibility test.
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

CHECK_SIZE(s_havok_weld_candidate, 0x80);

// Each manifold point stores a position in each body's frame and a world normal with the distance.
struct s_havok_retained_contact
{
	__m128 first;
	__m128 second;
	__m128 normal;
};

// The caller reads the first byte of the four-byte result to tell whether the agent found a contact.
struct s_havok_contact_found_flag
{
	char value;
	char unknown1[3];

	s_havok_contact_found_flag(bool value_) : value((char)value_) {}
};

class c_havok_weld_part_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4(void const *first_body, void const *second_body, void const *input, void *collector) {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual s_havok_contact_found_flag slot_8(void const *first_body, void const *second_body, void const *input, s_havok_convex_part_contact *contact) { return false; }

	char unknown4[0x11];
	char kind;
	char unknown16[2];
	int count;
	char unknown1c[0x14];
	// The manifold holds up to four points starting at byte offset 0x30.
	char points[k_havok_contact_manifold_capacity * sizeof(s_havok_retained_contact)];
};

struct s_havok_weld_agent_entry
{
	long key;
	long field_4;
	c_havok_weld_part_agent *agent;
};

class c_havok_manifold_contact_owner;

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

// The shared empty agent marks parts to skip.
struct s_havok_empty_agent_storage;

struct s_havok_contact_candidate;
struct s_havok_contact_manifold_point;
struct s_havok_manifold_body;
struct s_havok_manifold_refresh_input;
struct s_havok_manifold_contact;
struct s_havok_world_contact_list;
class c_havok_contact_id_owner;

inline void havok_weld_swap_candidates(s_havok_weld_candidate &first, s_havok_weld_candidate &second)
{
	s_havok_weld_candidate const held = first;
	first = second;
	second = held;
}

// Keep an entry even if the convex query misses, since the part may still have old contacts to refresh.
// @retail 0x2fa2f0
void c_havok_convex_contact_welder::havok_convex_welder_update_contacts(void const *first_body_, void const *container_body_, void const *input_, void *collector)
{
	havok_welder_mark_time("TtConvexWelder");
	s_havok_weld_body const *first_body = (s_havok_weld_body const *)first_body_;
	s_havok_weld_body const *container_body = (s_havok_weld_body const *)container_body_;
	s_havok_weld_input const *input = (s_havok_weld_input const *)input_;
	c_havok_weld_agent_set *agents = (c_havok_weld_agent_set *)this;

	// Update the set of container child parts overlapping the first body.
	s_havok_child_query_body container_side((s_havok_child_query_body const *)container_body,
		container_body->placement, (s_havok_child_shape_wrapper const *)container_body->shape);
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(
		first_body, &container_side, input, havok_create_pair_agent);
	s_havok_inline_weld_array welded;
	s_havok_part_buffer_stack buffers(agents->entries.count());
	buffers.size = agents->entries.count();

	// Convex and swept agents supply candidates through slot_8. Other agents send
	// their contacts directly to the collector through slot_4.
	{
		s_havok_weld_body part;
		part.parent = container_body;
		part.placement = container_body->placement;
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
			if (g_havok_convex_pair_test_callback(input->dispatcher, first_body->shape->kind(), shape->kind()).value)
			{
				c_havok_weld_part_agent *agent = entry->agent;
				s_havok_convex_part_contact contact;
				s_havok_contact_found_flag const found = agent->slot_8(first_body, &part, input, &contact);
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
					char const part_feature_kind = agent->kind;
					welded.data[welded.size - 1].state =
						part_feature_kind == _havok_feature_kind_vertex || part_feature_kind == _havok_feature_kind_edge;
				}
			}
			else
			{
				entry->agent->slot_4(first_body, &part, input, collector);
			}
		}
	}

	// Sort even the misses by distance. Only GAME_BUILD initializes a miss's distance to zero.
	// Only a hit can hide later contacts here. Culling swaps hidden entries out of the active range.
	long active_count = welded.size;
	for (long i = 0; i < active_count; i++)
	{
		s_havok_weld_candidate *first = &welded.data[i];
		float closest_distance = first->contact.distance;
		long closest = i;
		for (long j = i; j < active_count; j++)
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
			active_count = ((c_havok_contact_welding_test *)this)->havok_weld_cull_hidden_contacts((s_havok_welding_surface_ray const *)surface,
				(s_havok_weld_range *)&welded, i + 1, active_count, input->limits);
		}
	}

	// Test the remaining candidates against the retained points of every part, including culled entries.
	long const part_count = welded.size;
	for (long k = 0; k < part_count; k++)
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
			direction.inverse_rotate(&container_body->placement->transform, &point->normal);
			ray.direction = direction.value;
			active_count = ((c_havok_contact_welding_test *)this)->havok_weld_cull_hidden_contacts(
				&ray, (s_havok_weld_range *)&welded, 0, active_count, input->limits);
			point++;
		}
	}

	// Only visible contacts enter the manifolds, but every manifold gets refreshed.
	for (long k = 0; k < part_count; k++)
	{
		s_havok_weld_body part;
		part.parent = container_body;
		part.placement = container_body->placement;
		s_havok_weld_candidate const *entry = &welded.data[k];
		part.set_shape(entry->shape, entry->key);
		c_havok_weld_part_agent *agent = entry->agent;
		if (k < active_count && entry->found)
		{
			havok_contact_manifold_insert(first_body, &part, input, (s_havok_contact_candidate const *)entry, agents->owner,
				(s_havok_contact_manifold_point *)agent->points, &agent->count);
		}

		// The entry's distance sets the lower separation limit even for a miss or a culled hit.
		float const minimum = welded.data[k].contact.distance - k_havok_manifold_refresh_margin;
		havok_contact_manifold_refresh((s_havok_manifold_body const *)first_body,
			(s_havok_manifold_body const *)&part, (s_havok_manifold_refresh_input const *)input,
			minimum, (s_havok_manifold_contact *)agent->points, &agent->count,
			(s_havok_world_contact_list **)collector, (c_havok_contact_id_owner *)agents->owner);
	}
	havok_welder_mark_time("Et");
}
