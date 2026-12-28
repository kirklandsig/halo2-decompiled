/* What the game's C library headers share: the marks that give a function the port's name for it, and abs.
   The game defaults to __fastcall on x86. Library calls and callbacks such as qsort's
   comparison use __cdecl, so each declaration in these headers says so. */

#ifndef PORT_CRT_H
#define PORT_CRT_H

/* the compiler's own headers: size_t, ptrdiff_t, NULL, offsetof, va_list
   and the va_ macros; they declare no functions */
#include <stddef.h>
#include <stdarg.h>
#include "c_name_prefix.h"

#ifdef __cplusplus
#define PORT_EXTERN_C_BEGIN extern "C" {
#define PORT_EXTERN_C_END }
#else
#define PORT_EXTERN_C_BEGIN
#define PORT_EXTERN_C_END
#endif

/* These two marks send a call to the port's function port_NAME on an ELF
   host, and leave it with the host's library on Windows. PORT_WIDE is for
   wide strings: the game's characters have 16 bits and an ELF host's 32.
   PORT_MICROSOFT is for what Microsoft's library does otherwise than the
   host's: the numbers of rand, and memcpy where the two parts overlap. */
#if defined(__ELF__)
#define PORT_WIDE(name) __asm__("port_" #name)
#define PORT_MICROSOFT(name) __asm__("port_" #name)
#else
#define PORT_WIDE(name)
#define PORT_MICROSOFT(name)
#endif

/* This mark sends a call to port_NAME on every host. fopen turns the
   console's paths into the host's, and qsort leaves equal items in the
   order of the game's own sort. On 64-bit ARM fseek has it too: the game
   gives a long of 32 bits there and the host takes one of 64, so the port's
   function has to widen it with its sign. */
#define PORT_RUNTIME(name) __asm__(PORT_C_NAME_PREFIX "port_" #name)

/* math.h and stdlib.h both declare abs. The overload for long keeps a
   call with a long unambiguous beside the ones for floating-point numbers
   in math.h. */
PORT_EXTERN_C_BEGIN
int __cdecl abs(int value);
PORT_EXTERN_C_END
#ifdef __cplusplus
inline long __cdecl abs(long value) { return value < 0 ? -value : value; }
#endif

#endif /* PORT_CRT_H */
