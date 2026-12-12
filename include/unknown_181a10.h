/* UNKNOWN_181A10.H: batch contact query result shared with src/unknown_206090.cpp */

#ifndef UNKNOWN_181A10_H
#define UNKNOWN_181A10_H

#include "query_node.h"
#include "unknown_0259d0.h"
#include "impacts.h"

struct s_query_hit;

class c_query_callback
{
public:
	virtual void query(s_node *node, s_query_hit const *hit) = 0;
	virtual ~c_query_callback() {}
	union { real fraction; real field_04; };
};

struct s_query_batch_result
{
	bool found;
	byte unknown01[3];
	real fraction;
	c_type_47f957 material;
	byte unknown0a[2];
	point3f position;
	vector3f normal;
	long index;
	long other_index;
	bool flag2c;
	byte unknown2d[3];
	vector3f surface_vector;
};

#endif
