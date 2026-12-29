/* A pose sampler and the channel decoders share the current clip, frame positions, node masks
   and destination transforms through g_sampling_settings. */

#ifndef ANIMATION_SAMPLING_H
#define ANIMATION_SAMPLING_H

#include "base_definitions.h"

/* Tolerance at the ends of a frame interval and when blending poses. */
#define k_animation_epsilon 0.0001f

/* The blend method selects how to apply decoded transforms. */
enum e_animation_blend_method
{
	_animation_blend_method_write = 0,
	_animation_blend_method_blend = 1,  /* toward them by blend_weight */
	_animation_blend_method_overlay = 2,  /* multiply rotations and scales, add translations */
	_animation_blend_method_weighted_overlay = 3,  /* scale the change by blend_weight first */
	_animation_blend_method_write_corrected = 4,  /* with the corrections of the parent nodes */
};

/* The node kind selects where the sampler writes the pose. */
enum e_animation_node_kind
{
	_animation_nodes_own = 0,  /* those with the same indices */
	_animation_nodes_inherited = 1,  /* through a node map in the inheritance list of the graph that plays the clip */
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

enum
{
	k_animation_node_mask_words = 8, /* One bit per node, rounded up to whole words. */
	k_animation_root_only_count = 1,
};

/* The three decoders of a codec, the format in which a clip stores its poses. Each writes one component
   of the current node to *g_animation_decode_output. */
struct s_animation_decoders
{
	void (*rotation)(void);
	void (*translation)(void);
	void (*scale)(void);
};

struct real_quaternion_transform;
struct s_animation;
struct s_graph_inheritance;
struct s_animation_frame_table;

/* animation_sample_clip_nodes samples static data only for base clips, then animated data if present. */
struct s_animation_sampling_settings
{
	long blend_method; /* e_animation_blend_method */
	long node_kind; /* e_animation_node_kind */
	bool uses_interpolating_decoders; /* true if decoders is the codec's second set, for poses between frames */
	long node_count; /* source nodes to visit, limited by destination_node_count for a local clip */
	long destination_node_count; /* number of transforms available to write */
	/* The fraction gives the position between frames (normally 0 to 1). The two indices can
	   coincide when sampling a single frame or at the end of the clip. */
	long frame_index;
	long next_frame_index;
	real frame_fraction;
	real blend_weight; /* contribution of the clip to the destination pose */
	s_animation *animation;
	s_graph_inheritance *inheritance;
	dword const *destination_node_mask; /* the nodes to write, NULL for all */
	s_animation_frame_table *codec_data; /* keyframe codecs read this as s_animation_keyframe_table */
	s_animation_decoders decoders;
	/* One bit per source node indicates that the block stores this component. */
	byte *rotation_bit_flags;
	byte *translation_bit_flags;
	byte *scale_bit_flags;
	real_quaternion_transform *destination_transforms;
	/* Mix a second sample into the first by blend_fraction. Only the blend and overlay methods
	   support this correctly. See "Two frames" in animation_node_sampling.cpp. */
	bool blend_frames;
	long blend_frame_index;
	long blend_next_frame_index;
	real blend_frame_fraction;
	real blend_fraction; /* share of the second sample, for example the upper row of an aiming screen */
};

extern s_animation_sampling_settings g_sampling_settings;

#endif
