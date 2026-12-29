/* The uncompressed animated codec reads one node's rotation, translation and scale from the
   current frame into *g_animation_decode_output, even when asked to interpolate.
   The quantized rotation and blend screen codecs also use the scale decoder for whole frames. */

#ifndef ANIMATION_UNCOMPRESSED_DECODERS_H
#define ANIMATION_UNCOMPRESSED_DECODERS_H

void __fastcall animation_codec_uncompressed_rotation_sample();
void __fastcall animation_codec_uncompressed_translation_sample();
void __fastcall animation_codec_uncompressed_scale_sample();

#endif
