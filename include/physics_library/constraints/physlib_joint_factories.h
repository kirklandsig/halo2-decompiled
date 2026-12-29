/* This header declares the factories and type descriptors for ball and socket joints, springs and sliders.
   Each factory creates a joint from its description. */

#ifndef PHYSLIB_JOINT_FACTORIES_H
#define PHYSLIB_JOINT_FACTORIES_H

#include "physlib_type_descriptor_storage.h"

class c_physlib_ball_socket;
struct s_physlib_ball_socket_description;
class c_physlib_spring;
struct s_physlib_spring_description;
class c_physlib_prismatic;
struct s_physlib_prismatic_description;

/* physlib_class_descriptors.cpp builds these type descriptors in place at startup and destroys them at exit. */
extern s_physlib_type_descriptor_storage g_physlib_ball_socket_type;
extern s_physlib_type_descriptor_storage g_physlib_spring_type;
extern s_physlib_type_descriptor_storage g_physlib_prismatic_type;

c_physlib_ball_socket *__cdecl physlib_ball_socket_create(s_physlib_ball_socket_description const *description);

/* Create a spring with description->rest_length regardless of the current distance between the pivots. */
c_physlib_spring *__cdecl physlib_spring_create(s_physlib_spring_description const *description);

/* Create a slider from the supplied description.
   Travel limits and friction act along body B's travel axis. */
c_physlib_prismatic *__cdecl physlib_prismatic_joint_create(s_physlib_prismatic_description const *description);

#endif
