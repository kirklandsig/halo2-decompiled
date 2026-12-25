/* The layouts of an animation's compressed data, as the decoders in animation_channel_decoders.cpp and
   animation_keyframe_decoders.cpp read it through g_sampling_settings.codec_data, and what they share to
   unpack it. The first byte picks the codec in g_animation_codec_table; all offsets are in bytes from the
   start of the data. */

#ifndef ANIMATION_CHANNEL_DECODERS_H
#define ANIMATION_CHANNEL_DECODERS_H

#include <stddef.h>
#include "base_definitions.h"

/* a rotation as four signed words; the decoders turn them into reals and normalize the result */
struct s_quantized_quaternion
{
	short i;
	short j;
	short k;
	short w;
};
typedef char assert_quantized_quaternion_size[(sizeof(s_quantized_quaternion) == 0x8) ? 1 : -1];

/* _uncompressed_static_data_codec stores one value per channel for the whole animation.
   _8byte_quantized_rotation_only_codec and _blend_screen_codec store one value per frame.
   Each stride gives the size in bytes of one channel's sequence of values. */
struct s_animation_frame_table
{
	byte codec;
	byte unknown01[0xb];
	long translation_offset;
	long scale_offset;
	long rotation_stride;
	long translation_stride;
	long scale_stride;
	byte rotations[1];
};
typedef char assert_frame_table_translation_offset[(offsetof(s_animation_frame_table, translation_offset) == 0xc) ? 1 : -1];
typedef char assert_frame_table_scale_stride[(offsetof(s_animation_frame_table, scale_stride) == 0x1c) ? 1 : -1];
typedef char assert_frame_table_rotations[(offsetof(s_animation_frame_table, rotations) == 0x20) ? 1 : -1];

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
	dword rotation_runs[1];
};
typedef char assert_keyframe_table_translation_runs[(offsetof(s_animation_keyframe_table, translation_runs_offset) == 0xc) ? 1 : -1];
typedef char assert_keyframe_table_rotation_keys[(offsetof(s_animation_keyframe_table, rotation_keys_offset) == 0x20) ? 1 : -1];
typedef char assert_keyframe_table_scale_keys[(offsetof(s_animation_keyframe_table, scale_keys_offset) == 0x28) ? 1 : -1];
typedef char assert_keyframe_table_rotation_runs[(offsetof(s_animation_keyframe_table, rotation_runs) == 0x30) ? 1 : -1];

/* The low 12 bits of a run give the key count. The upper bits give the starting index in both
   the key array and the frame number array. */
enum
{
	k_animation_key_run_count_bits = 12,
	k_animation_key_run_count_mask = (1 << k_animation_key_run_count_bits) - 1
};

/* the approximate 1 / sqrt of the four sums in xmm0; the PC version uses a routine of its own for it, and for
   the reciprocal below */
#if GAME_BUILD && defined(PORT_RSQRTPS_XMM0)
#define QUANTIZED_ROTATION_ROOT PORT_RSQRTPS_XMM0
#else
#define QUANTIZED_ROTATION_ROOT rsqrtps xmm0, xmm0
#endif

/* *result = normalize(*a * t0 + *b * t1); a and b point to s_quantized_quaternion, result to quaternionf */
#define QUANTIZED_ROTATION_BLEND(a, b, t0, t1, result) 	__asm mov ecx, a 	__asm mov edx, b 	__asm mov eax, result 	__asm movq mm3, [ecx] 	__asm punpcklwd mm1, mm3 	__asm punpckhwd mm2, mm3 	__asm psrad mm1, 0x10 	__asm psrad mm2, 0x10 	__asm cvtpi2ps xmm1, mm1 	__asm cvtpi2ps xmm2, mm2 	__asm movq mm3, [edx] 	__asm punpcklwd mm1, mm3 	__asm punpckhwd mm2, mm3 	__asm psrad mm1, 0x10 	__asm psrad mm2, 0x10 	__asm movss xmm5, t0 	__asm movss xmm6, t1 	__asm shufps xmm5, xmm5, 0 	__asm shufps xmm6, xmm6, 0 	__asm cvtpi2ps xmm3, mm1 	__asm cvtpi2ps xmm4, mm2 	__asm movlhps xmm1, xmm2 	__asm movlhps xmm3, xmm4 	__asm mulps xmm1, xmm5 	__asm mulps xmm3, xmm6 	__asm addps xmm1, xmm3 	__asm emms 	__asm movaps xmm0, xmm1 	__asm mulps xmm0, xmm1 	__asm movaps xmm3, xmm0 	__asm shufps xmm3, xmm3, 0x4e 	__asm addps xmm0, xmm3 	__asm movaps xmm4, xmm0 	__asm shufps xmm4, xmm4, 0x11 	__asm addps xmm0, xmm4 	__asm QUANTIZED_ROTATION_ROOT 	__asm mov eax, result 	__asm mulps xmm1, xmm0 	__asm movaps [eax], xmm1

/* *result = normalize(*a), with the same types */
#define QUANTIZED_ROTATION_LOAD(a, result) 	__asm mov ecx, a 	__asm mov eax, result 	__asm movq mm3, [ecx] 	__asm punpcklwd mm1, mm3 	__asm punpckhwd mm2, mm3 	__asm psrad mm1, 0x10 	__asm psrad mm2, 0x10 	__asm cvtpi2ps xmm1, mm1 	__asm cvtpi2ps xmm2, mm2 	__asm emms 	__asm movlhps xmm1, xmm2 	__asm movaps xmm0, xmm1 	__asm mulps xmm0, xmm1 	__asm movaps xmm3, xmm0 	__asm shufps xmm3, xmm3, 0x4e 	__asm addps xmm0, xmm3 	__asm movaps xmm4, xmm0 	__asm shufps xmm4, xmm4, 0x11 	__asm addps xmm0, xmm4 	__asm QUANTIZED_ROTATION_ROOT 	__asm mulps xmm1, xmm0 	__asm movaps [eax], xmm1

/* r = an approximate 1 / x, both reals */
#if GAME_BUILD && defined(PORT_RCPSS_XMM0_FROM)
#define RECIPROCAL(r, x) 	__asm PORT_RCPSS_XMM0_FROM(x) 	__asm movss r, xmm0
#else
#define RECIPROCAL(r, x) 	__asm rcpss xmm0, x 	__asm movss r, xmm0
#endif

/* Blends a scale key toward the next one. offset is the number of frames since the key, and reciprocal is one
   divided by the number of frames between the two keys. */
__forceinline void animation_scale_interpolate(real current, real next, real reciprocal, real offset, real *result)
{
	*result = (next - current) * (reciprocal * offset) + current;
}

void __fastcall animation_codec_static_translation_sample();
void __fastcall animation_codec_static_scale_sample();
void __fastcall animation_codec_blend_screen_rotation_interpolate();
void __fastcall animation_codec_blend_screen_translation_interpolate();
void __fastcall animation_codec_scale_interpolate();
void __fastcall animation_codec_blend_screen_rotation_sample();
void __fastcall animation_codec_translation_sample();
void __fastcall animation_codec_quantized_rotation_interpolate();
void __fastcall animation_codec_quantized_translation_interpolate();
void __fastcall animation_codec_quantized_rotation_sample();

/* Byte keyframe codecs: finds the last rotation key of the node at or before the frame and blends it
   toward the next key by the exact frame, fraction included. */
void __fastcall animation_codec_byte_keyframe_rotation_interpolate();

/* Finds the translation key at or before the frame and blends toward the next key by the fraction of the
   interval elapsed. The last key holds its value. */
void __fastcall animation_codec_byte_keyframe_translation_interpolate();

/* Blends between scale keys using the elapsed fraction of their frame interval, or holds the last scale.
   The local weight is unused because animation_scale_interpolate computes it again. */
void __fastcall animation_codec_byte_keyframe_scale_interpolate();

#endif
