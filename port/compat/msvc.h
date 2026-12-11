/* port/compat/msvc.h: the compiler layer's first header. The port's build
   includes it before every game file (-include port/compat/msvc.h) so that
   GCC, or clang, reads the Microsoft keywords and declaration forms the game's
   source uses. It covers only forms the game uses; it changes no layout that
   the console build has, and it never changes the game source. */

#ifndef PORT_MSVC_H
#define PORT_MSVC_H

#if defined(__clang__)

/* clang, told -fms-extensions and -fms-compatibility, knows every Microsoft
   form the game uses by itself: __declspec, __forceinline, __int64, the
   calling conventions, __assume, __single_inheritance, __debugbreak,
   _ReadWriteBarrier and the ui64 literal suffix. On the msvc target it also
   lays out a pointer to a member function as Microsoft's compiler does.
   Nothing is defined for those, so the keywords keep their meaning.

   wchar_t: Microsoft's compiler of the console's era treats wchar_t as a
   name for unsigned short (its /Zc:wchar_t- default), and the game relies
   on it, passing its 16-bit text (word, an unsigned short) to the wide
   string calls and declaring one function both ways. clang does the same
   when told -fno-wchar (with -fshort-wchar for 16 bits); wchar_t is then an
   ordinary name, which this defines before any header uses it. clang's
   stddef.h, which would define wchar_t again, is told it is done
   (_WCHAR_T). __WCHAR_TYPE__ is undefined because the host's C++ library
   headers, if a build ever reaches them (probe.py --host-headers), test it
   and would otherwise define their unsigned short traits twice; port/compat
   itself includes none of them. */
#if __is_identifier(wchar_t)
typedef __WCHAR_TYPE__ wchar_t;
#undef __WCHAR_TYPE__
#define _WCHAR_T
#endif

#else /* GCC */

/* Inlining hints. __forceinline asks for inlining but, as with Microsoft's
   compiler, does not fail when a call cannot be inlined, so it maps to plain
   inline (GCC's always_inline would turn that into an error). __inline is
   GCC's own spelling already. */
#define __forceinline inline

/* Calling conventions. GCC knows them as attributes on 32-bit x86, written
   in the same place in a declaration. The whole program is rebuilt by one
   compiler, so they only have to agree with each other; mapping them keeps
   the stack and register use the game's assembly expects. */
#define __cdecl __attribute__((cdecl))
#define __stdcall __attribute__((stdcall))
#define __fastcall __attribute__((fastcall))

/* The 64-bit integer type. */
#define __int64 long long

/* Microsoft's member-pointer representation keywords. GCC has one
   representation (two words) for every class, so they mean nothing to it;
   see port/README.md for the size this costs. */
#define __single_inheritance

/* __assume(e) tells the compiler e holds; __assume(0) marks a place that is
   never reached. The condition is not evaluated: the game only passes 0 or a
   pointer test without side effects. */
#define __assume(e) ((e) ? (void)0 : __builtin_unreachable())

/* __declspec(form): each form the game uses becomes GCC's attribute.
   __declspec(x) pastes its argument onto a prefix, so __declspec(align(16))
   becomes port_declspec_align(16). */
#define __declspec(x) port_declspec_##x
#define port_declspec_align(n) __attribute__((aligned(n)))
#define port_declspec_noinline __attribute__((noinline))
#define port_declspec_naked __attribute__((naked))
#define port_declspec_noreturn __attribute__((noreturn))
#define port_declspec_nothrow __attribute__((nothrow))
/* novtable only lets Microsoft's compiler skip storing a vtable pointer in
   an abstract base's constructor; nothing to do. */
#define port_declspec_novtable

/* Compiler intrinsics the game calls: a breakpoint, and a barrier that stops
   the compiler moving memory accesses across it. They are functions, not
   macros, because some game files declare the barrier themselves
   (extern "C" void _ReadWriteBarrier(void);), which then names this one. */
extern "C" {
static inline void __debugbreak(void) { __asm__ __volatile__("int3"); }
static inline void _ReadWriteBarrier(void) { __asm__ __volatile__("" : : : "memory"); }
}

#endif /* GCC */

#endif /* PORT_MSVC_H */
