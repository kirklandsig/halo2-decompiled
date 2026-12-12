// @flags /O2 /Ob1 /Gr
#include "launch_stack_storage.h"
#include "timed_effect.h"
#include "unknown_11c920.h"
#include <xtl.h>

/* 0x98-byte entries starting at 0x4b4b58 */
struct s_unknown_01dcc0
{
	byte unknown00[4];
	long sub_header[5];                         /* +0x04 */
	long elements[4][6];                        /* +0x18, 24-byte elements */
	long element_count;                         /* +0x78 */
	byte unknown7c[4];
	long width;                                 /* +0x80 */
	long height;                                /* +0x84 */
	void *data;                                 /* +0x88 */
	byte unknown8c[8];
	bool flag94;
	byte flag95;
	byte unknown96[2];
};

s_unknown_01dcc0 g_4b4b58[39];

void function_12d520(long address);

bool function_1df20(long index, long kind, long width, long height, bool alternate, bool linear, long count, void *data);

// @retail 0x1db10
bool function_1db10(long index, long width, long height, long unused, bool alternate)
{
	(void)&index;
	(void)&width;
	(void)&alternate;
	long const *unused_reference = &unused;
	long ignored = *unused_reference;
	(void)ignored;
	long allocator_index = g_4e6420;
	long allocation_top = g_4e6440[allocator_index];
	long size = ((((width + 63) & ~63) * height * 4) + 4095) & ~4095;
	long address = allocation_top - size;
	void *data = 0;
	if (address >= g_4e642c[allocator_index])
	{
		g_4e6440[allocator_index] = address;
		data = (void *)address;
		if (data)
		{
			data = (void *)(address | 0x80000000);
			if (data)
				XPhysicalProtect(data, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
		}
	}
	return function_1df20(index, 1, width, height, alternate, true, 1, data);
}

// @retail 0x1db90
void __stdcall function_1db90(void *unused, long index)
{
    (void)&unused;
    (void)&index;
    s_unknown_01dcc0 *entry = &g_4b4b58[index];
    if (entry->data)
    {
        index = 0;
        bool busy;
        do
        {
            busy = D3DResource_IsBusy((D3DResource *)&entry->sub_header) != 0;
            if (!busy)
            {
                for (long i = 0; i < entry->element_count; ++i)
                {
                    if (D3DResource_IsBusy((D3DResource *)&entry->elements[i]))
                    {
                        busy = true;
                        break;
                    }
                }
            }
            ++index;
        } while (index <= 100000 && busy);
        function_12d520((long)entry->data);
        entry->width = 0;
        entry->height = 0;
        entry->data = 0;
        entry->flag95 = 0;
        *(long *)entry->unknown00 = 0;
    }
}

// @retail 0x25960
long function_25960(void)
{
	long result = NONE;
	if (g_4b4b58[20].data && !g_4b4b58[20].flag95)
		return 20;
	if (g_4b4b58[18].data && !g_4b4b58[18].flag95)
		result = 18;
	return result;
}

// @retail 0x1dcc0
void *function_01dcc0(long index)
{
	s_unknown_01dcc0 *e = &g_4b4b58[index];
	void *result = 0;
	if (e->data != 0 && !e->flag95)
	{
		result = &e->sub_header;
	}
	return result;
}

// @retail 0x1dcf0
void *function_01dcf0(long index)
{
	s_unknown_01dcc0 *e = &g_4b4b58[index];
	void *result = 0;
	if (e->data != 0 && !e->flag95 && e->element_count > 0)
	{
		result = &e->elements;
	}
	return result;
}

// @retail 0x1dd20
void *function_01dd20(long index, long element)
{
	s_unknown_01dcc0 *e = &g_4b4b58[index];
	void *result = 0;
	if (e->data != 0 && !e->flag95 && element >= 0 && element < e->element_count)
	{
		result = &e->elements[element];
	}
	return result;
}

// @retail 0x1dd60
bool function_01dd60(long index, long *width, long *height)
{
	s_unknown_01dcc0 *e = &g_4b4b58[index];
	bool result;
	if (e->data != 0 && !e->flag95)
	{
		*width = e->width;
		*height = e->height;
		result = true;
	}
	else if (index == 0 || index == 3 || index == 0x18)
	{
		*width = 0x280;
		*height = 0x1e0;
		result = true;
	}
	else
	{
		*width = 0;
		*height = 0;
		result = false;
	}
	return result;
}

// @retail 0x1ddd0
void function_01ddd0(long index, dword width, dword height)
{
	s_unknown_01dcc0 *e = &g_4b4b58[index];
	long pitch = width * sizeof(dword) / 64;
	long value = ((pitch - 1) << 24) | ((height - 1) << 12) | (width - 1);
	value = e->flag94 ? value : 0;
	e->width = width;
	e->height = height;
	e->sub_header[4] = value;
	e->elements[0][4] = value;
}

// @retail 0x1de20
bool function_01de20(long index)
{
	s_unknown_01dcc0 *e = &g_4b4b58[index];
	bool result = false;
	if (e->data != 0 && !e->flag95)
	{
		result = true;
	}
	return result;
}


dword function_1d6f0(bool linear, bool alternate, dword format, long width, long height);
long g_55e6c0;

// score 29 (was 29): r131, r232 and r234 unchanged. Frame, incoming data in EBP, delayed saves and the level loop agree; retail
// r133 unchanged. Frame, incoming data in EBP, delayed saves and the level loop agree; retail
// keeps the size packing unfolded (lea/shr 6/shl 24/sub, shl 12/sub) where /Og folds it
// ((w<<20)&mask, (h+0xfffff)<<12), and height/count then take each other's register.
// Kept: the offset declared after the kind store (data stays in EBP) 107; one result variable
// with the busy entry inside an if/else 40; the level headers written in full 33/29.
// Tried (all reverted): pitch multiply 28; pitch and height multiplies 28; height multiply 29;
// minus-one multiplies 97; negative addends 28; clamp as an if/else 168; packing or call from
// the stored fields 29/29; offset first in the block 29; one packing expression 29; explicit
// shift 121; named level size 120; offset before the entry 109; whole function without global
// optimisation (diagnostic) 336; nested result 136; absent-data guard 156; common result exit
// 131; level-index shift 122; role-named workspaces 136; shared primary header 161; walking
// level pointer 135; Boolean packed-word product 152; byte count in the level loop 115; delayed
// clamped-count publication 148; inline/noinline format declarations 115/115; published byte
// total 192; level/offset names 115; size after format 190; named aligned width 115; element
// before size 123; linear size branches 174; data after/before primary format 155/155; primary
// common after format 161; data/common after format 142; primary format result 115; level
// parent/count before format 121/131; unsigned offset/level/both 115/116/116; const byte
// count/output pointer 115/115; paired/all reset chains 117/118; native parameter and field
// types 115-151; clamped count before kind/after kind/between dimensions 103/103/99; early
// resource resets 38; data before dimensions 31; height before width 30; early linear
// flag/common word 44/31; every packing accumulator order and complete OR expression 29;
// named byte pitch 87; all packing parts early 47; unsigned-int packing 29; shared clamped
// count 154; selected packed result 119; linear-only packing 145. A compile-only screen folds
// every shape of the packing (casts, 64-bit, helpers, multiplies) under /Og.
// The D3D-style ((w*4/64 - 1) << 24) | ((h - 1) << 12) | (w - 1) keeps the pitch shr but factors
// the shifts: 97 as one expression, three statements, height first or a dword width; minus-one
// multiplies 97 again; plain multiplies with separate subtractions 28 (subtraction folded in);
// the width term between or before the shift terms 97 (the ORs are reassociated).
// Round 183 (lane 3, fast): element count stored before the data pointer 41; kind stored after the
// dimensions 29 (same code); height stored before width with kind first 30; the lock word cleared after
// the element count 33; the clamp testing the upper bound first 151 (495 bytes). The loop and tail
// match; the differing call and global lines are positional knock-ons of the folded packing block.
// Round 93: destination-field accumulator 153; typed resource pointer 167; size macros 29;
// parameter-address reads 29; unsigned packing dimension copies 29; direct typed Size publication 29;
// signed packed carrier 29; named height part 29. Original packing restored.
// Round 72 (lane 9, fast): packing after the linear-flag store 44; pitch as `width * sizeof(dword) / 64` 29;
// the height part in its own local ahead of the pitch 29; the whole packing inside the linear select 175
// (451 bytes, 0x1dc40 10); pitch as `(width * 4 >> 6) * 0x1000000` 28 (484 bytes). The fold stays in all.
// Round 31 (lane 17, fast unless noted): the packing through a forceinline helper taking the bytes per
// pixel (4 passed) 29; the same helper as a plain function in the format helper's file, inlined by
// LTCG (plain) 29, and without global optimisation there (diagnostic: not inlined) 164; the shift
// terms computed before the clamp and the subtractions after it 68 (484 bytes); the width term
// unsigned 29; the pitch units truncated to a byte local 142 (495 bytes; it keeps retail's
// `lea [w*4]; shr 6` unfolded, with a movzx and the -1 moved ahead of the shl 0x18).
// Round 133: native typed Size with subtraction-before-shift in the select 170; computed before
// the typed select 97; raw level-count local at the clamp/at entry 29/29; multi-use height/width/
// both dimension locals 29/29/29; native pitch only 31; native height only 96. The typed native
// form unfolds its shifts but factors the two 12-bit shifts; original packing and body restored.
// Round 51 (fast): LEAD: signed locals stop VC pulling the subtraction under the shift. `long pitch = width * sizeof(dword) / 64; long packed = ((pitch - 1) << 24) |
// ((height - 1) << 12) | (width - 1);` is 29 (484 bytes) with every packing instruction retail's (lea/shr 6/shl 24/sub, shl 12/sub); what is left is height in EDX and the clamped
// count in EAX where retail has them the other way (the extra byte is `sub edx, imm`), and so the top block's load order. The same code: shift-then-subtract statements, own height
// local, accumulated pitch, pitch decremented first, the cast `(long)(...) << 24` 29; multiply forms unsigned 28 (484), `dword packed` with a signed height 29 (483, folded); a
// signed pitch as a plain shift of the dword quotient 29 (483, folded). Register swap, on the natural form: clamped local published after the packing, after the flag, after the
// select's constant 29 each; arms assigning from count 29; nested else 29; zero first 43; store after the clears 35; declared at the top 29; packed declared at the top 29; height
// stored before width 30; pitch before the stores 155 (495 bytes); stored fields 29; height part before the clamp 37; packing before the clamp 31 (483: height EAX, zero EDX); copy
// of count before the stores 166 (503), at the clamp 166 (497); forced-inline pin as a ternary or with returns 29, with a result local 166; forced-inline size helper 29; format local
// for the call 29; `count >= 0 ?` first 32. Field stores in the clamp's arms 139 (495) give retail's top block and registers exactly, so the merged clamp value is what takes EAX.
// Round 216 (m3 lane 3, fast): the entry's +0x00/+0x7c/+0x8c typed as long fields (no `*(long *)` casts in the file)
// 29 (same code; every function of the file still matches); that with the round-51 signed pitch/packed lead 29 (484
// bytes, packing instructions retail's); on it the height term first in the OR 29 and as its own first statement 29
// (VC canonicalises both: pitch in ECX first, height in EDX); a named clamped local set by if/else-if 166 (497 bytes).
// Retail loads the count first (EDX) for the clamp compare, hoisted above the kind store, and the height after it (EAX).
// Round 142 (m3 lane 8, fast, all on the round-51 signed pitch/packed lead, itself re-measured 29 at 484 bytes): zero arm
// as its own store, upper clamp a ternary in the else arm 33 (485); clamp through a named level-count copy 29; busy test
// negated with the work arm first 29; width term first in the OR 29; one merged count zeroed, set and capped under
// `count >= 0` 43.
// Round 177 (m3 lane 4, fast, on the round-51 signed pitch/packed lead, 29 at 484 bytes): retail's top block is a
// source-order allocation (kind EAX, height EAX after the kind store and kept for the packing, clamp value EDX, the
// count's load and compare then scheduled above the kind store); ours gives the clamp value EAX before the height is
// placed. New: the clamp as `(4 < (0 > count ? 0 : count)) ? 4 : (0 > count ? 0 : count)` 150 (495 bytes, setl form); a
// two-stage clamp through a level-count local, `count > 0 ? count : 0` then `< 4 ?`, or `count < 0 ? 0 : count` then
// `> 4 ?` 150/150; a level-count local read right after the kind store and clamped by if / else-if after the other
// stores 166 (497: the count takes EBP, the data EBX); the clamp ternary into a local ahead of the kind store 140 (483:
// the block splits at the clamp). Re-measured: the level-count local set by if / else-if at the store 166 (497).
// Diagnostic: the packing without its height term 131 (479), the height still in EDX, so the clamp value holds EAX
// whether or not the height outlives its store. A 600 s permuter run on the lead (57 tries) found none better.
// Round 95 (m3 lane 10, fast, on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes): the clamp
// through a named copy and two independent ifs 166 (497 bytes); the element count stored between the height and
// data stores 41; the resource's first word stored ahead of the packing 31; the linear select as an if/else 148 (471);
// the busy test as two separate else-if arms 137 (476). Diagnostic, not retail's code: a constant third argument to
// 0x1d6f0 176 (503: LTCG then passes the count in EAX, held in EBX, and the index in ECX, so the call's raw count use sets the convention).
// Round 115 (m3 lane 9, fast, on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes): reading: with no
// merged clamp value (the three field stores in the arms, re-measured 139 at 495 bytes) the height is placed first
// (EAX, loaded after the kind store) and the count takes EDX with its compare at the block's top, as retail; with a
// merged value, that value is placed ahead of the height and takes EAX. An uninitialised level-count local set in three
// if / else-if / else arms and stored after them 29 (484, same code as the ternary); a level-count copy of the count
// clamped in place by if / else-if 166 (497: the count takes EBP), the copy read right after the kind store 166, its
// store written after the packing 166. Diagnostics, not retail's code: one or two more uses of the height in the top
// block 165/163 (495: the height then takes a callee-saved register).
// m3 lane 14 r90 (fast with 0x1dc40, on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes): the entry
// pointer `*const` 29, pitch and packed `long const` 29, the pitch as `(width * sizeof(dword)) >> 6` 29 (all three the
// lead's code); the offset declared after the width and height stores 31; the offset declared just before the level
// loop 147 (493 bytes). Retail loads the count and hoists its compare above the kind store, then loads the height into
// EAX after it; ours loads the height (EDX) first and the count into EAX after the kind store.
// Round 105 (m3 lane 10, fast, on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes): the count
// parameter renamed to sort after the height 29 (same code: the swap is not a name tie); the call's count read through
// `*(long const volatile *)&count` 152 (487 bytes: the count goes to EBX at the top); the height stored after the data
// pointer 30; the three zero stores (+0x7c, +8, +0xc) ahead of the clamp 35 (the swap stays); the upper bound as its own
// store with the lower clamp a ternary in the else arm 152 (495 bytes, unmerged).
// Round 125 (m3 lane 9, fast, on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes): the clamp's upper
// test as `count < 4 ? count : 4` 30 (jl); the clamp in a `long const` local at the store 29; `(void)&count` 29;
// `(void)&height` 29 (the swap stays in all three); the busy test negated with the work arm first and `result = false`
// in the else 29. Reading: the schedule follows the allocation (the value given EDX is loaded above the kind store,
// the one given EAX after it), so the open cause is only which of the merged clamp value and the height the allocator
// colours first.
// M3 lane 9 r127 (fast, on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes): the clamp's store right
// after the kind store 156 (493 bytes); the clamp through a levels copy with the upper test nested in the else 29 (same
// code); the clamp through a plain inline multi-return helper 29; the call's level count through a copy declared just
// before the call 29 (propagated); the clamp's store just before the linear select's store 70. Diagnostic, not retail's
// code: the 0x1d6f0 call reading `entry->element_count` instead of the raw count 130 (485 bytes) puts the height in EAX
// after the kind store as retail does (the clamp then takes EBP), so the call's use of the raw count is what ranks the
// merged clamp value ahead of the height.
// Round 111 (m3 lane 10, fast with 0x1dc40/0x1db10, all on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes):
// the packing as one expression with no pitch local 29 (same code); a level count defaulted to the count and capped by if /
// else-if tests on the count 166 (497 bytes); the clamp written from the non-negative side, `count >= 0 ? (count <= 4 ? count :
// 4) : 0`, 32; the data pointer stored ahead of the width and height 31; the height stored ahead of the kind 31.
// Round 189 (m3 lane 5, fast with 0x1dc40): `long offset = 0;` declared at function scope 36; the count clamped in place by
// if / else-if with the raw request kept in a named local for the format call 69 (489 bytes, 0x1dc40 9); the three zero
// stores as one chained assignment (+0x7c, +8, +0xc) 29 (same code); the entry pointer computed at function scope 36; the
// round-51 signed pitch/packed lead with the field stored in each clamp arm 139 (495 bytes: retail's packing and top
// registers, three stores). The existing PIN_126660 macro is this ternary (same expansion). All restored.
// Round 93 (m3 lane 2, fast with 0x1dc40, on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes): a
// copy of the count read right after the kind store and clamped by the ternary at the store 29 (same code: the copy is
// propagated); width and height stored through a force-inline setter 29 (same code); the count clamped in place inside
// a force-inline setter that stores it 166 (497 bytes, the listed if / else-if shape); the clamp's store written right
// after the packing 32 (the height then takes EAX as retail, but the clamp branch follows the zero stores and the
// packing is scheduled above the dimension stores). All restored.
// Round 106 (m3 lane 14, fast with 0x1dc40/0x1db10, all on the round-51 signed pitch/packed lead, re-measured 29 at 484
// bytes): a redundant `0 < element_count` guard around the level loop 36 (the top swap stays, the loop's offset store
// moves); the kind stored through a trivial force-inline setter 29 (same code); the packing's height term read from the
// stored height field 29 (same code: the store is forwarded); the clamp assigned through a reference bound to the
// element-count field 30; the clamp through a reference-bound copy of the count, set by if / else-if, 166 (497 bytes).
// Round 210 (m3 lane 4, fast, all on the round-51 signed pitch/packed lead, re-measured 29 at 484 bytes): the clamp's
// store between the width and height stores 161 (493 bytes); the count stored, then overwritten by `< 0` / `> 4` stores
// 109 (495: the count still takes EAX and the height EDX with no merged value); the clamp as the runtime library's
// min(max(count, 0), 4) expansion 150 (495), as `MIN(MAX(count, 0), 4)` with `>` in both 150; width and height stored
// ahead of the kind store 31, the kind store between them 31 (kind is still loaded and stored first). Diagnostic,
// reverted: the clamp reading its own volatile copy of the count 46 (the count still takes EAX, so the call's raw-count
// use does not give it EAX).
// Round 212 (m3 lane 4, fast with 0x1dc40/0x1db10, both matched in each): the clamp reading the count through a `long const &`
// bound to the parameter 29; through a trivial forceinline accessor returning the count 29 (both the same code); the clamp
// as `count < 0 ? 0 : count` stored, then `if (field > 4) field = 4;` 156 (495 bytes); as an unsigned range test
// `(dword)count > 4 ? (count < 0 ? 0 : 4) : count` 140; the height bound by `long const &` for its store and the packing
// 29 (same code). All restored.
// Round 185 (m3 lane 8, fast with 0x1dc40/0x1db10, all on the round-51 signed pitch/packed lead, 29 at 484 bytes):
// the clamp through a forceinline helper that clamps its own parameter by the ternary and returns it 166 (497 bytes,
// the count takes EBP); the clamp's store ahead of the +0x8c clear 33; the clamp assigned through a reference-bound
// local then stored 29 (same code); a copy of the count made ahead of the kind store and clamped at the store 29
// (propagated); that copy clamped in place by the ternary, then stored, 166 (503 bytes; 0x1dc40 and 0x1db10 go to 5).
// Reading: retail's top block fits the clamp value interfering with the kind value (count loaded before the kind
// store, so it cannot share EAX) while the height starts after it; ours starts the clamp after the kind store.
// M3 lane 1 r121 (fast with the file's functions and 0x1d6f0): the clamp's store after the 0x1d6f0 call 179 (453 bytes;
// 0x1db10/0x1dc40 10, 0x1d770 213), after the register call 141 (479 bytes); element_count typed dword 31 (four of
// the file's matched functions differ); the round-51 lead with the clamp's store after the call 178. LEAD, on the
// round-51 signed pitch/packed lead (re-measured 29 at 484 bytes): the select store (`sub_header[4] = linear ? packed :
// 0`) written ahead of the header-word store (`sub_header[0] = 0x40001`) 38 at 483 bytes, first difference +0x85: the
// whole top block is then retail's (count loaded into EDX and compared above the kind store, height into EAX after it).
// The three stores are emitted in retail's order whatever their source order; any order with the select ahead of the
// header word gives this (flag/select/header, select/flag/header, select/header/flag 38 each; header/flag/select and
// header/select/flag 31). Left on it: the clamp's store is scheduled ahead of the packing (retail after it), so the
// height term is built in a copy (`mov edx, eax`) and the height stays in EAX for the call's push (retail reloads it
// from the stack), the select then takes EBX, the header word is stored straight through ESI (retail through EBX, the
// header address formed first), and the loop's ECX/EDX rotate. On that base: the call's height (or width and height)
// read from the stored fields 38 (same code); the height term first in the OR 38, as its own first statement 38 (same
// code); a clamped `levels` local published after the packing 41, after the flag 60, after the select 142, after the
// header word 142; the clamp's store after the packing 141; the two header zero stores after the header word 133, ahead
// of it 133; six random orders of the seven statements from the +0x7c clear to the select 49-143; a named header
// pointer used for every header access (main's order or the lead's) 162 (471 bytes); the call's height read once
// through the parameter's address, on the select-first lead 38, on the plain lead 29 (both the same code: the address folds).
// M3 lane 10 r122 (fast with 0x1dc40/0x1db10/0x1d6f0/0x1d770/0x1db90/0x1de20, all MATCH each time). LEAD: retail's header word
// is stored through a register holding the header address (`lea ebx, [esi + 4]` ahead of `mov [ebx], 0x40001`), so the
// header is a named pointer there. On the round-51 signed pitch/packed lead: `long *header = entry->sub_header;` used for the
// header word and the register call 28 (484 bytes: from the packing on, the select in EAX, the header in EBX, the call's
// height reloaded from the stack, all retail's); with the clamp in a `long levels` local stored after the packing as well 29
// (484: everything from the clamp's store on is retail's; only the top block's height/count swap is left). Diagnostic, not
// retail's code: on that levels form one more read of `height` anywhere before the packing (a byte store of it) gives
// retail's whole listing apart from that store (the height then outranks the merged clamp for EAX); after the call it
// does not. So retail's source reads the height once more than ours ahead of the packing. On the levels form: the header
// pointer also for the loop's element pointer and increment 36 (the loop's +0x7c load then waits for the increment's
// store), with the select ahead of the header word 45; the pointer for the header word only 31; the select ahead of the
// header word 38; levels declared at the block top 29; the clamp as `count <= 4 ? count : 4` 29; the packing's height
// from the stored field 29; the packing through a forceinline size helper taking width and height 29; the call's height
// from the stored field 106 (495 bytes: a real load). On the in-place clamp with the header pointer: the height term first
// 28; `count >= 0 ? (count > 4 ? 4 : count) : 0` 31; the clamp as three field stores 139 (495). The header word through
// a cast of the header array to the platform's resource type 38/41 (same code as the leads).
// M3 lane 8 r193 (fast with 0x1dc40/0x1db10/0x1d6f0/0x1d770/0x1db90/0x1de20, all MATCH each time; base: the round-51 lead
// with the header pointer for the header word and the register call and the clamp in a `long levels` local stored after
// the packing, header word ahead of the select, re-measured 29 at 484 bytes with only the top block's height/count swap
// left; with the select ahead of the header word it is 38). On that base: a trivial forceinline identity on the kind,
// the width, the height or the data store 29 each (same code: the scratch choice is no temporary-creation rotation);
// `__assume(height > 0)` ahead of the packing (diagnostic) 29 (same code); the clamp as `levels = count;` then if / else-if
// on `levels` 166 (497 bytes), on `count` 166 (497 bytes); `levels = count < 0 ? 0 : count;` then `if (levels > 4) levels = 4;`
// 141 (485 bytes).
// M3 lane 10 r124 (fast with 0x1dc40/0x1db10/0x1d6f0/0x1d770/0x1db90/0x1de20; all on r122's lead: the signed pitch/packed
// packing, the clamp in a `long levels` local stored after the packing, `long *header` for the header word and the register
// call, re-measured 29 at 484 bytes, only the top block's height/count swap left): the packing through a forceinline helper
// with dword parameters (0x1ddd0's types) 29; the select through the packed local (`packed = linear ? packed : 0;`, 0x1ddd0's
// idiom) 29, that select ahead of the levels store 29; the packed local renamed 29 (all four the same code); the data pointer
// stored first 31; the height stored after the data pointer 30, after the +0x8c clear 31; the offset declared after the
// dimension stores 31; the kind stored after the width 31; the select from the stored flag field 146 (495 bytes), the
// call's linear argument from it 163, both 143; the call's dimensions from the stored fields 169 (503 bytes, 0x1db10,
// 0x1dc40 and 0x1d770 change too). A 1200 s permuter run on that lead (118 tries) found none below it.
// Also on that lead: a trivial forceinline identity accessor for the height store, the kind store, the width store,
// the data store or the offset's zero 29 each (same code: no scratch-rotation shift).
// M3 lane 12 r151 (fast with 0x1dc40/0x1db10/0x1d6f0/0x1d770/0x1db90/0x1de20, all MATCH each time). r122's lead (signed
// pitch/packed, the clamp in a `long levels` local stored after the packing, `long *header` for the header word and the
// register call) re-measured 31 at 484 bytes (the top block's height/count swap, and the pitch part now scheduled ahead
// of the height part). On it: the packing computed ahead of the clamp 33 (483 bytes: the zero moves to EDX); the header
// pointer declared at the block top 42; `levels` typed `dword` 31 (same code); the clamp stored in place (main's
// position) with the signed packing and the header pointer 30. On main's body: the clamp as `count > 0 ? (count > 4 ? 4 :
// count) : 0` 32.
// M3 lane 13 r122 (fast with 0x1dc40/0x1db10/0x1d6f0/0x1d770/0x1db90/0x1de20, all MATCH each time; base: the round-51
// signed pitch/packed lead, the clamp in a `long levels` local stored after the packing and `long *header` for the header
// word and the register call, measured 31 at 484 bytes here with only the top block's height/count swap and the header
// lea's place left): the levels store after the flag store 31 (same code), after the select store 134 (496 bytes: levels
// goes to the count's stack home and the height then takes EAX), after the register call 115 (495 bytes, the same spill).
// Diagnostics, not keepable: 1-8 dead initialised locals at the top 31 each (flat: no symbol-count state); a byte store
// of the count ahead of the height store, ahead of the kind store or after the +0x8c clear 166 each (495 bytes: the count
// then takes EDX at the top and the height EBX). 0x1d6f0 reads all five of its parameters, so no dropped argument.
// Also on that base: the guard written `if (!entry->data && !entry->flag95) { ... } else result = false;` 31 and the loop
// index declared beside the offset 31 (both the base's code).
// M3 lane 6 r208 (fast with 0x1dc40/0x1db10, both MATCH; base: round 122's lead re-measured 31 at 484 bytes): a 16-form
// screen of the clamp's store (in place / after the packing / after the flag / after the select) x the select ahead of the
// header word x the header pointer: 29/30/38/39, 29/31/41/40, 29/31/60/40, 132/134/142/138; only select-first without the
// pointer gives retail's top block (38 at +0x85 in place, 41 at +0x7c with levels after the packing), where the height stays
// in EAX up to the call's push. On levels after the packing with the select first: the header pointer declared after the
// select for the header word 49; only for the register call 41; declared before the flag store for the register call only
// 29 (484 bytes: all but the top block's height/count swap retail's; the call then reloads the height and the swap returns),
// with the header word through it 38, with the select and the header word through it 31. On round 122's lead: the packing's
// height from the stored field 31, both dimensions from the stored fields 31, a const reference to the stored height 140.
// The per-level byte count named ahead of the loop 43, at the top 138/138. Diagnostics: a byte store of the height after its
// store or after the zero stores 142/133 (retail's top block); the clamp with only its lower or upper arm 102/138 (the
// upper-only clamp still takes EAX). A 900 s permuter run on the 29 header-pointer form: 96 tries, none below it.
// M3 lane 16 r151 (fast with 0x1dc40/0x1db10, both MATCH): round 122's lead re-measured 31 (484 bytes); on it the height
// store moved after the packing 159 (493 bytes); on main's body the same move 98 (480 bytes); the clamp's tests
// constant-left (`0 > count ? 0 : 4 < count ? 4 : count`) 29, only the upper one 29, only the lower one 29 (all the
// same code), the first spelling on round 122's lead 31.
// M3 lane 12 r157 (fast with 0x1dc40/0x1db10/0x1d6f0/0x1d770/0x1db90/0x1de20, all MATCH; round 122's lead re-measured 31
// at 484 bytes): on that lead the height store moved right after the levels clamp 159 (493 bytes), after the three zero
// stores 159 (493 bytes); on main's body the height store right after the clamp's store 98 (480 bytes); the lead's whole
// else body in a forceinline helper taking the entry and every parameter 31 (same code); no entry local (every access
// through the global array) 144 (528 bytes; 0x1db10 4, 0x1dc40 1, 0x1d770 55).
// M3 lane 15 r118 (fast with 0x1dc40, MATCH each time; control 29): the entry bound as a reference (`entry.` for every
// access) 29 (same code); the clamp's lower test `count <= 0` 30; its upper test `count >= 4` 30; the no-data counter
// path written first under `if (!data)` with the work in the else arm 150 (487 bytes); round 122's lead (signed
// pitch/packed, the clamp in a `levels` local stored after the packing, the header pointer for the header word and the
// register call) rebuilt 29 at 484 bytes, with the entry bound as a reference 29 (484 bytes, same code).
// M3 lane 1 r137 (H2M_FAST with 0x1dc40/0x1db10, both MATCH; on the round-51 signed pitch/packed lead, re-measured 29 at
// 484 bytes with 0x1ddd0's `value = linear ? value : 0;` select): the clamp as a raw-count store then two independent
// `if (count < 0)` / `if (count > 4)` field overwrites 133 (485 bytes); the entry as a reference 29 (same code); the format
// call's linear argument from the stored flag field 29 (forwarded); the loop's per-level bytes from the stored width and
// height fields 152. Re-measured: round 122's header-pointer form 28 (484 bytes, a gain of one, not kept).
// M3 lane 6 r211 (fast with 0x1dc40/0x1db10, both MATCH; base: round 122's lead re-measured 31 at 484 bytes, the pitch part
// scheduled ahead of the height part): on it the clamp as `count < 0 ? 0 : count >= 4 ? 4 : count` 32; as `count <= 0 ? 0 :
// count >= 4 ? 4 : count` 33; as if / else-if / else with the `<= 0` and `>= 4` bounds 33; upper bound first (`count > 4 ? 4 :
// count < 0 ? 0 : count`) 153 (495 bytes); the level loop bounded by the levels local 158 (506 bytes: levels spills to the
// count's home and the height then takes EAX at the top as retail, so a longer clamp range is what lowers its rank).
// M3 lane 8 r211 (fast with 0x1dc40/0x1db10/0x1d6f0/0x1d770/0x1db90/0x1de20, all MATCH unless noted; round 122's lead
// re-measured 31 at 484 bytes). Diagnostics, restored at once: 0x1d6f0 given one more parameter that its body never reads
// (the link drops it after the caller's common-subexpression pass; this gave retail's load in 0x12e290), declared last
// and fed the height, on the lead 31, on this body 29, declared first on the lead 31 (all the same code: the argument
// re-reads the parameter's home, so it is no further use of the top block's value), fed `height >> i` in the loop as
// well 55; the call's height through `*(long const volatile *)&height` on the lead 31, with the select ahead of the
// header word 40, the select-first lead alone 40, on the select-first form without the header pointer 140 (487 bytes;
// 0x1db10 10, 0x1dc40 10, 0x1d770 213: the address-taken parameter moves the convention). Forms: the dimension and data
// stores, the +0x8c clear and the clamp in a new forceinline setup helper taking (entry, width, height, count, data),
// whose arguments would be evaluated count ahead of height, on this body 29, on the lead 31 (both the same code: an
// inlined call's arguments are propagated, so they do not order the temporaries).
// M3 lane 11 r140 (H2M_FAST with 0x1dc40/0x1db10, both MATCH; base: round 122's lead re-measured 31 at 484 bytes, the pitch
// part scheduled ahead of the height part): the levels value read through a `long const &` for its store 31; a second entry
// pointer local for the header part 31; the levels clamp, zero stores and packing in their own block scope 31; the packing's
// height through a `long const &` to the parameter 31 (all four the base's code); the header pointer declared ahead of the
// sub-header zero stores and used for them 157 (488 bytes), also for the select and the format store 162 (471 bytes). The
// packing ahead of the clamp re-measured 31 (483 bytes, in-place clamp), with the header pointer 33, with levels 33.
// M3 lane 12 r161 (fast with 0x1dc40/0x1db10, both MATCH; round 122's lead re-measured 31 at 484 bytes, the top block's
// height/count swap left). On that lead: the height stored right after the kind 33; `levels` declared bare at the block top
// and assigned at the clamp 31; `levels = 0; if (count >= 0) levels = count > 4 ? 4 : count;` 45; `levels = 4; if (count
// <= 4) levels = count < 0 ? 0 : count;` 137 (485 bytes); the kind stored after the +0x8c clear 31 (the kind store is
// still scheduled first); the kind stored after the levels clamp 43 (the kind store then follows the clamp, and the count
// still takes EAX). In none does the count take EDX at the top.
// M3 lane 14 r137 (H2M_FAST with 0x1dc40/0x1db10, both MATCH; base: round 122's lead, the signed pitch/packed packing with
// the clamp in a `long levels` local stored after the packing and `long *header` for the header word and the register call,
// re-measured 31 at 484 bytes): everything from the header zero stores to the end of the level loop in a forceinline helper
// (entry, width, height, alternate, linear, count, levels, data) with the offset declared inside 41 (the offset store moves),
// with the offset kept in the caller and passed by `long &` 31 (same code); `(void)&width;` 31; the count's sign test named
// ahead of the kind store (`bool negative = count < 0;`) 31 (the compare sinks to the branch); the format call's count as
// `(dword)count` 31 (all the lead's code). Re-measured: the round-121 select-first form 38 at 483 bytes (retail's top block,
// the height kept in EAX to the call's push and the select in EBX; in retail the select's EAX forces the height reload).
// M3 lane 2 r125 (H2M_FAST with 0x1dc40/0x1db10, both MATCH; round 122's lead re-measured 31 at 484 bytes, the pitch
// part scheduled ahead of the height part): a redundant `result = true;` at the top of the work arm 29 on this body, 31
// on the lead (both the same code); the busy tests through their own `const` entry pointer with the work arm's entry
// formed inside it 143 (484 bytes), on the lead 155 (495 bytes); `result` declared bare and set true in the work arm
// and the no-data arm 93 (first difference +0x1); the format call's result named and stored through a `dword const &`
// 90 (480 bytes); a redundant `offset = 0;` ahead of the level loop 110 (480 bytes), on the lead 146 (493 bytes).
// M3 lane 1 r146 (H2M_FAST, control 29): the count clamped into a `levels` local at function entry, ahead of the data
// test, and stored at the clamp's place 154 (487 bytes, first difference +0x1); one to four redundant parenthesis pairs in
// the clamp ternary 29 each (same code: integer registers ignore them); the per-level byte count declared bare beside the
// offset and assigned in the loop 29; the loop's level width and height named before the format call 29 (both the same
// code). Diagnostic, restored: the height stored twice (again after the +0x8c clear) 31: the first store is eliminated as
// dead and the height/count swap stays, so an eliminated read does not raise the height's rank. On round 122's lead
// (re-measured 31 at 484 bytes) the header address is now formed after the flag store (main's body forms it before).
// M3 lane 5 r228 (h2m fast with 0x1dc40/0x1db10, both MATCH; control 29): the clamp stored through a `long &` bound to the
// count field (`long &levels = entry->element_count; levels = ...`) 30, with the round-51 signed packing 30 (484 B); the
// round-51 packing with the width and height stores ahead of the kind store 31, that with round 122's late levels store and
// header pointer 33; round 122's lead re-measured 31 (484 B). The top block's height/count swap stays in all of them.
// M3 lane 3 r290 (H2M_FAST, control 29; re-measured: round 51's signed packing 29 at 484 B, round 122's lead 29 at 484 B,
// round 121's select-first lead 38 at 483 B with retail's whole top block). New: the total byte count named right after
// the height store and shifted in the loop 96 (first difference +0x1); the data pointer stored ahead of width and height 31;
// the packing's height term named as the work arm's first statement 154 (495 B); the loop's element row through a `long *`
// to `entry->elements[i]` 36; the separate offset dropped for the running +0x7c total 191 (439 B). Reading on the
// select-first lead: retail's height web ends at the packing (`shl eax, 0xc` in place) and the format call reloads the
// height from its home, where ours keeps it in EAX to the push and moves the select to EBX.
// M3 lane 5 r228 (h2m fast with 0x1dc40/0x1db10, both MATCH; control 29): the clamp stored through a `long &` bound to the
// count field (`long &levels = entry->element_count; levels = ...`) 30, with the round-51 signed packing 30 (484 B); the
// round-51 packing with the width and height stores ahead of the kind store 31, that with round 122's late levels store and
// header pointer 33; round 122's lead re-measured 31 (484 B). The top block's height/count swap stays in all of them.
// M3 lane 11 r150 (h2m fast with 0x1dc40/0x1db10, both MATCH; control 29): the offset declared in the level loop's
// for-init (`for (long i = 0, offset = 0; ...)`) 109 (480 B, first difference +0x1: data leaves EBP); the offset declared
// right after the register call 110 (480 B); the packing's `width - 1` term first 29 (same code: the OR operands are
// canonicalised); the height store moved after the packing 98 (480 B); the width and height stores both after the
// packing 103 (480 B). All restored.
// M3 lane 15 r131 (h2m fast with 0x1dc40/0x1db10, both MATCH; control 29): the clamp with its constants on the left
// (`0 > count ? 0 : 4 < count ? 4 : count`) 29 (same code); the entry pointer declared at the function's top, ahead of the
// data test, 36 (the `imul` hoists above the test); the entry bound as a reference (`entry.` throughout) 29 (same code);
// the round-51 signed pitch/packed lead with the constant-left clamp 29 (484 B); that lead with the entry pointer at the
// top 36 (484 B).
// M3 lane 5 r232 (h2m fast with 0x1dc40/0x1db10, both MATCH; control 29): the clamp's store moved between the data
// store and the +0x8c clear 33; round 51's signed pitch/packed lead (re-measured 29 at 484 B) with the select read from
// the stored flag field (`entry->flag94 ? packed : 0`, 0x1ddd0's idiom) 29 (484 B); the clamp as a `levels` local
// capped by two independent ifs 168 (497 B); round 51's lead with the packing ahead of the clamp, after the +0x8c clear,
// 31 (the height in EAX as retail, but the clamp branch and the zero register move); the clamp written non-negative
// first (`count >= 0 ? (count > 4 ? 4 : count) : 0`) 32. All restored.
// M3 lane 5 r234 (h2m fast with 0x1dc40/0x1db10, both MATCH; control 29): early returns (`return false;` for a busy
// entry, `return true;` on the other paths, no result local) 104 (486 B, first difference +0x1); the clamp through the
// CRT's `__min(__max(count, 0), 4)` 140 (484 B), as `__max(0, __min(count, 4))` 151 (495 B); the clamp's upper arm as
// `count < 4 ? count : 4` 30; round 51's signed pitch/packed packing with the `__min(__max(...))` clamp 150 (495 B).
// All restored.
// M3 lane 15 r133 (h2m fast; control 29, aligned 20 unmatched rows; the round-51 signed lead re-measured 29 at 484 B,
// aligned 18): the two header zero stores as one chained assignment 31; the clamp's lower test as `!(count >= 0)` 29
// (same code); on the signed lead the size word's three terms named in retail's order of computation (rows, pitch,
// then the OR) 29 (484 B, the lead's code); the height term written first in the one-expression OR 29 (the lead's
// code); the last column and last row named ahead of the pitch 29 (the lead's code); the three zero stores moved ahead
// of the dimension stores 38 (484 B, aligned 32). The height/count EAX/EDX choice stays in all of them.
// M3 lane 14 r147 (H2M_FAST with 0x1dc40/0x1db10, both MATCH; round 51's signed pitch/packed lead re-measured 29 at 484 B,
// only the top block's height/count swap left): on that lead the format call's count through a copy declared just before the
// call 29 (propagated); the clamp's store after the pitch, ahead of the packed word, 71 (486 B); the height part named
// inside the packing (`long rows = (height - 1) << 12;`) 29; the entry as `g_4b4b58 + index` 29; the busy test with the
// flag first 32 (the 29s are the lead's code). All restored.
// M3 lane 15 r135 (h2m fast with 0x1dc40/0x1db10, both MATCH; control 29): the clamp positive-first (`count > 0 ? (count <
// 4 ? count : 4) : 0`) 32; `(void)&height;` at the top 29, `(void)&count;` 29, `(void)&kind;` 29 (all three the same code);
// round 51's signed pitch/packed lead re-measured 29 (484 B), with `(void)&height;` 29 (484 B). All restored.
// M3 lane 11 r160 (h2m fast with 0x1dc40/0x1db10, both MATCH; round 51's lead re-measured 29 at 484 B): on the lead the
// clamp in a `levels` local right after the +0x8c clear, stored after the packing 29 or after the three zero stores 29
// (both the lead's code); the direct clamp store after the packing 32 (483 B, zero in EDX); main's packing with that
// local 29 (main's code); the clamp through a file-local forceinline helper taking the count 29 (the lead's code); 1..12
// probe locals 29 each (no tie). Diagnostics: the call's count as `(long)(short)count` 54, as the stored field 130 (any
// reference to the count at the call keeps the clamp value in EAX). All restored.
// M3 lane 13 r151 (h2m fast with 0x1dc40/0x1db10, both MATCH; round 51's lead re-measured 29 at 484 B, aligned 18): on
// the lead the register parameter `index` declared last (all callers in the file updated; 0x1d770 MATCH) 29 (the
// lead's code: parameter numbering does not move the height/clamp choice); the offset declared right after the clamp
// store 36, after the three zero stores 39; the pitch read from the stored width field 29, the `width - 1` term so 29
// (both forwarded); re-measured the clamp after the packing 32 (483 B). All restored.
// M3 lane 1 r163 (h2m fast with 0x1dc40/0x1db10/0x1d770, all MATCH unless noted; control 29; round 122's lead re-measured
// 29 at 484 B). Reading of the allocator's ranking on that lead: the merged clamp value ranks 36 (three definitions in
// two-candidate blocks and one store in the join block, which references twelve candidates) and is coloured ahead of the
// height's top piece, which ranks 24 (its store, its packing use, minus the four clamp blocks it only crosses), so the
// clamp takes EAX and the height EDX; the count's piece (20) then follows the clamp. The height's piece is that small
// because its three-use range (store, packing, the format call's push; 48) loses its last free register to the data
// pointer (49, EBP) and is cut at the packing. The clamp value ranked anywhere above the height changes nothing; only
// below 24 does the lead give retail's bytes, a 13-point gap that no statement order inside the two blocks retail fixes
// (six stores ahead of the clamp's branch, the rest after its join) can close. Forms: the packing inside `do { } while
// (0)` 29, the levels store inside one 29 (both the lead's code: no block boundary survives to the allocator).
// Diagnostics, restored: the height read at every use through the width parameter's address (an explicit load) 153
// (493 B; 0x1db10, 0x1dc40 and 0x1d770 lost), for the store, the packing and the format call only 152 (493 B).
// Re-measured: main's stores with the signed packing 29 (484 B), the select-first form 38 (483 B: its three-use height
// range keeps EAX to the push at rank 48, so the clamp takes EDX as retail), the count copied and clamped in place 166
// (497 B: the count's whole range then ranks 55 and takes EBP ahead of the data pointer).
// On the lead, the header pointer formed between the packing and the levels store 29 (484 B, the lead's score).
// M3 lane 12 r191 (h2m fast with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29): matched 0x1ddd0's own packing (`long
// pitch = width * sizeof(dword) / 64; ((pitch - 1) << 24) | ((height - 1) << 12) | (width - 1)`, round 51's lead) 29 at
// 484 B, the packing then retail's instruction for instruction (a compile-only screen shows why: `(h - 1) << 12` is
// distributed to retail's `shl; sub`, while `(h << 12) - 0x1000` is factored to `(h + 0xfffff) << 12`, and the long pitch
// keeps `lea; shr 6; shl 0x18` unfolded); on it the packed word as a dword 97 (479 B), the pitch as a dword 29, the pitch
// named at the else arm's top 155 (495 B), the width and height parameters typed dword (declaration, definition) 32, the
// same on main's packing 32 (483 B). Reading of the allocator's ranking on the lead: the height's whole range (store,
// packing, the level loop's shifts) is not worth a register in the first pass, so only its top piece is tried, in the
// fourth pass, after the merged clamp value (36: three definitions in two-candidate blocks, one store in the join block)
// has taken EAX in the first; a forced-ranking search that puts the clamp in EDX leaves 7 (`sub eax, 0x1000` scheduled
// after the pitch terms and EDX for the `width - 1` term), the same 7 with the height term written first in the OR.
// No statement order in the source moves the clamp's pass.
// Roasted-Codes (#1515 comment, 2026-11-26; fast reduced-image scores): the primary header writes and the Register call
// addressed through `g_4b4b58[index]`, with the entry pointer kept for the other fields, 167 (507 B; the scaled index
// stays live and the stores take the global's displacements); only the common-word store so addressed 161 (528 B).
// Register's data argument read as `entry->data` (on the signed-packing, late-levels, header-pointer form) 152 (499 B;
// the height takes the data's EBP and a real field load follows the format call).
// M3 lane 1 r172 (h2m fast with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29): a forced-ranking search over 24
// single decisions finds no match (best 17: the clamp's pick moved from EAX to EDX), so at least two decisions remain.
// Forms: the clamp's middle test as `count < 4 ? count : 4` 30; the clamp with reversed compares (`0 > count ? 0 : 4 <
// count ? 4 : count`) 29 (same code); the clamp stored right after the data store 33; the pitch named as a long and the
// packing as one OR expression of `(x - 1) << n` terms, with the `< 4` middle test 98 (479 B), with the clamp after the
// data store 101 (479 B). All restored.
// M3 lane 2 r156 (h2m fast with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29): the count parameter declared `long
// const` 29; the format call given `entry->width, entry->height` 29 (forwarded); the entry pointer as `s_unknown_01dcc0
// *const` 29 (the three the same code); the +0x7c clear after the two header zero stores 32; the linear flag stored right
// after the data pointer 153 (484 B; 0x1d770 55, 0x1db10 4, 0x1dc40 1). All restored.
// M3 lane 3 r319 (h2m fast with 0x1dc40/0x1db10/0x1d770, all MATCH unless noted; control 29): the select store ahead of
// the header word on main's folded packing 121 (479 B); the busy test as `result = !entry->data && !entry->flag95; if
// (result)` 159 (472 B), with the select first 153 (477 B; 0x1db10/0x1dc40 10, 0x1d770 213); the kind stored right after
// the clamp with the select first 68; round 122's lead re-measured 31 (484 B), on it the kind stored after the levels clamp
// with the select first 52 (484 B). Reading: the merged clamp value is coloured in the first pass (36: its three arm
// definitions at 4 each, its store in the join block at 24) before the height's top piece (fourth pass, 24), so it takes
// EAX; a two-decision forced-ranking search on this body (160 tried) gives 17 at best (the clamp moved to EDX, this body's
// folded packing left). All restored.
// M3 lane 1 r178 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29; round 51's signed pitch/packed lead
// re-measured 29 at 484 B, its packing retail's instructions with the pitch terms scheduled first). Allocator ledger re-read
// on this body: the merged clamp value ranks 36 (+4 in each of its three arm blocks, +24 for its store in the join block
// of 12 candidates) and is coloured in the first pass, taking EAX; the height's top piece (24: its load/store block +12,
// the packing +20, minus 8 for the four clamp blocks it crosses) is coloured in the fourth pass. On the lead: `offset`
// declared bare and set to 0 just ahead of the level loop 147 (493 B); the busy test as a positive arm with `result =
// false;` in the else 29 (the lead's code); the height stored ahead of the width 30; the +0x8c clear after the clamp 33.
// On this body: the missing-data counter as the first arm (`if (!data)`) 150 (487 B). All restored.
// M3 lane 6 r255 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29; round 51's signed pitch/packed lead
// re-measured 29 at 484 B): the level-0 byte size named once (`size = ((width + 63) & ~63) * height * 4`, the loop's
// bytes as `size >> (i * 2)`) ahead of the packing, on the lead 150, on main's packing 150 (the product is computed
// there); named after the register call on the lead 43; on the lead the packing's OR written width term first 29; the
// loop's size written height first 29 (both the lead's code). All restored.
// M3 lane 2 r164 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29): the height stored after the packing
// (its top piece then crosses none of the clamp blocks) 98 (480 B); that with 0x1ddd0's pitch and packing 127 (477 B); the
// packed word typed `long` 29 (same code); the height term as `((dword)height - 1) << 12` beside main's pitch term 96 (479
// B); the packing started from the height term (`packed = height term; packed |= pitch term; packed |= width - 1;`) 29
// (same code). All restored.
// M3 lane 2 r165 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29): the clamp's inner ternary in
// parentheses 29 (same code); matched 0x1ddd0's long pitch and one-expression packing re-measured 29 (484 B: every packing
// instruction retail's, the height term scheduled after the pitch's shifts, height EDX and clamp EAX as before); that with
// 0x1ddd0's select (`packed = entry->flag94 ? packed : 0;` then the store) 29 (484 B); main's packing with the select read
// from the stored flag field 29 (forwarded); the offset declared between the width and height stores 31. All restored.
// M3 lane 2 r166 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH unless noted; control 29): the size-word select as
// an if/else statement 167 (456 B; 0x1db10 10, 0x1dc40 9, 0x1d770 198); the clamp stored after the +0x7c clear and the two
// header zero stores 35; the count stored, then overwritten under `if (count < 0)` / `else if (count > 4)` 34 (485 B: the
// count's own load still takes EAX and the height EDX, so not only the merged clamp value outranks the height); `offset`
// typed dword 29; the clamp through a `long const &` bound to the count 29 (both the same code). All restored.
// M3 lane 1 r184 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29; round 51's signed pitch/packed lead
// re-measured 29 at 484 B; allocator view re-read on it: the merged clamp value 36 takes EAX in the first pass ahead of the
// height's top piece, 24, which then takes EDX; the count's own load, 20, follows the clamp). On the lead: the OR written
// height term first 29, width term first then height and pitch 29 (both the lead's code); the clamp as `count >= 0 ?
// (count <= 4 ? count : 4) : 0` 32; the pitch term as a multiply by 0x1000000 29, with the height term as a multiply by
// 0x1000 as well 29 (both the lead's code). All restored.
// M3 lane 7 r245 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29): `long offset = 0;` declared after the
// clamp's store 36; the loop's per-level bytes without the grouping parentheses 29 (same code); on the round-51 signed
// pitch/packed lead: the clamp written upper bound first 153 (495 B); the dimension stores after the clamp's store 156
// (493 B); the data pointer stored ahead of the width and height 31 (484 B). All restored.
// M3 lane 11 r185 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29; round 51's signed pitch/packed lead
// re-measured 29 at 484 B). LEAD: on round 51's packing with the clamp named (`long element_count = ...;` where main
// stores it) and its store written after the packing, 29 at 484 B, one forced decision is a byte match: the clamp in EDX
// (the search's best, also reached by ranking the clamp below the height's top piece: 23 matches, 31 does not). The
// allocator ranks the clamp 36 (+4 in each of its three arm blocks, +24 for its store in the join block of twelve
// candidates) above the height's top piece, 24 (+12 at its store, +20 at the packing, minus 8 across the clamp's four
// blocks), so the clamp takes EAX first and the height EDX; a legal form needs the clamp below 24 or the height above 36.
// Forms on that lead: the clamp from `count` copied into the local and clamped in place 166 (497 B: the count moves to a
// callee-saved register), as an if/else chain on `count` into the local 29, the local seeded from `count` with the chain
// on `count` 166; the clamp computed after the three clears 35; the store after the flag store 29, after the format word
// 29, after the select's store 132 (496 B), after the format call 124 (496 B); an inline clamp helper with early returns 29,
// clamping its parameter in place 166, with a result local 166, as one returned ternary 29; the field stored in each arm of
// the chain, after the packing 153 (495 B), where main stores it 139 (495 B). All restored.
// M3 lane 11 r187 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29; round 185's lead re-measured 29
// at 484 B). Allocator view of the lead with its score terms: the clamp (36) is coloured with EAX, EDX and EBX free
// and no term against EAX, so it takes EAX; the height's top piece (24) then sees EAX wanted by the count's top piece
// (the clamp's copy partner) and takes EDX. Besides the two rankings, a neighbour of the clamp that wants EAX while
// the clamp is coloured would give retail's pick: the whole count wants EAX (the format call takes it there) but is
// cut two picks earlier, when the data pointer takes EBP, and the result flag wants EAX but is not live there (it is
// set again at each exit). Forms on the lead: the last row and column named for the packing 29; a `dword` clamp
// local 29 (both the lead's code); the clamp as a seeded 0 with `if (count >= 0) levels = count > 4 ? 4 : count;` 43;
// the height stored after the clamp is computed 160 (493 B); the format call ahead of the size-word select 65; the
// clamp copied from `count` and bounded by two statements 166 (497 B, re-measured). All restored.
// M3 lane 5 r266 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH each run; control 29; round 185's lead re-measured
// 29 at 484 B). Ledger of the lead, per block: the clamp 36 = +4 in each of three arm blocks and +24 for its store in
// the join block (twelve candidates there, so the store alone is worth 24); the height's top piece 24 = +12 at its
// store (six candidates), +20 at the packing, -8 for the four arm blocks it crosses; the data pointer 49 is coloured
// before both and cuts the count. So no form with the merged clamp stored in the join block and the height read twice
// there can put the height first: retail needs a third height reference ahead of the packing or a clamp whose store is
// not weighed in that block. Forms on the lead: the height stored a second time just ahead of the packing 161 (495 B:
// both stores stay and the height takes a callee-saved register), stored a second time after the packing 161 (495 B);
// the width stored a second time ahead of the packing 139 (495 B); both stored a second time 165 (500 B) (across the
// clamp's join a repeated field store is not removed, so a shared size helper that stores the dimensions again is not
// the missing read); the clamp's store written between the pitch and the packed word 29 (the lead's code), inside a
// one-pass `do { } while (false)` 29 (same code: no block boundary is left); the height term computed on a 64-bit copy
// of the height, or shifted as a signed or an unsigned 64-bit value and truncated, 29 each, through a `long const *` to
// the parameter 29 (the four the lead's code: the conversions and the address fold). All restored.
// A native parent texture scores 165, native child surfaces 36, both 165, or 161 together with sibling packing.
// One size/format operation on both records scores 165 or 161 with sibling packing. Attaching each surface using
// its level dimensions also scores 165 or 161. Sharing row bytes with level storage scores 140 at packing or 157
// before the clamp. Computing both pitches together scores 154, the full storage size there 89 or before the clamp
// 157. Base-resource registration of the native parent still scores 165. Texture registration alone scores 29.
// Sibling packing with native surfaces and the original parent scores 36.
// Inheriting the parent pixel header by memcpy or pixel-container assignment 177/177; copying just
// the registered data and lock together 40. Taking the parent's SDK reference 192, or through the
// installed surface parent 234. A running registered address 149, with a parent header copy 166.
// Walking the surface range 160, counting installed levels as they are attached 156, range with the
// data/lock copy 202. Clamping the end of the surface range and publishing its count before or after
// the walk 221/206; sibling pitch packing with those ranges 220/206. The 40 still swaps height/count.
// Mip bytes from the previous length with original/sibling packing 167/152. Current child dimensions
// with those packings 180/196. Shrink the input dimensions after registration 117. Surface address
// from the preceding extent with original/sibling packing 180/182. Separate surface address or format pass 139/169.
// Publish the complete parent before or after registration 177/144, the latter with sibling packing 143.
// Registering the local parent preserves length but needs a 0x18 frame. The count and height still exchange registers.
// M3 lane 4 r284 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH each run; control 29; the round-51 signed
// pitch/packed form and round 185's named clamp stored after the packing re-measured 29 at 484 B each). On the round-51
// form: `long offset = 0;` declared just ahead of the level loop 147 (493 B); the pitch and the packed word computed at
// the top of the else arm 157 (495 B); both computed after the +0x8c clear, ahead of the clamp, 31 (483 B: the height
// then takes EAX as in retail, but the packing runs ahead of the clamp's branch and the clamp takes EAX after it); the
// pitch alone there 159 (493 B). On main: the busy test inverted with the setup in the first arm and `result = false`
// in the else 29 (same code). All restored.
// M3 lane 8 r262 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH; control 29; the round-51 signed pitch/packed form
// with round 185's named clamp stored after the packing re-measured 29 at 484 B). On that form: the packed word built in
// three statements on the long 29 (same code); the clamp as 0 then `if (count >= 0) n = count > 4 ? 4 : count;` 43; the
// packing reading the stored height and width 29, the pitch from the stored width 29 (same code: the stores are
// forwarded); the element count stored after the linear select 132 (496 B). Body unchanged.
// Attachment bounded by the request and surface array 102 with either packing. Publishing
// the finished attachment count 161, or 158 with signed pitch. Signed capacity-limited loop
// end 161/185 with original/signed packing. Walking physical slots to the first unrequested
// slot 145/147. Raw request with an array-capacity exit and signed pitch 102.
// M3 lane 12 r216 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH each run; base: the round-51 signed pitch/packed
// form with round 185's `long levels` clamp stored after the packing, re-measured 29 at 484 B). Ranking ledger on it:
// levels 36 (+4 in each of its three arm blocks, +24 for its store in the join block, costed with twelve candidates
// there) against the height's top piece 24 (+12 at its store, +20 at the packing with ten candidates, -8 across the
// four arm blocks); the whole height ranks below zero once the loop is counted and is cut, so the piece competes with
// levels only after it. Forms on the base: the clamp as `if (count < 0) levels = 0; else levels = count > 4 ? 4 : count;`
// 29 (same code); `bool result;` set true at the top of the work arm and in the absent-data arm 88 (483 B, the prologue
// moves); `long levels = count > 4 ? 4 : count; if (levels < 0) levels = 0;` 32; an upper-first if / else-if / else
// chain into levels 153 (495 B); the select as `if (!linear) packed = 0;` then the plain store 117 (480 B). All restored.
// Pixel-rectangle dimensions or a parent surface description each scored 29. Carrying the
// rectangle's base byte span scored 96, the description's byte size 149. With sibling pitch
// packing and a deferred count store these scored 29/138 and 29/148 respectively. Publishing
// the count from the inclusive last surface scored 148, walking to that last index 175,
// or 147/175 with sibling packing. The dimension-only forms retain the count/height swap.
// Reusing the single-level parent's format scored 117, with signed pitch 126. Later linear
// children taking the first or previous format scored 159/159. Reusing both formats scored
// 143, with signed pitch 133. Preparing a linear format after or before registration scored
// 345/331, starting from the parent 350, or 349 with signed pitch. Carrying the format through
// the attachment loop scored 149. Reusing the result variable or the dimension pair for both
// format calls scored 29/29 with identical listings. Keeping the full linear dimensions scored
// 199. Selecting the format level by layout scored 164, with signed pitch 163.
// M3 lane 2 r182 (whole-file screens, base: the round-51 signed pitch/packed form with round 185's `long levels`
// stored after the packing, 29 at 483 B). A forced-ranking search gives a byte match with one forced decision on that
// form: levels ranked below the height's top piece (36 against 24: levels takes 24 of its 36 from its one store in the
// join block, where twelve candidates are referenced; the height piece is +12 at its store, +20 at the packing, -8
// over the four clamp blocks), or levels given EDX. On main's folded packing one such decision still leaves 7. Forms:
// levels clamped lower-first then `if (levels > 4) levels = 4;` 141; the linear byte stored before levels' store 29
// (same code); the 0x40001 header word stored before the linear byte 31; the level loop bounded by levels 158 (frame
// +8); the linear byte stored ahead of the packing 40.
// Free surface slots or excess requests with original/late signed packing scored 166/180 and 181/176.
// Partitioning the request in the clamp arms scored 191/189.
// Carrying its difference from the attached count scored 29/29. Height and count still exchanged registers.
// Sharing column bytes between the height field and level storage scored 166/138, or 165/149 using the last
// row's byte displacement.
// Byte/short attached counts scored 158/130, or 166/142 with late signed packing. The dimension setter for the
// first attached surface scored 171 before parent format setup and 195 after registration.
// M3 lane 13 r188 (fast screen with 0x1dc40/0x1db10/0x1d6f0, all MATCH; control 29). Allocator reading on main's body and
// on the round-51 signed pitch/packed lead with the header pointer: the merged clamp value ranks 36 (a definition in each
// of the three clamp arms and its store in the packing block, which references 12 values) and the height's top piece 24
// (its store, the packing's use, and 8 off for the four clamp blocks it is live across), so the clamp takes EAX first;
// the height needs one more reference in the packing block (+20) to outrank it. Forms: the round-51 lead re-measured 29
// (484 bytes); with `long *header` for the header word and the register call 30 (484); that with the select stored
// ahead of the header word 46 (483); with the three zero stores ahead of the clamp 36; with the linear flag stored
// ahead of the packing 46. Body unchanged.
// Clearing the parent data and lock as a pair scored 156, or 149 with signed packing and a late count.
// Native parent prefix at reset or common-word setup 179/197, child prefix alone 121, both 204/199.
// An early parent format saved or stored at admission scored 169/173, from the recorded dimensions
// before the count clamp 157/158. The size getter after registration, before packing or per child
// scored 179/199/153. Recorded dimensions for all child or all header uses scored 140/140.
// Publishing the parent reference from each surface index scored 172. Acquiring all child references
// during header setup, after registration, or after attachment scored 178/157/156. Clamping total
// references and using them for the header at setup or completion scored 164/175, or 164/177 with
// signed packing and a late child count. Acquiring references individually with the biased clamp
// scored 147 with either packing. Carrying the bounded common word scored 162/179 at setup/completion.
// The individual updates kept the request in EAX and added an increment and decrement to the clamp.
// M3 lane 1 r200 (fast screen with 0x1dc40/0x1db10, both MATCH; control 29). Allocator reading (main and the round-51
// signed pitch/packed lead alike): the merged clamp value ranks 36 (+4 in each of three arm blocks, +24 for its one
// store in the join block of 12 candidates) above the height's top piece, 24 (+12 at its store block, +20 at the
// packing, minus 8 across the four clamp blocks). Forms: the round-51 lead re-measured 29 (484 B); on it the packing
// computed ahead of the clamp's store re-measured 31 (483 B, the zero register in EDX); the linear flag stored right
// after the kind store 153 (484 B; 0x1db10 4, 0x1dc40 1); on the lead the pitch named at the top of the work arm, ahead
// of the kind store, 155 (495 B); the offset declared after the clamp's store 36; the data pointer stored after the
// +0x8c clear 31. All restored.
// With opening/signed pitch packing, recovering the in-range level count from the computed,
// published or registered format scored 174/176, 162/162 and 156/150. Saturating the encoded
// nibble with a signed fallback scored 152/150. Sizing the base surface on a nonnegative,
// positive or capacity-split request scored 142/141, 142/140 and 185/185. Carrying the row
// count for a nonempty chain scored 165/164. Sizing the whole chain before or after attachment
// scored 160/160 and 152/152. The 140 takes the raw request in EDX but holds height in EBP.
// With original/signed packing, separating payload and row padding inside the mip loop scored 116/168.
// Carrying the unpadded pitch to registration scored 167/167, measuring payload at the dimension stores
// 162/162, or measuring both byte counts during packing 160/161. Counting real and unused pixels scored
// 153/158, adding the last row's trailing pad 178/178, counting full and partial row blocks 185/185,
// and extending only unaligned rows 164/173. At 116 height still takes EDX and the function grows by 12 bytes.
// M3 lane 11 r206 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH each run; control 29): `long offset = 0;`
// declared at the function's top, ahead of the data test, 36; as the work arm's first statement, ahead of the kind
// store, 29 (same code); right after the entry pointer, ahead of the busy test, 90 (480 B); a `long levels` declared
// bare at the function's top, assigned the clamp and stored where main stores it, 29 (same code); the data pointer
// stored ahead of the kind 32; re-measured the non-negative-first clamp 32. Body unchanged.
// M3 lane 5 r288 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH unless noted; control 29; the round-51 signed
// pitch/packed form with `long levels` stored after the packing re-measured 29 at 484 B). First-pass ledger re-read on
// it: levels 36 (+4 in each of three arm blocks, +24 at its store, twelve candidates in the join block), the whole count
// 39, the data pointer 49, the whole height 119 (not worth a register, so it is cut; its top piece, 24, comes in the
// fourth pass). Forced-ranking searches on that form: only levels ranked below the height's top piece is a byte match;
// levels raised (40, 50), the whole count ranked below levels (35, 33, bottom) or above the data pointer, and the whole
// height moved either way all leave 29 or worse; the data pointer ranked below levels 152. Arithmetic: with its store in
// the join block levels is at least 12 + 2n (n = that block's candidates) and the height piece at most 2n + 2m - 8 (m =
// the top block's candidates, 6 to 8), so no statement order closes the gap; only a third height reference inside the
// piece does. Forms on that base: width and height as one by-value two-long record parameter (a diagnostic: each field
// read is a load), read at each use, or through named locals for the stores and the packing, or for the format call
// too, 152 each (493 B: the loaded height is one four-reference value and takes EBP from the data pointer); the height
// store written twice in a row 29 (same code: the duplicate is gone before allocation); `__assume(height > 0)` ahead of
// the packing, after the height store, or with an upper bound as well 29 each (same code: no reference is added);
// levels seeded 4 with `if (count < 0) levels = 0; else if (count <= 4) levels = count;` 150 (495 B); the count
// parameter clamped in place by the ternary with the raw request kept in a named local for the format call, named at
// the arm's top or at the clamp, 51/56 (491 B, frame +4: the count then arrives in EDX, so 0x1db10, 0x1dc40 and 0x1d770
// change, and the clamp and packing take retail's registers only through that convention). Body unchanged.
// M3 lane 1 r206 (fast screen with 0x1d6f0/0x1dc40/0x1db10/0x1d770, all MATCH unless noted; control 29; the round-51 signed
// pitch/packed form re-measured 29 at 484 B). Allocator view re-read on that form: the height's three-reference piece
// (store, packing, the format call's push) and the whole count are cut when the data pointer takes EBP (the push
// counts as live at the call, so no scratch register is open to it); what is left of the height is the two-reference top
// piece, 24, with a point against EAX once the count's piece wants the clamp's register; the clamp, 36, has no such
// point and takes EAX first. Forms on that form: the size-word select as a mask (`packed & -(long)linear`) 124 (492 B;
// the linear flag's convention changes, so 0x1db10 7, 0x1dc40 9, 0x1d770 257); the entry bound by reference 29; the data
// parameter read through a `byte *` local 29; the clamp in an unsigned local stored where main stores it 29 (the three
// the form's code); the header word stored ahead of the linear flag 31. All restored.
// M3 lane 2 r192 (fast screen with 0x1dc40, 0x1db10, 0x1d770 and 0x1d6f0, MATCH each run; control 29; round 51's signed
// pitch/packed lead re-measured 29 at 484 B, with the late levels store 29 at 484 B). Ledger on the lead: the clamp's
// value 36 in the first pass (4 in each of its three arm blocks at n2, 24 at its store with twelve candidates in the
// join block), the height's top piece 24 in the fourth (12 in the top block at n6, 20 at the packing at n10, less 8
// across the four clamp blocks), the count's top piece 20 (it then follows the clamp into EAX). The gap is 8 plus
// twice the join block's first-pass count less its fourth-pass count, whatever that block holds, so only the top
// block's count (it would need more than ten) or a third height reference closes it. Forms on the lead: the two
// shifted terms as multiplies by 0x1000000 and 0x1000 29 (484 B, the lead's code), the height term alone so 29 (same
// code), the multiply form on dword locals 97 (479 B: a `dec` ahead of each shift); the three zero stores (+0x7c, +8,
// +0xc) written after the packing 47 (484 B, first +0x7), the same with the late levels store 47. Body unchanged.
// M3 lane 2 r193 (fast screen with 0x1dc40, 0x1db10, 0x1d770 and 0x1d6f0; control 29, round 51's lead 29 at 484 B): the
// linear select written as an if/else of two stores 167 (456 B), on the lead 148 (471 B); as a zero store then an `if
// (linear)` store 168 (454 B), on the lead 165 (457 B) (each of those four also changes the callers: 0x1dc40 9, 0x1db10
// 10, 0x1d770 198); the size zeroed for a non-linear entry (`if (!linear) packed = 0;`) and stored plainly 119 (479 B), on
// the lead 116 (480 B). Retail's `neg; sbb; and` select is the conditional expression's. Body unchanged.
// M3 lane 16 r235 (fast screen with 0x1dc40/0x1db10/0x1ddd0, all MATCH each run; control 29; round 51's signed pitch/packed
// lead rebuilt 29 at 484 B). Allocator view of the lead: the merged clamp 36 is coloured ahead of the height's top piece
// 24 and takes EAX; a forced-ranking search finds the clamp's pick moved to EDX (or the clamp ranked last) leaves 7, all in
// the packing's order (the height term's subtraction scheduled after the pitch term, the width term in EDX). Forms: the
// packing through a new inline size-word helper shared with 0x1ddd0 (0x1ddd0 still MATCH), `dword` parameters 29, `long`
// parameters 29 (the lead's code each); on the dword helper the clamp in a `levels` local stored after the packing 29, with
// the header pointer for the header word and the register call 31; on the lead the clamp's bound as a file-local
// enumerator 29 (same code). All restored.
// M3 lane 1 r211 (fast screen with 0x1dc40/0x1db10/0x1d770/0x1d6f0/0x1ddd0, all MATCH each run; control 29), all on
// round 51's signed pitch/packed form with the clamp in a `levels` local stored after the packing (29, 484 B) unless
// noted: the clamp computed at the top of the work arm, ahead of the kind store, 156 (493 B); as a seeded copy with `if
// (count < 0) ... else if (count > 4)` 166 (497 B); nested with the lower bound outside (`count >= 0 ? (count <= 4 ?
// count : 4) : 0`) 32; computed right before its store, after the packing, 32; main's folded packing with the `levels`
// store after the packing 29. Body unchanged.
// M3 lane 15 r197 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH each run; control 29; round 51's signed
// pitch/packed lead rebuilt 29 at 484 B with the same ledger: the clamp 36 in the first pass, three arm blocks at 4 and
// the join-block store at 24, against the height's top piece 24 in the fourth, 12 at its store and 20 at the packing,
// less 8). Forms on the lead: the pitch as `(width * sizeof(dword)) >> 6` 29; the terms as `(pitch << 24) - 0x1000000`
// and `(height << 12) - 0x1000` 29; the pitch and packing placed after the linear flag's store 41; the busy test
// inverted (`!entry->data && !entry->flag95` with the work arm first, the false result in the else) 29; the height's
// part named (`long rows = height - 1;`) 29 (the 29s the lead's code). Body unchanged.
// M3 lane 12 r236 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH each run; control 29). Allocator view on main: the
// merged clamp 36 is coloured ahead of the height 24 and takes EAX, and the height carries an EAX penalty, so ranking the
// height first alone would still give it EDX. Forms: the busy lookup as a file-local inline returning the unused entry or
// NULL 139 (474 B); round 51's signed packing with the pitch as `((dword)width << 2) / 64` 129 (485 B); round 51's packing
// with that lookup inline 137 (476 B); the clamp positive-first (`count > 0 ? (count < 4 ? count : 4) : 0`) 32, on round
// 51's packing 32 (484 B). Body unchanged.
// M3 lane 11 r215 (fast screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0, all MATCH each run; control 29; round 51's packing
// in 0x1ddd0's own form re-measured 29 at 484 B, with `long levels` stored after the packing 29 at 484 B). Forms on that
// levels form: the level-0 byte size named ahead of the loop and shifted per level 43 (484 B), on main's packing 43
// (483 B); the width and height stored after the packing, in 0x1ddd0's order, 156 (493 B); the height term named
// (`long rows = height - 1;`) right after the height store 42 (479 B), with the pitch named there too 94 (497 B).
// Body unchanged.
// M3 lane 4 r315 (fast screen with 0x1dc40/0x1db10/0x1d770/0x1d6f0/0x1ddd0, all MATCH each run; control 29; allocator
// view on main: the merged clamp, 36, is a first-pass candidate and takes EAX there, while the height's whole range is
// not worth a register in the first pass and its top piece, 24, is only coloured in the fourth). Forms: `long offset =
// 0;` declared between the format call and the register call 141; the clamp as `count >= 0 ? count > 4 ? 4 : count :
// 0` 32; the format call given the stored flag, width and height fields together 29 (forwarded, same code); the level
// loop's counter declared at the work arm's top 29; the entry as `g_4b4b58 + index` 29 (the two the same code). Body
// unchanged.
// M3 lane 6 r298 (fast screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0, all MATCH each run; control 29). Allocator view on
// main: the merged clamp (36: three arm blocks at 4, the join-block store at 24) is coloured in the first pass and takes
// EAX there, while the height only gets a register as a fourth-pass piece (24), so no ranking between the two can
// decide it; EAX has to be taken over the clamp's range before the first pass reaches it. Forms, top stores reordered
// with everything else as main: the +0x8c clear ahead of the data store 31; the kind stored after the data store 29;
// the kind stored after the +0x8c clear 29 (both the same code); `long offset = 0;` declared after the clamp's store
// 36; the +0x8c clear right after the kind store 32. Body unchanged.
// M3 lane 5 r303 (H2M_FAST with 0x1dc40/0x1db10/0x1d770/0x1ddd0, all MATCH each run; control 29). Allocator view on
// round 51's packing with `long levels` stored after the packing (29, 484 B): levels, 36, is coloured in the first pass
// with no register scores and takes EAX; the height's top piece (24, two references) is coloured later with a point
// against EAX; a forced-ranking search's one match is still levels picking EDX. On the select-first form (round 51's
// packing, the clamp stored where main stores it, the select ahead of the header word: 38, 483 B, the top block retail's)
// the height's piece holds three references (store, packing, the format call's push) and ranks 48, so it keeps EAX up
// to the push, where retail reloads it from the stack, and the select moves to EBX. Forms: round 51's lead with the
// height term first in the one-expression OR 29 (484 B, the lead's code); that lead with the select ahead of the header
// word 41; the select-first form re-measured 38, with the select read from the stored flag 38, with the height term
// first 38, with a `long *header` for the header word and the register call 46. Body unchanged.
// M3 lane 1 r223 (fast screen with 0x1dc40/0x1db10/0x1d770, all MATCH unless noted; control 29 at 483 B; the round-51
// signed pitch/packed form with the clamp in a `long levels` local stored after the packing re-measured 29 at 484 B).
// Ledger on that form: the clamp value ranks 36 (its three definitions 4 each in two-candidate blocks, its one store
// 24 in the join block of twelve referenced candidates) and is coloured ahead of the height's top piece (24: +12 at
// the height store, +20 at the packing, -8 for the four clamp blocks it crosses without a reference), so it takes
// EAX and the height EDX. A forced-ranking search repeats the earlier result, one decision from a byte match (the
// clamp value in EDX, or its rank at the bottom; moving it by one or two places, 31 to 50, changes nothing), so a
// form has to take 13 points off the clamp value or add 13 to the height piece without giving the whole height a
// callee-saved register. Forms on that base: the packing written inside the select, no packed local, with the levels
// store before it 173 (453 B; 0x1db10 10, 0x1dc40 10, 0x1d770 213: the format helper's register arguments change),
// with the clamp stored at its own place 173, with the levels store after the select 160; the select as an `if
// (linear)` around the packing with packed seeded 0 154 (491 B; 0x1db10 12, 0x1dc40 13, 0x1d770 276); the clamp in two
// statements, `count > 0 ? count : 0` then `levels < 4 ? levels : 4`, 141 (485 B); the zero arm as an if with the
// upper clamp a ternary in the else 29 (484 B, the base's code); the upper bound tested first 153 (495 B). Body
// unchanged.
// M3 lane 13 r212 (fast screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0/0x1d6f0, all MATCH unless noted; control 29; the
// round-51 signed pitch/packed form with `long levels` stored after the packing re-measured 29 at 484 B). A
// forced-ranking search on that form again: the clamp value given EDX, left out of the first colouring pass, or ranked
// at the bottom is a byte match; ranked 31 it is not, and ranked 40 or 50 (above the data pointer) nothing changes, so
// the clamp's place against the data pointer is no lever. Forms on that base: the clamp through a forceinline helper
// taking the value's address, on a copy of the count, 166 (497 B, the in-place form's code); through a forceinline
// helper writing its result through a pointer 29 (same code); the two header clears chained in reverse
// (`sub_header[2] = sub_header[1] = 0`) 29 (same code); the count clamped in place in the parameter with the format
// call fed a raw copy made first 56 (491 B, first +0x0: the written parameter moves the calling convention; 0x1db10 10,
// 0x1dc40 9, 0x1d770 198); the +0x8c clear as the work arm's first statement 33; right after the offset, ahead of the
// dimension stores, 32. Body unchanged.
// M3 lane 16 r250 (fast screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0, all MATCH each run; control 29). Forms: the two
// sub-header clears as one eight-byte `memset` 156 (493 B), on round 51's signed pitch/packed lead 155 (493 B); the
// result left unset at the top and set true in the work arm and in the absent-data arm 98 (480 B), on round 51's lead
// 94 (483 B); the kind parameter `dword` 29 (same code). Body unchanged.
// M3 lane 4 r320 (fast screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0, all MATCH each run; control 29). Ledger on round 51's
// signed pitch/packed lead (29, 484 B): the clamp value ranks 36 and takes EAX, the height's top piece ranks 24 (two
// references) and takes EDX. Forms: the height and count parameters `long const` 29 (same code); the lead's terms
// written shift-then-subtract in one expression on the pitch local 29 (484 B); main's packing with the height term
// as a signed `(height - 1) << 12` 96 (479 B); the lead's pitch as `(dword)width * 4 / 64` 29; on the lead the level
// byte count as aligned width times 4 times height 29, with the height first 29 (the 29s the lead's code). Body
// unchanged.
// M3 lane 1 r226 (reduced-image screen with 0x1db10/0x1dc40/0x1d770/0x1ddd0, all MATCH each run; control 29; the
// round-51 signed pitch/packed lead re-measured 29 at 484 B). Forms on that lead: the select written as 0x1ddd0 writes
// it (`packed = entry->flag94 ? packed : 0;` then the store) 29 (same code); the packing ahead of the clamp, after the
// +0x8c clear, 31 (483 B: the zero register moves to EDX and the clamp arms follow the packing); the width and height
// parameters `dword` (0x1ddd0's types) at the definition and its declaration 32; the width and height stores after the
// packing (0x1ddd0's order) 156 (493 B); the data pointer stored first in the work arm 32. Body unchanged.
// M3 lane 14 r213 (reduced-image screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0/0x1d6f0, all MATCH each run; control 29; the
// round-51 signed pitch/packed lead with the late levels store re-measured 29 at 484 B). Allocator view re-read on the
// lead: the whole count and the three-reference height are cut when the data pointer takes EBP; the clamp local (36) is
// then coloured ahead of the height's top piece (24) and takes EAX, and the count's piece follows it; the height piece
// carries no point against EAX until the clamp is placed, so coloured first it would take EAX. Forms on the lead: the
// clamp as a copy and two sequential ifs 166 (497 B); as an if / else-if / else chain on a bare local 29 (the lead's
// code); the height's row count (`height - 1`) named ahead of the clamp and shifted in the packing 42 (479 B: the `dec`
// moves into the top block, the height still in EDX); the pitch named ahead of the clamp 159 (493 B); the clamp's first
// test in a bool ahead of the kind store 29 (the lead's code); the whole clamp local ahead of the kind store 156 (493
// B); the lower bound in the local and the upper bound as a ternary in the store 153 (495 B). Body unchanged.
// M3 lane 1 r227 (reduced-image screen with 0x1dc40, MATCH each run; control 29). The round-51 signed pitch/packed lead
// re-measured 29 (484 B); with the header pointer for the header word and the register call and the clamp in a `long
// levels` local stored after the packing (r122's lead) 29 (484 B). Allocator view of that lead: the levels value ranks
// 36 (B5/B7/B8 +4 each, its store +24) and is coloured ahead of the height's split piece (24) and the count's (20), so
// it takes EAX; in a forced-ranking search the levels value placed last, or given EDX, is a byte match (on the plain
// round-51 lead, levels given EDX still leaves 7: the height term's `sub` and the width term scheduled around the 0x78
// store). Forms on r122's lead: the levels local computed after the three zero stores 35; computed ahead of them with the
// packing also ahead of them 47; the packing ahead of the levels local 31 (483 B: the packing then precedes the clamp);
// the header pointer formed at the top of the work arm 42; the levels local computed ahead of the +0x8c clear 33. Body
// unchanged.
// M3 lane 4 r322 (fast screen with 0x1dc40/0x1ddd0, both MATCH each run; control 29). The round-51 signed
// pitch/packed lead re-measured 29 (484 B; aligned 18 against main's 21), with r122's late levels store 29; a
// forced-ranking search on the latter again gives the levels value EDX, or ranked last, as the one byte match. New
// forms on the late-store lead: the levels local typed `short` 142 (495 B), `dword` 29; its store between the pitch
// and the packed value 29; the pitch ahead of the three zero stores with the packed value after them 29; the packed
// value after the flag store 41; the levels store after the select 132 (496 B), after the format call 124 (496 B).
// Body unchanged.
// M3 lane 3 r371 (reduced-image screen with 0x1dc40/0x1d770, both MATCH each run; control 29; r122's lead (signed
// pitch/packed, `long levels` stored after the packing, `long *header` for the header word and the register call)
// re-measured 29 at 484 B). Allocator view of that lead: the levels value is coloured in the first pass (36) and takes
// EAX, while the whole height fails there (weighted cost <= 0) and its top piece (24) is only coloured in the fourth
// pass, beside the count's piece (20); so the height can only reach EAX if the levels value leaves the first pass or the
// whole height survives it. Forms on the lead: the select stored through the header pointer 29 (same code); the select
// and the format result through it 158 (471 B); the header pointer formed ahead of the two zero stores and used for
// them 157 (488 B); the clamp as an if / else-if / else on a bare `levels` 29 (same code); `levels` declared at
// function scope 29 (same code). Body unchanged.
// M3 lane 3 r372 (reduced-image screen with 0x1dc40/0x1d770, both MATCH each run; control 29; r122's lead re-measured 29
// at 484 B). Allocator ledger on the lead: levels 36 (three clamp blocks +4 each, its store in the packing block +24)
// against the height's top piece 24 (kind block +12, packing block +20, -8 over the four clamp blocks it spans unread),
// so levels takes EAX first; the piece would need a second reference in the packing block (40) to go first. Forms on
// the lead: the levels store right after the three zero stores 28 (484 B, the swap unchanged); the packing as three
// statements on the signed terms 29; `register long levels` 29; `levels` declared bare ahead of the kind store and
// assigned at the clamp 29; the pitch declared bare there 29; the 28 form without the header pointer 29. Body unchanged.
// M3 lane 2 r215 (reduced-image screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0, all MATCH each run; control 29; the
// round-51 signed pitch/packed lead with `long levels` stored after the packing re-measured 29 at 484 B). Allocator
// ledger re-read on the lead: the levels value 36 (its three arm definitions +4 each, its store +24 in the join block
// at twelve referenced candidates) against the height's two-reference top piece 24 (+12 at its store, +20 at the
// packing, -8 over the four clamp blocks); a forced-ranking search again matches only with the levels value ranked
// last, and ranked 40 or 50 it changes nothing. The height's three-reference piece (store, packing, the format call's
// push) ranks one below the data pointer and loses its last register when the data pointer takes EBP, which is where
// the two-reference piece comes from; with the select ahead of the flag store that piece keeps EAX to the push (41)
// because EBX is still free for the select there. The copy-clamped-in-place form (166) is the count's whole web at 55
// against the data pointer's 53, so the count takes EBP first. Forms on the lead: the index parameter declared last
// (definition, declaration and every call) 29 (same code); a second `result = true;` after the level loop 47 (EBX
// saved ahead of EDI, the swap unchanged); the upper test as `4 < count` 29; the clamp as an if / else-if / else chain
// with a compiled-out-statement marker (`do {} while (false);`) in the two constant arms 29, in the count arm and at
// the join 29 (the three the lead's code). Body unchanged.
// M3 lane 12 r250 (reduced-image screen with 0x1dc40, MATCH each run; control 29; r122's lead without the header
// pointer change re-measured 31 at 484 B, the height/count swap and the header lea's place left). Allocator view of
// that lead: the clamp (36, refs 4) is coloured ahead of the height's top piece (24, refs 2) and takes EAX; the count's
// own piece (20) then follows the clamp into EAX. Forms on the lead: the clamp as a copy of the count with the two
// tests on the count assigning the copy 165 (497 B); the copy made ahead of the kind store and clamped in place by
// the ternary at the clamp 168 (503 B); the lower bound as a ternary and the upper bound as an if on the local 140
// (485 B); the entry bound as a reference (`entry.`) 31 (the lead's code); the three zero stores as one chained
// assignment 33. Re-measured listed forms: the upper bound tested first 153 (495 B), the entry formed at the top 38.
// Body unchanged.
// M3 lane 8 r302 (reduced-image screen with 0x1dc40/0x1db10/0x1d770, all MATCH unless noted; control 29; r122's lead
// re-measured 29 at 484 B with the header pointer formed ahead of the flag store, 31 with it after). Allocator view on
// the lead: the levels value is coloured in the first pass (36) while the whole height fails and its top piece (24) is
// only coloured in the fourth pass, so the levels value picks first; every candidate live across the kind block carries
// a one-point EAX score and the levels value none. Forms: on the 31 base, the height stored a second time ahead of the
// clamp (diagnostic) 33; on the lead, the packing accumulated from the width term (`packed = width - 1; packed |= ...`)
// 29 (same code); a redundant `if (levels > 0)` around the level loop 160 (511 B); `if (entry->element_count > 0)`
// around it 36 (484 B); the select as `-(long)linear & packed` 125 (492 B; 0x1dc40 9). Body unchanged.
// M3 lane 16 r258 (reduced-image screen with 0x1dc40, MATCH each run; control 29; r122's lead re-measured 31 with the
// header pointer formed after the flag store, 29 ahead of it). Allocator view of the select-first form (38, 483 B, its
// top block retail's): there the height's piece holds three references (store, packing, the format call's push) at 48
// and takes EAX ahead of the clamp (36, EDX), so the select moves to EBX; on the lead the clamp carries no EAX score at
// all, so EAX has to be taken over its range by something ranked above it. Forms: on the select-first form the format
// call given the stored height field 38 (same code); on the lead the levels store after the flag store 29 (same code),
// after the header word 35; the clamp as `long levels = 0; if (count >= 0) levels = count > 4 ? 4 : count;` 43; as
// `count >= 0 ? (count > 4 ? 4 : count) : 0` 32. A forced-ranking search over 16 builds on the select-first form found
// nothing below 38. Body unchanged.
// M3 lane 5 r316 (reduced-image screen with 0x1dc40, 0x1db10 and 0x1d770, all MATCH each run; control 29; r122's lead
// re-measured 29 at 484 B): the clamp through the existing PIN_126660 macro 29; the register call in the SDK's member
// form on the header 29; on the lead the member-form call 29, the levels local through the macro 29, both 29 (all the
// same code as their base: the macro is the ternary, and the member form expands to the same inline call). Body
// unchanged.
// M3 lane 1 r236 (reduced-image screen with 0x1dc40, 0x1db10 and the file's other ten functions, all MATCH each run;
// control 29): the entry's first, +0x7c and +0x8c words declared as `long` members (kind, total bytes, handed-out
// bytes) in place of `*(long *)` casts of byte arrays, every use in the file, 29 (same code); r122's lead on those
// members 29 (484 B, the lead's code); the header and level words also as the platform's texture and surface records
// (members in place of the `sub_header[n]` and `elements[i][n]` casts) 29 (same code); the lead on those records 29
// (484 B); that with a texture-record pointer local for the header word, the select, the format store, the register
// call and the loop 159 (469 B). Allocator view of the lead: the levels value (36: three arm definitions and its store
// in the 12-candidate join block) is coloured in the first pass and takes EAX; a forced-ranking search over 24 builds
// on the lead found one match, with the levels value given EDX, and nothing else below 29. Body unchanged.
// M3 lane 8 r306 (reduced-image screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0, all MATCH each run; control 29): the clamp
// as an if / else-if / else storing the element count field in each arm 140 (495 B); as `__min(__max(count, 0), 4)` 140
// (484 B); as `__max(__min(count, 4), 0)` 145 (495 B); the raw count stored into the field and clamped there in place
// by an if / else-if 34 (485 B); the +0x8c clear moved after the two sub-header clears 36. Body unchanged.
// With signed pitch and the bounded count stored after packing, a count pointer through the loop or just
// through the store scored 28/28 (NOT kept: 484 bytes, count still in EAX). Packing from the height
// destination or both dimension destinations 143/173. Layout pointer for the size test 146, store alone
// 31, both format calls 160, all layout uses 155. Parent size, format or data/lock pointers 29/29/29.
// Selecting size before layout 29, storing size through its pointer before the common word 48 (height
// in EAX and count in EDX, but EBX saved before the clears). Seeding capacity in the nonnegative arm
// 138, separate upper then lower or lower then upper limits testing the raw count 43/166.
// M3 lane 8 r307 (reduced-image screen with 0x1dc40/0x1db10/0x1d770/0x1ddd0, all MATCH each run; control 29): the width
// term as `(dword)width - 1` 29; the pitch product computed signed and cast, `(dword)(width * 4) / 64`, 29; the pitch
// factored as `(((dword)width * 4) / 64 - 1) << 24` 31 (479 B: `lea [w*4]; shr 6` then stay unfolded as retail's, but
// `dec; shl 0x18` where retail has `shl 0x18; sub 0x1000000`); the height factored as `((dword)height - 1) << 12` 96 (479
// B: `dec; shl 0xc`); the pitch with unsigned literals 29 (same code); the height part on the signed height 29; the
// height part as `+ 0xfffff000` 29; the pitch part as `+ 0xff000000` 29 (the three the same code: our build still
// emits `add 0xfffff; shl 0xc` for the height where retail has `shl 0xc; sub 0x1000`); the factored pitch with the
// signed height 31 (479 B); pitch, height and packed all signed 151 (495 B). Body unchanged.
// With signed pitch and the bounded count stored after packing, a count pointer through the loop or just
// through the store scored 28/28 (NOT kept: 484 bytes, count still in EAX). Packing from the height
// destination or both dimension destinations 143/173. Layout pointer for the size test 146, store alone
// 31, both format calls 160, all layout uses 155. Parent size, format or data/lock pointers 29/29/29.
// Selecting size before layout 29, storing size through its pointer before the common word 48 (height
// in EAX and count in EDX, but EBX saved before the clears). Seeding capacity in the nonnegative arm
// 138, separate upper then lower or lower then upper limits testing the raw count 43/166.
// M3 lane 16 r265 (reduced-image screen with 0x1db10, 0x1dc40 and 0x1d770, all MATCH unless noted; control 29).
// Allocator view on main: the clamped count's value (priority 36) is coloured ahead of the height's top piece (24) and
// takes EAX, where retail keeps the height. Forms: the signed pitch/packed form with the clamp in a `levels` local
// stored after the packing and `long *header` for the header word and the register call, as spelled here, 158 (471 B);
// `offset` declared just ahead of the level loop 110 (480 B); `levels` copied from `count` at the block top and clamped
// in place before its store 174 (503 B; 0x1db10 5, 0x1dc40 5, 0x1d770 159), the same with if / else-if 174 (same
// callers); `levels` copied after the kind store and clamped in place 168 (497 B); the clamp as `count >= 0 ? count > 4
// ? 4 : count : 0` 32 (first +0x11). Body unchanged.
// @retail 0x1df20
bool function_1df20(long index, long kind, long width, long height, bool alternate, bool linear, long count, void *data)
{
    bool result = true;
    if (data)
    {
        s_unknown_01dcc0 *entry = &g_4b4b58[index];
        if (entry->data || entry->flag95)
            result = false;
        else
        {
            *(long *)entry->unknown00 = kind;
            long offset = 0;
            entry->width = width;
            entry->height = height;
            entry->data = data;
            *(long *)entry->unknown8c = 0;
            entry->element_count = count < 0 ? 0 : count > 4 ? 4 : count;
            *(long *)entry->unknown7c = 0;
            entry->sub_header[1] = 0;
            entry->sub_header[2] = 0;
            dword packed = ((((dword)width * 4) / 64) << 24) - 0x1000000;
            packed |= ((dword)height << 12) - 0x1000;
            packed |= width - 1;
            entry->flag94 = linear;
            entry->sub_header[0] = 0x40001;
            entry->sub_header[4] = linear ? packed : 0;
            entry->sub_header[3] = function_1d6f0(linear, alternate, count, width, height);
            D3DResource_Register((D3DResource *)entry->sub_header, data);
            for (long i = 0; i < entry->element_count; ++i)
            {
                long bytes = (((width + 63) & ~63) * height * 4) >> (i * 2);
                entry->elements[i][0] = 0x50001;
                entry->elements[i][1] = entry->sub_header[1] + offset;
                entry->elements[i][2] = entry->sub_header[2];
                entry->elements[i][4] = entry->sub_header[4];
                entry->elements[i][3] = function_1d6f0(linear, alternate, 1, width >> i, height >> i);
                entry->elements[i][5] = (long)entry->sub_header;
                ++entry->sub_header[0];
                offset += bytes;
                *(long *)entry->unknown7c += bytes;
            }
        }
    }
    else if (g_55e6c0 < 10)
        ++g_55e6c0;
    return result;
}

long function_12d400(long type, long size, long user_data, long update, long release);

// @retail 0x1dc40
bool function_1dc40(long index, long width, long height)
{
    (void)&width;
    (void)&height;
    long size = ((width + 63) & ~63) * height * 4;
    long active = g_485898 >= 4 && g_485898 <= 7;
    void *data = (void *)function_12d400((long)((byte)active != 0) + 1, size, index, 0, (long)function_1db90);
    if (data)
        XPhysicalProtect(data, size, PAGE_READWRITE | PAGE_WRITECOMBINE);
    return function_1df20(index, 3, width, height, false, true, 1, data);
}

struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;
extern long g_4b9970[12];

// @retail 0x1de50
void function_1de50(void)
{
	for (long index = 0; index < 39; ++index)
	{
		s_unknown_01dcc0 *entry = &g_4b4b58[index];
		if (entry->flag95)
		{
			if (!entry->data || D3DResource_IsBusy((D3DResource *)entry->sub_header))
				continue;
			long i;
			for (i = 0; i < entry->element_count; ++i)
			{
				if (D3DResource_IsBusy((D3DResource *)entry->elements[i]))
					goto entry_in_use;
			}
			function_12d520((long)entry->data);
		}
		else if (entry->data)
			continue;
		entry->width = 0;
		entry->height = 0;
		entry->data = 0;
		entry->flag95 = 0;
		*(long *)entry->unknown00 = 0;
	entry_in_use:;
	}
	bool needed = false;
	if (g_510c50 && ((byte *)g_510c50)[5])
		needed = true;
	else if (g_4b9970[0] != NONE && g_4b9970[0] != 0)
		needed = true;
	if (!needed)
	{
		if (g_4b4b58[18].data && !g_4b4b58[18].flag95)
			g_4b4b58[18].flag95 = 1;
	}
	else if (!g_4b4b58[18].data)
		function_1dc40(18, 640, 480);
}

PRIVATE __forceinline void *allocate_entry_bytes(long index, long size)
{
    void *result = (byte *)g_4b4b58[index].data + *(long *)g_4b4b58[index].unknown8c;
    *(long *)g_4b4b58[index].unknown8c += size;
    return result;
}

/* Entry 9's allocations start again twice below: each restart hands out
   the entry's data itself and sets the offset past that first block. */
// @retail 0x1d770
bool function_1d770()
{
    bool success;
    void *data;
    success = (function_1db10(1, 640, 480, 1, false)) &&
        (function_1df20(5, 2, 320, 240, false, true, 1, allocate_entry_bytes(1, 307200))) &&
        (function_1df20(6, 2, 320, 240, false, true, 1, allocate_entry_bytes(1, 307200))) &&
        (function_1db10(9, 512, 512, 1, true)) &&
        (function_1df20(10, 2, 128, 128, false, true, 1, allocate_entry_bytes(9, 65536))) &&
        (function_1df20(11, 2, 128, 128, false, true, 1, allocate_entry_bytes(9, 65536))) &&
        (function_1df20(12, 2, 128, 128, false, true, 1, allocate_entry_bytes(9, 65536))) &&
        (*(long *)g_4b4b58[9].unknown8c = 92160, function_1df20(7, 2, 160, 120, false, true, 1, g_4b4b58[9].data)) &&
        (function_1df20(8, 2, 160, 120, false, true, 1, allocate_entry_bytes(9, 92160))) &&
        (function_1df20(19, 2, 320, 240, false, true, 1, allocate_entry_bytes(9, 307200))) &&
        (function_1df20(13, 2, 256, 256, false, false, 3, g_4b4b58[9].data)) &&
        (*(long *)g_4b4b58[9].unknown8c = 524288, function_1df20(21, 2, 512, 256, false, false, 1, g_4b4b58[9].data)) &&
        (function_1df20(22, 2, 512, 256, false, false, 1, allocate_entry_bytes(9, 524288)));
    *(long *)g_4b4b58[9].unknown8c = 0;
    if (!success) goto failure;
    data = allocate_entry_bytes(9, 307200);
    if (!function_1df20(25, 2, 320, 240, false, true, 1, data)) goto failure;
    data = allocate_entry_bytes(9, 307200);
    if (!function_1df20(26, 2, 320, 240, false, true, 1, data)) goto failure;
    data = allocate_entry_bytes(9, 307200);
    if (!function_1df20(27, 2, 320, 240, false, true, 1, data)) goto failure;
    if (!function_1df20(23, 2, 320, 240, false, true, 1, g_4b4b58[1].data)) goto failure;
    if (function_1db10(15, 64, 64, 0, false))
        return true;
failure:
    return false;
}

