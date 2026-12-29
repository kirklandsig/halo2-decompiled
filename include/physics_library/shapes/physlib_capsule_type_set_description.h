/* Setting a capsule from a description. */

#ifndef PHYSLIB_CAPSULE_TYPE_SET_DESCRIPTION_H
#define PHYSLIB_CAPSULE_TYPE_SET_DESCRIPTION_H

class c_physlib_capsule_description_view;
struct s_physlib_capsule_values;

/* Sets the user value and both endpoints. Each endpoint takes the supplied radius in its fourth
   component. The shape's separate radius stays unchanged. */
void __cdecl physlib_capsule_type_set_description(
	c_physlib_capsule_description_view *capsule, s_physlib_capsule_values const *description);

#endif
