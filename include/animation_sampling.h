/* The settings of the current animation sampling, which the samplers (src/animation_node_sampling.cpp) and
   the codecs' channel decoders share. */

#ifndef ANIMATION_SAMPLING_H
#define ANIMATION_SAMPLING_H

#include "base_definitions.h"

/* the decoders of a codec for the parts of a node's transform; each decodes its channel's current node */
struct s_animation_samplers
{
	void (*rotation)(void);
	void (*translation)(void);
	void (*scale)(void);
};

struct s_animation;
struct s_graph_inheritance;
struct s_uncompressed_codec_header;
struct real_quaternion_transform;

/* animation_sample_clip_nodes fills these, and the samplers and the codecs' decoders read them */
struct s_animation_sampling_settings
{
	/* 0 write, 1 blend, 2 overlay, 3 overlay by weight, 4 write with parent corrections */
	long blend_method;
	/* Kind 0 uses matching indices. Kinds 1 and 2 map inherited nodes. Kind 2 samples rotations
	   for all mapped nodes but takes translation and scale only from the root. */
	long node_kind;
	bool interpolated_decompressors;
	long node_count; /* Without inheritance the destination count limits this count. */
	long destination_node_count;
	/* The fraction gives the position between frames (normally 0 to 1). The two indices can
	   coincide when sampling a single frame or at the end of the clip. */
	long frame_index;
	long next_frame_index;
	real frame_fraction;
	real blend_weight;
	s_animation *animation;
	s_graph_inheritance *inheritance;
	dword const *destination_node_mask; /* the nodes to write, NULL for all */
	s_uncompressed_codec_header *codec_data;
	s_animation_samplers decompressors;
	/* one bit per node of the animation: whether the data holds that part of its transform */
	byte *rotation_bit_flags;
	byte *translation_bit_flags;
	byte *scale_bit_flags;
	real_quaternion_transform *destination_transforms;
	/* whether a second frame, given like the first, is mixed in by blend_fraction */
	bool blend_frames;
	long blend_frame_index;
	long blend_next_frame_index;
	real blend_frame_fraction;
	real blend_fraction;
};

extern s_animation_sampling_settings g_sampling_settings;

#endif
