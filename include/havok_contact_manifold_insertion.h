/* Each new contact updates a nearby point or gets its own ID. */

#ifndef HAVOK_CONTACT_MANIFOLD_INSERTION_H
#define HAVOK_CONTACT_MANIFOLD_INSERTION_H

struct s_havok_contact_candidate;
class c_havok_manifold_contact_owner;
struct s_havok_contact_manifold_point;

/* Reuses the nearest ID within the position tolerance if the difference between the normals has
   length below 0.1. Otherwise asks for a new ID. Rejection leaves the saved points alone.
   A fifth point triggers reduction back to four or fewer. */
void __cdecl havok_contact_manifold_insert(
	void const *body_a, void const *body_b, void const *input, s_havok_contact_candidate const *candidate,
	c_havok_manifold_contact_owner *owner, s_havok_contact_manifold_point *points, int *count);

#endif
