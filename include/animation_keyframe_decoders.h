/* The byte and word keyframe codecs share their decoders with their reverse forms. */

#ifndef ANIMATION_KEYFRAME_DECODERS_H
#define ANIMATION_KEYFRAME_DECODERS_H

/* Byte keyframe codecs: the rotation of the node at a whole frame, blended between the keys around it.
   Past the last key it would read on without a check, so the run must have a key at or after the frame. */
void __fastcall animation_codec_byte_keyframe_rotation_sample();

/* Byte keyframe codecs: the translation of the node at a whole frame, blended between the keys around it.
   The last key holds for all frames after it. */
void __fastcall animation_codec_byte_keyframe_translation_sample();

void __fastcall animation_codec_byte_keyframe_scale_sample();

/* Word keyframe codecs: the rotation of the node at a position between two frames, blended between the
   keys around it. The last key holds for all frames after it. */
void __fastcall animation_codec_word_keyframe_rotation_interpolate();

/* Word keyframe codecs: the translation of the node at a position between two frames, blended between the
   keys around it. */
void __fastcall animation_codec_word_keyframe_translation_interpolate();

/* Word keyframe codecs: the scale of the node at a position between two frames, blended between the keys
   around it. */
void __fastcall animation_codec_word_keyframe_scale_interpolate();

/* Word keyframe codecs: the rotation of the node at a whole frame. Like the byte form it needs a key at or
   after the frame. */
void __fastcall animation_codec_word_keyframe_rotation_sample();

/* Word keyframe codecs: the translation of the node at a whole frame, blended between the keys around it. */
void __fastcall animation_codec_word_keyframe_translation_sample();

void __fastcall animation_codec_word_keyframe_scale_sample();

#endif
