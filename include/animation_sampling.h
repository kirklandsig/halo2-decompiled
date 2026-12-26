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
struct s_animation_frame_table;

/* Tolerance at the ends of a frame interval and when blending poses. */
#define k_animation_epsilon 0.0001f
struct real_quaternion_transform;

/* What the samplers do with the decoded transforms: s_animation_sampling_settings.blend_method */
enum e_animation_blend_method
{
	_animation_blend_method_write = 0,
	_animation_blend_method_blend = 1,  /* toward them by blend_weight */
	_animation_blend_method_overlay = 2,  /* adds them to what is there */
	_animation_blend_method_weighted_overlay = 3,
	_animation_blend_method_write_corrected = 4,  /* with the corrections of the parent nodes */
};

/* Which nodes the samplers write: s_animation_sampling_settings.node_kind */
enum e_animation_node_kind
{
	_animation_nodes_own = 0,  /* those with the same indices */
	_animation_nodes_inherited = 1,  /* through the node map of the graph that the animation comes from */
	_animation_nodes_inherited_rotations = 2,  /* the same, but translation and scale only of the root */
};

/* The part of a node's transform that a pass of the samplers handles */
enum e_animation_component
{
	_animation_component_rotation = 0,
	_animation_component_translation = 1,
	_animation_component_scale = 2,
	k_animation_component_count,
};

/* The most nodes that a node mask has bits for, and its words */
enum
{
	k_animation_node_mask_words = 8,
};

/* animation_sample_clip_nodes fills these, and the samplers and the codecs' decoders read them */
struct s_animation_sampling_settings
{
	long blend_method; /* e_animation_blend_method */
	long node_kind; /* e_animation_node_kind */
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
	s_animation_frame_table *codec_data; /* keyframe codecs read this as s_animation_keyframe_table */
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
