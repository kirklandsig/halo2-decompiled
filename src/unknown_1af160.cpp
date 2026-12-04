#include "unknown_11c920.h"
#include "ai_actor.h"
#include "props.h"
#include "unknown_0259a0.h"
#include "unknown_2626b0.h"

// @flags /O2 /arch:SSE /Gr

#include "unknown_1af160.h"

struct s_1f4a20_entry;
struct s_1f4a20_source;
void *function_1e4be0(long arg_0);
bool __stdcall function_1ac610(long arg_0, point3f const *arg_1, s_object_marker *arg_2, short *arg_3);
bool function_1f4a20(s_1f4a20_entry const *arg_2, long arg_0, s_reference arg_1, s_1f4a20_source const *arg_8,
    bool arg_3, s_type_c3b527 *arg_4, vector3f *arg_5, signed char *arg_6, bool *arg_7);
bool function_1af530(long arg_0, long *arg_1, long *arg_2);
void function_265c30(long arg_0, long arg_1, bool arg_2);

// score 12 (was 12): the actor and its offset exchange stack homes, as do the node and completion byte.
// Earlier: the three dword homes rotated against retail's (ours: flag,
// temp, actor, result; retail: actor, temp, result, flag); this round's source
// permuter (19 tries, 670 s) found no lower form of that order.
// Earlier: the frame homes for the actor, the result and the completion flag
// still rotate against retail's (ours: flag, temp, actor, result; retail: actor,
// temp, result, flag) although each of the four locals is read the same number of
// times; this round's trials in this file and the source permuter found no lower
// form of that order.
// Earlier: actor/source/completion homes rotate +0x2c/+0x30/+0x24 versus
// +0x24/+0x2c/+0x30. The frame and native conversion agree.
// Earlier layout/conversion observations and trials: the locals sat eight bytes lower, so the
// retail rounds the delay with its own fld/fistp straight into the long that
// the locals sit at stack addresses eight bytes lower than retail's, so the
// values handed to the calls are taken from the wrong slots, and retail converts the scaled delay
// inline (fld, fistp into local_13's dead slot, mov dx) where ours calls real_to_long.
// `static __forceinline long real_to_long(real value);` declared here gives retail's code
// instruction for instruction (44, all frame offsets: ours pairs the fistp temp with the actor
// offset's slot, so local_16 needs its own and the lower slots move by 4; retail also has local_13
// below local_4 and local_2 below local_14). With it: local_16 before local_17 46; local_13
// declared at the top 44; the product passed straight to the conversion 44; names swapped 44
// (names do not order this frame); a separate local for 0x1af530's unused output 44 (67 without).
// the 0x163c frame agrees, but scalar stack homes and the conversion
// helper boundary differ from retail.
// Round 197 fast trials (unchanged reduced preview 207; full 36): Native reference member
// comparisons, short-circuit/bitwise tests x aggregate/member copy x original/forced-inline
// conversion 279, 275, 348, 350, 346, 353, 402, 405.
// Round 77 (plain checks): forceinline conversion declaration 44 (retail's inline fld/fistp; only
// frame slots then differ: retail pairs the offset temporary with local_16 and local_13 with the
// conversion result, and orders local_1, local_14, local_2 at the top); with 0x1af530's second
// output in its own block local 44; local_14 renamed 44 (names move nothing); with the +0x14
// result field read once 46; the separate output local alone 67.
// Round 16 (plain, all with the forceinline declaration): the frame is one dword larger than
// retail's: retail packs the fistp temporary, 0x261280's long output and 0x1af530's output into
// one slot and the 0x262b40 result into the actor offset's; ours packs the fistp temporary and a
// separate 0x1af530 output into the actor offset's slot and gives the 0x262b40 result its own.
// The conversion result in a named long 44; the separate output declared before the real 44;
// the bool for 0x1f4a20 declared at the top 44; the long and bool outputs of 0x261280 declared
// the other way round 44; 0x261280's outputs scoped to a block ending after 0x2626b0 (the empty
// result branch returning early) 206.
// retail rounds the delay with its own fld/fistp straight into the long that
// also takes 0x261280's count output and 0x1af530's second output (the matched 0x1bd230 writes the
// same random-delay rounding in its body); the real_to_long helper's separate result cannot share
// that home. Left: three dword homes rotate (the actor spill, ours 0x2c / retail 0x24; the
// 0x25d690 result spill, 0x30 / 0x2c; the 0x261280 bool output, 0x24 / 0x30): retail sorts the
// bool output last, ours first, probably because it reaches the stubbed 0x260670 (BLOCKED-BY
// 0x260670, whose real body is disabled in the held src/unknown_261280.cpp).
// Tried: `static __forceinline long real_to_long(real value);` 44 (retail's fld/fistp, but the
// helper's result shares the actor offset's home, so every small slot moves): with local_16
// before local_17 46; local_13 declared at the top 44; the product passed straight to the
// conversion 44; names swapped 44; a separate local for 0x1af530's unused output 44 (67 without);
// local_14 renamed 44; the +0x14 result field read once 46. Native reference member comparisons,
// short-circuit/bitwise tests x aggregate/member copy x original/forced-inline conversion 279,
// 275, 348, 350, 346, 353, 402, 405 (fast). `local_13 = real_to_long(...)` with the forceinline
// helper 148 (981 bytes), without it 133; the 0x261280 outputs in a block closing after the
// 0x2626b0 call (equal case returning early) 206. Round 41: the in-body fld/fistp into a
// block-scoped long 44 (as the forceinline helper); into local_13 9 (kept). On that form: the bool
// output declared first 9; it renamed 9 (names do not order these homes); the existing actor and
// prop-node getters 9 (identical code, kept); the 0x262b40 result declared before its flag 13;
// a separate long for 0x1af530's second output 45.
// Round 204 (all-image fast): completion initialized 205; chained false outputs 13;
// acceptance producer 174; const source 9; guarded two-use key 9; complete role names 9;
// role names/completion initialized 205; role names/guarded key 9. Original body restored.
// a separate long for 0x1af530's second output 45. Round 43: descriptive names for the actor,
// location and flag 9; the 0x2626b0 call's test nested or as `!(a || b)` 9/9; the flag declared
// after the actor 9; the outputs declared before the scratch buffer 9. A no-/GL /FAs build orders
// these homes by weighted use count (names and declaration places never move them). Diagnostic,
// reverted: 0x2605d0 not passing the flag pointer on to the stubbed 0x260670 gives 36 with the
// flag's home moved, so the homes follow what LTCG knows of that callee chain (BLOCKED-BY 0x260670).
// Round 86 (all-image fast): call-only and two-use Boolean output pointers 9/9; one-element
// Boolean output array 9; count/Boolean declarations swapped 9; derived record declared before
// the node 9; search result declared before the outputs 9; node and derived declarations before
// the actor 9; const actor pointer 9. Every form has identical differences; original restored.
// Round 114 (lane 6): the 0x260670 stub writing its flag output first, as the disabled body does,
// 9 (plain; its callers unchanged), so a written output alone does not move the homes; 0x1f4a20's
// bool output declared at function scope 209 (975 bytes); the actor local for the equal-arm
// unknown040 store 256 (955 bytes); a fresh actor lookup for the unknown4ae store 176 (985 bytes);
// the prop position pointer named once for 0x1ac610 and 0x210ac0 227. Original body restored.
// Round 54 (lane 10, plain; fast is unusable here, control 209): result declared first 187; both
// 0x1f4a20 flags declared before the 0x262b40 result 9 (same code); the five cleared flags as one
// chained assignment 13; the result declared right before the search-result test 58; the 0x1af530
// range output declared at the top of the found branch 9 (same code).
// Round 51 (m3 lane 14, plain; fast control 209): the reference copy declared after the 0x1e4be0 result
// 14 (the field read moves after the call; homes unchanged); confirmations of earlier forms: the bool
// output declared first 9, both 0x261280 outputs declared at the top 9. Retail calls 0x25d690 twice as
// ours does. Still BLOCKED-BY 0x260670: its real body is disabled in src/unknown_261280.cpp (held).
// Round 96 (plain): second source result assigned to the existing pointer 9; second position expression
// direct 9; equal-case actor lookup assigned to the existing actor pointer 9; search result assignment
// rather than copy initialization 9; saved reference assignment 9; Boolean output explicit predicate 169;
// source pointer declaration split 9; actor pointer declaration split 9. Original body restored.
// Round 162 (lane 4, plain; fast control 209): the three homes rotate because the bool output sorts with the
// address-taken locals in ours and with the spilled pointers in retail. The output as long, byte or char with a cast
// at the call 179/169/169; a named copy of it for 0x2626b0 9; a bare scope around the three outputs 57, around the bool
// alone 9. Still BLOCKED-BY 0x260670 (its stub keeps the bool's address escaped).
// Round 148 (m3 lane 5, fast with 0x1b0540's chain in the list; other lists read 210): no longer blocked: 0x260670's real body is in src/unknown_260670.cpp, 12: two home
// pairs swapped against retail (actor pointer with the actor offset, the prop node with the bool output), where the stub gave 9 with three rotated. The 0x1e4be0 result declared
// apart from its call 12; the second 0x25d690 result passed straight 12; the five cleared flags written `false` 12; the outputs bool first 12; a named copy of the bool 12.
// Round 150 (m3 lane 6, plain): the two swapped pairs are ties on reference count (actor pointer 4 against the offset temp's
// shared slot 4; prop node 2 against the bool output 2). Names, re-checked once for this two-pair state: the bool output to sort
// first 12, the prop node to sort last 12, the actor to sort last or first 12/12, all three 12 (same code). Weight forms: the second
// 0x25d690 call on a fresh prop node lookup 87 (1002 bytes), the range test on a fresh lookup 236 (998 bytes), the equal-arm flag
// test on a fresh actor lookup 61, the prop index named for its two uses 256. A one-file harness with the callee files and the
// ballast is not exact (275, 959 bytes). Open lead: pointer-typed outputs on 0x2605d0/0x260670 need a prototype edit in held
// src/unknown_261280.cpp.
// Round 139 (m3 lane 8): `--fast 0x1af160 0x1e1f20` reads the true 12 (without 0x1e1f20 it reads 210). In both swapped
// pairs ours gives the lower home to the one referenced first in code (the offset temp before the actor, the node before
// the bool output) and retail to the other. Names do not move them (descriptive or one-letter, four locals renamed: 12).
// The 0x262b40 result declared at the function's top 12; the equal-arm test inverted 29; the result flag declared first
// 187; the 0x261280 outputs declared before the entry 12; 0x1af530's real output declared at the top 12; the two
// 0x1f4a20 flags declared the other way round 12. Original body restored.
// Round 143 (m3 lane 8, fast with 0x1e1f20, control 12): stack variables moved to function scope, to test whether the tied
// home order follows the frame's variable set: the 0x1af530 real output, the distance vector, the rounding input real,
// the two 0x1f4a20 flags, the 0x1e1f20 result: 12 each (identical code). The bool output's home follows its callee chain
// (round 43's diagnostic), and 0x260670 on that chain is still 700 differences and 71 bytes long, so what LTCG knows of
// it is not retail's: a lead, likely BLOCKED-BY 0x260670 until that body matches (round 148 enabled it, still unmatched).
// Round 182 (m3 lane 4, fast with 0x1e1f20, control 12; masked aligned 12: only the two swapped home pairs, the actor
// against the offset temp's slot shared with the 0x262b40 result, and the prop node against the bool output): the
// 0x265c30 call's prop index through a fresh actor lookup 77 (984 bytes; the frame shrinks), the search record as
// `= {0}` for its memset 231 (978 bytes), the saved reference copy declared const 12, the repeated found test held
// in one named bool 177. No untried natural form left in this body: the levers are 0x260670 (src/unknown_260670.cpp,
// another lane's file this round) and the held src/unknown_261280.cpp prototypes. Still BLOCKED-BY 0x260670.
// Round 116 (m3 lane 12): no trial. Both swapped pairs are use-count ties in retail too (the actor spill and the offset
// slot four references each, the prop node and the bool output two each), and every natural use-count change is listed
// above with its score. The levers left are outside this body: 0x260670 (score 440 at 3097 bytes against 3077) and the
// output prototypes in the held src/unknown_261280.cpp.
// Round 177 (m3 lane 6, `--fast 0x1af160 0x1e1f20`): the 0x261280 bool output initialised false 201 (979 bytes); its long
// output initialised 0 235 (980 bytes); the 0x262b40 result as a const pointer 12; the 0x1e4be0 result kept `void *` 12; the
// prop node as a const pointer 12. A compile-only lab is not faithful here (without LTCG the offset stays in EBP).
// M3 lane 14 r97 (`--fast 0x1af160 0x1e1f20`, control 12): the equal-arm store through the array-index actor getter
// 12 (same code); the prop node through the existing prop_ref_get as `s_prop_datum *` with its two casts dropped 12 (same
// code, not kept); the node getter's body written out 12 (diagnostic: inline return temporaries do not order the tie); the
// top actor through the array-index getter 12 (diagnostic, same code); no asm (a plain cast and the helper call) 135
// (diagnostic: the actor then takes retail's 0x24 but the offset moves to 0x20). The permuter cannot search this
// function: its reduced image scores 209 even with 0x1e1f20 as context.
// m3 lane 14 r99 (`--fast 0x1af160 0x1e1f20`, control 12): the definition range test written `node < limit` 12 (same
// code); the squared-distance test written `limit * limit > length` 30; the 0x1af530 range test written `call < output`
// 12 (same code); the equal-arm store's actor lookup written as the getter's expression 12 (same code: the inline getter's
// temporary does not order the offset's home); the 0x1e4be0 result as `dword const *` 12 (same code). 0x260670 on the
// bool output's chain is still 440 at 3097 bytes against 3077.
// m3 lane 5 r188 (`--fast 0x1af160 0x1e1f20`, control 12; ours homes the actor offset 0x24 / actor 0x28 / node 0x30 /
// bool output 0x34, retail 0x28 / 0x24 / 0x34 / 0x30): the equal arm's result flag cleared before the actor store 12
// (same code); the marker pointer as a NULL default and an if 236 (982 bytes); the two opening tests nested 12 (same
// code); the definition's range field named once for its three uses 65; the 0x265c30 flag declared inside the found
// test 19. Body unchanged.
// m3 lane 15 r93 (`--fast 0x1af160 0x1e1f20`, control 12; the same two swapped home pairs): the equal arm's two clears as one
// chained `local_5 = actor_get(arg_0)->unknown040 = false;` 12 (same code); the saved-reference test with the macro's operands
// swapped 13; the 0x261280 outputs declared bool before long, all three ahead of the scratch buffer 12 (same code); the search's
// +0x59 flag as a ternary on the 0x1e4be0 result 222; the search's +0x698 bool stored before the +0x69a short 14. Still the
// homes tie (0x260670, ours, is 440 at 3097 bytes against 3077, on the bool output's chain). Body unchanged.
// m3 lane 13 r103 (`--fast 0x1af160 0x1e1f20`, control 12; reference bindings as in the contributor's slot forms, each
// match-only): the prop node bound by reference for its two later uses 12; the bool output bound by reference for the
// 0x2626b0 argument 12; the bool output's address in a pointer local for the 0x261280 call 12; the actor bound by reference
// for the node lookup 12 (all the same code); re-measured on the real 0x260670 body, the three 0x261280 outputs declared at
// the function's top 12 (same code). 0x260670 (ours) is still 440 at 3097 bytes against 3077.
// m3 lane 15 r96 (`--fast 0x1af160 0x1e1f20`, control 12; the same two swapped home pairs): the node looked up through a
// fresh actor lookup 79; a block around the 0x261280 outputs and everything that uses them (ending before the scratch release)
// 44; the search record declared first in the function 12 (same code); the scratch buffer fetched before the search record's
// setup 249 (978 bytes); the 0x1ac610 short output array scoped to its call 12 (same code). Re-measured by mistake: the
// equal-arm flag test on a fresh actor lookup 61 (round 150). Body unchanged.
// m3 lane 9 r137 (`--fast 0x1af160 0x1e1f20`, control 12; masked 0: only the two swapped home pairs, the actor 0x28 / offset temp 0x24
// and the node 0x30 / bool output 0x34 against retail's 0x24 / 0x28 and 0x34 / 0x30): the 0x25d690 result as a const pointer 12; the
// search's +0x59 flag as an if/else 12; the 0x261280 result declared ahead of its outputs and assigned at the call 12 (all the same
// code); the scratch buffer fetched before the marker pointer is chosen 257 (978 bytes); the two 0x1f4a20 flags' declarations swapped
// around the 0x262b40 result 15. Each tied pair holds four and two slot references in both builds, so the order still looks like
// the allocator's tie-break; 0x260670 on the bool output's chain is still 440 at 3097 bytes against 3077.
// M3 lane 12 r139 (`--fast 0x1af160 0x1e1f20`, control 12): fresh actor lookups to give the actor fewer uses, none folding
// back (calls sit between): the saved reference copy 295 (990 bytes), the first test's +0x3c flag 297 (994 bytes), its
// unknown227 306 (1002 bytes), the first two together 306; the node looked up again after the first 0x25d690 call, its first
// lookup inline in that call's argument, 311 (1003 bytes). Body unchanged.
// M3 lane 7 r180 (`--fast 0x1af160 0x1e1f20`, control 12): 0x2605d0's and 0x260670's two integer outputs typed as pointers
// (`void *`, `long *`) at both definitions, every declaration and all twelve call lines, the casts dropped, 42 (the pairs stay
// swapped and the low slots 0x12-0x1c move, so retail's frame is the escaped-integer one; the other eleven callers stay
// MATCH; restored); the actor pointer const 12, the actor, node and 0x25d690 result const 12 (same code); the 0x262b40
// result's +0x14 field named for its two tests 14; the three 0x261280 outputs declared ahead of the scratch fetch 12.
// M3 lane 16 r141 (`--fast 0x1af160 0x1e1f20`, control 12): 1..8 dead initialised locals at the top 12 each; diagnostics in
// 0x260670 (reverted): its read of the flag output dropped 12, the flag pointer stored to a global 9 (the bool output then takes
// the lowest home; retail's 0x260670 reads and writes the flag as ours does, so the lever is elsewhere on that chain); the bool
// output passed as `local_14 != false` 172 (978 B); the definition range test with its operands swapped 12 (same code).
// M3 lane 13 r113 (`--fast 0x1af160 0x1e1f20`, control 12): the bool output alone in a block spanning its uses (the
// reference result declared outside) 12; the actor offset `(arg_0 & 0xffff) * size` as a named local at both actor lookups
// 12, renamed to sort last 12 (the CSE temporary's slot does not follow a user name); the three outputs in a block with
// the reference result outside 44; the node looked up through a fresh actor lookup ahead of the actor local 79; the
// equal arm's actor lookup through a named local 12 (same code).
// M3 lane 4 r220 (`--fast 0x1af160 0x1e1f20`, control 12; homes ours offset 0x24 / actor 0x28 / node 0x30 / bool output
// 0x34, retail actor 0x24 / offset 0x28 / bool output 0x30 / node 0x34): the bool output declared at the top with a const
// pointer to it passed to 0x261280 12; the two marker/short arrays declared ahead of the cleared flag 12, the short array
// ahead of the marker array 12; the 0x261280 result declared bare at the top and assigned at the call 12 (same code each);
// the bool output passed to 0x2626b0 as `local_14 != false` 172 (978 bytes). Re-measured: the three outputs declared at
// the top 12, the node pointer const 12. 0x260670 (ours, on the bool output's chain) is still 440 at 3097 bytes against
// 3077 (frame 0x8a8 against 0x8a0).
// M3 lane 13 r122 (`--fast 0x1af160 0x1e1f20`, control 12; merging same-role locals to change the frame's symbol set, the
// lever that fixed 0x12eb00's tied homes, each match-only): the second 0x25d690 result assigned to `local_2` (no `local_28`)
// 12; the 0x265c30 flag carried in `local_18` 12, in `local_17` 33; the 0x1e1f20 result carried in `local_13` 72 (978
// bytes); the rounding input sharing 0x1af530's real output (one real declared at the arm's top) 44. The pairs stay swapped.
// M3 lane 16 r147 (`--fast 0x1af160 0x1e1f20`, control 12): the delay rounding through a forceinline seconds-to-ticks
// helper (the tick-rate product and fld/fistp inside) assigned to the long output 134 (981 bytes), its result stored
// straight to the record's short 25 (the helper's result takes its own home); the 0x1e5280 completion flag declared
// inside its test 19 (its true store moves after the call); the rounding input declared at the top of the non-equal
// branch 12 (same code); the result flag declared after the 0x261280 call 62.
// M3 lane 6 r208 (`--fast 0x1af160 0x1e1f20`, control 12; reference bindings, each match-only): the 0x262b40 result's +0x14
// field bound by const reference for its two tests 12; the actor bound by const reference for the 0x265c30 prop index 12;
// the 0x262b40 result bound by const reference for the 0x210ac0 call 12; the long output bound by const reference for the
// 0x2626b0 call 12; the marker pointer bound by const reference for the 0x1f4a20 call 12. 0x260670 (ours, on the bool
// output's chain, in another lane's file this round) is still 440 at 3097 bytes against 3077.
// M3 lane 12 r154 (`--fast 0x1af160 0x1e1f20`, control 12; `const &` bindings, each match-only): the 0x262b40 result read
// through one for its two +0x14 tests and the 0x210ac0 argument 12; the prop node, the actor, both, and the 0x25d690 result
// each bound straight to its lookup's result (a hidden temporary) 12/12/12/12 (all the same code). 0x260670 is still 440.
// M3 lane 12 r157 (fast with 0x1e1f20, control 12; 0x260670's file was another lane's this round): the actor through a
// `const &` at its two late uses 12; a second actor pointer local for the three flag tests 12; the saved +0x418
// reference copy read ahead of the node lookup 27; the bool output declared at the top with its address named there 12;
// the result flag stored true again at the top of the non-equal arm 124 (978 bytes).
// M3 lane 15 r118 (fast with 0x1e1f20, MATCH; control 12): the bool output declared ahead of the entry aggregate and the
// long output 12; the rounding input declared at the function's top 12; the long output declared at the function's top
// 12; the bool output declared just before the scratch fetch 12; the short array declared ahead of the marker array 12
// (all the same code). Lead for next rounds: round 141's diagnostic (0x260670 storing the flag pointer to a global moved
// the bool output's home) is the callee-summary lever that matched 0x1c4c50 this round (a reference binding in its
// callee); 0x261280 already writes the flag directly, so look for how retail's 0x260670 lets the flag pointer escape.
// M3 lane 1 r137 (H2M_FAST with 0x1e1f20, control 12): the rounding through the existing `real_to_long` (slot_handler.h)
// stored straight to the record's short 25 (the helper's result takes its own home; retail's fistp writes the long output's
// home, so the asm form stays); `local_13 = real_to_long(local_20);` 134 (981 bytes); `local_13 = real_to_long(...)` on the
// product with no real local 134 (981 bytes); the rounding product written `field_2_3 * random` 12; the bool output through
// a `bool *const` local for the 0x261280 call and the 0x2626b0 argument 12 (both the same code).
// M3 lane 6 r211 (`--fast 0x1af160 0x1e1f20`, control 12): the rounding through the existing x87 rounding helper of
// slot_handler.h assigned to the long output 134 (981 bytes), stored straight to the record's short 25 (974 bytes, masked 0:
// the helper's own result takes a new home and the small cells rotate further); the asm block writing a fresh block-local
// long 25 (same layout as the helper); the saved reference copy declared const 12 (same code). On 0x260670's chain (with
// that function's five trials of this round: the sort scratch in its own block, the two flags in one declaration, the flags
// declared after the best score, the evaluator-loop flag declared at the top, a long sorted index) this function stays 12.
// M3 lane 15 r122 (fast with 0x1e1f20, control 12; the same two swapped home pairs): the 0x1e5280 record's +0xc range
// named once for its three uses 65; the squared distance as the vector's dot with itself 12 (same code); the 0x265c30
// flag declared inside the record test 19; the 0x1e5280 definition index named ahead of the call 12 (same code); the
// 0x2626b0 test written `!local_18 && !local_17` 15. Adding or dropping a symbol there leaves both pairs as they are.
// M3 lane 11 r140 (H2M_FAST with 0x1e1f20, MATCH; control 12): the homes now differ as two swapped pairs, actor/offset
// temporary at +0x24/+0x28 (retail +0x28/+0x24, the 0x262b40 result sharing the temporary's cell) and prop node/bool output
// at +0x30/+0x34 (retail +0x34/+0x30). The late actor flag clear re-fetched into the actor local 12; through a new const
// actor local 12; the actor and node locals `*const` 12; the actor local declared, then assigned 12; the bool output declared
// ahead of the long output 12 (all the same code). Diagnostics, reverted: the late clear through the actor local 257 (954 B);
// the rounding as a plain C cast (no asm block) 209, with both pairs still swapped, so the asm block does not order them.
// M3 lane 12 r161 (`--fast 0x1af160 0x1e1f20`, control 12; the frame slots: ours 0x24 the offset temporary shared with
// the 0x262b40 result and 0x28 the actor, retail the other way; ours 0x30 the prop node and 0x34 the bool output, retail
// the other way): the equal arm's lookup assigned back to the actor pointer 12 (same code: the lookup is CSE'd); the
// node looked up again into its pointer before the second 0x25d690 call 87 (1002 bytes); diagnostics, a folded redundant
// guard around the equal arm's store 12 and around the 0x265c30 call 12 (same code: the folded tests' frequency does not
// order these slots); the first reference test with its operands swapped 13. 0x260670 (ours) is still 440 at 3097 bytes
// against 3077 (frame 0x8a8 against 0x8a0).
// M3 lane 3 r288 (h2m fast with 0x1e1f20, MATCH; control 12): fresh actor lookups at one use each, to move the actor /
// offset tie: the late +0x4ae store 128 (984 bytes), the entry flag tests 301 (996 bytes), the saved +0x418 reference copy
// 295 (990 bytes); the not-found test as `!local_18 && !local_17` 15; the second 0x1f4a20 flag declared ahead of the
// 0x262b40 result 12 (same code).
// M3 lane 1 r145 (h2m fast with 0x1e1f20, MATCH; control 12): the search record's `type = 0` store after its memset
// dropped 233; the saved +0x418 reference copy read after the 0x1e4be0 call 17; the second 0x25d690 position passed
// straight to the difference (no point pointer local) 12 (same code); the result flag declared ahead of the cleared flag
// and its five clears 12 (same code); the marker pointer chosen right after the 0x1ac610 call, ahead of the search
// record, 181 (975 bytes).
// M3 lane 8 r216 (h2m fast with 0x1e1f20, MATCH; control 12): the 0x1f4a20 marker argument read back from the search
// record's +0x64 field instead of the marker local 210; the opening tests in the other order (unknown227 first) 16; the
// +0x4ae actor store ahead of the record's field_4 clear 14; the equal arm's field_6 store ahead of field_0 14; the saved
// +0x418 reference copied after the 0x1e4be0 call 17. Diagnostics (reverted): the bool output, the prop node and the actor
// renamed to sort first or last (five renames) 12 each, the same code: these homes are spill slots and one address-taken
// flag, not ordered by name.
// M3 lane 5 r227 (h2m fast with 0x1e1f20, MATCH; control 12; 0x260670's file is another lane's again): the equal arm as an
// early return (the scratch release and `return local_5` in that arm, the rest unindented) 196 (974 B, every small home
// moves); declared at function scope instead of in the not-equal arm, each alone: the 0x1f4a20 bool output 12, the
// 0x262b40 result 12, the 0x1e5280 record pointer with its flag 12, the 0x1f4a20 result flag 12 (all the same code).
// M3 lane 5 r229 (h2m fast with 0x1e1f20, MATCH; control 12): the 0x25d690 result held as a `point3f *` to its position
// for both uses 107; the 0x1e4be0 result typed `byte *` 12; the search flag as `local_4 != NULL && (*local_4 & 1) != 0` 12;
// the scratch buffer pointer declared at the function's top and assigned at its call 12; the marker pointer declared at
// the top and assigned where chosen 12 (same code each). A `dword` long output does not compile (`long *` outputs).
// M3 lane 13 r142 (h2m fast with 0x1e1f20, MATCH; control 12): aggregate declarations moved to the function's top to shift
// the small cells, each alone: the 0x261280 entry record 12, the search record (its memset left in place) 12, the short and
// marker arrays (short first) 12, the 0x1af530 real output 12, the distance vector 12 (all the same code: the two swapped
// pairs stay). Still BLOCKED-BY 0x260670 (on the bool output's callee chain, 440 at 3097 B).
// M3 lane 14 r142 (h2m fast with 0x1e1f20, MATCH each run; control 12): the node lookup through a second actor lookup (no
// call between, CSE'd) 79 (the prologue's loads reorder, both home pairs unchanged); the 0x265c30 prop index through a fresh
// actor lookup 77 (984 B); the node and 0x25d690 result pointers `*const` 12 (same code); the equal arm's unknown227 test
// through a fresh actor lookup 61; the rounding asm as two single-line statements 12 (same code). All restored.
// M3 lane 11 r154 (h2m fast with 0x1e1f20, MATCH; control 12): reading: both swapped pairs tie in reference count in
// both builds (actor 4 against offset-or-0x262b40-result 4, prop node 2 against bool output 2) and, with a branch
// halving the estimated frequency, in weight too (1.875 / 1.875, 1.125 / 1.125), and retail's branch structure in this
// function is ours branch for branch, so the tie is broken elsewhere. Tried: the 0x2626b0 test as `!(local_17 ||
// local_18)` 12 (same code); the equal arm's two arms the other way round (the unknown227 test positive) 29; the
// not-found arm's flag test in its own braces under a plain else 12 (same code); the 0x1f4a20 result tested negated with
// the arms swapped 21; the 0x262b40 result declared ahead of both 0x1f4a20 flags 15.
// M3 lane 13 r143 (h2m fast with 0x1e1f20, MATCH; control 12): the equal arm's clear looked up as `actor_get(arg_0 &
// 0xffff)` 12; the node's +0x28 range read into a named real for its test 12; the long and bool outputs declared ahead of
// the entry record 12 (the three the same code); the second 0x25d690 call on a fresh prop_node_get of the actor's prop
// index 87 (1002 B); the prop index read once at the top into a long used for the node lookup and the 0x265c30 call 256.
// All restored.
// M3 lane 3 r298 (h2m fast with 0x1e1f20, MATCH; control 12): the equal arm's two branches swapped with the test
// un-negated 29 (the frame cells rotate further); the 0x1af530/0x210ac0 test as nested ifs 12; the node pointer to const
// 12; the second 0x25d690 position passed straight to the subtraction (no named pointer) 12 (same code each); the result
// flag declared first 187.
// M3 lane 12 r178 (h2m fast with 0x1e1f20, MATCH; control 12, the same two swapped home pairs): changes to the set of
// locals, each match-only: no marker-pointer local, `local_6 ? local_7 : NULL` written at the record store and at the
// 0x1f4a20 argument 12; the 0x1e5280 record carried in the 0x1e4be0 pointer local 12; the 0x265c30 flag carried in
// `local_6` 12; the 0x1f4a20 result flag carried in `local_6` 12 (all four the same code: none of these locals owns a
// frame home); the chosen reference as its own local from the top of the not-equal arm 135 (979 bytes).
// M3 lane 6 r233 (h2m fast with 0x1e1f20, MATCH; control 12): the prop node as `*const` 12; the actor as `*const` 12;
// both 12; the 0x25d690 and 0x262b40 result pointers `*const` 12; the scratch buffer pointer `*const` 12 (all the same
// code). Still BLOCKED-BY 0x260670 (440 at 3097 B).
// M3 lane 16 r182 (h2m fast with 0x1e1f20, MATCH; control 12): the five output clears as one chained assignment 12; the
// 0x1ac610 test as nested ifs 12; the +0x14 range test as `!(== NONE || == 0xffff)` 12 (same code each); the marker pointer
// NULL-defaulted and set by `if (local_6)` 236 (982 B); the search flag as `local_4 ? (*local_4 & 1) != 0 : false` 222.
// The two swapped home pairs stay; the bool output's chain (0x261280 -> 0x2605d0 -> 0x260670, itself BLOCKED-BY 0x262a30)
// is unchanged. All restored.
// M3 lane 2 r144 (h2m fast with 0x1e1f20, MATCH each run; control 12, the same two swapped home pairs). Both pairs tie in
// weighted references, and ours orders each tied pair by its first store or address in the code (offset temporary, then
// actor; prop node, then bool output) where retail has each pair the other way round. Combination screen of forms that
// are each the same code alone (the bool output declared first; no second 0x25d690 position pointer; no marker-pointer
// local; the 0x265c30 flag carried in `local_6`; the 0x262b40 result declared at function scope; the 0x1af530 real output
// declared at the top; the rounding input declared at the arm's top; the saved reference `const`; the prop node
// `*const`): all nine together 12, 21 seeded random subsets of two to eight of them 12 each (the same code every time).
// Changes to the number of symbols that own a frame home, each match-only: the scratch buffer carried in the 0x1e4be0
// pointer local (one symbol fewer in their shared cell) 12; a second actor pointer copied at the top of the not-equal
// arm for the two late actor uses 12; a second prop-node pointer copied for the second 0x25d690 call 12 (same code
// each: the copies fold). So the tie order follows neither the symbol count nor any of these declarations.
// M3 lane 11 r164 (h2m fast with 0x1e1f20, MATCH; control 12). Reading: the frame is over 0x80 bytes, so its 4-byte
// cells are ordered by reference density, and both swapped pairs are density ties (actor cell and the actor-offset
// temporary's cell 1000 each, prop node and bool output 500 each) whose order follows the order the cells were made.
// Ours makes the offset temporary's cell before the bool output's because the temporary reaches its second reference
// (the equal arm's flag clear) before the bool output reaches its second (the 0x2626b0 argument); with those two the
// other way round, both pairs come out as retail's. Tried: the outer test written `!REFERENCE_EQUAL` with the
// not-equal arm first 187 (978 B: every entry home and the 0x262b40 result's cell now retail's, but the arms are laid
// out the other way round); the equal arm ending in its own release and `return local_5` with the rest unindented 196
// (same homes as main, the result then loaded into BL); the flag clear moved after the if/else as `if (!local_5)
// actor_get(arg_0)->unknown040 = false;` (the equal arm's else keeping only `local_5 = false;`) 31 at 974 B: both home
// pairs are retail's and the layout too, left only the clear block, where the result store comes before the clear
// (retail stores it after the clear and the release argument load) and the three scratch registers rotate (ours EAX,
// ECX, EDX; retail ECX, EDX, EAX); the clear and the result store both carried by a new bool flag set in the else arm
// 173 (977 B: the empty else sends the block to the end); the threaded form with `local_5 = false;` repeated after
// the clear 173 (977 B, the first store dropped as dead, the same layout). Lead: the 31 form (a flag tested after the
// if/else, kept only with a byte match); its clear block needs the result store after the clear in one block.
// M3 lane 7 r227 (fast with 0x1e1f20, MATCH; control 12). Reading of the final frame (from the listing): the 4-byte
// cells in creation order are the 0x261280 result with the record flag (11 references), the long output (6), the actor
// (4), the 0x25d690 result (3), the 0x1e4be0/scratch pair (5), the offset temporary with the 0x262b40 result (4), the
// bool output (2), the saved reference group (9) and the node (2); sorted densest first, the two ties (actor/offset
// 1000, node/bool output 500) come out of the frame sort in our order. A model of that sort gives retail's order only
// when the offset temporary's cell is made after the bool output's (its second reference later than the bool output's
// second, as in the 31 form above), or with one big aggregate cell fewer (not retail: its four aggregates sit apart);
// no one- or two-cell reference-count change does it. Forms: the short array declared in the 0x1ac610 call's block 12
// (same code); the bool output initialised false 201 (979 B); the equal arm's `local_5 = false;` ahead of the clear 12
// (same code); the clear and the result store as one chained assignment 12 (same code); the equal arm's inner test
// positive with the result store first 29; re-measured: the not-equal arm first with the equal arm as else-if arms 187.
// M3 lane 7 r228 (fast with 0x1e1f20, MATCH; control 12). Retail's own cells carry the same tied counts (actor and
// offset temporary 4 each, node and bool output 2 each, counted through the pushes), so retail's order comes from the
// slot list, not from a count. Replaying the frame sort on this slot list, both ties flip only when the offset
// temporary's cell is made after the bool output's, the node's cell is made among the first six, or an aggregate or a
// one-byte cell is made among the dword cells; packing by size and then count reaches none of these from a declaration.
// Forms: the 0x1e5280 flag declared inside `if (local_24)` 19 (its true store moves after the call); the flag computed
// directly (`!(range > limit)`, then the distance test) 56 (979 B); the result flag declared at the found test 62; the
// five output clears written as constant stores with the marker flag declared at its test 51 (979 B); the 0x1f4a20
// success arm storing field_b before field_a 14.
// M3 lane 2 r151 (fast screen with 0x1e1f20, MATCH; control 12; 0x1af160 alone in the reduced image measures 210). Left:
// two tied pairs of dword homes, the actor against the offset temporary/0x262b40 result (+0x24/+0x28) and the node against
// the bool output (+0x30/+0x34), each the other way round from retail. Forms: the equal arm's inner test positive with the
// clear first 29; the 0x261280 result declared bare and assigned on its own line 12; both 0x1f4a20 flags declared ahead of
// the 0x262b40 call 12 (same code each); the rounded delay stored into its own long instead of the long output 25; the
// 0x2626b0 guard testing the 0x1f4a20 result first 15.
// M3 lane 8 r239 (h2m fast with 0x1e1f20, MATCH; control 12). Frame packer (from a slot trace): the dword cells in
// creation order are the 0x261280 result, the long output, the 0x265c30 flag with the 0x25d690 pointer, the actor, the
// scratch pair, the offset temporary with the 0x262b40 result, the bool output, the saved reference group and the node;
// the two ties (actor and temporary 4 refs each, bool output and node 2 each) leave the back end's middle-pivot sort the
// other way round from retail. A replay of that sort gives retail's layout when the flag's cell is made after the
// temporary's, when the bool output has no cell of its own, or when the node's cell is among the first six; making the
// temporary's cell after the bool output's fixes both pairs but swaps the 0x261280 result with the flag's cell, which is
// another tie. Retail's code is ours instruction for instruction, so the order comes from statement order that leaves
// the code alone. Forms: round 164's lead (the clear after the if/else under `if (!local_5)`) re-measured 31 (homes
// retail's; the clear becomes its own threaded block with the result store first); the clear written first under
// `if (unknown227)` with the arms after it 205 (984 B); the result cleared first and the actor flag cleared from it 12;
// the clear through a named actor pointer 12 (both the same code); the 0x265c30 flag declared after the 0x1e5280 lookup
// 16, ahead of the 0x1e1f20 call 24; declared inside `if (local_24)` re-measured 19.
// M3 lane 11 r170 (h2m fast with 0x1e1f20, MATCH; control 12). Frame packer reading: the 4-byte cells are founded in
// order of IL references (more first; on a tie, the object that reached its count first), then sorted by density with
// the back end's middle-pivot quicksort. A replay of that sort on this cell list gives retail's layout (both swapped
// pairs) when the bool output founds its cell before the actor-offset temporary's: its second reference (the 0x2626b0
// argument) ahead of the equal arm's flag clear, the clear's lookup after that argument, or a third IL reference on the
// bool output with no code. Forms: the bool output read into a named copy right after the 0x261280 call and the copy
// passed to 0x2626b0 12 (the copy is forwarded to its use, the read stays in the 0x2626b0 block); the same through a
// `bool const &` bound right after the call 12 (same code); round 164's post-if clear (31) with the equal arm
// assigning `local_5 = !unknown227` and testing it 199 (981 B), with the equal arm's test positive (`if (unknown227)
// local_5 = false; else ...`) 43; the post-if clear written after the scratch release 233 (943 B).
// M3 lane 7 r232 (h2m fast with 0x1e1f20, MATCH; control 12; the same two swapped home pairs): the 0x2626b0 guard as
// `!(local_17 || local_18)` 12; local_5 declared first at the top 187; local_13 and local_14 declared ahead of the entry
// aggregate 12; local_22 declared ahead of the not-equal arm's two stores 12; the 0x261280 result declared bare and
// assigned on the next line 12 (same code but the 187); re-measured: the 0x265c30 flag ahead of the 0x1e1f20 call 24.
// M3 lane 4 r267 (fast screen with 0x1e1f20, MATCH; control 12). Main's equal-arm clear block is retail's byte for byte, so
// the frame ties are decided elsewhere in the IL; replaying a stable density sort with the middle-pivot tie scramble on
// this cell list, no single cell added, removed or re-weighted gives retail's whole layout, only the reverse creation
// order inside both ties. Forms: round 164's post-if clear lead (31) with the clear through a named actor pointer from a
// fresh lookup 31, storing the false result flag into the field 31 (both the same code); the bool output copied into a
// named local at the not-equal arm's top 12 (forwarded); the clear through the entry actor pointer (diagnostic, not
// retail's code) 257 (954 B).
// M3 lane 5 r255 (fast screen with 0x1e1f20, MATCH; control 12). Frame model: a copy of the back end's middle-pivot
// density sort run over today's traced cell list (creation order: 0x261280 result with the 0x265c30 flag, long output,
// actor, 0x25d690 pointer, scratch pair, offset temporary with the 0x262b40 result, bool output, saved reference group,
// node) reproduces our layout; no single cell moved, swapped, added, removed or re-weighted gives retail's. Of the
// orders the packing rule allows, retail's comes out only when the scratch buffer reaches its third reference before
// the 0x25d690 pointer (its release is the last statement, the pointer's third use is the 0x210ac0 argument) and the
// saved reference reaches its second before the offset temporary (its compare follows the equal arm's clear), or with a
// third reference on the bool output and the offset temporary no longer first of the two-reference cells. Diagnostic,
// removed: an unreachable address-taker on the bool output (no code) 9 (+0x50, both pairs rotate further). Forms: the
// saved-reference compare with its operands swapped 13; the saved reference `const` 12 (same code); the actor's +0x4ae
// store ahead of the output's +4 clear 14; the 0x265c30 flag declared ahead of the 0x1e1f20 test 22.
// M3 lane 15 r156 (h2m fast with 0x1e1f20, MATCH; control 12; the same two swapped home pairs): the three 0x261280
// outputs declared in reverse order 12; the 0x1e4be0 flags test written `local_4 != NULL && (*local_4 & 1) != 0` 12; the
// not-equal arm's flags declared local_18 first, both ahead of the 0x262b40 call 12; the five output clears written as
// `false` stores 12; the result flag declared ahead of the five clears 12 (all the same code).
// M3 lane 15 r157 (fast screen with 0x1e1f20, MATCH; control 12; the same two density ties, actor 1000 against the offset
// temporary's cell 1000 and the prop node 500 against the bool output 500): kept, the second position pointer passed
// straight to the vector helper (no one-use pointer local) 12 (same code); the scratch buffer fetched after the
// 0x261280 outputs' declarations 12; the 0x1af530 real output declared at the not-equal arm's top 12 (both the same
// code); the two 0x1f4a20 flags in one declaration after the 0x262b40 result 15; that pointer removal with the late
// scratch fetch 12.
// Round 164's post-if clear lead re-measured 31 (homes and layout retail's; left the clear block, where the threaded
// result store comes ahead of the clear and the scratch registers rotate EAX/ECX/EDX for retail's ECX/EDX/EAX); that
// with the result restated after the clear 173 (977 B: the block is no longer threaded into the exit); the equal arm
// setting a separate lost-target flag and the post-if block clearing and then storing the result 173 (977 B), the
// result stored first there 173.
// m3 lane 5 r259 (H2M_FAST with 0x1e1f20, control 12): the frame packer's density sort over our slot list (in creation
// order: the offset temporary's slot with the 0x262b40 result, then the bool output, then the prop node) reproduces our
// layout; with the same reference counts retail's layout follows if the bool output's slot is created ahead of the offset
// temporary's, which needs the bool output's second reference (the 0x2626b0 argument) ahead of the temporary's reload in
// the equal arm. Tried: the equal arm as `if (equal && !flag) ... else if (equal)` 12; the equal arm's inner arms swapped
// with the test negated 29; the bool output passed to 0x261280 through a pointer local 12, read back through it for
// 0x2626b0 as well 12; the equal arm's actor clear followed by its own scratch release and `return false` 261 (958 B).
// M3 lane 13 r171 (fast screen with 0x1e1f20, MATCH; control 12). Frame reading with the callee passed: the 4-byte objects
// with two references enter the packer in the order their second reference is reached (the offset temporary at the equal
// arm's reload, the bool output at the 0x2626b0 argument, the prop node at the second 0x25d690 call), and both density
// ties fall our way in the sort. Forms: the equal arm's actor fetched again into the actor local and cleared through it
// 12; the equal arm's result flag cleared ahead of the actor store 12; the bool output read for 0x2626b0 through a const
// reference bound right after the 0x261280 call 12; the marker and index arrays declared ahead of the result flag 12, at
// the function's top 12 (same code each). Still BLOCKED-BY 0x260670 (422 at 3097 B).
// M3 lane 13 r173 (fast screen with 0x1e1f20, MATCH; control 12, the same two swapped home pairs). By-value record reads
// (a file-local inline accessor returning a one-member record), tried for a reference that stays where it is written:
// the bool output read for 0x2626b0 through a one-byte record accessor 12; the bool output declared as that record
// with its member passed to 0x261280 12; the record read named right after the 0x261280 call and passed to 0x2626b0 12;
// the prop node read through a one-pointer record accessor at its range test 12, at the second 0x25d690 call 12, at
// both 12 (all six the same code and frame).
// M3 lane 2 r168 (fast screen with 0x1e1f20, MATCH; control 12, the same two swapped home pairs): the five output clears
// stored in field order 16; the lost-target store as its own `if (!local_18 && local_17)` after the success arm 12 (same
// code); the reference macro's operands exchanged at the first equal test 13, at the late not-equal test 13, at the
// 0x1e5280 arm's test 13.
// M3 lane 1 r186 (h2m fast with 0x1e1f20, MATCH; control 12, the same two swapped home pairs; all the same code): the
// search record in a block of its own that closes after the 0x261280 call (the outputs, the scratch pointer and the
// marker pointer declared ahead of it) 12; the 0x1e1f20 lookup and everything under it in a bare block 12; the saved
// +0x418 reference held as a long and compared with the result's bits 12; the four reference tests through a file-local
// inline predicate taking both references by value 12, by const reference 12 (the result and the saved copy keep
// their homes either way); on the callee chain, 0x260670's flag output as a reference parameter (its definition, both
// declarations and both calls) 12, with 0x2605d0, 0x261280 and 0x260160 still matched and 0x260670 unchanged at 421.
// Retail's 0x260670 reads the flag pointer from its stack slot at each use and writes through it as ours does.
// M3 lane 14 r175 (fast screen with 0x1e1f20, MATCH; control 12, the same two swapped home pairs). Frame trace: the
// packer lists the 4-byte objects by reference count and, on a tie, by which reached its count first; the offset
// temporary reaches its second reference at the equal arm's clear, ahead of the bool output's at the 0x2626b0 argument,
// and the density sort then leaves both tied pairs the other way round from retail. Forms: the equal test as three
// arms in the order equal-and-unflagged, not equal, the clear (`if (equal && !unknown227) ... else if (!equal) ... else
// { clear; local_5 = false; }`) 173 at 977 B: both home pairs are retail's (first difference +0x14b) and the clear's
// own instructions too, but the clear block is laid out after the not-equal arm where retail has it right after the
// unflagged arm; that with the third arm testing the flag again 173 (same code); the unflagged arm alone under the
// equal test, then a second `equal && unknown227` test on local_15 after the if/else holding the clear 206; that
// second test on an unmodified copy of the 0x261280 result taken right after the call 212, with the first test on the
// copy as well 212, with the call's result unmodified and the not-equal arm working on its own copy 220 (the copy
// takes a home, first difference +0x7); the bool output passed through an explicit bool conversion 12; read into a
// block-local inside the not-found guard 12; the rounded delay through a named short 12; the marker pointer assigned
// inside the record's store 12 (same code each). Re-measured: the equal arm's inner test positive with the clear
// first 29; the result flag declared after the 0x261280 call 62. Lead: retail's order needs the clear's lookup after
// the not-equal arm in statement order with the block still laid out ahead of that arm.
// M3 lane 2 r175 (fast screen with 0x1e1f20, MATCH; control 12, the same two swapped home pairs). A copy of the
// packer's density sort over today's slot list gives retail's layout, among the orders the packing rule allows, only
// when the bool output's slot is made before the offset temporary's. Forms: the equal arm's else storing the false
// result and then the field from it 12 (same code); the inner else holding only the clear, the result written once
// after it from the flag 215 (995 B); the clear through a file-local inline helper 12, through a plain static one 12
// (inlined, the same code: an inlined body keeps its place in the reference order), through a function defined in
// another file of this machine and inlined at link time 12 (diagnostic, removed); the inner else holding only the
// result store with `if (!local_5)` and the clear at the end of the equal arm 12 (same code).
// The actor-offset and completion homes still exchange with the actor and node. Carrying the
// failed actor to the exit scored 228, its flag address 226, the pending wait output 189, both
// recipients 221, a clear destination with a separate return result 187. Three empty-search
// dispositions with both publications deferred, only wait deferred, or only clear deferred scored 210 each.
// Carrying empty, selected and path-bearing results in an enum, signed completion with equality
// or sign tests, or two availability bits scored 242/223/222/243. Carrying the path-bearing or
// pathless reference to compare with the selection scored 251/251, with the empty reference
// 262/262. A common release reached from the empty arm scored 12, or 187 from the selected arm
// (entry homes agree there, but the effective arm order moves the first difference to +0x14a).
// M3 lane 15 r171 (fast screen with 0x1e1f20, MATCH; control 12, the same two swapped home pairs). Frame-packer reading:
// references are counted on the final code in block order, so the clear's offset reload gives the temporary its
// second reference ahead of the bool output's read for 0x2626b0, and a model of the density sort gives retail's layout
// only when the bool output's cell is made first. The not-equal arm written first gets that frame and retail's clear
// block registers (ECX, EDX, EAX) but lays the arms out the other way round. Forms: the not-equal arm as an early return
// (its own release and `return local_5`) ahead of the equal arms 190 (974 B, the result then in BL); the not-equal arm
// first with the clear arm ahead of the default arm 187 (978 B); the equal arm's else storing the false result first
// and the field from it 12; the clear through a reference to the looked-up actor 12; the unknown227 test written
// `== false` 12 (same code each). Re-measured: round 164's post-if clear 31 (its clear block stores the result first
// and takes EAX, ECX, EDX); a separate lost flag with the clear and the result store after the if/else 173 (977 B, the
// clear block laid out last). Also: `if (!equal || !unknown227) { if (equal) default arm; else not-equal arm } else
// clear` 29 (the clear laid out ahead of the default arm, the same two swapped pairs); `if (equal && !unknown227)
// default arm; else if (!equal) not-equal arm; else clear` 173 (977 B).
// The actor and its displacement exchange homes, as do the prop node and completion byte. Admitted
// prop node 12, optional search origin 23, optional prop position 53, publish scalar rejection
// first 157, publish the measured or scalar test 187, optional radius field 134, three range
// outcomes 82, deferred squared distance 77, optional radius and admitted node 138, pending prop
// after search 181, pending actor after search 12, dispatch on the selected prop 316, empty-search
// actor after selection 187.
// The actor and displacement exchange stack homes, as do the prop node and completion output.
// Populated candidate entry 230, candidate point 228, track selection changes at each replacement
// 224, compare on both resolution paths 132, separate resolved reference 192, select original or
// replacement reference 221, admitted direct-query entry 12, admitted direct-query output 12,
// pending reference for fallback 185, success from the search or published wait 252, result
// assigned in each outcome 161, accepted output record as the result 249.
// The aligned request with explicit fields, shared defaults, aggregate zeroing, or setup before
// collecting markers scored 12/230/231/253. The evaluator's full candidate record gave the
// same four scores. Explicit setup kept both swapped stack pairs and the 0x163c frame.
// Splitting candidate work at fallback, change timing, range updates, or the object lookup scored
// 225/209/208/207. Carrying the selected output across timing or fallback scored 260/270, carrying the
// actor across range updates 311. Handling the empty output first with a pending output or actor scored
// 257/308/308. The three later splits put the entry spills in their retail homes but materialize the
// found bit before dispatch.
// M3 lane 5 r276 (`--fast 0x1af160 0x1e1f20` and fast screens with 0x1e1f20; control 12). Frame reading: both pairs are
// density ties left by the back end's unstable quicksort of the frame slots (the offset temporary's slot, shared with
// the 0x262b40 result, against the actor at 1000; the node against the bool output at 500), and the sort's result
// follows the slots' creation order: the offset temporary reaches its second reference in the equal arm (the actor
// store) before the bool output reaches its own (the 0x2626b0 argument), so its slot is made first. With the else arm
// ahead of the equal arm (the equal test inverted, a diagnostic 187 at 978 B: the equal arm is then laid out last) the
// bool output's slot is made first and the whole frame is retail's (actor 0x24, offset 0x28, bool output 0x30, node
// 0x34), so retail's packer met the else arm first while its layout kept the equal arm first. Forms: the bool output
// read into a named copy right after its call 12 (the read is sunk back to the 0x2626b0 call); the equal arm's body in
// a file-local inline helper returning the result 203 (980 B: expanded before the blocks are numbered, homes
// unchanged); the equal arm releasing the scratch buffer and returning early, the else arm unnested, 196; the equal
// arm's two sub-arms swapped 29 (re-measured). Body unchanged.
// Comparing the saved and resolved records by bytes scored 184, copying their four-byte keys 12.
// Byte comparisons at the first empty test, both empty tests, or all three comparisons scored 225/246/252.
// With the actor clear deferred, the first empty test, saved record, and saved key scored 225/186/31.
// A selected-first dispatch with the first or all record comparisons scored 230/257. Capturing path
// availability by short circuit, absence by short circuit, or a guarded assignment scored 234/274/207.
// Explicit fallback calls for the two path outcomes scored 193/193. A by-value empty record, native
// key copies, and keys packed from the two components scored 129/129/247 at the opening test or
// 124/124/243 with the clear deferred. The actor and offset still exchange slots, as do the node and path byte.
// M3 lane 16 r222 (fast screen with 0x1e1f20, MATCH; control 12, the same two swapped home pairs). Forms: the clear after
// the not-equal arm inside `do { } while (false)`, the other arms leaving by break, 12 (same code); that with the
// not-equal arm first 187 (978 B); a lost flag read from unknown227 in the equal arm, the clear and the result store under
// it after the if/else, 173 (977 B, the clear block laid out last); that flag computed ahead as `equal && unknown227` 218
// (986 B); the result stored false in the equal arm and again beside the clear after the if/else 173 (977 B); the result
// held inverted and returned negated 224 (942 B); the result assigned from !unknown227 in the equal arm and tested there
// 201 (978 B), tested after the if/else 199 (981 B). Re-measured: the clear alone under `!local_5` after the if/else 31
// (974 B): the frame and the block order are retail's, the result store comes ahead of the clear. Body unchanged.
// The actor and its displacement still exchange homes, as do the node and path output.
// Selecting the failed actor slot and storing failure after its clear, testing the slot before
// release or returning its absence scored 300/234/201. Starting with the current slot and
// retiring it on success gave 300/236/240. Admitting the marker destination, keeping its
// outcome separately, or admitting its index array scored 257/269/264. Acquiring and revoking
// the marker or index destination on failure gave 225/265. Combining the failed slot
// with marker/index admission gave 286/309. Selecting the current or displaced owner,
// adopting the reported owner on selection, or filling its output on failure scored
// 235/235, 200/202, 130/135 with the actor clear at failure/after selection.
// Carrying the populated path buffer from selection or before dispatch gave 224/225
// or 258/257 with immediate/deferred actor clearing.
// Rebasing the failed actor on the current pool scored 307/303 with a row ordinal,
// 255/228 with the actor displacement and 279/228 with the activity-field displacement
// (computed at entry/failure). Reusing the old address while the pool agreed scored
// 325/291/303. Shared squared point distance scored 12. Receiving the range limits as a
// bounds record or two floats scored 49/25. Separate floats put the node at +0x34
// but the path output at +0x2c. With separate floats or bounds, the shared tick conversion
// scored 35/45 straight to the result, 138/157 through the existing integer output.
// M3 lane 8 r271 (fast screen with 0x1e1f20, MATCH; control 12, the same two swapped home pairs). Block orders aimed at
// the packer meeting the bool output before the offset temporary: the not-equal arm first with `else if (!unknown227)`
// and the clear in the last else 187 (978 B); the equal test inverted with the equal arm nested in the else 187 (978 B);
// the equal sub-arms each releasing the scratch buffer and returning true/false, the not-equal arm unnested 262 (958 B);
// the release at the end of each of the three arms with one return 52 (974 B), that with the not-equal arm first 193.
// Body unchanged.
// Copying the lower range word into a float scored 93/103 with the existing upper output and
// 105/103 with a separate word or float (existing/shared tick conversion). A word-and-float
// union scored 12/35 with the existing output, 25/35 with a separate word or second union.
// The independent upper word put the node at +0x34 but the path byte at +0x2c.
// Reading the sector through the shared definition prefix, also using the evaluator candidate,
// selecting the sector or NONE, or loading it inside the candidate guard each scored 12.
// With the actor clear deferred, all four scored 31 with the retail stack homes.
// M3 lane 4 r301 (H2M_FAST with 0x1e1f20, MATCH; control 12). Reading of round 164's post-if clear (re-measured 31, homes
// and layout retail's): in the merged clear block the scheduler keeps the two stores in source order, so the result
// store written in the equal arm ahead of the threaded clear stays ahead of the field store (retail stores it after the
// field store and the release argument load); the result store must sit after the clear in the late block while the
// equal arm keeps a non-empty block of its own. Forms: the clear sub-arm ending in its own release and `return
// local_5;` 261 (958 B); the unflagged sub-arm so 51 (its return folds to the constant true); on the post-if clear, the
// result flag declared just ahead of the 0x261280 result 78, the bool output declared first 31, the equal arms as `if
// (equal && !unknown227) ... else if (equal) local_5 = false; else ...` 31. Re-measured: the equal arm assigning
// `local_5 = !unknown227` and testing it, with the post-if clear, 199 (981 B). Body unchanged.
// With automatic scratch release the common return scored 12, an inner ownership scope 44.
// An empty-result return scored 196, three direct outcomes 262, early failure or wait 261/51,
// and an early selected return 190. Deferring the clear scored 64/31 with release before/after
// result evaluation. Transferring the acquired buffer into the inner scope scored 44.
// The held-settings accessor inlined both lookups. Acceptance inside/across the lookup scored
// 19/24, scalar acceptance or rejection refined by point distance 56/85, an admitted prop node 56,
// a missing-settings exit 19, acceptance assigned on each path 79, shared squared point distance 19.
// The inlined lookup still swaps both slot pairs and initializes acceptance after the settings call.
// M3 lane 14 r197 (fast screen with 0x1e1f20, MATCH; control 12). Frame reading: both swapped pairs are density ties
// in the frame sort (the actor against the offset temporary's cell, which the 0x262b40 result shares, 4 references
// each; the node against the bool output, 2 each). Lead 8, not kept (a local record made up to order two homes, no
// match): the bool output and the prop node as the two fields of one local record, bool first (`{ bool local_14;
// s_prop_node_view *local_1; }`, the 0x261280 argument taking the field's address), puts both at retail's 0x30/0x34
// with the same code; left the actor/offset pair (8 rows). The fields the other way round 12. Replaying the sort on
// that cell list, the remaining tie turns only when the 4-byte cells are made in another order (the 0x25d690
// pointer's ahead of the actor's with the saved reference's ahead of the temporary's, or the actor's after the scratch
// pointer's), not when the 0x25d690 pointer joins the record or the two byte flags become one cell.
// Late-block forms for the equal arm's clear: `goto` from the inner else to a block after the return holding the
// clear and the result store 12, that block ahead of the exit 12, the else first reading the pool's data pointer (or
// the pool pointer) into a local with the late block storing through it 12, the else keeping `local_5 = false;` 12
// (same code each: a block reached by one `goto` is merged back in place before the homes are counted). With a bool
// flag set in the inner else and tested after the if/else, the late block holding the clear and then the result
// store: the else also reading the pool's data pointer into a local 13 at 974 B, where all four homes and the block
// order are retail's and the result store follows the clear; left the clear block's registers (ours data pointer EAX,
// offset ECX; retail EDX, EAX), the release argument load after the result store instead of ahead of it, one step of
// scratch rotation in the 0x1f4a20 argument block, and the two late exits jumping into the clear block's tail. The
// same with the offset written first 13, indexed through an actor pointer 13, the pointer carried in the dead
// 0x1e4be0 local 13, the flag inverted 13 (same code each); the else reading only the pool pointer 31 (EAX for both
// loads, one byte shorter up to the pad; the 0x1f4a20 argument block then keeps retail's registers); the flag alone
// 173 (977 B, as before: the empty else sends the block to the end). Reading: a non-empty inner else is what keeps
// the late block in the else position, and the scratch loads follow a rotation carried from block to block in block
// order, so a load left in the else shifts the 0x1f4a20 argument block by one step; retail's clear takes ECX, EDX,
// EAX, which a block numbered after the if/else gets only if the load ahead of it took EAX (ours: the actor reload
// for the 0x265c30 argument, EDX), and a pointer carried across the two blocks takes EAX whatever it holds. Body
// unchanged.
// M3 lane 15 r190 (fast screen with 0x1e1f20, MATCH; control 12, the same two swapped home pairs). A replay of the
// packer's reference count, slot packing and density sort over the function's 80 counted references reproduces our
// frame slot for slot and gives retail's in exactly two ways: (1) the clear block's offset reload counted after the
// 0x2626b0 argument block (the reading of rounds 175 and 197; any later position but the one right behind the
// saved-reference compare), or (2) one more counted reference to the bool output of 0x261280 anywhere ahead of the
// 0x210ac0 argument block: with three references it is packed among the three-reference dwords, ahead of the
// 0x25d690 pointer, and the unstable sort then leaves all four homes where retail has them. No other single count
// change (any object, one or two references more or fewer) and no pair without that one does it. The compiler
// confirms (2): the bool output initialised false ahead of the call (a diagnostic, not kept) 201 at 979 B with one
// aligned row left, the extra store itself; actor 0x24, offset 0x28, bool output 0x30, node 0x34 and every other row
// are retail's. So retail counted three references to that byte where its code shows two (the address for 0x261280
// and the read for 0x2626b0). The in-body fld/fistp adds counted references of its own: each of the two instructions
// marks every address-taken local a dword access could reach (the long output, the search record, the marker array,
// the entry record) and leaves the bool output, the 0x1f4a20 flag and the short array unmarked; one such mark on the
// bool output would be the missing reference and two would not (over all mark sets retail's frame needs exactly one
// on it, with one or two on the long output, whatever the others get). Operand spellings of the two instructions
// (`dword ptr` on both, on either one, bracketed) 12 each, same code. The fistp into a fresh long 25, with a separate
// long for 0x1af530's second output as well 25, that output alone 25 (the fresh long joins the bool output's slot;
// the long output stays marked by both instructions with a single address-taking left, so the marks do not follow
// the number of address-takings).
// Block orders: the locals renamed (actor, node, complete, target; then names sorting the other way) 12 / 12, same
// code, so names do not order these ties; `if (equal && !unknown227) ... else if (!equal) ... else { clear }` 173
// (977 B, the clear laid out last); the not-equal arm first, releasing and returning, with the equal arms unnested
// behind it 190 (974 B: the result is folded into a register); the same under `do ... while (false)` with a break 187
// (978 B). Re-measured: the equal test inverted 187 (978 B; the frame and the clear block's registers are retail's,
// the equal arm is laid out last and the 0x1f4a20 argument block is one scratch step off); the result store in the
// inner else with the clear under `!local_5` after the if/else 31 (frame and block order retail's; the clear block
// takes EAX, ECX, EDX for retail's ECX, EDX, EAX and the result store sits ahead of the field store); a flag alone in
// the inner else 173, with `__assume(unknown227)` or `__noop(actor)` beside it 173 / 173, with the result store
// beside it and again in the late block 173 (the else is emptied before layout each time). Open: what counts a third
// reference to the bool output without leaving an instruction (a mark from a byte-wide inline instruction, or a
// reference removed after the count). Body unchanged.
// @retail 0x1af160
bool function_1af160(long arg_0, s_1af160 *arg_1)
{
    s_actor_view *local_0 = actor_get(arg_0);
    s_prop_node_view *local_1 = prop_node_get(local_0->prop_index);
    s_type_5cfb45 *local_2 = function_25d690((s_prop_datum *)local_1);
    s_reference local_3 = local_0->unknown418;
    dword *local_4 = (dword *)function_1e4be0(arg_0);
    bool local_6 = false;
    arg_1->field_7 = local_6;
    arg_1->field_a = local_6;
    arg_1->field_b = local_6;
    arg_1->field_28 = local_6;
    arg_1->field_8 = local_6;
    bool local_5 = true;
    s_object_marker local_7[32];
    short local_8[32];
    if (!*(bool *)((byte *)local_0 + 0x3c) && local_0->unknown227)
        local_6 = function_1ac610(arg_0, &local_2->position, local_7, local_8);
    s_prop_search local_9;
    memset(&local_9, 0, sizeof(local_9));
    local_9.type = 0;
    *(short *)((byte *)&local_9 + 0x69a) = 2;
    *(bool *)((byte *)&local_9 + 0x698) = true;
    local_9.unknown59 = local_4 && (*local_4 & 1);
    s_object_marker *local_10 = local_6 ? local_7 : NULL;
    *(s_object_marker **)((byte *)&local_9 + 0x64) = local_10;
    byte *local_11 = ai_scratch_buffer_get();
    s_261d20_entry local_12;
    long local_13;
    bool local_14;
    s_reference local_15 = function_261280(&local_9, arg_0, &local_12, &local_13, local_11, &local_14);
    if (REFERENCE_EQUAL(local_15, g_470fa0))
    {
        if (!local_0->unknown227)
        {
            arg_1->field_0 = 0;
            arg_1->field_6 = true;
        }
        else
        {
            actor_get(arg_0)->unknown040 = false;
            local_5 = false;
        }
    }
    else
    {
        bool local_17 = false;
        s_262b40_result *local_16 = function_262b40(local_15);
        bool local_18 = false;
        if (*(short *)((byte *)&local_12 + 0x5c) != 0 &&
            *(long *)((byte *)local_16 + 0x14) != NONE && *(long *)((byte *)local_16 + 0x14) != 0xffff)
        {
            local_18 = function_1f4a20((s_1f4a20_entry const *)&local_12, arg_0, local_15, (s_1f4a20_source const *)local_10,
                true, &arg_1->field_c, &arg_1->field_1c, &arg_1->field_28, &local_17);
            if (local_18)
            {
                arg_1->field_a = true;
                arg_1->field_b = false;
            }
            else if (local_17)
                local_15 = g_470fa0;
        }
        if (!local_17 && !local_18)
            local_15 = function_2626b0(arg_0, local_15, local_13, local_11, local_14, true);
        if (!REFERENCE_EQUAL(local_15, local_3))
        {
            real local_20 = function_259d0(&g_4e7408->unknown0, __FILE__, __LINE__, 5.0f, 5.0f) * g_510c54->field_2_3;

            __asm
            {
                fld local_20
                fistp local_13
            }
            arg_1->field_0 = (short)local_13;
        }
        if (!REFERENCE_EQUAL(local_15, g_470fa0))
        {
            arg_1->field_4 = 0;
            local_0->unknown4ae = true;
            real local_22;
            if (function_1af530(arg_0, (long *)&local_22, &local_13) &&
                local_22 > function_210ac0((s_type_c3b527 const *)local_16, &local_2->position))
                arg_1->field_8 = true;
        }
        long local_23 = function_1e1f20(arg_0);
        if (local_23 != NONE)
        {
            bool local_26 = true;
            byte *local_24 = (byte *)function_1e5280(arg_0, ai_object_get(local_23)->definition_index);
            if (local_24)
            {
                if (*(real *)(local_24 + 0xc) > local_1->unknown28)
                    local_26 = false;
                else if (!REFERENCE_EQUAL(local_15, g_470fa0))
                {
                    vector3f local_29;
                    vector3d_from_points3d(&local_12.point, &function_25d690((s_prop_datum *)local_1)->position, &local_29);
                    if (length_sq3f(&local_29) < *(real *)(local_24 + 0xc) * *(real *)(local_24 + 0xc))
                        local_26 = false;
                }
                function_265c30(local_0->prop_index, arg_0, local_26);
            }
        }
    }
    ai_scratch_buffer_release(local_11);
    return local_5;
}
