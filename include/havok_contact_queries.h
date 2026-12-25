/* Vehicle ground forces use one result per contact sphere. The fraction field in a batch
   holds the contact distance plus the sphere radius. A ray callback uses a fraction of the ray. */

#ifndef HAVOK_CONTACT_QUERIES_H
#define HAVOK_CONTACT_QUERIES_H

#include "base_definitions.h"
#include "query_node.h"
#include "real_math_types.h"
#include "impacts.h"

struct s_query_hit;

class c_query_callback
{
public:
	virtual void query(s_node *node, s_query_hit const *hit) = 0;
	virtual ~c_query_callback() {}
	real fraction;
};

struct s_query_batch_result
{
	bool found;
	byte unknown01[3];
	real fraction;
	c_surface_material_index material;
	byte unknown0a[2];
	point3f position;
	vector3f normal;
	long index;
	long other_index;
	bool has_surface_velocity;
	byte unknown2d[3];
	vector3f surface_vector;
};

/* Finds the nearest ground contact for each vehicle sphere. The upward component of the contact normal
   must exceed the slope threshold in minimum_normal_z. */
void __stdcall havok_component_query_ground_contacts(
	long component_index, real minimum_normal_z, s_query_batch_result *results, long count);

/* Tests every pair of bodies and keeps the smallest signed separation. The contact point lies on body B,
   so moving along the normal by that separation gives the point on A. */
bool __stdcall havok_components_find_closest_points(
	long component_a, long component_b, point3f *a, point3f *b, real *distance);

#endif
