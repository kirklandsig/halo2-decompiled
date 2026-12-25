// @flags /O2 /arch:SSE /Gr
/* Tests a line against the instances of the level's geometry in one cluster. The physics engine casts the
   line through the cluster's tree of instances and calls back for each one whose bounds the line meets. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "havok_contact_queries.h"

#include "instance_marks_storage.h"
#include "collision_cluster_trace.h"
#include "collision_queries.h"

/* The callback of the tree walk. fraction, from the base class, is how much of the line is still of interest:
   the walk leaves out what lies beyond it. */
class c_collision_instance_query : public c_query_callback
{
public:
	virtual void query(s_node *node, s_query_hit const *hit);
	virtual ~c_collision_instance_query() {}
	dword flags;
	dword test_flags;
	point3f const *origin;
	vector3f const *direction;
	bool has_hit;
	s_collision_test_result *hit_output;
};

// Tests the line against the instance of a node, unless this search has tested the instance already.
// A hit shortens the line for the rest of the walk; with query flag 0x10000000 (stop at the first hit) it
// ends the walk.
// @retail 0x244c10
void c_collision_instance_query::query(s_node *node, s_query_hit const *hit)
{
	long candidate_index = node->instance_index;
	if (g_cluster_marks_storage.instance_visit_stamps[(short)candidate_index] != g_cluster_marks_storage.current_instance_stamp)
	{
		s_collision_test_result *result = hit_output;
		g_cluster_marks_storage.instance_visit_stamps[(short)candidate_index] = g_cluster_marks_storage.current_instance_stamp;
		if (collision_trace_instance(candidate_index, flags, test_flags, origin, direction, result))
		{
			if (flags & 0x10000000)
				fraction = 0.f;
			else
				fraction = fraction > ((real *)hit_output)[1] ? ((real *)hit_output)[1] : fraction;
			has_hit = true;
		}
	}
}

#include "havok_bsp_surface_keys.h"
#include "havok_tree_shape.h"
#include "havok_components.h"

#include "collision_instance_markers.h"


/* the ray, as the physics engine takes it: its two ends, and a filter that is not used here */
struct s_havok_shape_ray
{
    hkVector4 first;
    hkVector4 second;
    dword field_20;
    dword filter;
};
struct s_havok_body_placement
{
    hkVector4 previous_position;
    hkVector4 current_position;
    hkTransform transform;
};
struct s_havok_ray_body
{
    c_havok_tree_shape *shape;
    long key;
    s_havok_body_placement *placement;
    long parent;
    long field_10;
    long broadphase_key;
    long broadphase_type;
    long collision_filter;
    long owner;
};

// Tests a line against the instances of the level's geometry in a cluster. Only a hit nearer than the one
// already in the result counts. In the cluster, the long at +0xa8 is above 0 if there is a tree of instances,
// and +0xac is the address of that tree.
// @retail 0x244980
bool collision_trace_cluster_instances(long cluster_index, point3f const *point, vector3f const *vector,
    dword flags, dword test_flags, s_collision_test_result *result)
{
    bool found = false;
    byte *cluster = *(byte **)((byte *)g_loaded_level_section + 0xa0) + cluster_index * 0xb0;
    if (*(long *)(cluster + 0xa8) > 0)
    {
        c_marker_collection cluster_instances((dword)cluster, (dword)g_loaded_level_section);
        c_havok_tree_shape tree_shape((c_havok_reference_counted *)&cluster_instances, *(long *)(cluster + 0xac));
        point3f end;
        s_havok_body_placement placement;
        s_havok_shape_ray ray;
        s_havok_ray_body body;
        ray.filter = 0;
        body.parent = 0;
        body.key = NONE;
        body.field_10 = 0;
        body.broadphase_type = 0;
        body.broadphase_key = 0;
        body.collision_filter = 0;
        body.owner = 0;
        body.shape = &tree_shape;
        body.placement = &placement;
        c_collision_instance_query callback;
        placement.previous_position.m_quad = _mm_setzero_ps();
        placement.previous_position.m_quad.m128_f32[3] = 1e30f;
        placement.current_position.m_quad = _mm_setzero_ps();
        placement.current_position.m_quad.m128_f32[3] = 1e30f;
        placement.transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
        placement.transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
        placement.transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
        callback.flags = flags;
        callback.test_flags = test_flags;
        callback.origin = point;
        callback.direction = vector;
        callback.has_hit = false;
        callback.hit_output = result;
        callback.fraction = ((real *)result)[1];
        end.x = point->x + vector->i;
        end.y = point->y + vector->j;
        end.z = point->z + vector->k;
        cluster_instances.size_and_flags = 0;
        tree_shape.size_and_flags = 0;
        ray.first.m_quad.m128_f32[0] = point->x;
        ray.first.m_quad.m128_f32[1] = point->y;
        ray.first.m_quad.m128_f32[2] = point->z;
        ray.first.m_quad.m128_f32[3] = 0.0f;
        ray.second.m_quad.m128_f32[0] = end.x;
        ray.second.m_quad.m128_f32[1] = end.y;
        ray.second.m_quad.m128_f32[2] = end.z;
        ray.second.m_quad.m128_f32[3] = 0.0f;
        placement.transform.m_rotation.m_col0.m_quad.m128_f32[0] = 1.0f;
        placement.transform.m_rotation.m_col1.m_quad.m128_f32[1] = 1.0f;
        placement.transform.m_rotation.m_col2.m_quad.m128_f32[2] = 1.0f;
        placement.transform.m_translation.m_quad = _mm_setzero_ps();
        tree_shape.havok_tree_shape_collect_hits(&ray, &body, &callback);
        if (callback.has_hit)
            found = true;
    }
    return found;
}
