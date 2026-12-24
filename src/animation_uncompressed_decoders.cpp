// @flags /O2 /Gr
/* The decoders of the uncompressed animation codec (g_animation_codec_table): the rotation, translation and
   scale of a node at the current frame. They do not interpolate between frames. */

#include "base_definitions.h"
#include "globals.h"
#include "animation_node_decoders.h"

/* The head of the codec's data. The offsets count from its start. A stride is the size of one node's
   track, which holds a value for every frame. */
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

// Copies the current frame's rotation of the selected track to the decoded transform.
// @retail 0x2c4d60
void animation_codec_uncompressed_rotation_sample()
{
	s_animation_data *data = g_sampling_settings.codec_data;
	quaternionf *quaternions = (quaternionf *)(data->rotations + data->rotation_stride * g_animation_rotation_channel_index);

	g_animation_decode_output->rotation = quaternions[g_sampling_settings.frame_index];
}

// Copies the current frame's translation of the selected track to the decoded transform.
// @retail 0x2c4da0
void animation_codec_uncompressed_translation_sample()
{
	s_animation_data *data = g_sampling_settings.codec_data;
	vector3f *vectors = (vector3f *)((byte *)data + data->vector_stride * g_animation_translation_channel_index + g_sampling_settings.frame_index * 12 + data->vector_offset);

	g_animation_decode_output->vector = *vectors;
}

// Copies the current frame's scale of the selected track to the decoded transform.
// @retail 0x2c4de0
void animation_codec_uncompressed_scale_sample()
{
	s_animation_data *scale_track_header = g_sampling_settings.codec_data;

	g_animation_decode_output->scale = *(real *)((byte *)scale_track_header + scale_track_header->scale_stride * g_animation_scale_channel_index + g_sampling_settings.frame_index * 4 + scale_track_header->scale_offset);
}
