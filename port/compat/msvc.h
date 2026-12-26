/* The build includes this header before every game file. It adapts
   Microsoft's keywords, calling conventions and intrinsics to clang
   and GCC, and keeps the game's layout and rounding rules. */

#ifndef PORT_MSVC_H
#define PORT_MSVC_H

#if defined(__clang__)

/* The game passes unsigned short arrays to wide string calls. With
   -fno-wchar clang lets us name that same type wchar_t. Tell stddef.h
   and any host C++ headers to skip their own definitions. */
#if __is_identifier(wchar_t)
typedef __WCHAR_TYPE__ wchar_t;
#undef __WCHAR_TYPE__
#define _WCHAR_T
#endif

#else /* GCC */

/* GCC rejects calls it cannot inline with always_inline. The game
   uses __forceinline as a hint. */
#define __forceinline inline

/* Keep the register and stack conventions the assembly expects. The game's
   own functions are __fastcall whether a declaration says so or not. GCC has
   no option for that default and would take a declaration that says so and
   one that does not for two functions, so here none says it. */
#define __cdecl __attribute__((cdecl))
#define __stdcall __attribute__((stdcall))
#define __fastcall

#define __int64 long long

/* GCC uses the same member pointer representation for every class. */
#define __single_inheritance

/* Map the declaration attributes the game uses. */
#define __declspec(x) port_declspec_##x
#define port_declspec_align(n) __attribute__((aligned(n)))
#define port_declspec_noinline __attribute__((noinline))
#define port_declspec_naked __attribute__((naked))
#define port_declspec_noreturn __attribute__((noreturn))
#define port_declspec_nothrow __attribute__((nothrow))
/* novtable only lets Microsoft's compiler skip storing a vtable pointer in
   an abstract base's constructor; nothing to do. */
#define port_declspec_novtable

/* Some game files declare the barrier themselves, so it needs a
   function name. */
extern "C" {
static inline void __debugbreak(void) { __asm__ __volatile__("int3"); }
static inline void _ReadWriteBarrier(void) { __asm__ __volatile__("" : : : "memory"); }
}

/* GCC rejects a direct jump past an initializer. Each goto in the
   game names a label, so a computed goto to that label works here. */
#define goto goto *&&

/* Only a literal operator can handle the suffix on the number itself. */
#if __cplusplus >= 201103L
inline unsigned long long operator"" ui64(unsigned long long value) { return value; }
#endif

/* With -fshort-wchar GCC keeps its own 16-bit wchar_t for L literals.
   -fpermissive accepts the conversions to and from unsigned short. */

#endif /* GCC */

/* The game reaches some switch defaults marked __assume(0). Report
   the location and continue instead of letting optimization discard
   the path. Leave nonconstant arguments unevaluated in ordinary builds.
   Two places are reached (contrail_rendering.cpp, light_shadow_constants.cpp):
   there the source has a part for the port that runs the console's case. */
#ifdef __cplusplus
#define PORT_ASSUME_TEXT(x) #x
#define PORT_ASSUME_PREFIX(x) PORT_ASSUME_TEXT(x)
#if defined(__USER_LABEL_PREFIX__)
#define PORT_C_LABEL(name) __asm__(PORT_ASSUME_PREFIX(__USER_LABEL_PREFIX__) name)
#else
#define PORT_C_LABEL(name) __asm__(name)
#endif
extern "C" void __cdecl port_assume_reached(const char *file, int line, const char *function)
	PORT_C_LABEL("port_assume_reached");
#ifndef PORT_CHECKS_PROMISES
#define __assume(e) \
	(__builtin_constant_p(e) && !(e) ? port_assume_reached(__FILE__, __LINE__, __FUNCTION__) : (void)0)
#else
/* The promises check evaluates nonconstant arguments too. */
extern "C" void __cdecl port_checks_promise(const char *file, int line, const char *function, const char *text)
	PORT_C_LABEL("port_checks_promise");
#define __assume(e) \
	((__builtin_constant_p(e) && !(e) ? port_assume_reached(__FILE__, __LINE__, __FUNCTION__) : (void)0), \
		(e) ? (void)0 : port_checks_promise(__FILE__, __LINE__, __FUNCTION__, #e))
#endif
#endif

/* Use the assembly on clang for x86, including ELF builds where
   _M_IX86 may be absent. PORT_X86_IN_C selects the portable forms
   for comparison on the same processor. */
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

/* Keep rdtsc so clang sees EDX and EAX change. The following call puts
   the console's count into that pair and preserves other registers. */
#if defined(__cplusplus) && defined(__clang__) && defined(__i386__)
extern "C" void __cdecl port_time_stamp_in_place(void) PORT_C_LABEL("port_time_stamp_in_place");
#define rdtsc rdtsc __asm call port_time_stamp_in_place
#endif

/* ARM needs a hardware barrier as well as a compiler barrier. */
#if defined(__cplusplus) && defined(__arm__)
extern "C" {
static inline void _ReadWriteBarrier(void) { __asm__ __volatile__("dmb ish" : : : "memory"); }
}
/* Yield while waiting for another thread. */
#define __builtin_ia32_pause() __asm__ __volatile__("yield")
#endif

/* The loading screen waits for a piece of the map or the next picture. */
#ifdef __cplusplus
extern "C" void __cdecl port_copy_wait(bool const volatile *done, unsigned int milliseconds) PORT_C_LABEL("port_copy_wait");
extern "C" void __cdecl port_copy_finished(void) PORT_C_LABEL("port_copy_finished");
#endif

/* The loop polls plain memory written by another thread. Keep clang
   from moving the load out of the loop. plain_waits.py checks the list. */
#if defined(__cplusplus) && defined(__clang__)
#define PORT_WAITS __attribute__((optnone, noinline))
void __stdcall cache_copy_buffer_reclaim(long address, long user_data) PORT_WAITS; /* g_cache_copy_globals.done */
#endif

/* On ELF the game objects link first. Make their block writer weak
   so the complete implementation in library/encode.c wins. */
#if defined(__cplusplus) && defined(__clang__) && defined(__ELF__)
long __stdcall zlib_pack_buffer(unsigned char *destination, long *destination_size, unsigned char const *source,
	long source_size, long level, void *(__stdcall *allocate)(void *, long, long),
	void (__stdcall *release)(void *, void *), void *opaque) __attribute__((weak));
#endif

/* These classes rely on default initialization. Value initialization
   would erase the size saved by the physics allocator or the live
   fields around the two tables restored during network shutdown. */
#ifdef __cplusplus
#define c_havok_processor_clock() c_havok_processor_clock
#define c_havok_array_service() c_havok_array_service
#define c_havok_immovable_body_filter() c_havok_immovable_body_filter
#define c_simulation_event_dispatcher() c_simulation_event_dispatcher
#define c_simulation_entity_database() c_simulation_entity_database
#endif

/* The assembly replacements in runtime/reciprocal_blocks.h preserve
   flags and all registers except the result. A self-move tells clang
   which register changes. The FROM forms pop their memory operand. */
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

/* Match the game's macros, including the second evaluation of the
   selected argument. */
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif

/* (with the console's roundings the C body stands in the block's own place) */
#if defined(PORT_X86_IN_C_H) && !defined(PORT_CONSOLE_FLOATS)
#define PORT_TRUNCATE(x) x86_cvttss2si(x)
#endif

/* PORT_CONSOLE_FLOATS: this compile may round its floats where the console
   does (float_unit.py). An ARM compile that does says so on its command line.
   The contraction flag marks the game's own arithmetic for it; xmmintrin.h
   and x86_in_c.h clear it around the steps that are rounded one by one.
   PORT_ROUNDED forces the precision of a float store. */
#if defined(__clang__) && defined(__i386__)
#define PORT_CONSOLE_FLOATS
#endif
#ifdef PORT_CONSOLE_FLOATS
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

/* The port answers what include/mouse_aim.h has the game's source ask
   (port/window/mouse_look.cpp). */
#define PORT_MOUSE_LOOK
/* and what include/campaign_players.h and split_screen_detail.h do (port/runtime/console.c) */
#define PORT_CAMPAIGN_PLAYERS
#define PORT_SPLIT_SCREEN_DETAIL

#endif /* PORT_MSVC_H */
