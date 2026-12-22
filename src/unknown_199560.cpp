// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_199560.CPP: compressed data blocks (lane H) */

#include "unknown_11c920.h"
#include "physical_memory.h"
#include "loop_allocator.h"
#include <xtl.h>

#define BYTE_SWAP_LONG(v) ((((v) & 0xff0000) | ((v) >> 16)) >> 8 | ((((v) << 16) | ((v) & 0xff00)) << 8))

__declspec(noinline) dword function_199560(void *data, dword size);

// @retail 0x199560
dword function_199560(void *data, dword size)
{
	dword result = 0;

	if (size >= 4)
	{
		result = BYTE_SWAP_LONG(*(dword *)data);
	}
	return result;
}

extern s_physical_object *g_4e6464;
long __stdcall function_12d2f0(long size, long user_data, long update, long release);
void function_12c600(void);
void function_12d520(long address);
double timing_ticks_to_seconds(__int64 ticks);
void *__stdcall loop_allocator_zalloc(void *opaque, long count, long size);
void __stdcall loop_allocator_zfree(void *opaque, void *address);
typedef void *(__stdcall *block_allocate)(void *, long, long);
typedef void (__stdcall *block_free)(void *, void *);
long __stdcall function_2cb5b0(byte *destination, long *destination_size, byte const *source, long source_size, block_allocate allocate, block_free release, void *opaque);
long __stdcall function_2cb510(byte *destination, long *destination_size, byte const *source, long source_size, long level, block_allocate allocate, block_free release, void *opaque);

#include "unknown_080e10.h"

static __forceinline s_loop_allocator *compression_pool_allocate(long size)
{
    s_loop_allocator *result = NULL;
    __int64 start = function_80e13();
    if (g_4e6464->page_count > 0)
    {
        long retries = 0;
        do
        {
            result = (s_loop_allocator *)function_12d2f0(size, 0, 0, 0);
            if (!result)
            {
                if (retries < 90)
                {
                    retries++;
                    function_12c600();
                }
                else
                {
                    __int64 elapsed = function_80e13() - start;
                    if (elapsed < 0)
                        elapsed = 0;
                    if (!((real)timing_ticks_to_seconds(elapsed) < 1.0f))
                        break;
                    D3DDevice_KickPushBuffer();
                    D3DDevice_IsBusy();
                    SwitchToThread();
                }
            }
        } while (!result);
    }
    return result;
}

bool __stdcall function_199740(byte *buffer, long size, byte *destination, long *decompressed_size);

// score 51 (was 63): retail hands the compressor (0x2cb510) the source in EAX, its size in ECX and the destination in
// EDX with five stack arguments; ours pushes all eight, since 0x2cb510 is still a stub. Earlier note (63): retail hands
// the compressor the source and its size in the first two registers and the destination and its size in the next two,
// so its frame is four bytes smaller than ours.
// Round 87 (m3 lane 14, fast): the pool allocator's start and elapsed stamps through the shared header reader
// (function_80e13, a zero-initialised result assigned from the raw reader) in place of this file's volatile copy:
// 63 -> 51 (the frame, the stamp stores and the whole allocation loop are retail's). BLOCKED-BY 0x2cb510.
// b15I (11-17) walk against retail, fast build on r848: every statement agrees with retail up to the compressor call:
// the capacity >= 4 guard (0x1995ac, jb at 0x1995b3), the pool allocation loop (0x1995e8-0x199660), 0x18e250 with size
// 0x4afb0 (0x19967d), the two flag bytes at +0x3c/+0x3d (0x1996b6, 0x1996b9), the byte-swapped size stored first
// (0x1996bc), the capacity - 4 store (0x1996c3, 0x1996cb), the allocator local stored before the call (0x1996e2), the
// +4 added back to the size only when the call returns 0 (0x1996ef), and the pool freed on every path (0x1996f3,
// 0x199707). No logic or branch-sense difference. Every differing instruction is the argument setup for the call at
// 0x1996e6: retail loads EAX (source, 0x1996db), ECX (source size, 0x1996e0) and EDX (destination + 4, 0x1996d8) and
// pushes five stack arguments (&allocator 0x1996c2, 0x24f880, 0x24f850, level 0x1996d7, compressed_size 0x1996df); ours
// pushes all eight in the stub's stdcall form (+1 byte, 408 vs 407). No form tried: a register convention cannot be
// declared for 0x2cb510 (library code, an @stub). No code edit, so callers 0x86800 and 0xb3ed0 are unaffected.
// slickwarren (12-05, #1842): with the compressor (0x2cb510) and its end routine (0x2cbbf0) both built from source under
// LTCG, this function matches with no edit here (51 -> 0, nothing lost); 0x2cb510 alone is not enough (it then also takes
// the destination size in ESI, and this function gets worse). Within this file there is no route: a stub is compiled
// without /GL, so its callers use a standard convention, and none of the compiler's four conventions passes an argument
// in EAX. Library bodies stay out of scope, so this stays BLOCKED-BY 0x2cb510.
// AC676: the stub call still pushes all eight arguments. Advance a byte or dword cursor 51/51,
// consume capacity alone or with the cursor 51/51, separate payload bounds 51, memcpy the header
// with fixed/advanced destination 51/51, chain the pool flags 51. Conditional pool allocation
// alone or with separate payload bounds 78/78 (389 bytes, EBP and ESI saved before the guard).
// F555: the extra byte across the capacity branch still comes from the eight stack arguments.
// A checked length word and trailing payload 51, also with the buffer limit 51, two byte bounds
// alone 137. A separate in-out count published after adjustment 37 (NOT kept: 410 bytes, one
// release instead of two), before the status test 85, selecting the final length 133. Allocate
// into the callback slot and save the release address 142, release through the slot 78, carry
// status across release 140.
// The library call still pushes eight arguments. The reader's function_80e14 or release by
// its returned address 51/51. Carry the native status from both guards through release with
// the original, shared or address form 172 each. Scope the prefix and compressor together,
// with or without pool setup, under either allocator 131 each (0x14 frame at 407 bytes).
// Publish the count in separate success and failure paths under the original / shared
// allocation 97/97. BLOCKED-BY 0x2cb510.
// The displacement at +0x15 spans the extra byte from the call setup at +0x123.
// One final length store before or after release 69/69, unsigned prefix size 51,
// htonl 135, unsigned room underflow test 132. Success through both guards 173,
// failure through release 155, result local to the attempt 162. Payload end for
// the written size 157, also for available space 166. NOT kept: 0x2cb510 __fastcall
// with size in ECX and destination in EDX 49 (held as a patch). Source still
// pushed instead of EAX, six stack arguments instead of five. BLOCKED-BY 0x2cb510.
// Unsigned compressor input or both counts 51/51. Capacity as the in-out count,
// crediting the header there or in the caller 50/84, with size in ECX and
// destination in EDX 72/80 (six pushes). Success from room or pool 100/152,
// assigned per outcome 156, preset true 151. NOT kept: 50 merges the releases
// and moves the call to +0x14b. The source still goes on the stack at 0x2cb510.
// The first 92 instructions and all five exits agree after aligning the call. Encode the
// length before allocation 144 or before pool setup 51, use the consumed prefix span for
// both counts 146, reserve the prefix in the output slot 51, budget the payload at entry 73.
// One return for both guards 48, with the status predicate 140 or a scoped callback slot 49.
// Predicate across release 57, private count with status across release 159, credit in the
// caller slot after release 123. NOT kept: 48 and 49 rely on exit order, held as patches.
// The call at +0x147 still pushes eight arguments against five at +0x146. BLOCKED-BY 0x2cb510.
// AC782: the branch at +0x15 still spans the extra byte from eight pushes at 0x2cb510.
// Wide room check 154 (both callers lost), payload returned by a prefix writer 51,
// initialized pool returned 49, callback slot initialized with the pool 51. Callback
// parameter in a payload operation with the count set outside or inside 52/52.
// Separate header credit or combined credit and release 131/142. Public reservation
// before a private count, publishing after credit, before credit or per status 37/78/84.
// NOT kept: 49 needs a one-caller helper and exit order. The 37 adds a count copy,
// merges the releases and grows to 410 bytes. Both held as patches.
// AC791: the first stack argument of 0x2cb510 as a count reference 51/49,
// callback slot scoped to that call 52/50, attempt-only result 162/165,
// separate rejection after the credit test 89/88. Pointer count with status
// used before and after release 146/146 (both callers lost), rejection with
// its own release and early exit 78/71. Pairs use eight pushes then six.
// NOT kept: 49 still pushes the source instead of loading EAX and stores
// the callback slot at ESP+0x28 against +0x24. BLOCKED-BY 0x2cb510.
// @retail 0x1995a0
bool function_1995a0(byte const *source, dword source_size, byte *destination, long *compressed_size, dword capacity, long level)
{
    bool result = false;
    if (capacity >= 4)
    {
        s_loop_allocator *pool = compression_pool_allocate(0x4b000);
        if (pool)
        {
            function_18e250(pool, 0x4afb0, "zlib pool", NULL);
            pool->field3c = true;
            pool->field3d = true;
            *(dword *)destination = BYTE_SWAP_LONG(source_size);
            s_loop_allocator *allocator = pool;
            *compressed_size = capacity - 4;
            if (function_2cb510(destination + 4, compressed_size, source, source_size, level, loop_allocator_zalloc, loop_allocator_zfree, &allocator) == 0)
            {
                *compressed_size += 4;
                result = true;
            }
            function_12d520((long)pool);
        }
    }
    return result;
}
