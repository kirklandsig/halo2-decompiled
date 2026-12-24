/* The animation codecs: the formats an animation's node data can be stored in, each with the functions that
   decode it. The first byte of the data is the codec's index in g_animation_codec_table, which is defined in
   src/animation_node_sampling.cpp. */

#ifndef ANIMATION_NODE_DECODERS_H
#define ANIMATION_NODE_DECODERS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "animation_sampling.h"

/* An animation codec (0x28 bytes). samplers[0] decodes a whole frame, samplers[1] a position between two
   frames. unknown24 is a function that returns 0 in every codec of the table. */
struct s_animation_codec
{
	char const *name;
	long unknown04;
	long unknown08;
	s_animation_samplers samplers[2];
	char (__stdcall *unknown24)(long a, long b, long c, long d);
};

extern s_animation_codec const g_animation_codec_table[9];

/* A decoded node orientation (0x20 bytes). The decoders write it through g_animation_decode_output. */
struct s_animation_output
{
	quaternionf rotation;
	vector3f vector;
	real scale;
};

#endif
