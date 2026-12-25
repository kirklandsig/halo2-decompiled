/* Joint descriptions carry settings between stored data and live constraints. */

#ifndef HAVOK_JOINT_AND_DEACTIVATOR_SETTINGS_H
#define HAVOK_JOINT_AND_DEACTIVATOR_SETTINGS_H

class c_havok_ball_socket;
struct c_component_joint_snapshot_4;
class c_havok_motion_deactivator;
struct s_havok_deactivation_settings;
class c_havok_spring;
struct c_component_joint_snapshot_3;
class c_havok_prismatic;
struct c_component_joint_snapshot_5;

/* These callbacks transfer settings between live objects and their serialized descriptions. */
void __cdecl havok_ball_socket_export(c_havok_ball_socket *object, c_component_joint_snapshot_4 *description);

void __cdecl havok_ball_socket_import(
	c_havok_ball_socket *object, c_component_joint_snapshot_4 const *description);
void __cdecl havok_deactivator_export_settings(
	c_havok_motion_deactivator *object, s_havok_deactivation_settings *description);
void __cdecl havok_deactivator_import_settings(
	c_havok_motion_deactivator *object, s_havok_deactivation_settings const *description);
void __cdecl havok_spring_export_description(c_havok_spring *object, c_component_joint_snapshot_3 *description);
void __cdecl havok_spring_import_description(
	c_havok_spring *object, c_component_joint_snapshot_3 const *description);
void __cdecl havok_prismatic_export_description(
	c_havok_prismatic *object, c_component_joint_snapshot_5 *description);
void __cdecl havok_prismatic_import_description(
	c_havok_prismatic *object, c_component_joint_snapshot_5 const *description);

#endif
