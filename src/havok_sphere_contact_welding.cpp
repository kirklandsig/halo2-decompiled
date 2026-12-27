// @flags /O2 /GL- /GX
// The sphere welder filters triangle contacts in a wrapped collection. It keeps face hits
// and discards shallow edge or vertex hits already covered by a closer or equally close contact.
// Other shapes report their contacts directly.
// Start with havok_sphere_welder_update_contacts at the end. It makes three passes.
// The first tests the sphere against nearby triangles that pass the collision filter.
// The second visits hits in order of increasing signed separation. It drops shallow edge or vertex
// hits covered by a closer or equally close contact. The third reports the remaining hits
// and gives back the IDs of the others.
// The types above it are views of the bodies, shapes, agents and settings that it reads.
#include "havok_triangle_contact_stack.h"
#include "havok_shape_type_names.h"
#include "havok_bounded_pair_agent.h"
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "havok_transform_agent.h"
#include <xmmintrin.h>
#include "havok_sphere_contact_welding.h"
#include "havok_sphere_triangle_creation.h"
#include "havok_empty_agent_singleton.h"

// The agent of a sphere and a collection of shapes. It keeps an agent for each part near the sphere.
class c_havok_sphere_welder : public c_havok_bounded_pair_agent
{
public:
	c_havok_sphere_welder(long value_) : c_havok_bounded_pair_agent(value_) {}

#if GAME_BUILD
	// These methods test the sphere against the wrapped tree, update contacts and apply filter changes.
	// The agent keeps the original body order.
	// The PC version routes queries through the virtual table, as in the original table at 0x412fb0.
	// The base supplies cleanup and is_swapped in slots five and six after the destructor.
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
	virtual void process_collision(void const *a, void const *b, void const *input, s_havok_collision_output *collector)
	{
		((c_havok_sphere_contact_welder *)this)->havok_sphere_welder_update_contacts(a, b, input, collector);
	}
	virtual void update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, s_havok_tree_filter_context const *context)
	{
		havok_welder_update_filter((s_havok_tree_type_view **)a, (s_havok_tree_body_view const *)b, context);
	}
#endif
};

// Makes the welder for a pair of bodies.
// The fourth factory argument supplies the contact manager for the child agents.
// @retail 0x2fb0f0
c_havok_sphere_welder *__cdecl havok_sphere_welder_create(long body_a, long body_b, long input, long contact_manager)
{
	return new c_havok_sphere_welder(contact_manager);
}

// The welder uses this view for the sphere, the wrapper, the tree, the collection and its parts.
// The fourth word holds the child pointer. The wrapper points to the tree, and the tree points
// to the collection. The welder asks shapes for their kind and the collection for a part.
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
	// Returns the shape for the given key. The collection can build a temporary shape
	// in the supplied buffer.
	virtual c_havok_sphere_weld_shape const *part(long key, char *buffer) const { return 0; }

	char unknown4[8];
	c_havok_sphere_weld_shape const *child;
};

struct s_havok_sphere_weld_body
{
	c_havok_sphere_weld_shape const *shape;
	long key;
	void const *placement;
	s_havok_sphere_weld_body const *parent;

	s_havok_sphere_weld_body() {}

	// The child inherits the wrapper's placement and key.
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
	// An edge or vertex contact can lie this far in front of a retained plane and still count as redundant.
	float plane_tolerance;
};

// The settings of a query. s_havok_contact_query_input has the same first three fields.
struct s_havok_sphere_weld_input
{
	s_havok_transform_factory_table const *dispatcher;
	long filter;
	float tolerance;
	s_havok_contact_plane_settings const *settings;
};

// The agent of the sphere and one part. For a triangle the welder reads id and terms, which are those of
// c_havok_sphere_triangle_agent. For any other part it calls process_collision. The virtual functions stand
// in the order of c_havok_part_agent in havok_agent_queries.h.
class c_havok_triangle_part_agent
{
public:
	virtual void destructor_slot() {}
	virtual void penetration_query_slot() {}
	virtual void closest_points_slot() {}
	virtual void linear_cast_slot() {}
	virtual void process_collision(void const *a, void const *b, void const *input, void *collector) {}

	unsigned short size_and_flags;
	unsigned short reference_count;
	long owner;
	unsigned short id;
	float terms[k_havok_triangle_term_count];
};

// Gives out the contact IDs and takes them back. An ID of 0xffff refuses a new contact.
class c_havok_triangle_contact_manager
{
public:
	virtual void destructor_slot() {}
	virtual unsigned short add(void const *a, void const *b, void const *input, void const *hit) { return 0; }
	virtual void remove(unsigned short id) {}
};

// The welder's own list of agents, one entry for each part near the sphere.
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

struct s_havok_sphere_weld_hit
{
	s_havok_triangle_contact_vector point;
	s_havok_triangle_contact_vector normal;
	unsigned short id;
	char unknown22[0x30 - 0x22];
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_sphere_weld_hits, s_havok_sphere_weld_hit);

struct s_havok_sphere_triangle_test_body;

class c_havok_sphere_triangle_agent;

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

// Returns the distance of a contact from the plane of a closer one.
// Positive distances lie in front of the closer contact's plane.
__forceinline float havok_sphere_welder_plane_distance(s_havok_triangle_contact_candidate const *other, s_havok_triangle_contact_candidate const *closer)
{
	__m128 const product = _mm_mul_ps(_mm_sub_ps(other->point.value, closer->point.value), closer->normal.value);
	float along;
	_mm_store_ss(&along, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return along;
}

// Tells whether a contact adds something to a closer one.
// Penetration deeper than 0.1 always counts as distinct. Shallower contacts must project
// beyond the plane tolerance to count as distinct.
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

// Tells whether the closer contact already covers the other one.
__forceinline c_havok_repeated_plane_result havok_weld_contact_is_redundant(s_havok_triangle_contact_candidate const *other, s_havok_triangle_contact_candidate const *closer, float tolerance)
{
	return c_havok_repeated_plane_result(!havok_weld_contact_is_distinct(other, closer, tolerance));
}

// Returns the function that makes the agent for two kinds of shapes.
static __forceinline s_havok_transform_child_factory havok_sphere_welder_get_factory(s_havok_transform_factory_table const *dispatcher, long kind_a, long kind_b)
{
	return dispatcher->handlers[kind_a][kind_b];
}

// Updates the contacts of the sphere with all parts of the collection near it.
// The welder gathers triangle contacts and lets other shapes report directly. It selects the smallest
// signed separation first so each retained contact can rule out redundant hits at that distance or farther.
// @retail 0x2fb150
void c_havok_sphere_contact_welder::havok_sphere_welder_update_contacts(
	void const *sphere_body, void const *wrapper_body, void const *collision_input, s_havok_collision_output *collector)
{
	s_havok_sphere_weld_body const *a = (s_havok_sphere_weld_body const *)sphere_body;
	s_havok_sphere_weld_body const *b = (s_havok_sphere_weld_body const *)wrapper_body;
	s_havok_sphere_weld_input const *input = (s_havok_sphere_weld_input const *)collision_input;
	c_havok_sphere_weld_agents *agents = (c_havok_sphere_weld_agents *)this;
	s_havok_sphere_weld_body container_side(b, b->placement, b->shape);
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(a, &container_side, input, havok_create_pair_agent);
	s_havok_triangle_contact_stack contacts(agents->count());
	__declspec(align(16)) char buffer[0x100];
	c_havok_sphere_weld_shape const *container = container_side.shape;
	s_havok_sphere_weld_body part;
	part.parent = b;
	part.placement = b->placement;

	// Each nearby triangle that passes the filter gets an entry in contacts, even on a miss.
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
		if (havok_sphere_welder_get_factory(input->dispatcher, a_shape->kind(), shape->kind())
			== (s_havok_transform_child_factory)havok_sphere_triangle_agent_create)
		{
			if (contacts.size == (long)(contacts.capacity_and_flags & k_havok_array_capacity_mask))
			{
				havok_array_double_capacity(&contacts, sizeof(s_havok_triangle_contact_candidate));
			}
			contacts.size++;
			c_havok_triangle_part_agent *agent = (c_havok_triangle_part_agent *)entry->agent;
			long const index = contacts.size - 1;
			contacts.data[index].agent = agent;
			contacts.data[index].part = shape;
			contacts.data[index].key = entry->key;
			// A miss leaves the distance at its maximum, so it sorts after all hits.
			contacts.data[index].point.value.m128_f32[3] = k_real_max;
			s_havok_triangle_contact_candidate *contact = &contacts.data[index];
			contact->contact_kind = havok_sphere_triangle_get_contact(
				(s_havok_sphere_triangle_test_body const *)a, (s_havok_sphere_triangle_test_body const *)&part,
				(s_havok_contact_query_input const *)input, agent->terms, (s_havok_sphere_triangle_test_contact *)contact);
		}
		else
		{
			((c_havok_triangle_part_agent *)entry->agent)->process_collision(a, &part, input, collector);
		}
	}

	// Redundant edge and vertex hits move past the active range.
	long active_count = contacts.size;
	for (long i = 0; i < active_count; i++)
	{
		s_havok_triangle_contact_candidate *first = &contacts.data[i];
		float closest_distance = first->point.value.m128_f32[3];
		long closest = i;
		for (long j = i; j < active_count; j++)
		{
			if (contacts.data[j].point.value.m128_f32[3] < closest_distance)
			{
				closest_distance = contacts.data[j].point.value.m128_f32[3];
				closest = j;
			}
		}
		havok_sphere_welder_swap_candidates(contacts.data[closest], *first);
		s_havok_triangle_contact_candidate const *closer = &contacts.data[i];
		for (long j = i + 1; j < active_count; )
		{
			if (contacts.data[j].contact_kind == _havok_sphere_triangle_edge_or_corner
				&& havok_weld_contact_is_redundant(&contacts.data[j], closer, input->settings->plane_tolerance).value)
			{
				contacts.data[j].contact_kind = _havok_sphere_triangle_miss;
				havok_sphere_welder_swap_candidates(contacts.data[j], contacts.data[active_count - 1]);
				active_count--;
				continue;
			}
			j++;
		}
	}

	// The other hits go to the output, with a new ID if they have none. Misses and discarded entries return
	// their IDs to the manager.
	for (long k = 0; k < contacts.size; k++)
	{
		if (contacts.data[k].contact_kind)
		{
			s_havok_sphere_weld_hit *hit = &((s_havok_sphere_weld_hits *)collector->points)->next_slot();
			s_havok_triangle_contact_candidate const *kept = &contacts.data[k];
			hit->point = kept->point;
			hit->normal = kept->normal;
			if (contacts.data[k].agent->id == k_havok_contact_id_none)
			{
				part.parent = b;
				part.placement = b->placement;
				// The part is fetched again because later queries may have reused its buffer.
				c_havok_sphere_weld_shape const *shape = container->child->part(contacts.data[k].key, buffer);
				s_havok_triangle_contact_candidate *added = &contacts.data[k];
				part.set_shape(shape, added->key);
				added->agent->id = agents->manager->add(a, &part, input, hit);
			}
			unsigned short const id = contacts.data[k].agent->id;
			if (id != k_havok_contact_id_none)
			{
				hit->id = id;
			}
			else
			{
				collector->points->count--;
			}
		}
		else
		{
			unsigned short const id = contacts.data[k].agent->id;
			if (id != k_havok_contact_id_none)
			{
				agents->manager->remove(id);
				contacts.data[k].agent->id = k_havok_contact_id_none;
			}
		}
	}
}
