/* Supplies the calling conventions and symbol names shared by the game's C library headers.
   The game defaults to __fastcall on x86. Library calls and callbacks such as qsort's
   comparison use __cdecl, so each declaration must say so explicitly. */

#ifndef PORT_CRT_H
#define PORT_CRT_H

/* the compiler's own headers: size_t, ptrdiff_t, NULL, offsetof, va_list
   and the va_ macros; they declare no functions */
#include <stddef.h>
#include <stdarg.h>

#ifdef __cplusplus
#define PORT_EXTERN_C_BEGIN extern "C" {
#define PORT_EXTERN_C_END }
#else
#define PORT_EXTERN_C_BEGIN
#define PORT_EXTERN_C_END
#endif

/* The game uses 16-bit wide characters. ELF hosts use 32 bits, so
   wide calls go to the port's 16-bit routines there. The same hosts
   need the port's rand sequence and its overlap-safe memcpy. */
#if defined(__ELF__)
#define PORT_WIDE(name) __asm__("port_" #name)
#define PORT_MICROSOFT(name) __asm__("port_" #name)
#else
#define PORT_WIDE(name)
#define PORT_MICROSOFT(name)
#endif

/* fopen maps console paths and qsort fixes the order of equal items.
   The ARM64 build also redirects fseek to widen its offset. Include
   the target's C symbol prefix (an underscore on 32-bit Windows). */
#define PORT_LABEL_TEXT(x) #x
#define PORT_LABEL_PREFIX(x) PORT_LABEL_TEXT(x)
#if defined(__USER_LABEL_PREFIX__)
#define PORT_RUNTIME(name) __asm__(PORT_LABEL_PREFIX(__USER_LABEL_PREFIX__) "port_" #name)
#else
#define PORT_RUNTIME(name) __asm__("port_" #name)
#endif

/* math.h and stdlib.h share these declarations. Give a C++ long
   argument an exact match alongside the floating-point overloads in math.h. */
PORT_EXTERN_C_BEGIN
int __cdecl abs(int value);
PORT_EXTERN_C_END
#ifdef __cplusplus
inline long __cdecl abs(long value) { return value < 0 ? -value : value; }
#endif

#endif /* PORT_CRT_H */
