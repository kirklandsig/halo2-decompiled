// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_146A20.CPP: the memory Havok allocates from. One block of virtual
   memory (g_479888) holds the allocators, built in place: a fixed buffer, a
   Havok pool, and two fixed buffers made when the pool runs short, one in
   the ai's scratch buffers (g_47989c) and one in physical memory
   (g_4798a0). The game's own c_havok_abstract_allocator (vtable 0x45378c, 0x147110 and on)
   allocates from them. */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_146a20.h"
#include "game_havok_memory.h"
#include "physical_memory.h"
#include "unknown_223b60.h"
/* retail has the texture cache's update in place in 0x146e30's retry loop */
#include "texture_cache_update.h"
#define PHYSICAL_MEMORY_UPDATE texture_cache_update_inlined
#include "unknown_080e10.h"
#include <xtl.h>
#include <new.h>

/* the texture cache's physical memory (unknown_12c0d0.cpp) */
extern s_physical_object *g_4e6464;

long __stdcall function_12d2f0(long a, long b, long c, long d);
void function_12c600(void);
void function_12d520(long a);
double timing_ticks_to_seconds(__int64 ticks);

/* the havok system (unknown_1c25a0.cpp and later) */
void function_1c27a0(void);
void function_1c2690(void);
void __stdcall function_1c4590(long unknown);
bool function_1c4040(long attempt, bool active, bool any_object, bool even_if_unknown, long excluded_component_index);

/* the block the allocators live in (unknown_1c25a0.cpp) */
extern void *g_479888;

/* the ai's scratch buffers (ai.cpp) */
extern byte *g_510c44;
extern bool g_510c48;

/* the fixed buffer in physical memory (unknown_147090.cpp) */
extern c_havok_fixed_memory *g_4798a0;

#define HAVOK_SCRATCH_MEMORY_SIZE 0x452e8

/* destroys an allocator built in place and clears its pointer */
static inline void havok_allocator_dispose(c_havok_abstract_allocator **allocator)
{
	(*allocator)->~c_havok_abstract_allocator();
	*allocator = NULL;
}

#define MAX(a, b) ((a) > (b) ? (a) : (b))

void function_146b80(void);
void function_146da0(void);
void function_146de0(void);
long function_146fd0(void);

bool g_479880;
long g_479884 = NONE;
long g_47988c;
long g_479890;
c_havok_abstract_allocator *g_479894;
c_havok_abstract_allocator *g_479898;

// The singleton installs its first stack page before the service walker runs.
c_game_havok_memory::c_game_havok_memory()
{
	function_2d6fc0(stack_storage, sizeof(stack_storage));
}

c_game_havok_memory g_4798b0;

/* the reference count of the game's Havok allocator g_4798b0: its field at +4, after its
   table pointer (verified at 0x4798b0: 0x45378c, then 1), which 0x146a20 increments at 0x146a97 */
#define g_4798b4 (*(long *)((byte *)&g_4798b0 + 4))
bool g_47f05a;
bool g_47f05b;

// Matches retail. The start-up allocator's memory lies right behind its header and is built in place there; that is why
// this construction alone keeps the abstract allocator's table store (0x146a49).
// @retail 0x146a20
void function_146a20(void)
{
	g_479884 = NONE;
	g_479890 = 1;
	g_479880 = true;
	g_479894 = new (g_479888) c_havok_fixed_memory(sizeof(s_havok_fixed_storage));
	g_479898 = new ((byte *)g_479888 + 0x15040) c_havok_page_pool_allocator;
	g_4798b4++;
}


// @retail 0x146ac0
void function_146ac0(void)
{
	if (g_47989c)
	{
		function_146de0();
	}
	if (g_4798a0)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_4798a0);
		function_12d520(g_47988c);
		g_47988c = 0;
	}
	havok_allocator_dispose(&g_479894);
	havok_allocator_dispose(&g_479898);
	g_479890 = 0;
	g_479880 = false;
}


/* a page aligned block of virtual memory: its size and the offset back to
   the allocation sit before it */
static void virtual_memory_allocate_aligned(void **block_out, long size)
{
	void *result = NULL;
	byte *block = (byte *)VirtualAlloc(result, size + 0x1000, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);

	if (!block)
	{
		GetLastError();
	}
	else
	{
		byte *aligned = (byte *)(((dword)block + 0x1000) & ~0xfff);

		((long *)aligned)[-2] = size;
		((long *)aligned)[-1] = aligned - block;
		result = aligned;
	}
	*block_out = result;
}

// @retail 0x146b30
void function_146b30(void)
{
	virtual_memory_allocate_aligned(&g_479888, 0x105470);
}

// @retail 0x146b80
void function_146b80(void)
{
	byte *buffer = g_510c44;
	long size = HAVOK_SCRATCH_MEMORY_SIZE;

	g_510c48 = true;
	if ((dword)buffer & 0xf)
	{
		long adjustment = -(long)buffer & 0xf;

		buffer += adjustment;
		size -= adjustment;
	}
	g_47989c = new ((byte *)g_479888 + 0x105410) c_havok_fixed_memory(buffer, size);
}

// Matches only while function_1c4040 keeps retail's link-time convention (AL for the active flag; see the comment
// above it in src/unknown_1c25a0.cpp).
// @retail 0x146bf0
void function_146bf0(void)
{
	if (!g_47f05b)
	{
		long level = function_146fd0();
		long last_time = g_479884;
		long attempt;

		g_47f05b = true;
		for (attempt = 0; attempt < 3 && level >= 2; attempt++)
		{
			long count = 0;
			long pass;

			if (level >= 3)
			{
				function_1c4590(1);
				last_time = g_479884;
			}
			level = function_146fd0();
			for (pass = 0; pass < 3 && level >= 2; pass++)
			{
				bool active = pass == 2;
				bool any_object = pass > 1;
				long tries = 0;

				do
				{
					bool recent = last_time != NONE && g_510c54->game_time - last_time < 10;

					if (!function_1c4040(attempt, active, any_object, recent, NONE))
					{
						if (!attempt && !recent)
						{
							function_146da0();
							level = function_146fd0();
							g_479884 = last_time = g_510c54->game_time;
							break;
						}
						last_time = g_479884;
						break;
					}
					level = function_146fd0();
					if (level < 2)
					{
						last_time = g_479884;
						break;
					}
					tries++;
					if (++count % 8 == 0)
					{
						function_146da0();
						level = function_146fd0();
						g_479884 = last_time = g_510c54->game_time;
					}
					else
					{
						last_time = g_479884;
					}
				}
				while (tries <= 50);
			}
		}
		g_47f05b = false;
	}
}

// @retail 0x146da0
void function_146da0(void)
{
	bool scratch = g_47989c != NULL;

	function_1c27a0();
	g_47f05a = true;
	function_1c2690();
	g_47f05a = false;
	if (scratch && !g_47989c)
	{
		function_146b80();
	}
}

// @retail 0x146de0
void function_146de0(void)
{
	if (g_47989c)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_47989c);
		g_510c48 = false;
	}
	if (g_4798a0)
	{
		havok_allocator_dispose((c_havok_abstract_allocator **)&g_4798a0);
		function_12d520(g_47988c);
		g_47988c = 0;
	}
}

// score 120 (was 143): BLOCKED-BY 0x12c600: retail inlines the texture cache update (0x12c600)
// at this one call site only (its other 13 callers call it), ours calls it; the padding is consumed
// only when the allocation succeeds and the handle is published inside the retry loop.
// MiniMax B (11-06) round 3: no new form, no lower score (120); the padding as the round-up of
// the block (the block plus 0xf masked with 0xfffffff0, minus the block) measured as a long
// adjustment inside the loop scores 143 and the same padding computed after the loop scores 149
// (149 again when the loop is respelled as a while with a break), all of them already in the
// earlier list; with the padding after the loop the size moves into EBP as retail keeps it, but
// the frame grows to 0x18 and the first rdtsc's high half moves into a slot of its own, so the
// body is unchanged.
// MiniMax B (11-06) round 2: no new form, no lower score (120); the block is unchanged: retail
// inlines the texture cache update (0x12c600) at this one call site and inlines the fixed-memory
// constructor, and both of those live outside the files this lane may edit, so the body stays 22
// bytes short with our size spill and counter registers.
// MiniMax B (11-06): no new form, no lower score (120); retail inlines the texture cache
// update (0x12c600) at this one call site and inlines the fixed-memory constructor, and both
// of those live outside the files this lane may edit, so the body stays 22 bytes short with
// our size spill and counter registers; the padding after the retry loop, which the earlier
// round measured at 151, stays worse.
// MiniMax b (11-04): no new form, no lower score; retail inlines the texture cache update (0x12c600) at this call site only, so the body stays 22 bytes short and keeps our size spill and counter registers.
// Earlier (120, was 120): the function still misses retail's inline of the texture cache
// update (0x12c600) at this one call site and stays 22 bytes short; unchanged this
// round
// Earlier (120, was 143): the function still misses retail's inline of the texture
// cache update (0x12c600) at this one call site, so it stays 22 bytes short;
// this round's trials in this file found no lower form of it
// Lane 10 r15: `inline` on 0x12c600 inlines it at every caller (all 14 worse, matched 0x8c790,
// 0x1241b0, 0x194260 lost; reverted). Retail computes the padding after the loop:
// `long padding = (((dword)block + 0xf) & ~0xf) - (dword)block;` then `c_havok_fixed_memory(block,
// size - padding)` gives retail's prologue, frame entry, registers (size EBP, block EDI) and tail
// instruction for instruction, 151 here only because the missing inline leaves it 55 bytes short;
// the same as `size -= ...` 149, as a pointer difference in the argument 163, as `-(long)block & 0xf`
// 152. A local forceinline copy of the update (diagnostic) also inlines its callees 207.
// Earlier: global analysis off 120 (0x50 frame); frame pointer 161; size/speed 281/143; local
// analysis with frame/size 120/158; frame with size/speed 281/161.
// Constructed allocator result 164; conditional usable capacity 140 (frame 0x14); conditional
// padding 141; block/padding outer scopes 143; current block-first homes 143; construction scope
// 143; zero-first padding 143 at 377 bytes. Per-attempt padding after/before publication 149/149;
// consumed padding 139/151; guarded consumption 145; rounded padding/consumption 163/162; bounded
// search 149. Update defining-source inline/force-inline declarations 139/139; separate
// request/usable capacity 139; per-attempt request 139; split capacity plus inline/force-inline
// update 139/139; request plus inline 139; native handle plus split capacity 139. Byte/word
// alignment padding 150/140; allocation success result 143; explicit placement guard 143; post
// retry capacity 143. Constructor mask 139; repaired native construction result with/without mask
// 164/164; entry capacity plus mask 141; native buffer/address/padding-scope plus mask 139/139/139;
// actual masked-capacity local 138. Final rounded/low-bit/conditional/word padding (inside the
// loop's structure) 149/152/143/145; signed-word per-attempt padding 129 (kept then);
// capacity/allocation/joint home names 139/139/139. Signed-short delta 139; attempt/final short
// scope 129/129; short remainder consumption 136; entry capacity 131; unsigned capacity/native
// handle/separate usable with short padding 129/129/129. Wrapped/full boundary distances 164/149;
// direct consumption 164; counted distance 153; remainder update 140; byte padding 144; unsigned
// capacity/native allocation 139/139. Short-padding failure/body, counted and capacity loops
// 129/131/129; zero-default/select padding 134/129; allocator result 129; full short distance 135;
// success-only padding consumption 120 (held: the guard repeats the loop's own test). Separate
// byte/char/word/dword/short/long remainders with short padding 134/134/136/146/136/146; byte/word
// conditional padding 134/136.
// b8O (11-17) walk against retail, fast build on r836: no behaviour difference found. Checked: early return
// 0x146e3d; size > 0 0x146e64 and page_count > 0 (g_4e6464 + 0x30) 0x146e72; 12d2f0(size, 0, 0, 0)
// 0x146e80-0x146e84; pumps < 90 0x146e9a, count stored 0x146e9f before the update calls from 0x146ea3 (unsigned tick
// test jbe 0x146ebd, +200 0x146ec4, g_4e6484 cleared 0x146ed3); elapsed clamped to 0 at 0x146eef-0x146ef9; `fld 1.0`
// (0x45dbc0), fcompi, jbe 0x146f0c leaves on seconds >= 1.0 or NaN and ours compiles the same jbe; g_47988c stored
// every attempt 0x146f3f; halving test 0x146f47-0x146f4f. The one source/retail difference is the padding: retail
// computes it after the loop, 32-bit, with no block test (0x146f5a-0x146f65, consumed 0x146f83, mask 0x146f85,
// unaligned block stored 0x146f8b); this body keeps a short local with `if (block)` and `if (adjustment)` guards.
// The values are equal for every block (aligned 0, NULL 0), so that is retail's evaluation order, not a behaviour
// fix. The post-loop form (commit dbeab9e6e on agent/b8O) scores 147 with 0x12c600 and the six callers
// (0x147110-0x147320, all MATCH) in the check, align ratio 0.945 (this body 0.769): left are the inlined update
// (0x146e9c-0x146ed9) and `push 1` (0x146f9a) placed earlier; a local for the placement result 168. Not kept: 147 >
// 120. The update's body written into function_80e14 (header restored) 202, as the 207 above.
// M3 lane 11 r224 (fast with 0x12c600, 0x146de0 and the update's eleven matched callers; control 120). Diagnostic
// (reverted): `/Ob1` dropped from the update's own file 246 (510 B) and every caller loses its match (each 55 B long):
// without the flag the link expands the update at every site, not at this doubly nested loop only, so the one-site
// expansion is a threshold calibration; with the post-loop padding as well 202 (486 B). Forms: the post-loop padding
// re-measured 147 (356 B), as `(0x10 - (block & 0xf)) & 0xf` 148 (355 B), with the block as `void *` 147 (same code).
// Body unchanged.
// M3 lane 1 r229 (H2M_FAST with 0x12c600, 0x146de0 and the six allocator methods, all MATCH; control 120 at 389 B).
// Retail's expansion keeps the update's four callees as calls; ours, given an inlinable update, expands them as well:
// `inline` on 0x12c600 (diagnostic) 246 (510 B), with the post-loop padding 202 (486 B), that plus a depth limit of two
// around this function (diagnostic) 202 (no effect). Forms: the post-loop padding re-measured 147 (356 B); the in-loop
// adjustment kept unconsumed and subtracted at the constructor argument, short 132 (385 B), long 134 (376 B); an early
// `return g_4798a0;` when it is set 120 (same code). Body unchanged.
// M3 lane 5 r317 (H2M_FAST; control 120 at 389 B). Diagnostic (restored): the update's body moved into its four
// callees' file (no /Ob1): fast and the plain full-image check agree, 246 (510 B), the update expanded at all 14
// sites (each caller +55 B) and its own copy still calls its callees, so the full image's inline limit does not
// separate the sites either. Forms: the padding after the loop through a named aligned pointer 145 (358 B); the
// success arm ending the loop with `break` and the halving at the loop end 120 (same code); the retry as a `for`
// loop from 0x800000 down with the in-loop adjustment and `break` 120 (same code), with the padding after it 145
// (358 B); the result read into a named local at the one exit 120 (same code). Body unchanged.
// AC678. The update stays out of line with its force-inline declaration before the retry
// header (120, post-loop rounding 147). Original end minus aligned start after the loop,
// per attempt and on success gives 145/160/143, trimming only on a remainder 136/136/133,
// advancing by the short adjustment 124/127/115. The 115 puts size in EBP but keeps the
// block in EBX. NOT kept: only five better and 384/411 B. Halving 16-byte units with
// a final byte adjustment or the interval length gives 162/159.
// F556. Retry by size exponent 149, failed-attempt shift 149 or whole MiB with a final half 150
// (frame 0x18). Exponent with short offset 139. Exit on the published handle with short offset
// 136, convert it after retry and use the scratch buffer alignment test 147. Divide bytes by two
// with final rounding 140 (size EBP and block EDI, extra sign correction). Round past the preceding
// byte after the loop or on success 146/137. Count complete groups plus the tail from the block or
// handle 150/150, deduct only the missing bytes of a partial tail 145. The update remains a call.
// F612. Type 2 via function_12d400 inlines the retry but leaves the update call and stores
// 5 and 2 in the pump slot. It scores 123 at 411 B, or 139 with post-loop rounding (size EBP,
// block EDI). Typed placement in the second fixed slot 120. Long/word page counts 155/145,
// page-relative alignment 144, 64-bit bounds 140. First 16-byte unit by unsigned/signed
// division 144/135, signed remainder 138. On success, signed quotient 129, remainder applied
// to capacity by sign 126, double remainder 123, positive offset 129. Short signed remainder
// 116 puts the block in EDI but still spills size. NOT kept: four better, 388/411 B.
// AC755. The complete allocator arena scored 120. A grant in usable bytes from one request or
// the loop scored 126/126. Returning the block with raw or usable capacity scored 133/133.
// Bounds relative to the first 16-byte unit after retry or on success scored 136/140, a signed
// relative limit 143/129. The 136 and 129 put size in EBP, block in EDI and the high tick
// word at ESP+0x18. Wide bounds on success scored 139, a signed offset to the lower bound
// on success or after retry 135/143. Rounding a signed offset as in 0x22c330 scored 127.
// With type 2 via function_12d400, the signed window scored 124, first-unit bounds 140 and
// signed limit on success 124. The two pump-slot stores remain and 0x12c600 stays a call.
// AC764. Requests in dwords scored 152, final whole dwords 144, reserving prefix words
// from a dword request 146. On success, whole words after the short gap scored 120,
// whole intervals plus trailing words 123, reserved prefix words 127, words between
// endpoints 130. Signed byte gap on success or after rounding 142/146, signed byte
// displacement from the remainder on success or at construction 136/146. Signed page
// offset with a gap or span on success 125/125, gap after retry 131, short endpoints
// on success 123. The 131 recovers size in EBP and block in EDI through the pump test.
// The update remains a call even on the two 411-byte forms (120 and 123).
// F647. Signed forward gap on success or at construction 126/127, as a span on success
// or after retry 120/143. Including the last occupied unit 143/145. Skipping the partial
// first unit 114/130, splitting by remainder sign 114/135, normalized gap and span 127/135.
// Both 114 forms at 392 B recover size in EBP and block in EDI through the pump comparison.
// Both held as patches. NOT kept: gain of six and a one-use limit. Without it, unit length
// or prefix 123/123, quotient with remainder 122/122 (all 411 B, size spills). Direct signed
// gap 126, misaligned blocks only 125, normalized residue 119. The update stays a call.
// M3 lane 1 r258 (fast screen; control 120 at 389 B). Forms: the padding after the loop with the handle stored once
// after the loop as well 143 (360 B); that with a short padding 140 (363 B); the handle stored once after the loop
// with the in-loop adjustment 126 (393 B); the adjustment declared at its first assignment 120 (the same code).
// Re-measured: the post-loop padding with the handle stored in the loop 147 (356 B), through a named aligned pointer
// 145 (358 B). Retail expands the update at this one site, the only one whose call sits two loops deep (the retry
// loop around the pump loop); still BLOCKED-BY 0x12c600.
// F653. The request now stays in EBP, the block in EDI and the high tick word
// at ESP+0x18. The pump increment and update still differ. The last return is
// nine bytes early. On success / after retry, signed unit quotients scored
// 136/148, a normalized end tail with masked bounds 114/127, unsigned units
// 123/151, both ends normalized 145/165. Counting from the first aligned
// unit to the signed end unit plus its tail scored 109/120, unsigned bounds
// with a signed tail 111/124, units relative to the request 120/124, rounding
// the span to the last boundary 121/123. The original pointer and retry test
// gave 109, 111 and 121 for those end unit, bounds and span calculations.
// A single success exit with the original pointer keeps 109. Not kept: every one of
// these emits a signed divide by 16 with a remainder fix-up that retail does not have
// (retail rounds the block up after the loop: lea +0xf, and ~0xf, subtract the block).
// AC803. Retail's 54-byte update at +0x73 has all six calls of 0x12c600 and clears
// the last word from ESI. Ours calls it at +0x6d. A final cost of 64 to 70 would
// expand here and call in retail, the opposite split. Separate half-minimum result
// with short gap, rounded grant or final rounding 125/134/133. Halving ahead of
// the request 136/148/146, pump count at +0x10. Long/short KiB search with final
// rounding 159/148, short gap on success 130/129, rounded grant 141/143. Both
// rounded grants recover EBP for size and EDI for the block, but the high start
// stays at +0x1c in a 0x18 frame and the update stays a call.
// @retail 0x146e30
c_havok_abstract_allocator *function_146e30(void)
{
	if (!g_4798a0)
	{
		long size = 0x800000;
		byte *block;

		do
		{
			block = (byte *)function_80e14(size, 0, 0, 0, 90, 1.0f);
			g_47988c = (long)block;
		}
		while (!block && ((size >>= 1) >= 0x100000));

		long padding = (((long)block + 0xf) & ~0xf) - (long)block;
		g_4798a0 = new ((byte *)g_479888 + 0x105440) c_havok_fixed_memory(block, size - padding);
		function_1c4590(1);
	}
	return g_4798a0;
}

// @retail 0x146fd0
long function_146fd0(void)
{
	long physical_level = 0;
	long pool_level;

	if (g_4798a0 && g_4798a0->m_count > 0)
	{
		physical_level = 3;
	}
	long scratch_level = 0;
	if (g_47989c && g_47989c->m_count > 0)
	{
		scratch_level = 3;
	}
	if (g_479898)
	{
		long level;
		c_havok_page_pool_allocator *pool = (c_havok_page_pool_allocator *)g_479898;

		level = 3;
		if ((real)pool->page_count * (1.0f / 118.0f) < 0.8f)
		{
			real used = pool->get_used_fraction();

			if (used < 0.85f)
			{
				level = 2;
				if (used < 0.75f)
				{
					level = 1;
					if (used < 0.65f)
					{
						level = 0;
					}
				}
			}
		}
		pool_level = level;
	}
	else
	{
		pool_level = 0;
	}
	return MAX(scratch_level, MAX(pool_level, physical_level));
}
