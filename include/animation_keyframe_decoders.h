/* The reverse keyframe codecs use the same decoders and sorted byte or word frame numbers as the forward ones.
   They write one component of g_animation_decode_output. Translation and scale hold the last key.
   Interpolation uses the fractional frame. Whole-frame samples can still fall between keys. */

#ifndef ANIMATION_KEYFRAME_DECODERS_H
#define ANIMATION_KEYFRAME_DECODERS_H

/* Whole-frame rotation needs a key at or beyond the requested frame. Unless the frame matches
   a key exactly, both the byte and word decoders read the next key without checking the end of the run. */
void __fastcall animation_codec_byte_keyframe_rotation_sample();
void __fastcall animation_codec_byte_keyframe_translation_sample();
void __fastcall animation_codec_byte_keyframe_scale_sample();

/* Fractional rotation holds the last key too. The byte versions are in animation_channel_decoders.h. */
void __fastcall animation_codec_word_keyframe_rotation_interpolate();
void __fastcall animation_codec_word_keyframe_translation_interpolate();
void __fastcall animation_codec_word_keyframe_scale_interpolate();

void __fastcall animation_codec_word_keyframe_rotation_sample();
void __fastcall animation_codec_word_keyframe_translation_sample();
void __fastcall animation_codec_word_keyframe_scale_sample();

#endif
