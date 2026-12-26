/* Looking up the main rigid body of an object's physics component. */

#ifndef HAVOK_COMPONENT_MAIN_BODY_H
#define HAVOK_COMPONENT_MAIN_BODY_H

struct s_small_index;

/* s_small_index is a view of s_havok_component. Returns its main_rigid_body_index,
   or NONE if the index falls outside the rigid body array. */
short __fastcall havok_component_main_body_index(const s_small_index *component);

#endif
