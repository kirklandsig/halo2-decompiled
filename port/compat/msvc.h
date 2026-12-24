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
   calling conventions, __single_inheritance, __debugbreak,
   _ReadWriteBarrier and the ui64 literal suffix. On the msvc target it also
   lays out a pointer to a member function as Microsoft's compiler does.
   Nothing is defined for those, so the keywords keep their meaning. It
   knows __assume too, but its meaning of it does not fit the game: see the
   end of this file.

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

/* A goto past an initialised variable. Microsoft's compiler lets a goto
   jump forward over a declaration with an initialiser (the variable is then
   just left unset), and about 20 game files do it. GCC rejects that in C++,
   even with -fpermissive, which only covers a variable with a destructor.
   GCC does not check a computed goto that way, so here every goto becomes
   one: goto label; reads as goto *&&label;, a jump to that label's own
   address, which GCC compiles as the plain jump (no indirect jump is left,
   at -O0 or -O1, in a file tested). Every goto in the game's code names a
   label (997 of them, none a computed goto of its own), so the macro fits
   each one. clang accepts the jumps itself under -fms-compatibility and
   does not get this. */
#define goto goto *&&

/* The ui64 literal suffix (one use: 3600000000ui64). A macro cannot reach
   it, since the suffix is part of the number's token, so GCC in C++98 has
   no way to read it. From C++11 on a literal operator can take it (GCC
   warns that suffixes without a leading _ are reserved; -w hides that). */
#if __cplusplus >= 201103L
inline unsigned long long operator"" ui64(unsigned long long value) { return value; }
#endif

/* wchar_t stays GCC's own 16-bit type (-fshort-wchar), distinct from
   unsigned short. Making it a macro for unsigned short, as Microsoft's
   compiler has it, was tried and does not pay: GCC still types L"" text as
   its own wchar_t, so an unsigned short array cannot be initialised from
   it (2 files then fail), and the one file it helps fails next on a
   platform name. Passing the game's 16-bit text between the two types is
   accepted under -fpermissive. */

#endif /* GCC */

/* __assume(e): the program's promise that e holds, and __assume(0) its
   promise that a place is never reached. The game has __assume(0) in 171
   places, nearly all a switch's default. Microsoft's compiler then leaves
   out the test for "none of the cases", so on the console a value outside
   the cases runs one of them, and the game does reach such a place: the
   mode of the light views (src/contrail_rendering.cpp) is 0, neither of its
   two cases, when the first level gives way to the second, and a dispatch
   that tests for 1 alone, as that file's notes describe the console's,
   runs the other case. To another
   compiler the promise is undefined behaviour: clang's own __assume(0) goes
   on with whatever statement follows when it does not optimise, and may
   drop the whole path when it does.

   So the port gives the place one meaning, the same with every compiler and
   at every optimisation level: __assume(0) calls the port's runtime
   (msvc_runtime.c), which reports the place on the standard error, once,
   and the program goes on with the statement after it. A switch's default
   then does nothing, or falls into the next case when the source has one
   after it, which need not be the case the console runs: the report names
   the place to look at. With HALO2_PORT_ASSUME_STOP=1 the first place
   reached ends the program instead (abort), for its call chain.

   __assume of anything the compiler cannot tell at once (a pointer that is
   not null) only helps Microsoft's optimiser; here it does nothing, and its
   argument is not evaluated, as with Microsoft's compiler. */
#ifdef __cplusplus
#define PORT_ASSUME_TEXT(x) #x
#define PORT_ASSUME_PREFIX(x) PORT_ASSUME_TEXT(x)
#if defined(__USER_LABEL_PREFIX__)
#define PORT_ASSUME_LABEL __asm__(PORT_ASSUME_PREFIX(__USER_LABEL_PREFIX__) "port_assume_reached")
#else
#define PORT_ASSUME_LABEL __asm__("port_assume_reached")
#endif
extern "C" void __cdecl port_assume_reached(const char *file, int line, const char *function)
	PORT_ASSUME_LABEL;
#ifndef PORT_CHECKS_PROMISES
#define __assume(e) \
	(__builtin_constant_p(e) && !(e) ? port_assume_reached(__FILE__, __LINE__, __FUNCTION__) : (void)0)
#else
/* a program built to look for broken promises (port/checks/promises.c) evaluates each one and reports the place; the
   runtime's own report of an __assume(0), and its stop, are as in every other program */
#if defined(__USER_LABEL_PREFIX__)
#define PORT_PROMISE_LABEL __asm__(PORT_ASSUME_PREFIX(__USER_LABEL_PREFIX__) "port_checks_promise")
#else
#define PORT_PROMISE_LABEL __asm__("port_checks_promise")
#endif
extern "C" void __cdecl port_checks_promise(const char *file, int line, const char *function, const char *text)
	PORT_PROMISE_LABEL;
#define __assume(e) \
	((__builtin_constant_p(e) && !(e) ? port_assume_reached(__FILE__, __LINE__, __FUNCTION__) : (void)0), \
		(e) ? (void)0 : port_checks_promise(__FILE__, __LINE__, __FUNCTION__, #e))
#endif
#endif

/* the name a function of the port's own C code has in its object file, whatever
   the target makes of a name in C++ */
#if defined(__cplusplus) && defined(__USER_LABEL_PREFIX__)
#define PORT_C_LABEL(name) __asm__(PORT_ASSUME_PREFIX(__USER_LABEL_PREFIX__) name)
#elif defined(__cplusplus)
#define PORT_C_LABEL(name) __asm__(name)
#endif

/* The game's assembly blocks. Beside each one the source has a call of a plain
   C body, for a whole-game build whose compiler does not say _M_IX86, the name
   by which Microsoft's compiler tells that it builds for x86. clang says it
   for a Windows target only, and reads the blocks on every x86 one.
   PORT_X86_IN_C, for measuring only, makes an x86 build with the C bodies, to
   run a game with them beside one with the blocks. */
#if defined(PORT_X86_IN_C) && defined(__cplusplus)
#undef _M_IX86
#include "x86_in_c.h"
#elif defined(__clang__) && defined(__i386__)
#ifndef _M_IX86
#define _M_IX86 600
#endif
#elif defined(__cplusplus)
#include "x86_in_c.h"
#endif

/* The processor's time stamp counter. The game reads it with the instruction,
   in ten places of its source, and takes it to run at the console's rate,
   733,333,333 a second. A PC's runs several times as fast. So every rdtsc of
   the game's is followed by a call that turns the count into the console's
   (port/runtime/clock_threads.c). The instruction stays in front of it: the
   compiler reads from it that EDX and EAX change, and the call changes nothing
   else. A new __asm begins the next instruction on the same line, in a block
   with braces too, and a macro's own name in its text is not replaced again. */
#if defined(__cplusplus) && defined(__clang__) && defined(__i386__)
extern "C" void __cdecl port_time_stamp_scale(void) PORT_C_LABEL("port_time_stamp_scale");
#define rdtsc rdtsc __asm call port_time_stamp_scale
#endif

/* The barrier the game puts between two accesses that another thread watches.
   On an x86 it holds back the compiler alone, and clang has it built in: the
   processor shows other threads one thread's reads in their order and its
   writes in theirs. ARM's does not, so there the barrier is an instruction
   too. The game files that declare it themselves then name this one. */
#if defined(__cplusplus) && defined(__arm__)
extern "C" {
static inline void _ReadWriteBarrier(void) { __asm__ __volatile__("dmb ish" : : : "memory"); }
}
/* The processor's word for "this thread only waits", by the name that the
   port's own C++ files know it by */
#define __builtin_ia32_pause() __asm__ __volatile__("yield")
#endif

/* Functions that wait for another thread by reading plain memory again and
   again. The console's code reads it on every turn; clang's optimiser, which
   may take memory that is not volatile to stay as it is where the loop
   itself does not change it, reads it once ahead of the loop, and the loop
   then never ends. A declaration here, ahead of the game's own, gives the
   function the attribute that keeps clang from optimising it, and the
   definition takes it over. port/probe.py --waits looks for such loops in
   the whole game and says which of them are not listed here. */
#if defined(__cplusplus) && defined(__clang__)
#define PORT_WAITS __attribute__((optnone, noinline))
void __stdcall cache_copy_buffer_reclaim(long address, long user_data) PORT_WAITS; /* g_cache_copy_globals.done */
#endif

/* A function the port's library folder has whole (port/library/encode.c),
   and of which the game source has a body too: the block writer of
   src/zlib_deflate_block.cpp, which calls two functions of the console's
   compression library that the port has no answer for. A Linux link takes
   the game's objects first and would keep the game's body; the game then
   stops at the first block it packs. A declaration here, ahead of the
   game's own, makes the game's definition a weak one, so the link keeps the
   library folder's whatever the order of the objects. The Windows link has
   the port's objects first and keeps theirs without this. */
#if defined(__cplusplus) && defined(__clang__) && defined(__ELF__)
long __stdcall zlib_pack_buffer(unsigned char *destination, long *destination_size, unsigned char const *source,
	long source_size, long level, void *(__stdcall *allocate)(void *, long, long),
	void (__stdcall *release)(void *, void *), void *opaque) __attribute__((weak));
#endif

/* `new T()` for a class without a constructor of its own. The C++ standard
   has the whole object cleared first; Microsoft's compiler of the console's
   era only stores the table and runs the members' constructors. The physics
   library's operator new writes the block's size into the object before that,
   and the block is given back by it, so there the size must stay. The
   network's shutdown (network_memory_dispose) puts two tables back into an object in
   use, whose other fields must stay as well. The macros read `T()` as plain
   `T`, which clears nothing. These five classes are the only ones where the
   clearing shows: the game's few others have every field set right after. */
#ifdef __cplusplus
#define c_havok_processor_clock() c_havok_processor_clock
#define c_havok_array_service() c_havok_array_service
#define c_havok_immovable_body_filter() c_havok_immovable_body_filter
#define c_simulation_event_dispatcher() c_simulation_event_dispatcher
#define c_entry_table() c_entry_table
#endif

/* The processor's approximate reciprocals inside the game's assembly blocks.
   The source lines that use the intrinsic are answered in compat/xmmintrin.h;
   an instruction written in a block is reached here. Under GAME_BUILD the
   game source puts one of these names where the instruction stands, when the
   name is defined: a call of a routine of compat/msvc_runtime.c that runs
   the very instruction, or with HALO2_PORT_RECIPROCAL=table gives the table's
   word (compat/reciprocal.h). The routine keeps every register and flag but
   the instruction's result. The move of a register onto itself after the call
   changes nothing; it tells the compiler that the block writes that register,
   which it reads from the instructions and cannot read from a call. FROM
   takes the argument from memory: it is pushed, and the routine drops it. */
#if defined(__clang__) && defined(__i386__)
#ifdef __cplusplus
extern "C" {
#endif
void __cdecl port_rsqrtps_xmm0(void);      /* rsqrtps xmm0, xmm0 */
void __cdecl port_rsqrtss_xmm0(void);      /* rsqrtss xmm0, xmm0 */
void __cdecl port_rsqrtss_xmm0_from(void); /* rsqrtss xmm0, a real in memory */
void __cdecl port_rcpss_xmm1_xmm0(void);   /* rcpss xmm1, xmm0 */
void __cdecl port_rcpss_xmm0_from(void);   /* rcpss xmm0, a real in memory */
#ifdef __cplusplus
}
#endif
#define PORT_RSQRTPS_XMM0 call port_rsqrtps_xmm0 __asm movaps xmm0, xmm0
#define PORT_RSQRTSS_XMM0 call port_rsqrtss_xmm0 __asm movaps xmm0, xmm0
#define PORT_RSQRTSS_XMM0_FROM(real_in_memory) push dword ptr real_in_memory __asm call port_rsqrtss_xmm0_from __asm movaps xmm0, xmm0
#define PORT_RCPSS_XMM1_XMM0 call port_rcpss_xmm1_xmm0 __asm movaps xmm1, xmm1
#define PORT_RCPSS_XMM0_FROM(real_in_memory) push dword ptr real_in_memory __asm call port_rcpss_xmm0_from __asm movaps xmm0, xmm0
#endif

/* The console's headers give every game file the two-argument min and max
   macros, and the game source calls them (min in src/render_device.cpp).
   The host's headers have no such macros, so the port gives them here, in the
   same form: each argument is evaluated again in the result, as there. */
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif

/* Which floats the console rounds where, and how it divides, is settled in the
   compiled code by compat/float_unit.py. It has to know the arithmetic of the
   game's own lines from the vector calls' of compat/xmmintrin.h, whose steps
   are single instructions on the console. This pragma marks it: allowed to
   contract a product and a sum into one step, which this processor does not
   have, so nothing else changes. The vector header switches the mark off for
   itself.
   PORT_ROUNDED(x) is x rounded to a float, for the places where the console
   stored a value that it could have kept on its float unit. */
#if defined(__clang__) && defined(__i386__)
#pragma clang fp contract(fast)
#endif
#ifdef __cplusplus
static inline float port_rounded(float x)
{
	__asm__("" : "+m"(x));
	return x;
}
#define PORT_ROUNDED(x) port_rounded(x)
#endif

#endif /* PORT_MSVC_H */
