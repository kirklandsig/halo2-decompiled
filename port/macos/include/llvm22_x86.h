/* port/macos/include/llvm22_x86.h: the x86 pass of port/link.py on a Mac, where clang is newer than the port's 18.
   Given with --flag; that pass is only read for its lists (what to join, which units to keep). */
#ifndef PORT_MACOS_LLVM22_X86_H
#define PORT_MACOS_LLVM22_X86_H
#if !__has_builtin(__builtin_ia32_sqrtss)
#define __builtin_ia32_sqrtss(a) __extension__({ __typeof__(a) port_root_ = (a); \
    port_root_[0] = __builtin_sqrtf(port_root_[0]); port_root_; })
#endif
#endif
