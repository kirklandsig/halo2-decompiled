// @flags /O2 /GL- /GX
// This file creates ball and socket joints, springs and sliders from their descriptions.
// It also provides the type descriptor for each kind of joint.
#include "physlib_joint_types.h"
#include "physlib_joint_factories.h"

s_physlib_type_descriptor_storage g_physlib_ball_socket_type;
s_physlib_type_descriptor_storage g_physlib_spring_type;
s_physlib_type_descriptor_storage g_physlib_prismatic_type;

// @retail 0x3140b0
void *c_physlib_ball_socket::get_type_descriptor()
{
	return &g_physlib_ball_socket_type;
}

// @retail 0x314850
void *c_physlib_spring::get_type_descriptor()
{
	return &g_physlib_spring_type;
}

// @retail 0x314ba0
void *c_physlib_prismatic::get_type_descriptor()
{
	return &g_physlib_prismatic_type;
}

// @retail 0x3140e0
c_physlib_ball_socket *__cdecl physlib_ball_socket_create(s_physlib_ball_socket_description const *description)
{
	return new c_physlib_ball_socket(description);
}

// Create a spring with the rest length supplied in the description.
// The current distance between the pivots does not change that length.
// @retail 0x314880
c_physlib_spring *__cdecl physlib_spring_create(s_physlib_spring_description const *description)
{
	return new c_physlib_spring(description);
}

// Create a slider from the supplied description.
// Travel limits and friction act along body B's travel axis.
// @retail 0x314c20
c_physlib_prismatic *__cdecl physlib_prismatic_joint_create(s_physlib_prismatic_description const *description)
{
	return new c_physlib_prismatic(description);
}
