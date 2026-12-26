/* Looking up the main rigid body of an object's physics component. */

#ifndef HAVOK_COMPONENT_MAIN_BODY_H
#define HAVOK_COMPONENT_MAIN_BODY_H

struct s_small_index;

/* An index outside the component's rigid body array counts as NONE. */
short __fastcall havok_component_main_body_index(const s_small_index *component);

#endif
