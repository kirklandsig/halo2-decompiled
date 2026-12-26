/* Reading a capsule back into its physics description. */

#ifndef HAVOK_CAPSULE_TYPE_GET_DESCRIPTION_H
#define HAVOK_CAPSULE_TYPE_GET_DESCRIPTION_H

class c_havok_capsule_source_view;
struct s_havok_capsule_values;

/* Copies the user value, the radius and both end points of a capsule into a description. */
void __cdecl havok_capsule_type_get_description(
	c_havok_capsule_source_view const *capsule, s_havok_capsule_values *description);

#endif
