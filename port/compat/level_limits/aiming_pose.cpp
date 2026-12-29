// Tests that the game mixes two aiming poses even if a level supplies them as the wrong type of animation. A character
// has an aiming pose for each direction, and between two of them the game mixes both. The poses should be overlays,
// which are applied on top of another animation. A level that somebody changed can have a base animation here, which
// gives the whole pose by itself. The console never stores the mix of two such poses at full weight.

/* Without the port's part a place is reached that the source calls unreachable. The port reports that, and a report
   would count as a failure to build. */
#undef __assume
#define __assume(e) ((void)0)

#include "../../../src/animation/animation_node_sampling.cpp"
#include "../network_limits/limits.h"

enum { NODES = 40, UNCOMPRESSED_ANIMATED_CODEC = 2, ANIMATED_DATA_BYTES = 16, POSE_DISTANCE = 10,
	NODE_FLAG_BYTES = NODE_FLAGS_SIZE(NODES) };

s_animation_output *g_animation_decode_output;
long g_animation_rotation_channel_index, g_animation_translation_channel_index, g_animation_scale_channel_index;

/* Every node stands upright, as many world units along the x axis as its number says,
   and ten world units farther in the second pose. */
void animation_codec_uncompressed_rotation_sample()
{
	memset(&g_animation_decode_output->rotation, 0, sizeof(g_animation_decode_output->rotation));
	g_animation_decode_output->rotation.w = 1.0f;
}
void animation_codec_uncompressed_translation_sample()
{
	g_animation_decode_output->position.i =
		(real)(g_animation_translation_channel_index + POSE_DISTANCE * g_sampling_settings.frame_index);
	g_animation_decode_output->position.j = g_animation_decode_output->position.k = 0.0f;
}
void animation_codec_uncompressed_scale_sample() { g_animation_decode_output->scale = 1.0f; }

static s_animation animation;
static s_animation_data_sizes sizes;
static byte packed[ANIMATED_DATA_BYTES + k_animation_component_count * NODE_FLAG_BYTES];

s_animation *animation_graph_resolve_and_request(s_graph_tag *, c_animation_in_graph) { return &animation; }
void animation_graph_get_codec_input(s_animation_data *data, s_graph_tag *, c_animation_in_graph)
{
	data->data = packed;
	data->sizes = &sizes;
	data->node_count = NODES;
	data->frame_count = animation.frame_count;
}

static short reversed_node_map[NODES];
static byte every_node[NODE_FLAG_BYTES];

/* Tells whether every node comes to lie this share of the way from the first pose to the second.
   If other_body is true, the animation belongs to another body whose nodes come in the reverse order. */
static bool aims(byte type, real share, bool other_body)
{
	static s_graph_inheritance body;
	s_aiming_screen screen = {};
	s_animation_output *nodes = (s_animation_output *)memory_before_a_wall(NODES * sizeof(s_animation_output));
	c_animation_in_graph id;
	bool right = true;

	/* With one frame per radian, the pitch is the share of the second pose. */
	screen.up_pitch_per_frame = 1.0f;
	screen.up_frame_count = 1;
	body.node_map = reversed_node_map;
	body.node_map_flags = (dword *)every_node;
	body.root_z_scale = 1.0f;
	animation.type = type;
	for (long i = 0; i < NODES; i++)
	{
		nodes[i].rotation.w = 1.0f;
		nodes[i].scale = 1.0f;
	}
	animation_sample_aiming_screen(&screen, NULL, id, NODES, 0.0f, share, 1.0f, other_body ? &body : NULL, NULL,
		(real_quaternion_transform *)nodes);
	for (long i = 0; i < NODES; i++)
	{
		s_animation_output *node = &nodes[other_body ? NODES - 1 - i : i];

		right = right && fabs(node->position.i - ((real)i + POSE_DISTANCE * share)) < 0.001f && node->position.j == 0.0f &&
			fabs(node->rotation.w - 1.0f) < 0.001f && node->scale == 1.0f;
	}
	return right;
}

static void port_test(void)
{
	packed[0] = UNCOMPRESSED_ANIMATED_CODEC;
	memset(packed + ANIMATED_DATA_BYTES, 0xff, k_animation_component_count * NODE_FLAG_BYTES);
	memset(every_node, 0xff, NODE_FLAG_BYTES);
	for (long i = 0; i < NODES; i++)
		reversed_node_map[i] = (short)(NODES - 1 - i);
	sizes.animated_data_size = ANIMATED_DATA_BYTES;
	animation.frame_count = 2;
	animation.node_count = NODES;

	limit_check(aims(_animation_type_overlay, 0.25f, false), "a pose over another one is mixed from two");
	limit_check(aims(_animation_type_overlay, 0.25f, true), "so it is with the poses of another body");
	limit_check(aims(_animation_type_base, 0.0f, false), "one that stands for itself is taken as it is");
	limit_check(aims(_animation_type_base, 0.25f, false), "it is mixed from two as well");
	limit_check(aims(_animation_type_base, 0.75f, true), "also with the poses of another body");
	limit_check(aims(_animation_type_overlay, 0.5f, false), "the next one is right again");
}
