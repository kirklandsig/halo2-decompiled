// @flags /O2 /GL- /GX
#include "constraint_helpers_314090.h"

// Opaque registration records have a 0x28-byte stride in this type group.
struct s_havok_joint_factory_descriptor { unsigned char opaque[0x28]; };
s_havok_joint_factory_descriptor g_havok_ball_socket_type, g_havok_spring_type, g_havok_prismatic_type;

// @retail 0x3140b0
void *c_havok_ball_socket::v3() { return &g_havok_ball_socket_type; }
// @retail 0x314850
void *c_havok_spring::v3() { return &g_havok_spring_type; }
// @retail 0x314ba0
void *c_havok_prismatic::v3() { return &g_havok_prismatic_type; }

// Constructs a ball and socket joint from its body and pivot settings.
// @retail 0x3140e0
c_havok_ball_socket *__cdecl havok_ball_socket_create(c_component_joint_snapshot_4 const *description)
{
	return new c_havok_ball_socket(description);
}
// Constructs a spring constraint from its pivots and rest length.
// @retail 0x314880
c_havok_spring *__cdecl havok_spring_create(c_component_joint_snapshot_3 const *description)
{
	return new c_havok_spring(description);
}
// Constructs a prismatic joint with the specified frame, direction, travel limits and friction.
// @retail 0x314c20
c_havok_prismatic *__cdecl havok_prismatic_joint_create(c_component_joint_snapshot_5 const *description)
{
	return new c_havok_prismatic(description);
}
