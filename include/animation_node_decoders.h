/* The animation codecs: the formats an animation's node data can be stored in, each with the functions that
   decode it. The first byte of each static or animated data block selects its own codec in
   g_animation_codec_table, which is defined in src/animation_node_sampling.cpp. */

#ifndef ANIMATION_NODE_DECODERS_H
#define ANIMATION_NODE_DECODERS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "animation_sampling.h"

/* Each codec occupies 0x28 bytes. Whole frames use samplers[0] and requests for interpolation use
   samplers[1]. The uncompressed codecs use the same functions for both, and the first table entry
   has no samplers. The unknown24 callback returns 0 for every codec. */
struct s_animation_codec
{
	char const *name;
	long unknown04;
	long unknown08;
	s_animation_samplers samplers[2];
	char (__stdcall *unknown24)(long a, long b, long c, long d);
};

enum { k_animation_codec_count = 9 };

extern s_animation_codec const g_animation_codec_table[k_animation_codec_count];

/* The decoders write a node's transform (0x20 bytes) through g_animation_decode_output. */
struct s_animation_output
{
	quaternionf rotation;
	vector3f vector;
	real scale;
};

#endif
