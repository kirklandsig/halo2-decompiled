#include "base_definitions.h"
#include "real_math_types.h"
#include "havok_contact_queries.h"

// @flags /O2 /arch:SSE /Gr

struct s_collision_test_result;
bool collision_trace_instance(long arg_0, dword arg_1, dword arg_2, point3f const *arg_3,
	vector3f const *arg_4, s_collision_test_result *arg_5);
#include "instance_marks_storage.h"

class c_collision_instance_query : public c_query_callback
{
public:
	virtual void query(s_node *arg_0, s_query_hit const *arg_1);
	virtual ~c_collision_instance_query() {}
	dword field_08;
	dword field_0c;
	point3f const *field_10;
	vector3f const *field_14;
	bool field_18;
	s_collision_test_result *field_1c;
};

// @retail 0x244c10
void c_collision_instance_query::query(s_node *arg_0, s_query_hit const *arg_1)
{
	long local_0 = arg_0->field_04;
	if (g_cluster_marks_storage.field_810[(short)local_0] != g_cluster_marks_storage.field_80c)
	{
		s_collision_test_result *local_1 = field_1c;
		g_cluster_marks_storage.field_810[(short)local_0] = g_cluster_marks_storage.field_80c;
		if (collision_trace_instance(local_0, field_08, field_0c, field_10, field_14, local_1))
		{
			if (field_08 & 0x10000000)
				fraction = 0.f;
			else
				fraction = fraction > ((real *)field_1c)[1] ? ((real *)field_1c)[1] : fraction;
			field_18 = true;
		}
	}
}

#include "havok_bsp_surface_keys.h"
#include "havok_tree_shape.h"
#include "havok_components.h"

#include "collision_instance_markers.h"

typedef c_marker_collection c_marker_object;

struct s_havok_shape_ray
{
    hkVector4 first;
    hkVector4 second;
    dword field_20;
    dword field_24;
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
    long field_0c;
    long field_10;
    long field_14;
    long field_18;
    long field_1c;
    long field_20;
};

// Tests a line against geometry instances in a cluster and updates the collision result on a hit.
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
        ray.field_24 = 0;
        output.field_0c = 0;
        output.index = NONE;
        output.field_10 = 0;
        output.field_18 = 0;
        output.field_14 = 0;
        output.field_1c = 0;
        output.field_20 = 0;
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
        callback.field_08 = flags;
        callback.field_0c = test_flags;
        callback.field_10 = point;
        callback.field_14 = vector;
        callback.field_18 = false;
        callback.field_1c = result;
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
        if (callback.field_18)
            found = true;
    }
    return found;
}
