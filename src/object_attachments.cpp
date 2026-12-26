// @flags /O2 /arch:SSE /Gr
// Lets scripts find a child at a marker, move children between markers and toggle an object's physics flag.

#include "object_masks_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_markers.h"
#include "object_attachments.h"
#include <math.h>
#include "object_attachment.h"
#include "game_havok_world.h"

#define OBJECT_ATTACHMENT_GET(index) (((s_object_attachment_header *)g_object_headers->data)[(index) & 0xffff].object)

#define k_child_marker_distance 1.0f

// Move children on the source node to the new marker. Reattaching changes the sibling
// chain, so save the next link first and stamp each child to avoid visiting it twice.
// Reattaching clears the child's model variant child flag.
// @retail 0x13c5a0
void object_children_reattach(
	long object_index, long source_marker_name, long parent_marker_name, long child_marker_name)
{
	s_object_marker marker;
	if (object_index != NONE && object_find_markers(object_index, source_marker_name, &marker, 1, false) == 1)
	{
		long child_index = OBJECT_ATTACHMENT_GET(object_index)->first_child_index;
		g_object_masks_storage.stamp++;
		g_object_masks_storage.active = true;
		while (child_index != NONE)
		{
			s_object_attachment_view *child = OBJECT_ATTACHMENT_GET(child_index);
			long next_index = child->next_sibling_index;
			if (g_object_masks_storage.marks[child_index & 0xffff] != g_object_masks_storage.stamp)
			{
				g_object_masks_storage.marks[child_index & 0xffff] = g_object_masks_storage.stamp;
				if (child->attached_node_index == marker.node_index)
				{
					object_detach_from_parent(child_index);
					object_attach_by_markers(object_index, parent_marker_name, child_index, child_marker_name);
				}
			}
			child_index = next_index;
		}
		g_object_masks_storage.active = false;
	}
}

/* Sets or clears the physics flag of an object and rebuilds its physics component when the flag changes
   (script function 63). */
// @retail 0x10ad40
void object_physics_flag_set(long object_index, bool enable)
{
	if (object_index != NONE)
	{
		s_object_attachment_view *object = OBJECT_ATTACHMENT_GET(object_index);
		bool was_enabled = TEST_FIELD_BIT(object->physics_flag_byte);

		if (enable)
			object->physics_flag = true;
		else
			object->physics_flag = false;
		if (was_enabled != enable)
			havok_object_rebuild_component(object_index, 0);
	}
}

/* Script function 75 returns the first child on the marker's node less than one unit from the marker
   in node coordinates, or NONE. A missing marker still tests the origin of node zero. */
// @retail 0x10ae60
long object_find_child_at_marker(long object_index, long marker_name)
{
	if (object_index != NONE)
	{
		long child_index = OBJECT_ATTACHMENT_GET(object_index)->first_child_index;
		s_object_marker marker;

		object_find_markers(object_index, marker_name, &marker, 1, false);
		while (child_index != NONE)
		{
			s_object_attachment_view *child = OBJECT_ATTACHMENT_GET(child_index);

			if (child->attached_node_index == marker.node_index)
			{
				real dx = child->position.x - marker.node_matrix.position.x;
				real dy = child->position.y - marker.node_matrix.position.y;
				real dz = child->position.z - marker.node_matrix.position.z;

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
