// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_03BD00.CPP: the frame drawn again as seen in a horizontal mirror plane */

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include <xtl.h>
#include <string.h>

struct s_render_reset_state;
extern long g_4858b8;
extern byte g_4670bc;

void function_16b10(s_render_reset_state *state);
void function_14bc0(short index, short element, bool use_depth);
void function_14ac0(void);
void function_141590(transform4x3f const *in, transform4x3f *out);
void function_12fa0(bool scaled, byte const *camera, real const *projection, long mode);
void function_3ede0(void);

/* the frame's projection block (0x48568c, 0xc0 bytes): the view transform and its inverse first */
struct s_frame_projection_3bd00
{
	transform4x3f transform;
	transform4x3f inverse;
	byte unknown68[0xc0 - 0x68];
};

/* Draws the frame into target 21 with the view reflected in the plane z = height, cleared to color first, then
   restores the camera, the projection and the render target. */
// @retail 0x3bd00
bool __stdcall function_3bd00(real height, dword color)
{
	long target = g_4858b8;
	g_4670bc = true;
	function_16b10((s_render_reset_state *)g_485b48);
	s_frame_projection_3bd00 saved_projection = *(s_frame_projection_3bd00 const *)g_48568c;
	s_frame_projection_3bd00 projection = saved_projection;
	s_frame_camera saved_camera = g_485618;
	s_frame_camera camera = saved_camera;
	g_4858b8 = 21;
	function_14bc0(21, 0, false);
	if (g_485607 && !g_4858b8)
		function_14ac0();
	D3DDevice_Clear(0, NULL, 0xf0, color, 1.0f, 0);
	/* the viewport rectangle: its x range, then its y range */
	camera.field_32 = 0;
	camera.field_36 = 512;
	camera.field_30 = 0;
	camera.field_34 = 256;
	projection.transform.up.i = 0.0f - projection.transform.up.i;
	projection.transform.up.j = 0.0f - projection.transform.up.j;
	projection.transform.up.k = 0.0f - projection.transform.up.k;
	projection.transform.position.z = height * 2.0f - projection.transform.position.z;
	function_141590(&projection.transform, &projection.inverse);
	function_12fa0(false, (byte const *)&camera, (real const *)&projection, 21);
	function_3ede0();
	function_14bc0((short)target, 0, true);
	g_485618 = saved_camera;
	memcpy(g_48568c, &saved_projection, sizeof(saved_projection));
	g_4858b8 = target;
	function_12fa0(false, (byte const *)&saved_camera, (real const *)&saved_projection, target);
	return true;
}
