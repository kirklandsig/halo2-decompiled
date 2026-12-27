/* A candidate updates a nearby point in the pair's saved contacts or goes to the owner
   for a new ID. The owner can reject it. */

#ifndef HAVOK_CONTACT_MANIFOLD_INSERTION_H
#define HAVOK_CONTACT_MANIFOLD_INSERTION_H

struct s_havok_convex_contact_candidate;
class c_havok_manifold_contact_owner;
struct s_havok_contact_manifold_point;

/* Updates a matching point in the manifold or asks the owner for a new ID.
   Among points whose normals differ by a vector shorter than 0.1, the nearest keeps its ID
   if the distance in body A's local space is strictly below the position tolerance.
   Rejection leaves the saved points alone. A fifth accepted point triggers reduction
   back to four or fewer. */
void __cdecl havok_contact_manifold_insert(
	void const *body_a, void const *body_b, void const *input, s_havok_convex_contact_candidate const *candidate,
	c_havok_manifold_contact_owner *owner, s_havok_contact_manifold_point *points, int *count);

#endif
