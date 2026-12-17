// @flags /O2 /Gr /GL-
/* SOUND_LEVEL_CONSTANTS.CPP: the shared -64 dB floor, in read-only data.
   Kept out of whole-program optimization, so the gain reader at 0x2197b0
   loads this word, as retail does, instead of an immediate. */

#include "unknown_21e230.h"

s_decibel_constant const g_44a0b4 = { -64.0f };
extern real const g_45dbc0 = 1.0f;
/* 0x200747 multiplies the pulse interval by this read-only word. */
extern real const g_45dc0c = 2.0f;
