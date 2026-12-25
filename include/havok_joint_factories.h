/* These factories build ball and socket joints, springs and sliders from component snapshots. */

#ifndef HAVOK_JOINT_FACTORIES_H
#define HAVOK_JOINT_FACTORIES_H

class c_havok_ball_socket;
struct c_component_joint_snapshot_4;
class c_havok_spring;
struct c_component_joint_snapshot_3;
class c_havok_prismatic;
struct c_component_joint_snapshot_5;
struct s_havok_joint_factory_descriptor;

c_havok_ball_socket *__cdecl havok_ball_socket_create(c_component_joint_snapshot_4 const *description);

/* The spring uses the distance in the snapshot as its rest length. */
c_havok_spring *__cdecl havok_spring_create(c_component_joint_snapshot_3 const *description);

/* The slider frame sets the direction of travel for the limits and friction. */
c_havok_prismatic *__cdecl havok_prismatic_joint_create(c_component_joint_snapshot_5 const *description);

extern s_havok_joint_factory_descriptor g_havok_ball_socket_type;
extern s_havok_joint_factory_descriptor g_havok_spring_type;
extern s_havok_joint_factory_descriptor g_havok_prismatic_type;

#endif
