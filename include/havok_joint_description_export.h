/* Hinge and ragdoll joints export their current pivots, axes and limits for the game to save. */

#ifndef HAVOK_JOINT_DESCRIPTION_EXPORT_H
#define HAVOK_JOINT_DESCRIPTION_EXPORT_H

class c_havok_ragdoll;
struct s_havok_ragdoll_description;
class c_havok_limited_hinge;
struct s_havok_limited_hinge_description;
class c_havok_hinge;
struct s_havok_hinge_description;
struct s_havok_joint_class_record;

void __cdecl havok_ragdoll_export_description(
	c_havok_ragdoll const *object, s_havok_ragdoll_description *description);
void __cdecl havok_limited_hinge_export(
	c_havok_limited_hinge const *object, s_havok_limited_hinge_description *description);
void __cdecl havok_hinge_export_description(
	c_havok_hinge const *object, s_havok_hinge_description *description);

extern s_havok_joint_class_record g_havok_ragdoll_type;
extern s_havok_joint_class_record g_havok_limited_hinge_type;
extern s_havok_joint_class_record g_havok_hinge_type;

#endif
