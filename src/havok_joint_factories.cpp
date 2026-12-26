// @flags /O2 /GL- /GX
// These factories build ball and socket joints, springs and sliders from component snapshots.
#include "havok_joint_types.h"
#include "havok_joint_factories.h"

enum
{
	k_type_descriptor_size = 0x28
};

// Each registration record occupies 0x28 bytes. The motion deactivator's record lies between
// the ball and socket record and the spring record.
struct s_havok_joint_factory_descriptor
{
	unsigned char opaque[k_type_descriptor_size];
};

s_havok_joint_factory_descriptor g_havok_ball_socket_type;
s_havok_joint_factory_descriptor g_havok_spring_type;
s_havok_joint_factory_descriptor g_havok_prismatic_type;

// @retail 0x3140b0
void *c_havok_ball_socket::get_type_descriptor()
{
	return &g_havok_ball_socket_type;
}

// @retail 0x314850
void *c_havok_spring::get_type_descriptor()
{
	return &g_havok_spring_type;
}

// @retail 0x314ba0
void *c_havok_prismatic::get_type_descriptor()
{
	return &g_havok_prismatic_type;
}

// @retail 0x3140e0
c_havok_ball_socket *__cdecl havok_ball_socket_create(s_havok_ball_socket_description const *description)
{
	return new c_havok_ball_socket(description);
}

// The spring uses the distance in the snapshot as its rest length.
// @retail 0x314880
c_havok_spring *__cdecl havok_spring_create(s_havok_spring_description const *description)
{
	return new c_havok_spring(description);
}

// The slider frame sets the direction of travel for the limits and friction.
// @retail 0x314c20
c_havok_prismatic *__cdecl havok_prismatic_joint_create(s_havok_prismatic_description const *description)
{
	return new c_havok_prismatic(description);
}
