// @flags /O2 /Ob1 /Gr
/* UNKNOWN_01E930.CPP: Bink movie playback

Bink allocates through function_156710 and
function_156810, which video_playback_setup (unknown_155ea0.cpp)
registers: the allocations come from a permanent block of physical memory
and are tracked in g_4e9148. */

#include "unknown_11c920.h"
#if GAME_BUILD
#include "unknown_234c64.h"
#endif
#include "globals.h"
#include "unknown_01e930.h"
#include "unknown_03d380.h"
#include "physical_memory.h"
#include <xtl.h>
#include <d3d8.h>
#include <string.h>

enum
{
	k_maximum_bink_allocations = 16,
	k_bink_allocation_slack = 0x3000
};

/* the outstanding Bink allocations and their count */
void *g_4e9148[k_maximum_bink_allocations];
long g_510c64;
/* the available physical memory, in kilobytes */
long g_47ff80 = NONE;
dword g_51ebec;
#if !GAME_BUILD
extern dword g_54d5b8;
#endif
extern byte g_4e6388;

void __stdcall function_18f1c0(long a);
void function_12d520(long a);
bool function_12b3c0(void);
bool function_23e400(long button);
void function_156960(void);
void __stdcall function_35b90(void *material);
void __stdcall function_363a0(void *vertices);
void __stdcall function_1e930(long a);
int __stdcall function_3e2330(void *movie);
int __stdcall function_3e2870(void *movie);
void __stdcall function_3e2e50(void *movie);
int __stdcall function_3e2830(void *movie, void *destination, long pitch, long height, long x, long y, dword flags);

byte g_4c1a18;

/* the texture cache's physical memory (unknown_12c0d0.cpp) */
extern s_physical_object *g_4e6464;
byte g_4e6389;

/* the sound settings Bink plays through (unknown_01e930.h) */
s_bink_sound_settings *g_51ebe4;

/* the bitmap the movie's texture is drawn as */
struct s_bink_bitmap
{
	dword signature;
	short width;
	short height;
	byte depth;
	byte unknown09;
	short unknown0a;
	short format;
	short flags;
	byte unknown10[0x28 - 0x10];
	long unknown28;
	byte unknown2c[0x34 - 0x2c];
	long size;
	byte unknown38[0x4c - 0x38];
	long unknown4c;
	void *texture;
	long unknown54;
};

s_bink_bitmap g_55ece8;

long __stdcall function_12d2f0(long a, long b, long c, long d);
void function_12c600(void);
double timing_ticks_to_seconds(__int64 ticks);
bool function_163870(void);
struct D3DTexture *function_23e340(long width, long height, short format,
	void *(__stdcall *allocate)(long size, long alignment), long *size, void **data, struct D3DTexture *header);
short function_1358c0(short format);
void __stdcall function_3e0450(void *open, void *direct_sound);
void *__stdcall function_3e0af0(char const *name, dword flags);
int __stdcall function_3e2630(void *movie, dword track, dword *bins, dword count);
int __stdcall function_3e2680(void *movie, dword track, dword *bins, long *volumes, dword count);
void *__stdcall function_3e3c90(void *a);

/* the shared body of function_155e50, which retail inlines into
   the memory callbacks */
PRIVATE inline void bink_update_memory_available(void)
{
	MEMORYSTATUS status;

	memset(&status, 0, sizeof(status));
	status.dwLength = sizeof(status);
	GlobalMemoryStatus(&status);
	g_47ff80 = status.dwAvailPhys >> 10;
}

// @retail 0x155e50
void function_155e50(void)
{
	bink_update_memory_available();
}

// @retail 0x155f60
bool function_155f60(void)
{
	return g_4e9188.movie && g_4e9188.initialized;
}

// @retail 0x1565e0
void function_1565e0(void)
{
	if (g_4e9188.initialized && g_4e9188.permanent_memory)
	{
		function_12d520((long)g_4e9188.permanent_memory);
		g_4e9188.permanent_memory = NULL;
		g_4e9188.texture = NULL;
		g_4e9188.permanent_memory_size = 0;
	}
}

// @retail 0x156560
void function_156560(void)
{
	if (g_4e9188.initialized)
	{
		if (g_4e9188.movie)
		{
			function_3e2ff0(g_4e9188.movie);
			g_4e9188.movie = NULL;
		}
		function_1565e0();
		if (g_4e9188.flag1)
		{
			g_4e9188.flag1 = false;
			g_4e6388 = 0;
		}
	}
}

/* a lifecycle callback with the body of function_156560 */
// @retail 0x1566c0
void __stdcall function_1566c0(dword a, dword b)
{
	if (g_4e9188.initialized)
	{
		if (g_4e9188.movie)
		{
			function_3e2ff0(g_4e9188.movie);
			g_4e9188.movie = NULL;
		}
		function_1565e0();
		if (g_4e9188.flag1)
		{
			g_4e9188.flag1 = false;
			g_4e6388 = 0;
		}
	}
}

// @retail 0x1565a0
void bink_playback_end(void)
{
	if (g_4e9188.initialized)
	{
		function_156560();
		if (g_4e9188.flags & 0x20)
			function_18f1c0(0);
		g_4e9188.flags = 0;
		g_51ebec = g_54d5b8;
	}
}

// @retail 0x155ed0
void function_155ed0(void)
{
	if (g_4e9188.initialized)
	{
		function_156560();
		if (g_4e9188.flags & 0x20)
			function_18f1c0(0);
		g_51ebec = g_54d5b8;
		memset(&g_4e9188, 0, sizeof(g_4e9188));
	}
}

/* takes size bytes, aligned, from the top of the permanent block (the texture
   allocator 0x23e340 calls) */
// @retail 0x156620
void *__stdcall function_156620(long size, long alignment)
{
	byte *result = g_4e9188.permanent_memory + (g_4e9188.permanent_memory_size - size);

	if (alignment)
	{
		unsigned long mask = (unsigned long)alignment - 1;

		if ((long)result & mask)
		{
			size += (alignment - (long)result) & mask;
			result -= (alignment - 1) & (alignment - (long)result);
		}
	}
	g_4e9188.permanent_memory_size -= size;
	return result;
}

// @retail 0x156690
bool function_156690(void)
{
	bool result = true;

	for (short i = 0; i < g_510c64; i++)
	{
		if (g_4e9148[i])
			result = false;
	}
	return result;
}

// @retail 0x156710
void *__stdcall function_156710(unsigned long size)
{
	void *result = NULL;

	bink_update_memory_available();

	if (g_510c64 > 0 && !g_4e9148[0] && function_156690())
	{
		g_510c64 = 0;
		g_4e9188.permanent_memory_used = 0;
	}

	if (g_4e9188.permanent_memory_used + size <= (unsigned long)g_4e9188.permanent_memory_size &&
		g_510c64 < k_maximum_bink_allocations && g_4e9188.permanent_memory)
	{
		result = g_4e9188.permanent_memory + g_4e9188.permanent_memory_used;
		g_4e9188.permanent_memory_used += size;
		XPhysicalProtect(result, size, PAGE_READWRITE);
		g_4e9148[g_510c64++] = result;
		function_155e50();
		g_4e9188.permanent_memory_used += k_bink_allocation_slack;
		if (g_4e9188.permanent_memory_used > g_4e9188.permanent_memory_size)
			g_4e9188.permanent_memory_used = g_4e9188.permanent_memory_size;
	}
	return result;
}

// @retail 0x156810
void __stdcall function_156810(void *block)
{
	bink_update_memory_available();
	for (long i = 0; i < g_510c64; i++)
	{
		if (g_4e9148[i] == block)
		{
			g_4e9148[i] = NULL;
			break;
		}
	}
	bink_update_memory_available();
}

// @retail 0x156ab0
bool function_156ab0(void)
{
	long buttons[] = { 0, 1, 2, 3, 4, 5, 6, 7, 12, 13 };
	bool result = false;

	for (dword i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++)
	{
		if (function_23e400(buttons[i]))
		{
			result = true;
			break;
		}
	}
	return result;
}

// @retail 0x1568d0
void function_1568d0(void)
{
	D3DLOCKED_RECT locked;

	function_3e2870(g_4e9188.movie);
	function_3e2e50(g_4e9188.movie);
	g_4e9188.texture->LockRect(0, &locked, NULL, 0);
	if (locked.pBits)
		function_3e2830(g_4e9188.movie, locked.pBits, locked.Pitch, g_4e9188.height, 0, 0, g_4e9188.copy_flags | 0x80000000);
}

// @retail 0x155f80
void function_155f80(bool synchronous)
{
	if (g_4e9188.initialized && g_4e9188.movie)
	{
		if (function_12b3c0())
		{
			if (!synchronous)
				g_4e9188.unknown02 = !function_3e2330(g_4e9188.movie);
		}
		else if (synchronous)
		{
			while (function_3e2330(g_4e9188.movie))
				;
			g_4e9188.unknown02 = true;
		}

		if ((g_4e9188.flags & 2) && (!(g_4e9188.flags & 0x100) || g_4e9188.unknown03) && function_156ab0() ||
			g_4e9188.finished)
			bink_playback_end();

		s_bink_movie *movie = (s_bink_movie *)g_4e9188.movie;
		if ((!movie || movie->frame_number == movie->frames) && !(g_4e9188.flags & 1))
			g_4e9188.finished = true;
	}
}

// @retail 0x156040
void function_156040(void)
{
	if (g_4e9188.initialized && g_4e9188.movie)
	{
		if (function_12b3c0())
			g_4e9188.unknown02 = true;
		if (g_4e9188.unknown02)
		{
			function_1568d0();
			g_4e9188.unknown02 = false;
		}
		function_156960();
		function_155f80(true);
	}
}

PRIVATE inline __int64 bink_read_tsc(void)
{
	volatile __int64 t = 0;
	__asm rdtsc
}
// score 245 (was 274): earlier 272, 246; frame 0x3c versus 0x40, allocation homes and SSE scheduling differ.
// MiniMax I (11-05): no new form, no lower score. Our frame is 0x3c against retail's 0x40 because we
// save esi at the entry, and retail's `movss` stores and `fcompi` timeout compare need /arch:SSE, which
// this file's flags do not carry (its thirteen other functions match with them). Also tried: /arch:SSE on
// this file's flags (256, the other fifteen unchanged), the size read back from permanent_memory_size
// (276, 278), the block pointer declared after the early calls so that esi is shrink-wrapped as in
// retail (264) with a dword mask (290) and with retail's branchless size (292).
// MiniMax B (11-03): no new form, no lower score. Retail's frame is 0x40 against our 0x3c and its
// timeout compare (`fld`/`fcompi`) and its `movss` stores need /arch:SSE, which this file's flags line
// does not carry; the build flags are the user's decision, so this file was not changed.
// MiniMax S (10-31): no new form, no lower score. Retail zeroes its homes with ebx after an early
// `xor ebx, ebx` and builds the allocation size as ((flags & 0x100) | 0x40) << 16; ours derives the same
// size through a `large` bool and a ternary and zeroes the homes with eax. Our frame is one dword short.
// the retry ordinal as a function-scope local 239 (MiniMax E run 12; under the keep bar, restored).
// Round 231: shared retry helper/native byte block/both/shared audio arrays/helper-arrays/byte-
// arrays/all/Boolean large-block selection 313/287/313/339/364/339/364/347; separate noinline
// format-size query declaration 287. Original body and declaration restored.
// Frame 0x3c versus 0x40, timestamp and output homes,
// retry expansion, float comparison and material scheduling still differ.
// Earlier retry/native block/shared audio forms 313/287/313/339/364/339/364/347;
// format-size noinline 287. Native Boolean allocation choice 256 (plain).
// Round 219: early texture outputs, output names, timestamp names and both names
// 287 each; earlier large decision 286 (rejected); earlier size plus decision 295;
// common void exit 287; SSE ownership original/Boolean 287/266, restored.
// Round 212: allocation result first 244 (plain kept); retry ordinal/clock declaration
// first 256/256; result+ordinal/result+clock/ordinal+clock/all 260/244/256/260;
// direct skip result 286; full-width mask/Boolean decisions 289/290, with result
// first 273/274. The frame remains 0x3c versus 0x40.
// Round 223: two-use sound-interface value 274; allocation-size branches 256;
// both 274; consistent movie-global reads 256; sound/movie 274; size/movie 256;
// all three 274; per-branch volume arrays before channel arrays 256. All restored.
// Round 165: Skip-result byte/short/long/dword at original scope 244/274/274/274; entry true
// initialization 258/287/287/287. SSE policy diagnostic 250, restored. Frame 0x3c versus 0x40
// and clock/output homes remain; original body, helpers and flags restored.
// Round 246: complementary small-allocation bool/byte/short/long 270/270/289/289; the same
// parameter-derived decision at entry 306/306/305/298. Original large decision restored.
// Round 225: native long/dword allocation result, with ordinary/role-named audio arrays,
// early/late zero lifetime: 244/244/256/256/244/244/256/256. Original body restored;
// frame 0x3c, clock/output homes and instruction policy remain.
// Round 251: bounded retry short/word/byte/dword carriers 263/263/259/245;
// the same four with a scoped timeout else phase 263/263/259/245. Frame stays
// 0x3c; original ordinal, continue graph and full executable body restored.
// Round 212: native status zero/length aggregate initialization, original/entry texture outputs
// and bins/volumes declaration orders [286, 286, 286, 286, 285, 285, 285, 285]. Original shared
// producer and body restored; frame and clock/output homes remain.
// Round 217: initialized texture size/data/both at native phase 246/246/249;
// the same private output defaults at entry 284/284/295; both outputs in reverse
// declaration order at native/entry phase 249/295. Original body restored.
// Round 269: Successful allocation/movie/texture phase nesting, seven subsets,
// and all with post-protection acceptance nested: 245 each at 1104 bytes.
// Original early cleanup returns, helpers and full body restored; frame stays 0x3c.
// Timestamp producer original with inclusive/selected clamp 245/244; forced
// with original/inclusive/selected clamp 244/245/244; outlined with all three
// clamps 310 each. Original helper contract, clamp and full body restored.
// Round 274: Common false-default skippability across both admission tests, bool/byte/short/long
// at the original phase 267/267/276/276, at entry 285/285/287/287. Original result,
// allocation/clock/audio/output phases and full body restored; frame remains 0x3c.
// Separate native constant audio arrays at entry: surround bins/volumes, stereo bins/volumes,
// surround pair/stereo pair/both bins/all 290/300/289/299/307/296/297/306. All restored.
// Round 411: Allocation result produced on both admission arms, void/byte pointers and
// long/dword carriers with entry/post-clock declarations, all eight 285; each carrier
// with false-default skippability at admitted/entry phase, all eight 281. All are 1098
// bytes with frame 0x3c; original entry allocation zero and complete body restored.
// Round 214: native start/elapsed/both clock records at original or entry declaration phases,
// including independent mixed phases, 244 each in eight forms. Exact-only records restored;
// frame 0x3c/0x40 and status/clock/output homes and instruction policy remain.
// Round 431: Allocation-clock/memory-decoder/texture-output consumption scopes, seven subsets; all with
// read-only movie input: 244/244/244/244/244/244/244/244. Original consumption scopes, helpers and
// complete executable body restored.
// Round 21 (lane 13): retail builds this body with SSE (movss stores of 1.0f, `fld; fcompi` for the
// timeout) while this file has no /arch:SSE; no other function here has float code. Retail's size is
// `((flags & 0x100) | 0x40) << 16` with the mask spilled to a dword slot (the 0x40 frame) and the
// start time's low half in EDI. `dword large = flags & 0x100` 273; the mask test written at both
// uses (retail's or/shl size) 269; the allocation result declared after the start time 256; both
// 287; `(real)` on the seconds before the 0.1f compare 244 (float compare, still fcomp/fnstsw).
// Round 104: retail is SSE code (movss stores, fcompi), so the body belongs with src/unknown_1564e0.cpp's SSE
// Bink functions (moved there, with the memory helper in unknown_01e930.h). There: the ternary testing
// `(flags & 0x100)` itself gives retail's and/or 0x40/shl 0x10 (a `large` local gives neg/sbb); the movie open as
// an if/else with a call per arm gives retail's branch and spills the mask; `size` read back from
// permanent_memory_size after the three stores gives retail's ebp size/esi block/edi start; the retry loop as a
// do/while is unrotated (for (;;) and do-while(true) rotate); `!((real)timing_ticks_to_seconds(elapsed) < 0.1f)`
// gives fld dword/fcompi/jbe; `function_1358c0(g_55ece8.format)` stays a call; the success path inside a positive
// last texture test puts the shared failure exit last; one bool for both loading queries gives cmp al, bl.
// Together aligned 109 -> 74 but 322 at 1061 bytes: frame 0x44 (retail packs start with the first clock temporary
// and the second clock temporary with the memory status, ours the other way), two zero stores to the status slot
// at entry unexplained, D3DDevice_IsBusy out of line in every unrotated loop form, the size constant 10 in ebp.
// Lane 18 round 6: the calls line up by position through SwitchToThread; after it ours trails by 13 instructions
// (the rotated loop's second allocation call and the failure exit placed after the loop). Size query called with
// `g_55ece8.format` (stays a call, 10 not in EBP) 245; that plus long width/height in 0x23e340 and its
// declaration 252; do/while retry loop 315 (1061 bytes, unrotated, D3DDevice_IsBusy a call); the same with the
// attempts branch ending in `continue` 315; do/while plus the format-field query 311. Original body restored.
// Round 109 (lane 6, fast; the body re-checked against retail field by field, no value difference): the size as
// `(flags & 0x100) ? ...` with the movie flags still from `large` 275; both through the mask, no `large` 269; the
// retry counter declared after the block pointer 260, before it 260; `!(seconds < 0.1f)` 244 (same code). The x87
// `fcomp qword`/fnstsw compare and the 1.0f stores stay non-SSE while the file has no /arch:SSE.
// Round 7 (lane 17, fast, in this file): the retry loop as `do { block = ...; if (!block) { retry or timeout
// arm } } while (!block);` 315 at 1061 bytes (aligned 109 -> 123); the movie open as an if/else with a call
// per arm 251 (aligned 120); the format's bits read as `function_1358c0(g_55ece8.format)` 245 at 1100 bytes
// (aligned 109 -> 96: the call stays out of line as retail's, where `function_1358c0(10)` folds to a table
// load; lead); that with the sound interface read once into a local 251 (aligned 107), with
// `dword large = flags & 0x100` 278 (aligned 99).
// Round 9 (lane 17, fast; aligned base 109): the mask tested at both uses with the movie open as an if/else
// with a call per arm 278 (1102 bytes, frame 0x44, aligned 136); that with the format-field size query 286
// (1112 bytes, aligned 119); a dword mask local for both uses with the per-arm open 283 (frame 0x44); a dword
// mask local for the open and the size ternary on `flags & 0x100` 269 (frame 0x3c, aligned 111; diagnostic, a
// local/direct mix), with the per-arm open 278. Retail's movss 1.0 stores and fld/fcompi timeout compare need
// /arch:SSE, which this file's flags lack (build flags are the user's decision).
// Round 256: Shared width/height/both short locals 255/254/257; promoted long locals 256/255/259;
// both short/long at entry 257/259. Original dimension reads and complete body restored; frame
// 0x3c and clock/output homes remain.
// Round 50 (lane 1, fast): format-field size query + per-arm movie open 255; `size` read back from
// permanent_memory_size after the three stores 242; that + format-field query 241; that + per-arm open
// 248; all three 253. Retail's constant 10 sits in EBP for the texture call and the format store, and
// its retry loop is top-tested with one allocation call (ours rotated, the call duplicated).
// Round 475: Plain surround-volume/stereo-volume/stereo-bin producer subsets
// 1/2/4/3/5/6/7: 254/243/262/245/264/243/245; all with adjacent material loops 297.
// Stereo volume loop 243 at 1098 bytes; both stereo loops 243 at 1099: one-point
// leads below threshold. Entire body restored; frame 0x3c versus 0x40 remains.
// Round 49 (lane 11, fast): the first loading query in a `bool loading` local 239 (its test becomes retail's
// `cmp al, bl`); the same local also holding the second query 238 (both tests retail's; 6 points, under the keep
// bar); skippable as `!query` 273; on the 238 form: size and movie flags tested on `flags & 0x100` directly 267
// (retail's and/or/shl size, but the mask lands in EDI where retail spills it to the 0x40 frame's extra dword);
// `dword large = flags & 0x100` 271 (1102 bytes); the retry counter at function scope 260; the format-field size
// query 245 (1100 bytes); the allocation result declared after the start time 256 (the last two are the listed
// scores of those forms alone, so the loading local's gain cancels in them). Lead: the loading local is retail's
// for both queries, so it may count once the frame's mask slot is found.
// Round 46 (lane 14, fast): retail's start clock sits below its elapsed clock (ours the other way round);
// elapsed renamed waited 244, start renamed clock_start 244, both 244 (homes unchanged); the retry counter
// renamed retries 244; block declared before the size test 256 (the listed 256 form), with waited 256.
// Retail's SSE code (movss 1.0f stores, fld/fcompi timeout) still needs /arch:SSE, which this file lacks.
// Round 325: Actual inlined status/clock temporary identities in both lexical orders, with
// coordinated consumer-clock identities, all eight 244 at 1098 bytes. All original
// helper and consumer identities restored; frame 0x3c/0x40 and early homes remain.
// Round 275: explicit word-unit allocation masks, long/dword mask and size carriers, ternary/per-arm
// open 269/278/269/278/269/278/269/278; retained byte-unit masks 272/280/272/280. Exact-only
// arithmetic producers restored; frame 0x3c/0x40, zero/clock/output homes and instruction policy remain.
// Round 277: standard elapsed bound/volume fills/material pair fills, subsets 1..7,
// 301/278/332/258/322/300/352; all with volume declarations first 352. All file
// controls survive; original body restored, frame and clock/output homes remain.
// Round 35 (lane 15, fast): retail stores the size to permanent_memory_size first (ours last, after the
// neg/sbb select). The stores reading back the size from permanent_memory_size at the test and the
// allocation 270 (1106 bytes); that with both selections on `flags & 0x100` and no `large` 267; the start
// time read before the three stores 240 (aligned 200 -> 216) / before the size 242; `dword large = flags &
// 0x100` with the size ternary on the mask 269. The SSE float code still needs /arch:SSE (flags lead only).
// Round 276: Explicit signed timestamp returns, no/zero initialization in low-first and high-first output
// orders 310/286/310/286; each with a one-use end tick at subtraction 310/286/310/286. No-init/zero-init
// frames 0x30/0x38 regress.
// Original executable source restored; Original timestamp helper and complete body restored; frame 0x3c versus 0x40, clock/output homes and instruction policy remain.
// Round 278: Separate bounded-pump and timed allocation phases, long/dword/short/byte ordinal: break-on-
// success 288/288/289/304; result-conditioned finite loop 312/312/311/328. All preserve the thirty-pump
// sequence but shrink the frame to 0x34 and grow code. Original retry phase, clocks, helpers, file policy
// and full body restored; frame 0x3c/0x40 and status/allocation/output homes remain.
// Round 290: existing retry producer on the entry-result/Boolean graph, direct-mode/format-field/movie
// observation masks 0..7, 291/291/279/279/313/313/285/285; all frames 0x3c. Exact-only elapsed
// precision, include, clocks, calls and original body restored; frame 0x40 and instruction-policy gaps remain.
// Round 444: Shared terminal cleanup for allocation/movie/texture/protected-texture failures,
// subsets 1/2/4/8/3/12/7/15: 244/244/244/244/244/244/241/239. Original early cleanup returns, complete body and file policy restored.
// Round 446: complete native 64-bit size/retry/mode storage, seven subsets
// 280/298/314/288/317/339/363; all with native skip storage 363. Original domains and complete body restored.
// Lane 15 round 42: only 0x23e340's declaration changed (long width and height, its retail reads, now matched): the
// call's `movsx` pushes are retail's, 244 -> 246 positional at 1102 bytes (retail 1098), aligned difference 109 -> 105.
// Round 292: Actual allocation byte count reused for movie mode, equality/inequality/greater/inclusive
// tests with conditional/per-arm open, 267/267/267/267/275/275/275/275. Original mode carrier,
// helper bodies, clocks, calls and whole body restored; frame 0x3c/0x40 and output homes remain.
// Round 76 (lane 12, fast; st = structural count with registers masked against this body's 95): dword mask local with
// `(large | 0x40) << 16` 269, st 96; allocation result after the start time 256, st 98; both 287, st 97; plus `!= false` on the two
// 0x2148b0 tests 287 (`test al, al` stays, retail `cmp al, bl`); the movie open with a call per arm 251, st 92, with the mask local
// 278, with both 298; plus a named direct-sound value 282 (1098 bytes, st 92). Still needs /arch:SSE for retail's
// `fld; fcompi` and movss stores (build flags are the user's decision), and the mask's dword slot for frame 0x40.
// Round 294: Status tail memset, length last/first, Boolean/mask 286/283/285/282;
// native field-zero chains 287/285/288/286. Other producer users regress (18-19/75-78/42-50);
// original helper and body restored; frame 0x3c/0x40 and status/clock/output homes remain.
// Round 44 (lane 15, fast): block initialized after the start time as retail's `xor esi, esi` 264 (aligned 107, masked
// 67, against 105 and 70); the retry loop as for(;;) with an exit test 246 (same code, it rotates as before); dword
// mask with `(mask | 0x40) << 16` and the open call per arm 283 (1108 bytes, masked 65); all three 301 (1114, masked
// 60); a timed-out flag in the retry condition, retail's head-tested loop with one call, 282 (1082, masked 68). The
// `fld; fcompi` timeout and movss stores still need /arch:SSE, so this body cannot match in this file (flags lead
// only).
// N306: Finite allocation-choice domains, canonical/flag-valued, mutable/readonly and conditional/
// per-arm movie open: 280/287/280/287/279/290/279/290. Original decision and complete body restored;
// frame 0x3c/0x40, status/clock/output homes and instruction policy remain.
// N318: Existing clock contract without unused scratch, actual uninitialized start/elapsed/retry
// storage at entry in all eight subsets, 299 each (1079 bytes, frame 0x30). Original clock
// producer, storage and complete body restored; frame/status/clock/output and instruction policy gaps remain.
// DH306: whole initial readiness/loading admission, false construction or true rejection
// refinement, bool/byte/short/long 252 each. NOT kept: result-tested flag needs exact equality.
// Original body restored; missing frame word and zero/clock/output homes remain.
// B398: Allocation-result zero after status query/readiness guard/loading guard/
// finished store/mode decision/size store/used clear/pointer clear:
// 251/252/256/256/264/264/264/264. Original zero lifetime and full body restored;
// frame 0x3c/0x40, status/clock/output homes and instruction policy remain.
// P302: Natural allocation-result for producer, original/byte output and entry/post-clock
// zero lifetime, with long/short bounded pump ordinal: 269/269/283/283/286/286/289/289. Original while producer,
// pointer, clock, ordinal and body restored; status/clock/output homes remain.
// P304: Surround/stereo volume arrays at their own consumer, delayed or consumer-scoped
// in eight lifetime pairs: 264/264/263/263/263/263/263/263; all 1115/1098 bytes. NOT kept: regressions and
// nonnative delayed initialization. Original arrays/body restored; frame and clock/output homes remain.
// P307: Native unsigned timestamp return with signed/native start, immediate signed/unsigned
// second-tick producers and original/selected nonnegative elapsed: eight body forms 246 each;
// return-only calibration 246. Original clock contract, scratch and complete body restored.
// DH335: Native surround-bin stores, paired surround-gain chains and complete
// stereo publications, subsets 1..7 and complete interleaved form, 246 each.
// Original arrays and whole body restored; frame/status/clock and SSE gaps remain.
// F366: Actual decoder flags own both consumers, conditional/complete/default/paired producers
// at the original phase then parameter-only entry: 263/263/275/275/293/293/302/295.
// Original mode, status, clocks, retry, arrays, outputs and whole body restored; frame 0x3c/0x40 remains.
// N359: Original elapsed-time timeout comparison result in bool/byte/char/signed-char/short/word/int/long:
// 246/246/246/246/246/246/246/246. NOT kept: no byte match; complete original body restored.
// Frame 0x3c/0x40, status/clock/output homes and instruction policy remain.
// DH365: Complete allocation admission at its original phase, bool/byte/char/signed-char/
// short/word/int/long: 246/246/246/246/246/246/246/246. NOT kept: nonexact one-use predicate forms; original
// body restored. Frame 0x3c/0x40, status/clock/output homes and SSE scheduling remain.
// N379: Immutable original start clock, with immutable mode/byte-count/decoder-input subsets
// 0..7: 246/246/246/246/246/246/246/246. NOT kept: no byte-match gain; original native contracts and body restored.
// Frame 0x3c/0x40, mode residency, status/clock/output homes and instruction policy remain.
// F401: Original-site decoder-open success/failure outcome in bool/byte/short/long:
// 246/246/246/246/246/246/246/246. NOT kept: no exact one-use outcome; original direct test and full body
// restored. Frame 0x3c/0x40, status/clock/output homes and instruction policy remain.
// F403: Actual initial/post-protection texture-admission results at their original
// tests, bool/byte/short/long: 246/246/246/246/246/246/246/246. NOT kept: nonexact one-use outcomes;
// original direct tests, producer calls and full body restored. Frame 0x3c/0x40,
// status/clock/output homes and floating instruction policy remain.
// M399: Original mode/byte-count/start-clock scalar zero defaults, subsets 1..7:
// 246/246/246/296/296/296/296; complete defaults with elapsed zero 296. NOT kept: ties or regressions.
// Original producers and entire body restored; frame 0x3c/0x40, native mode spill and clock/SSE gaps remain.
// DH378: Direct combined rejection and readiness/loading/both positive pipeline ownership 246/246/246/246;
// complete skip expression 277, direct mode-arm publication/both local outcomes/direct query-arm stores 272/272/272.
// NOT kept: native 1098-byte skip forms regress and keep frame 0x3c; original complete body restored.
// b5G (statement walk against retail, 2026-11-06, fast, base 8cda3c91d): every block compared with 0x156090..0x1564da
// (entry check and 0x100 override, finished/unknown03 stores, size (flags & 0x100 | 0x40) << 16, retry loop and its
// 30-attempt limit, tsc elapsed clamp, 0.1 s test, XPhysicalProtect 2 / 0x404, direct sound call order, movie open
// 0x8002000, surround bins {0,1,4,5} volumes {0x8000,0x8000,0x5472,0x5472} and stereo, 0x23e340 argument order, material
// memset 0x98 and the four 1.0f stores, bitmap fields and size, flags & 4 pair, final flag stores): no behaviour difference.
// Retail keeps the seconds unrounded: `fld dword [0.1f]; fcompi st(1)`, no fstp dword, and ours has no (real) cast either.
// Changes (246 -> 272, 1098 bytes = retail's size): the timeout test is `!(seconds < 0.1f)` (retail's jbe also leaves the
// loop on NaN; was `>= 0.1f`; same code), and the skip flag is `!function_2148b0(0)` (ternary and `== false` the same) instead of
// `bool skippable = true; if (call) skippable = false;` (Kirk undoes a value set before a test and overridden; that form scored
// 246 and is the closest to retail's `mov byte [esp+7], 1` before the call; plain form gives neg/sbb/inc). 0x1568d0 shows a score
// of 7 in fast checks that also list the callers, base included (image composition, not this body). Callers 0x12bf90
// 0x163890 0x223a21 0x2ab8c0 and callees stay MATCH.
// `dword large = flags & 0x100; size = (large | 0x40) << 16` 273 (1102) on the old skip, 290 (1087) on the plain one. The rest of the gap is
// flags: retail is SSE code (movss 1.0f stores, `fld dword; fcompi` timeout), this file has no /arch:SSE, so it cannot match here.
// M3 lane 1 r99. In this file (fast, base 272): the retry loop as `while (!block)` with the allocation as its first statement 299
// (1067 bytes); that with the direct sound object read once into a local 306; that with block cleared after the start time 326.
// In a file of its own with /arch:SSE (the allowed move; fast with this file's ten matched functions, all MATCH throughout; the
// body unchanged there reads 272, aligned 170): retail's listing read slot by slot gives these forms, each checked in the listing.
// (1) `bool skippable = true; if (loading) skippable = false;` is retail's `mov byte [esp+7], 1` ahead of the call and the
// `xor al, al` / reload after it; one `bool loading` for both 0x2148b0 results gives both `cmp al, bl`. (2) The size stored by
// `(flags & 0x100) ? 0x1400000 : 0x400000` and read back from permanent_memory_size after the three stores gives the and/or/shl
// in EAX, the mask spill and the size in EBP, block in ESI, start in EDI. (3) The movie open as one call per arm of `flags &
// 0x100`. (4) `(real)timing_ticks_to_seconds(elapsed) < 0.1f` gives `fld dword; fcompi`. (5) `block = NULL;` after the start
// time and `while (!block) { block = ...; if (block) break; if (attempts < 30) { ...; continue; } ... }` gives retail's
// unrotated loop with one allocation call, two `jmp`s back and D3DDevice_IsBusy still inline (the allocation in the while
// condition, or `for (;;)`, duplicates the call; the tests nested as if/else leave IsBusy a call, 335 at 1050 bytes). (6) The
// direct sound object read once into a local (retail's ESI across 0x155e50). (7) The last texture test written positively with
// the rest of the function inside it puts the one shared 0x1565e0 exit last. (8) `function_1358c0(g_55ece8.format)`. With all
// of these and `__int64 start = 0;` at the top: 150 at 1098 bytes, retail's length (aligned 80, most of it frame offsets). Left
// there: frame 0x44 against 0x40 (ours gives the first clock temporary its own eight bytes at +4, retail has it at +0x10 with
// start's high half sharing its high dword and the surround volumes over it); retail's two zero stores to one dead slot at
// entry (`mov [esp+0x3c], ebx` twice, ahead of the memory-status clear: a 64-bit `start = 0` or clock value zeroed at the top
// gives two stores but to two slots, 32-bit, float and elapsed-time initialisers vanish; texture size/data initialisers take
// real homes, frame 0x4c); the constant 10 held in EBP for the texture call, the format store and 0x1358c0, and 3 through EDX
// for copy_flags (retail reads like an inlined helper's parameters); the texture pointer loaded early at the tail; the order of
// the surround volume stores. Also measured there: no top initialiser 302 (1085 bytes); the clock values zeroed at their reads
// with a plain rdtsc helper 311 (frame 0x3c, the zero stores vanish); the retry as a `static inline` helper taking the stored
// size 465 (909 bytes: it stays a call). The move is kept only with a match, so the file is as it was and the body below is
// unchanged; the lead version is build/r99/body156_h3.cpp with build/r99/mk156.py.
// P482: Actual selected 2/4 channel count reused by both audio calls, char/signed-char/byte/
// short/word/int/long/dword: 284/284/284/290/290/281/281/281. NOT kept: every form
// regresses and lengthens; original arrays, layout test, helpers and complete body restored.
// Frame 0x3c/0x40, native zero/clock/output homes and instruction policy remain.
// T105: Finite pump budget, long/dword/short/byte with positive/nonzero
// guards: 272/272/272/284/272/272/272/284. NOT kept: native ordinal/frame
// equality absent; original retry, clock producers and complete body restored.
// M3 lane 13 r99 (fast, in a file of its own with /arch:SSE from M3 lane 1 r99's 150 lead, this file's other functions
// MATCH throughout): the texture format as a named local used for the texture, the bitmap format and 0x1358c0 150
// (same code: retail's EBP-held 10 and EDX-held 3 are not a propagated local); the existing function_155e50() called at
// entry in place of the inline memory-status helper 356 (LTCG keeps it a call, frame 0x34); the surround bins declared
// before the volumes 150 (same code); the elapsed clock declared at the top with the start 150 (same code); the copy
// flags stored before the movie size 152. Diagnostic: the same file built /O1 464 (an EBP frame), so /O2 stays. Retail's
// two dead zero stores at entry fall on the memory-status block's +0x18 dword. Not moved (kept only with a match).
// P574: Actual audio-layout admission, positive/complementary bool/byte/short/long:
// 272/272/272/272/272/272/272/272. NOT kept: no exact native frame/status/clock/audio-home
// recovery; original layout test, arrays, helpers and complete body restored.
// N408: Shared initialized timestamp reader at start/elapsed/both 278/272/278. Raw start/elapsed/both
// 283/324/326. Initialized reads with elapsed reduced in place 278. Explicit clock zeros and raw assignments 324.
// NOT kept: frame stays 0x3c or shrinks to 0x30 against 0x40. The status/clock slot overlap remains.
// P608: Library copies into surround bins/volumes, stereo bins/volumes, then surround pair,
// stereo pair, both bins and all: 301/302/296/292/315/300/307/334.
// NOT kept: longer bodies and no retail memory-status/clock/audio frame recovery.
// M465: 64 KiB count long 278; 64 KiB count dword 277; page count long 280; page count dword 280; MiB
// count long 279; MiB count dword 280; selected bytes long 290; selected bytes dword 292.
// NOT kept: all reservation-size carriers shrink the frame to 0x38 against retail 0x40.
// The dword mode, status and clock homes still differ.
// M3 lane 8 r230 (h2m fast, own /arch:SSE file from M3 lane 1 r99's 150 lead, this file's other functions MATCH; 0x163890
// reads 174 in this image with or without the move): the elapsed clock zeroed at the top in place of the start 302 (1085
// bytes; the elapsed initialiser vanishes), both zeroed 150 (same code as start alone); the start as an unsigned 64-bit
// value 302 (1085); the start zeroed by its own statement after its declaration, ahead of the memory-status helper 150
// (same code); the copy flags and texture format as named locals (3 and 10) used for the stores, the texture call and
// the bitmap 150 (same code: they propagate, retail holds 10 in EBP and 3 in EDX). Not moved.
// M3 lane GA r1 (fast; 0x1564e0/0x156960/0x156b30/0x155e50/0x1568d0 all MATCH; control 272 at 1098 B). New lead: calling
// the existing include/unknown_080e10.h `function_80e14(g_4e9188.permanent_memory_size, 0, 0, (long)function_1566c0, 30, 0.1f)`
// in place of the hand-written retry loop and bink_read_tsc matches every instruction of the retry loop (including start's
// shared high-half slot, pumps at +0x14, unrotated loop, inline D3DDevice_IsBusy); with retail's skippable/large/direct_sound/
// positive-tail/`function_1358c0(g_55ece8.format)` shapes and `g_55ece8.texture` stored between `unknown28` and `unknown54`:
// in this file (/O2 /Ob1 /Gr) 269 (1085 B, frame 0x3c, aligned 168); in existing /arch:SSE src/unknown_1564e0.cpp 294 (1087 B,
// exact 0x40 frame with every stack slot and the whole tail 0x15644c..0x1564d7 matching retail, aligned **20** out of 291
// instructions against earlier leads' 80; saved in build/ga1/156090_t8_elem_tex.log). On that /arch:SSE lead: function_80e14
// alone in this file 305 (1077 B); without texture reorder in 1564e0 296 (aligned 24); volumes before bins + texture early 296
// (aligned 26); inline texture+bitmap helper 677 (704 B, stays a call); __forceinline bitmap helper taking 10 297 (aligned 57,
// folds 0x1358c0); `texture_size`/`texture_data` zeroed at top 145 (1098 B, frame 0x48, aligned 81); `texture` local tested
// twice 300 (1081 B, aligned 24); __forceinline out-param `(10, 3)` helper 294 (aligned 20, propagates); __forceinline struct
// returning `{10, 3}` 285 (1098 B, aligned 23: reproduces `mov edx, 3; mov [copy_flags], edx`); diagnostic without /Ob1 294
// (same code); phi `(10, 3)` across surround arms 278 (1100 B, aligned 55); `MEMORYSTATUS status = { sizeof(status) }` 275
// (1100 B, aligned 59); non-null movie ternary `(10, 3)` 292 (1106 B, aligned 73). Left on the 20-aligned-diff lead (11 B
// short): the two entry `mov [esp+0x3c], ebx` stores (+8 B) + loop pad `lea ecx, [ecx]` (+3 B), `mov edx, 3` / `mov ebp, 0xa`,
// and one surround-volume store scheduling swap. Not kept (269 is under the keep bar; move kept only with a match).
// M3 lane GA r7 (fast; 0x1564e0/0x156960/0x156b30/0x155e50/0x1568d0 all MATCH; control 272 at 1098 B; 26 trials). On ga1's
// /arch:SSE lead (unknown_1564e0.cpp, `function_80e14`, `(flags & 0x100) ? 0x1400000 : 0x400000`, `if (flags & 0x100)`):
// interleaving the surround bin/volume stores (`bins[0]=0; volumes[0]=0x8000; ...`) fixes the last surround schedule swap ->
// 294 (1087/1098 B, exact 0x40 frame, aligned 15, masked 24; lines 19..199 exact except the 3-byte loop align pad). Returning
// `struct { long format; dword copy_flags; }` (`long`, not `short`) from an inline helper placed after the width/height stores
// (`b3_t01`) reproduces both `mov edx, 3; mov [copy_flags], edx` and live-register `0xa` across the texture/bitmap tail ->
// 294 (1087 B, **aligned 14, masked 11** out of 291 insns; saved in build/ga7/156090_b3_t01_fmt_after_wh.log: all 275 body
// insns match retail's schedule and stack homes except `esi`/`di` vs `ebp`/`si` for `0xa`/`height` and the 3-byte loop pad).
// Also tried on the SSE lead: struct pair before/between width/height 294 (al 23/16, m 13), constructor/union pair 293 (al 15,
// m 21), out-param pair 294 (al 15, m 24), pair or dead memset4s at entry 294 (DSE'd), `texture_size`/`texture_data` zeroed
// locally 285 (1098 B, al 25, m 26), `large` local (`neg/sbb`) 294 (al 41) + interleaved/volumes-first/ptr/material/g_55ece8
// variants 282..309, in-place `unknown_01e930.cpp` with `function_80e14` + interleaved surround 293 (1088 B, al 24, m 33).
// Remaining 11 B on the 14-aligned SSE lead: the two entry `mov [esp+0x3c], ebx` stores (+8 B, overlapping `status+0x18` inside
// `memset`, unique to 0x156090 in the retail XBE) + loop pad (+3 B) and `0xa` in `ebp`. Restored (move requires a match).
// Lexical homes for texture byte count, pixel output, allocation result, requested size,
// mode, movie receiver, texture-output pair and reservation pair all 272. NOT kept:
// the 0x3c frame and early ESI save stay in place, with no change to the status or clock homes.
// Shared startup dword mask at entry, after status, after initialization
// check or after the loading guard 282/283/283/278. Packed byte at those
// sites 287/287/290/289.
// NOT kept: the masks retain the 0x3c frame and the packed byte shrinks it
// to 0x38 against retail's 0x40.
// The 0x3c frame, early ESI save and format call remain different.
// Late shared width/height/both and publication reads 271/272/272/272. With
// the bitmap format passed to the bit-depth call 273/274/273/274. NOT kept:
// the one-point gain is below the threshold and the native call lengthens the body.
// Initialized shared clock at start, timeout or both 278/272/278; raw start or
// raw timeout with the other clock initialized 283/324; local start assignment 278;
// both initialized with a clamped local or direct clamp input 278/279.
// NOT kept: the timeout-only form ties and the starting clock forms keep the
// 0x3c frame or shrink it to 0x30. The two early status-slot zeros remain absent.
// M3 lane 1 r170 (h2m fast over this file's markers and 0x12bf90, in place; control 272, aligned 162): the not-loading
// byte as `bool skippable = true; if (function_2148b0(0)) skippable = false;` stored after 246 (1102 B, aligned 157:
// retail's `mov byte [esp+7], 1` and the reload after the call; a flag set by a test, kept only with a match, and the
// direct form `function_2148b0(0) ? false : true` reads 272, the same code as main); that with `dword large` and
// `(large | 0x40) << 16` 273; the existing function_80e14 for the retry loop (with its header) 305 (1077 B,
// re-measured); `void *block = NULL;` declared after the start time 281.
// M3 lane 16 r200 (fast screen, the body moved into the /arch:SSE Bink file as the exception allows, with this file's
// functions and 0x1564e0/0x156b30/0x156960 MATCH every run; the unchanged body there reads 272). Round GA1/GA7's lead
// rebuilt without its invented two-field return (one loading bool for both queries, the skippable flag, the size
// ternary on the mask read back from the global, the existing function_80e14 retry, the sound object read once, the
// movie open per arm, interleaved bins and volumes, `function_1358c0(g_55ece8.format)`, the texture stored before
// unknown54, the positive last texture test): 294 at 1087 B, aligned 19 (the two entry zero stores, the loop pad, the
// 10 held in EBP and the 3 through EDX). Entry forms on it, none of which gives two zero stores to one status slot:
// `void *block = NULL;` at the top 294 (the store vanishes); the texture size and data zeroed at the top 138 (1098 B,
// frame 0x48: two stores to two new slots, aligned 65); the block and the texture size zeroed at the top 286 (frame
// 0x44); the texture size alone 286, the texture data alone 286 (frame 0x44 each); on the lead, the size in a named
// local passed to the retry helper 293 (aligned 41), the skippable flag in main's direct form 302 (1082 B, aligned 73).
// Not moved (kept only with a match).
// M3 lane 7 r244 (fast screen with the body in the /arch:SSE Bink file, as the exception allows; that file's functions
// and 0x155e50/0x1568d0/0x1565e0/0x1566c0/0x156620 MATCH every run; round 200's lead rebuilt reads 294 at 1087 B, aligned
// 18). Reading of the two entry zero stores: both go to the dword 0x18 into the memory-status record's block and sit just
// ahead of the clear's own store to that dword, so they are two dead stores to something that shares that block.
// Layout probes (diagnostic only, removed at once): two zeroed 4-byte locals in sibling blocks share one cell in the low
// scalar area (frame +8) and are scheduled after the clear (99 at 1098 B, aligned 18); one such local zeroed twice the
// same (frame +4, 99); two 8-byte arrays in sibling blocks with element 0 zeroed share the base of the record's block and
// are scheduled first (100, aligned 19). So retail's pair reads as the member 0x18 into an aggregate of 0x1c bytes or
// more declared in two sibling inline bodies ahead of the memory-status helper, not as a scalar local.
// Forms on the lead: the texture format and copy flags zeroed at the top and filled through an inline out-parameter
// helper before the width and height stores 294 (aligned 18, same code: the stores vanish), declared bare 294, filled
// right after the memory-status helper 294; the texture size and data zeroed at the top with the creation through an
// inline wrapper that has its own two outputs and copies them out 294 (aligned 22), that wrapper without the top
// initialisers 294 (aligned 22), a wrapper that forwards the two pointers with the top initialisers 138 (1098 B, frame
// 0x48, aligned 66: round 200's form again). Not moved (kept only with a match).
// M3 lane 14 r174 (fast screen with this file's markers and 0x12bf90, all MATCH; control 272), in this file: `large`
// as the masked dword (retail keeps flags & 0x100 in a stack dword and tests it at the movie open) 282 (1102 B); the
// movie opened per arm (retail's two argument setups joining one call) 277 (1106 B); both 283 (1108 B); the volumes
// declared ahead of the bins in both arms 272 (same code); the texture size and data declared bare at the top 272.
// Common front bins with separate gains, or common front gains with separate bins, gave 283/287. Branch bin calls
// with one gain call and optional rear channels, complete bins, complete gains or both complete arrays gave
// 295/301/305/308. Filling the stereo pairs by side with branch bin calls or one bin call gave 309/322.
// Sharing one buffer produced a 0x44 frame and sharing both produced 0x5c. Retail reserves 0x40.
// M3 lane GA r47 (fast, 19 trials; 13 peers including 0x23e340 MATCH; control 272 at 1098 B). In this file (5 trials):
// positive last texture test + texture stored before unknown54 279 (1111 B); + direct_sound local 277 (1101 B);
// interleaved surround stores 272 (1098 B); single loading bool + size read-back 280 (1106 B); function_80e14 + {10, 3}
// pair + function_1358c0(g_55ece8.format) 292 (1088 B, al 23, mk 16). In /arch:SSE src/unknown_1564e0.cpp (14 trials):
// exact 1087 B lead with function_80e14, interleaved surround, and { long format; dword copy_flags; } after width/height
// gives 294 (1087 B, frame 0x40, al 14, mk 7 out of 291 insns; function_1358c0(g_55ece8.format) same 294, al 14, mk 7);
// declaring that pair at the top fixes 0xa in ebp and height in si so 0x15636f..0x1564d7 is byte-exact, 287 (1103 B,
// frame 0x48, al 10); single-caller function_23e340 with 2 unread params (0, 0 or aggregate) propagates to 0 and keeps
// 294 (al 14, mk 7 / al 15, mk 24; 0x23e340 MATCH); bink_create_texture helper 267 (1102 B), bink_init_bitmap 294
// (1112 B, mk 28), non-volatile 32-byte ctor entry structs 279 (DSE'd), MEMORYSTATUS status = { 0 } 276, width/height
// locals 275 / 295 (1086 B, al 14, mk 8), { short format; short pad; dword copy_flags; } inline 273 (1098 B, al 14,
// mk 9). Remaining on the 1087 B SSE lead: the two entry mov [esp+0x3c], ebx stores (+8 B, dead before memset overwrites
// status+0x18), the 3-byte loop align pad, and keeping 0xa in ebp at frame 0x40. Body and file unchanged.
// M3 lane 14 r180 (fast screen with this file's markers and 0x12bf90; control 272, 0x155ed0 7 and 0x1565a0 12 in the
// reduced image only), in this file: `function_1358c0(g_55ece8.format)` 274 (1101 B); the size stored straight into
// permanent_memory_size and read back from it at the test and the allocation, no size local, 286 (1106 B); one
// `loading` bool for both loading queries 274; both selections on `flags & 0x100` with no `large` local 290 (1087 B);
// the unknown03 store as one conditional expression 272 (same code). Retail's frame also puts the texture size in the
// name argument's home and the texture data over the stored 0x100 mask. Body unchanged.
// Checking and protecting the published block scored 272, or 305 when publishing the shared retry
// result directly. Publishing inside the admitted branch scored 294 with either an address or a
// pointer. Handling refusal and timeout at their failure sites scored 281 with a 0x34 frame.
// Sharing both texture failures after protection scored 272 with either block source, or 305 with
// the shared retry. A texture-ready flag refreshed after protection scored 281, or 299 with the
// shared retry. The other frames stay at 0x3c against 0x40.
// Filling gains after the channel-map call scored 283. Testing the selected reserve at admission,
// choosing it on the pending-load path, or comparing it with the required capacity scored 297/290/298.
// Carrying the reserve through the shared timed allocator scored 317. Separate writable map and gain
// arrays for both layouts scored 280 with shared or per-layout map calls (0x6c frame). Sharing just
// gains or just bins scored 309/308 (0x64 frame). Retail reserves 0x40 and retains the mode for open.
// M3 lane GC r4 (22 untried fast trials across 2 batches with 12 peers MATCH; in-place control 282 at 1088/1098 B;
// body and file unchanged): in this file (10 trials), `function_80e14` dropping entry `block = NULL` 313 (1068 B),
// with clean retail shapes (no flag-in-test `skippable`) 301 (1085 B, al=61); late `block = NULL` on baseline 291,
// with `direct_sound` local and positive texture tail 299, with `MEMORYSTATUS status = {}` 292 (frame 0x4c), with
// `short format = 10` / `dword copy_flags = 3` 284 (1101 B); explicit `((flags & 0x100) | 0x40) << 16` 289; shared
// `s_bink_sound_settings *sound` 296; `void *m` movie local 279 (1098 B, -3 under bar, al=194); `byte *mat` local 282.
// Screened in `/arch:SSE` `src/unknown_1564e0.cpp` (12 trials, restored): `dword large = flags & 0x100` 278 (1098 B,
// frame 0x40, al=43), same with top `format`/`copy_flags` 278, diagnostic pre-`memset` zero store to one status field
// twice 278 (both stores cleanly DSE'd), a zero-fill call + swapped texture outs 278, tight `movie` scope 278, `w`/`h`/
// `format` bitmap locals 279, clean non-flag `skippable` 300 (frame 0x3c), no `large` local 293 (1087 B); on the
// `g_4e9188.permanent_memory_size` read-back SSE lead (294 at 1087 B, frame 0x40, al=19): pre-surround `short format`
// 294, pre-surround texture outs 294, inline `bink_fill_mem_status(&status)` helper 300 (frame 0x50).
// M3 lane 2 r198 (fast screen with the body in the /arch:SSE Bink file as the exception allows; round 200's lead rebuilt
// reads 294 at 1087 B, that file's other eight functions MATCH; in place 282 at 1088 B). Reading: retail clears EBX (the
// body's zero register) inside the memory-status clear and stores it twice to the record's 0x18 dword ahead of the
// clear's own store there; the lead clears EBX only after the status call. Forms in the memory-status helper there: the
// record zeroed by its initialiser `= { 0 }` with the length stored after 302 (1083 B: the first dword's zero store
// goes), the record initialised `= { sizeof(status) }` 302 (1083 B), the platform's zero-fill macro 294 (same code).
// Diagnostics, removed at once: an address-taken dword zeroed twice through an inline setter at the top, in one block or
// in two sibling blocks, 294 (both stores removed: an inlined address does not keep them); a second record whose 0x18
// member is stored twice before its own status call 195 (1100 B, one store kept, a behaviour change). Not moved.
// M3 lane GC r17 (22 untried fast trials + 2 diagnostics with all 13 peers MATCH; in-place control 282 at 1088/1098 B;
// body and file unchanged): in this file (5 trials), s_bink_bitmap *bm pointer 307 (1063 B), s_bink_globals *bink
// pointer 282, XPhysicalProtect with size local 291 (1082 B), 3-way if/else-if/else for unknown03 282, short width/
// height locals 282. Screened in /arch:SSE src/unknown_1564e0.cpp (17 trials + 2 diagnostics, restored): exact 1087 B
// lead with single loading bool, function_80e14, interleaved surround, and { long format; dword copy_flags; } pair
// after width/height reaches 294 (1087 B, frame 0x40, al=13, mk=5; two-bool loading 294, al=14, mk=6); moving pair
// after XPhysicalProtect 236 (1098 B, al=28, mk=18), before surround 266 (1088 B, al=43, mk=11), bare before surround
// 294 (al=13, mk=5), copy_flags before height 294 (al=23, mk=8); packed u64 helper 294 (al=15, mk=14), inline long
// helper setting copy_flags 294 (al=15, mk=14); function_1358c0(fmt.format) 294 (al=13, mk=5); tail h local 294
// (al=13, mk=5), tail w/h locals 295 (1086 B); bm pointer puts 0xa in ebp 318 (1062 B, al=26); by-value MEMORYSTATUS
// 329 (frame 0x50), double dwLength 294, non-forceinline post-memset zeros 355 (frame 0x30, stayed call), forceinline
// pre-memset zeros 294 (DSE'd), forceinline post-memset zeros 273 (1098 B, keeps 1 store after memset). Diagnostics
// (removed at once): two sibling non-volatile 32-byte structs with empty __asm {} 294 (DSE'd); two sibling 32-byte
// volatile +0x18 probes on the mk=5 base hit 7 at +0x2da (1098/1098 B, frame 0x40, al=7, mk=0: automatic 3-byte loop
// pad and first 730 bytes exact, leaving only esi/di vs ebp/si for 0xa/height).
// M3 lane GB r86 (19 compiled fast trials + plain confirmation with 28 matched peers/callers/flippers MATCH; control
// 282 at 1088/1098 B; kept 282 -> 274 at 1101/1098 B): in this file (12 trials), passing `g_55ece8.format` to
// `function_1358c0` stops constant-folding `0x1358c0(10)` into `shl eax, 5`, restores retail's `call 0x1358c0`, `dx`/`si`
// width/height registers and `imul`/`cdq`/`sar 3` sequence, and drops 282 -> 274 (-8, plain-confirmed, kept); on that
// base, `g_55ece8.height`/`width` in size 274, `(real)` cast 274, `texture` before `unknown4c` 274, interleaved surround
// 274, `direct_sound` local + `(real)` + per-arm movie open 274 (1098 B), positive tail 276, `texture` before
// `unknown54` 276, `direct_sound` local 279, per-arm movie open 282 (+ `texture` before `unknown54` 284), `dword large`
// 289. In /arch:SSE src/unknown_1564e0.cpp (7 trials, restored; move kept only on a match): rebuilt `{ long format;
// dword copy_flags; }` lead 296 (1085 B, fr 0x40, mk=12), pair after `direct_sound` 241 (1087 B, fr 0x40, mk=30),
// `width`/`height` or `height` local before `memset` 296/296, `g_55ece8` width/height in size 296, forceinline bitmap
// fill helper 282 (1099 B), 1-trip loop for format/copy_flags 309 (1072 B). Remaining: SSE build flags, the two entry
// zero stores to status+0x18, and holding 0xa in ebp at frame 0x40.
// M3 lane GC r34 (31 untried fast trials across 2 batches with 17 matched peers all MATCH each run; control 274 at
// 1101/1098 B, +0x2; body and src/unknown_1564e0.cpp unchanged): in place on the 274 base (12 trials), single `goto
// fail` cleanup 270 (1101 B, -4 under bar and keeps early returns), `short width`/`height` tail locals 273 (1100 B),
// dropping `large` bool 274 (1098 B, fr 0x38), positive-nested cleanup 276 (1109 B, al 96, mk 80; + `width`/`height`
// locals 275, + `direct_sound` + no-`large` 276 at 1098 B, + interleaved surround 276 at al 94, mk 78), `unknown03 =
// !(flags & 0x200) && !function_2148b0(0)` 280, non-volatile `function_80e13()` 282, late `void *block = NULL` 284
// (+ `goto fail` 284), `function_80e14` 291 (1081 B, al 81, mk 77). Screened in /arch:SSE src/unknown_1564e0.cpp
// (19 trials, restored): reused `loading` bool + `{ long format; dword copy_flags; }` lead 294 (1087 B, fr 0x40,
// al 13, mk 6; two-bool 294, al 14, mk 7), swapped `{ dword copy_flags; long format; }` 294 (al 14, mk 7), `g_55ece8`
// height/width in size 294 (al 14, mk 7), tail `height` / `width`+`height` locals 294/295, `height` first / `format`
// after `flags` / `size` before `format` 294/294/293, `{ short format; short pad; dword copy_flags; }` 273 (1098 B,
// al 17, mk 11), `const` config table 297 (1109 B), no-pair `function_1358c0(g_55ece8.format)` 294 (1087 B, al 18,
// mk 18: `height` takes `si` naturally without the pair), pair before `if (flags & 0x100)` / at `if (block)` / inside
// `if (movie)` 238/235/266 (1098/1098/1088 B, mk 27/27/18, `0xa` stays `esi`), without `direct_sound` local 275
// (1098 B, mk 26), clean `unknown03` `&&`/ternary 310/304 (fr 0x3c), non-volatile `union` pre-`memset` zeroing 294
// (al 13, mk 6, DSE'd). Remaining: SSE flags, non-volatile origin of the two entry status+0x18 stores, and `0xa` in ebp.
// M3 lane 3 r367 (fast screens; control 274 at 1101 B). The SSE-file lead above rebuilt (screened in a file of its own,
// the move kept only with a match) reads 294 at 1087 B; left are the two entry zero stores and the 10 in ESI with the
// reloaded height in DI (retail EBP and SI). Allocator reading (own words): the 10 is one value used in the texture-call
// block and in the tail, ranked 71, the reloaded height only in the tail, 36, so the 10 takes ESI first;
// a forced-ranking search moving only the 10 to EBP takes the lead's distance 44 -> 37, so retail ranks the height first. Forms on that
// lead: a literal 10 at the texture call 294 (same code); a second format-pair call for the bitmap format 283 (1099 B:
// the 10 splits into two scratch registers and the height takes SI); the copy flags as a literal 3 287 (1098 B); width
// and height read once into short locals for the globals and the texture call 294 (same code); the status record
// value-initialised by its type's empty initialiser 355 (1034 B: the memory-status helper is then called). Body unchanged.
// M3 lane 6 r303 (fast screen with 0x155e50, 0x1565e0 and 0x1568d0, all MATCH each run; control 274 at 1101 B). In
// this file: the size as 0x400000 raised to 0x1400000 under `if (large)` 273 (1098 B); no `large` local, the size raised
// under `if (flags & 0x100)` and the movie flags selected on `flags & 0x100` 271 (1098 B: retail's 0x40 frame and the
// mask's stack dword, but the size stays a branch where retail has or/shl); the retry counter at function scope 287;
// the attempts arm as if/else without `continue` 274; the size raised under `if (flags & 0x100)` with `large` kept for
// the movie 285. On the 271 form: the movie opened per arm 275 (1103 B); one `loading` bool for both queries 270; the
// size read back from permanent_memory_size at the allocation 282; the size assigned in both arms of an if/else 288
// (1106 B); the sound object read once into a local 280 (1088 B). On the 270 form: the skippable flag cleared by the
// second query 281 (1109 B); the texture stored before unknown54 271; the positive last texture test 269 (1106 B);
// interleaved surround stores 270; the movie opened per arm 276. On that 269 form (a lead, 5 points, under the keep
// bar): the texture before unknown54 271, interleaved surround 269, the sound object local 271, the size as a ternary
// on the mask 275 (1099 B), `void *block = NULL;` after the start time 287. The 269 form moved into a file of its own
// with /arch:SSE (the allowed move, screened only) 267 (1105 B): the entry still pushes ESI first and lacks the two
// zero stores to the memory-status record's 0x18 dword. Body unchanged.
// M3 lane GB r107 (51 untried fast source trials + 4 DSE diagnostics + 2 flag screens; 13 peers MATCH every run except
// /Ob2 screen; control 274 at 1101/1098 B; body and flags unchanged): in place on 274 (13 trials), positive-nested
// block/movie/texture cleanup + if-raised size + single loading bool + direct_sound local + texture before unknown54 +
// interleaved surround 271 (1098 B, fr 0x40, +0x1a, al 142, mk 79; -3 under bar, + (real) cast 271, + per-arm open 277,
// + late block 277, + read-back size 289, + unrotated while 282, + no direct_sound local 271/277), same with goto fail
// 272 (1098 B, fr 0x40), ternary size + positive tail 280 (+ late block 289), clean function_80e14 + all retail shapes
// 300 (1083 B, fr 0x3c, mk 42), base size + all-positive nesting 287. Screened on the /arch:SSE 1087 B fr 0x40 lead
// (al 14, mk 8; restored): non-volatile entry +0x18 forms all DSE'd at 294 (sret 32-byte returns, 32-byte ctor+dtor,
// direct/pointer/loop/bitfield-union/derived-ctor pre-memset status stores, brace-init + memset, nested status wrapper,
// and diagnostics: inline/cross-TU empty calls, late-false address/flags branches 294/297); all-positive nesting 294,
// 4-site goto fail 302, inline alloc/sound/protect/end-flag/movie-param/member-pair helpers 294, typed material 294,
// bitmap ref 294, height-first / width*height*bpp 294, bh/bw locals after memset 295, height-before-width store 294,
// inline/forceinline bitmap-size and mat+bitmap helpers 319/468/282, forceinline audio helper 307, tex helper 290,
// split format/copy-flags structs 280, { long format; word copy_flags; word pad; } 283, { short format; short pad;
// dword copy_flags; } 273 (1098 B), bitfield pair / 1-field bitfield locals / store-cf-return-fmt 294 (height takes si
// once 0xa folds), pair at top/after-mem/after-alloc 287/289/235; same-TU /O2 /Ob1 /arch:SSE /Gr ties 294 (13 peers
// MATCH), while dropping /Ob1 breaks 0x156560 and 0x1566c0. Remaining: /arch:SSE, non-volatile origin of the two entry
// status+0x18 stores, and ranking height above 0xa at frame 0x40.
// M3 lane 3 r369 (fast screens; control 274 at 1101 B; the SSE-file lead rebuilt in a file of its own, screened only,
// 294 at 1087 B). Reading of retail's two entry stores: they are EBX stores to one dword that the status record's clear
// then overwrites, the shape two separate short-lived stack values give when they share a cell with the record. Forms
// on the lead with the retry helper written out by hand (that alone 314 at 1064 B: the device-busy test is then a
// call): the start time zeroed at the function's top and assigned from the zeroing reader 314 (the top stores vanish);
// the elapsed time zeroed at the top 314; a named second reading zeroed at the top 314 (the same code each); the
// start zeroed at the top and assigned straight from the raw counter reader 280 (1064 B: its two zero stores stay and
// move to the entry, at its own home); the start and a second reading both zeroed at the top and both assigned from
// the raw reader 338 (1046 B, frame 0x38: the two low halves share one dword and the two high halves the next, at the
// base of the status record, each as ebx, ebx, then the clear's eax; that is retail's pattern, but at +0 and +4 where
// retail has a single dword at +0x18, so retail's two values read as 4-byte members 0x18 into something the size of
// the record, not as 64-bit clock values). Body unchanged.
// M3 lane GD r52 (101 compiled fast trials + 4 diagnostics/repros; plain-confirmed over 30 VAs with all 15 file peers,
// 3 SSE Bink peers, 4 callers, 2 callees and flippers intact; control 274 at 1101/1098 B, fr 0x3c, al 162, mk 116;
// held 274 -> 223 at exact 1098/1098 B, exact fr 0x40, +0x1a, al 78, mk 58): dropping invented `bool large` for direct
// `(flags & 0x100) ? 0x1400000 : 0x400000` (alone 274, al 106, mk 95), reading `void *direct_sound` once across
// `function_155e50` (alone 279, al 144, mk 104), opening the movie per arm of `if (flags & 0x100)` (alone 282, al 144,
// mk 96), and writing the final `if (g_4e9188.texture)` positively with `else { function_1565e0(); }` (alone 276, al 96,
// mk 80) each lower aligned and masked diffs alone and together align lines 124..204 lockstep with retail (-51; leave-
// one-out ablations 261/278/276/280; full positive nesting ties 223; `== false`/if-else `unknown03` tie 223; `(real)`
// cast ties 223; late `block` 231; interleaved surround + `texture` before `unknown54` 221, -2 order not kept; match-
// only `loading` bool + `permanent_memory_size` read-back 223/225, not kept). Also tried in place: `function_80e13` 270,
// `function_80e14` 294, do-while retry 318, `short` width/height 268. Screened in `/arch:SSE` `src/unknown_1564e0.cpp`
// on the 1087 B fr 0x40 `{ long format; dword copy_flags; }` lead (repro 294, al 13, mk 7; 49 trials + 3 cross-TU LTCG
// diagnostics, all restored): pre-`memset` non-volatile `+0x18` probes (`memset4`, `memcpy`, ternary pointers, placement
// `new`, C++ ref, float union, tail `memset`, missing-return sibling, partial status copy, LTCG-inlined cross-TU false
// branch) all DSE'd at 294; non-folding `0x1358c0(10)` diagnostic stays 294 (10 never promotes to `ebp` without pair),
// while raising `height` priority across a call drops `0xa` to `ebp` at fr 0x40 (298); pair before `XPhysicalProtect`/
// `direct_sound` 235/236 (1098 B), short+pad pair 285, phi pair 284/293, `bink_init_bitmap`/`material` helpers 282/294,
// `thiscall`/`i64` union/const-ref/enum/dword-const pair 282..294, `switch` format/copy_flags 294, clean non-flag skip
// 304 (fr 0x3c). Remaining: `/arch:SSE` float/timeout code, the two entry `status+0x18` zero stores, unrotated retry
// loop (`function_80e14`), and ranking reloaded `height` above `0xa` at fr 0x40.
// HELD by machine 3: retail reads direct_sound once into esi and lays out the texture arm first, so those two
// forms are real, but alone they do not lower the score (leave-one-out above); the two open calls copy one retail
// call site and dropping `large` is match-only, so the 223 form is held as a lead; body restored.
// M3 lane GC r50 (21 compiled untried fast trials across 2 batches with all 16 non-caveat peers MATCH throughout;
// control 274 at 1101/1098 B, +0x2; body and flags unchanged): in place (12 trials), `direct_sound` local + positive
// final texture test 275 (1099 B; + `function_80e13` 264 at 1107 B, NOT kept: lengthens body away from 1098 B and
// subset ablations give `function_80e13`+`direct_sound` 273, `function_80e13`+positive tail 284, and +`open_flags` 274;
// + `open_flags` without `large` 273 at 1098 B, fr 0x40; + `dword` mask local 274; + `function_80e14` + interleaved
// surround 305; + `if (large)` size 284; + interleaved surround + texture before `unknown54` 277; + direct ternary
// open 276), typed material view struct 274 (same code). Screened in `/arch:SSE` `src/unknown_1564e0.cpp` on the 1087 B
// fr 0x40 lead (9 trials, restored): `MEMORYSTATUS = { 0 }` + post-init `dwTotalVirtual = 0` (1x or 2x, inline or
// forceinline) 298 (1087 B, keeps one `ebx` store after zeroing); post-`memset` double `dwTotalVirtual = 0` 355
// (inline, outlines) / 273 (forceinline, 1098 B, collapses to one post-`memset` `ebx` store); non-volatile 32-byte
// entry gate helper 294 (DSE'd); `height`/`width` loaded before material `memset`, `height` loaded across
// `function_155e50`, and height-first size product 295/294/294/294 (`0xa` still takes `esi` over `height`).
// M3 lane GC r53 (14 untried fast trials + 1 repro with all 16 matched peers MATCH throughout; control 274 at
// 1101/1098 B, +0x2; body and flags unchanged): in place on 274 (5 trials), `direct_sound` local + positive nesting
// of both texture tests 275 (`1099 B, al 154, mk 88`), + all-4 positive nesting 275 (`1099 B`), `direct_sound` +
// positive tail + `function_80e14` 307 (`1079 B`, + texture before `unknown54` 305 at `1081 B`), `direct_sound` +
// positive tail + flipped `!(flags & 0x200)` + `(real)` timeout cast 277 (`1099 B`). Screened in `/arch:SSE`
// `src/unknown_1564e0.cpp` on the 1087 B `fr 0x40` lead (repro 294, `al 17, mk 9`; 9 untried trials, restored):
// uninitialized top-declared `{ long format; dword copy_flags; }` pair (assigned after width/height) 294 (same code;
// + `function_1358c0(fmt.format)` 294; declared pre-surround 294, proving symbol declaration order alone does not
// move `0xa` to `ebp`), uninitialized top-declared `width`/`height` tail locals 295 (`1086 B`), file-local texture
// setup helper returning `format` 348 (`1033 B`, outlines), pre-`memset` `dwTotalVirtual = 0` with intervening
// `dwLength` / nested brace copy / top zeroed `bins` array all DSE'd at 294, and `MEMORYSTATUS = { 0 }` with
// intervening `dwLength` between two `dwTotalVirtual = 0` stores 298 (`1087 B`, collapses to one post-init `ebx`
// store). Remaining: `/arch:SSE`, non-volatile origin of the two entry `status+0x18` stores, and `0xa` in `ebp`.
// M3 lane GB r118 (22 compiled untried fast trials + 2 repros across 2 batches with all 16 non-caveat matched peers
// MATCH throughout, 0 caveats on 0x156090; control 274 at 1101/1098 B, +0x2, fr 0x3c; body and flags unchanged): in
// place on 274 (11 trials), `direct_sound` local + positive final texture test + `(real)` timeout cast 275 (`1099 B`;
// + `short bits` local on `function_1358c0` 275 same code; + unrotated do-while 327 at `1045 B`, with `function_80e13`
// 317 at `1053 B`; + `((flags & 0x100) | 0x40) << 16` + direct open 276 at `1098 B, fr 0x38`, + late `block` 284);
// `direct_sound` + positive tail + `(real)` + `function_80e13` while 264 (`1107 B`, + ternary `unknown03` + `texture`
// before `unknown54` 259 at `1109 B, al 76, mk 51`, NOT kept: lengthens body away from `1098 B`; + `((flags & 0x100)
// | 0x40) << 16` 276 at `1098 B, fr 0x38`; + `dword large` 274 at `1104 B`; + `movie` local 276 at `1110 B`). Screened
// in `/arch:SSE` `src/unknown_1564e0.cpp` on the `1087 B fr 0x40` `{ long format; dword copy_flags; }` lead (repro 294,
// `al 12, mk 5`; 11 untried trials, restored): `short bits` local, `format` before `width`/`height`, `size` before
// `flags`, `texture` before `unknown4c`, `height`-first tail locals (`1084 B`), reused `w`/`h` into `0x23e340`,
// `copy_flags` before `height`, and tail `s_bink_globals *` pointer all keep `0xa` in `esi` (`294`/`296`); `{ long
// format; long pad; }` with literal `copy_flags = 3` 289 (`1098 B, fr 0x40`, `0xa` still `esi`); two non-volatile
// 32-byte structs with `__int64` at `+0x18` zeroed before `bink_update_memory_available` and assigned directly from
// `time_stamp_counter_read()` reproduce retail's exact `mov [status+0x18], ebx; mov [status+0x14], eax; mov
// [status+0x18], ebx; lea ecx, &status; mov [status+0x18], eax` interleaving (plus `+0x1c` high-dword writes, 330 at
// `1046 B, fr 0x34`), whereas a 4-byte `dword` at `+0x18` assigned from a cast of `time_stamp_counter_read()` is DSE'd
// (353 at `1032 B`). Remaining: `/arch:SSE`, non-volatile 4-byte origin of the two entry `status+0x18` stores, and
// `0xa` in `ebp` at `fr 0x40`.
// M3 lane 13 r217 (fast screen with 0x155e50, 0x1565e0, 0x1566c0, 0x156620 and 0x1568d0, MATCH each run; in place;
// control 274 at 1101 B): the movie's size read through the global at each use with no pointer local 274; the texture
// size and data outputs declared at the top 274; both 274; the large flag as a const local 274 (all the same code);
// the texture outputs zero-initialised where they are declared 282 (1109 B). Body unchanged.
// M3 lane 16 r255 (fast screen with 0x155e50, 0x1565e0, 0x1566c0, 0x156620 and 0x1568d0, MATCH each run; in place;
// control 274 at 1101 B, aligned 137): the menu flag as one conditional expression on the 0x200 bit 274; the early exit
// as a nested test (the call's result first, then the 0x100 bit) 274; the large flag declared and set at the top,
// ahead of the memory-status update 291 (aligned 179); the size typed `dword` 274 (aligned 138); the timeout's clock
// reading named before the subtraction 274 (the 274s the same code but the `dword` size). Body unchanged.
// M3 lane 6 r308 (fast screens with this file's other functions and 0x12bf90, all matched ones MATCH each run; control
// 274 at 1101 B). In place: the retry loop through the existing function_80e14 with the size local, plus the sound
// object read once into a local for its test and call, 314 (1071 B); the same with the size read back from the global
// 315 (1070 B). In a file of its own with /arch:SSE (the allowed move), on M3 lane 1 r99's 150 lead (re-measured 150 at
// 1098 B, frame 0x44): both counter reads through the existing function_80e13 296 (1085 B) with retail's 0x40 frame,
// retail's start code (`[esp+0x20]`/`[esp+0x24]` zeroed, rdtsc, high half to `[esp+0x24]`, low half to EDI) and retail's
// memory-status clear except its two extra EBX stores to status+0x18 (the top `start = 0` is then removed); that with
// the elapsed clock also zeroed at the top 296 (same code, removed as well); the texture outputs declared after the
// movie checks on the 150 lead 150 (same code). Left on the 1085 B form: the two entry stores (8 B), the loop pad
// `lea ecx, [ecx]` (3 B) and 2 more bytes. Body unchanged.
// M3 lane 6 r309 (fast screens in a file of its own with /arch:SSE, the allowed move, screened only; this file's other
// matched functions MATCH each run). Reading: retail passes the texture-size output at the name parameter's own stack
// slot (the parameter is dead by then), and so does the 1085 B form with both counter reads through function_80e13
// (frame 0x40); the 150 lead's extra frame dword is the start time's own home, kept by its zero at the top. On the 150
// lead: the elapsed time also zeroed at the top 150 (same code); the start read straight from the raw counter reader
// 257 (1085 B, frame 0x40: the top zero's two stores then stay at the start's home, where retail has two stores to the
// status record's 0x18 dword); both reads from the raw reader 297 (1054 B, frame 0x38); the start declared at its read
// with no top zero 302 (1085 B). On the function_80e13 form: both texture outputs zero-initialised where they are
// declared 145 (1098 B, frame 0x48: their two zero stores stay at the entry, at their own homes); only the size output
// so 287 (1098 B, frame 0x44); only the data output so 287. LEAD: the 145 form (move kept only on a match). Body unchanged.
// M3 lane AO r16 (fast screens in place with 0x155e50, 0x1565e0, 0x1566c0, 0x156620 and 0x1568d0, MATCH each run;
// control 274 at 1101 B). Only the texture data output zero-initialised at the top 281 (frame 0x40 as retail; its zero
// store lands at retail's frame+8 home of that output, where retail has the mask); both outputs so 290 (1103 B);
// `unknown03` as one conditional expression 274 (same code); the data output zeroed at the top with the block's
// NULL moved after the start time 279 (1101 B, frame 0x40, `push ebx` at retail's place and the block's `xor esi, esi`
// after rdtsc as retail; lead for the SSE file, order only); that with both selections on `flags & 0x100` 289 (1098 B);
// with the skippable flag set false by the call's test 298 (1117 B); with `dword large` 294 (1106 B); both 295 (1122 B).
// Reading: retail's two entry EBX stores at status+0x18 are not the data output (its zero goes to frame+8). Body unchanged.
// M3 lane 3 r376 (fast screens with 0x155e50, 0x1565e0, 0x1566c0, 0x156620, 0x1568d0, 0x1564e0, 0x156b30 and 0x156960,
// all MATCH each run; in place control 274 at 1101 B). In a file of its own with /arch:SSE (the allowed move, screened
// only), starting from main's body: the retry loop through the existing function_80e14 reading the stored size back,
// the size as `(flags & 0x100) ? 0x1400000 : 0x400000` and the movie flags as the same test, 295 (1078 B, frame 0x3c);
// the block declared at that call with no NULL at the top 295 (same code); one `loading` result for both 0x2148b0 calls
// with the skip flag started true and cleared by the second call (match-only) 280 at retail's 1098 B and 0x40 frame
// (the memory-status clear then sits at retail's slots, without retail's two EBX stores to status+0x18, and the
// 0x100 mask is held in ESI where retail spills it and keeps the size in EBP); on that, the movie opened by one call per
// arm of the mask test 284 (1087 B), with the sound object read once into a local as well 304 (1077 B). Retail's two
// entry stores write a dword nothing else in its frame uses (status+0x18; the surround bins end at status+0x0c), so
// they read as a dead variable's zero stores kept by the inline asm that follows. Body unchanged.
// M3 lane 2 r223 (fast screens with this file's other functions and 0x12bf90, all matched ones MATCH each run; control
// 274 at 1101 B). Both not-loading tests through one new file-local inline predicate (two callers): its body as a
// result started true and cleared when the loading query answers 252 (1106 B; a flag set by a test, so match-only: the
// direct body `return !function_2148b0(0);` is 274, the same code as main); the predicate returning false or true from
// two returns 274 (same code); with the size and the movie flags tested on `flags & 0x100` directly (no `large`): the
// started-true body 280 (1106 B), the direct body 274 at retail's 1098 B. Lead: the started-true predicate (match-only),
// whose stored true ahead of the call is retail's. Body unchanged.
// F543 (fast 274). One boolean for both loading calls, function_80e14, single movie open. Pairs below
// are the original sound and texture tests / a single direct_sound read and a positive texture tail.
// With the second loading result negated, local size 304/307, dword mask 300/309, stored size and
// direct mask tests 307/305. Initialize skip from bit 0x200 and clear it on loading 245/238, 280/287,
// 281/302 respectively. Start skip true in the unmasked branch 261/286, 269/286, 278/279. On 238 the
// 1098 B include six trailing int3 bytes, frame 0x3c. On 279 the frame is 0x40 and the skip branch
// matches, but the two entry zeros are missing and ESI holds the mask. NOT kept: test-set flag.
// With the bit-first skip decision and the original retry, shared loading boolean or direct queries
// 275/277, with function_80e13 286/288. Short-circuit skip or true before the second query with that
// reader 286/260 (260 grows to 1114 B). Direct queries or short-circuit skip with function_80e14 245/280.
// The 245s also have four int3 bytes after the return. Body restored.
// M3 lane 3 r381 (fast screens with 0x155e50, 0x1565e0, 0x1566c0, 0x156620, 0x1568d0, 0x1564e0, 0x156b30 and 0x156960,
// all MATCH each run; in place control 274 at 1101 B). In the existing /arch:SSE file (the allowed move, screened only),
// on lane 3 r376's 280 form (function_80e14, one `loading` result, the skip flag started true): the texture data output
// zero-initialised at the top and set to NULL again 282 (1098 B, frame 0x44: the second store is merged away); a dead
// `__int64 start = 0;` at the top 280 (same code); both outputs zero-initialised at the top with the size zeroed again
// 265 (1098 B, frame 0x48: two `ebx` stores at the entry as retail, but to the outputs' own homes, and merged to one
// each); the size's second zero after the memory-status update 270 (1098 B); the status record as `= {0}` with no memset
// 291 (1082 B). Retail's two entry `ebx` stores go to one dword (status+0x18) and survive, so they are not two plain
// stores to one local, which merge here. Body unchanged.
// M3 lane 6 r316 (in a file of its own with /arch:SSE, screened only; the file's other 14 matched functions MATCH each
// run). M3 lane 1 r99's 150 lead re-measured 150 (frame 0x44 against 0x40). On it: the counter reader's zero not
// volatile 297 (1054 B, frame 0x38: its zero stores vanish and the top `start = 0` is packed into the status record at
// +8/+0xc); that with both texture outputs zero-initialised 295 (1065 B); the outputs zero-initialised alone 288 (1101
// B); the outputs zeroed with no top start zero 278 (1074 B); the top start zero declared after the outputs 150 (same
// code); `start = 0` placed after the memory-status update 155. Reading: retail's two entry `ebx` stores fit the top
// `start = 0`'s two dead halves, both packed into status+0x18 ahead of the status clear, and retail's live high half
// of start shares the reader's high zero cell; the lead stores both halves after the clear in two cells of their own
// and keeps start's high half apart, which is the 4 bytes. In place unchanged at 274; body unchanged.
// M3 lane 8 r310 (reduced-image screen with 0x155e50/0x1565e0/0x1566c0/0x156620/0x1568d0, all MATCH each run; control
// 274): the elapsed test as `(real)timing_ticks_to_seconds(elapsed) < 0.1f` 274 (same code); the direct-sound pointer
// read once into a local for its two uses 279 (1098 B, retail's size); both 279; the large flag and size declared at
// the top 288 (1100 B); the attempt counter declared at the top 287 (1101 B). In place unchanged at 274; body
// unchanged.
// M3 lane 15 r223 (reduced-image screen with 0x155e50/0x1565e0/0x1566c0/0x156620/0x1568d0, all MATCH each run). Lane
// GA's own-file /arch:SSE lead rebuilt (`function_80e14` retry, one `bool loading` for both queries with the skippable
// flag, the size and the movie open on `flags & 0x100`, the sound device pointer read once, the surround bins and
// volumes stored interleaved, the last texture test positive with the shared failure exit last): 294 at 1087 B,
// aligned 18 of 291 (the two entry zero stores to the status record's +0x18 and the early `xor ebx, ebx`, the loop
// pad, `mov edx, 3` for the copy flags and 10 held in EBP). On it: an unused `__int64 start = 0;` at the top 294
// (same code: dropped whole); the retry written out with `start` zeroed at the top and assigned from the reader
// 315 (1064 B: no entry stores either); the texture format as a named `short` for its three uses 294 (same code);
// the texture outputs declared at the function's top 294 (same code). In place unchanged at 274; body unchanged.
// M3 lane 1 r242 (fast screens in a file of its own with /arch:SSE, the allowed move, screened only; 0x155e50, 0x1565e0,
// 0x1566c0, 0x156620 and 0x1568d0 MATCH each run; in place unchanged at 274; main's body moved there 272). Lane GA's
// function_80e14 lead rebuilt: 294 at 1087 B, aligned 18 of 291. Reading from a register trace of that lead with the
// file's flags set to /arch:SSE: the constant 10 is one candidate with three references (the texture call's push and
// the format store cost nothing, the 0x1358c0 argument move costs one) and is left uncoloured, where retail colours it
// into EBP across the texture call, the protect and both status updates; no other candidate is near it. On the lead:
// `block` declared NULL at the top and assigned from the helper 294 (same code); the surround arrays with initialisers
// instead of interleaved element stores 294 (aligned 20); one `large` bool for the size and the movie open 280 (1098
// B, aligned 73); the sound object read at each use 275 (1098 B, aligned 83); the texture outputs declared after the
// movie checks 294 (same code). Body unchanged.
// M3 lane GD r65 (28 compiled untried fast trials + 2 repros across 2 batches with all 13 peers MATCH throughout;
// in-place control 274 at 1101/1098 B, +0x2, fr 0x3c, al 111, mk 95, 0 caveats; body and file unchanged): in place
// (6 trials), `g_55ece8` height/width in size 274, local `short` width/height 273 (1100 B, -1 under bar), format/
// copy-flags pair + `g_55ece8` height/width 274, interleaved surround + `g_55ece8` height/width 274, `texture` before
// `unknown4c` + `g_55ece8` height/width 274, `short` height local + `g_55ece8.width` 274. Screened in `/arch:SSE`
// `src/unknown_1564e0.cpp` (22 untried trials + 2 repros, restored; move kept only on a match): on the `function_80e14`
// `fr 0x40` base with `XPhysicalProtect` reading `size` (repro 298 at 1080 B, al 97, mk 42), `g_55ece8` height/width
// 298 (+ format arg 298, + `const` config table 298 at mk 35, + `width * height` order 298), `height`-first locals 299
// (1079 B), reused movie width/height 296 (1083 B), top `start = 0` with `time_stamp_counter_read` 278 (1073 B, +
// `g_55ece8` height/width 278, + `function_80e13` elapsed 278), entry `__int64` with `function_80e14` 298 (DSE'd), top
// zeroed texture outputs / ctor wrapper 262 (1098 B, fr 0x48). On the `fr 0x40` `mov edx, 3` inline-pair base (repro
// 296 at 1085 B, al 18, mk 11, `0xa` in `esi`, `height` in `di`): out-parameter format helper 296 (`0xa` folds, `height`
// takes `si`), `{ short format; dword copy_flags; }` and reversed 288 (1098 B), scalar format live across `direct_sound`
// 223 (1103 B, fr 0x40) / before surround 247 (1102 B, fr 0x40), `g_55ece8` height/width with pair format 296, pre-
// `memset` width/height locals 296 (1084 B, `height` in `bp`), top zeroed texture outputs 94 (1098 B, fr 0x48, al 22,
// mk 21; NOT kept: `/arch:SSE` move without byte match, frame 0x48 vs 0x40), entry union / seed `MEMORYSTATUS` 296/296
// (DSE'd). Remaining: `/arch:SSE` flags, non-volatile origin of the two entry `status+0x18` stores, and `0xa` in `ebp`
// with `height` in `si` at `fr 0x40`.
// With function_80e14 storing the block directly, one sound read, a positive texture test and one movie call,
// build the options at open 307, size from prepared options 268, set both by branch 297, raise both from
// defaults 297, select an options record 321. With a saved loading result and test-set skip byte 289/290/273/291/302.
// Return on success with one cleanup after the four stages, alone / sound read once / saved loading and skip /
// both, 276/275/248/232. With function_80e14 and direct mask tests 299/309/284/279, with options built at open
// 298/307/282/289. The 282 has the 0x40 frame and mask spill but lacks both early zeros and ends in five pad bytes.
// NOT kept: 268 gains six and shrinks to 1083 bytes. The 248 and 232 require the match-only skip flag and
// grow to 1114 and 1104 bytes. The lower forms are held as patches.
// M3 lane GB r127 (16 compiled untried fast trials + 1 repro; in place all 13 peers MATCH, 0 caveats, control 274 at
// 1101/1098 B, +0x2, frame 0x3c, aligned 140, masked 103; body and flags unchanged): in place (6 trials): `real *`
// material pointer 274, `height * function_1358c0(g_55ece8.format) * width / 8` 274, `(g_55ece8.height * g_55ece8.width)
// * function_1358c0(...) / 8` 274, and a two-site force-inline protect-and-status helper 274 (all same code); `dword
// open_flags = 0; if (flags & 0x100) open_flags = 0x8002000;` 280 (1098 B, frame 0x38); two-site force-inline audio
// volume helper 274 (1087 B, 285/291 insns). Screened in `/arch:SSE` `src/unknown_1564e0.cpp` on the `1085 B` `fr 0x40`
// format/copy-flags pair base (repro 296, aligned 25, masked 17; 10 trials, restored): `height * function_1358c0(...) *
// width / 8` (from `g_4e9188` or `g_55ece8`), `real *` material pointer + `height`-first size, two-site protect-and-status
// helper, and parameterized memory-available helper all tie 296 (1085 B, `0xa` stays in `esi`); movie-taking format-pair
// helper with `w`/`h` texture locals 296 (`al 27, mk 19`); force-inline or method bitmap-init helper 282 each (1099 B:
// inlines `function_1358c0`, `0xa` stays in `esi`); two-site audio volume helper 309 (1071 B); zero-struct-copied
// `MEMORYSTATUS` 357 (1032 B, frame 0x30). Remaining: `/arch:SSE`, non-volatile origin of the two entry `status+0x18`
// zero stores, and `0xa` in `ebp` with `height` in `si` at frame 0x40. Body unchanged at 274.
// F577. With function_80e14 and SSE, the two entry zeros still need one slot at status + 0x18.
// Zero, value, invalid-format and constructor defaults before assigning returned surface settings
// all 294. Returning texture size and data 294, updating them by value 247, constructed outputs 57,
// bare outputs 294. Audio records alone 325, zero-initialized maps 341. With constructed outputs,
// map then gains for both layouts / stereo / surround 172/173/55, gains first 163/60/55.
// Construct outputs at open / dimensions 290/285, return / construct a full descriptor 284/285.
// NOT kept: 55 held as a patch. It needs grouped outputs, a one-caller helper, a test-set flag,
// order changes and SSE (retail movss and fcompi). At 1098 bytes its frame is 0x48 against 0x40.
// The zeros use separate slots and format 10 still uses ESI instead of EBP.
// M3 lane GC r66 (15 compiled untried fast trials: 6 in-place, 9 screened in `/arch:SSE` `src/unknown_1564e0.cpp` and
// restored; all 16 non-caveat matched peers MATCH throughout, 0 caveats on 0x156090; control 274 at 1101/1098 B, +0x2,
// fr 0x3c; body and flags unchanged): in place (6 trials), a `bool` parameter on `bink_update_memory_available`, a
// file-local out-parameter format/copy-flags helper, a `short` bits-per-pixel local with explicit `long` casts, and a
// single outer `if` wrapping both admission guards all tie `274` (`1101 B`, identical code); `((flags & 0x100) | 0x40)
// << 16` + `direct_sound` local `282` (`1098 B`); typed material struct + `direct_sound` local `279` (`1098 B`).
// Screened in `/arch:SSE` `src/unknown_1564e0.cpp` on the `fr 0x40` pair lead (`270` at `1098/1098 B, al 46, mk 23` with
// `dword large`, `0xa` still `esi`): aggregate-zeroed texture-out struct + redundant `data = NULL` at entry keeps two
// non-volatile `ebx` stores to the same field without DSE (`310`, `1114 B, fr 0x48`, stays live to `0x23e340`); post-
// `memset` `dwTotalVirtual = 0; dwAvailPageFile = 0; dwTotalVirtual = 0;` keeps two post-clear `ebx` stores (`288`,
// `1114 B, fr 0x50`); nested positive `if (g_4e9188.texture)` `294` (`1112 B`); plain `inline` bitmap-setup helper
// `391` (`986 B`, outlines); `static const` format/copy-flags pair `274` (`1100 B`); `short` width/height/bpp tail
// locals `272` (`1098 B`); top `texture_data = NULL` alone or with late `texture_size = 0` `292`/`299` (`fr 0x44`, 1
// entry `ebx` store). Remaining: `/arch:SSE`, non-volatile pre-`memset` origin of the two `status+0x18` zero stores at
// `fr 0x40`, and `0xa` in `ebp` with `height` in `si`. Body unchanged at 274.
// AC720. Path and options together, size from options / choose with size / fill at open /
// select a pair at open 283/278/275/289, with function_80e14, one sound read and positive
// texture arm 298/321/309/286. At 286 the frame and allocation call agree, entry stores differ.
// With SSE (retail FCOMPI and MOVSS), retry helper and format pair, protect both regions by
// address and size in either order, bare / zero / length / address / constructor 293/284/287/
// 287/284. Zeros land in texture setup. Retail writes twice at status +0x18.
// Returning dimensions together for bitmap / size only / bitmap with size method / texture
// and bitmap / both with size method, shorts 294/294/293/294/293, longs 300/291/304/304/305.
// Copying a local short pair as a block / by field / into scalars, size from the copy or the
// published fields, all 294. At 1087 bytes format stays in ESI and height in DI. Entry
// stores and retry padding still missing. NOT kept: flag, grouped locals and one-caller helpers.
// M3 lane GB r134 (16 compiled untried fast trials: 6 in place, 10 screened in `/arch:SSE` `src/unknown_1564e0.cpp`
// and restored; all 13 non-caveat matched peers MATCH throughout, 0 caveats in place; control 274 at 1101/1098 B,
// +0x2, fr=0x3c; body and flags unchanged): in place (6), inline sound-device and surround getters with `volumes`
// declared before `bins` (`274`, `1101 B`), same with `((flags & 0x100) | 0x40) << 16` + `open_flags` (`274`,
// `1098 B, fr=0x38`), element-by-element `volumes` before `bins` + `short format` (`274`, `1101 B`), inline sound
// getters + `direct_sound` local + positive final texture check (`275`, `1099 B`; + `g_55ece8` height/width in size
// `275`), and + `function_80e14` (`309`, `1077 B`). Screened in `/arch:SSE` (10, restored; `fr=0x40`, `1085..1087 B`):
// `volumes` before `bins` without format pair (`295`, `height` in `si`, `0xa` folds); on the `296` pair base,
// `D3DTexture *texture` local across `XPhysicalProtect`, two-step `bpp * height` multiply, brace-init `volumes` before
// `bins`, tail `h`/`w` locals, `g_55ece8.format` before `width`/`height`, and positive-nested first texture check all
// tie `296` (`0xa` stays `esi`, `height` `di`); `g_55ece8.texture` before `unknown54` `294` (`1087 B`); format pair
// ahead of `direct_sound` `293` (`1087 B`, `copy_flags` in `ebp`, `0xa` still `esi`). Body unchanged at 274.
// F590. The 0x3c frame and missing pair of EBX stores at status + 0x18 remain.
// function_12d400 mode 1 with local size and block 280, stored size 287, stored block 280,
// both stored 287, local size and block with one sound read 283. Using test_bit throughout
// with the original loop / function_80e13 / function_80e14 / function_12d400 gave 293/288/295/305.
// Decoder options for admission, capacity and open on the same four paths 279/279/301/249.
// NOT kept: 249 held as a patch. The parts alone give 279 and 280. The block declaration
// moves and only extra stores of 5 and 2 distinguish the retry from 301. Sizing by option
// 0x2000 alone / admitting by full options / 0x2000 / 0x8000000 gave 280/279/282/282.
// With SSE and function_80e14, reject empty copy mode or format after open, in a returned
// pair or separate fields, all 284. Return dimensions with both options, dimensions or
// options first, shorts 282/283, longs 293/293. __forceinline on the short return 298/302,
// four short fields 316/316, texture call from the short / long record 298/299.
// The 0x40 frame still lacks both zeros. NOT kept: flags, order, grouping and test-set skip.
// M3 lane GD r75 (18 untried compiled fast trials + 1 repro: 8 in place, 10 screened in `/arch:SSE`
// `src/unknown_1564e0.cpp` and restored; all 13/16 matched peers MATCH every run, 0 caveats on 0x156090; control 274
// at 1101/1098 B, +0x2, fr=0x3c; body and flags unchanged): in place (8), positive outer admission `if` and storing
// `copy_flags = 3` ahead of `height` tie `274` (same code); passing `(short)movie->width`/`height` to `function_23e340`
// `275` (`1103 B`, + `copy_flags` first `276`); direct `g_4e9188.permanent_memory_size` + `direct_sound` local +
// positive final texture check + `(short)movie->width`/`height` + `copy_flags` first `280` (`1098 B, fr=0x38`);
// branchy `if (flags & 0x100) size = 0x1400000` (dropping `large`) + `direct_sound` local + positive final texture
// check + `(short)movie->width`/`height` + `copy_flags` first `263` (`1098/1098 B, +0x1a, fr=0x40, mk=80`; NOT kept:
// match-only dropping `large`, branchy size, store order, and re-reading `movie->width`/`height`; held as a patch);
// two-site inline not-loading helper or `s_bink_bitmap &` reference with `direct_sound` local + positive final texture
// check + `copy_flags` first `273` each (`1099 B, fr=0x3c, mk=82`). Screened in `/arch:SSE` `src/unknown_1564e0.cpp`
// on the `1087 B fr=0x40` `function_80e14` + format/copy-flags pair lead (repro `294`, `mk=7`, `0xa` in `esi`, `height`
// in `di`; 10 trials, restored): `s_bink_bitmap &` reference, explicit `(long)` casts on bitmap size, and `real one =
// 1.0f` tie `294` (`mk=7`, same code); `copy_flags` before `height` `294` (`mk=11`); `(short)movie->width`/`height` to
// `function_23e340` `289` (`1098 B`); format pair after `movie` check or before `surround` with `copy_flags` first
// `290`/`267` (`1098/1088 B, fr=0x40`, `0xa` still `esi`); `short h` before `short w` in bitmap tail `295` (`1086 B`);
// file-local force-inline bitmap-header setter `282` (`1099 B`, folds `0x1358c0`); two-site inline started-true skip
// helper `294` (`1087 B, mk=9`). Body and flags unchanged at 274.
// M3 lane 8 r317 (fast screens with 0x155e50, 0x1565e0, 0x1566c0, 0x156620 and 0x1568d0, MATCH each run; control 274
// at 1101 B): the retry loop through the existing function_80e14 (its header included) 291 (1081 B); both counter
// reads through the header's function_80e13 282 (1109 B, as listed before); the size and page-count tests as two
// nested `if`s 274 (same code); the movie-open flags chosen on `flags & 0x100` with `large` kept for the size 280
// (1100 B); `large` named once at the top for the admission test, the size and the open 288. Body unchanged.
// M3 lane GC r78 (13 compiled untried fast trials: 7 in place, 6 screened in `/arch:SSE` `src/unknown_1564e0.cpp` and
// restored; all 16 non-caveat matched peers MATCH every run, 0 caveats on 0x156090; control 274 at 1101/1098 B, +0x2,
// fr=0x3c; body and flags unchanged): in place (7), setting `flag1 = true` ahead of `g_4e6389`/`g_4e6388`, calling a
// file-local inline tail flag helper after `flag1 = true`, and a `for`-loop retry header tie `274` (`1101 B`); flipped
// `!(flags & 0x200)` `if`/`else` `276` (`1101 B`); `dword large = flags & 0x100` with `(large | 0x40) << 16`, a
// `direct_sound` local and positive final texture check `276` (`1098 B, fr=0x38`); calling `function_155e50()` directly
// at entry stays out of line at `352` (`1037 B, fr=0x2c`; with `direct_sound`, positive tail, `(real)` timeout cast and
// `flag1` first `352` at `1035 B`). Screened in `/arch:SSE` `src/unknown_1564e0.cpp` on the `1087 B, fr=0x40`
// `function_80e14` + `{ long format; dword copy_flags; }` base (`294`, 6 trials, restored): `flag1 = true` first,
// loading `g_4e9188.height` ahead of the positive final texture `if`, and two sibling non-volatile 28-byte entry structs
// zeroed at `+0x18` through an inline pointer helper (cleanly DSE'd) all tie `294` (`1087 B, fr=0x40`, `0xa` in `esi`);
// `{ short format; short copy_flags; }` and `{ byte format; byte copy_flags; }` both `294` (`1087 B, fr=0x40`, fold
// `0xa` to `ecx` and let `height` take `si`); calling `function_155e50()` directly at entry `355` (`1034 B, fr=0x30`,
// stays out of line). Remaining: `/arch:SSE` flags, non-volatile origin of the two entry `status+0x18` stores, and
// `0xa` in `ebp` with `height` in `si` at `fr=0x40`. Body unchanged at 274.
// F600. function_163870 for admission / skip / both 274/252/252. Both with one direct_sound read
// 245 (1098 B including two pad bytes). The permission byte is at +0xb instead of +7. With
// function_80e14 / function_80e13, both checks 261/260, plus one sound read 298/253. Short-circuit
// skip 280. Typed bitmap 274, paired material scales by copy / axis 279/274, byte arena with
// function_80e14 291. bit_vector_test alone / with that arena 287/266. NOT kept: parameter address,
// extra shifts and 1088 B. On the held 55, signed short format / two words / word format / enums
// 137/131/137/55. Unpack or write short or long format and mask separately, with or without
// publishing dimensions, all 294. Clear pair / fields / output fields or compose mask 294.
// Apply mask by pointer / value to zeroed or constructed pair 97/294 and 287/288. Select at open
// by return or output with local / zero / constructor all 246. Texture setup by value / pointer /
// method / scalars all 284. Paired scales on held / 0x40 frame 120/285, function_163870 on each
// 57/294. NOT kept: SSE, grouped outputs, one-caller helpers and order. The two entry stores
// still need the same status +0x18 slot. The 55 remains held as a patch.
// M3 lane GB r144 (23 untried compiled fast trials across 2 batches: 7 in place, 16 screened in `/arch:SSE`
// `src/unknown_1564e0.cpp` and restored; all 16 non-caveat matched peers MATCH every run, 0 caveats on 0x156090;
// control 274 at 1101/1098 B, +0x2, fr=0x3c; body and flags unchanged): in place (7), typed material struct replacing
// raw casts ties `274` (`1101 B`, same with a file-local started-true loading predicate `252` at `1106 B`); dropping
// `large` with a `direct_sound` local `283` (`1081 B, fr=0x38`); started-true loading predicate + `direct_sound` local
// + `g_55ece8.texture` before `unknown54` `243` (`1098/1098 B, fr=0x3c`; NOT kept: match-only one-caller predicate,
// test-set flag and store order); + `(large | 0x40) << 16` without top `block = NULL` `287` (`1098 B`); +
// `function_80e14` and direct `flags & 0x100` `293` (`1088 B, fr=0x40`), with the format/copy-flags pair `292`.
// Screened in `/arch:SSE` `src/unknown_1564e0.cpp` (16, restored): on the `1087 B, fr=0x40` `function_80e14` + pair
// lead (`294`, `0xa` in `esi`), pre-`memset` `short height`, bare top pair or `long format`, and `g_55ece8.height` in
// size all tie `294` (`1087 B, fr=0x40`, same on the `dword large` `282` variant); pre-`memset` `width`+`height` `295`
// (`1086 B`, `281` on `dword large`); `{ dword copy_flags; short format; }` `285` (`1098 B, fr=0x40`, `287` on `dword
// large`); pair ahead of `movie` with `(short)movie->width`/`height` passed to `function_23e340` `286` (`1098 B`, `288`
// on `dword large`); keeping `short height = (short)movie->height` live across `function_23e340` into `g_55ece8` snaps
// both `height` to `si` and `0xa` to `ebp` at `fr=0x40` (`298`, `1083 B`, spilling `movsx` to `[esp+0x14]`). Body and
// flags unchanged at 274.
// F603. Bit 8 as word/short 270/270, normalized 269/269. Count for admission and bytes,
// Boolean for movie options, word/short in 64 KiB blocks or 4 KiB pages 281 each, MiB byte 266.
// Clamp on the high dword, signed/unsigned 276/272, unsigned start with signed interval 276.
// Full unsigned interval checked by range/sign bit 252/302. Reuse allocation address/size/both
// as texture outputs 296/280/304. Either alone gives frame 0x40 but saves ESI at +0x1a.
// Accept long or byte pointer into void pointer, or long into byte pointer, on success only
// 310 each. One allocation call but the busy test goes out of line. Both early EBX stores
// to status +0x18 are still missing.
// AC742. All three startup bits as dword, word or byte fields, direct / TEST_FIELD_BIT
// 270/299, 269/274, 283/283. Add 16 MiB by expression / branch, retain extra bytes /
// total for open 245/273/269/283, with function_80e14 298/288/309/310. Constant profiles
// by pointer / index / pointer selection / field selection 278/268/287/275, with
// function_80e14 303/307/292/290. First three reach frame 0x40 but differ at +0x15.
// Channel count template, both arrays outside / bins inside / gains inside / both inside,
// movie read twice 297/338/335/376, passed once 295/334/333/374. Both layouts stay out of line.
// On the SSE format-pair lead, front left initialized at entry for both maps / surround /
// stereo / common map 169/288/299/296, front pair for both / surround / common 294/266/281.
// NOT kept: 169 held as a patch. EBX zeros at entry ESP minus 0x10 and 0x40, frame 0x4c.
// Retail writes twice at minus 8. Requires SSE, order, grouping, one-caller helper and test-set skip.
// Return bitmap flags / type / depth with the format and copy flags, narrowing format /
// copy flags / neither 282/296/279, 280/296/284, 279/293/286. All words without depth,
// compact or full five fields 316/330/304.
// Long format last, bitmap flags / type / depth packed with copy options or before / after
// them 296/279/279, 296/284/284, 293/286/286. Short format last, preceding field long / native
// 229/291, 245/288, 277/295. The two entry zeros still miss status +0x18.
// NOT kept: 229 held as a patch. SSE, order, grouped format result, one-caller helper and skip flag.
// M3 lane GB r149 (21 compiled untried fast trials across 2 batches: 18 in place on the 245 base, 3 screened in
// `/arch:SSE` `src/unknown_1564e0.cpp` and restored; all 16 non-caveat matched peers MATCH on every in-place run, 0
// caveats on 0x156090; control 245 at 1098/1098 B, +0x2, fr=0x3c; body and flags unchanged): in place on the 245 base
// (`function_163870()` + `direct_sound` local): positive final texture `if/else` (alone or with all four checks nested
// positively) 231 (`1104 B`, `al=125, mk=78`, NOT kept: swapped `if/else` and moves length away from retail's `1098 B`),
// interleaved surround arrays + `(real)` timeout cast + `g_55ece8.texture` before `unknown54` 243 (`1098 B`, -2 under
// bar and store order), `(real)` timeout cast alone, interleaved surround alone, 3-use `long format = 10` with
// `g_55ece8` dimensions, reused `short` width/height locals, and `goto done` single exit all tie 245 (`1098 B`);
// late `block = NULL` after `bink_read_tsc()` 257 (`1098 B`, + positive tail 244 at `1104 B`), dropping `large` +
// positive tail 265 (`1104 B`), `if`-raised `size` + positive tail 267 (`1107 B, fr=0x44`), reading back
// `permanent_memory_size` 274 (`1098 B`), per-arm movie open + positive tail 276 (`1112 B, fr=0x44, al=75, mk=55`, +
// late `block = NULL` 294 at `al=69, mk=51`), `do-while` single-call retry 313 (`1062 B, fr=0x3c`); existing
// `function_80e14` + direct `flags & 0x100` + per-arm movie open + positive tail 295 (`1086 B, +0x15, fr=0x40,
// al=34, mk=34`, matching shrink-wrapped prologue/epilogues, `function_80e14`, movie open and surround/stereo verbatim;
// + `long format = 10` + `copy_flags` first + `g_55ece8.texture` first 294 at `1086 B, al=34, mk=34`). Screened in
// `/arch:SSE` `src/unknown_1564e0.cpp` (restored): that `function_80e14` + `function_163870()` form bare / with `long
// format = 10` / with `short format = 10` and `copy_flags` first scores 303 / 303 / 304 (`1081 B, fr=0x48, al=33..34,
// mk=29..30`, breaking cross-TU callbacks `0x1566c0`/`0x156620`). Still blocked by `/arch:SSE`, the two entry `ebx`
// stores at `status + 0x18`, and `0xa` in `ebp` at `fr=0x40`. Body unchanged at 245.
// M3 lane GA r150 (18 compiled untried fast trials: 13 in place on the 245 base, 5 screened with `/arch:SSE` on this
// file and restored; all 16 non-caveat matched peers MATCH every run, 0 caveats on 0x156090; control 245 at
// 1098/1098 B, +0x2, fr=0x3c; body and flags unchanged): in place on 245: ternary `unknown03` and positive outer
// admission `if` tie `245` (`1098 B`); per-arm movie open alone `249` (`1101 B`); `function_80e13` TSC reads `253`
// (`1104 B`); `block = NULL` before `bink_read_tsc` `257` (`1098 B`); `dword large` with `(large | 0x40) << 16` or
// direct `(flags & 0x100)` ternary without positive tail `260` each (`1098 B`); `dword large` ternary `275` (`1102 B`);
// `if`-raised size + direct ternary open without positive tail `275` (`1099 B, fr=0x44`); short-circuit `&&`
// `unknown03` `281` (`1098 B`); `function_80e14` alone (passing `size` or `permanent_memory_size`) `298` each
// (`1084 B, fr=0x3c`); `function_163870()` + `function_80e14(permanent_memory_size, ...)` + interleaved surround +
// per-arm open + positive tail + `texture` before `unknown54` `293` (`1088 B, +0x15, fr=0x40, mk=43`). Screened with
// `/arch:SSE` on this file (restored): 245 body unchanged `246` (`1098 B`); clean `function_163870()` +
// `function_80e14(permanent_memory_size, ...)` + interleaved surround + per-arm open + positive tail + `texture`
// before `unknown54` `294` (`1087 B, +0x15, fr=0x40, mk=34`; ternary `unknown03` ties `294`, `&&` `unknown03` `306` at
// `1074 B, fr=0x3c`), and with a file-local format/copy-flags pair helper `294` (`1087 B, +0x15, fr=0x40, mk=15`,
// leaving only the two entry `status+0x18` `ebx` stores, `test al, al` vs `cmp al, bl` on `function_163870()`, the
// 3-byte loop pad, and `esi/di` vs `ebp/si` for `0xa/height`). Body and flags unchanged at 245.
// M3 lane GA r155 (20 compiled untried fast trials: 16 in place on the 245 base, 4 screened with `/arch:SSE` on this
// file and restored; all 13 non-caveat matched peers MATCH every run, control 245 at 1098/1098 B, +0x2, fr=0x3c;
// body and flags unchanged): in place on 245: positive `if (block)` or `if (g_4e9188.movie)` wrapping the tail `231`
// each (`1104 B`, NOT kept: swapped `if/else` and longer than retail); single combined outer guard, dropping `movie`
// local, uninitialized top `texture_size`/`texture_data`, `g_55ece8` dims in size, `>= 0.1f` timeout, and typed
// material struct all tie `245` (`1098 B`); `XPhysicalProtect` passing `size` local `249` (`1098 B`); dropping `size`
// local `276` (`1106 B`), dropping both `large` and `size` `274` (`1098 B`, + top `texture_data = NULL` `282` at
// `1098 B, +0x1a`); swapped `!(flags & 0x200)` `284` (`1107 B`); top `texture_data = NULL` or `texture_size = 0` alone
// `291` each (`1107 B, +0x1a`, recovering `fr=0x40`); both zeroed at top `299` (`1107 B`). Screened with `/arch:SSE`
// on this file (restored): pre-`memset` `dwAvailVirtual = 0` twice on `function_80e14` base `294` (`1087 B, +0x15`,
// DSE'd); format/copy-flags pair helper before surround `266` (`1088 B, +0x15`); pair helper with tail `short` w/h
// locals `295` (`1086 B, +0x15`); top `texture_data = NULL` on `function_80e14` base `286` (`1098 B, +0x2`). Body and
// flags unchanged at 245.
// M3 lane GC r95 (24 untried compiled fast trials across 2 batches: 20 in place on the 245 base, 4 screened with
// `/arch:SSE` on this file and restored; all 13 non-caveat matched peers MATCH every run, 0 caveats on 0x156090;
// control 245 at 1098/1098 B, +0x2, fr=0x3c; body and flags unchanged): in place on 245 (20): `dword open_flags = 0;
// if (large) open_flags = 0x8002000;` drops `245 -> 240` (`1098/1098 B`, -5 under keep bar, NOT kept; same `240` with
// interleaved surround; + positive final texture `if/else` `243` at `1106 B`; + `movie` local from open `249` at `1101
// B`; uninit `if/else` `open_flags` `245`; + `size` `if` `269`; testing `flags & 0x100` for `open_flags` `271`);
// `movie` local from open alone `244` (`1099 B`, -1 under keep bar); function-scope uninit `attempts`, `attempts = 0`
// ahead of `if (size > 0)`, top uninit `start`, nested `page_count` guard, `if/else` retry without `continue`, `while
// (true)` single-call retry, 3-use `short format = 10`, and a texture-result local all tie `245` (`1098 B`); dropping
// the sound-interface local `252` (`1106 B`); `block = NULL` after `bink_read_tsc` `257` (`1098 B`); top `attempts = 0`
// `261` (`1098 B`); dropping `large` with ternary `size` + per-arm movie open `278` (`1104 B`). Screened with
// `/arch:SSE` on this file (4, restored): `dword large_mask = flags & 0x100;` + `(large_mask | 0x40) << 16` + per-arm
// open on `function_80e14` + `function_163870()` base `280` (`1100 B, +0x15`; `short format = 10` before surround and
// a non-volatile 4-byte entry struct zeroed twice and passed to an empty inline helper both DSE'd/tie `280`; `open_flags`
// local `281` at `1098 B`). Body and flags unchanged at 245.
// M3 lane GB r161 (14 untried compiled fast trials: 10 in place on the 245 base, 4 screened with `/arch:SSE` on this
// file and restored; all 19 matched peers MATCH unless noted, 0 caveats on 0x156090; control 245 at 1098/1098 B, +0x2,
// fr=0x3c; body and flags unchanged): in place on 245 (10): 4-stage positive return-on-success with one failure cleanup
// at the bottom scores `231` (`1104 B`, NOT kept: swapped `if/else` arms and longer than retail; + `if`-raised
// `open_flags` `243` at `1106 B`, + `size += 0x1000000` `253` at `1099 B`); ternary `open_flags`, `for`-loop retry
// header, and double `0.1` timeout all tie `245` (`1098 B`); `attempts >= 30` `if/else` `270` (`1098 B`); `size +=
// 0x1000000` `273` (`1098 B`); brace-initialized memory-status struct `285` (`1098 B`, breaks `0x155e50`/`0x156710`/
// `0x156810`); shared 4-element audio arrays with ternary count `286` (`1055 B`). Screened with `/arch:SSE` on this
// file (4, restored): 4-stage return-on-success on 245 `235` (`1103 B`); on `function_80e14` base, `format = 10` passed
// to all three sites `295` (`1077 B, +0x15`), aggregate-zeroed memory-status struct plus duplicate field zero `300`
// (`1077 B`, breaks `0x155e50`/`0x156710`/`0x156810`), and `texture` before `unknown54` `302` (`1079 B, +0x15`). Body
// and flags unchanged at 245.
// M3 lane GC r99 (19 untried compiled in-place fast trials + 1 restored `/arch:SSE` diagnostic across 2 batches; all 13
// non-caveat matched peers MATCH every run, 0 caveats on 0x156090; control 245 at 1098/1098 B, +0x2, fr=0x3c; body and
// flags unchanged): in place on 245 (19): `dword size`, ternary elapsed clamp inside `timing_ticks_to_seconds`,
// element-wise surround/stereo array fills (bins first or volumes first), `width * height * function_1358c0(...) / 8`,
// `s_bink_globals *` local, and testing `g_4e9188.flags & 4` all tie `245` (`1098 B`); shared `s_bink_sound_settings *`
// pointer and reusing a texture pointer local through `g_55ece8.texture` both score `246` (`1098 B`); `s_bink_movie *`
// local hoisted for the audio calls `253` (`1076 B`); reversed admission guard `!(flags & 0x100) && !function_163870()`
// `254` (`1098 B`); `large` declared at admission `255` (`1098 B`); wrapping only the texture protection block in
// `if (g_4e9188.texture)` ahead of the failure check `260` (`1083 B`); post-increment `if (attempts++ < 30)` `264`
// (`1098 B`); `if (large) size = 0x1400000;` `273` (`1098 B`); 3-way `if/else if/else` for `unknown03` `279` (`1098 B`);
// uninitialized `block` with `else block = NULL;` `285` (`1098 B`); allocating directly into `g_4e9188.permanent_memory`
// `290` (`1109 B, fr=0x34`); combining protect-only `if`, post-increment attempts, and hoisted `movie` `299` (`1062 B`).
// Restored `/arch:SSE` diagnostic with `function_80e14`, `function_163870()`, interleaved surround, and protect-only
// texture `if` scores `293` (`1085 B, +0x15, fr=0x40`). Body and flags unchanged at 245.
// M3 lane 15 r234 (fast screens, the file's matched peers MATCH each run; control 245): frame reading. Retail's 0x40
// frame is ours plus one 4-byte cell: retail packs the retry count alone at +0x4, then a cell at +0x8 made by `large`
// held as a dword (flags & 0x100, kept in memory), which the texture data and the stereo volumes join; a 16-byte cell
// at +0x10 made by `start` (with the stereo bins, the first clock's zero pair and the surround volumes); a 32-byte cell
// at +0x20 (the loop clock's pair, the surround bins, the memory status). `start` packs ahead of the stereo bins only
// with 4 counted references, which the header's clock reader (a zeroed result assigned from the raw counter) gives by
// merging its zero pair with start (start's high half then sits in that pair, as in retail). Left: `large` has to lose
// its register to start's low half (retail: size EBP, block ESI, start low EDI, large in memory). Forms: dword large
// with `(large | 0x40) << 16` 260 (retail's +0x10/+0x20 cells, large in EDI); that with `block` defined after the first
// clock read 287; with the texture outputs zeroed at their declaration 261 (1104 B); the existing retry helper with
// dword large 314 (1070 B, the loop unrotated as retail's; 313 with /arch:SSE as a diagnostic); dword large with both
// clock reads through the header's reader 259. Body unchanged.
// M3 lane 15 r238 (reduced-image screens with 0x163870, 0x155e50, 0x1565e0 and 0x156620, all MATCH each run; control
// 245). The admission query read into a `bool loading` local 244; that local also holding the second query, with the
// skip flag started true and cleared under it, 244 (both tests then retail's `cmp al, bl` and the head retail's up to
// the frame size); the skip flag as `!loading` 279; the 244 form with the block cleared after the start clock 257, with
// the size as a ternary on the 0x100 mask 276. Body unchanged.
// M3 lane GA r172 (11 compiled untried in-place fast trials on the 245 base with all 17 non-caveat matched peers
// 0x155e50, 0x155f60, 0x1565e0, 0x156560, 0x1566c0, 0x156620, 0x156690, 0x156710, 0x156810, 0x156ab0, 0x1568d0,
// 0x155f80, 0x156040, 0x163870, 0x2148b0, 0x12d2f0 and 0x12c600 MATCH every run, 0 caveats on 0x156090; control 245
// at 1098/1098 B, +0x2, fr=0x3c; body and flags unchanged): chained material 1.0f + chained bitmap NONE stores and
// `(real)timing_ticks_to_seconds(elapsed) >= 0.1f` tie 245 (`1098 B`, same code); `(bool)((flags >> 8) & 1)` +
// `open_flags` 240 (`1098 B`, -5 under keep bar); shared bottom `goto fail` cleanup 241 (`1098 B`, -4 under bar and
// match-only); `open_flags` + `short format = 10` + `texture` ahead of `unknown54` 242 (`1100 B`); `open_flags` +
// positive movie `if/else` 243 (`1106 B`); positive nested `if (block)` + `if (g_4e9188.movie)` (keeping texture early
// returns) 231 (`1104 B`, NOT kept: swapped `if/else` and longer than retail's `1098 B`); `open_flags` + literal 10 in
// `function_1358c0` + chained stores 253 (`1085 B`); `open_flags` without sound-interface local 256 (`1108 B`); literal
// 10 in `function_1358c0` alone 260 (`1083 B`); `g_4e9188.permanent_memory_size` inside retry call 297 (`1117 B,
// fr=0x34`). Still blocked by `/arch:SSE`, frame `0x3c` vs `0x40`, and the two entry `ebx` stores. Body unchanged at 245.
// M3 lane AO r18 (reduced-image screens with 0x155e50, 0x1565e0, 0x1566c0, 0x156620 and 0x1568d0 MATCH each run;
// control 245). Retail keeps `flags & 0x100` as a dword in a frame cell, builds the size branchless from it, holds the
// size in EBP and the block in ESI. Forms: the attempt counter declared at the top with the block 261; that and the
// texture data zeroed at the top 293 (1107 B); the texture size zeroed at the top 291 (1107 B); the first gate's
// result compared `== false` 245 (same code); include/unknown_080e10.h's function_80e14 for the retry loop on this
// body 298 (1084 B); `dword large = flags & 0x100` 275 (1102 B); no `large` local, the mask written at both uses 260;
// the size set by an `if` over a default 273. Body unchanged.
// M3 lane 1 r261 (fast screens in a file of its own with /arch:SSE, the allowed move, screened only; 0x155e50, 0x1565e0,
// 0x1566c0, 0x156620 and 0x1568d0 MATCH each run; in place unchanged at 245). Lane GA's function_80e14 lead rebuilt:
// 294 at 1087 B (first +0x15). On it: the copy flags stored through a 32-bit-wide bit-field view of the member 294
// (same code: a plain immediate store, so `mov edx, 3` is not a bit-field store); the surround bins and volumes as
// one pair of four-element arrays at function scope shared by both arms 320 (1067 B, first +0x2); the second
// loading query through the existing 0x163870 294 (same code); the texture outputs declared data first 294 (same
// code); the copy flags stored ahead of the width and height 293; a dword `large = flags & 0x100` for the size
// conditional and the movie open 279 (1100 B). None matches, so the file is as it was. Body unchanged.
// M3 lane 16 r287 (fast screens in place with 0x155e50, 0x1565e0, 0x1566c0, 0x156620, 0x1568d0, 0x163870, 0x12d2f0 and
// 0x12c600, all MATCH each run; control 245 at 1098 B). The size by arithmetic with the `bool large` kept for the movie
// open: `((flags & 0x100) | 0x40) << 16` 277, `0x400000 | ((flags & 0x100) << 16)` 277 and `0x400000 + ((flags & 0x100)
// << 16)` 277, one code for the three (retail's and / or 0x40 / shl 16 with the size stored ahead of the two zero
// stores, but the bool is then computed apart by shr / and and kept as a byte); a megabyte count `large ? 20 : 4`
// shifted left by 20, 269; the count as `4 + ((flags & 0x100) >> 4)` 253; a signed dword mask with `0x400000 + (large
// << 16)` used for the size and the movie open 270. Body unchanged.
// M3 lane 1 r264 (fast screens in place with 0x155e50, 0x1565e0, 0x1566c0, 0x156620 and 0x1568d0, all MATCH each run;
// control 245 at 1098 B). The two admission tests as one guard 245; the material's first dword store after the clear
// dropped 251 (retail keeps it); the movie's size read through the movie field cast at each use, no movie local, 245;
// the page count tested ahead of the size 245; the block typed `byte *` 245 (the same code each but the second).
// Body unchanged.
// M3 lane GA r175 (12 untried compiled in-place fast trials with all 16 non-caveat matched peers 0x155e50, 0x155f60,
// 0x1565e0, 0x156560, 0x1566c0, 0x156620, 0x156690, 0x156710, 0x156810, 0x156ab0, 0x1568d0, 0x156040, 0x163870,
// 0x12d2f0 and 0x12c600 MATCH every run, 0 caveats on 0x156090; control 245 at 1098/1098 B, +0x2, fr=0x3c; body and
// flags unchanged): on 245, combining `if (large)` open flags with `copy_flags` first and bitmap dimensions in the
// size product, a `for`/`else` retry without `continue`, a two-use texture pointer local, a two-site forced-inline
// protect-and-status helper, an admission `allowed` bool, or a `surround` bool local all score `240` (`1098 B`, -5
// under keep bar); with movie width/height passed to `function_23e340` `241` (`1100 B`); with existing
// `function_80e13` `251` (`1106 B`); a two-site forced-inline audio-channel helper alone `257` (`1082 B`); open-flags
// ternary driving `size` `258` (`1102 B`); direct mask-selected `size` with `if (large)` open flags `273` (`1098 B`);
// unrotated `timed_out` retry loop `306` (`1077 B`). Still blocked by `/arch:SSE`, the two entry `ebx` stores, and
// frame `0x3c` vs `0x40`. Body unchanged at 245.
// M3 lane GA r181 (12 untried compiled fast trials: 8 in place on the 245 base, 4 screened with `/arch:SSE` on this
// file and restored; all 15 non-caveat matched peers 0x155e50, 0x155f60, 0x1565e0, 0x156560, 0x1566c0, 0x156620,
// 0x156690, 0x156710, 0x156810, 0x156ab0, 0x1568d0, 0x156040, 0x163870, 0x12d2f0 and 0x12c600 MATCH every run, 0
// caveats on 0x156090; control 245 at 1098/1098 B, +0x2, fr=0x3c; body and flags unchanged): in place on 245 (8):
// combining `open_flags` (`if (large) open_flags = 0x8002000`) with `short` width/height locals, `short format = 10`
// plus explicit width/height/bits casts, or storing `flag1 = true` ahead of `g_4e6389` all score `240` (`1098 B`, -5
// under keep bar); `open_flags` with positive final texture `if/else` and `g_55ece8` dimensions scores `243`
// (`1106 B`); `0x400000 | (large ? 0x1000000 : 0)` and nested `size`/`page_count` guards with `(real)` timeout cast
// tie `245` (`1098 B`); `open_flags` with `size` passed to the memory-protection call scores `248` (`1098 B`);
// `while (block == NULL)` with break-on-success scores `282` (`1076 B`). Screened with `/arch:SSE` on this file (4,
// restored): `open_flags` with `(real)` timeout cast on 245 scores `241` (`1098 B`); on the `function_80e14` +
// `function_163870()` base, post-`memset` `short` width/height locals alone, with a file-local format/copy-flags pair
// helper, and with a defaulted `bool` parameter on the memory-status helper all score `295` (`1086 B, +0x15`). Body
// and flags unchanged at 245.
// M3 lane GA r186 (20 untried compiled fast trials across 2 batches: 15 in place on the 245 base, 5 screened with
// `/arch:SSE` on this file and restored; all 15/16 non-caveat matched peers 0x155e50, 0x155f60, 0x1565e0, 0x156560,
// 0x1566c0, 0x156620, 0x156690, 0x156710, 0x156810, 0x156ab0, 0x1568d0, 0x156040, 0x163870, 0x12d2f0, 0x12c600 and
// 0x2148b0 MATCH every run, 0 caveats on 0x156090; control 245 at 1098/1098 B, +0x2, fr=0x3c; body and flags
// unchanged): in place on 245 (15): combining `open_flags` (`if (large) open_flags = 0x8002000`) with
// `bool loading = function_2148b0(NULL)` at admission alone or reused with a started-true skip flag scores `239`
// (`1098/1098 B`, -6 under keep bar and match-only call-result local/skip flag, NOT kept; matches retail's `cmp al, bl`
// at one or both calls); with `bool loading = function_2148b0(NULL)` reused as `!loading` `278` (`1098 B`);
// `open_flags` combined with `bool ready = function_163870()` (admission only or reused), function-scope uninit
// `attempts`, `dword size`, ternary clamped elapsed `>= 0.1f`, a typed material struct, or top uninit texture outputs
// with direct movie casts all score `240` (`1098 B`, -5 under keep bar, NOT kept); `open_flags` with shared `goto`
// cleanup (`1098 B`) or positive `if (block)` wrapping the tail (`1106 B`) scores `243`; skipping the NULL store to
// `permanent_memory` ahead of `if (!block)` regresses to `287` on 245 (`1102 B`) and `288` with `open_flags`
// (`1104 B`); `long large = (flags & 0x100) != 0` with `open_flags` `287` (`1107 B, fr=0x44`). Screened with
// `/arch:SSE` on this file (5, restored): `open_flags` + `bool ready = function_163870()` + `(real)` timeout cast on
// 245 scores `241` (`1098 B`); on the `function_80e14` + interleaved surround + per-arm open + positive final texture
// + `texture` before `unknown54` base (`1087 B, +0x15, fr=0x40`), `bool ready = function_163870()`, `g_55ece8` dims in
// size, and `bool loading = function_2148b0(NULL)` with started-true skip flag (both `cmp al, bl` exact) all score
// `294`, and `short format = 10` with `copy_flags = 3` ahead of `height` scores `293`. Body and flags unchanged at 245.
// M3 lane GB r189 (11 valid untried compiled fast trials: 8 in place on the 245 base, 3 screened with `/arch:SSE` on
// this file and restored; all 16 non-caveat matched peers 0x155e50, 0x155f60, 0x1565e0, 0x156560, 0x1566c0, 0x156620,
// 0x156690, 0x156710, 0x156810, 0x156ab0, 0x1568d0, 0x156040, 0x163870, 0x12d2f0, 0x12c600 and 0x2148b0 MATCH every
// run, 0 caveats on 0x156090; control 245 at 1098/1098 B, +0x2, fr=0x3c; body and flags unchanged): in place on 245
// (8): `bink_update_memory_available(bool)` ties `245` (`1098 B`, same code); combining `open_flags` (`if (large)
// open_flags = 0x8002000;`) with `height * width` in a local, `bink_update_memory_available(bool)`, or an
// `s_bink_bitmap *` pointer all score `240` (`1098 B`, -5 under keep bar, NOT kept); `void *block = NULL;` declared
// right before `large` `257` (`1098 B`, `261` with `open_flags`); `open_flags` + a `bool` for `(flags & 0x200) != 0`
// `292` (`1109 B`); `open_flags` + unrotated `do/while (!block)` retry `297` (`1064 B`). Screened with `/arch:SSE` on
// this file (3, restored) on the `function_80e14` + `large_mask` + interleaved surround + per-arm open + positive final
// texture + `texture` before `unknown54` base (`fr=0x40`): `bink_update_memory_available(bool)` `280` (`1100 B, +0x15,
// al=52, mk=45`); a file-local `{ long format; dword copy_flags; }` pair helper after width/height `283` (`1100 B,
// +0x15, al=48, mk=26`), and declared at the top `305` (`1114 B, fr=0x48, al=46`). Body and flags unchanged at 245.
// M3 lane GA r192 (22 untried compiled fast trials across 2 batches: 18 in place on the 245 base, 4 screened with
// `/arch:SSE` on this file and restored; all 16 non-caveat matched peers 0x155e50, 0x155f60, 0x1565e0, 0x156560,
// 0x1566c0, 0x156620, 0x156690, 0x156710, 0x156810, 0x156ab0, 0x1568d0, 0x156040, 0x163870, 0x12d2f0, 0x12c600 and
// 0x2148b0 MATCH every run, 0 caveats on 0x156090; control 245 at 1098/1098 B, +0x2, fr=0x3c; body and flags
// unchanged): in place on 245 (18): storing `g_55ece8.texture` ahead of `unknown54` alone `243` (`1098 B`, -2 under
// keep bar and store order, NOT kept; with `open_flags` `242` at `1100 B`); `open_flags` (`if (large) open_flags =
// 0x8002000;`) combined with `volumes` declared ahead of `bins`, element-wise `volumes` ahead of `bins`,
// `g_55ece8.texture` stored ahead of all three `NONE` fields, `copy_flags = 3` stored between `width` and `height`,
// checking and passing `g_4e9188.permanent_memory` instead of `block`, `height * function_1358c0(...) * width / 8`, or
// testing `g_4e9188.flags & 4` all score `240` (`1098 B`, -5 under keep bar, NOT kept); on 245 without `open_flags`,
// `volumes` declared ahead of `bins`, `g_55ece8.texture` ahead of all three `NONE` fields, ascending material `1.0f`
// stores with dword 0 first, `copy_flags = 3` between `width` and `height`, checking and passing
// `g_4e9188.permanent_memory`, and storing `&g_55ece8` into `material[0xc]` ahead of the bitmap fields all tie `245`
// (`1098 B`); `open_flags` with a 2-element stereo volume loop or with only the texture-protection block wrapped in
// `if (g_4e9188.texture)` `253` each (`1085 B`); stereo volume loop alone `260` (`1083 B`). Screened with `/arch:SSE`
// on this file (4, restored): clean `function_163870()` + `function_80e14` + `copy_flags = 3` between `width` and
// `height` + `g_55ece8` dimensions + `long format = 10`, the same with a `copy_flags` local or with the `size` local
// passed to `function_80e14` all score `293` (`1087 B, +0x15, fr=0x40`, tail registers `dx`/`si` exact while `0xa`
// stays immediate), and 4-site `goto fail` scores `301` (`1079 B, +0x15, fr=0x40`). Body and flags unchanged at 245.
// F659. Retail saves the full 0x100 mask at entry ESP minus 0x38 across retries, then
// reuses it for stereo volumes and texture data. One store of the selected open result
// with a Boolean, saved mask or direct bit test 249/289/278. Direct with function_80e13
// 274 (frame 0x40), also clearing the block only on rejected size or pages 294.
// With function_80e14 and the same three tests, local size 293/285/286, stored size
// 293/283/294. The last gets size in EBP, block in ESI, low clock in EDI and the mask
// at +0x18 for open. Still missing both entry zero stores at status +0x18 and loop pad.
// One flags value raised at open with local size and Boolean or stored size and direct
// test 287 each. Publishing the block directly leaves 294/287/283 for direct result,
// raised flags or saved mask. With the 0x40 frame, common cleanup for the texture checks
// alone or also open 295 each, separate protection and completion tests 308. Original
// loop with common cleanup for open and both texture checks 231 (1104 B), selecting
// the open result 258. NOT kept: 231 rearranges the branches and grows by six bytes.
// M3 lane 13 r259 (fast screens with 0x155e50, 0x1565e0, 0x1566c0, 0x156620, 0x1568d0 and 0x163870 or 0x1358c0, MATCH
// each run; control 245 at 1098 B, +0x2). In place: the memory-status helper returning the kilobytes to its one store
// 245 (same code); the retry count a `short` 267, a `dword` 246; the second clock reading named and the elapsed time
// as `now < start ? 0 : now - start` 292 (1105 B); `dword large = flags & 0x100` with the size local passed to the
// first protect call 245 (aligned 107 against 140); the bitmap's format stored ahead of the texture call and passed
// to it 244 (a moved store, NOT kept). With /arch:SSE on this file (the allowed move, screened only) the
// function_80e14 lead with one loading result, the skip flag, the mask tests, interleaved surround stores and a
// returned format and copy-flags pair reads 294 at 1087 B, aligned 13; left there are the two entry stores, the zero
// register's place, the loop pad, and 10 / height in ESI / DI for EBP / SI. The mask as a named dword instead 280,
// with the pair 283 (1100 B: the mask takes EBP and the size goes to memory, the reverse of retail).
// Reading: 10 and 3 held in registers and two dead zeros at the entry would fit two output values cleared at the top
// and filled by an expanded call. Tried on the lead, both cleared at the top: filled through pointers, through
// references, by a switch on a constant kind, by an ordinary function in another file expanded at link time, as two
// one-value records (with initialisers or constructors) 294 each, aligned 17 (10 and 3 fold, the zeros vanish); a
// cleared pair assigned from a returned pair, in this file or another, 294, aligned 13 (the zeros vanish). When that
// call stays out of line (diagnostic) both zeros stay, at the values' own homes, 173 (1119 B). A 28-byte record with
// its last dword cleared at the top 294; returned whole from a helper in either file 315 (1119 or 1120 B: it is
// copied by rep movs); passed by value or copied to a second one 294; its last dword cleared through a loop index 282
// (1099 B). Body unchanged.
// M3 lane 15 r252 (fast screens with this file's fifteen other functions and 0x163870, 0x12d2f0, 0x12c600 and
// 0x2148b0; control 245 at 1098 / 1098 B, +0x2; body and flags unchanged at 245). Retail's listing read first; the
// body written again from it is the earlier rounds' lead (the shared retry function_80e14, one loading result,
// the skip flag, `(flags & 0x100) ? 0x1400000 : 0x400000`, `if (flags & 0x100)` around a per-arm open,
// interleaved surround stores, the success path inside a positive last texture test, the texture stored between
// unknown28 and unknown54, a returned format and copy-flags pair). It needs /arch:SSE, so it was screened as the
// allowed move would build it (this file carrying /arch:SSE for the screens only, restored; under that 0x1565a0
// and 0x155ed0 read 12 and 7, the other peers MATCH): 294 at 1087 B. Main 245, the rewrite 294 as it stood. Cause
// of its first differing row (+0x15, `push ebx` and the early `xor ebx, ebx`): retail's two entry stores of zero,
// which land at +0x18 of the 0x20-byte slot that the memory status shares. New this round: what keeps such stores.
// A 28-byte list record (six values and a count that its constructor clears) declared twice at the top, on the
// rewrite:
//   unused 294 (the stores vanish); the constructor also clearing `count` values 294; with a count-clearing
//   destructor, in a block, in a one-caller inline function or at function scope, 294 each; as unnamed
//   temporaries read once, bound to a reference parameter or returned by a getter 294 each, passed by value 395
//   (1177 B, copied by rep movs); the clear followed by a write barrier intrinsic 296;
//   each in its own block, or in an inline function called twice, with `if (list.count > 0)` passing its values
//   to function_3e2630 right behind the declaration 294 (the test folds and the stores vanish with the scope);
//   the same as a loop `for (i = 0; i < list.count; i++)` 282 (1099 B: no stores, and 0x1358c0 is then expanded
//   in the tail);
//   both at function scope with that test 258 (1113 B, frame 0x78): the test folds away, both zero stores stay
//   and `xor ebx, ebx` moves up as in retail, but each record keeps its own 28 bytes for the whole function (with
//   only one record tested 274, frame 0x5c: only that one keeps its store);
//   both in one block that also holds the memory-status call 91 (1104 B, frame 0x68: both stores stay; 85
//   differing rows, all of them frame offsets except the tail named below).
// So a store to a record whose address went to a call that folded away survives only while a real call can still
// follow inside the record's scope, and the record then cannot share the status slot. Retail's two stores hit one
// address inside that slot, so its two records sit in sibling scopes that end before the status call, and their
// stores survive all the same. Diagnostic (NOT kept: a volatile member is not an allowed form): two sibling
// blocks at the top, each declaring one such record whose count is volatile, 7 at 1098 / 1098 B, first difference
// +0x2da: the frame, every stack home, the zero register, the entry order and the loop pad are retail's and only
// the tail's two registers differ (10 in ESI and the height in DI where retail has EBP and SI). On that diagnostic
// the size product reading the bitmap's own dimensions 7, the format passed to the size query from the pair 7,
// both 7 (same code). Register ranking there: the 10 is referenced in two blocks (36 each, less 1 for the block it
// only lives through) and ranks 71 against 36 for the height and for the width, each referenced in one block; it
// is coloured first and takes ESI, the height then EDI. Retail's order is the reverse (the height takes ESI, the
// 10 is left with EBP since EDI is busy with the fill), which would fit a 10 referenced in one block only: equal
// 36s go to the later candidate. All NOT kept: nothing in this file as it is flagged beats 245, the records are
// unused objects (redundant statements), and the move is kept only with a match. Left for a match: a plain form
// of two sibling-scope 28-byte records whose single zero store the compiler cannot remove, and the 10's ranking.
// M3 lane GB r199 (12 untried compiled fast trials: 10 in place on the 245 base, 2 screened with /arch:SSE on this
// file and restored; all 17 matched peers 0x155e50, 0x155f60, 0x1565e0, 0x156560, 0x1566c0, 0x156620, 0x156690,
// 0x156710, 0x156810, 0x156ab0, 0x1568d0, 0x156040, 0x163870, 0x12d2f0, 0x12c600, 0x2148b0 and 0x1358c0 MATCH every
// run, 0 caveats on 0x156090; control 245 at 1098/1098 B, +0x2; body and flags unchanged): in place on 245 (10):
// the push-buffer member calls, chained NONE stores on g_55ece8, chained zero stores on permanent_memory, a 4-use
// 1.0f const local, an 8-use byte pointer to g_4e9188.material, pre-increment attempts, and 0x400000 + (large ?
// 0x1000000 : 0) all tie 245 (1098 B, same code); (large ? 0x140 : 0x40) << 16 262 (1098 B); ((flags & 0x100) |
// 0x40) << 16 keeping bool large 277 (1098 B); if-raised open_flags with the push-buffer member calls, chained NONE
// stores and material pointer 240 (1098 B, -5 under bar, NOT kept). Screened with /arch:SSE on this file (2,
// restored) on the function_80e14 + function_163870() + interleaved surround + per-arm open + positive final texture
// base: with chained NONE stores and material pointer 296 (1085 B, +0x15, al=25), plus height-before-width and
// chained zero stores 296 (1085 B, +0x15, al=28). Body and flags unchanged at 245.
// M3 lane GB r201 (37 untried compiled fast trials across 3 batches: 15 in place on the 245 base, 22 screened with
// /arch:SSE on this file and restored; all 17 matched peers 0x155e50, 0x155f60, 0x1565e0, 0x156560, 0x1566c0,
// 0x156620, 0x156690, 0x156710, 0x156810, 0x156ab0, 0x1568d0, 0x156040, 0x163870, 0x12d2f0, 0x12c600, 0x2148b0 and
// 0x1358c0 MATCH every run, 0 caveats on 0x156090; control 245 at 1098/1098 B, +0x2, fr=0x3c; body and flags
// unchanged): in place on 245 (15): if-raised open_flags combined with ternary unknown03, s_bink_globals pointer,
// byte *block, pre-surround texture outputs, function_80e13 at elapsed only, page_count tested before size, while
// retry if/else without continue, element-wise surround and stereo arrays, 0x400000 + (large ? 0x1000000 : 0), or
// long tail width/height locals all score 240 (1098/1098 B, -5 under keep bar, NOT kept); open_flags with
// s_bink_sound_settings pointer 248, block after admission 251, function_80e13 at start only 251 (1106 B), hoisted
// s_bink_movie pointer 252 (1078 B), and reading back permanent_memory_size at guard and alloc 276 (1108 B, fr=0x34).
// Screened with /arch:SSE on this file (22, restored) on the function_80e14 + function_2148b0 loading/skippable +
// interleaved surround + per-arm open + positive final texture + file-local format/copy-flags pair base (294 at
// 1087 B, +0x15, fr=0x40, al=15, mk=8): all non-volatile 28-byte entry +0x18 zeroing forms were dead-store-eliminated
// (4-byte memset twice, 4-byte memcpy from static zero twice, inline ctor+dtor, 16-bit bitfields twice, union zero,
// and pointer-cast zero twice all tie 294; 1-trip and 2-trip indexed loops 282 at 1099 B only by inlining 0x1358c0;
// diagnostic barrier between the two stores 296 at +0x3, DSE'd). On the tail 0xa/height register pair (ESI/DI vs
// retail EBP/SI): short height/width locals after clear 295 (1086 B), height before clear 294, swapped pair fields
// 294, g_55ece8 dims in size 294, function_163870 directly 294, uninitialized pair at top 294, inline helper writing
// copy_flags via out-pointer 294 (folds 0xa, height -> SI), short format with/without pad 273/285 (1098 B, 0xa stays
// ESI or stack), and calling the pair helper before surround / movie open / sound check 266 (1088 B) / 238 (1098 B) /
// 236 (1098 B, still keeping 0xa in ESI). Still blocked by /arch:SSE, the two entry ebx stores at +0x18 of the
// memory-status slot, and 0xa/height coloring (EBP/SI). Body and flags unchanged at 245.
// M3 lane 15 r253 (88 compiled fast screens on a copy of the tree, beside this file's fifteen other functions and
// 0x163870, 0x12d2f0, 0x12c600 and 0x2148b0; control 245 at 1098 / 1098 B, +0x2; body and flags unchanged at 245).
// Main 245; the rewrite (r252's, screened with /arch:SSE as the allowed move would build it) 294 at 1087 B, and no
// allowed form of it read lower; cause of its first differing row (+0x15): retail's two entry stores of zero to one
// frame dword, which no plain form found keeps. Everything below NOT kept.
// Entry stores, on the rewrite. r252's two diagnostic records (volatile count) declared side by side at function
// scope, without blocks, also read 7 at 1098 B, +0x2da: both zero stores land on the dword at +0x18 of the slot the
// memory status uses. So sibling scopes are not needed: records nothing reads are packed by where they are live.
// What could keep the store, with the list record declared twice at the top:
//   its address given to an empty function of this file 294 (call and stores vanish); an unused getter called on
//   it 309 (1114 B, the calls stay);
//   memcpy from its values to g_4e9148 sized by its count, or with size 0, 304 (1113 B) each: both zero stores stay
//   on the shared dword and the frame is retail's 0x40, but the copy's register setup stays too (ESI and EDI saved
//   early, `xor ecx, ecx`, `lea esi`, `mov edi`); a zero-size memset of a global behind two escaped records 64 at
//   1098 B, which is no lead (no record stores; leftover setup makes up the length); memcmp against it in a
//   condition 318 (1065 B);
//   a destructor clearing `count` values, a clear() member, a float member cleared, a dead SSE load of the count
//   (294 at 1098 B with an aligned frame), memcpy under the count test, memcpy to a dead copy, memset of the values
//   before or after the count store or of the whole record, strlen or memcmp readers with an unused result, element
//   types with a constructor or destructor of their own: 294 each (same code, the stores vanish);
//   self-assignment, a copy to a second record, by value to an empty inline function, unnamed temporaries by value,
//   returned by value from an inline helper and dropped or kept, one assigned to the other: 294 each;
//   an empty `__asm` block behind them, at function scope or in two blocks, 294; a record of three 64-bit values
//   and a count 294; `__asm nop` behind them 281 and `__asm int 3` under a test 286 (the parameters go to the stack,
//   still no stores); escaped in sibling blocks, with or without a zero-size memset of their own values, 294.
// A helper that returns the record by value:
//   plain record (no constructor), the count cleared in an `inline` or `__forceinline` helper, two results kept or
//   dropped, 294 each (the stores vanish). With one value of each result really read (diagnostic) 367 (1162 B, frame
//   0x68), with the two counts summed into a global (diagnostic) 350 (1146 B): the helper's own record is ONE
//   28-byte frame object for both expansions, and its count is stored twice from the zero register at one address,
//   ahead of each `rep movs` copy. That is retail's picture (one address, +0x18, two stores, zero register) if the
//   copies went and the stores stayed; but every form whose copies are dead loses the stores too: the helper
//   returning the address of, or a reference to, its own record; an empty user copy constructor (returned directly
//   or through an explicit copy); an empty user assignment; the result overwritten by a second result; the result
//   passed by value to an empty inline function: 294 each.
//   a two-member plain record {maximum, count} returned by a `__forceinline` helper: unused 294; with the two
//   maximums compared into a global (diagnostic) 312 (1115 B): the unused count's store stays for each result, on
//   one shared dword, but as `xor reg, reg` / `mov [slot], reg`, and the two 6s are loaded and compared, not folded.
//   The same without a helper (members assigned in place, 8 or 28 bytes, or a constructor) folds whole: 272 at
//   1098 B (the compare becomes a constant store).
//   the clock reader's shape at the top (`__int64 probe = 0;` then assigned from the reader, unused) 289 at 1098 B,
//   frame 0x48: the reader's instruction stays and only the result's high half is stored; an asm-bodied helper with
//   no instructions called from a helper that owns the record, or that empty block inside the owner, 294.
// Tail (the 10 against the height), on the function-scope diagnostic (7). The register trace has the 10 as a value
// defined at the texture call: definition and push 4 x 9, less 1 for the block it only lives through, two uses in
// the bitmap block 4 x 9, 71 in all, against 36 for the height and for the width. Retail needs the 10 at 36 or less.
//   the pair read at the very top 304, behind the early returns 294, ahead of the retry 274 (1112 B and frame 0x48
//   each: both values get stack homes), ahead of the movie open 161 (1100 B);
//   literal 10 at the texture call with the pair's member for the bitmap 7 (same code); the size query's argument
//   from the pair 7 (same code); literal 10 for the bitmap's format with the member at the call 56 (1103 B), with a
//   literal at the call as well 101 (1108 B), all three literal 94 (the query folds), literal store and query 96
//   (1088 B); a second pair read in the bitmap block 90 (1110 B) with either query argument; the pair with a third
//   member 94 or 105, with four 118, with six 138 (returned through memory, the format gets a frame home); the
//   pair's members assigned one by one 7 (same code).
//   all literal, no pair (10 at the call and for the bitmap's format, the query reading the stored field, 3 stored
//   directly) 90 at 1098 B, +0x2ac: neither constant takes a register (`push 0xa`, the 3 stored as an immediate).
//   Diagnostic on that form: one more store of 10, to a volatile local ahead of the texture call, gives
//   `mov ebp, 0xa` / `push ebp` and the height in SI (62, 1101 B); one more store of 3 as well gives the whole of
//   retail's tail (`mov edx, 3`, EBP, SI, `mov ecx, ebp`, the 16-bit format store from BP) apart from the two added
//   store instructions (101, 1106 B). So retail's 10 and 3 are plain constants that each had one more store when
//   registers were assigned than its code shows: a constant takes a register from its second store or register
//   load on, pushes, compares and the 16-bit store weigh nothing. Traced on that diagnostic the 10 ranks 15 (four
//   references, coloured last of its range, only EBP left) and the 3 ranks 14 (EDX), under the height's 36 (ESI).
//   The returned pair only imitates this for the 3.
//   Looking for a store that goes away after registers are assigned: the 3 stored at the end of both surround arms
//   92 (the two are joined into one store before registers are assigned; immediate), those two and the store
//   behind the height 67 (1105 B, two stores from EDX); the 3 and the 10 also stored into the two records' values
//   90 (same code as the all-literal form: plain stores to a record nothing reads go early); everything behind
//   the surround calls written out in both arms 140 (1086 B: the two copies are joined before registers are
//   assigned, both constants stay immediates, and the arms' second call setups are joined too), written out in
//   both arms up to the first texture test only 231 (1188 B, the copies stay apart).
// Reading, not shown: one source form may give all four leftovers, frame objects that take two zeros at the entry
// and later a 10 and a 3, where the zeros stay and the two later stores weigh on the registers and then go.
// Left for a match: that form, or a plain store of each constant that leaves no instruction.
// @retail 0x156090
void function_156090(char const *name, dword flags)
{
	void *block = NULL;

	bink_update_memory_available();

	if (!g_4e9188.initialized)
		return;
	if (!function_163870() && !(flags & 0x100))
		return;

	g_4e9188.finished = false;
	if (flags & 0x200)
	{
		g_4e9188.unknown03 = false;
	}
	else
	{
		g_4e9188.unknown03 = function_163870();
	}

	bool large = (flags & 0x100) != 0;
	long size = large ? 0x1400000 : 0x400000;

	g_4e9188.permanent_memory_size = size;
	g_4e9188.permanent_memory_used = 0;
	g_4e9188.permanent_memory = NULL;

	__int64 start = bink_read_tsc();

	if (size > 0 && g_4e6464->page_count > 0)
	{
		long attempts = 0;

		while (!(block = (void *)function_12d2f0(size, 0, 0, (long)function_1566c0)))
		{
			if (attempts < 30)
			{
				attempts++;
				function_12c600();
				continue;
			}

			__int64 elapsed = bink_read_tsc() - start;
			if (elapsed < 0)
				elapsed = 0;
			if (!(timing_ticks_to_seconds(elapsed) < 0.1f))
				break;
			D3DDevice_KickPushBuffer();
			D3DDevice_IsBusy();
			SwitchToThread();
		}
	}

	g_4e9188.permanent_memory = (byte *)block;
	if (!block)
	{
		function_1565e0();
		return;
	}

	XPhysicalProtect(block, g_4e9188.permanent_memory_size, PAGE_READONLY);
	function_155e50();
	void *direct_sound = g_51ebe4->direct_sound;
	if (direct_sound)
	{
		function_155e50();
		function_3e0450(function_3e3c90, direct_sound);
		function_155e50();
	}

	g_4e9188.movie = function_3e0af0(name, large ? 0x8002000 : 0);
	function_155e50();
	if (!g_4e9188.movie)
	{
		function_1565e0();
		return;
	}

	if (g_51ebe4->surround)
	{
		dword bins[4] = { 0, 1, 4, 5 };
		long volumes[4] = { 0x8000, 0x8000, 0x5472, 0x5472 };

		function_3e2630(g_4e9188.movie, 0, bins, 4);
		function_3e2680(g_4e9188.movie, 0, bins, volumes, 4);
	}
	else
	{
		dword bins[2] = { 0, 1 };
		long volumes[2] = { 0x8000, 0x8000 };

		function_3e2630(g_4e9188.movie, 0, bins, 2);
		function_3e2680(g_4e9188.movie, 0, bins, volumes, 2);
	}

	s_bink_movie *movie = (s_bink_movie *)g_4e9188.movie;
	long texture_size;
	void *texture_data;

	g_4e9188.width = (short)movie->width;
	g_4e9188.height = (short)movie->height;
	g_4e9188.copy_flags = 3;
	g_4e9188.texture = function_23e340(g_4e9188.width, g_4e9188.height, 10, function_156620, &texture_size, &texture_data,
		(struct D3DTexture *)g_4e9188.texture_header);
	if (!g_4e9188.texture)
	{
		function_1565e0();
		return;
	}

	function_155e50();
	XPhysicalProtect(texture_data, texture_size, PAGE_READWRITE | PAGE_WRITECOMBINE);
	function_155e50();
	if (!g_4e9188.texture)
	{
		function_1565e0();
		return;
	}

	memset(g_4e9188.material, 0, sizeof(g_4e9188.material));
	((real *)g_4e9188.material)[0x10] = 1.0f;
	((real *)g_4e9188.material)[0x11] = 1.0f;
	((real *)g_4e9188.material)[0xa] = 1.0f;
	((real *)g_4e9188.material)[0xb] = 1.0f;
	((long *)g_4e9188.material)[0] = 0;
	g_4e9188.material[0x96] = 0;
	*(short *)&g_4e9188.material[0x94] = 7;

	g_55ece8.signature = 'bitm';
	g_55ece8.width = g_4e9188.width;
	g_55ece8.height = g_4e9188.height;
	g_55ece8.depth = 1;
	g_55ece8.unknown0a = 0;
	g_55ece8.format = 10;
	g_55ece8.flags = 0x10;
	g_55ece8.size = function_1358c0(g_55ece8.format) * g_4e9188.height * g_4e9188.width / 8;
	g_55ece8.unknown4c = NONE;
	g_55ece8.unknown28 = NONE;
	g_55ece8.unknown54 = NONE;
	g_55ece8.texture = g_4e9188.texture;
	*(s_bink_bitmap **)&g_4e9188.material[0xc] = &g_55ece8;
	g_4e9188.flags = flags;
	if (flags & 4)
	{
		function_155e50();
		function_155e50();
	}
	function_1568d0();
	g_4e6389 = 0;
	g_4e9188.flag1 = true;
	g_4e6388 = 1;
}
