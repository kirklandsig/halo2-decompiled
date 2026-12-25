/* Setting a capsule from a description. */

#ifndef HAVOK_CAPSULE_TYPE_SET_DESCRIPTION_H
#define HAVOK_CAPSULE_TYPE_SET_DESCRIPTION_H

class c_havok_capsule_target_view;
struct s_havok_capsule_input;

/* Sets the user value and both end points. The radius goes only into the fourth term of each end point,
   not into the shape's own radius. */
void __cdecl havok_capsule_type_set_description(
	c_havok_capsule_target_view *object, s_havok_capsule_input const *description);

#endif
