// @flags /O2 /GL- /GX
// Contact welding combines the contacts from a container's convex parts. Each part has an agent
// that checks for contact between that part and the other body. The agent keeps up to four contact
// points between steps. This set is its manifold.
// A closer surface can hide a contact on another part. Points already in the manifolds can also
// hide new contacts. Only a contact on a vertex or edge of a part can be hidden. It is hidden if it lies
// no farther along the other contact's normal than a set limit and the dot product of the two normals
// is below another limit. A contact with separation below -0.1 always stays visible.
// havok_weld_contact_visibility.cpp has this test.
// Start at havok_convex_welder_update_contacts for both tests and the refresh.
#include "havok_weld_shape_arrays.h"
#include "welded_contact_entries.h"
#include "havok_agent_queries.h"
#include "havok_wrapped_shape_queries.h"
#include "havok_referenced_objects.h"
#include "havok_timer_marks.h"
#include <xmmintrin.h>
#include "havok_empty_agent_singleton.h"
#include "havok_contact_manifold.h"
#include "havok_closest_hit_collector.h"
#include "havok_convex_search.h"
#include "havok_contact_manifold_insertion.h"
#include "havok_contact_manifold_refresh.h"
#include "layout_checks.h"
#include "havok_dispatcher_convex_test.h"

#define k_havok_manifold_refresh_margin 0.001f

enum e_havok_feature_kind
{
	_havok_feature_kind_vertex = 1,
	_havok_feature_kind_edge = 2
};

// Records a timestamp if there is room in the timing buffer.
// havok_timer_marks.h explains the letters at the start of a label.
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

// Provides the shape type and access to a container's parts. A wrapper stores its child in the fourth word.
// That child is a tree. The tree stores the collection that supplies the parts in the same word.
// Only kind and part are called here.
class c_havok_weld_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long kind() const { return 0; }
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual void cast_ray_slot() {}
	virtual void collect_ray_hits_slot() {}
	virtual void child_count_slot() {}
	virtual void first_key_slot() {}
	virtual void next_key_slot() {}
	// Returns the part selected by key. The container can build a temporary part in the supplied buffer.
	virtual c_havok_weld_shape const *part(long key, char *buffer) const { return 0; }

	long size_flags_and_reference_count;
	long user_value;
	c_havok_weld_shape const *child;
};

struct s_havok_weld_body
{
	c_havok_weld_shape const *shape;
	long key;
	s_havok_query_placement const *placement;
	s_havok_weld_body const *parent;

	s_havok_weld_body() {}
	void set_shape(c_havok_weld_shape const *shape_, long key_)
	{
		shape = shape_;
		key = key_;
	}
};

// The dispatcher reports whether the two shape kinds have a convex pair handler.
typedef s_havok_pair_test_result (__cdecl *t_havok_pair_test_callback)(s_havok_pair_create_table const *dispatcher, long first, long second);
extern t_havok_pair_test_callback g_havok_convex_pair_test_callback;

struct s_havok_weld_input
{
	s_havok_pair_create_table const *dispatcher;
	void *filter;
	float tolerance;
	s_havok_weld_limits const *limits;
};

// The caller reads the first byte of the four-byte result to tell whether the agent found a contact.
struct s_havok_contact_found_flag
{
	char value;
	char unknown1[3];

	s_havok_contact_found_flag(bool value_) : value((char)value_) {}
};

// Provides the pair agent's contact queries and the counts needed to update its manifold.
// Only process_contacts and find_contact are called through this view of c_havok_convex_pair_agent.
// The fields before the manifold have a class of their own. In one class the alignment of the points would move them.
class c_havok_weld_part_agent_base
{
public:
	virtual void destructor_slot() {}
	virtual void penetration_query_slot() {}
	virtual void closest_points_query_slot() {}
	virtual void linear_cast_slot() {}
	virtual void process_contacts(void const *first_body, void const *second_body, void const *input, void *collision_output) {}
	virtual void release_contacts_slot() {}
	virtual void is_swapped_slot() {}
	virtual void update_filter_slot() {}
	virtual s_havok_contact_found_flag find_contact(void const *first_body, void const *second_body, void const *input, s_havok_convex_part_contact *contact) { return false; }

	char reference_and_manager[8];
	unsigned short vertex_ids[k_feature_pair_max_vertex_count];
	char first_vertex_count;
	char second_vertex_count;
	char vertex_limits[2];
	int manifold_point_count;
	char padding_before_separation[4];
	char separation[0x10]; // The cached normal and gap precede the manifold.
};

class c_havok_weld_part_agent : public c_havok_weld_part_agent_base
{
public:
	s_havok_contact_manifold_point points[k_havok_pair_manifold_capacity];
};
CHECK_OFFSET(c_havok_weld_part_agent, points, 0x30);

struct s_havok_weld_agent_entry
{
	long key;
	long unused_word; // Copies of the child entry carry this word along. The welder never uses it.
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
	char reference_header[8];
	c_havok_manifold_contact_owner *owner;
	s_havok_weld_agent_array entries;
};

// The shared empty agent marks parts to skip.
struct s_havok_empty_agent_storage;

// Exchanges whole entries so each contact stays with its child shape and agent.
inline void havok_weld_swap_candidates(s_havok_weld_candidate &first, s_havok_weld_candidate &second)
{
	s_havok_weld_candidate const held = first;
	first = second;
	second = held;
}

// Finds contacts between the first body and the container's parts and discards hidden candidates.
// For each part in the welding pass, it submits any visible contact for insertion.
// Insertion can update an existing point or the owner can reject a new one.
// It then refreshes each manifold. This drops points that separate or slide too far
// and appends the surviving points to collision_output in world space.
// Keep an entry even if the convex query misses, since the part may still have old contacts to refresh.
// @retail 0x2fa2f0
void c_havok_convex_contact_welder::havok_convex_welder_update_contacts(void const *convex_body_, void const *wrapper_body_, void const *input_, void *collision_output)
{
	havok_welder_mark_time("TtConvexWelder");
	// The pair callback passes untyped bodies and input. The welder keeps one entry per overlapping part.
	s_havok_weld_body const *convex_body = (s_havok_weld_body const *)convex_body_;
	s_havok_weld_body const *wrapper_body = (s_havok_weld_body const *)wrapper_body_;
	s_havok_weld_input const *input = (s_havok_weld_input const *)input_;
	c_havok_weld_agent_set *agents = (c_havok_weld_agent_set *)this;

	// Update the set of container child parts overlapping the first body's expanded bounds.
	s_havok_child_query_body tree_body((s_havok_child_query_body const *)wrapper_body,
		wrapper_body->placement, (s_havok_child_shape_wrapper const *)wrapper_body->shape);
	((c_havok_tree_overlap_updater *)this)->havok_tree_agent_update_overlaps(
		convex_body, &tree_body, input, havok_create_pair_agent);
	s_havok_inline_weld_array welded;
	s_havok_part_buffer_stack buffers(agents->entries.count());
	buffers.size = agents->entries.count();

	// Convex and swept agents supply candidates through find_contact. Only a contact on a vertex or edge
	// of the part can be hidden by another surface. Other agents send their contacts directly to the
	// output through process_contacts.
	{
		s_havok_weld_body part;
		part.parent = wrapper_body;
		part.placement = wrapper_body->placement;
		c_havok_weld_shape const *tree = (c_havok_weld_shape const *)tree_body.shape;
		for (long i = 0; i < agents->entries.count(); i++)
		{
			s_havok_weld_agent_entry const *entry = &agents->entries.data[i];
			if ((s_havok_empty_agent_storage *)entry->agent == havok_get_empty_pair_agent())
			{
				continue;
			}
			c_havok_weld_shape const *shape = tree->child->part(entry->key, buffers.data[i].bytes);
			part.set_shape(shape, entry->key);
			if (g_havok_convex_pair_test_callback(input->dispatcher, convex_body->shape->kind(), shape->kind()).value)
			{
				c_havok_weld_part_agent *agent = entry->agent;
				s_havok_convex_part_contact contact;
				s_havok_contact_found_flag const found = agent->find_contact(convex_body, &part, input, &contact);
				welded.havok_weld_entry_append();
				welded.data[welded.size - 1].agent = agent;
				long const key = entry->key;
				welded.data[welded.size - 1].child_geometry = shape;
				welded.data[welded.size - 1].shape_key = key;
				welded.data[welded.size - 1].has_contact = found.value;
				if (found.value)
				{
					welded.data[welded.size - 1].contact = contact;
					s_havok_turned_direction_view direction;
					((s_havok_turned_direction *)&direction)->inverse_rotate(&part.placement->transform, &contact.world_normal.value);
					s_havok_weld_surface *surface = &welded.data[welded.size - 1].surface;
					float const separation = contact.distance;
					// The visibility test compares contact points and normals in the container's coordinates.
					// It reads the signed separation from the fourth lane of the point.
					surface->point = contact.local_point_b;
					surface->direction = direction;
					surface->point(s_havok_closest_hit::k_havok_hit_distance_lane) = separation;
					char const second_vertex_count = agent->second_vertex_count;
					welded.data[welded.size - 1].can_be_hidden =
						second_vertex_count == _havok_feature_kind_vertex || second_vertex_count == _havok_feature_kind_edge;
				}
			}
			else
			{
				entry->agent->process_contacts(convex_body, &part, input, collision_output);
			}
		}
	}

	// Select the smallest remaining separation first. If that entry has a contact, test which
	// later contacts it hides. The test follows a ray from the surface point along its normal.
	// It reads the candidate array as a range and swaps hidden entries out of the active range.
	// Sorting and refresh read an unset distance on a miss, as in the original. The PC version supplies zero.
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
		if (welded.data[i].has_contact)
		{
			active_count = ((c_havok_contact_welding_test *)this)->havok_weld_cull_hidden_contacts((s_havok_welding_surface_ray const *)surface,
				(s_havok_weld_range *)&welded, i + 1, active_count, input->limits);
		}
	}

	// Test the remaining candidates against the retained points of every welded part, including culled entries.
	long const part_count = welded.size;
	for (long k = 0; k < part_count; k++)
	{
		c_havok_weld_part_agent *agent = welded.data[k].agent;
		s_havok_contact_manifold_point const *point = agent->points;
		for (int remaining = agent->manifold_point_count; remaining > 0; remaining--)
		{
			float const distance = point->normal_and_distance.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane];
			s_havok_welding_surface_ray ray;
			ray.start = point->local_point_b;
			ray.start.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane] = distance;
			s_havok_turned_direction_view direction;
			((s_havok_turned_direction *)&direction)->inverse_rotate(&wrapper_body->placement->transform, &point->normal_and_distance);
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
		part.parent = wrapper_body;
		part.placement = wrapper_body->placement;
		s_havok_weld_candidate const *entry = &welded.data[k];
		part.set_shape(entry->child_geometry, entry->shape_key);
		c_havok_weld_part_agent *agent = entry->agent;
		if (k < active_count && entry->has_contact)
		{
			// The welder and the manifold use different vector types for the same contact fields.
			havok_contact_manifold_insert(convex_body, &part, input,
				(s_havok_convex_contact_candidate const *)&entry->contact, agents->owner, agent->points, &agent->manifold_point_count);
		}

		// The entry's distance sets the lower separation limit even for a miss or a culled hit.
		float const minimum = welded.data[k].contact.distance - k_havok_manifold_refresh_margin;
		havok_contact_manifold_refresh((s_havok_manifold_body const *)convex_body,
			(s_havok_manifold_body const *)&part, (s_havok_manifold_refresh_input const *)input,
			minimum, agent->points, &agent->manifold_point_count,
			(s_havok_world_contact_list **)collision_output, agents->owner);
	}
	havok_welder_mark_time("Et");
}
