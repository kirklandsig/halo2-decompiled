#include "unknown_11c920.h"
#include <string.h>
#include <xmmintrin.h>
#include "globals.h"
#include "data_array.h"
#include "physical_memory.h"

// @flags /O2 /arch:SSE /Gr

/* the physical memory allocator (physical_memory.h): a named, doubly linked
   list of blocks kept in a data array that follows the object */

// @retail 0x13d170
void function_13d170(s_physical_object *manager, const char *name, long page_count, long page_shift, long maximum_count, physical_block_delete_proc delete_proc, physical_block_busy_proc busy_proc, physical_block_state_proc state_proc, c_data_allocator *allocator)
{
	s_record_pool *data = (s_record_pool *)(manager + 1);

	function_16b5f0(data, name, maximum_count, sizeof(s_physical_block), 0, g_46875c);
	data->valid = 1;
	record_pool_release_all(data);

	memset(manager, 0, sizeof(s_physical_object));
	strncpy(manager->name, name, 0x20);
	manager->name[0x1f] = 0;
	manager->delete_proc = delete_proc;
	manager->busy_proc = busy_proc;
	manager->state_proc = state_proc;
	manager->page_count = page_count;
	manager->page_shift = page_shift;
	manager->first = NONE;
	manager->blocks = data;
	manager->time = 1;
	manager->signature = 0x77656565;
	manager->state = 0;
	manager->allocator = allocator;
	manager->last = NONE;
	for (long i = 0; i < 8; i++)
		manager->limits[i] = 0x7fffffff;
}

// @retail 0x13d230
void physical_memory_reset_time(s_physical_object *physical)
{
	s_record_pool_iterator iterator;
	s_physical_block *block;

	iterator.data = physical->blocks;
	physical->time = 0x101;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((block = (s_physical_block *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		dword age = 0x7fffffff - block->time;

		if (age > 0x100)
		{
			block->time = 0;
		}
		else
		{
			block->time = 0x100 - age;
		}
	}
}

// @retail 0x13d2b0
void physical_memory_flush(s_physical_object *physical)
{
	s_record_pool_iterator iterator;

	iterator.data = physical->blocks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		physical->block_delete(iterator.datum_index);
	}
}

/* frees a block: the owner's delete callback, then unlinks it */
// @retail 0x13d830
void s_physical_object::block_delete(long handle)
{
	s_physical_block *entry = &((s_physical_block *)blocks->data)[handle & 0xffff];

	if (delete_proc)
		delete_proc(handle);

	if (entry->previous != NONE)
		((s_physical_block *)blocks->data)[entry->previous & 0xffff].next = entry->next;
	else
		first = entry->next;

	if (entry->next != NONE)
		((s_physical_block *)blocks->data)[entry->next & 0xffff].previous = entry->previous;
	else
		last = entry->previous;

	record_pool_release(blocks, handle);
}

PRIVATE __forceinline byte *function_13d8b1(s_record_pool_iterator *arg_1)
{
	s_record_pool *local_1 = arg_1->data;
	long local_2 = data_find_index(local_1, arg_1->index + 1);
	byte *local_3;
	if (local_2 != NONE)
	{
		local_3 = local_1->data + local_1->size * local_2;
		arg_1->index = local_2;
		arg_1->datum_index = (*(short *)local_3 << 16) | local_2;
	}
	else
	{
		arg_1->index = local_1->maximum_count;
		arg_1->datum_index = NONE;
		local_3 = 0;
	}
	return local_3;
}

/* resizes the allocator to a number of pages, freeing the blocks past its end */
// @retail 0x13d8b0
void s_physical_object::method_13d8b0(long pages)
{
	s_record_pool_iterator iterator;
	s_physical_block *block;

	iterator.data = blocks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((block = (s_physical_block *)function_13d8b1(&iterator)) != NULL)
	{
		if (block->offset + block->pages > pages)
		{
			block_delete(iterator.datum_index);
		}
	}
	page_count = pages;
}

// @retail 0x13d950
long physical_memory_used_pages(s_physical_object *physical, long age)
{
	long result = 0;
	s_record_pool_iterator iterator;
	s_physical_block *block;

	iterator.data = physical->blocks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((block = (s_physical_block *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if ((dword)(block->time + age) >= (dword)physical->time || physical->busy_proc && physical->busy_proc(iterator.datum_index))
		{
			result += block->pages;
		}
	}
	return result;
}

struct s_physical_block_view;
bool physical_memory_candidate_is_better(s_physical_object const *physical, s_physical_block_view const *a, s_physical_block_view const *b);

struct s_block_candidate
{
	long previous;
	dword time;
	long offset;
	long pages;
};

#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* a walk over the blocks, the current one ahead of the iterator */
struct s_physical_block_iterator
{
	s_physical_block *block;
	s_record_pool_iterator iterator;
};

// MiniMax D (11-20): no new form, no lower score (201): re-measured the second age clamped as MAX(physical->time - best.time, 0), 209, worse, and read retail's default arm instruction by instruction: retail clamps both ages, keeps the age in ECX and the best age in EDX, loads the best pages into EAX and makes the best's product last; ours folds the second clamp away, keeps the age in EAX and folds the best pages into the multiply. The remaining structural difference is the block placement: retail's case 1 and case 0 blocks sit between the default arm and the merge, ours are jump-threaded past the loop.
// MiniMax S (11-16): no new form, no lower score (201): the default arm still clamps both ages as retail does, but the age lands in EAX with the mask in ECX against retail's ECX and ECX, and the best-pages product still folds the stack slot instead of loading it into EAX; clamping the second age as well measures 209 in this build, worse, and the case 0 and case 1 blocks still sit after the loop instead of in place between the default arm and the merge, so the merge's block placement is what differs.
// MiniMax G (11-18): no new form, no lower score (201): the age still lands in EAX with the mask in ECX against retail's
// ECX and ECX, the best-pages product still folds the stack slot instead of loading it into EAX, and the case 0 and case 1
// blocks still sit after the loop instead of between the default arm and the merge.
// score 201 (was 201): MiniMax I (11-16, round 2): no new form, no lower score: clamping the second age as well
// (`MAX(physical->time - best.time, 0)`) measures 209, worse - the clamp restores retail's mask, but the age lands in
// EAX with the mask in ECX against retail's ECX and ECX, and the best-pages product still folds the stack slot instead
// of loading it into EAX; the 194 form in the notes below is a seven-point gain under the bar. GB8 (38 fast trials,
// 7 peers MATCH): without a one-caller helper, `if (!have_best)` around the switch 255, nested ternary case 0 209,
// `better = false; if (...) better = true;` inside case 0 209 (223 with two-stage insert/uninit better), and a
// block-scoped `bool older = false; if (...) older = true; better = older;` 221/218 (recovers retail's exact in-place
// case 0 and case 1 block layout without a helper, masked 37, but swaps default-arm EAX/ECX and is match-only); on the
// match-only case-0 helper + two-stage insert base (96 at 1213 B, first diff +0x338; with `at_head` 83 at +0x356,
// aligned 23), inline block-insert helper 96, before-pointer stage 2 96/109, single-stage head/reversed-else 96/100,
// ternary next 121/100, direct pool reads 97, single `entry->previous = NONE` 102/92 (drops hoisted `or edi, -1` before
// `cmp eax, -1` but CSEs `-1` into `esi` so `or ebx, -1` disappears), `after` pointer in head-nonempty 96/83, `pages +
// best.offset` / `function_13d8b1` / `ranges_overlap` inline / walk rank trials 96/94/83 (walk still lacks `mov edx, edi;
// cmp eax, edx` and `at_head` leaves `sete dl; test dl, dl`). Body unchanged.
// M3 lane GD r3 (36 fast trials across 3 batches, 7 peers MATCH; control 201 at 1214/1213 B): rebuilt the match-only
// 37 form (size_to_pages + candidate_older + dual MAX(x,0) + (i+1)%256 at both uses + two-stage insert with first_block
// inside else -> 37 at 1213 B, +0xcc, every stack offset and deletion-walk instruction verbatim; only lines 72-73
// head/tail order, 6 iterator bit-scan EBX/EDI lines, and result=EBX/NONE=EDI with hoisted `or edi,-1` remain). On
// the 37 base: forceinline delete_overlapping 37, insert_block 37, allocate_block 346, delete+allocate 346, link_block
// 83, single entry->previous=NONE 71, forceinline size_to_pages 37, handle local 37, nested limit clamp 344, prev local
// 37, function_13d8b1 iterator 37, lifted `if (result != NONE) ... else if` 37, inverted `if (result == NONE)` 355,
// for-header increment 37, ternary size_to_pages 384, (size, page_shift) helper args 37, nested/commuted walk 37,
// inline-ref candidate_older 37, `!= NONE` insert arms 77, dword result 37, block-scoped older + size_to_pages 210,
// `end = best.offset + pages` before walk 383; diagnostic walk_pages recompute 198 (flips bit-mask, result=EDI,
// NONE=EBX, and epilogue to retail by lowering pages's weight below result). On the 72 base (with `next` local and
// hoisted first_block): non-forceinline delete/insert/both stay out of line 289/365/584, early return 350, allocated 72,
// result before pages 396, block_pages 72, overlap helper 72, shift local 72, tail before head 78, ternary before 99.
// Body unchanged.
// Earlier at 201 (was 201; round 95 m3 lane 11 near the end, m3 lane 2 r79 and m3 lane 8 r164 at the end; a second score line, merged in round 252): earlier 209, 347; case 0 is jump-threaded into the take test (retail materialises `xor al, al ... mov al, 1`
// Earlier header detail: 201 (was 201; round 95 m3 lane 11 near the end, m3 lane 2 r79 and m3 lane 8 r164 at the end): earlier 209, 347; case 0 is jump-threaded into the take test (retail materialises `xor al, al ... mov al, 1`
// MiniMax R (11-15): score 194 (was 201): the default arm matches retail instruction for instruction now (both ages
// clamped with cmp/sbb/and, the two products in the same registers), but the case 0 and case 1 blocks still sit after
// the loop instead of in place between the default arm and the merge, the deletion walk and the insertion still use
// other registers, and the function is 1229 bytes against retail's 1213; a take flag set from the have-best test and
// read after the switch, the two operands of the take test the other way round, the switch's arms in the order
// default, 1, 0 and an int result instead of a bool all give 194, 194, 194 and 199, so the merge's block placement
// is still what differs.
// MiniMax R (11-14): no new form, no lower score (201): the default arm's two products keep retail's factors, but retail
// multiplies the best age's product first and ends the comparison in xmm1, ours multiplies the age's product first and ends it
// in xmm0.
// MiniMax A (11-13): no new form, no lower score (201); the take test still jump-threads the case blocks past the
// loop and the second age's clamp still folds away, and the only form that reaches 98 needs a policy helper with one caller.
// Earlier 201 (was 201): earlier 209, 347; case 0 is jump-threaded into the take test (retail materialises `xor al, al ... mov al, 1`
// and falls into the join), the second age's clamp folds, the walk's EBX/EDI roles and the link order differ.
// M3 lane 8 r159 (fast, 0x13d320 MATCH each time; base 201, masked 56): the first candidate taken in an `if (!have_best)` arm
// with the switch and `if (better) best = *candidate;` in the else arm 224 (1216 bytes; case 0 still threaded); the block
// arm's offset advanced as `offset += block->pages` 368 (1197 bytes). Re-measured on the 201 base (forms listed below): the
// deletion walk on plain `s_record_pool_iterator iterator; s_physical_block *block;` locals, the pre-round-215 form, 212
// (first difference +0x1; the grouping aggregate is worth 11 here), with block declared first 212 (same code); the link
// section through the pool at each use (element macro, one best.previous test) 236 (1250 bytes); with the predecessor's
// successor in `long next` 223 (1239, masked 47); with an `after` pointer and a fresh predecessor pointer after the arms
// 214 (1228). No further natural form found that this note does not already list. All restored.
// MiniMax D (11-11): no new form, no lower score (201); the first difference is still the jump to retail's
// 0x13d679, and the code up to it matches retail instruction for instruction. What differs is the policy block
// behind it: retail's default arm clamps both ages with `cmp; sbb; and`, multiplies the best's pages by the
// candidate's age and the candidate's pages by the best's age, and keeps its two case blocks in place between
// that arm and the merge, while ours folds the second clamp away (`MAX(0, ...)` never holds for an unsigned
// difference), makes the two products in the other order and jump-threads case 0 and case 1 into the take test,
// so they sit past the loop. The documented forms for the clamp, the case 0 shapes and the take test were
// measured before and are worse on their own (209 to 284); the 93 form needs the policy helper, which is match-only.
// Status line before r159, 201 (was 201): earlier 201 (was 347): frame 0x1054 and entry/ring roles agree; weighted-age mask registers, detached policy cases and final linking differ.
// Match-only recipe status, 93 (was 201): the policy switch, the ring scan's successor and the block insertion now follow retail's shape; the walk's EBX/EDI roles, the overlap sum's register and the NONE register still differ.
// MiniMax E (11-11): 201 -> 93 (1213 bytes, retail's length, first difference +0x338): the case 0 policy
// goes through a small helper in 0x13d320's style, the second age is spelled MAX(age, 0), the before
// block is read again through a fresh pool base with its successor in a local, the insertion is in two
// stages with the first-block test repeated, and the scan writes its successor at both uses.
// MiniMax E (11-09): 209 -> 201 (1214 bytes against retail's 1213): the second age is now spelled
// MAX(0, physical->time - best.time), which for the unsigned difference is the same value as the
// clamped one, so our mask for it and the multiply that follows it go away. What still differs: the
// first age's difference rides in EDX where retail keeps it in EAX, ours keeps no mask for the second
// age where retail's does, our two products are made in the other order, and the switch's two case
// blocks sit at the end of our function where retail has them in place between the default arm and the
// merge. Measured this round: the mask for the second age restored is 209, the reversed comparison and
// the mask-free first age are 225, and a local for the clock, for the candidate's time and for the
// best's time all stay at 201.
// MiniMax G (11-06): no new form, no lower score: the first differing code is the MAX() clamp in the comparison
// block, where ours keeps the clamped value in ECX and the sign mask in EAX and retail the other way round, and
// our body is 15 bytes longer (1228 against 1213), the first divergent branch being the jump to retail's 0x13d679.
// MiniMax G (11-05): swapping the offset and previous declarations is the same code (347); retail keeps the offset in EBX and the current in EDI, ours the other way round, and the four-byte frame difference and the segment-arm layout stay unmatched; no new form, no lower score.
// MiniMax S (11-01): the result/limit declaration swap reaches retail's frame but scores worse; no lower score.
// Round 32: retail lays the segment arms out in source order (none, block, gap, then the scan), but
// ours moves the else arm past the scan; retail also uses the page offset (EBX) as its zero from
// the limit clamp on, so EBX is pushed first. Candidate stores offset before time 370; busy as
// `proc && proc(current)` 376; offset declared with the result at entry 400 (EBX/ESI prologue as
// retail, offset in EDI); arms inverted (`current != NONE` first) 367 at 1213 bytes (three-point
// gain dropped; the none arm then moves past the scan); inverted with early offset 382.
// tail and keeps page offset in EBX. Limit-first guard 385; oldest timestamp
// initialised 381; enclosing inner-next scope 370; short ring endpoints 392;
// candidate copy through memcpy 370.
// Bounded ring masks 387; unsigned-word endpoints 392; frame pointer 475;
// zero inline depth 418; size preference 643 (fast).
// Native busy result 370; native selection result 373; gap endpoint snapshot 370;
// page cursor published first 372; byte ring tail 432 (fast).
// Round 210: Word best-present/busy/policy states 372/373/374; byte ring head 393; function-
// scope deletion iterator 370. Frame 0x1050 versus 0x1054 and page/tail allocation remain.
// Round 212: Shared page shift 370; byte limit category 418; unsigned-word inner/insertion-next/successor cursors 374/375/383. Frame and page/tail homes remain.
// Frame 0x1050 versus 0x1054; retail spills the ring tail and keeps page offset in EBX.
// Limit-first guard 385; oldest timestamp initialised 381; enclosing inner-next scope 370; short
// ring endpoints 392; candidate copy through memcpy 370. Bounded ring masks 387; unsigned-word
// endpoints 392; frame pointer 475; zero inline depth 418; size preference 643 (fast). Native busy
// result 370; native selection result 373; gap endpoint snapshot 370; page cursor published first
// 372; byte ring tail 432 (fast). Tail reset 375; candidate while 370; short inner cursor 374;
// timestamp maximum 367 (three-point gain dropped); word limit index 386; maximum plus tail reset
// 373; maximum plus word limit 381; maximum plus all ring resets 368 (fast).
// Round 214: byte insertion successor 375; byte inner successor 383; byte inner ordinal 389; byte best-present state 370; byte policy state 370.
// Native pointer ring: indexed-source-equivalent for/while, mutable/immutable successor and branch/function
// array lifetimes 382/382/380/380/382/382/380/380. Original body and helpers restored.
// Negative best-candidate bool/byte/short/long in admitted scope 371/371/373/373;
// the same carriers from entry 379/379/380/380. Original positive best state and body restored.
// Cursor declaration orders 102435/032145/042315/052341 382/370/369/377
// (head, tail, offset, previous, current, oldest); four combined cursor names 370 each.
// Round 176: Unsigned previous/current/oldest, every pair/all three, and all
// three plus unsigned allocation result: 370 each (eight forms). Equality-first
// time policy bool/byte/short/long 385/385/381/383; non-strict admission
// 370/370/374/373. Frame/page-tail homes persist; all original code restored.
// Round 235: Complementary availability bool/byte/short/long at segment entry
// 376/376/387/385; constant default before ring insertion 385/385/399/397.
// Frame and page/ring allocation remain; original busy state and complete body restored.
// Round 237: Negative policy comparison bool/byte/short/long inside admission
// 376/376/374/375; defaults before admission 376/376/374/375. Original policy state restored.
// Round 194: Occupied-first short-circuit callback with initial/segment-owned defaults
// 379/379; conditional callback 366/366. Comparator inline/noinline on original
// 370/370, on occupied-first conditional form 366/366. Original-order callback
// forms 376/376/371/371. Four-point gain at retail length rejected; original code restored.
// Round 148: insertion candidate reference 370; scanned candidate reference 370; allocated block
// reference 370; both candidate references 370; insertion/allocated references 370;
// scan/allocated references 370; all object references 370; all references/readonly block/policy
// inline 370; isolated policy inline 370. All executable forms restored.
// Round 226: Native inserted candidate initializer 387; zero-initialized best 398; both 398;
// native deletion iterator initializer 370; insertion/iterator 387; best/iterator 398;
// all three 398; all with entry best initialization 417. Frame/page-tail homes remain.
// Round 162: Coordinated policy parameter orders 021/102/120/201/210 370 each; individual
// physical/candidate/best mutable-pointer input declarations 370 each. Policy body and all matched
// controls stay exact; original declarations and call restored. Frame 0x1050 versus 0x1054 and
// page/ring homes remain.
// Round 111: arms inverted 367 at 1213 B again (retail keeps the none arm first, so only a length
// coincidence); current and offset initialised at entry 399; 61 orders of the six cursor
// declarations (fast) 369-383; default case first 370 (our case 0/1 bodies stay at the function's
// end, retail keeps them in the loop); case 1 as `if (...) better = true;` 382. Retail keeps the
// offset in EBX through the scan and spills `next` (+0x4c); ours keeps `next` and the tail.
// DL190: Existing calling iterator with fields/aggregate 424/424; direct step 418/418; native datum iterator 409/404 (frame 0x1054, but out-of-line). Allocated lookup/absolute getter 367/367 at retail length (three-point gains rejected). Original iteration, allocation and body restored; page/ring carriers remain.
// Round 228: earlier head retirement/tail commitment/both 369/370/369; too-small
// candidate continue alone/with head/with tail/with both 370/381/370/386; all plus timestamp
// maximum 367 at retail length (three-point lead rejected). Original body restored.
// Round 237: Computed page-size long/dword, each with named-mask expression, original/entry constant result lifetime: 370/370/370/370/413/413/413/413.
// Original executable body restored.
// Round 27 (lane 14), aligned counts in brackets (control 370 [355]): busy handled at the end of the block arm
// (`if (busy) { head = tail; continue; }`, scan unconditional) 377 [252] at retail length 1213, retail's
// none/block/gap arm order; with busy = proc && proc(current) 377 [239]; that with the policy cases in
// default/1/0 source order 377 [239] (same code); with offset = 0 declared at entry 380 [257] (EBX pushed
// first as retail); with the allocation success returning directly 381 [244]. On the 239 form, retail still
// lays out the no-candidate limit update + return right after the loop guard and keeps the case 0/1 bodies in
// the loop (ours puts both at the end), and uses its zero EBX as offset (frame 0x1050 versus 0x1054).
// Round 242: Actual queued-candidate count long/dword/short/word, capacity-bound and
// not-full admission 407/407/406/418/407/407/406/418. All recover frame 0x1054 but
// grow code; original ring state and body restored, page-offset/tail homes remain.
// Round 8 (lane 17): the segment arms as an else-if chain 370 (same code); busy as a ternary on the callback 371;
// segment pages/time declared before the while 370; `if (!busy) scan else head = tail` 397 (1181 bytes); busy
// assigned in each arm without an initializer 369.
// Round 49 (m3 lane 1, fast): lane 14 round 27's busy form rebuilt (busy decided in the in-block arm,
// `if (busy) { head = tail; continue; }`, the scan unconditional) 377 at 1213 bytes (aligned 355 -> 240);
// with busy as `proc && proc(current)` 377 (aligned 238); on that: the new candidate's fields stored
// previous/offset/time/pages (retail's store order) 377 (on the original 370, same code), segment pages/
// time declared before the while 377, the scan as `for (...; i = next)` 377 (all aligned 238). Left there:
// retail holds offset in EBX from entry (its zero for the type clamp, so EBX is pushed first and `next` is
// spilled at +0x4c: frame 0x1054), stores the zero segment time in each arm and keeps current in EDI.
// Round 258: Native policy if/else dispatch 0/1/default and 1/0/default, each with
// bool/byte/short/long results, 385/385/384/381/400/400/396/394. Original switch, result domain and body
// restored; frame 0x1050 versus 0x1054 and page/ring homes remain.
// Round 35 (m3 lane 2, fast): lane 14's busy-in-arm form (`if (busy) { head = tail; continue; }` in the block
// arm) rebuilt 377 at 1213 bytes; on it, the allocation as a single exit (`if (result != NONE) link; else if (type
// == limit_index) clamp;`, no goto) 377 (same code; 370 on the original, same code), with the clamp arm first
// (`if (result == NONE)`) 393 (1197 bytes); on the original: the new candidate's fields written through
// `candidates[tail]` 371, the scan's candidate read through `candidates[i]` 397 (1244 bytes), the loop test as
// `page_count > offset` 370 (same code). Retail places the zero-trip limit update right after the loop guard
// (`jg` into the body, the update falling through); every form here keeps it at the end.
// Round 111 (lane 7, fast; the one-file harness does not reproduce this function: 1162 bytes): round 27's
// busy-continue form 377 (1213 bytes); with the none/gap arms storing the zero time first 377; with the
// success path returning directly (no goto) 381; with the outer test as an early `return result` 391 (1228).
// On the original: zero time first 370 (same code); success returning directly 376; early return 398 (1232).
// Retail lays the no-candidate tail (limit update, result reload, `pop edi`) and the shared epilogue right
// after the loop guard (`jg loop`, falling into the tail); allocation failure and the post-loop !have_best
// test jump back to it. Ours places the tail last and enters the loop through `jle tail; jmp body`.
// Round 131 (m3 lane 6, fast): `long offset = 0;` as the first statement 373 (push/pop order and the pages
// register become retail's, the zero moves to EDI, frame still 0x1050); offset declared after the result,
// before the clamp 400 (1231 bytes); the clamp as an if/else-if chain 370 (same code); both 373; offset
// first with the candidate stored previous/offset/time/pages 372.
// Round 275: Reused candidate pages/time/both/best fields/pages-best/time-best/all 369/367/367/370/367/367/367; all with immutable successor 367. One/three-point leads rejected.
// Original executable source restored; frame 0x1050 versus 0x1054, page/ring homes and policy blocks remain.
// Round 277: Existing private iterator with field/aggregate initialization and candidate
// assignment/memcpy 370 each; each with native successful-datum lookup 367 at 1213 bytes
// (three-point gains rejected). Original helper use, iterator, lookups and body restored;
// frame/page-tail homes and policy blocks remain.
// Round 131 (m3 lane 6, fast): `long offset = 0;` as the first statement 373 (push/pop order and the pages
// register become retail's, the zero moves to EDI, frame still 0x1050); offset declared after the result,
// before the clamp 400 (1231 bytes); the clamp as an if/else-if chain 370 (same code); both 373; offset
// first with the candidate stored previous/offset/time/pages 372.
// Round 47 (m3 lane 14, fast, kept form confirmed plain): round 27's busy form (busy = proc && proc(current)
// in the block arm, `if (busy) { head = tail; continue; }`, scan unconditional) 377 [aligned 239]; on it the
// limit update as `if (result == NONE && type == limit_index)` without the goto 377 (same code; on the old body
// 370, same code); offset = 0 declared first in the function 357 [262] (ebx/ebp pushed at entry and the no-best
// limit update laid out after the loop guard, as retail), after the page count 380, after the result 380, after
// the limit clamp 381; offset and previous = NONE both first 347 [260] (kept; either order, with or without a bare
// `current` declaration there 347); with head/tail there too 384, with oldest 386, with have_best 383, result
// moved after them 395 (1227 bytes); bare offset/previous declarations at the top assigned in place 377; offset
// initialised there with previous assigned in place 357. On the kept form: the policy ages computed and clamped
// one at a time, the products' operands swapped, the offset sum's operands swapped: 347 each (same code).
// Left: ours keeps offset in EDI and current in EBX (retail EBX/EDI), the mask in EBX (retail EDX), pushes EDI
// at entry, stores previous's NONE at entry, homes segment pages/time the other way round, and lays the case 0/1
// policy bodies at the function's end.
// Round 302: Scan cursor advanced before policy/prefetch with original/maximum timestamp and
// field/reused page total 380/378/378/374; enclosing cursor scope 380/378/378/374. Frame reaches 0x1054,
// but length grows to 1223-1232; original scan, values and body restored.
// Round 240: Inner-scan policy/time/segment-home names, seven subsets and all with reversed
// independent policy/time acquisition: 347/421/411/347/347/421/411/411. Policy-only field copy
// exact-only; policy/time reaches frame 0x1054 at 411. Original executable body restored.
// Round 267: page-mask node before/after quotient, expression/split decrement,
// original increment/direct conditional count: 347 in all eight forms. Complete
// opening body restored; 0x1050/0x1054 frame and page-offset/ring roles remain.
// Round 154 (lane 4, relink screen, exact at 347): all six policy case orders 347 (same code, bodies stay at the function's end);
// case 0 as `better = false` plus an if 347, through a one-caller inline 383 (1178), case 0 and default inline 379 (1177), the whole
// switch in an inline with returns or a result 343/343; offset first with previous in the if 357, offset after the page count 380,
// after the result 380, before the if 381 (aligned 195); head and tail as aggregate fields 347, with offset and previous inside 376;
// hill climb of 212 forms over those plus the mask form, candidate fill order, next-offset sum, busy form and segment store order
// 343 at best (candidate `time = pages = 0` with segment time first, 4 points, not kept). Retail's offset stays in EBX through the
// scan with tail in memory and next spilled; no form gave offset the higher register priority.
// Round 308: One post-callback block timestamp with direct/cached/conditional/guarded callback producer
// 347/347/356/358 for long and 347/347/356/358 for dword. Pre-callback segment time remained
// separate. The missing frame dword and page/ring register roles persist; original observations
// and callback expression restored.
// Round 248: Native indexed-ring best/array/deletion-iterator entry storage, seven scope subsets
// and all with coherent object-role names: 347 each. Original scopes, initialization and body restored.
// N304: Actual allocation/category/predecessor spill-name subsets 1..7 all 347;
// all names with limit-before-result 397 (1228 bytes, frame 0x1050). Original body
// restored; missing frame dword and page/ring ownership remain.
// N315: Final predecessor/offset/both/paired overlap-end ownership, admitted locals
// 351/347/351/360; bare entry declarations 351/347/351/360. Original selected record
// and full body restored; missing frame dword and page/ring roles remain.
// N317: Actual winning ordinal long/short, admitted/entry lifetime, after/before native
// candidate copy: 391/391/397/398/391/392/397/398. Frame 0x1054 recovered, but
// page/ring roles and policy placement regress; exact-only selection state restored.
// N319: Shared default-policy clock long/dword, paired/sequential age producers and original/conditional candidate time, all eight 347. Frame 0x1050/0x1054 and page/ring roles remain; original observations and full body restored.
// N325: Actual candidate cursor/physical-block cursor/ring successor reused across
// disjoint phases, seven subsets and all with bare entry declarations: 347 each.
// Original independent workspaces and full body restored; frame and page/ring homes remain.
// N329: Complete branch-owned failure-result defaults at admission/post-scan/no-selection/terminal paths,
// signed and unsigned handle bits: 399/389/391/393/399/389/391/393. All grow code; original entry NONE
// and full body restored.
// N333: Final linking backing/predecessor/successor direct-read subsets 1..7
// 353/347/381/359/367/355/391; complete direct reads with allocated native lookup 377.
// Original reads and full body restored; missing frame dword and page/ring roles remain.
// NOT kept: direct-read subsets tied or regressed and grew beyond retail.
// N335: Candidate decision initialized from not-have-best in bool/byte/short/long:
// 350/350/366/360; true-default with the existing guarded policy: 347/347/355/354. All tie or
// regress; complete original policy/result graph restored. Missing frame dword and page/ring
// homes remain.
// N337: Oldest-block replacement/retention expression results, bool/byte/short/long,
// all eight 347. Original oldest selection and complete body restored; frame and page/ring homes remain.
// m3 lane 11 r62 (fast): offset after the result with previous's NONE in the block 380; offset first with
// previous's NONE in the block 357 (retail stores that NONE in the block, at +0x48); the page shift in a twice-used
// local 347 (same code); head and tail as `head = tail = 0` 347 (same code); oldest declared first in the
// block 379. Retail keeps offset's zero in EBX from before the type clamp (it is the clamp's zero) and stores
// oldest's NONE from the result's register in the block.
// Round 122 (lane 7, fast; base 347 [aligned 260]; retail keeps offset in EBX, current in EDI spilled
// around the scan, previous on the stack and no entry stores for offset/previous): offset and previous
// declared at the top of the admitted block 376 [243] (entry stores gone, prologue then pushes three);
// offset after the result, previous in the block 380 [257]; previous alone in the block 357 [262];
// offset after the limit clamp 378 [241]; current declared first in the block 347 (same code).
// N339: Complete default-policy named products, staged products and sequential/paired
// weight accumulators, each with original/single clock observation: 347 each (eight forms).
// Original arithmetic, clock observations and full body restored; missing frame dword,
// page/ring ownership and policy placement remain.
// NOT kept: weighted storage/clock forms tie and retain the deficient frame.
// Y556: One busy-callback pointer observation at occupied/segment/admitted/entry scope,
// short-circuit/guarded result on original timestamp graph: 347/347/347/347/358/358/358/358.
// NOT kept: no qualifying gain or missing-frame recovery; original body restored.
// m3 lane 11 r62 (fast): offset after the result with previous's NONE in the block 380; offset first with
// previous's NONE in the block 357 (retail stores that NONE in the block, at +0x48); the page shift in a twice-used
// local 347 (same code); head and tail as `head = tail = 0` 347 (same code); oldest declared first in the
// block 379. Retail keeps offset's zero in EBX from before the type clamp (it is the clamp's zero) and stores
// oldest's NONE from the result's register in the block.
// M3 lane 9 r83 (fast): the type clamp as an if/else chain 347 (same code); the matched block's time read before its
// pages (retail reads pages first, ours reversed it) 344, with time-first in all three segment arms 344, plus the
// ring insertion stored previous/offset/time/pages as retail 344 (three-point gain, not kept); on that: offset
// declared at the top of the admitted block 384; switch cases ordered default/1/0 344 (same code: retail lays case 1
// and case 0 after the default arm, ours moves both past the scan whatever the order); previous declared in the
// block after current 357; the ring insertion indexed without the candidate pointer 345.
// M3 lane 6 r142 (fast): the type clamp as an if/else-if on a copy of type 385; result declared first 395 (1227
// bytes); oldest_time zero-initialised 392 (1228 bytes); best declared before the candidate ring 347 (same code);
// the page remainder mask as `~(-1 << shift)` 347 (other code, same count).
// Retail keeps result's NONE in EAX through the clamp and stores oldest's NONE from it. Original body restored.
// Round 69 (m3 lane 10, fast; aligned and register-masked counts in brackets, base 260/139): the 4 missing frame bytes are the next index's home: retail
// keeps offset in EBX, the forwarded candidate pages in EDI and spills next, tail and head, ours gives EDI to tail and EBX to next and keeps offset in memory. Pages, result, offset,
// clamp, with previous's NONE in the block 380 (257/139); the policy switch as an inline helper with a return per case 343 (260/145), on that head 375 (258/152). 240
// random declaration orders of the head, block and segment locals, compile-only: 289-295 against 295, frame never 0x1054. Diagnostics: unused
// pointers to tail or head 347/380 (same code); tail in a scratch global 376 (1228 bytes, 262/120) still leaves offset in memory.
// P305: Final predecessor/successor/both/all linked-record references, each with
// mutable/fixed backing receiver: eight at 347. Original complete body and native
// record accesses restored; missing frame dword and page/ring/policy allocation remain.
// P309: Initial page/category-limit admission as positive/complementary bool/byte/short/long
// producer outcomes: 347/347/347/347/347/347/347/347. NOT kept: one-use outcomes
// do not match; original complete body restored, missing frame dword and page/ring homes remain.
// M352: Final failure-limit observed/capped/branch-produced/complementary minimum,
// compound/nested independent failure-category guards, eight forms 347/347/347/347/347/347/347/347.
// All restored; frame 0x1050 versus 0x1054 and page/ring/policy ownership remain.
// DH333: Standard age/segment/category selections in seven subsets
// 393/388/419/384/433/366/435; final failure-limit minimum 410. The latter recovers
// frame 0x1054 but grows to 1243/1213 bytes. NOT kept: regressions; full original body restored.
// N348: Ring insertion admission in bool/byte/short/long, has-room/full truth,
// 347 each. NOT kept: one-use decisions do not match or recover the missing frame
// dword. Original ring insertion, page/tail allocation and complete body restored.
// N350: Final-link successor handle captured for all consumers, long/const long/
// dword/const dword, pointer/reference predecessor element: 347 each. NOT kept:
// unchanged frame/page-ring homes; original pooled observations and body restored.
// N352: Post-callback allocator-clock long/dword, occupied/segment/admitted/entry
// declarations: 347 each. NOT kept: one-use clock forms remain unmatched and retain
// frame 0x1050/0x1054 and page/ring homes; complete original body restored.
// N367: Joined callback/expiry busy result, expression bool/byte/short/long 360/360/365/365; branch
// producers before oldest admission 347/347/365/367. NOT kept: ties or regressions, wider forms grow beyond
// retail. Original busy/oldest graph restored; missing frame dword and page/ring homes remain.
// N371: Saved ring successor in the ordinary inner for increment, bare scan/segment/
// admitted/entry lifetimes, original then semantic cursor names: 347/347/347/347/347/347/347/347.
// NOT kept: unmatched successor-slot forms; full body restored; missing frame dword and page/ring homes remain.
// N374: Full-width unsigned insertion successor/scan ordinal/saved successor,
// masks 1..7 and immutable complete graph: 347/350/350/347/347/350/350/350.
// Original signed cursors, modulo and full body restored; NOT kept:
// no native signed-remainder/frame recovery or byte match.
// N376: Complete best-record memmove/range-copy/backward-copy contracts, with native
// zeroed/aggregate ring insertion, eight forms 370/369/369/372/391/392/392/404. NOT kept: no exact
// record/frame recovery; original transfers, signed ring and complete body restored.
// m3 lane 1 r71 (one-link harness, exact on control 347; al = register-inclusive aligned count, control 366): LEAD, retail's EDI in the scan is the candidate's running
// total: `long total = candidate->pages + segment_pages;` used by the store, the test and the policies 349/1212 (al 304), with one read of the clock in the default policy
// 348 (al 312). On total: offset first with previous in the block 371/1200 (302), offset after the result 393/1200 (299), with previous in the block 393/1200 (298), offset
// in the block 387/1211 (292), with previous there too 379/1211 (292). About 280 annealed forms of block declaration order, offset/previous position, candidate store order, case
// order, time/zero order and segment/next scope: best aligned 381/1211 (al 292), best positional 349/1212, none under 347. Register roles remain: retail gives offset EBX and current EDI and keeps tail in memory.
// Round 150 (m3 lane 5, fast; m = masked aligned, x = register-inclusive aligned, control 347 m97 x213): LEAD, the ring successor written twice (`i = (i + 1) % 256` in the for,
// `candidates[(i + 1) % 256]` at the prefetch, no next local) 385 m96 x196 gives retail's spilled successor store ahead of the jbe; plus total 385 m98 x185, offset after the result 382
// m97 x181, previous in the block 381 m96 x181; successor, offset, previous, no total 380 m94 x192. Early `return result` in the success path, alone 384 m99 x203, with all above 382 m97
// x187. LEAD, measured only since it repeats the loop test: `if (offset < count) do ... while` with the early return 392 (1196) m79 x193 gives retail's layout exactly (zero-trip `jg`,
// failure tail, first epilogue, loop). On it: candidate offset stored before time 390 m78, tail declared first 390 m78, no total 390 m76 x194; policy as a forced-inline helper with a
// return per case 390 m76, static inline 507 (1086), the helper with no guard 381 m95; empty do-while(false) at the policy join, in the block, both, in case 0 390 m76 each; true default
// 390 m76, `!have_best` default 396 (1200) m86, case 0 as an if 390, both 390; `continue` for the page test 390 m76, true default with the test reversed 390 m78, a prefetch pointer 390
// m76; no-selection arm first with its own return 393 (1229) m109. Left under the guard: case 0 and 1 bodies past the end of the function (retail in place, not threaded), the 4 missing
// frame bytes, and head not cached in EDX at the loop entry. Body unchanged at 347.
// Round 215 (lane 3, fast; x = register-inclusive aligned, m = masked aligned, control 347 x260 m151): kept: the walk's block pointer ahead of the iterator 341 (x249 m146), block-arm time first 338 (m137).
// Measured on that: offset after the result 377; previous in the block 352; candidate offset before time 338 (m135); total 339; none-arm time first 338; gap-arm time first 338; clock local 338; offset before the link update 338;
// time compare reversed 338; inner while 338; no ring local 338; ternary clamps in the case 339 (x215 m117); re-derived insertion 355 (1230).
// LEAD, unmatched and not kept (new helpers, a written-out successor): offset after the result + previous in the block + candidate/none/gap orders + successor written at both uses (`candidates[(i + 1) % 256]`, `i = (i + 1) % 256`)
// gives retail's roles (offset EBX, current EDI, tail in memory, successor in ECX with its spill): 378 (x224 m123). Plus an early `return result` in the success path, plus two forced-inline policies with one result each (time then pages; weighted age with
// `now - a->time > 0 ? now - a->time : 0`, the shape of 0x13d320, called from the switch or from a forced-inline switch in the `!have_best ||` test): 364 (1194, x121 m41), policy blocks in place. Plus the insertion re-derived per use (element macro, `next` local,
// `before` read after the arms; `first` as a pointer ahead of `entry->previous = NONE` in each arm of the first-block test): 353 (1213, x98 m30), NONE in EBX as retail. On that: guard around a do-while 417 (1181); total 344 (1195); a maximum helper 349; overlap helper 321 (1200, x139);
// duplicated tails in the after/none arms 352 (x134); limit test as an early return 398 (1224); head and tail as a local struct 361 (0x104c); head from tail, chained zeros, offset named in the limit tests 353; a local start 353.
// Left there: an early zero register at the limit clamp (retail's zero is offset's EBX, NONE in EAX, type in ECX; dropping any two real zero literals removes it, a threshold, so retail's source has fewer: not found), the skip path's `xor esi, esi` (retail literal zero in the none arm),
// late `push edi` (follows NONE in EAX), the walk's `movsx` before the add and `mov edx, edi`, the after arm past the epilogue, and the slot order.
// On the zero register: one real zero literal fewer (candidate time, one segment time, head, one clamp arm, the limit clamp's zero) removes it; copies of a zero (head from tail, chained stores, a helper's parameter) do not.
// Round 217 (lane 3; grid on fast, then plain; x = register-inclusive aligned, m = masked aligned): kept 338 -> 209 (1228 bytes): offset and previous in the admitted block, in the order oldest, have_best, head, offset, tail, current, previous; candidate, none and gap statement orders; `MAX(physical->time - x->time, 0)` for the default arm's two clamps. Same with `dword now` 209; on it `better` uninitialized 209, case 0 through a flag 209, an empty join 209, better preset true 209, written-out successor 209, direct insertion 230 (1246).
// RECIPE (match-only parts, not kept; 93, 1213 bytes, x 37, m 12, first difference +0x338: entry, clamp, late push edi and the loop all retail's): the above plus the successor written at both uses (`candidates[(i + 1) % 256]`, `i = (i + 1) % 256`), two forced-inline policies with one result each (time then pages; weighted age with the clamp as one ternary per age) called from a forced-inline switch in the `!have_best ||` test,
// and the insertion in two stages, the first test repeated after the arms: `if (best.previous == NONE) { if (physical->first == NONE) { entry->previous = NONE; physical->last = result; } else { element pointer ahead of entry->previous = NONE; element->previous = result; } } else { long next = element(best.previous)->next; if (next == NONE) {...} else {...} } if (best.previous == NONE) { entry->next = physical->first; physical->first = result; } else { before; entry->next = before->next; before->next = result; }`. The repeat is what sinks retail's after arm past the ret (without it the arm stays in line, 125 with offset at the top, x 45 m 24); written `!= NONE` 125 (m 58-60); direct first element 124 (m 19), `long first` 122 (m 16); offset at the top with that two-stage form 125 (x 27 m 10: only the entry's early zero and the walk differ).
// Left on the recipe: EBX and EDI swapped for the scan's maximum and bit and for result and NONE (`or edi, -1; cmp eax, edi` where retail has `cmp eax, -1` and `or ebx, -1` later), and the walk (retail's data base in EBX, `movsx ecx, [eax + ebx]` ahead of the add, `add ebx, edi` and a separate best.offset load copied from EDI for the second compare). No inner `return result`: with one, 353 (this was the block on round 215's lead). Offset: declared at the top 125, between the clamp and the limit test 244, first in the block 258, ahead of head 113, ahead of tail, current or previous 93, declared at the top and assigned there 93.
// On the recipe: block declarations best/iterator/oldest_time/segment/next_tail/i/candidate moved 93 each; overlap test with a start, end, block offset or block end local, sum swapped, inverted 93; reversed compare 93 (x 39); local iterator step with the salt read first 170 (x 79), with an offset local 387 (1216); result declared first 389 (1238), `long allocated` 93, in the test 93; `long oldest = result` 93 (same code). Dead volatile load probes (diagnostic, reverted): walk body 55 (1214), after the walk 81, insertion 97, at `if (have_best)` 98. Zero diagnostics on the 125 form (wrong values, reverted): head from pages 98 (x 31, m 20, retail's entry exactly), tail 127, candidate pages 384 (1191), gap time 347, second clamp 289 (1225), offset 327, `type < 1` 267, both limit zeros 305 (1224).
// T64: Native default-clamp producer boundaries on the entry-matching graph: zero-first maximum 225;
// sequential/paired once-produced ages [373, 373]; zero-first stages [225, 225];
// zero-default/explicit positive-zero/zero-test results [260, 209, 222]. NOT kept: no byte match;
// original macro, field observations, policy, ring, deletion and linking restored.
// P365: Complete selected-candidate scalar publications in eight field schedules: eight 359
// at 1217/1213 bytes, first +1. NOT kept: no native policy/copy equality; original
// record assignment, arithmetic, entry/frame and complete body restored.
// P367: Case-zero repeated candidate/best timestamp values, singly and in both
// declaration orders, mutable/const: eight 209s. NOT kept: no native policy
// placement or result equality; original field observations and body restored.
// P369: Actual candidate-age/selected-age/replacement-result identities, subsets 1/2/4/3/5/6/7 and immutable ages:
// eight 209. NOT kept: no native clamp-register or policy-placement repair; original whole body restored, frame
// 0x1054 retained.
// P371: Existing paired-age bare declarations at entry/ring/selected-record/outer-scan/
// candidate-scan/iteration/size-admission/policy-admission: eight 209s. NOT kept:
// no native clamp-register or policy-placement repair; original complete body restored.
// P373: Existing policy-result bare declaration at function/admission/record/outer-scan/
// outer-iteration/inner-scan/inner-iteration/size-admission boundaries: eight 209s. NOT kept:
// policy-placement/clamp homes unchanged; original whole body and false producer restored.
// T69: Entry-matching policy replacement signed char/byte/short/long results
// 209/209/212/211; retention-complement bool/byte/short/long 212/212/222/222.
// NOT kept: ties/regressions; original policy result, case bodies and complete body restored.
// P380: Natural nonempty-first first/predecessor/successor list-publication arms, seven branch subsets
// and complete topology with its actual predecessor outcome.
// Scores 210/212/213/215/215/215/215/215. NOT kept: no byte match; retained frame agrees but policy
// cases and weighted-age homes remain, and no publication form shortens toward native length; some grow.
// Original complete body restored.
// P387: Both age clamps through a standard explicit ordering-comparator maximum,
// declaration/sequential/paired/product producers with zero second/first:
// 439/439/456/456/422/422/411/411. NOT kept: every provider graph regresses, loses
// the native frame and grows to 1265-1311/1213 bytes. Original macro, policies,
// observations, ring scan, record copy and complete body restored.
// P397: Equality-first conditional/complete policy arms and earlier-time-first
// conditional/complete arms: 284/284/201/201; with one complete selection outcome:
// 227/227/222/222. NOT kept: no native case-placement or age-mask carrier repair;
// complete outcomes move extent away from retail. Original whole body restored.
// M3 lane 16 r97 (fast, 0x13d320 matched each time; body restored). Grid on the 201 body; M = second age as
// `MAX(time - best.time, 0)`, S = the comparison written `candidate * best_age < best * age`, T = `long total =
// candidate->pages + segment_pages` used by the store, the page test and both policies, N = one `dword now` for both
// ages: S 201 (same code); N 201 (same code); M 209 (1228 bytes); M+S 209; M+N 209; T 213 at retail's length 1213 (the
// default arm then multiplies from EDI as retail, but retail loads the segment pages into EAX ahead of the add and
// ours adds from memory); T with the sum's operands swapped 213 (same code); T+S 213; M+T 218 (1218 bytes); M+S+T 218;
// M+T+N 218; M+S+T+N 218. The policy result preset true with `if (better)` 201 (same code); `if (!have_best) better =
// true; else switch` 201 (same code); case 0 as an if / else-if pair that sets true 201 (same code).
// M3 lane 11 r81 (fast): the take test as `better || !have_best` 201 (same code); the walk's overlap conditions swapped 203 (+0xcc);
// the policy as an if/else-if chain 240 (1178 bytes: cases in line but in source order, case 0 still threaded, aligned 118 -> 109);
// case 0 as two `better = true` arms 201; default ages written inside the comparison 201. Retail's `sub eax, 0` chain is a switch.
// M3 lane 5 r167 (fast, 0x13d320 matched each time; base 201, aligned 87, masked 57): the second age's mask restored with case 0
// negated, `!(time > best || (time == best && pages >= best))`, 209 (1228 bytes); the two products named with the mask
// restored 209; the best's age computed first 203 (1213 bytes, masked 59), with named products 203; the mask restored
// with case 1 as `if (...) better = true;` 229 (1228 bytes, first difference +0x4e). Re-measured: one `dword now` with
// both clamps as ternaries 209 (lane 16's M+N), the named products alone 201 (same code). With both masks
// (209, masked 52) the default arm is retail's but for the first age in EAX where retail uses ECX, which folds the best
// pages into `imul eax, [mem]` where retail loads them first; the case 0/1 blocks still sit at the end. All restored.
// m3 lane 3 r227 (fast): our case 0 is jump-threaded into the take test (its true/false edges jump straight to the take
// and skip blocks), which is what moves cases 0 and 1 past the end; retail materialises the result (`xor al, al; ... mov al, 1`)
// and tests it at the join. Case 0 as `candidate->time == best.time ? pages < best.pages : time < best.time` 284 (1182 bytes:
// no threading, cases in place, but `setl`/`setb` values and every frame slot shifted, first difference +0x2f); as `if (time !=
// best.time) better = time < best.time; else better = pages < best.pages;` 284 (same code); negated (`!(time > best.time ||
// (time == best.time && pages >= best.pages))`) 222 (1220); the ternary with the second age's mask restored 279; the mask
// alone 209 (re-measure); `have_best = true` before the record copy 201 (same code).
// Round 149 (m3 lane 8, fast; aligned = register-masked difflib count, base 86): ours folds the second age's
// `MAX(0, ...)` away (unsigned, `0 > x` never holds) where retail computes both clamps (`cmp; sbb; and`), and our case 0
// is threaded into the take test, which moves cases 0/1 past the loop; retail keeps default, 1, 0 in place and case 0
// materialises `xor al, al ... mov al, 1` into the join. Case 0 as `better = candidate->time < best.time; if
// (candidate->time == best.time) better = candidate->pages < best.pages;` 235 (1178 bytes, aligned 65: cases in place
// as retail, but setb/setl), with the second age as `MAX(physical->time - best.time, 0)` 227 (1183 bytes, aligned 61);
// with that clamp: case 0 as a ternary on the time test 209 (1228), as an if / else-if pair setting true 209 (1228), the
// take test as `better || !have_best` 209 (1228), all aligned 84.
// Round 104 (m3 lane 9, fast): case 0 as `if (time < best time) better = true; else if (times equal) better =
// pages < best pages;` 235 (1178 bytes, aligned 118 -> 95: case 0 sits in place after case 1 as in retail, only its
// last test is a setl where retail branches to `mov al, 1`); that with the second age as `MAX(physical->time -
// best.time, 0)` 209 (1193, aligned 112); case 0 as a ternary on the times being unequal 284 (1182), with the clamp
// 279; as an if/else on the times being unequal 284, with the clamp 279.
// M3 lane 9 r109 (fast with 0x13d320, plain at the end): the default ages as `long` with no casts on the comparison 201 (same code,
// kept). LEAD (93 plain at 1213 bytes, masked aligned 18, first difference +0x338; patch build/r109/lead-0x13d370-93.patch;
// kept only with a match): case 0 through a forceinline helper in 0x13d320's style (`bool result = false; if (older, or as
// old and smaller) result = true; return result;`) 237 (1178: case 0 is then retail's `xor al, al ... mov al, 1` and the
// cases sit in place), plus both ages `MAX(x, 0)` 115 (1194), plus the before block read after the arms through a fresh
// `physical->blocks->data` with a `next` local for its successor 105 (1213), plus the insertion in two stages (round 217's
// repeated `best.previous == NONE`) 106, plus the scan's successor written at both uses 102, plus `entry->previous = NONE`
// in each arm with the first block's pointer formed ahead 93. Left on it: one EBX/EDI swap from the deletion walk on
// (high-water index and bit, then result and the NONE register, which ours also uses for the allocation test); it reads
// as retail picking EBX first for those late webs where ours picks EDI. On 93, each the same code: the helper `static
// inline`, the overlap test nested, the sum as `pages + best.offset`, the walk through this file's function_13d8b1, the
// link as one forceinline helper in block_delete's style, the whole switch as one forceinline helper, `dword now`,
// `better` declared at the loop top, copies of the oldest block's previous, the pool, the busy callback and the segment
// end; the overlap test's operands swapped 93, both swapped 93, its two tests in the other order 68 (positional only:
// masked 27, the outer loop's reload order flips); the walk's block as a plain local 116; the ages written inside the
// comparison 216; the permuter (64 tries) none below 93. Diagnostic volatile loads (removed): in the walk body 73, before
// the walk 115, neither flips the swap.
// M3 lane 11 r89 (fast with 0x13d320; main 201): r109's 93 lead reapplied 93 (1213 bytes, masked aligned 20). On it (kept
// only with a match): result declared after limit_index 236; the entry's offset/pages/time stored before the linking 94;
// `best.offset + pages` named once ahead of the walk 383 (1219 bytes); result declared first 389 (1238); the allocated
// index in its own local copied to result at the end 211 (1199); the final test as `type == limit_index && result == NONE`
// 364 (1230). Same code on 93: the walk's block offset named, the overlap end named inside the walk, best.offset copied to a
// local, the block end named, the block sum's operands swapped, the tail's block array renamed. The walk's EBX/EDI choice
// (retail: high-water EDI, bit and data EBX, sum into pages' register) and the tail's result/NONE pair stay swapped.
// M3 lane 13 r81 (fast with 0x13d320, which stays matched): lane 9 r109's 93 lead rebuilt is 93 again (1213 bytes, first
// difference +0x338, fully masked 14). What is left on it: the walk's count and bit (ours EBX/EDI, retail EDI/EBX); the
// overlap sum computed into best.offset's register with best.offset reloaded for the second test, where retail adds into the
// pages register and compares a copy (`mov edx, edi; cmp eax, edx`); the NONE register materialized before the allocation
// test (`or edi, -1; cmp eax, edi`), where retail tests the immediate and sets EBX to -1 inside the success arm; result in
// EBX at the return (retail EDI). On the lead: the oldest-block test with `oldest != NONE` first 91 (positional only: retail
// tests the count first); result declared in the candidate block with a separate `return NONE` 391 (1225 bytes, first
// difference +0x2f); same code (93): the deletion iterator at function scope, named `start`/`end` bounds for the overlap test,
// `end` alone, a named block offset, the iterator's fields initialized index first. On the kept body: the oldest test with
// `oldest != NONE` first 201 (different code); the default age clamped by `if (age < 0) age = 0;` 273 (first difference
// +0x1); the new candidate's pages cleared before its time 203; the lead's two-stage insertion alone 213 (1227 bytes).
// MiniMax E (11-11), NOT kept (coordinator 11-11): 201 -> 93 came from a new one-caller helper for the candidate test, `entry->previous = NONE` copied into both arms, a one-use pointer to the first block and the best.previous test split in two with the block data reloaded (forms kept only with a byte match; a one-caller helper never); body at 201. The split link order is the lead to explain in plain code.
// M3 lane 11 r95 (fast with 0x13d320, which stays matched; base 201, masked aligned 86). Retail's insertion reads the pool data
// once after the allocation for the entry, the first block, the predecessor's successor test and the successor block,
// keeps only the predecessor's scaled index (`shl esi, 3`), and after the successor arms reloads `physical->blocks->data`
// to update the predecessor's next. Forms: the second age as `MAX(physical->time - best.time, 0)` with the insertion through
// element expressions at each use and the successor in `long next` 230 (1247 B, masked 74: the scaled index and the join
// reload as retail, but the first arm reloads the data too); that clamp with the insertion in two stages (back links through
// the `blocks` local with the successor in `long next`, then `if (best.previous == NONE) {entry->next = first; first =
// result;} else` the predecessor taken afresh from `physical->blocks->data`) 221 (1237 B, masked 55: the insertion is then
// retail's but for the NONE register, `or ebx, -1; cmp esi, ebx`, and one store's place; a repeated test, match-only;
// diff saved as build/r95/lead-0x13d370-masked55.patch in m3-lane11's worktree); the two-stage insertion with main's
// clamp 208 (1221 B, masked 57); case 0 as `if (older) { better = true; break; } if (same time && fewer pages) better =
// true;` 201 (same code, still threaded); `bool better;` with no initializer 201 (same code). What keeps the count up on
// every form is case 0 threaded into the take test, which moves cases 0 and 1 past the loop. Body restored.
// M3 lane 2 r79 (fast with the file's functions and 0x13d320, all MATCH; base 201, register-masked aligned 88), case 0 spellings
// with the same truth table: `better = time <= best.time && (time < best.time || pages < best.pages)` 222 (1220 B); `if (time !=
// best.time) better = time < best.time; else if (pages < best.pages) better = true;` 200 (1213 B, retail's length, but case 0 still
// past the loop: setb, then its pages test threaded; masked 96; a one-point gain and a bool set by if/else-if, not kept), that with
// the second age as `MAX(physical->time - best.time, 0)` 200 (1222 B); nested `if (time <= best.time) { if (time < best.time ||
// pages < best.pages) better = true; }` 222; the whole test in an if/else with constant arms 201 (same code); equal time first
// (`if (time == best.time) { if (pages < best.pages) better = true; } else better = time < best.time;`) 232 (1180 B: the three
// cases then sit before the take test in retail's default/1/0 order, masked 69, but the pages test still jumps straight to the
// take and skip blocks); `if (time > best.time) break;` then the older-or-smaller test 222. Equal time first with both arms
// setting true (`if (time == best.time) { if (pages < best.pages) better = true; } else if (time < best.time) better = true;`)
// 206 (1219 B); equal time first with `better = pages < best.pages` there, else `if (time < best.time) better = true;` 200 (1213
// B, a different code from the 200 above); unequal time first, both arms setting true, 206 (1219 B). The nested and break forms
// are the same code as the first form (222); the constant-arm if/else the same code as main.
// m3 lane 8 r164 (fast with 0x13d320, MATCH each time; base 201). LEAD, match-only (a flag set by an if and copied): case 0 as a
// block with `bool older = false; if (older test) older = true; better = older;` 234 (1178 B): with no helper, case 0 is then
// retail's `xor al, al ... mov al, 1` in place after case 1, not threaded into the take test (the copy hides the constant
// from the threader). On it: the second age as `MAX(physical->time - best.time, 0)` 225 (1183 B; the default arm is then
// retail's but for the first age in EAX where retail has ECX, so the best pages fold into `imul eax, [mem]`); with the best's
// age first 232; the comparison written `candidate pages * best age < best pages * age` 225, both ages `dword` 225, the
// products' factors swapped 225 (each the same code); the insertion with the block data read at each use (no `blocks`
// local) 221 (1189 B); that with the predecessor also read at each use (no `before` local) 228 (1217 B: every frame slot moves,
// first difference +0x2f, and the data is reloaded after the entry's first store where retail keeps it). Left on 221: the
// walk's count/bit (ours EBX/EDI, retail EDI/EBX), the allocation result's register and the insertion's mixed data reload.
// P472: Case-zero older/equal-time/smaller Boolean outcomes, subsets 1/2/4/3/5/6/7, then all byte outcomes: 201/201/201/201/201/201/201/201.
// NOT kept: no native case-result/placement equality; original policies, observations, ring, iterator, linking and full body restored.
// M3 lane 16 r117 (fast with 0x13d320, MATCH each time; base 201). LEAD (match-only: a new one-caller comparator): case 0
// as an inline comparator in 0x13d320's own style (`bool result = false; if (older, or the same time and fewer pages) result
// = true; return result;`, called as `better = f(candidate, &best)`) with the second age as `MAX(physical->time - best.time,
// 0)` 115 (1194 B, first difference +0x1cc -> +0x2f9): the switch is then retail's whole, case 0 in place and the default arm
// byte for byte. The comparator returning the expression 204; the default arm as a comparator as well 115 (with the result
// style) / 194; lane 8's inline flag block with a default comparator 225 (1183 B); the clamp alone 209 (1228 B). On the 115
// lead: the insertion with `long first = physical->first;` read ahead of `entry->previous = NONE`, `long next` for the
// predecessor's successor and the predecessor taken afresh from `physical->blocks->data` at the join 104 (1213 B: every
// block retail's but for registers; retail holds NONE in EBX and the result in EDI); that with `entry->previous = NONE;` in
// both branches 100 (NONE then a register, but EDI with the result in EBX, loaded before the allocation test); only one of
// the two arms 105/114; lane 11 r95's two-stage insertion 107; the overlap bound as `pages + best.offset` 104 (same code); the
// walk on plain locals 118 (first difference +0x1). Patches: m3-lane16 build/r117/lead-0x13d370-s9.patch and -s1.patch.
// Round 198 (m3 lane 4, fast with the file and 0x13d320, MATCH each time; all restored): lane 16 r117's s9 lead rebuilt on
// main 100 (1213 B); on it the successor arms in the other order (`next != NONE` first) 100 (retail still puts that arm
// after the return). Lane 9 r109's 93 lead applies on main as is: 93 (first difference +0x338, aligned 43: only the walk's
// count/bit and the insertion's result/NONE are EBX/EDI swapped). On 93: the permuter (59 tries, 600 s) none below 93; an
// early `return result;` at the end of the insertion with the limit test reduced to `type == limit_index` 352 (first
// difference +0x1d); the predecessor's successor read at each use (no `next` local) 93 (same code); the allocation test
// as `NONE != result` 93 (same code); the walk's aggregate with the iterator ahead of the block 96. Ours materializes
// NONE (`or edi, -1`) before the allocation test, so that web outranks the result's and takes EDI; retail compares the
// immediate and materializes NONE in EBX inside the success arm.
// P506: Standard time/page pair
// factory/less/reversed-greater/constructors/readonly/readonly-less/ordinary/negated-order keys:
// 349/349/347/356/408/408/408/352. NOT kept: native policy placement and frame/extent not
// recovered; original complete body and includes restored.
// M3 lane 15 r86 (fast with the file and 0x13d320, all MATCH): lane 9 r109's 93 lead reapplied 93 (1213 B, first difference
// +0x338). On it: `entry->previous = best.previous;` in both NONE arms 93 (same code: VC propagates the NONE); the allocation
// in `long index`, copied to result at the top of the success arm, 211 (round 89's 211). No further natural form found on the
// 201 body. Body unchanged.
// M3 lane 8 r169 (fast with 0x13d320, MATCH each time): lane 9 r109's 93 lead rebuilt on main 93 (1213 B, first difference
// +0x338; left: the walk's high-water count/bit EBX/EDI where retail has EDI/EBX, the overlap sum built in best.offset's register
// with best.offset reloaded where retail adds into pages' register and compares a copy (`mov edx, edi; cmp eax, edx`), NONE
// materialized in EDI before the allocation test where retail tests the immediate and sets EBX to NONE in the arm, result in
// EBX for retail's EDI). On it: the insertion reading the block data at each use (no `blocks` local) 93, the walk iterator built
// by an aggregate initializer 93, the overlap test through a forceinline range helper `(offset, pages, other_offset,
// other_pages)` 93 (each the same code); the default policy as a result-style comparator too 360 (first difference +0x1); the
// limit update as a conditional store folded into the final test 354 (+0x2f). Body unchanged.
// M3 lane 16 r122 (fast with 0x13d320, MATCH each time; base 201): case 0 as `better = (time < best.time) | (time == best.time
// && pages < best.pages);` 242 (1194 B); case 0 as `better = time < best.time; if (time == best.time) better = pages <
// best.pages;` 235 (1178 B); the insertion's arms the other way round (`best.previous != NONE` first) 207 (1220 B); lane 16
// r117's s9 insertion (first/next locals, `entry->previous = NONE` in both first-block arms, the predecessor taken afresh)
// alone, without the comparator and the clamp, 212 (1225 B). LEAD (match-only): r117's s9 lead rebuilt on main 100 (1213 B,
// first difference +0xcc); an 1800 s fast annealing permuter run on it (seed 122, 183 tries) reached 95 with the insertion's
// arms the other way round (`best.previous != NONE` first; plus `++pages` and `pages = pages + segment_pages`, noise):
// build/r122/lead-0x13d370-perm95.patch in m3-lane16's worktree. Body unchanged.
// M3 lane 3 r249 (fast with 0x13d320, MATCH each time; base 201): case 0 as `if (time != best.time) better = time <
// best.time; else better = pages < best.pages;` 284 (1182 B, first difference +0x2f); case 0 as the ternary `better =
// time == best.time ? pages < best.pages : time < best.time` 284 (same code); `bool better = !have_best;` with the take test
// reduced to `if (better)` 222 (1228 B); `better` declared at the scan's scope, cleared per candidate, 201 (same code); both
// ages clamped `MAX(x, 0)` with the comparison written `candidate->pages * best_age < best.pages * age` 209 (1228 B, as the
// listed symmetric clamp). Case 0 stays threaded into the take test on every form. Body unchanged.
// MiniMax R (11-16), NOT kept: 194 (was 201), a 7-point gain, under the 8-point bar for a function above 30.
// P567: Standard logical disjunction/conjunction/both, relational providers and their
// disjunction/conjunction/both/complementary-retention boundaries: 213/209/252/362/369/358/400/423.
// NOT kept: no native policy-result, clamp or placement equality; original complete body restored.
// Round 252 (m3 lane 3, fast with 0x13d320, MATCH each time; control 201). Retail clamps both ages (`x > 0 ? x : 0` on the
// unsigned difference, cmp/sbb/and) with the clock in EDX, each difference in EAX and each clamp in the register of the
// value that dies (age ECX, best age EDX), then loads best.pages into EAX for its product. A `dword now` clock local for
// both differences with both ages as `MAX(now - ..., 0)` 209 (1228 B: both clamps retail's, but the candidate time and
// the first age take EAX, so `best.pages * age` folds the stack slot); its products written `age * best.pages >
// best_age * candidate->pages` 209 (same code); the products named in retail's order (`candidate_weight` then
// `best_weight`) 209 (same code); case 0 as `if (older, or the same time and fewer pages) better = true;` on main 201
// (1214 B), with the two clamps and the clock local 209. Case 0 stays threaded into the take test. Body unchanged.
// P582: Original policy Boolean scalar memcpy at case zero/case one/default, seven
// subsets, then complete scalar memmove: 286/201/201/286/286/201/286/273. NOT kept: no exact native common-result materialization,
// age-mask/product or policy placement recovery; original comparisons and complete body restored.
// b9L (11-17) walk against retail, fast build on r840: no behaviour difference found, no new form, score unchanged
// (201). Walked every statement, field offset, jcc sense, constant and callee argument. Agrees: pages and the 0..8
// clamp (0x13d3a3, 0x13d3b3-0x13d3ce), limit test (jl 0x13d3da, jg 0x13d3de) and the failure update (cmovg
// 0x13d423); ring fields (previous +0, time +4, offset +8, pages +0xc) stored in retail's order (0x13d465-0x13d46c);
// expiry adds the `type` argument [esp+0x1070], not limit_index, unsigned (0x13d4e0-0x13d4e4); oldest test unsigned
// (jae 0x13d4f9); `head = tail` on busy (0x13d537); scan compares: time unsigned (jbe 0x13d5a1), pages signed (jl
// 0x13d5b6); switch 0/1/default (0x13d5c7-0x13d5cd); case 0 unsigned time then signed pages (0x13d616-0x13d620);
// case 1 call 0x13d606 with ECX physical, ESI candidate, EDI &best as the matched 0x13d320 reads them; the walk's
// tests (jge 0x13d738, jle 0x13d747, handle built from the salt before the tests); oldest/best.previous fix-up
// (0x13d6ea-0x13d701); allocation failure to the limit update (je 0x13d76e); the three link arms (0x13d790,
// 0x13d7d6, 0x13d816). Retail's clamps are unsigned (cmp 0,x / sbb / and, 0x13d5d9-0x13d5ed), so identity on a
// dword: retail evaluates the candidate's age, then the best's, then multiplies candidate pages by the best's age
// first (0x13d5f3) and best pages by the age second (0x13d5f6). Left (layout and registers only): clock in EDX vs
// our EAX at 0x13d5cf, cases 0/1 in place (0x13d600, 0x13d60d), walk roles, data reload 0x13d7e1.
// Round 611: three-way timestamp order, older/equal/newer-first and explicit
// branches 216/214/231/201; with both unsigned age masks 227/225/216/209.
// NOT kept: no closer case-zero result or native size. Case-zero/case-one
// placement and the weighted-age register allocation still differ.
// M3 lane 17 r45 (fast with 0x13d320 and the file's six other functions, all MATCH throughout; control 201). Rebuilt for
// reference: the case-0 comparator in 0x13d320's style with the second age clamped 115 (1194 B); lane 9 r109's lead 93 (1213 B).
// New, all on the 93 lead: the deletion walk as a forceinline helper taking (physical, offset, pages), taking (physical, pages,
// offset), or taking the best candidate by pointer with the pages, 93 each (the same code: count EBX, bit EDI, the overlap sum
// built in best.offset's register); that walk helper alone on this body 201 (same code); the success arm's four NONE uses
// through a local declared in the arm (diagnostic) 93 (propagated: NONE is still materialized in EDI ahead of the allocation
// test, the result in EBX). Reading of retail for the next round: in the matched sibling 0x13d950 the walk's high-water count
// is given its register before the bit (ESI, then EBX), as here in retail (EDI, then EBX); on the lead ours gives the bit EDI
// first. In retail's found path EBX carries the bit, then the block data, then the pages (the sum is built there) and last the
// handle argument, and EDI carries the count, then best.offset (copied to EDX for the second test), then `this`. Body unchanged.
// Page-first time policy as smaller-first ternary, larger-first ternary, explicit branches,
// and strict default with inclusive override: 286/273/286/245. With both age masks:
// 265/233/265/188. NOT kept: 188 has a shared AL test but is 1194 bytes against retail's
// 1213 and moves best-candidate homes. Retail's ordered time comparisons still differ.
// Round 611: three-way timestamp order, older/equal/newer-first and explicit
// branches 216/214/231/201; with both unsigned age masks 227/225/216/209.
// NOT kept: no closer case-zero result or native size. Case-zero/case-one
// placement and the weighted-age register allocation still differ.
// Case-zero non-later admission, combined admission, later rejection and non-earlier rejection scored
// 222/222/222/201, also when reading each timestamp once.
// P598: Advance the ring ordinal after prefetch/after accumulation/before prefetch 250/355/273.
// While scan with early advance 250, with undersized entries skipped 355. Conditional
// best record/pointer/reference 248/248/248. The case-zero Boolean still needs its retail join.
// Eager tie mask, eager earlier-or-smaller mask, guarded mask and eager complement, then the four
// with symmetric age clamps 231/227/195/232/222/223/236/217. NOT kept: the 195 guard gains six,
// is 19 bytes short and still misses the native case-zero join. Case-zero materialization and the
// native weighted-age homes still differ.
// M3 lane 16 r133 (fast with 0x13d320, MATCH each time; control 201). On lane 9 r109's 93 lead (rebuilt, 93 at 1213 B):
// the overlap test as `offset < pages + best.offset && best.offset < offset + block pages` 93 (same code: the sum is
// still built in best.offset's register and best.offset re-read for the second test, where retail adds into pages'
// register and compares a copy, `mov edx, edi`); best.offset named in a local for the second test 93 (folded); the
// result declared first 389 (first difference +0x1d). On main: case 0 as `better = time < best.time; if (!better &&
// time == best.time) better = pages < best.pages;` 244 (1193 B); case 0 with the candidate's time named once 201 (same
// code). Body unchanged.
// M3 lane 4 r213 (fast with 0x13d320 and the file's six other functions, all MATCH each run; control 201, difflib-aligned
// 87 exact / 56 masked). Nothing kept. Lane 9 r109's lead rebuilt on today's base: 93 at 1213 bytes, first difference
// +0x338, aligned 36 / 14 (everything before the deletion walk is retail's). On it, each the same code (93): the overlap
// test through a forceinline helper taking the four values by value (block first, candidate first, with a result
// variable, with the parameters declared the other way round). Readings: the matched sibling 0x13d950 gets retail's
// walk from the same inline iterator (pool data in EBX, the salt read as `[index * size + data]` ahead of the pointer
// add), so the iterator's source is right and the walk's swap is this function's allocation: ours loads best.offset
// and the page count into EDI/EBX at the top of the found path, ahead of the salt read, so the data base goes to ECX
// and the add comes first; retail loads them after. (Diagnostic, reverted) the best candidate's address passed to an
// indirect call on a never-taken path, at its declaration 396 / on main 390, just before the walk 197 (1232 bytes):
// best.previous is then re-read after the allocation where retail keeps it in ESI across that call, so the candidate
// does not escape in retail and the lead's early loads are not an escape difference.
// M421: Sufficient-pages take/refinement 262; exhaustive take/retention 253/262; nested eligibility 253;
// first-candidate take with direct/shared eligibility 261/300; refined take with earlier-or-tied/equality result 270/270.
// NOT kept: the complete admission results shift the prefix and do not recover the retail policy join.
// M3 lane 1 r124 (fast with the file's six functions and 0x13d320, all MATCH each run). Lane 9 r109's 93 lead rebuilt (93,
// 1213 B, aligned 43). LEAD 40 (1213 B, first difference +0x356, aligned 18, masked 13; the permuter's full-image baseline
// also 40; patch build/r124/lead-0x13d370-40.patch; kept only with a match): on the 93 lead, the two insertion stages
// tested through one `bool at_head = best.previous == NONE;` used by both. The deletion walk's scan then takes retail's
// count EDI / bit EBX, and the insertion takes retail's result EDI / NONE EBX with the allocation test on an immediate
// (a direct second `best.previous == NONE` test adds a NONE use that pulls the NONE register ahead of that test; the
// single-stage insertion lets the head arm reuse ESI as the NONE value, 101). Left on 40: the walk's found path (retail
// keeps best.offset in EDI for both overlap compares with a `mov edx, edi` copy and builds the datum in ECX, copied to
// EBX at the call; ours re-reads best.offset and builds the datum in EBX) and a `sete dl; test dl, dl` from the bool where
// retail branches on `cmp esi, ebx`. On 93 (each 93, the same code): the walk's block offset named, `best.offset + pages`
// named, the allocation in its own local; one `entry->previous = NONE` ahead of the first test 102. On 40: the overlap
// test best-first 108; `pages + best.offset` 40; `best.offset < end` second 40; through a by-value four-value helper 40,
// a (block, start, end) helper 40; the datum index in a local 40; `long start = best.offset` 40; the block end named 40
// (each the same code); the bool declared ahead of `blocks` 46, ahead of the allocation 39 (first difference +0xcc,
// aligned 23); the bool used only by the second stage (first stage a direct test) 96 (1220 B), only by the first 93; a
// flag cleared and set in the first stage's head arm 93 (the lead's code); the single-stage insertion with the
// per-arm NONE stores 96; the permuter (30 tries) none below 40. On main: only the two-stage bool tail 212.
// M3 lane 4 r217 (fast with the file and 0x13d320, all MATCH; control 201, aligned 87, masked 56). On main: both ages
// `MAX(x, 0)` 209 (1228 B; retail clamps both on the unsigned clock, main's `MAX(0, x)` folds away), with case 0 as
// `if (...) better = true;` 209 and as an if / else-if pair setting it 209 (same code: only a helper boundary gives retail's
// materialised case 0). On lane 9 r109's lead rebuilt on this base (93, aligned 36, masked 14): 1..7 unused initialised
// locals 93 each (diagnostic, no symbol-count tie); the walk in 0x13d8b0's form (plain iterator and block locals through
// function_13d8b1) 107 (frame 4 bytes smaller, swap unchanged); the allocation test as `NONE != result` 93 (same code).
// Lane 13 r112 (fast with 0x13d320; control 201, aligned 118, registers masked 86): lane 9 r109's 93 lead rebuilt on today's
// base 93 (1213 B, aligned 43, masked 18; match-only, not kept). On it, each the same code (93): best.offset in a local
// inside the walk used by both overlap tests; the overlap end named with best.offset read directly; both named; best.offset
// copied to a local ahead of the walk; the two overlap tests nested with that local; the tests through a pointer to the
// best candidate; the take test as `!(have_best && !better)`; the allocation test as `!(result == NONE)`. On the kept body:
// case 0 as `!(time > best.time || (time == best.time && pages >= best.pages))` 222 (1220 B); as `time <= best.time && (time
// != best.time || pages < best.pages)` 222 (1220 B); as `(time < best.time && time != best.time) || (time == best.time &&
// pages < best.pages)` 201 (same code); the take test as `!(have_best && !better)` 201 (same code). Read again on the lead:
// retail keeps the count in EDI and the bit in EBX in the walk and then EDI for best.offset and the result, EBX for the
// data, the page sum, the handle and NONE; the sum goes into the pages register and best.offset's copy feeds the second
// test (`mov edx, edi; cmp eax, edx`), which is what a best.offset with two readers gives and ours never keeps.
// M3 lane 16 r139 (fast with 0x13d320, MATCH each run; control 201): the second age clamped as `MAX(physical->time -
// best.time, 0)` re-measured 209 (1228 B: the default arm is then retail's but for the scratch rotation, the candidate's
// time in EAX and the difference in ECX where retail has ECX then EAX, and best.pages folded into `imul eax, [esp + 0x44]`
// where retail loads it into EAX); on it the clock read once into a `dword now` used by both ages 209, the comparison
// written `candidate->pages * best_age < best.pages * age` 209, the products as `age * best.pages > best_age *
// candidate->pages` 209; both ages as unclamped `dword` locals with MAX() inside the products 373 (first difference +0x11).
// M3 lane 12 r149 (fast with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH; control 201): the deletion walk's iterator
// declared with the scan's locals 201 (same code); `oldest_time` initialised to 0 362 (1230 B); `best` declared ahead of the
// ring 201 (same code). Lane 9 r109's lead rebuilt on this body 93 (1213 B; walk count/bit and the overlap sum's register
// still swapped: retail sums into the pages register and keeps best.offset for the second test through a copy); on it
// the iterator declared with the scan's locals 93 (same code), `oldest_time` initialised 357 (1223 B).
// M3 lane 3 r267 (fast with 0x13d320, MATCH throughout; base 201, aligned 118): case 0's flag written false and set by an
// `if` 201 (same code, still jump-threaded); `bool better = !have_best;` with `if (better)` 222 (1228 B); the arms in the
// order default, 1, 0 204, in the order 1, 0, default 201; case 0 as `better = candidate->time < best.time; if (equal
// times) better = candidate->pages < best.pages;` 235 (1178 B) but aligned 93: case 0 is then not threaded and the three
// arms sit in retail's place, so the layout follows from case 0's threading. Match-only chain (a one-caller helper, not
// kept): case 0 through a file-local inline helper in 0x13d320's result style 237 (1178 B, aligned 90; case 0's `xor al,
// al ... mov al, 1` and the arm layout are retail's), as one `return` expression 204, forceinline 204; plus the second
// age as `MAX(physical->time - best.time, 0)` 115 (the default arm then byte for byte); plus the ring successor written
// at both uses 113; plus the insertion with the successor in a local and the before block re-read through the pool 101
// (1213 B); with the earlier 93 recipe's two-stage insertion 93. On the 115 form: the overlap sum as `pages +
// best.offset` 115, the second overlap test reversed 115 (same code each). On 93: an inline overlap helper (block and
// range, or four values) 93/93, the walk through plain locals 107, through the
// file's 0x13d8b1 iterator 93 / 107 with plain locals, `dword result` 93, `best` declared first in the function or before
// `candidates` 93, 1-8 dead locals 93; permuter on the 93 form (900 s, 94 tries) best 93. Left on 93: one EBX/EDI swap
// over the whole tail (the walk's high-water mark and bit, the overlap test's data and sum registers, and the
// insertion's result EDI / NONE EBX in retail, here the other way round with NONE also taking the `result != NONE` test).
// M3 lane 8 r199 (fast with 0x13d320, the file's six other functions and 0x16b840, all MATCH each run; control 201): lane 1
// r124's 40 lead rebuilt 40 (1213 B, first difference +0x356, aligned 18). On it: the insertion tested through a plain `long
// previous = best.previous;` copy in place of the bool, used by both stage tests and both block indexes 93 (the `sete` goes, but
// NONE then takes a register ahead of the allocation test and the walk scan and the tail swap EBX/EDI), the copy for the two tests
// only 93, the copy taken ahead of the allocation 93; the bool as a flag set by a branch (`at_head = false; if (...) at_head =
// true;`, either arm form, or declared ahead of the allocation) 93 each (threaded, as the copy); `long const &` bindings of
// best.offset and of pages for the overlap test, before or inside the walk, or a named start read through one, 40 each (same
// code); a single-stage insertion with `entry->next = first; first = result` in each head sub-arm or once after them 96/96; one
// `entry->previous = NONE;` ahead of the first-block test on the copy form, the two single-stage forms and the lead 102/100/101/92.
// Permuter on the 40 lead (600 s, seed 199, 59 tries): none below 40. Body unchanged.
// M3 lane 15 r110 (fast with 0x13d320 and the file's six other functions, all MATCH each run; control 201): lane 1
// r124's 40 lead rebuilt on today's base, 40 at 1213 B (first difference +0x356). On it: both insertion stages tested
// directly on best.previous 93 (the threading is then retail's `cmp esi, ebx; jne`, but the NONE constant takes a
// register from the allocation test on, `or edi, -1; cmp eax, edi`, and the result moves to EBX); the first stage
// direct and the second through the bool 96 (1220 B); the first through the bool and the second direct 93. In the
// deletion walk: best.offset read into two locals with one initialiser, one per overlap test, 40; the same with
// `pages + start` 40; best.offset in a local read through a `long const &` for both tests 40 (each 40 the same code:
// best.offset is still re-read for the second test, where retail keeps it in EDI and compares a `mov edx, edi` copy).
// AC597: Independent head retirement and policy result with admission/rejection flags, unequal-first and
// equal-first tie breaks in both forms, and later/earlier timestamp gates:
// 223/228/228/210/228/210/244/223.
// Best-present set at eligible join 201; carry acceptance into best-present 281;
// replacement pointer selected in the cases 182, assigned in explicit arms 253 or created
// at the copy 201; replacement ring index 256; loop increment from saved successor 201;
// insufficient candidate continues to that increment 201. NOT kept: the 182 form brings the
// cases inside the loop, but uses pointer masks instead of retail's shared AL test,
// moves the first difference earlier and shortens to 1193 bytes.
// Paired unsigned elapsed values with conditional ages, assigned ages, named products or compound products
// with the original and split case-zero tie tests 373/299/373/373 and 373/299/373/373.
// Written-differs at 201. NOT kept: Six forms reach 1213 bytes at 373 with the first difference moved
// into the prologue. The assignment forms score 299, change the frame and no longer reproduce the policy
// layout. All four controls stay exact. The opening body is restored.
// Eager older-or-tied, eager rejection complement, eager non-later gate and
// short-circuit age with eager tie 231/232/227/233; with both age masks
// 222/217/223/244. The rejection complement with both masks reaches 1213 bytes,
// but changes the earlier stack layout and still misses the common AL join.
// M3 lane 6 r209 (fast with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH; control 201): lane 1 r124's 40 lead rebuilt on
// today's file 40 (1213 B, first difference +0x356). On it: the head flag as a `long` 93 (1214 B), as `bool const` 40 (same
// code), the second stage on `!at_head` with its arms swapped 93, the flag declared between the pool and entry pointers 46
// and ahead of both 46 (first difference +0xcc each).
// M3 lane 1 r135 (fast with the file's six functions and 0x13d320, all MATCH; round 124's 40 lead re-applied, 40 at +0x356):
// on it, 1 to 7 dead longs at the top 40 each (no phase effect on this integer code); the walk test through `long const
// start`/`end` named in the loop, through a block pointer local, as two nested ifs, with the block's end named, 40 each
// (same code: the second compare still re-reads best.offset where retail keeps it in EDI with a `mov edx, edi` copy); one
// test of best.previous with the head arm's next/first stores in both of its sub-arms and the predecessor re-read through
// a fresh pool base 100, with those stores once after the sub-arms 96 (first difference back to +0x338: the walk's scan
// registers flip), both with a named `long previous` 100/96 (same code). Main's body unchanged.
// Explicit two- and three-outcome candidate decisions: timestamp expression 212/212,
// inequality selects the test 273/273, equality refinement 212/212 and ordered accept/reject 210/210.
// NOT kept: all raise the score and change the extent. The retail policy join still differs.
// M3 lane 15 r116 (fast with 0x13d320 and 0x13d830, both MATCH; control 201): lane 1 r124's 40 lead re-applied on today's file,
// 40 (1213 B, aligned 22: the overlap walk, where retail loads best.offset into EDI, sums `pages + offset` into EBX and
// compares a `mov edx, edi` copy, with the handle built in ECX and moved to EBX for the delete call; and the head flag's
// `sete; test` ahead of retail's direct `jne`). On the lead: the walk test as `pages + best.offset`, with `best.offset <` on
// the left of the second test, with both tests start-first, with the block's size first in the end sum, and pages-first with
// size-first 40 each (same code); the head flag as `bool const`, `NONE == best.previous`, `!(best.previous != NONE)` and
// through a named `long previous` 40 each (same code). Main's body unchanged.
// M3 lane 7 r201 (fast with 0x13d320, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH; control 201). Lane 1 r124's 40 lead
// rebuilt 40 (1213 B, first difference +0x356) and lane 9 r109's 93 lead 93 (+0x338). Read on them: retail's insertion has
// one `cmp esi, ebx; jne` on the predecessor with the NONE register set just ahead of it (`or ebx, -1` after the
// allocation's immediate test) and the second stage threaded into each arm; the 93 lead starts that register ahead of the
// allocation test (and swaps EBX/EDI from the walk on), the 40 lead starts it at the flag's compare as retail but keeps
// `sete dl; test dl, dl`. On the 93 lead: one `entry->previous = NONE` ahead of the first-block test 102 (re-measure; no
// NONE register at all, both tests on immediates and the head arm using the predecessor's register as NONE); the
// insertion moved out of the candidate block, after it, under its own `result != NONE` 93 (same code); the second stage
// keyed on `entry->previous == NONE` 93 (same code); the second stage through a `long *` to the link to rewrite (the
// list head or the predecessor's successor) chosen by a conditional 112 (1191 B). On the 40 lead: the head flag as a
// `byte` 40 (same code); the second stage through that link pointer chosen by the flag 105 (1196 B). So the NONE
// register appears only with two NONE stores in the head arm's sub-arms, and where it starts follows the first stage's
// compare: a flag compare starts it there, a direct branch compare joins it to the allocation test. Body unchanged.
// M3 lane 16 r162 (fast with 0x13d320, MATCH each run; control 201): lane 1 r124's 40 lead re-applied (patch -o), 40 at
// 1213 B. On it: both stages tested directly on best.previous with one `entry->previous = NONE;` ahead of the head arm's
// first-block test 102 (first difference +0x338); the bool kept with that single store 92 (+0xcc); the allocation as
// `if ((result = record_pool_allocate(...)) != NONE)` 40 (same code); the overlap test with its conjuncts swapped (block
// end first) 108; as `!(offset >= end || offset + pages <= start)` 40 (same code). Body unchanged.
// M3 lane 8 r213 (H2M_FAST with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH; control 201): on main, the take test as
// `better || !have_best` 201 (same code). Lane 1 r124's 40 lead re-applied (40 at 1213 B, first difference +0x356); on it:
// the best candidate copied into a fresh local at the walk's top and read by the overlap test 184 (1236 B, frame grows);
// best.offset in a local declared ahead of the walk loop 40; the overlap end named inside the loop as `pages + best.offset`
// 40; that with best.offset named first and used for both tests 40 (same code each: the sum still lands in best.offset's
// register and the second test re-reads it, where retail sums into the pages register and compares a `mov edx, edi` copy).
// Winner copied by members, using ring fields, retained time, retained pages, or both:
// 355/377/355/366. Initialized winner record with the same four inputs: 344/377/345/366.
// NOT kept: all change the 0x1054 probe and score higher. The shared policy test still differs.
// M3 lane 2 r128 (H2M_FAST with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH; control 201): lane 1 r124's 40 lead
// re-applied (patch -p0), 40 at 1213 B (aligned 18, masked 13). On it: the overlap end named ahead of the walk
// (`long end = best.offset + pages;`, used by the first test) 381 (1218 B); the head flag preset false and set true
// inside a direct `best.previous == NONE` test 93 (+0x338: the NONE register then joins the allocation test); best.offset
// bound to a `long const &` ahead of the walk and used by both tests 40 (same code); a plain local for it with the sum
// written pages first 40 (same code); the walk's block through a local pointer 40 (same code). Body unchanged.
// Updated page total 213, updated timestamp 374, both 373, winner timestamp 201,
// winner plus updated timestamp 374, winner plus both 373, conditional timestamp 376,
// and updated page total with named weighted products 213. NOT kept: no gain at retail length. The policy join still differs.
// M3 lane 8 r218 (H2M_FAST with 0x13d320, MATCH each run; control 201): lane 1 r124's 40 lead rebuilt (patch -o) 40 at
// 1213 B. On it, each byte for byte the lead: the iterator's handle named in a local ahead of the overlap test 40; the
// block's offset named once for both tests 40; the overlap test inverted with `continue` 40 (retail's handle in ECX and
// best.offset in EDI are not reached). The lead's comparator helper replaced in place by `if (... || ... && ...) better =
// true;` 232 (1246 B) or by `better = time != best.time ? time < best.time : pages < best.pages;` 263 (1200 B). Body unchanged.
// Retirement before winner copy 243, ordinal before eligibility 355, read-only ranked record 201.
// Page total before timestamp 367, tie break 284.
// Ordinal before candidate updates 250, retirement and policy rejection continue 324.
// NOT kept: the tied forms leave case zero threaded. The other forms disturb the matching prefix.
// Retirement with an explicit end-of-ring check 254. NOT kept: the matching limit setup changes.
// M3 lane 1 r150 (h2m fast with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH each run; control 201): `better` typed
// `long` 210 (1223 B), `byte` 201 (same code). Lane 1 r124's 40 lead rebuilt (patch -o, 40 at 1213 B). On it, in the
// deletion walk: the overlap end built through a `long &` bound to a fresh local (`sum = pages; sum += best.offset;`) 55
// (the offset load then follows the handle as retail, but the sum still lands in best.offset's register); that with
// best.offset in a local read through a `long const &` for both tests 55; the const-reference start alone 40; the end
// as `long end = pages; end += best.offset;` 40 (same code). Body unchanged.
// M3 lane 1 r152 (h2m fast with 0x13d320, MATCH each time; control 201): the switch's case 1 written ahead of case 0
// 201 (same code); the take test as `better || !have_best` 201 (same code); the ring head advanced ahead of the take test
// 243 (1194 B); `better` started as `!have_best` with the switch under `if (have_best)` and the take test on `better`
// alone 222 (1228 B); the default arm's two ages typed dword 201 (same code).
// M3 lane 5 r230 (h2m fast with 0x13d320, MATCH; control 201): lane 1 r124's 40 lead rebuilt 40 (1213 B, first difference
// +0x356; the insertion tail after the flag's `sete dl; test dl, dl` is retail's). On it: the first stage's arms inverted
// (`if (!at_head)` with the predecessor arm first) 92; the overlap test written range-first (`best.offset + pages >
// offset && best.offset < offset + block pages`) 40 (same code); the head flag's comparison inside one, two or three
// parenthesis pairs 40 each (no phase effect on this integer code). Body unchanged.
// M3 lane 1 r155 (H2M_FAST with 0x13d320, MATCH; control 201): the limit index through a PIN macro 201 (same code); the
// limit test as `limit_index <= 0 || pages < limit` 333; case 0 as `if (time != best time) better = older; else better =
// fewer pages;` 284 (1182 B); both ages `dword` with `MAX(x, 0)` (retail's two clamps) 209 (1228 B); the failure limit
// update through a MIN macro 202.
// M3 lane 16 r175 (H2M_FAST with 0x13d320, MATCH each run; control 201): case 0 as `time == best.time ? pages < best.pages :
// time < best.time` 284 (1182 B); with every compare best-first 201 (same code); as `!(time > best.time) && (time !=
// best.time || pages < best.pages)` 222 (1220 B); as an if/else on `time != best.time` setting `better` in each arm 284
// (1182 B); the default arm with both ages `MAX(x, 0)` and `pages * best_age < best.pages * age` 209 (1228 B). Body unchanged.
// M3 lane 11 r156 (H2M fast with 0x13d320, MATCH; lane 1 r124's 40 lead re-applied, 40 at 1213 B, aligned 18, masked 16):
// on the lead, the deletion walk as a forced-inline range helper (physical, offset, count) 40 (same code), that helper
// plain `inline` 291 (1089 B, kept out of line), a (physical, offset, end) helper with the end summed at the call 381
// (1218 B), the helper's parameters as (physical, count, offset) 40, its end named inside its loop 40 (same code each:
// best.offset is still read again for the second test). Reading: retail's insertion is one `cmp esi, ebx; jne` with the
// head arm's link stores duplicated into both of its sub-arms and the other arm's second stage reading the pool data
// again, i.e. main's single-stage shape plus a fresh pool read. Body unchanged.
// M3 lane 12 r177 (H2M_FAST with 0x13d320, MATCH each run; control 201): case 0 through a plain result-flag comparator
// defined beside 0x13d320 in its own file and inlined by LTCG 237 (1178 B); that with the second age as `MAX(x, 0)` 115
// (1194 B, the forced-inline lead's code; match-only), with 0x13d320's (physical, a, b) parameter list 115 (same code);
// `bool better;` with no initialiser 201 (same code); the deletion walk on plain iterator/block locals as in 0x13d950
// 212. Body unchanged.
// M3 lane 11 r159 (h2m fast with 0x13d320, 0x13d830, 0x13d8b0, 0x13d950; control 201; lane 1 r124's 40 lead re-applied, 40
// at 1213 B). Reading: retail's insertion (one `cmp esi, ebx`, the head arm's next-link stores duplicated into both of its
// sub-arms, the else arm's second stage reading the pool afresh) is a two-stage insertion merged by jump threading. On
// main: the else arm's next-link stage through a `before` formed again from the pool after the previous-link stage
// 211; the insertion as two stages each testing `best.previous == NONE` directly 209; the fresh-pool form with both
// ages `MAX(x, 0)` 221; the default arm's clamps written inline in the product test (both `MAX(x, 0)`) 209; both named
// ages `MAX(x, 0)` with the products written age first 209. Body unchanged.
// M3 lane 2 r143 (h2m fast with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH; control 201): case 0 as `time <=
// best.time && (time != best.time || pages < best.pages)` 222 (1220 B); the default arm's clamped ages written inside the
// product test 201 (same code); `better` typed `dword` 210 (1223 B); the default arm written first, then cases 0 and 1,
// 204; case 0 as `time < best.time || (!(time > best.time) && pages < best.pages)` 201 (same code). Body unchanged.
// M3 lane 11 r162 (H2M_FAST with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH; lane 1 r124's 40 lead re-applied, 40 at
// 1213 B, aligned 18, masked 16). On the lead, the insertion's `at_head` flag (ours `sete dl; test dl, dl`, retail one
// `cmp esi, ebx; jne` with stage 2 threaded into both sub-arms) replaced by `long previous = best.previous;` tested in both
// stages 93 (masked 20: the threaded shape is retail's, but the result then takes EBX and the NONE constant EDI from the
// allocation test on, retail the reverse); by `best.previous == NONE` tested directly in both stages 93 (same code); on
// that, the overlap end as `pages + best.offset` 93 (same code) and the second overlap test as `best.offset < offset +
// pages` 93 (masked 21). Body unchanged.
// The time-and-page rule still threads into the take branch. Earlier-timestamp branches 212, later-timestamp
// branches 246, tie first with earlier and later time 219/219, combined earlier and later time expressions
// 247/242, packed time and signed-page ranks 356, packed ranks with symmetric age clamps 390. The packed form
// changes the frame probe.
// M3 lane 13 r153 (h2m fast with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH; control 201; lane 1 r124's 40 lead rebuilt,
// 40 at 1213 B). Readings on the lead. The walk: the overlap end is formed in a copy of its higher-ranked operand, here
// best.offset (its member is first named late, pages at the top), and best.offset is then read from memory again; retail
// forms it in the page count's register because best.offset stays in EDI for the second test, so the open cause there is
// that this build does not hold best.offset in a register across the two tests. 60 single allocator decisions forced on
// the lead (picks and ranks of the walk's values): none below the lead. The insertion through `long previous =
// best.previous;` tested in both stages re-measured 93: the result avoids EDI there because a waiting value has only EDI
// left, and takes EBX; forcing the result to EDI leaves fewer differing rows but moves the first one up to +0xcb. On
// main: the insertion as one successor lookup (`next` from the head or the predecessor), one stage for the previous link
// and one for the next link 255 (1196 B); the candidate prefetch on `(i + 1) % 256` with the index stepped by the same
// expression (no `next` local) 201 (same code); the insertion's predecessor index in a `long previous` used by its test
// and its lookup 201 (same code).
// The time-and-page rule still threads into the take branch. Earlier-timestamp branches 212, later-timestamp
// branches 246, tie first with earlier and later time 219/219, combined earlier and later time expressions
// 247/242, packed time and signed-page ranks 356, packed ranks with symmetric age clamps 390. The packed form
// changes the frame probe.
// Round 467: compound Boolean policy results for timestamp, physical and weighted
// cases in seven subsets 286/201/286/201/286/201/286. Strict timestamp result then
// compound equal-time page result 212 (1194 B). That places both cases in the loop
// at the common AL test. It leaves SETB/OR and the weighted-age mask differences.
// With both age clamps 216, with both from one tick read 216.
// Replacement pointer with null rejection: per policy 182, after the join 201,
// separate timestamp tie 213, separate earlier/later arms 218. Incumbent rejection:
// 239/233/239/239. NOT kept: the 182 form shortens to 1193 bytes and tests
// a pointer at the join where retail tests AL. The weighted-age masks still differ.
// The timestamp case still threads into the copy. Independent winner-valid stores after or before
// the copy 201/242; true-default or explicit no-winner decision with separate validity 201/201;
// old validity carried across early update 207; logical or compound Boolean validity 280/281;
// conditional field publication 355. NOT kept: the tied forms retain the policy layout, and the
// logical validity and field publication forms reach retail length with a different frame probe.
// Move the timestamp policy before the other cases with a single expression, tie override,
// named earlier/equal tests or explicit rejection: 240/240/294/240. Move the callback
// policy before the others with the same timestamp forms: 207/240/289/291.
// NOT kept: dispatch still differs, and most forms shorten the scan.
// M3 lane 16 r188 (H2M_FAST with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH; control 201): case 0 as `time <=
// best.time && (time < best.time || pages < best.pages)` 222 (1220 B); case 0 as `better = time < best.time;` then
// `if (time == best.time) better = pages < best.pages;` 235 (1178 B); the policy read into a `long state` for the switch
// 201 (same code); the predecessor's next index named once (`long next = before->next;`) for its test, the successor
// lookup and the entry's next link 203 (first difference +0xcc); the overlap end named ahead of the deletion walk
// (`long end = best.offset + pages;`) 387 (1227 B). Body unchanged.
// Timestamp rejection with rejection or acceptance default, opening/symmetric age
// masks 229/207 each. Three-arm rejection 257/265, equality first 286/226.
// NOT kept: all shorten the scan and score higher. The default forms add a
// CL test and SETE ahead of the joined AL test.
// Saved timestamps with a distinct-time branch 284, earlier test and tie override
// 235, named tie result in the later arm 230, and scoped equal/unequal result 284.
// With both age bounds in the same operand order 279/227/213/280. NOT kept:
// all shorten the body past 1213 bytes and fail to recover the shared policy join.
// Guarded products for candidate, incumbent or both, conditional products in the same order,
// then both from one clock read with guarded stores or zero-first conditionals: 414/219/270/274/219/305/270/305.
// NOT kept: both incumbent-only forms retain the 0x1054 frame but grow the body. The other
// forms change the probe. The common AL policy test and both weighted-age masks remain open.
// M3 lane GA r11 (fast with 0x13d320/0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950, all MATCH; control 201
// at 1214/1213 B, +0x1cc; 34 trials): clean default-arm dual MAX(x,0) variants (normal/revcmp/revmul/dword/best_first/
// inline/prods) 209..217 (al 194..209, mk 84..87); clean symmetric 2-stage insertion (like block_delete, no at_head)
// 215 (mk 62), with Stage-1 blocks + dual MAX 222 (mk 52); clean case-0 `if` without reset / nested `if` / if-else
// have_best + 2-stage insert 226 each; combining block-scoped `bool older` (no one-caller helper) + dual MAX(x,0) +
// symmetric 2-stage insertion hits mk=25 (`216`, `1197 B`), and with Stage-1 `blocks` + dropping `long next` hits
// `mk=23` (`221`, `+0x1cc`, case 1/case 0/join and full 2-stage insertion CFG 100% retail without any helper, leaving
// default `eax/ecx`, copy `eax/edx`, walk `ebx/edi` + `add edi, ebx`, and insert `ebx/edi`); with `at_head` 207 at
// 1213 B (mk 38). Body restored at 201.
// M3 lane 3 r311 (fast screen with the file's six other functions and 0x13d320, all MATCH; control 201): the default
// arm's two ages clamped by explicit `if (age < 0) age = 0;` statements 274 (retail's 1213 B, but the frame shrinks to
// 0x1040 and the entry registers change); only the second age clamped that way 395 (1255 B); the take test as
// `better || !have_best` 201, the scan loop as `for (long i = head, next; i != tail; i = next)` 201 and the default arm's
// comparison written `candidate->pages * best_age < best.pages * age` 201 (all three the same code). Body unchanged.
// M3 lane 16 r193 (H2M_FAST with 0x13d320, MATCH each run; lane 1 r124's 40 lead rebuilt, 40 at 1213 B, aligned 18, masked
// 13). On the lead: `best` declared at the top of the function 40 (same code); the deletion walk on plain iterator/block
// locals 55 (first difference +0x1); the first overlap test as `offset - best.offset < pages` 39 (best.offset now loaded
// once into EDI as retail, but the second test still reads it from memory again where retail compares a register copy);
// one to seven unused initialised locals at the top 40 each (no phase effect); the datum index read into a local ahead of
// the overlap test 40 (same code). The allocator's ranking of the lead's walk
// was read: the overlap sum is formed in the best-offset copy where retail forms it in the page count's register.
// M3 lane 3 r314 (H2M_FAST with 0x13d320, MATCH each run; control 201, aligned 118): retail clamps both default-arm ages
// with the unsigned `x > 0 ? x : 0` mask (here `MAX(0, x)` on the unsigned difference folds away) and loads best.pages
// into EAX for `imul eax, ecx`. Forms: the second age as `MAX(physical->time - best.time, 0)` 209 (1228 B; candidate time
// and age land in EAX against retail's ECX, the best.pages product still folds the stack operand); that with both
// products written age first 209 (same code); with best_age computed first 217; with the time read once into a `now`
// local used by both ages 209 (same code); case 0 as an if/else on equal times 284 (1182 B). Body unchanged.
// M3 lane 13 r166 (reduced-image screens, control 201): the two ages with the fold swapped (first `MAX(0, x)`, second
// `MAX(x, 0)`) 203; the switch written default, case 1, case 0 204; case 0's test as `? true : false` 201 (same code);
// the comparison as a difference `> 0` (measured only, not overflow-safe) 203; the two weighted products named 201 (same
// code); best_age first with both ages `MAX(x, 0)` 217. Body unchanged.
// M3 lane 8 r248 (fast screen with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH each run; control 201; body unchanged).
// Lane 1 r124's 40 lead re-applied 40 (1213 B, +0x356; left: the walk loads the block offset ahead of the handle's salt and
// sums into best.offset's register, and the head flag's `sete; test`). On main: `better` declared without an initialiser
// and cleared at the top of the have_best arm 201 (same code); both default-arm ages as `dword` with `MAX(x, 0)` 209
// (1228 B); that with the cleared flag 209; case 0 written from the best side (`best.time > candidate->time || ...`) 201
// (same code); case 0 as a ternary on equal times 284 (1182 B, +0x2f). Reading: retail's three policy cases all leave the
// result in AL and join at one `test al, al` (default, case 1, case 0, then the join); ours places case 0 and case 1 after
// the scan loop and threads the default arm's `setg` into the take test.
// M3 lane 2 r163 (H2M_FAST; control 201; lane 1 r124's 40 lead rebuilt, 40 at 1213 B, first difference +0x356). A
// forced-ranking search on the lead (40 single decisions) found none below 40: the walk's handle, block offset and
// overlap sum sit in EBX/ECX/EDX against retail's ECX/EDX/EBX, and ours schedules the block offset load (folded as
// `[eax + ebx + 8]`) ahead of the salt read where retail reads the salt first. On the lead: the delete call's handle
// built from the block's salt and the iterator index 376; the overlap test as a negated `>= || <=` 40; the pool pointer
// in a local for the iterator 40; the second overlap test written best-first 40; the first written sum-first 40 (the
// last four the same code). Body unchanged.
// M3 lane 6 r259 (reduced-image screens with 0x13d320/0x13d830/0x13d8b0/0x13d950, all MATCH each run; control 201,
// aligned 118, masked 86; lane 9 r109's lead rebuilt 93, lane 1 r124's lead 40). On the 40 lead, each the same code (40):
// the overlap test through a forceinline helper taking (block, pointer to the best candidate, pages); that with the end
// summed pages first; that with a result flag; a four-value helper that adds each start into its count parameter. On the
// 93 lead: the pointer helper 93 and its result-flag form 93 (same code). On the 93 lead, the insertion as one stage with
// the first block's handle read into a local ahead of the `entry->previous = NONE` store (tested, then used for the
// lookup, the next link reading physical->first again) and the predecessor arm reading the pool afresh for its next
// link: 100 at 1213 B (aligned 67, masked 29). The head arm then has retail's order (first loaded and compared, the NONE
// store between the compare and the branch, first read again in the empty arm), but with a single NONE store the
// constant gets no register (the predecessor's register serves as NONE) and the result stays in EBX; that with the
// predecessor arm first 100; with the NONE store written in both sub-arms in place of the local 95. On main: the
// first-block local alone 202 (1215 B); with the next link taken from that local 203 (1216 B). Diagnostic (not valid
// code, discarded): the 93 lead's allocation test against a different constant still leaves the result in EBX and NONE
// in EDI, so the allocation test's NONE use is not what swaps them. Read from the allocator's ranking: on the 93 lead
// the scan's count and the insertion's result each find EDI and EBX free and take EBX, because EDI carries a cost there
// that the 40 lead does not show; the lead's head flag is a ninth value in the insertion's first block and lifts the
// result's rank from 72 to 74. One forced decision on the 93 lead (count to EDI) gives 87, (result to EDI) 101 with
// fewer differing rows. In the walk, best.offset and the page count are block-local temporaries here (EDI and EBX on the
// 93 lead, as retail, but loaded ahead of the salt so the pool data takes ECX); retail's `mov edx, edi` copy for the
// second test says its best.offset value lives across both tests' blocks, which no spelling of the test gave. Body
// unchanged.
// M3 lane 16 r206 (fast screen with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0, 0x13d830, 0x13d8b0 and 0x13d950, all
// MATCH each run; control 201; body unchanged). GB8's two match-only leads rebuilt on this tree: the case-0 helper with
// the two-stage insert 96 (1213 B, first difference +0x338), that with the shared head-test bool 83 (first +0x356).
// Read against retail, the 83 form is retail's code but for three places: the deletion walk (retail loads the best
// offset once into EDI, adds it into the pages register, copies it to EDX for the second compare and builds the datum
// index in ECX; the 96 form has the index right and adds the other way round, the 83 form builds the index in EBX),
// the head test (the bool is materialised, `sete dl; test dl, dl`, where retail branches on the compare), and the
// head's non-empty arm (retail forms the first block's address with `lea` and stores through it). Allocator reading
// of the two leads: in the 96 form the NONE constant's value covers the allocation's result test as well and wants
// EDI, so the result takes EBX; in the 83 form it starts at the head test and the result takes EDI as in retail.
// Walk forms on both leads (96 / 83 each, the same code as the lead in all eight): the best offset in a local inside
// the walk with `pages + offset`, with `offset + pages`, with the end named too, with the block's offset named too.
// A forced-ranking search on the 96 form (45 single decisions): best 90 (the walk's sum register), 98 with the lowest
// instruction distance (the element base in EBX, first difference back at +0xcb); two and three of the differing
// register picks together 94 to 98, so the lead needs more than three decisions at once and stays a lead.
// M3 lane 12 r207 (fast screen with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH
// each run; control 201, difflib-aligned 87, 87 with stack offsets masked, 56 with registers masked too). New: case 0
// in a block of its own, `bool older = false; if (older test) older = true; better = older;`, gives retail's
// materialised `xor al, al ... mov al, 1` with all three cases in place before the shared `test al, al`, with no
// helper: 234 (1178 B, aligned 72/72/42; a flag set inside a test, match-only); that with the second age as
// `MAX(physical->time - best.time, 0)` 225 (1183 B, aligned 85/83/38: the switch is then retail's but for the
// default arm's product order); that with the insertion written in 0x13d830's idiom (each block read as
// `((s_physical_block *)physical->blocks->data)[index & 0xffff]` at its use, the successor's next in `long next`,
// the predecessor read afresh after the arms) 203 at retail's 1213 B (aligned 92/89/33); that with the successor
// through one `after` pointer 204 (aligned 96/93/43); that with the entry, the head arm and the successor read
// through a `blocks` local and only the predecessor read afresh 215 (1198 B). Left on the 203 form: the default
// arm's product order, the deletion walk (retail adds into the pages register and compares a copy of best.offset)
// and the insertion's data reloads (retail reloads only for the predecessor after the arms). Body unchanged.
// Ordering the two records by timestamp and then pages scored 287. Three-way timestamp order with a direct or
// three-way page tie scored 247/247. A weight per candidate and an age per candidate each scored 209. Comparing
// the page/age ratios scored 201, returning the earlier record 256, and reporting equality separately from the
// timestamp comparison 201. Both ties kept the first branch difference at +0x1cc.
// M3 lane 2 r172 (reduced-image screens with the file's six other functions and 0x13d320, all MATCH each run; control
// 201; lane 1 r124's 40 lead rebuilt 40 at 1213 B, first difference +0x356; body unchanged). Reading of the lead's
// walk: `best.offset + pages` is one three-operand sum whose two inputs are both reloaded, and the reload that is not
// read again gives the sum its register. Here best.offset is not read again in its block (the second test is a new
// block and reads memory), so the sum takes its copy and the page count sits in EDI; retail keeps best.offset's
// reload (EDI) across both tests (`mov edx, edi`), so its sum takes the page count's register (EBX), and the handle,
// which has EBX here only by the delete call's preference, is built in ECX. The operand sort does not explain it
// (the page count is the function's lowest-ranked local, best.offset a late one); one forced decision on the
// handle's register gives 92 and one on the block offset's 90 with fewer differing rows, so more than one is needed.
// On the lead: the page count as an unsigned operand of the sum 40 (same code); the two overlap tests in the other
// order 108; the delete call's handle through the existing data_datum_index lookup 398 (1233 B: its NONE guard
// stays); the head flag held as its negation (`best.previous != NONE`, tested with `!`) 39 (`setne dl; test dl, dl;
// jne`: the branch lines up, the materialised flag stays); both stages tested directly 93 (re-measure: the scan's
// count and bit, and the result and NONE, swap EBX and EDI, and NONE's register starts ahead of the allocation test);
// that direct form with the new block's absolute index named ahead of the entry pointer 93, with the pool pointer
// named for the block array 93 (a named one-use value there does not lift the result's rank as the flag does).
// M3 lane 6 r268 (fast screen with 0x13d320, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH each run; control 201; body
// unchanged). Lane 1 r124's 40 lead re-applied, 40 at 1213 B (first difference +0x356, aligned 18). On it, each 40 (same
// code): the best record declared at the function's top ahead of the page count, the block walk's iterator declared
// there, both together (the declarations alone do not move the walk's sum into the page count's register). The best
// record copied member by member on the lead 356 (first difference +0x1). On main: both ages typed `dword` and both
// clamped as `MAX(x, 0)` 209 (1228 B, the listed both-clamps code).
// M3 lane 5 r271 (reduced-image screens with 0x13d320, 0x13d170, 0x13d230, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH
// each run; control 201, aligned 118). Lane 1 r124's 40 lead re-applied, 40 at 1213 B (first difference +0x356, aligned
// 18). Retail's walk reads the salt ahead of the element add, builds the handle in ECX and copies it to EBX at the call,
// keeps the page count in EBX for the sum and best.offset in EDI, copied to EDX for the second test (the copy a second
// read of one value leaves after it is merged). On the lead, each 40 (aligned 18): best.offset read into two locals,
// one of them summed with the pages afterwards (the copy diagnostic: no copy appears); the block and its handle
// named ahead of the test; the handle alone named ahead of the test; the test written best-first (`best.offset + pages
// > offset && best.offset < offset + pages`, aligned 23). The second insertion stage tested on the new entry's
// predecessor link (`entry->previous == NONE`) with the first a direct test 93 (first difference +0x338). Body
// unchanged.
// M3 lane 12 r216 (fast screen with 0x13d170, 0x13d230, 0x13d320, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH each run;
// control 201). Lane 1 r124's 40 lead re-applied, 40 at 1213 B (first difference +0x356); on it the deletion's overlap
// test written as its negation, `!(offset >= best.offset + pages || offset + block pages <= best.offset)`, 40, and as a
// `continue` past non-overlapping blocks ahead of the delete call 40 (both the lead's code: best.offset is still read
// twice, the sum built in its copy, where retail keeps it in EDI and adds into the page count's register). On main: the
// best flag typed `long` 288 (1217 B, first +0x11); the two overlap tests in the other order 203 (first +0xcc);
// `oldest_time` declared beside `oldest` 201 (same code). Body unchanged.
// M3 lane 8 r265 (fast screen with 0x13d320 and 0x13d830, MATCH each run; control 201). On main: both ages clamped as
// `MAX(x, 0)` (retail's default arm clamps the second age with the same `cmp; sbb; and` as the first) 209 (1228 B);
// that with case 0 as `if (time != best.time) better = time < best.time; else better = pages < best.pages;` 279
// (1182 B); that with the default arm's test as `candidate->pages * best_age < best.pages * age` 209 (same code as the
// clamps alone); the switch with `default` written first and case 0 last 204 (1214 B, the cases still sit at the end).
// Lane 1 r124's 40 lead re-applied (40 at 1213 B, first +0x356); on it the deletion walk as a `__forceinline` step taking
// the best candidate by value with the pages 184 (1236 B: the candidate is copied to the frame). Body unchanged.
// M3 lane GB r55 (23 fast trials with 0x13d320 and the file's six other functions, all MATCH; control 201 at 1214/1213 B,
// fr 0x1054, +0x1cc, al 195, mk 86): on main (clean), if/else-if state dispatch + dual MAX(x,0) 236 (1180 B), bool
// better = true with case-0 clear/set if (single/dual MAX) 201/209. On the match-only case-0 helper + two-stage insert
// base (96/83 with first_block, 95/90 without): replacing at_head with a two-use pool local 105, early entry_offset 95,
// early head+pool 108 (mk 17), early clock 95, early head alone 96, two-use prev+pool 108 (mk 17), stage-2/stage-1 `< 0`
// 106/91, ternary `before` pointer 69/64 (1213 B, lifts result to EDI and NONE to EBX after cmp -1 without sete, leaving
// the null test on `before`); on the 83 lead, case-0 helper by values 213, chosen=&best 83, overlap helper taking
// &best.offset 83, s_data_datum_iterator inline step 83, start=best.offset across walk and entry->offset 83, and second
// overlap test as `(offset+pages)-best.offset > 0` 47 (1216 B, +0x3aa, mk 15: aligns tail by +3 B, still re-reads
// best.offset). Body unchanged.
// M3 lane 3 r345 (fast with 0x13d320, 0x13d830, 0x13d8b0 and 0x13d950, MATCH each run; control 201): lane 1 r124's 40
// lead rebuilt 40 (1213 B, first difference +0x356, aligned 18). On it, each 40 and the same code (the second overlap
// test still re-reads best.offset): 6, 12 or 20 dead initialised longs at the top; best.offset and pages copied to
// locals each read through a `long &`, inside the walk and ahead of it; the tests through a pointer to the best
// candidate taken ahead of the walk; `long start = best.offset; long end = start; end += pages;` inside the walk; two
// locals with best.offset's initialiser, the first-declared read by the second test; the walk as `for (;;)` with
// `long start = best.offset;` read ahead of the iterator step or after its null test. The overlap test with a
// non-short-circuit `&` 150 (1224 B): best.offset is then loaded once into EDI and read by both compares as retail, but
// the tests are materialised with `setl`, so the single load appears only when both reads share a block. Diagnostics
// (reverted): case 1 given a copy of the best candidate 239 (1244 B); that with case 0 written out, so the best
// candidate's address is never taken, 295 (1284 B; on main 245): the walk then loads best.offset first into EDI and
// builds the handle in ECX as retail, but the second test still re-reads best.offset, so the candidate's escape sets
// the walk's load order and the missing reuse across the two tests is a separate cause. Body unchanged.
// M3 lane 13 r191 (fast with 0x13d320, 0x13d830, 0x13d8b0 and 0x13d950, MATCH each run; control 201): lane 1 r124's 40
// lead rebuilt 40 (1213 B, first difference +0x356). Retail loads best.offset once into EDI, adds the page count into a
// copy of it (`mov ebx, pages; add ebx, edi`) and gives the second test a register copy (`mov edx, edi`), the shape a
// load merged across the two tests leaves; ours loads it into the sum and reads it again from the frame. On the lead,
// each 40 and the same code: a `start` local for the first test with the second reading best.offset; the reverse;
// `pages + best.offset` in the first test, and that through `start`; a by-value overlap helper (block, offset, pages).
// The second test written first 108. Body unchanged.
// M3 lane 16 r230 (H2M_FAST with 0x13d320, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH each run; control 201). Lane 1
// r124's 40 lead rebuilt (40 at 1213 B, first difference +0x356). Allocator reading on the lead: best.offset and the
// page count both stay without a register over the walk and are reloaded at each use: ours reloads the page count into
// EDI and best.offset into the sum's register, then reads best.offset from the frame again for the second test, where
// retail keeps one reload of best.offset in EDI across both tests (`mov edx, edi`) and adds it into the page count's
// reload. On the lead: the tests as `offset < pages + best.offset && best.offset < offset + block pages` 40 (same code);
// the first as `offset - best.offset < pages` with the second `best.offset < offset + block pages` 39, and re-measured
// with the second unchanged 39 (best.offset loaded once into EDI as retail, the second test still reads the frame); the
// second as `block pages > best.offset - offset` 104 and as `best.offset - offset < block pages` 104. Body unchanged.
// M3 lane 6 r286 (h2m fast with 0x13d320, 0x13d830, 0x13d8b0, 0x13d950, 0x13d170, 0x13d230 and 0x13d2b0, MATCH each
// run; control 201; body unchanged). Lane 1 r124's 40 lead rebuilt (40 at 1213 B, first difference +0x356); on it the
// walk as a forceinline taking the offset and the page count by value 40 (same code). Diagnostics, reverted at once
// (lane 3 r345's non-escaping base rebuilt on the lead): case 1 given a copy of the best candidate 239 (1244 B, the
// walk unchanged: the inline case-0 helper still takes the candidate's address); that with case 0 written out 295
// (1284 B): best.offset and the page count are then both register candidates and the walk is retail's (best.offset
// loaded first into EDI, the page count into EBX, the handle built in ECX and copied to EBX at the call) except that
// ours adds the page count into best.offset's register (`add edi, ebx`) and re-reads the frame for the second test,
// where retail adds best.offset into the page count's register (`add ebx, edi`) and still has it in EDI (`mov edx,
// edi`). On that base, each 295 and the same code: the sum written `pages + best.offset`; `long start = best.offset;`
// read by both tests; `long end = pages; end += best.offset;`; the best candidate declared ahead of the page count;
// the walk as the by-value forceinline. The second test written `best.offset < offset + block pages` there gives
// `cmp [frame], eax; jge`, so retail's second test has the block end on the left. Open: retail passes the best
// candidate's address to 0x13d320 in case 1, yet its walk treats best.offset as a candidate; and which register takes
// the sum is set by neither operand order, a named start or end, nor declaration order.
// Lane 7 round 270 (control 201; body unchanged): the walk is solved. With the page count taken from a small inline
// (`static inline long f(physical, size) { long pages = size >> physical->page_shift; if (size & ((1 <<
// physical->page_shift) - 1)) pages++; return pages; }`, called as `long pages = f(physical, size);`) the walk is
// retail's exactly on main's body (best.offset loaded once into EDI, `add ebx, edi`, `mov edx, edi` for the second
// test): the inline's local is numbered after the function's own, so the sum takes the page count as its loaded
// operand and best.offset as the memory operand, which is then loaded into the first dead register. Alone on main's
// body it is 202 (1215 B), not kept. Walk spellings on main's body without it, each 201 and the same code: a named
// start for the first test, for the second test, a named end, the end built in two statements; best.offset in a
// scalar beside the record 249 (1229 B). On lane 1 r124's lead: with the inline 94 (flagged insertion); both insertion
// stages testing `best.previous == NONE` directly 93; that with the inline 37 (1213 B, first difference +0xcc): the
// walk, the switch and the insertion are then retail's shape. Left on the 37 form: the scan's maximum and bit, and
// the allocation result and NONE, are exchanged between EBX and EDI (ours `or edi, -1; cmp eax, edi`, result in EBX;
// retail `cmp eax, -1`, result reloaded into EDI, `or ebx, -1` after the index mask), and the loop-top reloads of the
// ring's tail and head come in the other order. A forced-ranking search on it: the allocation result's piece (from
// the reload to the return) given EDI leaves 6 and brings back the loop-top order; the scan's maximum given EDI
// leaves 31. Cause read from the allocator's costs: the result's piece avoids EDI because the page count's
// function-wide piece (the top, the walk's sum, the new entry, the limit clamp) has EDI as its last free register
// and a positive cost; in the flagged form the walk's use is not in that piece, the cost is not positive and the
// result takes EDI (but the walk is then not retail's and the flag costs `sete; test`). Forms on the 37 base, none
// kept: the iterator and the block pointer as two locals 52 (frame 4 bytes short, same registers; so retail's frame
// has them in one record), that with the block pointer reused for the new entry 52; the body from the candidates to
// the insertion as a forced inline taking the page count 367, taking the size and computing the page count itself
// 380 (1224 B); the limit clamp as `if (limit > pages) limit = pages;` 344. Open: a form that keeps the walk's use
// of the page count out of its function-wide piece, or makes that piece cost nothing, while both stages test
// best.previous directly. The 37 form needs two one-caller inlines and a repeated test, so it is kept only with a
// match.
// M3 lane GD r6 (14 untried fast trials with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0, 0x13d830, 0x13d8b0 and 0x13d950,
// all MATCH each run; control 201 on HEAD, 37 on the match-only lead; body unchanged): on the match-only lead without
// size_to_pages, declaring `s_block_candidate best` before `pages` 93 (+0x338, same code as without size_to_pages: so
// size_to_pages's walk fix requires an inline-expanded temp numbered after all caller locals, not just after best), C89
// uninitialized top decls (`best`, `result`, `pages`, `limit_index`) 93, `best` + `blocks` before `pages` 93; on HEAD
// alone, `best` before `pages` 201 (same code). On the 37 base: `best` before `pages` 37, `best` + `result` at top 37,
// 3-use `needed = pages` inside `if (pages < ...)` 37, 2-use `req_pages = pages` inside `if (have_best)` 37, 2-use
// `limit` pointer 37, reusing `size` parameter for `pages` 37, diagnostic `size_to_pages_out(..., &pages)` 37 (C2
// scalar-promotes `&pages` away, all identical code to 37); early `return result` inside `if (result != NONE)` 349;
// `result` declared inside `if (pages < ...)` 397 (1230 B); `long allocated = record_pool_allocate(...)` assigned to
// `result` at end 182 (1213 B, frame drops to 0x1050 as `allocated` stays in EAX without spilling to [esp+0x20], proving
// retail stores directly to `result` at [esp+0x20] and reloads it into EDI).
// M3 lane 6 r291 (fast screen with the seven file peers, all MATCH; control 201, the 37 form 37 at 1213 B, aligned 31;
// body unchanged). Allocator reading on the 37 form: the offset is coloured first (EBX); then the allocation result
// (B72..B81) and the scan's maximum each see EDI at a cost of 600 and EBX at 0, so both take EBX, and current, coloured
// after them, gets EDI. The 600 shows on every piece the page count is live across (the size at entry and the limit
// clamp too), read as the page count's piece, still uncoloured, with EDI its last free register and a cost of 6. With
// the result and the scan's maximum both in EDI the code is retail's but for the loop-top reload order (2). Forms on
// the 37 base, none lower: current declared after previous and oldest_time 184, previous before current 184, the block
// arm's prefetch through block->next 37 (aligned 42), result declared after the limit clamp 178, the top test as
// `limits[limit_index] > pages` 39, the scan test as `pages <= candidate->pages` 39, the walk sum as `pages +
// best.offset` 37 (same code), the clamp test as `pages < limits[limit_index]` 39, the new entry's pages stored before
// its offset 39. Open: a form that brings the page count's cost in that piece to zero before the result is coloured.
// M3 lane GB r71 (41 untried fast trials across 3 batches with 0x13d320 and the 6 file peers, all MATCH; control 201 on
// HEAD, 37 at 1213 B on the match-only lead; body unchanged): on the 37 base, inline `min_long` (`<`/`>`) 38/37,
// `pin_long` + `min_long` 37, nested `if (result == NONE) { if (type == limit_index) ... }` 37, `type == limit_index &&
// result == NONE` 370 (1235 B), `size_to_pages` shift/mask/dword/`+=1`/uninit decl 37 each, `now` local in default 37,
// `busy` via `if` 378 (1184 B), inline `ring_next` 37, `pool` local in oldest eviction 37, `record_pool_iterator_step`
// 213 (1165 B), stage-1 `before` ptr 37, `bool better = true` / `if (!have_best)` take 37/37, `if/else if` `limit_index`
// 37, `limit_index` before `result` 178, `tail` or `offset` before `head` 54/54 (restores loop-top `head`/`tail` order
// but moves `push edi` to entry), `for (long offset = 0; ...)` / outer `segment_*` / plain `inline` case-0 / inline
// `block_overlaps_range` 37 each, `current != NONE` first 378. Separating `pages`'s read from its def inside
// `size_to_pages` (`return pages + 1` 306, `if/else` 383 `al=40 ms=15`, `base` + `if/else` or ternary 369, `pages = (size
// >> shift) + 1` 383 `ms=14`; `base` init + `if` stays 383 with `result=EBX`) drops `pages`'s cost below zero and snaps
// all 326 tail instructions (loop-top order, bit-scan `EDI/EBX`, walk `add ebx, edi` + `mov edx, edi`, and insertion
// `result=EDI` / `NONE=EBX`) to retail verbatim, at the cost of losing `ESI` for `pages` at entry (`[esp+0x14]`).
// M3 lane 13 r199 (H2M_FAST with the seven file peers, all MATCH each run; control 201, aligned 87; body unchanged).
// The 37 form rebuilt 37 (1213 B). A colouring trace of it: the allocation result's piece sees EDI at 600 and takes
// EBX, and the same 600 shows on every candidate the page count's uncoloured piece overlaps (that piece is later
// "not coloured", its weighted cost not positive, but its plain cost of 6 still weighs on its last free register).
// On the 37 form: the new entry's page count stored as soon as the entry is formed 94 (1229 B); all three entry
// stores there 75 (1216 B); the allocation assigned inside its test 37 (same code). On this body: the scan's
// successor written `(i + 1) % 256` at both uses 201 (aligned 86); the insertion in two stages with the first-block
// test repeated 201 (aligned 89).
// M3 lane 14 r203 (H2M_FAST with the seven file peers, all MATCH each run; control 201; body unchanged). On the second
// age as `MAX(physical->time - best.time, 0)` (209 alone): case 0 as `if (...) better = true;` 209 (1228 B); the scan's
// successor written `(i + 1) % 256` at both uses 209; the switch written default, case 1, case 0 194 (1229 B: default and
// case 1 then sit in retail's place, case 0 is still threaded past the loop); that with `better` an `unsigned char` 194
// (same code). LEAD (match-only: a copied flag plus a case reorder): lane 8's block (`bool older = false; if (older test)
// older = true; better = older;`) in default, case 1, case 0 order on the same clamp 115 (1194 B, first difference
// +0x2f9), the same score, length and first difference as lane 16's comparator lead but with no new helper. Left on it:
// the walk's count/bit registers (ours EBX/EDI, retail EDI/EBX) and the insertion's data reload.
// M3 lane GA r77 (43 untried compiled fast trials across 3 batches with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0,
// 0x13d830, 0x13d8b0 and 0x13d950 all MATCH; control 201 on HEAD, true 37 base rebuilt at 37, 1213/1213 B, +0xcc,
// al 96, mk 8; body unchanged): on HEAD, existing `function_13d8b1` iterator 201 (same code). On the 37 base (and its
// `next`-local 71 twin): `size_to_pages` taking `(size, shift)` / `__forceinline` / `z_pages` / `mask` / `shift` /
// `rem` / `bool extra` / `else pages += 0` / `const long pages` / uninit `pages` assign / renamed `pages` or `result` /
// `function_13d8b1` / `physical_block_iterator_new` / walk `continue` / `end` or `start` local inside walk / outer
// De Morgan / nested eviction / direct `physical->blocks->data` insert / `!(candidate->pages < pages)` / commuted
// `block->offset + block->pages` / `next_block` local / `entry->previous = best.previous` all tie (37 or 71);
// `size_to_pages` two-return (`if (rem) { pages++; return pages; } return pages;` or `if (!rem) return pages; return
// ++pages;`) 365 (1213 B, loses ESI at entry, snaps tail), split shift `if/else` 383, `pages += rem ? 1 : 0` 384;
// `long end = best.offset + pages;` ahead of walk 383 (1219 B); `blocks.block->offset - best.offset < pages` in walk
// 99 (1213 B, al 78, mk 7: keeps `pages` in ESI at entry AND drops its function-wide cost below zero, snapping both
// the bit-scan EDI/EBX and the entire insertion result=EDI/NONE=EBX/epilogue to retail verbatim, leaving only L63-64
// and the walk's sub); `candidate_older` replaced by in-body `bool older` 210; `current` declared first / before head /
// before offset / after tail 39 / 38 / 37 / 37; `prefetch` ahead of step 340 (1196 B); `offset` ahead of `previous` 50;
// stage-1/2 `!= NONE` first 72 / 76.
// M3 lane 13 r203 (H2M_FAST with 0x13d320 and the six file peers, all MATCH each run; control 201; the 37 form rebuilt 37 at
// 1213 B, registers masked 9: result/NONE and the scan's maximum/bit in each other's EBX/EDI, the loop-top head/tail order).
// To end the page count's function-wide piece early, on the 37 form: the new entry's page count recomputed through the
// size-to-pages inline 84 (1236 B, not merged), the deletion walk's end recomputed so 198 (1244 B), both 248 (1267 B); the
// loop-top test as `head != next_tail` 38, on this body 202. Body unchanged.
// M3 lane 7 r278 (fast screen with 0x13d320 and the six file peers, all MATCH each run; control 201; the 37 form rebuilt 37
// at 1213 B). A colouring trace of it: the allocation result's piece sees EDI at 600 from the page count's uncoloured
// piece live across the insertion, so it takes EBX. On the 37 form: the case 0 helper returning its test directly
// (`return a->time < b->time || ...;`) 207 (1243 B, case 0 threaded past the loop again); the top test as `limit_index
// <= 0 || pages < ...` 171; the page count filled through an out-parameter of the size-to-pages inline (`long pages;`
// then the call with `&pages`) 93 (first difference +0x338: the loop-top head/tail reload order becomes retail's, but
// the walk then sums into the best offset's register and reloads the best offset for its second test, and the EDI
// penalty stays: scan and insertion EBX/EDI unchanged), with the walk sum spelled `pages + best.offset` 93 (same
// code), also with `blocks.block->pages + blocks.block->offset` 93, with the best offset named once for both walk
// tests ahead of the walk 93 or inside it 93; the walk's first test as `blocks.block->offset - best.offset < pages`
// re-measured 99, with the out-parameter page count LEAD 97 (1213 B, first difference +0x356, held as a patch): the
// loop-top order, the scan's maximum/bit (EDI/EBX) and the insertion's result EDI / NONE EBX are all retail's, and
// only the walk's first test differs (retail loads the page count into EBX and adds the best offset; this form
// subtracts). Open: the out-parameter form with the walk's sum kept in the page count's load (retail's `mov ebx,
// pages; add ebx, edi`). Body unchanged.
// M3 lane GB r81 (36 untried fast trials across 2 batches with 0x13d320 and the 6 file peers, all MATCH; control 201 on
// HEAD, 37 base rebuilt 37 at 1213/1213 B, +0xcc, al=32, mk=16; body unchanged): `default, case 1, case 0` + block-scoped
// `bool older` reproduces the exact 37 form (1213 B, al=32, mk=16) without a `candidate_older` helper (`default, case 1,
// case 0` with helper also 37). On the 37 base: `long total = candidate->pages + segment_pages` (for `default`, both cases
// via total-taking helper, or after `+=`) 229/229/206; `size_to_pages` out-pointer with inner temp or C++ reference out-param
// (with or without `best` declared first) 37 each (`out_ptr` directly to `*out` + `best` first 93 at +0x338, same as without
// `best` first); `size_to_pages` with swapped params / `(size, shift)` / `(dword)size` / return copy 37 each, `~(-1 << shift)`
// 352; `physical_block_get` helper 37; `for (long current = ...)` 184; inline `tail = (tail + 1) % 256` 37; reversed first
// walk test `best.offset + pages > offset` 39; failure limit clamp via `MIN` macro 38, local `limit` `cmov` (`limit > pages`
// / `limits < limit`) 37/44, local `limit` ternary 37, reversed ternary 39, `limit_update` helper 37; `entry_fill` helper 39;
// early return on top guard 393; two-return `size_to_pages` (7 variants: plain/else/swap/shift/forceinline/inverted/no-helper)
// 306 each (`ret 8` in fast, snaps bit-scan EDI/EBX and insertion `result=EDI`/`NONE=EBX`, loses entry ESI and walk `add ebx,
// edi`). Body unchanged.
// M3 lane GD r21 (32 compiled untried fast trials across 4 batches with 0x13d320 and the 6 file peers, all MATCH each run;
// control 201 on HEAD, true 37 base rebuilt 37 at 1213/1213 B, +0xcc, al=31, mk=9; body unchanged): on HEAD, `if
// (candidate->pages < pages) continue;` 201 (same code). On the 37 base: keeping `long next = (i + 1) % 256; ... i = next;`
// restores retail's loop-top head/tail reload order (37 at +0x2f9, 1213 B, al=31, mk=11; same with `candidate_older` inline
// helper 37 at +0x2f9); wrapping the `if (pages < ...)` body in `__forceinline allocate_pages` with its own inner `long
// result = NONE;` (149 at 1213 B, al=92, mk=20; same with `long const &pages` and `long const &limit_index`) or shadowing
// `long inner_result = NONE;` inside `if (pages < ...)` directly on the 37 base (100 at 1214 B, 389/389 insns, al=82, mk=12)
// snaps the bit-scan loop (`scan_max=EDI, scan_bit=EBX`) to retail verbatim alongside retail's `add ebx, edi` walk (insertion
// `result`/`NONE` stays `EBX`/`EDI` and slot offsets shift); sharing `long &result` with `allocate_pages` (or wrapping the
// limit check too, by value or `const &`) gives 93 at +0x338 (1213 B, loop-top order retail's, walk/bit-scan reverted). Also
// on 37 base: `if (candidate->pages < pages) continue;` 37, `__forceinline` `delete_overlapping` 37, `find_best` 37,
// `insert_block` 37 (plain `inline` 281 at 1053 B), `commit_best` `__forceinline` 344 / plain `inline` 731 (839 B), clamp
// `limit < pages ? limit : pages` 38, mutated `limit_index` 44, unsigned remainder test 37, non-const `physical` + `++pages`
// 37, `pages = 0; pages = size_to_pages(...)` 37, struct-returning `size_to_pages` 37, `for (; offset < physical->page_count; )`
// 37, `size` by `const &` 37, `bumped = pages + 1` local 37; on out-param `size_to_pages_out`, + `delete_overlapping` helper
// or walk `count` local 93 each; diagnostic two-return `size_to_pages` with `&size` stack pin 250 (1213 B, al=57, mk=24).
// Body unchanged.
// M3 lane 8 r287 (fast screen with 0x13d320 and the six file peers, all MATCH each run; control 201; the 37 form rebuilt
// 37 at +0xcc, with the `next` local 37 at +0x2f9). A forced-ranking search on the `next` form: the outer walk's block
// index piece (rank 20) ranked above the insertion result (72) leaves 4, and on the plain 37 form 2 (only the loop-top
// head/tail load order): the walk index then takes EDI first, so the insertion result and the deletion walk's slot
// maximum get EDI and NONE and the bit EBX, as retail; the walk index at rank 35 fixes only the scan (31), the result
// alone moved to EDI leaves 10, the slot maximum ranked first leaves 7. No form below reaches that rank without changing
// the code. On the `next` form: the walk iterator declared with the search's locals 37, the new entry as `blocks +
// (result & 0xffff)` 37, `oldest_time` declared ahead of `oldest` 37, the limit clamp as one `if (... && limit > pages)`
// with a plain store 343, the candidates array declared after the scalars 37, the scan as `long i = head; while (i !=
// tail)` 37, `next` declared ahead of a `for (...; i = next)` header 37, the oldest test as its own `if` (no `else`) 37,
// `previous = current` after the offset update 50, `current = block->next` after it 37, the NONE test negated with the
// arms swapped 378, `block->offset == offset` 38, the prefetch through `block->next` ahead of the update 258, `head !=
// next_tail` 38, the segment time and pages stored after the busy test 273. On the plain 37 form (walk index rank in
// brackets): the new handle in a `next_block` local 37 (20), the block address through a blocks-base local 390, the busy
// test as `busy = false; if (proc) busy = proc(current);` 378 (34, 1184 B), `previous = current` at the top of the found
// arm 69 (14), `current` declared right before the walk 37 (20). Body unchanged.
// M3 lane GB r85 (40 untried compiled fast trials across 4 batches with 0x13d320 and the 6 file peers, all MATCH each run;
// control 201 on HEAD; on the match-only `size_to_pages` + `candidate_older` + two-stage insert base: single
// `entry->previous = NONE` 71 at +0xcc/+0x2f9, dual `entry->previous = NONE` without `first` local 67, with `long first =
// physical->first` 64 at +0xcc/+0x2f9, 1213/1213 B): `size_to_pages` copy-then-shift (`long pages = size; pages >>= shift`),
// unsigned `(1u << shift) - 1u`, `page_mask` helper, return copy `long r = pages`, local subclass method `size_to_pages`,
// `candidate_is_better` switch `__forceinline`, `candidate_weighted_better` default inline, `min_pages` helper, `long &limit`
// (clamp-only or shared with top guard), `allocated` tmp assigned before test, `__forceinline find_best` (with or without
// `next` local), `__forceinline delete_range` by value, `s_physical_block_iterator` ctor+`next()` method,
// `if ((candidate->pages += segment_pages) >= pages)`, `__forceinline evict_oldest`, `long slot = current & 0xffff`, nested
// walk `if`, `__forceinline block_busy`, `long end = pages; end += best.offset` in walk, and nested/un-elsed `oldest` checks
// all tie the base (71/67/64, bit-scan and insertion `EBX`/`EDI` still swapped); `can_allocate` top-guard inline 73 (+0x19b),
// `bool allowed` guard 66, `limit_index < 1` 233, `case 0` two-if `candidate_older` 211 (1240 B), `busy = false; if (proc &&
// proc(current)) busy = true;` 375 (+0x11), uninit `result` assigned in `else` branches 383 (1219 B), `__forceinline
// commit_candidate` wrapping `if (have_best)` 344 (+0x6b), `__forceinline scan_ring` 214 (1200 B), `entry->time` first 70,
// default `d1`/`d2` diff locals 82, `block_time` local 305 (1194 B), `first != NONE` / `next_index != NONE` arms first 69 / 68,
// single-use `long new_limit = pages; if (limit < / <= / > new_limit) new_limit = limit;` 71 (+0x9d, `cmovl`, `EBX`/`EDI`
// still swapped). Still blocked by `pages`'s function-wide `plain_cost = +6` (600 penalty on `EDI`). Body unchanged.
// M3 lane 5 r302 (H2M_FAST; control 201): the default arm's two ages clamped by `if (age < 0) age = 0;` statements,
// both declared first, 277 (the frame changes, first difference +0x1), each declared and clamped in turn 274 (1213 B);
// `better` declared with no initialiser 201 (same code); case 0 as `time != best.time ? time < best.time : pages <
// best.pages` and as an if/else on `time != best.time` 284 each (1182 B). Body unchanged.
// M3 lane GA r91 (37 untried compiled fast trials across 3 batches with 0x13d320 and the 6 file peers all MATCH; control
// 201 on HEAD, clean-switch + `next`-local 37 base rebuilt 37 at 1213/1213 B, +0x2f9, al=96, mk=10; body unchanged): on
// the 37 (+0x2f9) base, `if (!have_best) { best = *candidate; have_best = true; } else { ... if (better) ... }` 263
// (1245 B, al=116, mk=18; without duplicate `have_best = true` 262 at 1244 B) uses `candidate->pages` in `EDI` inside
// `!have_best` (`mov eax, edi`), lifting `candidate->pages`'s depth-2 priority above `result`'s 72 so `EDI` is claimed
// before `result`/`scan_max` and all five regions snap simultaneously (entry `ESI`, loop-top `head`/`tail`, bit-scan
// `EDI`/`EBX`, deletion walk `add ebx, edi` + `mov edx, edi`, and full insertion `result=EDI`/`NONE=EBX` + epilogue;
// single-copy `goto take` / uninit `better` + `else better = true` / `if (!have_best || candidate_better_sw)` stay 37,
// direct-return switch helper 454, member copy 360, `if (have_best) ... continue` 261, hoisted `head` step 273, `bool
// take = !have_best` 208). Also on 37 (+0x2f9): ternary `before` ptr (`best.previous == NONE ? NULL : ...`, with or
// without stage-2 reload) 105 / 97 and `at_head` two-stage 96 (all 1213 B, snap both `scan=EDI` and `result=EDI` while
// moving walk's `pages` load to `add edx, edi`; keeping `if (best.previous == NONE)` 69, stage-2-only ternary `before`
// 75, stage-2 `long *prev_next` 86, ternary `next` 89, single `if (best.previous == NONE)` with stage-2 reload 58);
// `update_limit` inline, `goto failed`, direct-return/while-hwm bit-scan iterators, `allocated` temp, `__forceinline`
// `insert_and_init_block`, `cand_pages` guard local, eviction `old_block` ptr, and header `s_data_datum_iterator` all
// tie 37; duplicated `else if` limit clamp 415, `if/else` `pin_limit_index` 44, flipped `<` age branch 48, `offset !=
// block->offset` 281, `if (busy) head = tail;` without `continue` 369; diagnostics: clamp-only recompute 427, entry-only
// recompute 86 (snaps `result=EDI` while bit-scan stays `EBX`, showing `pages` still has positive cost across scan),
// `if (... && limit > pages)` 343.
// M3 lane 7 r284 (fast screen with 0x13d320 and the six file peers, all MATCH each run; control 201; the 37 form rebuilt
// 37 at 1213 B, first difference +0xcc). Colouring order on the 37 form: the allocation result's piece is coloured
// late (priority 72) with EDI scored 600 and EBX free, so it takes EBX; the page count's main piece is left
// uncoloured. Forms on main: `better` with no initialiser and `else better = true;` after the policy switch, tested
// alone 201 (same code); the head advanced ahead of the best copy 243 (1194 B); the ring scan as `long i = head;
// while (i != tail)` 201 (same code); the candidates array and the best record declared after the scalars 201 (same
// code); `tail` declared ahead of `offset` 201 (same code). Body unchanged.
// M3 lane GB r92 (28 compiled untried fast trials across 2 batches with 0x13d320 and the 6 file peers all MATCH; control
// 201 on HEAD; body unchanged): on the `next`-local two-stage base (71 at 1213/1213 B, +0x2f9), nested `busy` 375, nested
// `oldest` 71, split `oldest` `||` 92, nested/deep-nested `case 0` `if` 71/71, nested oldest eviction 71, combined nested
// liveness 71, nested walk `if` 71, combined nested liveness + walk 71, Stage-2 `!= NONE` first 74, walk `handle` local
// 71, `new_block` local assigned to `result` 193 (1197 B), `for (;;)` outer loop 71, `better = !have_best` 207, `cand_pages`
// local in `if` 232 (1194 B). On the no-`next` dual `entry->previous = NONE` base (67 at 1213/1213 B, +0xcc): single-`if`
// direct `physical->blocks->data` insertion (as `0x13d830`) 79 (1224 B, +0x338: restores loop-top order and reloads
// `physical->first` and `physical->blocks->data` without a second `if`, still keeping bit-scan and insertion `EBX`/`EDI`
// swapped; without `after` local 70 at 1216 B; on clean HEAD 220 at 1238 B), `entry->previous = NONE` after `if
// (physical->first == NONE)` 73, reusing `blocks.block` for `entry` 68, commuted outer `block->offset + block->pages` 67,
// default `<` 69, `bool better = false; if (!have_best) better = true; else { switch ... }` 67, `case 0` `else if` 67,
// `candidates[i]` direct indexing without `candidate` ptr 350, `s_physical_object * const physical` 67, outer loop without
// `block` ptr 356 (1226 B), `candidate->pages = candidate->pages + segment_pages` 67. Still blocked by `pages`'s
// function-wide `plain_cost = +6` (600 penalty on `EDI`).
// M3 lane GB r95 (29 compiled untried fast trials across 2 batches with 0x13d320 and the 6 file peers all MATCH each
// run; control 201 on HEAD; body unchanged): on clean HEAD, `default, case 1, case 0` + dual `MAX(x, 0)` + `best >
// candidate` in `case 0` (with or without `first_block` inside `else`) 194/194 (1229 B, under keep bar). On the
// `next`-local single-`NONE` `71` base (`1213 B`, `+0x2f9`, no `candidate_older` helper): `s_block_candidate &candidate`,
// `case 1` `&candidates[i]` + `best = candidates[i]`, `default`-only `best_pages`/`cand_pages` locals, uninit `result`
// (alone or with `limit_index`) before `pages`, and local bit-scan `high_water` local all tie 71; `case 0` `best >
// candidate` 73, `bool older = candidate->time < best.time; if (...)` 82, `offset` before `previous`/`current` 84,
// `_mm_prefetch` before `offset` 258, local bit-scan `bitmap` + `1u <<` 371 (`+0x11`, flips prologue pushes), `total`
// for `>= pages` / + `case 0` 232/232 (1194 B). On the true dual-`NONE` `37` base (`1213/1213 B`, `+0x2f9` with `next`,
// `+0xcc` without): `s_block_candidate &candidate`, Stage-1 direct pool reads, oldest `old` ptr, Stage-2 `next_idx`
// local, `for (...; i = (i + 1) % 256)` with prefetch-only `next` (`+0xcc`), deletion-walk `b = blocks.block`, and
// uninit `result` before `pages` all tie 37; `limit_index == type` 38, head `first` local 64, Stage-2 reusing `blocks`
// 68, `head` updated before take 264. Still blocked by `pages`'s `plain_cost = +6` (600 penalty on `EDI`).
// M3 lane 1 r224 (H2M_FAST with 0x13d320 and 0x13d830, MATCH each run; control 201 at 1214 B, first difference +0x1cc).
// Lane 1 r124's 40 lead rebuilt 40 (1213 B, +0x356), and with its `at_head` bool taken ahead of the allocation 39 (1214
// B, +0xcc), as before. New on them: the entry's page count stored after the offset (`entry->pages` first) 44 on the 40
// lead and 43 on the 39 form; the walk's sum through a `long count = pages;` copy taken ahead of the walk 40 (same code)
// and 39 on the 39 form; the overlap end `best.offset + pages` named once ahead of the walk 381 (1218 B, first
// difference +0x11). Left on 40: the walk's best.offset is re-read for the second overlap test where retail keeps it
// in EDI with a `mov edx, edi` copy and sums into the page-count register, and builds the datum in ECX (copied to EBX
// at the call). Body unchanged.
// M3 lane GC r36 (35 untried compiled fast trials across 4 batches with 0x13d320 and the 6 file peers all MATCH;
// control 201 on HEAD at 1214/1213 B, +0x1cc; body unchanged): on the match-only true dual-NONE `37` base (`1213/1213 B`,
// `+0x2f9`, `size_to_pages` + `next` local + `default, case 1, case 0` + `bool older`), wrapping the inner ring loop in
// `if (head != tail)` (with either `for` or `do...while`, with or without a `long handle = result;` insertion local) drops
// to 33 (`1213/1213 B`, `+0x1ef`) and snaps the entire bit-scan loop (`scan_max=EDI, scan_bit=EBX`) alongside retail's
// `ESI` entry, loop-top order, and `add ebx, edi` walk (lines 1-332 exact save the 2-insn inner loop pre/back-edge swaps,
// confirming `scan_max` sits right at the priority threshold while `result` at 72 still loses `EDI` to `pages`'s 600
// penalty); `dowhile` outer / both 394/395 (`1182/1184 B`, `esi=0, sc=1`); initialized `long handle = result;` in insertion,
// `long &cand_pages`, `next_head` local, and `for (;;)` deletion walk all tie 37; `entry->previous = NONE` after `last`/
// `first_block` stores 41. On the single-NONE `71` base (`1213 B`, `+0x2f9`): `dowhile` inner 67 (`sc=1`, + `handle` at
// alloc 67, `for` + `handle` at alloc 71), `entry->previous = NONE` in both Stage-1 arms 67, both stages `!= NONE` first
// 70, C89 inner `i` 71, Stage-2 `blocks`/`before` swap 75, `entry->pages`/`entry` fields split into Stage 2 110/140,
// `head == next` 223 (`1179 B`), `limit_slot` ptr 349. On dual-stage-NONE `76` (`1216 B`): `limit` local, `memcpy(&best)`,
// `size_to_pages` `bool extra`/`goto done`, `__forceinline insert_entry` by value, `entry` ref, and both stages `!= NONE`
// first all 76 (`1213-1216 B`); gap arm `<` first 267; `__forceinline` evict+alloc+insert (with or without `pages` by
// value) 349; early `return result` (with/without `result == NONE`) 352; ternary `block` ptr 359 (`sc=1, esi=0`); `else
// if` limit clamp 420.
// M3 lane GA r102 (23 compiled untried fast trials across 2 batches with 0x13d320 and the 6 file peers all MATCH each
// run; control 201 on HEAD at 1214/1213 B, +0x1cc; body unchanged): on clean HEAD, `default, case 1, case 0` + dual
// `MAX(x, 0)` + two-stage insert (with or without `case 0` `if (...) better = true`) 212 (`1242 B`). On the match-only
// true dual-`NONE` `37` base (`1213/1213 B`, `+0x2f9`, `al=50, mk=12`): `pages + best.offset`, outer `pool_blocks` ptr,
// `block_overlaps` helper, `pages = pages + 1`, `if (!have_best) better = true; else switch` (init or uninit `better`),
// subclass member `size_to_pages`, `page_size = 1 << shift`, and `best_offset` walk local all tie 37; `pages <=
// candidate->pages`, `limits[limit_index] > pages`, and `pages < limits[limit_index] ? pages : ...` all 39; `best >
// candidate` in `case 0` 41; `new_block` assigned late to `result` 184 (`1213 B`); shared `pool = physical->blocks` in
// `if (have_best)` 189 (`1223 B`, `al=47`: `pool` takes `EDI` across the walk, removing `pages`'s penalty and snapping
// `result=EDI` for all 56 tail instructions while adding 10 B of `pool` spill); `case 0` direct `better = true` 207
// (`1243 B`); `if (... && pages < limit)` 343; early `return result` inside `if (result != NONE)` 348 (same 348 with
// `if (head != tail)`, `scEDI=1`); `(dword)size % (1u << shift)` 400 (`1228 B`); `if (head != tail)` `do...while` 33
// (`1213 B`, `+0x1ef`, `scEDI=1`). Body unchanged.
// M3 lane 3 r368 (H2M_FAST with 0x13d320 and the six file peers, all MATCH; control 201 at 1214/1213 B, +0x1cc).
// Retail's default arm clamps both ages with cmp/sbb/and (the time in EDX, both differences in EAX), multiplies the
// candidate's pages by the best's age and the best's pages by the age, and keeps case 1 and case 0 in place after it.
// Forms: the take test seeded `better = true` with the switch under `have_best` 201 (same code); both ages clamped with
// the best's age first 217 (1228 B); the switch on `(dword)physical->state` 201 (same code); case 1's call compared
// `!= false` 210 (1223 B); both ages clamped from one clock local 209 (1228 B); `default, case 1, case 0` with both ages
// clamped 194 (1229 B, a repeat of the earlier reading, under the bar) and that with the seeded take test 194. Body unchanged.
// M3 lane 7 r287 (fast screen with 0x13d320, 0x13d830 and the five other file peers, all MATCH; control 201). Forms:
// the take test written `better || !have_best` 201 (same code); the flag as a `long` 210 (1223 B); case 0 storing
// false again and then true under one `if` 201 (same code: its branches still thread past the take test); case 0 as
// nested time tests (`<`, then `==` assigning the page test) 235 (1178 B); the flag left uninitialised and cleared
// in an `else` of the `have_best` test 201 (same code). Body unchanged.
// M3 lane GB r108 (HELD, plain confirmed 184 from 201 at 1213/1213 B, +0x1cc, al 131->86, mk 87->43, 7 file peers
// MATCH; 44 fast trials across 7 batches): kept clean switch (`default, case 1, case 0` + dual unsigned
// `MAX(physical->time - ..., 0)` + `case 0` `if (time < best.time) better = true; else if (time == best.time) better
// = pages < best.pages;`, 197 at 1194 B, al 91, mk 59 alone) paired with sibling-style direct `physical->blocks->data`
// insertion (`next_block` local + `before` re-fetched after `if/else`, 214 at 1228 B, al 116, mk 75 alone; combined
// 184 at 1213 B, al 86, mk 43, matching retail's in-place cases and 0x13d7e1..0x13d7f0 reload). Untried variants on
// that clean switch: `entry->next = next_block` without `before` 187 (1213 B, al 97, mk 58), `entry->previous = NONE`
// after head test 186/200 (1200/1197 B, al 71/82) or in both head arms 186/188 (1213 B, al 83/82), keeping `before`
// ahead 196 (1200 B), keeping `blocks` local before `before` 189 (1213 B), no `after` local 186 (1213 B), two-stage
// insert 189 (1213 B, al 80, mk 28), `case 0` `better = time < best.time; if (equal) ...` + direct insert 185 (1213 B,
// al 90, mk 45), `case 0` `!=` ternary 258 (1182 B), `case 0` `else if` on `case 0, 1, default` 209 (1193 B), `best`
// before `pages` / `best_age` first / `now` local / unsigned `(dword)` `MAX` / `s_physical_block_view` cast on `default`
// 197..217, signed `(long)` `MAX` 399 (frame 0x1058); on match-only `bool older` (`115`/`106` at 1213 B, al 45, mk 15):
// `older` + `blocks`-dropped direct insert 110 (1213 B), `older` + two-stage insert 106 (1213 B). Remaining: case 0's
// `setl al` vs retail `jge/mov al, 1`, walk's `add ebx, edi` + `mov edx, edi`, and `after` arm out-of-line past `ret`.
// HELD by machine 3 (12-08): the 184 needs case 0 rewritten as an `if`/`else if` and the second MAX with its
// operands swapped (match-only forms); retail's case order with the direct reloads alone measures 217. Body unchanged.
// M3 lane GB r110 (32 untried fast trials across 3 batches with 0x13d320 and 6 file peers all MATCH; control 201 at
// 1214/1213 B, +0x1cc; body unchanged): on clean HEAD, case 0 ternary (`cond ? true : false`), De Morgan negation, and
// uninitialised `better` if/else all 194 (1229 B, under keep bar), `limits[limit_index] <= pages` 203, walk reversed
// compare 201, inline two-stage insert alone 212 (1225 B). On the match-only `size_to_pages` + `candidate_older` base:
// two sequential `if (best.previous == NONE)` stages (inline or via two `__forceinline` link helpers) place the `after`
// arm past `ret 0xc` as retail, scoring 60 (`1213 B`, `al=30, mk=18`, `if`+`for`), 58 (`al=28, mk=16`, `if`+`do-while`
// with `(i+1)%256` at both uses; `scEDI=1`, exact deletion walk), and 64 (`+0xcc`, `al=34, mk=14`, plain `for`,
// `scEDI=0`); dropping `size_to_pages` and replacing `candidate_older` with block-scoped `bool older` (zero helpers)
// both score 94 (`1213 B`, `al=44, mk=25`, `scEDI=1`). On the `if`+`do-while` base: single `entry->previous = NONE`
// with `after` pointer in head arm 65 (`1213 B`, `cmp eax, -1` kept at alloc, loses `or ebx, -1`), reading
// `after->previous` in head arm 66 (`1218 B`, `al=25, mk=15`, emits retail's `lea ecx` + `cmp eax, -1` at +5 B),
// `(dword)result != 0xffffffffu` 344, pre-init `entry->previous`/`next = NONE` 71, early `return result` inside
// `if (result != NONE)` 388, `oldest != NONE` first 70; on the `66` direct-insert base (`+0x2f9`): walk end/start
// locals 66/62 (`+0x1ef`), nested walk `if`s 66, reversed walk compare 70, `old_block` ptr / `const pages` /
// a block getter helper 66, `result` before `pages` 399, `limit_index` before `result` 211. Remaining on the 58 base:
// hoisted `or edi, -1` ahead of `cmp eax, -1`, `result=EBX`/`NONE=EDI` swap, and `mov [ecx+edx*8+0x10]` vs `lea ecx`.
// M3 lane GA r115 (31 untried compiled fast trials + 1 repro across 3 batches with 0x13d320 and the 6 file peers all
// MATCH throughout; control 201 on HEAD at 1214/1213 B, +0x1cc; body unchanged): on clean HEAD, `limit_index` as
// `if/else if` 208 (`+0x49`), `for` deletion walk 273 (`1263 B`), `if (head != tail) do...while` inner loop 204
// (`+0xcc`, `scEDI=1`), direct `physical->blocks->data` insertion (with or without byte-ptr head `after`) 207 (`1220 B`),
// split `if (oldest == NONE) ... else if (time < oldest_time)` 226 (`+0x48`, `scEDI=1`, tail-merged with zero extra
// insns while shifting frame slots), and swapped default multiply `candidate->pages * best_age < best.pages * age`
// 201 (same code). On the match-only two-stage `size_to_pages` + `default, case 1, case 0` + `bool older` base (repro
// 61 at `1213 B`, `+0x1ef`): byte-ptr head `after` / all-insertion byte-ptr 61/61, swapped default multiply 63,
// `limit_index` `if/else if` 68, split `oldest` 88 (`+0x48`), member-wise `best` copy 360 (`1195 B`); zero-helper
// (`f09`) byte-ptr / split `oldest` 97/123. Keeping `s_physical_block *blocks` in Stage 1 with direct `blocks->data`
// in Stage 2 gives 71 (`for`) / 67 (`do...while`; + `head after` ptr 71, + split `oldest` 92 `scEDI=1`, + split
// `busy` `previous`/advance 340..342 `1232 B`), and putting `entry->previous = NONE` in both `physical->first == NONE`
// arms recovers retail's exact `lea ecx, [ecx+edx*8]` at `0x13d7b3` and out-of-line `0x13d816` past `ret 0xc` at 37
// (`for`, `+0x2f9`) / 33 (`do...while`, `+0x1ef`; same with `prev` local or direct head `after`; + split `oldest` 57
// `scEDI=1`, + split `previous` 72 / both 61), leaving only `result=EBX`/`NONE=EDI` swapped under `pages`'s penalty.
// M3 lane GB r113 (24 compiled untried fast trials + 1 repro across 2 batches with 0x13d320 and all 6 file peers MATCH
// throughout; control 201 on HEAD at 1214/1213 B, +0x1cc; body unchanged): on clean HEAD, `default` `now` + `best_score`/
// `cand_score`, outer `busy_proc` local, `case 0` `cand_time`/`best_time`, and `long &limit` ref all tie `201` (same
// code). On the match-only two-stage `size_to_pages` + `default, case 1, case 0` + `bool older` base (`67` at `1213 B`,
// `+0x2f9`, `63` `do...while` `scEDI=1`): `default` `best_score`/`cand_score`, `now`, `now`+scores (both `for` `67` and
// `do...while` `63`), `case 0` `cand_time`/`best_time`, `default` `best_pages`/`cand_pages`, outer `busy_proc`, `phys_time`/
// `blk_time`, `slot`+`busy_proc`, and combined lifts all fold before Pass 1 and tie `67`/`63`; `d1`/`d2`+scores `358`
// (`1182 B`), shared `cand_pages` across guard/`case 0`/`default` `228` (`1198 B`). On the two-stage head `after`
// variant (`51`, `1215 B`, `389/389` insns): `shift` local, commuted both walk tests, and shared `prev` local all tie
// `51`; `better = !have_best` `208`, split `result = NONE` in both top-guard arms `397` (`1231 B, scEDI=1, resEDI=0`).
// Body unchanged at 201.
// M3 lane GD r55 (23 valid compiled untried fast trials + 1 repro across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 on HEAD at
// 1214/1213 B, +0x1cc; body unchanged): on the match-only two-stage base (a file-local page-count helper +
// `if (head != tail) do...while` + `default, case 1, case 0` + inline `bool older` + dual `entry->previous = NONE`):
// without `first_block` (`61` at `1213/1213 B, +0x1ef`): nested `case 0` `if`/`else if` (1-level or 2-level),
// `MAX(..., 0u)`, `bool expired` local, inner `t`/`next_head` locals, nested eviction `if`, `long handle` assigned to
// `result` immediately, and `(1u << shift)` mask all tie `61`; signed `d1`/`d2` ternary `79`, nested `busy_proc` `373`
// (`1213 B, +0x11`), `long cp = candidate->pages + segment_pages` (guard-only / + case 0 / + default) `229`/`229`/`229`
// (`1198 B`), `result = handle` inside `if (handle != NONE)` `177` (`1213 B, +0x1`), inline `pages` without page-count
// helper + nested `case 0` `93` (`+0xcc`). Adding `first_block` in the head-nonempty arm (`31` at `1213/1213 B, +0x1ef`,
// new record held as a patch; exact 358/389 insns, leaving only lines 165-166 `je`/`mov` and the `result=EBX`/`NONE=EDI`
// swap + hoisted `or edi, -1`): dropping the Stage-1 `blocks` local (direct `physical->blocks->data` as `0x13d830`),
// eviction `blocks` local, and `while (1)` + `break` all tie `31`; `entry->previous = NONE` after `last`/`first_block`
// `35`, `<` limit `MIN` `32` (`+0xb4`), `long i = head` before `if (i != tail)` `37` (`+0xcc`), `if/else` page-count
// helper `383` (`+0x22`). On clean HEAD: `default, case 1, case 0` keeping `MAX(0, ...)` + two-stage insertion `216`
// (`1226 B`). Body unchanged at 201.
// M3 lane 3 r370 (fast screen with 0x13d320 and 0x13d830, both MATCH each run; control 201). The held 31 lead
// rebuilt (31 at +0x1ef); with main's plain `for` loop and its `next` local in place of the inverted loop 37 at
// +0x2f9 (the loop-top test then keeps retail's `mov eax, edx` order, but the latch compares `next` before the copy);
// with the step in the `for` header 37 at +0xcc. On the `next` form a forced-ranking search's best is the insertion
// result in EDI (37 -> 8: the deletion walk's bit/maximum pair and the latch copy are left). The result takes EBX
// because EDI is still unused when it is coloured; the outer walk's block index piece (rank 20: +108 referenced,
// -88 over the candidate push, the empty-segment arm and the busy test) would take EDI first if it ranked above the
// result (72). Forms, on the header-step form unless noted: the busy flag as a conditional expression 361 (1195 B,
// rank 34); `next_tail` written out at its two uses 37 (same code, rank 20); the busy call ahead of the segment stores
// 371 (1180 B, rank 24); the next block index read through `current` again 386 (1215 B; the result then takes EDI,
// lead only); on the `next` form the limit test's operands swapped 370 (1235 B), the entry formed through a `blocks`
// local 37 (same code). Body unchanged.
// M3 lane GA r122 (46 untried compiled fast trials across 4 batches with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0,
// 0x13d830, 0x13d8b0 and 0x13d950 all MATCH throughout; control 201 at 1214/1213 B, +0x1cc; body unchanged): on clean
// HEAD: removing `continue` inside `if (busy)` (gating the inner scan on `!busy`) and reading `blocks.iterator.datum_index`
// directly tie 201; moving `previous = current;` ahead of the expiry test (with `oldest = previous` or `oldest = current`)
// 220 (1214 B, +0x174). On the match-only two-stage base using a forced-inline page-count helper whose internal local shares
// the name `pages` (93/94 at 1213 B, `add edi, ebx` walk): moving `previous = current;` ahead of the expiry test (or before
// `busy_proc`, on `do-while` or plain `for`) lifts `current` above `result` and flips both `result` (`EDI`)/`NONE` (`EBX`)
// and `maximum_count` (`EDI`)/`bit` (`EBX`) to retail's exact 56-insn insertion tail (`114`/`115`/`128`, `1213 B`, `al=24,
// mk=21`), while single-stage head, `!busy` scan, outer `for`, file-local insertion/eviction/deletion-walk helpers, direct
// datum-index, `previous` local, outer iterator, expiry local, and nested `oldest` tie `93`/`94`, `offset != block->offset`
// first `296`, `next_block` local `309`/`377`, combined allocate+insert `344`, prefetch before `offset` `262`, and `offset`
// before `current` `107`. On the exact-walk (`add ebx, edi`) `static inline` page-count helper base (internal local distinct
// from `pages`, matching all 328 pre-insertion insns verbatim except the 2-insn `for` latch / `do-while` guard: `37` plain
// `for` / `58` with `long first`): split `pages` assign, `(size, shift)` args, plain `inline`, `const pages`, forward-declared
// helper, and a file-local busy-check helper tie `58`; two-return page-count helper `348` (`+0xa`, reverts walk to `add edi,
// ebx` while flipping `result=EDI`); on the `37` base (`1213 B`, `al=31, mk=11`), moving `previous = current;` before expiry
// stays `result=EBX` (`56` plain `for` / `58` `do-while`), `next_block` local ties `37`, `offset` before `previous` `50`,
// `if (busy_proc && ...)` `374`, `if (busy_proc) busy = ...` `379` (`1182 B`), and dropping `continue` `369` (`1180 B`).
// Body unchanged at 201.
// M3 lane 16 r253 (fast screen with 0x13d320 and the six file peers, all MATCH; control 201; body unchanged). The held
// 31 lead rebuilt on this file (31 at 1213 B, first +0x1ef, aligned 25): left are the loop-top reload order and the
// insertion tail, where retail compares the allocation result with an immediate -1 and only then sets up NONE in
// EBX (result reloaded into EDI), and ours sets NONE up in EDI ahead of that compare (result in EBX). On the lead:
// the new entry's NONE predecessor stored once ahead of the first-block test 59 (aligned 39), the same with the
// first block written through the record array at its use 59; only the latter 71 (1217 B); the limit clamp's
// tests swapped 370 (1235 B); the result's NONE initialiser moved to the admission test 172 (first +0x38). Body
// unchanged.
// M3 lane 6 r306 (H2M_FAST with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH
// each run; control 201 at 1214/1213 B, +0x1cc, aligned 73/87). Forms: the best candidate copied field by field 355
// (1213 B, first +0x1: the entry and frame move); the default arm's two time differences as `dword` locals with both
// clamps written at the products 373 (+0x11), the same with the cases ordered default, 1, 0 373; both ages clamped as
// `MAX(x, 0)`, cases ordered default, 1, 0 and the copy field by field 359 (1217 B); the copy read through the ring
// index (`candidates[i]`) 201 (same code). Body unchanged.
// M3 lane 7 r291 (fast screen with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH
// each run; control 201 at 1214/1213 B, +0x1cc). Retail clamps both ages (two `cmp 0, x; sbb; and` masks), so the second
// MAX is `MAX(x, 0)` there. Forms: the cases ordered default, 1, 0 (or 1, default, 0) 204; both ages as `MAX(x, 0)` in
// main's case order 209 (1228 B); that with the cases ordered default, 1, 0 (or 1, default, 0) 194 (1229 B: the default
// arm is then retail's instruction for instruction; left are cases 1 and 0 laid out after the loop, where retail
// lays them out in line ahead of the join, the loop-top reload order and the deletion walk's and insertion tail's
// register pairs; a case order chosen by score, under the keep bar, not kept); on that form case 0 through a `__forceinline`
// bool helper 194 (same code), case 0 as a ternary on the time compare 244 (1193 B); with main's case order case 0 as
// `if (...) better = true;` 209, as `better = false; if (...) better = true;` 209. Body unchanged.
// M3 lane 16 r256 (H2M_FAST with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH
// each run; control 201). Lane 7 r291's 194 form (cases default, 1, 0, both ages `MAX(x, 0)`) re-measured 194 (1229 B).
// The policy result copied into a separate take flag after the switch's join (`take = better;` inside `if (have_best)`,
// then `if (take)`) 201 (same code: the copy is propagated and case 0 is still threaded); on the 194 form 194 (same
// code); with the cases ordered default, 1, 0 and main's clamps 204; with both ages `MAX(x, 0)` in main's case order
// 209. On the 194 form: case 0 as the negated test (`!(newer || same time && not fewer pages)`) 194 (same code); case 0
// as an if / else on whether the times differ 244 (1193 B). Body unchanged.
// M3 lane 8 r301 (H2M_FAST with 0x13d320 and 0x13d830, both MATCH each run; control 201 at 1214/1213 B, +0x1cc). The
// 37 form rebuilt 37 at 1213 B (+0xcc). On it, `long tail; long head; tail = head = 0;` in place of the three
// initialised declarations 35 (first difference +0x338): the loop-top reloads and the zero stores take retail's
// head-first order, and what is left is the deletion walk's bit/maximum pair and the insertion tail's result/NONE
// pair. A forced compile of that form with the outer walk's block index ranked above the insertion result (73
// against 72) is a byte match, so the lead is one ranking away (the index ranks 20: +108 referenced, -88 over the
// candidate push, the empty-segment arm and the busy test). Held as a patch; declaration order only, not kept.
// Other forms on the 37 form: `head = tail = 0` with `head` declared first 41 (+0x7c), with `tail` declared first 41;
// `long tail = head;` 37, the same right after `head` 37; `tail` declared without an initialiser and zeroed after
// `offset` 37; `tail` declared ahead of `head` 39 (+0x7c), ahead of `oldest` 352 (1228 B), between `oldest` and
// `have_best` 233; `head` moved after `offset` 54 (+0x11), after `tail` 54; `head` and `offset` both after `tail` 54;
// `offset` after `tail` 37. On the 35 form: the block address through a record-array local 35 (same code);
// `previous = current;` ahead of the busy call, the call then taking `previous`, 67 (+0x154); the busy flag set
// under `if (busy_proc)` 378 (1184 B); the empty-segment arm as the else of `current != NONE` 378. Body unchanged.
// M3 lane 2 r217 (H2M_FAST with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH
// each run; control 201 at 1214/1213 B, +0x1cc). The 37 form rebuilt 37 (1213 B, +0xcc: a file-local inline for the
// page count with its own local name, the cases ordered default, 1, 0 with both ages `MAX(x, 0)` and case 0 through
// a block-scoped flag copied to the result, the ring step written at the prefetch and in the `for` header, and the
// insertion in two stages with the second stage and the successor read through the record array of the physical
// object); lane 8 r301's 35 form rebuilt 35 (+0x338: `long tail; long head; tail = head = 0;` ahead of `long offset
// = 0;`). Traced on the 35 form: its 31 differing lines are two exchanged pairs (the scan's maximum and bit, the
// insertion result and NONE) and both come from one penalty. When the scan's maximum (rank 20) and the insertion
// result (rank 72: +82 over the eight insertion blocks, -10) are coloured, EDI carries a penalty of 600 = 100 x the
// cost of the page count's function-wide piece (cost 6 in that pass, rank -211, EDI its last free register), so both
// take EBX. One pass later the same piece is recounted at cost -2 and no longer penalises anything. The piece's
// costed references in that pass: three in the entry block (copy, shift in and out), the increment, the limit
// test, the walk's sum at loop depth 1, the new entry's store and the two clamp references. The walk index's piece
// that would take EDI first ranks 20 (+108, -88 over 15 unreferenced blocks: the candidate push, the empty arm, the
// segment stores and the expiry tests), 53 short of the result. Forms on the 37 form: the first stage's successor
// and after block read through the `blocks` local as well 66 (1213 B); `tail = head = 0;` after `offset`'s
// initialiser with `head`, `offset`, `tail` declared in that order 52 (first +0x11), with `tail`, `head`, `offset`
// 52, with `offset`, `tail`, `head` 52; the chained zero after all the block's declarations 353. Body unchanged.
// M3 lane AO r14 (fast with the seven file peers, all MATCH each run; control 201). Retail's policy dispatch has no
// range test for the third policy, so the default arm was written as an explicit `case 2:` with `default: __assume(0);`
// 201 (same code); that with the second age clamped `MAX(x, 0)` as well 209 (1228 B); `case 2:` with no default 207
// (1217 B); the `case 2` form with `better` uninitialised 201 (same code), with the dual clamp 209; case 0 as an
// if / else-if / else chain 201 (same code), with `better` uninitialised 201; `better` initialised true and the take
// test `if (better)` 201 (same code). Cases 0 and 1 stay past the loop in every form. Body unchanged.
// M3 lane 8 r303 (fast with 0x13d320 and 0x13d830, both MATCH each run; control 201). All forms on the held 35 lead
// (a size-to-pages helper, a `__forceinline` age test for case 0, `MAX(x, 0)` for the best age, the two-stage
// insertion, the ring step written inline), which rebuilt at 35 (1213 B, first +0x338). Its two swaps are the deletion
// walk's high-water value with the bit and the insertion result with NONE (ours EBX/EDI, retail EDI/EBX): the result
// ranks 72 and avoids EDI because the function-wide pages piece (cost 6, uncoloured) leaves EDI as its last free
// register. A forced-ranking search matches the whole function when the outer walk's block index ranks above the
// result in that pass (20 -> 137); at 35 it gives 31. Forms: the clamp through a `limit` local 35 (same code); the
// pages helper's local renamed 35; `long pages;` then the call 35; the walk index declared first 40 (first +0x87),
// after `head` 40; `previous` ahead of it 185; pages computed inline 95; the result declared first 395. Ablations: case
// 0 back to the plain expression 227 (1242 B), the best age as `MAX(0, x)` 219 (1196 B), the ring step through a
// `next` local 39. Body unchanged (the lead's helpers are match-only).
// M3 lane 11 r230 (fast screens with 0x13d320 and 0x13d830, both MATCH each run; control 201). Forms: the best copy
// written in both arms of the have-best test (`if (!have_best)` copy, else the switch and `if (better)` copy) 224
// (1216 B, first +0x4e); case 0 with the candidate's time in a named local used twice 201 (same code); case 0 written
// best first (`best.time > candidate->time || ...`) 201 (same code); lane 7 r291's 194 form rebuilt 194 (1229 B), on
// it the case 0 time local 194 and an explicit `case 2:` label on the age arm 194 (same code each). Body unchanged.
// M3 lane 3 r377 (fast screen with 0x13d320 and 0x13d830, both MATCH each run; control 201). Lane 8 r301's 35 lead
// rebuilt 35 (+0x338); the allocator log still has the insertion result at 72 against the outer walk's block index at
// 20. Forms on the lead: the limit update tested `type == limit_index` first 370 (1235 B, first +0x6b); the expiry
// test as a plain `if` after the busy store (no `else`) 35 (same code); the new entry's offset, pages and time stored
// between the two link stages 89 (1227 B); the limit update nested under `if (result == NONE)` 35 (same code); the
// oldest time stored ahead of the oldest index 37 (+0x18c). Body unchanged.
// M3 lane 11 r234 (fast screens with 0x13d320 and 0x13d830, both MATCH each run; control 201 at 1214/1213 B, +0x1cc).
// Forms on main's body: the insertion as retail's reloads show it (the NONE predecessor stored in each head arm after
// the first block's address is formed, the successor read through the record array, the predecessor formed again
// after its if / else) 212 (1227 B: the insertion's shape is retail's, the result and NONE still EBX/EDI); the segment
// pages and time declared once at the search scope 201 (same code); case 0 as `better = time < best.time;` then `if
// (times equal) better = pages < best.pages;` 235 (1178 B); the policy result typed `byte` 201 (same code); the found
// arm's offset summed `block->offset + block->pages` 201 (same code). Body unchanged.
// M3 lane 6 r315 (fast with 0x13d320 and 0x13d830, MATCH each run; control 201 at 1214/1213 B, first +0x1cc,
// aligned 118, masked 86). The held 35 form rebuilt (its code without its note rewrite) 35 (first +0x338, aligned 29,
// masked 9). Colouring on it: the insertion result (72, the tail's eight references) picks EBX because EDI scores 600
// there, the cost of an uncoloured neighbour whose last free register is EDI (the pieces showing that score run from
// the size at entry to the limit clamp, the page count's span, as an earlier round read it); the walk's index (20: +108
// referenced, -88 over the candidate push, the empty-segment arm and the busy test) is coloured long after, so the
// ranking that matched needs +53 on the index, out of reach of a spelling. Ours also compares the allocation's result
// against the NONE register where retail uses an immediate, so retail's NONE piece starts after that test. Forms on
// the 35 form: the walk's block index declared after `oldest` 41 (first +0x81); `result` declared after the limit
// index 179 (first +0x38); `previous` declared first 336 (+0x6f); `have_best` ahead of `best` 37 (+0xcc); `result`
// declared inside the size test, NONE returned after it 397 (1230 B). Body unchanged.
// M3 lane 5 r321 (fast screen with 0x13d320 and 0x13d830, MATCH each run; control 201 at 1214/1213 B, +0x1cc). Lane 8
// r301's held 35 lead rebuilt from its code (the size-to-pages helper, the case-0 age test helper, the best age as
// `MAX(x, 0)`, the two-stage insertion, the ring step inline, `tail = head = 0`) 35 (+0x338). Allocator on it: the
// insertion result ranks 72 (+82 over B72..B81, -10) and avoids EDI, which carries 600 from the function-wide page
// count piece (EDI its last free register); the walk's block index ranks 20 (+108, -88 over 15 blocks). Forms on the
// lead: the delete scan's end (`best.offset + pages`) named ahead of the scan 384 (1219 B, first +0x11); the closing
// limit update as `if (limit > pages) limit = pages;` 344 (first +0x2f). On main: `long tail; long head; tail = head =
// 0;` ahead of the offset 203 (1214 B, first +0xcc); case 0 as `if (...) better = true;` 201 (same code); the best
// age as `MAX(x, 0)` re-measured 209 (1228 B). Body unchanged.
// M3 lane 11 r237 (H2M_FAST with 0x13d320 and 0x13d830, MATCH each run; control 201 at 1214/1213 B, +0x1cc). The held 35
// lead rebuilt (lane 5's code patch plus the size-to-pages helper by hand) 35 (+0x338, aligned 29); the allocator gives
// the insertion result (priority 72) EBX because EDI scores 600 there, as listed. Forms on the lead: `oldest_time`
// initialised to zero 364 (1228 B, first +0x6f); the busy test as `busy_proc != NULL &&` 35 (same code); `current`
// declared bare and assigned just ahead of the walk 185 (first +0x1d); the busy and oldest tests reading the block's
// time through the segment time just set from it 301 (1196 B); the oldest test with the time comparison first 39
// (first +0x17e). Body unchanged.
// M3 lane 13 r230 (H2M_FAST with 0x13d320 and 0x13d830, MATCH each run; control 201 at 1214/1213 B, +0x1cc). Lane 7
// r278's out-parameter page-count lead rebuilt 97 (1213 B, first +0x356: only the deletion walk differs, where retail
// sums `pages + best.offset` into the pages register, keeps the best offset in EDI and compares a copy of it in EDX,
// and holds the record base in EBX). On it the walk's first test as main's `offset < best.offset + pages` 93 (first
// +0x338: the sum goes into the best offset's register, the second test reads the best offset from memory and the
// insertion tail sets up NONE in EDI ahead of the allocation test again). On that 93 form: the second test as `best.offset
// < offset + pages` 93, as `pages + offset > best.offset` 93, the first test as `best.offset + pages > offset` 93, as
// `offset < pages + best.offset` 93, both tests negated under one `!( || )` 93 (all the same code).
// A forced-ranking search of 24 single decisions on the 93 form and 16 on the 97 form found nothing lower (best 96:
// the record base in EBX). Body unchanged.
// M3 lane GA r125 (34 untried compiled fast trials + 1 repro across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 at 1214/1213 B, +0x1cc;
// body unchanged): on clean HEAD, a file-local inline clamp-minimum helper and renaming the page-count local tie 201,
// calling record_pool_iterator_step directly 270 (1163 B), and single-if duplicated-head insertion 212 (1227 B). On the
// held 35 lead (repro 35 at 1213 B, +0x338, aligned 29, masked 9): two-return page-count helpers (`return p + 1`,
// increment before return, or `if/else` return) drop the page count's Pass-1 penalty and snap both the deletion bit-scan
// (maximum EDI, bit EBX) and the entire insertion tail (result EDI, NONE EBX) to retail, scoring 306 (1213 B, +0xa,
// shifting the size argument to EDX / `ret 8`); an in-place shifted size parameter scores 346 (`ret 8`, stays EBX/EDI).
// Tying 35 on the lead: inline or forced-inline `>` clamp-minimum helpers, a clamp-local copy, shift/mask/remainder locals
// or `(size, page_shift)` parameters or pointer/reference out-parameter through a local in the page-count helper, a nested
// limit-clamp `if`, and a file-local block-lookup helper. Other forms on the 35 lead: `<` clamp-minimum helper 36, a
// file-local entry-fill helper 37, a named admission bool 37, segment pages stored ahead of segment time 41, single-if
// duplicated-head insertion 56 (direct pool 56, hoisted NONE 74, segment pages first 62, early previous 75, embedded
// allocation 56, early return 349), inline page count with renamed local 95, record_pool_iterator_step 211 (1165 B).
// Body unchanged at 201.
// M3 lane GC r59 (27 untried compiled fast trials + 2 repros across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 at 1214/1213 B, +0x1cc;
// body unchanged): on the held 35 lead (repro 35 at 1213/1213 B, +0x338, `scEDI=0, resEDI=0`; `do...while` 33 at +0xcc,
// `scEDI=1, resEDI=0`): explicit `case 2:` with `default: __assume(0);` ties 35 (and 33 on `do...while`), while `case 2:`
// with no default regresses to 205 (208 on `do...while`); `cand_cost` ahead of `best_cost`, `default` `cand_pages` local,
// a file-local inline limit-clamp helper, outer-scope `segment_pages`/`segment_time`, `offset` updated ahead of `current`,
// limit update through a pointer local, `bool take = true` copied from `better`, a file-local iterator-init helper, and
// nested page compare inside the case-0 helper all tie 35. On the single-expression case-0 helper base (209 at 1243 B):
// `case 2:` with no default 176 (1213 B), `do...while` (+ `case 2:` / direct Stage 1) 208 (`scEDI=1`), `offset` before
// `current` 228, ternary/bool page-count add 412, and the other forms tie 209. Body unchanged at 201.
// M3 lane GB r124 (26 untried compiled fast trials + 2 repros across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 at 1214/1213 B, +0x1cc;
// body unchanged): on clean HEAD, a `pages` copy inside `if (have_best)` (shared by walk and `entry->pages`) and a
// `pages` copy inside the limit-clamp `if` both tie 201 (same code), `if (busy)` without `continue` 354 (1196 B), and
// `new_block` assigned to `result` at the end of `if (new_block != NONE)` 278 (1213 B, +0x1). On the held 35 lead
// (repro 35 at 1213/1213 B, +0x338, al=29, mk=9): `pages` copies at the limit clamp, inside `if (have_best)` (walk+entry,
// walk-only, entry-only, or both), at top of `if (pages < ...)`, a limit reference in the clamp, a `current` copy inside
// `else`, and a file-local forced-inline returning switch helper all fold and tie 35; splitting the failure limit update
// into `if (!have_best)` and `else if (type == limit_index)` regresses to 408 (1238 B). On the single-stage `tail = head
// = 0`-after-`offset` 76 base (`+0x11`): a file-local two-return page-count helper with one read of `&size` keeps `ret
// 0xc` and snaps both the bit-scan (`EDI`/`EBX`) and the insertion (`result=EDI`, `NONE=EBX`) to retail while shifting
// entry/walk (`254`, 1213 B, `+0xb`), passing `&size` or `const &` to that helper shifts to `ret 8` (`335`, including
// `do...while` and `pages++` return variants), `new_block` assigned at end `187`, `pool` local `143`, `best_offset` local
// `76`, `busy` without `continue` `369`, and `current != NONE` first `378`. Body unchanged at 201.
// M3 lane 6 r318 (reduced-image screen with 0x13d320/0x13d830/0x13d950, all MATCH each run; control 201 at 1214 B):
// case 0 through a block-scoped `bool older` initialised by the test and copied to the result 286 (1182 B), with both
// ages `MAX(x, 0)` 260 (1193 B); the default arm as `case 2:` with `default: __assume(0);` 201; `better` declared ahead
// of the pages test 201; the default comparison written `candidate->pages * best_age < best.pages * age` 201 (the 201s
// the same code). Body unchanged.
// M3 lane GB r128 (15 compiled untried fast trials + 1 repro with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc, fr=0x1054, al=121, mk=93; body unchanged): dropping `s_physical_block_iterator` for plain
// `s_record_pool_iterator` shrinks the frame to `0x1050` (`+0x1`; 212 on HEAD, 82 on the 68 lead), confirming the
// wrapper struct is retail's `0x1054` frame. On clean HEAD: sibling `function_13d8b1`, `pages + best.offset`, and a
// shared `limit` pointer across entry and closing clamp all tie 201 (same code); reordering cases to `default, 1, 0`
// without the case-0 helper gives 204 (`al=119, mk=84`). On the `blocks`-local two-stage lead (68 at `1213/1213 B,
// +0x338, al=64, mk=48`): `function_13d8b1`, `pages + best.offset`, both together, shared `limit` pointer, `long const
// &size` in the page-count helper, and pointer out-parameter page-count helper all fold to 68 (`scEDI=0, resEDI=0`);
// hoisting `entry->previous = NONE` above the head `if/else` gives 67 (`al=56, mk=31`, still `scEDI=0, resEDI=0`). Body
// unchanged at 201.
// M3 lane GC r66 (28 untried compiled fast trials + 1 repro + 1 pragma diagnostic across 2 batches with 0x13d320 and
// all 6 file peers 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 at
// 1214/1213 B, +0x1cc; body unchanged): on clean HEAD, `s_data_datum_iterator` and `#pragma inline_depth(1)` tie 201,
// swapped admission/scan compares give 204, and single-`if` duplicated-head insertion with fresh predecessor reload
// gives 212 (1227 B). On the held 35 lead (repro 35 at 1213/1213 B, +0x338, `al=95, mk=9, scEDI=0, resEDI=0`): folding
// `pages`'s loop-depth-1 walk reference into memory (`offset - best.offset < pages`) drops `pages`'s Pass-1 penalty
// while keeping `ret 0xc`, matching all 307 prefix instructions (including `maximum`/`bit` EDI/EBX) and all 72
// insertion-tail instructions (including `result`/`NONE` EDI/EBX) verbatim and differing only on the 17-insn overlap
// check (97 at 1213 B, +0x356, `mk=12, scEDI=1, resEDI=1`); splitting the shifted base into a single-return `if/else`
// (`base + 1` vs `base`) inside the page-count helper or inline also snaps both pairs (`scEDI=1, resEDI=1`) but shifts
// `size` to EDX / `ret 8` (369 / 306; stays 369 / `ret 8` even with callers 0x12de70 and 0x218850 linked); `base + 1`
// without `else` keeps `ret 0xc` at 383 (helper) / 347 (inline, `scEDI=0`), `(size + mask) >> shift` 406 (`ret 8`),
// bool-add page count 384 (`ret 0xc`), single-`if` duplicated-head insertion (pooled or direct) 56, swapped walk `&&`
// 66, swapped admission/scan compares 39, `pages < limit` / `>=` clamp 37 / 36; while `base` + `count++`, `(size,
// physical)` helper order, `const` physical pointer, `s_data_datum_iterator`, nested `!busy` oldest test,
// `block->offset + block->pages`, unsigned mask + `+= 1`, mask-before-shift, direct `data_next_absolute_index_inlined`
// loop, all-site block-lookup helper, and `memcpy` for `best` all tie 35. Body unchanged at 201.
// M3 lane GB r132 (50 untried compiled fast trials + 3 repros across 3 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD, a limit local clamped by `if (limit > pages)` and rewriting the outer and
// deletion loops as `for` loops both tie 201 (same code). On the held two-stage 35 lead (repro 35 at 1213/1213 B,
// +0x338, `al=95, mk=16, scEDI=0, resEDI=0`): remainder-based `+ 1` page count, a file-local forced-inline insertion
// helper, `for` outer/deletion loops + `if (candidate->pages < pages) continue`, a limit local clamped by `if`,
// deletion-walk `continue` guards, a file-local overlap helper (by value or `const &`), file-local iterator init/next
// helpers, and a file-local `if`-clamping minimum helper all fold to identical 35 (`scEDI=0, resEDI=0`); a file-local
// subtraction-form overlap helper (`offset - start < count`) reproduces `scEDI=1, resEDI=1` at 97 (`1213 B, +0x356`).
// On the single-if duplicated-head 56 base (1213 B, +0x338): `for` outer/deletion loops, `while` inner loop,
// `continue` guards, limit-local/pointer/helper `if` clamps, in-loop `end`, overlap/block locals, `const` or post-decl
// `pages`, and copy-shift / shift-local page count all tie 56; `for (init; cond; step)` deletion loop 491 (`1288 B,
// scEDI=1`), separate allocated-handle local assigned at end 182 (`1213 B, +0x1`), `best_previous` local 186 (`1218 B`),
// entry fields before link 101 (`1238 B`). On the single-expression case-0 base (212 at 1243 B): reversed `pages < limit`
// 214, entry fields pre-link 249, `page_count` local 356 (`scEDI=1`), hand-inverted outer loop 361 (`scEDI=1`), early
// return on alloc 378, and the other 12 clamp/walk/page-count forms tie 212. Body unchanged at 201.
// M3 lane GB r134 (27 compiled untried source trials + 1 repro across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH unless noted, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD (4), late-defined static non-inline page-count helper `202` (`1215 B`),
// late-defined static case-0 comparator `237` (`1178 B`), `const &` template minimum clamp `396` (`1228 B`), and
// `case 2`/`default: __assume(0)` + dual `MAX(x, 0)` + single-if duplicated-head insertion `225` (`1241 B`). On the
// held two-stage `35` lead (repro `35` at `1213/1213 B, +0x338, scEDI=0, resEDI=0, ret 0xc`; 23 compiled untried):
// late-defined static non-inline page-count, case-0 comparator, minimum-clamp, limit-update, limit-index-pin and
// overlap helpers (individually or the four small ones combined), `dword` page count, and a `current` copy with
// `current = block->next` kept after the busy test all tie `35`; single-if duplicated-head insertion with
// `case 2`/`default: __assume(0)` `56` (`1213 B, +0x338`); direct `*out` page-count helper without internal local
// (inline or late-defined static) `95` (`1213 B, +0xcc`, `add edi, ebx` walk); late-defined static insertion /
// deletion-walk helpers `279` / `298` (`1053` / `1084 B`, out of line); inline `const &` deletion-walk helper `484`
// (`1101 B`); `__forceinline` void clamp-min helper `344` (`1213 B, +0x2f`); `const &` template minimum clamp
// (inline or `__forceinline`) `400` (`1224 B`, out of line, `resEDI=1` but `ret 8`); early `return NONE` on admission
// `393` (`1230 B`); direct pool indexing on `current` before `busy_proc` `355` (`1196 B, scEDI=1, resEDI=0, ret 0xc`)
// or in both arms `382` (`1228 B`); advancing `current = block->next` ahead of `busy_proc` via a saved index local
// `370` (`1197 B, scEDI=1, resEDI=1, ret 0xc`, pulling `push edi` into entry); and the split `base + 1`/`else base`
// page count with 5 callers linked (`0x12de70`, `0x218850`, `0x1406b0`, `0x180d80`, `0x12d2f0`) still shifts to
// `ret 8` (`369` at `1213 B`, breaking `0x12d2f0` `81` and `0x180d80` `73`). Body unchanged at 201.
// M3 lane 1 r244 (fast screen with 0x13d320 and 0x13d830, MATCH each run; control 201 at 1214/1213 B, +0x1cc). Case 0
// as `if (older) better = true; else if (same time and fewer pages) better = true;` 201 (case 0 still threaded, only
// its last branch's sense turns); that with both ages `MAX(x, 0)` 209 (1228 B); that with the products written age
// first 209 (1228 B); the oldest eviction tested `oldest != NONE &&` first 201 (the test order turns, same count); the
// overlap test with the block's end compared first 203 (first +0xcc). Body unchanged.
// M3 lane GB r137 (84 untried compiled fast trials + 3 repros across 5 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD, `if/else if/else` limit clamp, inline `(tail + 1) % 256` without `next_tail`,
// `if (!have_best) better = true; else { switch ... }`, and a direct-return bit-scan iterator helper all tie 201;
// `if (limit_index > 8)` clamp 383, early `return result` inside `if (result != NONE)` 347, `if (!have_best || ...)`
// with a single forced-inline policy switch helper 194 (`1229 B`, `-7` under bar and one-caller helper), and nested
// `if (oldest == NONE) ... else if ((dword)block->time < oldest_time) ...` 226 (`1214 B, scEDI=1, resEDI=0`). On the
// held two-stage 35 lead (repro 35 at `1213/1213 B, +0x338, al=95, mk=29, scEDI=0, resEDI=0, ret 0xc`): splitting
// `if (!have_best)` around `best = *candidate; have_best = true;` (with or without `have_best = true` in the `else`
// arm, with `memcpy`, with an `else if` policy switch helper, with `best` declared late, or with inline page count)
// drops `pages`'s Pass-1 cost below 0 while keeping `ret 0xc` and the retail overlap check, matching all 140 deletion
// bit-scan, overlap-walk, oldest-eviction and insertion-tail instructions verbatim (`scEDI=1, resEDI=1`, `265/262/258`
// at `1245/1244/1240 B, mk=23..32`, duplicating the 10-insn best copy; field-wise copy 357); every single-copy
// `if (!have_best)` rewrite (`if/else` setting `better = true` with or without init, `if (!have_best || ...)` policy
// switch helper with break/return/`case 2`, or a diagnostic jump past the copy) jump-threads before global RA and ties
// 35 (`209` with a single merged policy helper, `95` with inline page count). Splitting `oldest` into nested
// `if (oldest == NONE) ... else if (...)` (either arm first) tail-merges back to exact `1213/1213 B` and flips
// `scEDI=1` (matching all 69 deletion-scan/overlap/oldest instructions verbatim) while keeping `resEDI=0` and shifting
// stack slots (`57` at `+0x48, mk=25`, `59` with inner `do...while`, `168` with late `oldest`, `114` with inline page
// count, `78` on single-if insertion `56`, `234` on single-expr case-0 `212`). Other forms on the 35 lead: ternary
// `busy` `360`/`358` (`1195/1197 B, scEDI=1, resEDI=1, ret 0xc`, pulls `push edi` into entry); `busy = false; if (...)`
// `374` (`1213 B`); `if (busy)` duplicated advance `341` (`scEDI=1`); 3-way `if/else if/else` case-0 helper `244`
// (direct returns `180`, nested `else` `35`); named `dt` ternary ages `53`, signed `MAX` `360`, reversed weighted `<`
// `37`, `candidate->time < segment_time` `37` (ternary `378, scEDI=1`), `block->offset == offset` `36`, reversed outer
// limit ternary `397`, `do...while` deletion walk `491` (`1288 B, scEDI=1`); while `expired` local, nested walk `if`,
// `for (;;)` walk, `new_block` top local, inner `while`/`for (;;)`, `bool`-returning/direct-return/`while`-loop
// iterator helpers, and a forced-inline page-threshold helper all tie 35. On single-if duplicated-head insertion (56 at
// `1213 B, +0x338`): `busy_proc` local, `better = true`, policy-2 helper, 3-arg case-0 helper, `if/else` limit clamp,
// ring-step helper or inline `(tail + 1) % 256`, in-loop `end`, `block` local, and embedded `+=` all tie 56;
// `case 2`/`default: better = false` `206`, `better = !have_best` `231`, 3-return case-0 `212`, inline `max` `204`,
// `if`-clamped ages `361` (`scEDI=1`), `limit_index = type` clamp `63`, early `return result` `349`, `if (pages < limit)`
// closing clamp `347`, and `pages <= candidate->pages` `58`. Body unchanged at 201.
// M3 lane GA r139 (35 untried compiled fast trials across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH throughout, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD, two-stage insertion without helpers gives 212 (`1227 B`, single-`if`
// duplicated-head) / 215 (`1228 B`, split-stage) and 227 / 226 with dual `MAX(x, 0)`, a `candidate_pages` local
// gives 213 (`1213 B`), `pages <= candidate->pages` and `limit_index == 0` admission give 202 each, and nested
// `candidate->time == best.time` case 0 gives 284 (`1182 B`). On the two-stage helper leads (`60` at `+0xcc` with
// single-`if` duplicated-head insertion and `tail = head = 0`, `65` at `+0x2f9` with split-stage insertion and direct
// pool lookup, both `1213/1213 B`, `scEDI=0, resEDI=0, ret 0xc`): embedded `(candidate->pages += segment_pages) >=
// pages`, a `page_size` local in the page-count helper, `bool better = true` without `!have_best ||`, a `block_offset`
// local or negated `!(>=) && !(<=)` overlap test, outer `next` stepped in the `for` header, an inline `next()` method
// on the block-iterator struct, adding a `physical` parameter to the case-0 helper, `dword`-returning page-count
// helper, and passing `long const &page_shift` to the page-count helper all fold to identical `60` / `65`; `limit_index
// == 0` gives `61`, `pages <= candidate->pages` `62`, `tail = head = 0` after `offset` `87`, `if/else if/else` state
// dispatch `105`, `limit_index <= 0` first `193`, `best_age` ahead of `age` `210`, `candidate_pages` local `229`,
// explicit `if (age < 0)` clamping `361` (`1196 B`), and alternative case-0 helpers (`else if (==)` `156`, `<`/`>`
// early-return `183`, scalar-argument `206`, ternary `212`, `==` early-return `226`/`227`). Body unchanged at 201.
// M3 lane 13 r233 (fast with the file's six functions and 0x13d320, all MATCH; control 201). M3 lane 5 r321's 35 lead
// rebuilt 35 (1213 B, first difference +0x338; left: EBX and EDI swapped for the scan's maximum and bit and for result
// and NONE). Allocator reading on it: the scan maximum and the allocated result are coloured into EBX (EDI scores
// higher for both), so the bit and NONE temporaries fall to EDI. On the lead: the allocation through an `allocated`
// local 35, the link body as an inline helper taking previous, result, offset and pages 35, both together 35, and
// `if ((result = record_pool_allocate(...)) != NONE)` 35 (all four the same code); the overlap test with each
// comparison's operands flipped 39. Body unchanged at 201.
// M3 lane GB r144 (22 untried compiled fast trials + 1 repro across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH every run, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD (6), nested eviction `if` (`actual_count == maximum_count` then `oldest !=
// NONE`), existing `s_data_datum_iterator`, and nested `else if (!busy)` all tie `201` (same code); nested `MIN`
// failure-limit update `202` (`1214 B, +0xb4`); `segment_pages` ahead of `segment_time` + `block->offset + block->pages`
// `207` (`1214 B, +0x143`); block-scoped `bool c0 = candidate->time < best.time; if (!c0 && ...)` `265` (`1181 B,
// +0x48`). On the held `1213 B` single-`if` duplicated-head helper lead (repro `58` at `1213/1213 B, +0xcc, scEDI=0,
// resEDI=0`; 16 untried): existing `s_data_datum_iterator`, a file-local `case 2` helper, `limit` pointer ternary,
// nested eviction `if`, `best_offset` local inside the deletion walk, admission `limit` local, nested `else if
// (!busy)`, a unified block-lookup helper across all 8 pool reads, `case 2`/`default: __assume(0)`, `if/else if` inside
// the case-0 helper, `long const &` overlap helper, `dword` ages, and a `skip` flag in place of `continue` all fold to
// identical `58` (`1213/1213 B, +0xcc, scEDI=0, resEDI=0`); nested `MIN` limit update `59` (`+0xb4`); inline `shift`
// local page count `96` (`1213 B, +0x338`); `current != NONE` first `378` (`1213 B, +0x11`). Body unchanged at 201.
// M3 lane 3 r386 (fast screen with 0x13d320, 0x13d170, 0x13d230, 0x13d2b0, 0x13d830, 0x13d8b0 and 0x13d950, all MATCH
// each run; control 201 at 1214/1213 B, +0x1cc). Forms: the policy flag typed `byte` 201 and the have-best flag typed
// `byte` 201 (both the same code: case 0 is still threaded and laid out past the loop); the end-of-pool arm advancing
// the offset by its segment pages 307 (+0xcc); the gap arm advancing the offset by its segment pages 295 (+0xcc); the
// oldest-time test with its operands swapped 203 (+0x185). Body unchanged at 201.
// M3 lane GD r87 (38 compiled untried fast trials + 2 repros across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH every run, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD (7), `for (long offset = 0; ...)` after `oldest_time` and `0x182020`-style
// `limit_index` clamp tie `201` (`1214 B`); `candidate->time < segment_time` `203`; 3-way `if (best.previous == NONE
// && physical->first == NONE) ... else if (best.previous == NONE) ... else` insertion `212` (`1227 B`); `if/else if`
// state dispatch `240` (`1178 B`); combined `while (index >= 0 && index < data->high_water_index)` bit-scan iterator
// `247` (`1152 B, resEDI=1, ret 0xc`); `candidate->time = MAX(candidate->time, segment_time)` `361` (`1190 B,
// scEDI=1`). On the held `35` lead (repro `35` at `1213/1213 B, +0x338, scEDI=0, resEDI=0, ret 0xc`; 31):
// `if (head != tail)` around `for` or `do...while` inner loop `33` (`1213 B, +0xcc, scEDI=1, resEDI=0`); split
// `if/else if` or nested-pages inside the file-local case-0 helper, a member method on `s_block_candidate`, late
// `for (long offset = 0; ...)`, `0x182020`-style `limit_index` clamp, `case 0`/`1`/`2`/`default: __assume(0)`, and
// bit-scan variants (double `if`, `while` + `else index++`, `do...while` direct return, commuted `&`, `index == NONE`
// first) all fold to `35` (`1213 B, +0x338`); `candidate->time < segment_time`, `<=` guard in the case-0 helper, and
// unsigned `for` bit-scan under `if (index >= 0)` `37`; 3-way insertion `56` (`1213 B, +0x338`); `if/else if` state
// dispatch `80` (`1213 B`); unsigned `while ((dword)index < (dword)data->high_water_index)` bit-scan drops the `if
// (index >= 0)` branch and snaps both `scEDI=1` and `resEDI=1` simultaneously at `1213 B, ret 0xc` (`104` at
// `+0x334`); combined `while (index >= 0 && index < data->high_water_index)` bit-scan snaps `resEDI=1` at `1213 B,
// ret 0xc` matching all 20 eviction, 25 overlap-walk (`add ebx, edi`) and 68 insertion-tail instructions verbatim
// (`130` at `+0x336`; `183` at `1161 B` with `do...while` inner loop), `for (; index < high_water && result == NONE; )`
// `145` (`1221 B, resEDI=1`; `183` with `do...while`), `for (;;)` bit-scan `179` (`1163 B, resEDI=1`, out of line),
// single-level iterator helper `211` (`1165 B`), `dword *bitmap` local `373` (`1213 B`), inner `if (index < 0) break`
// `377` (`resEDI=1`), `MAX`/ternary `candidate->time` `378` (`1213 B`), and `while (... && !(bitmap...))` `386`
// (`1213 B`, same with `do...while`). Body unchanged at 201.
// M3 lane GC r86 (20 untried compiled fast trials + 1 repro across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH every run, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD (7), `if (type == limit_index && result == NONE)`, De Morgan admission
// `!(pages >= limit && limit_index > 0)`, nested `if (result == NONE) { if (type == limit_index) ... }`, and
// in-loop `start`/`end` walk locals all tie `201` (`1214 B`); signed `age_diff`/`best_diff` clamp `212` (`1229 B`);
// nested `if/else if` `case 0` setting `better = candidate->pages < best.pages` `235` (`1178 B`); nested
// `if (type == limit_index) { if (result == NONE) ... }` `366` (`1235 B`). On the held two-stage `35` lead (repro
// `35` at `1213/1213 B, +0x338, scEDI=0, resEDI=0, ret 0xc`; 13): `if (type == limit_index && result == NONE)`,
// nested `if (result == NONE) { if (type == limit_index) ... }`, De Morgan admission, in-loop `start`/`end` walk
// locals, block-scoped `bool older` in `case 0` (eliminating the case-0 helper while staying at `35` / `+0x338`),
// `<=` closing limit ternary, `dword limit_index`, and a `prev = best.previous` insertion local all fold to `35`
// (`1213 B, +0x338, scEDI=0, resEDI=0`); on the `if (head != tail)` `33` base (`scEDI=1, resEDI=0`), `if (type ==
// limit_index && result == NONE)` ties `33`, nested `oldest` gives `59` (`1213 B, +0x48, scEDI=1, resEDI=0`), and
// guarded outer `do...while` gives `395` (`1184 B, scEDI=1, resEDI=0`); on `35`, nested `if (type == limit_index)`
// gives `370` (`1235 B`) and guarded outer `do...while` gives `394` (`1182 B, scEDI=1, resEDI=0`). Body unchanged at
// 201.
// M3 lane GD r92 (32 untried compiled fast trials + 4 repros across 2 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH every run, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD (4), nested `case 0` + nested overlap `if`, existing `function_13d8b1`, and
// inline ternary page count all tie `201` (`1214 B`); plain `s_record_pool_iterator` + `s_physical_block *` `212`
// (`1214 B, +0x1`). On the held two-stage `1213 B` lead (and `if (head != tail)` `scEDI=1` base; 28): a file-local
// ternary page-count helper snaps both `scEDI=1` and `resEDI=1` simultaneously at `1213 B` (`355`/`356` at `+0xa`,
// losing `ret 0xc` to `ret 8`); inline `+= (mask != 0)` snaps `resEDI=1` while keeping `ret 0xc` (`383` at `1213 B,
// +0x22`, `scEDI=0`); rounded-up shift `(size + page_size - 1) >> shift` `403` (`1192 B, resEDI=1, ret 8`); split
// `if/else if` and nested `case 0` `bool older`, nested overlap `if`, direct-return `for` bit-scan, nested eviction,
// nested busy/oldest, renamed `pages`, `case 2`/`default: __assume(0)`, inline ternary page count, `shift` local, and
// existing `function_13d8b1` all fold to their base (`67`/`63` on the 1215 B form, `100` on the 1213 B form); plain
// iterator (+/- `function_13d8b1`) `114` (`1213 B, +0x1`); `!=` `case 0` `179`/`180`; reversed admission `||` `233`;
// `pages` declared after `limit_index` `406` (`1238 B`). Body unchanged at 201.
// M3 lane GC r93 (104 valid compiled untried fast trials + 2 repros across 5 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH every run, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on clean HEAD (12), uninitialized `better`, Stage-1 `next` local, `for`-header ring step,
// retail function order in file, file-local pin and ring-step helpers, failed-admission `goto done`, and commuted
// `type + block->time` all tie `201` (`1214 B`); mutable closing-clamp `new_limit` `208` (`+0x9d`); file-local age
// helper `209` (`1228 B`); block-arm `offset += segment_pages` `395` (`1197 B, scEDI=1`); split admission bool `411`
// (`1245 B`). On the held two-stage `35` lead (repro `35` at `1213/1213 B, +0x338, al=95, mk=9, scEDI=0, resEDI=0,
// ret 0xc`, confirmed identical `35` with all 9 retail callers linked; 92 untried): two-return / `if/else` page-count
// helpers with one read of `&size` keep `ret 0xc` and snap both `scEDI=1` and `resEDI=1`, with `if/else` matching all
// 134 back-half instructions (`0x13d68e..0x13d82b`) verbatim modulo `pages`'s stack slot (`160` / `250` at `1213 B,
// +0xb`, storing `pages` once at entry instead of twice); two-return shift-in-both-arms keeps `ret 0xc` without
// `&size` and snaps `scEDI=1, resEDI=1` (`387` at `1213 B, +0x22`, same with `&size`); inverted two-return page-count
// helper snaps `scEDI=1, resEDI=1` at `306` (`ret 8`); `bool`/`long` `at_head` or `has_prev` materialized across Stage
// 1 into Stage 2 (used in both stages or Stage 2 only, with or without Stage-1 `blocks` local) snaps `scEDI=1,
// resEDI=1` (`92`/`94`/`103` at `1213..1222 B, +0x356`, `mk=10..11`; before `entry`/`allocate` `92`/`90`), whereas
// non-materialized flag forms (Stage 1 only or set in arms) fold back to `35`; Stage-2 `~best.previous == 0` /
// `+ 1 == 0` / Stage-1 `~` / `~result != 0` give `79`/`77`/`82`/`348`/`355` (`scEDI=0`); a file-local round-up helper
// (with pre-computed or inline `size >> shift`) alone suffices for `35` (`add ebx, edi` walk), while floor-only,
// remainder-only, both, out-pointer round-up, or block-scoped `pages` give `95` (`add edi, ebx`); mutable closing
// `new_limit` `42` (`+0x9d`, `38` on `33` base), `limit < pages ? limit : pages` `36`, `entry->pages` first / last
// `37` / `35`, file-local entry-init `37`, age helper `37` (`39` reversed, unsigned max helper `119`), `switch`
// insertion `76`, Stage-2 `long *` slot `86` (`1196 B`), flipped Stage-2 / Stage-1 / `first` / `next` arms
// `74`/`70`/`43`/`60`, `bool take = !have_best` `208`, uninitialized `better` + `case 2` + `default: break` `273`
// (`1228 B`), `~(-1 << shift)` `350`, `d != 0 ? d : 0` `370` (`1169 B`), `high_water` before `if` `373`, unsigned bit
// shift `36`, gap/none/block `offset +=` `288`/`306`/`368` (`scEDI=1, resEDI=0`), file-local inner-scan / commit /
// alloc-insert helpers `208`/`344`/`346`, split admission bool `419`; while dead `pages = 0`, `count = count + 1`,
// clamp pointer helper, uninitialized `better`, all-3 policy helpers, Stage-1 `next` local, `high_water` local /
// early-return bit-scan, retail function order, file-local pin / ring-step / per-block overlap-delete / two-stage link
// / eviction / push / segment-time / busy-oldest / candidate-init helpers, `for (long offset = 0; ...)`, `while (true)`
// outer loop, `if (have_best)` pool / eviction pool / inner ring / walk block / `busy_proc` / `now` locals,
// `blocks.block = NULL` init, `datum_index` before `index`, `goto` failure exits, and commuted expiry all fold to `35`.
// M3 lane GC r96 (31 untried compiled fast trials + 3 repros across 3 batches with 0x13d320 and all 6 file peers
// 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH every run except the `__cdecl` test, 0 caveats; control
// 201 at 1214/1213 B, +0x1cc; body unchanged): on clean HEAD (10), default `/Gr` (without `__stdcall`, all 9 retail
// callers `MATCH`), signed `segment_time`/`oldest_time`, `data_find_index` + `data_datum_iterator_set_current`, and
// swapped eviction `==` all tie `201` (`1214 B`); signed `s_block_candidate::time` `209` (`1228 B`); `__cdecl` `233`
// (`1213 B`, caller-pops `ret`, breaks all 9 callers); `head = (head + 1) % 256` ahead of the take test `243` (`1194 B`);
// combined `||` `busy` `285` (`1213 B, scEDI=1`); nested `if (physical->busy_proc)` `287` (`1230 B`); field-by-field
// `best` copy `355` (`1213 B, fr=0x1058, scEDI=1`). On the held single-stage `58` (15) and two-stage `37` (6) `1213 B`
// leads: default `/Gr` (all 9 callers `MATCH`), signed `s_block_candidate::time`, signed `segment_time`/`oldest_time`,
// `data_find_index` + `data_datum_iterator_set_current`, `if/else if/else` `limit_index`, `s_physical_object const &`
// page-count helper, `bool better = true` without `!have_best ||`, explicit `candidate->pages + segment_pages`, and
// inline `s_physical_object` member methods all fold to their base (`58` / `37`); swapped eviction `==` `61`;
// `limit_index = type; if/else if` `65` / `44` (`+0x49`); direct `long &` page-count helper `96` (`+0x338`); `head`
// increment ahead of take `264` (`1213 B`); combined `||` `busy` `298` / `299` (`1196 B, scEDI=1, resEDI=0`); nested
// `if (physical->busy_proc)` `371` (`1213 B`); swapped `type > 8 ? 8 : ...` ternary `397` (`1220 B, scEDI=1`). Body
// unchanged at 201.
// M3 lane GA r160 (21 valid untried compiled fast trials + 4 repros across 2 batches with 0x13d320 and all 6 file
// peers 0x13d170/0x13d230/0x13d2b0/0x13d830/0x13d8b0/0x13d950 MATCH every run, 0 caveats; control 201 at 1214/1213 B,
// +0x1cc; body unchanged): on HEAD with dual `MAX(x, 0)` (re-measured `209`, `1228 B`), a file-local iterator-init
// helper and `s_physical_block_iterator blocks` hoisted to the outer `if` tie `209`; two-stage insertion `225` (`1242
// B`); two-stage insertion + block-scoped `bool older` in `case 0` `216` (`1197 B, +0xcc, mk=25`); early `return
// result` inside `if (result != NONE)` with `if (type == limit_index)` `351` (`1228 B`). On the held two-stage `1213
// B` leads (repros `68`/`65` at `+0x2f9`/`+0xcc`, `64` with `if (head != tail)`): a file-local iterator-init helper,
// hoisted `blocks`, `oldest` ahead of `best`, `pages + best.offset`, and shared `start = best.offset` across walk and
// entry init fold to their base (`68`/`65`/`64`); `block_index = result` inside `if (result != NONE)` `64` (`1215 B,
// +0x338, al=95, mk=10`); `allocated` local assigning `result` inside `if` `183` (`1213 B`); `for` deletion walk `209`
// (`1242 B`); early `return result` inside `if (result != NONE)` `348` (same with `if (head != tail)`); two-return
// `pages++` page-count helper without `&size` `352` (`1213 B, +0xa, scEDI=1, resEDI=1`, drops `ret 0xc` to `ret 8`);
// `best.previous = NONE` init `369`; early `return NONE` on failed admission `396`; `else if (type == limit_index)`
// duplicated clamp `413` (same with `if (head != tail)`). Body unchanged at 201.
// @retail 0x13d370
long __stdcall function_13d370(s_physical_object *physical, long size, long type)
{
	long pages = size >> physical->page_shift;
	if (size & ((1 << physical->page_shift) - 1))
		pages++;
	long result = NONE;
	long limit_index = type < 0 ? 0 : (type > 8 ? 8 : type);
	if (pages < physical->limits[limit_index] || limit_index <= 0)
	{
		s_block_candidate candidates[256];
		s_block_candidate best;
		long oldest = NONE;
		bool have_best = false;
		long head = 0;
		long offset = 0;
		long tail = 0;
		long current = physical->first;
		long previous = NONE;
		dword oldest_time;
		while (offset < physical->page_count)
		{
			long next_tail = (tail + 1) % 256;
			if (next_tail != head)
			{
				s_block_candidate *candidate = &candidates[tail];
				candidate->previous = previous;
				candidate->offset = offset;
				candidate->time = 0;
				candidate->pages = 0;
				tail = next_tail;
			}
			long segment_pages;
			dword segment_time;
			if (current == NONE)
			{
				segment_time = 0;
				segment_pages = physical->page_count - offset;
				offset = physical->page_count;
			}
			else
			{
				s_physical_block *block = &((s_physical_block *)physical->blocks->data)[current & 0xffff];
				if (offset == block->offset)
				{
					segment_time = block->time;
					segment_pages = block->pages;
					bool busy = physical->busy_proc && physical->busy_proc(current);
					if ((dword)(block->time + type) >= (dword)physical->time)
						busy = true;
					else if (!busy && (oldest == NONE || (dword)block->time < oldest_time))
					{
						oldest = current;
						oldest_time = block->time;
					}
					previous = current;
					current = block->next;
					offset = block->pages + block->offset;
					_mm_prefetch((char *)&((s_physical_block *)physical->blocks->data)[current & 0xffff], _MM_HINT_T0);
					if (busy)
					{
						head = tail;
						continue;
					}
				}
				else
				{
					segment_time = 0;
					segment_pages = block->offset - offset;
					offset = block->offset;
				}
			}
			for (long i = head; i != tail; )
			{
				s_block_candidate *candidate = &candidates[i];
				long next = (i + 1) % 256;
				_mm_prefetch((char *)&candidates[next], _MM_HINT_T0);
				if (segment_time > candidate->time)
					candidate->time = segment_time;
				candidate->pages += segment_pages;
				if (candidate->pages >= pages)
				{
					bool better = false;
					if (have_best)
					{
						switch (physical->state)
						{
						case 0:
							better = candidate->time < best.time || (candidate->time == best.time && candidate->pages < best.pages);
							break;
						case 1:
							better = physical_memory_candidate_is_better(physical, (s_physical_block_view *)candidate, (s_physical_block_view *)&best);
							break;
						default:
							{
								long age = MAX(physical->time - candidate->time, 0);
								long best_age = MAX(0, physical->time - best.time);
								better = best.pages * age > candidate->pages * best_age;
							}
							break;
						}
					}
					if (!have_best || better)
					{
						best = *candidate;
						have_best = true;
					}
					head = (head + 1) % 256;
				}
				i = next;
			}
		}
		if (have_best)
		{
			s_physical_block_iterator blocks;
			blocks.iterator.data = physical->blocks;
			blocks.iterator.index = NONE;
			blocks.iterator.datum_index = NONE;
			while ((blocks.block = (s_physical_block *)data_iterator_next_inlined(&blocks.iterator)) != NULL)
			{
				if (blocks.block->offset < best.offset + pages && blocks.block->offset + blocks.block->pages > best.offset)
					physical->block_delete(blocks.iterator.datum_index);
			}
			if (physical->blocks->actual_count == physical->blocks->maximum_count && oldest != NONE)
			{
				if (best.previous == oldest)
					best.previous = ((s_physical_block *)physical->blocks->data)[oldest & 0xffff].previous;
				physical->block_delete(oldest);
			}
			result = record_pool_allocate(physical->blocks);
			if (result != NONE)
			{
				s_physical_block *blocks = (s_physical_block *)physical->blocks->data;
				s_physical_block *entry = &blocks[result & 0xffff];
				if (best.previous == NONE)
				{
					entry->previous = NONE;
					if (physical->first == NONE)
						physical->last = result;
					else
						blocks[physical->first & 0xffff].previous = result;
					entry->next = physical->first;
					physical->first = result;
				}
				else
				{
					s_physical_block *before = &blocks[best.previous & 0xffff];
					if (before->next == NONE)
					{
						entry->previous = physical->last;
						physical->last = result;
					}
					else
					{
						s_physical_block *after = &blocks[before->next & 0xffff];
						entry->previous = after->previous;
						after->previous = result;
					}
					entry->next = before->next;
					before->next = result;
				}
				entry->offset = best.offset;
				entry->pages = pages;
				entry->time = physical->time;
			}
		}
		if (result == NONE && type == limit_index)
			physical->limits[limit_index] = physical->limits[limit_index] > pages ? pages : physical->limits[limit_index];
	}
	return result;
}

