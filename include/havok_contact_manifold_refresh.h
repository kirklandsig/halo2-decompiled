/* As bodies move, saved contact points can separate or slide past each other. */

#ifndef HAVOK_CONTACT_MANIFOLD_REFRESH_H
#define HAVOK_CONTACT_MANIFOLD_REFRESH_H

struct s_havok_manifold_body;
struct s_havok_manifold_refresh_input;
struct s_havok_manifold_contact;
struct s_havok_world_contact_list;
class c_havok_contact_id_owner;

/* Appends the weighted world point when the signed separation lies strictly between minimum_distance
   and the input distance and tangential movement is below the slide limit. Releases other IDs and
   fills each vacated slot with the last contact. */
void __cdecl havok_contact_manifold_refresh(
	s_havok_manifold_body const *body_a, s_havok_manifold_body const *body_b,
	s_havok_manifold_refresh_input const *input, float minimum_distance, s_havok_manifold_contact *contacts,
	int *count, s_havok_world_contact_list **out_list, c_havok_contact_id_owner *ids);

#endif
