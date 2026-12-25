// @flags /O2 /Gr /arch:SSE
// Antennas: flexible chains of nodes that hang from a marker of an object and swing as it moves. They are one
// of the widget types an object can have (g_object_widget_type_table calls these functions).

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "data_array.h"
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
#include "structure_location.h"
#include "vector_angle_and_perpendicular.h"
#include "record_pool.h"

enum
{
	k_antenna_maximum_count = 12,
	k_antenna_maximum_nodes = 21,
	k_antenna_minimum_swinging_segments = 2
};

enum e_render_group
{
	_render_group_view = 0
};

#define k_antenna_catch_up_step_seconds .05f
#define k_antenna_maximum_step_seconds .06666667f
#define k_antenna_node_physics_radius .02f
#define k_antenna_marker_teleport_distance 1.f

// The texture_scale value fits the sprite to the segment length. It is 0 without a bitmap.
struct s_chain_node
{
	point3f position;
	vector3f velocity;
	real texture_scale;
	short ticks;
	short unknown1e;
};

// An antenna. It has a node for each segment of its definition and one for the tip. A fixed one, with fewer
// than two segments, does not swing. idle_ticks counts frame updates with positive elapsed game time since antenna_catch_up.
struct s_chain_record
{
	short salt;
	short unknown02;
	byte unknown04;
	bool fixed;
	short idle_ticks;
	long tag_index;
	long object_index;
	point3f origin;
	s_chain_node nodes[k_antenna_maximum_nodes];
};

struct s_chain_segment
{
	real stiffness;
	byte unknown04[0x20];
	real length;
	short sequence;
	byte unknown2a[0x4a];
	vector3f rest_offset;
};

struct s_chain_definition
{
	long marker_name;
	long unknown04;
	long bitmap_index;
	long unknown0c;
	long physics_index;
	byte unknown14[0x50];
	real stiffness;
	byte unknown68[0x30];
	long segment_count;
	s_chain_segment *segments;
};

struct s_chain_frame
{
	short bitmap;
	byte unknown02[6];
	real left;
	real right;
};

struct s_chain_sequence
{
	byte unknown00[0x34];
	long frame_count;
	s_chain_frame *frames;
};

struct s_chain_bitmap_view
{
	byte unknown00[0x38];
	short border;
	short unknown3a;
	long sequence_count;
	s_chain_sequence *sequences;
};

s_record_pool *g_antennas;
typedef void (__stdcall *chain_draw_callback)(long, long);
void transparent_queue_add_object_callback(long object_index, long chain_index, point3f const *origin, chain_draw_callback draw);

void __stdcall antenna_simulate(s_chain_record *record, s_chain_definition *definition, real dt);
void antenna_follow_marker(s_chain_record *record, s_chain_definition *definition, s_location *location, point3f *origin, vector3f *direction);

// @retail 0x115d10
void __stdcall antennas_pool_create()
{
	g_antennas = data_new_inlined("antenna", k_antenna_maximum_count, sizeof(s_chain_record), 0, g_game_state_allocator);
}

// Makes the antenna pool valid and empties it.
// @retail 0x115d50
void __stdcall antennas_activate()
{
	g_antennas->valid = 1;
	record_pool_release_all(g_antennas);
}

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
		g_antennas = 0;
}

// Creates an antenna on an object, with its nodes in the rest shape of its definition. It starts at the
// origin of the world, and antenna_follow_marker takes it to its object. Returns NONE if the pool is full.
// @retail 0x115da0
long __stdcall antenna_chain_create(long tag_index, long object_index)
{
	long result = NONE;
	if (tag_index != NONE && object_index != NONE)
	{
		s_chain_definition *definition = (s_chain_definition *)g_tag_instances[tag_index & 0xffff].bytes;
		result = record_pool_allocate(g_antennas);
		if (result != NONE)
		{
			s_chain_record *record = (s_chain_record *)(g_antennas->data + (result & 0xffff) * sizeof(s_chain_record));
			record->unknown04 = 0;
			record->fixed = definition->segment_count < k_antenna_minimum_swinging_segments;
			point3f *origin = &record->origin;
			origin->x = origin->y = origin->z = 0.f;
			record->tag_index = tag_index;
			record->object_index = object_index;
			record->idle_ticks = 0;
			point3f position = record->origin;
			short i;
			for (i = 0; i < definition->segment_count; ++i)
			{
				s_chain_node *node = &record->nodes[i];
				s_chain_segment *segment = &definition->segments[i];
				node->position = position;
				node->velocity.i = node->velocity.j = node->velocity.k = 0.f;
				node->ticks = 0;
				node->texture_scale = 0.f;
				if (definition->bitmap_index != NONE)
				{
					s_chain_bitmap_view *bitmap = (s_chain_bitmap_view *)g_tag_instances[definition->bitmap_index & 0xffff].bytes;
					if (segment->sequence >= 0 && segment->sequence < bitmap->sequence_count)
					{
						s_chain_sequence *sequence = &bitmap->sequences[segment->sequence];
						if (sequence->frame_count)
						{
							s_chain_frame *frame = sequence->frames;
							s_bitmap_element *image = bitmap_tag_get_bitmap(definition->bitmap_index, frame->bitmap);
							if (image)
								node->texture_scale = segment->length / ((frame->right - frame->left) * image->width - bitmap->border * 2.f - 1.f);
						}
					}
				}
				position.x = segment->rest_offset.i + position.x;
				position.y = segment->rest_offset.j + position.y;
				position.z = segment->rest_offset.k + position.z;
			}
			s_chain_node *terminal = &record->nodes[i];
			terminal->position = position;
			terminal->velocity.i = terminal->velocity.j = terminal->velocity.k = 0.f;
		}
	}
	return result;
}

// @retail 0x115ff0
void __stdcall antenna_chain_release(long index)
{
	record_pool_release(g_antennas, index);
}

// Resets the idle counter of a swinging antenna. If more than five frame updates have passed since the last
// reset, the antenna first catches up with three steps of a twentieth of a second each.
// @retail 0x116010
void __stdcall antenna_catch_up(long unused, long index)
{
	s_chain_record *record = (s_chain_record *)(g_antennas->data + (index & 0xffff) * sizeof(s_chain_record));
	s_chain_definition *definition = (s_chain_definition *)g_tag_instances[record->tag_index & 0xffff].bytes;
	if (!record->fixed)
	{
		if (record->idle_ticks > 5)
		{
			antenna_simulate(record, definition, k_antenna_catch_up_step_seconds);
			antenna_simulate(record, definition, k_antenna_catch_up_step_seconds);
			antenna_simulate(record, definition, k_antenna_catch_up_step_seconds);
		}
		record->idle_ticks = 0;
	}
}

// The callback that antenna_queue_draw gives to the queue. It is empty, so this file draws no antenna.
PRIVATE void __stdcall chain_draw_empty(long, long)
{
}

// Queues an antenna for sorted drawing at the place where it is attached, in the view render group only.
// @retail 0x116080
void __stdcall antenna_queue_draw(short render_group, long index)
{
	if (render_group == _render_group_view)
	{
		s_chain_record *record = (s_chain_record *)(g_antennas->data + (index & 0xffff) * sizeof(s_chain_record));
		transparent_queue_add_object_callback(record->object_index, index, &record->origin, chain_draw_empty);
	}
}

// Advances a swinging antenna by at most a fifteenth of a second per frame update.
// The fifth update without antenna_catch_up skips the step.
// @retail 0x1160c0
void __stdcall antennas_chains_advance_all(real dt)
{
	long index = data_datum_index(g_antennas, record_pool_get_next_used_index(g_antennas, 0));
	while (index != NONE)
	{
		long slot = index & 0xffff;
		s_chain_record *record = (s_chain_record *)(g_antennas->data + slot * sizeof(s_chain_record));
		s_chain_definition *definition = (s_chain_definition *)g_tag_instances[record->tag_index & 0xffff].bytes;
		if (!record->fixed)
		{
			++record->idle_ticks;
			if (record->object_index != NONE && record->idle_ticks < 5)
			{
				antenna_simulate(record, definition, dt > k_antenna_maximum_step_seconds ? k_antenna_maximum_step_seconds : dt);
			}
		}
		index = data_datum_index(g_antennas, data_find_index(g_antennas, index == NONE ? 0 : slot + 1));
	}
}

// Anchors the first node to the marker. After optional physics, each other node blends a position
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
		point3f previous, predicted;
		for (short i = 0; i < definition->segment_count + 1; ++i)
		{
			real inverse_dt = 1.f / dt;
			s_chain_node *node = &record->nodes[i];
			s_chain_segment *segment = &definition->segments[i == definition->segment_count ? definition->segment_count - 1 : i];
			real stiffness = definition->stiffness * segment->stiffness;
			++node->ticks;
			point3f position;
			vector3f direction;
			if (i == 0)
			{
				position = origin;
				direction = forward;
			}
			else
			{
				position = node->position;
				if (definition->physics_index != NONE)
					physics_move_point(0, g_tag_instances[definition->physics_index & 0xffff].bytes, &location, NONE, &position, &node->velocity, 0, 0, 0, k_antenna_node_physics_radius, dt);
				vector3f delta = { position.x - previous.x, position.y - previous.y, position.z - previous.z };
				real scale = (real)(segment->length / sqrt(length_sq3f(&delta)));
				point3f target;
				vector3f_add_scaled((vector3f *)&previous, &delta, scale, (vector3f *)&target);
				position.x = (1.f - stiffness) * target.x + predicted.x * stiffness;
				position.y = (1.f - stiffness) * target.y + predicted.y * stiffness;
				position.z = (1.f - stiffness) * target.z + predicted.z * stiffness;
				direction.i = position.x - previous.x;
				direction.j = position.y - previous.y;
				direction.k = position.z - previous.z;
			}
			vector3f vertical = { 0.f, 0.f, 1.f };
			vector3f axis;
			cross3f(&vertical, &direction, &axis);
			if (normalize3d(&axis) == 0.f)
				axis = *g_real_math_left3d;
			vector3f offset = segment->rest_offset;
			real angle = vector3f_angle_between(&vertical, &direction);
			vector3d_rotate_about_axis(&offset, &axis, (real)sin(angle), (real)cos(angle));
			predicted.x = offset.i + position.x;
			predicted.y = offset.j + position.y;
			predicted.z = offset.k + position.z;
			node->velocity.i = (position.x - node->position.x) * inverse_dt;
			node->velocity.j = (position.y - node->position.y) * inverse_dt;
			node->velocity.k = (position.z - node->position.z) * inverse_dt;
			node->position = position;
			previous = position;
		}
	}
}

// Gets the place and direction of the marker an antenna hangs from. If that has moved by more than 1 unit
// along an axis since the last call, all nodes move with it, so that the antenna is not torn out of shape.
// @retail 0x116750
void antenna_follow_marker(s_chain_record *record, s_chain_definition *definition, s_location *location, point3f *origin, vector3f *direction)
{
	s_object_marker marker;
	object_find_markers(record->object_index, definition->marker_name, &marker, 1, false);
	*origin = marker.matrix.position;
	*direction = marker.matrix.forward;
	location_find_for_position(location, &marker.matrix.position);
	vector3f delta = { origin->x - record->origin.x, origin->y - record->origin.y, origin->z - record->origin.z };
	if (fabs(delta.i) > k_antenna_marker_teleport_distance || fabs(delta.j) > k_antenna_marker_teleport_distance || fabs(delta.k) > k_antenna_marker_teleport_distance)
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
