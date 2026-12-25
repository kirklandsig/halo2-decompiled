/* Each new contact updates a nearby point or gets its own ID. */

#ifndef HAVOK_CONTACT_MANIFOLD_INSERTION_H
#define HAVOK_CONTACT_MANIFOLD_INSERTION_H

struct s_havok_contact_candidate;
class c_havok_manifold_contact_owner;
struct s_havok_contact_manifold_point;

void __cdecl havok_contact_manifold_insert(
	void const *a, void const *b, void const *input, s_havok_contact_candidate const *candidate,
	c_havok_manifold_contact_owner *owner, s_havok_contact_manifold_point *points, int *count);

#endif
