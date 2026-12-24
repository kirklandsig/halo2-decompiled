#include "base_definitions.h"
#include "globals.h"
#include "animation_node_decoders.h"

// @flags /O2 /Gr

/* ANIMATION_UNCOMPRESSED_DECODERS.CPP: the channel decoders of the uncompressed animation
   codec (the definition at 0x47fb68 holds them: rotation, translation and
   scale, sampled at the current frame without interpolation) */

struct s_animation_data
{
	byte unknown00[0xc];
	long vector_offset;
	long scale_offset;
	long rotation_stride;
	long vector_stride;
	long scale_stride;
	byte rotations[1];
};

// Copies the current frame quaternion from the selected rotation track into the node transform.
// @retail 0x2c4d60
void animation_codec_uncompressed_rotation_sample()
{
	s_animation_data *data = g_sampling_settings.codec_data;
	quaternionf *quaternions = (quaternionf *)(data->rotations + data->rotation_stride * g_animation_rotation_channel_index);

	g_animation_decode_output->rotation = quaternions[g_sampling_settings.frame_index];
}

// Copies the current frame vector from the selected translation track into the node transform.
// @retail 0x2c4da0
void animation_codec_uncompressed_translation_sample()
{
	s_animation_data *data = g_sampling_settings.codec_data;
	vector3f *vectors = (vector3f *)((byte *)data + data->vector_stride * g_animation_translation_channel_index + g_sampling_settings.frame_index * 12 + data->vector_offset);

	g_animation_decode_output->vector = *vectors;
}

// Copies the current frame value from the selected scale track into the node transform.
// @retail 0x2c4de0
void animation_codec_uncompressed_scale_sample()
{
	s_animation_data *scale_track_header = g_sampling_settings.codec_data;

	g_animation_decode_output->scale = *(real *)((byte *)scale_track_header + scale_track_header->scale_stride * g_animation_scale_channel_index + g_sampling_settings.frame_index * 4 + scale_track_header->scale_offset);
}
