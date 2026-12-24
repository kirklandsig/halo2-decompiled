/* The part of an object that links it into its parent's list of attached children, as
   object_children_reattach and object_find_child_at_marker read it. */
#ifndef OBJECT_ATTACHMENTS_H
#define OBJECT_ATTACHMENTS_H

#include <stddef.h>
#include "base_definitions.h"

/* The child's position is relative to the parent node selected by attached_node_index. */
struct s_object_attachment_view
{
	byte unknown00[0xc];
	long next_sibling_index;
	long first_child_index;
	byte unknown14[4];
	signed char attached_node_index;
	byte unknown19[0x64 - 0x19];
	point3f position;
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
typedef char assert_object_attachment_view_next_sibling[(offsetof(s_object_attachment_view, next_sibling_index) == 0xc) ? 1 : -1];
typedef char assert_object_attachment_view_first_child[(offsetof(s_object_attachment_view, first_child_index) == 0x10) ? 1 : -1];
typedef char assert_object_attachment_view_parent_node[(offsetof(s_object_attachment_view, attached_node_index) == 0x18) ? 1 : -1];
typedef char assert_object_attachment_view_position[(offsetof(s_object_attachment_view, position) == 0x64) ? 1 : -1];
typedef char assert_object_attachment_view_flags[(offsetof(s_object_attachment_view, flags) == 0xc0) ? 1 : -1];

/* Each entry in g_object_headers points to its object. */
struct s_object_attachment_header
{
	byte unknown00[8];
	s_object_attachment_view *object;
};
typedef char assert_object_attachment_header_size[(sizeof(s_object_attachment_header) == 0xc) ? 1 : -1];

#endif
