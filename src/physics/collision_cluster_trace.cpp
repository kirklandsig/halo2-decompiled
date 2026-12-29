// @flags /O2 /arch:SSE /Gr
/* Tests a line against the instances of the level's geometry in one cluster. The physics engine casts the
   line through the cluster's tree of instances and calls back for each candidate it reaches.
   A cluster groups nearby parts of the level. An instance places a reusable mesh in the level. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "collision_flags.h"
#include "collision_result.h"
#include "physlib_contact_queries.h"

#include "cluster_marks_storage.h"
#include "collision_cluster_trace.h"
#include "collision_queries.h"
#include "physlib_object_base.h"
#include "physlib_tree_shape.h"
#include "physlib_components.h"
#include "collision_instance_markers.h"
#include "structure_geometry.h"

// Receives each candidate that the tree walk reaches and tests the line against its geometry instance.
// The tree starts with the full line and uses the callback's fraction when continuing into a far child,
// the one of two children that the line enters second.
class c_collision_instance_query : public c_query_callback
{
public:
	virtual void query(s_node *node, s_query_hit const *hit);
	virtual ~c_collision_instance_query()
	{
	}
	dword flags;       // Full query flags, including whether a hit sets the tree's cutoff to zero.
	dword test_flags;  // The six bits packed for the instance's collision tree.
	point3f const *origin;
	vector3f const *segment_offset;
	bool has_hit;
	s_collision_test_result *hit_output;
};

// Tests the line against the node's geometry instance once per trace, even if the instance spans clusters.
// A hit shortens the remaining search. An any-hit query sets the tree's cutoff to zero while hit_output
// keeps the actual hit fraction.
// @retail 0x244c10
void c_collision_instance_query::query(s_node *node, s_query_hit const *hit)
{
	long candidate_index = node->key;
	if (g_cluster_marks_storage.instance_visit_stamps[(short)candidate_index] != g_cluster_marks_storage.current_instance_stamp)
	{
		s_collision_test_result *result = hit_output;
		g_cluster_marks_storage.instance_visit_stamps[(short)candidate_index] = g_cluster_marks_storage.current_instance_stamp;
		if (collision_trace_instance(candidate_index, flags, test_flags, origin, segment_offset, result))
		{
			if (flags & k_collision_any_hit_flag)
				fraction = 0.f;
			else
				fraction = fraction > hit_output->t ? hit_output->t : fraction;
			has_hit = true;
		}
	}
}

// The tree walk reads these game vectors and filter words as s_physlib_filtered_ray.
struct s_physlib_shape_ray
{
	s_physlib_vector4 from;
	s_physlib_vector4 to;
	dword filter_key;
	dword filter;
};

// The same reset value as k_query_bounds_fourth_lane in physlib_bounds_description.h.
// Nothing in this trace reads the two centers.
#define k_initial_position_fourth_lane 1e30f

// Where the ray's shape lies: here at the world's origin, without a turn.
struct s_physlib_body_placement
{
	s_physlib_vector4 previous_center;
	s_physlib_vector4 current_center;
	s_physlib_pose transform;
};

// The shape that the ray runs against, here the cluster's tree, with its placement. The trace sets the other fields to
// zero or NONE, since the tree belongs to no body of the physics world.
struct s_physlib_ray_body
{
	c_physlib_tree_shape *shape;
	long key;
	s_physlib_body_placement *placement;
	long parent;
	long sweep_box_index;
	long broadphase_key;
	long broadphase_type;
	long collision_filter;
	long owner;
};

// Returns true if the line hits a geometry instance in this cluster nearer than the hit already recorded.
// flags holds the full collision query. test_flags holds the six bits that collision_flags_to_test_flags
// extracts for the instance's collision tree.
// The caller advances current_instance_stamp once per line trace, before the first cluster.
// @retail 0x244980
bool collision_trace_cluster_instances(long cluster_index, point3f const *point, vector3f const *segment_offset,
	dword flags, dword test_flags, s_collision_test_result *result)
{
	bool found = false;
	// The cluster lookup uses a signed byte offset to match the original's code.
	s_level_cluster *cluster = TABLE_ENTRY(s_level_cluster, g_loaded_level_section->clusters, cluster_index);
	if (cluster->instance_tree_code_size > 0)
	{
		// Markers identify candidates. The callback tests their actual geometry.
		c_marker_collection cluster_instances((dword)cluster, (dword)g_loaded_level_section);
		c_physlib_tree_shape tree_shape((c_physlib_reference_counted *)&cluster_instances, cluster->instance_tree_code);
		point3f end;
		s_physlib_body_placement placement;
		s_physlib_shape_ray ray;
		s_physlib_ray_body body;
		// The tree copies the uninitialized filter key even with no filter, as in the original.
		ray.filter = 0;
		body.parent = 0;
		body.key = NONE;
		body.sweep_box_index = 0;
		body.broadphase_type = 0;
		body.broadphase_key = 0;
		body.collision_filter = 0;
		body.owner = 0;
		body.shape = &tree_shape;
		body.placement = &placement;
		c_collision_instance_query callback;
		placement.previous_center.m_quad = _mm_setzero_ps();
		placement.previous_center.m_quad.m128_f32[3] = k_initial_position_fourth_lane;
		placement.current_center.m_quad = _mm_setzero_ps();
		placement.current_center.m_quad.m128_f32[3] = k_initial_position_fourth_lane;
		placement.transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
		placement.transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
		placement.transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();

		// A hit in another cluster may already have shortened this trace.
		callback.flags = flags;
		callback.test_flags = test_flags;
		callback.origin = point;
		callback.segment_offset = segment_offset;
		callback.has_hit = false;
		callback.hit_output = result;
		callback.fraction = result->t;

		// The caller supplies a displacement. The physics library takes two world-space endpoints
		// and an identity transform for the cluster.
		end.x = point->x + segment_offset->i;
		end.y = point->y + segment_offset->j;
		end.z = point->z + segment_offset->k;
		// Both shapes live on the stack, so they have no allocation size and no registered name.
		cluster_instances.size_and_flags = 0;
		tree_shape.size_and_flags = 0;
		ray.from.m_quad.m128_f32[0] = point->x;
		ray.from.m_quad.m128_f32[1] = point->y;
		ray.from.m_quad.m128_f32[2] = point->z;
		ray.from.m_quad.m128_f32[3] = 0.0f;
		ray.to.m_quad.m128_f32[0] = end.x;
		ray.to.m_quad.m128_f32[1] = end.y;
		ray.to.m_quad.m128_f32[2] = end.z;
		ray.to.m_quad.m128_f32[3] = 0.0f;
		placement.transform.m_rotation.m_col0.m_quad.m128_f32[0] = 1.0f;
		placement.transform.m_rotation.m_col1.m_quad.m128_f32[1] = 1.0f;
		placement.transform.m_rotation.m_col2.m_quad.m128_f32[2] = 1.0f;
		placement.transform.m_translation.m_quad = _mm_setzero_ps();
		tree_shape.physlib_tree_shape_collect_hits(&ray, &body, &callback);
		if (callback.has_hit)
			found = true;
	}
	return found;
}
