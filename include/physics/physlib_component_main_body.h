/* The main rigid body supplies the object's pose. */

#ifndef PHYSLIB_COMPONENT_MAIN_BODY_H
#define PHYSLIB_COMPONENT_MAIN_BODY_H

struct s_physlib_component;

/* Returns main_rigid_body_index, or NONE if there is none or it falls outside the rigid body array. */
short __fastcall physlib_component_main_body_index(const s_physlib_component *component);

#endif
