// @flags /O2 /arch:SSE /Gr
// Lets scripts find a child at a marker, move children between markers and fix an object's rigid bodies in place.
// A node is a joint of a model, and a marker is a named point on a node. A child is an object attached to one
// of its parent's nodes. The attaching and detaching itself is in object_attachment.cpp.

#include "object_search_marks.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_markers.h"
#include "object_attachments.h"
#include <math.h>
#include "object_attachment.h"
#include "game_physlib_world.h"

// Gives the data of an object, seen as an s_object_attachment_view.
#define OBJECT_VIEW_GET(object_index) \
	(((s_object_attachment_header *)g_object_headers->data)[(object_index) & k_record_pool_index_mask].object)

/* How near to the marker object_find_child_at_marker looks for a child, in the parent node's coordinates. */
#define k_child_marker_distance 1.0f

// Moves the children on the source marker's node to another marker of the same object. Reattaching changes the
// sibling chain, so the loop saves the next link first and stamps each child to avoid visiting it twice.
// Reattaching also clears the flag of a child that came with its parent's model variant.
// @retail 0x13c5a0
void object_children_reattach(
	long object_index, long source_marker_name, long parent_marker_name, long child_marker_name)
{
	s_object_marker marker;
	if (object_index != NONE && object_find_markers(object_index, source_marker_name, &marker, 1, false) == 1)
	{
		long child_index = OBJECT_VIEW_GET(object_index)->first_child_index;
		g_object_search_marks.stamp++;
		g_object_search_marks.active = true;
		while (child_index != NONE)
		{
			s_object_attachment_view *child = OBJECT_VIEW_GET(child_index);
			long next_index = child->next_sibling_index;
			if (g_object_search_marks.marks[child_index & k_record_pool_index_mask] != g_object_search_marks.stamp)
			{
				g_object_search_marks.marks[child_index & k_record_pool_index_mask] = g_object_search_marks.stamp;
				if (child->attached_node_index == marker.node_index)
				{
					object_detach_from_parent(child_index);
					object_attach_by_markers(object_index, parent_marker_name, child_index, child_marker_name);
				}
			}
			child_index = next_index;
		}
		g_object_search_marks.active = false;
	}
}

/* Fixes the object's rigid bodies in place or lets them move again. Script function 63
   (hs_evaluate_object_physics) calls this.
   A change rebuilds the object's physics component so its bodies take the new setting. */
// @retail 0x10ad40
void object_set_fixed_motion(long object_index, bool fixed_motion)
{
	if (object_index != NONE)
	{
		s_object_attachment_view *object = OBJECT_VIEW_GET(object_index);
		bool was_fixed = TEST_FIELD_BIT(object->has_fixed_motion_byte);

		if (fixed_motion)
			object->has_fixed_motion = true;
		else
			object->has_fixed_motion = false;
		if (was_fixed != fixed_motion)
			physlib_object_rebuild_component(object_index, 0);
	}
}

/* Returns the index of the first child on the marker's node less than one unit from the marker
   in node coordinates, or NONE. A missing marker still tests the origin of node zero.
   Script function 75 (hs_evaluate_marker_child) calls this. */
// @retail 0x10ae60
long object_find_child_at_marker(long object_index, long marker_name)
{
	if (object_index != NONE)
	{
		long child_index = OBJECT_VIEW_GET(object_index)->first_child_index;
		s_object_marker marker;

		object_find_markers(object_index, marker_name, &marker, 1, false);
		while (child_index != NONE)
		{
			s_object_attachment_view *child = OBJECT_VIEW_GET(child_index);

			if (child->attached_node_index == marker.node_index)
			{
				real dx = child->position.x - marker.node_matrix.position.x;
				real dy = child->position.y - marker.node_matrix.position.y;
				real dz = child->position.z - marker.node_matrix.position.z;

				// The order of the sum is the original's.
				real length_squared = dx * dx + dz * dz;
				length_squared += dy * dy;
				if (k_child_marker_distance > sqrt(length_squared))
					return child_index;
			}
			child_index = child->next_sibling_index;
		}
	}
	return NONE;
}
