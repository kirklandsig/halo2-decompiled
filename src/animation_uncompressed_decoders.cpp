// @flags /O2 /Gr
/* These decoders read a node's rotation, translation and scale from uncompressed tracks at the current
   frame. Both sampler sets for the animated uncompressed codec in g_animation_codec_table use these same
   decoders, so even a request for interpolation returns a single frame. */

#include "base_definitions.h"
#include "globals.h"
#include "animation_node_decoders.h"
#include "animation_uncompressed_decoders.h"

/* The head of the codec's data. The offsets count from its start. A stride is the size of one node's
   track, which holds a value for every frame. */
struct s_uncompressed_codec_header
{
	byte unknown00[0xc];
	long vector_offset;
	long scale_offset;
	long rotation_stride;
	long vector_stride;
	long scale_stride;
	byte rotations[1];
};

// @retail 0x2c4d60
void animation_codec_uncompressed_rotation_sample()
{
	s_uncompressed_codec_header *data = g_sampling_settings.codec_data;
	quaternionf *quaternions = (quaternionf *)(data->rotations + data->rotation_stride * g_animation_rotation_channel_index);

	g_animation_decode_output->rotation = quaternions[g_sampling_settings.frame_index];
}

// @retail 0x2c4da0
void animation_codec_uncompressed_translation_sample()
{
	s_uncompressed_codec_header *data = g_sampling_settings.codec_data;
	vector3f *vectors = (vector3f *)((byte *)data + data->vector_stride * g_animation_translation_channel_index + g_sampling_settings.frame_index * 12 + data->vector_offset);

	g_animation_decode_output->vector = *vectors;
}

// @retail 0x2c4de0
void animation_codec_uncompressed_scale_sample()
{
	s_uncompressed_codec_header *scale_track_header = g_sampling_settings.codec_data;

	g_animation_decode_output->scale = *(real *)((byte *)scale_track_header + scale_track_header->scale_stride * g_animation_scale_channel_index + g_sampling_settings.frame_index * 4 + scale_track_header->scale_offset);
}
