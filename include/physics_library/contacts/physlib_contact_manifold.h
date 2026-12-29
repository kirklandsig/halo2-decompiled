/* A contact manifold is the set of up to four contacts a pair of bodies keeps between steps.
   The owner assigns an ID to each accepted point and takes it back when the contact ends. */

#ifndef PHYSLIB_CONTACT_MANIFOLD_H
#define PHYSLIB_CONTACT_MANIFOLD_H

#include <xmmintrin.h>

enum
{
	k_physlib_contact_coordinates = 3,
	k_physlib_pair_manifold_capacity = 4
};

/* The pair stores each surface point in the local coordinates of its own body. */
struct s_physlib_contact_manifold_point
{
	__m128 local_point_a; // The fourth lane weights the world point from B (0) to A (1)
	union
	{
		__m128 local_point_b;
		struct
		{
			float point_b_coordinates[k_physlib_contact_coordinates];
			unsigned short id;
		};
		struct
		{
			float other_xyz[k_physlib_contact_coordinates];
			unsigned long id_and_float_high_bits; // ID in the low half, high bits keep the float finite
		};
	};
	__m128 normal_and_distance; // World normal and signed separation when the point was last inserted or replaced
};

/* The owner receives a world point with the separation in its fourth component. */
struct s_physlib_manifold_contact_request
{
	__m128 position;
	__m128 normal;
	char unknown20[0x10];
};

/* The pair asks its contact manager for an ID. A return value of 0xffff rejects the point.
   Managers that only report or ignore contacts return zero for every point. */
class c_physlib_manifold_contact_owner
{
public:
	/* This view never calls the contact manager's virtual destructor. */
	virtual void unused_deleting_destructor() {}
	virtual unsigned short add_contact(void const *body_a, void const *body_b,
		void const *input, s_physlib_manifold_contact_request *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

class c_physlib_single_contact_owner;

/* Returns all IDs to the owner and empties the manifold.
   Both owner types are views of the pair's contact manager. */
void __cdecl physlib_contact_manifold_clear(s_physlib_contact_manifold_point *entries, int *count,
	c_physlib_single_contact_owner *owner);

/* Selects up to four of five points by their spread in body A's local space and returns the new count.
   Coincident or collinear points can leave fewer than four. Releases discarded IDs and fills gaps
   from the end. Neither body argument is used. */
int __cdecl physlib_contact_manifold_reduce(s_physlib_contact_manifold_point **points, void *body_a, void *body_b,
	c_physlib_manifold_contact_owner *owner);

#endif
