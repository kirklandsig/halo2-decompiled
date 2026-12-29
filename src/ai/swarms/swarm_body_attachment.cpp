// @flags /O2 /Ob1 /arch:SSE /Gr
/* Attaches a creature of a swarm to the dead body that it has reached and is about to take over. */

#include "string_handles.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_placement_flags.h"
#include "swarm_body_attachment.h"
#include "vector_magnitudes.h"
#include "object_attachment.h"
#include "object_lifecycle.h"
#include "object_markers.h"
#include "swarm.h"

enum
{
	_animation_body_takeover = 0x60005b6 // String ID of the takeover animation.
};

// Moves the creature to the body marker, tries to attach it to the marker's node and always returns true.
// The attachment can fail. The marker's forward vector becomes up, and the creature faces along the
// approach projected onto the perpendicular plane. If the projection fails, only position is set.
// Requests the takeover animation for a swarm creature.
// @retail 0x28f0e0
bool swarm_creature_attach_to_body(long creature_index, s_object_marker const *marker,
	vector3f const *approach_direction, long body_index)
{
	s_creature_datum *object = (s_creature_datum *)object_get(creature_index);
	vector3f side;
	cross3f(&marker->matrix.forward, approach_direction, &side);
	vector3f tangent;
	real magnitude = normalize_inline(&side);
	if (magnitude > 0.0f)
	{
		cross3f(&side, &marker->matrix.forward, &tangent);
		if (vector3f_normalize_get_length(&tangent) > 0.0f)
		{
			object_set_position_and_axes(creature_index, &marker->matrix.position, &tangent, &marker->matrix.forward,
				NULL, false);
			goto attach;
		}
	}
	object_set_position_and_axes(creature_index, &marker->matrix.position, NULL, NULL, NULL, false);
attach:
	// The index is read unsigned to match the original's code.
	object_link_to_parent_node(body_index, creature_index, (short)*(word const *)&marker->node_index);
	s_object_header_view *header =
		&((s_object_header_view *)g_object_headers->data)[creature_index & k_object_pool_index_mask];
	// Clear the newly attached flag so the creature can still update this tick.
	header->flags &= ~(long)k_object_header_attached_this_tick;

	// swarm_creature_apply_request passes this request to the creature once.
	if (object->controller_type == _creature_controller_swarm)
	{
		s_object_ai_data *creature = (s_object_ai_data *)((byte *)object + object->ai_offset);
		if (creature)
		{
			creature->animation_pending = true;
			creature->pending_animation_mode = _animation_mode_default;
			creature->pending_animation_name = _animation_body_takeover;
		}
	}
	return true;
}
