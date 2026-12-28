// @flags /O2 /Gr /arch:SSE
// Antennas are chains of nodes that hang from an object's marker and swing as it moves.
// They are one of the widget types in g_object_widget_type_table.
// Start with antennas_chains_advance_all. On each frame with positive elapsed game time it calls
// antenna_simulate for each swinging chain until the chain's idle count reaches five.
// Only antenna_catch_up resets the count after creation.
// The widget table holds that callback, but the widget code never calls it.
// For drawing, antenna_queue_draw submits the attachment point to the transparent queue.
// The draw callback is empty, so it draws no antenna.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "data_array.h"
#include "layout_checks.h"
#include "object_markers.h"
#include "object_queries.h"
#include "physics_point_motion.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "axis_rotation.h"
#include <math.h>
#include "flexible_chain.h"
#include "bitmap_tag_lookups.h"
#include "bitmap_sequences.h"
#include "tag_links.h"
#include "structure_location.h"
#include "vector_angle_and_perpendicular.h"
#include "record_pool.h"
#include "render_queue_sources.h"

enum
{
	k_antenna_maximum_count = 12,
	k_antenna_alignment_bits = 0,
	k_antenna_physics_flags = 0,
	k_antenna_maximum_nodes = 21,
	k_antenna_minimum_swinging_segments = 2,
	k_antenna_idle_update_limit = 5
};

#define k_antenna_catch_up_step_seconds .05f
#define k_antenna_maximum_step_seconds .06666667f
#define k_antenna_node_physics_radius .02f
#define k_antenna_marker_teleport_distance 1.f

// The texture_scale value fits the sprite to the segment length. It is 0 without a bitmap.
// step_count goes up with each simulation step, which is not a game tick. Nothing reads either value.
struct s_chain_node
{
	point3f position;
	vector3f velocity;
	real texture_scale;
	short step_count;
	short unknown1e;
};
CHECK_SIZE(s_chain_node, 0x20);

// One antenna. Each segment starts at a node and the last ends at the tip. Only chains with at least two
// segments swing. idle_update_count counts updates since antenna_catch_up last reset it.
struct s_chain_record
{
	short salt;
	short unknown02;
	byte unknown04;  /* Zeroed on creation, never read. */
	bool fixed;  /* Too few segments to swing. */
	short idle_update_count;
	long tag_index;
	long object_index;
	point3f origin;  /* Where the marker was at the last simulation step. */
	s_chain_node nodes[k_antenna_maximum_nodes];
};
CHECK_SIZE(s_chain_record, 0x2bc);

struct s_chain_segment
{
	real stiffness;
	byte unknown04[0x20];
	real length;
	short sequence;  /* Index of the bitmap sequence with the segment's sprite. */
	byte unknown2a[0x4a];
	vector3f rest_offset;
};
CHECK_SIZE(s_chain_segment, 0x80);

// The antenna tag supplies the marker and segment list for every chain made from it.
struct s_chain_definition
{
	long marker_name;
	s_tag_reference bitmap;
	s_tag_reference physics;
	byte unknown14[0x50];
	real stiffness;
	byte unknown68[0x30];
	long segment_count;
	s_chain_segment *segments;
};
CHECK_OFFSET(s_chain_definition, bitmap.tag_index, 0x8);
CHECK_OFFSET(s_chain_definition, physics.tag_index, 0x10);
CHECK_OFFSET(s_chain_definition, segments, 0x9c);

s_record_pool *g_antennas;  /* The s_chain_record of each antenna. */
typedef void (__stdcall *chain_draw_callback)(long object_index, long antenna_index);
void transparent_queue_add_object_callback(long object_index, long antenna_index, point3f const *origin, chain_draw_callback draw);

void __stdcall antenna_simulate(s_chain_record *record, s_chain_definition *definition, real dt);
void antenna_follow_marker(s_chain_record *record, s_chain_definition *definition,
	s_location *location, point3f *origin, vector3f *direction);

// Allocates the pool of antenna chains in game state memory.
// @retail 0x115d10
void __stdcall antennas_pool_create()
{
	g_antennas = data_new_inlined("antenna", k_antenna_maximum_count, sizeof(s_chain_record),
		k_antenna_alignment_bits, g_game_state_allocator);
}

// Makes the antenna pool valid and empties it.
// @retail 0x115d50
void __stdcall antennas_activate()
{
	g_antennas->valid = 1;
	record_pool_release_all(g_antennas);
}

// Marks the pool invalid without releasing its chains.
// @retail 0x115d70
void __stdcall antennas_deactivate()
{
	g_antennas->valid = 0;
}

// Lets go of the antenna pool without freeing it.
// @retail 0x115d80
void __stdcall antennas_pool_forget()
{
	if (g_antennas)
		g_antennas = NULL;
}

// Creates an antenna on an object, with its nodes in the rest shape of its definition. It starts at the
// origin of the world. Swinging chains follow the object's marker on their first simulation step.
// Returns the chain index or NONE if either index is NONE or the pool is full.
// @retail 0x115da0
long __stdcall antenna_chain_create(long tag_index, long object_index)
{
	long result = NONE;
	if (tag_index != NONE && object_index != NONE)
	{
		s_chain_definition *definition = (s_chain_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		result = record_pool_allocate(g_antennas);
		if (result != NONE)
		{
			s_chain_record *record = (s_chain_record *)(g_antennas->data + (result & k_record_pool_index_mask) * sizeof(s_chain_record));
			record->unknown04 = 0;
			record->fixed = definition->segment_count < k_antenna_minimum_swinging_segments;
			point3f *origin = &record->origin;
			origin->x = origin->y = origin->z = 0.f;
			record->tag_index = tag_index;
			record->object_index = object_index;
			record->idle_update_count = 0;

			// Walk the rest offsets from the base to the tip.
			point3f position = record->origin;
			short i;
			for (i = 0; i < definition->segment_count; ++i)
			{
				s_chain_node *node = &record->nodes[i];
				s_chain_segment *segment = &definition->segments[i];
				node->position = position;
				node->velocity.i = node->velocity.j = node->velocity.k = 0.f;
				node->step_count = 0;
				node->texture_scale = 0.f;

				// Fit the first sprite of this segment's sequence between the two nodes.
				if (definition->bitmap.tag_index != NONE)
				{
					s_bitmap_tag *bitmap = g_tag_instances[definition->bitmap.tag_index & k_tag_index_mask].bitmap;
					if (segment->sequence >= 0 && segment->sequence < bitmap->sequence_count)
					{
						s_bitmap_sequence *sequence = &bitmap->sequences[segment->sequence];
						if (sequence->sprite_count)
						{
							s_bitmap_sprite *sprite = sequence->sprites;
							s_bitmap_element *image = bitmap_tag_get_bitmap(definition->bitmap.tag_index, sprite->bitmap_index);
							if (image)
								node->texture_scale = segment->length /
									((sprite->bounds.x1 - sprite->bounds.x0) * image->width - bitmap->sprite_border * 2.f - 1.f);
						}
					}
				}
				position.x = segment->rest_offset.i + position.x;
				position.y = segment->rest_offset.j + position.y;
				position.z = segment->rest_offset.k + position.z;
			}

			// Only the tip has no outgoing segment.
			s_chain_node *terminal = &record->nodes[i];
			terminal->position = position;
			terminal->velocity.i = terminal->velocity.j = terminal->velocity.k = 0.f;
		}
	}
	return result;
}

// Releases the chain and all its nodes together.
// @retail 0x115ff0
void __stdcall antenna_chain_release(long antenna_index)
{
	record_pool_release(g_antennas, antenna_index);
}

// Resets the idle counter of a swinging antenna. If more than five frame updates have passed since the last
// reset, the antenna first catches up with three steps of a twentieth of a second each.
// @retail 0x116010
void __stdcall antenna_catch_up(long unused, long antenna_index)
{
	s_chain_record *record = (s_chain_record *)
		(g_antennas->data + (antenna_index & k_record_pool_index_mask) * sizeof(s_chain_record));
	s_chain_definition *definition = (s_chain_definition *)g_tag_instances[record->tag_index & k_tag_index_mask].bytes;
	if (!record->fixed)
	{
		if (record->idle_update_count > k_antenna_idle_update_limit)
		{
			antenna_simulate(record, definition, k_antenna_catch_up_step_seconds);
			antenna_simulate(record, definition, k_antenna_catch_up_step_seconds);
			antenna_simulate(record, definition, k_antenna_catch_up_step_seconds);
		}
		record->idle_update_count = 0;
	}
}

// Draws nothing when the queue calls it. antenna_queue_draw supplies this empty callback.
PRIVATE void __stdcall chain_draw_empty(long object_index, long antenna_index)
{
}

// Queues an antenna for sorted drawing at its last recorded origin, in the view render group only.
// @retail 0x116080
void __stdcall antenna_queue_draw(short render_group, long antenna_index)
{
	if (render_group == _render_queue_view)
	{
		s_chain_record *record = (s_chain_record *)
			(g_antennas->data + (antenna_index & k_record_pool_index_mask) * sizeof(s_chain_record));
		transparent_queue_add_object_callback(record->object_index, antenna_index, &record->origin, chain_draw_empty);
	}
}

// Advances all swinging antennas that still have an object and an idle count below five.
// Each step takes at most a fifteenth of a second. The count rises before the test,
// so simulation stops on the fifth idle update. A catch-up needs more than five.
// @retail 0x1160c0
void __stdcall antennas_chains_advance_all(real dt)
{
	long index = data_datum_index(g_antennas, record_pool_get_next_used_index(g_antennas, 0));
	while (index != NONE)
	{
		long slot = index & k_record_pool_index_mask;
		s_chain_record *record = (s_chain_record *)(g_antennas->data + slot * sizeof(s_chain_record));
		s_chain_definition *definition = (s_chain_definition *)g_tag_instances[record->tag_index & k_tag_index_mask].bytes;
		if (!record->fixed)
		{
			++record->idle_update_count;
			if (record->object_index != NONE && record->idle_update_count < k_antenna_idle_update_limit)
			{
				antenna_simulate(record, definition, dt > k_antenna_maximum_step_seconds ? k_antenna_maximum_step_seconds : dt);
			}
		}
		// The loop excludes NONE. The unreachable restart at slot zero matches the original code.
		index = data_datum_index(g_antennas, data_find_index(g_antennas, index == NONE ? 0 : slot + 1));
	}
}

// Swings an antenna for one step of dt seconds. The first node stays on the marker. After optional physics, each other node blends a position
// one segment length from its predecessor with the rotated rest position. Higher stiffness favors
// the rest position. Each node's displacement over dt seconds gives its new velocity.
// @retail 0x1161f0
void __stdcall antenna_simulate(s_chain_record *record, s_chain_definition *definition, real dt)
{
	point3f origin;
	vector3f forward;
	s_location location;
	antenna_follow_marker(record, definition, &location, &origin, &forward);
	if (!record->fixed && dt > 0.f)
	{
		point3f previous, next_rest_position;
		for (short i = 0; i < definition->segment_count + 1; ++i)
		{
			real inverse_dt = 1.f / dt;
			s_chain_node *node = &record->nodes[i];

			// Each node after the base takes its length and stiffness from segment i
			// and its rest position from segment i - 1. The tip uses the last segment
			// for both.
			s_chain_segment *segment = &definition->segments[i == definition->segment_count ? definition->segment_count - 1 : i];
			real stiffness = definition->stiffness * segment->stiffness;
			++node->step_count;
			point3f position;
			vector3f direction;

			// Only the base follows the marker exactly.
			if (i == 0)
			{
				position = origin;
				direction = forward;
			}
			else
			{
				position = node->position;
				if (definition->physics.tag_index != NONE)
					physics_move_point(k_antenna_physics_flags,
						g_tag_instances[definition->physics.tag_index & k_tag_index_mask].bytes, &location,
						NONE, &position, &node->velocity, NULL, NULL, NULL, k_antenna_node_physics_radius, dt);

				// Blend the length constraint with the rest position predicted by the previous node.
				vector3f delta = { position.x - previous.x, position.y - previous.y, position.z - previous.z };
				real scale = (real)(segment->length / sqrt(length_sq3f(&delta)));
				point3f target;
				// The vector helper treats the two points as offsets from the world origin.
				vector3f_add_scaled((vector3f *)&previous, &delta, scale, (vector3f *)&target);
				position.x = (1.f - stiffness) * target.x + next_rest_position.x * stiffness;
				position.y = (1.f - stiffness) * target.y + next_rest_position.y * stiffness;
				position.z = (1.f - stiffness) * target.z + next_rest_position.z * stiffness;
				direction.i = position.x - previous.x;
				direction.j = position.y - previous.y;
				direction.k = position.z - previous.z;
			}

			// Turn the next rest offset from vertical into the direction of this link.
			vector3f vertical = { 0.f, 0.f, 1.f };
			vector3f axis;
			cross3f(&vertical, &direction, &axis);
			// A vertical link gives no axis of its own.
			if (normalize3d(&axis) == 0.f)
				axis = *g_real_math_left3d;
			vector3f offset = segment->rest_offset;
			real angle = vector3f_angle_between(&vertical, &direction);
			vector3d_rotate_about_axis(&offset, &axis, (real)sin(angle), (real)cos(angle));
			next_rest_position.x = offset.i + position.x;
			next_rest_position.y = offset.j + position.y;
			next_rest_position.z = offset.k + position.z;

			// Carry the motion caused by the constraints into the next step.
			node->velocity.i = (position.x - node->position.x) * inverse_dt;
			node->velocity.j = (position.y - node->position.y) * inverse_dt;
			node->velocity.k = (position.z - node->position.z) * inverse_dt;
			node->position = position;
			previous = position;
		}
	}
}

// Gets the position and direction of the marker an antenna hangs from.
// If the marker is missing, object_find_markers supplies the object's first node even when it returns zero.
// If the attachment moves more than 1 unit along any axis since the last call, all nodes move with it
// so that the antenna keeps its shape.
// @retail 0x116750
void antenna_follow_marker(s_chain_record *record, s_chain_definition *definition,
	s_location *location, point3f *origin, vector3f *direction)
{
	s_object_marker marker;
	object_find_markers(record->object_index, definition->marker_name, &marker, 1, false);
	*origin = marker.matrix.position;
	*direction = marker.matrix.forward;
	location_find_for_position(location, &marker.matrix.position);
	vector3f delta = { origin->x - record->origin.x, origin->y - record->origin.y, origin->z - record->origin.z };
	if (fabs(delta.i) > k_antenna_marker_teleport_distance ||
		fabs(delta.j) > k_antenna_marker_teleport_distance ||
		fabs(delta.k) > k_antenna_marker_teleport_distance)
	{
		for (short i = 0; i < definition->segment_count + 1; ++i)
		{
			s_chain_node *node = &record->nodes[i];
			node->position.x += delta.i;
			node->position.y += delta.j;
			node->position.z += delta.k;
		}
	}
	record->origin = *origin;
}
