/* port/macos/include/llvm22_x86.h: a vector built-in that clang 22 no longer has and the port's clang 18 does. link_pc.sh
   puts it in front of each file of port/link.py's x86 build on a Mac, which is only read for its lists. */
#ifndef PORT_MACOS_LLVM22_X86_H
#define PORT_MACOS_LLVM22_X86_H
#if !__has_builtin(__builtin_ia32_sqrtss)
#define __builtin_ia32_sqrtss(a) __extension__({ __typeof__(a) port_root_ = (a); \
    port_root_[0] = __builtin_sqrtf(port_root_[0]); port_root_; })
#endif
#endif
