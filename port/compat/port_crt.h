/* port/compat/port_crt.h: shared by the compiler layer's C library headers
   (string.h, wchar.h, stdlib.h, stdio.h, math.h, time.h, float.h). The game
   never includes it itself.

   Why the port has its own C library headers: the console build compiles
   every game file with /Gr, so a function declared without a calling
   convention is __fastcall. The port does the same (clang's
   -fdefault-calling-conv=fastcall), and then every function in the host's C
   library headers, which name no calling convention, would be called as
   __fastcall too, and several game files declare a C function themselves
   with __cdecl (memset) or pass __cdecl compare functions (qsort), which no
   longer agree with the host's declarations. These headers declare each C
   library name the game uses, and only those, with __cdecl, as the console's
   C library does, so they hold under any default. The host's C library
   still provides the code: these are its own functions, called the way it
   expects. */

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

/* 16-bit text. The game's wide strings are 16 bits a character (wchar_t is
   unsigned short to the console's compiler), but a C library for ELF hosts
   (Linux and the like) uses 32 bits, so its wcslen and kin cannot read the
   game's text. There the wide calls go to the port's own 16-bit versions
   (port/compat/msvc_runtime.c), each named port_<name> by an assembler
   label, so they never collide with the host's own. A Windows C library
   already uses 16 bits and keeps the plain names. */
#if defined(__ELF__)
#define PORT_WIDE_HOST_IS_32BIT 1
#define PORT_WIDE(name) __asm__("port_" #name)
#else
#define PORT_WIDE(name)
#endif

/* Standard C library calls whose host behaviour differs from Microsoft's in
   a way the game relies on: rand (Microsoft's generator and range) and
   memcpy over overlapping blocks (see string.h). On an ELF host the game
   reaches the port's own versions, named port_<name> by an assembler label
   as the wide calls are, so the host's own stay untouched for host code. A
   Windows build keeps the plain names: Microsoft's rand is the console's,
   and the runtime test, built for Windows and run under Wine, finds that
   library's memcpy moving overlapping blocks as memmove does (Microsoft's
   own is to be checked on Windows; port/README.md). */
#if defined(__ELF__)
#define PORT_MICROSOFT(name) __asm__("port_" #name)
#else
#define PORT_MICROSOFT(name)
#endif

/* Calls the game reaches in the port's runtime on every host, each named
   port_<name> by an assembler label:

   - fopen, for the console's drive paths ("d:\launch.txt"): no host's C
     library opens them, Windows's no more than an ELF host's (its d: is
     another drive; the runtime test built for Windows and run under Wine
     failed to open one), so port_fopen maps the path through the platform
     layer (see stdio.h).
   - qsort, for one order of equal elements: the C standard leaves it to
     the library, and the libraries differ (this host's keeps their first
     order, a Windows C library that was tried does not), so port_qsort is
     the port's own stable sort (see stdlib.h).

   The label starts with the target's own prefix for C names (an
   underscore on 32-bit Windows, none on ELF), so that the game's call
   names the symbol of the runtime's C definition. */
#define PORT_LABEL_TEXT(x) #x
#define PORT_LABEL_PREFIX(x) PORT_LABEL_TEXT(x)
#if defined(__USER_LABEL_PREFIX__)
#define PORT_RUNTIME(name) __asm__(PORT_LABEL_PREFIX(__USER_LABEL_PREFIX__) "port_" #name)
#else
#define PORT_RUNTIME(name) __asm__("port_" #name)
#endif

/* The Microsoft C library names (_vsnprintf, _wcsicmp, ...) have no
   counterpart in an ELF host's library: the port's runtime defines them
   under these names. */

/* abs of an integer, which both stdlib.h and math.h give, as the console's
   do: game files that include only math.h take abs of a long. C++ adds the
   long form (the C++ standard's <cstdlib>); without it a long argument would
   not choose between abs(int) and math.h's float and double forms. */
PORT_EXTERN_C_BEGIN
int __cdecl abs(int value);
PORT_EXTERN_C_END
#ifdef __cplusplus
inline long __cdecl abs(long value) { return value < 0 ? -value : value; }
#endif

#endif /* PORT_CRT_H */
