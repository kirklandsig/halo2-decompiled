/* These factories build ball and socket joints, springs and sliders from component snapshots. */

#ifndef HAVOK_JOINT_FACTORIES_H
#define HAVOK_JOINT_FACTORIES_H

#include "havok_type_descriptor_storage.h"

class c_havok_ball_socket;
struct s_havok_ball_socket_description;
class c_havok_spring;
struct s_havok_spring_description;
class c_havok_prismatic;
struct s_havok_prismatic_description;

/* The type registry fills these records at startup. */
extern s_havok_type_descriptor_storage g_havok_ball_socket_type;
extern s_havok_type_descriptor_storage g_havok_spring_type;
extern s_havok_type_descriptor_storage g_havok_prismatic_type;

c_havok_ball_socket *__cdecl havok_ball_socket_create(s_havok_ball_socket_description const *description);

/* Use description->length as the rest length, regardless of the current distance between the pivots. */
c_havok_spring *__cdecl havok_spring_create(s_havok_spring_description const *description);

/* The slider frame sets the direction of travel for the limits and friction. */
c_havok_prismatic *__cdecl havok_prismatic_joint_create(s_havok_prismatic_description const *description);

#endif
