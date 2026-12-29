/* Reading a capsule back into its physics description. */

#ifndef PHYSLIB_CAPSULE_TYPE_GET_DESCRIPTION_H
#define PHYSLIB_CAPSULE_TYPE_GET_DESCRIPTION_H

class c_physlib_capsule_description_view;
struct s_physlib_capsule_values;

/* Copies the user value, the shape's radius and both endpoints, including the radius in the
   fourth component of each. physlib_capsule_type_set_description sets the endpoint radii but
   leaves the shape's radius unchanged, so they can differ. */
void __cdecl physlib_capsule_type_get_description(
	c_physlib_capsule_description_view const *capsule, s_physlib_capsule_values *description);

#endif
