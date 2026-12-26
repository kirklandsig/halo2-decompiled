// @flags /O2 /Ob1 /arch:SSE /Gr
/* Attaches a creature of a swarm to the dead body that it has reached and is about to take over. */

#include "string_handles.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_default_placement.h"
#include "swarm_body_attachment.h"
#include "render_light_setup.h"
#include "object_attachment.h"

enum
{
	_creature_controller_swarm = 0,
	_animation_body_takeover = 0x60005b6
};

#define k_object_header_attached_this_tick_flag 0x20

struct s_swarm_attachment_marker
{
	word node_index;
	byte field_2[0x3c - 2];
	vector3f forward;
	byte field_48[0x18];
	point3f position;
};

struct s_swarm_attachment_object
{
	byte field_0[0x134];
	long controller_type;
	byte field_138[2];
	short ai_offset;
};

struct s_swarm_pending_animation
{
	byte field_0[0xa4];
	bool has_pending_animation;
	byte field_a5[3];
	long animation_name;
	long animation_mode;
};

// Attaches the creature at the marker's node. The marker's forward vector becomes up, and the creature
// faces along the approach projected onto the perpendicular plane. If that fails, only position is set.
// Requests an animation for a swarm creature and returns true even if the attachment fails.
// @retail 0x28f0e0
bool swarm_creature_attach_to_body(long creature_index, s_swarm_attachment_marker const *marker,
	vector3f const *approach_direction, long body_index)
{
	s_swarm_attachment_object *creature = (s_swarm_attachment_object *)object_get(creature_index);
	vector3f side;
	cross3f(&marker->forward, approach_direction, &side);
	vector3f tangent;
	real magnitude = normalize_inline(&side);
	if (magnitude > 0.0f)
	{
		cross3f(&side, &marker->forward, &tangent);
		if (vector3f_normalize_get_length(&tangent) > 0.0f)
		{
			object_set_position_and_axes(creature_index, &marker->position, &tangent, &marker->forward, NULL, false);
			goto attach;
		}
	}
	object_set_position_and_axes(creature_index, &marker->position, NULL, NULL, NULL, false);
attach:
	object_link_to_parent_node(body_index, creature_index, (short)(marker->node_index));
	s_object_header_view *header = &((s_object_header_view *)g_object_headers->data)[creature_index & 0xffff];
	// Clear the newly attached flag so the creature can still update this tick.
	header->flags &= ~k_object_header_attached_this_tick_flag;

	// swarm_creature_apply_orientation passes this request to the creature once.
	if (creature->controller_type == _creature_controller_swarm)
	{
		s_swarm_pending_animation *animation = (s_swarm_pending_animation *)((byte *)creature + creature->ai_offset);
		if (animation)
		{
			animation->has_pending_animation = true;
			animation->animation_mode = _animation_mode_default;
			animation->animation_name = _animation_body_takeover;
		}
	}
	return true;
}
