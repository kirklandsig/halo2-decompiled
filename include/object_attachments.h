/* Scripts can move children between model markers, find a child near a marker or change a physics flag. */

#ifndef OBJECT_ATTACHMENTS_H
#define OBJECT_ATTACHMENTS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* The script lookups read these links and placement fields from the common object data. */
struct s_object_attachment_view
{
	byte unknown00[0xc];
	long next_sibling_index;  /* NONE at the end of the chain */
	long first_child_index;  /* NONE if childless */
	byte unknown14[4];
	signed char attached_node_index;
	byte unknown19[0x64 - 0x19];
	point3f position;  /* relative to the selected parent node */
	byte unknown70[0xc0 - 0x70];
	union
	{
		word flags;
		struct
		{
			word : 5;
			word physics_flag : 1; /* Changing this bit triggers a physics rebuild. */
		};
		struct /* This view reads the same bit as a byte. */
		{
			byte : 5;
			byte physics_flag_byte : 1;
		};
	};
};
CHECK_OFFSET(s_object_attachment_view, next_sibling_index, 0xc);
CHECK_OFFSET(s_object_attachment_view, first_child_index, 0x10);
CHECK_OFFSET(s_object_attachment_view, attached_node_index, 0x18);
CHECK_OFFSET(s_object_attachment_view, position, 0x64);
CHECK_OFFSET(s_object_attachment_view, flags, 0xc0);

/* Each entry in g_object_headers points to its object. */
struct s_object_attachment_header
{
	byte unknown00[8];
	s_object_attachment_view *object;
};
CHECK_SIZE(s_object_attachment_header, 0xc);

/* Moves each child on the source marker's node once. Aligns child_marker_name with parent_marker_name
   on the same parent. A zero source name selects node zero. Does nothing if object_index is NONE
   or a named source marker is missing. A child marker name of zero or NONE places the child's origin. */
void __fastcall object_children_reattach(
	long object_index, long source_marker_name, long parent_marker_name, long child_marker_name);

/* Rebuilds the physics component only when the flag changes. Ignores NONE. */
void __fastcall object_physics_flag_set(long object_index, bool enable);

/* Returns the first child on the marker's node less than one unit from it in node coordinates, or NONE.
   A missing marker still tests the origin of node zero. */
long __fastcall object_find_child_at_marker(long object_index, long marker_name);

#endif
