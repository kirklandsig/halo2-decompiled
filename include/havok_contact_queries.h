/* Vehicle ground forces use one result per contact sphere. The fraction field in a batch
   holds the contact distance plus the sphere radius. A ray callback uses a fraction of the ray. */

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
