// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a kind of bounded object
// (which takes the value as its fourth argument), and a query against a
// container's triangles that keeps one contact for each plane they share.
#include "havok_bounded_pair_agent.h"
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "havok_transform_agent.h"
#include <xmmintrin.h>

class c_havok_sphere_welder : public c_havok_bounded_pair_agent
{
public:
	c_havok_sphere_welder(long value_) : c_havok_bounded_pair_agent(value_) {}

#if GAME_BUILD
	// The whole game calls this object through its table. Retail's (0x412fb0)
	// holds, after the destructor, havok_welder_agent_penetrations, havok_welder_agent_closest_points, havok_welder_agent_linear_cast, havok_sphere_welder_update_contacts,
	// havok_tree_agent_cleanup, 0x2fe820 and havok_welder_update_filter. The fifth and sixth are the base's.
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_tree_penetration_query *)this)->havok_welder_agent_penetrations(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_tree_closest_points *)this)->havok_welder_agent_closest_points(a, b, input, collector);
	}
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((c_havok_tree_linear_cast *)this)->havok_welder_agent_linear_cast(a, b, input, collector, start);
	}
	virtual void process_collision(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_sphere_contact_welder *)this)->havok_sphere_welder_update_contacts(a, b, input, collector);
	}
	virtual void update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, s_havok_tree_filter_context const *context)
	{
		havok_welder_update_filter((s_havok_tree_type_view **)a, (s_havok_tree_body_view const *)b, context);
	}
#endif
};

// Creates the agent that filters sphere contacts against the planes of a wrapped triangle collection.
// @retail 0x2fb0f0
c_havok_sphere_welder *__cdecl havok_sphere_welder_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_sphere_welder(value);
}

// a shape: its kind, and for a container, its parts; a shape that wraps
// another holds it in its fourth word
class c_havok_sphere_weld_shape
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
	virtual c_havok_sphere_weld_shape const *part(long key, char *buffer) const { return 0; }

	char unknown4[8];
	c_havok_sphere_weld_shape const *child;
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_sphere_weld_body
{
	c_havok_sphere_weld_shape const *shape;
	long key;
	void const *placement;
	s_havok_sphere_weld_body const *parent;

	s_havok_sphere_weld_body() {}
	// the wrapped child of a side, in the same place
	s_havok_sphere_weld_body(s_havok_sphere_weld_body const *parent_, void const *placement_, c_havok_sphere_weld_shape const *wrapper)
	{
		placement = placement_;
		parent = parent_;
		c_havok_sphere_weld_shape const *child = wrapper->child;
		key = parent->key;
		shape = child;
	}
	void set_shape(c_havok_sphere_weld_shape const *shape_, long key_)
	{
		shape = shape_;
		key = key_;
	}
};

struct s_havok_contact_plane_settings
{
	char unknown0[0xc];
	// how far behind a closer contact's plane another may lie and still be
	// dropped
	float plane_tolerance;
};

struct s_havok_sphere_weld_input
{
	s_havok_transform_factory_table const *dispatcher;
	long field_4;
	float tolerance;
	s_havok_contact_plane_settings const *settings;
};

// the object kept for a part of the container side: the id its manager
// handed out for the part's contact (0xffff for none), and for a triangle,
// the terms that solve for a point's weights in its plane (havok_sphere_triangle_agent_create)
class c_havok_triangle_part_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4(void const *a, void const *b, void const *input, void *collector) {}

	unsigned short memory_size;
	unsigned short reference_count;
	long field_8;
	unsigned short id;
	float terms[4];
};

// hands out and takes back the ids of contacts
class c_havok_triangle_contact_manager
{
public:
	virtual void slot_0() {}
	virtual unsigned short add(void const *a, void const *b, void const *input, void const *hit) { return 0; }
	virtual void remove(unsigned short id) {}
};

class c_havok_sphere_weld_agents
{
public:
	char unknown0[8];
	c_havok_triangle_contact_manager *manager;
	s_havok_part_agent_entry *entries;
	long entry_count;

	__forceinline long count() const
	{
		return entry_count;
	}
};

// a triangle part's contact: its point with the separation in the fourth
// lane, its normal, the part's agent, shape and key, and what the query
// found (0 none, 1 a contact, 2 one with the triangle's other closest parts)
// a vector, copied a lane group at a time
struct s_havok_triangle_contact_vector
{
	__m128 value;

	s_havok_triangle_contact_vector() {}
	s_havok_triangle_contact_vector(s_havok_triangle_contact_vector const &other) : value(other.value) {}
	void operator=(s_havok_triangle_contact_vector const &other)
	{
		value = other.value;
	}
};

struct s_havok_triangle_contact_candidate
{
	s_havok_triangle_contact_vector point;
	s_havok_triangle_contact_vector normal;
	c_havok_triangle_part_agent *agent;
	c_havok_sphere_weld_shape const *part;
	long key;
	long found;
};

struct s_havok_sphere_weld_hit
{
	s_havok_triangle_contact_vector point;
	s_havok_triangle_contact_vector normal;
	unsigned short id;
	char unknown22[0x30 - 0x22];
};

ELEMENTS_2D91D0_ALIGNED(s_havok_sphere_weld_hits, s_havok_sphere_weld_hit);

// an array of 48-byte elements whose storage comes from the allocator's stack
// area (src/havok_triangle_contact_stack.cpp)
struct s_havok_triangle_contact_array
{
	s_havok_triangle_contact_candidate *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_triangle_contact_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_triangle_contact_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_triangle_contact_candidate), 0x12);
		}
	}
};

struct s_havok_triangle_contact_stack : s_havok_triangle_contact_array
{
	s_havok_triangle_contact_candidate *stack_block;
	long stack_capacity;

	s_havok_triangle_contact_stack(long capacity);
	~s_havok_triangle_contact_stack();
};

struct s_havok_sphere_triangle_test_body;
struct s_havok_sphere_triangle_test_input;
struct s_havok_sphere_triangle_test_contact;
// the contact of a sphere with a triangle (src/havok_sphere_triangle_creation.cpp)
int __cdecl havok_sphere_triangle_get_contact(s_havok_sphere_triangle_test_body const *a, s_havok_sphere_triangle_test_body const *b, s_havok_sphere_triangle_test_input const *input, float const *terms, s_havok_sphere_triangle_test_contact *contact);

class c_havok_sphere_triangle_agent;
struct s_havok_sphere_query_triangle;
// makes the agent for a pair one of which is a triangle (src/havok_sphere_triangle_creation.cpp)
c_havok_sphere_triangle_agent *__cdecl havok_sphere_triangle_agent_create(s_havok_transform_agent_side const *description, s_havok_sphere_query_triangle const **other, s_havok_transform_factory_table **dispatcher, long arg_3);

// the agent that stands for none (src/havok_empty_agent_singleton.cpp)
struct s_havok_empty_agent_storage;
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

// a yes or no held in a byte
class c_havok_repeated_plane_result
{
public:
	c_havok_repeated_plane_result(bool value_) : value(value_) {}

	char value;
};

inline void havok_sphere_welder_swap_candidates(s_havok_triangle_contact_candidate &first, s_havok_triangle_contact_candidate &second)
{
	s_havok_triangle_contact_candidate const held = first;
	first = second;
	second = held;
}

// how far a contact lies in front of a closer one's plane
__forceinline float havok_sphere_welder_plane_distance(s_havok_triangle_contact_candidate const *other, s_havok_triangle_contact_candidate const *closer)
{
	__m128 const product = _mm_mul_ps(_mm_sub_ps(other->point.value, closer->point.value), closer->normal.value);
	float along;
	_mm_store_ss(&along, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return along;
}

// whether a contact lies deep or in front of a closer one's plane
__forceinline bool havok_weld_contact_is_distinct(s_havok_triangle_contact_candidate const *other, s_havok_triangle_contact_candidate const *closer, float tolerance)
{
	if (other->point.value.m128_f32[3] < -0.1f)
	{
		return true;
	}
	if (havok_sphere_welder_plane_distance(other, closer) <= tolerance)
	{
		return false;
	}
	return true;
}

// whether a contact only repeats a closer one's plane: it does not lie deep,
// and lies no further in front of the closer one's plane than the tolerance
__forceinline c_havok_repeated_plane_result havok_weld_contact_is_redundant(s_havok_triangle_contact_candidate const *other, s_havok_triangle_contact_candidate const *closer, float tolerance)
{
	return c_havok_repeated_plane_result(!havok_weld_contact_is_distinct(other, closer, tolerance));
}

// the handler a dispatcher holds for a pair of shape kinds
static __forceinline s_havok_transform_child_factory havok_sphere_welder_get_factory(s_havok_transform_factory_table const *dispatcher, long kind_a, long kind_b)
{
	return dispatcher->handlers[kind_a][kind_b];
}

// a query against a container's triangles, each through its part's agent:
// the triangles' contacts are gathered, sorted closest first, those that
// only repeat a closer one's plane dropped, and the rest passed to the
// collector with ids from the contact manager
// @retail 0x2fb150
void c_havok_sphere_contact_welder::havok_sphere_welder_update_contacts(void const *a_, void const *b_, void const *input_, void *collector)
{
	s_havok_sphere_weld_body const *a = (s_havok_sphere_weld_body const *)a_;
	s_havok_sphere_weld_body const *b = (s_havok_sphere_weld_body const *)b_;
	s_havok_sphere_weld_input const *input = (s_havok_sphere_weld_input const *)input_;
	c_havok_sphere_weld_agents *agents = (c_havok_sphere_weld_agents *)this;
	s_havok_sphere_weld_body container_side(b, b->placement, b->shape);
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(a, &container_side, input, havok_create_pair_agent);
	s_havok_triangle_contact_stack contacts(agents->count());
	__declspec(align(16)) char buffer[0x100];
	c_havok_sphere_weld_shape const *container = container_side.shape;
	s_havok_sphere_weld_body part;
	part.parent = b;
	part.placement = b->placement;
	for (long i = 0; i < agents->count(); i++)
	{
		s_havok_part_agent_entry const *entry = &agents->entries[i];
		if ((s_havok_empty_agent_storage *)entry->agent == havok_get_empty_pair_agent())
		{
			continue;
		}
		c_havok_sphere_weld_shape const *shape = container->child->part(entry->key, buffer);
		part.set_shape(shape, entry->key);
		c_havok_sphere_weld_shape const *a_shape = a->shape;
		if (havok_sphere_welder_get_factory(input->dispatcher, a_shape->kind(), shape->kind()) == (s_havok_transform_child_factory)havok_sphere_triangle_agent_create)
		{
			if (contacts.size == (long)(contacts.capacity_and_flags & 0x7fffffff))
			{
				havok_array_double_capacity(&contacts, sizeof(s_havok_triangle_contact_candidate));
			}
			contacts.size++;
			c_havok_triangle_part_agent *agent = (c_havok_triangle_part_agent *)entry->agent;
			long const index = contacts.size - 1;
			contacts.data[index].agent = agent;
			contacts.data[index].part = shape;
			contacts.data[index].key = entry->key;
			contacts.data[index].point.value.m128_f32[3] = 3.40282347e+38f;
			s_havok_triangle_contact_candidate *contact = &contacts.data[index];
			contact->found = havok_sphere_triangle_get_contact((s_havok_sphere_triangle_test_body const *)a, (s_havok_sphere_triangle_test_body const *)&part,
				(s_havok_sphere_triangle_test_input const *)input, agent->terms, (s_havok_sphere_triangle_test_contact *)contact);
		}
		else
		{
			((c_havok_triangle_part_agent *)entry->agent)->slot_4(a, &part, input, collector);
		}
	}

	// closest first; a contact with the triangle's other parts that only
	// repeats a closer one's plane is dropped to the end
	long count = contacts.size;
	for (long i = 0; i < count; i++)
	{
		s_havok_triangle_contact_candidate *first = &contacts.data[i];
		float closest_distance = first->point.value.m128_f32[3];
		long closest = i;
		for (long j = i; j < count; j++)
		{
			if (contacts.data[j].point.value.m128_f32[3] < closest_distance)
			{
				closest_distance = contacts.data[j].point.value.m128_f32[3];
				closest = j;
			}
		}
		havok_sphere_welder_swap_candidates(contacts.data[closest], *first);
		s_havok_triangle_contact_candidate const *closer = &contacts.data[i];
		for (long j = i + 1; j < count; )
		{
			if (contacts.data[j].found == 2 && havok_weld_contact_is_redundant(&contacts.data[j], closer, input->settings->plane_tolerance).value)
			{
				contacts.data[j].found = 0;
				havok_sphere_welder_swap_candidates(contacts.data[j], contacts.data[count - 1]);
				count--;
				continue;
			}
			j++;
		}
	}

	// the contacts kept go to the collector with ids, and the dropped ones
	// give theirs back
	for (long k = 0; k < contacts.size; k++)
	{
		if (contacts.data[k].found)
		{
			s_havok_sphere_weld_hit *hit = &(*(s_havok_sphere_weld_hits **)collector)->next_slot();
			s_havok_triangle_contact_candidate const *kept = &contacts.data[k];
			hit->point = kept->point;
			hit->normal = kept->normal;
			if (contacts.data[k].agent->id == 0xffff)
			{
				part.parent = b;
				part.placement = b->placement;
				c_havok_sphere_weld_shape const *shape = container->child->part(contacts.data[k].key, buffer);
				s_havok_triangle_contact_candidate *added = &contacts.data[k];
				part.set_shape(shape, added->key);
				added->agent->id = agents->manager->add(a, &part, input, hit);
			}
			unsigned short const id = contacts.data[k].agent->id;
			if (id != 0xffff)
			{
				hit->id = id;
			}
			else
			{
				(*(s_havok_sphere_weld_hits **)collector)->size--;
			}
		}
		else
		{
			unsigned short const id = contacts.data[k].agent->id;
			if (id != 0xffff)
			{
				agents->manager->remove(id);
				contacts.data[k].agent->id = 0xffff;
			}
		}
	}
}
