// @flags /O2 /arch:SSE /Gr
/* Samples an animation at a frame: decodes the rotation, translation and scale of its nodes, and writes,
   blends or overlays them onto a set of node transforms. Start at animation_graph_sample_frame.
   animation_sample_clip_nodes fills g_sampling_settings, and animation_dispatch_node_sampler runs the
   sampler those settings call for. The 60 samplers share one loop. Read it in sample_component.
   ANIMATION_SAMPLE_NODE_COMPONENT, sample_component_shared and sample_component_mapping do the same work
   in other forms to match the original's code. Each node is a joint in the skeleton.
   An overlay adds movement to the current pose. A node mask selects joints with one bit per joint.
   A clip inherited from another animation graph uses a map from its joints to this skeleton
   when one is available. Without a map, the sampler uses matching joint indices.
   For aiming, animation_sample_aiming_screen mixes poses from a grid of yaw and pitch angles.
   animation_sample_by_ratio takes a fraction of the clip's length, from 0 at the first frame to 1 at the last.
   The table of the animation codecs, the formats in which animations are stored, and the combining of node masks
   are here too. A codec's decoders read the stored values, and a sampler applies them to the pose. */

#include "base_definitions.h"
#include "bit_vector.h"
#include "animation_graph_lookups.h"
#include "animation_node_decoders.h"
#include "real_math_types.h"
#include "quaternion_and_segment_math.h"
#include <math.h>
#include <string.h>
#include <xmmintrin.h>
#include "animation_channel_decoders.h"
#include "animation_keyframe_decoders.h"
#include "animation_uncompressed_decoders.h"
#include "value_limits.h"
#include "estimate_instructions.h"
#include "port_differences.h"

/* Does nothing and always returns 0. This is the last callback of every codec. */
char __stdcall animation_codec_noop(long unused1, long unused2, long unused3, long unused4);

extern char const g_animation_codec_blend_screen_name[] = "_blend_screen_codec";
extern char const g_animation_codec_reverse_word_keyframe_name[] = "reverse_word_keyframe_lightly_quantized";
extern char const g_animation_codec_reverse_byte_keyframe_name[] = "reverse_byte_keyframe_lightly_quantized";
extern char const g_animation_codec_word_keyframe_name[] = "word_keyframe_lightly_quantized";
extern char const g_animation_codec_byte_keyframe_name[] = "byte_keyframe_lightly_quantized";
extern char const g_animation_codec_quantized_rotation_name[] = "_8byte_quantized_rotation_only_codec";
extern char const g_animation_codec_animated_uncompressed_name[] = "_uncompressed_animated_data_codec";
extern char const g_animation_codec_static_uncompressed_name[] = "_uncompressed_static_data_codec";
extern char const g_animation_codec_no_compression_name[] = "_no_compression_codec";

/* The first byte of each static or animated data block selects its codec. A channel holds one
   component (rotation, translation or scale) of one node. Static data keeps one value per channel
   for the whole clip. Animated data can change from frame to frame. Entry zero has no decoders.
   The first set samples a single frame. The second requests interpolation, but uncompressed
   codecs use the same single-frame decoders for both sets. A keyframe codec stores values
   only at selected frames, so even a whole frame can fall between two stored values. */
s_animation_codec const g_animation_codec_table[k_animation_codec_count] =
{
	{ g_animation_codec_no_compression_name, _animation_codec_per_frame, 0, { { NULL, NULL, NULL }, { NULL, NULL, NULL } }, animation_codec_noop },
	{ g_animation_codec_static_uncompressed_name, _animation_codec_static, 0,
		{ { animation_codec_static_rotation_sample, animation_codec_static_translation_sample, animation_codec_static_scale_sample },
		  { animation_codec_static_rotation_sample, animation_codec_static_translation_sample, animation_codec_static_scale_sample } },
		animation_codec_noop },
	{ g_animation_codec_animated_uncompressed_name, _animation_codec_per_frame, 0,
		{ { animation_codec_uncompressed_rotation_sample, animation_codec_uncompressed_translation_sample, animation_codec_uncompressed_scale_sample },
		  { animation_codec_uncompressed_rotation_sample, animation_codec_uncompressed_translation_sample, animation_codec_uncompressed_scale_sample } },
		animation_codec_noop },
	{ g_animation_codec_quantized_rotation_name, _animation_codec_per_frame, 0,
		{ { animation_codec_quantized_rotation_sample, animation_codec_translation_sample, animation_codec_uncompressed_scale_sample },
		  { animation_codec_quantized_rotation_interpolate, animation_codec_quantized_translation_interpolate, animation_codec_scale_interpolate } },
		animation_codec_noop },
	{ g_animation_codec_byte_keyframe_name, _animation_codec_keyframes, (long)sizeof(byte),
		{ { animation_codec_byte_keyframe_rotation_sample, animation_codec_byte_keyframe_translation_sample, animation_codec_byte_keyframe_scale_sample },
		  { animation_codec_byte_keyframe_rotation_interpolate, animation_codec_byte_keyframe_translation_interpolate, animation_codec_byte_keyframe_scale_interpolate } },
		animation_codec_noop },
	{ g_animation_codec_word_keyframe_name, _animation_codec_keyframes, (long)sizeof(word),
		{ { animation_codec_word_keyframe_rotation_sample, animation_codec_word_keyframe_translation_sample, animation_codec_word_keyframe_scale_sample },
		  { animation_codec_word_keyframe_rotation_interpolate, animation_codec_word_keyframe_translation_interpolate, animation_codec_word_keyframe_scale_interpolate } },
		animation_codec_noop },
	{ g_animation_codec_reverse_byte_keyframe_name, _animation_codec_keyframes, (long)sizeof(byte),
		{ { animation_codec_byte_keyframe_rotation_sample, animation_codec_byte_keyframe_translation_sample, animation_codec_byte_keyframe_scale_sample },
		  { animation_codec_byte_keyframe_rotation_interpolate, animation_codec_byte_keyframe_translation_interpolate, animation_codec_byte_keyframe_scale_interpolate } },
		animation_codec_noop },
	{ g_animation_codec_reverse_word_keyframe_name, _animation_codec_keyframes, (long)sizeof(word),
		{ { animation_codec_word_keyframe_rotation_sample, animation_codec_word_keyframe_translation_sample, animation_codec_word_keyframe_scale_sample },
		  { animation_codec_word_keyframe_rotation_interpolate, animation_codec_word_keyframe_translation_interpolate, animation_codec_word_keyframe_scale_interpolate } },
		animation_codec_noop },
	{ g_animation_codec_blend_screen_name, _animation_codec_per_frame, 0,
		{ { animation_codec_blend_screen_rotation_sample, animation_codec_translation_sample, animation_codec_uncompressed_scale_sample },
		  { animation_codec_blend_screen_rotation_interpolate, animation_codec_blend_screen_translation_interpolate, animation_codec_scale_interpolate } },
		animation_codec_noop },
};

/* the settings of the current sampling, which the codecs' decoders read too */
s_animation_sampling_settings g_sampling_settings;

/* Masks for decoded components that receive parent corrections. These adjust a child joint
   for the difference between its parent's pose in the clip and its current pose. */
dword g_animation_corrected_rotation_nodes[k_animation_node_mask_words];
dword g_animation_corrected_translation_nodes[k_animation_node_mask_words];
dword g_animation_corrected_scale_nodes[k_animation_node_mask_words];

/* node_masks_combine overwrites this buffer only when given two distinct, non-NULL masks. */
dword g_animation_combined_node_mask[k_animation_node_mask_words];

void animation_dispatch_node_sampler(void);
bool __stdcall animation_prepare_parent_corrections(s_graph_tag *graph, s_animation *animation, s_graph_inheritance *inheritance,
	long node_count, real_quaternion_transform *transforms);

void node_mask_and(dword *mask, dword const *other);

// Returns the total byte count of the clip data blocks.
PRIVATE inline long animation_data_size(s_animation_data_sizes const *sizes)
{
	return sizes->static_node_flags_size + sizes->animated_node_flags_size + sizes->movement_data_size +
		sizes->position_data_size + sizes->static_data_size + sizes->additional_data_size + sizes->animated_data_size;
}

// Deselects every node.
PRIVATE inline void node_mask_clear(dword *mask)
{
	memset(mask, 0, k_animation_node_mask_words * sizeof(dword));
}

#define BIT_VECTOR_TEST(vector, bit) \
	((((dword const *)(vector))[(bit) >> k_bit_vector_dword_shift] & (1 << ((bit) & k_bit_vector_dword_mask))) != 0)

/* One bit per node. Adding room for a partial word before shifting by 3 converts the
   bit count to bytes. Clearing the low two bits rounds down to a whole number of dwords. */
#define NODE_FLAGS_SIZE(node_count) ((((node_count) + k_bit_vector_dword_mask) >> 3) & ~((long)sizeof(dword) - 1))

/* Larger pose weights count as one, as do frame fractions unless blending two samples. */
#define k_animation_nearly_one 0.9999f

enum
{
	k_animation_nodes_per_flag_byte = 8,
	k_animation_prefetch_limit = 0x400,
	k_processor_cache_line_size = 0x20,
};

// Applies the animation to nodes selected by node_mask (NULL allows all). A weight of nearly 0 does nothing.
// interpolate requests interpolation within each sample. blend_frames mixes in a second sample at
// blend_frame by blend_fraction. weight controls how much of the resulting pose to apply.
// See "Two frames" below for the limits on direct writes.
// @retail 0x2798a0
void animation_sample_clip_nodes(s_animation_data *data, real frame, real weight, s_graph_tag *graph, s_animation *animation,
	long node_count, s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms,
	bool interpolate, bool blend_frames, real blend_frame, real blend_fraction)
{
	if (weight > k_animation_epsilon)
	{
		long frame_index = real_truncate(frame);
		long last_frame = animation->frame_count - 1;

		// Start with a single frame and clear any leftover parent-correction masks.
		node_mask_clear(g_animation_corrected_rotation_nodes);
		node_mask_clear(g_animation_corrected_translation_nodes);
		node_mask_clear(g_animation_corrected_scale_nodes);
		g_sampling_settings.node_count = node_count;
		g_sampling_settings.destination_node_count = node_count;
		frame_index = PIN(frame_index, 0, last_frame);
		g_sampling_settings.inheritance = inheritance;
		g_sampling_settings.destination_node_mask = node_mask;
		memset(&g_sampling_settings.decoders, 0, sizeof(g_sampling_settings.decoders));
		g_sampling_settings.frame_index = frame_index;
		g_sampling_settings.next_frame_index = frame_index;
		g_sampling_settings.frame_fraction = 0.0f;
		g_sampling_settings.blend_weight = 1.0f;
		g_sampling_settings.animation = animation;
		g_sampling_settings.codec_data = NULL;
		g_sampling_settings.rotation_bit_flags = NULL;
		g_sampling_settings.translation_bit_flags = NULL;
		g_sampling_settings.scale_bit_flags = NULL;
		g_sampling_settings.destination_transforms = transforms;
		g_sampling_settings.blend_frames = blend_frames;

		// Keep both frame pairs for a blend. Snap near endpoints only for one interpolated sample.
		if (blend_frames)
		{
			long blend_frame_index = real_truncate(blend_frame);

			g_sampling_settings.blend_frame_index = PIN(blend_frame_index, 0, last_frame);
			g_sampling_settings.blend_next_frame_index = PIN(blend_frame_index + 1, 0, last_frame);
			g_sampling_settings.blend_frame_fraction = blend_frame - (real)g_sampling_settings.blend_frame_index;
			g_sampling_settings.next_frame_index = PIN(g_sampling_settings.frame_index + 1, 0, last_frame);
			g_sampling_settings.frame_fraction = frame - (real)g_sampling_settings.frame_index;
			g_sampling_settings.blend_fraction = blend_fraction;
		}
		else if (interpolate)
		{
			if (frame_index != last_frame)
			{
				long next_frame_index = frame_index + 1;

				g_sampling_settings.next_frame_index = PIN(next_frame_index, 0, last_frame);
				g_sampling_settings.frame_fraction = frame - (real)frame_index;
				if (g_sampling_settings.frame_fraction < k_animation_epsilon)
				{
					g_sampling_settings.frame_fraction = 0.0f;
					interpolate = false;
				}
				else if (g_sampling_settings.frame_fraction > k_animation_nearly_one)
				{
					g_sampling_settings.frame_index = next_frame_index;
					g_sampling_settings.frame_fraction = 0.0f;
					interpolate = false;
				}
			}
			else
			{
				interpolate = false;
			}
		}

		// Inherited clips have their own node count and a map to destination nodes.
		g_sampling_settings.node_kind = _animation_nodes_own;
		if (g_sampling_settings.inheritance)
		{
			g_sampling_settings.node_kind = (inheritance->flags & k_graph_inherits_only_rotations_except_root_flag) ?
				_animation_nodes_inherited_rotations : _animation_nodes_inherited;
			g_sampling_settings.node_count = g_sampling_settings.animation->node_count;
		}
		else
		{
			g_sampling_settings.node_count = g_sampling_settings.animation->node_count;
			if (g_sampling_settings.destination_node_count <= g_sampling_settings.node_count)
			{
				g_sampling_settings.node_count = g_sampling_settings.destination_node_count;
			}
		}

		// Full weight allows a base pose to go straight into the destination.
		g_sampling_settings.blend_method = _animation_blend_method_write;
		bool full_weight = weight > k_animation_nearly_one;
		if (animation->type == _animation_type_overlay)
		{
			g_sampling_settings.blend_method = full_weight ? _animation_blend_method_overlay : _animation_blend_method_weighted_overlay;
			g_sampling_settings.blend_weight = weight;
		}
		else if (!full_weight)
		{
			g_sampling_settings.blend_method = _animation_blend_method_blend;
			g_sampling_settings.blend_weight = weight;
		}
		// The port blends at weight 1 to mix two samples (see "Two frames"). This skips parent
		// corrections, normalizes rotations and scales inherited root Z.
		PORT_SET_IF(blend_frames && g_sampling_settings.blend_method == _animation_blend_method_write,
			g_sampling_settings.blend_method, _animation_blend_method_blend);

		/* The bit flags follow the animated data: one bit vector of whole dwords each for rotation,
		   translation and scale, first those of the static data, then those of the animated data. */
		if (animation->type == _animation_type_base && data->sizes->static_data_size != 0)
		{
			long flags_size;

			byte *static_data = data->data;

			// Per-frame and keyframe tables both start with the codec byte.
			// Static channels always use set 0, the whole-frame decoders.
			g_sampling_settings.codec_data = (s_animation_frame_table *)static_data;
			g_sampling_settings.decoders =
				g_animation_codec_table[g_sampling_settings.codec_data->codec].decoders[0];
			g_sampling_settings.rotation_bit_flags = data->data + data->sizes->static_data_size + data->sizes->animated_data_size;
			flags_size = NODE_FLAGS_SIZE(data->node_count);
			g_sampling_settings.translation_bit_flags = data->data + data->sizes->static_data_size + data->sizes->animated_data_size + flags_size;
			flags_size = NODE_FLAGS_SIZE(data->node_count);
			g_sampling_settings.scale_bit_flags = data->data + data->sizes->static_data_size + data->sizes->animated_data_size + flags_size * (long)_animation_component_scale;
			g_sampling_settings.uses_interpolating_decoders = false;
			animation_dispatch_node_sampler();
		}

		// Only a direct write can apply parent corrections to the animated channels.
		if (data->sizes->animated_data_size != 0)
		{
			byte *animated_data;
			long flags_size;

			if (g_sampling_settings.blend_method == _animation_blend_method_write &&
				animation_prepare_parent_corrections(graph, animation, inheritance, node_count, transforms))
			{
				g_sampling_settings.blend_method = _animation_blend_method_write_corrected;
			}
			// Set 1 requests interpolation. Set 0 reads a whole frame.
			animated_data = data->data + data->sizes->static_data_size;
			g_sampling_settings.codec_data = (s_animation_frame_table *)animated_data;
			g_sampling_settings.decoders =
				g_animation_codec_table[g_sampling_settings.codec_data->codec].decoders[interpolate ? 1 : 0];
			g_sampling_settings.rotation_bit_flags = data->data + data->sizes->static_data_size + data->sizes->animated_data_size +
				data->sizes->static_node_flags_size;
			flags_size = NODE_FLAGS_SIZE(data->node_count);
			g_sampling_settings.translation_bit_flags = data->data + data->sizes->static_data_size + data->sizes->animated_data_size +
				data->sizes->static_node_flags_size + flags_size;
			flags_size = NODE_FLAGS_SIZE(data->node_count);
			g_sampling_settings.scale_bit_flags = data->data + data->sizes->static_data_size + data->sizes->animated_data_size +
				data->sizes->static_node_flags_size + flags_size * (long)_animation_component_scale;
			g_sampling_settings.uses_interpolating_decoders = interpolate;
			animation_dispatch_node_sampler();
		}
	}
}

// The pragma keeps node_mask_and a real call, to match the original's code.
#pragma inline_depth(0)
// Returns the intersection of two node masks. NULL means all nodes.
// If either pointer is NULL, the result is the other pointer. Two NULL pointers give NULL.
// Distinct non-NULL masks overwrite a shared buffer. Copy its result before
// passing it as other with a different non-NULL mask.
// @retail 0x279d40
dword const *node_masks_combine(dword const *mask, dword const *other)
{
	dword const *result = NULL;

	if (mask)
	{
		if (other && mask != other)
		{
			memcpy(g_animation_combined_node_mask, mask, sizeof(g_animation_combined_node_mask));
			node_mask_and(g_animation_combined_node_mask, other);
			result = g_animation_combined_node_mask;
		}
		else
		{
			result = mask;
		}
	}
	else if (other)
	{
		result = other;
	}
	return result;
}
#pragma inline_depth(255)

// Samples an animation of the graph at a frame position, cut to a whole frame unless interpolate is set.
// Prefetches the start of the animation's data first.
// @retail 0x279d80
void animation_graph_sample_frame(s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real frame, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms, bool interpolate)
{
	s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);
	s_animation_data data;
	long size;
	byte *address;

	animation_graph_get_codec_input(&data, graph, animation_id);
	address = data.data;
	size = MIN(animation_data_size(data.sizes), k_animation_prefetch_limit);
	for (; address < data.data + size; address += k_processor_cache_line_size)
	{
		_mm_prefetch((char const *)address, _MM_HINT_T0);
	}
	animation_sample_clip_nodes(&data, frame, weight, graph, animation, node_count, inheritance, node_mask, transforms, interpolate,
		false, 0.0f, 0.0f);
}

// Samples the aiming pose for a yaw (negative is right) and a pitch (negative is down) in radians.
// An aiming screen is an animation whose frames form a grid. Each row is a pitch step, the lowest first.
// Each column is a yaw step, the rightmost first. The sampler requests interpolation between columns
// and a blend of the rows on either side of the pitch. Near a row it uses that row alone.
// See "Two frames" below for the limits on direct writes.
// @retail 0x279e40
void animation_sample_aiming_screen(s_aiming_screen const *screen, s_graph_tag *graph, c_animation_in_graph animation_id, long node_count,
	real yaw, real pitch, real weight, s_graph_inheritance *inheritance, dword const *node_mask,
	real_quaternion_transform *transforms)
{
	s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);
	s_animation_data data;
	long right_frame_count;
	long left_frame_count;
	long yaw_frame_count;
	long down_frame_count;
	long up_frame_count;
	real yaw_per_frame;
	real yaw_frames;
	real yaw_frame;
	real pitch_per_frame;
	real pitch_frames;
	real pitch_frame;
	real lower_row;
	real upper_row;
	real lower_frame;
	real upper_frame;
	real fraction;

	animation_graph_get_codec_input(&data, graph, animation_id);
	left_frame_count = screen->left_frame_count;
	right_frame_count = screen->right_frame_count;
	yaw_frame_count = right_frame_count + left_frame_count + 1;
	up_frame_count = screen->up_frame_count;
	down_frame_count = screen->down_frame_count;

	// Measure aim from straight ahead using each direction's own spacing.
	yaw_per_frame = yaw < 0.0f ? screen->right_yaw_per_frame : screen->left_yaw_per_frame;
	yaw_frames = yaw_per_frame < k_animation_epsilon ? 0.0f : yaw / yaw_per_frame;
	yaw_frames = PIN(yaw_frames, (real)-right_frame_count, (real)left_frame_count);
	yaw_frame = (real)right_frame_count + yaw_frames;

	pitch_per_frame = pitch < 0.0f ? screen->down_pitch_per_frame : screen->up_pitch_per_frame;
	pitch_frames = pitch_per_frame < k_animation_epsilon ? 0.0f : pitch / pitch_per_frame;
	pitch_frames = PIN(pitch_frames, (real)-down_frame_count, (real)up_frame_count);
	pitch_frame = (real)down_frame_count + pitch_frames;

	// Find the same column in the rows bracketing the pitch.
	lower_row = (real)floor(pitch_frame);
	upper_row = (real)ceil(pitch_frame);
	lower_row = PIN(lower_row, 0.0f, (real)(down_frame_count + up_frame_count));
	upper_row = PIN(upper_row, 0.0f, (real)(down_frame_count + up_frame_count));
	lower_frame = (real)yaw_frame_count * lower_row + yaw_frame;
	upper_frame = (real)yaw_frame_count * upper_row + yaw_frame;
	// Close to either row, use that row alone.
	fraction = pitch_frame - lower_row;
	if (fraction < k_animation_epsilon)
	{
		animation_sample_clip_nodes(&data, lower_frame, weight, graph, animation, node_count, inheritance, node_mask, transforms,
			true, false, 0.0f, 0.0f);
	}
	else if (upper_row - pitch_frame < k_animation_epsilon)
	{
		animation_sample_clip_nodes(&data, upper_frame, weight, graph, animation, node_count, inheritance, node_mask, transforms,
			true, false, 0.0f, 0.0f);
	}
	else
	{
		animation_sample_clip_nodes(&data, lower_frame, weight, graph, animation, node_count, inheritance, node_mask, transforms,
			true, true, upper_frame, fraction);
	}
}

// Samples an animation at a fraction (0 to 1) of its length, requesting interpolation.
// @retail 0x27a060
void animation_sample_by_ratio(s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real ratio, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms)
{
	s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);
	s_animation_data data;
	real last_frame;

	animation_graph_get_codec_input(&data, graph, animation_id);
	last_frame = (real)(animation->frame_count - 1) + k_animation_epsilon;
	real const frame = PIN(last_frame * ratio, 0.0f, last_frame);
	animation_sample_clip_nodes(&data, frame, weight, graph, animation, node_count,
		inheritance, node_mask, transforms, true,
		false, 0.0f, 0.0f);
}

/* a transform whose rotation is quantized to four signed words (0x18 bytes) */
struct s_quantized_transform
{
	short rotation[k_animation_quaternion_component_count];
	point3f translation;
	real scale;
};

/* a node an animation places in object space (0x1c bytes): the node's transform in the object's space, and
   which parts of its children's transforms it corrects */
struct s_object_space_parent_node
{
	short node_index;
	word rotation_flag : 1;
	word translation_flag : 1;
	word scale_flag : 1;
	word unknown_parent_flag_bits : 13;
	s_quantized_transform transform;
};

/* Unpacks the transform and normalizes its rotation with an approximate inverse square root.
   The arithmetic shifts by 0x10 recover the four signed 16-bit components.
   The first shuffle (0x4e) exchanges the two pairs of squared components. After the first
   addition, 0x11 selects lanes 1, 0, 1, 0. The next addition gives the squared length
   in every lane. */
__forceinline void quantized_transform_decompress(s_quantized_transform const *in, real_quaternion_transform *out)
{
	// Keep the local copies for the original compiler's register assignments.
	s_quantized_transform const *packed_transform = in;
	real_quaternion_transform *result = out;

	__asm
	{
		mov ecx, packed_transform
		mov eax, result
		movq mm3, [ecx]
		punpcklwd mm1, mm3
		punpckhwd mm2, mm3
		psrad mm1, 0x10
		psrad mm2, 0x10
		cvtpi2ps xmm1, mm1
		cvtpi2ps xmm2, mm2
		emms
		movlhps xmm1, xmm2
		movaps xmm0, xmm1
		mulps xmm0, xmm1
		movaps xmm3, xmm0
		shufps xmm3, xmm3, 0x4e
		addps xmm0, xmm3
		movaps xmm4, xmm0
		shufps xmm4, xmm4, 0x11
		addps xmm0, xmm4
		ESTIMATE_INVERSE_ROOTS_XMM0
		mulps xmm1, xmm0
		movaps [eax], xmm1
	}
	out->position = in->translation;
	out->scale = in->scale;
}

/* the correction of each node that animation_prepare_parent_corrections marks; aligned to 16 bytes because
   the samplers read it with aligned SSE loads */
__declspec(align(16)) real_quaternion_transform g_animation_parent_corrections[k_animation_node_limit];

#define NODE_MASK_SET(mask, index, value) \
	if (value) \
	{ \
		(mask)[(index) >> k_bit_vector_dword_shift] |= 1 << ((index) & k_bit_vector_dword_mask); \
	} \
	else \
	{ \
		(mask)[(index) >> k_bit_vector_dword_shift] &= ~(1 << ((index) & k_bit_vector_dword_mask)); \
	}

// Computes a correction for each child of the nodes that the clip places in object space. It is meant
// to put the child where it would be if its parent stood at the transform stored in the clip.
// The results go by child index to g_animation_parent_corrections and the three masks of corrected nodes.
// Returns true for any listed parent and child in range, regardless of the destination mask or
// correction flags. Inherited parents need a mapping.
// Each correction gives the authored parent transform relative to its current object-space
// transform. Zero scale uses 10000 as its inverse. Parent flags select child components.
// The samplers add all three offsets to the first position coordinate (i), leaving j and k unchanged.
// @retail 0x27a100
bool __stdcall animation_prepare_parent_corrections(s_graph_tag *graph, s_animation *animation, s_graph_inheritance *inheritance,
	long node_count, real_quaternion_transform *transforms)
{
	bool result = false;
	long i;

	if (animation->object_space_parent_node_count <= 0)
		goto done;
	for (i = 0; i < animation->object_space_parent_node_count; i++)
	{
		s_object_space_parent_node *entry = &animation->object_space_parent_nodes[i];
		long node_index = entry->node_index;

		if (inheritance)
		{
			// A set bit means that the map has a destination for the node.
			if (!(inheritance->node_map_flags[node_index >> k_bit_vector_dword_shift] & (1 << (node_index & k_bit_vector_dword_mask))))
			{
				continue;
			}
			node_index = inheritance->node_map[node_index];
		}
		if (node_index >= 0 && node_index < node_count)
		{
			s_graph_node *node = &graph->nodes[node_index];
			long parent_index = node->parent_index;
			__declspec(align(16)) real_quaternion_transform parent = transforms[node_index];
			__declspec(align(16)) real_quaternion_transform inverse;
			__declspec(align(16)) real_quaternion_transform authored_parent;
			__declspec(align(16)) real_quaternion_transform parent_correction;
			long child_index;

			// Accumulate the current parent transform all the way to the root.
			while (parent_index != NONE)
			{
				quaternion_transform_multiply(&transforms[parent_index], &parent, &parent);
				parent_index = graph->nodes[parent_index].parent_index;
			}

			// Compute one correction for this parent and copy it to each child in range.
			quaternion_transform_invert(&parent, &inverse);
			quantized_transform_decompress(&entry->transform, &authored_parent);
			quaternion_transform_multiply(&inverse, &parent_correction, &authored_parent);
			for (child_index = node->first_child_index; child_index >= 0;
				child_index = graph->nodes[child_index].next_sibling_index)
			{
				if (child_index < node_count)
				{
					g_animation_parent_corrections[child_index] = parent_correction;
					NODE_MASK_SET(g_animation_corrected_rotation_nodes, child_index, TEST_FIELD_BIT(entry->rotation_flag));
					NODE_MASK_SET(g_animation_corrected_translation_nodes, child_index, TEST_FIELD_BIT(entry->translation_flag));
					NODE_MASK_SET(g_animation_corrected_scale_nodes, child_index, TEST_FIELD_BIT(entry->scale_flag));
					result = true;
				}
			}
		}
	}
done:
	return result;
}

// Intersects the two sets of nodes in place, leaving the common nodes in mask.
// @retail 0x27a380
inline void node_mask_and(dword *mask, dword const *other)
{
	long i;

	for (i = 0; i < k_animation_node_mask_words; i++)
	{
		mask[i] &= other[i];
	}
}

/* the samplers, defined and explained below */
void animation_write_masked_frames(void);
void animation_write_masked_pose(void);
void animation_write_frames(void);
void animation_write_pose(void);
void animation_write_masked_inherited_frames(void);
void animation_write_masked_inherited_pose(void);
void animation_write_inherited_frames(void);
void animation_write_inherited_pose(void);
void animation_write_masked_restricted_frames(void);
void animation_write_masked_restricted_pose(void);
void animation_write_restricted_frames(void);
void animation_write_restricted_pose(void);
void animation_blend_masked_frames(void);
void animation_blend_masked_pose(void);
void animation_blend_frames(void);
void animation_blend_pose(void);
void animation_blend_masked_inherited_frames(void);
void animation_blend_masked_inherited_pose(void);
void animation_blend_inherited_frames(void);
void animation_blend_inherited_pose(void);
void animation_blend_masked_restricted_frames(void);
void animation_blend_masked_restricted_pose(void);
void animation_blend_restricted_frames(void);
void animation_blend_restricted_pose(void);
void animation_overlay_masked_frames(void);
void animation_overlay_masked_pose(void);
void animation_overlay_frames(void);
void animation_overlay_pose(void);
void animation_overlay_masked_inherited_frames(void);
void animation_overlay_masked_inherited_pose(void);
void animation_overlay_inherited_frames(void);
void animation_overlay_inherited_pose(void);
void animation_overlay_masked_restricted_frames(void);
void animation_overlay_masked_restricted_pose(void);
void animation_overlay_restricted_frames(void);
void animation_overlay_restricted_pose(void);
void animation_crossfade_masked_overlays(void);
void animation_weight_masked_overlay(void);
void animation_crossfade_overlays(void);
void animation_weight_overlay(void);
void animation_crossfade_masked_inherited_overlays(void);
void animation_weight_masked_inherited_overlay(void);
void animation_crossfade_inherited_overlays(void);
void animation_weight_inherited_overlay(void);
void animation_crossfade_masked_restricted_overlays(void);
void animation_weight_masked_restricted_overlay(void);
void animation_crossfade_restricted_overlays(void);
void animation_weight_restricted_overlay(void);
void animation_rebase_masked_frames(void);
void animation_rebase_masked_pose(void);
void animation_rebase_frames(void);
void animation_rebase_pose(void);
void animation_rebase_masked_inherited_frames(void);
void animation_rebase_masked_inherited_pose(void);
void animation_rebase_inherited_frames(void);
void animation_rebase_inherited_pose(void);
void animation_rebase_masked_restricted_frames(void);
void animation_rebase_masked_restricted_pose(void);
void animation_rebase_restricted_frames(void);
void animation_rebase_restricted_pose(void);

// Selects a pose writer for inherited rotations with translation and scale limited to the source root.
// @retail 0x27a5f0
void animation_dispatch_restricted_write(void)
{
	if (g_sampling_settings.destination_node_mask)
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_write_masked_restricted_frames();
		}
		else
		{
			animation_write_masked_restricted_pose();
		}
	}
	else
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_write_restricted_frames();
		}
		else
		{
			animation_write_restricted_pose();
		}
	}
}

// Selects a pose blend for inherited rotations with translation and scale limited to the root.
// @retail 0x27a620
void animation_dispatch_restricted_blend(void)
{
	if (g_sampling_settings.destination_node_mask)
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_blend_masked_restricted_frames();
		}
		else
		{
			animation_blend_masked_restricted_pose();
		}
	}
	else
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_blend_restricted_frames();
		}
		else
		{
			animation_blend_restricted_pose();
		}
	}
}

// Selects a full overlay for inherited rotations with translation and scale limited to the root.
// @retail 0x27a650
void animation_dispatch_restricted_overlay(void)
{
	if (g_sampling_settings.destination_node_mask)
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_overlay_masked_restricted_frames();
		}
		else
		{
			animation_overlay_masked_restricted_pose();
		}
	}
	else
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_overlay_restricted_frames();
		}
		else
		{
			animation_overlay_restricted_pose();
		}
	}
}

// Selects a weighted overlay for inherited rotations with translation and scale limited to the root.
// @retail 0x27a680
void animation_dispatch_restricted_weighted_overlay(void)
{
	if (g_sampling_settings.destination_node_mask)
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_crossfade_masked_restricted_overlays();
		}
		else
		{
			animation_weight_masked_restricted_overlay();
		}
	}
	else
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_crossfade_restricted_overlays();
		}
		else
		{
			animation_weight_restricted_overlay();
		}
	}
}

// Samples inherited rotations and takes translation and scale only from the root.
// With one sample, the sampler applies the prepared parent corrections to the destination.
// With two samples, it corrects only the second buffer. See "Two frames" below.
// @retail 0x27a6b0
void animation_dispatch_restricted_parent_correction(void)
{
	if (g_sampling_settings.destination_node_mask)
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_rebase_masked_restricted_frames();
		}
		else
		{
			animation_rebase_masked_restricted_pose();
		}
	}
	else
	{
		if (g_sampling_settings.blend_frames)
		{
			animation_rebase_restricted_frames();
		}
		else
		{
			animation_rebase_restricted_pose();
		}
	}
}

// Chooses how to write the pose by node mapping, destination mask and frame blending.
// @retail 0x27a3c0
void animation_dispatch_pose_write(void)
{
	if (g_sampling_settings.node_kind == _animation_nodes_own)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_write_masked_frames();
			}
			else
			{
				animation_write_masked_pose();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_write_frames();
			}
			else
			{
				animation_write_pose();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_write_masked_inherited_frames();
			}
			else
			{
				animation_write_masked_inherited_pose();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_write_inherited_frames();
			}
			else
			{
				animation_write_inherited_pose();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited_rotations)
	{
		animation_dispatch_restricted_write();
	}
}

// Chooses how to blend toward a pose by node mapping, destination mask and frame blending.
// @retail 0x27a430
void animation_dispatch_pose_blend(void)
{
	if (g_sampling_settings.node_kind == _animation_nodes_own)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_blend_masked_frames();
			}
			else
			{
				animation_blend_masked_pose();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_blend_frames();
			}
			else
			{
				animation_blend_pose();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_blend_masked_inherited_frames();
			}
			else
			{
				animation_blend_masked_inherited_pose();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_blend_inherited_frames();
			}
			else
			{
				animation_blend_inherited_pose();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited_rotations)
	{
		animation_dispatch_restricted_blend();
	}
}

// Chooses how to apply a full overlay by node mapping, destination mask and frame blending.
// @retail 0x27a4a0
void animation_dispatch_overlay(void)
{
	if (g_sampling_settings.node_kind == _animation_nodes_own)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_overlay_masked_frames();
			}
			else
			{
				animation_overlay_masked_pose();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_overlay_frames();
			}
			else
			{
				animation_overlay_pose();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_overlay_masked_inherited_frames();
			}
			else
			{
				animation_overlay_masked_inherited_pose();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_overlay_inherited_frames();
			}
			else
			{
				animation_overlay_inherited_pose();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited_rotations)
	{
		animation_dispatch_restricted_overlay();
	}
}

// Chooses how to apply a weighted overlay by node mapping, destination mask and frame blending.
// @retail 0x27a510
void animation_dispatch_weighted_overlay(void)
{
	if (g_sampling_settings.node_kind == _animation_nodes_own)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_crossfade_masked_overlays();
			}
			else
			{
				animation_weight_masked_overlay();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_crossfade_overlays();
			}
			else
			{
				animation_weight_overlay();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_crossfade_masked_inherited_overlays();
			}
			else
			{
				animation_weight_masked_inherited_overlay();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_crossfade_inherited_overlays();
			}
			else
			{
				animation_weight_inherited_overlay();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited_rotations)
	{
		animation_dispatch_restricted_weighted_overlay();
	}
}

// Selects and runs a sampler for parent corrections by node mapping, mask and frame blending.
// With one sample, the corrections reach the destination. With two samples, they reach only
// the second buffer. See "Two frames" below.
// @retail 0x27a580
void animation_dispatch_parent_correction(void)
{
	if (g_sampling_settings.node_kind == _animation_nodes_own)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_rebase_masked_frames();
			}
			else
			{
				animation_rebase_masked_pose();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_rebase_frames();
			}
			else
			{
				animation_rebase_pose();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited)
	{
		if (g_sampling_settings.destination_node_mask)
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_rebase_masked_inherited_frames();
			}
			else
			{
				animation_rebase_masked_inherited_pose();
			}
		}
		else
		{
			if (g_sampling_settings.blend_frames)
			{
				animation_rebase_inherited_frames();
			}
			else
			{
				animation_rebase_inherited_pose();
			}
		}
	}
	else if (g_sampling_settings.node_kind == _animation_nodes_inherited_rotations)
	{
		animation_dispatch_restricted_parent_correction();
	}
}

// Runs the node sampler for the current blend method.
// @retail 0x279860
void animation_dispatch_node_sampler(void)
{
	if (g_sampling_settings.blend_method == _animation_blend_method_write)
	{
		animation_dispatch_pose_write();
	}
	else if (g_sampling_settings.blend_method == _animation_blend_method_blend)
	{
		animation_dispatch_pose_blend();
	}
	else if (g_sampling_settings.blend_method == _animation_blend_method_overlay)
	{
		animation_dispatch_overlay();
	}
	else if (g_sampling_settings.blend_method == _animation_blend_method_weighted_overlay)
	{
		animation_dispatch_weighted_overlay();
	}
	else if (g_sampling_settings.blend_method == _animation_blend_method_write_corrected)
	{
		animation_dispatch_parent_correction();
	}
}

/* The samplers decode rotation, translation and scale in separate passes and apply the values
   to the destination transforms. Each set bit in the animation's node flags counts as a channel,
   even when the node is not decoded because it has no destination or is outside the destination mask.
   The s_animation_output casts let the decoders treat a transform's position (x, y, z)
   as a translation vector (i, j, k) in the same storage.

   The sampler names identify the blend method (e_animation_blend_method).
   write decodes into the destination.
   blend moves the destination toward the decoded value by blend_weight.
   overlay multiplies rotations and scales and adds translations.
   weight and crossfade overlay by blend_weight.
   rebase applies parent corrections to flagged components of the current decoder output.

   Node kinds (e_animation_node_kind).
   inherited maps joints of another graph to this skeleton, by the map in s_graph_inheritance.
   restricted does too, taking translation and scale only from the root.
   Otherwise source and destination indices match. The comments call such a node local.
   They call a node that goes through the map inherited or mapped.

   masked skips nodes outside destination_node_mask. In the comments a masked node is one
   that the mask selects.

   Two frames. blend_frames selects samplers named frames or crossfade. Blends and overlays
   mix the two buffers by blend_fraction. write and rebase decode the first sample directly
   into the destination, so the blend reads a stale first buffer. Neither stores the mix
   in the destination. write assumes component_apply is unreachable (__assume(0)).
   rebase corrects only the second buffer, then resets the output pointer to the first.
   For _animation_nodes_own the loop advances past that buffer and the next decoded node
   writes beyond it. Inherited nodes reset the pointer for each first sample. */

/* Sample buffers for one node component. The first also holds the mixed result. */
PRIVATE __declspec(align(16)) s_animation_output g_animation_second_frame_output;
PRIVATE __declspec(align(16)) s_animation_output g_animation_first_frame_output;

#define k_real_sign_mask 0x80000000

/* the sign bit of the first lane */
static __declspec(align(16)) dword const g_animation_quaternion_sign_mask[k_animation_quaternion_component_count] = { k_real_sign_mask, 0, 0, 0 };

/* Moves destination toward source by fraction along the shorter arc and normalizes it with an
   approximate inverse square root. Both addresses need 16-byte alignment. The 0x55 shuffles
   broadcast lane 1 to finish the dot product and squared length. The zero shuffles broadcast lane 0. */
__forceinline void quaternion_blend(quaternionf *destination, quaternionf const *source, real fraction)
{
	__asm
	{
		mov eax, destination
		mov ebx, source
		movaps xmm0, [eax]
		movaps xmm7, xmm0
		movaps xmm2, [ebx]
		mulps xmm0, xmm2
		movhlps xmm1, xmm0
		addps xmm0, xmm1
		movaps xmm1, xmm0
		shufps xmm1, xmm1, 0x55
		addss xmm0, xmm1
		movss xmm3, fraction
		shufps xmm3, xmm3, 0
		andps xmm0, g_animation_quaternion_sign_mask
		shufps xmm0, xmm0, 0
		xorps xmm2, xmm0
		subps xmm2, xmm7
		mulps xmm2, xmm3
		addps xmm2, xmm7
		movaps xmm0, xmm2
		mulps xmm0, xmm2
		movhlps xmm7, xmm0
		addps xmm0, xmm7
		movaps xmm7, xmm0
		shufps xmm7, xmm7, 0x55
		addss xmm0, xmm7
		ESTIMATE_INVERSE_ROOT_XMM0
		shufps xmm0, xmm0, 0
		mulps xmm2, xmm0
		mov eax, destination
		movaps [eax], xmm2
	}
}

/* Multiplies left by right and stores the product in result. As a rotation it applies right first, then
   left. All three addresses must be aligned to 16 bytes. Either input can also hold the product.
   From low to high the lanes are i, j, k, w. On the left, 0x24 gives (i,j,k,i) and 0xff
   gives (w,w,w,w). The two 0x49 shuffles turn (i,j,k,i) into (j,k,i,j) and then (k,i,j,k).
   On the right, 0x3f gives (w,w,w,i), 0x52 gives (k,i,j,j) and 0x89 gives (j,k,i,k).
   Each xor reverses the sign of the product in the w lane. */
__forceinline void quaternion_multiply(quaternionf const *left, quaternionf const *right, quaternionf *result)
{
	__declspec(align(16)) dword sign[k_animation_quaternion_component_count] = { 0, 0, 0, k_real_sign_mask };

	__asm
	{
		mov eax, left
		movaps xmm0, [eax]
		mov eax, right
		movaps xmm1, [eax]
		movaps xmm3, xmm0
		movaps xmm7, xmm1
		shufps xmm0, xmm0, 0x24
		shufps xmm3, xmm3, 0xff
		shufps xmm7, xmm7, 0x3f
		mulps xmm3, xmm1
		mulps xmm7, xmm0
		shufps xmm0, xmm0, 0x49
		movaps xmm6, xmm1
		xorps xmm7, sign
		shufps xmm6, xmm6, 0x52
		addps xmm3, xmm7
		mulps xmm6, xmm0
		shufps xmm0, xmm0, 0x49
		xorps xmm6, sign
		shufps xmm1, xmm1, 0x89
		addps xmm3, xmm6
		mulps xmm0, xmm1
		mov eax, result
		subps xmm3, xmm0
		movaps [eax], xmm3
	}
}

// Blends from start to end without limiting the fraction to the interval from zero to one.
__forceinline real interpolate_real(real start, real end, real fraction)
{
	return (end - start) * fraction + start;
}

// Moves only the node's position toward the source position.
__forceinline void output_position_blend(s_animation_output *destination, s_animation_output const *source,
	real const &fraction)
{
	destination->position.i = (source->position.i - destination->position.i) * fraction + destination->position.i;
	destination->position.j = (source->position.j - destination->position.j) * fraction + destination->position.j;
	destination->position.k = (source->position.k - destination->position.k) * fraction + destination->position.k;
}

// Blends only the node's scale toward the source scale.
__forceinline void output_scale_blend(s_animation_output *destination, s_animation_output const *source,
	real const &fraction)
{
	destination->scale = (source->scale - destination->scale) * fraction + destination->scale;
}

/* Returns true and writes the destination index if the source node has a destination.
   A local node keeps its index. An inherited node needs a mapping flag and an index in range.
   Otherwise the function returns false and leaves destination_index alone. */
__forceinline bool node_destination_get(s_graph_inheritance const *inheritance, long node_kind, long node_index, long *destination_index)
{
	if (node_kind == _animation_nodes_own)
	{
		*destination_index = node_index;
		return true;
	}
	if (inheritance->node_map_flags[node_index >> k_bit_vector_dword_shift] & (1 << (node_index & k_bit_vector_dword_mask)))
	{
		long index = inheritance->node_map[node_index];

		if (index >= 0 && index < g_sampling_settings.destination_node_count)
		{
			*destination_index = index;
			return true;
		}
	}
	return false;
}

// Returns true if the mask includes the node at index.
__forceinline bool node_flags_test(dword const *flags, long index)
{
	bool result = (flags[index >> k_bit_vector_dword_shift] & (1 << (index & k_bit_vector_dword_mask))) != 0;

	return result;
}

/* decodes a component (e_animation_component) of the current node */
__forceinline void component_decode(long component)
{
	if (component == _animation_component_rotation)
	{
		g_sampling_settings.decoders.rotation();
	}
	else if (component == _animation_component_translation)
	{
		g_sampling_settings.decoders.translation();
	}
	else
	{
		g_sampling_settings.decoders.scale();
	}
}

/* Blends one component of the two sample buffers by blend_fraction and stores the result in the first. */
__forceinline void component_blend_frames(long component)
{
	if (component == _animation_component_rotation)
	{
		quaternion_blend(&g_animation_first_frame_output.rotation, &g_animation_second_frame_output.rotation, g_sampling_settings.blend_fraction);
	}
	else if (component == _animation_component_translation)
	{
		g_animation_first_frame_output.position.i = interpolate_real(
			g_animation_first_frame_output.position.i,
			g_animation_second_frame_output.position.i, g_sampling_settings.blend_fraction);
		g_animation_first_frame_output.position.j = interpolate_real(
			g_animation_first_frame_output.position.j,
			g_animation_second_frame_output.position.j, g_sampling_settings.blend_fraction);
		g_animation_first_frame_output.position.k = interpolate_real(
			g_animation_first_frame_output.position.k,
			g_animation_second_frame_output.position.k, g_sampling_settings.blend_fraction);
	}
	else
	{
		output_scale_blend(&g_animation_first_frame_output, &g_animation_second_frame_output, g_sampling_settings.blend_fraction);
	}
}

/* Scales the inherited source root's Z translation by root_z_scale in the first buffer.
   Direct writes bypass scaling. */
__forceinline void root_offset_scale(long node_kind, long component, long node_index)
{
	if (component == _animation_component_translation && node_kind != _animation_nodes_own && node_index == 0)
	{
		g_animation_first_frame_output.position.k = g_sampling_settings.inheritance->root_z_scale * g_animation_first_frame_output.position.k;
	}
}

/* Blends or overlays one component from the first sample buffer onto the destination.
   _animation_blend_method_write_corrected applies flagged parent corrections to the decoder output. */
__forceinline void component_apply(long blend_method, long component, s_animation_output *destination, long node_index)
{
	/* Move the existing pose toward the sample. */
	if (blend_method == _animation_blend_method_blend)
	{
		if (component == _animation_component_rotation)
		{
			quaternion_blend(&destination->rotation, &g_animation_first_frame_output.rotation, g_sampling_settings.blend_weight);
		}
		else if (component == _animation_component_translation)
		{
			output_position_blend(destination, &g_animation_first_frame_output, g_sampling_settings.blend_weight);
		}
		else
		{
			output_scale_blend(destination, &g_animation_first_frame_output, g_sampling_settings.blend_weight);
		}
	}
	/* Apply the full change relative to the existing pose. */
	else if (blend_method == _animation_blend_method_overlay)
	{
		if (component == _animation_component_rotation)
		{
			quaternion_multiply(&destination->rotation, &g_animation_first_frame_output.rotation, &destination->rotation);
		}
		else if (component == _animation_component_translation)
		{
			destination->position.i = destination->position.i + g_animation_first_frame_output.position.i;
			destination->position.j = destination->position.j + g_animation_first_frame_output.position.j;
			destination->position.k = destination->position.k + g_animation_first_frame_output.position.k;
		}
		else
		{
			destination->scale = destination->scale * g_animation_first_frame_output.scale;
		}
	}
	/* Scale the change by the overlay weight first. */
	else if (blend_method == _animation_blend_method_weighted_overlay)
	{
		if (component == _animation_component_rotation)
		{
			/* Blend from the identity toward the decoded rotation without normalizing the result.
			   The identity's w is 1 or -1 to match the sign of the decoded w. */
			real identity_w = 1.0f;
			real fraction = g_sampling_settings.blend_weight;

			*(dword *)&identity_w |= *(dword *)&g_animation_first_frame_output.rotation.w & k_real_sign_mask;
			g_animation_first_frame_output.rotation.w -= identity_w;
			g_animation_first_frame_output.rotation.i *= fraction;
			g_animation_first_frame_output.rotation.j *= fraction;
			g_animation_first_frame_output.rotation.k *= fraction;
			g_animation_first_frame_output.rotation.w *= fraction;
			g_animation_first_frame_output.rotation.w += identity_w;
			quaternion_multiply(&destination->rotation, &g_animation_first_frame_output.rotation, &destination->rotation);
		}
		else if (component == _animation_component_translation)
		{
			destination->position.i = g_sampling_settings.blend_weight * g_animation_first_frame_output.position.i + destination->position.i;
			destination->position.j = g_sampling_settings.blend_weight * g_animation_first_frame_output.position.j + destination->position.j;
			destination->position.k = g_sampling_settings.blend_weight * g_animation_first_frame_output.position.k + destination->position.k;
		}
		else
		{
			destination->scale = ((g_animation_first_frame_output.scale - 1.0f) * g_sampling_settings.blend_weight + 1.0f) * destination->scale;
		}
	}
	/* Only the components marked by the parent receive a correction. */
	else if (blend_method == _animation_blend_method_write_corrected)
	{
		if (component == _animation_component_rotation)
		{
			if (node_flags_test(g_animation_corrected_rotation_nodes, node_index))
			{
				quaternion_multiply(&g_animation_parent_corrections[node_index].rotation, &g_animation_decode_output->rotation, &g_animation_decode_output->rotation);
			}
		}
		else if (component == _animation_component_translation)
		{
			if (node_flags_test(g_animation_corrected_translation_nodes, node_index))
			{
				s_animation_output *current = g_animation_decode_output;

				/* The original adds all three translation offsets to i (X), leaving j (Y) and k (Z) unchanged. */
				current->position.i = g_animation_parent_corrections[node_index].position.x + current->position.i;
				current->position.i = g_animation_parent_corrections[node_index].position.y + current->position.i;
				current->position.i = g_animation_parent_corrections[node_index].position.z + current->position.i;
			}
		}
		else
		{
			if (node_flags_test(g_animation_corrected_scale_nodes, node_index))
			{
				real scale = g_animation_parent_corrections[node_index].scale;

				g_animation_decode_output->scale = scale * g_animation_decode_output->scale;
			}
		}
	}
}

/* Decodes one component for the selected nodes and applies it according to the blend method.
   A zero byte of bit flags skips eight nodes. The channel indices count only the nodes with
   their bit set, as the codecs store no others. blend_frames requests a second sample.
   Only blends and overlays use the mixed result. See "Two frames" above for direct writes.
   Interpolation between frames within one sample is up to the decoders in g_sampling_settings. */
__forceinline void sample_component(long blend_method, long node_kind, bool use_destination_mask,
	bool blend_frames, long component, byte const *&bit_flags, long &node_index, long node_count,
	s_graph_inheritance const *const &inheritance)
{
	bool in_place = blend_method == _animation_blend_method_write || blend_method == _animation_blend_method_write_corrected;
	s_animation_output *destination = (s_animation_output *)g_sampling_settings.destination_transforms;

	// The decoder writes into the destination itself, or into a buffer for blending or overlaying.
	g_animation_decode_output = in_place ? destination : &g_animation_first_frame_output;
	bit_flags = component == _animation_component_rotation ? g_sampling_settings.rotation_bit_flags :
		(component == _animation_component_translation ? g_sampling_settings.translation_bit_flags :
		g_sampling_settings.scale_bit_flags);
	for (node_index = 0; node_index < node_count; )
	{
		long flags = *bit_flags++;

		/* A clear byte skips a whole group without consuming any channels. */
		if (flags == 0)
		{
			node_index += (long)k_animation_nodes_per_flag_byte;
			if (node_kind == _animation_nodes_own)
			{
				if (in_place)
				{
					g_animation_decode_output += (long)k_animation_nodes_per_flag_byte;
				}
				else
				{
					destination += (long)k_animation_nodes_per_flag_byte;
				}
			}
		}
		else
		{
			long last = node_index + (long)k_animation_nodes_per_flag_byte > node_count ?
				node_count : node_index + (long)k_animation_nodes_per_flag_byte;

			for (; node_index < last; node_index++)
			{
				if (flags & 1)
				{
					// Map the source node before testing the destination mask.
					long destination_index;

					if (node_destination_get(inheritance, node_kind, node_index, &destination_index) &&
						(!use_destination_mask || node_flags_test(g_sampling_settings.destination_node_mask, destination_index)))
					{
						if (node_kind != _animation_nodes_own)
						{
							destination = (s_animation_output *)g_sampling_settings.destination_transforms + destination_index;
							if (in_place)
							{
								g_animation_decode_output = destination;
							}
						}
						component_decode(component);
						if (!blend_frames && !in_place)
						{
							root_offset_scale(node_kind, component, node_index);
						}
						long saved_frame_index;
						long saved_next_frame_index;
						real saved_frame_fraction;

						// Sample the second frame pair and mix the buffers. See "Two frames" above.
						if (blend_frames)
						{
							saved_frame_index = g_sampling_settings.frame_index;
							saved_next_frame_index = g_sampling_settings.next_frame_index;
							saved_frame_fraction = g_sampling_settings.frame_fraction;
							g_sampling_settings.frame_index = g_sampling_settings.blend_frame_index;
							g_sampling_settings.next_frame_index = g_sampling_settings.blend_next_frame_index;
							g_sampling_settings.frame_fraction = g_sampling_settings.blend_frame_fraction;
							g_animation_decode_output = &g_animation_second_frame_output;
							component_decode(component);
							component_blend_frames(component);
							if (blend_method != _animation_blend_method_write_corrected)
							{
								root_offset_scale(node_kind, component, node_index);
							}
							if (blend_method == _animation_blend_method_write)
							{
								__assume(0);
							}
						}
						component_apply(blend_method, component, destination, node_kind == _animation_nodes_own ? node_index : destination_index);
						if (blend_frames)
						{
							g_sampling_settings.frame_index = saved_frame_index;
							g_sampling_settings.next_frame_index = saved_next_frame_index;
							g_sampling_settings.frame_fraction = saved_frame_fraction;
							g_animation_decode_output = &g_animation_first_frame_output;
						}
					}
					// The channel is used up even where the node was left out.
					if (component == _animation_component_rotation)
					{
						g_animation_rotation_channel_index++;
					}
					else if (component == _animation_component_translation)
					{
						g_animation_translation_channel_index++;
					}
					else
					{
						g_animation_scale_channel_index++;
					}
				}
				if (node_kind == _animation_nodes_own)
				{
					if (in_place)
					{
						g_animation_decode_output++;
					}
					else
					{
						destination++;
					}
				}
				flags >>= 1;
			}
		}
	}
}

/* Samples rotation, translation and scale in separate passes. Restricted inheritance limits
   translation and scale to the source root. The variants below arrange the loop variables
   and calls differently to match the original's code. */
__forceinline void sample_all_components(long blend_method, long node_kind, bool use_destination_mask, bool blend_frames)
{
	long node_index;
	byte const *bit_flags;
	long node_count = g_sampling_settings.node_count;

	g_animation_rotation_channel_index = 0;
	g_animation_translation_channel_index = 0;
	g_animation_scale_channel_index = 0;
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_rotation,
		bit_flags, node_index, node_count, g_sampling_settings.inheritance);
	if (node_kind == _animation_nodes_inherited_rotations && node_count > k_animation_root_only_count)
	{
		node_count = k_animation_root_only_count;
	}
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_translation,
		bit_flags, node_index, node_count, g_sampling_settings.inheritance);
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_scale,
		bit_flags, node_index, node_count, g_sampling_settings.inheritance);
}

/* Blends or overlays a decoded component, or applies its parent correction.
   This is the version of component_apply used by ANIMATION_SAMPLE_NODE_COMPONENT.
   The last product is written the other way around to match the original's code. */
__forceinline void animation_apply_decoded_component(long blend_method, long component, s_animation_output *destination, long node_index)
{
	/* Move the existing pose toward the sample. */
	if (blend_method == _animation_blend_method_blend)
	{
		if (component == _animation_component_rotation)
		{
			quaternion_blend(&destination->rotation, &g_animation_first_frame_output.rotation, g_sampling_settings.blend_weight);
		}
		else if (component == _animation_component_translation)
		{
			output_position_blend(destination, &g_animation_first_frame_output, g_sampling_settings.blend_weight);
		}
		else
		{
			output_scale_blend(destination, &g_animation_first_frame_output, g_sampling_settings.blend_weight);
		}
	}
	/* Apply the full change relative to the existing pose. */
	else if (blend_method == _animation_blend_method_overlay)
	{
		if (component == _animation_component_rotation)
		{
			quaternion_multiply(&destination->rotation, &g_animation_first_frame_output.rotation, &destination->rotation);
		}
		else if (component == _animation_component_translation)
		{
			destination->position.i = destination->position.i + g_animation_first_frame_output.position.i;
			destination->position.j = destination->position.j + g_animation_first_frame_output.position.j;
			destination->position.k = destination->position.k + g_animation_first_frame_output.position.k;
		}
		else
		{
			destination->scale = destination->scale * g_animation_first_frame_output.scale;
		}
	}
	/* Scale the change by the overlay weight first. */
	else if (blend_method == _animation_blend_method_weighted_overlay)
	{
		if (component == _animation_component_rotation)
		{
			/* Blend from the identity toward the decoded rotation without normalizing the result.
			   The identity's w is 1 or -1 to match the sign of the decoded w. */
			real identity_w = 1.0f;
			real fraction = g_sampling_settings.blend_weight;

			*(dword *)&identity_w |= *(dword *)&g_animation_first_frame_output.rotation.w & k_real_sign_mask;
			g_animation_first_frame_output.rotation.w -= identity_w;
			g_animation_first_frame_output.rotation.i *= fraction;
			g_animation_first_frame_output.rotation.j *= fraction;
			g_animation_first_frame_output.rotation.k *= fraction;
			g_animation_first_frame_output.rotation.w *= fraction;
			g_animation_first_frame_output.rotation.w += identity_w;
			quaternion_multiply(&destination->rotation, &g_animation_first_frame_output.rotation, &destination->rotation);
		}
		else if (component == _animation_component_translation)
		{
			destination->position.i = g_sampling_settings.blend_weight * g_animation_first_frame_output.position.i + destination->position.i;
			destination->position.j = g_sampling_settings.blend_weight * g_animation_first_frame_output.position.j + destination->position.j;
			destination->position.k = g_sampling_settings.blend_weight * g_animation_first_frame_output.position.k + destination->position.k;
		}
		else
		{
			destination->scale = ((g_animation_first_frame_output.scale - 1.0f) * g_sampling_settings.blend_weight + 1.0f) * destination->scale;
		}
	}
	/* Only the components marked by the parent receive a correction. */
	else if (blend_method == _animation_blend_method_write_corrected)
	{
		if (component == _animation_component_rotation)
		{
			if (node_flags_test(g_animation_corrected_rotation_nodes, node_index))
			{
				quaternion_multiply(&g_animation_parent_corrections[node_index].rotation, &g_animation_decode_output->rotation, &g_animation_decode_output->rotation);
			}
		}
		else if (component == _animation_component_translation)
		{
			if (node_flags_test(g_animation_corrected_translation_nodes, node_index))
			{
				s_animation_output *current = g_animation_decode_output;

				/* The original adds all three translation offsets to i (X), leaving j (Y) and k (Z) unchanged. */
				current->position.i = g_animation_parent_corrections[node_index].position.x + current->position.i;
				current->position.i = g_animation_parent_corrections[node_index].position.y + current->position.i;
				current->position.i = g_animation_parent_corrections[node_index].position.z + current->position.i;
			}
		}
		else
		{
			if (node_flags_test(g_animation_corrected_scale_nodes, node_index))
			{
				s_animation_output *current = g_animation_decode_output;
				real scale_correction = g_animation_parent_corrections[node_index].scale;

				current->scale = current->scale * scale_correction;
			}
		}
	}
}

/* Samples one component using the caller's node index and flag pointer. Both arms of the
   blend_frames test apply the decoded value to match the original's code. */
#define ANIMATION_SAMPLE_NODE_COMPONENT(blend_method, node_kind, use_destination_mask, blend_frames, component, node_index, bit_flags, node_count, inheritance) \
{ \
	bool in_place = blend_method == _animation_blend_method_write || blend_method == _animation_blend_method_write_corrected; \
	s_animation_output *destination = (s_animation_output *)g_sampling_settings.destination_transforms; \
	g_animation_decode_output = in_place ? destination : &g_animation_first_frame_output; \
	bit_flags = component == _animation_component_rotation ? g_sampling_settings.rotation_bit_flags : \
		(component == _animation_component_translation ? g_sampling_settings.translation_bit_flags : \
		g_sampling_settings.scale_bit_flags); \
	for (node_index = 0; node_index < node_count; ) \
	{ \
		long flags = *bit_flags++; \
		/* A clear byte skips a whole group without consuming any channels. */ \
		if (flags == 0) \
		{ \
			node_index += (long)k_animation_nodes_per_flag_byte; \
			if (node_kind == _animation_nodes_own) \
			{ \
				if (in_place) \
				{ \
					g_animation_decode_output += (long)k_animation_nodes_per_flag_byte; \
				} \
				else \
				{ \
					destination += (long)k_animation_nodes_per_flag_byte; \
				} \
			} \
		} \
		else \
		{ \
			long last = node_index + (long)k_animation_nodes_per_flag_byte > node_count ? \
				node_count : node_index + (long)k_animation_nodes_per_flag_byte; \
			for (; node_index < last; node_index++) \
			{ \
				if (flags & 1) \
				{ \
					long destination_index; \
					/* Map the source node before testing the destination mask. */ \
					if (node_destination_get(inheritance, node_kind, node_index, &destination_index) && \
						(!use_destination_mask || node_flags_test(g_sampling_settings.destination_node_mask, destination_index))) \
					{ \
						if (node_kind != _animation_nodes_own) \
						{ \
							destination = (s_animation_output *)g_sampling_settings.destination_transforms + destination_index; \
							if (in_place) \
							{ \
								g_animation_decode_output = destination; \
							} \
						} \
						component_decode(component); \
						if (!blend_frames && !in_place) \
						{ \
							root_offset_scale(node_kind, component, node_index); \
						} \
						/* Sample the second frame pair, then restore the first pair for the next node. */ \
						if (blend_frames) \
						{ \
							dword saved_frame_index = g_sampling_settings.frame_index; \
							long saved_next_frame_index = g_sampling_settings.next_frame_index; \
							real saved_frame_fraction = g_sampling_settings.frame_fraction; \
							g_sampling_settings.frame_index = g_sampling_settings.blend_frame_index; \
							g_sampling_settings.next_frame_index = g_sampling_settings.blend_next_frame_index; \
							g_sampling_settings.frame_fraction = g_sampling_settings.blend_frame_fraction; \
							g_animation_decode_output = &g_animation_second_frame_output; \
							component_decode(component); \
							component_blend_frames(component); \
							if (blend_method != _animation_blend_method_write_corrected) \
							{ \
								root_offset_scale(node_kind, component, node_index); \
							} \
							animation_apply_decoded_component(blend_method, component, destination, node_kind == _animation_nodes_own ? node_index : destination_index); \
							g_sampling_settings.frame_index = saved_frame_index; \
							g_sampling_settings.next_frame_index = saved_next_frame_index; \
							g_sampling_settings.frame_fraction = saved_frame_fraction; \
							g_animation_decode_output = &g_animation_first_frame_output; \
						} \
						else \
						{ \
							animation_apply_decoded_component(blend_method, component, destination, node_kind == _animation_nodes_own ? node_index : destination_index); \
						} \
					} \
					/* A node with a set bit consumes a channel even if it is unmapped or outside the destination mask. */ \
					if (component == _animation_component_rotation) \
					{ \
						g_animation_rotation_channel_index++; \
					} \
					else if (component == _animation_component_translation) \
					{ \
						g_animation_translation_channel_index++; \
					} \
					else \
					{ \
						g_animation_scale_channel_index++; \
					} \
				} \
				if (node_kind == _animation_nodes_own) \
				{ \
					if (in_place) \
					{ \
						g_animation_decode_output++; \
					} \
					else \
					{ \
						destination++; \
					} \
				} \
				flags >>= 1; \
			} \
		} \
	} \
}

/* Samples rotation, translation and scale in separate passes, as sample_all_components does.
   Each pass uses ANIMATION_SAMPLE_NODE_COMPONENT. */
__forceinline void animation_sample_transform_channels(long blend_method, long node_kind, bool use_destination_mask, bool blend_frames)
{
	long node_index;
	byte const *bit_flags;
	long sampled_node_count = g_sampling_settings.node_count;

	g_animation_rotation_channel_index = 0;
	g_animation_translation_channel_index = 0;
	g_animation_scale_channel_index = 0;
	ANIMATION_SAMPLE_NODE_COMPONENT(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_rotation,
		node_index, bit_flags, sampled_node_count, g_sampling_settings.inheritance);
	if (node_kind == _animation_nodes_inherited_rotations && sampled_node_count > k_animation_root_only_count)
	{
		sampled_node_count = k_animation_root_only_count;
	}
	ANIMATION_SAMPLE_NODE_COMPONENT(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_translation,
		node_index, bit_flags, sampled_node_count, g_sampling_settings.inheritance);
	ANIMATION_SAMPLE_NODE_COMPONENT(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_scale,
		node_index, bit_flags, sampled_node_count, g_sampling_settings.inheritance);
}

/* Samples rotation, translation and scale in separate passes, as sample_all_components does.
   Each pass has its own node index. */
__forceinline void sample_all_components_split(long blend_method, long node_kind, bool use_destination_mask, bool blend_frames)
{
	long rotation_index;
	long translation_index;
	long scale_index;
	byte const *bit_flags;
	long node_count = g_sampling_settings.node_count;

	g_animation_rotation_channel_index = 0;
	g_animation_translation_channel_index = 0;
	g_animation_scale_channel_index = 0;
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_rotation,
		bit_flags, rotation_index, node_count, g_sampling_settings.inheritance);
	if (node_kind == _animation_nodes_inherited_rotations && node_count > k_animation_root_only_count)
	{
		node_count = k_animation_root_only_count;
	}
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_translation,
		bit_flags, translation_index, node_count, g_sampling_settings.inheritance);
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_scale,
		bit_flags, scale_index, node_count, g_sampling_settings.inheritance);
}

/* Samples one component across the selected nodes. The caller passes loop variables by
   reference so it can share them across passes or give each pass its own to match the original's code. */
__forceinline void sample_component_shared(long blend_method, long node_kind, bool use_destination_mask,
	bool blend_frames, long component, long node_count, long &node_index, byte const *&bit_flags, long &destination_index, long &flags, long &last)
{
	bool in_place = blend_method == _animation_blend_method_write || blend_method == _animation_blend_method_write_corrected;
	s_animation_output *destination = (s_animation_output *)g_sampling_settings.destination_transforms;

	g_animation_decode_output = in_place ? destination : &g_animation_first_frame_output;
	bit_flags = component == _animation_component_rotation ? g_sampling_settings.rotation_bit_flags :
		(component == _animation_component_translation ? g_sampling_settings.translation_bit_flags :
		g_sampling_settings.scale_bit_flags);
	for (node_index = 0; node_index < node_count; )
	{
		flags = *bit_flags++;

		/* A clear byte skips a whole group without consuming any channels. */
		if (flags == 0)
		{
			node_index += (long)k_animation_nodes_per_flag_byte;
			if (node_kind == _animation_nodes_own)
			{
				if (in_place)
				{
					g_animation_decode_output += (long)k_animation_nodes_per_flag_byte;
				}
				else
				{
					destination += (long)k_animation_nodes_per_flag_byte;
				}
			}
		}
		else
		{
			last = node_index + (long)k_animation_nodes_per_flag_byte > node_count ?
				node_count : node_index + (long)k_animation_nodes_per_flag_byte;

			for (; node_index < last; node_index++)
			{
				if (flags & 1)
				{
					/* Map the source node before testing the destination mask. */
					if (node_destination_get(g_sampling_settings.inheritance, node_kind, node_index, &destination_index) &&
						(!use_destination_mask || node_flags_test(g_sampling_settings.destination_node_mask, destination_index)))
					{
						if (node_kind != _animation_nodes_own)
						{
							destination = (s_animation_output *)g_sampling_settings.destination_transforms + destination_index;
							if (in_place)
							{
								g_animation_decode_output = destination;
							}
						}
						component_decode(component);
						if (!blend_frames && !in_place)
						{
							root_offset_scale(node_kind, component, node_index);
						}
						/* Sample the second frame pair, then restore the first pair for the next node. */
						if (blend_frames)
						{
							dword saved_frame_index = g_sampling_settings.frame_index;
							long saved_next_frame_index = g_sampling_settings.next_frame_index;
							real saved_frame_fraction = g_sampling_settings.frame_fraction;

							g_sampling_settings.frame_index = g_sampling_settings.blend_frame_index;
							g_sampling_settings.next_frame_index = g_sampling_settings.blend_next_frame_index;
							g_sampling_settings.frame_fraction = g_sampling_settings.blend_frame_fraction;
							g_animation_decode_output = &g_animation_second_frame_output;
							component_decode(component);
							component_blend_frames(component);
							if (blend_method != _animation_blend_method_write_corrected)
							{
								root_offset_scale(node_kind, component, node_index);
							}
							if (blend_method == _animation_blend_method_write)
							{
								__assume(0);
							}
							component_apply(blend_method, component, destination, node_kind == _animation_nodes_own ? node_index : destination_index);
							g_sampling_settings.frame_index = saved_frame_index;
							g_sampling_settings.next_frame_index = saved_next_frame_index;
							g_sampling_settings.frame_fraction = saved_frame_fraction;
							g_animation_decode_output = &g_animation_first_frame_output;
						}
						else
						{
							component_apply(blend_method, component, destination, node_kind == _animation_nodes_own ? node_index : destination_index);
						}
					}
					/* A node with a set bit occupies a channel in the stream even if it is unmapped or outside the
					   destination mask. */
					if (component == _animation_component_rotation)
					{
						g_animation_rotation_channel_index++;
					}
					else if (component == _animation_component_translation)
					{
						g_animation_translation_channel_index++;
					}
					else
					{
						g_animation_scale_channel_index++;
					}
				}
				if (node_kind == _animation_nodes_own)
				{
					if (in_place)
					{
						g_animation_decode_output++;
					}
					else
					{
						destination++;
					}
				}
				flags >>= 1;
			}
		}
	}
}

/* Samples rotation, translation and scale in separate passes, as sample_all_components does.
   Each pass has its own node index and exclusive upper bound. */
__forceinline void sample_all_components_split_index_last(long blend_method, long node_kind, bool use_destination_mask, bool blend_frames)
{
	long rotation_node_index;
	long translation_node_index;
	long scale_node_index;
	byte const *bit_flags;
	long destination_index;
	long flags;
	long rotation_last;
	long translation_last;
	long scale_last;
	long node_count = g_sampling_settings.node_count;

	g_animation_rotation_channel_index = 0;
	g_animation_translation_channel_index = 0;
	g_animation_scale_channel_index = 0;
	sample_component_shared(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_rotation,
		node_count, rotation_node_index, bit_flags, destination_index, flags, rotation_last);
	if (node_kind == _animation_nodes_inherited_rotations && node_count > k_animation_root_only_count)
	{
		node_count = k_animation_root_only_count;
	}
	sample_component_shared(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_translation,
		node_count, translation_node_index, bit_flags, destination_index, flags, translation_last);
	sample_component_shared(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_scale,
		node_count, scale_node_index, bit_flags, destination_index, flags, scale_last);
}

/* Samples rotation, translation and scale in separate passes, as sample_all_components does.
   Translation and scale share a separate node count so both can stop after the root when
   inheritance restricts them. */
__forceinline void sample_all_components_separate_node_count(long blend_method, long node_kind, bool use_destination_mask, bool blend_frames)
{
	long node_index;
	byte const *bit_flags;
	long node_count = g_sampling_settings.node_count;

	g_animation_rotation_channel_index = 0;
	g_animation_translation_channel_index = 0;
	g_animation_scale_channel_index = 0;
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_rotation,
		bit_flags, node_index, node_count, g_sampling_settings.inheritance);
	long translation_scale_node_count = node_kind == _animation_nodes_inherited_rotations && node_count > k_animation_root_only_count ?
		k_animation_root_only_count : node_count;
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_translation,
		bit_flags, node_index, translation_scale_node_count, g_sampling_settings.inheritance);
	sample_component(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_scale,
		bit_flags, node_index, translation_scale_node_count, g_sampling_settings.inheritance);
}

// Samples rotation, translation and scale in separate passes using the inheritance map.
// The declaration uses __forceinline for the two-frame pose writers to match the original's code.
__forceinline void sample_all_components_inheritance_mapping(long blend_method, long node_kind, bool use_destination_mask, bool blend_frames);

// Writes the first sample directly to masked nodes, leaving it out of the first buffer.
// The writer marks the path after the mix as unreachable. See "Two frames" above.
// @retail 0x27a6e0
void animation_write_masked_frames(void)
{
	sample_all_components(_animation_blend_method_write, _animation_nodes_own, true, true);
}

// Writes one sampled pose to masked nodes.
// @retail 0x27aac0
void animation_write_masked_pose(void)
{
	sample_all_components(_animation_blend_method_write, _animation_nodes_own, true, false);
}

// Writes the first sample directly to the corresponding nodes. The second sample cannot blend
// correctly because the first sample is missing from the first buffer. See "Two frames" above.
// @retail 0x27ace0
void animation_write_frames(void)
{
	sample_all_components(_animation_blend_method_write, _animation_nodes_own, false, true);
}

// Writes the sampled channels directly to the corresponding nodes.
// @retail 0x27b020
void animation_write_pose(void)
{
	sample_all_components(_animation_blend_method_write, _animation_nodes_own, false, false);
}

// Writes the first sample directly to mapped nodes selected by the destination mask.
// The second sample cannot blend correctly because the first sample is missing from the
// first buffer. See "Two frames" above.
// @retail 0x27b1d0
void animation_write_masked_inherited_frames(void)
{
	sample_all_components_inheritance_mapping(_animation_blend_method_write, _animation_nodes_inherited, true, true);
}

// Writes one sampled pose to masked inherited nodes.
// @retail 0x27b660
void animation_write_masked_inherited_pose(void)
{
	sample_all_components(_animation_blend_method_write, _animation_nodes_inherited, true, false);
}

// Writes the first sample directly to mapped nodes. The second sample cannot blend correctly
// because the first sample is missing from the first buffer. See "Two frames" above.
// @retail 0x27b920
void animation_write_inherited_frames(void)
{
	sample_all_components_inheritance_mapping(_animation_blend_method_write, _animation_nodes_inherited, false, true);
}

// Writes one sampled pose to inherited nodes.
// @retail 0x27bd60
void animation_write_inherited_pose(void)
{
	sample_all_components(_animation_blend_method_write, _animation_nodes_inherited, false, false);
}

// Writes the first sample's rotations to masked mapped nodes and takes translation and scale
// only from the root. The second sample cannot blend correctly because the first sample is
// missing from the first buffer. See "Two frames" above.
// @retail 0x27bfe0
void animation_write_masked_restricted_frames(void)
{
	sample_all_components_inheritance_mapping(_animation_blend_method_write, _animation_nodes_inherited_rotations, true, true);
}

// Writes masked mapped rotations and samples translation and scale only at the root.
// @retail 0x27c490
void animation_write_masked_restricted_pose(void)
{
	sample_all_components(_animation_blend_method_write, _animation_nodes_inherited_rotations, true, false);
}

// Writes the first sample's rotations to mapped nodes and takes translation and scale only
// from the root. The second sample cannot blend correctly because the first sample is missing
// from the first buffer. See "Two frames" above.
// @retail 0x27c750
void animation_write_restricted_frames(void)
{
	sample_all_components_inheritance_mapping(_animation_blend_method_write, _animation_nodes_inherited_rotations, false, true);
}

// Writes mapped rotations and samples translation and scale only at the root.
// @retail 0x27cb90
void animation_write_restricted_pose(void)
{
	sample_all_components(_animation_blend_method_write, _animation_nodes_inherited_rotations, false, false);
}

// Interpolates two frame samples and blends masked nodes toward the result by weight.
// @retail 0x27ce20
void animation_blend_masked_frames(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_own, true, true);
}

// Blends masked nodes toward the sampled pose by the animation weight.
// @retail 0x27d420
void animation_blend_masked_pose(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_own, true, false);
}

// Interpolates two frame samples and blends nodes toward the result by weight.
// @retail 0x27d770
void animation_blend_frames(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_own, false, true);
}

// Blends nodes toward the sampled pose by the animation weight.
// @retail 0x27dd10
void animation_blend_pose(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_own, false, false);
}

// Interpolates two frame samples and blends masked inherited nodes toward the result by weight.
// @retail 0x27dff0
void animation_blend_masked_inherited_frames(void)
{
	animation_sample_transform_channels(_animation_blend_method_blend, _animation_nodes_inherited, true, true);
}

// Blends masked inherited nodes toward the sampled pose by the animation weight.
// @retail 0x27e6b0
void animation_blend_masked_inherited_pose(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_inherited, true, false);
}

// Interpolates two frame samples and blends inherited nodes toward the result by weight.
// @retail 0x27eae0
void animation_blend_inherited_frames(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_inherited, false, true);
}

// Blends inherited nodes toward the sampled pose by the animation weight.
// @retail 0x27f160
void animation_blend_inherited_pose(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_inherited, false, false);
}

// Blends masked mapped rotations toward a mix of two samples, with translation and scale only from the source root.
// @retail 0x27f530
void animation_blend_masked_restricted_frames(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_inherited_rotations, true, true);
}

// Blends masked mapped rotations by weight, limiting translation and scale to the root.
// @retail 0x27fc10
void animation_blend_masked_restricted_pose(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_inherited_rotations, true, false);
}

// Blends mapped rotations toward a mix of two samples, with translation and scale only from the source root.
// @retail 0x280050
void animation_blend_restricted_frames(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_inherited_rotations, false, true);
}

// Blends mapped rotations by weight, limiting translation and scale to the root.
// @retail 0x2806e0
void animation_blend_restricted_pose(void)
{
	sample_all_components(_animation_blend_method_blend, _animation_nodes_inherited_rotations, false, false);
}

// Interpolates two samples and overlays the result at full weight on masked nodes.
// @retail 0x280ac0
void animation_overlay_masked_frames(void)
{
	sample_all_components_separate_node_count(_animation_blend_method_overlay, _animation_nodes_own, true, true);
}

// Overlays one sample on masked nodes by composing rotations and scales and adding translations.
// @retail 0x281090
void animation_overlay_masked_pose(void)
{
	sample_all_components_separate_node_count(_animation_blend_method_overlay, _animation_nodes_own, true, false);
}

// Interpolates two samples and overlays the result at full weight on nodes.
// @retail 0x281370
void animation_overlay_frames(void)
{
	sample_all_components_separate_node_count(_animation_blend_method_overlay, _animation_nodes_own, false, true);
}

// Overlays one sample on nodes by composing rotations and scales and adding translations.
// @retail 0x2818e0
void animation_overlay_pose(void)
{
	sample_all_components_separate_node_count(_animation_blend_method_overlay, _animation_nodes_own, false, false);
}

// Interpolates two samples and overlays the result at full weight on masked inherited nodes.
// @retail 0x281b60
void animation_overlay_masked_inherited_frames(void)
{
	animation_sample_transform_channels(_animation_blend_method_overlay, _animation_nodes_inherited, true, true);
}

// Overlays one sample on masked inherited nodes by composing rotations and scales and adding translations.
// @retail 0x2821f0
void animation_overlay_masked_inherited_pose(void)
{
	sample_all_components_split(_animation_blend_method_overlay, _animation_nodes_inherited, true, false);
}

// Interpolates two samples and overlays the result at full weight on inherited nodes.
// @retail 0x2825b0
void animation_overlay_inherited_frames(void)
{
	sample_all_components(_animation_blend_method_overlay, _animation_nodes_inherited, false, true);
}

// Overlays one sample on inherited nodes by composing rotations and scales and adding translations.
// @retail 0x282be0
void animation_overlay_inherited_pose(void)
{
	sample_all_components(_animation_blend_method_overlay, _animation_nodes_inherited, false, false);
}

// Overlays two mixed samples at full weight on masked mapped rotations.
// Translation and scale come only from the source root.
// @retail 0x282f60
void animation_overlay_masked_restricted_frames(void)
{
	sample_all_components(_animation_blend_method_overlay, _animation_nodes_inherited_rotations, true, true);
}

// Overlays masked mapped rotations at full weight, limiting translation and scale to the root.
// @retail 0x283600
void animation_overlay_masked_restricted_pose(void)
{
	sample_all_components_split_index_last(_animation_blend_method_overlay, _animation_nodes_inherited_rotations, true, false);
}

// Overlays the mix of two samples at full weight on mapped rotations. Translation and scale
// come only from the source root. Each pass has its own destination index, flags, node count
// and exclusive upper bound to match the original's code.
// @retail 0x2839d0
void animation_overlay_restricted_frames(void)
{
	long node_index;
	byte const *bit_flags;
	long rotation_destination_index;
	long translation_destination_index;
	long scale_destination_index;
	long rotation_flags;
	long translation_flags;
	long scale_flags;
	long rotation_last;
	long translation_last;
	long scale_last;
	long node_count = g_sampling_settings.node_count;
	long translation_count = node_count;

	g_animation_rotation_channel_index = 0;
	g_animation_translation_channel_index = 0;
	g_animation_scale_channel_index = 0;
	sample_component_shared(_animation_blend_method_overlay, _animation_nodes_inherited_rotations,
		false, true, _animation_component_rotation,
		node_count, node_index, bit_flags, rotation_destination_index, rotation_flags, rotation_last);

	if (translation_count > k_animation_root_only_count)
	{
		translation_count = k_animation_root_only_count;
	}
	long scale_count = translation_count;
	sample_component_shared(_animation_blend_method_overlay, _animation_nodes_inherited_rotations,
		false, true, _animation_component_translation,
		translation_count, node_index, bit_flags, translation_destination_index, translation_flags, translation_last);
	sample_component_shared(_animation_blend_method_overlay, _animation_nodes_inherited_rotations,
		false, true, _animation_component_scale,
		scale_count, node_index, bit_flags, scale_destination_index, scale_flags, scale_last);
}

// Overlays mapped rotations at full weight, limiting translation and scale to the root.
// @retail 0x284010
void animation_overlay_restricted_pose(void)
{
	sample_all_components_split(_animation_blend_method_overlay, _animation_nodes_inherited_rotations, false, false);
}

// Interpolates two overlays and applies the result by weight to masked nodes.
// @retail 0x2843a0
void animation_crossfade_masked_overlays(void)
{
	sample_all_components_separate_node_count(_animation_blend_method_weighted_overlay, _animation_nodes_own, true, true);
}

// Scales one overlay by the animation weight and applies it to masked nodes.
// @retail 0x284a20
void animation_weight_masked_overlay(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_own, true, false);
}

// Interpolates two overlays and applies the result by weight to the corresponding nodes.
// @retail 0x284de0
void animation_crossfade_overlays(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_own, false, true);
}

// Scales one overlay by the animation weight and applies it to nodes.
// @retail 0x285400
void animation_weight_overlay(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_own, false, false);
}

// Interpolates two overlays and applies the result by weight to masked inherited nodes.
// @retail 0x285750
void animation_crossfade_masked_inherited_overlays(void)
{
	animation_sample_transform_channels(_animation_blend_method_weighted_overlay, _animation_nodes_inherited, true, true);
}

// Scales one overlay by the animation weight and applies it to masked inherited nodes.
// @retail 0x285e90
void animation_weight_masked_inherited_overlay(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_inherited, true, false);
}

// Interpolates two overlays and applies the result by weight to inherited nodes.
// @retail 0x286320
void animation_crossfade_inherited_overlays(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_inherited, false, true);
}

// Scales one overlay by the animation weight and applies it to inherited nodes.
// @retail 0x286a00
void animation_weight_inherited_overlay(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_inherited, false, false);
}

// Interpolates two overlays and applies the result by weight to masked mapped rotations.
// Only the root contributes translation and scale.
// @retail 0x286e40
void animation_crossfade_masked_restricted_overlays(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_inherited_rotations, true, true);
}

// Applies a weighted overlay to masked mapped rotations, with translation and scale only at the root.
// @retail 0x287590
void animation_weight_masked_restricted_overlay(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_inherited_rotations, true, false);
}

// Interpolates two overlays and applies the result by weight to mapped rotations.
// Only the root contributes translation and scale.
// @retail 0x287a30
void animation_crossfade_restricted_overlays(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_inherited_rotations, false, true);
}

// Applies a weighted overlay to mapped rotations, with translation and scale only at the root.
// @retail 0x288120
void animation_weight_restricted_overlay(void)
{
	sample_all_components(_animation_blend_method_weighted_overlay, _animation_nodes_inherited_rotations, false, false);
}

// Decodes two samples for masked nodes. Parent corrections affect only the second buffer.
// The destination stays uncorrected and later nodes can write past the first buffer.
// See "Two frames" above.
// @retail 0x288570
void animation_rebase_masked_frames(void)
{
	animation_sample_transform_channels(_animation_blend_method_write_corrected, _animation_nodes_own, true, true);
}

// Decodes masked nodes and applies the flagged parent corrections.
// All three translation offsets go to the first coordinate, position.i (X). Y (j) and Z (k) stay unchanged.
// @retail 0x288bd0
void animation_rebase_masked_pose(void)
{
	sample_all_components(_animation_blend_method_write_corrected, _animation_nodes_own, true, false);
}

// Decodes two samples for the corresponding nodes. Parent corrections affect only the second buffer.
// The destination stays uncorrected and later nodes can write past the first buffer.
// See "Two frames" above.
// @retail 0x288f80
void animation_rebase_frames(void)
{
	sample_all_components(_animation_blend_method_write_corrected, _animation_nodes_own, false, true);
}

// Decodes nodes and applies the flagged parent corrections.
// All three translation offsets go to the first coordinate, position.i (X). Y (j) and Z (k) stay unchanged.
// @retail 0x289580
void animation_rebase_pose(void)
{
	animation_sample_transform_channels(_animation_blend_method_write_corrected, _animation_nodes_own, false, false);
}

// Writes the first sample directly to masked inherited nodes. Parent corrections affect only
// the second buffer. See "Two frames" above. Each pass has its own destination index,
// flags and exclusive upper bound to match the original's code.
// @retail 0x2898b0
void animation_rebase_masked_inherited_frames(void)
{
	long node_index;
	byte const *bit_flags;
	long rotation_destination_index;
	long translation_destination_index;
	long scale_destination_index;
	long rotation_flags;
	long translation_flags;
	long scale_flags;
	long rotation_last;
	long translation_last;
	long scale_last;
	long node_count = g_sampling_settings.node_count;

	g_animation_rotation_channel_index = 0;
	g_animation_translation_channel_index = 0;
	g_animation_scale_channel_index = 0;
	sample_component_shared(_animation_blend_method_write_corrected, _animation_nodes_inherited,
		true, true, _animation_component_rotation,
		node_count, node_index, bit_flags, rotation_destination_index, rotation_flags, rotation_last);
	sample_component_shared(_animation_blend_method_write_corrected, _animation_nodes_inherited,
		true, true, _animation_component_translation,
		node_count, node_index, bit_flags, translation_destination_index, translation_flags, translation_last);
	sample_component_shared(_animation_blend_method_write_corrected, _animation_nodes_inherited,
		true, true, _animation_component_scale,
		node_count, node_index, bit_flags, scale_destination_index, scale_flags, scale_last);
}

// Decodes masked inherited nodes and applies the flagged parent corrections.
// All three translation offsets go to the first coordinate, position.i (X). Y (j) and Z (k) stay unchanged.
// @retail 0x289fa0
void animation_rebase_masked_inherited_pose(void)
{
	sample_all_components(_animation_blend_method_write_corrected, _animation_nodes_inherited, true, false);
}

// Decodes two samples for mapped nodes. Parent corrections affect only the second buffer
// and leave the destination uncorrected. See "Two frames" above.
// @retail 0x28a3e0
void animation_rebase_inherited_frames(void)
{
	sample_all_components(_animation_blend_method_write_corrected, _animation_nodes_inherited, false, true);
}

// Decodes inherited nodes and applies the flagged parent corrections.
// All three translation offsets go to the first coordinate, position.i (X). Y (j) and Z (k) stay unchanged.
// @retail 0x28aaa0
void animation_rebase_inherited_pose(void)
{
	animation_sample_transform_channels(_animation_blend_method_write_corrected, _animation_nodes_inherited, false, false);
}

// Decodes two samples for masked mapped nodes, taking translation and scale only from the root.
// Parent corrections affect only the second buffer and leave the destination uncorrected.
// See "Two frames" above.
// @retail 0x28ae70
void animation_rebase_masked_restricted_frames(void)
{
	sample_all_components(_animation_blend_method_write_corrected, _animation_nodes_inherited_rotations, true, true);
}

// Writes masked mapped rotations and the source root's translation and scale.
// Applies the parent corrections flagged for each destination node.
// All three translation offsets go to the first coordinate, position.i (X). Y (j) and Z (k) stay unchanged.
// @retail 0x28b570
void animation_rebase_masked_restricted_pose(void)
{
	sample_all_components(_animation_blend_method_write_corrected, _animation_nodes_inherited_rotations, true, false);
}

// Decodes two samples for mapped nodes, taking translation and scale only from the root.
// Parent corrections affect only the second buffer and leave the destination uncorrected.
// See "Two frames" above.
// @retail 0x28b9c0
void animation_rebase_restricted_frames(void)
{
	sample_all_components(_animation_blend_method_write_corrected, _animation_nodes_inherited_rotations, false, true);
}

// Writes mapped rotations and the source root's translation and scale.
// Applies the parent corrections flagged for each destination node.
// All three translation offsets go to the first coordinate, position.i (X). Y (j) and Z (k) stay unchanged.
// @retail 0x28c090
void animation_rebase_restricted_pose(void)
{
	sample_all_components(_animation_blend_method_write_corrected, _animation_nodes_inherited_rotations, false, false);
}

/* Returns true and writes the destination index for a local node or an inherited node
   with a mapping flag and an index in range. Otherwise it returns false and leaves the
   output alone. For inherited nodes this version of node_destination_get fetches both
   map pointers before testing the flag to match the original's code. It reads the
   destination index only if the flag is set. */
__forceinline bool node_destination_mapping_get(s_graph_inheritance const *inheritance, long node_kind, long node_index, long *destination_index)
{
	if (node_kind == _animation_nodes_own)
	{
		*destination_index = node_index;
		return true;
	}
	dword const *flags = inheritance->node_map_flags;
	short const *mapping = inheritance->node_map;
	if (flags[node_index >> k_bit_vector_dword_shift] & (1 << (node_index & k_bit_vector_dword_mask)))
	{
		long index = mapping[node_index];

		if (index >= 0 && index < g_sampling_settings.destination_node_count)
		{
			*destination_index = index;
			return true;
		}
	}
	return false;
}

/* Samples one component using node_destination_mapping_get. Both arms of the blend_frames
   test call component_apply. Only a two-sample plain write marks the call as unreachable.
   See "Two frames" above. */
__forceinline void sample_component_mapping(long blend_method, long node_kind, bool use_destination_mask,
	bool blend_frames, long component, byte const *&bit_flags, long &node_index, long node_count,
	s_graph_inheritance const *const &inheritance)
{
	bool in_place = blend_method == _animation_blend_method_write || blend_method == _animation_blend_method_write_corrected;
	s_animation_output *destination = (s_animation_output *)g_sampling_settings.destination_transforms;

	g_animation_decode_output = in_place ? destination : &g_animation_first_frame_output;
	bit_flags = component == _animation_component_rotation ? g_sampling_settings.rotation_bit_flags :
		(component == _animation_component_translation ? g_sampling_settings.translation_bit_flags :
		g_sampling_settings.scale_bit_flags);
	for (node_index = 0; node_index < node_count; )
	{
		long flags = *bit_flags++;

		/* A clear byte skips a whole group without consuming any channels. */
		if (flags == 0)
		{
			node_index += (long)k_animation_nodes_per_flag_byte;
			if (node_kind == _animation_nodes_own)
			{
				if (in_place)
				{
					g_animation_decode_output += (long)k_animation_nodes_per_flag_byte;
				}
				else
				{
					destination += (long)k_animation_nodes_per_flag_byte;
				}
			}
		}
		else
		{
			long last = node_index + (long)k_animation_nodes_per_flag_byte > node_count ?
				node_count : node_index + (long)k_animation_nodes_per_flag_byte;

			for (; node_index < last; node_index++)
			{
				if (flags & 1)
				{
					long destination_index;

					/* BIT_VECTOR_TEST here, not node_flags_test, to match the original's code */
					if (node_destination_mapping_get(inheritance, node_kind, node_index, &destination_index) &&
						(!use_destination_mask || BIT_VECTOR_TEST(g_sampling_settings.destination_node_mask, destination_index)))
					{
						if (node_kind != _animation_nodes_own)
						{
							destination = (s_animation_output *)g_sampling_settings.destination_transforms + destination_index;
							if (in_place)
							{
								g_animation_decode_output = destination;
							}
						}
						component_decode(component);
						if (!blend_frames && !in_place)
						{
							root_offset_scale(node_kind, component, node_index);
						}
						/* Sample the second frame pair, then restore the first pair and fraction for the next node. */
						if (blend_frames)
						{
							dword saved_frame_index = g_sampling_settings.frame_index;
							long saved_next_frame_index = g_sampling_settings.next_frame_index;
							real saved_frame_fraction = g_sampling_settings.frame_fraction;

							g_sampling_settings.frame_index = g_sampling_settings.blend_frame_index;
							g_sampling_settings.next_frame_index = g_sampling_settings.blend_next_frame_index;
							g_sampling_settings.frame_fraction = g_sampling_settings.blend_frame_fraction;
							g_animation_decode_output = &g_animation_second_frame_output;
							component_decode(component);
							component_blend_frames(component);
							if (blend_method != _animation_blend_method_write_corrected)
							{
								root_offset_scale(node_kind, component, node_index);
							}
							if (blend_method == _animation_blend_method_write)
							{
								__assume(0);
							}
							component_apply(blend_method, component, destination, node_kind == _animation_nodes_own ? node_index : destination_index);
							g_sampling_settings.frame_index = saved_frame_index;
							g_sampling_settings.next_frame_index = saved_next_frame_index;
							g_sampling_settings.frame_fraction = saved_frame_fraction;
							g_animation_decode_output = &g_animation_first_frame_output;
						}
						else
						{
							component_apply(blend_method, component, destination, node_kind == _animation_nodes_own ? node_index : destination_index);
						}
					}
					/* A node with a set bit consumes a channel even if it is unmapped or outside the destination
					   mask. */
					if (component == _animation_component_rotation)
					{
						g_animation_rotation_channel_index++;
					}
					else if (component == _animation_component_translation)
					{
						g_animation_translation_channel_index++;
					}
					else
					{
						g_animation_scale_channel_index++;
					}
				}
				if (node_kind == _animation_nodes_own)
				{
					if (in_place)
					{
						g_animation_decode_output++;
					}
					else
					{
						destination++;
					}
				}
				flags >>= 1;
			}
		}
	}
}

/* Samples rotation, translation and scale in separate passes, as sample_all_components does.
   Each pass calls sample_component_mapping with the inheritance kept in a local. */
__forceinline void sample_all_components_inheritance_mapping(long blend_method, long node_kind, bool use_destination_mask, bool blend_frames)
{
	s_graph_inheritance const *inheritance = g_sampling_settings.inheritance;
	long node_index;
	byte const *bit_flags;
	long node_count = g_sampling_settings.node_count;

	g_animation_rotation_channel_index = 0;
	g_animation_translation_channel_index = 0;
	g_animation_scale_channel_index = 0;
	sample_component_mapping(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_rotation,
		bit_flags, node_index, node_count, inheritance);
	if (node_kind == _animation_nodes_inherited_rotations && node_count > k_animation_root_only_count)
	{
		node_count = k_animation_root_only_count;
	}
	sample_component_mapping(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_translation,
		bit_flags, node_index, node_count, inheritance);
	sample_component_mapping(blend_method, node_kind, use_destination_mask, blend_frames, _animation_component_scale,
		bit_flags, node_index, node_count, inheritance);
}
