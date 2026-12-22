// @flags /O2 /Ob1 /Gr
#include "unknown_11c920.h"
#include "unknown_058dd0.h"
#include "unknown_0662e0.h"
#include "globals.h"
#include "unknown_08b110.h"
#include <xtl.h>
#include <string.h>

struct s_surface_description;
struct s_matchmaking_ratings;
struct s_match_player_list;
struct s_session_property_value
{
	long kind;
	long value04;
	long value08;
	long value0c;
	long value10;
	long value14;
	long value18;
};
struct s_71730
{
	long field_0[3];
	long field_c;
	long field_10;
	byte field_14[0xc0];
	long field_d4[16];
	long field_114[16];
	long field_154[16];
	long field_194[16];
	byte field_1d4[0x358 - 0x1d4];
	long field_358;
	dword field_35c;
	dword field_360;
};

void function_71e00(c_session_state *arg_0);
s_surface_description *function_192e60(long arg_0);
long function_193400(s_surface_description *arg_0);
long function_1931d0(s_surface_description *arg_0, long arg_1);
bool function_1934b0(s_surface_description *arg_0);
long function_1933a0(s_surface_description *arg_0);
long function_1933d0(s_surface_description *arg_0);
bool function_1934d0(s_surface_description *arg_0);
long function_193370(s_surface_description *arg_0);
long function_193440(s_surface_description *arg_0);
bool function_193470(s_surface_description *arg_0);
bool function_7e210(c_class_58d20 *arg_0, s_matchmaking_ratings *arg_1);
bool network_session_players_match(c_class_58d20 *arg_0, c_class_58d20 *arg_1);
long network_session_get_maximum_players(c_class_58d20 *arg_0);
long network_session_find_player(c_class_58d20 *arg_0, const dword *arg_1);
bool network_session_members_ready(c_class_58d20 *arg_0, dword *arg_1);
bool function_73ae0(unsigned __int64 *arg_0);
bool network_session_host_set_id49f0(c_class_58d20 *arg_0, const s_session_id *arg_1);
bool network_session_host_set_data49cc(c_class_58d20 *arg_0, const dword *arg_1);
void session_property_value_set_kind2(s_session_property_value *arg_0, long arg_1);
void session_property_value_set_kind3(s_session_property_value *arg_0, long arg_1);
bool function_72140(c_session_state_matchmaking *arg_0);
bool balance_teams_by_count(long arg_0, long const *arg_1, long arg_2, long arg_3,
	bool arg_4, long arg_5, long arg_6, bool arg_7, long *arg_8);
bool balance_teams(long arg_0, long arg_1, bool arg_2, long arg_3, long arg_4,
	bool arg_5, long arg_6, long const *arg_7, long const *arg_8, bool arg_9, long *arg_10);
void function_71ff0(c_session_state_matchmaking *arg_0, long arg_1,
	const s_match_player_list *arg_2, const long *arg_3);

// score 317 (was 342; 376 before GC r7; r239 unchanged; 387 before round 127): First +0x7,
// parameter in EBX and owner in EBP, reversed in retail. The second state survives 0x192e60 in ESI instead
// of dying in EAX. Both exit stores address frame +0x14 after the pops on both builds. BLOCKED-BY 0x5b080,
// expanded here but called at 0x717fa in retail.
// MiniMax G (11-20): no new form, no lower score (376): retail calls 0x5b080 out of line for the session data where this
// build expands it at the call site, and the second session state still sits in ESI where retail keeps it in EAX; the
// 0x5b080 body lives in another file, so the two paths diverge from the first difference on. BLOCKED-BY 0x5b080.
// MiniMax H (11-20): no new form, no lower score (376): retail calls 0x5b080 out of line where this build expands get_data_4a00; the second session state sits in ESI against retail's EAX.
// MiniMax E (11-20): no new form, no lower score (376): the secondary state still lives in esi where retail keeps it in eax, because 0x5b080 is expanded here and called out of line in retail; 0x5b080 lives in src/unknown_05b040.cpp, which this lane may not edit, so the difference is not reachable from this file.
// Earlier at 376 (was 387): The secondary state lives in ESI rather than EAX, both dead state stores share a slot, and the existing data getter expands at its call site.
// MiniMax E (11-20): no new form, no lower score (376): the top block still reads the session state into ESI and compares ESI where retail loads it into EAX and compares EAX, and retail's out-of-line call to 0x5b080 for the session data is expanded at the call site in this build, so the two paths diverge from the first difference at 0x6b on.
// Round 127 (m3 lane 10; fast, kept form confirmed plain with 0x706f0 and 0x5b080 matched): the property value cleared by
// memset, as the members-ready arm already clears it, 387 -> 376 (kept: retail's seven zero stores are all `mov [..], ecx`
// from one zero register, where `= {0}` stored the first member as an immediate; 1589 bytes, retail's length; aligned 115 ->
// 113). On it: that clear declared ahead of the player-count test, where retail's stores sit, 376 (aligned 111; a declaration
// move, not kept); `= {0}` there 402. On 387: the elapsed-time read before the data getter 397; the two missing-input tests as
// one `||` 412 (again); on 376 the members-ready arm through the existing kind-4 setter (0x59ab0) 437 (1565 bytes: it
// stays a call here, where retail expands its six zero stores and kind store). Left: 0x5b080 expanded at the top where retail calls it, the second live-state test called where
// retail expands it, and the `(deadline - elapsed) / 1000` block placed after the members-ready test.
// Round 199 (m3 lane 5, fast): the data getter called only when the surface lookup succeeded 428 (1573 bytes; the getter stays
// inlined, so a natural test ahead of it is not enough); the getter called before 0x192e60 429 (diagnostic); the two
// missing-input tests as one `||` 412 (re-measured); the deadline sum with the record's field first 387 and the transition
// flag declared before the reset flag 387 (both the same code).
// Earlier 387 (was 426).
// MiniMax I (11-17): no new form, no lower score (387): retail calls 0x5b080 out of line where this build inlines it (that body lives in another file), keeps the second session state in EAX against our ESI, and writes the two dead state stores to +0x20 and +0x18 where this build shares one slot, so the second dispatch block's value store lands before the pops here and after them in retail and every later branch target differs; the frame is retail's 0x3e4 but the body is 8 bytes longer.
// MiniMax B (11-03): no new form, no lower score. The frame stays 0x3e8 against retail's 0x3e4 and the
// state and result bytes keep their homes; retail still calls 0x5b080 out of line at this site, so the
// remaining gap needs a noinline on the existing getter, whose declaration is in a header this lane
// may not edit.
// MiniMax D (11-05): the transition flag as a bool makes our frame 0x3e4 (retail's) and moves the first
// difference to +0x27, but the result byte home stays at 0x0e against retail's 0x0f: 429; the balance flag
// as a bool gives 420, a gain under 8. No lower score.
// MiniMax E (11-06), not kept: dropping the record's field 0x35c (record 0x360 bytes, frame retail's
// 0x3e4) with the balance flag as a bool gives 416 (from 426), but field_360 then sits at 0x35c while
// retail reads the record at +0x358 (0x718f7) and +0x360 (0x7196d), 8 bytes apart, so the field stays.
// Retail keeps three byte flags in the first three bytes of its frame (the ready byte, the reset byte and
// the result byte); the reset flag as a byte shrinks our frame to 0x3e0 and gives 445, and the record
// field 0x35c with a byte flag (441) and the mode-7 arm split into two ifs on that form (427) are worse.
// Earlier, at 426 (was 439): the two session-state tests now call the existing c_class_58d20::function_058d20
// (0x58d20), which gives retail's dead state stores; 1593 bytes against 1589, frame 0x3e8 versus 0x3e4, both
// dead stores share one slot (retail 0x20/0x18), and 0x5b080 is still inlined here.
// Earlier at 439: retail length; frame 0x3e8 versus 0x3e4, result byte and secondary-state/getter homes remain.
// Earlier: retail length; frame 0x3e8/0x3e4, result byte and getter/readiness handling differ.
// Round 30 (lane D): the permuter found no better form, so the body is unchanged. What still differs:
// retail calls 0x5b080 where this body expands it and expands the elapsed-time helpers 0x75870/0x75890
// where this body calls them, retail's frame is 0x3e4 against our 0x3e8, and the result byte and the
// getter/readiness handling are still the ones the rows below describe.
// Earlier at 439: retail length; frame 0x3e8/0x3e4, result byte and getter/readiness handling differ.
// retail length; frame 0x3e8 versus 0x3e4, result byte and secondary-state/getter homes remain.
// Earlier: retail length; frame 0x3e8/0x3e4, result byte and getter/readiness handling differ.
// Retail stores the tested session state to a dead stack slot before each early exit (the idiom
// 0x706f0 and 0x5c490 reproduce only with volatile locals), so every later row is shifted in the
// lockstep compare. Round 152, nested rewrite without gotos (existing value getter, live-state
// helper, ready = player match then cleared by each failing test, deadline block skipped on the
// success path): calling the /Ob1 time helpers 512; with file-local time copies and a noinline
// data getter 468 (frame, prologue and entry registers now retail's; 353 of 463 retail rows align
// against 268 here); mode-7 arm before a re-tested guard 470; owner progress pointer first 492;
// force-inline time copies 468. All restored.
// Refreshed first balance inputs 454; fallback balance inputs 466; both phases 513;
// native state-value getter 449; final transition-result union 449.
// frame 0x3e8 versus 0x3e4, result-byte home and getter boundary differ;
// output-scalar lifetime 449; type/first-state/second-state scopes 449; inline depth one 449; the five
// settings read into one-use locals first 443 (not kept: the locals only fix the argument order).
// Existing property setter 475; selected value result 451; unsigned reset/balance 449/449;
// balance test outcomes 449; readiness at outcome 450; reset at outcome 481; unsigned found count 449.
// Ratings count, group-size cursor, player-rating cursor, combined ratings inputs, readiness-output
// lifetime, native identifier, paired outputs and combined inputs/outputs all 449.
// player scan while 449; assignment while 449; paired counted whiles 449; capacity admission scopes 449; roster
// admission stages 449; countdown expression homes 449; valid input work scope 449; future deadline first 449.
// Native producer ratings type 449; signed reset/balance/both decision bytes 464/461/483; signed
// transition/advance bytes 468/449; native property clear 454; native ratings plus reset byte 464.
// All forms restored; frame 0x3e8 versus 0x3e4, secondary-state/getter boundary and result home
// remain.
// Complemented final/reset/both decisions 489/467/489; waiting transition decision 439 kept;
// with complemented final/reset/both 492/469/498; complemented balance 446, restored.
// On the waiting transition graph: reset bool/byte 469/469, short/word 442/442;
// balance bool/byte 458/458; paired bool/byte 476/476. All eight widths restored.
// Complementary waiting carrier signed byte/byte 439/439, short/word 450/450, long/dword 454/454; paired
// waiting/final short 450, paired long 443. All restored.
// Round 187 advance result carried through roster/count/member-readiness test outcomes,
// each nonempty combination 459; full combination with native reset byte 465.
// Exact-match-only decision forms; all restored to the complementary waiting graph.
// Existing lookup/ratings/transition inline declarations, all three pairs and all three
// 439 each; all three noinline declarations 439. Original declarations and body restored.
// Consistent live primary/secondary/both/owner receivers 462/463/468/470; primary,
// secondary or both with live owner 461/456/466; all with direct state tests 466.
// All restored; three combined forms report reduced-image callee caveats.
// retail length; frame 1000 versus 996, result byte home and second state/getter
// handling differ. Retail calls 0x5b080 (ours expands it), expands the elapsed-time helpers 0x75870/
// 0x75890 (the start time is loaded before the clock is read), stores each session state to the stack
// before the early exits, and keeps a ready byte at [esp+0x11] (from the player match, cleared by each
// failed check, later from 0x72140) and the reset flag as a byte at [esp+0x12].
// Refreshed first balance inputs 454; fallback balance inputs 466; both phases 513; native state-value
// getter 449; final transition-result union 449; output-scalar lifetime 449; type/first-state/
// second-state scopes 449; inline depth one 449; the five settings read into one-use locals first 443
// (not kept: the locals only fix the argument order); existing property setter 475; selected value
// result 451; unsigned reset/balance 449/449; balance test outcomes 449; readiness at outcome 450;
// reset at outcome 481; unsigned found count 449; ratings count, group-size cursor, player-rating
// cursor, combined ratings inputs, readiness-output lifetime, native identifier, paired outputs and
// combined inputs/outputs all 449; player scan while 449; assignment while 449; paired counted whiles
// 449; capacity admission scopes 449; roster admission stages 449; countdown expression homes 449;
// valid input work scope 449; future deadline first 449; native producer ratings type 449; signed
// reset/balance/both decision bytes 464/461/483; signed transition/advance bytes 468/449; native
// property clear 454; native ratings plus reset byte 464; complemented final/reset/both decisions
// 489/467/489; waiting transition decision 439 kept; with complemented final/reset/both 492/469/498;
// complemented balance 446; on the waiting transition graph reset bool/byte 469/469, short/word
// 442/442, balance bool/byte 458/458, paired bool/byte 476/476; complementary waiting carrier signed
// byte/byte 439/439, short/word 450/450, long/dword 454/454; paired waiting/final short 450, paired
// long 443.
// Round 93: noinline class declaration of 0x5b080 467 (frame 0x3e4; entry registers move); the state
// tests as switches 470 (range compares); the three time reads through file-local inline copies of
// 0x75870/0x75890 (as network_session_membership.cpp has them) 448 (start time loaded first, as
// retail); those with the noinline getter 486 (entry registers and frame now retail's, 1549 bytes);
// plus the reset flag as bool 495.
// Round 190: existing time helpers at first elapsed/growth stamp/both 494/494/508;
// second elapsed/first-and-second/growth-and-second/all 496/503/510/520;
// all with private force-inline declarations 520. Original timing expressions and declarations restored.
// Round 97: the existing value getter for the session index 439; noinline getter 467; with a
// file-local time-since helper 486 (1549 bytes: retail also clears a ready byte in every failed
// check); a ready byte from the player-match chain, cleared in each failure arm and set from
// 0x72140, 448 (1580 bytes); that with the noinline getter and time-since helper 461 (1573 bytes,
// frame, entry and failure stores now retail's; left: the property value and both flag bytes
// cleared before the player-count branch, a separate mode-7 exit per missing pointer).
// Round 369: ready/getter interaction 504; byte reset 511; early property 502; property/reset 511; separate missing-input exits 488, with reset/property/both 493/501/493. Match-only carrier forms, header and body restored.
// Round 235: ratings/assignment/admission consumption scopes, all seven combinations 439 each; readiness-output consumption scope 439.
// Round 201: signed/unsigned outstanding roster counts 463/463; missing counts 447/447;
// direct lookup-result accumulation 469/469; bool/byte all-found results 443/443 (exact-only).
// Original complete lookup count and signed zero/negative admission restored.
// Round 226: Property/balance defaults before count observation 457/439; both 457; each/both
// with Boolean reset 472/469/472; property with Boolean balance 462; all with both Booleans 479. All restored.
// Round 409: roster count at every use 439; actual identity-end traversal with captured/live count
// 450/450; those three with the shared live-state predicate 484/480/480; field-count/end
// traversal with native long final result 444/468. Original complete body restored.
// Round 189: plain strict/fallback balance loop, long ordinal with short/bool/long/byte
// result 580/591/588/591; short ordinal with those four results 580 each. Original
// attempts restored; the rolled loop shortens away from retail and leaves the frame excess.
// Round 214: final canonical 0/1 result storage on the complementary waiting graph:
// signed-byte/byte 465 each; short/word 449 each; int/unsigned-int/long/dword 444 each.
// Original bool result restored; frame 0x3e8/0x3e4, result/state homes and getter boundary remain.
// Round 431: Final result from unchanged transition/reset tests, bool/byte/short/long carriers,
// combined tail then per-phase publication: 449/455/484/480/441/461/476/471. Original conditional true
// stores, result carrier and complete executable body restored.
// Round 441: Deadline expiry owns guard/reset result; bool expiry with long/bool/short/byte reset 469/450/469/450; long expiry 463/447/463/447. Long expiry plus byte/bool reset recovers frame 0x3e4 but regresses; all original computations and body restored.
// Round 449: primary/secondary/both entry states read at each equality
// use 439 each; with secondary receiver declared after first guard 457
// each; primary/both live states with conditional index producer 467 each.
// Original snapshots, receiver lifetime and index producer restored; frame,
// dead state stores and getter boundary remain.
// Round 247: distinct strict/fallback imbalance outputs with phase/entry cost and
// readiness storage, 439/439/439/439; the same four with identifier storage at entry
// 442/442/442/442. Original shared output, declarations and entire body restored.
// Round 259: persistent settings across all four solver uses: team count, capacity, party
// flag, minimum, maximum, capacity pair, party triple and all five,
// 467/474/451/455/455/499/472/455. Original queries, receivers and full body restored.
// Round 478: complete strict solver predicate with short/bool/byte/long result
// 455/458/458/457; both strict and fallback predicates 458/458/458/458.
// All original producers and body restored; frame 0x3e8 versus 0x3e4, state/result homes and getter boundary remain.
// Round 53 (m3 lane 1; kept: the three clock reads through the existing header time_now() and the
// variant index through the existing get_value_49c8(), byte-identical 439, in place of their bodies
// written out): the property value cleared before the player-count test 457 (1577 bytes); the first
// start time read into a local before the clock 439 (aligned diff 155 from 162: retail's load order;
// one-use, not kept); the reset flag as bool 469 (frame 0x3e4). Retail's 0x5b080 call is why ours
// keeps the session state in ESI after the getter call (the inlined body re-tests it).
// Round 478: complete strict solver predicate with short/bool/byte/long result
// 455/458/458/457; both strict and fallback predicates 458/458/458/458.
// All original producers and body restored; frame 0x3e8 versus 0x3e4, state/result homes and getter boundary remain.
// Round 259: Entry uninitialized reset/waiting/balance storage, seven subsets, then all with Boolean reset
// 439/439/439/439/439/439/439/469. Original body and producer sites restored.
// DH round 264: On the complementary waiting graph, native producer record/existing kind-four setter/
// both/native long balance/record-balance/setter-balance/all/all with initial memset
// 439/477/477/454/454/477/477/486. Original record, property construction, short balance
// and complete body restored; frame/result/state/getter homes remain.
// Round 282: Boolean reset with result/completed, reset/reset_required and
// transition_pending/waiting name combinations, eight at 469/1562. Frame 0x3e4 agrees
// but result remains at +0xe; original long reset, names and entire body restored.
// Round 283: positive type/primary-state/secondary-state admission gates, all seven subsets, each 439;
// all gates with delayed secondary receiver 457. Original complementary waiting graph, receivers and
// whole body restored; frame, state stores and getter boundary remain.
// Round 478: complete strict solver predicate with short/bool/byte/long result
// 455/458/458/457; both strict and fallback predicates 458/458/458/458.
// All original producers and body restored; frame 0x3e8 versus 0x3e4, state/result homes and getter boundary remain.
// Round 221: coordinated byte return with Boolean/native-byte final storage 439/439; with Boolean reset
// 469/469. Signed-byte return on those four graphs 439/439/469/469. Every native return declaration
// loses matched dispatcher 0x706f0 (123) and is rejected. Boolean reset recovers frame 0x3e4 but
// shortens to 1562/1589; result remains at +0xe versus +0xf. Original Boolean interface, caller
// declaration, long reset, short balance, waiting decision and whole body restored; frame/state stores
// and getter boundary remain.
// Round 217: actual assignment output cursor, long/int/short/word ordinal at phase/entry scope,
// 441/441/443/443/441/441/443/443. Original indexed producer and complete body restored.
// Round 259: Entry uninitialized reset/waiting/balance storage, seven subsets, then all with Boolean reset
// 439/439/439/439/439/439/439/469. Original body and producer sites restored.
// DH round 264: On the complementary waiting graph, native producer record/existing kind-four setter/
// both/native long balance/record-balance/setter-balance/all/all with initial memset
// 439/477/477/454/454/477/477/486. Original record, property construction, short balance
// and complete body restored; frame/result/state/getter homes remain.
// Round 304: false result after receivers/type/primary/secondary admission, with explicit early
// false outcomes: 441/446/470/470; with Boolean reset 471/449/484/484 (frame 0x3e4). Original
// result default, long reset and complete body restored; result/state homes and getter boundary remain.
// DL224: Coordinated inline count/team balancer and player-lookup declarations in seven subsets
// 439 each; all three with the capacity getter 439. All checked user scores agree; every original
// declaration and body restored. Frame, dead state stores, result-byte home and data-getter
// boundary remain.
// Round 241: Shared long balance-output scratch with completed roster count/deadline/final deadline,
// singles/pairs/all 439/441/439/441/439/441/441; all with first elapsed result 441.
// Original separate scalar phases and complete body restored; frame and result/state/getter homes remain.
// Round 120 (fast): a separate local for the second session state 439 (same code); the existing
// session_state_is_live() at both live-state tests 484 (1554 bytes); the missing variant/data tests as
// two ifs (retail repeats the mode-7 arm) 445 (1590 bytes); retail's positive transition flag (`transition =
// function_72140(arg_0)`, retail stores AL to its byte home) 449 (1578 bytes, LCS-aligned 199 -> 192); with
// a bool reset flag 464 (1568 bytes, frame 0x3e4 agrees, aligned 184; result byte still +0xe against +0xf).
// Retail's byte homes: transition +0x11, reset +0x12, result +0x13 (after four pushes). Retail also calls
// get_data_4a00 (0x5b080, its only out-of-line call site; 0x7e210 and network_session_client.cpp inline it)
// where ours inlines it. Restored.
// Round 40 (m3 lane 2, fast; all restored; BLOCKED-BY 0x5b080: retail calls it at this site only, ours inlines it and keeps the state in ESI, and
// per-site inlining has no source lever without a new noinline). A rewrite from retail's flow (a ready flag from the player match, cleared in each
// failure, set from 0x72140; the mode-7 arms; flags single-exit): fresh opening 473 (1574 bytes, aligned 241); this body's opening 445 (1589, aligned 242,
// arg_0 in EBX where retail has EBP); declarations swapped 445. Grid on it (fast), in order of arms separate/merged, ready bool/long, reset bool/long,
// the 0x3c pointer early/late, the property value early/late, kind four by memset/existing setter:
// 445/482/441/482/443/487/446/483/451/473/446/473/454/481/454/481
// 460/500/460/500/469/510/462/502/441/479/440/478/454/497/447/487
// 458/489/458/489/458/490/463/494/433/464/445/474/463/493/453/484
// 474/503/475/506/487/513/463/498/470/494/470/500/478/503/469/507
// Best 433 (merged arms, bool ready, long reset, 1589 bytes, aligned 239): six points, and its ready flag is set in failure arms and tested later, so not kept.
// Merged arms with both bools 458 give retail's frame 0x3e4 and EBP with aligned 202 (1573 bytes). Long ready with separate arms 460, aligned 204 (1571).
// Round 467: Shared signed entry-state/balance-output workspace with entry declaration,
// Boolean reset and early property default subsets: 441/441/466/466/455/455/467/467.
// Secondary-state spill appears, but frame grows to 0x3ec; original workspace/body restored.
// M304: Roster bound/matched-count/ordinal descriptive name combinations, eight at 439/1589.
// Original scalar identities and body restored; frame, result/state homes and getter boundary remain.
// Round 204 (fast, on the 426 form): the missing variant/data tests as two ifs 442 (1605 bytes); positive
// transition flag with a bool reset 430 (1576 bytes, frame 0x3e4 agrees), with the long reset 425 (-1, not kept);
// the existing function_75890 for both elapsed times 481 (called out of line, 1542 bytes); result/transition renamed
// so the result byte sorts higher 426 (same code). Before it: a volatile copy of the state in each early-exit
// arm 426, a file-local inline state helper 426 (same code as the kept call).
// Round 58 (lane 14, fast; aligned counts in brackets, this body [200]): a test that folds away ahead of the data getter
// (`if (local_2)`, likewise on local_0, local_1 or arg_0) keeps 0x5b080 out of line as retail: 440 [199], so the getter is not a hard blocker,
// but the test is always true and is match-only. Plain nesting does not do it: the opening's arms as else 426, else if 426, type test too 426.
// On the test: positive ready flag cleared in each failure arm 445 [184]; with a bool reset 487 [212]; with the property value zeroed before
// the player-count test 487 [211]; with the mode-7 arms apart 454 [152] (1545 bytes). Left on that form: session_b held in EBX where retail
// spills it and uses EBX for the owner, ESI for scratch. Restored.
// Round 402: Actual returned entry-state admissions, independent/sequential bool/byte/short/long outcomes at unchanged call boundaries.
// Scores 426/426/426/426/426/426/426/426. NOT kept: unmatched outcome forms; original complete body restored.
// J260: Direct state/mode/both reset results, long 460/457/425 and Boolean 421/473/419; accumulated long/Boolean 429/424. Complete Boolean results reach 419, frame 0x3e4, 1590 bytes, first +0x27. NOT kept: seven-point gain below eight. On that new graph, seven flag-name subsets tie 419; false default after receivers 421.
// NOT kept: no eligible native repair; opening executable source restored. Return byte +0xe versus +0xf, secondary-state and getter boundary remain; original defaults, fields, clocks, calls and whole body restored.
// Round 398: Final result produced by primary/secondary admission, bool/byte/short/long:
// 470/484/468/469/475/477/469/447. NOT kept: result/admission coupling does not match; original
// final result, method-call boundaries and complete body restored.
// MiniMax D (11-17): no new form, no lower score (387, was 387); retail's out-of-line 0x5b080 data
// getter, its second session state in EAX against our ESI, the two dead state stores at +0x20 and
// +0x18 and the call at 0x71ac2 remain.
// Earlier 402 (was 426, fast build; 1589 bytes, retail length; first difference +0x6c). b6P walk of the
// whole body against retail, block by block, found one behaviour difference and four structure points:
// - BEHAVIOUR (fixed, score 426 unchanged): the call to 0x71ff0 passed the ratings record plus 4. Retail
//   passes the record itself (0x71cb6 lea ecx,[esp+0x94] after one push is the record base, the same base
//   0x718dd gives 0x7e210); 0x71ff0 reads count at +0xc and the identity rows at +0x14, and the record's
//   own count is field_c (0x71b57, 0x71c97), so +4 made it read the wrong count and shifted every row.
// - Retail's ready byte [esp+0x11] is the 0x72140 result (0x71b14) and is stored at each failing test
//   (0x71964 the match result, then 0x71978, 0x71996, 0x719df, 0x71a24, 0x71a4b, 0x71a63); the draft kept
//   the inverse flag and no stores. Now `transition` is assigned at each of those tests; with the reset flag
//   a bool this is 419 against 426, an evaluation-order and structure change, not a behaviour change.
// - The balance flag is a bool (retail keeps no flag: it tests AL straight after 0x91fc0 at 0x71bc3 and
//   0x71c65), not a short: 420 against 426.
//   The old `short` was a score-only type; the same note recorded 'bool 420' as no gain.
// - The two live-state tests call the existing session_state_is_live() (include/unknown_058dd0.h, already
//   included here; first use in this file): 412 against 419 written out. The call at 0x71ac2 stays out of
//   line here while retail expands it; the one at 0x71a8e is inlined.
// - Retail tests !surface (0x718a9) and !data (0x718c2) separately and repeats the mode-7 arm (0x718b1,
//   0x718c8) rather than one `||`: separate ifs give 402 against 412.
// Retail quirk, not reproducible as a fix: the late result byte [esp+0x13] is written only at 0x718bb, 0x718d2
// and 0x71d18 and read at 0x71d54, so a pass that sets neither mode 7 nor the transition returns an unset byte
// (the draft's `local_3 = false` start value is a separate byte [esp+0xf], 0x71754). The same split shows in our
// build at the previous base. Still different: frame 0x3e4 agrees now but retail calls 0x5b080 (0x717fa) where ours
// inlines get_data_4a00, the two dead state stores (retail 0x71780/0x717c1 at +0x20/+0x18, ours share one slot),
// local_14's seven zero stores sit before the player-count test in retail (0x71849-0x71861; declaring it earlier
// changes nothing), and the call at 0x71ac2. Tried and kept out: nested else-if chain instead of gotos 402 (same
// code); start time read into a local before the clock 420 (before these changes, unchanged); reset flag declared
// after the ready flag 402; long reset flag 427 against bool 419 (before the helper); the 0x75870/0x75890 helpers (earlier rounds)
// 468-512.
// m3 lane 1 r115 (fast with 0x72140, 0x71ff0, 0x71e00, all MATCH; control 387, the fast check warns that callee 0x7e210
// builds differently in its image): a `static __forceinline` redeclaration of the header's live-state test (retail expands
// it at both sites, ours calls the copy twice) 426 (1602 B): both sites expand but 0x5b080 stays inlined at the top.
// Diagnostic, not kept (a private copy of 0x75890): both elapsed times through an inline copy of 0x75890's body 419 (1597 B:
// each start field is then read ahead of the clock as in retail), with the redeclaration too 427 (1602 B); 0x5b080 stays
// inlined in every form, so its call in retail is not explained by the size of the other expansions. BLOCKED-BY 0x75890
// for the two elapsed reads: its file is /Ob1, which LTCG never expands from.
// Captured growth count/roster bound/growth timestamp join, seven nonempty subsets, then all with signed count: 387/402/432/402/432/433/433/433.
// NOT kept: count capture ties. The shared roster bound reaches 1589 bytes at 402, and the timestamp join grows to 1605 bytes.
// Original executable body restored.
// m3 lane 14 r108 (fast with 0x72140, 0x71ff0, 0x71e00, 0x5b060, 0x5b080, all MATCH; control 387 at 1597 B, 191 aligned rows by sequence alignment
// with addresses masked). Retail's block order: the mode-3 block whole right after the fourth test (0x71913, its own flag store and jmp); every failing
// chain arm stores the ready byte and jumps to the not-ready block (0x71a8e, or 0x71a87 where EBP is restored first), which sits mid-function after the
// members-ready arm; the balance-failure arm (0x71c69) falls into the timeout (0x71c7a); the identity loop and the 0x71ff0 call sit between the timeout's
// two arms. Tried: the two label blocks moved into the arms where retail lays them out 387 (same code: the compiler sinks a block that ends in a goto to
// the gap ahead of its target); the whole body as nested if/else with the timeout under `if (!transition)` 382 (1610 B, aligned 208: the not-ready
// block stays mid-function, but the guard costs a run-time test retail lacks and pulls the timeout up after it; five points, longer and further by
// alignment, not kept); nested chain, `if (!transition) {not ready} else {success}` and the timeout reached by fall-through with one goto past it to the
// mode-12 call 416 (1599 B, aligned 182: retail's block order for all four points above, but arg_0 takes EBX and the owner EBP at entry, the reverse
// of retail, and the kind-3 arm takes the place ahead of the not-ready block that retail gives the members-ready arm); that with the chain flat (jumps
// to the not-ready test) 416 (same code); with the reject block as if/else 425 (1597 B, aligned 194); with the original goto tail 416 (same code);
// with the mode-3 block back ahead of the timeout 416 (same code); with the split's arms swapped, success first 406 (1589 B, retail's length, registers
// as retail, aligned 189: the not-ready block goes back to the end). The real 0x58d70 in place of the header's live-state copy at both sites, on this
// body 387 (same code: both sites call it out of line; retail expands both and calls 0x5b080). Diagnostic, reverted: the third form with the live test
// forced inline 439 (1613 B, aligned 172, entry registers still reversed). So retail's source has the structured not-ready/success split; what is
// missing is the form that keeps arg_0 in EBP at entry with it (the swapped-arm form shows the arm order moves that choice).
// Variant-gated getter 428, getter at first data test 426, after both elapsed reads 424,
// between variant key and lookup 429, before both 426, after first elapsed read 397,
// variant gate with merged missing-input arm 428, variant gate after first elapsed read 457.
// NOT kept: the variant gate restores the getter call at a different position and raises the score.
// M3 lane 9 r144 (fast with 0x5b080/0x72140/0x71ff0/0x71e00, control 387, aligned 191): one-object /GL screens give the
// smallest inline threshold that expands the data getter 0x5b080 at each site: 0x6d380 9, 0x7e210 18, 0x6e720 23, here 50.
// Retail expands the first three and calls it here, so any link threshold from 23 to 49 reproduces all four; ours expands
// it here too (the link's threshold comes from the ballast object: /d2inlT40 or 20 on 0x5b080's file, or 40 on this file,
// changes nothing, diagnostic). BLOCKED-BY the build's inline calibration, as for 0x25d740. Trials: the three opening
// exits as `return local_3;` 449 (1578 bytes, the result byte folds); the getter through the owner's session pointer 400
// (1589 bytes, aligned 215); the two missing-input tests as one `||` 412; the second and third exits as an else-if chain
// around the body 387 (same code); the +0x3c pointer read before the clock 377 (1589 bytes but aligned 214, and retail
// reads it after the clock: a positional gain only).
// M3 lane 11 r128 (fast with 0x72140/0x71ff0/0x71e00/0x5b060/0x5b080, all MATCH; control 376 at 1589 B, aligned 190 by a
// sequence-aligned diff, 113 with registers masked): the +0x3c pointer read ahead of the first elapsed time 419 (aligned
// 213); the data pointer named and then read through a `byte *const &` 376 (same code); the surface description the same
// way 376 (same code); the second missing-input test as an `else if` 376 (same code); the second session pointer declared
// after the type test 437 (aligned 203); the +0x3c pointer declared at its first test 427 (aligned 209). Still BLOCKED-BY
// the build's inline calibration for 0x5b080 (expanded here, called in retail) and by 0x75890 for the two elapsed reads.
// M3 lane 13 r119 (fast with 0x706f0, 0x5b080 and 0x75890; control 376, aligned 190): retail expands 0x75890 for both
// elapsed times (the field is loaded before the clock: `mov esi, [ebp + 0xa68]` ahead of the time read, as a call
// argument is); its file is /Ob1, so it stays a call: through an `inline` or `__forceinline` declaration in this file 474
// each (1551 B, still called). Diagnostic only, a file-local copy of 0x75890 expanded at both sites 413 (aligned 181, retail's
// load order; a hand copy of an existing function, not kept). The existing kind-4 setter (0x59ab0, a contributor's /Ob1 file)
// through an `inline` or `__forceinline` declaration 437/437 (still called; aligned 170). The kind-3 arm clearing the flag
// after the setter call 444 (1557 B). Leads: `inline` on 0x75890's definition (its file was on another lane's list this
// round); 0x5b080's expansion here is the link's inline calibration (BLOCKED-BY 0x5b080 calibration).
// Round 438: The secondary state still takes ESI and the data getter still expands. Existing record layouts and the roster and progress views were tried.
// Read candidate count and identities through the actual roster record 376.
// Use the matchmaking state storage members for the count and timer 376.
// Read the timeout base through the existing hopper record 376.
// Use the existing session owner view for both sessions and the progress pointer 376.
// Use the actual progress record for the stage and attempt count 376.
// Read both components of the final deadline through their declared records 376.
// Use the actual owner and progress record layouts together 376.
// Use the roster, owner, progress, hopper and state record forms together 376.
// NOT kept: All eight record forms tie at 376 and 1,589 bytes. The reduced preview agrees with the full score and extent and reports six unresolved global references. The secondary state stays in ESI and the data getter still expands.
// M3 lane 14 r125 (fast with 0x706f0, 0x5b080 and 0x75890, all MATCH; control 376, aligned 190): round 119's lead tried,
// `inline` on 0x75890's own definition (its /Ob1 file) with both elapsed times written as calls to it: it expands here as
// retail (start field loaded ahead of the clock) 413 (1589 B, aligned 181); with the property-value clear ahead of the
// player-count test as well 376 (aligned 184), the clear ahead of the first elapsed time instead 376 (aligned 202); only the
// first elapsed time through it 376 (aligned 190, the base's code), only the second 376 (aligned 185). 0x5b080 stays
// expanded in every form, so the secondary state keeps ESI and the zero register stays EAX (retail ECX, re-zeroed after
// the clock for the two missing-input compares). Both files restored; still BLOCKED-BY 0x5b080's inline calibration.
// M3 lane 12 r154 (fast with 0x72140/0x71ff0/0x71e00/0x5b080/0x706f0, all MATCH each time; control 376, aligned 331 equal):
// the second session as a `const &` to the owner's field 473 (1616 B); the data getter's result and the surface lookup's
// result each bound by `const &` 376/376 (same code); a second session local re-read from the owner for the data getter's
// call 400 (the getter still expands); the first session as a `const &` 461 (1595 B).
// M3 lane 3 r277 (fast with 0x5b080, 0x75890 and 0x192e60; control 376): `inline` on 0x75890's definition 376 here (the clock
// read is written out) but matched 0x776a0 in 0x75890's own file then expands it (102, 680 B), so that lead is closed; with
// both elapsed times through 0x75890 as well 413; the data getter called ahead of the 0x49c8 getter and 0x192e60 444
// (1573 B); the two missing-input tests merged into one `||` 412 (1594 B); the data getter declared at its own test 425.
// The state register follows 0x5b080's expansion: expanded, its state test is CSE'd with the earlier inlined state
// tests across the 0x192e60 call (ESI); retail calls 0x5b080, so its state dies in EAX. BLOCKED-BY 0x5b080 calibration.
// M3 lane 13 r130 (fast with 0x5b080/0x706f0/0x72140/0x71ff0/0x71e00, all MATCH; control 376). Kept: the three early
// exits as if / else if / else in place of `goto finished` (the same code, 376; three gotos and the label gone). On it:
// only the second-session exit as if/else 376 (same code); the property value cleared ahead of the player-count test
// 376. The data getter's expansion follows the estimated frequency of its call site, not a per-caller count:
// (diagnostic) 1, 2, 4 and 8 more expansions of the value getter ahead of it 464/504/629/808 and it still expands,
// while one more conditional level keeps it a call: called only when the surface lookup succeeded 429 (1565 B), as a
// ternary on the lookup 427 (1573 B), read inside the second missing-input test 425 (1589 B, retail's length);
// (diagnostics) the last arm under a test of the still-false result, or under a repeat of the type test, 503 (1525 B:
// other expansions in the arm become calls too), the getter alone under that folded result test 452 (1565 B);
// (diagnostic, flags) the file without /Ob1 376 (same code). Retail calls the getter unconditionally right after
// 0x192e60, so its source has one more two-way split ahead of that point than this body, and no form here supplies one
// without emitting a test or repeating one. Still BLOCKED-BY 0x5b080's call-site calibration.
// M3 lane 1 r138 (fast with 0x72140/0x71ff0/0x71e00/0x5b080/0x706f0, all MATCH; control 376): 0x5b080's own body respelled
// (its file is machine 3's) to move its inline cost here, nested `if (state > 2) { if (state <= 8) ...` 376, a state local
// with one three-part test 376 (both the same code; 0x5b080, 0x6d380 matched, 0x6e720 22 and 0x7e210 871 unchanged); the
// members-ready live test as `!session_state_is_live(local_2) || !local_2->flag49e8` 376 (same code); the property value
// as `= {0}` in place of the memset 387 (1597 B); the not-ready block's live test as two nested ifs 376 (same code). All
// restored; still BLOCKED-BY 0x5b080 calibration.
// M3 lane 13 r132 (fast with 0x5b080, MATCH each time; control 376). The data getter stays expanded in every form:
// the whole last arm as a file-local forced-inline function taking the state, the owner and both sessions 495 (1629 B);
// the last arm ending in its own `return` of the result 434 (1589 B); the type test as a one-case switch 376 (same
// code); the value getter written at the lookup and again at the 0x71ff0 call, no local, 418 (1584 B); the data getter
// read after the first elapsed time and the progress pointer 417 (1581 B).
// Measured law for the getter's expansion (one-object link of this file with the getter's file, build/r132/cost717.py:
// the smallest inline threshold that expands it, against the build's 81): 18 as the function's first statement, 22
// under the type test, 31 in the first live-state arm, 50 in the second arm or in the last arm (this body), 86 under
// one more `if`, about 13.5 + 4.5 * 2^depth. Depth is the count of enclosing `if`, `switch` and `?:` constructs as
// written, also when the compiler folds their test (`if (true)`, `true ? x : NULL`, `switch (0)`, `if (local_2)` all
// 86 with no code of their own); a bare block, `else { if` for `else if`, a `for (;;)` with a break and an `&&` leave
// it at 50, removing or folding the type test or either live-state test leaves it at 50, statements before the call
// in the same arm leave it at 50, and a `do ... while (false)` around the call lowers it to 15. So retail's source has
// the getter call (or the whole last arm) under four conditional constructs where this body has three, and the fourth
// one emits no test. No natural candidate found: a fourth test that is always true where it stands is the steering
// form round 58 measured (`if (local_2)`, 440 then). Still BLOCKED-BY 0x5b080's call-site depth.
// M3 lane 1 r144 (single-address fast, control 376): a byte scan of retail finds one call of 0x5b080 in the whole
// image, here at 0x717fa (its three other users expand it), so the getter is out of line in retail for this site only.
// The data getter called through `local_0->session_b` 400; through a `c_class_58d20 *const &` binding of the second
// session 376 (same code); the main arm under a positive live test with the mode-14 arm last 376 (same code); the
// getter called after the elapsed time and the owner field reads 417 (1581 B); the type test as an early return 457
// (1594 B). Diagnostic (reverted, a folded test): the getter call inside `true ? ... : NULL` keeps it out of line as
// in retail but scores 452 (1565 B: the frame, the entry registers and the dead state stores all move), so the rest
// of the body fits only the expanded getter. Reading: retail's [esp + 0xf] before `push edi` and [esp + 0x13] after it
// are the same result byte, so there is no second, unset result.
// M3 lane 2 r125 (H2M_FAST with 0x5b080/0x706f0, plus 0x6d380/0x6e720 for the getter trial; control 376): the data
// getter's own body as one three-part test with an early return 409 here (0x5b080 itself 13 at 36 B, 0x6e720 126; restored);
// diagnostic, reverted: the getter called through a file-local inline forwarding function 376 (the wrapper and the getter
// both expand); the type test as an early `return` 457 (1594 B); the second live-state test written positively with the
// main work in its arm and the mode-14 exit in the else 376 (same code); the two later live tests through the session's
// own live-test member (`function_058d20()`) 376 (same code). Still BLOCKED-BY 0x5b080's call-site depth.
// M3 lane 15 r126 (h2m fast with 0x5b080, 0x72140, 0x71ff0 and 0x71e00, all MATCH; control 376): the property value
// declared and zeroed ahead of the player-count block (retail stores its seven zero dwords there) 376 (same code); the
// data getter as `local_2 ? local_2->get_data_4a00() : NULL` (a folded null test: the getter is then called as in
// retail) 452 (1565 B: frame 0x3e0, the result byte in BL, the owner in ESI and the second session in EBP where retail
// keeps the result at [esp + 0xf], the state in EBP and the owner in EBX), with the early zeroing as well 447; the data
// getter read ahead of the surface lookup 435 (1573 B); the function's outer bare block removed 376 (same code).
// M3 lane 12 r169 (h2m fast with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH; control 376): the data getter
// as `local_8 ? local_2->get_data_4a00() : NULL` (a real test) 427 (1573 B: the getter is then a call as in retail and the
// state/value block is retail's, but the result byte takes BL and the owner ESI; retail calls the getter with no test
// after the lookup); as `local_9 = NULL; if (local_8) local_9 = ...` 429 (1565 B); the ternary with the `!local_8` exit
// dropped 479 (1533 B); the owner's +0x3c field read before the elapsed time 419; `local_3 = true` ahead of the mode-7
// store in the surface-missing exit 375 (statement swap, 1 point). Still BLOCKED-BY 0x5b080's call-site depth.
// M3 lane 14 r141 (H2M_FAST with 0x5b080/0x706f0/0x72140/0x71ff0/0x71e00, all MATCH each run; control 376, aligned 190):
// the live tests nested positively (`if (live a) { if (!live b) ... else main } else 0x71e00`) 376 (same code); the data
// getter called through `arg_0->owner->session_b` 419; the mode-14 exit as `return true;` 455 (1578 B); the result
// declared after the owner and session locals 379; the data local started NULL and then assigned 376 (same code). The
// getter stays expanded in every form. Still BLOCKED-BY 0x5b080's call-site depth.
// M3 lane 16 r170 (h2m fast with 0x5b080, 0x706f0, 0x72140, 0x71ff0, 0x71e00, all MATCH; control 376): the first elapsed
// time's start field named ahead of the clock 376 (same code: the read sinks past the clock); both start fields named 413
// (the second then loads ahead of its clock as in retail, as the 0x75890-inline forms do); the player count read once into a
// named `dword` for the compare and the store 376 (same code); local_2 declared inside the type test 437 (first +0x16); the
// owner-state test split into an outer state test and an inner timeout test 376 (same code). Still BLOCKED-BY 0x5b080.
// M3 lane 4 r253 (h2m fast with 0x5b080, 0x72140, 0x71ff0, 0x71e00, 0x706f0, plus 0x72330, 0x6daa0 and 0x6dae0 for the
// getter trials, all MATCH unless noted; control 376): the data getter's hand-written expansion in 0x72330 as a call to it
// 376 (0x72330 stays matched); with 0x6daa0's expansion as a call as well 376 (0x6daa0 matched); with 0x6dae0's too 376
// (0x6dae0 134, 268 B), so the number of the getter's call sites does not move its expansion here (all restored); the two
// missing-input exits in the other order 372 (statement order by score, not kept); the surface and data locals declared
// first and assigned after 376 (same code). Still BLOCKED-BY 0x5b080's call-site depth.
// M3 lane 5 r239 (H2M_FAST with 0x5b080, 0x72140, 0x71ff0, 0x71e00 and 0x706f0, all MATCH; control 376). Reading: our
// build also calls the live-state test out of line at both of this body's live tests (session_state_is_live, folded
// with another file's copy), where retail expands it. Diagnostics: a forced-inline file-local copy of the test at both
// sites 431 (1602 B); with the data getter as `true ? ... : NULL` as well 438 (1555 B, stack-masked aligned 185 -> 165,
// the second session state then in EAX as retail); the getter form alone 452 (1565 B). The two tests through the
// existing inline function_058d70 376 (same code: called out of line too), with the getter form 452. Body unchanged;
// still BLOCKED-BY 0x5b080's call-site depth.
// M3 lane 8 r233 (h2m fast with 0x706f0 and 0x5b080, both MATCH unless noted; control 376). Retail calls 0x5b080 out
// of line only at this site (0x6d380, 0x6e720 and 0x7e210 expand it in retail too), so the open point is this site's
// expansion level (round 58's folding test), not the getter's own size: the getter (machine 3's) written with one
// combined condition 376 (same code everywhere); as one conditional return 409 (the getter itself then 13, 36 B); as an
// early `return data4a00;` under the combined test 409 (getter 13), inside the nested tests 409 (getter 13); here, the
// second state test with its arms swapped (`else if (local_2->function_058d20())` with the mode-14 arm last) 376 (same
// code). Body unchanged; the getter restored.
// M3 lane 1 r165 (fast screen with 0x706f0 and 0x5b080, both MATCH; control 376). Aiming at the data getter's call-site
// level (it stays expanded in every form below; retail calls it): the opening written as positive nesting (both
// session-ready tests true around the main arm, the mode-14 and 0x71e00 arms as elses) 376; the validation chain from
// the missing-input exits to the 0x71ff0 call inside `do { ... } while (false);` 376; the first session's ready test held
// in a named bool 376; the second's held in a named bool inside the first test's else arm 376; the type test held in a
// named bool 376 (same code each: a named test does not lower the site's level here); both ready tests named and
// computed ahead of the first branch 455 (+0x13: the second test is then evaluated on the 0x71e00 path too).
// Diagnostic (a test that folds away, not keepable): the getter as `local_2 ? local_2->get_data_4a00() : NULL` keeps it
// out of line as in retail, 452 (1565 B), the listed `true ? ... : NULL` code. Body unchanged; still BLOCKED-BY 0x5b080's
// call-site depth.
// In round 641, the frame agrees. The second state still uses ESI and the getter still expands. Names for the candidate
// receiver 376, both receivers 376, playlist index 376, index and settings 376, settings and roster 376, elapsed times
// 376. Capturing the candidate only after the primary ready check 437; shared ratings and capacity rejection 445.
// The names leave the relevant cells unchanged; the body is restored.
// M3 lane 2 r148 (fast checks with 0x5b080, 0x5b040, 0x58d20, 0x71e00, 0x72140 and 0x706f0, all MATCH each run; control 376
// at 1589 B, aligned 132, 62 with registers and offsets masked; body unchanged). Reading: three link-time expansion choices
// differ, not registers. Retail calls the data getter at the top and expands both live-state tests (after the
// members-ready test and at the not-ready exit); this build expands the getter and calls the header's live-state helper
// at both places. The second state sits in ESI here only because the expanded getter tests it again after the 0x192e60
// call; retail's EAX follows from its call. Forms: the getter diagnostic re-measured 452 (1565 B) with the two live-state
// tests still calls, so the three choices do not share one budget; both live-state tests through the macro spelling
// other session files use 431 (1602 B, retail's rows there, 13 bytes over with the getter still expanded), the first
// only 424 (1597 B), the second only 420 (1594 B); the decision chain with no goto (the transition flag cleared by each
// failing test, each later test guarded by it) 435 (1572 B: the stores of the cleared flag merge into one where retail
// has one per failing test, and the live-state helper is still called, so retail's chain is not that form); the two
// session-state exits as early returns 448 (1578 B). Still BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane GA r7 (fast with 0x5b080/0x5b040/0x58d20/0x71e00/0x72140/0x706f0/0x71ff0, all MATCH; control 376 at 1589/1589 B,
// aligned 304, register-masked 98; 17 real trials). Zero-goto structured rewrite (`bool ok` for the 4 early guards placing
// mode==3 at 0x71913, nested chain, `if (!transition) { not_ready } else { success }`, `if (!transition) { timeout }`):
// success-first 441 (al 261, m 86), not-ready-first 462 (al 253, m 85), + inline `state > 2 && state <= 8` + 6-field kind-4
// clear (no redundant `kind = 0` store) 455 (al 174, m 75), + early `local_14` zeroing ahead of player_count 451 (1620 B,
// **aligned 171, masked 74**: reproduces retail's 0x71913 mode-3 block, mid-function not-ready block, balance-failure
// fall-through into timeout, and identity loop + 0x71ff0 sandwiched between timeout if/else; `arg_0`/`owner` swap EBX/EBP).
// Swapping to `if (ok) { ... } else { mode==3 }` + `goto local_31` + inverted `local_21` test restores entry `EBP`/`EBX` at
// 428 (1577 B, +0x32, al 249, m 84); `if (!ok)` + `goto local_31` + inverted `local_21` 432 (al 248); diagnostics with folded
// `local_2 ? local_2->get_data_4a00() : NULL` on those two 437/460 (1564/1542 B, al 251/230). On 376 base: 6-field kind-4
// clear 409 (m 85), `memset(&local_14.value04, ...)` 407, `bool local_25` dropped 376, `switch (local_1->type)` with default
// 376, narrowed `local_15`/`local_16` 376, shared `expected_count` 376, inline live + 6-field kind-4 + no `local_25` 426
// (m 83), inverted `local_21` 376, early `ok` only 420. Body restored; still BLOCKED-BY 0x5b080 call-site calibration.
// M3 lane GA r12 (fast with 0x5b080, 0x5b040, 0x58d20, 0x71e00, 0x72140, 0x706f0, 0x71ff0, all MATCH; control 376 at
// 1589/1589 B, fr 0x3e4, al 190, mk 113; 16 distinct trials, body unchanged): positive `if (ok)` + not-ready-first +
// inline live + 6-field kind-4 + `goto local_31`: early `local_14` 428 (1577 B, +0x32, al 195, mk 101; header
// `session_state_is_live` produces the exact same 428 code, expanding both sites automatically here unlike on 376), late
// `local_14` 419 (1579 B, +0x32, al 191, mk 100), zero-goto `if (!transition)` timeout 442 (1610 B, al 187), success-first
// with/without `goto local_31` 433/440, `function_058d70` 437 (1563 B, stays a call), early `type != 11` return 457;
// `if (!ok)` + not-ready-first + inline live + 6-field kind-4 + early `local_14` + `goto local_31` 432 (1605 B, al 185, mk
// 83). On 376 base: nested `goto local_29` removal 425 (1599 B), + inline live 447, + 6-field kind-4 434; kind-4 store
// before 6-field clear 409 (1589 B, al 166); `function_75870` alone 473 (1555 B, fr 0x3e0), with `function_75890` 489
// (1535 B); `function_058d70` 376 (same code). 0x5b080 stays expanded in every trial (BLOCKED-BY link inline calibration).
// M3 lane 5 r251 (fast with 0x5b080, plus 0x6d380/0x6e720/0x7e210 for the getter trials, all unchanged; control 376).
// Retail's other callers of the data getter call it at depth 0 (0x6d380, 0x7e210) and depth 2 (0x6e720), so a larger
// getter could explain this site alone being a call; but the getter's own size does not move the site: its live test
// through the existing session_state_is_live 376 (0x5b080 still MATCH), a diagnostic body with three extra named
// locals and the tests split 376 (same code here; 0x7e210 882). Here: the gather-exit live test written flag first 406;
// the host-id test as `!live || !flag` 376 (same code); the transition flag declared ahead of local_12 376 (same code);
// the owner's +0x3c read ahead of the first elapsed time 419. Body unchanged; still BLOCKED-BY 0x5b080's call-site depth.
// M3 lane 12 r196 (fast screen with 0x5b080, 0x706f0, 0x71e00, 0x72140 and 0x71ff0, all MATCH each run; control 376): the
// shared clock helper written with one exit (a result local in an if/else, as the matched session file's own clock helper
// is) 376 (the same code: the start fields still load after the clock); the two flags declared at the else arm's top 379,
// at the function's top 438 (first +0x18); the team array and the ratings record declared ahead of the other locals 376;
// the property value declared beside them with its clear in place 376 (the same code each). Body unchanged; still
// BLOCKED-BY 0x5b080's expansion at this site (the build's inline calibration).
// M3 lane 8 r246 (fast screen with 0x5b080 and 0x706f0, plus 0x6d380, 0x6e720 and 0x7e210 for the getter trials; control
// 376). Diagnostics on the data getter's own body (machine 3's; restored): four and twelve chained pointer copies ahead
// of its tests 376 here (0x5b080 and 0x6d380 MATCH, 0x6e720 22, 0x7e210 883 from 871); one and three repeats of its
// state test nested inside the range test 376 (all four users unchanged). Source that folds away adds nothing to the
// getter's expansion cost, so a longer original getter does not explain the call at this site. Here: the two
// session-state exits setting a named flag that guards the main arm 376 (the same code); the exits as an if/else with the
// main arm under `!local_3 && <the first state test again>` 507 (1629 B); the exits under one `||` guard with the first
// test repeated inside 488 (1629 B). Body unchanged; still BLOCKED-BY 0x5b080's expansion at this site.
// The typed owner context, roster as three-dword identities, full session summary layout, and carrying
// the members-ready result into the transition all score 376. A pending fallback mode scores 408,
// publishing the result after both mode calls 419, accumulating timeout at the property join 438,
// joining missing inputs and failed ratings 412, and resolving indefinite or timed waiting in a flag 435.
// The secondary state still occupies ESI across the variant lookup for the expanded data getter.
// M3 lane 11 r189 (fast screen with 0x5b080, 0x58d20, 0x71e00 and 0x706f0; control 376; all restored, body unchanged): the
// second state's ESI comes from the expanded data getter 0x5b080, which keeps the state live across the surface lookup call;
// retail calls it there and still expands the value getter beside it, so the site's expansion limit lies between the two
// getters. Diagnostic: the main arm under one more test the live-state test already implies (`state > 2 && state <= 8`) makes
// both getters calls and gives retail's EAX state and store order 470 (1553 B), one two-way level too many. Forms: the two
// live-state tests held in named bools 455; both written out as four-way tests on named states 423; the second through the
// file's live-state predicate 433 (1573 B), both 488 (1548 B).
// M3 lane 4 r286 (fast screen with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH; control 376). Reading: retail calls
// the data getter and expands both later live-state tests (`cmp eax, 2; jle; cmp eax, 8; jg`), where ours expands the getter and
// calls the header's live-state helper at both; so retail's getter site is one conditional level deeper than ours while the later
// tests are not, which points at a construct around the getter call alone. Forms, all 376 (same code): the not-ready exit's
// live-and-host test nested as `if (live) { if (flag49e8) ... }` (0x72170's shape); the second session's test as `else { if ...
// else ... }`; the member identity scan through a row pointer stepped by three dwords; the fallback balance attempt as two nested
// tests; the members-ready output declared with the count locals. Body unchanged; still BLOCKED-BY 0x5b080's call-site cost.
// M3 lane 11 r193 (fast screen with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH; control 376): the two
// missing-input exits joined under one `||` test 412 (1594 B); the data getter's result typed pointer-to-const 376, as
// a const pointer 376, declared ahead of the value getter and assigned in place 376 (the same code each); the first
// elapsed time in two steps 417 (first +0x27). Still BLOCKED-BY 0x5b080's expansion at this site. Body unchanged.
// M3 lane 13 r182 (fast with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH; control 376). Retail makes 52
// calls (0x5b080 one of them), ours 53 (the getter expanded, the live-state helper called twice). Diagnostic (this
// function's one compiler-setting probe, an inline-depth pragma around the getter's statement alone): 54 calls, 452
// (1565 B), so the live-state helper is still called with the getter out of line (no shared budget); with both
// live-state tests written out as well, 52 calls (retail's set) but 438 at 1555 B. Retail zeroes the property value
// (seven dword stores) before the player-count test. Forms: the zeroing moved ahead of the player-count test 376; the
// value brace-initialised at its present place 387 (1597 B); brace-initialised ahead of the player-count test 402; the
// owner and the two sessions declared at function scope 376; `if (type != 11) return false;` with the body un-nested
// 457 (1594 B).
// M3 lane 3 r339 (fast with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH; control 376). Retail calls 0x5b080
// from this function only (every other caller expands it), and reads the +0xa68 and +0xa70 start times into ESI ahead of
// each clock read (by-value elapsed shape, listed above). Forms: the deadline test as `local_21 > local_17 || local_21
// == 0x7fffffff` 422 (1595 B); the member count test as `local_19 < local_18` 448 (1579 B); the member scan stopping at
// the first missing member 435; the transition flag declared ahead of local_12 376 and the data test as `else if` 376
// (the same code each). Body unchanged; still BLOCKED-BY 0x5b080's call at this site.
// M3 lane 2 r186 (fast with 0x5b080, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH; control 376): the members-ready
// arm's clear as six field stores and the kind store 409 (the live-state test still stays a call at both sites: 53
// calls); the ratings record declared ahead of the index array 376; the gather elapsed time as the clock then `-=` the
// stamp 376; the owner's +0x3c read through a block-local copy of the owner 376; the mode-14 arm's result set before
// the mode 376 (the same code each). Reading: retail's two live-state tests are the block after the members-ready exit
// (laid out right there) and the host-id test, both expanded; ours calls the shared test at both. Body unchanged.
// M3 lane 12 r225 (fast with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH; control 376): both live-state tests
// written out as `state > 2 && state <= 8` 431 (1602 B, 51 calls: they expand and the data getter still expands); the data
// getter through the owner's session read again 400; through a file-local inline wrapper 376 (same code); the value
// getter through the owner's session read again 424 (1597 B); the main arm first under a positive host test 376 (same
// code). Body unchanged; still BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane 12 r226 (fast with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH; control 376). The data getter
// written `!local_3 ? getter : NULL` (local_3 is still false there, so the test folds away) is called as in retail, from
// plain source: 452 at 1565 B, the same code as the old inline-depth pragma diagnostic; as `= NULL; if (!local_3)` 452.
// With both live-state tests written out 438 (1555 B, retail's 52 calls); plus the property zeroing ahead of the
// player-count test 438; plus both elapsed times through a by-value forceinline forwarder (start read before the clock)
// 402 (1570 B), the forwarder without the zeroing move 400 (1572 B). Left there: retail loads the +0xa6c field into EDX
// ahead of the zeroing and compares registers, with zero in ECX; ours folds the field into the cmp (field-first compare
// 402, a named local 402). Every combination stays above 376 and uses forms kept only on a match. Body unchanged.
// Splitting admitted input acquisition after the index, description, or roster scored 376 each. Carrying
// the admitted session inside the type check also scored 376. The three splits outside it scored 420 each.
// Scanning the ordered session pair scored 514. Classifying the two failures and success scored 376.
// A configured index guarding the roster alone or both lookups scored 430/441. Both call the roster getter.
// The first recovers EAX for the secondary state but adds an index branch and shrinks to 1573 bytes.
// M3 lane 16 r234 (fast screen with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH each run; control 376,
// aligned exact/masked 190/113). The getter call is the inliner's calibration at this site (its expansion threshold here
// lies above retail's limit, measured in earlier rounds), so this round tried the label blocks after it: the mode-3 exit
// as `local_12 = arg_0->mode == 3;` 423 (1595 B, first +0x32); the not-ready exit as `local_12 = <live> && flag;` 429
// (1600 B, first +0x7); both 430 (1601 B); the deadline test written `local_27 > local_17` with the property arm first
// 393 (1589 B, aligned 190/113 unchanged: only the block order moves); all three 417. Body unchanged; still BLOCKED-BY
// 0x5b080's expansion at this site.
// M3 lane 4 r308 (fast screen with 0x5b080, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH each run; control 376).
// Forms: the data getter fetched only when the surface lookup succeeded (`local_8 ? getter : NULL`) 427 (1573 B; the
// getter is then called as in retail, 54 calls: both live-state sites still calls); the field_360 and player-count exits
// joined under one `||` 445 (1557 B), with the players-match exit joined too 429 (1564 B), both 53 calls (`||` does not
// make the live-state sites expand); `__forceinline` on the header's live-state helper 431 (1602 B, 51 calls), with the
// conditional getter 411 at retail's 1589 B and retail's set of 52 calls (first +0xf: the owner then takes ESI, so the
// result byte's whole-function range gets EBX where retail keeps the owner in EBX and the result in memory). All above
// 376 and match-only forms. Body unchanged; still BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane GC r7 (29 compiled fast trials with 0x5b080, 0x5b040, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all
// MATCH each run; control 376 at 1589/1589 B, aligned 132, masked 62): replacing the six `goto local_29` jumps with a
// nested `if (transition)` chain and placing the `if (!transition)` not-ready block right after `members_ready`,
// declaring and zeroing `local_14` ahead of the player-count test, and clearing `local_14`'s non-kind bytes via
// `memset(&local_14.value04, 0, sizeof(local_14) - sizeof(local_14.kind))` before `local_14.kind = 4` scores 342
// (1598 B, 463/463 insns, positional matches 176/463 vs 100/463; flipped `local_21` test same 342; full `memset` on
// `local_14` there 416; late `local_14` 434). Also tested (not kept): sequential `if (transition)` guards + early
// `local_14` + 6-field kind-4 clear 329 (aligned 130, masked 62: writes out 0x59ab0), with `memset` on payload 433;
// `bool ok` flag removing `goto local_28` alone 420, with sequential `if (transition)` 332 (both live-state sites
// auto-expand, 50 calls), + `memset` payload 416; zero-goto `bool ok` + `local_8 ? local_2->get_data_4a00() : NULL`
// 361 (aligned 101, masked 46, 51 calls); zero-goto `if (!ok)` plain/pos-nest/direct-balance 467 each (aligned 114,
// masked 47); direct `balance_teams` without `local_25` on 376 base 376 (same code). Kept the 342 nested form.
// M3 lane 2 r195 (h2m fast with 0x5b080, 0x58d20, 0x706f0, 0x72140, 0x71ff0 and 0x71e00, all MATCH each run; control
// 342 at 1598 B). Allocator: the parameter's first piece (priority 24) takes EBX ahead of the owner pointer (10), which
// gets EBP; retail has the parameter in EBP and the owner in EBX. On the 342 form: the data getter fetched only when the
// surface lookup succeeded 421 (1582 B), with the two missing-input exits joined by `||` 441 (1564 B); the owner's +0x3c
// pointer read beside the two session pointers at the top 451 (1595 B); the deadline test written `local_27 > local_17`
// with the property arm first 343 (same length); that with the conditional getter 421. Body unchanged; still
// BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane GB r72 (48 untried fast trials across 4 batches with 0x5b080, 0x5b040, 0x58d20, 0x706f0, 0x71e00, 0x71ff0
// and 0x72140, all MATCH each run; control score 342 (was 376; r239 unchanged; 387 before round 127) at 1598/1589 B,
// al=249, mk=179, ms=133). KEPT 342 -> 317 (-25, plain confirmed, 1597/1589 B, 463/463 insns, al=185, mk=133, ms=99): replacing the three `goto local_30` jumps around the
// not-ready/success split with structured `if (!transition) { ... } else { ... if (transition) { ... if (transition)
// { function_71ff0(...); goto local_31; } } }` snaps the entire 182-instruction second half (`host_set_id`, `0x72140`,
// `balance_teams`, timeout, identity loop, `0x71ff0`, `kind2`, `set_data49cc`, the mode 12 setter) into retail's block
// layout. Other trials: sequential `if (transition)` checks with `if (transition)` first + `goto local_31` 410 (1569 B,
// +0x32, `al=138, mk=79, ms=76`: restores retail's `arg_0=EBP, owner=EBX`, `mov ebx, 1` tail and inline `kind3`, but
// tail-merges four `transition = false` stores and pulls the 9-insn timeout compare ahead of the success arm; hybrid
// `local_21` check 410 same code; `if (!transition)` first 443 at 1566 B); structured `if (!transition)` timeout with no
// `goto local_31` 367/426/384 (`ms=82` with sequential checks + `if (transition)` first, 463/463 insns); zero-goto
// `else if (!0x7e210 || ...)` 435/421/416/421/419/426/437 (`+0x32` with `if (!transition)` first, 412 at 1589 B without
// `local_25`); on 317: `local_21 != 0x7fffffff && local_21 <= local_17` 317, `local_21 > local_17 || local_21 ==
// 0x7fffffff` 413 (1589 B), split `local_21` 415 (1589 B), no `local_25` 410, swapped `local_12`/`transition` 317,
// flipped timeout 322, inverted `0x1934b0` 396, no `local_18` 317, late `local_14` 317, `if (transition)` first 421
// (`+0x32`). Left: `0x5b080` expansion, `arg_0`/`owner` EBX/EBP swap, `kind3` after `members_ready`, `session_state_is_live` calls.
// M3 lane 2 r197 (h2m fast with 0x5b080 and 0x75890, all MATCH; control 317 at 1597 B). The two later live tests
// written as `state > 2 && state <= 8 && flag49e8` (they expand, as in retail) 432 (1605 B, the data getter still
// expanded); that with the data getter under a folded `local_2 ?` ternary (a call, as in retail) 437 (1564 B: the
// state tests move to EAX with retail's two dead-store slots); plus both elapsed times through 0x75890 with `inline` on
// its definition (expanded with the start field read ahead of the clock, as in retail) 390 (1593 B; the entry block
// and both state exits now exact to +0x32). Left on that 390 form: the value getter's result slot (0x20 against
// retail's 0x2c), the property clear scheduled ahead of the two flag bytes, the owner's +0x3c pointer stored where
// retail keeps it in EBX, and the kind-3 arm laid out after the members-ready arm. On it: the player-count test with
// the stored count first 390, the kind-3 arm as the else of the negated deadline test 390 (both the same code). All
// three steps are match-only (a helper body by hand, a folded test, `inline` on another file's helper): held as a
// patch, body unchanged.
// M3 lane 6 r294 (H2M_FAST with 0x5b080, 0x5b040, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH each run;
// control 317 at 1597 B). Allocator reading (own words): the parameter colours first (22) and takes EBX because EBP
// carries a 1200 neighbour penalty, so the owner (10) gets EBP; retail's tail keeps the constant 1 in EBX (the result
// byte, the +8 state compare and store, the return), which is not a candidate here at all. Forms: the data getter's
// statement moved after the three time reads (diagnostic for a per-caller inline budget) 355 (1589 B, the getter is
// still expanded); the reset arm returning true itself 350 (1584 B); the reset arm setting the result before its state
// store 336; the not-ready and ready arms as two separate tests (`!transition && live && flag`, then `if (transition)`)
// 421 (1590 B); the second live test negated per operand 317 (same code). Body unchanged; still BLOCKED-BY 0x5b080's
// expansion at this site.
// M3 lane GD r14 (100 clean fast trials + 1 inline-depth diagnostic across 9 batches with 0x5b080, 0x5b040, 0x58d20,
// 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH each run; baseline 317 at 1597/1589 B, +0x7, fr=0x3e4, 463/463
// insns, 53 calls, al=165, mk=96). Structural findings: (1) both retail dead state stores (0x71780 [esp_3+0x20],
// 0x717c1 [esp_1+0x18]) are the same frame slot F+0x14; (2) replacing `goto local_28` with `bool ok` auto-expands both
// `session_state_is_live` calls cleanly (51 calls); (3) `transition = true; if (!network_session_players_match(...))
// transition = false; else ...` matches retail 0x71962..0x719da verbatim and flips arg_0=EBP/owner=EBX/`mov ebx, 1`
// tail, but shrinks fr to 0x3e0 because without inlined 0x75890 clobbering ESI at 0x71891, `local_10` stays in ESI and
// `local_19` reuses `local_9`'s slot; (4) `if (local_21 ...) { ... } if (transition) { ... transition =
// network_session_members_ready(...); if (!transition) ... }` puts kind3 inline at 204, prevents tail-merging of the
// six `transition = false` stores, and restores arg_0=EBP/fr=0x3e4/l23=0x18/`mov ebx, 1` tail, cutting masked diff to
// mk=59 (with `bool ok` + `if (!transition)` timeout + `goto local_31`: 437, 1605 B, +0x32, al=126, mk=59; without
// `goto local_31`: 447, 1611 B, al=128, mk=61, last 52 insns exact), while raising lockstep score because expanding
// `session_state_is_live` (+2) breaks 317's accidental net-0 shift cancellation at balance_teams (expanded 0x5b080 +7
// vs non-inlined 0x75890 -3). Diagnostic (not kept): `#pragma inline_depth(0)` around `get_data_4a00()` on the `bool
// ok` + `k3_seq` + `members_ready` assign form gave 445 (1557 B, exact 52 calls, al=115, mk=51, lines 41-71 exact).
// Other forms: `bool ok` on 317 (neg/pos) 432/427; zero-goto `bool ok` + `pm_true` + `k3_seq` 421 (1589 B, fr=0x3e0,
// al=121, mk=64); `pm_true` alone 440 (fr=0x3e0, al=140, mk=81); `k3_seq` alone 443; `members_ready` assign on 317 /
// `k3_seq` / `bool ok` neg+`k3_seq` / `bool ok` pos+`k3_seq` / zero-goto `bool ok`+`pm_true`+`k3_seq` 426/426/408/417/434;
// `goto local_28` + `k3_seq` + `members_ready` assign (`if (!transition)` timeout with/without `goto local_31`) 412/425;
// `if (!transition)` timeout with the mode-12 call in its else arm 380; positive-nested readiness chain
// 455/352; pointer-stepped /
// single-pointer player scan 326/343/346 (a0=EBP, l23=0x18, `mov ebx, 1`, shifted by alignment NOP at ident loop);
// `c_session_client *` / `s_session_summary *` / `unsigned __int64 local_23` / direct balance (no `local_25`) / flipped
// deadline / nested `local_11+8` / positive outer ifs / no outer brace / `memset` before `local_12` or `transition =
// false` after kind4 `memset` all 317 (al=161..165); full `memset` for kind4 431; `kind3`+`kind4` before `transition =
// false` 450; dropping `local_11` 450; `local_11` before `local_10` 400; `player_count` in loop 405; early returns
// 461/350; `local_23`/`local_24` outer scope 333. Body unchanged; still BLOCKED-BY 0x5b080 call-site expansion and
// 0x75890 non-inlining.
// M3 lane 16 r240 (12 fast screens with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all
// MATCH each run; control 317 at 1597 B, 53 calls against retail's 52; body unchanged). Diagnostics on the getter's
// expansion (always-true tests or discarded calls, restored): the main arm under exactly one more single test that the
// live-state test implies (`else if (local_2->state > 2)`, or `<= 8`) turns both getters into calls (55 calls, 510/511
// at 1521 B), so no whole number of enclosing tests gives retail's split of an expanded value getter beside a called
// data getter: the two flip between the same two levels. No per-caller allowance is in play either: 3, 8, 40 or 150
// extra expansions of the byte getter, or 12 of the data getter itself, between the surface lookup and the data getter
// (results discarded, no code) leave it expanded, 317 each with the same code. Combined lead, to size what is left
// once all three link-time choices are retail's: lane GD r14's structure (an `ok` flag for the four early exits, the
// kind-3 arm split from the readiness arm by `if (transition)`, the members-ready result assigned to `transition`)
// alone 408 (1591 B, 51 calls); with the getter under a folded `local_2 ?` test 445 (1557 B, retail's 52 calls); plus
// both elapsed times through 0x75890 with `inline` on its definition 399 (1573 B, 457 instructions against 463,
// aligned 109, 45 masked; 0x776a0 in that file then differs, 102); plus `transition = true` cleared by the negated
// players-match test 403 (1572 B, 458 instructions, aligned 88, 49 masked); the same two link-time steps on today's
// body 375 (1569 B, aligned 245). Left on the 403 form: the property clear's zero is EAX and comes ahead of the
// player-count compare, where retail keeps a zero in ECX across the two flag stores, the seven clearing stores and
// both missing-input compares (re-zeroed after each clock read); the value getter's result and the progress pointer
// sit in other slots (0x20 for retail's 0x2c, 0x30 for 0x24); the deadline block for the early exits is laid out right
// after them where retail places it after the team-balance arm; the second session is reloaded into EBP four more
// times around the player scan. All of it is match-only (a folded test, `inline` on another file's helper that a
// matched function calls): held as a patch, body unchanged; still BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane GD r17 (14 fast trials with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all
// MATCH each run; control 317 at 1597/1589 B, +0x7, al 185, mk 99): `local_14 = { 0 }` brace zero-init 400 (al 184);
// flipped player-count compare 317; early exits chained with `else if` 317; merged `!local_8 || !local_9` 418 (1582 B,
// +0x32 restoring `arg_0=EBP`/`owner=EBX`, al 176, mk 115); `local_14.kind = 4` ahead of payload `memset` 317; direct
// `return true;` in the mode-6 exit 350 (1584 B); split `time_now()` / `-=` for both elapsed times 339; `local_14`
// zeroed between the player-count block and `local_17` 317; typed progress struct for `local_11` 317; typed 12-byte
// player-id array indexing 341; reversed `local_27` sum 317; flattened `else if (!network_session_members_ready)` with
// `local_22` beside `local_21` 317; `local_16` declared before `local_15` 317; `local_17 < local_21` 317. Body
// unchanged at 317; still BLOCKED-BY 0x5b080's expansion and 0x75890's `/Ob1` boundary.
// M3 lane GD r19 (24 compiling fast trials across 3 batches with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00,
// 0x71ff0 and 0x72140, all MATCH each run; control 317 at 1597/1589 B, +0x7, al 271, mk 152, 53 calls): on HEAD,
// `if (!transition)` timeout without `goto local_31` 367 (`1612 B`), `dword player_count` local ahead of `memset` 317
// (`al 244, mk 149`), expanding 1st or 2nd live test alone 417/431 (`52 calls`), `balance_teams` as single `&&`/`||`
// condition without `local_25` 317, positive `network_session_members_ready` `else` 317, explicit 6-field kind-4 clear
// 332, `long *local_11` 317, flipped state-0 compares 317, flipped deadline sum 317, `local_27 > local_17` `else` 322,
// zero-`ok` zero-`goto` early exits 427 (`1582 B`), `local_12`/`transition`/`memset` after `local_17` 317, 7 explicit
// zero stores for `local_14` 441 (`1601 B, mk 124`), `kind = 0` before/after payload `memset` 400/317, clean retail-flow
// combo (`bool ok` + `transition = true` + `k3_seq` + `members_ready` assign + `balance` `&&`/`||`, with/without `goto
// local_31`) 434/434 (`al 216, mk 89, 51 calls`). Diagnostic on the folded `local_2 ? get_data_4a00()` + file-local
// `time_elapsed` base (52 calls): `if (!transition)` timeout 403 (`1572 B, +0x32, al 118, mk 66`), `goto local_31` 403,
// `memset` after player-count 417 (`1570 B`), `kind = 0` before/after payload `memset` 389 (`1589 B, al 115, mk 63`)/403,
// and 7 explicit zero stores 401 (`1590 B, al 126, mk 55` — reproduces retail's `cmp eax, edx` ahead of the 2 flag bytes
// and 7 zero stores plus register-held zero across both missing-input compares, though 0 takes `EBP` ahead of `arg_0`).
// Body unchanged at 317; still BLOCKED-BY 0x5b080's expansion and 0x75890's `/Ob1` boundary.
// M3 lane 5 r300 (H2M_FAST with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH
// each run; control 317). Diagnostics (reverted): the main arm under one more `a || b` test gives retail's split (value
// getter expanded, data getter called) 464 (1559 B); under one more plain `if` both getters become calls 496. So retail's
// main arm rates between one and two halvings colder than ours, and an `||`-shaped level fits. Retail's other users of
// the value getter (0x73360 at three tests, two of them `&&`; 0x705f0 deeper) call it, as ours do. Forms: the second
// ready test with its arms swapped 317; the two ready tests nested positively 317; the player-count loop as `while`
// 317, the index fill as `while` 317, both 317 (same code each). Body unchanged; still BLOCKED-BY 0x5b080's call-site level.
// M3 lane GA r86 (10 fast trials with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all
// MATCH each run; control 317 at 1597/1589 B, +0x7, 53 calls, al=346, mk=96): named `bool a_ready` with
// `if (!a_ready || !local_2->function_058d20())` or positive `if (a_ready && local_2->function_058d20())` 317/317 (same
// code: `0x5b080` stays expanded); `if (local_1->type == 11 && local_1->function_058d20())` with `else if (type == 11)`
// 477 (`1615 B, mk=89`); `do { ... } while (false);` readiness chain from `field_360` 432 (`1605 B, 51 calls`, both
// `session_state_is_live` calls auto-expand, `mk=85`), starting from `players_match` 441 (`1609 B, 51 calls, mk=70`:
// restores `mov ebx, 1` tail and drops the ident-loop alignment pad, while `kind3` stays sunk), paired with `||`/`&&`
// `a_ready` 432/432; `early_ok` structured early exits + `do` chain (plain and with `|| a_ready`) 427/427 (`1577 B,
// +0x32, 51 calls`); reusing `transition` directly in `balance_teams` (no `local_25`) 410 (`1599 B, 53 calls`). Body
// unchanged at 317; still BLOCKED-BY 0x5b080's call-site expansion and 0x75890's `/Ob1` boundary.
// M3 lane 16 r244 (fast screens with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH
// each run; control 317 at 1597 B): the first session read through the owner at each use (no local_1) 468 (1616 B); the second
// session the same way (no local_2) 482 (1617 B); the owner read through arg_0 at each use (no local_0) 463 (1610 B); both
// sessions at each use 504 (1634 B); the 0x3c pointer read at each use (no local_11) 450 (1584 B). Body unchanged; still
// BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane GD r27 (15 untried fast trials on the 317 base with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00,
// 0x71ff0 and 0x72140, all MATCH each run; control 317 at 1597/1589 B, +0x7, 463/463 insns, 53 calls, al=520, mk=120):
// `function_058d70` at both, first, or second live-state sites 317/317/317 (still called out of line); `switch
// (local_1->type)` (`case 11:`, with `default:`, with extra empty cases, and paired with `function_058d70`)
// 317/317/317/317 (still expands `0x5b080`); `switch` with early `return` on the two session-state exits 461 (1571 B);
// pre-increment on the scan and identity loops 317; named `dword count` for the player-count update 317; named `long
// *progress_state` pointer for `local_11 + 8` 317; named count local or `while` for the identity loop 317/317 (3-byte
// `lea ebx, [ebx]` alignment pad stays); calling `function_75870`/`function_75890` directly 491 (1532 B, `+0x2`,
// un-inlined under `/Ob1`); inverted `local_21` test paired with `function_058d70` 317. Body unchanged; still
// BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane 8 r289 (fast screens with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH each
// run; control 317). Aimed at the entry swap (ours arg_0 EBX and the owner EBP, retail the reverse): the +0x3c progress
// pointer declared at the entry beside the two sessions 448 (1592 B); an early `return local_3;` when the first session
// is not of type 11 465 (1603 B); the surface pointer `const` 317 (same code); the second session declared inside the
// type test 360 (1601 B); `transition` declared ahead of the timeout flag 317 (same code). Body unchanged.
// M3 lane 14 r209 (H2M_FAST with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH
// each run; control 317): the variant index written as the session client file spells it (`session_state_is_live(local_2)
// ? local_2->value49c8 : NONE`, the value getter's body by hand, diagnostic) 320; the member count read once into local_18
// ahead of its compare, the compare and the scan both using it, 406; the owner read through a `const &` 317 (same code);
// the +0x3c progress pointer read after the property clear, where retail reads it, 317 (same code); the data getter's
// result declared `byte *const` 317 (same code). Body unchanged; still BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane GA r94 (19 compiled untried source trials + 1 flag diagnostic across 2 batches with 0x5b080, 0x5b040,
// 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH each run; control 317 at 1597/1589 B, +0x7, 53
// calls; body unchanged): `goto local_done;` for opening checks (as sibling 0x706f0), `const` entry pointers,
// reordered large stack locals (`14,15,16` and `16,15,14`), nested early excess check, split state-0 OR, nested
// readiness `1934b0`, combined `balance_teams` `&&` chain, `memset` before `local_11`, named `long current_players`,
// and flag diagnostic `/O2 /Gr` (without `/Ob1`) all tie 317 (53 calls); inlining `local_27` into the deadline test
// and `kind2` arg 314 (1597 B, matches retail's `[edi+0x59c]` then `[ebp+0x974]` load order and `ecx`, -3 under bar
// and match-only); `do { ... } while (false);` around the four early exits 545 (1668 B, 49 calls: loop weight
// expands 4 more callees); `mode == 3` guard (as sibling 0x71480) 426 (1570 B, `+0x32`, 53 calls); `long *` +8
// progress pointer 427 (1583 B); kind-4 `{ 4 }` struct copy 430 (1584 B); player scan base `dword *` 341; swapped
// player-count `!=` 406; `short local_26` identity loop 338 (1600 B); positive `!field_360 && player_count == ...`
// 424 (1581 B). Body unchanged at 317; still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane GB r93 (17 compiled untried fast trials on the 317 base with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0,
// 0x71e00, 0x71ff0 and 0x72140, all MATCH each run; control 317 at 1597/1589 B, +0x7, 53 calls, al=276, mk=144; body
// unchanged): un-scoping `local_27`, early `local_17` declaration, flipped `>` in state-0 and `0x193400` checks, nested
// fallback `balance_teams` guard, typed structs for `local_8`/`local_9`/`local_11`, `!=` identity loop, named
// `has_host_id` bool, `-start + time_now()`, and reading `arg_0+0xa6c` ahead of `memset` all tie 317 (same code, 53
// calls); `if (!players_match) transition = false; else ...` with late `transition = true` 440 (`1601 B`, `fr=0x3e0`,
// `mk=125`); `else if (local_12)` tail 482 (`1634 B`, 54 calls); `!=` on both loops 461 (`1562 B`, `fr=0x3e0`);
// diagnostic 4-way `||` state check for session 1 / both (no volatile) 425/444 (53 calls: `0x5b080` stays expanded);
// `static const` zero struct copy for `local_14` 441 (`1568 B`); diagnostic named start times ahead of `time_now()` 431
// (`1601 B`, `+0x32`, `fr=0x3e4`, `mk=120`: restores retail's `arg_0=EBP`/`owner=EBX` entry, drops the identity-loop
// alignment pad, and matches the entire `mov ebx, 1` tail verbatim, shifted by +2 insns while `0x5b080` stays expanded).
// Body unchanged at 317; still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane 16 r249 (fast screens with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480,
// 0x6d380, 0x6d4c0, 0x6e720 and 0x7e210; control 317 at 1597/1589 B, 185 rows different once aligned, 99 masked; body
// unchanged). Retail's only call of 0x5b080 is this one, every other user expands it. First the data getter's own
// source form, untried so far: its three tests in one `&&` chain 317, its live test through the existing inline
// live-state helper 317, through 0x58d70 317, the state in a named local 317 (same code here each time, 0x5b080
// and 0x6d4c0 still MATCH); a ternary return and two early returns 317 but 0x5b080 itself and 0x6d4c0 differ; an
// inner ternary on the flag 441 (1613 B, the same two lost). So the callee's spelling does not move the site.
// Then whether an earlier expansion uses up a budget (diagnostics): one more live-state test statement ahead of
// the value getter 317, the value getter evaluated twice 317 (same code), one more 0x58d20 test statement there
// 452 (1613 B, a third state compare, the data getter still expanded): expansions ahead do not cool the site, so
// the site's own rating decides, as r226 and r300 read it. The type test as an empty `!= 11` arm with the chain
// in its else: 317 (same code). r226's folded test re-measured on this body: 466 at 1553 B, frame 0x3e0, the
// getter called (aligned 222, masked 117; the result then lives in BL and the parameter leaves EBP, so this
// body's other rows are tuned to the expanded shape). Still BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane 4 r319 (fast screen with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480,
// 0x6d380 and 0x6d4c0, all MATCH; control 317): the two missing-input exits as one `||` test 418 (1582 B; retail keeps
// two tests); `transition` declared ahead of the other flag 317 (same code); the identity loop's bound read from the
// session's player count (equal by the test before it) 405 at retail's 1589 B (a second read of an equal value: a
// lead, kept only with a match); the body without its extra scope block 317 (same code); the three aggregates
// declared in the other order 317 (same code). Still BLOCKED-BY 0x5b080's call-site level.
// M3 lane 6 r302 (fast screens with 0x5b080, 0x58d20, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH each run;
// control 317 at 1597 B). Retail reads each start time ahead of its clock read; it calls the data getter right after
// 0x192e60. Forms: the property value declared at the top of the arm (memset where it was) 317 (same code); the two
// flags declared ahead of the value getter 320; the first elapsed time computed after the memset 326 (1601 B); the
// not-ready flag assigned from the live test (`local_12 = live && flag;`) 436 (1572 B); the identity loop's bound and
// its final compare read from the data block each time (no local_18) 317 (same code). Diagnostic re-measured: the
// getter under a null test of the session 466 (1553 B, called as in retail, the parameter then leaves EBP). Still
// BLOCKED-BY 0x5b080's expansion at this site and 0x75890's file boundary.
// M3 lane 13 r214 (fast screen with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480,
// 0x6d380 and 0x6d4c0, all MATCH each run; control 317 at 1597/1589 B, 53 calls, aligned 185, masked 99). The three
// recorded leads had not been measured together on this body: S = each start time read into a named local ahead of
// its clock read, G = r226's folded test at the data getter (`!local_3 ? ... : NULL`), M = both late live-state tests
// through the macro spelling the other session files use. M 432 (1605 B, 51 calls); S and G 375 (1569 B, 54 calls); S
// and M 439 (1609 B); G and M 437 (1564 B); all three 390 (1593 B, first +0x32, 52 calls as retail: the data getter
// called and both live-state tests expanded, aligned 118, masked 58; entry registers, the state stores and the tail's
// constant 1 in EBX are then retail's). Left on that form: the progress pointer in memory where retail keeps it in
// EBX (ours gives EBX to the second session), the stored count read before the progress pointer in retail, the zero
// register retail keeps from the property clear to the two missing-input tests, and the timeout block, which retail
// lays out in place and ours moves behind the members-ready block. On it: the timeout test held in a named bool 406
// (1572 B, aligned 106, masked 47); the stored count read into a named local ahead of the progress pointer 390 (same
// code); both 406. On main's body: the named timeout bool 443 (1566 B); the named stored count 317 (same code).
// LEAD, not kept: the folded test is always true where it stands, so the combined form cannot stay even with a
// match until a real construct is found that cools the data getter's site alone. Body unchanged; still BLOCKED-BY
// 0x5b080's expansion at this site.
// M3 lane GA r111 (13 untried compiled fast trials + 1 re-measure of r302 across 1 batch with all 11 matched peers
// 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380 and 0x6d4c0 MATCH every
// run, 0 caveats; control 317 at 1597/1589 B, +0x7, fr 0x3e4, 53 calls; body unchanged): scoping `local_15[16]` inside
// `if (transition)`, scoping `local_16` ahead of `function_7e210`, scoping both together, typing `s_session_property_value`
// payload as `long values[6]`, placing `transition = false` after `local_14.kind = 4`, single-expression `bool local_25`
// initializer, single-`if` fallback `balance_teams` guard, and caching `long rating_count = local_16.field_c` across
// balance and identity loops all tie 317 (identical code, 53 calls); two-use `long remaining` for the kind-2 deadline
// 321 (1593 B); pointer-stepped identity fill loop `*p++ = local_26` 335 (1598 B); `long local_24 = NONE` 403 (1599 B);
// `if (function_72140(arg_0)) ... else transition = false;` 422 (1582 B); declaring `local_2` inside the `else` of
// `!local_1->function_058d20()` 435 (1597 B); re-measuring `local_10` after `memset` 326 (1601 B, +0x32). Still
// BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane GA r113 (16 untried compiled fast trials with all 11 matched peers 0x5b080, 0x5b040, 0x5b060, 0x58d20,
// 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380 and 0x6d4c0 MATCH every run, 0 caveats; control 317 at
// 1597/1589 B, +0x7, fr 0x3e4, 53 calls; body unchanged): `long session_type = local_1->type`, `byte payload[24]`
// in `s_session_property_value`, `if (local_1->type != 11) goto local_end;`, positive `else if (local_2->function_058d20())`
// on 317, separate `if`/`else if` stores for state-0 progress update, and typed `s_surface_description` timeout field
// all tie 317 (identical code, 53 calls); `entries + local_20 * 3` player scan 341 (1597 B, 53 calls); nested
// `if (players_match) { transition = true; ... }` 400 (1597 B, 53 calls), with `else transition = false;` 418 (1589 B,
// +0x2, fr 0x3e0, 53 calls); flat `goto not_ready;` readiness chain placed between `members_ready` failure and success
// 422 (1581 B, 53 calls; same 422 with leading `transition = true;`), paired with `bool ok` early exits 402 (1589 B,
// 52 calls; same 402 with `transition = true;`); early returns on both live-state exits on 317 432 (1589 B, 53 calls);
// `static const` kind-4 struct copy 464 (1552 B, 53 calls); moving `function_71ff0` into `else` of `if (!transition)`
// timeout 467 (1531 B, 53 calls). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane GB r112 (16 untried compiled fast trials with all 11 matched peers 0x5b080, 0x5b040, 0x5b060, 0x58d20,
// 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380 and 0x6d4c0 MATCH every run, 0 caveats; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53 calls, al=170, mk=96; body unchanged): `bool a_ready` with positive `local_2`
// `else if`, nested early max-players check with swapped `==`, state-0 `1000 *` + `<`, positive empty `if`/`else`
// host-id guard, nested negated `||` `balance_teams` without `local_25`, two scoped `local_24` locals, `local_22` at
// top of `else`, mode-12 `local_3 = true` before the mode-12 session call, and dropping `__stdcall` on `function_71730` (with
// caller decl updated) all tie 317 (identical code, 53 calls); flipped `>=` in `balance_teams` 319; mode-6 `local_3 =
// true` before the mode-12 session call 333 (`1599 B`); `get_data_4a00` moved after `local_10` / `local_11` 424 / 416 (`1580/1582 B`,
// still 53 calls), moved after `if (!local_8)` before `if (!local_9)` 469 (`1554 B, fr=0x3e0, 54 calls`: turns `0x5b080`
// into an out-of-line call and moves `local_2->state` into `EAX`, but after `if (!local_8)` vs retail `0x717fa`);
// player-scan `!=` only 461 (`1562 B, fr=0x3e0`); early `if (local_1->type != 11) return false;` 465 (`1603 B`). Still
// BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane GA r117 (20 compiled untried fast trials across 2 batches with all 11 matched peers 0x5b080, 0x5b040,
// 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380 and 0x6d4c0 MATCH and 0 caveats each run;
// control 317 at 1597/1589 B, +0x7, fr=0x3e4, 463/463 insns, 53 calls, st=165, mk=96; body unchanged): 2-site and
// 3-site `static inline` `progress_set_state`, 2-site `fail_missing_input`, assignment-in-condition `||` opening
// (`!(a_ok = local_1->function_058d20()) || !local_2->function_058d20()`), and balance failure `goto local_30`
// dropping the post-branch `if (transition)` all tie 317 (identical code, 53 calls); inlined `local_27` with flipped
// `> local_17` `else` 319 (`1597 B, st=200, mk=132`); 2-site `static inline` `ratings_exceed_surface_limit` 426
// (`1597 B, 53 calls`, stays out of line) and `__forceinline` 579 (`1688 B, 51 calls`, expands `0x193400` inside);
// 2-site `static inline` `session_has_host_id` 438 (`1565 B, 53 calls`, stays a call) and `__forceinline` 432
// (`1605 B, 51 calls, st=153, mk=85`, expands both `session_state_is_live` sites cleanly while `0x5b080` stays
// expanded); `transition = (local_21 != 0x7fffffff && local_21 <= local_17)` 443 (`1566 B, st=146, mk=81`, puts
// `kind3` in place while tail-merging the four `transition = false` stores); combined 3-part `&&` opening 481
// (`1615 B, 53 calls, st=164, mk=94`); 2-site `static inline` `try_balance_teams` (with `local_25`, direct without
// `local_25`, by-ref `local_24`, and combined with `host_id`/inlined `local_27`/all four helpers/`local_21`)
// 680/680/673/712/716/740 (`1271..1332 B, 29 calls`, stays out of line under `/Ob1`) and `__forceinline` (local or
// by-ref `local_24`) 1384/1384 (`2320 B, 31 calls`, expands the surface getters inside). Body unchanged at 317; still
// BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane GD r57 (20 untried compiled fast trials across 2 batches with all 11 matched peers 0x5b080, 0x5b040,
// 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380 and 0x6d4c0 MATCH and 0 caveats each run;
// control 317 at 1597/1589 B, +0x7, fr=0x3e4, 463/463 insns, 53/52 calls, al=165, mk=96; body unchanged): inlined
// `local_27` with `local_11` read after `memset` (`314`, `1597 B, al=161, mk=94`, -3 under keep bar) or with typed
// `dword (*)[3]` player scan (`314`, `al=162, mk=94`); named `ready` bool for `network_session_members_ready`, nested
// `if`s on both `balance_teams_by_count` / `<= function_193400` checks, two-use pointer to `arg_0+0xa6c`, nested
// `if (session_state_is_live(local_2))` on arm 1, `host_id_set` bool on arm 2, initialized `local_22 = 0`, `ok_a &&
// local_2->function_058d20()` with `else if (!ok_a)`, and `wait_seconds` local ahead of `transition = false` + `kind3`
// all tie `317` (identical code, 53 calls); `if (network_session_players_match(...)) { transition = true; ... }` `400`
// (`1597 B, 53 calls`); early `return true;` on mode-14 exit only `417` (`1589/1589 B, 53 calls`); leaf-set `can_eval`
// bool replacing `goto local_28` `432` (`1605 B, 51 calls, al=153, mk=85`, expands both `session_state_is_live` sites);
// `kind3` call before `transition = false` alone `450` (`1554 B, 53 calls`); pairing `session_state_is_live` (or
// `function_058d70`) with `function_058d20` on the opening `local_1` / `local_2` / both guards turns both `0x5b060`
// and `0x5b080` into out-of-line calls (`521`/`514`/`553`/`514`/`502`/`514`, `1527`/`1492 B`, `55`/`56` calls). Body
// unchanged at 317; still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane GC r56 (14 untried compiled fast trials with all 11 matched peers 0x5b080, 0x5b040, 0x5b060, 0x58d20,
// 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380 and 0x6d4c0 MATCH and 0 caveats every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 463/463 insns, 53 calls, al=165, mk=96; body unchanged): flipped player-count `<`,
// nested state-0 `== 0` `if`, reversed state-0 `||`, positive `local_21 != 0x7fffffff && local_21 <= local_17` `if/else`,
// `local_14.kind = 4` before `memset`, and `if`-wrapped 4th early exit all tie 317 (53 calls); flat `if (transition)`
// readiness chain and splitting `local_21` alone from `else if` via `if (transition)` both 443 (`1566 B, 53 calls,
// al=146, mk=81`, placing `kind3` in place); full `memset(&local_14, ...)` for kind 4 431; duplicating `function_71ff0`
// into both `balance_teams` arms 328 (`1596 B`); commuted inlined `local_27` and inlined `local_27` + `kind = 4` before
// `memset` both 314 (`al=162/163, mk=94/95`, -3 under keep bar); `local_3 = true` before both mode-12 and mode-6 calls
// 333 (`1599 B`); calling `get_data_4a00` ahead of `function_192e60` 423 (`1568 B, 53 calls`, `0x5b080` still expanded).
// Body unchanged at 317; still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane 16 r254 (8 fast screens with all 11 matched peers 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00,
// 0x71ff0, 0x72140, 0x71480, 0x6d380 and 0x6d4c0 MATCH every run; control 317 at 1597/1589 B, 53 calls, aligned 185;
// body unchanged). Aim: a plain-source stand-in for the macro spelling in r214's three-part lead, and whether one
// more level around the whole body explains the getter. V = the validation chain as `if / else if / else if` with a
// bool set at its leaf and one `if (!ok) goto` behind it (r57's form: 432, 51 calls, both late live-state tests
// expand); G = r226's folded test at the data getter (diagnostic); S = each start time in a named local ahead of its
// clock read. V and G 437 (1564 B, 52 calls as retail, aligned 180); V, G and S 390 (1593 B, first +0x32, 52 calls,
// aligned 118: the same residue as r214's lead, so the structured chain does what the macro spelling did, without it).
// V with the whole type test under one more folded level (diagnostic) 516 (1511 B, 55 calls: the getter is called but
// the late live-state tests and one more getter are calls too), so retail's body is not one level deeper as a whole:
// only the data getter's site is, while the late tests sit behind fewer conditional exits than this body's four
// `goto` exits give them (a conditional exit ahead of a site weighs on it like an enclosing test: r112's getter
// behind the first missing-input exit was called for the same reason). The type test as a `switch` with a `default`
// 317, with three more empty labels 317 (same code: labels do not weigh on the site). On V, G and S: the readiness
// chain as six flat `if (transition)` steps 390 at retail's 1589 B (51 calls: 0x1934b0 expands at its flat site, where
// retail calls it, so that step is nested in retail; aligned 118); only the deadline step split off the nest 406
// (1572 B, 52 calls, aligned 106, the numbers of r214's named timeout bool); V with the flat chain alone 418 (1589 B,
// 50 calls). Left on the 390 form as r214 listed: the progress pointer in EBX from its load on, the stored count
// loaded ahead of it, and the zero register kept from the property clear to both missing-input tests. LEAD only (G
// is a test that is always true). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane 15 r213 (fast screens with 0x5b080, 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140,
// 0x71480, 0x6d380 and 0x6d4c0, all MATCH each run; control 317 at 1597/1589 B, aligned 185): the balance result
// declared `long` 383; the two flags in one declaration 317 and the three aggregates declared at function scope 317
// (the same code each); the mode-3 test as `local_12 = arg_0->mode == 3;` 441 (1613 B); the identity arm first under
// the negated 0x1934b0 test, team balancing in its else, 396 (1598 B). Body unchanged; still BLOCKED-BY 0x5b080's
// expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane 7 r293 (H2M_FAST with 0x5b080, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH each run; control 317 at
// 1597/1589 B): the not-transition arm as one assignment `local_12 = session_state_is_live(local_2) &&
// local_2->flag49e8;` 436 (1572 B); the member count named at the top of the transition arm and used in the count test
// 406; the deadline test as `local_17 >= local_27` 318; the members-ready out value declared `long` 317 and the
// maximum-players compare written call first 317 (the same code each). Body unchanged; still BLOCKED-BY 0x5b080's
// expansion at this site.
// M3 lane 13 r223 (fast screen with 0x5b080, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH each run; control 317 at
// 1597/1589 B). Reading of retail's listing: its two dead state stores are one slot (+0x20 before the two pops, +0x18
// after them), so the earlier "two slots" reading does not hold; what differs at the top is the state's register (EAX,
// because retail calls 0x5b080) and the entry pair (the state object in EBP and the owner in EBX, ours the reverse).
// Forms: the data getter 0x5b080 testing the state through the header's live-state helper 317 (0x5b080 MATCH, still
// expanded here); that getter calling the existing 0x58d70 for its state test 317 (both MATCH, still expanded here);
// the two flags declared after the property value's clear 317; the player count read through a second named session
// pointer at its four uses 317; the members-ready out value declared at the arm's scope 317 (the same code each). Body
// unchanged; still BLOCKED-BY 0x5b080's expansion at this site (the getter's inline cost is taken after its own
// callees are expanded, so a helper inside it does not move the decision).
// M3 lane 11 r233 (H2M_FAST with 0x5b080, 0x706f0, 0x71e00, 0x71ff0, 0x72140 and 0x75890, all MATCH each run; control
// 317 at 1597/1589 B, aligned 59). Forms: the first elapsed time alone through the existing 0x75890 417 (1589 B, retail's
// length, aligned 55: 0x75890 is a call there and the data getter still expands, 53 calls); the second elapsed time
// alone through it 430 (1581 B); the member scan counting with `+= (... != NONE)` 430 (1601 B); the kind-3 wait in
// seconds named ahead of the flag clear 317; the ratings record declared ahead of the team array 317 (the same code
// each). Body unchanged; still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// F544 (control 317, 1597/1589 B). The parameter and owner trade EBP and EBX at +0x7. Guard the ratings and
// capacity block by the mode result or by the positive branch after joint missing-input handling 440/431,
// separate handling 437/419 (all four recover those registers, +0x32). Carry ratings through a capacity rejection
// 360, carry availability through eligibility 438, test their combined result 360, separate errors then failure
// first 427. With the roster fetched only for a resolved description, positive admission 462, mode guard 466,
// common failure 452, roster availability through eligibility 435, capacity decides after ratings with success
// first 427 or failure first 416. The last three call 0x5b080 and expand both live tests (52 calls) but branch
// between the lookups and keep the second session in a register. Body unchanged.
// With both clock starts named, an inline operation for player-count growth alone, both ages and
// progress, also fetching the roster, returning it, including the property clear, adding the description
// or also its index gave 431/432/437/437/428/516/517. With one positive validation chain instead of
// four failure exits these gave 439/443/439/439/439/529/531. The two late live tests expand but the
// roster still expands too. Testing availability before the clocks via the roster as condition, both
// pointers roster first, both description first, either missing or a pending mode gave 470/470/471/471/460
// with that chain and 452/452/450/450/442 with separate exits. Still missing the call to 0x5b080 after
// 0x192e60. State and owner still trade registers at +0x7 on the original.
// M3 lane 3 r383 (H2M_FAST with 0x5b080, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, MATCH each run; control 317 at
// 1597/1589 B). Retail calls 0x5b080 right after 0x192e60, where this source has it, so the expansion here is the
// inliner's calibration, not a spelling. Forms on the opening registers (the parameter in EBX and the owner in EBP,
// retail the reverse): the owner read at each use 463 (1610 B); the two session locals declared the other way round
// 319; the owner local outside the opening block 317 (same code); the owner local ahead of the result flag 317 (same
// code); the owner's +0x3c pointer read at the top with the sessions 448 (1592 B). Body unchanged.
// M3 lane GB r126 (14 compiled untried clean single-file fast trials with all 12 matched peers 0x5b080, 0x5b040,
// 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run;
// control 317 at 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls, al=185, mk=99): file-local `__forceinline` summary-player
// loop helper, file-local inline kind-4 setter, and file-local inline identity-team loop helper all tie 317 (identical
// code, 53 calls); inlined `local_27` + file-local inline kind-4 setter 314 (`1597 B, al=182, mk=96`, -3 under bar);
// dropping `goto local_31` with `if (!transition)` around the timeout block 367 (`1612 B, 53 calls`, + inlined
// `local_27` 368); `long remaining = local_21 - local_17` reused for the compare and division 413 (`1589/1589 B,
// 53 calls`); flat opening with early returns on `type != 11` and both `function_058d20` guards 461 (`1571 B, 53
// calls`), + `if (!transition)` timeout 440 (`1589/1589 B, 53 calls`); file-local `static inline` helpers staying out
// of line under `/Ob1`: summary-player loop 497 (`1513 B`), state-0 timeout 482 (`1540 B`), host-id ensure 468
// (`1552 B`), player-count high-water update 448 (`1553 B, +0x27`, recovering `arg_0` in `EBP` and `owner` in `EBX`),
// and timeout block 451 (`1511 B`). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// Body unchanged.
// M3 lane GC r64 (14 compiled untried single-file fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060,
// 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls, al=165, mk=96; body unchanged): dropping `local_25` with `goto` to
// `function_71ff0` after both `balance_teams` calls, `dword` loop counters in the identity or player-scan loops,
// summary pointer at `local_2 + 0x4c`, and `if/else if/else` early exits keeping `goto local_30` (without `goto
// local_28`) all tie 317 (identical code, 53 calls); inlined `local_27` with parenthesized `(local_8+0x59c +
// (arg_0+0x974 - local_17))` or `((local_8+0x59c - local_17) + arg_0+0x974)` or with `balance_teams` `goto` all 314
// (`1597 B, al=162, mk=94`, -3 under keep bar); pointer-stepped player scan reading count live from `local_9 + 0x184`
// 326 (`1601 B, +0x32, al=140, mk=82`: recovers `arg_0=EBP`, `owner=EBX` and the verbatim `mov ebx, 1` tail, shifted
// by the identity-loop alignment pad); early `return true` in `if (transition)` or in both tail ifs 492/413 (`fr=0x3e0,
// 54 calls`); positive nested early exits keeping `goto local_30` 418 (`1582 B, +0x32`); fall-through label right after
// the kind-4 clear 422 (`1581 B`); leaf-set `transition = true` without repeated clears 495 (`1529 B, fr=0x3e0`).
// M3 lane GC r67 (14 compiled untried fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060, 0x58d20,
// 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls, al=276, mk=144; body unchanged): reading count live from `local_9 + 0x184`
// with the indexed scan (alone, with `balance_teams` `goto`, with `arg_0+0x974` first in `local_27`, or through a
// typed `local_9` struct view), `arg_0+0x974` first in `local_27` alone, De Morgan `!session_state_is_live(local_2) ||
// !local_2->flag49e8`, and nested max-players exit all tie 317 (identical code, 53 calls); indexed live count + inlined
// `local_27` 314 (`1597 B, al=273, mk=135`, -3 under keep bar); pointer-stepped live-count scan + inlined `local_27`
// 322 (`1601 B, +0x32, al=247, mk=123`, recovering `arg_0=EBP` and `owner=EBX`); `local_18` declared ahead of the
// player-count compare 406 (`1597 B`, same with inlined `local_27`; with pointer-stepped scan + inlined `local_27` 371
// at `1601 B, +0x32, al=244, mk=122`); `flag49e8` first at both live-state tests 423 (`1589/1589 B`); `s_session_id`
// declared at arm top 333 (`1597 B, fr=0x3e8`). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane GA r133 (24 untried compiled fast trials across 2 batches with all 12 matched peers 0x5b080, 0x5b040, 0x5b060,
// 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls, al=165, mk=96; body unchanged): positive nested opening guards, nested
// empty-arm balance without `local_25`, dropping the outer bare block, and nested state-0 test all tie 317 (identical
// code, 53 calls); dropping the outer block or typing `local_11` as a progress struct with inlined `local_27` both 314
// (`1597 B, al=162, mk=94`, -3 under bar); direct `if/else` `function_71ff0` balance arms 328 (`1596 B`); explicit
// 6-field kind-4 zeroing 332 (`1597 B`); positive opening + `if (!transition)` deadline 367 (`1612 B`); `short` scan/
// identity loop counters 429 (`1595 B`); `transition = true; if (!players_match) transition = false;` 440 (`1601 B,
// fr=0x3e0, al=140, mk=81`) and explicit 7-field `local_14` zeroing at top 441 (`1601 B, fr=0x3e0, al=130, mk=68`) both
// recover `arg_0=EBP` and `owner=EBX`; zero-goto `if/else if` validation (direct failure-arm mode-3 test or `can_eval`
// bool) + `if (!transition)` deadline 444 / 448 (`53/51` calls; + `transition = true` 441 at `al=127, mk=70`; + 7-field
// zeroing 445 at `al=115, mk=56`, 51 calls); combined `transition = true` + 7-field zeroing (+ 6-field kind-4) 432 /
// 431 (`al=128/108, mk=67/65`; with inlined `local_27` 442/442/445); `else if (local_12)` tail 482 (`1634 B, 54 calls`).
// Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane GA r135 (16 untried compiled fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060, 0x58d20,
// 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls, al=235, mk=164; body unchanged): renaming stack locals (`local_19`/`22`/
// `23`/`24`/`9`) ties 317 (identical code); splitting deadline compare from `kind2` remainder expression 314 (`1597 B,
// al=232, mk=162`, -3 under bar); entry pointers before `local_3` 320 (`1597 B`); `local_10` after `memset` + inlined
// `local_27`, cached-`local_18` pointer-stepped scan + inlined `local_27`, and live-count pointer-stepped scan +
// `local_10` after `memset` + inlined `local_27` all 322 (`1601 B, +0x32, fr=0x3e4, 464 insns, al=198..205, mk=148..163`,
// recovering `arg_0=EBP`, `owner=EBX` and `mov ebx, 1` tail while retaining the identity-loop alignment pad); adding
// pointer-stepped identity fill drops the pad at 326 (`1602 B`); lifting `local_25` outside `function_1934b0` 336 (same
// with inlined `local_27`, `1604 B`); `!local_8`/`!local_9` jumping directly to `local_30` 400 (`1597 B`); placing the
// `host_set_id`/`function_72140`/balance block inside `else` of `!network_session_members_ready` with `goto local_30`
// and dropping `if (!transition)` 407 (`1589/1589 B, +0x32, fr=0x3e4, arg0=EBP`, same with inlined `local_27`; with
// `transition = true` cleared per arm 422 at `1581 B`; with `local_21` `if (transition)` split 455 at `1553 B, mk=130`;
// without pre-`72140` `transition` stores 477 at `1543 B, fr=0x3e0`); inlining mode-12 inside `if (transition)` via
// `goto` past dead `if (transition)` 519 (`1514 B, fr=0x3e0, 52 calls`). Still BLOCKED-BY 0x5b080's expansion at this
// site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane GB r142 (12 untried compiled fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060, 0x58d20,
// 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, 463/463 insns, 53/52 calls, al=165; body unchanged): `if`/`else if`/`else if` valid chain with
// `goto local_30` falling into `if (arg_0->mode == 3) local_12 = true;` (dropping `goto local_28` with no `ok` flag)
// 437 (`1563 B, +0x32`, recovering `arg_0=EBP`/`owner=EBX`, same `437` with positive outer guards; `436` with inlined
// `local_27`; `439` with high-water update ahead of flags; `449` with false-init/leaf-true chain); nested positive
// `local_8`/`local_9`/`function_7e210` falling into `mode == 3` 418 (`1582 B, +0x32`); zero-`goto local_28`/zero-`goto
// local_30` `if`/`else if`/`else if` failure arm with `mode == 3` and `else` main body 409 (`1597 B, 462/463 insns`,
// same `409` with inlined `local_27` at `al=168`; `391` at `1601 B, +0x2, al=148` with false-init/leaf-true chain);
// player-count high-water update ahead of the two flags or ahead of `memset(&local_14, ...)` both tie 317 (`1597 B,
// al=168`/`171`), and with inlined `local_27` 314 (`1597 B, al=165`, -3 under bar). Every form keeps 53 calls (still
// BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary). Body unchanged at 317.
// M3 lane GD r83 (16 untried compiled clean single-file fast trials with all 12 matched peers 0x5b080, 0x5b040,
// 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run;
// control 317 at 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls, al=346, mk=96; body unchanged): inlined `local_27` paired
// with `local_14.kind == 0` or with a `while` player-scan loop both give 314 (`1597 B, al=343, mk=94`, -3 under keep
// bar); ternary `balance_teams` initializers, `local_3 = true` ahead of `mode = 14`/`7`, flipped `<` high-water
// compare, splitting after the player scan with `if (transition)`, `while` player-scan loop alone or with `while`
// identity loop, and `wait_ms` ahead of `transition = false` all tie 317 (`1597 B`); `local_14.kind = 4` followed by
// six explicit zero stores 332 (`1597 B, mk=95`); `local_11` read ahead of `local_10` (alone or with inlined
// `local_27`) 400 (`1597 B, al=337/334`); flipping `if (!transition) ... else ...` to `if (transition) ... else ...`
// 421 (`1574 B, +0x32`, recovering `arg_0=EBP`/`owner=EBX`; with inlined `local_27` 420); `local_10` ahead of
// `local_9` 424 (`1580 B`); flattening the inner three readiness checks into three `if (transition)` blocks 443
// (`1566 B, mk=81`, putting `kind3` in place). Every trial keeps 53 calls (still BLOCKED-BY 0x5b080's expansion at
// this site and 0x75890's `/Ob1` boundary). Body unchanged at 317.
// M3 lane 5 r325 (H2M_FAST with 0x5b080, 0x72140 and 0x71ff0, all MATCH each run; control 317 at 1597/1589 B):
// the readiness chain testing the player count ahead of the field_360 flag 317 (same code); the kind-3 value set
// ahead of clearing the transition 450 (1554 B); the gather-timeout test nested as an outer stage test and an inner
// `||` 317 (same code); the deadline lookup passed the stored count local instead of the session's count 405 (1589 B);
// the first elapsed time computed just ahead of the timeout test 415 (1589 B, first +0x32). Body unchanged; still
// BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// M3 lane GC r87 (29 untried single-file fast trials across 2 batches with all 12 matched peers 0x5b080, 0x5b040,
// 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control
// 317 at 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls; body unchanged): calling existing `session_property_value_set_kind4`
// on 317 443 (`1565 B, 54 calls`); chained zeroing of `local_14` top/kind-4/both 441/332/440 (`+ inlined local_27` 332);
// moving `mode == 3` into the two non-mode-7 failure arms 400; `&&`-chained `balance_teams` setting `local_25 = true`,
// nested fallback `if (!local_25)`, `continue` in the player scan, and duplicated `network_session_host_set_data49cc` all
// tie 317 (identical code); inlined `local_27` with `local_17 >=` 315 (`-2`), as `remaining <= 0` 321 (`1593 B`);
// `function_71ff0` inside tail `if (transition)` with `if (!transition)` timeout 422 (`1600 B, +0x32`); `local_12 |=
// (arg_0->mode == 3)` 441 (`1613 B`); shared outer scope for `local_22`/`23`/`24` 333 (`fr=0x3e8`); dropping `local_7`
// for two `get_value_49c8()` calls 425 (`1584 B, fr=0x3e0, 54 calls`); typed 12-byte player-id pointer walk with `p++` in
// call arg (cached/live count, `continue`, typed roster struct) 428 (`+ inlined local_27` 429, `1593 B, +0x27`), with
// `p < end` bound (cached/live) 331 (`1597 B`), live-count ptr scan + inlined `local_27` + chained kind-4 344 (`1601 B`).
// Held lead (NOT kept: hoisted array pointer + one-use pre-increment element local; puts `local_19` in `EBP` and spills
// the scan loop counter, opposite of retail's loop, while incidentally recovering `arg_0=EBP`/`owner=EBX`/`mov ebx, 1`
// tail and removing the identity-loop alignment pad): 271 (`1589/1589 B, +0x27, fr=0x3e4`, cached or live count, with or
// without `continue`), and 268 with inlined `local_27` (held as a patch). Still BLOCKED-BY 0x5b080's expansion at this
// site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane 6 r323 (H2M_FAST with 0x58d20, 0x5b080, 0x706f0, 0x71e00, 0x71ff0 and 0x72140, all MATCH each run unless noted;
// control 317 at 1597/1589 B, aligned 185). Aim: whether the spelling of 0x58d20, whose two expansions enclose the data
// getter's site, cools that site. Its test inverted with the arms swapped 317, as two pairs under `else if` 317 (the same
// code here, 0x58d20 MATCH both times); as four `else if` arms 317 (0x58d20 11), with early returns 317 (0x58d20 11),
// as a named bool tested after 317 (0x58d20 10); as a switch 416 (1556 B; 0x58d20 23, 0x706f0 168, 0x71ff0 137). So the
// site does not follow that spelling either. Forms here: one named host test read ahead of both arms 415 (1570 B,
// aligned 190); the two host tests through an inline query with an optional out pointer 432 (1605 B, both expand,
// aligned 174); the member scan through an inline bool query 317, the stage writes through one inline setter at all
// three places 317, the index and the surface declared `const` 317 (the same code each). Body unchanged; still
// BLOCKED-BY 0x5b080's expansion at this site.
// M3 lane GC r92 (21 untried compiled single-file fast trials across 2 batches with all 12 matched peers 0x5b080,
// 0x5b040, 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run;
// control 317 at 1597/1589 B, +0x7, fr=0x3e4, 463/463 insns, 53/52 calls, al=346, mk=96; body unchanged): typed views
// for `arg_0`/`local_8`/`local_9`/`local_11`, naming the player count in the high-water check, naming
// `network_session_get_maximum_players`, short-circuiting both `balance_teams_by_count`/`balance_teams` arms without
// `local_25`, naming the identity-loop count, `else if` on the `goto local_28` guards, and naming only the first clock
// start ahead of `time_now()` all tie 317 (`1597 B, 53 calls`); typed views + inlined `local_27` 314 (`1597 B, al=343,
// mk=94`, -3 under keep bar); `return true` in `if (local_12)` alone 350 (`1584 B, 53 calls`); `!local_8 || !local_9`
// on 317 418 (`1582 B, +0x32`, + both clock starts 356 at `1595 B`); `{ 4 }` aggregate copy for kind 4 430 (`1584 B,
// fr=0x400`); naming the second clock start ahead of `time_now()` 432 (`1597 B, mk=89`), both starts (or a two-site
// file-local `__forceinline` elapsed-time helper) 431 (`1601 B, +0x32, mk=84`, matching all 33 opening insns and both
// start loads before `time_now()`; + inlined `local_27` 433); naming a wait bool for the `local_21` check 443 (`1566 B,
// al=319, mk=81`, placing kind-3 in place; + inlined `local_27` 443 at `mk=79`; + both clock starts 413 at `1589/1589 B,
// +0x32, mk=75`; + `else if` leaf-bool validation chain dropping `goto local_28` 419 at `1589/1589 B, +0x27, 51 calls,
// al=294, mk=57`, expanding both `session_state_is_live` sites); a two-site file-local `__forceinline` balance helper
// 1384 (`2320 B, 31 calls`, expanding the surface getters). Still BLOCKED-BY 0x5b080's expansion at this site and
// 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane GA r156 (13 untried compiled single-file fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060,
// 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 463/463 insns, 53/52 calls, al=346, mk=96; body unchanged): outer-scope loop counters
// `local_20`/`local_26`, `local_19` ahead of `local_18`, chained `local_12 = transition = false;` (`al=343`), and
// explicit `local_25 = true`/`else local_25 = false` in `balance_teams` all tie 317 (`1597 B, 53 calls`); outer-scope
// loops + inlined `local_27` 314 (`1597 B, al=343, mk=94`, -3 under keep bar); direct `else` of `!members_ready`
// without `transition = players_match` or `transition = true` (keeping `transition = false` in all 7 failure arms +
// unconditional `session_state_is_live` after the chain) 422 (`1581 B, 53 calls`), + `bool ok` early-exit chain 402
// (`1589/1589 B, 52/52 calls`); separate `bool ready` local for the readiness chain (from `players_match` or `true`)
// both 495 (`1529 B, fr=0x3e0`); `local_19 < local_18` 461 (`1562 B, fr=0x3e0`); file-local `static inline` or ternary
// `__forceinline` elapsed-time helpers both 431 (`1601 B, +0x32, mk=84`); joined `!function_7e210 || (...)` 437
// (`1563 B, +0x32`). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane GA r158 (14 untried compiled single-file fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060,
// 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 463/463 insns, 53/52 calls; body unchanged): guarding the player scan with `local_18 >
// 0`, splitting the first `time_now()` / `-=` alone, naming both opening `function_058d20` bools, tail-merging
// `function_71ff0` into both success arms without the post-branch `if (transition)`, and `byte` flags for `local_12`/
// `transition` all tie 317 (`1597 B, 53 calls`, identical code); tail-merged `function_71ff0` + inlined `local_27` 315
// (`1597 B`, -2 under keep bar); `memset(&local_14)` ahead of `local_7`/`local_8`/`local_9` 320; splitting the second
// `time_now()` / `-=` alone 324; positive `members_ready` arm + `bool ok` replacing `goto local_28` 382 (`1595 B,
// +0x32, 463/463 insns, 52/52 calls`, recovering `arg_0=EBP`/`owner=EBX` entry while expanding only one live-state
// test); scan loop bound from `local_2->player_count` 405 (`1589/1589 B`); hybrid `valid` bool (`else if` missing
// inputs + nested positive `function_7e210`) 432 (`1605 B, 51 calls`); `local_11` read through `arg_0->owner` 463
// (`1610 B`); flat `if/else if` readiness chain jumping to a not-ready label without redundant `transition = false`
// stores 477 (`1543 B, fr=0x3e0`), + `bool ok` 448 (`1553 B, +0x27, 52 calls`). Still BLOCKED-BY 0x5b080's expansion
// at this site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// AC774 (317, nine peers unchanged). At +0x7 the state and owner trade EBP and EBX. Both frames
// are 0x3e4. Take the transition from the completed scan 370, population test 433, both 416.
// Clear on each miss 435, count misses and test the final position 439, hits for the deadline 418.
// Advance at lookup with raw or typed rows 331 each, positive count and exact end 447, signed
// distance from the first row 475. Session bound and roster total 339. Roster bound and session
// total with or without typed rows 279. NOT kept: changed operand, held as a patch. Retail compares
// hits with the roster count at +0x2a9 and reloads the session count for the deadline.
// Hold the session count across the scan 400, both counts 317, session count after ratings or
// nested population test with separate reads 317 each, conditional scan and shared rejection 424.
// Rating as transition 424, explicit rating pass 317, separate final member test 424, restriction
// and limit apart 317, common rejection by reason or short-circuit readiness 405 each, rating after
// wait expiry with a shared member gate 446. All seven still place the wait setter after kind four.
// M3 lane GA r161 (16 untried compiled single-file fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060,
// 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 463/463 insns, 53/52 calls; body unchanged): inline member timeout getter on the surface
// view without `local_27` scores 314 (`1597 B, al=258`, -3 under keep bar); inline progress-state member setter (alone
// or with state/count member getters), `kind = 4` ahead of payload `memset` and `transition = false`, file-local
// always-inline property clear and kind-4 helpers, nested `if (balance_teams(...)) local_25 = true;`, reversed
// `local_16.field_c > local_26` identity loop, high-water `prev_max` local (alone or with `cur_count`), state-0
// `wait_ms` local, two-site always-inline remaining-seconds helper, and `else if (!local_9)` alone all tie 317 (`1597 B`,
// identical code); putting `function_71ff0` plus `goto local_31` inside `if (local_25)` and the identity arm 328
// (`1596 B`); guarded `if (local_16.field_c > 0)` identity `for` loop 334 (`1597 B, 465/463 insns`); positive `!field_360`
// and `player_count ==` (alone or with `local_19 == local_18`) `if/else` readiness arms 424 each (`1581 B`). Still
// BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// F648. At +0x7 the state and owner trade EBP and EBX. Retail counts hits at ESP+0x18,
// here +0x1c. Signed countdown through typed rows with a saved or live count 428/428,
// outstanding entries 418, missing flag starting from the sign 308, held as a patch.
// NOT kept: flag set on a miss and separate cursor, frame 0x3e0 instead of 0x3e4.
// Indexed flag 432, missed count with negative check indexed or typed 428/417,
// indexed outstanding count 423. Match and group mask as one result 413, including
// population 423, those three guarding the hit result 429, separate mask result 334.
// One final mode choice 482, pending mode from reset sites 559, choice after a
// conditional deadline 371, pending mode set on publication 457.
// M3 lane 6 r327 (fast with 0x706f0 and one function of each callee file, all MATCH): the ratings/maximum-players
// test as nested ifs and the body's outer `{ }` block removed 317 each (same code); the live-and-hosted test named
// once for both transition arms 415 (1570 B); the ratings-flag and player-count `transition = false` arms merged with
// `||` 424 (1581 B); the members-ready property cleared whole before `kind = 4` 431. Body unchanged at 317.
// M3 lane 5 r332 (fast screen with 0x58d20, 0x5b040, 0x5b060, 0x5b080, 0x706f0, 0x71e00 and 0x75890, all MATCH): the
// first two arms as early returns 432 (1589 B, the data getter still expanded); the owner read through the
// parameter at each use 463 (1610 B); the two session locals declared the other way round 319; the result flag
// declared inside the outer block 317 (same code); the owner's 0x3c pointer read ahead of the elapsed time 400.
// Diagnostic only: the data getter under one more test 398 (1589 B). Still BLOCKED-BY 0x5b080. Body unchanged.
// M3 lane GA r166 (10 untried compiled fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060, 0x58d20,
// 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls; body unchanged): nesting the early `field_358` / max-players check,
// splitting the state-0 `||` into `if`/`else if`, reading the configuration global through a const pointer in the
// state-0 check, nesting `else` around the `function_1934b0` check, nesting the `function_193470` fallback inside
// `if (!local_25)`, and declaring `local_23` as `unsigned __int64` directly all tie 317 (`1597 B`, same code);
// inlining the deadline sum (`arg_0+0x974` ahead of `local_8+0x59c`) without `local_27` and testing `local_14.kind == 0`
// (alone or with the nested `function_193470` fallback) 314 (`1597 B, al=182, mk=96`, -3 under keep bar); splitting
// `local_21 == 0x7fffffff || local_21 > local_17` into `if`/`else if` 415 (`1589/1589 B, +0x2, fr=0x3e0`); direct
// `local_12 = (arg_0->mode == 3)` at `local_28` 441 (`1613 B`). Still BLOCKED-BY 0x5b080's expansion at this site and
// 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane 15 r239 (fast screens with 0x5b080, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140 and 0x75890, MATCH each
// run; control 317). Forms: the transition flag declared ahead of the timeout flag 317; the match-player record ahead of
// the team map 317; the property value ahead of the team map and record 317; both sessions read through the
// parameter's owner, the owner local kept for its +0x3c pointer, 317 (the same code each); the data getter called
// ahead of the surface lookup 423 (1568 B). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1`
// boundary. Body unchanged at 317.
// M3 lane 15 r247 (fast screens; control 317). Forms: the start-elapsed time written at its one use 415 (1589 B by
// coincidence, the getter still expanded); the high-water elapsed time computed after the missing-input tests 428
// (1581 B); the player-count test ahead of the ratings flag 317 (same code); the deadline test as `local_17 >=
// local_27` 318; the timeout flag at function scope 462 (1601 B). Still BLOCKED-BY 0x5b080 (the only retail caller
// that keeps it out of line). Body unchanged at 317.
// M3 lane GA r179 (12 compiled untried clean single-file fast trials with all 12 matched peers 0x5b080, 0x5b040,
// 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run;
// control 317 at 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls; body unchanged): `dword cur_count` high-water local with
// inlined `local_27` scores 314 (`1597 B`, -3 under keep bar); signed `long` high-water compare, `long *local_11`
// indexing `[2]`/`[4]`, pre-increment on scan and identity loops, live count + pre-increment scan, reversed
// `function_193400(local_8) < local_16.field_358` at both sites, reversed `local_17 < local_21`, and reversed
// `1000 * config < local_10 || config < *(long *)(local_11 + 0x10)` all tie 317 (`1597 B, fr=0x3e4, 53 calls`);
// flipped `> local_17` `if/else` with inlined `local_27` and reversed `function_193400(local_8) >= local_24` at both
// balance checks both 319 (`1597 B`); flipped `local_27 > local_17` `if/else` 322 (`1597 B`); `field_360 != 0` with
// swapped `*(long *)(local_9 + 0x184) != local_2->player_count` 406 (`1597 B`). Still BLOCKED-BY 0x5b080's expansion
// at this site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane GB r185 (14 untried compiled single-file fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060,
// 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls; body unchanged): `do { ... } while (0)` replacing `goto local_28` with
// inlined `local_27` scores 314 (`1597 B`, -3 under bar); swapping only the first or only the second opening guard, a
// file-local inline player-found predicate, typed 12-byte player-id array subscript, `>= 0` in the player scan,
// declaring `local_12` after the high-water update, `do { ... } while (0)` alone, and caching `local_16.field_c` across
// balance and identity all tie 317 (`1597 B, fr=0x3e4, 53 calls`); guarded `do/while` identity loop 319 (`1597 B`);
// naming `remaining = local_27 - local_17` 321 (`1593 B`); splitting `local_14.kind = 0` from payload `memset` at entry
// 400 (`1597 B`); adding the scan predicate directly to `local_19` 430 (`1601 B, +0x27`, recovering `arg_0=EBP` and
// `owner=EBX`); early `return false` on `local_1->type != 11` alone 465 (`1603 B`). Still BLOCKED-BY 0x5b080's
// expansion at this site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane GA r191 (12 untried compiled single-file fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060,
// 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls; body unchanged): `memset(&local_14)` ahead of `local_12`/`transition`,
// default `memset` constructor on `s_session_property_value` (in place or ahead of both bools), swapped `||` order in
// stage-0 escalation, `dword` scan/identity loop counters, top-level `const` on pointer locals, and a multi-use `long *`
// stage pointer (`local_11 + 8`) all tie 317 (`1597 B, fr=0x3e4, 53 calls`); countdown identity loop 328 (`1589/1589
// B`); pointer-walked identity loop 335 (`1598 B`); tail `if (local_12)` ahead of `if (transition)` 354 (`1581 B`);
// `long local_25` 383 (`1597 B`); field-initializing `s_session_property_value` constructor 441 (`1601 B, +0x2,
// fr=0x3e0`). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary. Body unchanged at 317.
// M3 lane GB r194 (12 untried compiled single-file fast trials with all 12 matched peers 0x5b080, 0x5b040, 0x5b060,
// 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run; control 317 at
// 1597/1589 B, +0x7, fr=0x3e4, 53/52 calls; body unchanged): calling existing `function_5a680(local_2, NULL, NULL)`
// for the membership pointer (at its post-clock position, ahead of the first clock, after `memset`, with `function_058d70`
// at both live-state tests, or with an explicit `!= 2` stage-0 guard and `local_25` ahead of `local_24`) and typing
// `local_23` as `dword[2]` with `local_25` ahead of `local_24` all tie 317 (`1597 B, fr=0x3e4, 53 calls`);
// `function_5a680` + inlined `local_27` 314 (`1597 B`, -3 under keep bar); `function_5a680` + sibling
// `SESSION_STATE_IS_LIVE` macro 432 (`1605 B, fr=0x3e4, 51 calls`); `function_5a680` + `bool ok` + `transition = true`
// 441 (`1609 B, fr=0x3e0, 51 calls`), + split `kind3` and `transition = network_session_members_ready` 434 (`1597 B,
// fr=0x3e4, 51 calls`); `function_5a680` + `transition = true` keeping `goto local_28` 440 (`1601 B, fr=0x3e0, 53
// calls`); `function_5a680` + `if (!transition)` timeout / `else` mode-12 without `goto local_31` 478 (`1546 B, +0x10,
// fr=0x3e4, 53 calls`). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary. Body unchanged
// at 317.
// M3 lane 13 r258 (fast screens; control 317 at 1597/1589 B, first +0x7). Forms: the 0x49c8 value assigned inside
// the 0x192e60 argument 317; the players-match result assigned inside its test 317; the first elapsed time as a
// dword compared signed 317; the state-0 reset as two nested ifs 317 (the 317s the same code); the ratings gate
// and the maximum-players gate joined under one `||` 437 (1563 B, first +0x32). Body unchanged at 317; still
// BLOCKED-BY 0x5b080's expansion at this site.
// AC800. Retail expands 0x5b080 at 0x6d380, twice at 0x6d4c0, at 0x6e720 and at the larger 0x7e210.
// The first three callers match with the same file settings, even after eleven other calls. Only 0x717fa
// calls it. Suppressing just that expansion here 466 (diagnostic, NOT kept). The second state then dies
// in EAX, but the frame shrinks to 0x3e0 and both later live checks stay calls.
// Joint host failure or success first 317, short-circuit secondary failure into result 480 (EAX then
// reload into ESI), secondary failure into result after primary success 463, separate failure flags 483.
// Input failure into result before clocks by short circuit or two arms 493, conditional roster 495,
// carrying description failure only 470. After clocks, result 508, positive description arm 459,
// direct failure 468. All seven restore EAX and the call but add a branch or move the read.
// With early input result, separate rating failure 500, common admission 479, skip to timeout 503.
// Late failure or admission 504/476. Two clock origins updated to elapsed values 431 (first +0x32,
// parameter and owner correct), with early admission 443. Member test after both wait and rating,
// or gated by rating acceptance 424, taking the transition from members there 426.
// On common admission, separate member test or rating acceptance 493, member result 494. Expiry as the
// transition 496, with both clock origins 460. These last two have all 52 calls in retail order and
// the 0x3e4 frame, but the roster read is conditional and entry differs. None beats 317.
// M3 lane GA r197 (10 untried compiled clean single-file fast trials with all 12 matched peers 0x5b080, 0x5b040,
// 0x5b060, 0x58d20, 0x706f0, 0x71e00, 0x71ff0, 0x72140, 0x71480, 0x6d380, 0x6d4c0 and 0x75890 MATCH every run;
// control 317 at 1597/1589 B, +0x7, fr=0x3e4; body unchanged): a per-branch host boolean local in both
// `if (!transition)` and `else`, nesting all checks in the `balance_teams` block, and positive-first inner readiness
// checks (`local_21`, `function_1934b0`, `network_session_members_ready`) all tie 317 (`1597 B, fr=0x3e4`, identical
// code); declaring and `memset(&local_14)` right after `local_9` ahead of `local_10` also ties 317 (`1597 B, fr=0x3e4`,
// shifting the zero stores ahead of the first clock read); guarded `do/while` on the player scan alone 347 (`1597 B,
// +0x2, fr=0x3e0`) and on both player scan and identity loops 349 (`1597 B, +0x2, fr=0x3e0`); `local_14 = { 0 }` with
// inlined `local_27` and duplicating `arg_0->mode == 3` into all four failure arms to drop `local_28:` both 400
// (`1597 B, fr=0x3e4`); `local_2->state >= 3 && local_2->state <= 8` at both late live-state sites 432 (`1605 B,
// fr=0x3e4`); and `transition = true` with a flat `if (!network_session_players_match(...)) ... else if ...` chain
// 440 (`1601 B, +0x2, fr=0x3e0`). Still BLOCKED-BY 0x5b080's expansion at this site and 0x75890's `/Ob1` boundary.
// Body unchanged at 317.
// @retail 0x71730
bool __stdcall function_71730(c_session_state_matchmaking *arg_0)
{
	bool local_3 = false;
	{
		s_session_owner *local_0 = arg_0->owner;
		c_class_58d20 *local_1 = local_0->session_a;
		c_class_58d20 *local_2 = local_0->session_b;
		if (local_1->type == 11)
		{
			if (!local_1->function_058d20())
			{
				function_71e00(arg_0);
			}
			else if (!local_2->function_058d20())
			{
				arg_0->mode = 14;
				local_3 = true;
			}
			else
			{
				long local_7 = local_2->get_value_49c8();
				s_surface_description *local_8 = function_192e60(local_7);
				byte *local_9 = local_2->get_data_4a00();
				long local_10 = time_now() - arg_0->unknowna68;
				byte *local_11 = *(byte **)((byte *)local_0 + 0x3c);
				bool local_12 = false;
				bool transition = false;
				long local_15[16];
				s_71730 local_16;
				s_session_property_value local_14;
				memset(&local_14, 0, sizeof(local_14));
				if ((dword)local_2->player_count > *(dword *)((byte *)arg_0 + 0xa6c))
				{
					*(dword *)((byte *)arg_0 + 0xa6c) = local_2->player_count;
					*(long *)((byte *)arg_0 + 0xa70) = time_now();
				}
				long local_17 = time_now() - *(long *)((byte *)arg_0 + 0xa70);
				if (!local_8)
				{
					arg_0->mode = 7;
					local_3 = true;
					goto local_28;
				}
				if (!local_9)
				{
					arg_0->mode = 7;
					local_3 = true;
					goto local_28;
				}
				if (!function_7e210(local_2, (s_matchmaking_ratings *)&local_16))
					goto local_28;
				if (local_16.field_358 > function_193400(local_8) &&
					*(long *)(local_9 + 0x184) == network_session_get_maximum_players(local_2))
					goto local_28;
				if (*(long *)(local_11 + 8) == 0 &&
					(local_10 > g_network_configuration.value1a4 * 1000 ||
					 *(long *)(local_11 + 0x10) > g_network_configuration.value1a0))
					*(long *)(local_11 + 8) = 2;
				transition = network_session_players_match(local_1, local_2);
				if (transition)
				{
					if (local_16.field_360)
						transition = false;
					else if (local_2->player_count != *(long *)(local_9 + 0x184))
						transition = false;
					else
					{
						long local_18 = *(long *)(local_9 + 0x184);
						long local_19 = 0;
						for (long local_20 = 0; local_20 < local_18; local_20++)
							if (network_session_find_player(local_2, (const dword *)(local_9 + 0x188 + local_20 * 12)) != NONE)
								local_19++;
						if (local_19 != local_18)
							transition = false;
						else
						{
							long local_21 = function_1931d0(local_8, local_2->player_count);
							if (local_21 == 0x7fffffff || local_21 > local_17)
							{
								transition = false;
								session_property_value_set_kind3(&local_14, (local_21 - local_17) / 1000);
							}
							else if (function_1934b0(local_8) && local_16.field_358 > function_193400(local_8))
								transition = false;
							else
							{
								dword local_22;
								if (!network_session_members_ready(local_2, &local_22))
								{
									transition = false;
									memset(&local_14.value04, 0, sizeof(local_14) - sizeof(local_14.kind));
									local_14.kind = 4;
								}
							}
						}
					}
				}
				if (!transition)
				{
					if (session_state_is_live(local_2) && local_2->flag49e8)
						local_12 = true;
				}
				else
				{
					if (!(session_state_is_live(local_2) && local_2->flag49e8))
					{
						s_session_id local_23;
						function_73ae0((unsigned __int64 *)&local_23);
						network_session_host_set_id49f0(local_2, &local_23);
					}
					if (*(long *)(local_11 + 8) != 1)
						*(long *)(local_11 + 8) = 1;
					transition = function_72140(arg_0);
					if (transition)
					{
						if (function_1934b0(local_8))
						{
							long local_24;
							bool local_25 = false;
							if (balance_teams_by_count(local_16.field_c, local_16.field_194,
								function_193440(local_8), function_193370(local_8), function_1934d0(local_8),
								function_1933d0(local_8), function_1933a0(local_8), true, &local_24) &&
								local_24 <= function_193400(local_8))
								local_25 = balance_teams(function_193440(local_8), function_193370(local_8),
									function_1934d0(local_8), function_1933d0(local_8), function_1933a0(local_8),
									true, local_16.field_c, local_16.field_194, local_16.field_d4, true, local_15);
							if (!local_25 && !function_193470(local_8))
							{
								if (balance_teams_by_count(local_16.field_c, local_16.field_194,
									function_193440(local_8), function_193370(local_8), function_1934d0(local_8),
									function_1933d0(local_8), function_1933a0(local_8), false, &local_24) &&
									local_24 <= function_193400(local_8))
									local_25 = balance_teams(function_193440(local_8), function_193370(local_8),
										function_1934d0(local_8), function_1933d0(local_8), function_1933a0(local_8),
										false, local_16.field_c, local_16.field_194, local_16.field_d4, true, local_15);
							}
							if (!local_25)
							{
								transition = false;
								local_12 = true;
							}
						}
						else
						{
							for (long local_26 = 0; local_26 < local_16.field_c; local_26++)
								local_15[local_26] = local_26;
						}
						if (transition)
						{
							function_71ff0(arg_0, local_7, (const s_match_player_list *)&local_16, local_15);
							goto local_31;
						}
					}
				}
				goto local_30;
			local_28:
				if (arg_0->mode == 3)
					local_12 = true;
			local_30:
				{
					long local_27 = *(long *)((byte *)local_8 + 0x59c) + *(long *)((byte *)arg_0 + 0x974);
					if (local_27 <= local_17)
						local_12 = true;
					else
					{
						if (!local_14.kind)
							session_property_value_set_kind2(&local_14, (local_27 - local_17) / 1000);
						network_session_host_set_data49cc(local_2, (const dword *)&local_14);
					}
				}
				if (transition)
				{
			local_31:
					network_session_set_mode(local_1, 12);
					local_3 = true;
				}
				if (local_12)
				{
					if (*(long *)(local_11 + 8) != 1)
						*(long *)(local_11 + 8) = 1;
					network_session_set_mode(local_1, 6);
					local_3 = true;
				}
			}
		}
	}
	return local_3;
}
