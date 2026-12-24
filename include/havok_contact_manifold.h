// A manifold keeps up to four contacts for a pair of bodies.
// The owner assigns each contact an ID and takes it back when the contact ends.

#ifndef HAVOK_CONTACT_MANIFOLD_H
#define HAVOK_CONTACT_MANIFOLD_H
#include <xmmintrin.h>

// The first local point carries the interpolation weight. The field named normal holds
// the second local point and the ID. The last vector holds the normal and separation.
struct s_havok_contact_manifold_point
{
	__m128 position;
	union
	{
		__m128 normal;
		struct
		{
			float normal_xyz[3];
			unsigned short id;
		};
		struct
		{
			float other_xyz[3];
			unsigned long id_and_flags;
		};
	};
	__m128 normal_and_distance;
};

// The owner receives a world point with the separation in its fourth component.
struct s_havok_manifold_contact_request
{
	__m128 position;
	__m128 normal;
	char unknown20[0x10];
};

class c_havok_manifold_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_manifold_contact_request *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

class c_havok_single_contact_owner;

// Returns all IDs to the owner and empties the manifold.
void __cdecl havok_contact_manifold_clear(s_havok_contact_manifold_point *entries, int *count, c_havok_single_contact_owner *owner);

// Returns the number of contacts left after reducing five points to at most four.
int __cdecl havok_contact_manifold_reduce(s_havok_contact_manifold_point **points, void *body_a, void *body_b, c_havok_manifold_contact_owner *owner);

#endif
