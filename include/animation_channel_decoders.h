/* Decoders read one node's rotation, translation or scale from g_sampling_settings.codec_data
   into *g_animation_decode_output. Each channel index counts earlier nodes that store that component,
   even those skipped by the node mask. The first byte selects the codec (the storage format).
   Offsets are in bytes from it. */

#ifndef ANIMATION_CHANNEL_DECODERS_H
#define ANIMATION_CHANNEL_DECODERS_H

#include "layout_checks.h"
#include "base_definitions.h"

/* A key stores a value at a particular frame. The low 12 bits of a run give the key count.
   The upper bits give the starting index in both the key array and the frame number array. */
enum
{
	k_animation_key_run_count_bits = 12,
	k_animation_key_run_count_mask = (1 << k_animation_key_run_count_bits) - 1
};

/* A rotation stored as four signed words. The decoder normalizes it after conversion to reals. */
struct s_quantized_quaternion
{
	short i;
	short j;
	short k;
	short w;
};
CHECK_SIZE(s_quantized_quaternion, 0x8);

/* _uncompressed_static_data_codec stores one value per channel for the whole animation.
   _uncompressed_animated_data_codec, _8byte_quantized_rotation_only_codec and _blend_screen_codec
   store one value per frame. Each stride is the distance in bytes between successive channels
   of the same component. Static channels ignore the strides. */
struct s_animation_frame_table
{
	byte codec;
	byte unknown01[0xb];
	long translation_offset;
	long scale_offset;
	long rotation_stride;
	long translation_stride;
	long scale_stride;
	byte rotations[1]; /* start of the variable-length rotation data */
};
CHECK_OFFSET(s_animation_frame_table, translation_offset, 0xc);
CHECK_OFFSET(s_animation_frame_table, scale_stride, 0x1c);
CHECK_OFFSET(s_animation_frame_table, rotations, 0x20);

/* The data of the keyframe codecs (byte_keyframe_lightly_quantized and its word and reverse forms). For each
   channel of a node there is a key run, which points into a sorted list of frame numbers (bytes or words) and
   the list of keys that belong to them. The rotation runs start at the end of this header, the others at
   their offsets. */
struct s_animation_keyframe_table
{
	byte codec;
	byte unknown01[0xb];
	long translation_runs_offset;
	long scale_runs_offset;
	long rotation_frames_offset;
	long translation_frames_offset;
	long scale_frames_offset;
	long rotation_keys_offset;
	long translation_keys_offset;
	long scale_keys_offset;
	long unknown2c;
	dword rotation_runs[1]; /* first of the rotation channel runs */
};
CHECK_OFFSET(s_animation_keyframe_table, translation_runs_offset, 0xc);
CHECK_OFFSET(s_animation_keyframe_table, rotation_keys_offset, 0x20);
CHECK_OFFSET(s_animation_keyframe_table, scale_keys_offset, 0x28);
CHECK_OFFSET(s_animation_keyframe_table, rotation_runs, 0x30);

/* Approximate the reciprocal length from the squared length repeated in all four lanes. */
#if GAME_BUILD && defined(PORT_RSQRTPS_XMM0)
#define QUANTIZED_ROTATION_ROOT PORT_RSQRTPS_XMM0
#else
#define QUANTIZED_ROTATION_ROOT rsqrtps xmm0, xmm0
#endif

/* Normalize the weighted sum of two quantized rotations into a quaternionf.
   Both rotation macros unpack each signed component into the upper half of a 32-bit word.
   Shifting right by 16 with the sign bit preserved gives its value for conversion to a real.
   In the blend, shuffle 0 copies each weight to all four lanes of its register.
   After squaring, shuffle 0x4e swaps the two halves. Adding gives alternating sums
   i*i + k*k and j*j + w*w. Shuffle 0x11 reverses that pattern so the next addition
   gives the squared length in every lane. */
#define QUANTIZED_ROTATION_BLEND(a, b, t0, t1, result) \
	__asm mov ecx, a \
	__asm mov edx, b \
	__asm mov eax, result \
	__asm movq mm3, [ecx] \
	__asm punpcklwd mm1, mm3 \
	__asm punpckhwd mm2, mm3 \
	__asm psrad mm1, 0x10 \
	__asm psrad mm2, 0x10 \
	__asm cvtpi2ps xmm1, mm1 \
	__asm cvtpi2ps xmm2, mm2 \
	__asm movq mm3, [edx] \
	__asm punpcklwd mm1, mm3 \
	__asm punpckhwd mm2, mm3 \
	__asm psrad mm1, 0x10 \
	__asm psrad mm2, 0x10 \
	__asm movss xmm5, t0 \
	__asm movss xmm6, t1 \
	__asm shufps xmm5, xmm5, 0 \
	__asm shufps xmm6, xmm6, 0 \
	__asm cvtpi2ps xmm3, mm1 \
	__asm cvtpi2ps xmm4, mm2 \
	__asm movlhps xmm1, xmm2 \
	__asm movlhps xmm3, xmm4 \
	__asm mulps xmm1, xmm5 \
	__asm mulps xmm3, xmm6 \
	__asm addps xmm1, xmm3 \
	__asm emms \
	__asm movaps xmm0, xmm1 \
	__asm mulps xmm0, xmm1 \
	__asm movaps xmm3, xmm0 \
	__asm shufps xmm3, xmm3, 0x4e \
	__asm addps xmm0, xmm3 \
	__asm movaps xmm4, xmm0 \
	__asm shufps xmm4, xmm4, 0x11 \
	__asm addps xmm0, xmm4 \
	__asm QUANTIZED_ROTATION_ROOT \
	__asm mov eax, result \
	__asm mulps xmm1, xmm0 \
	__asm movaps [eax], xmm1

/* Convert a single quantized rotation to a normalized quaternionf. */
#define QUANTIZED_ROTATION_LOAD(a, result) \
	__asm mov ecx, a \
	__asm mov eax, result \
	__asm movq mm3, [ecx] \
	__asm punpcklwd mm1, mm3 \
	__asm punpckhwd mm2, mm3 \
	__asm psrad mm1, 0x10 \
	__asm psrad mm2, 0x10 \
	__asm cvtpi2ps xmm1, mm1 \
	__asm cvtpi2ps xmm2, mm2 \
	__asm emms \
	__asm movlhps xmm1, xmm2 \
	__asm movaps xmm0, xmm1 \
	__asm mulps xmm0, xmm1 \
	__asm movaps xmm3, xmm0 \
	__asm shufps xmm3, xmm3, 0x4e \
	__asm addps xmm0, xmm3 \
	__asm movaps xmm4, xmm0 \
	__asm shufps xmm4, xmm4, 0x11 \
	__asm addps xmm0, xmm4 \
	__asm QUANTIZED_ROTATION_ROOT \
	__asm mulps xmm1, xmm0 \
	__asm movaps [eax], xmm1

/* r = an approximate 1 / x, both reals */
#if GAME_BUILD && defined(PORT_RCPSS_XMM0_FROM)
#define RECIPROCAL(r, x) \
	__asm PORT_RCPSS_XMM0_FROM(x) \
	__asm movss r, xmm0
#else
#define RECIPROCAL(r, x) \
	__asm rcpss xmm0, x \
	__asm movss r, xmm0
#endif

/* Blends a scale key toward the next one. offset is the number of frames since the key, and reciprocal is one
   divided by the number of frames between the two keys. */
__forceinline void animation_scale_interpolate(real current, real next, real reciprocal, real offset, real *result)
{
	*result = (next - current) * (reciprocal * offset) + current;
}

/* Read the node's fixed rotation, translation or scale into the output.
   Each static channel stores one value per node with that channel and ignores the frame. */
void __fastcall animation_codec_static_rotation_sample();
void __fastcall animation_codec_static_translation_sample();
void __fastcall animation_codec_static_scale_sample();

/* Interpolate full rotations, translations and scales by frame_fraction. Normalize the rotation. */
void __fastcall animation_codec_blend_screen_rotation_interpolate();
void __fastcall animation_codec_blend_screen_translation_interpolate();
void __fastcall animation_codec_scale_interpolate();

/* Copy the node's rotation or translation from the current frame.
   The quantized rotation codec also uses this translation reader. */
void __fastcall animation_codec_blend_screen_rotation_sample();
void __fastcall animation_codec_translation_sample();

/* Read the current rotation or blend two frames of rotation or translation.
   Only rotations are quantized. Both rotation paths normalize the result. */
void __fastcall animation_codec_quantized_rotation_interpolate();
void __fastcall animation_codec_quantized_translation_interpolate();
void __fastcall animation_codec_quantized_rotation_sample();

/* Blend the node's rotation keys at the requested fractional frame.
   Search the byte frame numbers for the last key at or before the frame and blend toward
   the next key. Hold the last rotation past the final key. */
void __fastcall animation_codec_byte_keyframe_rotation_interpolate();

/* Finds the translation key at or before the frame and blends toward the next key by the fraction of the
   interval elapsed. The last key holds its value. */
void __fastcall animation_codec_byte_keyframe_translation_interpolate();

/* Blends between scale keys using the elapsed fraction of their frame interval, or holds the last scale. */
void __fastcall animation_codec_byte_keyframe_scale_interpolate();

#endif
