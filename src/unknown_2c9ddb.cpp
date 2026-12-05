// @flags /O1 /Oi /Gr
/* UNKNOWN_2C9DDB.CPP: the custom game profile screen (vtable 0x45d6f8),
   which lists the saved variants of one game type, and its list (vtable
   0x45d768). The 21 create functions are the screen for each game type, in
   three modes. */

#include "unknown_11c920.h"
#include "screen_widgets.h"
#include "user_interface_lists.h"
#include "unknown_19b516.h"
#include "saved_game_storage.h"

void function_148a58();

/* unknown_2b116a.cpp */
struct s_list_item_iterator
{
	byte *item;
	s_record_pool_iterator iterator;
};

bool function_2b2327(s_list_item_iterator *iterator);

/* the last variant saved (lane L, not decompiled yet) */
long __stdcall function_120e70(byte *buffer);
/* a variant's name (not decompiled yet) */
word *function_215b50(long variant, word *buffer);

/* the variant being edited and the one chosen last */
long g_50933c;



/* an item of the list's data */
struct s_variant_item
{
	short salt;
	short value2;
	long variant;
	long string_handle;
};

#include "unknown_19b510.h"
#include "unknown_13fd90.h"

bool function_212bc0(long file_index, s_game_variant *variant);
bool __stdcall function_215f40(long type, byte *buffer);
long function_212380(long type, long controller_index, byte *buffer);
void ui_game_variant_build_default(s_game_variant *variant, long type);
void function_148aa3(long error, word controller_flags);
long saved_game_file_type_from_variant(s_game_variant *variant);
void function_238c69(long mode, long type, word *name, long maximum_count, long controller);
bool __stdcall function_19a728(s_game_variant *variant);
bool __stdcall function_2cb001(long controller_index);
c_class_1473c9 *__stdcall function_2baae7(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2bb31d(s_screen_parameters *parameters);

// MiniMax E (11-20): no new form and no lower score (61): retail calls the name copy out of line at 0x13fac0 with
// the count in a register, where this build expands the copy in place, because 0x13fac0's own body lives in
// src/unicode_strings.cpp, a file this lane may not edit; retail also keeps two 0x212bc0 call sites, one per arm,
// against this build's single call site with the choice in a byte slot - the two-arm form measures 174, a named count
// for the copy 88 and a re-tested condition in place of the stored flag 77 - so the body stands.
// score 61 (was 61): retail has one 0x212bc0 call and one copy in each second-half arm and calls the name copy out of line; this body has one call and a spilled byte; rounds below.
// MiniMax I (11-20): no new form, no lower score (61): retail keeps two 0x212bc0 call sites, one per arm, and calls the name copy out of line at 0x13fac0 with the count in a register, where this build keeps one call site with the choice in a byte slot and expands the copy in place; the two-arm form measures 174, a named count for the copy 88 and a re-tested condition in place of the stored flag 77, so the body stands.
// MiniMax D (11-19): no new form, no lower score (61): retail still keeps two 0x212bc0 call sites with their own g_54e49c stores and their own copy into g_54e4a0, calls the name copy out of line at 0x13fac0 and passes the controller index in ECX to 0x238c69, while ours keeps one call site with the choice in a byte slot, the copy in place and five stack arguments; the out of line copy lives in a file this lane may not edit.
// MiniMax G (11-20): no new form, no lower score (61): retail has two 0x212bc0 call sites and calls the name copy out of line at 0x13fac0; ours has one call site and expands the copy in place.
// MiniMax G (11-19): no new form, no lower score (61): retail's second half still has two 0x212bc0 call sites (the
// default arm inline, the selected arm out of line at 0x2ca467), each with its own g_54e49c store and its own copy
// into g_54e4a0, and it calls the name copy out of line at 0x13fac0; ours keeps one call site with the
// default/existing choice in a byte slot and expands the copy in place, because 0x13fac0 lives in
// src/unicode_strings.cpp, a file this lane may not edit, and the two pushed load-proc addresses cannot match in the
// reduced image; the body stands.
// M3 lane 4 r230 (fast with 0x13fac0/0x212bc0/0x238c69/0x2ca244, all MATCH; control 61, masked 44). The id and the variant
// as two separate globals in place of the shared record (diagnostic, header and definition restored): one load 61 (same
// code), two load arms 174 (the variant's address is still hoisted into EBX, so the record type is not why retail
// re-materialises 0x54e4a0 at each use); two load arms with the default arm's copy through `variant_bytes` by memcpy 174;
// two load arms with the default arm's name and count named once (0x13fac0 then out of line as retail) 179 (580 B,
// masked 53); re-measured: two load arms 174, with memcpy copies 174, one load with memcpy copies 61. Body unchanged.
// Round 192 (m3 lane 8, fast with 0x13fac0/0x212bc0/0x238c69/0x2ca244, all matched; control 61): two load arms as
// `if (entry->variant == NONE) { if (load(saved)) ... } else if (load(entry->variant)) ...` 174 (595 B); as two
// separate `if (selected == NONE && load(saved))` / `if (selected != NONE && load(selected))` 174; nested
// `if (selected == NONE) { if (load) } else { if (load) }` 174; the selected arm first 174 (all the same code: the
// constant 1 is hoisted into EBX, so `this` moves to EDI and is spilled, and the frame loses its bias); one call
// site choosing between two load calls with a conditional 178 (574 B).
// MiniMax G (11-18): no new form, no lower score (61): the choice between the default load and the existing one
// is still spilled to a byte slot where retail branches on the selected index itself and keeps two load call
// sites, and the name copy is still expanded in place where retail calls 0x13fac0 out of line (a file this
// lane may not edit); the arms swapped under `!create_default` give 60 (one point, not kept).
// MiniMax B (11-18): no new form, no lower score (61): the default/existing choice is still spilled to a byte slot where retail branches on the selected index itself (writing the two arms out with their own load call each flips the frame to `mov ebp, esp` and measures 174), and the link still expands the name copy in place where retail calls 0x13fac0 out of line with the count in ESI (src/unicode_strings.cpp): BLOCKED-BY 0x13fac0.
// MiniMax E (11-17): no new form, no lower score (61): the arms swapped under `!create_default` give 60 (one point,
// not kept), the same one point as the earlier round's measurement of it; retail's two 0x212bc0 call sites and its
// out-of-line 0x13fac0 name copy still need another lane's file (src/unicode_strings.cpp).
// MiniMax S (11-16): no new form, no lower score (61): the two-arm form with one 0x212bc0 call in each arm still flips the frame (174), and re-reading the entry's variant after the load instead of keeping the default/existing choice in a byte keeps a value across the call and scores 154; the branch on the selected index itself and retail's out-of-line 0x13fac0 copy still differ.
// MiniMax A (11-05): no new form, no lower score; the second half's redundant selected re-read dropped 150, and retail's two 0x212bc0 call sites and its out-of-line 0x13fac0 copy still need another lane's file.
// MiniMax H (11-04): no new form, no lower score; the two 0x212bc0 arms with a copy in each (174) and the selection read as a long after the call (77) are worse than the one call site with the classification spill, and retail's out-of-line 0x13fac0 copy is inlined into our build, which lives in another lane's file.
// MiniMax R (11-01): no new form, no lower score; the permuter (900 s) found only 60, so the creation
// classification spill and the expanded string copy remain.
// MiniMax G (11-04): no new form, no lower score; the creation classification spill and the
// expanded string copy remain.
// MiniMax C (11-11): no new form, no lower score (61): the link still expands the name copy in
// place where retail calls 0x13fac0 out of line, and the default/existing choice is still spilled
// to a byte slot where retail branches on the selected index itself.
// MiniMax H (11-13): no new form, no lower score (61). Retail's two load call sites (the default arm inline,
// the selected arm out of line at 0x2ca467) still cost 174 in a two-arm rewrite, because the frame flips to
// `mov ebp, esp` with `sub esp, 0x254` and `this` leaves EBX; declaring 0x238c69 __fastcall with the
// controller first (retail's own convention, as the sibling 0x238c21 has it) gives 75, since the reduced image
// holds no body to take the convention from. The name copy is still expanded in place where retail calls 0x13fac0.
// The permuter ran over this body for 300 s (six tries) and never beat its baseline of 56 differing instructions,
// and rewriting the flag so that it is read again from `selected` after the load (instead of living in a byte
// slot) scores 77, so the byte slot stays.
// MiniMax R (11-15, later, second): no new form, no lower score (61): the fast check's caveat names the two pushes of
// the load proc's address (ours 0x400000 where retail pushes 0x2baae7 and 0x2bb31d) as the two global references that
// reach what the reduced image leaves out unresolved, so those two instructions cannot match in the reduced build
// (the full build's map puts function_2baae7 at 0x6d4de3); the rest of the difference is the name copy and the
// 0x238c69 register convention, both noted above.
// MiniMax R (11-15, later): no new form, no lower score (61): writing retail's second half out as two load call
// sites (the default arm inline with `saved` in EDX, the selected arm out of line, each with its own g_54e49c store
// and its own copy into g_54e4a0, the shared 0x238c69 request reached from both) scores 174 at 595 bytes, the same
// shape earlier rounds measured, so the one call site with the choice in a byte slot stays. The order retail gives
// 0x238c69 is (controller, mode, type, name, maximum_count), with the controller index in ECX and the four other
// arguments on the stack; this file declares it (mode, type, name, maximum_count, controller), so that call site
// passes five arguments on the stack and the register set there stays different.
// MiniMax R (11-15): no new form, no lower score (61): what is left is the name copy. Retail calls 0x13fac0 out of
// line with its own register convention (EDI destination, ECX source, ESI count) after the two rep movsd copies,
// and reuses ESI and EDI for the 0x216a50 call that follows; this link expands the copy into a wcsncpy call plus a
// terminator store, so the whole second block is a different length and the jumps land elsewhere. The helper lives
// in a file this lane may not edit, so the expansion stands.
// MiniMax A (11-18): no new form, no lower score (61): branching on the selected index itself, with one 0x212bc0 call
// in each arm, measures 77; the name copy is still expanded in place where retail calls 0x13fac0 out of line, and that
// helper lives in a file this lane may not edit.
// Earlier (score 61, was 61): Round 32: retail splits the block into two 0x212bc0 call sites (the default arm inline with
// `saved` in EDX, the selected arm out of line at 0x2ca467), each with its own g_54e49c store, its own copy into
// g_54e4a0 and its own 0x238c69 call (mode 5 / mode 7); ours keeps one call site and materialises the choice in a
// byte temporary. Two arms with one call each 174 (VC moves `saved` to EBX, spills `this` to [ebp-4] and flips the
// frame to unbiased); the permuter (26 tries in 300 s) found nothing better than the opening body.
// Round 32 (second pass): our first half matches retail instruction for instruction; the twelve internal jumps
// differ only because our second block is six bytes shorter, so the epilogue sits six bytes earlier. Retail's arms
// are `if (selected == NONE) {default} else {selected}` (the test is `cmp esi,-1` and the jump goes to the
// out-of-line selected arm). Retail calls 0x13fac0 out of line and reuses its ESI/EDI argument registers for the
// 0x216a50 call that follows; our link inlines the copy into a wcsncpy call plus a terminator store, and 0x13fac0
// lives in another lane's file. The two-arm rewrite again 174 (595 bytes, `this` in EDI spilled to [ebp-4], EBX
// takes the 1<<index shift, `variant` moves to [ebp-0x154], the frame flips to `mov ebp,esp` with `sub esp,0x254`).
// Earlier at 61 (from 61): biased 0x250 frame agrees; creation classification spill
// and expanded string copy remain. File-type result 61; word classification 69;
// direct source argument 61; unsigned saved handle 61; result plus word 69.
// creation classification spill and copy inline boundary;
// inline depths zero 88, one 61; shared request 90; integer classification 71;
// separate load inputs with shared publication 178.
// native entry bitfield 61; source-origin comparison/load-result/native view 79/79/79;
// loaded-name pointer before default/at copy 88/88 (copy becomes a call);
// origin plus name/native-origin-name 94/94. Creation split and copy boundary remain.
// request-mode classification 161; immutable classification 61; explicit live source 62;
// entry reference 61; creation output 99; immutable output 99; shared mode request 88;
// failed-creation join 61. Classification spill and copy expansion still differ.
// byte classification 61; signed-byte classification 61; initialized variant 170; initialized request 155;
// frame pointer 98; global optimization disabled 518; controller-index snapshot 61; speed preference 466.
// Biased 0x250 frame agrees; shared-load classification spill and string-copy expansion
// still differ. source default override 62; source existing override 61; source handle
// lifetime 76; separate current selection 61; name generation result 61; saved handle
// workspace 61; native generated name 61; native name source override 62.
// classification spill and selective copy expansion remain;
// destination name after/before default 88/88; destination record late/early 88/88;
// record/name receivers 88; publication order 174; named second load 61;
// common name receiver 88; split loads plus common/default name receiver 199/199.
// classification spill and copy expansion remain;
// external controller-slot / item-handle / list-receiver references 61/61/61;
// controller-item / controller-list / item-list / all references 61/61/61/61;
// all references with live type-field binding 61. Original inputs and body restored.
// classification spill and selective copy expansion remain;
// default-first enum/source arms/override/exclusive consumer 71/71/72/176;
// selected-first enum/source arms/override/exclusive consumer 175/175/175/175.
// creation classification spill and selective copy expansion remain;
// live entry-handle/edit-mode/type fields 61/61/61; handle-mode/handle-type/mode-type
// field pairs 61/61/61; three live fields and external record combination 61/61.
// retail has two load arms (default/selected) and an out-of-line copy call.
// separate noinline declaration of the copy 61 (still inlined); single load re-testing the
// selection 77; two load arms 174; two arms plus a shared default-name pointer 179 (the copy
// becomes retail's register call, but zero is kept in ebx and this spills); arms on direct
// entry reads 179.
// Entry declarations with in-place assignments: source carrier 61; classification 61; both 61;
// reversed pair 61; pair plus selected carrier 61; pair plus request workspace 61; pair plus
// both buffers 61; pair with exchanged buffer declaration order 61.
// Round 32 (lane 16): our link step inlines 0x13fac0 here because all three arguments fold (a
// global destination, a local source, a constant count); 0x148c3e on main hits the same and reads
// its count through a pointer. Two load arms (default first, selected first) 174/174, both with an
// unbiased frame and the constant 1 in EBX; one load per arm into a shared result then the
// original arms 110; 0x13fac0's terminator through a pointer to the last element 61 (callers kept,
// copy still inlined); /arch:SSE on this file (diagnostic only) 72, still inlined.
// Round 77: noinline declaration of the copy in its own file (retail's ecx/edi/esi call) 88
// (one arm is short); two load arms 174, with that call 179 (EBX takes zero, saved and the
// 0x54e4a0 constant, `this` spills to [ebp-4], unbiased frame); selected arm first 178;
// saved declared at the top 179.
// Round 21 (lane 10): a named count shared by the copy and the 0x238c69 call (`long maximum_count =
// 0x20;`, as matched 0x148c3e passes it) keeps unicode_string_copy out of line with retail's
// ecx/edi/esi call and no noinline. Two load arms with the inline copy 174; with the named count 179
// (EBX holds saved and then &g_54e4a0, `this` moves to ESI and spills, unbiased frame); the count
// declared at the arm's top 179; selected arm first 178; one load with the named count 88. Original
// body restored.
// Round 35: two load arms 174 again (`this` spills to [ebp-4], EBX takes the constant 1, unbiased
// frame), with the shift bit test 174; the bit test as a signed shift 62 (sar); `selected == NONE`
// tested twice without the classification local 77 (574 bytes). BLOCKED-BY 0x13fac0: our link
// inlines the copy at this all-constant call site, where retail calls it.
// Round 97 (lane 7): a named destination `word *variant_name = g_54e4a0.name;` for the copy and the
// 0x238c69 call keeps 0x13fac0 out of line with retail's ecx/edi/esi setup: on the one-load body 88 (562
// bytes; aligned differences 25 -> 19, only the duplicated selected-arm load left); on two load arms 179.
// Two load arms with the named count: 179 (`this` in ESI and spilled, EBX holds a zero constant, `saved`
// and the &g_54e4a0 address in turn); with the count named for both calls 179; with the variant global as
// its own extern symbol 179 (same allocation).
// Round 149 (lane 4, fast; all on two load arms with the named destination, 179): a fresh local for the second
// half's selection 179; the named destination shared by both arms' 0x238c69 calls 179; the game type read once
// into a local for the three calls 168 (573 bytes; `this` moves to EDI unspilled, frame still unbiased); the
// controller index read once into a local 176 (576); the default arm with its own failure call 179. In every
// two-arm form the callee-saved registers rotate (`this` ESI and spilled, entry EDI, saved EBX, EBX also caching
// zero in the first half and &g_54e4a0 in the second, where retail pushes immediates): retail's EBX `this`,
// ESI entry, EDI saved only appear with the one-load body.
// Round 69 (m3 lane 9, fast): retail's two load arms on the plain body 174 (595 bytes: EBX takes the constant
// 1 in the first half and `saved` in the second, `this` moves to EDI and spills, unbiased frame); on it: the
// first half's selection in its own local with a fresh `selected` in the second half 174, entry->variant read
// directly in the second half 174, the name buffer declared just before the second half 174, `saved`
// declared at the top 174 (all the same code).
// Round 122 (fast, two load arms): plain 174 (595 bytes); under a named bool 174; entry field read directly in both
// arms 174; a success flag with no returns in the second half 174; saved declared ahead of the first half 174; game
// type read once into a local 160 (586: `this` EDI, the type in the item's stack home). Retail and our one-load body
// colour saved EDI, entry ESI, `this` EBX; every two-arm body flips to `this` EDI, entry ESI, saved EBX, and EBX then
// also takes the hoisted constant 1; the spill or home reuse goes with the unbiased frame. Original body restored.
// Round 65 (m3 lane 10, fast): two load arms with a controller-index local 172 (589 B), with g_54e4a0 copied before the
// g_54e49c store 181, plain 174 (595 B), with game-type and controller-index locals 162 (580 B); the one-load body with
// a controller-index local 89 (569 B). Every two-arm form flips the frame to unbiased at +0x1.
// Round 140 (m3 lane 5, fast; all on two load arms written `if (selected == NONE) { if (load(saved)) {...} } else if
// (load(selected)) {...}` with the game type read once into a local for its three uses): with the controller index
// read once into a local 161 (587 B); with the named destination for the copy 185 (571 B); selected arm first 160
// (586 B); under a named `create_default` bool 160 (586 B); controller local and named destination 184 (572 B).
// Round 145 (m3 lane 6, fast): two load arms 174 (595 bytes); with the saved-index store after each copy 195
// (600); count as sizeof(name)/sizeof(name[0]) 61; arms on entry->variant directly 174; arms with their own
// scoped variant 174. Compile-only (/O1 /Oi /Gr): every two-arm shape (either order, nested, no else, a mode
// variable with one 0x238c69 call, one copy, fewer constant-1 uses) hoists the constant 1 into EBX and moves
// `this` out of EBX; the one-load body with a second load call or per-branch copies does not.
// Round 55 (m3 lane 15, fast): cause of the two-arm flip found. `this` and the hoisted constants (1, then &g_54e4a0) must survive `rep movs`, so
// they fight for EBX; retail hoists neither. One extra `this` read in the block after the NONE test (diagnostic only, `flag_c = true;` or a
// user_flags read) gives `this` EBX, entry ESI, saved EDI, the 0x250 frame and retail's whole two-arm layout (173 with the probe, frame still
// unbiased and &g_54e4a0 hoisted in EAX); the same read deeper, at the first half's top or the second half's, does nothing. Retail evidence
// for `function_238c69(long controller, long mode, long type, word *name, long maximum_count)`: 0x2ba9f4 and this function load ECX after the
// 0x216a50 call, as the sibling 0x238c21 declares it. That order keeps 0x238c69 and 0x2ba9f4 matched and gives retail's `push eax; push 7; mov eax,
// [controller]` tail: one load 76 (574 bytes), two arms 167 (590), with a named destination and/or a named count (0x13fac0 out of line as retail) 183
// (575) each, with the copy written through variant_bytes 183. Not kept (each rises above 61). Two arms: if/else instead of the first half's return 174;
// `if (*item != NONE)` around the body 174, both 174; a failure call in each failing arm or in two (tail-merged) 174/174/174;
// top test nested or as `!flag_a || !bit` or `selected == NONE || ...` with an empty arm 174 each; `memcpy` for the copies (the sibling 0x2c4e9c's form)
// 174, one load 61; the bit test through a one-bit field with TEST_FIELD_BIT 174 (one load 61), bare in the `&&` 184. Diagnostics, not kept: dropping
// either `saved` store 164-166, all shifts 160, all &g_54e4a0 uses 256 (`this` ESI, no spill). Next: why retail does not hoist &g_54e4a0.
// Round 55, second pass: the id and variant stores through a same-file forceinline helper at all three sites, two arms 174; that with the 0x238c69 order and both named locals 183.
// T62: complete sole exit and target inline metadata 61/61; conditional load-call
// result direct/named 178/178, short-circuit result direct/named 110/110; complete
// exit with conditional/short-circuit load 178/110. NOT kept: no gain; load-result
// graphs lose the biased frame. Classification spill and copy expansion remain.
// Round 153 (m3 lane 5, fast with 0x13fac0/0x212bc0/0x238c69): the game type read once into a local at the function top on
// the one-load body 178 (575 B), the controller index read once at the top 188 (559 B); on the two load arms: game type at
// the top 177 (589 B), controller index at the top 172 (580 B), both 174 (575 B). Compile-only screen (32 two-arm forms:
// store order, assignment or memcpy copy, named count, arm order, entry field or local selection): every two-arm form takes
// the unbiased frame with `this` in ESI or EDI; none gives retail's `lea ebp, [esp - 0x70]` with `this` in EBX.
// DH384: byte-array record publication, first/creation/both: memmove 139/143/157,
// memcpy 61/61/61; bounded loaded-name memcpy/memmove input 99/104. NOT kept:
// no gain; name snapshots lose the biased frame, even at retail length.
// Round 394: actual selected/saved/source-index eight-byte homes 177/74/61;
// selected+saved/selected+source/saved+source/all 182/187/104/193; all unsigned 193.
// Original narrow values and complete body restored; classification spill/copy expansion remain.
// MiniMax S (11-08): no new form, no lower score (61); every form with a second load call site still flips the frame to `mov ebp, esp` and moves `this` out of EBX, the link still expands the name copy in place where retail calls 0x13fac0, and the default/existing choice is still spilled to a byte slot.
// MiniMax E (11-06): no lower score this round; the body is unchanged. Retail's second half
// holds two load call sites (the default arm inline, the selected arm out of line at +0x1e3),
// each with its own 0x54e49c store and its own 0x4c-byte copy into 0x54e4a0, and one shared
// 0x238c69 request call that both arms reach with the mode (5 or 7), the file type, the name
// and the count pushed as values. Forms measured (fast): the load index chosen by an if 77 and
// by the inverse test 81, the index chosen by a bool plus a conditional 62, one load with a
// shared request call 90, one load with a named destination, a named count and a shared
// request call 104 (546 bytes), two loads feeding one request call 92, two loads with one copy
// and one request call 178, the screen parameters local moved to the top 92. The cause of the
// gap is now isolated: every form with a second load call site flips the frame to `mov ebp, esp`
// with `sub esp, 0x254` and moves `this` out of EBX, so retail's biased 0x250 frame and the
// instruction-identical first half cannot be kept at the same time as retail's two call sites.
// Still different: our link expands the name copy in place where retail calls 0x13fac0, our
// copy's destination address is hoisted into EAX where retail uses the immediate 0x54e4a0, and
// the default/existing choice is spilled to a byte slot where retail branches on the selected
// index itself. The permuter was started for 300 s and the harness stopped it before it
// printed a result.
// MiniMax D (11-06): no lower score this round; the body is unchanged. Retail's second half
// holds two load call sites, the default arm inline and the selected arm out of line at
// +0x1e3, each with its own 0x54e49c store, its own 0x4c-byte copy into 0x54e4a0 and its own
// 0x216a50 call, and one shared 0x238c69 request call with the mode and the file type as
// values sunk into the two arms. Forms that split that half score worse: two load calls 174,
// one load with a per-arm copy and two request calls 167, one load with a per-arm copy and a
// mode/type pair feeding one request call 176, two loads feeding one request call 103; each
// of them reads its arguments at [ebp + 0x8] and its locals at [ebp - 0x150] instead of
// retail's [ebp + 0x78] and [ebp - 0xe0], and leaves `this` out of EBX. A named count keeps
// the copy out of line with retail's edi/ecx/esi call but scores 88. Still different: our
// link expands the copy in place where retail calls 0x13fac0, and the default/existing
// classification is spilled to a byte slot where retail tests the selected index directly.
// R223 (lane 3, fast with 0x13fac0/0x212bc0/0x238c69, control 61; aligned count in brackets, control [25]): the saved index
// and the variant as two separate extern symbols instead of the storage record's members (diagnostic) 61 [25] on the one-load
// body and 174 [67] on two arms: the address constant is hoisted either way, so the record is not the cause. One load with the
// saved test and the load joined by `&&` 65 [28]; two arms setting a `started` flag in place of the returns 174 [67]; two arms
// with the selected arm first 174 [79]; plain two arms 174 [67]. Size preference off on two arms (one diagnostic) 467 (808
// bytes): the missing hoist is not a speed-preference artefact.
// R223, second pass (one-load body): the name buffer as word[0x80] 61 [25] (same code); the arms swapped under `!create_default`
// 60 [30] (one point, not kept); `long saved = NONE;` set under the name test with the saved test after it 61 [25] (same code);
// no bool or index local, `selected == NONE ? saved : selected` in the load call and `selected == NONE` at the arms 77 (574
// bytes) [25]; the same on entry->variant with no selected re-read 154 (577 bytes) [25].
// Round 86 (m3 lane 11, fast; two load arms 174 as control). New forms: the game-type local (160, re-measured) read
// after the g_55c154 store 160 (same code); that local declared inside the 0x215f40 success block for its two later
// uses 161; the first half's bit test on `selected` instead of a second entry read 61 on the one-load body, 174 on two
// arms (same code each); the default flag cleared as `g_54e4a0.flags &= ~1` 61 / 174 (the same byte `and`, so the
// field name could replace the raw byte array once the body matches); two arms as `selected == NONE && load(saved)` /
// `else if (selected != NONE && load(selected))` 174. Re-measures: the failure call at each of the four failure points
// 174, with the game-type local 161. Diagnostic: `flag_c = true;` after the saved test now 153 (605 bytes) with `this`
// still in EDI, so round 55's probe no longer reproduces. In every two-arm form EBX is shared by non-overlapping values
// (the type or constant 1, then saved, then the &g_54e4a0 constant) and `this` takes EDI.
// MiniMax A (11-12, run 63): no new form, no lower score (61); the body already has retail's two load call sites
// (the default one out of line, the selected one inline) and retail's frame, so what is left here is the copy's
// destination hoisted into EAX before `pop ecx` where retail uses the immediate, and our link's inlined copy.
// MiniMax A (11-12, run 62): no new form, no lower score (61); the second half's call split into the two arms
// retail has 174 (595 bytes) and the default choice tested without the byte local 77 (574 bytes), so the spill
// stays; the first half still agrees to the second half's entry, where ours spills the default/existing choice to
// a byte slot and retail branches on the selected index, and our link still inlines the 0x13fac0 name copy where
// retail calls it out of line (BLOCKED-BY the copy's own file).
// MiniMax A (11-05): no new form, no lower score; the second half's redundant selected re-read dropped 150, and retail's two 0x212bc0 call sites and its out-of-line 0x13fac0 copy still need another lane's file.
// MiniMax H (11-04): no new form, no lower score; the two 0x212bc0 arms with a copy in each (174) and the selection read as a long after the call (77) are worse than the one call site with the classification spill, and retail's out-of-line 0x13fac0 copy is inlined into our build, which lives in another lane's file.
// MiniMax R (11-01): no new form, no lower score; the permuter (900 s) found only 60, so the creation
// classification spill and the expanded string copy remain.
// MiniMax G (11-04): no new form, no lower score; the creation classification spill and the
// expanded string copy remain.
// MiniMax C (11-11): no new form, no lower score (61): the link still expands the name copy in
// place where retail calls 0x13fac0 out of line, and the default/existing choice is still spilled
// to a byte slot where retail branches on the selected index itself.
// M3 lane 12 r119: no trial. Retail's second half is two load call sites (default arm inline, selected arm out of
// line) feeding one shared 0x238c69 call, with 0x13fac0 called (ECX source, EDI destination, ESI count) and every
// &g_54e4a0 use an immediate; ours has one load site, the inlined copy and the destination address in a register.
// The two-arm forms (lane 5 r153's 32-form grid, R223, rounds 32-97) all flip the frame to unbiased with `this` out
// of EBX, and the named-count form that keeps 0x13fac0 out of line is listed (88/179). Still BLOCKED-BY 0x13fac0.
// m3 lane 2 r81: no trial (fast = plain, 61). Read against retail: after the second entry read retail tests `selected` with
// `jne` straight to an out-of-line selected arm, so each arm has its own 0x212bc0 call with its index already in EDX and no
// classification byte, as if the select and the later test were threaded through the call; both arms join at one 0x238c69
// tail (ECX loaded last). The forms that produce two call sites are listed (two-arm grid, R223, rounds 32-153) and all flip
// the frame; 0x212bc0 sits in a held sort_4byte file and 0x238c69's other caller in a held file. BLOCKED-BY 0x13fac0 for the copy.
// MiniMax I (11-14): no new form, no lower score (61): the link still expands the name copy where
// retail calls 0x13fac0 out of line (its own file, src/unicode_strings.cpp, is not this round's), and
// the default/existing choice is still spilled to a byte slot where retail branches on the selected
// index itself.
// MiniMax S (11-15): no new form, no lower score (61): retail branches on the selected index itself, with one 0x212bc0
// call in each arm and the name copy called out of line, where ours uses a single call site with a spilled byte and expands
// the copy in place.
// b10I (11-17) walk against retail, fast build on r841: 0x2ca284 is unaligned because the file is packed: the
// previous function 0x2ca244 ends exactly here (no padding, no fall-through) and 0x2ca4cd follows. Every field,
// offset, jcc sense and callee argument agrees statement by statement: the entry (0x2ca2af), the NONE and bit-21
// tests (0x2ca2b5-0x2ca2cf), the word NONE test (0x2ca2d5), the g_54e49c store from the re-read entry (0x2ca2fc) and
// from `saved` in both second-half arms (0x2ca41d, 0x2ca475), `selected` re-read into ESI (0x2ca400), `variant.name`
// as the copy source (0x2ca446) and the late `g_55c154` read for the failure call (0x2ca4b9): no behaviour or
// evaluation-order fix found, the rest is code generation. New two-arm forms, all the listed 174 (595 bytes,
// unbiased frame): a `goto fail` join for the 0x215f40 test; arms on entry->variant with no `selected` local; a
// `self = this` alias for the second half's member reads; `flag_c = true;` probes at the function top or the first
// half's top 191/192 (round 55's probe does not reproduce). In every two-arm body EBX takes `saved` (the constant 1
// before it) and `this` takes ESI or EDI, so `this` spills around the rep movsd, and each arm hoists `mov ebx,
// &g_54e4a0` even with two register uses; retail has `this` EBX, entry ESI, saved EDI and no hoist.
// m3 lane 5 r195 (fast with 0x13fac0/0x212bc0/0x238c69, all matched; one-load body 61, aligned 40; two load arms as control
// 174 at 595 bytes, aligned 78). Retail's selected arm pushes the 0x20 count ahead of its copy into g_54e4a0, as if the
// copy ran inside the request call's argument list, so that was tried on two arms with a same-file forceinline publish
// helper (stores the saved index, copies, returns the variant's address): the selected arm's file type taken from the
// helper's result, with the default-flag clear as a second helper on that result, 174 (same code as the control); the
// default arm's build call taking the helper's result too 174 (same code); that with a count named in the default arm
// for the copy and the request 179 (580 bytes, aligned 76: 0x13fac0 is then called as in retail); the flag cleared
// through the variant's own address 174 (same code). Every form keeps `mov ebp, esp` at +0x1. In our two-arm build
// `this` sits in EDI and is spilled round the copies while EBX holds the hoisted constant 1, then `saved`, then the
// g_54e4a0 address; retail has `this` in EBX, so nothing is left to hoist the address into. The controller mask named
// once at the top of the first half (one use of the constant 1 in place of three), on two arms, 176 (581 bytes, aligned
// 85): `this` still leaves EBX. Body unchanged.
// M3 lane 13 r111 (fast with 0x13fac0/0x212bc0/0x238c69, matched each time): two arms with a call each 174 (595 B,
// aligned 77); with a fresh local for the re-read index 174 (same code); testing and passing the entry's field directly
// 174 (same code); the arms the other way round 174 (aligned 111); two arms with the name length named once in the
// default arm 179 (580 B, aligned 75, 0x13fac0 called as retail). Reading: registers go ESI, EDI, EBX by priority (EBP is
// the frame pointer); in every two-arm build a hoisted constant takes EBX first (1, or 0 in the named length form),
// `saved` and the storage address follow it there and `this` is left in ESI or EDI with a spill round each copy, which
// also costs the biased frame; retail hoists neither constant because `this` holds EBX from the first instruction, as
// this one-call body does.
// M3 lane 5 r212 (fast with 0x13fac0/0x212bc0/0x238c69/0x2ba9f4, all MATCH; trials only, restored): base = two load arms +
// 0x238c69 as (controller, mode, type, name, maximum_count) at its definition, both declarations and both calls + a count named
// in the default arm (round 189's recipe) 183 (575 B: `this` ESI and spilled, EBX zero, then saved, then the hoisted variant
// address); with `flag_c = true;` after the selected re-read 175 (582 B); the selected arm's copy as memcpy 183 (same code);
// build_default declared (variant, type) everywhere (retail loads the type into EAX before pushing the address) 183 (same
// code); the selected arm's index store after the copy and flag clear 179 (580 B). Diagnostics (wrong values, reverted): the
// selected arm's file type from the local copy instead of the global 62 (584 B, aligned 12; `this` EBX and retail's layout
// but for the default arm's EAX copy of the address); no build_default call 181; no flag clear 189; the request name from the
// local copy 176. The second use of the variant's address in the selected arm (copy destination plus file-type argument)
// makes the constant a register candidate that outranks `this`; retail keeps every use an immediate (the same hoist is open
// in 0x22d503's family). Body unchanged.
// M3 lane 7 r189 (fast with 0x13fac0/0x212bc0/0x238c69/0x238c21/0x2ca244/0x2ba9f4, all MATCH in every trial; control 61,
// nothing kept). What fixes each remaining piece is now known but for one register fight. (1) Retail's argument order
// for 0x238c69, controller first (definition, both declarations, three calls): alone 76 (574 B, re-measured), and on two load
// arms it gives retail's `push 0x20` ahead of the selected arm's copy and the whole controller read in the shared call tail,
// 167 (590 B). (2) The name copy stays out of line as retail's ESI/ECX/EDI call when its source is not a foldable local
// address: the second half as one inlined helper taking the caller's variant by pointer 179 (580 B), the same helper with its
// own variant and name locals 174 (595 B, copy expanded again); two arms with the copy made inside the name argument of the
// selected arm's request (an inlined helper returning the name) 174 (same code as plain two arms: the early `push 0x20` is
// push scheduling, as the first half's `push 0x2baae7` ahead of its copy, not an argument-order effect). (3) Two arms +
// controller-first order + a count named once for the copy and the request 183 (575 B): every row is then retail's but for
// `this` (ours ESI and spilled, retail EBX), `saved` (ours EBX, retail EDI) and the g_54e4a0 address held in EBX where retail
// uses immediates. Diagnostics on plain two arms: without the selected arm's variant copy `this` takes EBX, entry ESI and
// saved EDI as retail (87, 580 B, unbiased frame); without the default arm's copy `this` takes ESI (117): the hoisted
// g_54e4a0 address outranks `this` for EBX once it has a sixth use (first half 1, default arm 3, selected arm 2), and retail
// hoists it nowhere, not even into EAX between the default arm's copy and the builder's push. On form (3): the game type
// read into a local ahead of the default arm's copy 183 (569 B: `this` ESI unspilled, frame 0x250, address still in EBX);
// 0x1489b5's parameters the other way round (retail loads its EAX argument before it pushes the address) 61 on main's body
// and 167 on two arms with the 0x238c69 order (the same code each, not kept); the permuter on form (3) (600 s, annealed,
// one job) 175 -> 171 only through a volatile store and swapped 0x148aa3 arguments (not applied). Next: a natural form that
// takes one use of the g_54e4a0 address away or adds one `this` use in the second half; then forms (1) to (3) apply.
// M3 lane 10 r128 (fast with 0x13fac0, 0x212bc0, 0x238c69, 0x2ba9f4, 0x1489b5, 0x149f88 and 0x216a50, all MATCH each time;
// one-load body 61, aligned 40, register-masked aligned 44 of 173). Two load arms 174 (595 bytes) [78, 68] as listed; with a
// read of `this` in the block after the NONE test (diagnostic: a volatile local set from user_flags) 189 (602 bytes)
// [57, 56], `this` in EBX, the entry in ESI and `saved` in EDI as retail has them; the same read written as a self
// assignment of flag_c 174 (it is removed: same code as the plain two arms). The second half moved into a same-file
// inline helper taking the list pointer (so the two halves hold separate copies of it; diagnostic) 440 at 312 bytes (it
// stays a call); force-inlined 174 (595) [78, 68] (same code: the copy merges back into `this`). On two arms with
// 0x238c69's parameters as (controller, mode, type, name, maximum_count) (0x238c69 and 0x2ba9f4 still MATCH): 167 (590)
// [70, 62]; with the top read as well 182 (597) [43, 50]; that with 0x1489b5's parameters swapped to (variant, type)
// (0x1489b5 and 0x149f88 still MATCH) 182, the same code, so the builder's order is not what puts retail's game-type
// load ahead of its address push; with a named count for the copy and the request as well 168 at 584 bytes [34, 37]:
// then the whole second half is retail's two arms (0x13fac0 called with ECX, EDI and ESI, the count reused from ESI, the
// shared request tail with the controller loaded last) and three things are left: the top read itself, the frame (ours
// `mov ebp, esp`, retail biased by 0x70, so every frame offset differs) and the variant's address, which ours loads once
// per arm into EAX for the copy and the calls where retail writes the immediate each time. What gives `this` its weight
// in retail without that read is still not found. Body unchanged.
// M3 lane 2 r114 (fast with 0x13fac0/0x212bc0/0x238c69/0x2ca244, all MATCH; control 61): retail's two load arms
// (`if (selected == NONE) { if (load(saved)) {...} } else if (load(selected)) {...}`) re-measured 174 (595 B); in it the
// constant 1 sits in EBX in the first half, `saved` and the &g_54e4a0 address in the second, and `this` takes EDI and is
// spilled around the `rep movsd` copies. On those two arms: the bit test spelled as a mask `(entry->variant & 0x200000)
// != 0` (diagnostic: no `test al, 1` use of the constant) 184 (597 B: EBX is then pushed late and unused in the first
// half, but `this` still takes EDI, so the constant is not what evicts it: `this` outranks `saved` in every two-arm
// form, where retail gives `saved` EDI and `this` EBX); a variant local of its own for the second half 174; `saved` as
// a dword 174; `saved` as a const local 174; `saved` read through a const reference in both arms 174 (all the same code).
// M3 lane 2 r120 (fast with 0x13fac0/0x212bc0/0x238c69, all MATCH; control 61, aligned/register-masked unmatched lines
// 25/24): two load arms re-measured 174 (595 B; 68/47); on the one-load body the default arm's destination named once
// (`word *name = g_54e4a0.name;` for the copy and the request) 88 (562 B; 19/17): 0x13fac0 is then called out of line with
// retail's exact sequence (`push 0x20; pop esi; lea ecx, <source>; mov edi, <destination>; call; push esi; push edi`), the
// length falls because the arms stay merged; one name for both arms' requests 88 and the load index ternary passed straight
// 88 (same code); two arms with the named destination 179 (580 B; 66/41: `this` ESI with a spill, EBX the constant 0, then
// `saved`, then &g_54e4a0), with the count named too 179, with the name at the second half's top 179 (same code). Body
// unchanged.
// M3 lane 4 r233 (h2m fast), at 61: two load arms re-measured 174 (595 B; there EBX holds the constant 1 through the first
// half, the bit test, the flag_c store, the three controller masks and the dialog's 1, then `saved`, then the variant's
// address, while `this` takes EDI and is spilled); two arms with all three copies as memcpy (0x2c4e9c's spelling) 174; two
// arms ending in one shared request call with a mode local and a goto to the failure call (diagnostic) 92 (578 B); one load
// with the create-default test straight after the load and the index store and copy in each arm 167 (576 B); that with the
// ternary in the load's argument and `selected == NONE` tested again 173 (567 B); one load with `selected` set to `saved`
// when it is NONE 76 (577 B).
// Whole index-and-variant publication for edit/creation/both 161/194/203. Decode into
// the publication record with whole or member writes 175/91, separate load arms 106/203,
// and shared record across edit and creation 174. NOT kept: even the 91 form grows the
// frame to 0x384 and loses retail’s EBP bias.
// M3 lane 4 r236 (fast with 0x13fac0/0x212bc0/0x238c69/0x2ca244, all MATCH; control 61): two load arms re-measured 174
// (595 B: EBX takes the constant 1 in the first half, then `saved`, then &g_54e4a0; `this` in EDI); on them the copy's count
// written as the name array's element count 174, both counts that way 174, the name pointer and count named once for the
// copy and the 0x238c69 call 179 (580 B); the one-load body with both named 88 (562 B, the copy out of line as retail).
// M3 lane 15 r120 (fast with 0x13fac0/0x212bc0/0x238c69, all MATCH; control 61): the selection as an if/else setting
// create_default true/false and the source index 69 (581 B, one call, the flag still spilled); the second half's head as
// the matched sibling 0x2c5897 writes it (`if (function_215f40(...) && (saved = function_212380(...)) != NONE)`) with two
// load arms 174 (595 B, the listed two-arm code); that flag diamond with the create-default test straight after the load
// and the index store and copy in each arm 128 (581 B: no threading, and the arms' identical leading stores are hoisted
// back above the test); the sibling's `&&` head on the one-load body 61 (same code); `if (selected == NONE ? load(saved) :
// load(selected))` with the request mode chosen per arm and one shared 0x238c69 call 130 (549 B).
// M3 lane 5 r224 (h2m fast with 0x13fac0/0x212bc0/0x238c69/0x2ba9f4, all matched; control 61): lane 7 r189's form (3) rebuilt
// 183 (575 B: `this` ESI spilled round each copy, the entry EDI, EBX a hoisted zero in the first half, then saved, then
// the variant address per arm). On it: the failure call at each failure point (early returns) 183 (same code, tail-merged);
// the count and destination named once at the second half's top for both requests 183; the game type read once into a
// local for the three calls 189; the selected arm first 183; the file type named in each arm before its request 183.
// M3 lane 13 r137 (h2m fast with 0x1489b5, 0x149f88, 0x238c69, 0x2ba9f4, 0x13fac0, all MATCH; control 61): 0x238c69 as
// (controller, mode, type, name, maximum_count) on this body 76 (574 B); 0x1489b5 as (variant, engine type), the order
// both retail callers' setup shows (the type is computed before the variant is pushed), 61 (same code here; kept: it
// lets 0x149f88 match without its reference to the engine type); two load arms with both orders and a named count 183
// (575 B: the default arm now loads the type before the push as retail, but `saved` and then &g_54e4a0 still take EBX
// and `this` spills); that with the s_screen_parameters local at function scope 183; one load call per arm into a
// shared `loaded` result, then the two arms 132 (547 B: the two loads merge into one call). Diagnostic on the two-arm
// form (wrong value, reverted): the selected arm's type taken from `variant` 62, `this` EBX, the selected arm exact,
// and the default arm still caches &g_54e4a0 in EAX for the copy and the build-default push where retail pushes
// immediates.
// M3 lane 7 r211 (h2m fast with 0x13fac0, 0x212bc0, 0x238c69, 0x1489b5, all MATCH; control 61): kept, the selected arm's
// flag clear as `g_54e4a0.flags &= ~1` (byte-identical to the byte-array member access it replaces). Two load arms on
// main's 0x238c69 order with the default arm's count named once 179 (580 B: a plain EBP frame, the zero in EBX, `this` in
// ESI and spilled); with the selected arm first 178; that with the new flag clear 178; one named count for the copy and
// both requests 179.
// M3 lane 16 r180 (H2M_FAST with 0x13fac0, MATCH; control 61, aligned 40): two load arms re-measured 174 (595 B, aligned
// 78). On the one-load body: the create-default flag `bool const` 61 (same code); the source index started from the entry's
// variant and replaced by `saved` under `if (create_default)` 76 (577 B); the variant copy ahead of the index store 174
// (581 B, first +0x7: the frame flips); the copy's count as the name array's element count 61 (same code); the load
// result held in a named bool 61 (same code). Body unchanged.
// M3 lane 12 r181 (H2M_FAST with 0x13fac0/0x212bc0/0x238c69, all MATCH; control 61): two load arms re-measured 174
// (595 B: `this` EDI from the first instruction, `saved` EBX, then the hoisted variant address in EBX); on them `saved`
// declared at the function's top, at the second half's top or ahead of the entry 174/174/174 (same code: declaration
// order does not break the `this`/`saved` contest); the game type read once into a local for the second half's three
// calls 160 (586 B, aligned 80); the first flag read once into a local for its two tests 187 (594 B); both 176 (585 B,
// retail's length, aligned 70; `this` still EDI); the game-type local on the one-load body 159 (572 B).
// M3 lane 7 r224 (fast screen with 0x13fac0, 0x212bc0, 0x238c69, 0x2ba9f4, 0x1489b5, 0x2ca244, all MATCH each run; control
// 61). Rebuilt: two load arms 174 (595 B), with 0x238c69 as (controller, mode, type, name, maximum_count) 167 (590 B),
// with a count named in the default arm as well (lane 7 r189's form 3) 183 (575 B). The allocator's ranking on these
// forms, read for the first time: every use of the variant's address (each copy's destination, the build-default
// argument, the two file-type arguments) is one candidate; on form 3 it has five uses over the two arms and ranks
// 104 against `this` at 63, so it takes EBX first and `this` is split round the copies; on this one-load body `this`
// ranks 72 and the candidate gets no register, but a second pass then gives its copy-to-push stretch EAX (the cached
// address of the default arm). Form 3 with the selected arm's file type read from the local copy (diagnostic, a wrong
// value) 62 at 584 B: `this` 84 against the candidate's 72, every row retail's but that EAX cache. On that
// diagnostic, one forced allocator decision (not source), the candidate cut ahead of its second use, the
// build-default push, gives 15: retail's default arm. So retail's compile does not count a copy's destination as a
// use of the address candidate: without those uses the candidate has three uses, ranks below `this`, and no stretch
// between two calls holds two of them, which is retail's code in both arms. Source forms on the diagnostic, none
// moving the cache: the default arm on a plain global of its own 62; its copy as memcpy 62; its copy into
// `variant_bytes` 62 (same code each); the game type read into a local ahead of the index store 173 (576 B, the
// address then in EBX); the index store after the copy 172 (587 B). On form 3: the default arm's copy as memcpy 183;
// the selected arm's default flag cleared in the local ahead of the copy 183; one named name pointer for the copy
// and both requests 183. Processor-target flags on the file (/G5, /G6, /G7; the one compiler-setting diagnostic) 61
// each, the same code. Body unchanged. Next: a copy whose destination the compiler does not see as a use of
// &g_54e4a0 (no spelling of the assignment, memcpy or the destination tried so far does that); then form 3 applies.
// M3 lane 6 r240 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69, 0x2ba9f4, 0x1489b5 and 0x2ca244, all MATCH each run; control
// 61, aligned 31). Re-measured: two load arms 174 (595 B, aligned 73); with the count named in the default arm 179 (580 B,
// aligned 72: the second half is then retail's row for row but for the variant address held in EBX at all five uses,
// `this` in ESI with a spill, and the controller read ahead of the file-type call); 0x238c69 as (controller, mode, type,
// name, maximum_count) on this body 76, on two arms 167 (590 B), on two arms with the named count 183 (575 B). The
// index and the variant are already members of one global aggregate here, so writing both arms through that aggregate is
// the same code (174). Allocator ranking on the named-count form, as lane 7 r224 read it: the variant address 104 (five
// references in the two arms), `this` 63, the entry 61, `saved` 35; a zero constant takes EBX through the first half.
// Body unchanged.
// B517 split loads: private template 181, private selected edit 179, separate edit/creation workspaces
// with shared copy destination 173, failure-first with copy destination 188 or private template 178,
// eligibility disjunction with copy destination 179, separate dispatch returns with copy destination 179,
// common screen dispatch with private template 196. NOT kept: receiver allocation and frame layout differ.
// M3 lane 12 r187 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69 and 0x2ca244, all MATCH; control 61, aligned 25; body
// unchanged). Aimed at lane 7 r224's reading (retail does not count a copy's destination as a use of the variant's
// address): on this one-load body the second half's copy as memcpy into `variant_bytes`, as `*(&record.variant) =
// variant`, through a named pointer or a reference to the whole record for the index and the copy, and as memcpy
// through a cast of the byte array 61 each (the same code: the address is still loaded once into EAX for the copy and
// the build-default push); the copy ahead of the index store 174 (581 B, the frame flips). Retail's selected arm shows
// the same thing without any call between the two uses (`mov edi, 0x54e4a0` for the copy, then `mov eax, 0x54e4a0` for
// the file type, 0x2ca482 and 0x2ca492), a pair this build always joins in one register, so in retail's compile the
// copy's destination and the argument are not one address value.
// Keyboard mode produced by the two successful decodes. Guarded assignments or
// conditional results give long 167/173, short 172/179, word 172/179, enum 167/173.
// NOT kept: the frame loses its 0x70 bias and the score rises.
// M3 lane GB r10 (2026-11-25, 17 source trials + 3 diagnostics, fast control 61 at 579/585 B; 0x13fac0/0x212bc0/0x238c69/0x2ba9f4/0x1489b5/0x2ca244 MATCH):
// On form 3 (two load arms + `0x238c69(controller, mode, type, name, maximum_count)` + `long maximum_count = 0x20`, base 183):
// declaring `s_game_variant variant;` separately per half (first half + second half) or per block (first half + each second-half arm)
// recovers retail's `lea ebp, [esp - 0x70]` frame bias on a two-arm body for the first time (177 each, 580 B, frame 0x254, mk 33->25;
// on one-load body 61, same code); sole exit (`if (*item != NONE)` + `bool ok`) 183, second half in `else` 183, `s_game_variant *dst`
// 183, per-arm `ctrl` 183, `name` before `variant` 183, `parameters` at top 183, `name` in second half 183 (all same code);
// `do/while(false)` error-break 191, `goto error` 191, `entry->value2 == NONE` first 184, `g_54e49c = saved` hoisted above arms 186.
// On one-load body with controller-first `0x238c69`: + named dest `variant_name` 92 (557 B, biased 0x250, `this` EBX),
// + shared `mode` call 90 (559 B), + per-arm copy/named count 189 (554 B, unbiased 0x254).
// Diagnostics (reverted): `/O1 /Gr` (no `/Oi`) on form 3 183 (breaks 0x2ca244); splitting `g_54e49c`/`g_54e4a0` and spelling the
// second-half copies + `flags &= ~1` as `(&g_54e49c + 1)` on form 3 gives 65 (580 B, unbiased 0x250, `this` EBX, default arm exact),
// and with per-half `variant` (`2scope` or `3scope`) hits exact byte MATCH (0, 585/585 B) in both fast and full checks (default-arm
// copy only 24 at 582 B, selected-arm copy+flags only 63 at 583 B), proving 100% of the gap is the `&g_54e4a0` CSE hoist; NOT kept
// because LTCG places separate `g_54e49c` (`0x9f9db8`) and `g_54e4a0` (`0x9fa4d0`) 0x718 bytes apart in `.bss`, so `(&g_54e49c + 1)`
// would corrupt adjacent globals at runtime. Body unchanged.
// M3 lane 5 r251 (fast with 0x13fac0, 0x212bc0, 0x238c69 and 0x2ca244, all MATCH each run; control 61). On the two load
// arms (re-measured 174 at 595 B), the copy destination spelled three new ways, all 174 (same code: the variant address is
// still one value in EBX): the index and the copy through a pointer to the whole record; the copy into
// `*(s_game_variant *)(&g_54e49c + 1)` with both names still members of the one record (it folds to the same address,
// unlike lane GB r10's two-global form); the copy as memcpy into `variant_bytes`. The second half's variant declared in
// the second half and the first half's in its own arm 172 (600 B, first +0x7); that with one named count for the name
// copy and both requests 173 (585 B, retail's length; EBX still holds the address, `this` in ESI and spilled). Reading:
// retail calls the name copy (0x13fac0) out of line in the default arm; this build expands it on every form above.
// M3 lane 12 r196 (fast screen with 0x13fac0, 0x212bc0, 0x238c69 and 0x2ca244, all MATCH each run; control 61; body
// unchanged). Re-measured: two load arms with memcpy copies 174, with a named count as well 179, one load with memcpy and
// a named count 88. New: the variant declared once per half (in the first half's arm and at the second half's top) with
// two load arms and the default arm's destination named once for the copy and the request 173 (585 B, retail's length,
// first +0x7); that per-half variant on the one-load body with the named destination 88 (562 B: 0x13fac0 is called out
// of line, the arms stay merged).
// M3 lane 14 r164 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69, 0x238c21, 0x2ba9f4 and 0x2ca244, all MATCH; control 61).
// The index and the variant as two separate globals (header and definition): the one-load body 61 (same code), and the
// matched 0x2c5897 then stores the index after its `pop ecx` (2); on the separate globals, two load arms with the
// variant declared per half, a named count shared by the name copy and the request (0x13fac0 then out of line) and
// plain aggregate copies 173 (585 B, retail's length); with 0x238c69 taking the controller first as its sibling
// 0x238c21 does (the controller then loads in the merged tail as retail) 177 (580 B); memcpy copies there 177.
// Allocator reading on the 173 form: the variant address is one constant candidate with five references (copy, build,
// type in the default arm; copy, type in the selected arm), priority 104 against 84 for the piece of `this` that spans
// the arms, so it takes EBX and `this` spills; a forced-ranking search that drops it under 84 gives 58, but the copy and
// the next use in each arm still share one scratch register (`mov eax, address; mov edi, eax`) where retail loads the
// address again at each use, so retail's copy destination is not the same address value as the arguments. On main's
// one-load body, the variant declared per half with 0x238c69 controller-first 76 (574 B). Body unchanged.
// Decode and publish returning the edited variant scored 235/233 for shared/split loads. Returning the
// source name scored 220/225, and the split Boolean form scored 186. Inlined edited variant/source
// name/Boolean scored 179/179/174. Both pointer results kept the name-copy call with this in ESI and a 0x254 frame.
// Name generation and save returning the index scored 226/239 for shared/split loads. The channel request
// constructor and build method with shared decode/Boolean helper/direct split/split with named count scored
// 76/187/174/177. Private decoded records for the existing/default edit scored 62/235, and inlining the
// existing/default/both preparations scored 179/181/174. Outlining the existing edit kept the biased
// 0x250 frame but added a call in the selected arm.
// M3 lane 12 r209 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69 and 0x2ca244, all MATCH each run; control 61; one-load
// body): the source index set by an `if` after starting from `selected` 62; the choice written in the load call's
// argument with no source-index local 61 (same code); `saved` declared at the function's top 61 (same code);
// `create_default` started false and set with the source index under `if (selected == NONE)` 62; the index store and
// the variant copy written in each arm with the one load 167 (576 B, first +0x1: the frame flips as in the two-arm
// forms). Retail's default arm calls 0x13fac0 out of line (count 0x20 in ESI, reused with EDI for the request) where
// our link expands it at the same nesting depth, the calibration case other functions show.
// M3 lane 12 r211 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69 and 0x2ca244, all MATCH each run; control 61): two load
// arms re-measured 174 (595 B). Allocator reading on it: the variant-address constant is referenced only in the two
// success blocks (default arm 12 x 6 candidates = 72, selected arm 8 x 4 = 32, total 104) and is coloured ahead of every
// variable, into EBX (the only register free across the copies), so `this` ranks 48 and takes EDI; the same holds with
// the default arm's count named (0x13fac0 then out of line): 104 against `this` 63. On this one-load body `this` ranks 72
// and takes EBX, the address 28 (EAX). Forms: a named `s_game_variant *edited = &g_54e4a0;` in each arm 179 (580 B); one
// success block after `create_default ? load(saved) : load(selected)` 178 (574 B); two arms with the variant declared
// per half 174 (595 B) or in each second-half arm 172 (600 B). Diagnostic: two arms on a file-local copy of the storage
// record 174 (where the record is defined does not move the hoist). Body unchanged.
// M3 lane 13 r181 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244, 0x2ba9f4 and 0x1489b5, all MATCH each run; control
// 61), aimed at r189's open question (one more use of `this` in the second half): the failure report written at each
// failure with its own return (it reads user_flags each time; the copies merge again): on this one-load body 74 (570 B);
// with two load arms 166 (587 B, `mov ebp, esp` frame and `this` in EDI with a spill, as the plain two arms); with the
// variant declared per half 166; that with the default arm's count named for the copy and the request 188 (572 B); two
// arms with the named count alone 188. Body unchanged.
// M3 lane 14 r183 (fast screen with 0x13fac0, 0x212bc0, 0x238c69 and 0x2ca244, all MATCH each run; control 61). Aimed at
// lane GB r10's finding (the copy's destination must not be the same address value as the arguments): the storage
// record's byte-array overlay dropped so the variant is a plain member, on this body 61 (same code) and on two load
// arms 174; two load arms with each copy written through a reference local bound to the stored variant 174; with each
// copy through a same-file inline helper taking the destination and source pointers 174, as `__forceinline` 174 (the
// same code each: the destination folds back to the one address value, which still takes EBX). Body unchanged.
// Lane 6 r273 (not kept): a byte match came only with a static constant pointer to g_54e4a0 standing in for
// the global at each use, a steering form, together with the controller-first order for 0x238c69 and one
// 0x212bc0 call in each second-half arm; with the global named directly that shape does not match. Body unchanged.
// M3 lane 16 r221 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244, 0x2ba9f4 and 0x1489b5, all MATCH each run; control
// 61). Two load arms re-measured 174 (595 B). Allocator ledger on them: the variant's address 104 (default arm 12 x 6,
// selected arm 8 x 4), `this` 84 (94 from its references, minus 10 over six blocks where it is live and unused); a
// forced-ranking search gives 104 for either flip and nothing more from one decision. Diagnostic (reverted): an accessor
// returning the variant's address, defined in the storage's own file and inlined at link time, at every second-half use
// 179 (580 B: link-time inlining still folds the address into one value early, unlike the static constant pointer).
// Forms: two load arms with the variant declared per arm and the game type and controller index read once into locals
// 164 (582 B); that with a named count for the name copy and the default request 189 (567 B); with the selected arm
// first 164; with memcpy copies 164; the one-load body with those two locals and the named count 184 (551 B). Body
// unchanged.
// M3 lane 6 r277 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244 and 0x2ba9f4, all MATCH each run; control 61).
// Allocator ledger on two load arms with the default arm's count named (179, 580 B): the variant's address 104 (the
// default arm's success block 12 x 6 candidates, the selected arm's 8 x 4) against `this` 63 (73 from its references,
// minus 10 over six blocks where it is live and unused; the default arm's game-type read sits on a second `this` web),
// so the address takes EBX and `this` moves to ESI with a spill; no single reference change closes a 41-point gap.
// Forms on that body: the edited variant bound to a reference local in each arm 179 (580 B); each load result named and
// read through a const reference 164 (582 B), that with 0x238c69 taking the controller first (definition, both
// declarations, the three calls) 167 (577 B). On the one-load body: the load result through a const reference 175
// (580 B); the default choice read through a const reference 61 (same code). Earlier, not kept: two load arms with one
// shared request after them (a mode local), each load failure reported in its arm, measured 92 (578 B), and 52 (583 B,
// retail's frame) only with the variant declared in each half (a declaration moved into the branches). Body unchanged.
// M3 lane 15 r179 (H2M_FAST; control 61, two load arms 174 at 595 B). Allocator ledger re-read on two load arms: the
// variant's address is one constant candidate at 104 (default-arm success block 72, selected arm 32) against `this` at 48
// (58 from references, minus 10 over six blocks where it is live and unused), so the address keeps EBX. Forms: the two
// halves in the other order (the second half under `selected == NONE || flag && bit 21`, the first after it) 61 on the
// one-load body and 174 on two arms (same code each); on two arms, the re-read index as a fresh `existing` local 174 (same
// code), each arm's variant copy ahead of its index store 195 (600 B), the controller index read once at the second
// half's top for 0x212380 and both requests 174 (589 B), one exit with a `published` flag set in each arm and the failure
// call under `if (!published)` 174 (same code), the game type bound to a `long const &` for its three uses 174 (same
// code). Retail never forms a register candidate for &g_54e4a0 (an immediate at every use). Body unchanged.
// M3 lane 1 r201 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244 and 0x2ba9f4, all MATCH each run; control 61).
// Two load arms with one shared request after them (a `mode` local), each failing load reporting and returning,
// re-measured 92 (578 B, +0x1: `this` stays in EBX, the frame is unbiased, the copy's address sits in EAX for the copy
// and the next use, the name copy is expanded). On it: a named count shared by the copy and the request 110 (567 B);
// the file type taken in each arm into a `type` local for the shared request 162 (587 B); the edited name pointer named
// once for the copy and the request 110 (567 B); 0x238c69 taking the controller first (definition, both declarations,
// the three calls) 91 (578 B), that with the named count 110 (567 B). Two load arms each with its own request and an
// `else` failure call 174 (595 B). Compile-only diagnostics (no link; they reproduce both the frame and the address hoist):
// the frame keeps its 0x70 bias while the 304-byte variant local has six references or fewer and drops to `mov ebp, esp`
// at seven (one more 0x19a728 call on main's body flips it; one fewer variant use on the two-arm body restores it; added
// uses of the name buffer or of the parameters move nothing). Retail's two-arm shape has eight uses (three in the first
// half, five in the second), so its bias says the two halves had separate variant locals. The variant's address is still
// one hoisted value for the copy and the builder under a local const pointer, an inline accessor, a file-level reference,
// a file-level const pointer to the whole record, a local record pointer, memcpy into the variant or its byte view, and the
// byte view passed to the builder; only a const pointer to the variant itself with static storage (file level or in the
// arm) leaves an immediate at each use. Body unchanged.
// M3 lane 7 r266 (fast screens with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244, 0x2ba9f4, 0x1489b5, 0x216a50; control 61).
// Ledger on two load arms with a variant local per half (172, 600 B): the variant's address is a constant candidate at
// 104 (three references in the default arm's success block, the copy among them, 3 x 4 x six candidates = 72; the
// selected arm 32) against `this` at 84, so the address takes EBX and `this` goes to EDI with a spill; a forced-ranking
// search that ranks the address below `this` gives 77 (frame unchanged). Diagnostics: the default arm without its copy
// into g_54e4a0 drops the address to 80, under `this`; the index stored to a separate global leaves it at 104. Forms:
// 0x238c69 taking the controller first on this body 76 (574 B, as before), on two arms 165 (595 B, ledger unchanged);
// the selected arm's copy through the record's byte view 172 (the constant follows the address, not the spelling); the
// default arm's name pointer named once for the copy and the request 173 (585 B), with the controller first 177
// (580 B); two arms with a request in each and early-return failures 172 (600 B). Re-measured in a full build: two
// load arms with one shared request after them (a `mode` local), each failing load reporting and returning, the variant
// declared in each half, 52 (583 B, retail's frame; 0x238c69 and 0x2ba9f4 MATCH). In that build 0x238c69, 0x1489b5
// and 0x13fac0 are expanded in place where retail calls all three, so retail's request was one call per arm that the
// optimizer merged, not one shared call. On it, the edited name pointer named once 73 (572 B). Not kept (a declaration
// moved into the branches, and no match). Body unchanged.
// Publishing the dialog selection once, with a fresh item read after a failed decode,
// gives 114. Handling decode failure first gives 167. Selecting callback and channel
// together gives 121, or 142 with the request builder. Separate default and existing
// decodes give 175 with the common selection store, 178 with failure first, 163 with
// the shared callback dispatch, and 172 with the request builder. These four lose the
// biased frame. Sending both missing and failed items directly to the dialog gives 164.
// The default decision still spans the shared decode. An optional source name gives
// 86, a name supplied by the default decode 181, an optional template record 85,
// and a selected list entry 74. A common request using the optional name gives 99
// after one decode or 177 after split decodes. Choosing the name after publication
// gives 80, and passing the successful handle and name to publication gives 108.
// M3 lane 15 r191 (fast screens with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244 and 0x2ba9f4, all MATCH each run; control 61,
// aligned 45), aimed at the frame: a second variant local for the second half declared at the function's top (not in
// the halves). Two load arms with one shared request after them (a `mode` local) and that local 93 (578 B, first
// difference +0x1, aligned 62), with the local declared after the name buffer 93 (same code); the same arms with one
// variant local re-measured 92 (578 B, aligned 61); two load arms each with its own request and that local 174
// (595 B, aligned 83); this one-load body with that local 99 (574 B, first difference +0x1, aligned 61). The frame
// is unbiased in all five: two function-scope locals do not share storage, so only locals scoped to the halves give
// retail's bias back (the 52 of round 266, a moved declaration). Body unchanged.
// M3 lane GA r67 (fast screens with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244, 0x2ba9f4, 0x1489b5, 0x216a50, 0x19a728,
// 0x2c9ddb and 0x2cad45, all MATCH each run; control 61 at 579/585 B, aligned 38, masked 36; 12 real trials, body
// unchanged). Single-exit `if (*item != NONE)` + `if/else` with per-half variant and named `max_len = 0x20` 174 (585 B,
// aligned 62); three separate per-load `s_game_variant` locals 180 (580 B, unbiased frame); sibling `0x2c5897`'s `&&`
// chain + `memcpy` + `else` 174 on two arms and 61 on main's one-load body (same code); named `max_len = 0x20` on
// main's one-load body 88 (562 B, aligned 29: keeps `0x13fac0` out of line); `/O1 /Ob1 /Oi /Gr` flag test 61 on
// one-load, 173 on two arms + `max_len` (585 B), 172 on two arms plain (600 B), 52 on F52 shared-request (583 B,
// aligned 29, masked 27: `/Ob1` does not stop `0x13fac0` from inlining because the callee is `/O2`); F52 + `max_len`
// 73 (572 B, aligned 22, masked 25: `this` stays in EBX, `0x13fac0` stays out of line, biased frame holds, and the
// selected arm uses immediates, but the default arm still CSEs `&g_54e4a0` into EAX between `rep movsd` and `push`,
// 8 B vs retail's 10 B); `#pragma inline_depth(0)` around the function 173 on two arms and 73 on F52 (same code).
// Verified 0 pointers to 0x54e49c/0x54e4a0/0x54e4a4 exist in retail `.rdata`/`.data`.
// M3 lane GA r70 (fast screens with the same ten peers, all MATCH each run; control 61 at 579/585 B, al 82, mk 36;
// 20 compiled real trials, body unchanged). On the two-arm per-half `variant` + `max_len` shape (173 at 585 B, biased
// frame, `this` evicted from EBX by `&g_54e4a0`): `publish_edited_variant` inline helper 173, inline reference getter
// `s_game_variant &` 173, struct `assign` wrapper using `memcpy` 173, `memcpy` into `variant_bytes` 173,
// `s_variant_item const &` 173 (all identical code: address still hoists to EBX); `memmove` copies 188 (604 B);
// non-type template pointer slot `template <s_54e49c *>` stays out-of-line under `/O1` 171 (600 B, `this` in EBX);
// function-local `static s_game_variant &` adds a once-init guard 218 (640 B, `this` in EBX). On `F52 + max_len` (73
// at 572 B, biased frame, `this` in EBX, mk 25): `publish_edited_variant`, inline ref getter, `variant_bytes` arg to
// `build_default`, struct `assign` wrapper, and shared `max_len` 73 each (same code: default arm still CSEs `&g_54e4a0`
// into EAX); copy before index store 76 (576 B); selected arm first 72 (al 93, mk 43); `memmove` in default arm 172
// (574 B, evicts `this`); function-local `static &` 199 (626 B). On main's one-load body: per-half `variant` 61 (same
// code).
// M3 lane 7 r272 (fast screens with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244 and 0x2ba9f4, all MATCH each run; control 61,
// round 266's two-load shared-request body re-measured 52 at 583 B, aligned 30). On that body: the edited record named
// once through a local pointer for the copy, the default build, the name copy, the flag and the request 73 (572 B, the
// same code as the named count: the name copy is called, the address still goes to EAX in the default arm); one request
// per arm 172 (600 B); the mode local initialised to 7 with only the default arm assigning 5 73 (594 B); the mode
// chosen in the call by `selected == NONE ? 5 : 7` 77 (594 B); the default arm requesting and returning on its own with
// the shared request taking 7 172 (600 B). Retail's aligned rows show one request per arm with 0x20 held in ESI for
// the name copy and the default request, and the record's address pushed as an immediate. Body unchanged.
// M3 lane 2 r195 (fast screens with 0x13fac0, 0x212bc0, 0x238c69 and 0x2ca244, all MATCH each run; control 61).
// Re-measured: two load arms 174 (595 B), with the default arm's count named 179 (580 B). Diagnostic (reverted): size
// optimisation off for the function 456 on this body, 467 on the named-count two-arm body. Forms on the one-load body:
// the load index taken from the entry's field in the ternary 61, the field read for both the test and the ternary
// with no `selected` store 61, the default arm returning on its own with the existing arm unbraced after it 61, the
// index chosen by an `if` assignment after a `selected` start 62, a fresh const local for the entry's index 61 (all
// the same code but the one-row `if` schedule). Body unchanged.
// M3 lane GB r72 (fast screens with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244, 0x2ba9f4, 0x1489b5, 0x216a50, 0x19a728,
// 0x2c9ddb and 0x2cad45, all MATCH each run; control 61 at 579/585 B, al 45, mk 49; 14 real trials, body unchanged).
// On main's one-load body: shared `mode = 7` / `5` local 88 (560 B), `create_default ? 5 : 7` in shared call 82 (566 B),
// per-half `variant` + shared `mode` 90 (559 B), re-testing `selected == NONE` without `create_default`/`source_index`
// 77 (574 B), re-reading `entry->variant` at both sites 154 (577 B), ternary of two `0x212bc0` calls without
// `create_default` 110 (569 B, +0x1), inverted `!function_212bc0` early error return 61 (same code), union-split copy
// through `variant_bytes` with calls on `g_54e4a0` 61 (same code), 3-caller inline `s_game_variant &` index setter 61
// (same code), selected arm first (`if (!create_default)`) 60 (579 B, al 61, mk 59: -1, worse structure). On the
// two-arm per-half `variant` + `max_len` shape: union-split copy 173, 3-caller inline ref setter 173, inverted load
// failure early returns 173 (all 585 B, identical `&g_54e4a0` hoist). On F52 with 3-caller inline ref setter 52 (583 B,
// same as plain F52). Every distinct spelling of the same `g_54e49c_storage` global still folds to one `&g_54e4a0`
// constant before CSE.
// M3 lane 2 r197 (h2m fast with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244, 0x2ba9f4, 0x1489b5 and 0x216a50, all MATCH; control
// 61; the fast check warns that callee 0x19a728 builds differently on the reduced image). Second half as two load arms,
// each failing load reporting and returning, with a named `name_length = 0x20` for the name copy and the request (the
// copy then stays a call, as in retail): one shared request through a `mode` local, the variant still declared at the
// top, 110 (567 B, frame bias lost); with a variant declared in each half 73 (572 B, re-measured: the mode is pushed
// ahead of the shared tail and popped, where retail pushes every argument in each arm and shares only the controller
// load and the call); a request in each arm with a variant in each half 173 (585 B, retail's length and tail merge,
// re-measured), with the named length only in the default arm 173, with the selected arm first 172. In the 173 form the
// allocator ranks the edited record's address (five references in the default arm's success blocks) at 104 above
// `this` at 69, and only EBX is free across that range, so the address takes EBX. Body unchanged.
// M3 lane 6 r294 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244, 0x2ba9f4, 0x1489b5 and 0x216a50, all MATCH each
// run; control 61 at 579 B, aligned 40, masked 44). Round 273's matching two-arm shape without its file-level constant
// pointer (variant per half, the copy's count named, 0x238c69 taking the controller first in its definition, both
// declarations and all three calls) with the edited variant named directly 177 (580 B, aligned 62, masked 40); through a
// reference local bound to it at the second half's top 177 (same code); with the default arm's index and variant
// stored as the storage record's members 177 (same code). On this one-load body, the controller-first order alone 76
// (574 B, aligned 34, masked 39); that with the default arm's count named for the copy and the request 92 (557 B, aligned
// 24, masked 23: the copy is called as in retail). Body unchanged; only the constant pointer stops the edited variant's
// address from taking EBX.
// M3 lane 13 r202 (H2M_FAST with 0x13fac0, 0x212bc0, 0x238c69, 0x2ca244, 0x2ba9f4, 0x1489b5 and 0x216a50, all MATCH each
// run; control 61). Two load arms, the default arm first, the variant declared in each half and the count named once
// for the copy and both requests: `long const` count 172 (600 B); a plain `long` count 173 (585 B, retail's length); the
// count as the name array's element count 172 (600 B); the edited name pointer named once for the copy and both
// requests 173 (585 B); the game type read into a local at the default arm's top, ahead of the stores, 161 (594 B). The
// variant's address is held in EBX in each. Body unchanged.
// @retail 0x2ca284
void c_class_2c9e69::handle_item(s_controller_reference **controller, long *item)
{
	if (*item == NONE) return;

	s_variant_item *entry = &((s_variant_item *)data->data)[*item & 0xffff];
	s_game_variant variant;
	byte name[0x100];
	long selected = entry->variant;
	if (selected != NONE && !(flag_a && (bool)(((dword)entry->variant >> 21) & 1)))
	{
		if (entry->value2 != NONE)
		{
			if (function_212bc0(selected, &variant))
			{
				s_screen_parameters parameters;
				if (flag_a)
				{
					g_54e49c = entry->variant;
					g_54e4a0 = variant;
					parameters.field_c = 0;
					function_149f49((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index,
						3, 4, (long)function_2baae7);
					parameters.load(&parameters);
				}
				else if (flag_b)
				{
					parameters.field_c = 0;
					function_149f49((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index,
						5, 4, (long)function_2bb31d);
					parameters.load(&parameters);
				}
				else
				{
					function_19a728(&variant);
					get_screen()->start_animation(3);
				}
				return;
			}
			flag_c = true;
			g_50933c = entry->variant;
		}
		else g_50933c = selected;
		dialog_choice_show(1, 0x79, 4, 1 << (*controller)->controller_index, function_2cb001, 0, 0);
		return;
	}
	g_55c154 = 0;
	if (function_215f40(game_type, name))
	{
		long saved = function_212380(game_type, (*controller)->controller_index, name);
		if (saved != NONE)
		{
			selected = entry->variant;
			bool create_default = selected == NONE;
			long source_index = create_default ? saved : selected;
			if (function_212bc0(source_index, &variant))
			{
				g_54e49c = saved;
				g_54e4a0 = variant;
				if (create_default)
				{
					ui_game_variant_build_default(&g_54e4a0, game_type);
					unicode_string_copy(g_54e4a0.name, variant.name, 0x20);
					function_238c69(5, saved_game_file_type_from_variant(&g_54e4a0),
						g_54e4a0.name, 0x20, (*controller)->controller_index);
				}
				else
				{
					g_54e4a0.flags &= ~1;
					function_238c69(7, saved_game_file_type_from_variant(&g_54e4a0),
						g_54e4a0.name, 0x20, (*controller)->controller_index);
				}
				return;
			}
		}
	}
	function_148aa3(g_55c154, user_flags);
}


/* the custom game profile screen (vtable 0x45d6f8) */
class c_custom_game_profile_screen : public c_screen_with_menu
{
public:
	c_custom_game_profile_screen(long screen_id, long a, long b, word user_flags);

	virtual void v3();
	virtual void v17();
	__declspec(noinline) void update_variant_info();
	virtual screen_load_proc get_load_proc();

	c_class_2c9e69 list;
	long game_type;
	bool flag_a;
	bool flag_b;
};

c_class_1473c9 *__stdcall function_2ca4cd(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca525(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca580(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca5d8(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca630(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca68b(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca6e3(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca73b(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca796(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca7ee(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca846(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca8a1(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca8f9(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca951(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca9ac(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2caa04(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2caa5c(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2caab7(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2cab0f(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2cab67(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2cabc2(s_screen_parameters *parameters);

// @retail 0x2c9ddb
c_custom_game_profile_screen::c_custom_game_profile_screen(long screen_id, long a, long b, word user_flags) :
	c_screen_with_menu(screen_id, a, b, user_flags, &list),
	list(user_flags),
	game_type(1),
	flag_a(false),
	flag_b(false)
{
}

// @retail 0x2c9e26
void c_custom_game_profile_screen::v17()
{
	list.game_type = game_type;
	list.flag_a = flag_a;
	list.flag_b = flag_b;
}

// @retail 0x2c9e4b deleting c_custom_game_profile_screen
// @retail 0x2c9e9f destructor c_custom_game_profile_screen
// @retail 0x2c9f55 deleting c_class_2c9e69
// @retail 0x2c9e69 destructor c_class_2c9e69

// @retail 0x2c9eb4
c_class_2c9e69::c_class_2c9e69(word user_flags) :
	c_class_1474e8(user_flags),
	game_type(1),
	value49a0(NONE),
	value49a4(NONE),
	flag_a(false),
	flag_b(false),
	flag_c(false),
	handler(this, (list_item_method)&c_class_2c9e69::handle_item)
{
	data = user_interface_data_new("custom game profile list", 0x1066, sizeof(s_variant_item));
	function_16b790(data);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c9f73
void c_class_2c9e69::v1()
{
	fill_and_select_first();
	function_148a58();
	((c_widget *)this)->c_widget::v9();
	if (!flag_a && !flag_b)
	{
		select_last_variant();
	}
}

// @retail 0x2c9fa2
void c_class_2c9e69::select_last_variant()
{
	byte buffer[0x130];
	long variant = function_120e70(buffer);

	if (variant != NONE)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (function_2b2327(&iterator))
		{
			if (((s_variant_item *)iterator.item)->variant == variant)
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

/* shows the item's variant name */
// @retail 0x2c9ff4
void c_class_2c9e69::v20(c_class_1a2c81 *item, long unused)
{
	long datum = ((c_class_14750b *)item)->value70;
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)item->find_child(6, 0, false);
	c_class_1a2c81 *icon = item->find_child(8, 2, false);

	if (datum != NONE)
	{
		s_variant_item *entry = &((s_variant_item *)data->data)[datum & 0xffff];

		if (entry->variant == NONE)
		{
			if (text)
			{
				text->function_253b1a(0x120001db);
			}
			if (icon)
			{
				icon->value6e = false;
			}
		}
		else
		{
			if (text)
			{
				word name[0x80];

				function_215b50(entry->variant, name);
				text->function_22f52e()->set_text(name);
			}
			if (icon)
			{
				icon->value6e = false;
			}
		}
	}
}

// @retail 0x2ca091
void c_class_2c9e69::v3()
{
	if (value49a4 != NONE && g_54e49c == NONE || flag_c && g_50933c == NONE)
	{
		fill_and_keep_focus();
		flag_c = false;
	}
	value49a4 = g_54e49c;
	((c_widget *)this)->c_widget::v11();
}

// @retail 0x2ca225
void c_class_2c9e69::fill_and_select_first()
{
	fill();
	select_datum(record_pool_next_used(data, NONE));
}

// @retail 0x2ca244
void c_class_2c9e69::fill_and_keep_focus()
{
	long index = get_focused_datum() & 0xffff;

	fill();
	if (index < 0)
	{
		index = 0;
	}
	else if (index > data->actual_count - 1)
	{
		index = data->actual_count - 1;
	}
	select_datum(index_to_datum_index(data, index));
}

// @retail 0x2cac1a
screen_load_proc c_custom_game_profile_screen::get_load_proc()
{
    if (game_type != 1) {
        if (game_type != 2) {
            if (game_type > 4) {
                if (game_type != 5) {
                    if (game_type > 7) {
                        if (game_type != 8) {
                            if (flag_a) return function_2cab0f;
                            if (flag_b) return function_2cabc2;
                            return function_2cab67;
                        } else {
                            if (flag_a) return function_2caa04;
                            if (flag_b) return function_2caab7;
                            return function_2caa5c;
                        }
                    } else {
                        if (flag_a) return function_2ca8f9;
                        if (flag_b) return function_2ca9ac;
                        return function_2ca951;
                    }
                } else {
                    if (flag_a) return function_2ca7ee;
                    if (flag_b) return function_2ca8a1;
                    return function_2ca846;
                }
            } else {
                if (flag_a) return function_2ca6e3;
                if (flag_b) return function_2ca796;
                return function_2ca73b;
            }
        } else {
            if (flag_a) return function_2ca5d8;
            if (flag_b) return function_2ca68b;
            return function_2ca630;
        }
    } else {
        if (flag_a) return function_2ca4cd;
        if (flag_b) return function_2ca580;
        return function_2ca525;
    }
}

/* the create functions: the screen for one game type */

// @retail 0x2ca4cd
c_class_1473c9 *__stdcall function_2ca4cd(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 1;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca525
c_class_1473c9 *__stdcall function_2ca525(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 1;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca580
c_class_1473c9 *__stdcall function_2ca580(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 1;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca5d8
c_class_1473c9 *__stdcall function_2ca5d8(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 2;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca630
c_class_1473c9 *__stdcall function_2ca630(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 2;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca68b
c_class_1473c9 *__stdcall function_2ca68b(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 2;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca6e3
c_class_1473c9 *__stdcall function_2ca6e3(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 4;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca73b
c_class_1473c9 *__stdcall function_2ca73b(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 4;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca796
c_class_1473c9 *__stdcall function_2ca796(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 4;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca7ee
c_class_1473c9 *__stdcall function_2ca7ee(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 5;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca846
c_class_1473c9 *__stdcall function_2ca846(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 5;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca8a1
c_class_1473c9 *__stdcall function_2ca8a1(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 5;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca8f9
c_class_1473c9 *__stdcall function_2ca8f9(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 7;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca951
c_class_1473c9 *__stdcall function_2ca951(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 7;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca9ac
c_class_1473c9 *__stdcall function_2ca9ac(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 7;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2caa04
c_class_1473c9 *__stdcall function_2caa04(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 8;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2caa5c
c_class_1473c9 *__stdcall function_2caa5c(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 8;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2caab7
c_class_1473c9 *__stdcall function_2caab7(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 8;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2cab0f
c_class_1473c9 *__stdcall function_2cab0f(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 9;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2cab67
c_class_1473c9 *__stdcall function_2cab67(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 9;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2cabc2
c_class_1473c9 *__stdcall function_2cabc2(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 9;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}


#include <string.h>
#include "unknown_19d220.h"
void __stdcall function_215900(long controller, long type, word *capacity, long *indices, bool include_cached);
bool function_212bc0(long file_index, s_game_variant *variant);
long function_19fd00(long index);
void function_24c0c4(c_widget *widget);

// @retail 0x2ca0d9
void c_class_2c9e69::fill()
{
    long indices[0x1065];
    word count = 0x1065;
    function_215900(get_controller_index(), game_type, &count, indices, true);
    record_pool_release_all(data);
    memset(variants, 0xff, sizeof(variants));
    if (flag_a)
    {
        long index = record_pool_allocate(data);
        s_variant_item *item = &((s_variant_item *)data->data)[index & 0xffff];
        item->variant = NONE;
        item->value2 = 0;
        item->string_handle = 0x1b000289;
    }
    long i = 0;
    long limit = count < 0x1065 ? count : 0x1065;
    for (; i < limit; ++i)
    {
        long index = record_pool_allocate(data);
        s_variant_item *item = &((s_variant_item *)data->data)[index & 0xffff];
        long file_index = indices[i];
        item->value2 = 0;
        item->variant = file_index;
        item->string_handle = 0x0400021c;
        s_game_variant variant;
        if (function_212bc0(indices[i], &variant) && (bool)(((dword)indices[i] >> 21) & 1))
        {
            char value = *((char *)&variant + 3);
            long clamped = value < 0 ? 0 : (value > 100 ? 100 : value);
            if (clamped == value)
                item->string_handle = function_19fd00(value);
        }
        variants[i] = index;
    }
    function_24c0c4((c_widget *)this);
}

void __stdcall function_148b27(long index);

// @retail 0x2cb001
bool __stdcall function_2cb001(long unused)
{
    /* retail keeps the unused argument, so it returns with ret 4 */
    long const *unused_reference = &unused;
    (void)unused_reference;
    function_148b27(g_50933c);
    g_50933c = NONE;
    return true;
}

void function_253af2(c_class_1a2c81 *widget, word *string);
void __stdcall function_253b65(c_class_1a2c81 *widget, long string_handle);
struct s_widget_view_2b0a;
void function_2b0a14(s_widget_view_2b0a *widget, short frame);

// @retail 0x2caf0f
void c_custom_game_profile_screen::update_variant_info()
{
    long selected = list.get_focused_datum();
    s_record_pool *data = list.data;
    if (selected != NONE && data)
    {
        s_variant_item *entry = &((s_variant_item *)data->data)[selected & 0xffff];
        if (entry)
        {
            c_class_1a2c81 *saved = find_child(6, 6, false);
            c_class_1a2c81 *bitmap = find_child(8, 2, false);
            c_class_1a2c81 *name = find_child(6, 3, false);
            c_class_1a2c81 *description = find_child(6, 4, false);
            bool is_saved = false;
            if (entry->variant != NONE && (bool)(((dword)entry->variant >> 21) & 1))
                is_saved = true;
            if (saved) saved->value6e = is_saved;
            if (bitmap) bitmap->value6e = false;
            if (name)
            {
                if (entry->variant == NONE)
                    function_253b65(name, 0x120001db);
                else
                {
                    word text[128];
                    function_215b50(entry->variant, text);
                    function_253af2(name, text);
                }
            }
            if (description) function_253b65(description, entry->string_handle);
        }
    }
}

// @retail 0x2cad45
void c_custom_game_profile_screen::v3()
{
    c_text_widget_45a5e0 *title = (c_text_widget_45a5e0 *)find_child(6, 2, false);
    c_text_widget_45a5e0 *help = (c_text_widget_45a5e0 *)find_child(6, 5, false);
    c_class_1a2c81 *bitmap = find_child(8, 4, false);
    if (title) title->value6e = true;
    if (help) help->value6e = true;
    if (bitmap) bitmap->value6e = true;
    switch (game_type)
    {
    case 8:
        if (title) title->function_253b1a(0x180001ce);
        if (help) help->function_253b1a(0x110001d8);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 7);
        break;
    case 7:
        if (title) title->function_253b1a(0x210001cd);
        if (help) help->function_253b1a(0x1a0001d7);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 6);
        break;
    case 1:
        if (title) title->function_253b1a(0x170001c7);
        if (help) help->function_253b1a(0x100001d1);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 0);
        break;
    case 4:
        if (title) title->function_253b1a(0x180001ca);
        if (help) help->function_253b1a(0x110001d4);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 3);
        break;
    case 2:
        if (title) title->function_253b1a(0x210001c8);
        if (help) help->function_253b1a(0x1a0001d2);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 1);
        break;
    case 3:
    case 5:
    case 6:
        if (title) title->function_253b1a(0x1b0001cb);
        if (help) help->function_253b1a(0x140001d5);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 4);
        break;
    case 9:
        if (title) title->function_253b1a(0x1c0001cf);
        if (help) help->function_253b1a(0x150001d9);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 8);
        break;
    }
    update_variant_info();
    c_class_1a2c81::v3();
}
