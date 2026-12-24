// @flags /O2 /arch:SSE /Gr
/* Tests a line against the instances of the level's geometry in one cluster. The physics engine casts the
   line through the cluster's tree of instances and calls back for each one whose bounds the line meets. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "havok_contact_queries.h"

struct s_collision_test_result;
bool collision_trace_instance(long instance_index, dword flags, dword test_flags, point3f const *point,
	vector3f const *vector, s_collision_test_result *collision);
#include "instance_marks_storage.h"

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

typedef c_marker_collection c_marker_object;

/* the ray, as the physics engine takes it: its two ends, and a filter that is not used here */
struct s_havok_shape_ray
{
    hkVector4 first;
    hkVector4 second;
    dword field_20;
    dword filter;
};
struct s_havok_ray_workspace
{
    hkVector4 minimum;
    hkVector4 maximum;
    hkTransform transform;
};
struct s_havok_ray_context
{
    c_shape_library_base_a *shape;
    long index;
    s_havok_ray_workspace *workspace;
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
        c_marker_object reference((dword)cluster, (dword)g_loaded_level_section);
        c_shape_library_base_a query((c_havok_reference_counted *)&reference, *(long *)(cluster + 0xac));
        point3f end;
        s_havok_ray_workspace workspace;
        s_havok_shape_ray ray;
        s_havok_ray_context output;
        ray.filter = 0;
        output.parent = 0;
        output.index = NONE;
        output.field_10 = 0;
        output.broadphase_type = 0;
        output.broadphase_key = 0;
        output.collision_filter = 0;
        output.owner = 0;
        output.shape = &query;
        output.workspace = &workspace;
        c_collision_instance_query callback;
        workspace.minimum.m_quad = _mm_setzero_ps();
        workspace.minimum.m_quad.m128_f32[3] = 1e30f;
        workspace.maximum.m_quad = _mm_setzero_ps();
        workspace.maximum.m_quad.m128_f32[3] = 1e30f;
        workspace.transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
        workspace.transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
        workspace.transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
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
        reference.flags = 0;
        query.flags = 0;
        ray.first.m_quad.m128_f32[0] = point->x;
        ray.first.m_quad.m128_f32[1] = point->y;
        ray.first.m_quad.m128_f32[2] = point->z;
        ray.first.m_quad.m128_f32[3] = 0.0f;
        ray.second.m_quad.m128_f32[0] = end.x;
        ray.second.m_quad.m128_f32[1] = end.y;
        ray.second.m_quad.m128_f32[2] = end.z;
        ray.second.m_quad.m128_f32[3] = 0.0f;
        workspace.transform.m_rotation.m_col0.m_quad.m128_f32[0] = 1.0f;
        workspace.transform.m_rotation.m_col1.m_quad.m128_f32[1] = 1.0f;
        workspace.transform.m_rotation.m_col2.m_quad.m128_f32[2] = 1.0f;
        workspace.transform.m_translation.m_quad = _mm_setzero_ps();
        query.havok_tree_shape_collect_hits(&ray, &output, &callback);
        if (callback.has_hit)
            found = true;
    }
    return found;
}
