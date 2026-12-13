// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1D6560.CPP: per-object physics setup: which entries of an object's
   physics model hold (judged by its damage sections), and the layer each of
   its rigid bodies collides in */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_1cec30.h"

/* a damage section an entry depends on (0xc bytes) */
struct s_physics_entry_section
{
	short key_a;
	short key_b;
	byte flags;
	byte unknown05[0xc - 5];
};

/* an entry of the physics model (0x18 bytes) */
struct s_physics_entry
{
	byte unknown00[8];
	long section_count;
	s_physics_entry_section *sections;
	byte unknown10[0x18 - 0x10];
};

/* a rigid body of the physics model (0x90 bytes) */
struct s_physics_rigid_body
{
	byte unknown00[0x18];
	byte flags;
	byte unknown19[0x90 - 0x19];
};

struct s_physics_model
{
	byte unknown00[0x30];
	long entry_count;
	s_physics_entry *entries;
	byte unknown38[4];
	s_physics_rigid_body *rigid_bodies;
};

struct s_physics_model_owner
{
	byte unknown00[0x48];
	s_physics_model *model;
};

struct s_physics_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

bool function_db540(long object_index, long key_a, long key_b);

/* sets the bit of each entry that has no sections, or one of whose flagged
   sections is gone; clears the others */
PRIVATE __forceinline bool function_1d6561(s_havok_component const *arg_0, s_physics_entry_section const *arg_1)
{
    long local_0 = *(volatile long const *)&arg_0->object_index;
    return function_db540(local_0, arg_1->key_a, arg_1->key_b);
}

// @retail 0x1d6560
void __stdcall function_1d6560(s_havok_component *component, s_physics_model_owner *owner, dword *mask)
{
	long i;

	for (i = 0; i < owner->model->entry_count; i++)
	{
		s_physics_entry *entry = &owner->model->entries[i];

		mask[i >> 5] &= ~(1 << (i & 31));
		if (entry->section_count == 0)
		{
			mask[i >> 5] |= 1 << (i & 31);
		}
		else
		{
			long j;

			for (j = 0; j < entry->section_count; j++)
			{
				s_physics_entry_section *section = &entry->sections[j];

				if ((section->flags & 1) && !function_1d6561(component, section))
				{
					mask[i >> 5] |= 1 << (i & 31);
					break;
				}
			}
		}
	}
}

/* the collision layer of one of the object's rigid bodies, by object type */
// score 96 (was 96; m3 lane 2 r139 and m3 lane 13 r149 unchanged, their lines just above the marker): The object type is read in both kind routes and the build starts with the owner chain. Retail reads the header data and type once at entry and keeps the body in ESI.
// MiniMax D (11-20, round 132): no new form, no lower score (96): the body is unchanged. The permuter refuses this
// function in the reduced image (the reduced image scores 96 differing instructions, the full image 87), so the
// full-image search was run instead and it reached its time limit with no better form; the one-read type still needs
// the object index and the absolute index each used once, and every spelling of the type read that keeps the matched
// caller 0x1d5bf0 reads the type in both kind routes.
// MiniMax D (11-20): no new form, no lower score (96): the one-read form rebuilt (object index, absolute index, rigid
// body, header array, byte type; case 0 through the header array at the component's index) 28 at 256 bytes with the
// caller still matched, but it needs the object index and the absolute index each used once, so it stays unkept; the
// header array first 83 with the caller at 2, the header array third 88 with the caller matched (the same two one-use
// locals), a long type 89, the type local alone 94 and the rigid body first 96 all flip the caller's register pair
// (13 or 213), and the forms with every local used twice (one masked index for both reads 133, the header array
// shared by both type reads 129, the object index through the header array 136) lose the caller too. Retail reads the
// header's type once before the kind test with the header data in EDX and the object index in ECX; this build reads it
// in both kind routes.
// MiniMax E (11-20): no new form, no lower score (96): the one-read forms that use every local twice (the headers
// local with case 0 through it, the object-index local with case 0 through havok_object_get) score 101 to 137 and flip
// the incoming register pair, so the type stays read in both kind routes; the control already has retail's own
// convention (component EAX, rigid index ECX, kind EDI, owner and level on the stack, ret 8) and the matched caller.
// MiniMax A (11-18): no new form, no lower score (96): the type read once at the entry (24 at 256 B with the caller matched) needs a one-use object-index and a one-use absolute-index local, so it stays unkept; the one-use-free forms (the header base first, the header base second, the type local alone, a long type) score 83 to 136 and demote the matched caller 0x1d5bf0 to 2, 13 or 213, so the body stands.
// MiniMax B (11-18): no new form, no lower score (96): the type is still read in both kind routes where retail reads it once at the entry; the single-read form reaches 68 only with a one-use local and a score-picked declaration order, and the one-use-free form (98) demotes the matched caller 0x1d5bf0, so the read stays as it is.
// Earlier score 96 (was 96). unchanged in round 252; left: retail reads the type once at the entry with the header data
// loaded first, which every keepable form here either repeats in both branches or pays for with the caller's register
// pair (see Round 252 below).
// MiniMax G (11-14): no new form kept, no lower score (96): a single type read shared by both kind routes reaches 68
// only with a one-use absolute-index local and a score-picked declaration order, and the one-use-free form scores 98
// and demotes the matched caller 0x1d5bf0 to 213; retail keeps the object index in ecx (re-masking it in case 0) and
// reads the type once.
// MiniMax S (11-16): score 96 (was 96): no new form kept; the 24-point form (the type read once, the headers in
// ESI, the object index in EDX and the rigid body in ECX) still needs a one-use object-index local to reach
// its score, and the length is 268 against retail's 256, so the header, index and rigid-body homes still differ.
// Earlier at 96 (was 96; m3 lane 8 r166 and r172 near the end; a score line, moved below the first in round 252): no local frame; retail reads the type once before the kind test (one type read shared by
// both kind routes, and case 0 through the same header data) and keeps the body array/body in EBP/ESI. Current
// component EAX, rigid index ECX, kind EDI and ret 8 agree with the matched caller. A single type read must
// preserve that incoming convention; every prior one-read type form flips the component/index pair (the caller
// 0x1d5bf0 then differs). Type read after the rigid body 94 at 256 bytes (caller 13), first
// 117, after headers/body/index 94 (caller 13), body then type 136, kind 7 as a ternary 104;
// case 0 through the object_index local 91 at 256 bytes (caller 146), with the one-read type
// 132-133; parameters reordered (rigid index first, component last) 96 / 94 (caller 13).
// MiniMax B (11-12): no new form kept, no lower score (96, was 96): case 0 through the object_index local (the object
// read through the index already in hand instead of a second read of the component) gives 91 at 256 bytes, but it
// moves the component off the register the caller passes it in, and the caller 0x1d5bf0 then differs at 146 (it
// matches with this body), so the original body is kept. The one type read at the entry (a byte local) gives 117 at
// 236 bytes; the header array local gives 92; the headers, rigid body and object index declared in that order gives
// 92 at 256 bytes. Retail's own convention is component EAX, rigid index ECX, kind EDI, owner and level on the stack.
// MiniMax I (11-09): no new form, no lower score; retail takes the owner and the level on the stack and returns with `ret 8`, ours keeps the owner in ECX and returns with `ret 4`, so the body cannot match while the caller keeps its matched form: BLOCKED-BY the caller 0x1d5bf0 (src/unknown_1d5bf0.cpp).
// MiniMax R (11-09): no new form, no lower score (96); retail reads the object type once at the entry and dispatches it through a byte-indexed table, ours reads the type again in each branch, and the one-read forms move the caller's argument setup.
// MiniMax A (11-06): no new form, no lower score; retail loads the object-header pool and its data at the
// entry, keeps the level in EBX, the component in EBP and the rigid body in ESI (three pushes against our
// one) and reads the type byte once into EAX before the kind test, using it for both routes (the kind
// route as a decrement and a test, the switch as a table dispatch); ours reads the type in each branch.
// The recorded one-read forms (111 and 127) move the caller's argument setup and leave the matched caller
// 0x1d5bf0 at 194 and 209.
// MiniMax A (11-06): no new form, no lower score; retail reads the object type once before the kind test and uses
// it for both kind routes, ours reads it in each branch; the one-read forms give 127 (a byte type at the entry),
// 111 (the header array, the object index and a byte type) and 111 (the component read twice) with the matched
// caller 0x1d5bf0 at 194, 209 and 209, so the one-read shape is not eligible while the caller is matched.
// MiniMax H (11-06): no new form, no lower score; the incoming register pair is fixed by the matched caller
// 0x1d5bf0 (component in eax, rigid body index in ecx, kind in edi, ret 8), and every body that changes that
// promotion flips the pair and leaves the caller differing, so the type read and the kind 7 route stay where
// they are: the type hoisted into a byte local 94 with the caller at 13, the data pointer in a local 97 with the
// caller unchanged, the data local declared first 117 with the caller at 160, the type read through the header
// object in case 0 129 with the caller at 213, direct returns instead of the result local 98 with the caller
// unchanged, the object index read again for case 0 91 with the caller at 146, and the flags read through the
// owner chain without a pointer local 117 with the caller at 122.
// MiniMax E (11-05): no new form, no lower score: the 24 form needs the object index and the absolute index, each used once (recorded not kept); the header array local with the type hoisted and case 0 through the object index 96 with the caller 0x1d5bf0 at 13.
// Earlier 96 (was 89): retail pushes ebp and holds the base pointer there, ours keeps the record in esi and ecx;
// the whole register allocation differs.
// Round 183: shared header getter at both dispatches 96; shared byte/long type after body 94/96; early byte 106; direct-component long 105; header/typed object lookup 136/136; shared multi-use handle 105. Single-type forms lose 1d5bf0; all restored.
// MiniMax R: both flag results computed as ((flags & 8) | 0x30) >> 2 and >> 3 instead of branching: 95 (not kept).
// Round 200: byte/char/short/word layer result 92/91/119/119; with one direct full-width type
// 141/141/121/121, all four lose the matched caller. Original layer and dispatch restored.
// Round r4 (lane 17): one header pointer for type and object 132 (220 bytes, kind moves to ESI, caller 213); header
// array local with one object_index read and one type read 124 (228, component on the stack, caller 209); one type
// read keeping the component read in case 0 94 (256, component/index swap EAX/ECX, caller 13), the same with result
// declared first 94 (caller 13); header array local with the component read at both uses 127 (224, caller 209).
// The register parameters follow how often the body reads component: one read puts it on the stack.
// Round 320: both rigid-body flags read live through the model; repeated/shared byte type
// and original/explicit object-bit result arms 117/111/114/117; explicit level tests
// 117/111/114/117. Every form loses the matched caller; complete original body restored.
// Round 457: selected-body const reference with repeated/shared type, original/explicit
// object-bit arms and original/explicit upper-level arms: 96/136/93/136/96/136/93/136.
// Shared-type forms lose the matched caller; the three-point forms are below the keep gate.
// Original body and caller convention restored.
// Round 10 (lane 17): a /Gd first-pass harness loads the rigid-body index into EAX for every one-read-type form
// (208 orderings, byte/long type, case 0 through the local or the component, header local), into ECX only with the
// two reads, which is the flip. One read with case 0 through the object_index local 136 (216 bytes, caller 213); the
// kind-7 test as a plain if 100 (260 bytes, sbb select); parameters (component, owner, level, kind, index) as the
// caller's setup order implies 96 (same code, caller kept), with the one-read body 136, with a single-exit kind-7
// path 100 (caller 13).
// Round 46 (lane 1): parameters in retail's register order (component, index, kind, owner, level) 96 (same
// code, caller kept), with the one-read type after the body 94 (caller 13), with case 0 also through the
// object_index local 133 (220 bytes, caller 213), with case 0 through the header data at that index 133
// (caller 213). A /Gd screen of 72 one-read forms (type/body/result orders, byte/long type, case 0 through the
// component or the local, switch/result kind-7 path, header pointer) and two with the body formed at its uses
// loads the index into EAX in every one. Retail loads the header data first and keeps it live into case 0
// (EDX), which costs EBP for the body array; no form here keeps it.
// Round 56 (lane 16): a /Gd compile-only screen predicts the register parameters (it agrees with the build for the
// two-read body, the one-read flip and the form below). Of ~150 one-read forms (orders of object_index, type,
// rigid body and result; long/byte/short/const type; case 0 through the component or object_index; a header
// pointer; a split rigid-body pointer; the kind-7 test as a switch, switch with default, single-exit switch,
// ternary or if/return), only the if/ternary kind-7 tests keep component EAX / index ECX, and they compile to
// `neg; sbb; and; add` where retail has the switch's `dec eax; je`. object_index, type, then rigid body with the
// kind-7 ternary 96 at 256 bytes with the caller still matching (retail's three pushes); with case 0 through
// object_index 141 (212 bytes, caller 213); one-read switch form 96 (256, caller 13); one header pointer read by
// Earlier: one type read shared by both kind routes and case 0 through the same header data in retail.
// one type read shared by both kind routes and case 0 through the same header data in retail.
// both switches 125 (284 bytes, caller 194).
// Round 63 (lane 12, fast): one type read with case 0 through component (retail's unshared index arithmetic, which
// a case 0 through the object_index local loses to CSE) 94 (caller 13); the type read indexed by `(word)object_index`
// 98 (caller 13, movzx); the kind-7 test as `switch (kind) { case 7: ... }` 89 (caller 13); the current body with
// case 0 through the object_index local 91 (caller 146); the type read straight from component, long 105 (caller 9,
// index arrives in EDX). An env link with 0x1d5940/0x1d5bf0 (exact for the current body): the type through a
// forceinline getter in both branches, or straight from component in both, never hoists the two reads (268/264
// bytes); every order of the object_index/rigid-body/type/result declarations with byte or long type keeps the flip.
// Round 31 (lane 15, fast; o/t/r = object_index, type, rigid body in declaration order, caller in brackets):
// type through the byte-array header idiom o,t,r 105 [9], r,o,t 137, o,r,t 136, byte 117/132; o,t,r with case 0
// through the component 124 at 276 [194] (retail's entry and case 0 exactly, but the type takes EDI and kind goes
// to the stack); on that form the body array first 118, the model first 122, a byte shift in case 0 124, int type
// 124, result first 124, the rigid body at each use 97 at 260 [122], the rigid body after the kind-7 path 103.
// Round 32 (m3 lane 2, fast, caller 0x1d5bf0 in brackets): one byte type read with the kind test inverted (main
// switch first, the kind-7 switch in the else) 89 at 256 bytes [13] (component ECX, index EAX); the header array read
// first and shared by the type and case 0 124 at 228 [209]; one read with the kind-7 path as an if/else single exit
// 104 at 240 [13] (sbb select); the two-read body with the kind test inverted 103 at 268; one read for the main switch
// with the kind-7 switch re-reading the header expression 94 at 256 [13] (CSE'd into the one-read form).
// Round 33 (lane 15, fast): o,t,r with the kind-7 ternary re-measured 96 at 256 bytes [0] (rigid body computed
// in place in ECX where retail copies the index to ESI, header data in ESI for retail's EDX, branchless kind 7);
// on it the kind-7 path as `if (type == 1) return 0xc; return 1;` 96 (folded to the same select), case 0 as
// `(byte >> 2) & 1` through the component 96 (still `shr eax, 2`), through object_index 141 [213], the kind-7
// path as a one-case switch 124 [194]; o,r,t 105 and r,o,t 107 (240 bytes [13]).
// Round 35 (lane 15, fast), on o,t,r with the kind-7 switch and case 0 through the component (124 at 276 [194]:
// entry and case 0 as retail, but the type takes EDI and kind drops to the stack): type renamed object_type /
// type_value, rigid_body renamed body 124/124/124; kind, level or component renamed 124/124/124 (names order no
// register); the main switch inside `if (kind != 7)` with the kind-7 switch after it 115 at 272 [194]; per-case
// returns with no result 124. On this body: case 0 as `(byte >> 2) & 1` or `(byte)(byte >> 2) & 1` 96/96 [0].
// Round 64 (lane 16, fast; caller 0x1d5bf0 in brackets): one type read as a byte 94 [13], as a long 96 [13];
// on the one-read body the owner read once through `&owner` 96 [13], the level through `&level` 96 [13], the kind
// through `&kind` 65 at 260 bytes [194: kind on the stack, ret 0xc], the rigid body as `base + index * sizeof`
// byte arithmetic 96 [13]. Every one-read body takes component in ECX and the index in EAX.
// Round 39 (lane 15, fast): one type read with a `dword` object_index 94 at 256 [13] (component ECX, index EAX);
// one read with the kind-7 switch listing cases 0/7/11 and an `__assume(0)` default 121 (284) [13]; two reads with
// the main switch's through `component->object_index` 91 at 256 [146] (component on the stack, kind EDX), with
// the kind-7 read through it instead 96 [0] (same code); one read with the body array named first 94 [13].
// DL226: One completed native layer result across both kind routes, byte/char/short/word,
// kind-arm defaults 97/99/125/125 and entry defaults 97/97/122/122. All lose 0x1d5bf0;
// original result flow, repeated type observations and incoming convention restored.
// Round 240: Primary body result default, crossed with secondary body default, one byte type
// and native object-byte shift: 100/108/91/91/100/108/91/91. Original body restored;
// shared-type forms lose the matched caller (13); the five-point gain is below the keep gate.
// Round 243: shared primary/secondary flag-selection cases, main type byte/short/long/dword
// 132/136/128/128; the group after the object case 131/136/126/126. All grow and lose
// the matched caller (13). Original separate flag cases, both type reads and body restored.
// Round 504: actual byte flag3 with repeated/shared type and primary/secondary
// result defaults 96/94/100/91/104/91/108/91. Shared-type forms lose 1d5bf0 (13);
// original byte layout, both type reads, result arms and complete body restored.
// Round 118 (one-file harness, plain fast where marked; caller 0x1d5bf0 tracked): a /Gd compile-only screen of 1200
// statement orders predicts the register parameters; of 72 forms that load the component in EAX and the index in ECX
// the best is `long object_index = component->object_index; long absolute_index = object_index & 0xffff;` then the
// rigid body, a `headers` local and a byte type, with case 0 reading `headers[component->object_index & 0xffff]`:
// 28 (fast; 256 B, caller matches, jump table and all case bodies retail's). Not kept: the field local is used once.
// Left in it: rigid body ECX for ESI, object index EDX for ECX, data ESI for EDX, and `shr eax, 2` for `shr al, 2`.
// On it: `absolute_index` from the field directly 102, case 0 through the object_index local 102, a long type 97.
// `object_index`, `headers`, `absolute_index`, rigid body, byte type with case 0 through `headers[object_index & 0xffff]`
// or the object getter 68 (fast; 256 B, caller matches), not kept: only one of the two lookups uses `absolute_index`
// (or `headers` is used once); `absolute_index` at both lookups, fast with the caller in brackets: object_index,
// headers, absolute 99 [9], the default-case kind 7 switch 99 [9], long type 64 [9]; object_index, absolute, headers,
// rigid body 101 [9]; object_index, headers, rigid body, absolute 128 [213]; object_index, absolute, rigid body,
// headers 129 [213]; headers first 101 [11]. `headers` first with one component read 35 (harness; caller lost, all 60
// parameter orders the same code); rigid body as `bodies + index`,
// `(byte *)` arithmetic either way round or from a copied index 38
// (same code); index modified in place 96; byte-shift spellings of the case 0 flag 38 (same code), the mask 57; inline
// getters for the rigid body and the type 126 (224 B, caller lost).
// Round 333: Shared twice-used body flag byte/predicate before or after kind policy,
// with repeated/shared type: 101/97/106/115/92/92/91/83. Single-type and early flag
// forms lose the matched caller; original observations, body and convention restored.
// F344: Actual object-getter acquisition before handle/body/result/main dispatch,
// repeated type 125/72/95/83; shared byte type 129/88/81/92. NOT kept:
// one-use getter pointer and early object-pointer read; several forms also lose
// the matched caller. Original body, both observations and caller convention restored.
// B388: Case-zero decoded-bit bool/byte/short/long producers, low/high result defaults,
// 106/106/106/106/106/106/106/106 (276 bytes), caller 13. Original bit expression,
// repeated dispatch, body acquisition and caller-compatible convention restored.
// DH314: Cached model/body-array producer roots, native/readonly, repeated type:
// 117/117/113/113; shared byte type: 104/104/98/98. All lose the matched caller
// (215 or 14); original entry acquisition, selected body, type observations and body restored.
// m3 lane 14 r56 (fast, caller in brackets), on round 118's 28 form (re-measured 28 [0]): a long type 89 [0];
// headers declared first 83 [2]; the type read before the rigid body 111 (268 B) [9]; case 0 through
// `headers[object_index & 0xffff]` 101 [0]; `long result` declared first 28 (same code); the kind-7 path as
// `if (type == 1) return 0xc;` 94 [0]; the rigid body read at each use 97 (260 B) [122].
// DH317: Borrowed native type-byte/header-record dispatch bindings, const/mutable,
// after handle/body: 122/122/94/94/125/125/94/94. NOT kept: every form loses
// matched 0x1d5bf0 (194 or 13); the 94 forms also gain only two. Original body,
// both type observations and incoming convention restored.
// Round 65 (m3 lane 11, fast; caller 0x1d5bf0 in brackets): round 118's 28 form rebuilt 28 [0]; 57 random declaration
// orders, byte/long/dword/char/word type and three case-0 lookups on it: headers, object_index, rigid body, byte type
// with the index masked at the type read 25 [13] (left: rigid body ECX for ESI, object index EDX for ECX, data ESI for
// EDX; the index still arrives in EAX), `char` type 28 [0], others 64-137. On the 28 form: case 0 byte-typed shift 28,
// the body array named first 96, a header element pointer 123 at 272 [194], the kind-7 switch with a default return 28,
// the case 0 object through a pointer in its own block 28.
// Retail's `xor eax, eax; mov al; shr al, 2; and eax, 1` comes from none of 27 compile-only spellings (byte and dword
// bitfields, byte/bool locals, byte results); only 0x9d250's `not al` form keeps `shr al` next to `and eax, 1`.
// DL256: Full type-first dispatch with result-first level/body/object policy groups, masks 0-7:
// 121/117/123/121/96/97/112/97 (232/236/228/232/256/256/240/256 bytes). All move the
// component to the stack, use ret 4 and lose the matched caller to 213; 0x1d5940 rises 9 to 116.
// NOT kept: ingress/caller regressions; native-length forms do not improve score. Original full body restored.
// B401: Level-layer preclassification before handle/after selected body, byte/short/long/dword:
// 105/107/107/107/93/128/125/125; caller 6/6/6/6/6/194/194/194. NOT kept: unmatched
// one-use outcomes and every caller loss; three-point reduction also below gate. Full body restored.
// B403: Independent level/primary/object/secondary case returns and level-primary,
// level-object, level-secondary, primary-secondary return pairs: 96 each. Original
// result joins and full body restored; caller and all file controls retain their scores.
// Round 60 (m3 lane 13, fast; caller 0x1d5bf0 in brackets): case 0 as 0x9d250 reads the bit, through the existing
// word bitfield `TEST_FIELD_BIT(((s_object_view *)...)->flag2) ? 11 : 9` (unknown_0a58d0.h), gives retail's exact
// `xor eax, eax; mov al; shr al, 2; ... and eax, 1; shl eax, 1; or eax, 9`: on the current body 96 [0]; on round 118's
// form (object_index, absolute_index, rigid body, headers, byte type; case 0 through headers[component->object_index &
// 0xffff]) 24 at 256 B [0], only the opening left: retail loads the header array first into EDX, moves the index to
// ESI for the rigid body and keeps the object index in ECX; ours gives the object index EDX, the headers ESI and the
// rigid body ECX, and loads the type `mov al` then `movzx` (not kept: the object_index local is used once). On 24:
// headers first 83 [2] (the header load takes EAX, so the component arrives in EDX), headers second 83, rigid body
// after absolute_index 88, after the type 111 (268 B) [9], before absolute_index 94 [13]; long type 89, char type 24;
// no object_index local 101, case 0 through the object_index local 101, `(word)` absolute index 98 [208]; case 0
// through havok_object_get 24; the existing object_header_get/object_get/havok_object_get getters for the type and
// case 0 (with/without the object_index local, either order) 94-136 [13-213]. The other declaration orders of the
// 24 form (o object_index, h headers, r rigid body, a absolute_index, t type): o,h,r,a,t and h,o,r,a,t 21 [13] (the
// component arrives in ECX and the index in EAX), o,r,h,a,t 94 [13], h,r,o,a,t 94 [13], r first (r,o,a,h,t /
// r,o,h,a,t / r,h,o,a,t) 96 [13], o,h,a,t,r 106 (264 B) [9], h,o,a,t,r 106 (264 B) [11].
// N369: Native handle-field references readonly/mutable, repeated/shared type,
// direct/captured header base: 97/97/136/136/93/93/95/95. NOT kept: every form loses
// the matched caller (146/213/13); best gain three is below the gate.
// Original handle capture, dispatch observations and complete body restored.
// DH373: Original-site secondary-kind equality/inequality outcomes in bool/byte/short/long:
// eight at 96; matched caller and file controls unchanged. NOT kept: no native entry repair
// or equality; original repeated dispatch, body flags, result and full convention restored.
// M3 lane 4 r164 (fast, caller in brackets): round 60's 24 form rebuilt 24 [0]; headers, object index, rigid body, type through the
// object index with case 0 through it 124 (228 B) [209]; the 21 form (headers, object index, rigid body, absolute index, type) in 8
// parameter orders, definition, declaration and call together, 21 [13] each (identical code: the component stays in EDX and the
// index in EAX); a named object index for case 0 with the type read through the field, byte type in six declaration orders 99/102
// [13], long type 98 [171] or 112 (236 B) [13].
// AC559: Original primary-kind-seven equality/inequality outcomes, bool/byte/short/long:
// 109/109/102/102/109/109/102/102. NOT kept: all regress and grow to 272/276
// versus native 256; original dispatch, body acquisition and caller convention restored.
// Round 153 (fast, caller 0x1d5bf0 in brackets): round 60's 24 form rebuilt 24 [0]; on it the header-array local renamed to sort after the
// object index 24 (same code); the type local as short 35 (260 B) [0], word 35 (260 B) [0], dword 89 [0]; the header-array local as a pointer to
// const 24 (same code). The 21 form re-measured 21 [13]: it has the 24 form's colouring (headers ESI, object index EDX, rigid body ECX against
// retail's EDX, ECX, ESI) and only flips the incoming pair. The fast check shows 0x1d5940 at 221 for every body, the current one included
// (a reduced-image artifact; 9 in the full build).
// Round 141 (m3 lane 7; one-file LTCG harness with 0x1d5bf0 and its callee files, harness counts, the caller's aligned count in
// brackets, [2] = matched): round 60's 24 form 34 [2], the 21 form 31 [15]; the rigid body through a forceinline (model, index) or
// (owner, index) helper in nine statement orders, same code as without it (31-96); the type as long/int/dword/unsigned long on the
// 24 form 97 (retail's `movzx` load, scheduled after the kind test), short/word 44 at 260; rigid body first 96 (component on the
// stack); 96 random forms (orders, long/dword/no object index, absolute local or not, byte/long type, case 0 through the component,
// the object index or the absolute index, kind-7 switch with or without a default, `&[]` or `+` rigid body): best 31 [15], best
// with the caller kept 75 [2]. Fast, caller in brackets: the 24 form with the rigid body through an (owner, index) helper 24 [0] (same
// code), with `+` for the rigid body and a default in the kind-7 switch 24 [0]; no object index local, absolute index, headers,
// `+` rigid body, byte type, case 0 through the component, kind-7 default 68 [0]; object index, absolute, headers, rigid body, long
// type, case 0 through headers[absolute] 68 [0]; the same with a dword object index, long type, case 0 through the absolute index 67 [9].
// M3 lane 14 r74 (fast, caller 0x1d5bf0 in brackets, 0 = still matched): round 60's 24 form rebuilt 24 [0], with a long type 89 [0]. A grid of
// declaration orders (o object_index, a absolute_index, r rigid body, h headers, t type through absolute_index, T type through `object_index & 0xffff`
// with no absolute_index), type long or byte, and case 0 through hc `headers[component->object_index & 0xffff]`, ho `headers[object_index & 0xffff]`,
// ha `headers[absolute_index]` or gc havok_object_get(component->object_index), all with the flag2 bitfield read and one type read (94 builds):
// hroat hc/ho/ha/gc: long 93 [13], 98 [171], 133 [209], 93 [13]; byte 94 [13], 99 [13], 127 [209], 94 [13]
// hoart hc/ho/ha/gc: long 91 [2], 93 [160], 67 [11], 91 [2]; byte 83 [2], 72 [2], 102 [11], 83 [2]
// ohrat hc/ho/ha/gc: long 86 [13], 102 [0], 133 [213], 86 [13]; byte 21 [13], 68 [0], 128 [213], 21 [13]
// ohart hc/ho/ha/gc: long 91 [0], 102 [0], 65 [9], 91 [0]; byte 83 [0], 68 [0], 100 [9], 83 [0]
// orhat hc/ho/ha/gc: long 96 [13], 108 [0], 136 [213], 96 [13]; byte 94 [13], 101 [0], 133 [213], 94 [13]
// roaht hc/ho/ha/gc: long 95 [13], 108 [13], 137 [213], 95 [13]; byte 96 [13], 101 [13], 132 [213], 96 [13]
// horat hc/ho/ha/gc: long 86 [13], 92 [160], 127 [209], 86 [13]; byte 21 [13], 72 [2], 124 [209], 21 [13]
// rhoat hc/ho/ha/gc: long 98 [13], 112 [13], 137 [213], 98 [13]; byte 96 [13], 102 [13], 132 [213], 96 [13]
// hroT hc/ho/gc: long 93 [13], 133 [209], 93 [13]; byte 94 [13], 127 [209], 94 [13]
// ohrT hc/ho/gc: long 86 [13], 133 [213], 86 [13]; byte 21 [13], 128 [213], 21 [13]
// orhT hc/ho/gc: long 96 [13], 136 [213], 96 [13]; byte 94 [13], 133 [213], 94 [13]
// rohT hc/ho/gc: long 98 [13], 137 [213], 98 [13]; byte 96 [13], 132 [213], 96 [13]
// horT hc/ho/gc: long 86 [13], 127 [209], 86 [13]; byte 21 [13], 124 [209], 21 [13]
// Nothing beats 21 [13] / 24 [0]; no form without a one-use local keeps the caller and gains (ohart ho byte 68 [0] is the best with every local
// used twice: object index EDX, case 0 CSE'd with the type read, 0x7 first difference). Left on 24: retail loads the header data first into EDX, copies
// the incoming index to ESI for the rigid body and reuses ECX for the object index, and loads the type with one movzx. Body unchanged at 96.
// Round 68 (m3 lane 2, fast; caller 0x1d5bf0 in brackets): round 60's 24 form rebuilt 24 [0] (left: object index EDX, headers ESI,
// rigid body ECX in place, and `mov al` + `movzx` for the type); on it a model local for the rigid body 24 [0] (same code), the type
// through a header element pointer 121 [194] (272 bytes). On the current body: the main switch's type in a byte local 96 [0] (same
// code); case 11 as `level <= 1 ? 4 : (level >= 5 ? 5 : 3)` 96 [0] (same code); the rigid body computed after the kind-7 block 100 [0].
// m3 lane 1 r85 (fast, caller 0x1d5bf0 in brackets): round 60's 24 form rebuilt 24 [0]; on it a top-level const header
// pointer, a const rigid-body pointer, the type declared after `result`, the rigid body as `bodies + index`, a const type
// 24 each (same code); with no type local and both switches on `headers[absolute_index].type` 86 at 264 B [13] (flip).
// m3 lane 12 r106 (fast, caller 0x1d5bf0 in brackets, control 96 [0]): one byte `type` read at entry shared by both kind
// routes with case 0 through havok_object_get(object_index) (every local used twice) 133 at 220 B [213]; that with the
// kind-7 route as `return type == 1 ? 0xc : 1;` 136 at 216 B [213]; with the rigid body declared first 132 [213]; with
// the type read before the rigid body 117 at 236 B [213]; the current body with a `headers` local for its two type
// reads 117 at 272 B [160].
// m3 lane 14 r82 (fast, caller 0x1d5bf0 in brackets): round 60's 24 form re-measured 24 at 256 B [0], aligned 21: retail loads the
// header data first into EDX, copies the incoming index to ESI and reuses ECX for the object index, where ours gives the object
// index EDX, the headers ESI and computes the rigid body in place in ECX; and ours loads the type as `mov al` plus a `movzx` at the
// uses for retail's one `movzx` (not kept: the object_index local is used once). A /Gd first pass of the current body loads the
// component into EAX and the index into ECX, retail's pair.
// Also r82: permuter on the 24 form (600 s, 13 tries): best 24; its reduced image holds only this file, scores the form 101
// (the caller's convention is missing), so it is no guide here.
// Also r82 on the 24 form (fast, caller in brackets): the kind-7 route as `return type == 1 ? 0xc : 1;` 94 [0]; per-case returns 24
// (same code); no `__assume(0)` default 125 at 228 B [213]; the kind test inverted (main switch first) 94 [0]; `signed char` type 24
// (the listed char); case 11's level test with its arms the other way round 35 [0].
// Round 71 (m3 lane 15, fast; caller 0x1d5bf0 matched throughout): round 60's 24 form re-measured 24 at 256 bytes
// (register-masked aligned 8); on it the main switch's four cases in all 23 other source orders: best 42 (11,0,1,7 and
// 1,11,0,7), the rest 45-67, all 256 bytes. Retail lays the case bodies out 11, 1, 0, 7, the order already used.
// m3 lane 15 r74 (fast, caller 0x1d5bf0 in brackets): both bodies return with `ret 8` (owner and level on the stack,
// component EAX, rigid index ECX, kind EDI); the MiniMax I line above that says ours returns `ret 4` is wrong. A long
// type read once at entry with `if (type == 1)` for kind 7 141 at 212 B [213] (kind arrives in ESI and the level in EDI,
// `ret 4`); with the one-case switch for kind 7 136 [213] (re-measure of round 10's form). Retail computes the absolute
// index twice (`and eax, 0xffff` for the type, `and ecx, 0xffff` again in case 0) and keeps the object index in ECX for
// both, so its case 0 is not CSE'd with the type read the way every one-read form here is.
// One type read with no rigid-body local (both flag tests through the owner chain), kind 7 as the one-case switch: byte
// type, case 0 through object_index 113 at 240 B [210]; long type 117 at 236 B [210]; byte or long type with case 0
// re-reading the component 97/97 at 260 B [122].
// Round 173 (m3 lane 6, fast, caller 0x1d5bf0 in brackets): round 60's 24 form rebuilt 24 [0] (left: object index EDX, headers
// ESI, rigid body ECX in place, `mov al` + `movzx` type); on it the absolute index from the component with no object-index local
// 101 [0]; the type read through the global with the header local for case 0 only 24 [0] (same code); `result` declared first 24
// [0] (same code); declaration order o,a,h,r,t 88 [0]; o,a,h,t,r 111 at 268 B [9]; a dword absolute index 24 [0] (same code); a
// dword object index 24 [0] (same code); the kind-7 route setting `result` (1, or 0xc in its one-case switch) with the main
// switch as its `else` and one return 95 [0]. Body unchanged at 96.
// M3 lane 3 r238 (fast, caller 0x1d5bf0 matched throughout): case 11 as an if / else-if chain 96 (same code); the two
// flag selections as ternaries 98 (272 B). Re-measured: round 60's 24 form 24 (256 B), with a long type 89 (aligned 24,
// masked 12: the type then loads with retail's one movzx; left is the entry's register choice, headers ESI loaded after
// the bodies, object index EDX, rigid body in ECX, where retail loads the headers first into EDX and uses ECX, ESI).
// Round 194 (m3 lane 4, fast, caller 0x1d5bf0 in brackets), on round 56's one-read base (object_index, type, rigid body, the
// kind-7 ternary; re-measured 96 at 256 B [0]): a `headers` local for the type read with case 0 through
// `headers[component->object_index & 0xffff]` 96 at 256 B [0] (headers loaded after the bodies into ESI, object index EDX);
// with case 0 through `headers[object_index & 0xffff]` 141 at 212 B [213]; a byte type 95 at 256 B [0]; the rigid body
// declared first 107 at 240 B [13]; `headers` declared first with case 0 through the component 96 at 256 B [2] (the component
// arrives in EDX). Body unchanged.
// m3 lane 1 r102 (fast, caller 0x1d5bf0 in brackets): one byte type read `headers[object_index & 0xffff].type` at entry and
// case 0 through `headers[(word)object_index].object`, with object_index, headers, rigid body and type each used twice (a
// spelling that keeps case 0's index off the type read's CSE) 36 at 256 B [13] (left: component ECX/index EAX flip, headers
// ESI, object index EDX, rigid body ECX, `mov al` + `movzx` type); the two spellings swapped 53 [13]; headers declared first
// 100 (260 B) [171]; rigid body first 100 [13]; the rigid-body local renamed `body` 36 (same code: names move no register).
// P487: Twice-used body flag as bool/byte/short/long, repeated then shared type:
// 100/97/97/97/89/116/116/116. NOT kept: best gains only seven and loses matched caller 0x1d5bf0 to 13.
// Original late flag reads, type observations and caller convention restored.
// Header-first acquisition, one type read and body/index allocation remain.
// m3 lane 8 r166 (fast with the file and the caller 0x1d5bf0, caller in brackets): re-measured lane 1 r102's one-read form
// (object_index, `headers`, rigid body, byte type; case 0 through `headers[(word)object_index].object`) 36 at 256 B [13]: the
// callee then takes the component in ECX and the index in EAX, so the caller's setup swaps EAX/ECX; with the declarations in
// retail's load order (headers, rigid body, object_index, type) 95 at 256 B [171, 711 B]. Retail loads the header data first
// into EDX, the body array into EBP and moves the index ECX -> ESI before `mov ecx, [eax + 8]`; no one-read form keeps that.
// M3 lane 16 r119 (fast with the caller 0x1d5bf0 and the file's matched functions; caller in brackets; the current two-read
// body is 268 B with its jump tables, retail 256): the main switch's type read indexed by `(word)object_index` 99 at 264 B
// [0]; the kind-7 read so indexed 96 [13]; case 7's kind test as `kind == 6 ? 8 : flags & 8 ? 7 : 6` 96 (other code) [0];
// the rigid body declared before object_index 100 at 264 B [13]; object_index as a `word` read once with both type reads
// unmasked 100 at 260 B [208]. Same code: the kind-7 switch with `default: return 1;`.
// M3 lane 8 r169 (fast, caller 0x1d5bf0 in brackets): case 0 keeps retail's separate index arithmetic only when its read starts
// from `component->object_index` and the type read goes through a local index; with the object_index local used twice (type read
// as `((byte *)g_4e0300->data)[(object_index & 0xffff) * 12 + 3]`, case 0 through havok_object_get(object_index), flag2 bitfield)
// the header address is CSE'd, 136 at 216 B [213]; the same byte-offset type read straight from the component, no object_index
// local, 141 at 212 B [213] (CSE'd too, so the byte-offset spelling does not block CSE). On round 60's 24 form (rebuilt 24 at
// 256 B [0]; left: object index EDX/headers ESI/rigid body ECX in place against retail's ECX/EDX/ESI with a `mov esi, ecx` copy,
// headers loaded after the bodies, `mov al` + movzx type): headers as a `byte *` with `* 12 + 3` / `+ 8` offsets 24 (same
// code); the rigid body read at each use 97 at 260 B [122]; the two flag selections as ternaries 74 at 260 B [0]. Body unchanged.
// P513: Original-case low-level admission/exclusion outcomes, bool/byte/short/long:
// 96/96/96/96/96/96/96/96. NOT kept: no native type/entry recovery or equality; original
// repeated dispatch, body acquisition, results and caller-compatible convention restored.
// P535: Terminal case-11 upper-level admission/exclusion in bool/byte/short/long at its original producer; header-first/type/body allocation remains.
// 96/96/96/96/96/96/96/96. NOT kept: no eligible native-shape gain or byte equality; original complete body restored.
// M3 lane 1 r107 (fast, caller 0x1d5bf0 in brackets): round 60's 24 form rebuilt 24 [0] (long type 89 [0]); its locals declared in
// the 24 form's order (o, a, r, h, t) but assigned in another order: h, r, o, a, t 94 [13], with a long type 93 [13], with a char
// type 94 [13]; h, o, r, a, t 21 [13]; r, h, o, a, t 96 [13]. Each equals the grid's declaration-order form with the same
// evaluation order (declarations alone move nothing). Retail's entry implies headers, rigid body, object index, type (EBP is a
// temporary for the rigid-body array because EAX/ECX/EDX all hold live values when it is loaded), but whenever the header load
// comes first LTCG passes the component on the stack and the index in EAX, and the caller is lost.
// M3 lane 8 r172 (fast, caller 0x1d5bf0 in brackets): the function as a member of a component-derived aggregate (`this` =
// the component, the caller calling through a static_cast, as 0x1d6630 is) on the current body 96 [0] (same code); on round
// 60's 24 form 24 at 256 B [0] (same code as the free form); that with headers declared first 83 [2] (the component still
// moves to EDX); with no object_index local (both lookups from this->object_index) 101 [0]; the 21 form (o,h,r,a,t) 21 [13].
// The member form changes neither the colouring nor the incoming pair of any of these bodies. Body unchanged at 96.
// P563: Eight alternate main-case source orders on the retained two-type-read dispatch:
// 97/96/98/98/98/101/102/104. NOT kept: no native entry/type recovery or exact equality; original case order, full body and matched caller convention restored.
// Round 252 (m3 lane 3, fast with the caller 0x1d5bf0 in brackets; main 96 [0]). Round 118's form rebuilt (object_index,
// absolute_index, rigid body, headers, byte type; case 0 through `headers[component->object_index & 0xffff]` with main's
// shift spelling) 28 at 256 B [0]; on it: no type local (both switches on `headers[absolute_index].type`) 93 (264 B) [13];
// the kind test inverted with the main switch first 95 [0]; `dword absolute_index` 28 (same code); the parameters as
// (component, owner, level, kind, index), definition and call together, 28 (same code) [0]; as retail's register order
// (component, index, kind, owner, level) 28 (same code) [0]. The parameter order moves nothing on that form either.
// b9J (11-17) walk against retail, fast build on r839: no behaviour difference found. Checked statement by statement
// against 0x1d69d0-0x1d6ad0: the stack args (owner [esp+0xc] then level, `ret 8`), the owner->model (+0x48) ->
// rigid_bodies (+0x3c) walk at 0x1d69df-0x1d69e6 and the 0x90 stride (0x1d69ef-0x1d69f9), the header data (+0x44) with
// its 12 byte stride and the type at +3 (0x1d69ff), `cmp edi, 7` / `cmp edi, 6` (equality, no NaN), the kind-7 route
// (type 1 -> 0xc, else 1, 0x1d6a0b-0x1d6a1b), case 11 (`jg` = level <= 1 -> 4; `setge` = level >= 5 -> 5, else 3), cases
// 1 and 7 (`(flags & 8 | 0x30) >> 2` = 12/14 and `>> 3` = 6/7 on the +0x18 byte), case 0 (object at +8 of the element,
// byte at +0x10a, bit 2, 9/11), the byte index table 0x1d6ac4 and the 4+1 entry jump table (null entry = the
// `__assume(0)` default); no float code, no callee. Not kept (96, same score, round 60's form): case 0's flag as the
// word bitfield `flag2` at +0x10a through a local copy of s_object_view (unknown_0a58d0.h, not included) gives
// retail's `shr al, 2` at 0x1d6a7c where ours has `shr eax, 2`, but needs a duplicate struct. Left: header data loaded first (EDX), the owner chain in EBP and
// `mov esi, ecx` before the object index (0x1d69d0-0x1d69f2), and the single type read (0x1d69ff) before the kind test.
// m3 lane 11 r110 (fast, caller 0x1d5bf0 in brackets): round 118's form rebuilt (object_index, absolute_index, rigid body,
// headers, byte type; case 0 through `headers[component->object_index & 0xffff]`) 28 at 256 B [0]; on it (#1225
// reference bindings, match-only): the rigid body as `s_physics_rigid_body &` to the element 28 (same code); the headers
// as `s_physics_object_header *const &` 28 (same code); the object index as `long const &` to the component's field 96
// [208]; the body array as `s_physics_rigid_body *const &bodies` 93 at 260 B [0]. On main: case 0's flag read as the
// existing object view's `flag2` bitfield (its header included) 96 (same score; still `shr eax, 2`). Restored.
// M3 lane 6 r190 (fast, caller 0x1d5bf0 in brackets): round 60's 24 form rebuilt 24 at 256 B [0] (aligned 21: only the
// entry's colouring and the `mov al` + `movzx` type load differ); on it, each the same code: the header array, the object
// index or the header's type through a trivial inline accessor, or the first two together, 24/24/24/24 [0]; the object
// index, the header array, the rigid body or all three declared const 24/24/24/24 [0]; case 0 through the global's header
// array instead of the local 24 [0]. Worse: case 7's flag through `owner->model->rigid_bodies[rigid_body_index]` 95 [9];
// case 0 through the object index local 101 [0] (the masked index is then shared, no re-mask); the retail schedule order
// (headers, rigid body, object index, absolute index, type) 94 [13]: the owner then arrives in EDX, the index in EAX and the
// component on the stack. A `long` type gives retail's `movzx` load (89 positional, 24 aligned). Body unchanged.
// MiniMax C (11-17): no new form, no lower score (96): retail reads the header's type once before the kind test and this build reads it twice; hoisting the type into a local, hoisting the header pointer, and inlining the rigid body all flip the call's register convention (the level moves into a register and the owner stays on the stack), so the matched caller 0x1d5bf0 loses its match (9 to 213) and the body itself stays worse (105 to 141), and the body stands.
// M3 lane 3 r259 (fast, caller 0x1d5bf0 matched each time): the case 1 and case 7 flag tests through a two-caller inline
// accessor (`(flags & 8) != 0`) 96 on this body (same score), 89 on round 60's one-read form with a long type (same as
// without it). That form's left: headers ESI, object index EDX, rigid body ECX against retail's EDX, ECX, ESI (a cyclic
// shift of the same three values), and the owner chain through ESI where retail uses EBP. On this body: `long result`
// declared first 96, the object index typed dword 96 (both same code); the main switch's type and case 0's object
// through one header element pointer 91 at 256 B (caller 146).
// M3 lane 7 r177 (fast with the file and the caller 0x1d5bf0, all MATCH; control 96): the rigid body bound by reference
// 96 (same code); the two flag selections as ternaries 98 (272 B); case 11 as one nested ternary 96 (same code); `long
// result` declared first 96 (same code); case 0 through the header array with the component's index 96 (same code).
// M3 lane 8 r186 (fast with the caller 0x1d5bf0 in brackets, [0] = still matched; control 96 [0]): the one-read form
// rebuilt (object_index, absolute_index, rigid body, headers, type through absolute_index; case 0 through
// `headers[component->object_index & 0xffff]` with main's shift spelling) byte type 28 [0] at 256 bytes, long type 89 [0]
// (both listed; not kept: object_index and absolute_index are each used once). New on the long form: the kind-7 route as
// `return type == 1 ? 0xc : 1;` 101 [0]; the header array through a named pool pointer (`pool = g_4e0300`, then
// `pool->data`) 89 [0] (same code); the rigid body as `owner->model->rigid_bodies + rigid_body_index` 89 [0] (same code);
// one header element pointer for the type with case 0 re-read through the global and the component 123 [194] at 280
// bytes, with a byte type 125 [189]. Forms with every local used twice (object_index, rigid body, headers, byte type; no
// absolute_index): type and case 0 both through `headers[object_index & 0xffff]` 133 [213] at 220 bytes (case 0's index
// is shared with the type read); case 0 through `headers[(word)object_index]` 98 [13], the type read so spelled instead 98
// [13], the first with a long type 97 [13]; headers declared ahead of the rigid body, both through `& 0xffff` 128 [213]
// at 224 bytes, case 0 through `(word)` 36 [13] (the listed 36 form). Every twice-used form moves the component and the
// index between EAX and ECX and loses the caller, so none is kept. Body unchanged.
// M3 lane 6 r199 (fast, caller 0x1d5bf0 in brackets, matched each time): round 60's 24 form rebuilt 24 at 256 B [0], long
// type 89 [0]; on it the kind test as `switch (kind)` with case 7 (the one-case type switch) and the main switch in its
// default 94 [0]; case 7's kind test with its arms the other way round (`kind != 6` first) 34 [0], that with a long type
// 88 [0]; case 1's flag test as a ternary 73 (260 B) [0]; no header-array local (both lookups through the global) 24 [0]
// (same code). Reading of the 24 form: retail's object index shares ECX with the incoming rigid-body index (the index
// copied to ESI first), where ours computes the rigid body in place in ECX and gives the object index EDX; every
// declaration order that uses the index before the object-index read flips the incoming pair (listed grids).
// M3 lane 3 r262 (fast, caller 0x1d5bf0 matched in every run): round 118's one-read form rebuilt with main's shift
// spelling for case 0 (object_index, absolute_index, rigid body, headers, byte type) 28 at 256 B; long type 89 (the movzx
// load then sits after `cmp edi, 7`). New on the 28 form: the body array as a named local 96 (256 B: the owner chain moves to
// ESI and EBP is not pushed); a named model local 28 (same code); the absolute index read from the component with the
// object-index local declared last and used only by case 0 28 (same code); both flag selections as ternaries 71 (260 B); a
// `byte const` type 28 (same code). Left as before: headers ESI, object index EDX, rigid body ECX where retail has EDX, ECX,
// ESI, and `mov al` + `movzx` for retail's one movzx. Body unchanged.
// M3 lane 5 r201 (fast with the caller 0x1d5bf0, matched in every trial; control 96): round 118's form rebuilt (object_index,
// absolute_index, rigid body, headers, byte type; case 0 through `headers[component->object_index & 0xffff]`) 28 at 256 B; on
// it, each a true pointer `__assume` (a code-free block boundary): on the rigid body after its definition 28, on headers 28, on
// component at the top 28, on owner ahead of the rigid body 28 (all the same code: the entry colouring, object index EDX /
// headers ESI / rigid body ECX in place, does not move); the kind-7 route as `switch (kind) { case 7: ... }` 95 (256 B).
// M3 lane 7 r183 (fast, caller 0x1d5bf0 in brackets; control 96 [0]): round 60's 24 form rebuilt 24 at 256 B [0] (left: object
// index EDX, headers ESI, rigid body in place in ECX, `mov al` + `movzx` type). On it: the rigid body from a named byte offset
// (`index * sizeof`) 96 [0]; a model local declared first 21 [2] (the owner then arrives in EAX and the component on the
// stack); the header pool read into a pool local first 24 [0] (same code); a model local in place before the rigid body 24 [0]
// (same code); headers and the model ahead of the type with the rigid body last 124 at 276 B [189]. Body unchanged.
// M3 lane 8 r194 (fast, caller 0x1d5bf0 in brackets): round 60's 24 form rebuilt 24 [0]; on it 1..7 dead initialised locals 24
// each [0] (diagnostic: the opening's colouring has no symbol-count phase); the kind-7 route as `return type == 1 ? 0xc : 1;`
// 94 [0]; the rigid body as a reference binding 24 [0] (same code); the object index as a `long const &` binding to the
// component's field 96 [208]; a word absolute index 98 [13]; re-measured, a long type 89 [0] (retail's one `movzx` at the load,
// the headers/object-index/rigid-body colouring unchanged, everything one line off). Body unchanged.
// The model chain is acquired first and the header type is still read on separate kind routes. unsigned slot
// remainder at special type 96, ordinary type 96, both types 96, shared byte type after body 94, shared byte type
// before body 106, shared byte type from captured headers 25, separate types and case-zero object from one base
// 111, shared byte type and case-zero object from one base 25. NOT kept: Both shared-header single-type forms
// reach 25 at 256 bytes and change the matched caller 0x1d5bf0 to 13 by exchanging the component and rigid-index
// registers. The caller-compatible forms tie or regress.
// M3 lane 7 r185 (fast with the file and the caller 0x1d5bf0, caller in brackets; control 96 [0]): round 60's 24 form
// rebuilt 24 at 256 B [0]; every dependency-respecting order of its five locals (object index o, absolute index a, rigid
// body r, header array h, type t), each with a byte and a long type: oarht 24/89 [0], oahrt 88/97 [0], ohart 83/91 [0],
// ohrat 21/86 [13], horat 21/86 [lost], hoart 83/91 [lost], oahtr 111/122, ohatr 106/122, hoatr 106/126 (264-276 B),
// oraht 94/93, orhat 94/96, roaht 96/95, rohat 96/98, rhoat 96/98, hroat 94/93 [all lost]. Only o-first orders with
// the rigid body after the absolute index keep the caller, and every order keeps the same inner colouring (object index
// EDX, header array ESI, rigid body in place in ECX; the 21 forms only trade EAX/ECX between the component and the
// index). Retail's call sets up EAX (component) last, after the pushes, as the declared order implies. On the 24 form,
// case 0 through the existing havok_object_get(component->object_index) 24 [0] (same code), through
// havok_object_get(object_index) 101 [0]. Body unchanged.
// M3 lane 14 r117 (fast with the caller 0x1d5bf0, caller in brackets): round 60's 24 form rebuilt 24 at 256 B [0]; its
// three entry values are a rotation of retail's (object index EDX for ECX, headers ESI for EDX, rigid body ECX in place
// for ESI). On it, the same code each: the type local const 24 [0], the object-index local const 24 [0], case 11 as one
// nested ternary 24 [0], the rigid body as a reference 24 [0]; the kind-7 route as `if (type != 1) return 1; return
// 0xc;` 94 [0]; the object index as a const reference to the component's field 96 [208]. Body unchanged.
// M3 lane 13 r123 (fast with the caller 0x1d5bf0, caller in brackets; control 96 [0], difflib-aligned 53). Round 118's
// one-read form rebuilt (object index, absolute index, rigid body, headers, byte type; case 0 through `headers[component->
// object_index & 0xffff]` with main's shift spelling) 28 at 256 B [0] (aligned 23, masked 12). Diagnostic: 1-12 initialised
// dead locals at the top of it 28 each (flat: the object index EDX / headers ESI / rigid body ECX rotation of retail's ECX /
// EDX / ESI is not a symbol-count phase). A compile-only first-pass screen (the incoming register of each parameter is
// the one its first load takes there) agrees with the grids above: the 28 order loads the index into ECX, the header-first
// orders (h,r,o,a,t; h,o,r,a,t; o,h,r,a,t) into EAX, because the pool pointer takes EAX and the owner ECX first. With a
// named body-array local (b) or model local (m), 17 orders screened; five keep component EAX / index ECX / kind EDI there
// and were built: h,b,o,a,rigid body from b,t 118 (268 B) [155]; b,h,o,a,R,t 115 [155]; the same with a long type 116
// [155]; o,b,h,a,R,t 118 [194]; o,h,b,a,R,t 116 [194]. The screen does not predict these (the body-array local moves the
// LTCG convention by itself). Body unchanged.
// M3 lane 2 r111 (fast with the file and the caller 0x1d5bf0, caller in brackets; control 96 [0]): five entry orders of the
// one-read form (oarht, hrt with the mask inline, horat, ohrat, hroat; byte type) x ten parameter orders of this function
// (definition, the caller's declaration and call together, owner before level on the stack): oarht 28 [0], hrt and hroat
// 94 [13] (95 [14] with owner and level declared first), horat and ohrat 25 [13] in every order, so the parameter order
// never moves the incoming registers. Only a rigid-body local and a twice-used type local, both lookups through the global
// and the component: rigid body first with a byte, long or dword type 136/141/141 (216 B, `ret 4`) [213], type first byte
// 117 [213], long 105 [9] (the lookups then share the element address); object index, rigid body, type through the global
// 94 [13]; rigid body, object index, type 96 [13]. The rigid body through a file-local block-element accessor (block,
// index, element size by value) on all five orders, byte and long type: the same code as without it each time. Diagnostics
// (a probe store in the entry block, removed): on oarht with a long type one more entry use of the header array moves it
// to EDX and the object index to ESI, one more entry use of the object index moves it to ECX and the incoming index to EDX
// [9], uses inside a case or one rigid-body use fewer change nothing. Retail's entry reads as a backward walk: the
// component keeps EAX until the object-index read, the index ECX until its copy to ESI, and the owner finds no scratch
// register free because EDX holds the header array from the first instruction.
// M3 lane 14 r125 (fast, caller 0x1d5bf0 in brackets): round 118's one-read form rebuilt (object index, absolute index,
// rigid body, header array, byte type; case 0 through havok_object_get) 28 at 256 B [0]; left the entry rotation (object
// index EDX for ECX, header array ESI for EDX, rigid body in place in ECX for retail's `mov esi, ecx` copy) and case 0's
// `shr eax` (the flag2 bitfield form fixes that, 24). On it: the rigid-body index through a named copy 28 [0]; the rigid
// body read through a `const &` binding 28 [0]; the header array through a `const &` binding 28 [0]; the type through a
// `byte const &` binding for both switches 28 [0] (same code each); the kind-7 route as `return type == 1 ? 0xc : 1;` 94 [0].
// M3 lane 7 r193 (fast, caller 0x1d5bf0 in brackets; control 96 [0]): round 118's one-read form rebuilt 28 at 256 B [0]
// (object index EDX, header array ESI, rigid body in place in ECX, `mov al` + `movzx`). On it: no type local, the type
// read through the header array and absolute index in each branch 93 (264 B) [13]; case 0 through the absolute index 129
// (224 B: the index is shared) [213]; the main switch inside `kind != 7` with the kind-7 route after it 95 at 256 B [0].
// Natural one-read forms on main's case 0: a header element pointer and a twice-used byte type ahead of the rigid body 117
// (236 B) [213]; a twice-used long type after the rigid body 141 (212 B) [213]. Body unchanged.
// M3 lane 7 r196 (fast with the file and the caller 0x1d5bf0, caller in brackets; control 96 [0]; body unchanged). The
// listed one-read form (object index, absolute index, rigid body, header array, long type; case 0 through the header
// array at the component's index) rebuilt 89 at 256 B [0], aligned 19, masked 8. New cause tried, the file the function
// is compiled in (retail's addresses put it beside its only caller): the body moved into the caller's file ahead of the
// caller, main's form 96 [0], the one-read long form 89 [0], the header-first order (header array, rigid body, object
// index, absolute index, type) 93 [13]; each the same as in this file, so the placement moves nothing. The rigid-body
// index parameter typed dword 89 [0] (same code), short or char 89 [14] (it then stays on the stack, movsx).
// Diagnostics on the one-read long form (a store of the value to a global in the entry block, removed at once): one
// more entry use of the header array 43 at 260 B [0] (header array EDX, object index ESI, rigid body in ECX); of the
// object index 44 at 260 B [9] (object index ECX, the index then arrives in EDX); of both 107 at 268 B [9]; the header
// array twice 107 at 268 B [0]; the header array twice and the object index once 113 at 272 B [0] (the rigid body then
// takes ESI through `lea esi, [ecx + ecx*8]` with the caller kept, header array ECX, object index EDX); both twice 122
// at 276 B [9]. Reading: retail's entry is this form's statement order with the index parameter's own value living in
// ESI (copied out of ECX at entry, then scaled in place) and the object index taking the freed ECX; in this build the
// parameter's value stays in its incoming register unless the header array and object index outweigh it in the entry
// block, and then either the incoming register moves (caller lost) or the copy folds into the `lea`.
// Separate body array and header data before the body, after the body, or before the handle 96/95/103.
// Shared header for the repeated types and case zero 96. One type with the original getter or shared
// header in case zero 122/122. Model binding with array pointer or rigid-body reference 96/94. NOT kept:
// The repeated-type form gains one. The 94 form gains two and changes the matched caller to 13.
// Single type, body selected after the kind guard: model before handle, between handle and type, or after type 115/113/116; body array at these positions 110/116/119.
// Array after type, element selected in each flag case 96; late body selection with shared case-zero flag type 117. NOT kept: all lose the matched caller and none improves the score.
// M3 lane 1 r137 (H2M_FAST, caller 0x1d5bf0 MATCH unless noted): the one-read form (object index, absolute index, rigid
// body, header array, byte type) with case 0 through the existing globals.h word-bitfield view's `bit2` 28 at 256 bytes
// (still `shr eax, 2`, the entry's EDX/ECX/ESI shift left); on it the kind-7 route single-exit (`result = 1; if (type ==
// 1) result = 0xc;`) 95; a short type 39 (260 bytes); case 0 through the header array local at the component's index 28
// (same code); the absolute index as `word` 98 (caller 13). Body unchanged.
// M3 lane 6 r211 (fast, caller 0x1d5bf0 in brackets; control 96 [0]; round 60's 24 form rebuilt 28 at 256 B [0]): header-first
// order (header array, object index, rigid body, absolute index, byte type) with case 0 through the header array and the
// component 25 [13]; the same with case 0 through havok_object_get(component->object_index) 25 [13] (same code); with
// case 0 through havok_object_get(object_index) 72 [2] (the component arrives in EDX); the first and third with a long
// type 86 [13] / 92 [160 at 711 B]. Header-first still moves the incoming component/index pair. Body unchanged.
// M3 lane 4 r237 (fast, caller 0x1d5bf0 in brackets, 0 = MATCH; control 96 [0]): `kind` typed char (the definition and the
// caller's declaration together; the caller reads it from a char table) 97 [193], typed short 100 (272 B) [0]; `level` typed
// short 101 (272 B) [164]; on the one-read form (object index, absolute index, rigid body, header array, byte type; 28 [0])
// kind char 31 [193], kind short 47 (260 B) [0], kind char with a long type 119 (268 B) [194]. Body unchanged.
// M3 lane 5 r219 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]): round 60's one-read form with case 0 through the
// existing word-bitfield view's bit2 rebuilt 24 at 256 B [0]. On it: the rigid-body index bound by `long &` 97 (260 B) [172]
// and the component bound by `s_havok_component *const &` 98 (260 B) [160] (each parameter is then address-taken and moves
// to the stack); the model bound by `s_physics_model *const &` 24 [0] and the rigid body re-bound by a const reference
// for the flag tests 24 [0] (both the same code); the rigid body as the array pointer with `+= rigid_body_index` after the
// type read 111 (268 B) [9], right after its definition 24 [0], and as `rigid_body_index + rigid_bodies` 24 [0] (same code).
// None splits the index from the rigid body (retail copies the index ECX to ESI and gives the object index ECX). Body unchanged.
// M3 lane 12 r166 (fast screen, caller 0x1d5bf0 in brackets; control 96 [0]; round 60's one-read form rebuilt 24 [0], long type
// re-measured 89 [0]: movzx as retail but still after the kind test). On the 24 form: the object pool global in a local read
// at both lookups 88 [0] (252 B: the model's array base folds into the add); object and absolute index typed dword 24 [0];
// direct returns in every case of the main switch 24 [0]; the order object index, rigid body, absolute index, headers, type
// 94 [13]; the type read straight from the pool with the headers local after it for case 0 24 [0] (same code). Colouring
// unchanged in all (headers ESI, object index EDX, rigid body ECX in place). Body unchanged.
// M3 lane 2 r126 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]): round 118's one-read form (object index, absolute
// index, rigid body, header array, byte type) with main's case 0 through havok_object_get rebuilt 28 at 256 B [0] (only the
// entry's colouring and the `mov al` + `movzx` type load left, as listed). On it: the object index typed `dword` 28 [0]; the
// rigid-body index copied into a named index local first 28 [0] (no `mov esi, ecx` copy: same code); the kind-7 route as a
// ternary into `result` with the main switch in its else 94 [0]; the type read through a header pointer to the element 123
// (272 B) [194]. Body unchanged.
// M3 lane 6 r219 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]): round 60's one-read form (object index,
// absolute index, rigid body, header array, byte type, case 0 through the word-bitfield view at the component's index)
// rebuilt 24 at 256 B [0] (entry: object index EDX, owner chain through ESI, header array ESI, rigid body in place in ECX,
// `mov al` then `movzx`). On it: every entry local const 24 [0] (same code); the kind-7 route as `if (type == 1) return
// 0xc; return 1;` 94 [0]; a named model local ahead of the object index 21 [2] (the owner then arrives in EAX and the
// component moves to the stack); the absolute index after the header array 94 [13]; the rigid-body array named ahead of
// the header array with the element taken after the type read 124 (276 B) [189]. Body unchanged.
// M3 lane 4 r241 (H2M_FAST, caller 0x1d5bf0 in brackets): round 118's one-read form with case 0 through havok_object_get
// rebuilt 28 [0] (aligned 22); on it a `long` type 89 [0] (aligned 23: retail's single `movzx eax, byte ptr` load, but one
// instruction fewer moves the positional score); the type and case 0 both through `headers[object_index & 0xffff]` 133 [213],
// with a long type 136 [213] (220 B: case 0 then reuses the element address, where retail masks the index again); the
// rigid body declared first 96 [13] (the index then arrives in EAX, the owner in ECX); no absolute-index local (the type
// through `headers[object_index & 0xffff]`, case 0 through havok_object_get(component->object_index)) 94 [13], with a long
// type 96 [13]. Body unchanged.
// M3 lane 11 r149 (H2M_FAST, caller 0x1d5bf0 in brackets): round 118's one-read form rebuilt 28 at 256 B [0]; on it the
// rigid-body index parameter `unsigned long` 28 [0] and the kind parameter `dword` 28 [0] (definition and the caller's
// declaration together; same code each); case 0 through `headers[(word)component->object_index]` 94 [208]; a long type
// with the kind-7 route as `if (type == 1) return 0xc; return 1;` 101 [0]; the type read through a const pointer to the
// header's type byte 123 (272 B) [194]; on main's body the same two parameter types 96 [0] each (same code). Body
// unchanged.
// The repeated type lookup still preserves the caller; the header base and rigid body use different entry registers.
// Single type and grouped body-flag cases, flag-first/type-specific/direct returns/layer pair
// with header-first 96/103/96/95, owner-first 97/101/97/94.
// NOT kept: all eight move the caller argument registers.
// Flags member reference or pointer with repeated type 97/97, type after the member 94/94,
// type before the member 88/88, and header array first 94/94. The type-first member forms with
// direct handle or shared case-zero handle 132/132, with promoted type 135/135, and with
// the whole rigid-body reference 117/117. NOT kept: the 88 forms make the handle a one-use copy
// and retain the flags address where retail keeps the body. The other single-type forms lose the caller.
// M3 lane 11 r151 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]): retail masks the object index again in case 0
// although the entry already masked it, so the type was read once at entry with the object-index local used twice (the
// entry read and case 0's havok_object_get(object_index)), no one-use local: with `(word)object_index` at the entry 98 at
// 256 B [13] (case 0 re-masks as retail, the entry gives `movzx` and the component/index registers swap); with `& 0xffff`
// at the entry 133 (220 B) [213] (the mask is shared); with the rigid body declared first 98 [13]; with the type read
// ahead of the rigid body 86 (260 B) [9]; with a long type 94 [13]. Body unchanged.
// More r151 forms: a twice-used header-array local (the type through `headers[(word)object_index]`, case 0 through
// `headers[object_index & 0xffff].object`) 98 [13]; the same with the header array declared first 57 at 256 B [13]
// (the component then arrives in EDX and the index in EAX, so the caller's setup changes); with the type read ahead of
// the rigid body 86 (260 B) [9].
// M3 lane 16 r172 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]): round 118's one-read form rebuilt 28 at 256 B
// [0]. On it: a diagnostic store of the header array and the object index to two probe globals after the type read 110
// [9] (the object index then takes ECX as retail, but the incoming index moves to EDX; reverted); the type through
// `headers[component->object_index & 0xffff]` with case 0 through havok_object_get(object_index) 102 [13], with case 0
// through `headers[object_index & 0xffff].object` 102 [13]; the absolute index from the component's field first and the
// object-index local after it 28 [0] (same code); the absolute index from the field with no object-index local 101 [0].
// Body unchanged.
// M3 lane 14 r145 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]; body unchanged). Round 118's one-read form rebuilt 28 at
// 256 B [0]. Diagnostics on it, each removed at once: 1, 2, 3 and 5 dead initialised locals at each of seven places (after the object
// index, the absolute index, the rigid body, the header array, the type, inside the kind-7 block, ahead of the main switch) 28 [0]
// every time, so the entry's colouring has no symbol-position phase either; a store of 0, 1, 2, 4, 5, -1, 0x2001, 256, 7 or 0x90 to a
// probe global at the top 107 or ahead of the main switch 94 (268 B, [0]): the entry's load order does not move for any value (not
// the global-before-stack tie). Re-measured header-early orders that keep the caller: object index, header array, absolute index,
// rigid body, type 83 byte / 91 long [0]; object index, absolute index, header array, rigid body, type 88 / 97 [0]; with the rigid body
// after the type 106 [9] / 124 [194]. In each the object-index read comes first and frees EAX, so the pool pointer takes EAX and the
// object index EDX; retail reads the component after the header array and the body chain (component still in EAX, pool pointer straight
// into EDX, the incoming index copied to ESI), which every source order that reads the pool first loses with the caller's registers.
// M3 lane 15 r132 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]): the one-read form (object index, absolute index,
// rigid body, header array, byte type, case 0 through havok_object_get with the s_object_flags_10a bit2 view) rebuilt 28 at
// 256 B [0] (aligned 23, register-masked 13), long type 89 [0]; left only the entry permutation (ours header array ESI,
// object index EDX, rigid body in place in ECX; retail header array EDX loaded ahead of the pushes, object index ECX,
// rigid body ESI through `mov esi, ecx`). On it: the object index as `long const &` bound to the component's field 96
// (caller 208); the absolute index, the header array and the rigid body each bound by a const reference 28 [0] (same code
// each). Body unchanged.
// M3 lane 11 r157 (H2M_FAST, caller 0x1d5bf0 in brackets, 0 = MATCH; control 96 [0]). Entry statements as header array
// (H), object index (O), rigid body (R) and a byte type local (T, `headers[object_index & 0xffff].type`, case 0 through
// havok_object_get(object_index)), no absolute-index local: HORT 88 [13], HROT 96 [13], OHRT 84 [13], ORHT 96 [13], RHOT 94
// [13], ROHT 96 [13], HOTR 88 [11], OHTR 92 [9]. With the absolute-index local (A) and case 0 through
// havok_object_get(component->object_index), every order with O before A before T and H before T: OARHT (round 60's
// one-read form) 28 [0], OAHRT 88 [0], OHART 83 [0], OHRAT 25 [13], HORAT 25 [13], HOART 83 [2], ORAHT 94 [13], ORHAT 94
// [13], ROAHT 96 [13], ROHAT 96 [13], RHOAT 96 [13], HROAT 94 [13], OAHTR 111 [9] (268 B), OHATR 106 [9], HOATR 106 [11];
// OARHT with case 0 through havok_object_get(object_index) 101 [0]. In every caller-keeping order the object index is
// read first into EDX and the header array takes ESI; retail reads the header array first into EDX, copies the incoming
// index to ESI for the rigid body and gives the object index ECX. Body unchanged.
// M3 lane 2 r139 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]): one `byte type` local read at the entry (after
// the rigid body) with the kind-7 route as `return type == 1 ? 0xc : 1;` 104 (240 B) [13]; that with case 0 through
// havok_object_get(object_index) 136 (216 B) [213] (the mask is then shared, where retail masks again in case 0); the type
// local declared ahead of the rigid body 137 [213]; the rigid body declared after the kind-7 route (where it is first
// needed) 137 [213]; the kind-7 route kept as its switch on the type local 133 (220 B) [213]. Body unchanged.
// M3 lane 13 r149 (H2M_FAST, caller 0x1d5bf0 matched in every run; control 96): round 60's one-read form rebuilt 24 at
// 256 B (only the entry differs: ours object index EDX, header array ESI, rigid body ECX in place; retail ECX, EDX, ESI).
// On it: the header-array local declared first and assigned in place 24, the rigid-body local declared first 24, both
// 24, `long result` ahead of the type 24, the header array through a file-local forceinline accessor 24, the object
// index through a forceinline component accessor 24 (all the same code). Body unchanged.
// M3 lane 12 r190 (h2m fast, caller 0x1d5bf0 listed; control 96). Reading from the register allocator on round 118's
// one-read form (rebuilt 28 at 256 B with main's case-0 spelling): the rigid body ranks 94 against the object index 73
// and the header pointer 53, so it is coloured first and keeps ECX; retail's object index ECX / headers EDX / rigid body
// ESI needs the rigid body ranked below both (a forced-ranking search: the rigid body forced to ESI 23, the best single
// decision; no match, the type load width and case 0's shift still differ). The incoming index's register follows the
// overlap with the masked index: with the type read after the rigid body the index arrives in EAX (the caller's pair
// flips). Forms, one type read used by both routes: a byte type after the rigid body 94 (re-measure), ahead of the rigid
// body 106, that with case 0 through the object-index local 117; a long type ahead of the rigid body 124, after it 96 at
// 256 B (component ECX, index EAX: flipped pair, no EBP). Body unchanged.
// M3 lane GA r10 (fast with 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0 MATCH throughout; control 96 [0] at
// 268/256 B; 17 source trials + 1 flag diagnostic; body unchanged). Calling convention (def + caller decl together):
// `__stdcall` identical under LTCG on main 96 [0], round 60's 24-form 24 [0], header-first HROAT long 93 [13], clean
// one-read `headers[(word)object_index]` forms (HORt byte 103 [171], OHRt long 98 [13], HROt long 97 [171]); `__cdecl`
// breaks stack cleanup on main 87 [156], 24-form 66 [156], HROAT byte 116 [169], OHRt byte 65 [169]. Flag diagnostic
// `/Ob1` on 24-form 24 [0] (all peers MATCH). Clean one-read `if (kind == 7) ... else ...` single-exit with
// `headers[(word)object_index]` 63 [13]; two-read with main-branch `headers` local + `headers[(word)object_index]` 97 [13].
// Five one-use-free forms reading `component->object_index` directly with separate `& 0xffff` / `(word)` / `*(word *)&`
// widths for type and case 0: 121/117/97/124/124 (all [208], component drops off EAX).
// M3 lane 8 r241 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]). Round 60's one-read form with case 0 through the
// word-bit view's bit2 rebuilt 24 at 256 B [0]. Reading from the register allocator on it: the absolute index ranks 110,
// the rigid body 94, the object index 73 and the header table 53; in the entry block (eleven candidates) the rigid body
// weighs eight units against four for each of the other two, so it is coloured first and keeps the incoming index's ECX;
// retail's object index ECX / table EDX / rigid body ESI needs both above it. Forms: main's case 0 through the bit2 view
// 96 [0] (same score); object index, absolute index, table, type, rigid body 111 [9]; object index, table, absolute
// index, rigid body, type 83 (256 B) [0]; the rigid body first with const element and table pointers 96 (256 B) [13].
// Body unchanged.
// M3 lane 6 r249 (fast, caller 0x1d5bf0 in brackets; control 96 [0]). Round 60's 24 form rebuilt 24 at 256 B [0]:
// only the entry rotation (object index EDX, table ESI, rigid body ECX against retail's ECX, EDX, ESI) and the byte
// type's `mov al` + `movzx eax, al` are left; with a long type 89 [0] (retail's one movzx, the entry then one
// instruction short). Allocator reading of the long-type form: the absolute index 110, the rigid body 94, the object
// index 73, the table 53, so the rigid body keeps the incoming ECX; a forced-ranking search on it finds no single
// decision that matches (the rigid body ranked last is the best, 58 of 68 distance left). Natural forms with one type
// local used by both routes, read straight from `headers[component->object_index & 0xffff]` (no index locals), case 0
// as main or through the bit2 view: byte type after the rigid body 136/136 (216 B) [213], before it 117/116 (236 B)
// [213]; long type after the rigid body 141/141 (212 B) [213], before it 105/105 (256 B) [9]. Body unchanged.
// M3 lane 16 r196 (fast, caller 0x1d5bf0 in brackets; control 96 [0]). One-read forms with every local used twice
// (no one-use local): object index, header table, rigid body and a type local read once ahead of the kind test, case 0
// through `headers[object_index & 0xffff].object` or through havok_object_get(object_index) with the type read from the
// table directly; all eight declaration orders with the type after its inputs, byte and long type (22 forms): best
// long type in the order table, object index, type, rigid body 71 (256 B) [168]; object index, type, rigid body 105
// (256 B) [9] in both families; the rest 111 to 137 (216 to 240 B) [209/213]. A datum-index local
// (`component->object_index & 0xffff`) shared by the type read and case 0, long or word, byte or long type, in four
// orders (16 forms) 128 to 141 [209/213]. Every keepable one-read spelling still flips the caller's incoming pair.
// M3 lane 7 r239 (H2M_FAST, caller 0x1d5bf0 in brackets; control 96 [0]). Round 60's one-read form with case 0 through
// the word-bit view's bit2 rebuilt 28 at 256 B [0] (long type 89 [0]). On it, a rigid-body array local for retail's EBP
// base: object index, array, absolute index, rigid body from the array, header array, type 96 [0]; the array first 94
// [2]; header array, array, object index, absolute index, rigid body, type 118 at 268 B [155]; the object index as
// `dword` 28 [0] and const rigid-body and header pointers 28 [0] (same code each). Body unchanged.
// M3 lane 1 r180 (fast, caller 0x1d5bf0 matched in every run; control 96). Round 60's one-read form rebuilt 28, with
// case 0 through the bit2 view 24 at 256 B (case 0 then retail's byte shift; left the entry permutation and the byte
// type's `mov al` + `movzx eax, al`). On the 24 form: the type local as `word` 35 and `short` 35 (260 B), as `dword` 89
// (retail's single `movzx`, but `cmp edi, 7` is then scheduled ahead of the type load); the kind-7 route as
// `if (type == 1) result = 0xc; else result = 1;` with the main switch as its else (one exit) 94, with a long type 101.
// Allocator reading of the 24 form: absolute index 110 (EAX), rigid body 94 (ECX, first free), the component's object
// index 73 (EDX) and the header table 53 (ESI); retail needs the object index and the table coloured ahead of the rigid
// body. A forced-ranking search (40 decisions) gives no match; its best single decision (the rigid body in EBX) leaves
// 39 of 66 distance. Body unchanged.
// M3 lane 4 r274 (fast screen, caller 0x1d5bf0 in brackets; control 96 [0]). Round 60's 24 form rebuilt 24 [0]; on it the
// object index and type locals const 24 [0], the header table a pointer to const 24 [0] (same code each), a long type
// read ahead of the rigid body 122 (276 B) [194]; headers, object index, rigid body, absolute index, long type 86 [13];
// object index, headers, rigid body, byte type read through `headers[(word)object_index]` with case 0 the same 132
// (220 B) [213]. Body unchanged.
// M3 lane 11 r183 (h2m fast, caller 0x1d5bf0 in brackets; control 96 [0]). Round 60's one-read form with case 0 through
// the bit2 view rebuilt 24 at 256 B [0]. On it: the order table, rigid body, object index, absolute index, type 94 [13],
// with a long type 93 [13], without the absolute-index local 94 [13]; rigid body, table, object index, absolute index,
// type 96 [13]; the model pointer as a local ahead of the rigid body 24 [0] (same code), with a long type 89 [0], the
// model local first of all 21 at 256 B [2] (the owner then arrives in EAX and the component on the stack); the type
// read through a pointer to the header element 121 (272 B) [194]; the rigid body declared after `result` 111 (268 B)
// [9]. Reading on the 24 form: a forced-ranking search over all 102 single decisions gives no match (best 19, the
// rigid body in ESI). The entry block's schedule emits ready loads first, so retail's entry order (the table's two
// loads first, the owner chain in EBP, the incoming index copied to ESI, then the object index into ECX) follows from
// the registers alone: the object index's load has to wait for the copy of the incoming index out of ECX, and the
// table in EDX is the only load ready at entry. What is open is one colouring order, the object index and the table
// ahead of the rigid body (ranks here: absolute index 110, rigid body 94, object index 73, table 53). The pass that
// picks the incoming registers uses the same ranks: a forced compile with the object index and the table ranked above
// the rigid body (or with retail's three registers picked) gives their registers but moves the incoming index from ECX
// to EDX, where retail's index arrives in ECX and is copied to ESI (a parameter the first pass holds in a callee-saved
// register). Body unchanged.
// M3 lane 4 r279 (fast screen, caller 0x1d5bf0 in brackets; control 96 [0]). The one-read form (object index, absolute
// index, rigid body, header array, byte type; case 0 through havok_object_get and the word-bit view) rebuilt 28 [0];
// allocator ranks on it: absolute index 110, rigid body 94 (its entry-block cost 8 against 4 for the object index and
// the table, each times 11 candidates), object index 73, table 53. On it: the rigid-body array as a named local, then
// indexed, 96 [0]; both flag selections as ternaries 71 (260 B) [0]; case 0 through the header array at the object
// index local 101 [0]; `result` declared ahead of the type 28 [0] (same code); the kind-7 route as one ternary return
// 94 [0]. Body unchanged.
// M3 lane 11 r188 (fast screen with the caller 0x1d5bf0 in brackets, 0 = still matched; 0x1d5940 reads 221 in the reduced
// image for every body; control 96 [0]; round 118's one-read lead with main's case 0 re-measured 28 at 256 B [0]; body
// unchanged). On main: the two type reads as an if / else pair of switches with one result and one return 100 (264
// B) [0]; both reads through `component->object_index` with no object-index local 97 (264 B) [146]. On the 28 lead:
// the rigid-body array named and the body formed at its two uses 95 (264 B) [14]; both flag selections written as
// `((flags & 8) | 0x30) >> 2` and `>> 3` 70 (260 B) [0]; no absolute-index local with case 0 through
// havok_object_get(object_index) 96 [13]; the header array first and the rigid body after the type (listed order h, o,
// a, t, r) re-measured 106 (264 B) [11]; the kind-7 route as `if (type != 1) return 1; return 0xc;` re-measured 94
// [0]; the absolute index straight from the component with no object-index local re-measured 101 [0]. Reading:
// retail masks the object index twice (EAX at the type read, ECX again in case 0) with the index itself kept in
// ECX, the same unshared index arithmetic as 0x24a691's three multiplies in src/unknown_24a2e7.cpp; here only a
// second read of the component's field (the lead's one-use local) keeps the two apart.
// Sharing the type-1 result across the special and ordinary kind routes: reject special non-primary types first
// 132, primary first or joined at return 176/176, combined primary-or-special gate 179. Primary first with the shared
// header array or its declared object flag 176/176, shared primary default 136, shared handle 175. All lose the caller
// (213). With a separate absolute index and the object flag view, early non-primary rejection gives 102 at 260 bytes
// and preserves the caller, while primary first and the joined return still give 176 and lose it.
// M3 lane 2 r172 (reduced-image screens, caller 0x1d5bf0 in brackets, 0 = still matched; control 96 [0]; body
// unchanged). The one-read lead (object index, absolute index, rigid body, header array, byte type; case 0 through
// havok_object_get(component->object_index) and the word-bit view) rebuilt 28 at 256 B [0], with a long type 89 [0].
// Ledger of the lead's entry block (eleven values): the rigid body's three address steps (the times-nine `lea`, the
// shift and the base add) are all written to the rigid body itself, cost 8, against 4 for the object index and 4 for
// the header array, so it is placed second and keeps the incoming ECX. Retail's rigid body sits behind both (it
// takes ESI, the third free register, after a `mov esi, ecx` copy), which is what one definition from a finished
// address gives (cost 2 to 4). Forms with a long type: the rigid body from a named byte offset (`index *
// sizeof`) added to the array 93 [0] (the offset then scales in ECX and the body takes EDX); from a named array
// base, `rigid_bodies + index`, 95 [0]; the header array declared first with no absolute-index local 93 [13]; the
// type through a plain (not inline) file function of the object index, which the link expands, with case 0 through
// havok_object_get(object_index) 136 at 216 B [213] (the masked index is then shared, as in the listed shared forms).
// M3 lane 6 r268 (fast screen, caller 0x1d5bf0 in brackets; control 96 [0]; body unchanged). Round 60's form with case 0
// through the word-bit view rebuilt 24 at 256 B [0] (aligned 21: only the entry differs). On it: the type bound as
// `byte const &` to the header's field 24 [0] and the header element bound by const reference with both switches on its
// type 24 [0] (same code each: the binding folds); the type bound by const reference with no absolute-index local 94
// [13]. A forced-ranking search on the 24 form (82 decisions evaluated): no match; its best single decisions are the
// type in EBX (instruction distance 35 of 66) and the kind in EBP (35); the rigid body's own register pick 39.
// On main: the kind route's type read from `component->object_index` with the main switch's through the local 96 [0]
// (same code). On the 24 form: the kind route testing the header field itself (`== 1`), the switch on the byte local 94 [0].
// M3 lane GA r53 (22 fast trials with 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0 MATCH; control 96 [0]; body
// unchanged): round 60's byte/long forms rebuilt 24 [0] (al=21, mk=10) / 89 [0] (al=24, mk=11, single movzx + 2-byte
// mov edi,edi pad where retail has mov esi,ecx); byte-offset rigid-body split on byte/long 96 [0] / 94 [0] (hdr-first
// 118 [194], after-type 119 [194]); no entry rigid-body local (CSE from cases 1/7) long/byte/hdr-first 98 [122] / 97 [122]
// / 94 [120] (gives exact retail object_index=ECX/headers=EDX and byte-exact case 0, but moves rigid_body_index to ESI);
// rigid_body after kind-7 long 106 [172]; rigid_bodies array local long 89 [14]; reverse mask (`& 0xffff` entry + `(word)`
// case 0) 97 [13]; unsigned mask `(dword)& 0xffff` 136 [213]; datum union 95 [13]; enum type 89 [0]; switch(kind)
// long/byte 97 [0] / 94 [0]; default:break long 128 [213]; forceinline rb+type helpers 141 [213]; rigid-body bit3 view
// 89 [0]; kind-7 default return 89 [0]; header element pointer + long type 24 [0] (lea+movzx replaces missing mov esi,ecx).
// M3 lane 7 r255 (fast screen with the caller 0x1d5bf0 in brackets and the file's three matched functions; control 96 [0]).
// Lane 1 r102's keepable one-read form (object index, header array, rigid body, byte type, each used twice; case 0
// through `headers[(word)object_index].object`) rebuilt 36 at 256 B [13]. A forced-ranking search on it (94 single
// pick and priority decisions) gives no match: its best (the type kept out of EAX, or the level or the kind moved to
// EBP) leaves 41 of 78 distance, so the incoming component/index pair is not one decision away there either. Its
// declaration orders: o,r,h,t 98 [13]; r,o,h,t 100 [13]; h,o,r,t 100 (260 B) [171]; o,h,t,r 107 (264 B) [9]; h,o,t,r
// 112 (268 B) [168]; r,h,o,t 100 [13]. Round 60's one-read form (o,a,r,h,t; main's case 0) rebuilt 28 [0]: a
// forced-ranking search over pairs of decisions on it (120 evaluated) gives no match either, best 33 of 78 distance
// (the level in EBP with the rigid body ranked one step lower). Body unchanged.
// M3 lane 7 r258 (fast screen with the caller 0x1d5bf0 in brackets and the file's three matched functions; control
// 96 [0]): on main's body the kind-7 route as one ternary return on the type 100 (260 B) [0], as `if (type == 1)
// return 0xc; return 1;` 100 (260 B) [0]; case 0 through the existing flag2 bitfield of unknown_0a58d0.h 96 [0] (retail's
// byte shift, no gain); no rigid-body local, the flags read through the owner at each use 117 (280 B) [122]; case 11 as
// an if/else-if chain 96 (same code). Body unchanged.
// M3 lane 2 r183 (fast screen with the caller 0x1d5bf0 and the file's three matched functions, all MATCH; control
// 96). The one-read lead (object index, absolute index, rigid body, header array, byte type; case 0 through the 0x10a
// flag view of havok_object_get(component->object_index)) rebuilt 28 at 256 B; only the entry's register permutation
// is left (retail: header data EDX loaded first, object index ECX, rigid body ESI after a copy of the incoming index;
// the lead: object index EDX, header data ESI, rigid body kept in ECX). On the lead: the object index through the
// file's existing component_object_index accessor (declared ahead) 28, case 0 through it 28, both 28; the header
// array pointer const 28; the absolute index as a dword 28 (same code each). Body unchanged.
// M3 lane 3 r345 (fast with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH; control 96 [0]).
// Round 60's 24 form (object index, absolute index, rigid body, header array, byte type; case 0 through the word-bit
// view's bit2) rebuilt 24 at 256 B [0]. On it: no rigid-body local, a body-array local `owner->model->rigid_bodies` in
// its place with cases 1 and 7 reading `bodies[rigid_body_index].flags` 95 (264 B) [14], the array local declared first
// 99 (264 B) [14]; the untried declaration orders object index, absolute index, headers, rigid body, type 88 (256 B) [0]
// (the owner chain then splits, its last load folded into the rigid body's add) and object index, absolute index,
// headers, type, rigid body 111 (268 B) [9]; the first of these with a long type 97 [0]. The entry permutation (retail:
// headers EDX, object index ECX, rigid body ESI) did not move in any of them. Body unchanged.
// M3 lane 13 r191 (fast with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH; control 96 [0]).
// Looking for a keepable shape (no one-use locals): round 60's 24 form rebuilt 24 [0]; case 0 through the header array
// at the absolute index 129 [213] (224 B); one component read into the absolute index, used for type and case 0, 133
// [213]; the object index used twice (type and case 0, `& 0xffff` at each) with the type read through the global 133
// [213], its long type 136 [213], case 0 left on the component 94 [13]; the 24 form's declarations with case 0 through
// the existing object getter on the object index 101 [0]; no absolute index (object index, rigid body, headers, type)
// with case 0 through headers at the object index 133 [213] and through the component 94 [13]. Whenever case 0 stops
// reading the component the body shrinks to 220-224 B and the caller loses; the only [0] form under 96 still needs the
// one-use absolute index. Body unchanged.
// Resolving both kind overrides before type dispatch scores 86 with the component getter or a shared header table.
// The getter keeps the caller, but moves the kind-six test ahead of the jump table and adds two differing instructions.
// A two-kind switch scores 110/110, a single result 125/128, type seven handled first 113/113, and the shared
// vehicle layer handled first 141/144. The second score in each pair uses the shared header table.
// Body flags as a word at +0x18 96, as its bit-three member 102, with the object bit
// member too 102. One type before the body, with word mask or bit member 116/116. One header
// for type and object 132/133. Type-first special-kind policies 116, vehicle fallback first
// 171 (caller 0x1d5bf0 213 for all six). On the single-type form the caller-sized word mask
// gives 24 at 256 bytes, the word bit member 72 at 260, caller matched. NOT kept: one-use
// slot and header locals. At 24 the handle is EDX, headers ESI and body ECX at entry.
// Bounded object-type bit for regular dispatch 117, both kind routes 134, special kind only 98.
// Body-flag types selected together 114, with kind seven inside the family 118. Vehicle bit first 123,
// the two types independent of body flags first 110, body lookup inside the flagged family 126.
// At 98 the length is 256, but the shift takes CL, the body index arrives in EDX and caller 0x1d5bf0 scores 9.
// M3 lane GD r1 (22 fast trials with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0 MATCH throughout;
// control 96 [0]; body unchanged): `__thiscall` member of a component-derived view on long-type 24-form 89 [0],
// no-entry-rigid-body CSE long 97 [122], hroat long 93 [13], horat long 86 [13]; direct returns (no result local) on
// 24-form long/byte 89 [0] / 28 [0]; split `rigid_body_index * 9` shifted by 4 on 24-form long/byte 89 [13] / 75 [13];
// forceinline rigid-body getter `(owner, rigid_body_index)` on 24-form long 89 [0]; no-absolute-index `o,h,r,t` with
// `(word)object_index` and bit2 long 98 [13], byte direct returns 36 [13]. Deferring `rigid_body` past `if (kind == 7)`
// on byte-type forms keeps caller 0x1d5bf0 MATCH at 256 B with first diff +0xe and matches all seven retail registers
// (`headers` EDX, `level` EBX, `object_index` ECX, `rigid_body` ESI via `mov esi, ecx`, `owner` EBP, `type` EAX, `kind`
// EDI): with `absolute_index` 93 [0], without `absolute_index` (`headers[object_index & 0xffff]` + component case 0)
// 93 [0], with `(word)object_index` case 0 (zero one-use locals) 96 [0], inverted `if (kind != 7)` 92 [0] (only
// shrink-wrapped `push ebp` and the deferred `rigid_body` computation sit after `cmp edi, 7`); the same with long type
// loses the caller 103 [172] (with or without `absolute_index`), and hoisting a `rigid_bodies` array local ahead of the
// kind test loses the caller 117-125 [153-194]. Body unchanged.
// M3 lane 1 r207 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH each run;
// control 96 at 268/256 B [0], aligned 53, masked 39). On main's body: case 7's kind test with its arms the other way
// round (`kind != 6` first) 95 [0] (aligned 62); case 1's flag test as a ternary 97 [0]; case 7's flag test as a ternary
// 96 [0]; the kind test as `switch (kind)` with the type switch in case 7 103 [0]; case 11 as an `else if` chain 96 [0]
// (same code); case 0's bit read as `[0x10a] & 4` 92 at 264 B [0] (the shift goes, a gain of 4, under the bar). The
// entry register permutation does not move in any of them. Body unchanged.
// M3 lane GD r5 (29 real fast trials across b1-b3 with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0
// MATCH; control 96 [0]; body unchanged): `short`/`char` `rigid_body_index` parameter (caller updated) on 24-form long
// 89/89 [14], byte 46/46 [14], on main 96 [14], `char kind` + `char rigid_body_index` 116 [152] (proves `long`);
// no-entry-`rigid_body` reordered `(component, rigid_body_index, kind, owner, level)` 97 [122]; `(dword)object_index &
// 0xffff` entry + `object_index & 0xffff` case 0 136 [213]; `(word)object_index` entry + `object_index & 0xffff` case 0
// long/byte 94/98 [13]; `headers[object_index & 0xffff]` entry + `headers[(word)object_index]` case 0 long/byte (`orht`
// 97/98 [13], `ohrt` 98/36 [13]); plain `inline` rigid-body getter `(model, index)` 89 [0]; byte-pointer `rigid_body`
// 89 [0]; `model` hoisted before `kind == 7` with deferred `rigid_body` byte/long 115/124 [152]; deferred `rigid_body`
// + direct returns + `(word)` case 0 long/byte 106/99 [0] (+0xe); `if (kind != 7)` with deferred `rigid_body` on `long
// type` **91 [0]** (256 B, +0xe: first `long`-type form matching all 7 retail registers and single `movzx` with 0x1d5bf0
// MATCH, leaving shrink-wrapped `push ebp`, below the 8-point bar; with `switch(type)` + `byte` bitfield 103 [172]);
// `headers` local + two `headers[object_index & 0xffff].type` reads (`ohrb` 111 [0] at +0x7 putting `headers` in EDX,
// `orhb` 97 [0], `horb` 117 [160], with `absolute_index` 78 [13], with clean/word case 0 125 [213] / 111 [13]).
// M3 lane 14 r200 (H2M_FAST, caller 0x1d5bf0 in brackets, the file's three matched functions MATCH each run; control 96
// [0]). Allocator ranks on main: object index 70, rigid body 59, the main switch's header temporaries 40 and 26. On
// main: the main switch's type read through `component->object_index` with the kind route's through the local 91 at
// 256 B [146] (the incoming registers move); the reverse (kind route through the component) 96 [0]; the rigid body
// declared ahead of the object index 100 (264 B) [13]; the header array as a local for both type reads, after the
// rigid body 97 (260 B) [0], declared first 117 (272 B) [160]. Body unchanged.
// M3 lane GA r72 (34 untried fast trials with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0 MATCH
// throughout; control 96 [0]; body unchanged): deferred `rigid_body` past `if (kind == 7)` with zero one-use locals
// (`byte type`, `switch (type)` for kind 7, `bit2` view, single-exit `else`, early return, direct returns, with/without
// `headers` local, or `headers[component->object_index & 0xffff]` case 0) 93 [0] at 256 B (+0xe, aligned 39: matches
// all 7 retail registers, leaving shrink-wrapped `push ebp` + deferred `rigid_body` and `byte type`'s `mov al + movzx`,
// gain under 8-point bar; `headers` first 99 [13], `word`/`short` type 111 [172]); same deferred `rigid_body` on `long
// type` with `if (type == 1)` (`kind != 7` first, with/without `absolute_index` or `headers` local, direct returns) 93
// [0] at 256 B (+0xe, all 7 retail registers + single `movzx`, branchless `sbb`), `kind == 7` first / single-exit `else`
// 108 [0] (240 B, +0xe); deferred `rigid_body` on `long type` with `switch (type)` (`kind != 7`, single-exit `else`,
// `switch (kind)`, explicit `default`, `headers` first, cases 0/7/11 + `__assume(0)`) 102-151 [172] (`type` takes ESI);
// splitting `body_offset`, `rigid_bodies`, or `model` into entry while deferring the rest 107 [194] / 117 [153] / 103
// [194]; entry `rigid_body` after `type` with no `absolute_index` (`ohTr`/`hoTr` + `switch` 122/126 [194]; `ohTr` +
// `if (type == 1)` byte/long 95/96 [0], `ohrT`/`horT` + `if (type == 1)` long 98/98 [13]); `kind != 7 ? &... : NULL`
// ternary guard 106 [172]; `byte *` `* 0x90` / commuted `* 0x90` / `byte *` headers `* 12` on 24-form long 89 [0] each.
// M3 lane GB r71 (16 untried fast trials with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0 MATCH; control
// 96 [0] at 268/256 B; body unchanged): `headers` local + two-read `if (kind == 7) ... else ...` with result/direct
// returns 116 [0] / 108 [0] (`+0x7`, `headers=EDX`, `al 53 -> 36, mk 42 -> 28`, no PRE hoist), with `switch (kind)` 106
// [0]; raw byte indexing `g_4e0300->data[(object_index & 0xffff) * 12 + 3]` 2-read 96 [0] / 1-read long 86 [13] (256 B);
// ascending case order (0, 1, 7, 11) on HEAD 103 [0] / on 24-form 67 [0]; `switch (type)` first with `kind == 7` inside
// each case 121 [213] (232 B); deferred `rigid_body` with `if (kind != 7)` + `byte type` + `switch (type)` 92 [0] (`+0xe`,
// 256 B, all 7 retail registers exact, zero one-use locals, under 8-point bar), with `switch (kind)` + `long type` +
// `if (type == 1)` 93 [0], with no `rigid_body` local 92 [122]; plain `inline` `rigid_body` getter on 24-form 28 [0];
// `inline` type getter after/before `rigid_body` 141/117 [213]; HEAD direct returns + `bit2` view 96 [0].
// M3 lane 6 r293 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, MATCH; control 96 [0]).
// Allocator reading of the one-read form (object index, absolute index, rigid body, header array, byte type; case 0
// through the component; rebuilt 28 at 256 B [0]): the rigid body ranks 94, 88 of it from its definition in the entry
// block (cost 8 there against 4 each for the object index and the header array, eleven candidates in that block), so it
// colours before the object index (73) and the header array (53) and keeps the incoming index's ECX; coloured after both
// it would leave them ECX/EDX and take ESI, retail's permutation. Forms on that body: the rigid body as the body array
// plus an in-place `+= rigid_body_index` 28 (same code); as `(byte *)` array plus `index * 0x90` with the byte type 28
// (same code); the body array named and the rigid body formed from it 96 [0]; the body array named ahead and the rigid
// body formed after the type read 126 (276 B) [189]; on main's body the body array named 108 [0]. Body unchanged.
// M3 lane 14 r203 (H2M_FAST, caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, MATCH each run; control 96
// [0]). Round 118's one-read form rebuilt 28 at 256 B [0]. Allocator ledger on it: the rigid body ranks 94 (88 of it
// from its cost-8 definition in the eleven-candidate entry block), the absolute index 110, the object index 73 (44
// entry, 30 case 0), the header array 53 (44 entry, 10 case 0); retail's permutation needs the rigid body below the
// header array, and a forced-ranking search of 30 single decisions has no match (the rigid body dropped to the bottom
// leaves the opening still off). On the one-read form: a long type 89 (same alignment, one row shifted); the rigid
// body as `rigid_bodies + rigid_body_index`, the header array as a pointer to const, `result` declared first, the
// rigid body as a pointer to const 28 each (same code); the kind-7 path as `if (type == 1)` 94; the rigid body as a
// const pointer 28 (same code); a named body offset (index times the record size) added to the body array in the
// entry 96 (the rigid body then takes EDX and the owner chain loads first). Body unchanged.
// M3 lane GA r77 (30 untried compiled fast trials across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH; control 96 [0], one-read lead rebuilt 28 [0] at 256/256 B, al 31, mk 12; body
// unchanged): zero-extra-local one-read forms without `object_index`/`absolute_index` locals (no `headers`: `tr`/`rt`
// byte 117 [213] / 136 [213], long 105 [9] / 141 [213]; with `headers` local: `htr` byte/long 88 [11] / 116 [194],
// `hrt` byte 95 [13], `rht` byte 110 [13]); on the one-read lead, `model` local, `pool` local, `rigid_body` reference,
// single-exit `else`, byte-shift case 0, `byte bit2` view, and explicit `headers[component->object_index & 0xffff]`
// case 0 all 28 [0] (same code; `long type` 89 [0], `dword type` 89 [0], `word type` 39 [0] at 260 B); untried
// byte-type declaration orders on the lead: `hroat` 94 [13], `roaht` 96 [13], `hoart` 83 [2] (256 B, al 30, loads
// `g_4e0300` first, `long` 91 [2]), `horat` 25 [13] (256 B, `havok` or `headers` case 0), `oahtr` 111 [9] (same as
// uninit `rigid_body` declared first), `hoatr` 106 [11]; `(word)component->object_index` in `headers` case 0 94 [208].
// M3 lane 13 r203 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH each run;
// control 96 [0]; the one-read 28 form rebuilt 28 [0] at 256 B). The component as a pointer to const 96 [0], on the 28 form
// 28 [0]; the owner as a pointer to const 96 [0], on the 28 form 28 [0]; the body index as a dword 96 [0], on the 28 form
// 28 [0] (all identical code); on the 28 form the kind test inverted (`if (kind != 7)` around the main switch, the kind-7
// switch after it) 95 [0]. Left on the 28 form: the object index loads first into EDX and the header data takes ESI
// (retail loads the header data first into EDX), and the byte type is read `mov al` plus `movzx` where retail has one
// `movzx`. Body unchanged.
// M3 lane 7 r278 (fast with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH; control 96 [0]).
// Reading: retail copies the incoming body index (`mov esi, ecx`) and scales the copy in place, so the index arrives
// in ECX but is coloured ESI with the rigid body; on the one-read 28 form the allocator colours the index ECX with
// the rigid body (in-place `lea ecx`), and a forced-ranking search of 12 single priority decisions moves the
// arrival registers with the colours (the rigid body ranked last: owner and level move, `ret 4`). Forms: the 28
// form with case 7 forming the rigid body again from the owner (case 1 through the local) 93 [9] (the rigid body
// ranks 28 and retail's object index ECX and header data EDX appear, the index then arrives in EDX), with case 1
// formed again instead 93 [9]; the first of these in the orders rigid body, object index, absolute index, headers 94
// [13], headers, rigid body, object index, absolute index 96 [171], rigid body, headers, object index, absolute
// index 93 [13], object index, headers, rigid body, absolute index 93 [13]; the body index as `char` or `short` (the
// caller's declaration with it) 89 [14] each (the index goes on the stack). Body unchanged.
// M3 lane GB r81 (40 untried fast trials across 2 batches with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0
// all MATCH; control 96 [0] at 268/256 B; body unchanged): `__stdcall`, `__thiscall` (on `s_havok_component` and
// `s_physics_model_owner`) and parameter orders keeping `owner` before `level` (`rckol`, `crkol`, `ckrol`, `kolcr`, `olcrk`)
// on the exact `24`-form (`if/else` case 7, `bit2`, 256 B) all compile to the exact same `24 [0]` (`al=25, mk=10`; with
// ternary case 7 `49 [0]` at 260 B, `long type` `97 [0]` at 256 B); `__cdecl` breaks the caller `70 [156]` / `72 [169]`.
// On zero-one-use-local `o,h,r,t` (`headers[(word)object_index].object` case 0): `__stdcall`, `__thiscall` (comp/owner) and
// all 6 tested parameter orders (`rckol`/`crkol`/`kolcr`/`olcrk`, `__fastcall`/`__stdcall`) stay `39 [13]` (long `97 [13]`),
// proving LTCG `DecideRegArgs` follows `rigid_body`'s entry cost 8 vs `component`'s 4 regardless of convention or param
// order. With `__stdcall`: `hoart` `83 [2]`, `horat` `21 [13]` (`256 B`, `g_4e0300` first), `ohTr` byte/long `106 [11]` /
// `126 [194]`, `bodies` array local byte/long `122 [194]` / `117 [194]`, `object_header_get` helper byte/long `106 [9]` /
// `122 [194]`, HEAD `96 [0]`. Deferred `rigid_body` with `headers[component->object_index & 0xffff].object` case 0 and
// `if/else` case 7 (`byte` `kind != 7` / `kind == 7`, `long` `if (type == 1)`) `92 [0]` / `93 [0]` / `93 [0]` (`+0xe`, 256 B,
// all 7 retail registers exact, under 8-point bar; with `__stdcall` + `(word)` case 0 `95 [0]`, hoisted `model` `105 [194]`).
// Body unchanged.
// M3 lane 11 r216 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B, aligned 53, register-masked 39; the 24 form rebuilt 24 [0] at 256 B, aligned 21, masked
// 10; body unchanged). The colouring ledger of the 24 form: the entry block references 11 candidates, so each entry
// reference weighs 11; absolute index 110 (EAX), rigid body 94 (88 of it from the entry block, four references: ECX),
// object index 73 (EDX), result 60, header array 53 (ESI), body index parameter 44 (ECX). Retail's registers (object
// index ECX, header array EDX, rigid body ESI behind both, the parameter copied `mov esi, ecx` at entry) need the rigid
// body below 53, which is two entry references or fewer; lane GB r81's deferred rigid body reaches that order only by
// moving the definition out of the entry block. New forms: the kind test and both switches as a file-local inline
// helper taking the type as a `long` argument (so the byte is widened once at the call), declarations object index,
// rigid body, headers / with an absolute index local / headers first / the rigid body formed in the argument, 154
// [232] each (196 B, the same code: this function shrinks and the caller's call setup changes); the helper's type a
// `byte` 160 [270] (192 B), with the absolute index local the same. The 24 form with a `long` type re-measured 89 [0]
// (256 B, aligned 24, masked 11: retail's single `movzx`, placed after the kind compare). A forced-ranking search of
// 30 single decisions on that long-type form found no match: best distance 31 of 38 with the rigid body picked into
// ESI, lock 63 with case 0's temporary in ECX; four register moves differ at once (index ECX to ESI, object index EDX
// to ECX, headers ESI to EDX, and the owner chain), so three or more decisions are needed together.
// M3 lane GD r24 (20 untried fast trials across 2 batches with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/
// 0x1d5ec0 all MATCH throughout; control 96 [0] at 268/256 B, +0x1; body unchanged): split `if (kind == 7 && type == 1)
// return 0xc; if (kind == 7) return 1;` on main 100 (260 B) [0], on 24-form long/byte 101/94 (256 B) [0], on zero-one-
// use `o,h,r,long type` + `(word)` case 0 102 (256 B) [13], on deferred `rigid_body` long 108 (240 B, +0xe) [0];
// identical `type = ...` prefix in both `if (kind == 7)` and `else` (testing PRE hoist) with `headers` long/byte 111/108
// (268 B, +0x7) [0] and global long 96 [0] (no PRE hoist); `__forceinline` dispatch helper (entry/deferred `rigid_body`)
// 122 (276 B) [194] / 102 (264 B) [172]; retail function order (moved after 0x1d5ec0) on main 96 [0] / deferred `rigid_body`
// long 93 (256 B, +0xe) [0]; `o,h,type,r` + `if (kind != 7)` with `if (type == 1)` long 91 (256 B, +0x1) [0] (under keep
// bar; still keeps `rigid_body` in ECX), with `switch (type)` byte/long 94 [9] / 115 [194], with `absolute_index` 115
// [194], with `model`/`bodies` split 102/110 [194]; deferred `rigid_body` long + `if (kind != 7)` with `switch`/`if`
// 102 [172] / 93 (256 B, +0xe) [0]. Body unchanged.
// M3 lane GB r86 (28 untried fast trials across 3 batches with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/
// 0x1d5ec0 all MATCH; control 96 [0] at 268/256 B, +0x1; body unchanged): HEAD two-read with deferred `rigid_body`
// 100 (264 B) [0], with `headers` local 91 (260 B) [2], HEAD `if (kind != 7)` + `if (type == 1)` 98 (260 B) [0];
// deferred `rigid_body` after `if (kind == 7)` with `o,a,h,t` byte 93 (256 B, +0xe, `if`/`?` bit2 same, all 7 retail
// regs + `mov esi, ecx`) [0] / long 103 [172], with `switch (kind)` + `o,h,byte t` (zero one-use locals) 92 (`?` bit2)
// / 95 (`if` bit2) (256 B, +0xe) [0], with `h,o,t` byte/long `if (kind != 7)` 96 [13] / 116 [194]; hoisting
// `rigid_bodies` or `model` before `if (kind == 7)` / `switch (kind)` on deferred `rigid_body` 96-109 [194]; hoisting
// `body_offset = rigid_body_index * sizeof` before `if (kind == 7)` on `o,a,h,t` byte 85 (260 B, +0xa, byte-exact
// case 7, match-only one-use locals) [0], without `absolute_index` 107 (264 B) [0], `body_offset` before `type` 121
// [194], long `type` 116 [194], `body_offset` + `rigid_body` both in entry 30 (256 B, match-only) [0]; zero-one-use
// `o,h,byte type,r` + `if (kind != 7)` + `if (type == 1)` 91 (256 B, under keep bar) [0], long + `(word)` case 0 96
// [0]; `o,t,r` (no `a`/`h`) byte/long 106 [9] / 124 [194]; `rigid_bodies` in entry with body formed at uses (`o,a,b,h,t`
// long / `h,o,a,b,t` byte) 89 [14] / 94 [172]; `model`-first long 86 [2], byte + `(r,c,k,o,l)` params 25 [2]; both
// `model` and `rigid_bodies` locals in entry long 95 [0]. Body unchanged.
// M3 lane 15 r204 (fast screens with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH each
// run; control 96 [0] at 268/256 B): case 11's inner choice as `level < 5 ? 3 : 5` 96 [0] (same code); case 11 as
// `if (level >= 5) ... else if (level > 1) ... else ...` 99 [0]; the type cases ordered 0, 7, 1, 11 103 [0] and 11, 7,
// 1, 0 98 [0]; both flag tests inverted (`(flags & 8) == 0` picking the low value) 96 [0] (same code). Body unchanged.
// M3 lane GB r89 (22 compiled untried fast trials across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH throughout; control 96 [0] at 268/256 B, +0x1; body unchanged): zero-one-use
// `headers[(word)object_index].object` case 0 with `byte` bit2: `hort` long/byte 49 (256 B) [171] / 100 (260 B) [171]
// (`rckol` same 100 [171]), `hotr` long/byte 122 [194] / 112 [168], `ohtr` long/byte `switch` 119 (+0xd, `headers=EDX`
// + `object_index=ECX` + `mov esi, ecx`, `type` takes `EDI`) [194] / 107 [9], `ohtr` long/byte `if (type == 1)` 104
// (240 B) [0] / 99 (256 B) [0], `ohrt` byte with `(c,k,r,o,l)`/`(k,c,r,o,l)` 36/36 (256 B) [13], `ohrt` long `kind !=
// 7` 98 (256 B) [13]; deferred `rigid_body` + `(word)` case 0 (zero one-use locals): `if (kind != 7)` + `byte` `switch`
// 93 [0] (256 B, +0xe, all 7 retail regs, under keep bar) / `long` `if (type == 1)` 94 [0] (256 B, +0xe, all 7 retail
// regs + single `movzx`), `if (kind == 7)` + `byte`/`long` `switch` 96 [0] / 119 [194], `long` `if (type == 1)` 108
// (240 B) [0], hoisted `bodies` 104 [194]; on 24-form: split `bodies` + `offset` + `rigid_body` byte/long 121/115
// [194], `enum` type 89 (256 B) [0]; HEAD + `byte` bit2 + `if (type == 1)` 100 (260 B) [0]. Body unchanged.
// M3 lane GA r93 (16 compiled fast trials with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0 all MATCH
// throughout; control 96 [0] at 268/256 B, +0x1, al 53, mk 38; body unchanged): zero-one-use one-read forms using
// `object_index` for both `type` and case 0 (`byte` bit2 view): `o,h,t,r` single-exit `result` long/byte 105 [9] (256 B)
// / 117 [213] (236 B), `o,h,t,r` `switch` with explicit `default: return 1` long/byte 105 [9] / 117 [213], `o,r,t` no
// `headers` local + `havok_object_get(object_index)` long/byte 136 [213] (216 B) / 133 [213] (220 B), `o,t,r` no
// `headers` local + `havok_object_get(object_index)` long/byte 105 [9] (256 B) / 117 [213] (236 B), inline
// a type-read helper `type_helper(object_index)` + `havok_object_get(object_index)` in `o,r,t`/`o,t,r` long 136 [213] / 105 [9],
// split `model`/`bodies` ahead of `type` (`o,h,m,t,r` / `o,h,b,t,r` long) 105 [189] / 104 [189] (256 B), `const &`
// `rigid_body` on `o,h,t,r` / `o,h,r,t` long 105 [9] / 133 [213]; on HEAD, case 0 through `havok_object_get(object_index)`
// with `byte` bit2 view / plain shift 91 [146] / 91 [146] (256 B). Every one-read form using `object_index` twice CSEs
// the header address and changes the caller's incoming registers. Body unchanged.
// M3 lane GD r33 (26 compiled untried fast trials across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH; control 96 [0] at 268/256 B, +0x1, al=52, mk=38; body unchanged): asymmetric
// non-`(word)` case-0 masking on zero-one-use `o,h,r,t` (byte-offset case 0 on typed `headers` byte/long 128/133 [213],
// byte-offset entry + typed case 0 128 [213], `0xffffu` case 0 128 [213], `(dword)object_index & 0xffff` case 0 128 [213],
// `(dword)object_index % 65536` case 0 128 [213]) all still CSE with entry's mask (`224`/`220 B`), whereas raw `byte *`
// `o,h,r,byte t` + `(word)object_index` keeps case 0 unshared at 36 [13] (256 B). On the one-read `oarht` lead:
// `(dword)rigid_body_index` subscript byte/long 28/89 [0] (same code), `(& 4) != 0` case 0 48 [0], `if (kind != 7)` long
// + word-bit2 97 [0]. On deferred `rigid_body` (`if (kind != 7)`, zero one-use locals): byte + direct returns + `(word)`
// case 0 93 [0] (256 B, +0xe; raw `byte *` 93 [0]; `result = NONE` 93 [0]; word-bit2 93 [0]; `(& 4) != 0` 95 [0];
// component case 0 + word-bit2 92 [0] at 97/97 insns, under keep bar), long + `if (type == 1)` + word-bit2 / `& 4`
// 93 [0] / 109 [0], long + `switch (type)` + direct returns 114 [194]. Entry `o,h,t,r`/`h,o,t,r` + `if (kind != 7)` +
// word-bit2 byte 93 [9] / 93 [11], `o,h,long t,r` + `if (type == 1)` + `(word)` 96 [0]. On two-read HEAD: `headers` +
// deferred `rigid_body` + `if (kind != 7)` + direct returns 101 [0] (260 B), main-branch `headers` + word-bit2 96 [0],
// `if (kind != 7)` + direct returns + bit2 103 [0]. Body unchanged.
// M3 lane GD r37 (25 compiled untried fast trials + 1 diag across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH; control 96 [0] at 268/256 B, +0x1; body unchanged): reverse asymmetric mask
// (`headers[(word)object_index].type` at entry + `havok_object_get(object_index)` in case 0, `o,h,r,t`/`h,o,r,t`
// byte/long, `if`/`switch` kind-7) 94-98 [13] (emits `movzx` at entry instead of retail's `and 0xffff`); datum
// union (`parts.index` entry + `value & 0xffff` case 0) 98 [13]; single-exit `result = 1` before `if (kind == 7)` on
// `oarht` byte/long 95 [0] / 104 [194], on `hort` long 103 [155]; `switch (kind)` on `oarht` byte/long 95 [0] / 97 [0],
// on `hort` long 94 [171]; no `rigid_body` local (`owner->model->rigid_bodies[rigid_body_index].flags` in cases 1/7,
// `o,h`/`h,o` long) 93/98 [122-125]; `short type` on `oarht` 39 [0] (260 B, al=21, mk=10); `horat` long 86 [13] (256 B,
// mk=9); `word flags` in `s_physics_rigid_body` 28 [0] on `oarht` byte / 96 [0] on HEAD (same code); deferred
// `rigid_body` `o,h`/`h,o` long 103 [172] / 111 [13]; HEAD without `__assume(0)` 109 [0] (280 B); HEAD `TEST_FIELD_BIT`
// on `rigid_body->flags` 98 [0] (272 B); diagnostic `/Ob1` on `oarht` long 89 [0] (same code). Body unchanged.
// M3 lane GC r36 (25 untried compiled fast trials across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH; control 96 [0] at 268/256 B, +0x1; body unchanged): on the match-only `oarht`
// one-read base (`28 [0]` byte / `89 [0]` long at `256 B`), `__thiscall` `s_rigid_body_block::operator[]` (`byte`/`long`),
// `__thiscall` `owner->get_rigid_body` + `pool->headers()` (`long`), single-exit `if (kind == 7) { switch (type) { case 1:
// result = 0xc; break; default: result = 1; break; } } else switch (type)` (`byte`/`long`), `default: __assume(0)` at top
// of main switch (`byte`/`long`), explicit unreachable cases `2..6, 8..10` (`long`), case 11 `else if` (`byte`), and case 0
// `(bit2 << 1) | 9` (`long`) all tie (`28 [0]` / `89 [0]`); signed `char type` `28 [0]` (`mov al` + `movsx eax, al`);
// `case 0` first `0, 1, 7, 11` (`long`) `87 [0]`; case 0 `if/else` (`long`) `97 [0]`. On zero-one-use `o, h, r, t`
// (`byte`/`long`): reverse datum union (`value & 0xffff` entry + `parts.index` case 0) blocks CSE at `36 [13]` / `98 [13]`
// (`256 B`, flips caller as `(word)object_index`), whereas `((dword)object_index << 16) >> 16` and bitfield datum union
// `bf.index` both CSE at `128 [213]` / `133 [213]` (`224/220 B`). On deferred `rigid_body` (`if (kind != 7)`, zero
// one-use locals, `256 B, +0xe`, `headers=EDX` first): `byte` + `if (type == 1)` + `(word)` case 0 `98 [0]`, `byte`
// single-exit `switch (type)` + `(word)` case 0 `93 [0]`, `long` + `if (type == 1)` + `(bit2 << 1) | 9` `93 [0]`; zero-one-
// use `o, h, long type, r` + `if (kind != 7)` + direct returns + `(word)` case 0 `96 [0]` (`256 B`). On HEAD (`96 [0]`):
// `(bit2 << 1) | 9` `96 [0]` (same code), two-read `if (kind != 7)` keeping `result` `103 [0]`.
// M3 lane 12 r243 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B): round 60's one-read form rebuilt 28 [0] (256 B, aligned 18, masked 8); on it the rigid
// body formed in two steps on the one local (`rigid_body = owner->model->rigid_bodies; rigid_body += index;`) 28 [0]
// (same code), with a long type 89 [0]; the type declared `byte const` 28 [0]; the object index as `dword` 28 [0]; the
// absolute index as a `word` local from `(word)object_index` 98 [13]. Body unchanged.
// M3 lane GC r40 (36 compiled untried fast trials across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH throughout; control 96 [0] at 268/256 B, +0x1; body unchanged): `r`-after-`t`
// orders with `if (type == 1)` / `if (type != 1)` and `component->object_index` case 0: `oahtr` byte/long 100 [0] /
// 102 [0] (256 B), `ohtr` `if (type != 1)` byte/long 95 [0] / 96 [0] (256 B, al=42/45, mk=33/36), `hotr` and `hoatr`
// byte/long 95 [2] / 96 [2] (`(word)object_index` 100 [160] / 103 [160]); `ohtr` long + `switch (type)` with explicit
// `default: return 1` 124 [194] (+0xd, 276 B) and `switch (kind)` long/byte 115 [194] / 94 [9] (emits `headers=EDX` +
// `object_index=ECX` + `mov esi, ecx`, while `rigid_body` steals `EAX` and pushes `type` into `EDI`, dropping `kind`
// to stack). Hoisting `rigid_bodies` (`hbotr` sw/if1 long 123 [154] / 100 [155], byte+`(word)` 124 [154]; `obhtr`
// 124 [152]) or `model` (`ohmtr` sw/if1 long 120 [194] / 95 [194]; `homtr` sw long / if1 byte 123 [194] / 98 [194])
// ahead of `type` with `rigid_body` formed after `type` and non-CSE case 0 loses the caller in every order. Zero-one-
// use `ohrt` with `headers[(word)(object_index & 0xffff)]` or `headers[(long)(word)object_index]` blocks CSE identically
// to `(word)object_index` at 36 [13] byte / 98 [13] long (256 B). Deferred `rigid_body` (`if (kind != 7)`) with word-
// bit2 (`shr al, 2` exact): `o,h,byte t` + `switch` + `havok_object_get`/`headers` component case 0 (direct returns or
// `result`) 92 [0] (256 B, 97/97 insns, +0xe, al=57, mk=55: all 7 retail regs + `mov esi, ecx` + exact case 0, under
// 8-point keep bar), `(word)` case 0 93 [0], `long t` + `if (t == 1)` 93 [0] (`(word)` 94 [0], `oah` + `(word)` 94 [0]).
// Entry `if (kind != 7)` + `if (type == 1)` (`ohrt`/`hort`/`oarht` long) 94 [13] / 94 [13] / 97 [0] (256 B); HEAD
// `bit2` + `kind != 6` + `level > 1` 100 [0]. Body unchanged at 96.
// M3 lane GD r46 (16 compiled untried fast trials with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0
// all MATCH throughout, 0 caveats; control 96 [0] at 268/256 B, +0x1; body unchanged): deferred `rigid_body` with
// `headers[component->object_index & 0xffff].object` + word-bit2: `o,h,byte t` + `if (kind == 7)` `switch` 93 [0]
// (256 B, +0xe, al 40, mk 36, under keep bar), `long` `switch`/`if (type == 1)` 103 [172] / 108 [0] (240 B);
// `h,o,byte t` + `if (kind == 7)` / `if (kind != 7)` 99 [13] / 96 [13]; `o,h,byte t` + `if (kind != 7)` + inline
// `rigid_body` in cases 1/7 97 [122]; hoisting `model` (`o,h`/`h,o` byte) or `bodies` (`if == 7`/`!= 7` byte) before
// the kind check with deferred `rigid_body` 113/112/119/110 [194]. Entry `r`-before-`t` with
// `headers[component->object_index & 0xffff].object` + word-bit2 + `switch (type)`: `ohrt` byte/long 25 [13] /
// 86 [13] (256 B, 97/97i, mk 20/17), `hort` byte/long 25 [13] / 86 [13] (256 B, 97/97i, mk 19/16), `hrot` byte
// 94 [13], `roht` long 98 [13]. Body unchanged at 96.
// M3 lane GB r108 (32 compiled untried fast trials across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH throughout; control 96 [0] at 268/256 B, +0x1, al 52, mk 39; body unchanged):
// on the match-only `oarht` base with word-bit2: splitting `rigid_body = owner->model->rigid_bodies;` ahead of
// `object_index` or after `absolute_index` with `rigid_body += rigid_body_index;` after `headers` 88 [0] byte (256 B,
// 97/97i, al 20, mk 13) / 97 [0] long (al 22, mk 14, folds `[ebp+0x3c]` into `add ecx, [ebp+0x3c]`); splitting
// `off9 = rigid_body_index * 9; off = off9 << 4; rigid_body = ... + off;` drops `rigid_body` below `headers` into
// `EDX` with `headers=ECX` (`oarht` long/byte 94/96 [0], 256 B, `object_index=ESI`, drops `push ebp`; after `headers`
// `oah`/`oha` or `off90` 117-119 [194]; before `absolute_index` 91/97 [13]); `((rigid_body_index * 9) << 4)` inline
// long 89 [0]; `ohmart` byte / `oahmrt` long 117/115 [194]; case 0 `if/else` on `oarht`/`ohart` byte 48/91 [0];
// `ohart` `ho` + `switch (kind)` byte 93 [0]. Inline type helper reading `long o = c->object_index` blocks CSE against
// `havok_object_get(component->object_index)` (after `rigid_body` long 98 [13], before byte 106 [9], with `headers`
// byte 94 [13], 256 B), while passing `component->object_index` as the inline parameter CSEs both masks (136 [213],
// 216 B). Clean zero-one-use forms keeping `[0]`: two-read `if (kind != 7)` with main `headers` 104 [0], `o,h,r` 106
// [0] (+0x7), `switch (kind)` direct 106 [0], `if (kind != 7)` + `if (type == 1)` direct 103 [0], `if (kind == 7)` +
// `if (type == 1)` + main `headers` 100 [0]; deferred `rigid_body` long + `if (kind != 7)` single-exit `(word)` 94 [0],
// ternary 93 [0], `if/else` case 0 95 [0] (256 B, +0xe). Body unchanged at 96.
// M3 lane GB r110 (26 untried fast trials across 2 batches with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/
// 0x1d5ec0 all MATCH; control 96 [0] at 268/256 B, +0x1; body unchanged): attempting to break case-0 CSE without
// `(word)` via in-place `object_index &= 0xffff;` inside case 0 (`o,h,r,t` byte/long 128/133 [213], deferred
// `rigid_body` byte/long 101 [60] / 137 [213]), block-scoped `long slot = object_index & 0xffff;` (128 [213]), or a
// 4-byte value-struct datum getter (128 [213]) still CSEs both masks (`216-224 B`). Explicit 4-case kind-7 switch +
// `__assume(0)` emits a jump table (`oarht` byte/long 139/142 [0] at `296/292 B`, deferred long 155 [172]); deferred
// `dword type` switch 102 [172]; deferred long `if (type != 1) return 1; return 0xc;` 93 [0] (`+0xe`, `sbb`).
// Identical code: `dword flags` in `s_physics_rigid_body` (`oarht` byte 24 [0], HEAD 96 [0]), inline `((index * 9) <<
// 4)` on `oarht` byte 24 [0], HEAD single-exit `goto done` 96 [0]. Placing `body_offset = rigid_body_index * sizeof`
// after `byte type` with deferred `owner->model->rigid_bodies + body_offset` keeps `[0]` and puts `headers=EDX` first
// (`+0xa`), `mov esi, ecx`, and `object_index=ECX` in the entry block (`if (kind != 7)` `o,h,t`/`o,a,h,t` 96 [0] at
// `260 B`, `al=36`; with `(word)object_index` case 0 85 [0] at `256 B`, `97/97` insns, match-only one-use local; `if
// (kind == 7)` `o,h,t` 107 [0] at `264 B`, `al=21, mk=21`; `long` `if (type == 1)` 104 [194]), but puts `type` in
// `BL`, `level` in `EBP`, and the `owner` chain past `cmp edi, 7`; moving `rigid_body` back into entry after
// `body_offset` reverts to `object_index=EDX`/`headers=ESI`/`rigid_body=ECX` (`o,a,h,t` byte/long 26 [0] / 119 [194],
// `o,h,t` byte/long 40 [0] / 117 [194]); `rigid_bodies` after `type` with deferred `rigid_body` byte/long 110/103
// [194] (`+0xd`).
// M3 lane 4 r321 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0, all MATCH each run;
// control 96 [0]). Reading: retail loads the header data into EDX while the component (EAX) and the body index (ECX)
// are still live, so the owner chain becomes its own short candidate in EBP. One-read forms with a `byte type` used
// by both switches and direct returns: the kind-7 path as `return type == 1 ? 0xc : 1;` 137 [213] (216 B), with an
// object-index local for the type and case 0 137 [213], with the rigid body declared first 141 [213] (212 B), with
// main's kind-7 switch 117 [213] (236 B); main's body with cases 11 and 1 as conditional-expression returns 97 [0].
// Body unchanged.
// M3 lane GD r53 (14 untried compiled fast trials with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0
// all MATCH unless noted, 0 caveats; control 96 [0] at 268/256 B, +0x1; body unchanged): on 2-read HEAD: word-bit2
// alone 96 [0], `headers[component->object_index & 0xffff].object` + word-bit2 96 [0], single-exit `if/else` 96 [0],
// direct returns 98 [0] (272 B), `switch (kind)` 104 [0], deferred `rigid_body` + direct returns + word-bit2 105 [13].
// Zero-one-use 1-read forms: a file-local type lookup on `(word)object_index` 93 [208] (256 B); no `object_index`/`headers`
// locals with `(word)component->object_index` case 0 byte/long 93 [208] / 59 [177] (256/260 B); entry byte-pointer
// `rigid_body` arithmetic 107 [9]; deferred `rigid_body` `enum` type 95 [0] (256 B), `switch (kind)` long 114 [194],
// `rigid_bodies + rigid_body_index` 91 [0] (256 B, +0xe), ascending cases `0, 1, 7, 11` 87 [0] (256 B, +0xe: NOT kept:
// relies on steering `(word)` cast, wrong case order vs retail's `11, 1, 0, 7`, and shrink-wrapped `push/pop ebp`).
// M3 lane GD r55 (28 untried compiled fast trials across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH throughout, 0 caveats; control 96 [0] at 268/256 B, +0x1; body unchanged):
// mixed `s_record_pool *pool = g_4e0300` local vs global (entry `pool` + `havok_object_get(object_index)` long/byte
// 136/133 [213] at 216/220 B, `o,r,pool,t` / `o,pool,r,t` 136/133 [213]; reverse `g_4e0300` entry + `pool` case 0
// long/byte 99/96 [13] at 256 B, still CSEs `(object_index & 0xffff) * 12` and reloads `pool->data`); signed/unsigned
// datum union (`long`/`dword` fields) long/byte 133/128 [213] (220/224 B); deferred `long type` kind-7 switch with
// `default` first 102 [172], explicit 4 cases 159 [172], and local `r` 102 [172]; entry `o,a,h,bodies,t,r` long 120
// [194], `h,bodies,o,a,t,r` long/byte 121/121 [154/153], `h,o,a,t,off,r` long 117 [194], and `oarht` long
// `((idx << 3) + idx) << 4` 89 [0]; a file-local component-type helper reading `component->object_index` before
// `rigid_body` (`long` 122 [194] at 276 B, `+0xd`, matches `headers=EDX` first, `mov esi, ecx`, `object_index=ECX` and
// case 0 verbatim while `type` steals `EDI`; with a file-local rigid-body getter after/before 122 [194] / 98 [13];
// with `if (type == 1)` byte/long 95/96 [0] at 256 B; with `bodies` first long/byte 118/120 [154/153]; with no entry
// `rigid_body` 98 [122]; with deferred `rigid_body` byte `kind != 7` / `kind == 7` / long `if (type == 1)` / long
// `switch` 92 [0] / 93 [0] / 93 [0] / 106 [172] at 256 B, `+0xe`, all 7 retail registers exact, under keep bar and
// match-only). Body unchanged at 96.
// M3 lane 3 r370 (fast screen with the caller 0x1d5bf0, MATCH each run; control 96). The one-read form (object index,
// absolute index, rigid body, header array, byte type, case 0 through the header array) rebuilt 28 (256 B, caller
// matched). A forced-ranking search on it: no single decision comes close (best: the absolute index in EBX); the
// allocator ranks the rigid body (94) above the object index (73) and the header array (53), where retail's roles
// (object index ECX, header array EDX, rigid body ESI) need the rigid body ranked last. On that form: case 0's bit
// without the `(dword)` cast 28 (same code, still `shr eax, 2`); the type as `long` 89; case 0 through
// havok_object_get 28 (same code); case 0 as a `& 4` test 48; case 0 indexed by the object-index local 101. Body
// unchanged.
// M3 lane GA r122 (22 untried compiled fast trials across 2 batches with caller 0x1d5bf0 in brackets and
// 0x1d6560/0x1d6630/0x1d5ec0 all MATCH throughout; control 96 [0] at 268/256 B, +0x1; body unchanged): on the
// match-only `oarht` byte base (`28 [0]` at `256 B`, `97/97` insns): `(rigid_body->flags >> 3) & 1`, pointer
// addition `owner->model->rigid_bodies + rigid_body_index`, `s_physics_rigid_body const &`, and a case-0 header
// pointer local all tie `28 [0]`; `case 1` / `case 7` / both as ternaries `70 [0]` / `53 [0]` / `71 [0]` (`260 B`);
// direct bit-arithmetic `12 + ((flags >> 2) & 2)` / `6 + ((flags >> 3) & 1)` `70 [0]` (`260 B`); `case 7` `kind != 6`
// first `38 [0]` (`256 B`); `case 11` `level < 2` / `level > 4` `32 [0]` (`256 B`); ascending cases `0, 1, 7, 11`
// `67 [0]` (`256 B`); `if (type == 1)` in `if (kind == 7)` `94 [0]` (`256 B`, `101/97` insns); `dword` or enum `type`
// `89 [0]` (`256 B`, `al=26, mk=14`). Replacing entry `rigid_body` with `s_physics_model *model = owner->model;`,
// `s_physics_rigid_body *bodies = owner->model->rigid_bodies;`, or inline `owner->model->rigid_bodies[rigid_body_index]`
// in cases 1/7 grows the body and loses caller `0x1d5bf0`: `oarht` `model` `113 [14]` (`268 B`); zero-one-use `o,h,t`
// `model` / `bodies` / inline `100 [172]` / `96 [172]` / `97 [122]` (`260-272 B`); `h,bodies,o,t` `94 [172]` (`268 B`);
// 2-read HEAD `model` / `bodies` `117 [215]` / `113 [215]` (`284/276 B`). Clean 2-read HEAD with `if (type == 1)` and a
// byte bit2 view `100 [0]` (`260 B`). Body unchanged at 96.
// M3 lane 16 r253 (fast screen with 0x1d5bf0; control 96 at 268/256 B, caller MATCH; caller in brackets; body
// unchanged). The allocator's colouring order on main colours the result second and the rigid body third; with the
// type read once at the entry the rigid body rises to second (priority 94 against 59) and colours ahead of the
// result. One-read forms aimed at that weight: object index, then a byte type, then the rigid body 106 (264 B) [9];
// the same with a long type 124 (276 B) [194], a dword type 124 [194]; the rigid body read through the owner at both
// uses (no pointer local) 97 (260 B) [122]; the rigid body declared after the result 106 [9]. Body unchanged.
// M3 lane 6 r306 (fast screen with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH; control
// 96 [0]). Round 118's one-read form rebuilt 28 [0] (256 B). Allocator ledger on it: the entry block references 11
// candidates, so its weight decides the order: the rigid body's entry references cost 8 (priority 94), the object
// index's 4 (73) and the header array's 4 (53); retail's ECX/EDX/ESI roles need the latter two coloured first. A
// forced-ranking search (8 single decisions): best is the rigid body moved ECX -> ESI (instruction distance 78 -> 67),
// so more than one decision is still needed. Forms on the 28 form: every case returning directly (no result local) 28
// (same code); the kind-7 route's switch with an explicit `default: return 1;` 28 (same code); the object index,
// absolute index and header array in their own block with only the type leaving it (case 0 through the pool) 96 [13];
// round 60's 24 form (case 0 through the object view's bit) rebuilt 24 [0]. Body unchanged.
// M3 lane 7 r291 (fast screen with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH; control
// 96 [0]). Round 60's 24 form rebuilt 24 [0] (256 B). Allocator ledger on it: in the entry block (11 candidates) the
// rigid body's references cost 8 (priority 94), the object index's 4 (73) and the header array's 4 (53); one more
// entry reference would lift the object index over the rigid body, but the header array needs two, so the rigid
// body still takes EDX ahead of it. A forced-ranking search (10 single decisions): none below the base distance
// (best: the rigid body ECX -> ESI, distance 66 -> 66). Forms on the 24 form: the type through a header pointer
// local 121 (272 B) [194]; the type and case 0's object through one file-local header getter (two uses) 94 [13];
// the kind-7 route as `return type == 1 ? 0xc : 1;` 94; case 0's object in a named pointer 24 (same code); the
// switch under `if (kind != 7)` with the kind-7 return after it 89. Body unchanged.
// M3 lane 16 r256 (fast screen with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH; control
// 96 [0]). Round 60's 24 form rebuilt 24 [0]. A two-pass forced-ranking search on it (74 single decisions): best the
// rigid body put in ESI (distance 31 -> 27), the rigid body ranked below the object index (or the object index above
// it) 28; no match. Reading: retail's object index shares ECX with the incoming rigid-body index, which needs the
// index dead before the object index is loaded (the rigid body formed first). Rigid body first, then object index,
// absolute index, header array and byte type: case 0 through havok_object_get 96 [13] (owner ECX, index EAX, component
// on the stack); with the kind-7 route as `return type == 1 ? 0xc : 1;` 95 [13]; as `if (type == 1) return 0xc;` 95
// [13]; with no object-index local 101 [13]; the ternary with case 0 through havok_object_get 95 [13]. Body unchanged.
// M3 lane 8 r301 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH; control
// 96 [0]). On main's two-read body: `long result;` declared first 96 [0] (same code); no object-index local (the field
// at both type lookups) 97 [146] (264 B); the rigid body formed after the kind-7 route 100 [0] (264 B); the rigid body
// declared ahead of the object index 100 [13]; the type read once into a byte used by both switches with the object
// index used by both lookups (no one-use local) 117 [213] (236 B). Body unchanged.
// M3 lane 2 r217 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B). Base: the type through a file-local always-inline accessor of the component (object
// index read first, long type) ahead of the rigid body, case 0 through the component: 124 [194] (276 B; the entry is
// retail's through `mov ecx, [eax + 8]`, then the rigid body takes EAX and the type EDI, so the kind drops to the
// stack). Allocator ledger on it: the rigid body ranks 94 (88 from four entry-block references: the times-nine `lea`,
// the shift and the add are all written to it), the object index 73, the header array 53, the index parameter 44
// (coloured ESI, retail's `mov esi, ecx` copy), the type 28. Retail's registers need the rigid body at 28 or below,
// which is one entry-block reference: the type then colours first on the tie and takes EAX, and the rigid body falls
// to the parameter's ESI. Forms on that base: a named byte offset ahead of the accessor with the rigid body formed
// after it 118 [155] (272 B); the offset after the accessor 117 [194] (268 B); the body array loaded ahead of the
// accessor and `+= index` after it 124 [194] (276 B); the body array named ahead of the accessor and indexed after it
// 118 [154] (268 B); a byte type 106 [9] (264 B); the rigid body ahead of the accessor 98 [13] (256 B). Body unchanged.
// M3 lane AO r14 (fast, caller 0x1d5bf0 in brackets, 0 = still matched; control 96 [0]): the type read once into a byte
// local from the component's index (no object-index local) ahead of the rigid body, kind 7 as an if/else returning 101
// at 256 B [0] (the if/else turns branchless: `neg; sbb; and; add`); that with cases 1 and 7 reaching the rigid body
// through the owner again 121 (232 B) [210]; kind 7 as a single-exit if/else around the switch 101 [0]; a dword type 110
// (240 B) [0]; kind 7 as main's one-case switch with returns 117 (236 B) [213]; that with the rigid body ahead of the
// type 136 (216 B) [213]; kind 7 as a single-exit switch with a default arm 117 [213]; the one-case switch with a long
// type 105 (256 B) [9]. Body unchanged.
// M3 lane 8 r303 (fast screen with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH; control
// 96 [0]). Forms aimed at a one-read type with no one-use local: `long result = 2;` (a default; every case assigns) 96
// [0] (same code); the type read once into a `long` from the component's index ahead of the rigid body, with that
// default result and case 0 through havok_object_get, 105 [9] (256 B: the header element address is shared with case 0
// and the rigid-body index arrives in EDX); the same with the object-index local feeding the type read 124 [194] (276
// B); the rigid body formed ahead of the long type 141 [213] (212 B); the default result declared first 105 [9] (same
// code). Body unchanged.
// M3 lane 2 r219 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B). Forms with every local used twice and the header array first (header array, object
// index, byte type, rigid body; case 0 through `headers[object_index & 0xffff].object`): with the kind-7 route as the
// one-case switch 111 (240 B) [209]; case 0 indexed by `(word)object_index` 112 (268 B) [168]; the kind-7 route as
// `if (type == 1) return 0xc; return 1;` 133 (220 B) [209]; the rigid body formed after the kind-7 route 93 (256 B)
// [72]; a long type 71 (256 B) [168]; the object index declared ahead of the header array 117 (236 B) [213]. Every one
// loses the matched caller. Body unchanged.
// M3 lane 2 r221 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B). One type read from `component->object_index` with `long result = 2;` as a default:
// byte type, result, rigid body, kind 7 as a single-exit if/else on `type == 1` 101 (256 B) [0] (the arm turns
// branchless again, and the incoming index is copied to ESI but the body's base load moves); the same with a long type
// 110 (240 B) [0]; result, rigid body, byte type with kind 7 as the one-case switch 136 (216 B) [213]; an object-index
// local used by the type read and case 0, byte type, one-case switch 117 (236 B) [213]; that with a long type and the
// if/else 110 (240 B) [0]. Body unchanged.
// M3 lane 16 r263 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B). Round 60's 24 form (object index, absolute index, rigid body, header array, byte type;
// case 0 through the word bitfield view's flag2) rebuilt 24 [0]. A forced-ranking search on it: the rigid body in ESI alone
// 19, its priority below the object index 22; no single decision matches. The priority sums: rigid body 94 (entry-block
// cost 8 of it 88), object index 73 and header array 53 (entry-block cost 4 each); retail's entry (header array EDX,
// object index ECX, rigid body ESI) needs both above the rigid body. On the 24 form: the rigid body as a reference 24
// (same code); the body array as the first local 94 [2]; the header array ahead of the rigid body 88 [0]. The o,h,r,a,t
// order with case 0 through the object getter 25 [13]; one type read from the component, header array and rigid body
// locals only 95 [13] (unused initialised locals 0 to 8 at the top, diagnostic: 95 [13] each). Body unchanged.
// M3 lane 5 r319 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B). Case 7's flag read through the owner again (`owner->model->rigid_bodies[index]`) while
// case 1 keeps the rigid-body local: on the one-read byte type from the component's index (no object-index local, case
// 0 through havok_object_get) 132 (220 B) [213]; that with a long type 135 (216 B) [213]; case 1 so instead of case 7
// 132 (220 B) [213]; on round 60's 24 form (re-measured 28 [0] with case 0 through the header array) 95 [9]; that form
// with no rigid-body local and both flag cases through the owner 97 (260 B) [122]. Body unchanged.
// M3 lane 3 r380 (H2M_FAST with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B). Forms on the current body: the case-1 and case-7 flag tests as conditional
// expressions 98 (272 B) [0]; the case-1 test alone so 97 [0]; the case-7 test alone so 96 [0] (same code); case 11 as
// one nested conditional 96 [0] (same code); the main switch's cases in value order (0, 1, 11) 104 [0]; the object
// index held as an unsigned 16-bit local and the type reads indexed by it without the mask 100 (260 B) [208]. Body
// unchanged.
// With one type read and the object bitfield, long/byte type scores for a shared body byte offset
// used in cases 1 and 7 were 94/99, with the array base 115/120, with the model 120/120, offset after
// the type 126/98. Selecting case 1's body early with the same offset gave 94/96 at 256 bytes, ECX
// still scaling the index. Offset then typed selection 93/95, typed selection then offset or case 7
// indexed directly 115/120 each. NOT kept: at best two fewer with 0x1d5bf0 matched, 93 costs it 9.
// M3 lane 8 r309 (fast, caller 0x1d5bf0 in brackets; control 96 [0]). Forms with no one-use local: the type read once
// at the top through `component->object_index`, then the rigid body, case 0 as main's: the kind-7 route setting
// `result` with the main switch in its else 101 (256 B) [0], with a long type 110 (240 B) [0]; the switch first under
// `kind != 7` and the kind-7 result in the else 94 (256 B) [0] (left: the type and case 0 share one element address,
// the byte type loads `mov cl` + `movzx`, the kind test is inverted), with a long type 102 [0]; the rigid body first,
// byte/long type, 140 (212 B) / 144 (208 B) [213]; type first with the kind-7 route returning directly, byte/long, 137
// (216 B) / 141 (212 B) [213]; the type read indexed by `(word)component->object_index` on the 94 form 104 (264 B)
// [183] and on the 101 form 85 (260 B) [183]. Body unchanged.
// M3 lane 16 r266 (reduced-image screen with the caller 0x1d5bf0 in brackets and 0x1d6560, 0x1d6630, 0x1d5ec0, all MATCH each run;
// control 96 [0] at 268/256 B). One-read forms through the existing object-header pointer getter of the actor slot
// handlers' header (that header included, its result's type read as a byte, case 0 through havok_object_get, kind 7 as main's
// one-case switch with returns): the component's field passed to both getters 117 (236 B) [213]; an object-index
// local passed to both 117 [213]; the rigid body first, then that local and the type 132 (220 B) [213]; object index,
// rigid body, type 133 (220 B) [213]; the field form with `long result = 2;` 117 [213]. The getter's parameter does
// not keep the two masks apart: the element address is shared with case 0 and the convention moves (kind in ESI,
// `ret 4`). Also the switch under `kind != 7` with the kind-7 result as a one-case switch in the else 119 (232 B)
// [213]; main's kind-7 switch first on a one-read byte type 117 [213]. Body unchanged.
// M3 lane 3 r382 (fast with the caller 0x1d5bf0 in brackets): round 118's one-read form rebuilt 28 [0]. Allocator
// reading on it: the rigid body ranks 94 (its entry-block references weigh 8 x 11 candidates) and takes ECX ahead of
// the object index (73) and the headers (53); retail's EDX/ECX/ESI need it below both, and a forced-ranking search's
// best single decision (rigid body to ESI) still leaves 67 rows apart. On the 28 form: the rigid body as a byte offset
// from the body array 28 [0]; the rigid body pointer `* const` 28 [0]; the body array assigned, then `+=
// rigid_body_index` 28 [0] (the three the same code); the index parameter `dword` 101 [189]; the kind-7 route as
// `return type == 1 ? 0xc : 1;` 94 [0]. Body unchanged.
// AC r698, long / byte type, case 0 through the object bit. Typed body output, body output paired with
// the returned type or type output after the body lookup 89/24 each, all 256 bytes, caller matched.
// Returning the body with the type as output 122/111, handle and type together 116/93 (caller 194/9).
// Header array with absolute slot output 97/88. Returning model storage and byte displacement together,
// selecting before headers, after headers or after type 115/120 each. Displacement into a model lookup
// in the same three places 115/120, 115/121, 117/121 (all displacement forms cost 0x1d5bf0 194).
// Using the graph model and body of 0x1d6630 directly or with a body output 89/24, selecting at both
// flag reads or in the predicate 100/113 (caller 14).
// Graph lookup on the general route 127/116 (caller 153/194), direct type first 109/100 (caller
// 154/168). The 24s still scale ECX in place. NOT kept: order, one-use locals and one-caller helpers.
// M3 lane GD r61 (13 compiled untried fast trials with caller 0x1d5bf0 in brackets and 0x1d6560/0x1d6630/0x1d5ec0 all
// MATCH throughout, 0 caveats; control 96 [0] at 268/256 B, +0x1, al=36, mk=23; body unchanged): on the match-only
// `oarht` byte/long base (word-bit2 case 0): `off9 = rigid_body_index * 9` after `headers` `77 [13]` (`260 B`) / `97 [13]`
// (`256 B`); `bodies` + `off9` + `off = off9 << 4` `120 [194]` / `115 [194]`; single-exit `result = 2` with `default:
// break` (no `__assume(0)`) `84 [13]` (`256 B`, emits `mov eax, 2`, confirming retail's `__assume(0)`); `byte` bit-3 view
// on `rigid_body->flags` `24 [0]` (`256 B`, `al=21, mk=7`, identical to `flags & 8`). On deferred `rigid_body` with entry
// byte offset after `type` and `headers[component->object_index & 0xffff]` word-bit2 case 0: `body_offset` `byte` `kind
// != 7` `96 [0]` (`260 B, +0xa`), `long` `kind == 7` / `kind != 7` `switch` `116 [194]` / `107 [194]`, `off9 =
// rigid_body_index * 9` + deferred `bodies + (off9 << 4)` `byte` `kind != 7` `90 [0]` (`260 B, +0xa, al=29, mk=23, 97/97`
// insns, `headers=EDX` first, `mov esi, ecx`, `object_index=ECX`, under keep bar and match-only); deferred `rigid_body`
// `long` + `result = 2` + `if (type == 1)` `108 [0]` (`240 B, +0xe`). On HEAD: single-exit `result = 2` without
// `__assume(0)` `165 [194]` (`308 B`); typed object-flags pointer member inside `s_physics_object_header` `96 [0]` (`268
// B, al=35, mk=22`). Body unchanged at 96.
// AC r700, long / byte type with case 0 through flag2, 0x1d5bf0 matched except in brackets. Body and
// type together by constructor, member or pointer output 89/24 each, returned 89/143, direct initializer
// 97/88, member initializers 141 [213]/136 [213]. Type kept with handle or component 108/101 each. Header base
// kept with handle or component, type after body 102/68 or 98 [171]/99 [13], type first 105/88 or
// 102 [160]/101 [2]. The 68 starts with the table but shares one mask. Whole header local or returned,
// case 0 via component 159/159 or via header 101 [213]/109 [213]. Header passed to type read 159/159.
// The 24s keep the body in ECX, headers in ESI and handle in EDX, widening AL
// after the kind test. NOT kept: grouped locals, one-use reads and one-caller helpers.
// @retail 0x1d69d0
long function_1d69d0(s_havok_component *component, long kind, s_physics_model_owner *owner, long level, long rigid_body_index)
{
	long object_index = component->object_index;
	s_physics_rigid_body *rigid_body = &owner->model->rigid_bodies[rigid_body_index];
	long result;

	if (kind == 7)
	{
		switch (((s_physics_object_header *)g_4e0300->data)[object_index & 0xffff].type)
		{
		case 1:
			return 0xc;
		}
		return 1;
	}
	switch (((s_physics_object_header *)g_4e0300->data)[object_index & 0xffff].type)
	{
	case 11:
		if (level <= 1)
		{
			result = 4;
		}
		else
		{
			result = level >= 5 ? 5 : 3;
		}
		break;
	case 1:
		if (rigid_body->flags & 8)
			result = 14;
		else
			result = 12;
		break;
	case 0:
		/* retail looks the object up again from the component here */
		result = (bool)(((dword)((byte *)havok_object_get(component->object_index))[0x10a] >> 2) & 1) ? 11 : 9;
		break;
	case 7:
		if (kind == 6)
		{
			result = 8;
		}
		else
		{
			if (rigid_body->flags & 8)
				result = 7;
			else
				result = 6;
		}
		break;
	default:
		__assume(0);
	}
	return result;
}

struct s_physics_graph_body
{
    byte unknown00[0x18];
    byte flags;
    byte unknown19[3];
    short replacement;
    byte unknown1e[0x90 - 0x1e];
};

struct s_physics_graph_entry
{
    byte unknown00[4];
    short groups[2];
    long section_count;
    s_physics_entry_section *sections;
    byte unknown10[8];
};

struct s_physics_graph_model
{
    byte unknown00[0x30];
    long entry_count;
    s_physics_graph_entry *entries;
    long body_count;
    s_physics_graph_body *bodies;
};

struct s_physics_body_group
{
    char bodies[64];
    long count;
};

struct s_physics_body_groups
{
    long unknown00;
    s_physics_body_group groups[257];
};

bool function_db4c0(long object_index, long key_a, long key_b);

/* 0x1d6630 is a method of the component: retail passes it in ecx, the rest on the stack */
struct s_physics_component_walk : s_havok_component
{
    void function_1d6630(s_physics_model_owner *owner, char const *kinds,
        dword const *entry_mask, s_physics_body_groups *groups, void *context, long parent, long current,
        char *output, long *output_count, void *other_context, dword *visited, bool *active);
};

static __forceinline long component_object_index(s_havok_component *component)
{
    return component->object_index;
}

static __forceinline bool entry_section_open(s_havok_component *component, s_physics_graph_entry *entry)
{
    for (long j = 0; j < entry->section_count; ++j)
    {
        s_physics_entry_section *section = &entry->sections[j];
        bool section_open = !function_db540(component_object_index(component), section->key_a, section->key_b) &&
            !function_db4c0(component_object_index(component), section->key_a, section->key_b);
        if (section_open)
            return true;
    }
    return false;
}

// @retail 0x1d6630
void s_physics_component_walk::function_1d6630(s_physics_model_owner *owner, char const *kinds,
    dword const *entry_mask, s_physics_body_groups *groups, void *context, long parent, long current,
    char *output, long *output_count, void *other_context, dword *visited, bool *active)
{
    s_havok_component *component = this;
    bool replace = !(bool)((component->unknown04 >> 13) & 1);
    if ((current == NONE ? groups->groups[256].count : groups->groups[current].count) > 0)
    {
        for (long i = 0; i < (current == NONE ? groups->groups[256].count : groups->groups[current].count); ++i)
        {
            long body_index = (current == NONE ? groups->groups[256].bodies[i] : groups->groups[current].bodies[i]);
            s_physics_graph_model *model = (s_physics_graph_model *)owner->model;
            s_physics_graph_body *body = &model->bodies[body_index];
            long output_index = body_index;
            bool available = false;
            bool replaced = false;
            if (body->flags & 0x20)
            {
                short replacement = body->replacement;
                long bounded = replacement < 0 ? 0 : replacement > model->body_count - 1 ? model->body_count - 1 : replacement;
                if (bounded == replacement)
                {
                    available = true;
                    if (replace)
                    {
                        replaced = true;
                        output_index = replacement;
                    }
                }
            }
            output[(*output_count)++] = (char)output_index;
            if (replaced)
                component->unknown04 |= 0x100000;
            if (available)
                component->unknown04 |= 0x80000;
        }
        if (current != NONE)
            visited[current >> 5] |= 1 << (current & 31);
        for (long entry_index = 0; entry_index < owner->model->entry_count; ++entry_index)
        {
            s_physics_graph_entry *entry = &((s_physics_graph_model *)owner->model)->entries[entry_index];
            if (!(entry_mask[entry_index >> 5] & (1 << (entry_index & 31))))
                continue;
            short next_group = entry->groups[0];
            if (next_group != current && entry->groups[1] != current)
                continue;
            long next = next_group == current ? entry->groups[1] : next_group;
            long first_body;
            if (next != NONE && groups->groups[next].count > 0)
                first_body = groups->groups[next].bodies[0];
            else
                first_body = NONE;
            if (first_body != NONE && (kinds[first_body] == 6 || (visited[next >> 5] & (1 << (next & 31)))))
                continue;
            bool open = true;
            if (next == NONE)
                open = entry_section_open(component, entry);
            else if (groups->groups[next].count > 0)
            {
                if (entry->section_count == 0)
                {
                    long this_body = (current == NONE ? groups->groups[256].bodies[0] : groups->groups[current].bodies[0]);
                    char next_body = groups->groups[next].bodies[0];
                    __assume(this_body != NONE);
                    open = kinds[this_body] != 7 && kinds[next_body] != 7;
                }
                else
                    open = entry_section_open(component, entry);
            }
            if (open)
            {
                if (next == NONE)
                    *active = true;
                else if (first_body != NONE)
                    static_cast<s_physics_component_walk *>(component)->function_1d6630(owner, kinds, entry_mask, groups, context, current, next,
                        output, output_count, other_context, visited, active);
            }
        }
    }
}


#include "havok_reference.h"
#include <new>

struct s_physics_mass
{
    real volume;
    real mass;
    byte unknown08[8];
    hkVector4 center;
    hkRotation inertia;
};

struct s_physics_mass_entry
{
    s_physics_mass mass;
    hkTransform transform;
};

struct s_physics_mass_array
{
    s_physics_mass_entry *data;
    long size;
    long capacity;
};

class c_physics_allocation_view
{
public:
    virtual void slot0() {}
    virtual void slot1() {}
    virtual void slot2() {}
    virtual void slot3() {}
    virtual void *allocate(long bytes, long category) { return NULL; }
    virtual void release(void *data, long bytes, long category) {}
};

class c_physics_shape_view : public c_havok_reference_counted
{
public:
    virtual void slot1() {}
    virtual void slot2() {}
    virtual void slot3() {}
    virtual void slot4() {}
    virtual long type() { return 0; }
};

struct c_child_transform : c_havok_reference_counted
{
    dword user;
    long field_c;
    hkTransform transform;
    c_child_transform(c_havok_reference_counted *child);
};

class c_physics_shape_list
{
public:
    c_physics_shape_list(c_havok_reference_counted **shapes, long count);
};

long __cdecl function_2dba80(s_physics_mass_array const *array, s_physics_mass *result);
void function_141590(transform4x3f const *in, transform4x3f *out);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *out);
extern transform4x3f *g_4687d0;

PRIVATE __forceinline void physics_mass_frame(transform4x3f const *matrix, hkTransform *out)
{
    real *columns = (real *)out;
    columns[0] = matrix->forward.i; columns[1] = matrix->forward.j; columns[2] = matrix->forward.k; columns[3] = 0;
    columns[4] = matrix->left.i; columns[5] = matrix->left.j; columns[6] = matrix->left.k; columns[7] = 0;
    columns[8] = matrix->up.i; columns[9] = matrix->up.j; columns[10] = matrix->up.k; columns[11] = 0;
    hkVector4 translation;
    translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
    out->m_translation = translation;
}

PRIVATE inline void physics_mass_identity(hkTransform *out)
{
    __m128 zero = _mm_setzero_ps();
    hkVector4 *column0 = &out->m_rotation.m_col0;
    hkVector4 *column1 = &out->m_rotation.m_col1;
    hkVector4 *column2 = &out->m_rotation.m_col2;
    column0->m_quad = zero;
    column1->m_quad = zero;
    column2->m_quad = zero;
    ((real *)column0)[0] = 1.0f;
    ((real *)column1)[1] = 1.0f;
    ((real *)column2)[2] = 1.0f;
    out->m_translation.m_quad = zero;
}

PRIVATE __forceinline void physics_mass_copy(byte const *body, s_physics_mass_array *array, long i)
{
    array->data[i].mass.volume = 0;
    array->data[i].mass.mass = *(real const *)(body + 0x3c);
    array->data[i].mass.center = *(hkVector4 const *)(body + 0x40);
    array->data[i].mass.inertia = *(hkRotation const *)(body + 0x50);
}

// @retail 0x1d5ec0
c_havok_reference_counted *__stdcall function_1d5ec0(s_havok_component *component,
    s_physics_model_owner *owner, char const *kinds, char *output, long *output_count,
    s_physics_body_groups *groups, long current, dword *visited, real *mass,
    hkVector4 *center, hkRotation *inertia, bool *active, long *maximum,
    bool *mixed, bool *special)
{
    dword entry_mask[128];
    *output_count = 0;
    *active = false;
    *mixed = false;
    function_1d6560(component, owner, entry_mask);
    static_cast<s_physics_component_walk *>(component)->function_1d6630(owner, kinds, entry_mask, groups, (void *)current, NONE,
        current, output, output_count, (void *)64, visited, active);
    long count = *output_count;
    if (count > 0)
    {
        long first_index = output[0];
        bool preserve_wrapper = kinds[first_index] == 7 || kinds[first_index] == 6;
        c_havok_reference_counted *result;
        long flagged;
        if (count == 1)
        {
            byte *first = (byte *)owner->model->rigid_bodies + first_index * 0x90;
            *mass = *(real *)(first + 0x3c);
            *center = *(hkVector4 *)(first + 0x40);
            *inertia = *(hkRotation *)(first + 0x50);
            *maximum = *(short *)(first + 0x1e);
            flagged = ((dword)first[0x18] >> 2) & 1;
            result = *(c_havok_reference_counted **)(first + 0x38);
            result->reference_count++;
            if (first[0x8e] & 1)
                *special = true;
        }
        else
        {
            byte *first = (byte *)owner->model->rigid_bodies + first_index * 0x90;
            byte *model = *(byte **)((byte *)owner + 0x44);
            byte *render = g_4e3b44[*(long *)(model + 4) & 0xffff].bytes;
            transform4x3f const *root = *(short *)first != NONE ?
                (transform4x3f *)(*(byte **)(render + 0x4c) + *(short *)first * 0x60 + 0x28) : g_4687d0;
            c_havok_reference_counted *shapes[64];
            shapes[0] = *(c_havok_reference_counted **)(first + 0x38);
            if (!preserve_wrapper && ((c_physics_shape_view *)shapes[0])->type() == 0x13)
                shapes[0] = *(c_havok_reference_counted **)((byte *)shapes[0] + 0xc);
            shapes[0]->reference_count++;
            if (first[0x8e] & 1)
                *special = true;
            c_physics_allocation_view *allocator = (c_physics_allocation_view *)g_480118;
            s_physics_mass_array array;
            long entries = *output_count;
            array.data = (s_physics_mass_entry *)allocator->allocate(entries * 0x90, 0x12);
            array.size = entries;
            array.capacity = entries;
            s_physics_mass aggregate;
            aggregate.volume = 0;
            aggregate.mass = 0;
            aggregate.center.m_quad = _mm_setzero_ps();
            aggregate.inertia.m_col0.m_quad = _mm_setzero_ps();
            aggregate.inertia.m_col1.m_quad = _mm_setzero_ps();
            aggregate.inertia.m_col2.m_quad = _mm_setzero_ps();
            physics_mass_identity(&array.data[0].transform);
            physics_mass_copy(first, &array, 0);
            *maximum = *(short *)(first + 0x1e);
            flagged = ((dword)first[0x18] >> 2) & 1;
            for (long i = 1; i < *output_count; i++)
            {
                byte *body = (byte *)owner->model->rigid_bodies + output[i] * 0x90;
                c_physics_shape_view *child = *(c_physics_shape_view **)(body + 0x38);
                bool transformed = *(short *)first != *(short *)body;
                hkTransform transform;
                if (transformed)
                {
                    transform4x3f inverse, relative;
                    function_141590((transform4x3f *)(*(byte **)(render + 0x4c) + *(short *)body * 0x60 + 0x28), &inverse);
                    function_142a60(root, &inverse, &relative);
                    physics_mass_frame(&relative, &transform);
                    if (child->type() == 0x15)
                    {
                        transform.transform_compose_in_place(*(hkTransform *)((byte *)child + 0x10));
                        child = *(c_physics_shape_view **)((byte *)child + 0xc);
                    }
                }
                else
                    physics_mass_identity(&transform);
                if (!preserve_wrapper && child->type() == 0x13)
                    child = *(c_physics_shape_view **)((byte *)child + 0xc);
                if (transformed)
                {
                    void *storage = ((c_physics_allocation_view *)g_480118)->allocate(0x50, 0x22);
                    c_child_transform *wrapper = storage ? new (storage) c_child_transform(child) : NULL;
                    wrapper->transform = transform;
                    child = (c_physics_shape_view *)wrapper;
                }
                else
                    child->reference_count++;
                if (body[0x8e] & 1)
                    *special = true;
                shapes[i] = child;
                array.data[i].transform = transform;
                physics_mass_copy(body, &array, i);
                long value = *(short *)(body + 0x1e);
                *maximum = *maximum > value ? *maximum : value;
                flagged += ((dword)body[0x18] >> 2) & 1;
            }
            function_2dba80(&array, &aggregate);
            *mass = aggregate.mass;
            *center = aggregate.center;
            c_physics_allocation_view *list_allocator = (c_physics_allocation_view *)g_480118;
            *inertia = aggregate.inertia;
            void *storage = list_allocator->allocate(0x38, 0x22);
            *(word *)((byte *)storage + 4) = 0x38;
            result = (c_havok_reference_counted *)new (storage) c_physics_shape_list(shapes, *output_count);
            for (long i = 0; i < *output_count; i++)
                havok_reference_remove(shapes[i]);
            if (!(array.capacity & 0x80000000))
                ((c_physics_allocation_view *)g_480118)->release(array.data, (array.capacity & 0x7fffffff) * 0x90, 0x12);
        }
        *mixed = flagged != *output_count;
        return result;
    }
    return NULL;
}
