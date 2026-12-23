// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_0B7430.CPP: moving an object: its position and orientation are
   set (a position outside the world bounds is refused for an unparented
   object), its physics and partition entries follow. */

#include "unknown_11c920.h"
#include "globals.h"
#include "object_queries.h"

struct s_object_move_view
{
	long definition_index;
	dword flags;
	byte unknown08[0x14 - 8];
	long parent_index;
	byte unknown18[0x64 - 0x18];
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown88[0xd4 - 0x88];
	long havok_component_index;
};

struct s_object_move_header
{
	byte unknown00[8];
	s_object_move_view *object;
};

#define OBJECT_MOVE_GET(index) (((s_object_move_header *)g_4e0300->data)[(index) & 0xffff].object)

void function_b58c0(long index, dword mask);
void __stdcall function_b87b0(long object_index);
void __stdcall function_b8600(long object_index, long location);
void __stdcall function_bd020(long object_index);
void function_1c4a80(long object_index, bool position_unchanged, bool force);

// Retail calls this function out of line at six sites (0xb75a0, 0xb8ee0, 0xb92d0, 0xb93b0, 0xbc5e0 and, inside the copy
// of 0xb75a0 the link expands there, 0x275380) and expands it in 0xe24f0 and 0x1e55d0. Built like its callers (no /Ob1),
// the link makes the same choices once 0x275380 calls 0xb75a0. The file holds only this function.
// Enabled, it adds the edge b7430 -> 1c4a80 -> 1d3fc0 to the link's call-graph walk. It is kept with two changes
// elsewhere: ENTRY_FIRST in tools/build.py lists 0x1d1260, and 0x1d3fc0 reaches 0x1d1260 and 0x1d1540 through its
// component-rebuild helpers. With both, the full check (batch r1528) loses no match.
// Before that it was disabled: it matched byte for byte, but cost matched functions. Round 185 (m3 lane 15, full
// checks, 0xb7b40 matched):
// - alone (0x2902b0 a stub) it MATCHES and 0xb75a0 keeps retail's convention, but 7 are lost: 0x275380 inlines this
//   body (1750 B; retail 1313 B calls it); the edge b7430 -> 1c4a80 -> 1d3fc0 -> 1d0c20 makes 0x1d0c20 take the matrix
//   on the stack and its index in edx (retail: matrix in eax, index on the stack), losing 0x1d0c20, 0x1d1b60, 0x1d3fc0,
//   0xe1c40 and 0x115b10 (a probe without the 0x1c4a80 call keeps those five but inlines this body into 0xb75a0,
//   0xb8ee0, 0xb92d0, 0xb93b0 and 0xbc5e0); and the flipper 0x24cf66.
// - with 0x2902b0 enabled too, 321 are lost (0x2902b0's own cycle, see its note). The walk then enters the cycle
//   b75a0 -> b7430 -> b8600 -> b7300 -> 1c38a0 -> e18d0 -> b75a0 at 0xb75a0, which takes the default convention
//   (object in ecx, point in edx; retail point/forward/up in eax/ecx/edx, the rest on the stack): the edge
//   e18d0 -> b75a0 closes the cycle. Alone, this function is the member left with the plain (stack) convention, as retail.
// - tried (alone): `position == 0` written at the 0x1c4a80 call (MATCH, the same 7 lost); a named component local in
//   the forward branch instead of re-reading the object (13, the same 7 lost).
// Earlier (rounds 26 to 28): closing the cycle gave matched b75a0 its default convention and cost it and ten callers;
// with 0xb7b40 and 0x2902b0 also enabled it cost nothing of its own (their 3: d6bc0, 11a320, 1ca290). Round 179
// (m3 lane 14): alone 6 lost, with 0x2902b0 317.
// @retail 0xb7430
bool __stdcall function_b7430(long object_index, point3f const *position, vector3f const *forward,
	vector3f const *up, s_location const *location, bool update, bool physics, bool force, bool keep_partition)
{
	s_object_move_view *object = OBJECT_MOVE_GET(object_index);
	bool placed = (object->flags & 0x100) != 0;
	bool result = true;
	if (placed && !keep_partition)
		function_b87b0(object_index);
	if (position)
	{
		if (object->parent_index == NONE &&
			!(position->x >= -32768.0f && 32768.0f >= position->x && position->y >= -32768.0f &&
				32768.0f >= position->y && position->z >= -32768.0f && 32768.0f >= position->z))
			result = false;
		else
		{
			object->position = *position;
			s_object_move_view *current = OBJECT_MOVE_GET(object_index);
			if (current->havok_component_index != NONE)
				function_b58c0(current->havok_component_index, 2);
		}
	}
	if (forward)
	{
		object->forward = *forward;
		object->up = *up;
		object = OBJECT_MOVE_GET(object_index);
		if (object->havok_component_index != NONE)
			function_b58c0(object->havok_component_index, 4);
	}
	if (physics)
	{
		bool no_position = position == 0;
		function_1c4a80(object_index, no_position, force);
	}
	if (update)
		function_bd020(object_index);
	if (placed && !keep_partition)
		function_b8600(object_index, (long)location);
	return result;
}
