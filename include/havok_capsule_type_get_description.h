/* Reading a capsule back into its physics description. */

#ifndef HAVOK_CAPSULE_TYPE_GET_DESCRIPTION_H
#define HAVOK_CAPSULE_TYPE_GET_DESCRIPTION_H

class c_havok_capsule_description_view;
struct s_havok_capsule_values;

/* Copies the user value, the shape's separate radius and all four components of each endpoint.
   After havok_capsule_type_set_description the endpoint radii can differ from the shape's radius. */
void __cdecl havok_capsule_type_get_description(
	c_havok_capsule_description_view const *capsule, s_havok_capsule_values *description);

#endif
