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
/* compat/symbol_names.h gives a non-x86 the label #name, which in Mach-O
   lacks the leading underscore every C reference and dlsym expect */
#define PORT_SYMBOL_NAMES_H
#define PORT_SYMBOL(name, symbol)
#define PORT_CC(letter) "A"
#endif
