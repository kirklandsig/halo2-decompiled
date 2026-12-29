/* Adds a contact to the manifold, the set of up to four points that a pair of bodies keeps between steps.
   The new contact, called the candidate, updates a nearby saved point or goes to the owner for a new ID.
   The owner is the pair's contact manager. It can reject the candidate. */

#ifndef PHYSLIB_CONTACT_MANIFOLD_INSERTION_H
#define PHYSLIB_CONTACT_MANIFOLD_INSERTION_H

struct s_physlib_convex_contact_candidate;
class c_physlib_manifold_contact_owner;
struct s_physlib_contact_manifold_point;

/* Updates a matching point in the manifold or asks the owner for a new ID.
   Reads both bodies as s_physlib_convex_query_body and input as s_physlib_collision_input_fields.
   Among points whose normals differ by a vector shorter than 0.1, the nearest keeps its ID
   if the distance in body A's local space is strictly below contact_merge_distance in the input's settings.
   Rejection leaves the saved points alone. A fifth accepted point triggers reduction
   back to four or fewer. */
void __cdecl physlib_contact_manifold_insert(
	void const *body_a, void const *body_b, void const *input, s_physlib_convex_contact_candidate const *candidate,
	c_physlib_manifold_contact_owner *owner, s_physlib_contact_manifold_point *points, int *count);

#endif
