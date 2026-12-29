/* Declares the physics type descriptors and description export callbacks for hinge, limited hinge and ragdoll joints.
   Each export saves the bodies, priority, pivots and axes. Ragdolls and limited hinges also save limits and friction. */

#ifndef PHYSLIB_JOINT_DESCRIPTION_EXPORT_H
#define PHYSLIB_JOINT_DESCRIPTION_EXPORT_H

#include "physlib_type_descriptor_storage.h"

class c_physlib_ragdoll;
struct s_physlib_ragdoll_description;
class c_physlib_limited_hinge;
struct s_physlib_limited_hinge_description;
class c_physlib_hinge;
struct s_physlib_hinge_description;

/* physlib_class_descriptors.cpp builds these type descriptors in place at startup and destroys them at exit. */
extern s_physlib_type_descriptor_storage g_physlib_ragdoll_type;
extern s_physlib_type_descriptor_storage g_physlib_limited_hinge_type;
extern s_physlib_type_descriptor_storage g_physlib_hinge_type;

void __cdecl physlib_ragdoll_export_description(
	c_physlib_ragdoll const *object, s_physlib_ragdoll_description *description);
void __cdecl physlib_limited_hinge_export(
	c_physlib_limited_hinge const *object, s_physlib_limited_hinge_description *description);
void __cdecl physlib_hinge_export_description(
	c_physlib_hinge const *object, s_physlib_hinge_description *description);

#endif
