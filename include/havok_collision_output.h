#ifndef HAVOK_COLLISION_OUTPUT_H
#define HAVOK_COLLISION_OUTPUT_H

#include <xmmintrin.h>

struct s_havok_agent_contact_point
{
	__m128 position;
	__m128 normal;
	long unknown20[4];
};

struct s_havok_agent_contact_points
{
	s_havok_agent_contact_point *data;
	long count;
};

struct s_havok_collision_output
{
	s_havok_agent_contact_points *points;
};

#endif
