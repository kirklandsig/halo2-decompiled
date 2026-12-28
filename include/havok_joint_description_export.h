/* Declares the physics type descriptors and description export callbacks for hinge, limited hinge and ragdoll joints.
   Each export saves the bodies, priority, pivots and axes. Ragdolls and limited hinges also save limits and friction. */

#ifndef HAVOK_JOINT_DESCRIPTION_EXPORT_H
#define HAVOK_JOINT_DESCRIPTION_EXPORT_H

#include "havok_type_descriptor_storage.h"

class c_havok_ragdoll;
struct s_havok_ragdoll_description;
class c_havok_limited_hinge;
struct s_havok_limited_hinge_description;
class c_havok_hinge;
struct s_havok_hinge_description;

/* havok_class_descriptors.cpp builds these type descriptors in place at startup and destroys them at exit. */
extern s_havok_type_descriptor_storage g_havok_ragdoll_type;
extern s_havok_type_descriptor_storage g_havok_limited_hinge_type;
extern s_havok_type_descriptor_storage g_havok_hinge_type;

void __cdecl havok_ragdoll_export_description(
	c_havok_ragdoll const *object, s_havok_ragdoll_description *description);
void __cdecl havok_limited_hinge_export(
	c_havok_limited_hinge const *object, s_havok_limited_hinge_description *description);
void __cdecl havok_hinge_export_description(
	c_havok_hinge const *object, s_havok_hinge_description *description);

#endif
