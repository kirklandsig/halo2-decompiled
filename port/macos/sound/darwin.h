/* port/macos/sound/darwin.h: supplies the thread, rounding and symbol definitions
   that let the sound device and its test drivers build unchanged on macOS.
   build.py includes it with -include. Each comment names the file that needs the definition. */
#ifndef PORT_MACOS_SOUND_DARWIN_H
#define PORT_MACOS_SOUND_DARWIN_H
#include <fenv.h>
#include <pthread.h>

/* common.c */
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_RECURSIVE_MUTEX_INITIALIZER
/* mixer.c asks only whether SSE rounds downward (MXCSR bits 13 and 14 = 01) */
#define __builtin_ia32_stmxcsr() (fegetround() == FE_DOWNWARD ? 0x2000u : 0u)
/* Let the compiler give C symbols the leading underscore that Mach-O uses.
   On non-x86 targets compat/symbol_names.h sets the assembler label to #name
   and leaves out that underscore. Calls to dlsym use the plain C name. */
#define PORT_SYMBOL_NAMES_H
#define PORT_SYMBOL(name, symbol)
#endif
