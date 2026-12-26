// @flags /O2 /Gr
/* These decoders read a node's rotation, translation and scale from uncompressed tracks at the current
   frame. Both sampler sets for the animated uncompressed codec in g_animation_codec_table use these same
   decoders, so even a request for interpolation returns a single frame. */

#include "base_definitions.h"
#include "globals.h"
#include "animation_node_decoders.h"
#include "animation_channel_decoders.h"
#include "animation_uncompressed_decoders.h"

// @retail 0x2c4d60
void animation_codec_uncompressed_rotation_sample()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	quaternionf *quaternions = (quaternionf *)(table->rotations + table->rotation_stride * g_animation_rotation_channel_index);

	g_animation_decode_output->rotation = quaternions[g_sampling_settings.frame_index];
}

// @retail 0x2c4da0
void animation_codec_uncompressed_translation_sample()
{
	s_animation_frame_table *table = g_sampling_settings.codec_data;
	vector3f *translation = (vector3f *)((byte *)table + table->translation_stride * g_animation_translation_channel_index
		+ g_sampling_settings.frame_index * (long)sizeof(vector3f) + table->translation_offset);

	g_animation_decode_output->translation = *translation;
}

// @retail 0x2c4de0
void animation_codec_uncompressed_scale_sample()
{
	s_animation_frame_table *scale_track_header = g_sampling_settings.codec_data;

	g_animation_decode_output->scale = *(real *)((byte *)scale_track_header
		+ scale_track_header->scale_stride * g_animation_scale_channel_index
		+ g_sampling_settings.frame_index * (long)sizeof(real) + scale_track_header->scale_offset);
}
