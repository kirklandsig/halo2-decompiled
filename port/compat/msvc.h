/* The build includes this header before every game file. It adapts
   Microsoft's keywords, calling conventions and intrinsics to clang
   and GCC, and keeps the game's layout and rounding rules. It also has
   the runtime report up to 64 distinct __assume(0) locations by default
   and inserts a call after rdtsc to read the console clock. The switches at the end say
   which headers in include/ get their answers from the port. */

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

/* Keep the explicit __cdecl and __stdcall conventions. The game's
   default is __fastcall. GCC has no option for that default and would
   take a declaration that says so and one that does not for two
   functions, so here neither says it. */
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

/* With -fshort-wchar GCC keeps its own 16-bit wchar_t for L literals.
   -fpermissive accepts the conversions to and from unsigned short. */

#endif /* GCC */

/* Gives a declaration the C name of a function of the port's, which is
   compiled without the game's conventions. */
#ifdef __cplusplus
#include "c_name_prefix.h"
#define PORT_C_LABEL(name) __asm__(PORT_C_NAME_PREFIX name)
#endif

/* If the game reaches a switch default marked __assume(0), report
   the location and normally continue instead of letting optimization discard
   the path. Leave nonconstant arguments unevaluated in ordinary builds.
   In light_projection_constants.cpp and light_shadow_constants.cpp the
   port selects the console's case before the switch. */
#ifdef __cplusplus
extern "C" void __cdecl port_assume_reached(const char *file, int line, const char *function)
	PORT_C_LABEL("port_assume_reached");
#ifndef PORT_CHECKS_PROMISES
#define __assume(e) \
	(__builtin_constant_p(e) && !(e) ? port_assume_reached(__FILE__, __LINE__, __FUNCTION__) : (void)0)
#else
/* A program that port/checks/run.py builds with --undefined=promises has
   PORT_CHECKS_PROMISES. There __assume evaluates nonconstant arguments too,
   and a false one goes to port_checks_promise, which reports the place
   (port/checks/promises.c). */
extern "C" void __cdecl port_checks_promise(const char *file, int line, const char *function, const char *text)
	PORT_C_LABEL("port_checks_promise");
#define __assume(e) \
	((__builtin_constant_p(e) && !(e) ? port_assume_reached(__FILE__, __LINE__, __FUNCTION__) : (void)0), \
		(e) ? (void)0 : port_checks_promise(__FILE__, __LINE__, __FUNCTION__, #e))
#endif
#endif

/* Include x86_in_c.h, the portable functions that replace the game's
   assembly blocks. not_x86/source.py puts the calls of them into copies
   of the source. Clang on an x86 reads the blocks themselves, so it gets
   _M_IX86 instead, which an ELF target may lack. PORT_X86_IN_C selects
   the portable functions on an x86 too, to compare them. */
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

/* The game reads the processor's clock in assembly blocks. After each
   rdtsc, a call writes the console clock count to EDX and EAX
   and preserves the other registers. rdtsc stays, so that clang sees
   the two change. */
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

/* PORT_WAITS marks a function with a loop that polls plain memory until
   another thread writes it. It keeps clang from moving the load out of
   the loop, which would then never end. plain_waits.py finds such loops
   and checks this list. */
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

/* new T() clears an object of these classes before its constructor runs,
   and the console's compiler did not. That would erase the size that the
   physics allocator saved in the block, or the live fields around the two
   tables that are made anew when the network shuts down. So here new T()
   becomes new T, which clears nothing. */
#ifdef __cplusplus
#define c_physlib_processor_clock() c_physlib_processor_clock
#define c_physlib_array_service() c_physlib_array_service
#define c_physlib_immovable_body_filter() c_physlib_immovable_body_filter
#define c_simulation_event_dispatcher() c_simulation_event_dispatcher
#define c_simulation_entity_database() c_simulation_entity_database
#endif

/* The game's assembly blocks have these macros in the place of their
   reciprocal instructions (include/base/math/estimate_instructions.h). Each calls a routine of
   runtime/reciprocal_blocks.h, which gives the instruction's result or a
   table's and preserves the flags and all other registers. The self-move
   after the call tells clang which register changes. The FROM forms push
   their operand, and the routine takes it off the stack. */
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

/* The macros of Microsoft's stdlib.h, with a second evaluation of the
   argument that they choose. */
#ifndef min
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#endif

/* Give real_truncate in include/base/math/real_math_types.h the portable version
   of the x86 conversion instruction. With PORT_CONSOLE_FLOATS, its own
   C code converts the rounded float to long instead. */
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

/* Some headers in include/ let the game ask the port for something. Each
   of these switches says that the port answers that header's calls. */
/* include/players/mouse_aim.h: port/window/mouse_look.cpp */
#define PORT_MOUSE_LOOK
/* include/maps/map_copy_signal.h: port/runtime/clock_threads.c */
#define PORT_MAP_COPY_SIGNAL
/* include/players/campaign_players.h: port/runtime/console.c */
#define PORT_CAMPAIGN_PLAYERS
/* include/rendering/split_screen_detail.h: port/runtime/console.c
   include/rendering/render_lights_shadows_sky.h: port/graphics/model_detail.c */
#define PORT_SPLIT_SCREEN_DETAIL
/* include/base/game_notes.h: port/runtime/console.c */
#define PORT_GAME_NOTES
/* include/maps/level_limits.h: port/runtime/level_data.cpp and level_parts.cpp */
#define PORT_LEVEL_DATA

#endif /* PORT_MSVC_H */
