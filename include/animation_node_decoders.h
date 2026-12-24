/* ANIMATION_NODE_DECODERS.H: the animation codecs (their table g_47fb18 is in
   src/animation_node_sampling.cpp) */

#ifndef ANIMATION_NODE_DECODERS_H
#define ANIMATION_NODE_DECODERS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "animation_sampling.h"

/* an animation codec (0x28 bytes); its decoders sample a frame, or
   interpolate between two */
struct s_animation_codec
{
	char const *name;
	long unknown04;
	long unknown08;
	s_animation_samplers samplers[2];
	char (__stdcall *unknown24)(long a, long b, long c, long d);
};

extern s_animation_codec const g_47fb18[9];

/* a decoded node orientation (0x20 bytes; the decoders write it through
   g_5044c0) */
struct s_animation_output
{
	quaternionf rotation;
	vector3f vector;
	real scale;
};

#endif
