/* Scripts can move children between model markers, find a child near a marker or fix an object's rigid
   bodies in place. A node is a joint of an object's model, and a marker is a named point on one of those
   nodes. A child is an object attached to a node on its parent. */

#ifndef OBJECT_ATTACHMENTS_H
#define OBJECT_ATTACHMENTS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* A view of s_object_common_datum for these script functions. It names the flag for fixed motion twice, since
   the original tests it as a bit of a byte and sets it as a bit of a word. */
struct s_object_attachment_view
{
	byte unknown00[0xc];
	long next_sibling_index;  /* NONE at the end of the chain */
	long first_child_index;  /* NONE if childless */
	long parent_index;  /* NONE for a root object */
	signed char attached_node_index;
	byte unknown19[0x64 - 0x19];
	point3f position;  /* relative to the parent's node attached_node_index, or in world space without a parent */
	byte unknown70[0xc0 - 0x70];
	union
	{
		word rigid_body_flags;
		struct
		{
			word : 5;
			word has_fixed_motion : 1; /* The rigid bodies built for the object never move. */
		};
		struct /* the same bit, read as a byte */
		{
			byte : 5;
			byte has_fixed_motion_byte : 1;
		};
	};
};
CHECK_OFFSET(s_object_attachment_view, next_sibling_index, 0xc);
CHECK_OFFSET(s_object_attachment_view, first_child_index, 0x10);
CHECK_OFFSET(s_object_attachment_view, parent_index, 0x14);
CHECK_OFFSET(s_object_attachment_view, attached_node_index, 0x18);
CHECK_OFFSET(s_object_attachment_view, position, 0x64);
CHECK_OFFSET(s_object_attachment_view, rigid_body_flags, 0xc0);

/* An entry of the object table, the same record as s_object_header_datum. It names only the pointer to the
   object, which it gives the type of the view above. */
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

/* Fixes the object's rigid bodies in place or lets them move again. Rebuilds the physics component only when
   the setting changes. Ignores NONE. */
void __fastcall object_set_fixed_motion(long object_index, bool fixed_motion);

/* Returns the first child on the marker's node less than one unit from it in node coordinates, or NONE.
   A missing marker still tests the origin of node zero. */
long __fastcall object_find_child_at_marker(long object_index, long marker_name);

#endif
