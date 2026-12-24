#ifndef HAVOK_CONTACT_MANIFOLD_H
#define HAVOK_CONTACT_MANIFOLD_H
// Havok (third-party physics library): a pair's kept contact points, at most
// four, each a point in the first body's frame, a point in the second's with
// the contact's id in its fourth term, and the normal; and the owner that
// hands the ids out and takes them back.
#include <xmmintrin.h>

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

// a contact handed to the owner: its point, with the separation in the
// fourth term, and its normal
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

// Returns every saved contact ID to its owner, emptying the array.
class c_havok_single_contact_owner;
void __cdecl havok_contact_manifold_clear(s_havok_contact_manifold_point *entries, int *count, c_havok_single_contact_owner *owner);

// cuts five points down to four, handing the dropped one's id back; returns
// the count left
int __cdecl havok_contact_manifold_reduce(s_havok_contact_manifold_point **points, void *arg_1, void *arg_2, c_havok_manifold_contact_owner *owner);

#endif
