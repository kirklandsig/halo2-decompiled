// @flags /O2 /Gr /arch:SSE
#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_3dfe0.h"
#include "unknown_0259d0.h"
#include "object_tag_definitions.h"

extern s_record_pool *g_509434;
extern dword g_4ba034;
extern bool g_467464;
long function_d1850(long object_index, bool value, s_effect_color_query *query);
void function_d4080(long type, s_effect_color_query const *query, long flag, s_lighting_record *record);
void function_ba1d0(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
real magnitude3d(vector3f const *vector);
real distance3d(point3f const *first, point3f const *second);
struct s_object;
s_object *function_badc0(long object_index, dword mask);
void function_3e5a0(vector3f *current, vector3f const *target, real step);
void function_3e4e0(dword *current, dword const *target, real step);

// score 21 (was 21): the object pointer and force flag still swap stack homes (retail object 0x14 in ebx,
// force 0x10), the object is loaded into eax instead of ebx, and update's false store follows the object's home store.
// Earlier, 21 from 23: the tail's flag local is declared before the type local, so the zero
// store comes before the NONE store as in retail.
// MiniMax G (11-04): no new form, no lower score: the object pointer and force flag keep their stack homes, and the object stays in eax.
// Earlier at 23: the object pointer and force flag swap stack homes (retail object 0x14 in ebx,
// force 0x10), update's false store sits after the force test, and special takes esi for edi.
// update = false before force 218 (homes as retail, sample/update timestamps swap esi/edi);
// that plus update elapsed after the object 186; update before the object 216;
// object, update, update elapsed, force 186; an inline object getter for both lookups 27;
// force/object renamed (reset, stale; entity, body) 27; special declared before type 26 (tail
// order as retail, special still in esi); named sample/update timestamps 27, with update first
// 218; the other entry orders of update elapsed/object/force/update 169-240.
// Round 57: read-only byte object 27; the existing object type and flag field 27;
// object declaration hoisted 27; update declaration hoisted 27; object/update declarations
// hoisted 27; object/update/force declarations hoisted 27; special/type declarations split
// with original assignment order 27; a multi-use clamped sample interval 27. Body restored.
// Round 55: the object lookup written at each use 285 (873 bytes); `bool update = false;` as the first
// statement 227 (object loads straight into ebx as retail, but update leaves the parameter slot and
// the sample/update timestamps swap esi/edi), after the cache lookup 227, before the elapsed return
// 227, after it 216; force as a flag set in an if 55 (830 bytes); `update = force` with
// `if (!force && (object[0xc1] & 1)) return;` 228; force as `!(initialized && valid)` 27 (same code).
// Round 50 (lane 13, fast): entry object/update elapsed/update/force 186, force before update 214; timestamps named or a
// `now` local on that order 186; force byte or char 112; update elapsed below update 171; force one test + assign 82; force
// set in an if 55; update after the clamp 30; `update = force` 228, flag test first 246; update assigned in both arms 221
// (aligned 13; object and force homes as retail, the false store in the else arm); force renamed a_force, z_force 27.
// Lead, BLOCKED-BY 0xd4080's definition line (its file is another lane's this round): retail sets up `lea esi` before the
// push, so 0xd4080's last two parameters swap (flag, then record; 0x3d2c0 stays matched, 0xd4080 364 -> 363): 23, special
// declared first 21, with update assigned in both arms 222 (aligned 7: only the early false store and retail's object
// reload in the force arm remain). All 24 entry orders with either arm on that lead: 21 is the lowest count, aligned 7.
// Round 65 (m3 lane 10, fast): with 0xd4080 reordered to (type, query, flag, record) the call setup is retail's, 23;
// `special` declared before `type` 21 (NOT kept (review): a declaration order picked by score). Left: object/force homes and the early update store.
// Round 121 (fast; 0xd4080's definition is still in another lane's file): on `update = false` before force, sample and update
// timestamps named 218, only sample named 218, only update named 218, the update test's two sides flipped 218 (aligned 34, control 18;
// the swapped esi/edi follow 0xd1850's EDI and 0xd4080's ESI arguments, so the lead above comes first).
// Also round 121 (fast): the stationary test as one `!valid || !(dot < limit)` with the difference above it 120 (831 bytes); the
// lighting record through a named pointer 27, with special declared before type 26.
// Round 49 (m3 lane 2, fast = plain 23): the 0xd4080 lead above is applied (its definition and every declaration take
// (type, query, flag, record), and this call's setup is retail's), so that BLOCKED-BY no longer holds. Update assigned
// in both arms rebuilt: 221, aligned 9 (object/force homes and the object's EBX load as retail; left are the early
// false store, retail's EBX reload in the force arm and the special/type tail order). `if (!force && flag) return;`
// ahead of `if (force) update = true;` 27; the elapsed clamp right after the zero-elapsed return 32; the force test
// inverted with its arms swapped 27, with `update = false` before force as well 218; a 600 s permuter run (44 tries)
// none below 23.
// Round 137: the existing object getter for the initial, parent or both lookups 23 each; early update with the
// immediate clamp 246 (816 bytes), with unsigned timestamp values or field references 218 each, with the initial
// getter 218; the squared-length helper 34. Original body and declarations restored.
// Round 149 (m3 lane 6, fast; aligned counts, masked = registers and stack offsets ignored): `bool update = false;` first in the block leaves
// masked 13: retail's EBX reload in the force arm, object index in ESI with `mov edi, esi` at 0xd1850, and its reload on the skip path; the timestamps then swap
// esi/edi. Tried: `if (!force && flag) return;` ahead of the update test 25 (aligned 16); update first with braced arms 216 (26); the flag test as the first arm 218
// (33); named initialized read 218 (28); `char update` 218 (28); the clamp right after the zero return 246 (816 bytes); inline stale-cache helper 218 (28); sample
// set in an if/else on the NONE test 168 (28); update_time and elapsed as two tests 218 (28); sample declared with the entry locals 253 (836 bytes); update
// declared before force and assigned after it 21 (same code); update between update_elapsed and the object 216 (26); the object looked up again in the force arm
// 156 (27: a home store in the arm, not a reload), on the kept order 226 (813 bytes); separate flag-test and later object pointers 216 / 21; sample as one ternary
// chain 166 (26).
// Y596: Complementary interpolation result, force-arm/direct producers in bool/byte/short/long:
// 24/24/158/66/229/229/141/139. NOT kept: no equality; object/force spill homes and early update store remain; original whole body restored.
// Round 67 (m3 lane 13, fast): the body nested under `if (elapsed)` 21, under `if (cache->valid)` 21, both 21 (same code);
// one `now` read of the game time shared by both elapsed values 21; force renamed stale 21. Diagnostic rerun of update
// before force 218: object in ebx with retail's homes, but sample/update timestamps take edi/esi, the false store follows
// the home store and the force arm has no reload.
// Round 143 (m3 lane 8, fast): `update = false` before force re-measured as the base, 218: its only real differences are
// three allocator choices (no reload in the force arm, the false store after the object's home store, and the two
// timestamps in EDI/ESI for ESI/EDI); every other line is the four-byte shift. On that base: `if (force) update = true;`
// then `if (!force && flag) return;` 218 (threaded to the same code); the object through a named header-entry pointer
// 218; the elapsed clamp right after the zero return 246 (816 bytes); the existing ai object getter 218; force declared
// before update and assigned after it 218. A 600 s permuter run on the kept body (45 tries) found nothing below 21.
// Round 182 (m3 lane 4, fast = plain 21; masked aligned 12: object load register, the object/force homes, the false
// store's place and the reload's place): the cache as an element of the pool (`&((s_3dfe0_cache *)g_509434->data)[index]`,
// the matched 0x3dd10's form) 21 (aligned 12), on the update-first base 218 (aligned 28); `bool const force` 21;
// the distance test's object through a fresh lookup 255 (842 bytes: not merged across the calls); `(void)&object_index;`
// at the top (0x3dd10's idiom) 21, on the update-first base 218. Diagnostic: the update-first base (218) has retail's
// object/force homes and EBX load; left there are the timestamps in EDI/ESI, the object index loaded straight into EDI
// for 0xd1850 (retail ESI then `mov edi, esi`), the false store after the home store and no reload in the force arm.
// Round 114 (m3 lane 9, fast = plain 21; masked aligned 8 on the base, 15 on the update-first form): update-first re-measured 218 (homes
// and EBX load as retail, sample/update timestamps in EDI/ESI); the tail under `if (cache->valid)` in place of the early return 21 (same
// code), with update first 218; the special-flag tests as plain `& 0x2000` / `& 2` tests setting 1 48; the elapsed clamp as a ternary 21
// (same code); `update = update || cache->update_time == NONE || update_elapsed > 1` 205, with update first 121.
// m3 lane 15 r79 (fast with 0x3d2c0 and the callees = full 21; masked = aligned rows with registers and constants
// masked, 8 here, all in the entry block): the object local renamed body/zobject 21 (same code); `bool force;` declared
// before the object and assigned in place 21 (same code); no force local, its test written at both uses 161; the
// object through a named header-entry pointer 21 (same code); a named position pointer (object + 0x30) for its three
// uses 230; the elapsed clamp after the force arm 28. The parent's definition now reads the typed object definition
// (same code). On the update-first diagnostic (218, masked 15: retail's EBX object and homes, but the two timestamps
// take EDI/ESI and the force arm has no reload): renaming update, elapsed or update_elapsed, `type` before `special`
// and the update test's operands swapped all leave the first push EDI (218).
// m3 lane 14 r92 (fast with 0x3d2c0, control 21): the elapsed clamp just before the force flag 172; force as
// `initialized && valid ? false : true` 21 (same code); the update elapsed written at its test with no local 259
// (802 bytes); elapsed renamed sample_elapsed 21; the object as `byte *const` 21.
// m3 lane 14 r97 (fast with 0x3d2c0, 0xd1850 and 0xd4080, control 21): update-first re-measured 228 (homes and EBX load as
// retail, the timestamps in EDI/ESI, the false store at the very top); a 1200 s permuter run from that form (77 tries) best
// 167 (volatile and constant locals); `update` started as `force` after a combined `!force && flag` return 246 (804 bytes);
// force as `!(initialized && valid)` with the update time in a named local used twice 21 (same code); the force arm
// inverted with the flag return nested in its own braces 25; the false store and the object's flag read (a named bool)
// ahead of force 246 (at retail's length).
// m3 lane 14 r99 (fast with 0x3d2c0, 0xd4080 and 0xd1850, control 21), all on the update-first form (`bool update = false;`
// ahead of force, 218: the object's EBX load and homes as retail; left the timestamps in EDI/ESI, the false store after the
// home store and no reload in the force arm): both timestamp NONE tests compared as signed longs 218; force declared bare
// ahead of update and assigned after the false store 218; force as `!(initialized && valid)` 218; the elapsed clamp ahead
// of force 239 (816 B); the object as `byte *const` 218.
// m3 lane 16 r124 (fast with 0x3d2c0 and 0xd1850, control 21; update-first re-measured 218): on update-first, the force arm
// inverted (not-force flag test first) 218; force and update set inside an `initialized && valid` if/else with the clamp in
// both arms 218 (829 B); the hidden-object flag in a named bool 218; `initialized` read into a local for the force test 218.
// On the kept order, `update` declared bare and set false in the not-force arm 222.
// Round 169 (m3 lane 7, fast with 0x3d2c0, control 21): `update` as char 21; `update` declared bare at the top and set
// false after force 21 (same code each); the initialized flag named for the force test and the tail's test 212 (829 B);
// the masked object index named 21 (same code); the update-time test moved to just after the force arm 240. Probe stores
// of 0, 1, -1, 2 on the update-first form (diagnostic, reverted) leave the timestamps in EDI/ESI (194, 834 B).
// Round 192 (m3 lane 5, fast with 0x3d2c0/0x3db00/0xd1850/0x3e4e0, control 21, aligned 12, masked 8, all in the entry block): the
// hidden-object return as its own `if (!force && flag) return;` after `if (force) update = true;` 21 and the rest of the body under
// `if (force || !flag)` 21 (both the base's code); update elapsed computed before the zero-elapsed return 235; the sample decision as
// an inline helper returning each threshold test 312 (753 bytes: the shared setg goes); a stale-cache helper for force 21 (same code);
// the hidden bit read as the word flags' 0x100 bit 21 (same code). On update-first (218, masked 15): inline accessors for the update
// time at its NONE test or for the sample time at its subtraction 218 each (same code), update elapsed before the zero return 192,
// the sample helper 303 (768 bytes), the word-flags bit 218 (same code), the hidden return ahead of the clamp and the force arm 214.
// M3 lane 4 r209 (fast with 0x3d2c0 and 0xd1850, both matched; control 21; update-first re-measured 218): update first
// with the object looked up in each arm of the force test (no lookup ahead of it) 232 (the lookup is not hoisted); the
// kept order with the object looked up in each arm 248 (813 bytes); update first with update elapsed computed at the
// update test 263 (802 bytes); update first with the update-time test moved ahead of the sample decision 228; update
// first with the object bound through a `byte *const &` to its lookup copy 218 (the update-first code).
// Round 137 (m3 lane 9, fast with 0x3d2c0 and 0xd1850, control 21, aligned 12, masked 8; aligned = rows that differ once the two
// listings are aligned): `bool update = false;` right after the zero-elapsed return re-measured 216 (aligned 26, masked 13): the entry
// block is then retail's instruction for instruction (false store ahead of the object's home store, EBX def, both homes); left are the
// timestamps in EDI/ESI, the object index loaded straight into EDI and no reload in the force arm. Update assigned in both arms
// re-measured 222 (aligned 7: the false store's place and the reload). Diagnostic (reverted at once, not keepable): update declared
// volatile on the after-return form 208, aligned 5: everything is retail's except the force arm's `mov ebx, [esp + 0x14]`, so retail's
// update is not an allocation candidate (ours, a candidate live from the entry, is what moves the sample timestamp to EDI and the
// object index off ESI); with the object looked up again in the force arm as well 6 (aligned 6, masked 2: a home store there for
// retail's reload, homes swapped). Tried to get that naturally, all on update after the return: the parameters declared (cache_index,
// priority, object_index) or (priority, cache_index, object_index), definition, declarations and call together, 21 / 21 on the kept
// body and 216 / 216 (same code, 0x3db00 stays matched); update bound to a `bool &` for every later access 216; a pointer to update for
// every later access 216; a one-member aggregate 216 (all three fold back to the after-return code); the force block as an inline
// helper taking `bool *update` or `bool &update` 138 / 138; the update-time test as an inline helper taking `bool &update` 216; update
// initialised from an inline helper returning false 216; force from an inline helper with literal returns 228; update, force and
// sample declared bare at the top in either order 216 / 216; update as long (diagnostic) 200; the update-time test moved right after
// or right before the force block 228 / 228; update initialised from the update-time test at its declaration 262 (802 bytes), after
// force 227; the force block after the update-time test 221; the clamp after the force block 232 (816 bytes).
// M3 lane 2 r99 (fast with 0x3d2c0, 0xd1850 and 0xd4080, control 21; aligned, the kept form differs only in the entry block:
// the object loaded into EAX and stored, then loaded into EBX ahead of the force branch, where retail keeps it in EBX from the
// lookup, stores the false update ahead of the object's home store and reloads EBX in the force arm only): the sample interval
// from a forceinline helper returning the threshold 207 (836 bytes); the object lookup through a local copy of the pool
// pointer 21 (same code), on update-first 218; update-first with `sample` started as the sample-time NONE test and the
// thresholds under `if (!sample)` 168 (sete/test; the timestamps stay EDI/ESI); the hidden-object test through a bool
// scoped to the else arm 21 (same code).
// M3 lane 7 r180 (fast with 0x3d2c0, 0xd1850, 0xd4080, 0x3e4e0; control 21, aligned 12): force as `initialized ? !valid :
// true` 225, with update declared ahead of force 228; update right after the zero-elapsed return re-measured 216 (aligned
// 26: ESI/EDI swapped for both timestamps and the late object index, which retail loads into ESI on both paths into the
// join and copies to EDI for 0xd1850; no force-arm reload), on it one game-time read shared by both elapsed values 216, the
// three late object-index uses through one named copy 216 (same code each). Eight dead locals at the top (diagnostic) 21:
// removed before allocation.
// M3 lane 16 r141 (fast with 0x3d2c0 and 0xd1850, control 21): force as `!initialized` then `if (!valid) force = true;` 76
// (834 B); force as `!(initialized & valid)` 239; the force arm as `update = force` 52; `update |= force;` then
// `if (!force && hidden) return;` 231; the update-time NONE test as a signed long 21 (same code).
// M3 lane 13 r113 (fast with 0xd1850, control 21; update-first re-measured 218: object EBX load, homes and slots as retail,
// left the timestamps in EDI/ESI, the false store after the home store and no force-arm reload): force and update in one
// declaration 21 (same code); the hidden return as `if (!force && flag) return;` with update as one predicate
// `force || update-time NONE || update elapsed > 1` declared at its test 220 (829 bytes); sample started from the
// sample-time NONE test with the thresholds under `if (!sample)` on the kept order 222 (831 bytes); the cache bound as a
// reference 21 (same code); update started from force with the hidden test on update 228.
// M3 lane 4 r220 (fast with 0x3d2c0 and 0xd1850, control 21): the object bound by reference to its lookup copy 21; the
// hidden-object test through a forced-inline accessor 21; the cache pointer const 21; the hidden test on a fresh lookup
// of the object 21 (same code each: folds into the first lookup); the sample decision moved right after the elapsed
// clamp, ahead of the force arm, 217; update-first re-measured 218 (retail's object EBX load and homes; the timestamps in
// EDI/ESI, the false store after the object's home store, no force-arm reload).
// M3 lane 4 r223 (fast with 0x3d2c0 and 0xd1850, control 21): a const position pointer (object + 0x30) for the
// stationary test and the position store in the sample block 195 (831 bytes); the special/type tail in its own block
// 21; the parent index read into a local before its lookup 21; the position store as memcpy 21; the blend clamp as one
// nested ternary 21 (same code each). Re-measured lane 14 r97's combined hidden return with update started from
// force 246 (804 bytes).
// M3 lane 15 r110 (fast with 0x3d2c0, 0xd1850 and 0x3db00, all MATCH; control 21): `(void)&cache_index;` at the top (its
// stack slot is where update lives) 21; `(void)&update;` after its declaration 21; `(void)&priority;` 21 (same code each:
// none takes update out of the allocator); the hidden bit read into a named bool ahead of force 237 (833 B); the object
// read through a const reference to its header entry 21 (same code).
// M3 lane 14 r125 (fast with 0x3d2c0 and 0xd1850, both MATCH; control 21; `bool update = false;` right after the zero-elapsed
// return re-measured 216, aligned 26: entry block as retail, the sample/update timestamps in EDI/ESI, the late object index
// in EDI, no force-arm reload): a redundant `update = false;` at the top of the not-force arm 222 (aligned 7), the same on
// the update-first form 222; on update-first, the hidden test through a fresh lookup expression (no second named pointer)
// 216 (same code), the force arm inverted as `if (!force) { hidden return } else update = true;` 216 (aligned 31), the
// sample decision as `if (sample time == NONE) sample = true; else { thresholds }` 166 (aligned 26: positional only).
// M3 lane 6 r206 (fast with 0x3d2c0 and 0xd1850, both matched; control 21, update right after the zero return re-measured
// 216): the kept order with a redundant `update = false;` added at the top of the not-force arm 222 (object straight into
// EBX, retail's homes and ESI/EDI timestamps, but the initialiser is then dead: the false store moves into that arm and the
// force arm has no reload); that with update after the zero return as well 222; the arms inverted (`if (!force) { update =
// false; if (hidden) return; } else update = true;`) 223; `bool update;` declared bare ahead of update elapsed and set in
// both arms 222; declared bare right before the force test, set in both arms 222.
// M3 lane 3 r277 (fast with 0x3d2c0, 0xd1850, 0xd4080, 0x3e4e0 and 0x3db00; control 21): the object typed through the
// existing object header and object views (include/unknown_0bad50.h, the hidden test on the word flags' 0x100 bit) 21
// (same code); the update-time test only while update is still false 201 (836 bytes); the not-force arm first with the
// hidden return in its own braces 25; the force arm as `update = force` 52; the zero return and the negative clamp
// nested under one `elapsed <= 0` test 46.
// M3 lane 13 r128 (screened, control 21): force as `long` 111 (839 B); the hidden test as `(bool)(object[0xc1] & 1)` 21
// (same code); the clamp ahead of `bool update = false;` with the not-force arm first (hidden return in braces, `else update
// = true;`) 28; `bool update = false, force = ...;` 218 (the update-first code); update as `byte` 21 (same code); re-measured
// update between update elapsed and the object 216.
// M3 lane 15 r116 (fast with 0xd1850 and 0x3db00, both MATCH; control 21, aligned 16): diagnostic, 0 to 7 dead initialised
// longs on `bool update = false;` right after the zero-elapsed return 216 each (the timestamps' ESI/EDI swap is not a
// symbol-count tie); the tail's update test through a `bool const &` binding 21, on update-first 216; force through a
// `bool const &` for its test 21 and for the 0xd1850 argument 21; the hidden test's object through a `byte *const &` 21, on
// update-first 216 (same code each); update assigned in both arms re-measured 222 (aligned: only the false store's place in
// the not-force arm and the missing force-arm reload differ); that with the object looked up again in the force arm 226 (813 B).
// M3 lane 15 r122 (fast with 0xd1850 and 0x3d2c0, both MATCH; control 21; update-first re-measured 218, where only the
// timestamps' ESI/EDI, the false store after the object's home store and the missing force-arm reload differ): on
// update-first, both timestamps named and declared update time first 219; the hidden return in its own braces under
// the else 218; the object through a named header-entry pointer 218 (same code each); update elapsed computed after the
// force flag 232. On the kept order, the two named timestamps declared update time first 35.
// M3 lane 3 r285 (h2m fast with 0x3d2c0 and 0xd1850, both MATCH; control 21, update-first re-measured 216): a redundant
// `update = false;` just ahead of `if (force)` 24 (the false store then follows the object's reload), the same on the
// update-first form 24; on update-first, `bool const force` 216 and the rest of the body nested under `if (elapsed)` 216
// (both the update-first code), the sample decision ahead of the force block 221.
// M3 lane 8 r206 (h2m fast with 0x3db00 and 0xd1850, both MATCH; control 21, aligned 12): the elapsed clamp between the
// force flag and `bool update = false;` 24 (aligned 12: the false store moves below the clamp); `bool update = false;` and
// the clamp ahead of force 239 (816 B); force computed ahead of the object lookup 241 (830 B); `bool update = false;`
// between the object lookup and force 218 (the update-first code: entry homes and EBX as retail, but ESI/EDI swapped for
// the two timestamps and the late object index, no force-arm reload); the hidden test through its own lookup with the
// object local declared after the force block 250 (838 B: the lookup is not merged).
// M3 lane 8 r208 (h2m fast with 0x3d2c0, 0x3db00, 0xd1850 and 0x3e4e0, all MATCH; control 21; `bool update = false;` just
// above force re-measured 218: entry, object EBX load and homes as retail, then the two timestamps in EDI/ESI, the false
// store after the object's home store and no force-arm reload): on that update-first form, the sample time read through a
// const reference to its field 218, the update time so 218, both 218, the sample time copied and bound by a const
// reference 218, force bound by a const reference for its test and the 0xd1850 argument 218 (same code each: none moves
// the timestamps' ESI/EDI tie).
// M3 lane 3 r288 (h2m fast with 0x3d2c0 and 0xd1850, both MATCH; control 21; update-first re-measured 218): force started
// false and set in an `if (!initialized || !valid)` with update first 237, with update right after the zero-elapsed return
// 235; the valid flag read once into a named local for the force test and the stationary test 168, that with update first
// 230, with update right after the zero-elapsed return 230. In the kept form the object's reload into EBX sits ahead of the
// force branch (both paths); retail reloads only in the force arm and keeps EBX from the lookup on the other path.
// M3 lane 1 r145 (h2m fast with 0xd1850, MATCH; control 21): the update-time test moved after the sample block 118; no
// update-time statement, its condition folded into the tail's `!update` test 217 (829 bytes); `bool update = force;`
// with one `if (!force && hidden) return;` 228; the hidden return first as `initialized && valid && hidden`, ahead of
// force, 228 (816 bytes); the hidden return deferred past the sample decision 74 (834 bytes). A compile-only build does
// not reproduce this function (87 aligned rows off).
// M3 lane 8 r216 (h2m fast with 0x3db00 and 0xd1850, both MATCH; control 21): force written out at its two uses (no
// named flag) 161 (first difference +0x21), the same on the update-first order 161; the object looked up right after the
// cache, ahead of the elapsed time, 124 (830 B); update elapsed computed between the object lookup and force 215;
// `bool update = false;` as the function's first statement 228, right after the cache lookup 228.
// M3 lane 16 r169 (h2m fast with 0xd1850 and 0x3d2c0, both MATCH; control 21): update typed `long` 65 (837 B); force as
// `!(cache->initialized && cache->valid)` 21 (same code); the hidden test in an else block through a `byte const *` copy of
// the object 21 (same code); the hidden bit read into a named bool next to `bool update = false;` 157 (829 B); the object's
// position named once as a `point3f *` for its three uses 245 (814 B).
// M3 lane 16 r171 (h2m fast; control 21; `bool update = false;` just above force re-measured 218): on that update-first
// form the hidden test on a fresh lookup 218 (the lookup merges; on the kept order 21, already listed); the object lookup
// ahead of update elapsed, then update and force (object, update elapsed, update, force) 186; on the kept order `bool update
// = force;` after the clamp with `if (!update && hidden) return;` 231; force renamed `stale` 21 and the object local renamed
// `body` 21 (name-order probes for the swapped homes: same code each).
// M3 lane 1 r152 (h2m fast with 0xd1850, MATCH; control 21): force started true and cleared in an `initialized && valid`
// arm holding the hidden return, update false ahead of it and set in the else arm, 240 (816 B); the object as `byte const *`
// 21 (same code); the update-time test as `update |= ...` 211 (842 B); force replaced by `current = initialized && valid`
// with `!current` at the force test and the 0xd1850 argument 106 (833 B); update started as the stale predicate and force
// as its copy, with one `if (!force && hidden) return;` 222.
// M3 lane 5 r230 (h2m fast with 0xd1850, MATCH; control 21; update-first re-measured 218, update right after the
// zero-elapsed return 216): the velocity vector declared at the top of the body 21, on update-first 218; the stationary
// test's delta declared at the top 21, on update-first 218; on the after-return form, update's two true stores through a
// byte cast of its address 216 and its false store so 216 (the address is seen through: update stays a candidate); on
// update-first, `bool sample;` declared right under update 218. Retail keeps the object in EBX from its lookup, stores
// its home after the false store and reloads it only in the force arm; the two homes are force 0x10, object 0x14.
// M3 lane 6 r228 (h2m fast with 0xd1850, MATCH; control 21): force started true and cleared under `initialized && valid`
// with no hidden return inside 49 (830 B); the object read by raw header arithmetic 21 (same code); the update-time test
// right after the hidden return 240; update declared ahead of force with the not-force arm first in braces (hidden
// return) and `else update = true;` 218; force ahead of the object lookup with update elapsed after the clamp 236.
// M3 lane 11 r154 (h2m fast with 0xd1850, MATCH; control 21, update-first 218, update right after the zero return 216):
// redundant paren pairs (1-3 around the blend products, or 1-3 around the two elapsed subtractions and the object index
// mask) on all three forms 21 / 218 / 216 each (the integer ties ignore the paren phase); a folded-looking `elapsed > 0`
// guard (not folded) on the threshold chain, the force block, the update-time test, or both of the first two: kept order
// 223 / 234 / 200 / 242, update-first 205 / 207 / 205 / 212; the cache lookup through a file-local inline or forceinline
// getter 21 / 21, a game-tick getter at the three reads 21, both 21, the same on update-first 218 each (same code); the
// stationary test as a file-local inline or forceinline helper (flag form or early-return form) 195 (831 B), on
// update-first 202; update-first with the force arm storing `update = force` 163.
// M3 lane 3 r298 (h2m fast with 0xd1850, MATCH; control 21): the elapsed clamp moved inside the sample-time NONE test
// (its only reader) 31; that with `bool update = false;` ahead of force 226; the update-time test moved into the
// not-force arm after the hidden return 242 (first +0x0); the blend clamp through the existing PIN_126660 macro 196 (882 B:
// the product is evaluated per use); a redundant `else update = false;` after the hidden return 222.
// M3 lane 12 r178 (h2m fast with 0xd1850 and 0x3d2c0, both MATCH; control 21, update right after the zero-elapsed return
// re-measured 216: its entry block is retail's instruction for instruction, left are the two timestamps and the late
// object index in EDI/ESI for ESI/EDI and the missing force-arm reload). Reading of retail's force arm: the object has
// a stack home and sits in EBX from its lookup to the hidden test; the force arm, which never reads it, loads EBX from
// that home again for the uses after the join, so its register range is cut in that arm. Tried for that reload, all on
// the after-return order unless noted: the stationary test's position through a fresh lookup 216, on the kept order 21
// (both merge with the first lookup: same code); a second pointer declared after the force block from a fresh lookup
// for the three later uses 216, on the kept order 21 (same code each); the object assigned from a fresh lookup in the
// force arm ahead of `update = true` 155 (the arm then stores EBX to the object's home where retail loads from it,
// the homes swap back to object 0x10 / force 0x14), after `update = true` 156; a second pointer set in both arms, from
// a fresh lookup in the force arm and from the object after the hidden return 211, from a fresh lookup in both 211,
// from the object in the force arm and a fresh lookup after the hidden return 211 (the object then takes ESI), that on
// the kept order 235; `if (!force && hidden) return;` then `if (force) update = true;` 216, the two statements the
// other way round 216, the hidden return nested under `if (!force)` then `if (force) update = true;` 216 (no reload).
// M3 lane 6 r233 (h2m fast with 0xd1850 and 0x3d2c0, both MATCH; control 21): `bool const force` 21; the object as a
// `byte *const` 21 (same code each); the update-time subtraction written inside its test (no update-elapsed local) 259
// (802 B: the subtraction moves to the test), the same with `bool update = false;` right after the zero-elapsed return
// 263; that update-first order with the object `byte *const` 216 (the update-first code).
// M3 lane 16 r182 (h2m fast with 0xd1850 and 0x3d2c0, both MATCH; control 21): the update-time test as two ifs (NONE, then
// `else if (update elapsed > 1)`) 21; the hidden test through a fresh element read of the header array 21; the header array
// as a named `s_3dd10_object_header *` local 21; the sample time named (`dword`) for the elapsed time and the NONE test 21
// (same code each); `else update = false;` as a third arm after the hidden return 222. Re-measured: update ahead of force
// 218, the not-force arm first in braces 25, the object looked up ahead of update elapsed 215.
// M3 lane 4 r262 (h2m fast with 0xd1850 and 0x3d2c0, both MATCH; control 21). Frame packer reading: the object's
// home counts four references before allocation (its store, one reload in each arm of the force test, the late reload)
// and the force flag's three, so the object's slot is made first and sits lowest; retail's three final references to
// the object's home (store, force-arm reload, late reload) would rank it below the force flag. A forced-ranking search over 102
// single decisions on the object's candidates (pieces, priorities, splits) finds nothing below 21, so the EAX head piece
// is decided before allocation. Forms: force typed `byte` 106 (833 B); force written with `== false` tests 21 (same
// code); force started true and cleared under `if (initialized && valid)` 49 (830 B); the hidden test through a `(bool)`
// cast 21 (same code); the force arm as `update = force;` 52.
// M3 lane 4 r263 (h2m fast with 0x3d2c0, 0xd1850 and 0x3e4e0; control 21): `update` typed `long` 65 (837 B); the
// 0xd1850 call's flag argument written as the two cache tests (the force local then used only by the update test) 237
// (845 B); the elapsed clamp moved inside the sample block (its only reader) 31, with `update` declared ahead of force
// 226; `update |= force;` with `if (!force && hidden) return;` 231. The frame packer puts the object (four spill
// references) in the lowest slot and the force flag (three) above it; retail has them the other way round, and forcing
// the object's first piece into EBX alone measures 22.
// M3 lane 15 r150 (h2m fast with 0xd1850 and 0x3d2c0, both MATCH; control 21). Allocator reading of the update-first
// form (216 here): the update time's candidate rises from 15 to 20 (its first block then references twelve candidates
// against eleven), so it is coloured before the 17-point candidate that takes EBX and picks ESI; on the kept order it is
// coloured after it, sees ESI scored 2000 and takes EDI, as retail. Forms: update first with the elapsed clamp after the
// force arm 232 (816 B); the clamp and the update-time difference both after the force arm 242; update declared ahead
// of force 218 (the update-first code); the hidden return tested ahead of force on `initialized && valid` with update
// started from force 224 (813 B); that with update first and `if (force) update = true;` 120 (first +0x8).
// M3 lane 6 r252 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). Allocator reading: the object's
// whole-function candidate ranks -7 (50 from its five referencing blocks, -57 over the 26 blocks of the sample chain it
// only lives through), so it is never coloured in the first pass; its split piece from the hidden test onward takes EBX
// and the head piece stays in EAX. Forms: the object as `byte const *` 21; the hidden test as `(... & 1) != 0` 21; the
// object through the existing object_get accessor 21 (same code each); its position named once for the three
// position uses (`point3f *position`), after the hidden return 230, beside the object lookup 245 (814 B). All restored.
// M3 lane 13 r167 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). Allocator reading of update-first (216):
// the update time ranks 20 (48 from its first block, which references twelve candidates there, less 2 for each block of
// the sample chain it only lives through, plus 8 at its NONE test) against 17 for the tail value that takes EBX; it needs
// 16 or less to leave ESI to the sample time as retail. Forms on main: the five priority thresholds written constant
// first (`400.0f < priority`) 21; force as `cache->initialized ? !cache->valid : true` 225; the body after the valid
// test nested under `if (cache->valid)` with no early return 21; the whole body nested under `if (elapsed)` (one exit)
// 21; the stationary compare written constant first 21 (all but the force form the same code); re-measured the not-force arm
// first in braces 25. All restored.
// M3 lane 11 r178 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). Allocator reading of main: the
// object's first-pass candidate earns 22 at its lookup block and loses 2 for each block of the sample chain it lives
// through, ending at -1, so it is never coloured whole. A forced-ranking search on `bool update = false;` right after
// the zero-elapsed return (216, 30 builds): best 208, nothing near a match. Forms: that update-first order with the
// object looked up ahead of update elapsed 187, with update elapsed moved after force as well 232; the kept order with
// update elapsed computed after force, right above `update`, 171; both elapsed subtractions on `(long)` operands 21; the
// cache and object pointers `*const` 21 (same code each). Body unchanged.
// M3 lane 12 r201 (fast screen with 0xd1850; control 21). Allocator reading: on main the object ranks -7 (its lookup block
// references 11 candidates); with `bool update = false;` in that block (update first) it references 12, the object ranks +2
// and takes EBX from its lookup as retail, but the update time then ranks 20 against 17 for the tail value and takes ESI;
// retail's update is no allocation candidate at all (round 137's diagnostic), which no natural spelling gives. Forms: the
// not-force arm first in braces re-measured 25 (a forced-ranking search over 40 decisions on it: best 25); `bool update =
// false;` as the first statement re-measured 228; on update first, a forced-ranking search over 24 decisions on the two
// timestamps and the tail value: best 208 (the update time at 16 alone gives 208); `if (force) update = true;` then a
// separate `if (!force && hidden) return;` 21 (same code); the object read through a named pointer to its header entry 21
// (same code). Body unchanged.
// M3 lane 13 r171 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21): `update |= force;` with the hidden
// return on `!force` 231; the update-time test written `update_elapsed > 1 || update_time == NONE` 25 (the two compares
// swap, nothing else moves); update computed once at that test from force and both conditions 220 (829 B); the hidden
// return nested under `if (initialized && valid)` with `update = true` in the else 150 (836 B); the update-time test as
// two separate ifs 199 (833 B). Body unchanged.
// M3 lane 13 r173 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). The object read as a by-value record
// (the form that gave 0xbd090's and 0x12e290's register copies) does not apply here, the object is a plain spilled
// pointer: the lookup through an inline accessor returning the header's object field as a one-pointer record into the
// plain pointer local 21 (same code); a record local read at each use 21 (same code); a second pointer from the record
// read for the three position uses 147; the record lookup with `bool update = false;` ahead of it, into a record local
// or the plain local 216 / 216; a record local for the position uses beside the plain pointer 147. A forced-ranking
// search (52 forced compiles over the object, force, update and update-elapsed candidates' ranks, register picks and
// reload placements): none below 21 (the object ranks -7 in its pass; raised, it changes the frame).
// M3 lane 2 r168 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). Allocator reading of update-first (218):
// the update time ranks 20 and is coloured ahead of the tail's current-record pointer (17), taking ESI; on main it ranks
// 15, comes after that pointer, sees ESI scored 2000 and takes EDI as retail (the sample time ranks 8 in both). Forms:
// the tail test with `!update` first 27, with the g_467464 test first 24; update-first with `!update` first in
// the tail 218; update first, then force, then the object lookup 163 (831 B); the tail's arms exchanged (the copy under
// `!initialized || !g_467464 || update`) 21.
// M3 lane 15 r163 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21; `bool update = false;` right after the
// zero-elapsed return re-measured 216, just ahead of force 218). Ledger of the update-first forms, block by block: the
// update time is 20 = 48 in its first block (definition and use, cost 4, twelve candidates there: the masked index, the
// object, the header array, the current time, update elapsed, the update time, the cache, the object index, update, and
// the constants 0xffff, 0 and 1, the 1 being placed there for the force arms below) + 4 at its NONE test - 32 over fifteen
// blocks it lives through; the tail's current-record pointer is 17 = 10 + 12 + 8 + 10 over its four referencing blocks
// - 23 (the parent block alone -14). At 17 or below the update time would colour after that pointer and take EDI as
// retail. Forms on update after the return: update as a one-element array 216 (scalar-replaced, the same code); the
// tail's current and target pointers declared ahead of the blend test with the copy as `*current = *target` and the
// 0xd4080 call given `current` 217, without the call change 217; only the current pointer declared there, copy and
// call through it 209, the copy only 209 (the timestamps still swap ESI/EDI in each); the two pointers declared ahead
// of the blend test on main's order 94. Diagnostic (a volatile local, restored at once): update volatile after the
// return re-measured 208. Body unchanged.
// M3 lane 14 r175 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). Diagnostic (a reused variable, not
// keepable): one variable carrying the current time and then reduced in place to the update elapsed (`update_elapsed =
// g_4ba034; elapsed = update_elapsed - sample time; ...; update_elapsed -= update time`), with `bool update = false;`
// right after the zero-elapsed return, 208, aligned 1: every instruction is retail's except the force arm's `mov ebx,
// [esp + 0x14]` reload (the same state as round 137's volatile diagnostic). So retail's entry block references eleven
// candidates with the false store in it, and update can be an ordinary candidate there: any one candidate fewer in
// that block gives the two timestamps their ESI/EDI. The same with update ahead of force 210; on the kept order 28. A
// forced-ranking search on that 208 form (27 reload decisions and 14 others): none adds the reload. Forms,
// each the same code as its base: a second pointer copied from the object in both arms of the force test for the three
// position uses 21, with update after the return 216; that pointer initialised from the object and assigned again in
// the force arm only 21; force declared bare and set by an if/else with update's initialiser ahead of it 218; the rest
// of the body in a bare block that declares update 216; the update time read into the elapsed variable and subtracted
// in place 216; both times as named dwords 216; the force block as a file-local inline taking update by reference, by
// pointer, or the object by const reference as well: on the kept order 21, after the return 216, on the diagnostic 208.
// A skip/track/refresh selection 221, from an eligibility query 221, carried to the update-time test 203.
// Sampling and replacement decisions together 39; both filled at the visibility test 234, with the timestamp
// decision included 301. Both ages measured at one tick 238, with the three-way eligibility query 230.
// The shared squared point-distance call 21. Timestamping and publishing through a position-taking sample
// operation 295. Returning cache validity from the stationary or sampled path 362. A visibility lookup
// returning the eligible object 251, with shared squared distance 251. An optional previous position 192,
// with a separate sample commit 289. Position-based interpolation 549, with validity-returning sampling 643.
// Full replacement carried as the copy destination 214 or its source 190; optional interpolation destination
// 178 or target 235. Priority selected by age bracket 285, age/priority admission pairs 133. Wrapping update
// age window 200; replacement initialized from freshness 244, freshness kept until the blend decision 257.
// M3 lane 8 r260 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21): both elapsed times through a file-local
// inline `time_since(stamp)` returning the global time minus the stamp 21 (same code), with `bool update = false;` ahead
// of force 218; the priority ladder as a file-local inline returning the interval (3, 6, 9, 15, 45, 60) compared once
// with the elapsed time 303 (758 B: the shared `setg` tail becomes a compare per arm); force from a file-local inline
// reset test on the cache 21 (same code), with update ahead of it 218. Body unchanged.
// Separate parented and parentless lighting publication 76, with early update initialization 214.
// Independent parent and tag flag contributions in the parent arm 77/227 on those two entries.
// Retaining the parent tag to publication 186, evaluating both flag contributions 81. Unparented
// publication first 74. Current query carried to both calls 221, with early update 222. The
// direct parent publications retain the object/force spill difference or swap the timestamps.
// The object pointer and force flag still exchange homes, and the object reload precedes the force
// branch. Retail reloads only on the forced path. Pending query target 176, pending cache 21,
// pending position destination 91, accepted object position 167, accepted cache 21, early refresh
// with pending cache 216, early refresh with accepted cache 216, update age from sample age 235,
// same interval with early refresh 67, sample age from update age 229, update-clock origin with
// early refresh 183, update age from sample endpoint 67, retained start and endpoint 67, same-tick
// test after both ages 229, raw timestamp comparison before endpoint recovery 241.
// M3 lane 8 r262 (fast with 0x3d2c0 and 0xd1850, both MATCH; control 21). Frame reading: the frame is under 0x80, so
// slots keep their creation order, and same-size homes are packed by reference count: here the object's home has 4
// (first at the lookup) and the force flag's 3, so the object's slot is created first and sits lowest, where retail has
// the force flag; on update-first the object's home has 2 and the order is retail's. Both builds' final code touches the
// object's home three times and the flag's twice, so the counts differ through where the object's reload is placed
// (ours ahead of the force branch, retail's in the force arm). On update-first the update time ranks 20 against the
// sample time's 8 (its block holds twelve candidates), so it takes ESI; on main it carries an ESI penalty and falls to
// EDI as in retail. A forced-ranking search over 97 single decisions moves nothing. Forms: update first with the force
// flag from a named readiness bool 211; the force flag testing valid before initialized 229 (829 B), with update first
// 187; the force arm braced with the hidden test through a char read 21 (same code); update first and initialised from
// the update-time test, the force arm setting it 267 (799 B). Body unchanged.
// M3 lane 5 r274 (H2M_FAST; control 21): re-measured `bool update = false;` ahead of force 218; on it a forced-ranking
// search's best single decision is the update timestamp taking EDI (210); its other gaps are the object's home store
// ahead of the false store and retail's EBX reload of the object in the force arm. Forms: on that order the update
// elapsed computed after force 232, written at its only test 263 (802 B); `if (!force && flag) return;` then
// `bool update = force;` after the clamp 246 (804 B); the object pointer to const 21; the object's header entry
// through a pointer local 21 (the last two the same code). Body unchanged.
// Rebinding the child object pointer, handle, both, or a local handle to the parent
// scored 21 with the original update timing and 216 with update initialized after the
// elapsed guard. Rebinding the header, alone or with the object, also scored 21/216.
// Reusing the native header ordinal scored 231/236. A nullable parent header or object
// cell scored 169/195 each. The child spill and the taken arm's reload still differ.
// On force, an absent update stamp with the original age scored 232, with its age measured
// later 259, testing only a present stamp 262, and selecting the stamp on admission 258.
// Optional prior-cache forms scored 241/219/253. A two-tick stale interval scored 234/246/263,
// an expired clock origin 259/248, and measuring only a present stamp 243. Retaining a recent
// stamp or eligible cache scored 257/247. An explicit early update flag with the absent stamp
// or optional cache scored 218/237. Resolving absence at admission scored 242/198, resolving
// staleness there 233/200, and initializing replacement from absence or staleness 225/215.
// The child and force homes still differ, as does the reload on the forced branch.
// Resolving the fastest or slowest sample age before the priority tests scored 202/241,
// both age limits together 246/230 with late/early update initialization. Counting intervening
// ticks scored 236. Selecting the first due tick scored 228/227, testing it within each tier
// 79, or using the signed half-cycle window 259/239. On clock rollback, rebasing the sample
// origin gave 244/247 with an elapsed or due-tick test; advancing the sample clock gave
// 232/239. The early update can give the child EBX but exchanges the two clock registers.
// M3 lane 16 r222 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). The blend tail's two pointer locals written
// out as `&cache->current` / `&cache->target` at each use 176, with `bool update = false;` after the zero return or ahead
// of the reinitialise flag (`!initialized || !valid`) 244 each (809 B); only the target written out 165, with update after the zero return 215. Body unchanged.
// The child still spills through EAX and its stack home trades with the force byte.
// Splitting the tiers at priority 100, 50 or 200 scored 30/207, 34/207, 26/207 with
// leaf decisions or one interval comparison. At 100, early replacement gave 216/232.
// Splitting first on an age of six, nine or fifteen ticks scored 236/236/236, with
// early replacement at nine ticks 218. Readiness as three states or independent initialization and
// position bits scored 255/247 or 244/242 with late/early replacement. Using
// one prior position or cache for refresh admission and movement gave 260/248 or 239/244.
// Testing the slowest pair by its shorter or longer age first gave 239/220 or 238/220
// with late/early replacement. Testing the three slowest at their minimum ages gave 233/230.
// Carrying the child, its position, the current record or the target record from visibility
// admission to interpolation scored 234/236/166/184. Retaining each at entry and clearing it
// on replacement scored 235/235/178/235. Admitting each after the clock tests scored
// 222/182/202/175. The child then loaded in EBX with the clocks in ESI/EDI, but the frame
// shrank to 0x10 and the force byte moved to +0x24. Keeping the original force arm scored
// 235/213 for the child/position selected after replacement and 213/214 when admitted by
// the early replacement decision and update stamp together.
// M3 lane 8 r271 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21): declaration places, to test whether the
// slot or candidate creation order moves the object and reinitialise-flag homes: `bool sample = true;` at the function
// top 255 (852 B); `stationary` declared at the top and cleared at the sample block's top 21; `special` and `type`
// declared bare at the top 21; both elapsed times declared together ahead of the first subtraction 21; the reinitialise
// flag declared bare at the top 21
// (the 21s the same code). Body unchanged.
// Rebuilding the child handle from its slot and caller generation scored 233/233 with
// late/early replacement. Taking the ordinal from the resolved header before visibility
// scored 276/275, after the cadence tests 282/280, or only for a moving sample 293/285.
// Carrying the reconstructed sample handle into motion testing scored 294/317, recovering
// it from the 12-byte header displacement 256/261. The separate slot and generation
// give the initial child load EBX but enlarge the frame to 0x1c.
// M3 lane 4 r301 (H2M_FAST with 0xd1850 and 0x3db00, both MATCH; control 21). Allocator reading of main: `update` stays
// a candidate that is never coloured, but EBX is its only free register, so the candidates coloured before it score
// EBX +800; the object's whole candidate is never coloured and only its piece from the force test onward takes EBX.
// Forms: `if (force) update = true;` then `if (!update && hidden) return;` 21 (same code); force computed ahead of the
// object lookup, `if (!force && hidden) return;` right after the lookup, then update, the clamp and `if (force) update
// = true;` 78; `bool update = false;` right after the zero-elapsed return, then the object lookup, update elapsed and
// force 187; the clamp written `elapsed <= 0` 22 (jg for jge only); that clamp on the update-first order 219. Body
// unchanged.
// Carrying a replacement slot (cache or child, late/early update) gave 241/159/161/224, a forced slot
// 246/244/239/237, a reusable slot 246/244/239/238. Sampling by slot, a slot per priority tier, blending
// by slot, sample plus blend, or copying through the replacement slot gave 224/268/218/256/289, with
// early update 218/265/253/256/278. The forced child slot saves EBX at ESP+0x14 and compares the sample time in memory.
// The effective visibility byte before/after setting update, the optional flag field in either branch order,
// or its absence at the query gave 223/225/227/227/250, with early update 167/206/209/209/232. Update from readiness gave 241.
// At 206 the early zero, ESI/EDI clocks, both homes and the forced EBX reload all agree. The forced arm
// clears AL and tests it, and the normal arm fetches the visibility byte separately (831 bytes).
// Testing the bit at the read, short-circuit rejection/admission, or assigning the byte/rejection/admission in
// both arms gave 207/216/216/207/208/138. Clear byte or predicate by default gave 222/208, reuse arm first 207/207.
// A bypass outside the flag range (absent, negative, high bit, greater than the maximum, one past) and
// carrying absence or the high bit into the query gave 210/209/212/121/121/238/243 for a byte and 211/121/215/122/122/238/241 for a word.
// Alternating age/priority tests starting fast or slow, intersecting the limits fast or slow, and rejecting
// at the first failed limit gave 220/221/220/221/221, with early update 133/133/133/133/196.
// On the effective byte, clamping after the flags, after marking update, after admission, or inside the
// prior-sample test gave 177/222/222/222. A separate clamped age before/after flags or after admission gave 219/187/230.
// Taking the field address at lookup, at the clamp or in the reuse arm, then reading the flags in the reuse arm,
// gave 216/216/216/216 for a byte and 216/216/216/216 for a word. Original child lookup and branch retained.
// M3 lane 14 r197 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). Lead 1, not kept (three match-only
// parts, one row still differs; the fast check agrees): (a) the round 175 diagnostic entry, one variable carrying the
// current time (`long update_elapsed = g_4ba034; long elapsed = update_elapsed - cache->sample_time; if (!elapsed)
// return; bool update = false; update_elapsed -= cache->update_time;`), re-measured 208; (b) the force flag and the
// object pointer as the two fields, in that order, of one local record (`state.force`, `state.object`): the homes
// are then retail's (force 0x10, object 0x14) whatever their reference counts; (c) `state.object` assigned again from
// a fresh lookup in the force arm ahead of `update = true`. With all three every instruction is retail's except the
// force arm's `mov [esp + 0x14], ebx`, where retail has `mov ebx, [esp + 0x14]` (the same bytes but the opcode): our
// second definition stores the register to the home, retail loads the register from it. Parts alone and other
// combinations: (b) on the kept order 19 (homes right, the object still loads into EAX and reloads ahead of the
// force branch), on `bool update = false;` after the zero return 216, on (a) 208; (a)+(c) without the record 5 (homes
// swapped back); (a)+(b) with the fresh lookup after `update = true` 2, in the else arm after the hidden return 6
// (the store moves there), in both arms 138 (829 B), the hidden test through a fresh lookup 214; (a) with a plain
// object local beside the record and `object = state.object` in the force arm 214 (the record's field is forwarded
// and dropped, frame 0x10). For the load: `__assume(object != NULL)` in the force arm on the after-return order 216,
// on (a) 208 (same code each); a second pointer for the three position uses set in both arms on (a), from the object
// and a fresh lookup 140 either way round, from two fresh lookups 140, from the object twice 208; the hidden test
// through a fresh lookup on (a) 208; on (a)+(b) a one-pointer record nested in the record and read by value through
// a file-local inline in the force arm, into a plain local, into the position uses, or copied onto itself, 208 each
// (a by-value copy of a local record's field folds), with the plain local declared at the top 142 / 24. Reading: the
// row is a piece boundary of the object's register range at the force arm (a second definition gives the boundary but
// writes the home); no read of the home survives forwarding there. Body unchanged.
// M3 lane 15 r190 (fast screen with 0xd1850, 0x3d2c0, 0x3db00 and 0x3e4e0, all MATCH; control 21, aligned 12). The
// force test with the not-force arm written first (`if (!force) { hidden return } else update = true;`) on the kept
// order 25 (the hidden test is laid out ahead of the force arm, not retail's layout), on `bool update = false;` right
// after the zero-elapsed return 216, the same code as that form's re-measure (216). The entry block's ledger on the
// after-return form names its twelve candidates: the cache, the current time, the update time, update elapsed, the
// object index, the masked index, the header array, the object, update and the constants 0xffff, 0 and 1 (the 1 is
// materialised there because that block dominates every use of it). One fewer by a third route, the header index
// written `(word)object_index`: after the return 235 (aligned 11: the two timestamps then take retail's ESI/EDI as
// they do with the round 175 time variable, but the index loads as `movzx eax, word ptr [esp + 0x24]` where retail has
// the dword load and `and eax, 0xffff`, and the force arm's reload is still missing), on the kept order 230. So three
// different candidates removed from that block (update, the current time, the mask constant) each give the timestamps
// their registers, and none of the three is retail's source. Stack homes against local names: force renamed `reset`,
// the object renamed `data`, the pair as `z_force`/`a_object` and as `a_force`/`z_object`, 21 each with the same
// code, so the two homes do not follow the names. Body unchanged.
// M3 lane 5 r289 (fast screen with 0xd1850, 0x3d2c0, 0x3db00 and 0x3e4e0, all MATCH; control 21). Allocator reading on
// the round 175 time-variable entry (re-measured 208): the object's register range is cut by a walk over its blocks in
// layout order that tracks the registers still free; nothing empties that set in the force arm, so the range runs
// through it. A forced-ranking search over that walk's cut points: one forced cut at the end of the force arm's block
// is a byte match (the reload then sits on that arm's exit edge); the cut one block later (the hidden-test arm) puts
// the reload at the join (6); forced priority changes of the force byte and of the object's pieces leave 208. So
// retail's object range ends at the force arm's exit and nowhere else. A source form that gives that cut: the force
// byte used in the force arm. On the time-variable entry, `if (force) update = force;` 32: every instruction is
// retail's, the force arm's reload included, except that arm's store, `mov [esp + 0x28], al` for retail's
// `mov byte ptr [esp + 0x28], 1` (the force byte's register range then reaches into the arm and the object's piece
// is split again when that byte takes EAX). `update |= force` there 32 (same code). The same arm on the kept order 52,
// on `bool update = false;` after the zero return 161. Forms meant to keep the byte live with a constant store, all
// on the time-variable entry: `update = true; force = true;` 33 (829 B: a second constant store, no reload);
// `if (force == true) update = force;` 210 (cmp al, 1); `update = !!force` 208; `__assume(force == true); update =
// force;` 208 (both fold early, the time-variable entry's code); `update = force;` ahead of a combined `!force &&
// hidden` return 233. The sample flag: set true in each arm 208 (merged to the join, same code); declared true ahead
// of the force test 186. Re-measured: the fresh lookup in the force arm on the time-variable entry 5. Reading: the
// row needs a value in EAX that is live into the force arm while the arm's store stays a constant. Body unchanged.
// M3 lane 6 r288 (fast screen with 0xd1850, 0x3d2c0, 0x3db00 and 0x3e4e0, all MATCH; control 21). Round 289's lead
// re-measured: the time-variable entry with `if (force) update = force;` 32, one real row (the force arm's `mov [esp +
// 0x28], al` for retail's immediate 1; the other rows shift with that byte). A forced-ranking search on it (16
// decisions: colouring order, picks, cuts, reload flags) leaves 32 in each: the stored value is the force byte
// itself, not an allocator choice, so retail's arm stores a constant while something else keeps EAX live there.
// On that entry: `bool update = false;` after the force flag 59; the update time subtracted ahead of the update
// declaration 32 (same code); `update` assigned in both arms (force, false) 59, (true, false) 228; the object
// lookup ahead of the update declaration 164. Body unchanged.
// M3 lane 15 r192 (fast screen with 0xd1850, 0x3d2c0, 0x3db00 and 0x3e4e0, all MATCH; control 21). Frame packer reading
// on main: the 4-byte objects pack by references, object 4 (its store, the force arm's reload, the hidden test's read
// and the distance call's read) ahead of force 3 (its two arm stores and the 0xd1850 argument), so the object takes
// the lower home; retail's object is read from its home three times (store, the reload in the force arm, distance call; the
// hidden test reads EBX), which ties force at 3, and force reaches 3 first: retail's order follows from that one
// register-held read, not from a declaration. Forms: `bool force = false; if (!initialized || !valid) force = true;`
// 49 (830 B); force by an if/else on `initialized && valid` 21 (same code); one `now` read of the time with `bool
// update = false;` right after the zero return 216; that with force by default 235; force by default after `bool
// update = false;` on the kept order 237. Body unchanged.
// M3 lane 11 r210 (fast screen with 0xd1850, 0x3d2c0, 0x3db00 and 0x3e4e0, all MATCH; control 21). Allocator reading on
// main: `update` is a candidate that is never coloured (its weighted cost is not positive), and the object's main piece
// takes EBX only once every other register is gone. Forms: the force arm as `update = !update;` 21 and as `update =
// (bool)(force != 0);` 21 (both the same code: each folds to the constant store); `bool update = false;` after the
// elapsed clamp 24; `update = update || force;` followed by a combined not-force hidden return 223; a third arm `else
// update = false;` after the hidden return 222. Body unchanged.
// M3 lane 6 r293 (fast screen with 0xd1850 and 0x3d2c0, both MATCH; control 21): inline-helper boundaries, to give the
// flag parameter and the object fresh parameter symbols: everything after the hidden return as a `__forceinline` helper 230
// (835 B); the tail from the valid test as one 175 (849 B); the sample decision, stationary test and sample call as one
// (the update-time test left in place) 240; only the blend step as one 21 (same code); the clamp as `elapsed < 1` 51
// (829 B: a compare with 1). Body unchanged.
// M3 lane 13 r201 (h2m fast with 0xd1850, 0x3d2c0, 0x3db00 and 0x3e4e0, all MATCH; control 21, `bool update = false;`
// right after the zero-elapsed return re-measured 216). Types of the time values, to remove a candidate from the entry
// block: one `long now` read of the game time for both elapsed values 21, with update after the return 216; update
// elapsed held as an unsigned `dword` with its test on `(long)update_elapsed` 21, with update after the return 216
// (same code each). The sample flag's `true` initialiser moved ahead of the force test, so a value is live in a
// register through the force arm (where retail reloads the object): right after `bool update = false;` 30 (the force
// byte moves to BL, still no reload), the same on update after the return 216 (836 B), right after the elapsed clamp
// 58, that on update after the return 52. Body unchanged.
// M3 lane 13 r204 (reduced-image screen with 0xd1850, 0x3d2c0, 0x3db00 and 0x3e4e0, all MATCH; control 21). Allocator reading on
// main: the object's whole-range candidate is never coloured (live through 34 blocks with no weighted reference), so
// the entry load goes through a scratch register and only a later piece, from the force test on, takes EBX. With
// `update` declared ahead of `force` (re-measured 218) the object is one unsplit EBX piece (no force-arm reload) and
// the update timestamp, no longer scored off ESI, takes it ahead of the sample timestamp. Forms: the force flag as
// `!(cache->initialized && cache->valid)` 21 (same code); the force/hidden arms swapped (`if (!force) { if (hidden)
// return; } else update = true;`) 25; `if (!force && hidden) return;` then `if (force) update = true;` 25; `bool
// update = force;` with that hidden return 228; the elapsed clamp ahead of the force computation 172. Body unchanged.
// M3 lane 3 r361 (reduced-image screen with 0xd1850 and 0x3d2c0, both MATCH; control 21). The round 175 time-variable
// entry re-measured 208 at 828 B: aligned, it is retail's code but for one row, the force arm's reload of the object
// (`mov ebx, [esp + 0x14]`). Allocator reading of that row: the object's range is cut at the force arm only when the
// force byte's register piece is still live through that arm and is coloured ahead of the object's walk; the walk
// then has EBX alone left from the force definition on, and the force arm, where the object is live but not
// referenced, falls out of the piece. Diagnostics on that entry, a store of the force byte to a spare cache byte:
// inside the force arm 210 (834 B) and at the join after both arms 206 (834 B) each give retail's force arm exactly,
// reload included, the only extra row being the diagnostic store; the same store ahead of the elapsed clamp (the
// byte's priority raised, its range unchanged) 36 (830 B) gives no reload. So the row follows the byte's range, not
// its rank: a forced-ranking search over twelve priority decisions on that entry leaves 207 or 208. Natural forms
// on that entry, 208 each with the same code: the sample flag started as a copy of the force flag and set true at
// the join; the force local reused as the sample flag with the call's argument taken as a copy ahead of the clamp;
// a combined not-force hidden return followed by `if (force) update = true;`. On `bool update = false;` right after
// the zero-elapsed return (re-measured 216): both elapsed reads of the game time through an offset from a
// neighbouring global 243 (813 B, frame 0x10; the time becomes a plain temp). Body unchanged.
// M3 lane 15 r203 (reduced-image screen with 0xd1850 and 0x3d2c0, both MATCH; control 21; a forced-ranking search on
// main over three decisions found nothing below 21): the cache index masked as `(word)cache_index` 241 (first +0x12);
// the hidden-object bit in a named bool inside the not-force arm 21 (same code); the two timestamps typed `long` in the
// cache record with plain NONE tests 21 (same code, 0x3d2c0 still matches); the interpolation test inverted with the
// copy arm first 21 (same code); the sampler's result tested `!= 0` without the byte cast 22. Body unchanged.
// M3 lane 7 r282 (fast screen with 0xd1850, MATCH; control 21). No-code references to the force byte at the join, meant
// to keep its register piece live through the force arm: `__assume(force || !(object[0xc1] & 1))` 21, the same on the
// round 175 time-variable entry 208 (both dropped before allocation, same code); `__assume(object != NULL)` after the
// lookup 21 (same code); a redundant `else force = false;` after the hidden return 226 (833 B). Probe, not equivalent:
// the thresholds only when `!force` 229 (836 B). Body unchanged.
// M3 lane 8 r291 (fast screen with 0xd1850, MATCH; control 21). On the round 175 time-variable entry (re-measured 208,
// aligned: only the force arm's reload of the object is missing; the object's later register piece covers the force arm,
// the force byte's ends at its test): `if (force) update = true;` then `if (!force && hidden) return;` 208 (same code);
// the update-time test only while `!update` 211 (832 B); the sample flag as `if (sample time == NONE) sample = true;
// else { thresholds }` 39 (828 B: the threshold chain's branches invert, the reload still missing), the same on the kept
// order 221 (830 B); the hidden return on `!force` ahead of the clamp with `if (force) update = true;` after it 218; the
// force flag folded into the update-time test with the hidden return on `!force` 212 (829 B). Body unchanged.
// M3 lane 7 r285 (fast screen with 0xd1850 and 0x3d2c0, both MATCH each run; control 21): the cache's initialized and
// valid flags read into named bools at entry for the force flag 21 (same code); the hidden bit read into a named bool
// beside the object lookup 237 (833 B, first +0x0); the object fetched through a pointer to its header element 21 (same
// code); update started from the update-time test ahead of the force flag (`bool update = update time == NONE ||
// update elapsed > 1;`, the later test dropped) 227 (first +0x0); the negative clamp as `elapsed = elapsed < 0 ? 1 :
// elapsed;` 21 (same code). Body unchanged.
// @retail 0x3dfe0
void function_3dfe0(long cache_index, long object_index, real priority)
{
    s_3dfe0_cache *cache = (s_3dfe0_cache *)(g_509434->data + (cache_index & 0xffff) * 0x100);
    long elapsed = g_4ba034 - cache->sample_time;
    if (!elapsed) return;
    long update_elapsed = g_4ba034 - cache->update_time;
    byte *object = ((s_3dd10_object_header *)g_4e0300->data)[object_index & 0xffff].object;
    bool force = !cache->initialized || !cache->valid;
    bool update = false;
    if (elapsed < 0) elapsed = 1;
    if (force) update = true;
    else if (object[0xc1] & 1) return;
    bool sample = true;
    if (cache->sample_time != (dword)NONE)
    {
        if (priority > 400.0f) sample = elapsed > 3;
        else if (priority > 200.0f) sample = elapsed > 6;
        else if (priority > 100.0f) sample = elapsed > 9;
        else if (priority > 50.0f) sample = elapsed > 15;
        else if (priority > 10.0f) sample = elapsed > 45;
        else sample = elapsed > 60;
    }
    if (cache->update_time == (dword)NONE || update_elapsed > 1) update = true;
    if (sample)
    {
        bool stationary = false;
        if (cache->valid)
        {
            vector3f delta;
            vector3d_from_points3d(&cache->position, (point3f *)(object + 0x30), &delta);
            stationary = dot3f(&delta, &delta) < 0.002500000176951289f;
        }
        if (!stationary)
        {
            cache->sample_time = g_4ba034;
            if ((byte)function_d1850(object_index, force, &cache->target))
            {
                cache->valid = true;
                cache->position = *(point3f *)(object + 0x30);
            }
        }
    }
    if (!cache->valid) return;
    if (cache->initialized && g_467464 && !update)
    {
        s_effect_color_query *current = &cache->current;
        s_effect_color_query const *target = &cache->target;
        vector3f velocity;
        function_ba1d0(object_index, &velocity, 0);
        real blend = (magnitude3d(&velocity) - 0.15000000596046448f) * 0.03350083902478218f;
        if (blend < 0.0f) blend = 0.0f;
        else if (blend > 1.0f) blend = 1.0f;
        if (blend > 0.0f ||
            (distance3d(&cache->position, (point3f *)(object + 0x30)) > 0.05000000074505806f && blend > 0.0f) ||
            function_badc0(object_index, 0x80))
        {
            real half = blend * 0.5f;
            function_3e5a0((vector3f *)current, (vector3f const *)target, blend * 0.009999999776482582f);
            function_3e4e0(&current->color_b, &target->color_b, half);
            function_3e4e0(&current->color_a, &target->color_a, half);
        }
    }
    else
        cache->current = cache->target;
    long special = 0;
    long type = NONE;
    if (cache->parent != NONE)
    {
        byte *parent = ((s_3dd10_object_header *)g_4e0300->data)[cache->parent & 0xffff].object;
        s_object_definition *definition = (s_object_definition *)g_4e3b44[*(long *)parent & 0xffff].bytes;
        type = definition->object_type;
        if ((bool)(((*(dword *)(parent + 4)) >> 13) & 1)) special = 1;
        if ((bool)((definition->flags >> 1) & 1)) special |= 1;
    }
    function_d4080(type, &cache->current, special, &cache->lighting);
    cache->initialized = true;
}
