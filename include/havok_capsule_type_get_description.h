/* Copying the description of a capsule out. */

#ifndef HAVOK_CAPSULE_TYPE_GET_DESCRIPTION_H
#define HAVOK_CAPSULE_TYPE_GET_DESCRIPTION_H

class c_havok_capsule_source_view;
struct s_havok_capsule_values;

/* Copies the user value, the radius and both end points of a capsule into a description. */
void __cdecl havok_capsule_type_get_description(
	c_havok_capsule_source_view const *object, s_havok_capsule_values *out);

#endif
