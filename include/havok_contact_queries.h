/* HAVOK_CONTACT_QUERIES.H: batch contact query result shared with src/vehicle_ground_forces.cpp */

#ifndef HAVOK_CONTACT_QUERIES_H
#define HAVOK_CONTACT_QUERIES_H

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

#endif
