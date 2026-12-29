/* A keyframe codec stores a node's rotation, translation or scale only at certain frames, the keys. These
   decoders read g_sampling_settings.codec_data and write one component of g_animation_decode_output.
   The interpolate functions use the fractional frame. The sample functions take a whole frame, which can
   still fall between keys. After the last key the decoders hold its value. Only the rotation sample
   functions do not. They need a key at or beyond the requested frame. The reverse codecs in
   g_animation_codec_table use the same decoders and sorted byte or word frame numbers as the forward ones. */

#ifndef ANIMATION_KEYFRAME_DECODERS_H
#define ANIMATION_KEYFRAME_DECODERS_H

/* Sample the node's rotation, translation or scale at a whole frame using byte frame numbers.
   For rotation, both the byte and word decoders need a key at or beyond the requested frame.
   Unless the frame matches a key exactly, they read the next key without checking whether
   they have reached the end of this channel's keys. */
void __fastcall animation_codec_byte_keyframe_rotation_sample();
void __fastcall animation_codec_byte_keyframe_translation_sample();
void __fastcall animation_codec_byte_keyframe_scale_sample();

/* Interpolate the node's rotation, translation or scale at a fractional frame using word frame
   numbers. All three hold the last key. The byte versions are in animation_channel_decoders.h. */
void __fastcall animation_codec_word_keyframe_rotation_interpolate();
void __fastcall animation_codec_word_keyframe_translation_interpolate();
void __fastcall animation_codec_word_keyframe_scale_interpolate();

void __fastcall animation_codec_word_keyframe_rotation_sample();
void __fastcall animation_codec_word_keyframe_translation_sample();
void __fastcall animation_codec_word_keyframe_scale_sample();

#endif
