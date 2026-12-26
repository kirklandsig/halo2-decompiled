/* Uncompressed tracks supply the current frame's rotation, translation and scale.
   Even an interpolation request reads just that frame into g_animation_decode_output. */

#ifndef ANIMATION_UNCOMPRESSED_DECODERS_H
#define ANIMATION_UNCOMPRESSED_DECODERS_H

void __fastcall animation_codec_uncompressed_rotation_sample();
void __fastcall animation_codec_uncompressed_translation_sample();
void __fastcall animation_codec_uncompressed_scale_sample();

#endif
