// @flags /O2 /Gr
/* UNKNOWN_08C5B0.CPP: the settings bungie.net keeps for a signed-in
   user; each handler applies one to the user's controller (lane D) */

#include "unknown_11c920.h"
#include "globals.h"
#include "pending_messages.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>

/* what a handler is given */
struct s_bungienet_user_request
{
	byte unknown00[0xe];
	short kind;
	long controller_index;
};

typedef bool (__stdcall *bungienet_user_handler)(s_bungienet_user_request *request);

struct s_bungienet_user_handler
{
	long unknown00;
	bungienet_user_handler handler;
};

/* the controllers' state (g_54e8e0, 0xc70 bytes each); this file reads only
   the voice setting at +0x204 */
struct s_controller_voice_view
{
	byte unknown000[0x204];
	long voice_setting;
	byte unknown208[0xc70 - 0x208];
};


/* The request header and its payload have separate lifetimes. */
extern s_pending_message_header g_479750;
struct s_user_settings_payload
{
 dword header[4];
 long voice_setting;
 byte field_14[0x300];
};
s_user_settings_payload g_4d8800;

void function_18fe9e(long index);

static inline s_controller_voice_view *controller_voice_view_get(long controller_index)
{
	return &((s_controller_voice_view *)g_54e8e0)[controller_index];
}

// @retail 0x8c5b0
bool __stdcall bungienet_user_voice_reset(s_bungienet_user_request *request)
{
	long controller_index = request->controller_index;
	s_controller_voice_view *controller = controller_voice_view_get(controller_index);
	long old_setting = controller->voice_setting;
	bool changed = false;
	if (old_setting != 1)
		changed = true;
	controller->voice_setting = 1;
	if (changed)
		function_18fe9e(controller_index);
	return true;
}

static inline bool bungienet_block_available(void)
{
	if (g_479750.kind != 0 && (g_479750.flags & 2))
		return true;
	return false;
}

static inline long bungienet_user_voice_setting(short kind)
{
	long setting;
	if (kind == 1)
	{
		if (bungienet_block_available())
			setting = g_4d8800.voice_setting;
		else
			setting = 1;
	}
	else
		setting = 1;
	return setting;
}

// score 4 (was 4): only the request pointer and the kind differ: retail ECX and AX, ours EAX
// and CX. Before round 55 retail kept the request pointer in ECX, the
// kind in AX, the setting in ECX and `changed` in DL; ours used EAX, CX, EDX and CL.
// The volatile read keeps retail's 16-bit load and register compare of the kind (a plain
// read compiles to `cmp word ptr [eax + 0xe], 1`, 32). Same output as the older
// local_0/local_1 copy form. Tried: plain read (32); kind read inside the condition (32);
// controller index read first (12); if/else and `setting = 1; if` forms (11, 15);
// `switch (kind)` (17, puts setting in ECX but movsx/dec the kind); word kind (11);
// bool temp for the condition (41); `changed = setting != old` (25); without the volatile:
// helper reading the kind from the request 32, kind by const reference 32, single-exit setting
// helper 30, nested kind test 32 (every matched function with retail's unfolded word load and
// register compare tests the value twice, e.g. `type == 3 || type == 4`).
// Round 55: the setting helper as a single exit with an else on each failing arm 4 (kept: setting ECX,
// changed DL); nested returns `if (kind == 1) { if (available) return x; return 1; } return 1;` 4; the
// same with a plain read 32 (95 bytes, folded compare), single exit with a plain read 32, the kind passed
// straight 32; an added `kind == 0` test first 32 (103 bytes, but retail's ECX/AX pair); the index read
// first 5; word/long kind parameter 4/4; inverted `kind != 1` chain 4; `old != setting` 5. Names, a
// byte-offset read, the dword's high half, a reference parameter: the compare still folds.
// Round 121: plain read through a `short const *` helper parameter 32 (95 bytes); forceinline helper 4 (same
// code); the controller pointer taken before the setting 15; the controller index read at each use 23 (99
// bytes); a one-expression ternary helper, plain read 32. One-file LTCG probe (exact here), plain read: a 16-bit
// bitfield kind, a byte-pointer read, the header type's view, by-reference/pointer parameters, `1 == kind`, the
// helper written in place: all fold the compare (`cmp word ptr [eax + 0xe], 1`).
// Round 466: Controller before selector 15; old state before selector 24; controller before kind 14;
// controller before kind then old state 24; complete controller/old state before kind 24;
// the latter three early-old-state graphs with direct change-result production 39/38/38.
// Original acquisition order restored; request/kind registers remain.
// Round 219: availability nested/negative-guard/true-result forms 4/4/4;
// native bit availability 31; named selection result 11; availability outside kind 9;
// nested availability with long change result 12, negative guards with short result 13.
// Original request/kind pair remains EAX/CX versus retail ECX/AX.
// Round 145: a plain read stays in a register when the kind has a second use that constant-propagates
// away: `setting = kind` in the not-available arm 4 (same code as the volatile read; not kept, the
// assignment only steers). Kind read, setting, then index 23 (kind AX, request EDX); index first with that
// arm 5; handler typed as the pending-message header with a last-result helper 32; `kind == 0` arm
// merged into the default 32 (103 bytes, retail's ECX/AX pair).
// Round 106: the kind read inside the selector, index first 5; selector first 23;
// selector without inline, availability force-inline, controller access force-inline,
// const request parameter, const scalar/pointer locals and external-inline selector 4 each.
// Original helper boundaries, parameter and local forms restored; request/kind registers remain.
// Round 58: plain reads: a bool from the kind 32 (95 bytes); kind plus an unused bool 32; `setting = 1` seeded 30
// (94 bytes); seeded `kind == setting` 30; the ternary with `: kind` in the not-available arm 4 (same code as the
// volatile read, the assignment only steers; not kept), with the index first 5, selector first 23 (kind AX, request EDX), if/else
// form 4. Field pointers: kind 32, index 32, both 32, index with the volatile read 4, kind or index with the `: kind` arm 4/4.
// `request->kind` written at each use (no local): index first 32, selector first 30, in both arms 32, `else if` setting 45 (110 bytes); a
// second `kind == 1` in the else 4.
// Round 159 (fast): plain read with the kind seeding the setting 31 (103 bytes; retail's ECX/AX pair, but a movsx survives);
// `long setting = kind; if (setting == 1 && available)` 32 (95 bytes); seeded `setting = 1; if (kind == setting && available)` 30
// (94 bytes); `setting = kind` first in the kind arm 12; inner `else setting = kind` with `available && kind == 1` 4 (same code).
// The pair follows the kind's surviving references: it outranks the request only with a third use that reaches allocation.
// Round 85 (fast, plain reads, no volatile): the existing selector called under an outer `kind == 1` test, as a
// ternary 4 and as if/else 4 (unfolded load, request/kind still EAX/CX); the selector under `switch (kind)` with
// case 1/default 38 (104 bytes); `kind != 1` chain written in place 32 (95 bytes); availability read into a bool
// first, `setting = 1` seeded 43 (108 bytes). The matched sibling 0x8c5b0 loads the request into EAX (no kind).
// Round 114: direct kind as the selector argument 5; register kind/request 4/4; pointer/reference request aliases 4/4
// (NOT kept: aliases require a match); request-taking selector with the index before/after it 5/23;
// request-member selector with a kind local/direct kind 4/5. Original helper and body restored.
// Round 75 (lane 1, fast): an `__assume` on the kind keeps its word load in a register without the
// volatile read: plain read with `__assume(kind == 1)` in the kind arm 4 (same code; not kept, it is always true where
// it stands and only holds the value in a register), `__assume(kind >= 0)` after the read, the index or the setting,
// or in the helper 4 each, two and three assumes 4/4. The pair stays EAX/CX; retail ranks the kind above the request.
// A 600 s permuter run on the plain-read form: 48 tries, none below 4. With the assume or the volatile read: `__assume(request != NULL)`
// 4 (plain 32), the index first 5, const reference or pointer local for the kind 4/4, const reference for the index
// 4, getter helper 4/4, the request read once through its own address 4/4. `setting = kind` on both failing arms 4,
// a byte-width second test of the kind 33 (103 bytes).
// Round 172 (m3 lane 4, fast): a shared inline controller-voice setter (index, setting) used by 0x8c5b0 as well
// (0x8c5b0 stays matched): the plain kind read as the selector's argument 30 (95 bytes), the volatile read in
// the call 23; the setter taking the request 30/23 (plain/volatile); the kind and index read first, then the
// setter 4 (same code). Original body restored.
// Round 156 (m3 lane 6): the selector writing through an out parameter 4 (fast; with a plain read 32); `bool result =
// true` declared first 4 (fast). LTCG one-file harness (this file, unknown_190001.cpp and the ballast reproduce 4): 45
// combinations of volatile/plain/cast kind read, five selector shapes, read order and compare sides best 4 (plain reads
// 11 or more); `switch (kind)` with `case 0:` sharing the default and a plain read 5 (29 instructions, `movsx; dec` for
// the kind), with the volatile read 30. CL-only: 0x8c790's identical `kind == 1` stays unfolded only beside its
// 0x80e14 call (nonzero arguments keep the unfold; removing the call folds its compare as well).
// Round 157 (m3 lane 6, harness): the controller and the setting take EAX and ECX first, then whichever of the request
// and the kind comes next takes EAX; retail allocated the kind first. Raw byte-offset reads as in 0x8c790, plain 29 (the
// compare folds); a seeded selector with a plain read 24; `available && kind == 1` 15 (fast 16); the volatile read with the index
// read after the selector 23; a plain read with a caller-side `kind != 1` test around the selector 4 (fast 4; the unfolded load
// without the volatile read, same pair; a repeated test, not kept).
// Round 161 (m3 lane 5, fast, plain reads): the default path as a call of the reset handler 76 (135 bytes, no merge); a word
// kind through the selector 32 (95 bytes); the selector on the field with the index after 30 (a repeat, re-measured); a
// switch with `case 1` falling into `default` 19 (95 bytes, `movsx; dec`); that switch with the index read after it 28 (95
// bytes: retail's ECX request and EAX kind, but the switch keeps `movsx; dec` for the 16-bit compare).
// Round 171 (m3 lane 6, round 157's harness): 1-8 initialised unused locals at the top 4 each (diagnostic); the
// volatile read with a seeded default (`long setting = 1; if (kind == 1 && available) ...`) 12; the request's fields
// read through a const source pointer local 4; index first with the volatile read as the selector's argument 5; the
// kind held as a long 4; the kind arm's choice as a ternary 4.
// Round 86 (m3 lane 14, fast, plain reads, no volatile): a top-level const request parameter 32 (95 bytes); the kind
// held as a long 32; the selection as one ternary in place of the helper call 32; `old_setting != setting` 32; the
// controller index read after the selector 30 (95 bytes). The compare folds in every plain-read form.
// Round 174 (m3 lane 6, round 157's harness, counts as its positional differences): the selector taking the
// request by value 37 (37 instructions, the copy stays), a by-value local copy for both reads 37, the by-value
// selector with the index read after it 37; the selector taking the request by const reference, plain read 29 (28
// instructions, folded). Diagnostic: the matched sibling 0x8c790's identical `kind == 1` stays unfolded only
// through its inlined 0x80e13 time-stamp read (a compile-only copy folds without it, with its result unused, or
// with 64-bit arithmetic alone); here a plain read still folds with an asm block written into the handler.
// Round 195 (m3 lane 4, fast, all with the volatile read): `setting = kind` in the not-available arm 4 (same code); a
// `kind == 0` arm ahead of the `kind == 1` arm 32 (103 bytes: retail's ECX/AX pair, the extra test survives); the volatile
// read passed straight as the selector's argument, index first 5; the availability test as one returned expression 4;
// `short const kind` 4.
// Round 200 (m3 lane 4, fast, all with the volatile read): the controller looked up for the read and again for the store
// 12 (95 bytes); the changed flag declared above the kind read 33 (94 bytes); the controller as a reference 4; the voice
// setting read into a local ahead of the availability test 7; setting and old setting as `dword` 4.
// Round 184 (m3 lane 6, fast, all with the volatile read): the selection written in place as if/else with `kind == 1 &&
// available` 11, seeded `setting = 1` with the availability fields tested in place 15, one ternary 11; the availability
// helper taking the header's address 4, also passed through the selector 4 (same code). Diagnostic: the kind compared with
// the settings definition's first field (a 1 the compiler cannot see) loads the kind with movsx after the request (34).
// Round 128 (m3 lane 9, fast, all with the volatile read): the index through an inline accessor taking the request 4; the
// index declared ahead of the kind and assigned after it 4; the setting declared first and assigned after the reads 4;
// index, setting and kind all declared first and assigned in order 4; a `dword` index 4 (all the same code). Re-measured:
// the index read first 5 (the kind then takes AX but its load follows the index's). Diagnostic (flags, not kept): the file
// with `/arch:SSE` like the matched siblings 0x8c790 and 0x194260 (both load the same +0xe word unfolded with a plain read)
// and a plain read 32 (95 bytes: still folded), so the flag is not what unfolds it.
// M3 lane 14 r101 (fast with 0x8c5b0): with the existing kind read, no old-setting local (the stored setting compared in the
// test) 4 (same code), `changed` set by if/else with no initialiser 25 (91 B); plain reads: the selection written in place
// as `if (request->kind == 1 && available) ... else setting = 1` with the index read first 32, the controller looked up
// before the selector 31, the read passed straight to the selector ahead of the index 30 (95 B each, compare folded).
// M3 lane 14 r104 (fast with 0x8c5b0; plain where noted), all with a plain read (no volatile): an `else if (kind == 0)` arm
// after the kind-1 arm, also giving 1, 4 (the volatile read's code exactly: the second compare keeps the word load in a
// register, then goes when its two arms merge); `else if (kind == 0) ... else if (kind == 2) ...` with every arm but kind 1
// giving 1, MATCH (fast and plain), and `else if (kind == 0 || kind == 2)` the same, MATCH (fast): the extra compares give
// the kind the third use that puts it in AX and the request in ECX. Not kept: those arms are identical to the else (the
// 2026-10-30 ruling on identical branches). Lead: retail's source tests the kind against 0 and 2 as well, in arms that
// compile to the default; a natural form of that with non-identical arms should match. Also: a three-case switch
// (0, 1, 2, default) 33 (100 bytes, `movsx; sub; dec` chain); the selection as one ternary in place 32 (95 bytes).
// M3 lane 11 r112 (fast with 0x8c5b0/0x8c660; base 4): the request read through the pending-message header's own fields
// (the matched siblings 0x8c790/0x194260 read this word the same way), plain: the kind and index from `unknown0c`'s high word
// and `unknown10` 32 (95 B), the selection as the siblings' one condition 32 (95 B: both fold the compare); the selector
// taking `bool succeeded` (`kind == 1` at the call, the volatile read kept) 4 (same code). Diagnostics (identical arms, not
// keepable): plain read with one extra `else if (kind == 2)` arm giving 1, 4; plain read with an `else if (kind < 0 ||
// kind > 2)` arm giving 1, MATCH (fast). So any two late-merged compares of the kind give retail's ECX/AX pair, an equal
// pair or a range test alike; retail's source evidently had arms for other results that compile to the default.
// Round 135 (m3 lane 9, fast with 0x8c5b0): an inline member accessor for the controller index 4 (same code); the
// selection as an inline member of the request reading the kind, ahead of the index 23 (kind AX, request EDX), after
// the index 5 (request EAX, kind AX, the index load first); the request read through a reference binding 4 (same code).
// A plain read into a reference-bound kind (`short kind; short &result = kind; result = request->kind;`) gives 4, the
// volatile read's exact code: the reference also keeps the word load out of the compare (not kept: a steering form
// without a match, but it is the replacement if the volatile read has to go).
// M3 lane 11 r116 (fast with 0x8c5b0/0x8c660, both matched each time; base 4), all with plain reads (no volatile): an
// inline controller-voice setter (index, setting) called in each arm, `kind == 1 && available` with the block's
// setting and the else arm with 1, 69 (130 bytes, the two expansions do not merge); the same as an early return for the
// failing case 69 (same code); inline member accessors on the request for the result word and the controller index 32
// (95 bytes, folded compare); a single-exit `succeeded` helper reading the request, the nested selection written in
// place on that bool 36 (103 bytes: the request then takes ECX, but the bool is built in AL and tested); the result
// word and the index read through one `short const *` to the result field 32 (95 bytes, folded). Reading: this handler
// is the definition's received callback (0x81050 calls it for a finished receive; the +0xe word is that message's
// result, 1 for success), and the matched received callbacks 0x8c790/0x194260 test only `== 1`, so nothing here names
// a second result value for the other arms that round 104's matching chain needs.
// M3 lane 15 r100 (fast with 0x8c5b0/0x8c660), all with plain reads (no volatile): a `word` kind 32; the selector an
// ordinary non-inline function 32 (inlined at link time, folded); the selector taking `short const &` 32; the selector
// `__forceinline` 32; an inline accessor writing the kind through an out pointer 32 (that indirection folds once inlined,
// unlike a reference-bound local).
// Round 103 (m3 lane 2, fast with 0x8c5b0/0x8c660, both matched each time; base 4), all with the existing kind read: the
// controller looked up ahead of the selector 15; the controller and its old setting read ahead of the selector 24; the
// change test as `old_setting != setting` 5; a top-level const request parameter 4 (same code); the selector with early
// returns (`if (kind != 1) return 1;`, then the availability test) 4 (same code).
// M3 lane 6 r198 (fast with 0x8c5b0/0x8c660): the kind as a `short const &` bound to the request field (plain) 32
// (95 bytes, folded); the controller index read into a reference-bound local 4; both reads through a reference-bound
// copy of the request pointer 4 (diagnostic); the controller pointer declared at the top and assigned after the
// selector 4; the availability and selector helpers defined ahead of the controller accessor 4 (all the 4s same code).
// M3 lane 12 r147 (fast with 0x8c5b0/0x8c660, both MATCH each time; control 4): the body after the reads as a forceinline
// helper taking (index, kind) from `request->...` at the call 32 (95 B, plain read folded; as a plain inline helper it
// stays out of line, 24 B); diagnostic, the selector called twice (in the change test and the store) with a plain read 79
// (135 B, the two expansions do not merge); with the existing read, the selector seeded `setting = 1` with the nested
// `kind == 1` and availability tests 15; a `bool received = request->kind == 1;` passed to the selector 32; the kind
// compared with a named enum constant, plain read, 32 (95 B). The identical-arm chain that matched (r104) stays out by
// the 11-18 ruling: retail shows one compare of the kind, not one per value.
// M3 lane 11 r129 (fast with 0x8c5b0, MATCH each time; control 4), all with plain reads: the selection as a switch with
// one case and a default 13 (95 bytes, folded compare), seeded `setting = 1` with a one-case switch 17, the switch written
// in place on the request's field with the unavailable case falling into the default 19; the selection as an inline const
// member of the request, called ahead of the index read 30, after it 32 (95 bytes each, folded).
// M3 lane 14 r119 (fast with 0x8c5b0, MATCH each time; control 4), plain reads (no volatile): the controller index, the
// controller and its old setting read ahead of the selector, the field passed straight, 31 (95 B); the selector as early
// returns (`if (kind != 1) return 1; if (!available) return 1;`) 36 (104 B); the changed flag declared first 29 (91 B);
// the availability as one returned expression with a `short const` kind 32 (95 B). Diagnostic: K = 9 to 31 (odd) dead
// initialised longs at the top, with the existing read, 4 at every K (the request/kind pair is not a symbol-count tie).
// M3 lane 16 r148 (fast with 0x8c5b0/0x8c660, both MATCH each time): the availability as an inline helper returning the
// payload pointer (NULL when unavailable) with the setting seeded 1, plain read, 30 (94 B, folded compare); the store and
// change test as an inline setter returning `changed`, with the volatile read 4 (same code), with a plain read 32 (95 B).
// Re-measured: the index read first with the volatile read 5 (request EAX, kind AX: the request dies before the kind
// loads), with a plain read 32.
// M3 lane 7 r194 (fast with 0x8c5b0/0x8c660, both MATCH each time), plain reads: `register short kind` 32 (95 B); the
// availability part as its own inline helper (seeded, `if (available) setting = block;`) called as `kind == 1 ? helper() : 1`
// 30 (94 B); that helper with early returns under `if (kind == 1) ... else setting = 1;` 32 (95 B); seeded `setting = 1` with
// `switch (kind) { case 1: if (available) setting = block; break; }` 17 (95 B, `movsx; dec`); the same switch on the field
// itself with the index read after it 26 (95 B).
// M3 lane 6 r209 (fast with 0x8c5b0/0x8c660, both MATCH each run), plain reads: the kind copied and passed through a
// `short const &` to the copy 4 (same code as the volatile read); a second request pointer local for the kind read 32 (95 B);
// the kind as a `short const &` to the field passed through a second const reference 32 (95 B); the index as a `long const &`
// to the field with the kind copy through a const reference 23 (99 B); the selector's result stored through a `long &` bound
// to the setting 32 (95 B).
// M3 lane 3 r279 (fast with 0x8c5b0/0x8c660, both MATCH): plain reads: a top-level const request pointer 32 (95 B), the compare
// against `(short)1` 32 (95 B), the selector taking the availability as a bool argument 43 (108 B; with the existing read 43);
// the controller taken from the real slot array (`&g_54e8e0[index]`, then the view cast) 4 (same code).
// M3 lane 6 r213 (fast with 0x8c5b0/0x8c660, both MATCH each run; control 4): the kind read by a two-byte memcpy into a
// plain short (no volatile) 4 (the volatile read's exact code: the load stays unfolded, the pair stays EAX/CX); both
// fields read by memcpy 4 (same code); the index read first with the memcpy kind 5; plain reads: the kind test as `kind > 0
// && kind < 2` 32 (103 B, both compares survive), `(word)(kind - 1) == 0` 12 (96 B); an out-of-range kind reset to 0 ahead
// of the test 45 (111 B, the range compares survive).
// M3 lane 16 r155 (fast with 0x8c5b0/0x8c660, both MATCH each time; control 4): `bool changed = setting !=
// old_setting;` with the existing read 25 (91 B: the flag is built with setne); the selector's parameter `short const`
// 4; the selector `__forceinline` with the existing read 4; the existing read through the parameter's own address
// (`request_reference`) 4 (same code); a plain read of both fields through one read of the parameter's address 32
// (95 B, folded compare).
// M3 lane 7 r203 (h2m fast with 0x8c5b0, MATCH each time), plain reads: an inline test `kind == 1 && available` taking the
// kind, the setting as a ternary on it 32 (95 B); both fields read through a `const &` to the request 32; seeded `setting =
// 1` with `request->kind == 1 && available` in place 30 (94 B); `bool received = kind == 1 && available;` then a ternary 32;
// re-measured: the two-byte memcpy kind read 4 (the volatile read's code).
// M3 lane 3 r281 (fast with 0x8c5b0/0x8c660, both MATCH each time; control 4): the selector's arms as one test (`kind != 1
// || !available` gives 1) 11; no old-setting local, the change test reading the stored setting, 5; the selector defined
// after the handler (forward-declared) 4 (same code); re-measured the reference-bound plain read 4 (same code). A 600 s
// permuter run on the current form, 57 tries, best 4.
// M3 lane 15 r121 (h2m fast with 0x8c5b0, MATCH each time; control 4; the existing kind read kept): the store ahead of the
// change test 28 (88 B); the availability read into a bool first with `kind == 1 && available ? payload : 1` 43 (108 B);
// old_setting declared first and assigned after the lookup 4 (same code); the selection in the handler as `if (kind == 1)
// setting = available ? payload : 1; else setting = 1;` 4 (same code); a single-exit `bool result = true;` 4 (same code).
// M3 lane 14 r136 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with the existing kind read: the
// selector taking `short const &` 4; the selector as `switch (kind)` with `case 1:` (the availability test) and a default
// giving 1, 30; a second request pointer local for the kind read 4; the setting seeded 1 with a redundant `setting = 1;`
// at the top of the kind arm and the availability test after it 15; diagnostic: the selector given the kind twice through
// an extra unread parameter 4 (plain read 32): one more reference that LTCG drops does not reach the pair.
// M3 lane 15 r127 (h2m fast with 0x8c5b0, MATCH each run; control 4): the volatile read passed straight to the selector
// with the index read after it 23 (kind AX as retail, but the index loads after the selection, so the request lives on
// in EDX); the kind's `== 1` test held in a bool ahead of the index read 32 (100 B: the volatile load folds into the
// compare, then `sete`); a shared forceinline setter (index, setting) for both handlers, 0x8c5b0 calling it with 1 (still
// MATCH), with the volatile read in the setting argument 23, with the named kind local 23 (arguments evaluate right to
// left, so the index loads after the selection); diagnostic, a forceinline (index, kind) helper doing the selection and
// the store 4 (same code: kind and index both load ahead of the branch, request EAX, kind CX). Reading: with both loads
// in the entry block the request (three references) outranks the kind (two); retail's kind ranks first.
// M3 lane 13 r135 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4): the reference-bound plain read
// with the selection written in the handler (`if (kind == 1) setting = available ? payload : 1; else setting = 1;`) 4,
// with the selector `__forceinline` 4 (both the volatile read's code, no volatile); `changed` declared first with the
// two-byte memcpy kind read 33 (94 B); the reference-bound read after the index read 5; the selector seeded `setting
// = 1` with the nested kind and availability tests 15. Diagnostics, plain reads: a switch with `case 1`, `case 0: case
// 2:` sharing one arm and `default: __assume(0)` 37 (103 B); `__assume(kind == 0 || kind == 2)` in the else arm 32 (95
// B, folded compare): neither gives the two late-merged compares of the identical-arm chain.
// M3 lane 11 r148 (h2m fast with 0x8c5b0, MATCH each run; control 4): the controller index read from the request at
// each use (no index local) 23 (99 B), with a plain kind read 30 (96 B); the selector's result stored straight into the
// controller with the change test on the stored field 39 (88 B), plain 41 (85 B); the availability arm inverted 4 (same
// code); the request parameter and the handler type pointer-to-const with a plain read 32 (95 B, folded).
// M3 lane 3 r293 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4): with the existing kind read, the
// selection through an inline payload getter (`kind == 1 && available` gives the payload's address, else NULL) and an
// if/else on that pointer 11 (the setting then takes EDX); the kind test inside the availability helper with the setting
// as one ternary on it 11; the payload getter single-exit (`payload = NULL; if (kind == 1) { if (available) payload =
// ...; }`) with a ternary on it 11; the first two with a plain read 32/32 (95 B, folded compare).
// M3 lane 3 r295 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4): plain reads: the kind through an inline
// accessor on the request returning the result word 32 (95 B, folded compare), the accessor returning `short const &` bound
// to a `short const &` local 32 (95 B), `short kind = 0; kind = request->kind;` 32 (95 B); the availability tests nested in
// the selector (two `if`s on the header's fields, each failing arm giving 1) with the existing read 4 (same code), with a
// plain read 32 (95 B).
// M3 lane 13 r141 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with the existing kind read:
// the kind local `short const` 4; the controller index declared ahead of the kind and assigned after it 4; the kind
// renamed `result` (the received message's result word, so it sorts after `controller_index`) 4 (the three 4s the
// same code); `changed` declared first 33 (94 B); the selector taking `long` 4 (same code: the widening folds).
// M3 lane 2 r136 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with plain reads (no volatile): a
// `long` kind local passed to a `long` selector parameter 32 (95 B); an `int` kind local 32 (95 B); the kind arm as
// `setting = available ? payload : 1;` in the selector 32 (95 B); the availability helper single-exit (`bool available`)
// 32 (95 B); the selector seeded `setting = 1` with the payload setting read into a local ahead of the kind test 16 (96 B:
// the compare still folds, `cmp word ptr [eax + 0xe], cx` with the 1 in ECX). Re-measured: seeded `setting = 1` with
// `kind == 1 && available` in place 30 (94 B).
// M3 lane 13 r144 (h2m fast with 0x8c5b0, MATCH each run; control 4), diagnostics with plain reads (no volatile):
// `__assume(kind >= 0 && kind <= 2)` after the reads 4 (the volatile read's code), `__assume(kind != 0 && kind != 2)` 4,
// `__assume(kind == 0 || kind == 1 || kind == 2)` 32 (95 B, folded); the selector's last arm as `else if (kind != 1)`
// (an implied test) 4; the selector seeded 1 with `switch (kind)` on case 1 and empty `case 0: case 2:` arms 30. All
// restored.
// M3 lane 1 r156 (h2m fast with 0x8c5b0, MATCH each run; control 4), all with the existing kind read: the selector as
// `if (kind == 1 && available) return payload; return 1;` 11; no old-setting local with the change test as
// `controller->voice_setting != setting` 5; the selector seeded `setting = 1` with `kind == 1 && available` and the
// availability helper as one returned expression 15; the payload setting read into a local at the selector's top 10.
// Diagnostic (a repeated test, not keepable): `kind == 1 ? selector(kind) : 1` at the call 4 (same code).
// M3 lane 1 r158 (h2m fast with 0x8c5b0, MATCH each run; control 4), all with the existing kind read: the header's kind
// read into a local in the availability helper 4; the kind declared, then assigned 4; the handler taking an untyped
// request pointer cast to the request inside 4; both fields read through a pointer to the result word (`fields[0]`,
// the index at the next dword) 4; the payload read through a const reference in the selector 4 (all the same code).
// M3 lane 8 r226 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with a reference-bound plain kind
// read (no volatile; 4 alone): the controller index read through a reference-bound copy of the request pointer 4; the
// kind read through that copy with the index through the parameter 4; the controller index read into a reference-bound
// local as well 4 (the three 4s the same code); the setting built through a reference (`selected = 1;` then the test
// storing the block's setting) 15 (the 1 takes ECX ahead of the compare, kind DX). Diagnostic: the controller index
// read from the message header global in place of the request 11 (101 B): the request still takes EAX and dies at the
// kind's load, so the kind lands in AX only because EAX is free again; retail's ECX request means the kind was given
// EAX before the request was placed, which here only the two late-merged compares of r104 reproduce.
// M3 lane 13 r157 (fast with 0x8c5b0, MATCH each run; control 4): allocator trace of the volatile-read body: the
// request and the kind rank equal (20 each: two references apiece in the entry block) and the request wins the tie, so
// it takes EAX; one more kind reference that survives to allocation, or one fewer request reference, gives retail's pair
// (forced, never source). The kind by a two-byte memcpy (no volatile) 4 with the same ranking; that with the index declared
// first 4; both fields by memcpy 4; the controller accessor taking `long const &` 4; 1-3 dead locals leave the ranking as it
// is. The r104 identical-arm chain (diagnostic) ranks the kind 20 over the request 16.
// M3 lane 7 r229 (fast with 0x8c5b0/0x8c660, both MATCH each time; control 4). Allocator reading: the entry block
// holds the request's two uses and the kind's load and compare, both 20; the request wins the tie because its first
// reference comes first (it is created last), and one point less for the request is a byte match (a forced-ranking search).
// Neither has a reference outside the entry block, so only a kind reference that survives in another block, or a
// request live through a block without a use, can break the tie. Forms: the index read after the selector 23; the
// changed flag declared ahead of the selector with the stored setting compared in place 33 (94 B); the availability
// tested ahead of the kind in the selector 16 (first difference +0x0, the global test leads); the controller looked up
// ahead of the selector 15 (the tie stays: 24 each); diagnostic, a plain read with `__assume(kind >= 0 && kind <= 2)`
// in place of the volatile read 4 (same code; the range is not known to hold).
// M3 lane 6 r245 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4): the body inside `do { } while (false)`
// 96 (150 B: the 0x18fe9e call is then expanded in place; the pair stays EAX/CX), inside `for (;;) { ...; break; }` 4,
// inside `while (true) { ...; return true; }` 4 (both the same code: no block boundary is left ahead of the kind's load);
// plain reads of the result word as the high half of the header's `unknown0c` dword, `(short)(unknown0c >> 16)`, the same
// through a dword cast, or from a named long copy 32/32/32 (95 B each: narrowed to the same folded word compare).
// Allocator reading: an equal ranking is decided by where each value was last defined, later blocks first and, inside
// one block, the earlier definition first; the request's load always precedes the kind's in the entry block, so the tie
// cannot flip there. The r104 chain wins by ranking instead (kind 20 over request 16): its `kind == 0` compare is still
// there when registers are chosen and goes when the arms merge afterwards. A second compare of the kind outside the
// entry block is the only reference found that leaves no code, so a legal form needs arms that really differ.
// M3 lane 6 r246 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with the existing kind read: the
// selector as two early returns (`kind != 1`, then not available, then the payload setting) 40 (107 B); no
// controller-index local, the lookup and the notify call reading the request's field at each use 23 (99 B); the
// availability helper as one returned `&&` with `(flags & 2) != 0` 4; the kind compared at the call with the selector
// taking a `bool` 4; the handler's request parameter `*const` 4 (the three 4s the same code). Re-measured: no
// old-setting local, the stored setting compared in the test, 4.
// M3 lane 15 r150 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4). Allocator reading: the request and the
// kind both rank 20 from the entry block alone; the tie goes to the request because its parameter definition is stamped
// later (8) than the kind's load (6) (inside one block an earlier definition stamps higher, a later block higher still),
// so only a kind definition or reference outside the entry block can flip it. Forms, all with the existing kind read: both
// handlers' request parameter as a reference (with the handler type) 4 (same code); the notify call reading the request's
// index field again (the lookup on the local) 27 (99 B), that with the index read after the selector 23 (99 B); the kind
// tested in the handler around a seeded availability helper, `kind == 1 ? helper() : 1`, 12; an early-return availability
// helper under `if (kind == 1) ... else setting = 1;` 4 (same code).
// M3 lane 2 r157 (h2m fast with 0x8c5b0/0x8c660, both MATCH each run; control 4; allocator view re-read: request and
// kind both priority 20 in the entry block, the request ahead on its earlier definition), all with the existing kind
// read: the kind arm through a payload pointer (`available ? &payload : NULL`, then an if/else on it) 50 (114 B); that
// seeded `setting = 1` 49 (111 B); `long const old_setting` 4 (same code); both handlers through one shared plain-inline
// store helper (index, setting) holding the old-setting test and the notify call, the reset still MATCH, 5; an
// `__assume(request != NULL)` at the top (diagnostic) 4 (same code).
// M3 lane 1 r177 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; the allocator view re-read: request and
// kind both priority 20 in the entry block, request ahead on its definition stamp, 8 against 6), all with the existing
// kind read: the handler's parameter as `void *` with a typed request local (the table entry cast to the handler type) 4;
// the controller index declared ahead of the kind read and assigned after it 4 (same code); the controller record
// reached through the typed player-slot array and viewed as the voice record 4 (same code); the selector's kind arm seeded
// `setting = 1` with only the available arm assigning 12; the request's kind field typed `word` 4 (same code).
// Re-measured: the index read after the selector 23; the notify call re-reading the request's index 27 (99 B).
// M3 lane 1 r178 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; allocator view re-read: request and
// kind both 20 from the entry block alone, request ahead on its stamp, 8 against 6), all with the existing kind read: the
// selector's unavailable arm as `setting = kind` (equal to 1 there) 4 (same code: the known value is substituted); the
// availability helper taking the header by const pointer 4 (same code); the selector seeded 1 with the kind arm calling a
// new inline that stores the payload setting through an out pointer when available 15; the selector's kind test negated
// first (`if (kind != 1) setting = 1; else if (available) ...`) 4 (same code); `changed` set in both arms of an if/else
// 25 (91 B). All restored.
// M3 lane 6 r255 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4). Allocator reading: equal ranks are
// broken by the block of each candidate's last definition, and inside a block by the earlier definition; the request's
// is the entry, so only a kind definition in a later block can win the tie. Forms: the failing results handed to the
// reset handler (`return bungienet_user_voice_reset(request);`, the success arm storing the payload) 76 (135 B: the two
// stores and notify calls do not merge), with the controller index read first 72 (132 B); a received result whose block
// is unavailable downgraded (`if (kind == 1 && !available) kind = 0;`, then the setting chosen on `kind == 1`), plain
// read 11 (the compare stays unfolded, but the setting moves to EDX and the pair stays EAX/CX), with the existing read
// 11; that downgrade inside the selector 11, with a plain read 12. All restored.
// M3 lane 3 r323 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; allocator view: request and kind
// both 20 from the entry block, the request's stamp 8 against the kind's 6), all with the existing kind read: the
// not-available arm as `setting = kind;` 4 (folded to 1); the selector taking `short const &` 4; the kind through a
// file-local inline accessor holding the read 4; the selector as one returned ternary 11; the availability helper
// single-exit with nested tests 4 (the 4s the same code). All restored.
// M3 lane 3 r324 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; ledger: request 20 from two uses
// in the entry block, kind 20 from its load and compare, n5, the request ahead on its stamp 8 against 6; the request
// takes no register preference, so it takes EAX first). All with the existing kind read unless stated: the selector
// given the request and reading the kind itself (through a const-qualified view of the same read) 30 (95 B, folded);
// the controller index read ahead of the kind 5; that with the kind read passed straight to the selector 5; `changed`
// declared first 33 (94 B); `setting` declared first and assigned from the selector 4 (same code). All restored.
// M3 lane 1 r184 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; allocator ledger re-read: request and
// kind both 20 from the entry block alone (n5), the request ahead on its stamp, 8 against 6), all with the existing kind
// read: the stored setting bound to a `long &` (no old-setting local) 15 (90 B); a pointer to the stored setting with the
// old-setting local 15 (90 B); the selector given the payload by const pointer 4 (same code); the selector seeded
// `setting = 1` with the kind arm's if/else kept 34 (102 B); the kind read through the request's own address, the index
// read plainly, 4 (same code). Re-measured: `setting` declared first and assigned from the selector 4. All restored.
// M3 lane 7 r245 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; ledger re-read: request and kind
// 20 each, both wholly from the entry block of five candidates, the request ahead on its stamp, 8 against 6): plain
// reads through a `short const *` to the result word with the index at the next dword 32 (95 B); the selector taking
// that pointer 32; the selector taking `long` with a plain short read 32 (the three fold the compare); the selector
// `static` without `inline`, existing read, 4 (inlined at link time, same code); a `static` selector taking the
// request and reading the word itself 32 (95 B).
// M3 lane 11 r185 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4): a file-local result enum for the
// kind (plain read, the selector taking the enum) 32 (95 B, folded); the controller as a reference with no old-setting
// local 5; the kind read and the selection inside a block that closes ahead of the lookup 5 (the index then loads first);
// the selector as a template on the kind's type 56 (71 B); `changed` declared just ahead of the old-setting read 4 (same
// code). All restored.
// M3 lane 11 r187 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; allocator view with its score
// terms: request and kind 20 each, the request ahead on its stamp and given EAX with no term against it; besides a
// third kind reference, a kind preference for EAX, or the request left live through one more block, would give
// retail's pair, and retail shows neither a copy between the kind and an EAX value nor a later request use). All
// with the existing kind read: the setting seeded 1 with `if (kind == 1) setting = available ? payload : kind;` 34
// (102 B); a three-way selector (`kind != 1`, then not available giving `kind`, then the payload) 40 (107 B); the
// index read through the pending-message header's own field 4; the kind by a two-byte copy with a `long const`
// index 4; a single-exit `bool result` assigned again in the notify arm 4; the index read through a block-scoped
// const view of the request 4 (the four 4s the same code). Re-measured: the controller looked up ahead of the
// selector 15; the setting seeded 1 with nested tests 15. All restored.
// M3 lane 5 r266 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; ledger re-read: the entry block
// references five candidates, the request's two loads and the kind's load and compare give 20 each, the request ahead
// on its stamp, 8 against 6, so only a kind reference or definition in a later block, or the request live through a
// block that does not use it, changes the order). The result word copied by value as a one-short record (no volatile)
// 4 (the existing read's code: a record copy also keeps the load out of the compare), that with the index read first
// 5, that record passed by value to a file-local inline around the selector 4 (same code); a plain read with the
// failing results folded to one value after the reads (`if (kind != 1) kind = 0;`) 4 (the existing read's code with no
// volatile: the second definition keeps the load in a register and is gone before registers are chosen, so the stamp
// stays), that with the existing read 4, with the index read first 5, with the fold inside the selector 5; a plain
// read narrowed to a received flag (`kind == 1 ? 1 : 0`) 32 (95 B, folded compare); a plain read with the selector's
// default split on the header's 4 flag (the dispatcher sets it for result 6) into two arms giving 1, 32 (95 B: equal
// arms on another value merge before registers are chosen, unlike r104's arms on the kind itself). The kind widened and
// truncated back (a conversion that might hold one more reference): a plain read through a 64-bit value 32, through a
// 64-bit local given to the selector as a short 32, as a shift left and right by 16 32 (95 B each, folded compare); the
// existing read through a signed or an unsigned 64-bit value 4 / 4, through a long 4, into a long local 4, the index
// through a 64-bit value 4 (the five the same code: every conversion folds where it is written). All restored.
// With ordinary request reads, the notifier's controller accessor scored 32. Copying the
// operation/result/controller suffix scored 47 with either accessor. Comparing and copying
// the selected setting as bytes scored 51, or 76 with the suffix copy. Copying the store
// through the notifier's accessor scored 32. Decoding before flag validation scored 47 with
// the suffix, 59 with byte comparison and publication, 32 with the notifier's accessor.
// Recovering the ordinal from the controller scored 65 with the suffix and 49 with the accessor.
// M3 lane 7 r250 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; allocator ledger unchanged in every
// form: request and kind 20 each from the entry block, the request ahead on its tie stamp, 8 against 6): a plain read
// bound to `short const &` and passed to the selector 4 (the same code as the volatile read with no volatile: a lead for
// removing the cast once a match is found); bound to `short &` 4; the request read through a `const &` view of the record
// with the kind bound by const reference 4; the volatile read through a `*const &` view of the request pointer 4; the
// index read first with the kind bound by const reference 5; the kind held as `long`, bound by const reference and
// narrowed at the selector, 4. All restored.
// B545: With ordinary result reads, carrying the request or controller to notification scored 27/25.
// Default restoration with an overwritten change decision scored 29, with a pending request 43, with
// changed bits 31. Classifying the old or selected default first 41/51. Computing changes in each source
// arm 32, publishing there 31, default classification with a notification request 60. Routing all
// selected defaults through reset 77, applying only custom payloads 61, direct custom comparison 65.
// The completion word still folds into the comparison in the controller-recipient form.
// M3 lane 5 r270 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with the existing kind read:
// the selector's parameter `short const` 4; the selector taking `long` 4; no old-setting local (the stored setting
// compared in place) 4; the selector's result bound by `long const &` 4 (the four the same code); the controller index
// bound by `long const &` to the request's field 23 (99 B: re-read at the notify). All restored.
// Plain completion reads: combining the two eligibility predicates 41, with a word copy 45.
// Accumulating fallback causes 48. Invalidating the result when the block is unavailable
// 16 with either word read. Cancelling availability after a failed receive 43/43. Resolving
// the available setting before overriding it on failure 34/34. The 16 tests the header first.
// M3 lane 15 r172 (fast screen with 0x8c5b0, MATCH each run; control 4): unused initialised locals (diagnostic) ahead of
// the kind read, 1/2/3/4/6/8/12/16/24/32/64 of them, 4 each (the request/kind tie is not a symbol-count state); the
// stored setting read and written through a `long &` to the controller's field 15 (90 B); `changed` set in both arms of
// an if/else 25 (91 B); the controller index declared bare above the kind read 4; the request parameter as a const
// pointer 4; the index and the setting as const locals 4 (the 4s the same code). Body unchanged.
// Treating a zero old setting as the first installation scored 28 with a plain completion
// read, 26 with a word copy. Classifying a zero new setting as clearance scored 29/22,
// handling both empty-state transitions 59/66, publishing in separate first-install and
// replacement arms 68/68, clearing or replacing before common notification 31/35.
// First-install selection gets the request into ECX but folds the compare into memory;
// the copied clearance form compares AX to one with the request in EDX.
// Selecting between the default and received values by completion scored 63 with a plain
// or copied word, by availability 66. Testing a distinct available override before completion
// scored 35/35, carrying its change decision 47. Resolving a disagreement between notification
// outcomes scored 61, preserving an equal installed reply 60/60, paired outcome tables 77.
// Reset only for a missing successful payload scored 36, only for failed completion 75,
// only for failure with an available block 40. A word copy before the missing-payload reset
// scored 41. The 35 forms test block availability before reading the request.
// Copying only the completion word and controller as a six-byte suffix scored 55 at their
// native positions or 54 packed, including controller decode after selection. Separate received
// and default stores scored 51/50, and change tests in each source arm 57/57. Reset dispatch
// with the original request scored 107/107, with the aligned copy 108. Separate native
// member reads or a word copy before source-specific publication scored 30/30; a word copy
// with per-source change detection 28, with original or copied reset input 72/72.
// M3 lane 13 r187 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4): the controller index read in
// each arm of a `kind == 1` test in the handler (selection written in the arms): with the existing read 4 (same code: the
// two loads merge ahead of the branch before registers are chosen [Claude round 4, measured: they merge only after
// registers are chosen]), plain 32 (95 B, folded), the plain read with the
// selector called in the kind arm 4 (a repeated test), the nested availability if/else in the arm, plain, 32 (95 B); the
// arms inverted (`kind != 1` first), plain, 32; a `switch (kind)` with `case 1` and a default, the index read in each,
// 10 (95 B: retail's ECX request and EAX kind, but `movsx; dec` for the compare). All restored.
// An advancing byte cursor copied the ordinary result word and controller at their native
// widths for 4, retaining the EAX request and CX result. An aligned integer containing the
// operation, result and controller scored 39, or 45 with the result tested by mask. With a
// native/copied result word, carrying the header kind on success scored 32/11, the flags
// on success and an active kind 29/32, the flags on success alone 30/33, and the kind on
// success with the received flag 32/14. The first two gates with the aligned integer gave
// 39/44, with the advancing cursor 11/32. With the selector or the active-kind gate, the
// six-byte integer scored 87/87, word extraction from the aligned integer 47/47, and a
// three-word reply 54/54. The aligned integer puts the request in ECX but loads a dword.
// Assembling the six-byte reply from a native/copied result and a controller scored 61/65.
// Constructing a value pair directly or by its factory 54/66. Exchanging the installed and
// selected settings scored 26/25 with native/copied results, 65/58 with the scalar/pair reply.
// Assembling the fields at their aligned positions scored 47/51, in low/high halves 40/44.
// An aligned union with typed reads scored 47, with numeric halves 31. Separate dwords
// scored 32, a whole integer with dword accessors 31, and a separate operation/result copy
// 47. Mixing a native result or native controller with the other integer half scored 47/31.
// A native operation/result union or word pair scored 40 with member reads and 31 via the
// high word. The 31 uses ECX and EAX but shifts the whole dword before comparing AX.
// M3 lane 2 r185 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4): the request parameter read through
// a volatile view of its own address (the form 0x15ae70 matched with), at the index read with a `short const &` kind
// 9 (99 B: retail's ECX request, but the kind compare folds into memory and the request is loaded twice), so with a
// plain kind 9, with the existing kind read 33 (102 B), at the kind read with the existing read 33, with a `short
// const &` kind 33; read once through that view into a pointer local used for both fields: with the existing kind read
// 4 (same code), plain 32 (95 B), by `short const &` 32, the index first 32. The `short const &` kind with ordinary
// reads 32 (95 B). All restored.
// With native/copied status reads, selecting the payload controller on success, full validation
// or block availability and delegating absence to reset scored 74/71, 75/75 and 71/71.
// Selecting the callback record there scored 87/95, 76/79 and 101/101. Taking the ordinal
// from that record and merging installation scored 43/51 on success, 57/57 on availability
// and 32/11 on full validation. The 11 compares CX and loads EDI after selecting the setting.
// Settling the callback by an installation result or a pending reset recipient scored 76/72
// with native reads and 78/73 with a word copy, for the ordinal at receipt or before the word.
// Resetting an absent receive, a retryable one, or a rejected payload before selection scored
// 86/86/54. Resetting absent or retryable transfers on the failure edge scored 91 with a native
// or copied result, validation failures there 54/54. Accepting an already-installed candidate
// before fallback gave 46/46. Resetting an empty controller on fallback gave 47/52. Early reset
// loads the request in ECX and the result in AX, but adds a separate comparison and reset path.
// M3 lane 6 r279 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4). Allocator view re-read: request and
// kind both 20, all from the entry block (n5), and the equal ranking goes to the candidate with the higher tie stamp
// (request 8, kind 6: inside one block the earlier definition stamps higher), so only a kind definition in a later block
// or one more kind reference that lasts until registers are chosen flips the pair. Forms, all with the existing kind
// read: the handler `static` 4 (same code); the parameter renamed 4 (same code); the kind test as `!(kind - 1)` 30;
// `(kind == 1) & available` (no short circuit) 47 (111 B); `changed |= setting != old_setting` 25 (91 B). All restored.
// With native/copied completions, reading the registered buffer scored 31/32, the callback buffer 31/30.
// Checking the received field span at selection or carrying it to the check scored 43/48 through the
// registered header and 39/43 through the callback. Callback availability with the fixed payload scored
// 38/16. Carrying an accepted descriptor for availability and payload scored 31/35, with the request
// in ECX but a folded memory comparison or a DX completion word.
// With native/copied completion words, refining only successful receipts to missing scored
// 11/11. Refining by inactive kind before the commit test scored 36/36, by commit before kind
// 37/37. Publishing by the refined result scored 11/11. Copying the admitted four-byte setting
// or zero bytes scored 77/81, with a transfer-sized span 80/87, with a cache-sized span 76/80.
// Separate success and fallback arms after kind or commit refinement scored 4/7, also 4/7
// with a distinct payload result. Inactive, missing and delivered states scored 11 with the
// load at selection or receipt. The 36 form has the ECX request and AX result but retests AX.
// M3 lane 2 r190 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4). This handler sits in the received
// slot of its definition, so 0x81050 calls it for every receive result (1, 6, 7 and the rest), with no other value given
// an arm of its own. Forms: a second const request name defined after the kind read and used for the index 4 (same
// code); the existing read as `word` 4 (same code); the setting read through a pointer to a const default or to the
// payload's field 38 (106 B); the selector given the request and testing the existing read in its condition, the
// index read after it, 30 (95 B: that load folds into the compare too). Diagnostic: a plain read plus `if (kind == 6)
// setting = 1;` after the selector 35 (109 B). All restored.
// Reading the result as the upper field of the operation dword scored 32. Copying the pair before
// selection scored 31, passing it by value 34, copying it with memcpy 31, testing the high mask 35.
// A checked setting output returning a bool scored 32. Returning the transfer code with a missing
// fallback scored 12, returning failures early or copying the word 11, copying both codes 30.
// Unpacking the controller alongside that status scored 11 with early returns, nested validation or
// a word copy. Returning the controller and writing the setting scored 32 with a native result, 4
// with a word copy and 31 with both codes. The paired copy loads via ECX but shifts before comparing AX.
// M3 lane 5 r288 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; ledger re-read: request and kind 20
// each from the entry block, the request ahead on its stamp, 8 against 6; the r104 chain re-traced as a diagnostic ranks
// the kind 20, 16 from an entry block of four candidates plus 4 from the later compare, over the request's 16). A plain
// read with the result word classified by a file-local inline into a three-value enum (delivered, absent for 6, failed)
// and the selector testing delivered 4 (first +0x1; the extra compare is gone before registers are chosen), with a fourth
// value for 7 4; the lookup, compare, store and notify as a file-local inline setter called in each of the three
// selection arms, plain read, 71 (134 B: the three tails stay apart); that setter returning the changed flag with the
// notify left in the handler, existing read, 4 (same code); the whole body as a file-local inline taking the index and
// the kind by value 105 (22 B: it stays a call). All restored.
// M3 lane 2 r193 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4): the selector taking `short const *`
// with the kind's address passed, plain read 32 (95 B, folded), with the existing read 4 (same code), with a plain copy
// bound by `short const &` 4 (same code); the lookup reading the request's index field while the notify call uses the
// early index local, existing read 4, reference-bound plain read 4 (both the same code: the two index reads merge before
// registers are chosen, so the request's last use stays in the entry block); diagnostic, `__assume(request != 0)` after
// the notify call 4 (same code: it does not keep the request live past the entry block). Body unchanged.
// M3 lane 16 r235 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4). Allocator view re-read: request and
// kind 20 each from the entry block (n5), request ahead on its stamp (8 against 6); a forced-ranking search's one match is
// the request picking ECX, so EAX would have to be taken by a value live beside the request but not beside the kind. All
// with the existing kind read: the kind compared with a file-local enumerator 4; the selector writing a `long &` out
// parameter in both arms 4; `changed` declared between the kind and index reads 33 (94 B); the payload read through an
// inline accessor returning its address 4; the availability helper single-exit with one `&&` test 4 (the 4s the same
// code). All restored.
// M3 lane 1 r211 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4): the controller looked up ahead of
// the selector call 15; the old setting compared straight from the controller (no old_setting local) 4 (same code);
// `changed` declared ahead of the kind read 33 (94 B); the controller declared, then assigned after the selector call,
// with the notify call braced 4 (same code); a single-exit `bool result = true` returned at the end 4 (same code). Body
// unchanged.
// M3 lane 15 r197 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; request and kind 20 each in the
// entry block, the request ahead on its stamp, 8 against 6): the lookup, compare, store and notify as a file-local inline
// setter taking the index and the setting, called once, with the existing read 4 (same code), with a plain read 32
// (95 B); that setter called with the index field and the selector call as its arguments 23 (the selector-first code);
// `long controller_index;` declared ahead of the kind read and assigned after it 4 (same code); diagnostic, `register`
// on the kind 4 (same code). Body unchanged.
// M3 lane 12 r236 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; request and kind 20 each from the
// entry block, the request ahead on its stamp, 8 against 6; a forced-ranking search's best: the request picking ECX, the
// request ranked 19 or lower, or the kind ranked 21 or higher, each a byte match). All with the existing kind read: the
// kind test moved into the availability helper, which takes the kind, 11 (setting EDX, changed CL); that helper taking
// `short const &` 11; the selector seeded `setting = 1` with a one-case `switch (kind)` 30; no `changed` bool (the old
// setting compared after the store) 28 (88 B); `changed` declared ahead of the lookup with the old setting compared
// straight from the controller 5. Body unchanged.
// M3 lane 11 r215 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4). Allocator view: request and kind
// rank 20 each in the entry block; the tie goes to the later stamp, and stamps run last to first inside a block, so the
// request (stamped at the entry) beats every value defined after it there (kind 6, request 8). Forms, all with the
// existing kind read: `short const kind` 4; `long setting;` declared ahead of the kind read and assigned from the
// selector after the index read 4; the controller block in its own braces 4; `long const controller_index` 4 (the 4s
// the same code); the notify call reading `request->controller_index` again 27 (99 B: the request then lives in ESI to
// the end and the index is read twice). Body unchanged.
// M3 lane 4 r315 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; allocator view re-read: request
// and kind 20 each, all from the entry block of five candidates, request ahead on its stamp, 8 against 6). All with the
// existing kind read: the setting as one conditional expression in the handler 11; the selector as `if (kind != 1 ||
// !available) setting = 1; else ...` 11; the request parameter `*const` 4 (same code); both fields read through a
// `const &` bound to the request 4 (same code); the controller looked up again for the store, no controller local, 12
// (95 B). Body unchanged.
// M3 lane 6 r298 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with the existing kind read:
// the selector's test as `1 == kind` 4; the kind arm seeded `setting = 1;` with one availability `if` 12; the
// availability test negated with the payload read in the else 4; `changed` seeded true and cleared when the settings
// agree 22 (94 B); `long const controller_index` 4 (the 4s the same code). Body unchanged.
// M3 lane 5 r303 (H2M_FAST with 0x8c5b0/0x8c660, both MATCH each run; control 4). Allocator ledger re-read: request
// and kind 20 each, two references each in the entry block (n5), the request first on its tie stamp (8 against 6). The
// index read first (re-measured 5) lets the request die at the kind's load, so the kind then prefers EAX, but the
// request still takes EAX first and the kind reuses it after. Forms, all with the existing kind read unless noted: the
// controller bound by reference 4 (same code); a plain kind copy passed to the selector through a `short const &`, no
// volatile, 4 (the volatile read's code, as r250: a lead for dropping the cast once a match is found); `changed` set by
// an if/else on the compare 25 (91 B); the selector seeded `setting = 1` with only the availability test nested under
// the kind test 15; the old setting read, the new one stored, then the flag set from the saved value 28 (88 B). Body
// unchanged.
// M3 lane 1 r223 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; colouring re-traced: request 20
// and kind 20 from two references each in the entry block, the request first on its stamp, 8 against 6, so it takes
// EAX and the kind ECX). Reading tried this round: retail's pair is what comes out when the request is not a
// candidate at all (the kind then colours alone and takes EAX, and the request's one hoisted load is a scratch value
// that has to avoid it, ECX), which needs the parameter to have a single use. The request passed as a one-pointer
// record by value (the handler table entry cast): with the existing kind read 4 (same code: the record's pointer is
// a candidate like the plain parameter), with a plain read 32 (95 B, folded), through a pointer local 4 / 32, with
// the index read first 5. Both fields taken from one use by copying a sub-record by value: a two-byte-packed
// { kind, index } record at the kind 54 (118 B: the copy stays in a frame, request EAX), that with the index read
// first or the copy as an assignment 54, the eight-byte record one word earlier 47 (112 B: the kind is shifted out
// of the dword, the copy stays), that with the existing kind read 50; the packed record bound by const reference
// 32 (folded). Body unchanged.
// M3 lane 13 r212 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4 at 98 B). Retail's `cmp ax, 1` is
// the accumulator encoding (66 3D 01 00), so nothing but the register pair differs (request ECX / kind AX against ours
// EAX / CX). Forms: the whole body as a plain `inline` member of the request record with the handler forwarding to it
// 115 (12 B: it stays a call); that member forceinline with the existing kind read 4 (same code: an inlined `this`
// takes no ECX preference), with a plain kind read 32 (95 B, the compare folds); the whole body as a file-local
// forceinline taking the request, with the existing kind read 4 (same code), with a plain kind read 32 (95 B). Body
// unchanged.
// M3 lane 16 r250 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; allocator ledger re-read: request and
// kind 20 each from the entry block, the tie to the later-created request, 8 against 6). All with the existing kind read:
// the selector's kind parameter `dword` 4; the controller record indexed in place with no accessor 4 (both the same
// code); the selector as an inverted else-if chain (`kind != 1`, then not available, then the payload) 40 (107 B); the
// selector seeded with the payload setting and reset to 1 under `kind != 1 || !available` 10; the controller's voice
// setting bound once as a `long &` for the read and the store 15 (90 B). Body unchanged.
// M3 lane 4 r320 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; ledger re-read: request and kind
// 20 each from the entry block, tie stamps index 5, kind 6, request 8 at its parameter load), all with the existing kind
// read: the selector with two `goto` exits to a shared default 29 (100 B); the selector as one `kind == 1 && available`
// if/else 11, with the availability tested first 16; the old setting typed `dword` 4; the availability arm as a
// conditional expression inside the kind test 4 (both 4s the same code). Body unchanged.
// M3 lane 1 r226 (reduced-image screen with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with the existing
// kind read: the selector `__forceinline` 4; the availability helper as one returned `&&` expression 4; the selector as
// `if (kind == 1 && available) return payload; return 1;` 11; the controller formed in place from the table with no
// accessor 4 (the 4s the same code); the change test written `old_setting != setting` 5. Body unchanged.
// M3 lane 14 r213 (reduced-image screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; ledger re-read: request and
// kind 20 each from two references in the entry block of five candidates, the request first on its stamp, 8 against 6).
// Aimed at a kind reference in a later block or a request reference in a smaller one: the index read at the head of each
// arm of the kind test (the selector written in place), existing kind read 4 (same code: the two reads are merged into
// the entry block before registers are chosen), plain read 32 (95 B, folded); that with the else arm's read typed as an
// unsigned dword or a pointer 4 / 4 (same code); the kind tested again inside a kind-taking availability helper (`kind
// == 1 && available`) called under the selector's kind test, plain read with no volatile cast 4 (the existing read's
// code: a second lead for dropping the cast, beside r303's const reference), existing read 4 (same code); the kind and
// the index through two file-local accessors on the request 4 (same code); the selector called on the kind accessor's
// result with the index read after it 23 (the selector-first code). Body unchanged.
// M3 lane 1 r227 (reduced-image screen with 0x8c5b0/0x8c660, both MATCH each run; control 4): the existing kind read
// widened into a `long` 4 (same code); the selector called on the existing read written in its argument, no kind local
// 23 (the selector-first code); the selector as two early `return 1`s and the payload last 40 (107 B); the kind read
// through a const pointer local to the field, formed ahead of the index read and read after it, 5; the controller
// looked up ahead of the selector call 15 (r211's form, re-measured). Body unchanged.
// M3 lane 4 r322 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4). Retail's matched 0x194260 reads
// the same last-result short of the same pending-message header into a register (`mov cx, [eax + 0xe]; cmp cx, 1`)
// through a file-local inline accessor returning `((short const *)&header->unknown0c)[1]`; there the accessor is what
// keeps the load (written out in its condition, const or not, or as `(short)(unknown0c >> 16)`, it folds into the
// compare, 105), even as the first operand of its `&&`. Here every placement of that accessor folds: the kind from
// it 32; the accessor as the selector's argument 32; the selector taking the header and testing the accessor, index
// first 32, selector first 30; the accessor compare passed as a bool 32; the selector as `accessor == 1 && available`
// if/else, index first 32, selector first 30, seeded `setting = 1` 30 (94 B); that test or the nested pair written in
// the handler 32/32. Diagnostic (not a trial): the accessor form with the other file's SSE flag 32, so the flag is not
// what keeps 0x194260's load. Body unchanged.
// M3 lane 3 r371 (reduced-image screen with 0x8c5b0/0x8c660, both MATCH each run; control 4; ledger re-read: request
// and kind 20 each, both from the entry block alone, ties 8 against 6). Forms, all with the existing kind read: the
// change flag declared first 33 (94 B), after the kind read or the index read 33 (94 B), after the setting or the
// controller lookup 4 (same code); the controller index typed `dword` 4 (same code); the kind read and the selector
// call in a block of their own ahead of the index read 23 (the selector-first code). Body unchanged.
// Round decomp/8c5f0 (fast with 0x8c5b0/0x8c660, both MATCH each run; control 4): both fields through a
// `s_bungienet_user_request volatile *` view of the request 4 (same code); the index read volatile as well as the
// kind 4 (same code); the index read volatile with a plain kind 32 (95 B, folded); the file at `/O2 /Ob1 /Gr` 4 (same
// code). Evidence for r104's lead: the dispatcher 0x81050 that calls this handler gives the receive results 1, 6 (sets
// the header's 4 flag) and 7 (re-requests the receive) cases of their own, so those are the result values a natural
// chain would name. Diagnostic, not kept: a plain read with `else if (kind == 6 || kind == 7) setting = 1;` ahead
// of the default in the selector, MATCH in the fast and the plain check, both neighbours still MATCH. Rejected by
// the maintainer (2026-12-10): the extra compares leave no instructions in retail, so the arms are identical arms
// whatever values they name. Directions left open by that ruling: change the request's or the kind's weight
// through where and how often each is read, and keep looking for a plain kind read (the plain-read control alone
// is 32, so the volatile read stays for now). Body unchanged.
// Claude round 1 (2026-12-10; fast with 0x8c5b0/0x8c660, both MATCH each run; control 4): the result word read straight
// into the long setting that every arm then overwrites, plain 32 (95 B, folded), with the volatile read 10
// (`movsx ecx, word ptr [eax + 0xe]; cmp ecx, 1`, request still EAX). Reading: each value of the shared variable is
// treated apart, so neither the unfolded load nor the tie follows it. Body unchanged.
// Claude round 2 (2026-12-10; a one-file LTCG probe linked with the unknown_190001, unknown_080f30 and ballast objects,
// agreeing with the fast check here: this body 4, a plain read 32, the rejected 6/7 arms MATCH): a voice setter in its
// own file at the controllers module's flags, inlined at link time, existing read 4, plain 32, both reads passed
// straight as its arguments 29; the selector in another file 4 (plain 32), or defined after the handler (plain) 32; a
// self-contained copy 4 (plain 32) as C (/TC) and as C++, and on it /G5, /G6, /G7, /Oi, /Op, /Ox, /Oa, /Ow, /GF /Gy 4
// each (plain 32); the request parameter as long, dword or char * cast to the request, or const, 4 each; 34 renamings
// of the request and the kind 4 each. Diagnostics, not trials: the kind also stored to a volatile global right after
// its read gives retail's ECX/AX pair (31 with the store); one 8-byte read of +0xc..+0x13 puts the request in ECX too
// (then `shrd`, 39); the request's address stored to a global at the top or the end 18-40 (request still EAX). Corpus
// (matched and todo): of the functions that load a stack parameter, read a field through it, compare the field at once
// and drop it while reading the parameter again, this is the only word field; the other ECX-parameter, EAX-field case
// is a byte test (0x25eb00). Reading: the tested forms keep the ledger's tie above (request and kind 20 each, all from
// the entry block; the request wins on its stamp); no acceptable form was found. Body unchanged.
// Claude round 3 (2026-12-10; allocator priorities and tie-breaks recorded from the compiler during the one-file LTCG
// link described above): measured, the request and the kind have priority 20 each (two weighted references each, all
// in the entry block) and the tie goes to the request, whose parameter load is the block's first definition, so it is
// allocated first and takes EAX, leaving ECX to the kind; this reproduces the ledger above. Measured per form: a plain
// read folds the load into the compare before allocation, so the kind is no candidate and the request (16) takes EAX
// (32); the one-case switches tried (index read after the switch) make the kind a 32-bit value whose `movsx` and `dec`
// references rank it above the request (24-30 against 16-20; the kind gets EAX, with the switch's instructions; 26-28
// in that build); the rejected 6/7 arms rank the kind 24 over 20 through compares absent from the output (MATCH,
// diagnostic only). File flags: /O1, /O2 /Os and /O1 /Oi make this body 65 B, 61 in that build (selector not inlined);
// /O2 /Ob1, /O2 /arch:SSE and both 4 (plain 32, rejected arms MATCH). Inferred, not proven: a form whose operations
// map one for one onto retail's would tie the same way under the weights measured here, but how address and compare
// operands are weighed is only partly understood. Open: changing how the request's or the kind's references are
// weighed, or the order or blocks of their definitions, with retail's operations only. Body unchanged.
// Claude round 4 (2026-12-10; recorded the same way as round 3), measured: the kind's word load first fills a temporary
// that is copied into the kind, and the copy is merged into the load only after the tie-break order is fixed, so the
// kind keeps the copy's lower place; the two-byte memcpy form and 0x194260's accessor take the same steps (there the
// header pointer outranks the result through six references against two). In this build a pointer's or a local's
// references all weigh the same (only constants, and a result updated in place such as a decrement's, weigh less), so
// no tested form lightens the request's two loads. The index read in each arm of `kind == 1` (4): the two loads stay
// apart, one per arm, until registers are chosen and merge ahead of the branch only afterwards; the split ranks the
// request 22 over the kind's 16. The one-case switch with the index read in each case (10) ranks its widened kind 30
// over the request's 24: the switch's own references, not a lighter request. The selector before the index read,
// volatile kind, 23: the kind gets AX, but the request then lives through the selection, takes EDX, and its index load
// follows the selection. Diagnostic only: the plain read with the kind tested again inside the `kind == 1` arm, 4 (same
// code; the second test is gone before allocation and only keeps the load out of the compare). Open: with retail's
// operations only, a legitimate change in candidate allocation order that ranks the kind first, or a legitimate
// register eligibility or preference effect that keeps the request out of EAX. Body unchanged.
// Claude round 5 (2026-12-10; recorded the same way as round 4). Measured: in the single-exit `succeeded` helper form
// (36, 103 bytes) the request takes ECX because the materialised bool outranks it (20 against 14), is live across it
// and holds EAX; the bool stays in the code. Reading the kind, then `kind == 1 && bungienet_block_available()` into a
// const bool, then the index, then the setting from that bool: 41 volatile, 39 plain. There the request, live but
// unused through the test, ranks 11 under the kind's 16, so the kind gets AX and the request ECX, but the bool is
// materialised, the index load stays after it and `changed` takes ECX ahead of the setting. With the index read in
// each arm, the two loads merge into the entry block only after registers are chosen. Diagnostic only (a goto sharing
// one `setting = 1`): the request still ranks 18 over the kind's 16, as predicted from per-block candidate counts, and
// `changed` outranks the setting. Matched 0x8c790 and 0x194260 test their kind words in allocated registers.
// Inferred, for the per-arm arrangements tried: the kind leads there only if the entry block counts more candidates
// than the two arms' first blocks together (4 against 3 + 4 here); other control flow was not tried. The kind ranked
// first is one sufficient route to retail's registers, not shown to be the only one. Body unchanged.
// Claude round 6 (2026-12-10; recorded the same way as round 5), on the passes after registers are chosen. Measured in
// the passes examined and forms traced, the deletions and moves across a branch were: an instruction repeated at the
// head of both arms when the jump target has one predecessor (also through nested tests), one repeated at the end of
// every path into a join, a compare whose arms that left empty (how the rejected identical arms match), copies onto
// themselves, jumps, labels, reloads of a value still in its register, and a global load in one arm moved above its
// branch (a load through the request was not); no chosen register changed. They also split a compare against memory
// into a load into a free register and a register compare, refolded when the two stayed adjacent; the
// `push esi`/`pop esi` setting compare is a split kept because `xor dl,dl` lands between its halves. Every word split
// observed was rejoined, so none gave retail's kind load, but the mechanism is potentially relevant: it chooses its
// register after allocation, and with the request in ECX would choose retail's AX (inferred). A goto to the next
// statement or an unused label was gone before allocation. Forms: the index read in both arms of the combined test 11
// (request 21 over kind 16), at the end of every arm 11 (29 over 16), `long setting = 1;` ahead of the test 15 (tie at
// 24, kind in DX), `#pragma optimize("s", on)` 28 to 61 (request EAX); diagnostic only, the index read first in all
// four leaves 4 (same code; request 37 over 16). Inferred, strongly supported but not established: retail's
// `mov ax,[ecx+0xe]; cmp ax,1` comes from an allocated kind, as in matched 0x8c790 and 0x194260. Besides the rejected
// identical arms, no acceptable mechanism was identified by which a kind reference counts for allocation and then
// leaves no instruction. Body unchanged.
// Claude round 7 (2026-12-10; recorded the same way as round 6), on the late compare split. Measured: the plain forms'
// folded kind compare is split into a load and a register compare after registers are chosen, then rejoined before
// scheduling, its load still directly before the compare; a second rejoin after scheduling took back the byte test left
// the same way. Of the word splits observed in a traced build of the whole game, only two kinds survived: those where
// the compiler widened a narrow read of a global or stack slot into a load and a shift, and those in read-modify-write
// stores. In the 127 traced matched functions with retail's adjacent word load and compare against a nonzero constant,
// every word split was rejoined, so none of those pairs came from the split. Matched 0x29db90 loads `list->field_b4`
// into a register for its first test although that test is its only use there: the value is shared with later reads of
// the same field, which became memory operands. With the compare folded and retail's statement order the request took
// EAX: in the plain form traced, no value live with it already held EAX, no preference (its own or another live
// value's) favoured another register over EAX, and EAX was among its allowed registers; looking the controller up
// before the setting gave ECX but put the controller code ahead of the compare (31).
// Inferred, strongly supported but not established: in the compiler paths examined nothing can come between a word
// split through a pointer and its compare before the rejoin, so the split cannot give retail's kind load, which comes
// from an allocated kind as in matched 0x8c790 and 0x194260. Body unchanged.
// Claude round 8 (2026-12-11; recorded the same way as round 7), on two matched controls. Correction to round 7: every
// word split that survived in the traced whole-game build followed the load and shift; ten of those 36 were
// read-modify-write updates, not a second kind. The 127 functions were those whose pairs also passed a check that the
// loaded register is not read again on the fall-through path, and the count covered every word split in those
// functions; in all 380 traced matched functions with such pairs, one of 532 word splits survived, behind a load and
// shift as above. Measured: in matched 0x194260 the compiler inlines the accessor into a variable that keeps its word
// load (the read written out instead folds into the compare: 105 there); allocated, that is a 2-byte temporary copied
// into the short, the construction this function's volatile read already has (request 20 and kind 20, the tie going to
// the request); compared with that function's allocation when the read is written out, no other value's register or
// order changed. In matched 0x2959c0 a value loaded from memory and used once by the very next instruction became a
// memory operand before registers were chosen: the second clamp's `cmp word [esi+4],ax`. In the first clamp the
// constant 5000 is materialised for its first use between the load and the compare, so the field stayed a register
// value (`mov ax,[esi+2]; cmp ax,0x1388`); given its own constant, the second clamp took that form too (diagnostic).
// Inferred, strongly supported but not established: the kind's load here already has other operations before its
// compare, so it survives into allocation and that rule does not apply to it. Removing a candidate could in principle
// affect others' allocation through interference, eligibility or preference, but neither control showed a mechanism for
// changing the order of the request and the kind in this function. No other acceptable mechanism was identified. Body
// unchanged.
// Reading the controller between validation and the commit test, the kind field vs a word copy gave
// active flag 39/41, selected block kind 36/40, saved flags 31/34, requested mask 42/44,
// inactive completion mapped to missing 40/40, active request pointer 39/44. Reading the
// controller on each path with the commit test 32/34, with the saved flags 36/39.
// The inactive result gives ECX and AX but tests AX twice before loading the controller.
// M3 lane 13 r227 (reduced-image screen with 0x8c5b0/0x8c660, both MATCH each run; control 4). Allocator reading on
// main: the tie stamps run against statement order inside a block (entry block: the request's parameter load 8, the
// kind's copy 6, the index 5; the controller block likewise, controller 22 over `changed` 21) and rise from block to
// block, so in the entry block the request's load always outstamps any kind definition there: retail's pair needs the
// kind strictly above the request (a kind definition or reference outside the entry block, or one more entry
// reference), never a tie. Forms, all with the existing read: the selection as one ternary in the handler, `kind == 1
// && available ? payload : 1`, 11; the kind local typed `long` from the existing read, narrowed at the call, 4 (same
// code); the kind test and both availability tests in one file-local inline returning the bool, the handler choosing
// with a ternary, 11; `setting = 1` seeded with the availability tested in place under `if (kind == 1)` 15; a second
// `if (kind != 1) setting = 1;` after the selector (diagnostic, a repeated test) 31 (109 B). Body unchanged.
// M3 lane 16 r265 (reduced-image screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4 at 98 B). Forms on
// main: the controller index read from the request at each use 23 (99 B); the old setting compared in place (no local)
// 4; the changed flag dropped, the notify call under the direct compare 28 (88 B); the controller fetched ahead of the
// setting 15; the controller index read ahead of the kind 5; the compare written old setting first 5. Body unchanged.
// M3 lane 13 r229 (reduced-image screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing
// read: the kind local `short const` 4; the selector as `if (kind != 1) setting = 1; else if (available) ... else
// setting = 1;` 4; the selector's kind parameter a `short const &` 4; the availability helper single-exit through a
// bool local 4; the controller held as a reference from the lookup 4 (the 4s the same code). Body unchanged.
// M3 lane 8 r311 (reduced-image screen with 0x8c5b0/0x8c660, both MATCH each run; control 4), all with plain reads (no
// volatile): the selector as one chain, `if (kind == 1 && available) payload; else if (kind == 6) setting = 1; else
// setting = 1;`, MATCH (screen, fast check and plain check: in this shape one more result value is enough, where the
// nested form needs two); that chain with the lookup, compare, store and notify as one file-local inline setter
// (index, setting) called by all three functions of this file, all three MATCH; the result-6 arm tested first 33
// (104 B: its compare stays); a two-case switch (case 1 falling into the default when the block is unavailable, and
// case 6) 33 (100 B); the nested availability with one `else if (kind == 6)` arm 4 (r104's single extra compare,
// re-measured with 6). The matching chain's last two arms are identical, so it falls under the 2026-12-10 ruling
// above: not kept, held as a patch for the maintainer (it would also retire the volatile read). Body unchanged.
// M3 lane 8 r312 (reduced-image screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4; main's body with a
// plain kind read 32 at 95 B). Forms, all with plain reads: the selection in the handler as `if (kind == 1 &&
// available) payload; else 1;` 32 (95 B); both fields read through a `const &` to the request 32 (95 B); the selector
// seeded with 1 and the payload set under the nested tests 30 (94 B); the kind read straight into the selector's
// argument ahead of the index 30 (95 B); the controller looked up ahead of the selector 31 (95 B, first +0x4). Body
// unchanged.
// M3 lane 15 r225 (reduced-image screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4). Allocator reading on
// main: the request and the kind both total 20 in the entry block (request two uses, kind its copy and the compare,
// five values referenced there), the request first on its stamp (8 against 6). Forms, all with the existing read: the
// notify arm as an early `if (!changed) return true;` 4 (same code); the store ahead of the change test 28 (88 B);
// `changed` declared between the setting and the controller lookup 4 (same code); a `long *` to the controller's voice
// field for the read and the store 15 (90 B); the kind, index read and selector in their own block with the index and
// setting declared above it 4 (same code). Re-measured: `long setting = 1; if (kind == 1 && available) setting =
// payload;` 15. Body unchanged.
// M3 lane 5 r324 (reduced-image screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing
// read: the availability helper testing the flags bit before the header kind 7; the helper taking the pending header by
// `const &` 4; the header kind as an implicit truth test 4; the change, store and notify as a file-local inline setter
// (index, setting) 4 (the 4s the same code); that setter shared by the reset and this handler, the index and the
// selector's result passed straight 23. Body unchanged.
// M3 lane 8 r315 (fast screen with 0x8c5b0/0x8c660, both MATCH each run; control 4), with the existing kind read: the
// controller index `long const` 4; the request parameter `*const` 4; `changed` declared first, ahead of the kind read, 33
// (94 B); the old setting read in the compare with no local 4; the old setting `long const` 4 (the 4s the same code).
// Body unchanged.
// M3 lane 6 r320 (h2m fast with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing read: the
// selector's kind parameter `short const` 4; the availability flag test as `(flags & 2) != 0` 4; the request record's
// kind and controller index members const 4 (the three 4s the same code); the selector as one `kind == 1 && available`
// if/else 11; the lookup, compare, store and notify in a nested block of their own 4. Body unchanged.
// M3 lane 15 r226 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing read:
// `bool result = true;` declared first and returned 4; the six locals declared bare at the top and assigned in order 4;
// the selector as one nested ternary return 4; the availability helper as one `&&` return expression 4 (the 4s the same
// code); no controller local, the lookup written at the old-setting read and at the store, 12 (95 B). Body unchanged.
// M3 lane 6 r321 (h2m fast with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing read: the
// kind and controller index read through inline const member getters of the request, kind first, 4; one shared
// forceinline setter (index, setting) for the lookup, compare, store and notify, called by 0x8c5b0, this handler and
// 0x8c660's guest arm, 4 (both others still MATCH); controller_voice_view_get returning a reference at every use 4;
// the payload's setting read through a file-local inline getter 4; the selector's test written `1 == kind` 4 (the
// five the same code). Body unchanged.
// M3 lane 8 r319 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing read:
// the selector as one if/else testing availability first, `available && kind == 1`, 16 (first +0x0); the voice store
// and the notify both under `if (setting != old_setting)` with no change flag 30 (86 B); the selector as `if (kind ==
// 1 && available) return payload; return 1;` 11; the controller index read after the selector call 23; the
// availability helper with one exit through a `result` local 4 (same code). Body unchanged.
// M3 lane 11 r242 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with plain reads (no
// volatile): both fields read through the parameter's own address (`*const *reference = &request`) 32 (95 B); the kind
// local typed `long` 32 (95 B); the selector taking the kind by `short const &`, called with the field itself, 32 (95 B);
// the selector as one `kind == 1 && available` if/else 32 (95 B); the controller declared bare ahead of the selector
// and assigned after it 32 (95 B). The compare folds into memory in each. Body unchanged.
// With a direct result word / two-byte copy, resolving the controller on committed delivery, on
// receipt before cache validation or on reset, then sharing the store, scored 47/48, 47/50, 47/48.
// Passing a receive bool through validation 32/35, a pending reset 57/61. Reading the controller
// in each arm before resolving the bool 32/11, after it 46/47 (ECX and AX through +0xc at 47,
// but a branch before the index load). Invalidating the proposed value on cache failure 13/35,
// or only on a missing commit bit after selecting from an active block 14/33.
// M3 lane 13 r236 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing read:
// the read into a `long` kind local 4; the selector seeded `long setting = 1;` with the payload under the nested tests
// 15; the selector writing an out-parameter (`long *`) in each arm 4 (the two 4s the same code); that out-parameter set
// to 1 first and the payload under the nested tests 15; the handler seeding `long setting = 1;` and the selector only
// writing the payload 15. Allocator view unchanged: request and kind both 20 in the entry block, request first on its
// stamp (8 against 6). Body unchanged.
// M3 lane 6 r325 (fast screen with 0x8c5b0 and 0x8c660, MATCH each run; control 4): a {kind, index} local returned by a
// file-local inline, kind first 49 (113 B), index first 49, read back into named locals 49; its kind member typed
// `long` 32 (100 B); filled in place by a constructor with plain reads 4 (the same code as the volatile read; not kept:
// a one-caller constructor and a new two-member type in place of the volatile); two such locals, one copied to the
// other, 49; the by-value local with the existing volatile read 49. An annealing rewrite search (547 distinct variants)
// found none below 4. Body unchanged.
// M3 lane 5 r328 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing read: the
// kind local typed `unsigned short` 4; the controller index declared bare ahead of the kind read and assigned after it
// 4; the selector's test written `kind == 1L` 4 (the three the same code); the selector replaced in the handler by a
// named bool (`kind == 1 && available`) and a conditional on it 11 (the setting in EDX and the change flag in CL); the
// old setting and the store through a pointer to the controller's setting field 15 (90 B). Body unchanged.
// F643: direct word / two-byte copy. Controller first on receipt and last on reset
// 32/4, the reverse 32/11, the reverse with receipt and availability tested together
// 32/11. Constructing the controller index and selected value together 32/4, returning
// the pair 32/24, filling it per arm 31/24. Changing success to missing separately for
// an inactive block and a missing commit 11/11, with the index between tests 40/40.
// Reading the payload on commit and defaulting on final failure 11/11, with the index
// between tests 40/40. The 40s get ECX and AX but branch at +0xc and compare AX twice.
// M3 lane 5 r330 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing read moved
// into the selector, which then takes the request: the selector also filling the controller index through a `long &`
// (request first) 4; the same with the reference first 4; the index read in the handler after the selector call 23; the
// index read in the handler ahead of the call, the selector taking a const request 5; on main's body the kind declared
// `register short` 4 (the 4s the same code). Body unchanged.
// M3 lane 1 r254 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4): the file's one-caller helpers
// as macros, all with the existing read: the availability test as an expression macro 4; the selector as a statement
// macro assigning its first argument (same nested tests) 4; the controller lookup as an expression macro (all three
// functions) 4; all three together 4 (the 4s the same code); all three with a plain kind read 32 (95 B, folded
// compare); the keyword `inline` on the notify callee 0x18fe9e's definition 4. Re-measured: `__assume(request != NULL)`
// at the top 4, with a plain read 32. Body unchanged.
// M3 lane 16 r281 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4; ledger re-read: request and
// kind 20 each from the entry block, tie stamps index 5, kind 6, request 8), all with the existing kind read: the change
// flag typed `byte` 4 (same code), `long` 12 (101 B), `short` 13 (102 B); the controller index local typed `dword` 4
// (same code); the change flag declared ahead of the old setting 4 (same code). Body unchanged.
// M3 lane 5 r339 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4). Allocator view: the request
// and the kind both rank 20 from the entry block; the request's tie stamp (its entry load, 8) is above the kind's (6),
// and the stamps count up from the block's end (the kind read after the index takes 5, the index 7), so the kind can
// only pass the request with a third surviving reference or a request priority loss. All with the existing kind read:
// the selector's test as `kind >= 1 && kind <= 1` 27 (100 B); a repeated `kind == 1` beside the availability test in
// the kind arm 4; the selector taking `kind == 1` as a bool 4; the handler's locals declared first, then assigned in
// order 4; the selection written in place as the nested if/else 4 (the 4s the same code). Re-measured: the
// availability read into a bool first with `setting = 1` seeded 43. Body unchanged.
// M3 lane 16 r284 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing read:
// the notify given the request's index field in place of the local 27 (99 B, first +0x0); the selector's kind arm
// taking the payload first and resetting it to 1 when the block is unavailable 7; the index read first and the kind
// read straight into the selector's argument (no kind local) 5 (the round 106 form's code). Allocator reading: the
// request and the kind both rank 20 (two references each in the entry block, five values referenced there); the
// request ranks first on its tie (8 against 6), so only a third kind reference that survives to the allocator or one
// fewer request reference can turn the pair. Body unchanged.
// M3 lane 5 r340 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), all with the existing kind read:
// the selector as one early return, `if (kind != 1 || !available) return 1;` then the payload, 11; the kind arm returning
// `available ? payload : 1` and a trailing `return 1;` 4 (same code); the early-return selector with the index read
// ahead of the kind 12; the kind arm through a file-local inline returning the delivered block's setting or the default
// 4 (same code); the selector seeded `long setting = 1;` with `kind == 1 && available` 15. Body unchanged.
// M3 lane 1 r261 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4): the record's kind member
// itself declared `volatile short` with a plain `request->kind` read in the handler 4 (the same code as the cast); that
// member with the index read first and the kind read straight into the selector's argument 5; the kind member as a
// one-word value record with a conversion to `short`, plain read, 32 (95 B, folded compare); the kind member as a
// 16-bit bit-field, plain read, 32 (95 B); the selector taking the request's kind field as a `short const volatile &`
// (no kind local) 30 (95 B: the reference folds and the compare with it); the kind read through a pointer to the
// member, plain, 32 (95 B). Body unchanged.
// M3 lane 5 r342 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4): an empty `do {} while (false);`
// (what a compiled-out check leaves) at the top, between the kind and the index reads or after both, existing read 4
// each (the same code: it is gone before registers are chosen), plain read 32 each (95 B); both handlers and the
// handler type taking the request by reference, existing read 4 (the same code), plain 32; the selector taking a long
// and narrowing it to a short in its test, plain read, 32; the index read at the head of each arm of the kind test
// written in place, plain read, 32; the kind test through a file-local accessor on the request returning a bool that
// the selector takes, the bool first or the index first, plain read, 32 each. Body unchanged.
// M3 lane 16 r287 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4): the whole body as a
// file-local `__forceinline` function taking the request pointer, the handler returning its result, existing read 4
// (the same code), plain read 32 (95 B, folded compare); that function taking the request by `const &` 4 (the same
// code); both reads through one file-local inline that fills the kind and the index by reference, kind first,
// existing read 4 (the same code), plain read 32 (95 B); the selection as a bool-returning inline that writes the
// delivered block's setting through a pointer, the handler storing 1 when it returns false, existing read 11, plain
// read 32 (95 B). Body unchanged.
// M3 lane 15 r246 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4), plain reads unless said: the
// selector's test as `kind == true` 32 (95 B, folded); as `(kind & 0xffff) == 1` 32 (95 B, folded); as `(kind ^ 1) == 0`
// 5 (98 B: the word load stays unfolded with no volatile read, but the index loads first, the request keeps EAX and the
// kind loads into AX after it, then `xor ax, 1`); that with the existing read 31 (101 B); that with the index read first
// 5 (the same code). Body unchanged.
// M3 lane 16 r289 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4): the selector as two early
// returns (`kind != 1`, then the block unavailable) with a plain read 36 (104 B), with the existing read 40 (107 B);
// the availability tested first as an early return, then the kind, existing read 36 (105 B, first +0x0), plain read
// 36 (105 B); the existing read cast through `short const volatile *` 4 (same code; a diagnostic, reverted). Body
// unchanged.
// M3 lane 1 r266 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4; allocator reading on main: the
// request and the kind both 20, the request first on its tie 8 against 6): the controller index read from the request
// at both uses with no index local 23 (99 B: the kind takes AX as retail, but the request lives across the selection in
// ESI); both request reads, with the existing kind read, through the parameter's own address 4; the availability helper
// reading the pending header through a pointer to it 4; the change flag declared bare and set in both arms of `if
// (setting == old_setting)` 25 (91 B, folded compare and `setne`); the controller pointer and the old setting `const`
// 4 (the 4s the same code). Body unchanged.
// M3 lane 1 r267 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4): the selector's kind arm
// leaving for the default arm by a `goto` when the block is unavailable (one `setting = 1;` in the source), plain read
// 32 (95 B, folded compare), existing read 11; the kind and the controller index through const member getters of the
// request defined after the handler, plain reads, 32 (95 B); the selector as a const member of the request reading its
// own kind, plain, 32 (95 B); the selector as a switch whose case 1 breaks with the payload when the block is
// available and otherwise falls into the default, plain read, 19 (95 B). Body unchanged.
// F652 got the same code with direct and copied words in each pair. Reading the controller
// after both checks scored 40 for a combined or staged downgrade to missing, 48 for each
// with the value taken during validation. Clearing failures and inactive receipts, then
// testing the remaining result for commit scored 4/36 with the controller read before/after
// the clear. Including commit in the clear gave 11/36. The 4 keeps EAX and CX. Both 36s
// get ECX and AX but test AX again. Reading the controller with the value on delivery or
// fallback scored 11 (one load at +0x2d), separating inactive from uncommitted receipts
// 34 (loads at +0x19 and +0x2d), whether updating during or after status resolution.
// M3 lane 1 r268 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4): the kind test and the
// availability held in a named bool that picks the payload or 1, existing read, 11; the selector reading its result
// through a pointer to a constant 1 or to the payload setting, plain read, 34 (103 B, first +0x5); the selector seeded
// with 1 over a switch whose result-6 and result-7 cases only break, plain read, 17 (95 B); a named bool of `kind != 0 &&
// kind == 1`, plain read, 32 (103 B, first +0x9; a diagnostic, the first test is implied by the second); the selector
// as `if (kind != 1) setting = 1; else ...` 4 (same code). Body unchanged.
// M3 lane 1 r271 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4). Plain reads (no volatile):
// the kind through a local two-view overlay (word written, short read) 32 (95 B); through a one-entry local array 32;
// the selector as an inline pick of (kind == 1 && available, payload, 1) 32; the test written `kind - 1 == 0` 13 (95
// B), with the existing read 30 (98 B); written `(kind == 1) == true` 32; the default setting 1 from an inline getter
// shared with 0x8c5b0 32, with the existing read 4 (the same code). Records returned by value from a file-local inline
// taking the request, plain reads: {request, index} with the kind read through the record 10 (98 B: the compare folds
// into memory and the index is copied from ECX), filled the other way round 10; {request, kind} with the index read
// through the record 48 (113 B: a short member keeps a stack home), filled the other way round 48, with the index read
// from the parameter 53 (117 B); {kind as a long, index} 32 (100 B); {request, kind, index} 56 (119 B); {request, kind
// as a long} with the test on the short cast 4 (98 B: a load that stays unfolded with no volatile, but the request
// still takes EAX and the kind ECX). Reading: a value captured in a record is not folded into its compare, but the
// request keeps its lead over the kind in each. Body unchanged.
// M3 lane 16 r296 (fast screen with 0x8c5b0 and 0x8c660, both MATCH each run; control 4 at 98 B, +0x1). Value tests
// that end in `__assume(0)`: a plain read with `if (kind < 0)` 32, with `if (kind == NONE)` 32, with `if (kind < 0 ||
// kind > 7)` 32, with `if (kind == 0 || kind == 2)` 32 (95 B each: the compare folds into memory again); the existing
// read with `if (kind < 0)` 4, with `if (!request)` ahead of it 4, with a range test on the controller index 4 (98 B,
// same code). The request keeps EAX and the kind CX in each. Body unchanged.
// @retail 0x8c5f0
bool __stdcall bungienet_user_voice_apply(s_bungienet_user_request *request)
{
	short kind = *(volatile short *)&request->kind;
	long controller_index = request->controller_index;
	long setting = bungienet_user_voice_setting(kind);
	s_controller_voice_view *controller = controller_voice_view_get(controller_index);
	long old_setting = controller->voice_setting;
	bool changed = false;
	if (setting != old_setting)
		changed = true;
	controller->voice_setting = setting;
	if (changed)
		function_18fe9e(controller_index);
	return true;
}

struct s_user_settings_definition
{
 long kind;
 const wchar_t *filename;
 long version;
 s_bungienet_user_handler handlers[2];
};

s_user_settings_definition g_46729c =
{
 1, L"bungienet_user.dat", 1,
 { {0, bungienet_user_voice_reset}, {0, bungienet_user_voice_apply} }
};
s_pending_message_header g_479750 =
{
 (dword)&g_46729c, 0, 0, 1, 0, 0, NONE,
 {NONE, NONE, 0}, NONE, &g_4d8800, sizeof(g_4d8800)
};

bool pending_message_request_receive(s_pending_message_header *header, long controller,
 s_pending_message_values values, long value06);

static inline XUID *user_settings_identity(XONLINE_USER *user)
{
 XUID *result = 0;
 if (user) result = &user->xuid;
 return result;
}

static __forceinline long user_settings_next_controller(long index)
{
 long result;
 switch (index + 1)
 {
 case 0: result = 0; break;
 case 1: result = 1; break;
 case 2: result = 2; break;
 case 3: result = 3; break;
 default: result = NONE; break;
 }
 return result;
}

static __forceinline void user_settings_request(long controller, XUID *identity)
{
 if (identity && g_479750.state == 0)
 {
  g_479750.flags &= ~2;
  pending_message_request_receive(&g_479750, controller,
   *(s_pending_message_values *)identity, 0);
 }
}

// @retail 0x8c660
void function_8c660(void)
{
 XONLINE_USER users[4];
 memset(users, 0, sizeof(users));
 XONLINE_USER *signed_in = XOnlineGetLogonUsers();
 if (signed_in) memcpy(users, signed_in, sizeof(users));
 for (long controller = 0; controller != NONE; controller = user_settings_next_controller(controller))
 {
  HRESULT status = users[controller].hr;
  XUID *identity = user_settings_identity(&users[controller]);
  if (identity && identity->qwUserID && SUCCEEDED(status))
  {
   if (!XOnlineIsUserGuest(users[controller].xuid.dwUserFlags))
   {
    if (controller_voice_view_get(controller)->voice_setting == 0)
     user_settings_request(controller, user_settings_identity(&users[controller]));
   }
   else
   {
    s_controller_voice_view *slot = controller_voice_view_get(controller);
    long old_setting = slot->voice_setting;
    bool changed = false;
    if (old_setting != 1) changed = true;
    slot->voice_setting = 1;
    if (changed) function_18fe9e(controller);
   }
  }

 }
}
