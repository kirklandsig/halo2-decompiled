/* Collision agents append contacts to a shared list. An agent that swaps the two shapes reverses
   the normals of just the points it added. */

#ifndef PHYSLIB_COLLISION_OUTPUT_H
#define PHYSLIB_COLLISION_OUTPUT_H

#include <xmmintrin.h>

/* A point in the output list. The fourth lane of the position holds the signed separation.
   Negative values mean the shapes overlap. The normal points from the second shape to the first.
   The agent for a sphere and a capsule fills the point through its own view,
   s_physlib_sphere_capsule_kept_contact. That view wraps
   the normal to scale it to unit length before handing the point to the contact manager. */
struct s_physlib_agent_contact_point
{
	union
	{
		__m128 position;
		float position_and_distance[4];
	};
	__m128 normal;
	unsigned short id; // Assigned by the contact manager when it accepts the point
	unsigned char pad22[0xe];
};

/* The shared list of contact points. This view has only the data and count of the growable array in
   physlib_sphere_triangle_contacts.cpp, which is all that swapping a pair needs.
   The count on entry tells the agent where its own contacts start. */
struct s_physlib_agent_contact_points
{
	s_physlib_agent_contact_point *data;
	long count;
};

/* The caller passes the same list through each child query. */
struct s_physlib_collision_output
{
	s_physlib_agent_contact_points *points;
};

#endif
