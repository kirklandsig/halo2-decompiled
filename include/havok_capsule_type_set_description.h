/* Setting a capsule from a description. */

#ifndef HAVOK_CAPSULE_TYPE_SET_DESCRIPTION_H
#define HAVOK_CAPSULE_TYPE_SET_DESCRIPTION_H

class c_havok_capsule_description_view;
struct s_havok_capsule_values;

/* Sets the user value and both endpoints. Each endpoint takes the supplied radius in its fourth
   component. The shape's separate radius stays unchanged. */
void __cdecl havok_capsule_type_set_description(
	c_havok_capsule_description_view *capsule, s_havok_capsule_values const *description);

#endif
