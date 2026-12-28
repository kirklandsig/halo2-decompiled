/* The table of the animation codecs and the record that their decoders write. A codec is a format in
   which a clip stores its poses. A clip can have a block of static data and a block of animated data.
   The first byte of each block selects its codec, as an index in g_animation_codec_table. The codec's
   three channel decoders supply a node's rotation, translation and scale to the pose sampler. */

#ifndef ANIMATION_NODE_DECODERS_H
#define ANIMATION_NODE_DECODERS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "animation_sampling.h"

enum e_animation_codec_storage
{
	_animation_codec_static = 0,
	_animation_codec_per_frame = 1,
	_animation_codec_keyframes = 2,
};

enum
{
	k_animation_codec_count = 9,
	k_animation_sampler_set_count = 2
};

/* Each codec uses samplers[0] for whole frames and samplers[1] for interpolation.
   The uncompressed codecs use the same functions for both, and the first table entry
   has no samplers. Every entry ends with animation_codec_noop, which returns zero. */
struct s_animation_codec
{
	char const *name;
	long storage; /* e_animation_codec_storage */
	long key_frame_number_size; /* bytes per frame number, zero for codecs without a frame number array */
	s_animation_samplers samplers[k_animation_sampler_set_count];
	char (__stdcall *noop)(long unused1, long unused2, long unused3, long unused4);
};

/* The decoders write one node's rotation, translation or scale through g_animation_decode_output.
   This record can be a temporary sample or a view of a real_quaternion_transform in the
   destination pose. The decoders blend its position as a translation vector. */
struct s_animation_output
{
	quaternionf rotation;
	vector3f position;
	real scale;
};

extern s_animation_codec const g_animation_codec_table[k_animation_codec_count];

#endif
