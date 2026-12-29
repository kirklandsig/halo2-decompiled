/* Reading a capsule back into its physics description. */

#ifndef HAVOK_CAPSULE_TYPE_GET_DESCRIPTION_H
#define HAVOK_CAPSULE_TYPE_GET_DESCRIPTION_H

class c_havok_capsule_description_view;
struct s_havok_capsule_values;

/* Copies the user value, the shape's radius and both endpoints, including the radius in the
   fourth component of each. havok_capsule_type_set_description sets the endpoint radii but
   leaves the shape's radius unchanged, so they can differ. */
void __cdecl havok_capsule_type_get_description(
	c_havok_capsule_description_view const *capsule, s_havok_capsule_values *description);

#endif
