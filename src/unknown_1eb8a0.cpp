#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_123b30.h"
#include "kill_volumes.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector2f_normalize.h"
#include <math.h>
#include <string.h>

// @flags /O2 /Ob1 /arch:SSE /Gr

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* a timed follow/ease state: counts ticks (counter) towards a duration */
struct s_ease_state
{
	long ticks_left;
	long counter;
	long duration;
	bool fast;
	bool active;
	bool limited;
	byte pad0f;
	point3f start;
	vector3f impulse;
	real alignment;
	real distance;
	point3f target;
	vector3f direction;
	real limit;
	bool settled;
	byte pad4d[3];
	real settle_distance;
	real settle_minimum;
	vector3f field58;
};

// @retail 0x1eb640
void function_1eb640(s_ease_state *state)
{
	state->distance = 0.0f;
	state->counter = 0;
	state->duration = 0;
	state->ticks_left = 0;
	state->fast = false;
	state->active = false;
	state->limited = false;
	state->impulse = *g_4687a4;
	state->alignment = 0.0f;
	state->target = *g_468788;
	state->direction = *g_4687a4;
	state->settled = false;
	state->settle_distance = 0.0f;
	state->settle_minimum = 0.0f;
	state->start = *g_468788;
	state->limit = 0.0f;
	state->field58 = *g_4687a8;
}

struct s_ease_output
{
	dword flags;
	byte unknown04[8];
	vector3f position;
};

real function_30bf0(vector3f *v);
real magnitude3d(vector3f const *v);

struct s_direction_rotation_input
{
	byte field_0[0x14];
	dword flags;
	byte field_18[0xac - 0x18];
	vector3f direction;
	byte field_b8[0xf4 - 0xb8];
	vector3f forward;
	vector3f up;
};

PRIVATE __forceinline void rotate_direction(vector3f *vector, const vector3f *axis, real sine, real cosine)
{
	real dot = dot3f(vector, axis);
	real projected = dot * (1.0f - cosine);
	real cross_i = vector->j * axis->k - vector->k * axis->j;
	real cross_j = vector->k * axis->i - vector->i * axis->k;
	real cross_k = vector->i * axis->j - vector->j * axis->i;
	vector->i = vector->i * cosine + projected * axis->i - cross_i * sine;
	vector->j = vector->j * cosine + projected * axis->j - cross_j * sine;
	vector->k = vector->k * cosine + projected * axis->k - cross_k * sine;
}

// @retail 0x1ecf50
void function_1ecf50(vector3f *forward, vector3f *up, s_direction_rotation_input *input)
{
	if (!(input->flags & 0x40))
	{
		real dot = dot3f(&input->up, &input->direction);
		dot = PIN(dot, -1.0f, 1.0f);
		if (!(fabs(dot - 1.0f) < 0.0001f))
		{
			real cosine = PIN(dot, -1.0f, 1.0f);
			real angle = (real)acos(cosine);
			if (angle != 0.0f)
			{
				vector3f axis;
				cross3f(&input->up, &input->direction, &axis);
				if (function_30bf0(&axis) != 0.0f)
				{
					*up = input->up;
					*forward = input->forward;
					rotate_direction(up, &axis, (real)sin(angle), (real)cos(angle));
					rotate_direction(forward, &axis, (real)sin(angle), (real)cos(angle));
					function_30bf0(up);
					function_30bf0(forward);
				}
			}
		}
	}
	else
	{
		*forward = input->forward;
		*up = input->up;
	}
}

struct s_ease_input
{
	byte field_0[0xc];
	long object_index;
	byte field_10[0xbc - 0x10];
	bool update;
	byte field_bd[3];
	point3f target;
	vector3f velocity;
	real time;
	byte field_dc[0xe8 - 0xdc];
	point3f position;
	byte field_f4[0x118 - 0xf4];
	vector3f direction;
	vector3f reference_velocity;
};

bool function_109fd0(long object_index, vector3f *velocity);
void function_1eb8a0(s_ease_state *s, bool update, vector3f *a, point3f *b,
	s_ease_output *out, real dt, vector3f *d, vector3f *q, point3f *pos);

// @retail 0x1eb6f0
void function_1eb6f0(s_ease_input *input, s_ease_state *state, s_ease_output *output)
{
	s_ease_state *const *state_reference = &state;
	vector3f velocity = input->velocity;
	vector3f reference = input->reference_velocity;
	vector3f object_velocity;
	bool relative = function_109fd0(input->object_index, &object_velocity);
	if (relative == true)
	{
		reference.i -= object_velocity.i;
		reference.j -= object_velocity.j;
		reference.k -= object_velocity.k;
		velocity.i -= object_velocity.i;
		velocity.j -= object_velocity.j;
		velocity.k -= object_velocity.k;
	}
	real squared = velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i;
	if (squared > 6.25f)
	{
		double scale = 2.5f / sqrt(squared);
		velocity.i = (real)(velocity.i * scale);
		velocity.j = (real)(velocity.j * scale);
		velocity.k = (real)(velocity.k * scale);
	}
	function_1eb8a0(*state_reference, input->update, &velocity, &input->target,
		output, input->time, &input->direction, &reference, &input->position);
	if (relative)
	{
		s_ease_output *result = output;
		result->position.i += object_velocity.i;
		result->position.j += object_velocity.j;
		result->position.k += object_velocity.k;
	}
}

// score 567 (was 603): GB r1 plain-confirmed 603 -> 567 (2877/2881 B, exact 734/734 insns, all 17 other file functions MATCH): void return, s->counter++ with closing test reading the field, inline PIN((double)s->alignment * 1.5, 0.75, 3.5) inside step (moves pops ahead of closing test), g_510c54 read consistently at every use (no globals local), one-use ticks dropped at all three vector3f_scale calls, and existing vector3f_add_scaled(&qr, &nq, back, position) at both settle arms. Still differs: q vs d in EBX at entry, 12/8 factor selected before t at the three clamps, and output ramp schedule.
// GB32 (not kept): 527 (2868/2881 B) with the existing vector helpers (vector3d_from_points3d, vector3f_scale,
// vector3f_add_scaled, dot3f), a 4-use rate local and a 2-use rem_cnt, but only together with match-only forms: the
// 12/8 factor ahead of t with each clamp as one ternary rereading rate * k, `vector3f qr = *(counter == 0 ? g_4687a4
// : q)`, lo and hi split into `* 3.f` then `*= 0.5f`, the settled branch first under `if (0.001f >= e3)`,
// `!(4.f >= ...)` and a one-use rem_ticks. The helper calls and named locals alone, with main's clamps and branch
// order, score 716 (fast check at review). vector3f_add on delta + impulse reaches 522, but its first use in this
// file loses 0x24cf66.
// M3 lane GA r16 (42 fast trials with 0x1eb6f0, 0x1ed4a0, 0x30bf0; control 567, 2877/2881 B, +0x9, al 698, mk 419; body unchanged): MAJOR STRUCTURAL LEAD (b2_06/b4_03/b4_07): __forceinline 3-call ease_step_speed(bool fast, real dist) + 2-call ease_ramp_ticks + direct s->limit + vector3d_from_points3d(pos, b, &delta) + vector3f_scale impulse + vector3f_add delta + target ptr + vector3d_from_points3d refreshes + active vector3f_add_scaled + unfolded 3.0f/0.5f + `vector3f qr = *(counter == 0 ? g_4687a4 : q);` recovers ALL THREE retail callee-saved entry homes (`sub esp, 0x24`, `q` in EBX, `pos` in EBP, `g_510c54` in EDI) WITH `0x1eb6f0 MATCH`, `+0x28` first diff, exact `cmove ebx`, exact `k`-first + `neg cl`, exact `mov ebx, [esp+0x40]` reload after first 0x30bf0, and byte-identical epilogue WITHOUT any component-copy `*position = *q`! Scores: b2_06 644 (2858 B, +0x28, al 488, mk 172); + `!(0.001f < e3)` + early-ret step + `delta *= dt/len` (b4_03) 720 (2870 B, al 480, mk 148); + `rate` local + `dot3f(&s->direction, q)` + `!(4.f >= ...)` (b4_07) 718 (2875 B, al 463, mk 152); minimal cmove subset (b4_08) 622 (2863 B, al 510, mk 181, all 3 entry regs + 0x1eb6f0 MATCH); without volatile cnt (b3_06) 758 (al 485, mk 152). Remaining shifts on lead: hoisted `xorps xmm6, xmm6` (0.0f outranks 3.0f by 1 ref), 1-2 insn extra in clamp `e`, and 3-4 insn `movaps` in delta scaling. Other trials: up/down half sep 609 (mk 271); unfolded 3/0.5 + e3 inv 625 (novol 690); active vector3f_add_scaled 659 (al 603, mk 262); + target/dir 688 (mk 231); non-forceinline ramp_ticks 1024-1040 (2576 B); impulse scale+add+target+active_as 600 (mk 210); PIN step / comp_qr without cmove_qr lose 0x1eb6f0 (662-746, mk 162-179).
// M3 lane GB r3 (fast with 0x1eb6f0, 0x1ed4a0, 0x30bf0; control 567, 2877/2881 B, +0x9, aligned 698, masked 419; 31 trials, body unchanged): 3-caller forceinline step helper (if-form) + vector3f_scale impulse + component-copy *position = *q 730 (+0x11, al 563, mask 426, 0x1eb6f0 MATCH: q takes EBX, pos EBP, frame 0x24); plus direct s->limit, vector3f_add impulse, vector3d_from_points3d dir refreshes, vector3f_scale qr and !(0.001f >= e3) 704 (2854 B, +0x11, al 483, mask 310, 0x1eb6f0 MATCH; d takes EDI instead of g_510c54, epilogue byte-identical); step helper without component copy breaks 0x1eb6f0 (score 22: 708/656/759/704/743, best al 470, mask 306). Individual on 567 base (all companions MATCH): direct s->limit 681; unfolded 3.0f/0.5f remain schedule 689 (recovers xmm7=3.0f, xmm6=0.5f), with direct limit 685, dw/de only 673, ramp/round helpers 696; vector3f_scale impulse 613; vector3d_from_points3d dir refreshes 678 (al 575, mask 401); retail e3/duration compares 641/647; vector3f_add_scaled ramp 681; inline settle one-use locals / drop back only 586 (2880 B, al 656, matches settle arm 2), + !(0.001f >= e3) 634; vector3f_scale qr 701 (+ settle 698); dot3f both/second 682/568; component-copy *position = *q 662; magnitude3d/vector3f_scale/vector3f_add_scaled on delta & target 668/668/688/653; direct s->counter / length before nq 567 (same code).
// Earlier 603 (was 603): r131, m3 lane 1 r154 and lane 16 r179 unchanged (delta helper forms below; r154 and r179 just above the marker). M3 lane 14 r105 put the settling align through the existing dot3f
// r131 and r232 unchanged (delta helper forms below). M3 lane 14 r105 put the settling align through the existing dot3f
// MiniMax D (11-20, run 131): no new form, no lower score (603, 2885 bytes against retail's 2881): retail keeps q (the fourth stack argument) in EBX and reads d from its stack slot at each use, this build keeps d in EBX, and retail's fallback for the missing pointer is a conditional move where this build branches and reloads; the named pointer fallback, the fallback at each component and the field-by-field position copy measure 666, 649 and 648.
// The score was 636 before the settle factor.
// (plain 622 -> 603, 2885 B). Earlier: the settle factor held as a double (retail keeps it on the x87 stack for the step product,
// MiniMax E (11-16): no new form, no lower score (622 plain, 614 fast): retail keeps q (the fourth stack
// argument) in EBX and reads d from its stack slot at each use, this build keeps d in EBX, and the first clamp
// still computes t before the 12/8 factor is selected; a named local copy of q at the function entry (732) and
// one just before the output copy (665) both score worse and both leave d in EBX, so the body is unchanged.
// MiniMax I (11-17): no new form, no lower score (622 plain, 614 fast): retail keeps q, the fourth stack argument, in EBX from the activation block on (its fallback is the cmove ebx, [0x4687a4]) and reads d from its stack slot at each of its five uses, this build keeps d in EBX and reloads q, and d is used here four times against q's three, so the choice is not reachable from the source; the body is unchanged.
// Earlier at 622 (was 622; 636 before): the settle factor held as a double (retail keeps it on the x87 stack for the step product,
// Earlier score 622 (was 622; 636 before): the settle factor held as a double (retail keeps it on the x87 stack for the step product,
// Earlier heading: 622 (was 622; 636 before the settle factor): the settle factor held as a double (retail keeps it on the x87 stack for the step product,
// `fld [rate]; fmul st(1)`, and copies nq with integer moves). Still: q in EBX at entry (ours d), the 12/8 factor
// selected before t in each clamp, xmm homes and coefficient schedules.
// MiniMax G (11-14): no new form, no lower score (636): retail keeps q (the fourth stack argument) in EBX from entry
// and reads d from its stack slot at each use, this build keeps d in EBX; the first clamp still computes t before the
// 12/8 factor is selected into xmm1 (retail selects the factor first) and the xmm homes and coefficient schedules
// still differ.
// MiniMax G (11-12): no new form, no lower score (636): nothing new this round; the first clamp still computes t before the
// 12/8 factor is selected into xmm1 (retail selects the factor first), as the earlier note describes.
// MiniMax G (11-12): no new form, no lower score (636): the first clamp still computes t before the 12/8 factor is
// selected into xmm1 (retail selects the factor first), and the q/d EBX weight and the impulse's fast flag are as
// the earlier note describes.
// MiniMax G (11-11): no new form, no lower score (636); retail keeps q (the fourth stack argument) in EBX from entry and reads d
// from its stack slot at each use while this build keeps d in EBX; the frame size 0x24 and the clock register agree, but the xmm
// homes and the coefficient schedules still differ, and retail builds each zero with its own xorps where this build shares one
// function-wide zero.
// earlier 636 (was 636): earlier 636 (was 642); retail keeps q (the fourth stack argument) in EBX from entry and reads d from its stack
// earlier 642; retail keeps q (the fourth stack argument) in EBX from entry and reads d from its stack
// slot at each use; ours keeps d in EBX. Frame 0x24 and clock EDI agree; xmm homes and coefficient schedules remain.
// retail keeps q in EBX from entry (reloading it after the activation copies, where EBX serves
// a copy) and reads d from its stack slot at each use; ours keeps d in EBX. Frame 0x24 and clock EDI agree; the
// speed-factor selection order, direction/sample homes and coefficient schedules remain.
// MiniMax I (11-10): copying q into qr field by field (q->i, q->j, q->k) instead of one vector copy gives 636 (was 646)
// at 2880 bytes; the d slot still takes EBX where retail keeps q, and the coefficient schedule still differs.
// MiniMax h (11-05): the argument order is right (d in the third stack slot, q in the fourth, position in the fifth); retail copies the q slot into EBX and reads d from its own slot at each use, ours copies the d slot, and assigning the fallback pointer with a ternary instead of an if gives 642 with the same code, so no new form is kept.
// MiniMax A (11-04): no new form, no lower score; retail branches on the fast flag before the rate multiply and loads the
// constant there, ours multiplies first (642, same code).
// Earlier 646 (was 642; the settling-ratio fix took 642 to 646): retail keeps q (the fourth stack argument) in EBX from entry (reloading it after the
// Earlier 636 (was 642): retail keeps q (the fourth stack argument) in EBX from entry (reloading it after the
// Earlier 646 (was 642; the settling-ratio fix took 642 to 646): retail keeps q (the fourth stack argument) in EBX from entry (reloading it after the
// Earlier at 636 (was 642): retail keeps q (the fourth stack argument) in EBX from entry (reloading it after the
// Earlier at 646 (was 642; the settling-ratio fix took 642 to 646): retail keeps q (the fourth stack argument) in EBX from entry (reloading it after the
// Earlier at 642: retail keeps q (the fourth stack argument) in EBX from entry (reloading it after the
// Earlier (642): retail keeps q (the fourth stack argument) in EBX from entry (reloading it after the
// activation copies) and reads d from its stack slot at each use; ours keeps d in EBX from entry. Frame 0x24
// and clock EDI agree; direction/sample homes and coefficient schedules remain.
// MiniMax E run 26: retail passes the state in ESI and the update flag in AL and reads its first argument from a different stack slot than the fastcall form ours compiles to; the declaration and the /Gr convention are fixed, so the prologue and every stack-relative access stay four bytes off and the direction/sample homes and the coefficient schedule still differ.
// Earlier: frame 0x24 and clock EDI agree; direction/sample homes and coefficient schedules remain.
// frame 0x24 and clock EDI agree; direction/sample homes and coefficient schedules remain.
// Earlier convention form: retail passes the state in ESI and the update flag in AL and reads its first argument from a different stack slot than the fastcall form ours compiles to; the declaration and the /Gr convention are fixed, so the prologue and every stack-relative access stay four bytes off and the direction/sample homes and the coefficient schedule still differ.
// Earlier: frame 0x24 and clock EDI agree; direction/sample homes and coefficient schedules remain.
// The stack layout agrees with the matched caller 0x1eb6f0 (out, dt, d, q, pos; state ESI, update AL, a ECX,
// b EDX); retail loads q into EBX at entry (and again after the first normalize), ours d.
// Earlier (merged stacked note, was 642 -> 642), MiniMax E run 26: retail passes the state in ESI and the update flag in AL and reads its first argument from a different stack slot than the fastcall form ours compiles to; the declaration and the /Gr convention are fixed, so the prologue and every stack-relative access stay four bytes off and the direction/sample homes and the coefficient schedule still differ.
// Earlier: Frame 0x24 and clock EDI agree; d/q homes and scalar schedules remain. Native
// Frame 0x24 and clock EDI agree; direction/sample homes and coefficient schedules remain.
// Frame 0x24 and clock EDI agree; direction/sample homes and scalar schedules remain.
// Frame 0x24 and clock EDI agree; d/q homes and scalar schedules remain. Native
// frame 0x24 and clock EDI agree; vector argument homes, scalar schedules and counter return differ.
// clock register recovered by capped-use coefficient lifetimes; vector argument homes,
// Frame 0x24 and clock EDI agree; d/q homes and scalar schedules remain. Native
// selected vector 689; selected vector arms 674; workspace role names 660; wide failure on guarded
// coefficients 671; native counter increment 665.
// Earlier: clock register recovered by capped-use coefficient lifetimes; vector argument homes,
// scalar schedules and counter return still differ; tried initial output native copy 745; normalizer
// workspace native copy 709; existing displacement scale 750; native target displacement 709; native output
// scale loops 733; native qr post clamp coefficient 719; native qr guarded coefficients 660; coefficient
// reference lifetime 739; coefficient direction lifetime 666; coefficient both input lifetimes 743.
// Earlier vector argument homes and clock differed in the 0x24 frame.
// Void return 708; native failure 716; input role names 709;
// native extra ticks 709; vector memmove 730.
// vector argument homes still differ; selected velocity pointer 685;
// Earlier: vector argument homes still differ; selected velocity pointer 685;
// activation velocity snapshot 786 (caller lost); contiguous velocity scale 660;
// fast-byte observations 660; integer remaining-tick test 699.
// Ordinary counter conversion on guarded-coefficient body 710; indexed activation displacement 667;
// interleaved displacement/sample loop 696; target-coordinate loop 699; impulse-coordinate loop 661.
// Frame 0x24 and clock EDI agree; vector argument homes and scalar schedules remain.
// Frame 0x24 and clock EDI agree; vector argument homes and scalar schedules remain. Shared output scale 660; shared sample scale 680; capped-length initializer 660; shared limit predicate 690; conditional flag store 674 (fast).
// Frame 0x24 and clock EDI agree; vector homes and scalar schedules remain. Shared
// Earlier: Frame 0x24 and clock EDI agree; vector argument homes and scalar schedules remain. Shared output scale 660; shared sample scale 680; capped-length initializer 660; shared limit predicate 690; conditional flag store 674 (fast).
// Earlier: Frame 0x24 and clock EDI agree; vector homes and scalar schedules remain. Shared
// output counter 706; computed activation alignment 710; impulse-add loop 687; active target advance loop
// 698; active target extension loop 700 (fast); matched caller preserved.
// Round 171 reduced/plain control 660: target cursor 708; direction cursor 701; impulse cursor 666;
// target/direction 735; target/impulse 711; direction/impulse 698; all state cursors 722; activation limit
// once 648 (plain, kept).
// Consistent live clock 662; normalized/remaining/both native vector values 698/660/698;
// live clock with normalized/remaining/both values 700/662/700; entry normalizer workspace 660.
// Native fallback vector assignment 642 kept; activation mode once 684; conditional coefficients 824;
// copy/mode 670; copy/coefficients 824; mode/coefficients 812; all three 807; fallback memcpy 642.
// Shared activation/direction/sample/settling dot products 642/643/676/640; all products 667;
// complete shared squared lengths 664; products with lengths 665, with initial point difference 719.
// Named acceleration terms 716; three clamp assignments 664; normalization length first 675;
// terms/clamps 763; terms/length 738; clamps/length 695; all 781; clamped headroom 751 (fast).
// Round 134: final flag-word workspace with early coefficient masks 0/1/2/3/4/5/6/7
// 648/694/716/695/648/692/716/695; original counter and caller preserved.
// Readonly input d/q/both/a/b/pos/b-pos/all contracts: eight forms 642 each.
// Initial component orders ikj/jik/jki/kij/kji 639/642/637/644/642; scale orders ikj/jik/jki 642/642/642.
// Round 324: shared ramp time 665; third time 642; ramp/third 665; remaining distance 683; ramp/remaining 682;
// third/remaining 683; all scalar workspaces 682; displacement workspace 665.
// Round 376: Continuation status at entry in bool/byte/short/long 643/643/648/647; at output
// phase 687/687/687/686. Original failure status, counter and caller preserved.
// Round 237: One rate observation everywhere 742; native integer ticks 642, both 742;
// ticks at each field use 663, with reused rate 718; rate with all left/right factors
// 742/742, native ticks and all left factors 742. Original clock scalar forms restored.
// Output displacement/scale schedules ikj/jik/jki/kij/kji 641/643/642/644/644;
// displacement-first, scale-first and scale-first per axis 642/642/642 (fast); caller matched.
// Round 78 (fast; aligned rows in brackets, baseline 757): retail keeps q in EBX (`cmove ebx` for the
// fallback) and reads d from the stack at each use, and selects the 12/8 factor before t in all three
// clamps. `*(counter == 0 ? g_4687a4 : q)` 686 [787] (gives the cmove, d keeps EBX); factor before t in
// all three clamps 743 (the first one loads s->fast into CL in the first pass, b leaves the register
// arguments and the matched caller 0x1eb6f0 breaks); in the third only 642 [749]; in the second and
// third 670 [559] (2864 bytes, caller kept); third plus the pointer select 686 [779].
// Round 380: Three-use capped-time helper with scaled/source input and state-field/Boolean mode: joined result 642/680/680/680; terminal results 685/684/684/684. Original phases restored; caller matched in every trial.
// Round 384: complete output-phase direction/target/duration/direction-target/direction-duration/
// target-duration/all state observations 690/693/667/731/704/711/736; all with the reused counter 756.
// Every snapshot and original body restored; exact caller preserved throughout.
// Round 168: Shared initial difference/impulse addition/direction refresh in seven subsets
// 679/644/665/664/662/677/648; all plus initial vector assignment 657. Assignment alone
// and with initial difference/addition/refresh 644/676/659/664. Original snapshots, math,
// counter result, qualification and exact caller restored.
// Round 268: Shared two-phase rise/fall/count workspaces, seven subsets, then all with the remaining-
// time workspace: 642/642/642/642/642/642/642/683. Original body restored.
// Round 189: original velocity observed at the first output producer, native at-use/entry
// value and output readback with conditional/native zero 661/661/687/676; each with the
// shared output dot 670/670/672/668. Original observations, math and counter result restored.
// Round 290: Native dword/word/byte/signed-byte completion fields with original result arms all
// 642; direct ordered completion stores 744/648/646/646. Original executable source restored.
// Round 427: reuse the existing capped length for distance publication, with shared-cap
// predicate/complete step arms/complete count arms masks 0..7: 667/705/671/711/701/722/704/708.
// Original selection, predicates, count producers, observations and complete body restored;
// exact caller preserved in all eight trials; direction/sample homes remain.
// DL202: Shared duration-count producer with joined/terminal/conditional results and remaining-distance
// initializers 703/708/681/703/681/708; native output arguments 642/708.
// Complete supplied-direction native/const/setter/CRT observations 731/731/743/731,
// frame 0x2c and caller loss in each. Original 0x24 frame, inputs, qualifiers and caller restored;
// direction/sample residence and coefficient schedules remain.
// DL210: native active/limited/settled byte declarations, masks 1-7, then all with fast; existing completion bit helper in value/arm
// forms; scores 642/649/649/642/642/649/649/649/642/642. Original source forms restored.
// Output sample/displacement/normalizer declarations before output acquisition, seven subsets 642 each;
// all with the activation workspace declared at entry 642. Original initializers and complete body restored.
// Round 259: ordered complete activation/direction/sample dot accumulators, subsets 1..7,
// then all with the settling accumulator: 671/642/681/665/683/642/681/681. Original sums,
// inherited counter qualification, body and exact caller restored; direction/sample homes remain.
// Round 129 (lane 5, fast, caller checked): both activation length sums written j, k, i 642 (same x87 order:
// it follows the delta components' first assignment); the first clamp's 12/8 factor before t 718 (2861 B,
// caller lost); the first clamp as PIN with the cap inline 761 (2914 B); the activation target through a
// point-along-vector helper 668 (2883 B), with the direction refresh through vector3d_from_points3d 670
// (both blocks then store through eax/edi as retail, EBX unchanged); both direction refreshes through
// vector3d_from_points3d 665 (2888 B).
// Round 326: complete sampled input at its projection producer, working/separate values and
// branch/conditional zero fallback 685/706/689/689; those graphs with early second/third factors
// 651/663/678/678. Original observations, expression trees and body restored; direction/sample homes remain.
// Round N274: Existing scaled vector addition at ramp/first-settling/second-settling output
// producers, subsets 1..7, 677/642/677/642/677/642/677; all with shared output displacement 677.
// Original sample observations, output math, inherited counter qualification and body restored.
// Round 66 (lane 9, fast, caller 0x1eb6f0 matched in each): d read through `vector3f *const *` at every use 673
// (d still takes EBX); q left unchanged with the fallback selected into a separate pointer for the copy 662; the
// output position copied through `out->position` before the position pointer 642; the w dot before the counter
// read 642; the counter conversion without `volatile` 671 (2860 bytes).
// Round 25 (lane 18, fast; aligned counts by difflib in brackets, original [757]): the first clamp's speed
// factor selected before t 718 [630], caller 0x1eb6f0 0 -> 22 (the factor byte takes CL, so a leaves ECX and
// b goes to the stack); the first two clamps so 744 [601], caller 22 (our s->fast load is CSE'd from the first
// clamp to the duration; retail loads it three times, AL/CL/AL); s->limit read at each use (retail reads it
// four times) 689 [734]; with the second clamp's factor first 719 [581]; with the output clamp's too 719
// [573]. Callers kept in the last three. Original body restored.
// Round 277: standard minimum/maximum/alignment-pin families, subsets 1..7,
// 718/752/751/829/868/895/880; all with failure constant first 880. Alignment-pin
// graphs also lose the exact caller; original body, helpers and 0x24 frame restored.
// Round N284: Ramp-admission orders settled-ticks-distance/distance-settled-ticks/
// distance-ticks-settled/ticks-settled-distance/ticks-distance-settled 642/696/696/695/696;
// nested settled/distance/ticks gates 642/696/695. Original sample, comparisons,
// counter result and complete body restored; exact caller preserved throughout.
// Round N274: Existing scaled vector addition at ramp/first-settling/second-settling output
// producers, subsets 1..7, 677/642/677/642/677/642/677; all with shared output displacement 677.
// Original sample observations, output math, inherited counter qualification and body restored.
// DL225: alias-safe library direction copies at activation/refresh/angular fallback,
// masks 1..7: 700/716/718/700/718/706/728; all with initial output copy 755. All restored;
// frame 0x24 and clock EDI agree, but direction rather than sample still takes EBX at +9.
// Round 235: Sample value observed before update, native/const/library/components
// 758/758/758/774; conditional zero fallback 750/750/750/776.
// All lose caller 0x1eb6f0; frame 0x24 remains, incoming sample/update and clock roles change.
// Original observation points, counter result, helpers and complete body restored.
// DL228: native output-record return with joined/terminal exits, direct output and field-counter
// subsets 641/641/696/696/643/643/699/699; direct-output graphs lose the exact caller.
// One-point reductions rejected; original counter result, output pointer and body restored.
// DL230: native complete squared lengths at activation/remaining displacement/sample, seven subsets: 680/642/668/642/680/642/666/670.
// Last form also names the complete direction dot at its comparison; original expressions restored.
// DH277: complete native component-square products at activation/displacement/sample sites, subsets 1-7,
// 683/642/671/642/683/642/671; complete ordered sums 668. Unlike whole squared-length names, all product
// terms were explicit; all restored with original 0x24 frame, inputs, counter qualifier and exact caller.
// Round 60 (m3 lane 1, fast, caller 0x1eb6f0 checked): dot3f for the three dot products with d 641 (2872 bytes, d
// keeps EBX), with the operands reversed 641, with q's too 667; alone at the activation alignment / the 0.866 test /
// the settling align 642/643/640; the speed factor selected at the top of the activation block 671, before t with the
// clamp as one ternary chain 716, before t with the cap at both uses 718 (all three lose the caller: the fast byte takes
// CL, so a leaves ECX); diagnostics (reverted forms): every use of d through a `vector3f *const &` 673, d's pointee
// through a const reference 686 (d keeps EBX in both). Retail reloads q into EBX after the first normalize call (EBX
// is a copy scratch in the activation block) and reads d from its slot at each use.
// DL242: Actual input-reference contracts d/q/d+q/a/b/position/d+a+b+position/all
// 642/686/686/642/642/642/642/686; q initializes the real zero-counter sample value. Canonical
// update == true 643, paired with first coefficient before its time product 719 and matched caller
// loss. Original formals, sole call, fields, coefficients and complete body restored;
// direction/sample residence remains.
// M320: Existing vector setter at activation/refresh/angular fallback subsets
// 1/2/4/3/5/6/7: 659/667/645/651/643/651/652; all plus initial output setter 667.
// All restored; original direction/sample homes and 0x24 frame remain; exact caller preserved.
// Round 382: Complete angular direction-admission predicate, bool/byte/short/long
// outside truth then inside complement: 642/642/642/642/642/642/642/642. Original dot/test, fallback and
// full body restored; direction/sample homes and coefficient schedule remain.
// Round 42 (m3 lane 2, fast, caller 0x1eb6f0 checked): the output copy from q moved to the entry 732 (2884
// bytes, caller 0 -> 31); only the position pointer declared at the entry 718 (2895 bytes, caller 0 -> 11); the
// 0.866 test's products written d first 642 (same code); the alignment dot written a first 642 (same code); the
// zero-counter fallback as `vector3f qr = counter == 0 ? *g_4687a4 : *q;` (q not reassigned) 686 (2857 bytes,
// caller kept). Original body restored.
// Round 81 (m3 lane 12, fast, caller checked): the first length sum written i, j, k 642; the delta computed before
// the scaled alignment 641 (one point); the 12/8 factor after t, before the 0.001 test 666 (2871 bytes, caller
// 0x1eb6f0 22); v as `PIN(s->alignment * 1.5f, 0.f, 2.5f) * 0.4f` after the delta 681; the step clamp as one
// ternary 645. Original body restored.
// Round 129 (m3 lane 8, fast; caller 0x1eb6f0 checked each time): retail reloads q into EBX after the
// update block's direction normalize (q is its register variable, clobbered and reloaded), d from the stack.
// The first clamp as `if (0.001f > t) e = 0.001f; else ...` 704 (2880 bytes); the first step as one ternary
// 645; the output position copy moved to function entry 732 (caller 31); a separate source pointer for the
// counter-0 fallback 662 (2871); the alignment dot written i, j, k 642 (same code). Original body restored.
// Round 83 (m3 lane 12, fast, caller 0x1eb6f0 MATCH in each): the step clamp as one ternary again 645 (a repeat);
// the cap as `k * globals->rate` 642; the duration test as `t >= 0.001f` 642; `fail` declared before `globals`
// 642; the first count as one ternary 683 (2877 bytes); both 12/8 factors as `k = 12.f; if (!s->fast) k = 8.f;`
// 642. Original body restored.
// Round 59 (m3 lane 13, fast, caller 0x1eb6f0 MATCH in each): retail's q is EBX from entry but unused until the update
// block's integer copies borrow EBX, then reloaded after the refresh normalize and kept for the output copy, the dot
// and `cmove ebx, [g_4687a4]` for the counter-zero fallback (ours stores the fallback to q's stack slot). The whole
// `if (update)` body as a forceinline helper taking d 655 (2872 bytes; d still EBX, the parameter is coalesced); the
// fallback as `q = counter == 0 ? g_4687a4 : q;` 642 (same code); the failure flag initialised after the update block
// 687; d and q as const pointees (definition and declaration) 642 (same code); the settle alignment dot before the
// first-settle block 653; the fallback dot with q's components first 642 (same code). Original body restored.
// Round 50 (m3 lane 15, fast, caller 0x1eb6f0 matched in each): the distance stored as the clamped length
// local 667 (2889 bytes); the step factor as `n * v * rate` 642 and `n * rate * v` 642 (same code); the limited
// flag computed first and the clamped length taken from it 722 (2858 bytes); the duration sum written count
// first 642 (same code). Retail's EBX holds the next stack parameter at entry (ours the one before it).
// DL258: Shared completed-activation admission in bool/byte/word/long form
// 642/642/663/665; complementary admission 652/652/683/684; joint direction/sample
// formal role names 642/642. Native sample EBX ownership at entry still differs;
// all other calibrated scores unchanged. Original body restored.
// DH353: Existing double-factor publishers at displacement/impulse/all tick scales,
// subsets 1/2/4/3/5/6/7: 716/716/724/783/783/766/817; complete sample graph 830.
// NOT kept: native SSE/frame/extent disagree; original products and caller restored.
// Round 148 (m3 lane 6, fast; aligned in brackets, control 642 [757]): rate constant selected before the multiply at the first
// site 718 (2861) [630]; both sites 744 (2855) [601]; cap computed ahead too, first site 710 (2858) [622], both sites 668
// (2864) [597]. Each of these loses the matched caller 0x1eb6f0 (22). `t >= 0.001f` for `!(0.001f > t)` 642, same code.
// AC538: Complete settling-alignment admission, positive/complementary bool/byte/short/long:
// 642/642/642/642/642/642/642/642. NOT kept: unmatched decision/storage forms; original complete body
// restored.
// Native sample/direction homes and coefficient schedules remain.
// Round 148 (m3 lane 6, fast; aligned in brackets, control 642 [757]): rate constant selected before the multiply at the first
// site 718 (2861) [630]; both sites 744 (2855) [601]; cap computed ahead too, first site 710 (2858) [622], both sites 668
// (2864) [597]. Each of these loses the matched caller 0x1eb6f0 (22). `t >= 0.001f` for `!(0.001f > t)` 642, same code.
// Round 166 (m3 lane 4, one-file LTCG harness with 0x30bf0's and 0x109fd0's files, exact at 642 and caller 0; aligned/shape in
// brackets, control [482/185]): the 12/8 factor selected first loses the caller only because that first-site flag read is CSEd
// with the later reads and so takes ECX, pushing a/b out of ECX/EDX. The impulse written through a pointer (`vector3f *impulse =
// &s->impulse`, or vector3f_scale) kills the CSE: retail's al/cl/al reads, caller 0. On that: all three sites as PIN 656 (2873)
// [387/167]; site forms write/pin2/capfirst (best 1/2/3), `s->limit` read at each use, delta before v, target pointer 704
// (2870) [371/135] (the current body 642 has the wrong shape; keep this as the lead for a whole rewrite); the factor first with no
// pointer write: tern/if/if-else with write/PIN/capfirst, a bool local, `== true`, `!= 0`, `!`, factor at the block top, all
// 671-757, caller 22. Up/down products named or with a shared half 699-737; a shared direction helper 646, with target 662;
// direction pointer locals and dot3f at the 0.866 test no gain. Without the pointer write a descent on the positional score gets
// only delta before v 641 (same shape), `q = counter == 0 ? g_4687a4 : q` 641, w as one expression 641. Diagnostic: 8 extra q
// reads flip EBX from d to q, so that home is a matter of weight; retail's reference counts for it are not yet explained.
// Round 74 (m3 lane 10, fast, caller 0x1eb6f0 MATCH in each): second step count as a ternary 640 (2881 bytes, a gain of 2, not kept); both as ternaries 681 (2880). A one-file harness screen of 127 plain spellings (ternary and if both ways, nested tests,
// compare forms, commutative operands, constant declarations swapped) found none lower; commutative operand swaps change nothing, the sums and products are canonicalised.
// Same round, fast: `s->distance` as if/else 671 (2884); duration with its 7/1 as if/else 680 (2891); limit test as nested ifs 642 (2878); `rem = rem < 0.f ? 0.f : rem` 642 (2878); `s->limited = false; if (limit != 0.f) s->limited = len2 > limit;` 687 (2883).
// Round 65 (m3 lane 2, fast, caller 0x1eb6f0 MATCH in each; control 646 at 2875 bytes after the settling-ratio fix,
// difflib aligned/register-masked in brackets [754/305]): delta scaled through vector3f_scale(&delta, dt / len, &delta) 678
// (2893) [662/285]; the impulse through vector3f_scale(a, f, &s->impulse) 704 (2896) [636/269]; both 669 (2886) [700/288];
// impulse helper + the 12/8 factor selected before t at the first site 700 (2886) [629/259], first two sites 702 (2873)
// [547/255], all three 702 (2873) [545/247]. Lead: that last form has retail's k-before-t head and keeps the caller, but the
// zero's xorps moves to the entry (a one-line shift) and the limit is spilled; d still takes EBX (those three re-measure round
// 166's write + factor-first forms on this base; delta through vector3f_scale is the listed existing displacement scale).
// `if (!s->active && dt > 0.001f)` as one test 646, `s->active == false` 646 (same code each); the final flag test's arms
// swapped 646 (same code); `s->ticks_left = 0` before `fail = true` 646; the counter bumped in place and read back
// (`s->counter++; long new_counter = s->counter;`) 643 (2877 bytes: retail's `inc edx; mov [esi+4], edx; mov eax, edx`);
// void return alone 646 (same code); void with the read-back 642 (2877; `out` then goes to EAX before the flag update, as
// retail, whose EAX at `ret` is `out`: retail returns nothing, and the only caller ignores the result); that with `s->duration
// + 6 > new_counter` 642; the listed second-count ternary on this base 644, with void and the read-back 640 (2880 bytes).
// Lead: the void/read-back tail is retail's but for duration + 6 in ECX (retail EDX); the gain is under the keep threshold.
// MiniMax I (11-10): the fallback through a named pointer local (the parameter left unwritten) 666, the same fallback spelled at each component 649, the position copy written field by field 648 and the w*rate multiply moved after the qr reads 638; both builds lay the arguments out the same (out E+0x04, dt E+0x08, d E+0x0c, q E+0x10, pos E+0x14) and both reuse the pos slot for the fail byte, so the whole head difference is that the prologue copies d into EBX where retail copies q, and the fallback can only be retail's cmove once EBX holds q.
// M3 lane 8 r150 (fast, caller 0x1eb6f0 checked; base 636 here, aligned 685, register-masked 278): retail keeps the limit in
// no frame slot (ours stores it at +0x10) and copies `s->start = *pos` through EBX and EDI before reloading q. Tried: the
// impulse through the existing vector3f_scale 675 (2896 bytes, aligned 588, masked 233; re-measure of round 166's lead, the
// positional count rises); `vector3f qr = *q` as one aggregate copy 646 (aligned 760); the output position written
// through `out->position` with no pointer local 705 (caller 0x1eb6f0 lost, 103); `s->limit` read at every use with no
// limit local 667 (2882 bytes, aligned 670), with the vector3f_scale impulse 694 (aligned 588) (both re-measures of round
// 166's list); the inactive and duration tests as one `!s->active && dt > 0.001f` 636 (same code); the 0.866 test with
// its sides swapped 636 (same code); the counter read from the state at each use (no counter local) 636 (same code).
// Round 181 (m3 lane 4, fast, caller 0x1eb6f0 MATCH in each): the impulse through the existing vector3f_scale 675
// (2896 bytes); with the 12/8 factor selected before t at the first site 679 (retail's al/test/movss/jne/movss head,
// caller kept); at all three sites 666 (2883; step, the 0.001 constant and zero still in other xmm registers, d still
// EBX); on that, s->limit read at each use (no limit local) 705 (the constants and b move to the prologue), alone on
// the current body 667; the three clamps as PIN(t, 0.001f, rate * k) 664, the first only 717.
// Round 68 (m3 lane 15, fast, caller 0x1eb6f0 checked): the 12/8 factor selected before t in all three clamps 695
// (2867 B, frame 0x20, caller 22); the time globals read at each use (no globals local; retail reloads g_510c54 in
// the non-update part) 634 (2883 B, caller matched; gain 2, not kept); on that, the third clamp's factor before t3
// 651, the counter conversion without `volatile` 703, the counter-stage dot with q first in the j and k products 634.
// Round 168 (m3 lane 5, fast, caller 0x1eb6f0 checked in each): the output stage's three `goto done` and the label
// written as nested if/else with `fail = true; s->ticks_left = 0;` in each failing path 636 (byte-identical code, kept
// as a goto removal); qr computed as `q->i * globals->rate` at its scaling statements with no separate copy 694 (2851
// B). Retail loads d from its slot at five sites (alignment dot, activation fallback, active fallback, the 0.866 test,
// settle align) and q into EBX at entry; diagnostics: the settle align without d 753 (frame 0x1c), the post-0.866
// fallback from `a` 689 (b then takes EBX, caller 2), the alignment without d 757 (d keeps EBX). Already listed (not
// re-run): factor-first clamps, the impulse through vector3f_scale, the void return with the read-back,
// the counter conversion, qr copies, dot operand orders, the distance from len3 and the limited flag first.
// Later the same round: the settle copy `nq` written field by field 628 at 2886 B, positional only (`!!` lines 635 ->
// 623 with the length 5 bytes long, aligned 478 -> 479, masked 173 -> 174; retail copies nq with integer moves; not
// kept); the target fallback `s->target = *pos` field by field 692 (2878 B), `*position = qr` field by field 687 (2866
// B). On that 628: `s->start` field by field 669 (2881 B); the output copy from q field by field 653 (2882 B, the listed
// form); the settle length from nq 628, the 0.866 test with its sides swapped 628, `lo = MAX(0.f, lo)` 628, `rem =
// MAX(0.f, rem)` 628 (same code each; the last repeats round 74's ternary clamp). On the 636 body: the output flag
// through the existing setter `function_0bfe20(&out->flags, 2, fail || ...)` 636 (different code, same score).
// M3 lane 16 r108 (fast, caller 0x1eb6f0 checked; m = register-masked aligned count, this body m 296): on the time
// globals read at each use (no globals local, round 68's 634 re-measured: retail reloads g_510c54 in the output stage):
// `vector3f qr = *q;` as one aggregate copy (retail copies q with integer moves) 642 (2878 B, m 306); the 12/8 factor
// selected before t at all three clamps 712 (2861 B, caller 22); that with the impulse through the existing
// vector3f_scale 703 (2883 B, m 272, caller 22); the same with the first clamp back to t first 722 (2881 B, caller 22);
// the impulse through vector3f_scale alone 680 (2899 B, m 261, caller kept). With the globals read at each use, the
// impulse helper no longer keeps the caller with factor-first clamps (it did on round 166's globals-local base).
// Round 170 (m3 lane 5; plain unless marked fast, caller 0x1eb6f0 MATCH in each; base 636, `!!` 635, aligned 478,
// masked 173): `dist` through the existing inline distance3d(pos, &s->target) 637 (aligned 485; ours already computes
// dist on x87 as retail, and distance3d sums (i2 + j2) + k2 with an fxch, its out-of-line 0x3ea30's order, where
// retail keeps (k2 + j2) + i2); the e3 test as `0.001f < e3` 636 (fast, same code); diagnostic, arms swapped (not
// keepable): `if (0.001f >= e3)` with the settled block first, retail's constant-first compare and fall-through,
// 643 (fast, 2883 B; aligned 465, masked 170); the two activation lengths through the existing magnitude3d 672
// (2883 B; aligned 440, masked 157; the zero's xorps moves to the entry), all three lengths so 671 (2882 B; aligned
// 458, masked 175). d keeps EBX in every one.
// Round 154 (m3 lane 8, fast with the file's 17 matched functions; base 636, difflib aligned 478, register-masked
// 173): the two stacked `// score` lines below the first were relabelled "Earlier at" (text and numbers kept). Read
// again against retail: the first clamp selects the 12/8 factor into xmm1 before t and keeps e in the 0.001 register
// (xmm3); ours computes t first. Every natural form for that (factor first, PIN, the impulse pointer that kills the
// fast-flag CSE) and for the q/d EBX weight (aggregate and field copies of q, per-use reads, dot helpers, the fallback
// spellings) is listed above. Combinations of listed forms (fast, aligned/masked in brackets): the time globals read
// at each use (no globals local) re-measured 634 [489/173]; that with the 12/8 factor selected first at all three
// clamps and the impulse through vector3f_scale 703 (caller 0x1eb6f0 lost, 22) [432/135], plus `s->limit` read at
// each use 720 (caller lost) [424/133]; factor first + vector3f_scale alone re-measured 666 [405/137] (caller kept),
// with `s->limit` at each use 705 [403/139]. In the output arm retail expands the nested MIN/MAX for the step
// fraction without CSE, as ours does, but builds each zero with its own xorps (ours shares a function-wide zero in
// xmm6) and stores one intermediate (e3 - MAX(0, w)) to the stack. Body unchanged.
// M3 lane 12 r120 (fast with the file's 17 other functions and 0x30bf0, control 636, aligned 677, register/stack-masked 278,
// caller 0x1eb6f0 MATCH): the capped-time block (t, the 0.001 floor, the rate cap) as a forceinline helper taking the 12/8 factor
// as an argument, so each call site selects the factor ahead of t as retail does: all three sites 697 (2865 bytes, aligned 625,
// masked 254, frame 0x20, `ret 0x18`, caller 22); the first site only 716; the first two 698; the output site only 636
// (same score, masked 270, caller kept); arguments as (factor, distance) at all three 697 (same code). It is the listed
// factor-first form in another spelling: the first site's flag read still takes CL and moves `a` out of ECX. None kept.
// Round 101 (m3 lane 1, fast, caller 0x1eb6f0 MATCH in each): retail spills q around the activation block (EBX serves
// the `s->start = *pos` copy there and q is reloaded from its slot after the 0x30bf0 call), so its EBX q is a split
// live range. The output pointer declared after `out->position = *q` 636 (same code); the activation alignment as a
// named local for the store and `v` 672 (2883 bytes); the first step count as a conditional expression 658 (2879
// bytes); the duration sum as `n2 + (fast ? 7 : 1)` 636; the active block's `w` pin and scale as one expression 636
// (same code); re-measured round 168's first `rem = MAX(0.f, rem)` 636.
// m3 lane 6 r178 (fast with 0x1eb6f0, matched throughout): what decides d over q for EBX, by diagnostics (reverted):
// six fewer d reads (settle and 0.866 dots off d) d still EBX (641, 0x20 frame); no reassignment of q 678 and six
// extra top-level q reads 718, d still EBX in both; the parameters renamed to sort the other way (aq, zd) 636 (same
// code: names do not break it); no d in the activation block: no EBX load at all (726). So neither reference
// weight, names nor q's reassignment gives q the register. Forms: `q = counter == 0 ? g_4687a4 : q;` 636;
// `if (!counter)` 636 (same code: ours branches and stores q's slot where retail does `cmove ebx`); the output
// copy from q written per component 648 (2876 bytes); the 0.866 test with the constant on the right 636; `fail`
// declared before the time globals 636. Body unchanged.
// M3 lane 11 r100 (fast with the matched caller 0x1eb6f0, MATCH in each; rm = register-masked aligned count, base 278):
// kept: the settle factor `v` declared double, 636 -> 622 plain (fast 614, 2884 B; the plain build schedules the tail pops
// after the flag update, 2891 B); with the settle copy nq field by field instead (T5) 644 fast, so the aggregate copy stays.
// Before that, on the 636 body: the output stage reading the time globals through its own block-top local 634 (rm 277);
// that with a void return and `s->counter++` 637, with the counter read back 637 (retail's inc edx / mov eax, edx tail
// exactly, duration + 6 then ECX for EDX); the second clamp alone with the factor first (PIN) 707 (2871 B, rm 246, the
// zero's xorps moves to the entry); the settle copy nq field by field 628 plain (round 168's form, 2886 B, rm 284), with
// the output-globals local 629. On the double-v body (fast 614): the output-globals local 612; the void read-back tail
// 614; the first settle arm's tick scaling through the existing vector3f_scale 614; `vector3f qr = *q;` 664 (2879 B);
// the third clamp as PIN with the factor first 614 (rm 267).
// Round 84 (m3 lane 2, plain with the matched caller 0x1eb6f0, MATCH in each; --fast reads 614 under a builds-differently
// caveat): the closing flag test inverted with its arms swapped (`fail || ticks_left <= 0 || new_counter >= duration + 6`
// sets the bit first) 622 (same code); `long new_counter = ++s->counter;` 627 (2893 B); the second clamp's length as one
// ternary 622; the active block's settle weight as `PIN(s->alignment, 0.f, 2.5f) * 0.2f` in one statement 622; both
// direction refresh tests as `!function_30bf0(&s->direction)` 622 (each same code).
// M3 lane 5 r183 (plain; caller 0x1eb6f0 MATCH in each; --fast builds this body at 614/2884 B, so it is no screen
// here): retail computes the first site's third, up and down eagerly into xmm5/xmm1/xmm0 and coalesces e with the 0.001
// register (xmm3; its later `e > 0.001` reads memory), ours forward-substitutes the three one-use values into the rem
// tree and keeps 0.001 in xmm5. Tried: the first rem as two statements 716 (2890 B); the first rem's halves named 673
// (2881 B: the same tree, the zero moves to xmm6 at the entry); the first down before up 622 (same code); the first
// clamp as if/else with `e = 0.001f` in the then-arm 711 (2893 B); the first step count as a ternary 681 (2890 B);
// dead-local phase scan n = 1..7 (fast) 614/611/611/614/614/614/614.
// P516: Shared two-use eager ramp-profile outputs, rise/fall/remainder result forms, full then half products:
// fast 614/614/614/611/613/613/613/609; final form plain 617 (2888 B), caller matched.
// NOT kept: five-point full-build gain is below eight; original coefficients, body and helper graph restored.
// P519: existing complete setters at working sample/normalized workspace/activation
// origin, graphs 1/2/4/3/5/6/7: 622/656/709/656/709/715/715;
// independent initial output setter 670. NOT kept: no exact publication
// match; original sample/direction homes, arithmetic and full body restored.
// P521: Explicit real-root boundaries at raw activation/combined activation/remaining displacement/settling
// sample, then activation pair/raw-remaining/combined-sample/all: 622/622/622/622/683/622/622/676.
// NOT kept: no exact root/precision or native home repair; complete original body restored.
// M3 lane 7 r165 (plain with the matched caller 0x1eb6f0, MATCH in each; --fast builds this body at 614 under a caveat):
// the existing length_sq3f for the first activation length 683 (2894 B), for the second 683 (2894 B), for the output
// distance 622 (same code), for the settle length 622 (same code), at all four 682 (2893 B). Body unchanged.
// P523: Actual fast/active/limited/settled full-byte bitfields, unsigned/signed pairs:
// reduced 614/614/674/674/681/681/614/614 (control 614, full 622). NOT kept: no exact
// flag-storage or sample-home recovery; complete record, helper and body restored.
// P525: Actual signed tick-state counter/duration/ticks-left full-width storage,
// subsets 1/2/4/3/5/6/7 then complete int units: 622/676/622/676/622/676/676/676.
// NOT kept: no native sample-home repair or byte equality; duration forms move the first gap earlier. Original record and body restored.
// M3 lane 8 r172 (fast with the file's 17 matched functions, all kept): retail's two exits load the output pointer into EAX
// (`mov eax, [esp + 0x28]`) just before `ret 0x14`, so retail returns nothing (the one caller ignores the value), as the
// sister 0x1ed4a0 does. The return type void 621 (the exits then load out into EAX as retail); on it `s->counter++;` with the
// final test reading the field (no counter local) 627 at 2893 B: the counter block is then retail's exactly (counter in EDX,
// `mov eax, edx`), and only the restores differ: retail pops EDI, EBP, EBX in the counter block ahead of the test, ours in
// each exit. With it: the test set-first 627 (same code); the volatile count local made plain (diagnostic) 695, plain
// stores in the exits (diagnostic) 627, the settle test's else arm first 666, all with the pops still in the exits. Also
// the function as a member of the ease state 684 (2893 B). Next: find what keeps the restores out of the counter block;
// with them there the void + counter++ form should score well under 622.
// P536: Inner initial-tick decision at its original output-ramp producer,
// positive/complementary bool/byte/short/long: 622/622/622/622/622/622/622/622.
// NOT kept: no native sample-home or coefficient-schedule repair; original
// counter observation, arithmetic, caller tuple and complete body restored.
// P538: Both actual direction-normalization return producers, real/const-real/double/const-double
// and bool/byte/short/long missing-direction outcomes: 659/659/746/746/659/659/659/659.
// NOT kept: no sample-register or coefficient-schedule repair; original calls, fallback stores and full body restored.
// P556: Actual displacement/impulse/target-field/direction-object/target-object/output/
// sampled-workspace/settling-workspace lvalues, fast control 614: 694/741/752/704/693/614/637/602.
// NOT kept: local settling alias at 602 is nonexact and shortens away from retail; other forms tie or regress.
// Original executable body, counter qualifier, helpers and 622 (was 622) heading retained.
// P569: Working sample array: forward/backward long 684/687; forward short/dword 639/684;
// while 684; standard forward/backward transfer 714/714; backward short 696 (fast control 614).
// NOT kept: all regress. Original copy/body restored; sample/direction residence
// and coefficient schedules remain.
// M3 lane 11 r109 (plain each with the matched caller 0x1eb6f0, MATCH throughout; control 622): the active block's two target
// updates through the existing vector3f_add_scaled 667 (2897 B); the activation delta plus the impulse through the existing
// vector3f_add 683 (2890 B); the void return with `s->counter++`, the closing test reading the field and the clear arm as
// `{ out->flags &= ~4; return; }` 627 (2893 B, lane 8 r172's code: the pops stay in each exit; the matched sister 0x1ed4a0
// ends the same way and gets retail's early pops, so the cause is not that tail's spelling); the settle arm's test as
// `nlen != 0.f && align > ...` 635 (2888 B, first difference +0x2); the output stage's distance vector computed in full
// before the three rate scalings 622 (same score). Body unchanged.
// M3 lane 14 r105 (fast reads 614 for the 622 body; plain where stated): KEPT the settling align as the existing
// `dot3f(d, &nq)` (round 60 measured it at 640 on its 642 base) fast 597, plain 603 (2885 B; 0x1eb6f0 and 0x1ed4a0 MATCH);
// d still takes EBX at entry. On 603 (fast): the activation alignment as dot3f(d, a) 597, the 0.866 test as
// dot3f(&s->direction, d) 598 (both the same code or one worse), the output stage's w as dot3f(&s->direction, q) 682 (the
// prologue changes), the settle length and the output distance through sqrt(length_sq3f(...)) 597/597; the 12/8 factor
// selected before t in the second clamp 723 (2854 B), in the output clamp 597, in both 722; the void return 597, with
// `s->counter++` and the closing test reading the field 596 (2880 B). Also kept (identical code, 603): the activation
// alignment as dot3f(d, a), the settle length and the output distance as sqrt(length_sq3f(...)).
// Round 96 (m3 lane 2, fast with 0x1eb6f0 and 0x1ed4a0, MATCH in each; control 603, register/stack/global-masked aligned
// 281): the time globals read at each use with no local (round 68's 634 on the old base) 600 (2888 B); with the void
// return, `s->counter++` and the closing test reading the field 601 (2890 B); with the void return alone 600; with the
// 0.866 test as dot3f(&s->direction, d) 601; the globals local kept for the update block and the output stage reading
// g_510c54 at each use (retail reloads it there) 600. Retail's final block pops EDI, EBP, EBX before the closing tests
// and ORs memory directly (`or dword ptr [eax], 4`); ours pops in each exit.
// Object-valued reference selection 673; conditional pointer copy 673; reference copy
// branches 663 at retail length; active-only output pointer 659; shared output rate 681;
// early speed-factor branches 697; ramp cap branches 726; activation limit defaults 681.
// NOT kept: all regress. Direction still occupies the reference velocity register at entry.
// Second-clamp mode shared with duration, after/before the step 699/699; joint
// multiplier and duration branch before/after the step 710/710; shared mode
// producing both coefficients 709; direct guarded bound with shared mode
// 689; preselected multiplier with guarded rate 708; preselected multiplier
// with the direct bound 675. The sample still needs retail's EBX home.
// Direct component loops for supplied-direction fallback at activation, refresh,
// and the angle guard, subsets 1 through 7, 684/673/689/673/685/674/689. All
// with the opening sample copy as a loop 690. Frame 0x24 and matched caller
// transport survive. The supplied direction stays in EBX and the zero moves
// ahead of the register saves.
// Shared normalize-or-copy and its guard form, vector and state refresh, each inline/forceinline
// 603/603/603/603/672/672/671/671. The full refresh forms keep frame 0x24 and move zeroing ahead
// of the register saves. The sampled-velocity register and stack direction reads still differ.
// M3 lane 15 r98 (plain with 0x1eb6f0 and 0x1ed4a0; control 603, LCS-aligned 444 stack-masked): retail selects the 12/8
// factor into XMM1 (`mov al, [esi + 0xc]`) before t at each clamp, which an inline step helper with the factor as its last
// argument (evaluated first) would give. A forceinline step helper (globals, distance, factor) at all three clamps 696
// (2870 B, aligned 411: each clamp's factor-first shape is retail's), but the frame drops to 0x20, the fast byte takes CL, a
// moves from ECX to EDX and b to the stack, and the matched caller 0x1eb6f0 falls to 22; at the two update-block clamps only
// 697 (0x1eb6f0 22); at the output clamp only 603 (same count, one caller); the helper taking the fast flag and selecting
// inside 697 (0x1eb6f0 22); the factor declared before t at all three clamps, no helper, 694 (0x1eb6f0 22).
// Settled state kept across normalization 603; complemented first-settle state
// 599; output rate read once 685, activation rate read once 710, both 739; local
// settling clock 600; shared ramp tick conversion 699; local settling clock and
// settled-state read 600. NOT kept: best gain is four and the sampled-velocity
// register still differs. The clock form grows beyond retail length.
// Fixed-size copies of published sample 603, selected sample 665, both 665,
// activation start 603, activation target fallback 603, both activation points
// 678, tick-scaled output 603, settling workspace 603, and activation direction
// fallback 603. The sampled-velocity register remains displaced.
// Sampled velocity still loses EBX to the supplied direction. Initial/capped/output
// ramp scopes, every nonempty combination 603; all scopes with distinct tick and step
// result names 603. The frame, clock and instruction listing stay the same.
// The sampled velocity still needs retail's EBX register. The bound selection and coefficient schedules differ.
// Tried carry the upper-bound value in activation step 711;
// carry the upper-bound value in activation distance 674;
// carry the upper-bound value in activation step and activation distance 695;
// carry the upper-bound value in active output 688;
// carry the upper-bound value in activation step and active output 682;
// carry the upper-bound value in activation distance and active output 672;
// carry the upper-bound value in activation step and activation distance and active output 693;
// all upper-bound carriers with the lower bound initialized first 691.
// NOT kept: All scores rise. The first-activation forms also disturb the matched caller's convention.
// M3 lane 15 r105 (plain with 0x1eb6f0 and 0x1ed4a0, [0] = both still matched; aligned = difflib count with addresses
// masked, 458 at 603): retail selects the 12/8 factor into a register through AL before t in all three clamps, and its
// counter block computes in EDX and pops EDI/EBP/EBX ahead of the closing tests. The output clamp's factor read before t
// 603 [0] (aligned 460); the void return with `s->counter++` and the closing test reading the field 604 [0] (2887 B); both
// 604 [0]; both with the factor first in the two activation clamps too 693 (0x1eb6f0 22: the fast byte again leaves `a`
// without ECX); both with the factor first in the first clamp only 710 (0x1eb6f0 22).
// M3 lane 11 r118 (fast with 0x1eb6f0 and 0x1ed4a0, MATCH throughout; control 603): the counter conversion without its
// volatile 702 (2857 B), that with the 0.866 test as dot3f(&s->direction, d) 702; the 0.866 test and the output stage's
// w both as dot3f 679 (2877 B); the sample copy as one aggregate `qr = *q` 665 (2880 B); no count local, `(real)counter`
// at its three uses 706 (2853 B); the count tests in integers (`counter < 5`, `(real)(3 - counter)`) 687 (2845 B).
// Retail loads q into EBX at entry, uses EBX and EDI as scratch for the activation's target copy and reloads q after
// the 0x30bf0 call; d is read from its stack slot at five sites (the alignment dot, the two fallback copies, the 0.866
// test with its copy, the settle dot).
// M3 lane 12 r145 (fast with 0x1eb6f0 and 0x1ed4a0, MATCH each time; the fast control gave the full 603): retail loads q
// (the fourth stack argument) into EBX at entry, reads d from its stack home at each of its five uses, borrows EBX for the
// `s->start = *pos` copy and reloads q into EBX after the first direction refresh call; ours keeps d in EBX. The zero-tick
// velocity as a `velocity = counter == 0 ? g_4687a4 : q` pointer read for qr 663 (2879 B, EBX still d); an unused pointer
// to d 603 (same code); every d use read through that pointer (diagnostic) 675 (the reads are forwarded, EBX still d);
// `out->position = *q;` ahead of the position alias 659 (2875 B); the 0.866 test as `dot3f(d, &s->direction)` 604.
// Whole scaled displacement 744, indexed displacement scaling 673, whole impulse 734,
// indexed impulse with displacement update 741, settling length before the copy 603,
// shared activation and normalization motion 676, shared scaled-reference displacement 673,
// staged target point 717. NOT kept: these forms leave or worsen the sample register and coefficient schedule.
// M3 lane 14 r116 (plain with 0x1eb6f0 and 0x30bf0, both MATCH unless noted; control 603, --fast 597 under a caveat): both
// direction refreshes through one shared inline helper taking (s, pos, d) 603 (same code); the activation step as one
// conditional expression 607; diagnostics: the activation block as an inline helper 1730 (not inlined, 1880 B; 0x1eb6f0
// 2), forced inline 709 (2875 B; d still takes EBX, so moving d's activation reads behind a helper parameter does not hand
// q the register); `s->start` copied field by field 673 (2877 B).
// M3 lane 15 r107 (fast with 0x1eb6f0 and 0x1ed4a0; control 603, both matched): the output stage's w as `dot3f(&s->direction,
// q)` 678 (2880 B, an xorps moves to the entry, d still in EBX); `s->distance = len3;` 683 (2890 B); `s->limited` set ahead
// of the clamp with `len3 = s->limited ? limit : len2` and the distance from len3 706 (2862 B); the position pointer dropped
// (`out->position` at every use) 714 (2875 B, 0x1eb6f0 lost at 103); `bool fail = false;` declared just above the output
// stage 655 (2885 B, the flag's slot moves).
// m3 lane 8 r198 (fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0; control 603; aligned = difflib count with addresses masked,
// 658 at the control, masked = registers and stack offsets masked too, 281; the matched caller 0x1eb6f0 kept unless noted).
// Re-measured on this base as one step of a whole rewrite: the 12/8 factor declared before t at all three clamps and the
// impulse through the existing vector3f_scale, with the clamp as PIN(t, 0.001f, rate * k) 675 (2891 B, aligned 568, masked
// 227), as the if form with the cap in its own local 677 (2878 B, aligned 605, masked 233), as the if form assigning the
// cap to the step and then t 706 (2884 B, aligned 581, masked 237). With the factor first the fast byte read at the second
// clamp stays in CL to the duration's `neg cl`, so the start copy takes EDI/EBX/EDX and the target goes through `lea eax`,
// both as retail (ours re-reads the byte because its second read sits inside the clamp's branch). New on the PIN form:
// `s->limit` read at each of its nine uses (no local) 729 (2892 B, aligned 565, masked 219); that with the time globals
// read at each use 666 (2888 B, aligned 589, masked 206, but 0x1eb6f0 falls to 22); the globals at each use without the
// limit change 714 (0x1eb6f0 22). What is left at the head of the PIN form: retail's step takes the 0.001 register itself
// (no copy; its later `e > 0.001` compares against memory) where ours copies the constant and keeps it for that compare;
// ours moves b from EDX to EDI at entry and gives EDX to the time globals (retail: b stays in EDX, the globals take EDI);
// d still loads into EBX at entry. The positional score rises with each of these because the later stages shift; the
// combined form (factor first, scale helper, limit at each use) is saved as build/r198/lead-0x1eb8a0-565aligned.diff in
// the m3-lane8 worktree.
// M3 lane 15 r108 (fast with 0x1eb6f0 and 0x1ed4a0, both MATCH; control 603): the zero-tick fallback as `q = counter == 0
// ? g_4687a4 : q;` 603 (same code: q stays in memory, no cmove, where retail selects into EBX with cmove); the zero-tick
// test reading `s->counter` 603 (same code); no count local, `s->counter` at its three uses 603 (same code); the count
// read at the top of the active block ahead of the clamp 609 (2883 B); the scaled sample through the existing
// vector3f_scale(&qr, globals->rate, &qr) after the displacement 683 (2871 B).
// M3 lane 4 r229 (fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH; control 603 = plain, aligned 458, register/offset-
// masked 174): the 0.866 test as dot3f(&s->direction, d) 604; the output position filled from q as three component
// statements 657 (2878 B); both 658; both with the zero-tick fallback as `q = counter == 0 ? g_4687a4 : q;` 658 (d keeps
// EBX in all four, so q's and d's reference counts as written are not what ranks them). Diagnostic (reverted at once):
// the d parameter qualified so that it stays in its stack home 659 (2890 B): the entry is then retail's (q loaded into
// EBX from [esp + 0x38], first difference +0x1d), so d out of EBX is enough to give q the register; the count rises only
// because the qualifier reloads d at every component where retail loads it once per site (0x1ebda0: one load for the
// fallback copy, one for the 0.866 test and its copy). Body unchanged.
// M3 lane 14 r123 (fast with 0x1eb6f0 and 0x1ed4a0, both MATCH; control 603; all restored): the output position copied from q
// field by field (more q references for the q/d EBX weight) 657 (2878 B, d still in EBX); the 0.866 test's terms in i, j, k
// order 603 (same code); the three step clamps through one forced-inline helper returning the step 688 (2873 B); the first
// step clamp as one ternary 607; the alignment dot as `dot3f(a, d)` 603. Retail's alignment dot reads d from its stack home
// into EAX (a in ECX), pos stays in EBP and the time globals in EDI.
// Select the zero-tick sample before the dot, bracketing the tick conversion. Branched pointer
// 672/672, conditional pointer 674/674, branched vector copy 622/623, conditional vector copy 667/670.
// NOT kept: all regress and shorten the body past retail length. The supplied direction still takes
// EBX at entry. Original sample selection and body restored.
// M3 lane 1 r135 (plain; the fast image builds this body differently, 597 at 2878 B; plain control 603 at 2885 B): the first
// clamp's 12/8 factor ahead of t 711 (2868 B, the caller 0x1eb6f0 lost); the third clamp's factor ahead of t3 603 (the
// select lands in retail's place, the count stays); the two aim-at-target/normalise/fall-back-to-d blocks as one forceinline
// helper used twice 603 (same code); the output copy as three q field copies 657 (2878 B, EBX still d); a block-local
// game-time pointer read once at the top of the active block (retail loads it once there, ahead of the clamp's branch,
// and uses it for the cap and the rate products) 600 (2888 B; a second local for the same pointer, not kept).
// Round 444. Direct cap assignments for initial/second/both activation phases 692/692/692;
// output only 693; initial-output/second-output/all three 597 each; explicit floor arms 710.
// Reduced control 597. NOT kept: ties and regressions with the supplied direction still in EBX.
// Select the direction value at activation/refresh/angular threshold 604/623/667,
// both normalizations 646, activation-plus-threshold 662, refresh-plus-threshold 672,
// all three 664, or select a fallback pointer at all three 662. NOT kept: all raise
// the score. The supplied direction still takes EBX ahead of the sample.
// M3 lane 15 r116 (fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH: with these listed the fast count equals the plain
// 603; control 603, aligned 658): the target copy from pos as memcpy 603, the output position copy from q as memcpy 603, both
// 603 (same code each); the output position assigned through `out->position` before the pointer local 659 (2875 B); a, b and
// pos as const pointees (definition and declaration) 603 (same code). Retail evidence: q is loaded into EBX at entry, EBX is
// then a temp in the target copy and q is reloaded into it after the second normalise call, so q's EBX range is split.
// Round 452: A single ramp-tail calculation or a single elapsed-count read
// 693/693. Named braking distance or travel ticks 693/693; accumulated estimate 697.
// Real estimate before the cast on the first or both arms, or one shared store 693/693/693.
// All eliminate the repeated elapsed-count calculation but move the first gap earlier
// and shorten the body to 2865 bytes. EBX still keeps the supplied direction.
// M3 lane 7 r201 (fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless noted; control 603, which this screen
// reproduces; aligned = register/offset-masked difflib count over the listing, 281 at the control). The void return
// 603 (same code); with `s->counter++` and the closing test reading the field 604 (2887 B: the counter block is then
// retail's, the pops still sit in each exit); `s->counter++` with the long return 612 (2893 B). The 0.866 test through
// dot3f(&s->direction, d) 604 (aligned 283, d still EBX). Lane 8 r198's saved lead (the 12/8 factor ahead of t with
// the clamps as PIN, the limit read at each use, the impulse through vector3f_scale) rebuilt 729 (2892 B, aligned 219:
// b moves to EDI and the time globals to EDX at the entry, d still EBX). Diagnostics (reverted): an unreachable call
// taking d's address 603 (the same code: in this function it does not keep the parameter in its home); the three dots
// with d and the three fallback copies behind out-of-line probes 816 (2788 B, 0x1eb6f0 lost at 2: the globals take
// EBX and `a` EDI, so calls at d's sites are no model for it). Read again against retail: d's home [esp+0x3c] and q's
// [esp+0x40] are reused as float spill slots on the paths where each is dead, so d is an ordinary unregistered
// variable (not address-taken); retail forms `&s->target` in EAX and `&s->direction` in EDI and reads and writes all
// three components through them (ours the first component only), sums the three delta components with the impulse on
// the x87 stack from memory after all three impulse stores, and scales delta in the registers that still hold it:
// the shapes of pointer-taking vector helpers at each of those statements. Every such helper measured alone so far
// raises the positional count; the entry (d against q for EBX) has to come first. Body unchanged.
// M3 lane 16 r162 (fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH; control 603): the settle dot as `dot3f(&nq, d)`
// 603 (same code); the alignment dot named once (`real alignment = dot3f(d, a);` stored and scaled) 678 (2888 B); the
// second normalise test as `!function_30bf0(...)` 603 (same code); the settle dot written in the test with no `align`
// local 603 (same code); the second clamp's 12/8 factor declared ahead of t2 (that clamp alone) 716 (2861 B). d keeps EBX.
// Joined refresh and angular fallback via predicate or length 687/678, with selected-source
// projection 671/665. Selected-source branches, combined test, and one or two conditional
// selections 679/687/677/677.
// NOT kept. The joined stores raise the score and leave the entry allocation unresolved.
// Sample dot across the zero-tick pointer choice: paired terms 660/660, three
// products 661/661, successive sum 603/659, and complete sum 659/603, with
// the rate applied separately or in the initializer. NOT kept: the higher scores
// shorten past retail, and each form leaves the supplied direction in EBX.
// EBX still retains the supplied direction at entry instead of the sample.
// Direct sample rate products before displacement/after displacement/after distance 691/691/691.
// Shared scaling from the selected sample at those points 689/689/689; captured sample with batched
// rate products before/after displacement 603/603. NOT kept: the direct and helper forms shorten
// past retail and regress; batching ties.
// M3 lane 12 r167 (h2m fast reads 597 for this body; plain where stated): the activation target written through
// `point3f *target = &s->target;` (retail stores it through EAX = esi + 0x30) fast 590 (2881 B), plain 602 (2888 B), not
// kept (1 point); the activation direction through a pointer 597 (2883 B); both 691 (2862 B); `s->limited` first and the
// clamped length taken from it 721 (2858 B). On the target-pointer body: the target and active rows' operand orders 590
// each (same code); the active block's direction through a pointer 665 (2862 B), in both blocks 679 (2871 B); the 12/8
// factor first at the output clamp 590 (same code), the second clamp 720 (2857 B), both 719, all three 689 (caller
// 0x1eb6f0 22). Fast and plain differ only in the closing block: the reduced image pops EDI, EBP and EBX in the counter
// block as retail does, the full build pops in each exit and splits the flag's `or` into load, or, store. Body unchanged.
// The 0x24 frame and clock home agree. EBX still keeps the supplied direction rather than the sampled
// velocity, and the limit and coefficient schedules differ. Tried live limit and reused limited
// decision 680, live limit and separate distance stores 698, live limit with guarded step minimum 693,
// live limit with guarded distance minimum 721, live limit with both guarded minima 721, live limit
// with both minima and reused limited decision 705, live limit with default-step branch first 691, live
// limit with both default branches first 691. NOT kept: The separate limit observations and guarded
// minima raise the score. The reused decision also moves the first difference to +0x5.
// EBX still keeps the supplied direction instead of the sampled velocity. Working sample
// by conditional copy 673/676, branch-wide copy 663/659, component copy 680/667,
// and shared setter 680/667, each after/before the rate product. NOT kept: all
// raise the score and retain the incoming register exchange.
// M3 lane 8 r218 (H2M_FAST with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, which keep fast equal to plain; control 603, 0x1eb6f0 MATCH
// each run): d and q declared `vector3f const *` in the definition and the declaration 603; the output block reading
// `s->counter` at each use with no counter local 603; the settle arm's alignment as `dot3f(&nq, d)` 603 (same code each);
// qr scaled through vector3f_scale after the three dl rows 683 (2871 B); qr formed as `vector3f_scale(q, rate, &qr)` 712
// (2846 B). Reading: retail's closing block loads `out` into EAX after the counter compare, so the counter is not
// returned there (the void forms listed above). Body unchanged.
// M3 lane 12 r169 (h2m fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless said; with all three listed fast
// equals plain, 603): r167's target pointer re-measured 602 (2888 B); every time clamp as `real k = s->fast ? 12.f :
// 8.f; real t = ...; real e = PIN(t, 0.001f, globals->rate * k);` 724 (2875 B, frame 0x20, caller 0x1eb6f0 22); at the
// second and output clamps 699; at the output clamp only 659; at the second only 707 (2866 B: retail's `neg cl` reuse of
// the factor's flag byte for the duration, but a function-wide XMM zero is hoisted to the entry); the second clamp's
// factor ahead of t2 in main's if form 716. Diagnostic, reverted: d dropped from the 0.866 test 743 (b takes EBX, not q).
// Retail compares both normalise results with the memory zero constant; ours keeps a zero in XMM6 for the active PIN.
// M3 lane 16 r172 (H2M_FAST with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH; control 603): the three limit tests written
// `0.f != limit` 604; both normalise tests `0.f == function_30bf0(...)` 653 (2884 B); the settle test's `0.f != nlen` 605
// (2881 B, retail's length); its alignment check `len * 0.087155744f < align` 614 (2891 B); the activation delta scaled
// factor first 603 (same code). d keeps EBX. Body unchanged.
// Shared setters for the start copy, impulse, activation target, all target updates,
// both direction differences, reference sample, ramp position, and activation displacement
// with scaling and impulse 699/708/678/693/675/603/661/713.
// NOT kept: the sample setter ties and leaves the supplied direction in EBX.
// The impulse setter reaches retail length with earlier prologue differences.
// M3 lane 15 r131 (h2m fast with 0x1ed4a0, 0x30bf0, 0x1eb6f0 and 0x1ecf50; control 603 at 2885 B, 0x1eb6f0 and 0x1ed4a0
// MATCH in each). Retail stores all three scaled delta components and adds the impulse on the x87 stack from memory, ours
// keeps the scaled delta.k in XMM2 across the length test and adds it in SSE. The delta built by the existing
// vector3d_from_points3d(pos, b, &delta) 671 (2875 B, first difference +0x5); with the impulse through the existing
// vector3f_add(&delta, &s->impulse, &delta) 667 (2895 B); with the length scale through vector3f_scale(&delta, dt / len,
// &delta) 671 (same code as without it); all three 667 (2895 B); the delta and the activation direction refresh both
// through vector3d_from_points3d 672 (2874 B). Diagnostics, restored: the active pin's lower bound non-zero 685, both
// normalise compares against a non-zero constant 712, both 668 (new constants, so they do not isolate the shared XMM6
// zero). Body unchanged.
// M3 lane 16 r177 (h2m fast with all 18 of the file's functions, which reproduces the full build's 603; with only
// 0x1eb6f0 listed the image builds 597 under a builds-differently caveat): kept, the output block's target difference
// through the existing vector3d_from_points3d(pos, &s->target, &dl) with the three qr rate rows grouped ahead of it, 603
// (byte-identical code). Tried: d read at each use through its address (`vector3f *const *home = &d`) 675 (2885 B, d still
// EBX: the reads are forwarded); the volatile sample count declared after w 603; qr declared at the active block's top
// 603; w scaled by the rate in its initialiser 667 (2886 B). d keeps EBX in each.
// M3 lane 1 r154 (H2M_FAST with 0x1eb6f0, 0x1ed4a0 and 0x30bf0; control 603): the output position pointer declared at
// the top of the function 710 (2886 B; 0x1eb6f0 drops to 11); `fail` typed long 603 (2891 B); the result returned by
// re-reading `s->counter` 611 (2891 B); the closing flag test written as the failing condition first (`|= 4` arm first)
// 603 (same code); the alignment factor clamped and scaled in one expression after the delta 673 (2875 B). Retail loads q
// (fourth stack argument) into EBX at entry for the no-update path, clobbers it as a copy temporary in the activation
// block and reloads it before the output stage. Body unchanged.
// M3 lane 5 r232 (h2m fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0; control 603, aligned 658, register-masked 302): the
// first clamp alone as `real k = s->fast ? 12.f : 8.f; real t = step * 0.375f; real e = PIN(t, 0.001f, globals->rate *
// k);` 703 (2869 B, frame 0x20, caller 0x1eb6f0 22: the factor is selected ahead of t as retail, but the fast byte
// takes CL and a function-wide XMM zero moves to the entry); the output stage's hi declared ahead of lo 603 (same
// code); the output stage's third computed right after e3 615; the first block's up declared ahead of third 603 (same
// code); the second clamp's length as `real len3 = len2; if (limit != 0.f && len3 > limit) len3 = limit;` 688 (2882
// B, aligned 637, register-masked 306). All restored.
// M3 lane 16 r179 (H2M_FAST with the file's 17 other functions, all MATCH; control 603): kept, the output distance
// through the existing magnitude3d(&dl) 603 (byte-identical, plain too). Tried: the settle length through magnitude3d
// 605, both lengths 605; the tick counter declared at the active block's top 609 (2883 B); qr's rate rows through
// vector3f_scale 691 (2861 B); the first settle arm's tick scaling through vector3f_scale 605; the output distance as
// `sqrt(dot3f(&dl, &dl))` 603 (same code). d keeps EBX in each.
// M3 lane 8 r229 (h2m fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, which keep fast equal to plain; control 603, aligned 658,
// register-masked 302; the caller 0x1eb6f0 MATCH unless said; body unchanged). New reading of the q/d contest: q reaches
// EBX at entry, with retail's `cmove ebx`, once it has three top-level references on the factor-first form. Re-measured on
// today's body (rounds 166/181/198's lead): the impulse through vector3f_scale 649, the delta sum through vector3f_add 674,
// both 694; the 12/8 factor ahead of t at the second clamp 716, with the scale helper 703, the add helper 707, both 713; at
// clamps one and two 695 (caller 22), with the scale helper 680 (the caller back), both helpers 682; at all three 694 (caller
// 22), with the scale helper 679 (2888 B, aligned 561, masked 255: the start copy now takes EDI/EBX/EDX and reloads EBX from
// the stack after the 0x30bf0 call as retail does, but for d), both helpers 681; at the third only 603, with the scale helper
// 649; at two and three with the scale helper 702, both helpers 712; at the first with the scale helper 653, both 698.
// On the all-three + scale-helper form (679): the output copy from q by component 706 (q in EBX at entry and the cmove,
// but frame 0x20, the clock in EDX, b on the stack, caller lost); w as dot3f(&s->direction, q) 682; `qr = *q` 702; the
// 0.866 test as dot3f(&s->direction, d) 682; the pairs and triples of those four 706/689/706/706/677/706 and
// 687/706/687/706, all four 692 (q takes EBX exactly in the forms with the component copy). The component copy with the
// clock read at each use (no globals local) 717 (2872 B, masked 248, caller kept: frame 0x24, q in EBX, pos in EBP, the
// cmove, first difference +0x11, where d takes EDI and retail has the clock), with `s->limit` at each use 727, both 715;
// those three with the 0.866 dot3f 720/722/715, with the w dot3f 720/722/715, with both 720/722/718. The clamps as
// PIN(t, 0.001f, rate * k) with the scale helper and the component copy 716 (caller lost), clock at each use 701 (masked
// 255), limit at each use 721 (masked 247), both 710 (2882 B, masked 242, first difference +0x11); the third clamp in the if
// form 715/700/720/710; the PIN form without the component copy 675, clock at each use 714 (caller lost), limit at each use
// 729, both 681 (caller lost). d keeps a callee-saved register (EDI) in every one of them.
// Diagnostics, each reverted at once. d out of the activation block (a in its place) 723, also without q's reassignment
// 737, no d anywhere 712 / 735: `a` takes EBX; d replaced by a global pointer 680, without the reassignment 705, with a
// read of q at the top 739: the global's value takes EBX at entry, so the pointer used across the two 0x30bf0 calls takes
// EBX whatever it is; one call on q at the function top 753 (b takes EBX), two 760 (q holds EBX for the whole function,
// with the cmove), one ahead of the output copy 671 (d keeps EBX); the d and q parameters declared the other way round
// 605 (caller 2; EBX still holds the direction); `qr = *q` on this body 665 (q in EDX and the copy through EBX, the
// reverse of retail). On the component-copy forms: the 0.866 test, the settle dot, both fallback copies, or the alignment
// dot read from a global pointer instead of d, with the limit at each use 741/727/743/729, with the clock at each use
// 710/721/712/714 (with the clock at each use only the alignment dot's d decides EDI at entry: without it b takes EDI);
// the alignment dot with two d references 724 (b then
// takes EDI and the clock EDX) / 745; one more clock reference 727 / 732; the alignment as dot3f(a, d) 727; the alignment
// named once for the store and the scale 713. d read through a volatile view of its home at every use (diagnostic only):
// this body 692 with retail's entry to +0x1d (q EBX, pos EBP, clock EDI), the all-three + scale-helper form 684, with the
// component copy 678 (+0x1d), with the limit at each use 719, the clock at each use 720, the PIN form with all three 723
// (masked 238): with the entry right the count stays near 680, so the q/d choice is not what holds the body back.
// Reading: retail's start copy needs EDI and EBX because CL holds the second clamp's fast byte to the duration and EAX the
// limited flag; its output stage keeps the clock in ECX from the third clamp to the ramp arms, the counter in EAX and the
// qr copy through EDX, so q has no scratch register there; ours reloads the clock four times in that span and holds q in
// EDX. Leads saved as build/r229/lead-0x1eb8a0-q-ebx.patch (717) and lead-0x1eb8a0-q-ebx-pin.patch (710) in the m3-lane8
// worktree; not kept (each raises the count).
// M3 lane 15 r139 (h2m fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0; control 603, aligned 658). Retail's exits load `out`
// into EAX just before `ret 0x14` (no return value; the one caller ignores it) and its pops of EDI, EBP and EBX sit in the
// counter block ahead of the final flag test, where this build pops in each exit. The blocker is the settle arm's double
// local: with the settle factor computed inside the step expression (`real step = (real)(globals->rate *
// PIN((double)s->alignment * 1.5, 0.75, 3.5));`, the same double arithmetic and constants) the pops move up and the
// `or dword ptr [eax], 4` exit is retail's. Diagnostic cuts (not source forms): without the settle arm the pops move up,
// without the approach arm they do not; `real v` there moves them up too (659). Forms: the void return alone 603 (same
// code, aligned 657); void with `s->counter++` and the final test reading the field 604; void with `long new_counter =
// ++s->counter;` 604; void with the flag test written failure-first 603; that counter tail through a file-local inline
// helper 604; the factor inside the step expression 597, with the void return 597, with void and `s->counter++` 596
// (plain 596 at 2880 B, aligned 639, the file's 17 other functions MATCH: a gain of 7, under the keep bar; lead patch
// build/r139/lead-0x1eb8a0-596.patch in the m3-lane15 worktree). On that 596 form: the e3 test as retail's `!(0.001f >=
// e3)` (a NaN takes the main arm, as retail's `comiss 0.001, e3; jb`) 642 with the main arm first and 644 with the
// settled arm first (aligned 612/607); the second step count as a ternary 589 (the first one stays an if: a mixed
// spelling of two parallel blocks, not kept; both as ternaries 672, the first only 670); w as one expression 614; the
// settle dot as `dot3f(&nq, d)` 596 and len3 as one conditional 596 (same code each); `s->distance = len3;` 675
// (2885 B, aligned 567). Body unchanged.
// Also on the 596 form: q copied into the sample as one aggregate 664 (2875 B); the impulse through the existing
// vector3f_scale 638 (2896 B, aligned 556); the activation delta's impulse add through the existing vector3f_add 676; the
// impulse through vector3f_scale with `s->distance = len3;` 684 (aligned 575), with the e3 test as `!(0.001f >= e3)` 688
// (2900 B, aligned 499, the lowest aligned count so far: the rest is the three clamps' 12/8 factor order and the q/d
// EBX home; lead patch build/r139/lead-0x1eb8a0-n2-aligned499.patch in the m3-lane15 worktree), all three 712.
// EBX still holds the supplied direction. Clock refreshed after output copy, at active-output entry,
// after the time product, or before the cap 600 each. Separate clock receivers for update,
// inactive activation, or positive-time activation and output 602 each. Active-output refresh
// with conditional reference-velocity fallback 600. NOT kept: gains of at most three,
// length grows to 2888 bytes, and the +0x9 register load persists.
// M3 lane 3 r304 (h2m fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all three MATCH in every trial; control 603, aligned 658;
// body unchanged). Colouring readout: d's register candidate starts at entry and covers the update block; q's starts at
// the output copy and takes a scratch register there although EBX is free again, so retail's entry load of q means its q
// candidate reaches back to entry and outranks d (retail has no d candidate at all). Thirty forced single allocator
// decisions (diagnostic, not source): none below the control. On lane 15 r139's 596 lead (void return, `s->counter++`,
// the settle factor inside the step expression; re-measured 596 at 2880 B, aligned 639; its tail is retail's instruction
// for instruction but for one extra jump, because retail lays the low-step arm out ahead of the main arm): qr as one
// aggregate copy 664 (2875 B); the output position assigned through `out->position` ahead of the pointer local 596 (same
// code); w as dot3f(&s->direction, q) 680 (2875 B); the 0.866 test as dot3f(&s->direction, d) 597; the final test written
// failure-first 596 (same code); the counter kept in a local for the final test 597 (2878 B); the first step limit as one
// conditional 600; len3 as one conditional 596 (same code). None reaches 595, so the lead stays one short of the bar.
// M3 lane 15 r143 (fast screens with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless stated; control 603, aligned 473).
// Kept at the same count (fast and plain 603, the same code, the file's 17 other functions MATCH): the three tick
// scalings of the output position are calls to the existing vector3f_scale in place of its body written out, which
// also drops the `ticks * position->i` operand order at the constant arm.
// Retail evidence read this round: at all three scalings retail stores each scaled component and reads the next one
// back from memory through the same register (`movss [edi], xmm; movss xmm, [edi + 4]; mulss; movss [edi + 4], xmm`),
// and only a component still held in a register from the rows above is taken from it (the settle arm's i); the
// zero-offset product is `ticks * i` at the constant arm and `i * ticks` at the two others. So the scaling's reads and
// writes went through two pointers the compiler could not tell apart. The activation block shows the same thing for
// the target (`lea eax, [esi + 0x30]`, stored and read back through EAX) and both direction refreshes (`lea edi, [esi +
// 0x3c]` ahead of the three stores, then passed to 0x30bf0).
// Leads (not kept): the helper given the member's address for both arguments, `vector3f_scale(&out->position, ticks,
// &out->position)`, with the pointer local kept for the direct stores 586 (2892 B, aligned 465; the settle arm's
// scaling is then retail's but for the operand order of its i product); that on lane 15 r139's 596 form 579 (2887 B,
// aligned 452). With the pointer local passed for both arguments the compiler joins the two and the count stays 603, so
// the gain needs the member's address written beside a local that already holds it (a second path to the same data,
// match-only); patches build/r143/lead-0x1eb8a0-586.patch and -579.patch. The tick count passed without a local on
// the 579 form 576; 1 to 8 unused locals on it (diagnostic) 579/577/575/575/576/576/576/578.
// Other forms: on the 596 form, 1 to 8 unused locals at the top (diagnostic) 596/597/614/613/595/594/593/593 and the
// same values again from 9 on (a period of eight; the only rows that move are one scratch XMM choice in the settle
// arm's last row), so no symbol count changes the structure. No pointer local at all (the output position written as
// `out->position` everywhere) with the helper scalings 682 on this body and 673 on the 596 form (the direct stores then
// go through a reloaded `out`). Every output row through the existing vector3f_add_scaled as well: with the pointer
// local 683 (2870 B, first +0x5), without it 676 (2876 B), on this body 673 at retail's 2881 B (aligned 452). On the 579
// form: both direction refreshes through vector3d_from_points3d(pos, &s->target, &s->direction) 645 (2887 B, aligned
// 395 and retail's 734 rows), the first only 647; the activation target through vector3f_add_scaled as well 647 (2888
// B, aligned 389, the lowest so far; patch build/r143/lead-0x1eb8a0-aligned389.patch), the target alone 646. On that
// 389 form the clamp factor selected ahead of t at all three clamps 690 (first +0x2, aligned 404), at the first 678,
// at the first two 691; each loses the caller 0x1eb6f0. The aligned counts fall with every helper retail's code
// shows, while the positional count rises until the entry and the clamps are right as well.
// GB r1 (fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0 MATCH; control 603, masked 281; 19 trials): kept (plain-confirmed 567,
// 2877 B, exact 734/734 insns, all 17 other file functions MATCH): void return + s->counter++ + inline double PIN in step
// (596) + g_510c54 read consistently everywhere without globals local (591) + one-use ticks dropped at all 3 vector3f_scale
// calls (591) + existing vector3f_add_scaled(&qr, &nq, back, position) at both settle arms (567, masked 268). Other trials
// on 596: dropping one-use ticks alone 596; + dropping len4/ratio/m2 596 (with no globals 591); reading s->counter directly
// 596 (with no globals 591); two-caller activation ramp helper 688; vector3f_add_scaled at both settle arms keeping globals
// local 573 (exact 734 insns), at all three output vector3f sites 681 (683 keeping globals, 678 dropping len4/ratio/m2/back);
// named rem_cnt = 3.f - cnt 702 (694 with all 3 add_scaled); e3 <= 0.001f arm first 623; complemented settle guard 654.
// Both activation rise halves, fall halves, or both pairs named 711/711/612.
// Both remainders from two subtractions 602, with named halves 613. Activation and
// live fall stages 700, explicit duration arms 678, admitted remainder clamp 693.
// NOT kept: the one-point gain is below the threshold; sampled velocity still lacks the EBX home.
// M3 lane 16 r188 (H2M_FAST with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH; control 567, aligned 709). Reading: the
// first row is EBX's parameter: retail loads q (the fourth stack argument) into EBX at entry, keeps it on the path that
// skips the update, reloads it after the update block and picks the zero vector with `cmove ebx`; ours gives EBX to d
// across the update block (the allocator ranks d's range there; q's range starts only at the output copy) and stores
// the zero-vector pick into q's argument slot. Forms: the pick into a new `vector3f const *input = counter == 0 ?
// g_4687a4 : q;` read for the three components 664 (2871 B, aligned 705: the `cmove` appears, into EAX), the same as
// `input = q; if (counter == 0) input = g_4687a4;` 662 (2872 B); `vector3f qr = *(counter == 0 ? g_4687a4 : q);`
// 684 (2853 B); the unlimited target's three products written `dt * s->direction.n` 567, with the alignment term's
// three as `w * s->direction.n` as well 567 (same code each: the product operands sort by rank). Body unchanged.
// The clock and 0x24 frame agree, with direction still in EBX. Named square before the root
// for initial, impulsed, both, sample, initial/sample, impulsed/sample or all
// 679/679/668/565/679/679/668. Named i/k sum at both activation roots 666.
// NOT kept: the sample-only gain is two points. Activation forms raise the count.
// The 0x24 frame agrees, but EBX still holds the supplied direction instead of the sample.
// Descriptive names for initial timing, capped timing, movement workspace, output sample,
// output ramp, settling, both timing blocks and all six groups score 567 each.
// Cold-branch active reload, reload only after activation, short-circuit active test,
// and activation success result: 659/654/659/687. With the initial speed factor before
// the time product: 680/698/680/716. NOT kept: the reload and result forms retain the
// supplied direction in EBX. The early factor forms shrink the frame and lose the caller match.
// M3 lane 1 r168 (fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH; control 567): the duration sum written
// `n2 + (s->fast ? 7 : 1)` 567 (same code); the settle length through the existing magnitude3d 567 (same code); the
// closing test as `s->duration + 6 > s->counter` 568; the 12/8 factor written inside the cap at all three clamps (no k
// locals) 567 (same code); both activation step counts as one conditional expression each 677 (2879 B). Body unchanged.
// M3 lane 12 r190 (h2m fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH; control 567, aligned 709). Reading: retail
// forms `&s->target` once (`lea eax, [esi + 0x30]`) ahead of the activation's target branch, writes both arms and reads
// the direction refresh through it, and forms `&s->direction` (`lea edi`) before the refresh's stores; it also reads
// s->limit from memory at the length cap, the limited flag and the distance pick. Forms: a `point3f *target = &s->target`
// local for both arms and the activation refresh 567 (aligned 708, same count); that with the activation refresh through
// the existing vector3d_from_points3d(pos, target, &s->direction) 576 (aligned 622, semantic rows 96 against 122: the
// branch, copy and refresh are retail's but for registers), with the active block's refresh through it too 597 (aligned
// 615); both refreshes through the helper without the pointer 678 (re-measure); s->limit read at each use (no `limit`
// local) on the 576/597 forms 681/661 (aligned 583/611); the 12/8 factor selected before t at the first clamp on the
// 576 form and on its each-use-limit form 673/741 (frame 0x20). Lead (not kept, the count rises): the 576 form is the
// closest aligned shape so far. Body unchanged.
// EBX still takes the supplied direction. Staging the first displacement endpoint
// in the vector, in three coordinates, as a point copy or as a point initializer
// scores 570/670/716/651 with the alignment scale before those reads and
// 567/670/716/648 after them. NOT kept: the staged vector ties at best, and
// the coordinate and point forms move the frame or vector schedule away from retail.
// GB15 (fast with 0x1eb6f0/0x1ed4a0/0x30bf0 MATCH; control 567 at 2877/2881 B, +0x9, fr=0x24, al=727, mk=408; 18 trials,
// body unchanged): 3-use `real ticks = (real)g_510c54->field_2_3; position->i/j/k *= ticks;` at all 3 scale sites 565
// (-2, 2877 B, al 723, mk 404, 0x1eb6f0 MATCH; NOT kept: under 8-pt bar); direct field_2_3 *= 659 (mk 367); `vector3f qr
// = *q;` struct copy 661, + single `qr_rate` scale 602, + ticks *= 602, + `!(0.001f >= e3)` 664, + w*rate before if 657,
// + unfolded 3.f*0.5f/remain 692 (all 0x1eb6f0 MATCH). Inline `k` before `t` at all 3 clamps (no helper) recovers `q=EBX`
// and `cmove ebx` without touching `*position = *q`, but shrinks frame to 0x20 and breaks 0x1eb6f0 (score 22, pushes `b`
// instead of EDX): with `PIN` 726 (+ qr_rate/ticks 693, mk 311; + unfold/dir/cmps 736, al 646, mk 301); with original `if`
// 718 (+ ticks 718, + qr_rate/ticks 749, + unfold 740, + direct limit 762, + unfold/cmps 742, mk 306).
// M3 lane 16 r192 (H2M_FAST with 0x1eb6f0, 0x1ed4a0, 0x30bf0; control 567, aligned 681, masked 268): `cnt` as a plain
// real 709 (2849 B); the output written through `out->position` at each use (no position pointer) 653 (2887 B);
// `s->limit` read at each use (no limit local) 681 (2879 B); the activation displacement through the existing
// vector3d_from_points3d(pos, b, &delta) 665 (2880 B; aligned 629, masked 246, both below main's: a part for a combined
// form only); both activation step counts as `e > 0.001f ? rem / e + 6.f : 6.f` 677 (2879 B). Body unchanged.
// M3 lane 2 r155 (fast with 0x1eb6f0, 0x1ed4a0, 0x30bf0; control 567, masked 267): the first activation's ramp terms run
// in tree order here (half the 4e term subtracted before the third is formed) because they reuse one XMM register;
// retail gives the third, 4e and the down term their own registers and the scheduler then forms the third first.
// Tried: the first activation length as `(real)sqrt(length_sq3f(&delta))` 668 (2880 B, masked 242), the second
// length that way 668, both 668 (same code each); the impulse added through the existing vector3f_add 678 (2876 B);
// the alignment as dot3f(a, d) 567 (same code). Body unchanged.
// M3 lane 2 r157 (h2m fast with 0x1eb6f0, 0x1ed4a0 and 0x30bf0; control 567). Allocator reading: d is a candidate over
// the update block (priority 16, the only free register left, EBX) while q's starts at the output copy (priority 38,
// EDX), so nothing ranks q into EBX from entry. Forms, each with one file-local `__forceinline` step helper for the three
// identical clamps (fast flag and distance in, the 12/8 factor picked first and unconditionally as retail does, then
// t and the capped step): the helper alone 719 (2854 B, frame 0x20; q then loads into EBX at entry as retail, but EDI
// takes d, and 0x1eb6f0 drops to 22, its two register arguments moved); with a pointer local copied from q at the top
// and re-pointed at the zero vector for the first tick 717 (2860 B, 0x1eb6f0 22); with `vector3f qr = *(counter == 0 ?
// g_4687a4 : q);` 711 (2851 B, frame 0x24 again, 0x1eb6f0 2: the out pointer and the scratch sample swap ECX/EDX); with
// the output copy written member by member 721 (0x1eb6f0 22); both of the last two 746 (0x1eb6f0 22). Body unchanged.
// M3 lane 6 r254 (H2M_FAST with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless noted; control 567). The 0.866
// direction test through the existing dot3f, either operand order, 568 each; the first clamp's 12/8 factor named
// ahead of t (retail selects it there) alone 679 (2858 B; 0x1eb6f0 22); the output position pointer declared at the
// top of the body, after or before `fail`, 722 each (2876 B; 0x1eb6f0 11). Body unchanged.
// m3 lane 13 r169 (fast with 0x1eb6f0, 0x1ed4a0, 0x30bf0; control 567): retail's entry load of q into EBX serves the
// non-update path; in the update path retail borrows EBX and reloads q, and it never gives d a register (each of
// d's uses reads its stack slot). Diagnostics, reverted at once: every d use read through d's address 685 (EBX still
// d); the same through a volatile pointer 709 (retail's entry exactly, q in EBX from +0x10, but an XMM zero is hoisted
// to the entry). Forms: the settle alignment dot with nq first 567 (same code); the output copy written through out
// before the position pointer 567 (same code); the 0.866 test negated as `!(... >= 0.8660254f)` 661.
// M3 lane GA r39 (38 valid fast trials with 0x1eb6f0 and 0x30bf0 MATCH throughout; control 567 at 2877/2881 B, +0x9):
// on main's body, magnitude3d(&qr) before nq, unary -len4/-m2, active globals = g_510c54, and inlining one-use align
// all 567 (same code); dropping ratio/back 586 (2880 B), !(0.001f >= e3) 639 (2881 B), active vector3f_add_scaled 659,
// 5.f > cnt vector3f_add_scaled 681, unfolded lo/hi+ticks_left 681, activation vector3f_add_scaled 684, unfolded
// ticks_left 697, rate local 699, rem_cnt 702. On the 3-call ease_step_speed + 2-call ease_ramp_ticks + cmove +
// unfolded lo/hi family (25 trials, all 0x1eb6f0 MATCH): unfolding + 3.f then + 0.5f / - 0.5f via est eliminates the
// hoisted xorps xmm6, giving xmm7=3.0f, xmm6=0.5f, and local xorps throughout (ternary cap 618 at 2861 B, al=497,
// mk=167; + dot3f 0.866 test 725, mk=157; vector3f_add off/on identical 697/726, avoiding 0x24cf66). Body unchanged.
// M3 lane 7 r242 (reduced-image screen with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless noted; control 567): the
// 12/8 factor named ahead of t at all three clamps 718 (2855 B; 0x1eb6f0 22); both activation lengths through the
// existing i, k, j dot helper of vector_products.h 669 (2874 B); both direction refreshes through
// vector3d_from_points3d 678 (2872 B); the impulse through vector3f_scale 613 (2893 B); the capped length as one
// conditional expression 567 (same code).
// M3 lane 5 r260 (reduced-image screen with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH; control 567). Frame reading: with the
// 12/8 factor ahead of t at the three clamps the 4-byte slot shared by the two activation lengths and the settle
// length (10 references) leaves the frame (0x24 -> 0x20), so retail keeps those lengths in memory while it holds the
// factor. Forms: the three clamp tests as `t >= 0.001f` 567 (same code); the first clamp's 0.001 default in an else
// arm 689 (2879 B), all three that way 604 (2875 B); the first step as one conditional expression 571; the alignment
// weight as one expression after the displacement 667 (2880 B).
// M3 lane 13 r174 (reduced-image screen with 0x1eb6f0, 0x1ed4a0 and 0x30bf0; control 567, aligned distance 709). Retail
// evidence for the factor order: it reads s->fast three times (AL for the first clamp, CL for the second, AL for the
// third) and keeps the second read in CL across the limited, start, distance and active stores for the duration's
// `fast ? 7 : 1` (`neg cl; sbb ecx, ecx`), where ours reads the flag again; that sharing needs the second clamp's 12/8
// factor chosen unconditionally ahead of its 0.001 test (the first clamp's factor is also selected ahead of t in
// retail). With the second clamp's factor first (alone) the allocator gives q EBX from entry over its whole range
// (rank 23) and the flag ECX, both as retail, and d no longer gets EBX; but d's entry piece (rank 26) then outranks b
// (23) for EDX, b moves to EDI and arrives on the stack (a sixth stack argument, so 0x1eb6f0's call changes), the
// clock pointer is no longer held in EDI and the three lengths' slot joins b's home (frame 0x20): 741 (aligned 618).
// Retail keeps b in EDX, the clock pointer in EDI and reads d from its home at each of its five uses. Forms: the
// factor first at the first clamp 679 (frame 0x20), the third 664 (frame 0x24), the first two 710, all three 718; the
// flag read once into a local for the second clamp and the duration (diagnostic) 721; on the second-clamp form, the
// activation displacement through vector3d_from_points3d 726, the alignment dot as dot3f(a, d) 741 (same code), the
// displacement rows ahead of the alignment dot 741, the helper displacement with all three factors first 698; the
// helper displacement on main re-measured 665. Lead: on the second-clamp form one more reference of b, or one fewer
// of d, in the block of the alignment dot and the displacement rows (their ranks are 30 minus 7 and 30 minus 4).
// M3 lane 11 r188 (fast screen with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH in every trial; control 567 at 2877 B,
// aligned 268 with registers, stack offsets and jump targets masked; body unchanged). GA r16's structural lead rebuilt
// on this body (three-call step helper with the factor first, two-call ramp helper, the limit read at each use, the
// delta, impulse, target and both refreshes through the existing vector helpers, the zero-tick sample as a selected
// pointer): 644 (2858 B, first +0x28, masked 172, the caller kept), its minimal form 622 (masked 178), its early-return
// helper form 720 (masked 148). New on the 644 form: the three tick scalings given the member's address for both
// arguments, `vector3f_scale(&out->position, ticks, &out->position)` (lane 15 r143's form, measured there on main)
// 709 (2875 B, masked 139); the ramp helper's remainder without its two named halves 643 (2860 B, masked 160); both
// 708 (2876 B, masked 137); `s->distance = len3;` 682 (masked 208); len3 as one conditional 644 (same code); w as
// dot3f(&s->direction, q) 715 (2865 B, masked 159), with the scalings and the remainder form 717 (2886 B, masked 135);
// the step helper's factor chosen by an `if` 645 (masked 177); the early-return helper form with the member-address
// scalings 717 (2877 B, masked 134, the lowest masked count so far; held as a patch), with the w dot3f as well 721
// (masked 136). Left on the 134 form: the step keeps a copy of the 0.001 register where retail's step takes that
// register itself and compares with the memory constant afterwards; retail forms both ramp halves before the two
// subtractions; the impulse factor's products take the rate and the axis loads first; a function-wide XMM zero where
// retail builds each zero in place. The positional count rises on every one of these, so none is kept.
// Selecting the zero-tick input at the scale call or scaling the two sources in separate branches 715/702.
// A common failed-step reset 662, ticks alone as the failure result 726 (frame 0x20), reset and completion in the
// same exit 586. Failure assigned from the settling test after/before velocity publication 588/614, one velocity
// adjustment for both settling paths 662, settling outcome with the common reset 657. The sample still lacks EBX.
// M3 lane GB r44 (26 fast trials across 3 batches with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all matched peers MATCH unless
// noted; control 567 at 2877/2881 B, +0x9, fr=0x24, al=698, mk=419; body unchanged): on main's 567 body, both ramp halves
// formed before subtraction (`up = (e * 4.f) * 0.5f; down = ((e - third) * 3.f) * 0.5f; rem = step - up - down;`) 579
// (mk 270), coalesced `e = 0.001f; if (!(0.001f > t)) { e = rate * k; if (!(t > e)) e = t; }` 578 (mk 266), both halves +
// unfolded lo/hi + est 682 (al 574), `&out->position` at all three vector3f_scale calls 569 (2884 B, al 627, mk 254; with
// both halves 579). On the 3-call step + 2-call ramp structural lead (no vector3f_add, 0x1eb6f0 MATCH): coalesced `e`
// reproduces retail's exact 7-insn clamp and memory 0.001f compare (711, +0x5, al 439, mk 150; with `&out->position`
// scaling 716 at 2884 B, mk 133; early-ret step 723/721 at +0x28, al 375, mk 135; with `0.001f >= e3` and dot3f 723-731);
// existing `basis_dot_xzy` (vector_products.h) for both activation lengths recovers retail's exact i/k/j x87 sqrt order and
// in-place delta scaling with no `movaps` copies, dropping ternary-cap + unfolded lo/hi/est + `&out->position` scaling from
// 717 to 588 (2879/2881 B, +0x1d, al 344, mk 141, 125 consecutive byte-identical insns and no hoisted xorps), and with
// coalesced `e` + `rem_cnt` reaching exact 734/734 insns and mk 116 (590 raw at 2867 B, +0x5, al 392; no `rem_cnt` 676;
// early-ret + `rem_cnt` 693, mk 122). Clean forms on `basis_dot_xzy` without match-only forms (`vector3f qr = counter == 0
// ? *g_4687a4 : *q;`, `position` scaling, plain lo/hi and `e3 > 0.001f`) keep 0x1eb6f0 MATCH and all three entry homes at
// 702-727 (al 380-409, mk 161-168; mutating `q` loses 0x1eb6f0 at 745).
// M3 lane GB r46 (42 untried fast trials across 3 batches with 0x1eb6f0, 0x1ed4a0, 0x30bf0 and 0x24590 all MATCH
// unless noted; control 567 at 2877/2881 B, +0x9, al 698, mk 408; body unchanged): zero-new-helper forms on main:
// `basis_dot_xzy` alone 669 (+0x5, hoists `xorps xmm6`), `s->limit` read directly 681 (+ `s->distance = len3` 671),
// both 677 (+ ramp halves 676 at 2881/2881 B), `basis_dot_xzy` + `vector3f_scale(&delta)` 661 (+ `vector3d_from_points3d`
// + `vector3f_scale(&s->impulse)` 695); existing `PIN` clamp with `k` first all-3/c1+c3/c2 726/686/724 (breaks `0x1eb6f0`
// 22; + `basis_dot_xzy` 715, + no `limit` 734, + halves 722), `PIN` with inline `k` 814 (+ `basis_dot_xzy` 802, + no `limit`
// 813); unfolded `lo/hi` + `est` + `rem_cnt` 681 (no `volatile` `cnt` 691, + `magnitude3d(&qr)` settle 681, + coalesced `e`
// + halves + `&out->position` 681), + `basis_dot_xzy` 597 (eliminates hoisted `xorps`, +0x9; + halves 597; + no `limit` 590;
// + coalesced `e` 575; + coalesced `e` + halves 573 at 2883 B, 734/734 insns, al 659; + `&out->position` 580; + target/dir
// helpers 667, al 541; + `src` pointer 676/686); main + coalesced `e` / `magnitude3d(&qr)` settle / `0.001f < e3` all 567
// (same code); main + `src` pointer 594. `__forceinline` 3-call step + 2-call ramp structural leads (`s_ease_state const *`):
// ternary/coalesced/early 668/690/721 (all `0x1eb6f0` MATCH, mk 197 on coalesced; + `vector3f_scale(&qr)` 604; + active
// `vector3f_add_scaled` 689; + `0.001f < e3` or `magnitude3d(&qr)` 690; no `rem_cnt` 663).
// M3 lane 4 r289 (fast screens with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless noted; control 567). Allocator
// reading: d's candidate (priority 16, cost 16, nine references) is coloured last, into EBX over the update block, and
// q's starts at the output copy (priority 38, EDX). Forms: the three 12/8 factors as `k = 8.f; if (s->fast) k = 12.f;`
// 567 (same code); `long counter = s->counter;` read at the top 735 (2861 B, 0x1eb6f0 31); the length-cap test named
// once (`bool limited`) for len3 and `s->limited` 701 (2873 B); the three `< 0.f` floors (rem, rem2, lo) through the
// file's MAX 570; the active block's alignment weight as one expression 567 (same code). Body unchanged.
// M3 lane 1 r194 (fast screens with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless noted; control 567). A 524 set
// (2869 B; full check of the 522 form lost nothing), HELD at review, body as on main: it needs the clamp helper inlined
// through __forceinline with the factor read ahead of its `if` and qr as a whole-point copy (forms kept only on a byte
// match); without them the rest (3)-(6) is 581, worse than main, and the helper left to the compiler is 881 (calls). The set,
// each part from retail's code: (1) the three clamps as one three-call helper, ease_step, that reads the fast flag ahead of its `if`:
// retail selects the 12/8 factor before 3/8 of the distance at all three, and at the second clamp that same read
// serves `s->fast ? 7 : 1` (`neg cl` on the CL loaded at the clamp), so the read is not inside the `if` (inside it
// 660); (2) the output's lo and hi as `0.5f * ((x - third3) * 3.f)`: retail multiplies by 3.0 and by 0.5 apart
// (xmm7/xmm6), where `(x - third3) * 3.f * 0.5f` folds to one product by 1.5 (folded 672, `/ 2.f` 672; LEAD,
// match-only: the two `* 3.f` parts named, then halved, 522); (3) s->limit read at each use (retail reloads
// [esi + 0x48] three times; a limit local 706); (4) the impulse through vector3f_scale and vector3f_add (by hand 709
// with the caller 0x1eb6f0 at 2); (5) a target pointer formed once for both arms and the refresh (retail's `lea eax,
// [esi + 0x30]` ahead of the branch; without it 665); (6) both direction refreshes through vector3d_from_points3d
// (by hand 531); (7) qr as `vector3f qr = counter == 0 ? *g_4687a4 : *q;` (retail copies it whole through EDX after
// the cmove; main's reassigned q with a member copy 738/751, the caller 22). Still differs: d in EBX at entry where
// retail keeps q (q's piece still starts at the output copy), the output head's float homes (retail holds 3.0 and
// 0.5 in xmm7/xmm6 and spills third3, cnt and the inner MAX to the stack), the first arm's `+ 3.f + 0.5f` folded to
// 3.5 (retail adds them apart) and the align arm's j, i, k store order. Forms: a ramp-distance helper
// (`speed * ticks * 0.5f`; it folds after inlining) 733; a ticks helper for the two activation ramps 525 (written
// out 522); the delta through vector3d_from_points3d 670 (with the limit local 708) and its scale through
// vector3f_scale 522 (same score); the factor read after 3/8 529, after `result = 0.001f` 525; the third clamp
// written out 592; qr through a pointer ternary 522 (same score); this update block with main's output stage 731
// (caller 22), main's update block with this output stage 701. On 522: the first arm's ticks rounded from a named
// sum 598, with `3.f - cnt` named 535, `3.f - cnt` named alone 616, cnt not volatile 621 (with the named sum 626,
// with both 626), the qr scale through vector3f_scale 636, the step helper with an early `return 0.001f` 692 (factor
// first 689), its cap through MIN 682. A forced-ranking search on the 670 form found no single decision that moves
// the entry (best 666).
// M3 lane 14 r188 (fast screens with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless noted; control 567, aligned
// 681, masked 268). Retail reading: q is loaded into EBX at entry, EBX then serves as the copy temporary of the start
// copy (ECX keeps the fast flag for the duration, EDX the start address, EDI the position), and q is reloaded into EBX
// right after the activation block's first normalize call, so q's second piece spans the active block and the 0.866
// test; d is read from its stack home at each use. Forms: the 12/8 factor read once into a function-scope local for
// all three clamps 767 (2827 B, 0x1eb6f0 22); a target pointer for both activation arms and the refresh 567 (same
// code); that with s->limit read at each use 680; with both direction refreshes through vector3d_from_points3d 597
// (2875 B, aligned 582, masked 247); that with s->limit read at each use 661 (aligned 565, masked 237). Body unchanged.
// M3 lane 5 r280 (reduced-image screen with all of this file's functions and 0x30bf0, all MATCH unless noted; control 567,
// aligned 681, register-masked 289). Allocator reading: q has one candidate, from the output copy on (priority 38, EDX); d's
// over the update block scores 16 (+54 from its references, 30 of them from the alignment dot's block, where five
// candidates are referenced; -38 from 21 blocks it spans unreferenced) and takes the one free register left, EBX. So
// retail's EBX for q from entry needs d's candidate at or below zero (it never gets a register in retail). Forms: the
// tick length read through a file-local inline accessor at every use 726 (2860 B: the clock is no longer held in a
// register); the ticks-per-second conversion through one 567 (same code); both 726; the read-only pointer parameters
// (a, b, d, q, pos) declared const 567 (same code). Diagnostic: the caller passing `state` without its address-taken
// reference 567 here (0x1eb6f0 4), so the callee does not follow the caller's escape of the state. Body unchanged.
// M3 lane 11 r203 (fast screens with 0x1eb6f0, 0x1ed4a0 and 0x30bf0, all MATCH unless noted; control 567, aligned
// 681, register-masked 268). On lane 1 r194's held 524 set (re-measured 524, aligned 518, masked 185): the step helper
// taking the 12/8 factor as its argument (`ease_step(distance, factor)`, each caller passing `s->fast ? 12.f : 8.f`, so
// the factor is formed ahead of the 3/8 product with no declaration ahead of the `if`) 557 at 2859 B (aligned 500,
// masked 171); its two parameters swapped 557 (same code); with qr through a pointer ternary 557 (same code); qr copied
// in an if/else 612; copied whole, then replaced on the first tick 732 (caller 0x1eb6f0 22); a named source pointer with
// a member copy 636; main's reassigned q with its member copy 753 (caller 22); the 524 set with main's reassigned q and
// an aggregate copy 744 (caller 22), with the factor argument as well 754. Held as a patch (557): it still needs qr as
// a whole-point copy. Left on it: d in EBX at entry (retail q), the clamp's xmm numbering, the ramp's up/down products
// (retail forms both before halving them) and the output stage.
// Projecting the published sample scored 669, using it for the working sample 672, both 685, and taking one
// sample copy for all three uses 649. Scaling the steady, early or settling displacement directly from the
// working vector scored 716/678/607. A common ramp scale scored 772, a separate ramp displacement 738,
// and converting all three output speeds from the working vector 725. The existing fallback normalizer
// at activation, refresh or both scored 731/721/795. It stays out of line where retail calls 0x30bf0.
// With both sites changed the sampled velocity takes EBX and the zero tick selects its fallback with cmove,
// as in retail. That form shortens the function to 2808 bytes. The opening body keeps the direction in EBX.
// Completed angular gains chosen per interval at activation, refresh or both 578/606/602. Settling clock
// step chosen per interval 679; with activation, refresh or both 685/699/701. Upper endpoint first at
// activation and refresh 574. All retained the 0x24 frame and the direction in EBX at +0x9. Retail
// keeps the sampled velocity there and multiplies the clamped starting alignment after the branches join.
// Measuring projected speed only before settlement scored 694, after measuring the target distance 716.
// Comparing signed stopping distance directly scored 715. Carrying acceleration and stopping distance
// together scored 689. Qualifying the speed measurement by time and state scored 670, resolving acceleration
// with admission 684, and measuring only in the positive-speed phase 681. Using remaining clearance scored
// 662 at 2872 bytes. All eight still load the supplied direction into EBX at entry.
// At activation / refresh / both, staging the difference before in-state normalization 702/693/730,
// resolving the fallback in the working vector 683/686/755, storing directly on success or failure
// 715/695/785. Carrying the heading through the angle limit from refresh / activation 693/787,
// storing it in the two angle branches 735/807. At 755/785/787/807 the sample takes EBX with
// the zero-tick cmove. The direction displaces the clock from EDI. The frame stays 0x24.
// At +0x9 EBX still holds the direction. Sharing the bounded distance 679, subtracting the
// halves from each bound 720, both 687, carrying the raw length 679 or the length and bound 668.
// With mode before the product, live limit, scaled impulse and sample pointer selection the
// first three give 736/708/714. The sample then takes EBX with cmove. point_offset_along_vector
// for the live steps 659, for all three 688, paired with vector3d_from_points3d 564 (2883 bytes,
// NOT kept: three points). On the paired form, basis_dot_xzy for both lengths 731, scaling the
// move and impulse 684, adding the impulse in place 648, both 682, with basis_dot_xzy 745
// or with scale and addition through the output 712. Mode first on the paired form 725,
// with basis_dot_xzy 690, splitting the half ramps too 656 (+0x1d, mode stays in CL).
// GD88 (567 unchanged, 21 trials): on the paired point_offset_along_vector + vector3d_from_points3d
// form (564, 2883 B, all peers including 0x1eb6f0 MATCH), vector3f_scale on delta alone 564, live
// steps only 564, MAX floors on rem/rem2/lo 564, magnitude3d on activation lengths or all three 736,
// with vector3f_add on delta 706, dot3f on both remaining dots 679, vector3f_add_scaled on early
// ramp 678, vector3f_scale on qr 676, on impulse alone 684, inline settle locals 592, existing
// component_time_step 723, combined dot3f/add_scaled/settle cleanup 675, activation step only 675,
// unfolded lo/hi 661, direct s->limit 680, target pointer 677; on 567 base, component_time_step 726,
// dot3f + early vector3f_add_scaled 681, compound assignments on delta and qr 567. Body unchanged.
// M3 lane GD r90 (18 compiled untried fast trials across 2 batches with 0x1eb6f0, 0x1ed4a0, 0x30bf0 and 0x1eb640
// all MATCH every run, 0 caveats except member method; control 567 at 2877/2881 B, +0x9, al=727, mk=408):
// reordering parameters to (s, out, update, dt, a, b, d, q, pos) with 0x1eb6f0 updated ties 567 identically;
// a member method on s_ease_state 668 (2880/2881 B, +0x5); dropping the position pointer local everywhere for
// direct out->position 653 (2887 B, al=673, mk=393; same with k-j-i settle sqrt or reordered parameters);
// vector3f_add on delta + impulse (now already in this file) 678 on HEAD, 648 on the 564 paired base (649
// dropping position local, 660 both); pure shared helpers + reordered parameters 743 (2859 B, al=638, mk=316).
// On the 3-call step + 2-call ramp + basis_dot_xzy + vector3f_add structural lead (all three entry homes
// q=EBX, pos=EBP, g_510c54=EDI with 0x1eb6f0 MATCH): dropping the position local everywhere drops the coalesced
// step form to 552 (2871/2881 B, +0x5, 733/734 insns, al=423, mk=165; identical with reordered parameters; NOT
// kept: 1-caller helpers and match-only forms); ternary cap kills hoisted xorps at exact 2881/2881 B and +0x1d
// (645, al=419; same with reordered parameters); early-return step 712 (2882 B, +0x1d, al=414, mk=167); inline
// ternary clamps without helpers 719 dropping position local (same with reordered parameters) / 715 keeping it.
// Body unchanged at 567.
// M3 lane GD r93 (142 compiled fast trials across 11 batches with 0x1eb6f0, 0x1ed4a0, 0x30bf0 and 0x1eb640
// all MATCH unless noted; control 567 at 2877/2881 B, +0x9, 734/734 insns): pure real-form trials on HEAD
// without file-local helpers did not beat 567: real n = 6.f with n += rem / e 613 (692 on the 564 paired base,
// 638 also dropping volatile on cnt and the position pointer alias, 684 also with dot3f); all existing repo
// helpers (basis_dot_xzy, vector3d_from_points3d, point_offset_along_vector, vector3f_scale, vector3f_add,
// vector3f_add_scaled, dot3f, magnitude3d) plus non-volatile cnt and direct out->position 609 (+0x9, al=499,
// mk=180; 627 keeping volatile cnt; 721 with 12/8 before 0.375f, breaking 0x1eb6f0 to 22; 661 also using
// conditional dereference for qr and fail-first 0.001f >= e3 at +0x1d, al=314, mk=110). Match-pursuit lead
// held as a patch (NOT kept: file-local 1-caller helpers and match-only forms): a plain static inline 3-site
// step-speed helper (inlines identically under /Ob1 without forceinline; 12/8 before 0.375f, coalesced result)
// plus a file-local k-j-i vector-length helper on settle qr, direct s->limit, non-volatile cnt, direct
// out->position, existing repo vector helpers, conditional-dereference qr copy, fail-first 0.001f >= e3,
// parenthesized dl squared length, and initializing f to third3 before an if-clamp reaches 547 (2873/2881 B,
// +0x1d, 733/734 insns, al=224, mk=47, killing hoisted xorps in the output stage and matching 117 consecutive
// insns around refresh and all 132 tail insns); adding n = 6.f with n += rem / e gives 548 (2891 B, al=224,
// mk=47, killing the global 0.001f register and matching the alignment dot k-j-i order); inlining e3 / 3.f at
// all three output uses drops raw score to 401 (2869/2881 B, +0x1d, exact 734/734 insns, al=272, mk=87), all
// held as a patch. Real parts of the held lead (existing repo helpers, direct s->limit, non-volatile cnt,
// direct out->position, dropping one-use settle locals) alone scored 609; match-only parts are the 3-site
// step-speed helper, k-j-i length helper, conditional-dereference qr copy, fail-first 0.001f >= e3, dl
// grouping, and the f = third3 if-clamp (or inlining third3). Also tried on the lead: non-inline/early-return/
// ternary/PIN step forms 560..903; file-local ramp, triangle-area, and clamp helpers 590..799 (file-local
// clamp helper or if/else active clamp breaks 0x1eb6f0 to 22); distance3d on dl 647; direct vector3f_scale
// removal on impulse 726 (breaks 0x1eb6f0 to 2); 3-local ramp third/up/down before subtraction 553 (still
// copy-propagated into step - up first); direct MIN argument to vector3f_add_scaled 652; swapping lo before
// hi 547; distance-first step parameter order 554. Remaining 47 masked diffs on the held lead are 4 small
// clusters: ramp 1/2 computing third, up0, and down0 ahead of both subtractions, output 3.0f vs third3 XMM
// priority without re-hoisting 0.0f, site-3 s->distance load ahead of 12/8, and settle fstp/nq interleaving.
// Body unchanged at 567.
// M3 lane GA r156 (23 untried compiled fast trials across 2 batches with 0x1eb6f0, 0x1eb640, 0x1ed4a0 and 0x30bf0 all
// MATCH every run, 0 caveats; control 567 at 2877/2881 B, +0x9, 734/734 insns; body unchanged): on clean 567 (12 pure
// real forms): `PIN(...) * g_510c54->rate` in settle, negated `||` closing flags test, and `6.f + rem / e` all tie 567
// (identical code); ternary `step`/`len3` limit clamps 571 (`2877 B`); sequential `rem -= up * 0.5f; rem -= down *
// 0.5f;` 579 (`2876 B, 734/734 insns`); inlined `PIN` weights `v` and `w` 667 (`2880 B, +0x5`); ternary `n`/`n2` 677
// (`2879 B`); `MAX(0.f, step - up - down)` with `0.5f * (...)` halves 735 (`2869 B, +0x5, 727/734 insns`; same 735
// with `n += rem / e`; 719 also with `MAX` `lo`/`hi`; 728 also with a `double` settle factor local; 728 on the 564
// paired `point_offset_along_vector` + `vector3d_from_points3d` base). On a file-local 3-site step helper taking
// `(bool, real)` + k-j-i length helper + existing vector helpers (11 match-pursuit trials, NOT kept: 1-caller helpers
// and match-only forms): coalesced cap + `if (rem < 0.f)` 546 (`2871/2881 B, +0x1d, 733/734 insns`, held as a patch; +
// `double` settle factor local 550 at `2877 B, 738/734`; + `MIN(third3, ...)` 575 at `2850 B`; + `MAX(0.f, ...)` ramp
// 694/708); ternary cap 592 (`2828 B`), + `MAX` ramp 740, + `MIN(third3, ...)` 706, + `double` settle factor 731, +
// all combined 695 (`2866 B, 734/734 insns`, identical to taking `s_ease_state const *` in the step helper). Body
// unchanged at 567.
// M3 lane GB r160 (22 untried compiled fast trials across 4 batches with 0x1eb6f0, 0x1eb640, 0x1ed4a0 and 0x30bf0 all
// MATCH every run, 0 caveats; control 567 at 2877/2881 B, +0x9, 734/734 insns; body unchanged): on clean HEAD (10 pure
// real forms): `hi` before `lo` and reversed ramp subtraction `step - down * 0.5f - up * 0.5f` tie 567 (`2877 B`);
// `basis_dot_xzy(&delta, &delta)` for both activation lengths alone or with `dot3f` on both remaining dots 669 (`2874 B,
// +0x5, al=589..590, mk=241..245`); separating `total = ... + 3.f; s->ticks_left = (long)(total + 0.5f);` to stop `+ 3.f
// + 0.5f` folding to `+ 3.5f` 688 (`2870 B, +0x5`; + `dot3f` at all four dot sites 683; + 2-use `3.f - cnt` local 697);
// halved ramp locals `down` before `up`, `up` before `down`, or paired with `hi` before `lo` 757 (`2835 B`, folds `4 *
// 0.5` and `3 * 0.5`). On match-pursuit forms with a file-local 3-site step-speed helper and a file-local k-j-i length
// helper (12 trials, held as a patch, NOT kept: one-caller helpers and match-only forms): `basis_dot_xzy` + `target`
// pointer + `point_offset_along_vector` + `dot3f` reaches 495 (`2873/2881 B, 734/734 insns, al=331, mk=101`; separating
// `total + 0.5f` fixes the `+ 3.5f` fold at 621 / 517 / 515 with `MIN`, `mk=84` with `vector3f_scale` on `delta`; `up`/`down`
// ramp reordering 643..738; `n = 6.f; n += rem / e` 643..661). Body unchanged at 567.
// M3 lane GC r98 (24 compiled untried fast trials across 3 batches with 0x1eb6f0, 0x1eb640, 0x1ed4a0 and 0x30bf0 all
// MATCH every run, 0 caveats; control 567 at 2877/2881 B, +0x9; body unchanged): on clean HEAD (15 trials), existing
// `scale_particle_vector_2b` on the three tick-rate position scales (with `particle_direction_squared_2b(&qr)`) and
// in-place tick-rate multiplies both score 565 (`2877 B`, -2 under bar); existing `particle_direction_squared_2b(&qr)`
// alone, dropping `long counter` to read `s->counter` directly at all three uses, and `point_offset_along_vector` in
// both settle arms all tie 567 (`2877 B`); existing `dot3f_kij` on the `0.8660254f` direction check 569 (`2877 B`), on
// `w` 693 (`2862 B, +0x5`), on both 690 (`2866 B`); `scale_particle_vector_2b` on `&out->position` 635 (`2879 B`), on
// `delta` 668 (`2880 B, +0x5`), on `qr` 701 (`2854 B`), on all three (`delta`, `qr` and position) 681 (`2872 B`);
// `point_offset_along_vector` in the early arm 681 (`2873 B, +0x5`); computing `dist` before `vector3f_scale(&qr, ...)`
// 701 (`2854 B`); dropping `volatile` on `cnt` alone 709 (`2849 B, +0x5`). On the `564` paired
// `point_offset_along_vector` + `vector3d_from_points3d` base (7 trials): `scale_particle_vector_2b` on the three
// position scales 566 (`2883 B`; same 566 with `point_offset_along_vector` in both settle arms, 567 also reading
// `s->counter` directly); `particle_direction_squared_2b(&qr)` 567 (`2883 B`, + `dist` before `vector3f_scale(&qr)`
// 679, + `point_offset_along_vector` in early/settle arms 682); in-place tick-rate multiplies 590 (`2877 B`). On the
// held 3-site step-helper match-pursuit lead using existing `particle_direction_squared_2b(&qr)` (2 trials, held as a
// patch, NOT kept: one-caller helper and match-only forms): unfolded `3.f`/`0.5f` + `vector3f_scale(&out->position)`
// 598 (`2827 B, +0x1d`); folded `3.f * 0.5f` + `scale_particle_vector_2b` + `point_offset_along_vector` 690
// (`2832 B, +0x1d`). Body unchanged at 567.
// M3 lane 16 r274 (fast screens with 0x1eb6f0, 0x1eb640, 0x1ed4a0 and 0x30bf0, MATCH each run; control 567 at
// 2877/2881 B, +0x9): the first-settle stores with the minimum ahead of the distance 634 (2869 B); the settled flag set
// after both stores 577; the refresh's target rows as `pos + direction * dt` 567, the activation's target rows as `pos +
// delta * r` 567 and the refresh's weight rows as `target + direction * w` 567 (the same count each). Body unchanged at
// 567.
// M3 lane GB r165 (12 untried compiled fast trials with 0x1eb6f0, 0x1eb640, 0x1ed4a0 and 0x30bf0 all MATCH every run,
// 0 caveats; control 567 at 2877/2881 B, +0x9; body unchanged): on clean HEAD (10 trials), in-place `*= 0.5f` on `up`/
// `down` and `up2`/`down2` before `step - up - down` 579 (`2876 B`; + existing `scale_particle_vector_2b` on the three
// tick-rate scales and `particle_direction_squared_2b(&qr)` 577 at `2876 B`), fail-first `len <= 0.001f` in the settle
// align arm 585 (`2881/2881 B`), `if`-clamps for settle `settle_distance`/`settle_minimum`/`len4`/`m2` 611 (`2880 B`; +
// `scale_particle_vector_2b` and `particle_direction_squared_2b(&qr)` 609 at `2880 B`), interleaved in-place `lo *= 0.5f;
// hi *= 0.5f;` 673 (`2873 B`; + in-place ramp halves 674 at `2872 B`; + `ticks += 0.5f` 674 at `2875 B`), factored
// `(up + down) * 0.5f` at both ramps 737 (`2852 B`), and `if`-clamp on `f` on clean HEAD 746 (`2804 B`). On match-pursuit
// forms combining a file-local 3-site step-speed helper with existing vector helpers including
// `particle_direction_squared_2b(&qr)`, in-place `*= 0.5f` ramp and output halves, and `ticks += 0.5f` (2 trials, NOT
// kept: one-caller helper and match-only forms): `MIN` clamp on `f` 719 (`2865 B, +0x1d`); `f = third3` `if`-clamp +
// `n += rem / e` + `rem_ticks` 684 (`2886 B, +0x1d`). Body unchanged at 567.
// M3 lane 15 r237 (H2M_FAST with 0x1eb6f0, 0x1eb640, 0x1ed4a0, 0x30bf0 and 0x1ecf50, all MATCH; control 567). Retail
// selects the first clamp's 12/8 factor (`mov al, [esi+0xc]`, then the 12/8 constant load) ahead of the 0.375
// product and compares the product with the rate times the factor. Forms: that factor declared ahead of the first
// clamp's product 679 (2858 B); ahead of all three clamps' products 718 (2855 B); the activation block's fast byte
// read once into a `bool fast` local 716 (2876 B); the alignment dot as `dot3f(a, d)` 567 (same score); the first two
// hoists with the `fast` local 714 (2862 B). Each form that changes how the first block reads the fast byte takes the
// caller 0x1eb6f0 from MATCH to 22. Body unchanged at 567.
// M3 lane GA r169 (14 untried compiled fast trials with 0x1eb6f0, 0x1eb640, 0x1ed4a0, 0x30bf0 and 0x1ecf50 all MATCH
// every run, 0 caveats; control 567 at 2877/2881 B, +0x9; body unchanged): on clean HEAD (12 trials), `basis_dot_xzy`
// on `qr` length 570 (`2877 B`); `basis_dot_xzy` on `s->alignment` and `align` 601 (`2871 B`); `vector3f_scale` on
// `s->impulse` alone 613 (`2893 B, al=535, mk=224`); refresh-only `point_offset_along_vector` 659 (`2868 B`);
// `vector3d_from_points3d` on `delta` alone 665 (`2880 B`); `length_sq3f` on both `delta` lengths 668 (`2880 B`);
// `vector3d_from_points3d` on both direction refreshes alone 678 (`2872 B, mk=235`); `dot3f_kij` on `s->alignment`
// and `align` 681 (`2870 B`); activation-only `point_offset_along_vector` 684 (`2867 B`); `basis_dot_xzy` on the
// `0.8660254f` direction check and `w` 690 (`2866 B`); 2-use `3.f - cnt` local alone 702 (`2857 B`); grouped
// `step - (up * 0.5f + down * 0.5f)` at both ramps 760 (`2846 B`). On the match-pursuit 3-site step-helper lead
// (2 trials, NOT kept: one-caller helpers and match-only forms): passing `(s_ease_state const *, real)` to the step
// helper 721 (`2809 B, al=252, mk=99`), and grouped ramp sum-subtraction 766 (`2810 B, al=269, mk=113`). Body
// unchanged at 567.
// M3 lane GB r174 (12 untried compiled fast trials with 0x1eb6f0, 0x1eb640, 0x1ed4a0, 0x30bf0 and 0x1ecf50 all MATCH
// every run except `copy_vector` moving `0x1eb6f0` to 8, 0 caveats; control 567 at 2877/2881 B, +0x9; body unchanged):
// compound `*=`/`+=` assignments on `delta`, `s->target` weight and `qr`, `0.f > rem`/`rem2`/`lo`, exact float
// fractions (`3.f / 8.f`, `1.f / 3.f`, `1.f / 4.f`, `2.f / 5.f`, `1.f / 5.f`), and dropping the explicit `double`
// cast in settle `step` with a named `remain = len - step` ternary all tie 567 (`2877 B`, same code); existing
// `bit_vector_set(&out->flags, 2, ...)` 570 (`2877 B`); ternary limit clamps for `step` and `len3` 571 (`2877 B`);
// ternary `out->flags = ...` 582 (`2885 B`); existing `vector3f_negate_ab` in both settle arms 666 (`2917 B`);
// existing `real_point3d_set` on all three `s->target` writes 683 (`2880 B, +0x5`); existing `vector3f_assign` on
// explicit vector writes 695 (`2881/2881 B`); existing `copy_vector` on all six vector copies 733 (`2870 B, +0x2`,
// `0x1eb6f0` 8); existing `real_truncate` on all four integer truncations 740 (`2932 B, +0x5`). Body unchanged at 567.
// M3 lane AO r19 (fast with 0x1eb6f0 and 0x1ed4a0 MATCH each run; control 567 at 2877/2881 B, +0x9: our EBX takes d's
// stack slot at entry, retail's takes q's). Forms: the activation pin and its 0.4 scale as one statement 567; the settle
// angle threshold written constant-first 567 (same code each); the first delta length through magnitude3d 668 (2880 B,
// +0x5), both delta lengths through it 668; n2 as one conditional 578 (2880 B); the unlimited target written in one
// expression per axis (no store and reload of the dt step) 730 (2855 B); the settle minimum as `MAX(dist, 0.001f)` 569;
// the settle length clamp as `MIN(len, m)` 568. Body unchanged at 567.
// M3 lane 16 r288 (fast with 0x1eb6f0, 0x1eb640, 0x1ed4a0, 0x30bf0 and 0x1ecf50 MATCH each run; control 567 at
// 2877/2881 B, +0x9). Forms: the closing flags write as the other arm under the negated test 567; the remaining time
// compared as `(real)(s->duration - counter) > 4.f` 567 (same code each); the first clamp's `e` set in both arms of
// an if/else (no default store) 689 (2879 B); `n` as one conditional 677 (2876 B); the first clamp's floor
// as `MAX(rem, 0.f)` 568. Body unchanged at 567.
// M3 lane GA r174 (13 untried compiled fast trials with 0x1eb6f0, 0x1eb640, 0x1ed4a0, 0x30bf0 and 0x1ecf50 MATCH every
// run, 0 caveats; control 567 at 2877/2881 B, +0x9; body unchanged): on clean 567 HEAD (11 trials), retail's `j,k,i`
// order for `w` alone and `k,j,i` order for `s->alignment` alone both tie 567 (`2877 B`); existing `distance3d(pos,
// &s->target)` scores 569 (`2877 B`); forming `down` before `up` via `0.5f * ((e - third) * 3.f)` and `0.5f * (e * 4.f)`
// at both ramps scores 579 (`2876 B`, still scheduling `step - up` ahead of `down`); explicit `j,i,k` settle arm-1
// position stores with existing `scale_particle_vector_2b` score 593 (`2883 B`); retail's `j,k,i` `align` dot alone or
// with all three dot orders scores 612 (`2889 B`, `614` with `scale_particle_vector_2b` + `particle_direction_squared_2b`,
// `616` also on the `564` paired `point_offset_along_vector` + `vector3d_from_points3d` base); non-folding `0.5f * (...)`
// `hi` before `lo` scores 673 (`2873 B`); `point_offset_along_vector` on activation plus the first refresh target only
// (paired with `vector3d_from_points3d`) scores 685 (`2872 B, +0x5`). On the held match-pursuit lead with a plain
// inline 3-site step helper (`(distance, fast)`), existing `particle_direction_squared_2b(&qr)`, existing
// `scale_particle_vector_2b`, non-folding `0.5f * (...)` `hi`/`lo` and `down`/`up`, conditional-dereference `qr`,
// fail-first `0.001f >= e3`, and `f = third3` if-clamp (2 trials, held as a patch, NOT kept: one-caller helper and
// match-only forms): keeping `third3` scores 541 (`2883/2881 B, +0x1d, al=419, mk=172`, `0x1eb6f0` MATCH, killing the
// hoisted zero without a separate length helper), and inlining `e3 * 0.33333334f` scores 561 (`2865 B, +0x1d, mk=169`).
// Body unchanged at 567.
// M3 lane GB r180 (18 untried compiled fast trials across 2 batches with all 5 matched peers 0x1eb6f0, 0x1eb640,
// 0x1ed4a0, 0x30bf0 and 0x1ecf50 MATCH every run, 0 caveats; control 567 at 2877/2881 B, +0x9, fr=0x24, 734/734 insns,
// al=717, mk=268; body unchanged): on clean HEAD (10 trials), existing `copy_vector(&nq, &qr)` alone, `len - m + 0.001f
// < step`, split `rem_ticks - 0.5f` in the `cnt >= 5.f` arm, and `dist >= lo` all tie 567 (`2877 B`); `++s->counter`
// with reversed closing compares 568 (`2877 B`); moving `m` inside `if (len > 0.001f)` 569 (`2877 B`);
// `point_offset_along_vector` only on the second (`w`) refresh update 573 (`2883 B, al=607, mk=251`); `double
// rate_scale` local in settle 588 (`2884 B`); swapping `nlen != 0.f` first in settle align 641 (`2871 B, fr=0x20`);
// `qr_rate` local with `scale_particle_vector_2b` and `particle_direction_squared_2b(&qr)` 701 (`2854 B`). On the
// `564` paired `point_offset_along_vector` + `vector3d_from_points3d` base: + `scale_particle_vector_2b` +
// `particle_direction_squared_2b(&qr)` + `copy_vector(&nq, &qr)` 566 (`2883 B, al=633, mk=246`). On the held
// match-pursuit lead with a plain inline 3-site step helper, existing `particle_direction_squared_2b(&qr)`, existing
// vector helpers, conditional-dereference `qr`, and fail-first `0.001f >= e3` (7 trials, held as a patch, NOT kept:
// one-caller helper and match-only forms): inlining `e3 * 0.33333334f` only inside `MIN` for `f` while keeping
// `third3` for `lo`/`hi` 510 (`2868/2881 B, exact 734/734 insns, al=501, mk=105`); adding `vector3f_scale(&qr,
// g_510c54->rate, &qr)`, explicit `k,j,i` `0.866` dot, and `!(4.f >= ...)` gives 632 (`2874 B, mk=86`), 637 with
// `f = third3` if-clamp + `copy_vector(&nq, &qr)` (`2882 B, al=430, mk=84`), and 645 with `MIN(third3, ...)` (`2871 B,
// mk=83`); single-evaluated `rem_w` if-clamp 686 (`2828 B, 719/734 insns`; + `real half = 0.5f` + `copy_vector(&nq,
// &qr)` 688); inlining `e3 * 0.33333334f` at all three output sites + `copy_vector(&nq, &qr)` + `half` + `j,k,i` `w`
// and `align` dots 645 (`2870 B, mk=128`). Body unchanged at 567.
// M3 lane GA r183 (12 untried compiled fast trials with 0x1eb6f0, 0x1eb640, 0x30bf0 and 0x24590 MATCH every run
// except the output ticks-per-second local breaking 0x1eb6f0 to 34, 0 caveats; control 567 at 2877/2881 B, +0x9; body
// unchanged): `down` before `up` at both ramps keeping `* 0.5f`, inlining `ratio` in settle arm 1, and explicit
// `k,j,i` `qr` `sqrt` all tie 567 (`2877 B`, same code); inline `k,j,i` `dist` `sqrt` dropping `dl`/`magnitude3d` 568
// (`2877 B`); `vector3f_add_scaled` on the refresh `w` target update 573 (`2883 B`); unary `-len4`/`-m2` in settle
// `vector3f_add_scaled` dropping `back` 586 (`2880 B`); `vector3f_scale(&delta, dt / len, &delta)` alone 668 (`2880 B,
// +0x5`); `0.5f * ((... - third3) * 3.f)` in `lo`-then-`hi` order 673 (`2873 B`); activation `delta`/`impulse`
// `vector3f_scale` + `vector3f_add` combined 688 (`2883 B`); 4-use output `rate` local 699 (`2849 B`); 3-use output
// ticks-per-second local 745 (`2847 B, +0x2`, breaking `0x1eb6f0` to 34); `MIN(t, rate * (s->fast ? 12.f : 8.f))`
// inside all three clamps 815 (`2957 B, +0x5`). Body unchanged at 567.
// M3 lane GA r187 (14 untried compiled fast trials + 1 repro with all 6 matched peers 0x1eb6f0, 0x1eb640, 0x1ed4a0,
// 0x30bf0, 0x1ecf50 and 0x3ea30 MATCH every run, 0 caveats; control 567 at 2877/2881 B, +0x9, fr=0x24, 734/734 insns,
// mk=267; body unchanged): on clean HEAD (8 untried), `point_offset_along_vector` + `vector3d_from_points3d` paired
// with `point_offset_along_vector` in both settle arms (`-len4`/`-m2`), `scale_particle_vector_2b`, and
// `particle_direction_squared_2b(&qr)` 566 (`2883 B, mk=245`, NOT kept: -1 under 8-point bar); existing
// `distance3d(&s->target, pos)` 569 (`2877 B, mk=284`); declaring `n = 6.f` / `n2 = 6.f` ahead of `rem`/`rem2` 613
// (`2891 B, mk=266`); the `564` paired base + `scale_particle_vector_2b` + `s->distance = len3` 675 (`2882 B,
// mk=237`); `third3` right after `e3` + direct `s->counter` + `hi` before `lo` + `dist` before explicit `qr` rate
// scaling 680 (`2867 B`; with `distance3d(pos, &s->target)` 681 at `2867 B`); `point_offset_along_vector` across all
// three output arms + `scale_particle_vector_2b` + `particle_direction_squared_2b(&qr)` 681 (`2873 B, +0x5, mk=251`);
// `MIN` inside both `limit != 0.f` guards 682 (`2871 B, mk=262`). On the plain inline 3-site step-speed helper +
// existing vector-helper match-pursuit lead (no `__forceinline`; repro 683 at `2870/2881 B, +0x1d, fr=0x24, q=EBX,
// mk=109`; 6 untried, NOT kept: one-caller helper and match-only forms): `half` local + `n` ahead of in-place `*= half`
// at both ramps 678 (`2888 B, mk=113`); `distance3d(pos, &s->target)` + `n += rem / e` 683 (`2870 B, mk=109`; + `len`
// ahead of `nq = qr` + `rem_cnt` 684 at `2869 B, mk=111`); `(distance, fast)` parameter order + inline `e3 *
// 0.33333334f` inside `MIN` for `f` + `distance3d(pos, &s->target)` + `rem_cnt` 693 (`2859 B, +0x1d, mk=97`);
// `distance3d(pos, &s->target)` + `third3` after `e3` + direct `s->counter` + `hi` before `lo` + `dist` before explicit
// `qr` scaling 701 (`2856 B, mk=105`), and combined with the ramp `half` / `n` form while dropping `vector3f_add`
// (avoiding the `0x24cf66` flipper) 681 (`2874 B, +0x1d, fr=0x24, q=EBX, mk=96`). Body unchanged at 567.
// M3 lane GA r193 (21 untried compiled fast trials across 2 batches with all 5 matched peers 0x1eb6f0, 0x1eb640,
// 0x1ed4a0, 0x30bf0 and 0x1ecf50 MATCH every run, 0 caveats except the member-function trial; control 567 at
// 2877/2881 B, +0x9, fr=0x24; body unchanged): on clean HEAD (13 trials), parenthesized `delta.j * delta.j +
// (delta.i * delta.i + delta.k * delta.k)` or `delta.j * delta.j + (delta.k * delta.k + delta.i * delta.i)` at the
// first activation `sqrt` alone scores 565 (`2877 B`, NOT kept: -2 under bar), at the second alone ties 567 (`2877 B`),
// and at both scores 666 (`2880 B, +0x5`; 667 with inline `-len4`/`-m2` settle arms, 685 on the `564` paired base);
// `1.0f * (real)g_510c54->field_2_3` at all three tick-scale sites ties 567 (`2877 B`); separate `up_area`/`down_area`
// ramp locals score 609 (`2868 B`); computing `delta` ahead of `v` scores 667 (`2880 B, +0x5`); existing
// `vector3f_add_scaled(&qr, &s->direction, f, position)` in the early output arm scores 681 (`2873 B, +0x5`; 668 with
// both parenthesized `sqrt`s, 685 on the `564` paired base). On the plain inline 3-site step-speed helper match-pursuit
// base without `vector3f_add` (8 trials, all keeping `q` in EBX and `0x1eb6f0` MATCH at `+0x1d`, `fr=0x24`; NOT kept:
// one-caller helper and match-only forms): `delta` ahead of `v` + parenthesized `sqrt`s + `ramp_areas` + inline
// `e3 * 0.33333334f` inside `MIN` for `f` scores 552 (`2865/2881 B`) without early-arm `vector3f_add_scaled` (704 with
// it; 755..757 with `f = third3` if-clamp or a `s->distance` local); moving `n = 6.f` ahead of `rem` with `j+(k+i)`
// `sqrt`s scores 567 (`2886 B`), 562 (`2884 B`) with `PIN` inside the step helper, and 561 (`2887 B`) as a member
// method on `s_ease_state`. Body unchanged at 567.
// AC797. The 0x24 frame and 734 rows agree. At +0x9 EBX takes the direction instead
// of the reference velocity. The three mode reads should precede the 0.375 products.
// copy_vector on the reassigned / selected reference 661/684 (the latter gets CMOVE
// in EDX), on all direction fallbacks 662. vector3f_assign on the reference 567.
// Selected copy with vector3f_scale / scale_particle_vector_2b 682 each, with both
// projections through dot3f 681. particle_vector_squared_2b / dot3f_kij for both
// activation lengths 666 each (k,i,j against i,k,j), particle_direction_squared_2b
// for the output distance 667. Initial scale through scale_particle_vector_2b /
// vector3f_assign 668/670. Both square helpers 666, activation squares with the
// point and direction helpers 678, both squares with all activation helpers 726.
// subtract_points3f at all four differences 684, also with its result passed on 684.
// square_root for the three roots 567, with both square helpers 666. Both operations
// from distance3d with point_offset_along_vector 564 (2883 bytes, NOT kept, gain 3).
// Mode first with component_time_step throughout, one speed result / explicit upper
// bound / PIN / both vector scales 706/733/669/716 (0x20 frame, caller 0x1eb6f0
// rises to 22). Both scales with live limit and selected copy 716 (caller recovered),
// half areas before the remainder 788, shared activation and projection 684.
// Match attempts with a three-site speed helper, shared vector operations and the
// selected copy through copy_vector scored 679 with distance3d, 671 with component_time_step,
// squared output displacement 679, in-place frequency scale 693. Caps at the sites
// with distance3d 679. Half areas with early six-tick default 764 (+0x1d), in-place
// halves with the squared displacement and fractional duration added to six 742.
// Returning subtract_points3f directly to both normalizations with all three targets
// through point_offset_along_vector 567, also feeding magnitude3d 567, also using
// square_root 567. With all activation vector helpers 682, both scales with the
// returned differences 684. On the three-site speed path with both returned operations,
// floor first with aggregate / copy_vector 680/680, component_time_step 665, MIN on
// the rising cap 680, live counter 679, MAX on low half 669, early half areas 758.
// basis_dot_xzy for both displacement squares with the three target projections
// and both target-to-direction updates 559 (2882 bytes). Same 559 with square_root,
// returned point differences or both. This gets i,k,j at both lengths and the EDI
// stores at +0x4df. NOT kept: only the combination gains. Target updates alone 567,
// squares with square_root 669, adding only projections / directions 672/680.
// With subtract_points3f on every difference including the initial displacement,
// both squares score 743 without projections, 731 with them. vector3f_assign for the
// initial / both stack differences 667/676, with squares and target updates 730 each.
// copy_vector for the steady output 661, also for the settling copy 667, for both
// complete output writes with / without the settling copy 730 each (caller 8), also
// for the conditional sample 737, with in-place step scales and the k,j,i square 750
// (caller 11). Measuring the copy with square_root of particle_direction_squared_2b
// 571, +0x2c/28/24 instead of +0x20/1c/18. Body stays at 567.
// M3 lane GA r195 (14 untried compiled fast trials with all 5 matched peers 0x1eb6f0, 0x1eb640, 0x1ed4a0, 0x30bf0 and
// 0x1ecf50 MATCH except T10/M01/M02 moving 0x1eb6f0 to 22/2/2, 0 caveats; control 567 at 2877/2881 B, +0x9, fr=0x24;
// body unchanged): on clean 567 HEAD (12 trials), 3-use `ticks` `*=` in settle arm 1 alone scores 565 (`2877 B`, NOT
// kept: -2 under bar); ternary `len3` ties 567 (`2877 B`), ternary `step` + `len3` 571 (`2877 B`); `len3 = len2` +
// `if` 665 (`2881/2881 B`); existing `vector3f_add(&delta, &s->impulse, &delta)` alone 678 (`2876 B`) and on the `564`
// paired base 650 (`2887 B`); `dot3f(q, &s->direction)` for `w` (alone or + `dot3f(d, &s->direction)` on `0.866`) 682
// (`2872 B, +0x5`); `rem_ticks += 0.5f` in the early arm 688 (`2870 B, +0x5`; 685 combined with the `564` base, `j+(i+k)`
// first `sqrt` and 3-site `ticks` `*=`, and 662 replacing `rem_ticks` with `len3 = len2` + `if`); `k` ahead of `MIN` at
// all three clamps 726 (`2848 B, fr=0x20, q=EBX`, `0x1eb6f0` 22). Match-pursuit plain inline 3-site step helper +
// `len3 = len2` + `if` + `rem_ticks += 0.5f` + 3-site `ticks` `*=` + `j+(i+k)` first `sqrt` (2 trials, NOT kept:
// one-caller helper and match-only forms): 710 (`2883 B, +0x11, q=EBX`, `0x1eb6f0` 2) without `vector3f_add` and 714
// (`2880 B`) with it. Body unchanged at 567.
// M3 lane 15 r251 (fast screens with 0x1eb6f0, 0x1eb640, 0x1ed4a0, 0x30bf0 and 0x1ecf50, MATCH unless given;
// control 567 at 2877/2881 B, +0x9; body unchanged). Read from retail's activation block: the limit is read from
// its field at each use, the target is written through its address in EAX (the first product as factor times
// component, the other two as component times factor), the direction through its address in EDI from reads through
// EAX, and the 7/1 choice reuses the flag byte loaded for the second clamp. A plain inline step-speed function for
// the three clamps (flag and distance in, 12/8 picked first) alone 719 (2854 B, frame 0x20, q in EBX, d in EDI,
// 0x1eb6f0 22); with the limit read from its field at each use 728 (2862 B); with both direction refreshes through
// vector3d_from_points3d as well 716 (2873 B); with the target through point_offset_along_vector as well 727
// (2863 B); with the first difference through vector3d_from_points3d as well 726 (2863 B), 0x1eb6f0 22 in each;
// with the reference copied as `*(counter == 0 ? g_4687a4 : q)` as well 653 (2862 B, +0x11, frame 0x24, q in EBX,
// a in EDI, 0x1eb6f0 2). NOT kept: all above 567, with a caller lost. A forced-ranking search on main's body (24
// forced compiles) finds no single forced decision under 567.
// @retail 0x1eb8a0
void function_1eb8a0(
	s_ease_state *s,
	bool update,
	vector3f *a,
	point3f *b,
	s_ease_output *out,
	real dt,
	vector3f *d,
	vector3f *q,
	point3f *pos)
{
	bool fail = false;

	if (update)
	{
		if (!s->active)
		{
			if (dt > 0.001f)
			{
				real limit = s->limit;
				real step = dt;
				if (limit != 0.f && step > limit)
					step = limit;

				real t = step * 0.375f;
				real e = 0.001f;
				if (!(0.001f > t))
				{
					real k = s->fast ? 12.f : 8.f;
					real cap = g_510c54->rate * k;
					e = t > cap ? cap : t;
				}
				real third = e * 0.33333334f;
				real up = e * 4.f;
				real down = (e - third) * 3.f;
				real rem = step - up * 0.5f - down * 0.5f;
				if (rem < 0.f)
					rem = 0.f;
				real n = 6.f;
				if (e > 0.001f)
					n = rem / e + 6.f;

				s->alignment = dot3f(d, a);
				real v = s->alignment * 1.5f;
				vector3f delta;
				delta.i = b->x - pos->x;
				delta.j = b->y - pos->y;
				delta.k = b->z - pos->z;
				v = PIN(v, 0.f, 2.5f);
				v = v * 0.4f;

				real len = (real)sqrt(delta.i * delta.i + delta.k * delta.k + delta.j * delta.j);
				if (len > 0.001f)
				{
					real scale = dt / len;
					delta.i = delta.i * scale;
					delta.j = delta.j * scale;
					delta.k = delta.k * scale;
				}

				real f = g_510c54->rate * n * v;
				s->impulse.i = a->i * f;
				s->impulse.j = a->j * f;
				s->impulse.k = a->k * f;
				delta.i = delta.i + s->impulse.i;
				delta.j = delta.j + s->impulse.j;
				delta.k = delta.k + s->impulse.k;

				real len2 = (real)sqrt(delta.i * delta.i + delta.k * delta.k + delta.j * delta.j);
				real len3;
				if (limit != 0.f && len2 > limit)
					len3 = limit;
				else
					len3 = len2;

				real t2 = len3 * 0.375f;
				real e2 = 0.001f;
				if (!(0.001f > t2))
				{
					real k2 = s->fast ? 12.f : 8.f;
					real cap2 = g_510c54->rate * k2;
					e2 = t2 > cap2 ? cap2 : t2;
				}
				real third2 = e2 * 0.33333334f;
				real up2 = e2 * 4.f;
				real down2 = (e2 - third2) * 3.f;
				real rem2 = len3 - up2 * 0.5f - down2 * 0.5f;
				if (rem2 < 0.f)
					rem2 = 0.f;
				real n2 = 6.f;
				if (e2 > 0.001f)
					n2 = rem2 / e2 + 6.f;

				s->limited = limit != 0.f && len2 > limit;
				s->start = *pos;
				s->distance = s->limited ? limit : len2;
				s->active = true;
				s->duration = (long)((s->fast ? 7 : 1) + n2);
				if (len2 > 0.001f)
				{
					real r = s->distance / len2;
					s->target.x = delta.i * r + pos->x;
					s->target.y = delta.j * r + pos->y;
					s->target.z = delta.k * r + pos->z;
				}
				else
				{
					s->target = *pos;
				}
				s->direction.i = s->target.x - pos->x;
				s->direction.j = s->target.y - pos->y;
				s->direction.k = s->target.z - pos->z;
				if (function_30bf0(&s->direction) == 0.f)
					s->direction = *d;
			}
		}

		if (s->active)
		{
			if (!s->limited)
			{
				s->target.x = s->direction.i * dt + pos->x;
				s->target.y = s->direction.j * dt + pos->y;
				s->target.z = s->direction.k * dt + pos->z;
				real w = PIN(s->alignment, 0.f, 2.5f);
				w = w * 0.2f;
				s->target.x = s->direction.i * w + s->target.x;
				s->target.y = s->direction.j * w + s->target.y;
				s->target.z = s->direction.k * w + s->target.z;
			}
			s->direction.i = s->target.x - pos->x;
			s->direction.j = s->target.y - pos->y;
			s->direction.k = s->target.z - pos->z;
			if (function_30bf0(&s->direction) == 0.f)
				s->direction = *d;
		}

		if (0.8660254f > s->direction.k * d->k + s->direction.j * d->j + d->i * s->direction.i)
			s->direction = *d;
	}

	vector3f *position = &out->position;
	*position = *q;

	if (s->active)
	{
		real t3 = s->distance * 0.375f;
		real e3 = 0.001f;
				if (!(0.001f > t3))
				{
					real k3 = s->fast ? 12.f : 8.f;
					real cap3 = g_510c54->rate * k3;
					e3 = t3 > cap3 ? cap3 : t3;
				}
		long counter = s->counter;
		real volatile cnt = (real)counter;
		real w = s->direction.k * q->k + s->direction.j * q->j + q->i * s->direction.i;
		if (counter == 0)
			q = g_4687a4;
		w = w * g_510c54->rate;
		vector3f qr;
		qr.i = q->i;
		qr.j = q->j;
		qr.k = q->k;
		real third3 = e3 * 0.33333334f;
		real lo = (w - third3) * 3.f * 0.5f;
		real hi = (e3 - third3) * 3.f * 0.5f;
		if (lo < 0.f)
			lo = 0.f;
		qr.i = qr.i * g_510c54->rate;
		qr.j = qr.j * g_510c54->rate;
		qr.k = qr.k * g_510c54->rate;
		vector3f dl;
		vector3d_from_points3d(pos, &s->target, &dl);
		real dist = magnitude3d(&dl);

		if (e3 > 0.001f)
		{
			if (!s->settled && !(lo > dist) && 4.f < (real)(s->duration - counter))
			{
				if (5.f > cnt)
				{
					real f = MIN(third3, MAX(0.f, e3 - MAX(0.f, w)));
					position->i = s->direction.i * f + qr.i;
					position->j = s->direction.j * f + qr.j;
					position->k = s->direction.k * f + qr.k;
					vector3f_scale(position, (real)g_510c54->field_2_3, position);
					s->ticks_left = (long)((dist - (((3.f - cnt) - 0.5f) * e3 * 0.5f + hi)) / e3 + (3.f - cnt) + 3.f + 0.5f);
				}
				else
				{
					*position = qr;
					vector3f_scale(position, (real)g_510c54->field_2_3, position);
					s->ticks_left = (long)((dist - hi) / e3 + 3.f - 0.5f);
				}
			}
			else
			{
				real step = (real)(g_510c54->rate * PIN((double)s->alignment * 1.5, 0.75, 3.5));
				vector3f nq = qr;
				real len = (real)sqrt(length_sq3f(&qr));
				real nlen = function_30bf0(&nq);
				if (!s->settled)
				{
					s->settled = true;
					s->settle_distance = MAX(step, len - step);
					s->settle_minimum = MAX(0.001f, dist);
				}
				real align = dot3f(d, &nq);
				if (align > len * 0.087155744f && nlen != 0.f)
				{
					real m = s->settle_distance * 0.25f;
					if (len > 0.001f)
					{
						real len4 = MIN(m, len);
						real ratio = dist / hi - 0.5f;
						real back = 0.f - len4;
						vector3f_add_scaled(&qr, &nq, back, position);
						vector3f_scale(position, (real)g_510c54->field_2_3, position);
						s->ticks_left = (long)ratio;
					}
					else
					{
						fail = true;
						s->ticks_left = 0;
					}
				}
				else
				{
					real m = (s->settle_distance + step) * 0.33333334f;
					real m2 = MIN(m, len);
					real back = 0.f - m2;
					vector3f_add_scaled(&qr, &nq, back, position);
					if (step > len - m + 0.001f)
					{
						fail = true;
						s->ticks_left = 0;
					}
				}
			}
		}
		else
		{
			s->settled = true;
			fail = true;
			s->ticks_left = 0;
		}
	}

	s->counter++;
	if (!fail && s->ticks_left > 0 && s->counter < s->duration + 6)
		out->flags &= ~4;
	else
		out->flags |= 4;
}

struct s_unknown_object
{
	byte unknown00[0xbc];
	bool flag_bc;
	byte unknownbd[0x1b];
	real value_d8;
};

struct s_unknown_output
{
	long unknown00;
	long mode;
};

// @retail 0x1ec3f0
void function_1ec3f0(s_unknown_object *object, s_unknown_output *output)
{
	if (object->flag_bc && object->value_d8 >= 0.1f)
		output->mode = 4;
}

s_kill_volume_globals *g_51e9c8;

// @retail 0x1ec420
void function_1ec420(void)
{
	s_kill_volume_globals *globals = (s_kill_volume_globals *)function_123d40("unknown", "unknown", sizeof(s_kill_volume_globals));
	g_51e9c8 = globals;
	globals->enabled = false;
}

// @retail 0x1ec470
void function_1ec470(void)
{
	g_51e9c8 = 0;
}

// @retail 0x1ec480
void function_1ec480(void)
{
	s_kill_volume_globals *globals = g_51e9c8;
	memset(globals->bits, 0, sizeof(globals->bits));
	globals->enabled = true;
}

// @retail 0x1ec4b0
void function_1ec4b0(void)
{
	g_51e9c8->enabled = false;
}

struct s_unknown_entry
{
	byte unknown00[0x40];
	short bit_index;
	byte unknown42[2];
};

// @retail 0x1ec4c0
void function_1ec4c0(long index)
{
	if (index != NONE)
	{
		s_unknown_entry *entry = g_4e0350->entries + index;
		if (entry->bit_index != NONE)
		{
			g_51e9c8->bits[entry->bit_index >> 5] &= ~(1 << (entry->bit_index & 0x1f));
		}
	}
}

struct s_state_c570
{
	point3f position;
	byte field_0c;
	byte field_0d;
	byte field_0e;
	byte field_0f;
	byte field_10;
	byte field_11;
	byte field_12;
	byte field_13;
	long field_14;
	long field_18;
	byte field_1c[0x50 - 0x1c];
	vector3f field_50;
	long time;
	long field_60;
	long field_64;
	vector3f field_68;
};

// @retail 0x1ec570
void function_1ec570(s_state_c570 *state)
{
	state->position = *(point3f *)g_4687b0;
	state->field_0d = 0;
	state->field_0c = 0;
	state->field_0e = 0;
	state->field_0f = 0;
	state->field_10 = 0;
	state->field_11 = 0;
	state->field_13 = 0;
	state->field_14 = NONE;
	state->field_18 = NONE;
	state->field_50 = *g_4687a4;
	state->field_12 = 0;
	state->field_60 = NONE;
	state->field_64 = NONE;
	state->field_68 = *g_4687a4;
	state->time = NONE;
}

// @retail 0x1ec5f0
real function_1ec5f0(void *data)
{
	s_state_c570 *state = (s_state_c570 *)data;
	real result = 1.0f;
	if (state->time != NONE)
	{
		real elapsed = (g_510c54->game_time - state->time) * g_510c54->rate * 0.8f;
		result = PIN(elapsed, 0.0f, 1.0f);
	}
	return result;
}

// @retail 0x1ec640
real function_1ec640(void *data)
{
	s_state_c570 *state = (s_state_c570 *)data;
	real result = 0.0f;
	if (state->time != NONE)
	{
		result = (g_510c54->game_time - state->time) * g_510c54->rate * 6.6666665f;
		result = PIN(1.0f - result, 0.0f, 1.0f);
	}
	return result;
}

struct s_movement_query_state
{
	byte field_0[0xc];
	bool flag_c;
	byte field_d;
	bool flag_e;
	byte field_f;
	byte ticks;
	bool active;
	bool disabled;
	byte field_13[0x60 - 0x13];
	long time;
	long value;
	vector3f direction;
};

__forceinline long movement_round_ticks(real value)
{
	long result;
	__asm
	{
		fld value
		fistp result
	}
	return result;
}

// @retail 0x1ecef0
bool function_1ecef0(void *ragdoll)
{
	s_movement_query_state *state = (s_movement_query_state *)ragdoll;
	return state->active && !state->disabled &&
		((state->flag_c && state->flag_e) ||
		state->ticks > movement_round_ticks(g_510c54->field_2_3 * 0.2f));
}

// @retail 0x1ed430
bool function_1ed430(void *ragdoll, vector3f *direction, long *value)
{
	bool result = false;
	s_movement_query_state *state = (s_movement_query_state *)ragdoll;
	if (state->time != NONE)
	{
		long current_time = g_510c54->game_time;
		long limit = movement_round_ticks(g_510c54->field_2_3 * 0.1f);
		if (current_time - state->time <= limit)
		{
			*value = state->value;
			*direction = state->direction;
			result = true;
		}
	}
	return result;
}

struct s_volume_list_view
{
 byte field_0[0x230];
 long count;
 short *volumes;
};
bool function_11c5b0(long object_index, long trigger_volume_index);

// @retail 0x1ec500
bool function_1ec500(long object_index)
{
 s_volume_list_view *scenario = (s_volume_list_view *)g_4e0350;
 bool result = false;
 if (scenario->count > 0)
 {
  long index = (g_510c54->game_time + (object_index & 0xffff)) % scenario->count;
  if (!(g_51e9c8->bits[index >> 5] & (1 << (index & 31))))
  {
   short const *const volume_reference = &scenario->volumes[index];
   short const *const *reference = &volume_reference;
   word volume = **reference;
   if (volume != 0xffff)
    result = function_11c5b0(object_index, (short)volume);
  }
 }
 return result;
}


struct s_havok_component;
void havok_component_rigid_bodies_activate(s_havok_component *component);
bool function_109e00(long object_index, vector3f *velocity, bool definition_flag_required);
void function_b7740(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity, bool skip_update);
void function_1c4b00(long object_index, void *linear, void *angular, bool force);
void __stdcall function_b9b90(long object_index, bool disable);
void function_b7360(long object_index);
void function_bba20(long object_index);
void __stdcall function_b8890(long object_index);

// @retail 0x1ed340
void __stdcall function_1ed340(void *physics, long object_index)
{
 long const *input_reference = &object_index;
 struct s_release_object_view
 {
  byte unknown00[0xb4];
  long component_index;
  byte unknownb8[8];
  word flag0 : 1;
  word flag1 : 1;
  word flag2 : 1;
  word flag3 : 1;
  word flag4 : 1;
  word flag5 : 1;
  word flag6 : 1;
  word remaining : 9;
 };
 s_release_object_view *object = *(s_release_object_view **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
 *(long *)((byte *)physics + 0x14) = NONE;
 *(long *)((byte *)physics + 0x18) = NONE;
 if (!TEST_FIELD_BIT(object->flag6))
 {
  s_havok_component *component = (s_havok_component *)(g_51e9b8->data + (*(long volatile *)((byte *)object + 0xb4) & 0xffff) * 0xa0);
  vector3f velocity;
  if (function_109e00(*input_reference, &velocity, false))
  {
   function_b7740(object_index, &velocity, NULL, false);
   function_1c4b00(object_index, &velocity, NULL, 1);
   if (velocity.k * velocity.k + velocity.j * velocity.j + velocity.i * velocity.i > 0.0001f)
   {
    function_b9b90(object_index, false);
    function_b7360(object_index);
    function_bba20(object_index);
   }
  }
  function_b8890(object_index);
  havok_component_rigid_bodies_activate(component);
 }
}


#include "object_default_placement.h"
#include "object_queries.h"
#include <float.h>
struct s_small_index;
short function_0b67a0(s_small_index const *data);
struct s_object;
s_object *function_badc0(long object_index, dword type_mask);
transform4x3f *function_ba160(long object_index, transform4x3f *matrix);
void function_141590(transform4x3f const *matrix, transform4x3f *inverse);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
real function_1201a0(vector3f *vector, vector3f const *fallback);
bool havok_component_any_rigid_body_active(s_havok_component *component);

struct s_movement_contact_1ed4a0
{
 byte field_0[0x14];
 long field_14;
 long field_18;
 byte field_1c[0x28 - 0x1c];
 vector3f direction;
 byte field_34[0x46 - 0x34];
 signed char node;
 byte field_47;
};

PRIVATE __forceinline long movement_counter_increment(byte value)
{
 long next = value + 1;
 if (next > 254) next = 254;
 return next;
}

/* whether a direction lies within 60 degrees of the world up vector */
PRIVATE inline bool direction_faces_up(vector3f const *direction)
{
 vector3f const *up = g_4687b0;
 return dot3f(up, direction) > 0.5f;
}

// @retail 0x1ed4a0
void function_1ed4a0(s_state_c570 *state, dword *output, byte const *input)
{
 byte *component = g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0;
 bool disabled = *(byte *)(*(byte **)(component + 0x70) + 0x44) != 0;
 long selected = NONE;
 state->field_11 = 0;
 if (state->field_14 != NONE && !function_badc0(state->field_14, (dword)NONE))
  function_1ed340(state, *(long *)(g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0 + 8));
 if (state->field_14 != NONE)
 {
  component = g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0;
  long object_index = *(long *)(component + 8);
  byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
  if (!(bool)((*(word *)(object + 0xc0) >> 6) & 1))
  {
   byte *other = *(byte **)(g_4e0300->data + (state->field_14 & 0xffff) * 12 + 8);
   transform4x3f matrix;
   function_142a60((transform4x3f *)(other + *(short *)(other + 0x116) + (short)state->field_18 * 0x34),
    (transform4x3f *)state->field_1c, &matrix);
   state->field_0c = direction_faces_up(&matrix.up) ? movement_counter_increment(state->field_0c) : 0;
   if (state->field_0c)
   {
    real projection = dot3f(&matrix.forward, &matrix.up);
    vector3f projected_up;
    vector3f_scale(&matrix.up, projection, &projected_up);
    vector3d_from_points3d((point3f *)&projected_up, (point3f *)&matrix.forward, &matrix.forward);
    if (function_30bf0(&matrix.up) == 0.0f) matrix.up = *g_4687b0;
    if (function_30bf0(&matrix.forward) != 0.0f)
    {
     function_b75a0(object_index, &matrix.position, &matrix.forward, &matrix.up, NULL, false);
     state->position = *(point3f *)&matrix.up;
    }
    else
     function_1ed340(state, object_index);
   }
   else
    function_1ed340(state, object_index);
  }
  else
   function_1ed340(state, object_index);
 }
 if (state->field_14 == NONE)
 {
  dword flags = *(dword *)(input + 0x18);
  if (!(flags & 0x40))
  {
   component = g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0;
   long count = *(long *)(component + 0x8c);
   real best = -FLT_MAX;
   for (long i = 0; i < count; i++)
   {
    if ((*(s_movement_contact_1ed4a0 **)(component + 0x88))[i].direction.k > 0.70710677f &&
     (*(s_movement_contact_1ed4a0 **)(component + 0x88))[i].direction.k > best)
    {
     selected = i;
     best = (*(s_movement_contact_1ed4a0 **)(component + 0x88))[i].direction.k;
    }
   }
   bool found;
   s_movement_contact_1ed4a0 *contact;
   if (selected != NONE)
   {
    contact = &(*(s_movement_contact_1ed4a0 **)(component + 0x88))[selected];
    if (flags & 2) state->position = *(point3f *)&contact->direction;
    else
    {
     state->position.x += contact->direction.i;
     state->position.y += contact->direction.j;
     state->position.z += contact->direction.k;
    }
    function_1201a0((vector3f *)&state->position, g_4687b0);
    found = true;
    state->field_11 = contact->field_14 == NONE;
   }
   else { state->position = *(point3f *)g_4687b0; found = false; }
   if (havok_component_any_rigid_body_active((s_havok_component *)component) && !found) goto clear_counters;
   if (*(dword *)(input + 0x18) & 1)
   {
    state->field_0c = movement_counter_increment(state->field_0c);
    goto increment_duration;
   }
   state->field_0c = direction_faces_up((vector3f *)&state->position) ? movement_counter_increment(state->field_0c) : 0;
   if (!state->field_0c || state->field_0d < movement_round_ticks(g_510c54->field_2_3 * 0.15f)) goto increment_duration;
   long other_index = *(long *)(input + 0xc);
   if (other_index == NONE || selected == NONE) goto increment_duration;
   component = g_51e9b8->data + (*(long *)(input + 0x40) & 0xffff) * 0xa0;
   contact = &(*(s_movement_contact_1ed4a0 **)(component + 0x88))[selected];
   if (contact->field_18 != other_index) goto increment_duration;
   long object_index = *(long *)(component + 8);
   byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
   if (*(long *)(object + 0x14) != NONE) goto increment_duration;
   byte *other = *(byte **)(g_4e0300->data + (other_index & 0xffff) * 12 + 8);
   word definition_flags = *(word *)(g_4e3b44[*(long *)other & 0xffff].bytes + 2);
   if (!(bool)((definition_flags >> 6) & 1) || (bool)((definition_flags >> 11) & 1)) goto increment_duration;
   long other_component_index = *(long *)(other + 0xb4);
   if (other_component_index == NONE) goto increment_duration;
   byte *other_component = g_51e9b8->data + (other_component_index & 0xffff) * 0xa0;
   long node_index = *(signed char *)(other_component + 0x19);
   if (node_index == NONE || function_0b67a0((s_small_index *)other_component) != contact->node) goto increment_duration;
   transform4x3f const *node_matrix = function_b8bd0(other_index, (short)node_index);
   state->position = *(point3f *)&contact->direction;
   function_1201a0((vector3f *)&state->position, g_4687b0);
   transform4x3f matrix;
   function_ba160(object_index, &matrix);
   matrix.up = *(vector3f *)&state->position;
   matrix.forward.i -= matrix.up.i;
   matrix.forward.j -= matrix.up.j;
   matrix.forward.k -= matrix.up.k;
   if (function_30bf0(&matrix.forward) != 0.0f)
   {
    matrix.left.i = matrix.forward.k * matrix.up.j - matrix.up.k * matrix.forward.j;
    matrix.left.j = matrix.up.k * matrix.forward.i - matrix.forward.k * matrix.up.i;
    matrix.left.k = matrix.forward.j * matrix.up.i - matrix.up.j * matrix.forward.i;
    transform4x3f inverse;
    function_141590(node_matrix, &inverse);
    function_142a60(&inverse, &matrix, (transform4x3f *)state->field_1c);
    state->field_14 = *(long *)(input + 0xc);
    state->field_18 = node_index;
    function_b8840(object_index);
   }
increment_duration:
   state->field_0d = movement_counter_increment(state->field_0d);
   goto counters_done;
  }
clear_counters:
  state->field_0c = 0;
  state->field_0d = 0;
 }
counters_done:
 state->field_12 = disabled;
 if (!state->field_0c && state->field_10 <= movement_round_ticks(g_510c54->field_2_3 * 0.2f)) output[1] |= 1;
 else output[1] &= ~1;
}


// 0x1ec690's probe loop sits in function_1ec690_clear_probe below, not in the body: its `__m128` locals, declared in
// the body, mark the function for the whole-program pass (see "Aligned locals block register arguments" in
// docs/DECOMPILING.md); the mark passes on through 0x1ed340 (this file, /Ob1) and 0x1c4b00 stops taking an argument in
// ebx, which is what lost matched 0x2901e0 and 0xfa100 (callers of 0x1c4b00's callers 0x119020 and 0xf8eb0) when the
// body was enabled. With the locals in the inline helper nothing is lost in the full check (body 601, 2049 of 2140 bytes;
// open 0x1e55d0, its caller, moves 319 -> 348 against the live body's convention). The helper is the marked function now,
// so what it calls itself cannot take an ebx argument: that is 0x1c5210, whose only register argument in retail is eax,
// and the sphere's constructor 0x2def90 (Havok, standard convention).
#include "unknown_1efac0.h"
#include "unknown_1eb550.h"
#include "unknown_1cec30.h"
#include "unknown_11cc90.h"
#include <xmmintrin.h>
extern real g_47f05c;
void havok_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_havok_component *component, point3f const *point);
void __stdcall function_1c3770(long object_index, dword flags);
bool function_1c5210(transform4x3f const *matrix, void *shape, long excluded_component, long filter);

class c_2def90 : public c_a
{
public:
 c_2def90(real radius);
 long field_8;
 real radius;
};

/* the last of the remaining probe spheres that is clear at the input's position (NONE when every one is blocked) */
static __forceinline long function_1ec690_clear_probe(byte const *input, s_state_c570 *state)
{
  real extra = g_47f05c + 0.001f;
  long selected = NONE;
  hkTransform transform;
  transform.m_rotation.m_col0.m_quad = _mm_setzero_ps();
  transform.m_rotation.m_col1.m_quad = _mm_setzero_ps();
  transform.m_rotation.m_col2.m_quad = _mm_setzero_ps();
  for (long index = state->field_13 + 1; index < 3; index++)
  {
   byte *shape = *(byte **)(*(byte **)(input + 8) + 0x24) + index * 0x80;
   real radius = MAX(g_47f05c, *(real *)(shape + 0x2c) - extra);
   c_2def90 sphere(radius);
   transform.m_translation.set(*(real *)(input + 0xe8), *(real *)(input + 0xec), *(real *)(input + 0xf0));
   transform.m_translation.m_quad = _mm_add_ps(transform.m_translation.m_quad, *(__m128 *)(shape + 0x70));
   transform4x3f matrix;
   matrix.scale = 1.0f;
   matrix.forward.i = 1.0f;
   matrix.forward.j = transform.m_rotation.m_col0(1);
   matrix.forward.k = transform.m_rotation.m_col0(2);
   matrix.left.i = transform.m_rotation.m_col1(0);
   matrix.left.j = 1.0f;
   matrix.left.k = transform.m_rotation.m_col1(2);
   matrix.up.i = transform.m_rotation.m_col2(0);
   matrix.up.j = transform.m_rotation.m_col2(1);
   matrix.up.k = 1.0f;
   matrix.position.x = transform.m_translation(0);
   matrix.position.y = transform.m_translation(1);
   matrix.position.z = transform.m_translation(2);
   if (!function_1c5210(&matrix, &sphere, *(long *)(input + 0x18), *(long *)(input + 0x24))) selected = index;
  }
  return selected;
}

static inline bool movement_body_slot(short index, long *slot)
{
 if (index == NONE) return false;
 *slot = index;
 return true;
}

static inline bool movement_point_sample(s_havok_component *component,
 point3f const *point, vector3f *velocity)
{
 long index;
 if (!movement_body_slot(havok_component_main_rigid_body_index_get(component), &index)) return false;
 havok_component_rigid_body_point_velocity_get(velocity, index, component, point);
 return true;
}

// @retail 0x1ec690
void function_1ec690(byte const *input, s_state_c570 *state, byte *output)
{
 bool changed = false;
 byte *component = g_51e9b8->data + (*(long *)(input + 0x18) & 0xffff) * 0xa0;
 bool disabled = *(byte *)(*(byte **)(component + 0x70) + 0x44) != 0;
 ((s_ease_output *)output)->position = *(vector3f *)(input + 0x124);
 vector3f change;
 vector3f inherited;
 if (disabled)
 {
  vector3f const *source_velocity = (vector3f const *)(*(byte **)(component + 0x70) + 0x30);
  inherited.i = source_velocity->i;
  inherited.j = source_velocity->j;
  inherited.k = source_velocity->k;
  inherited.i *= 0.4f;
  inherited.j *= 0.4f;
  inherited.k *= 0.4f;
  vector3d_from_points3d((point3f const *)&inherited, (point3f const *)&((s_ease_output *)output)->position, &((s_ease_output *)output)->position);
 }
 if (state->field_14 != NONE)
 {
  if (!function_badc0(state->field_14, (dword)NONE))
   function_1ed340(state, *(long *)(g_51e9b8->data + (*(long *)(input + 0x18) & 0xffff) * 0xa0 + 8));
 }
 else if (*(long *)(input + 0xc) != NONE)
 {
  byte *object = *(byte **)(g_4e0300->data + (*(long *)(input + 0xc) & 0xffff) * 12 + 8);
  s_havok_component *other_component = havok_component_get(*(long *)(object + 0xb4));
  vector3f current;
  if (movement_point_sample(other_component, (point3f *)(input + 0xe8), &current))
  {
   vector3d_from_points3d((point3f const *)&state->field_50, (point3f const *)&current, &change);
   changed = length_sq3f(&state->field_50) > 0.0f;
   state->field_50 = current;
  }
 }
 else state->field_50 = *g_4687a4;
 if (state->field_0c && (0.01f > ((s_ease_output *)output)->position.k || 0.01f > *(real *)(input + 0x12c)))
 {
  real a = ((s_ease_output *)output)->position.j;
  real b = ((s_ease_output *)output)->position.i;
  real magnitude = (real)sqrt(b * b + a * a);
  real decrement = component_time_step() * 2.0f;
  if (magnitude > decrement)
  {
   real scale = 1.0f - decrement / magnitude;
   ((s_ease_output *)output)->position.i *= scale;
   ((s_ease_output *)output)->position.j *= scale;
  }
  else { ((s_ease_output *)output)->position.i = 0.0f; ((s_ease_output *)output)->position.j = 0.0f; }
 }
 vector3f const *target = (vector3f *)(input + 0x138);
 if (target->i * target->i + target->j * target->j + target->k * target->k > 9.99999905e-9f)
 {
  if (((s_ease_output *)output)->flags & 1) ((s_ease_output *)output)->flags |= 1;
  else ((s_ease_output *)output)->flags &= ~1;
  point2f desired;
  desired.x = *(real *)(input + 0xf4) * *(real *)(input + 0x138) - *(real *)(input + 0xf8) * *(real *)(input + 0x13c);
  desired.y = *(real *)(input + 0x138) * *(real *)(input + 0xf8) + *(real *)(input + 0xf4) * *(real *)(input + 0x13c);
  vector2f delta;
  vector2d_from_points2d((point2f const *)(input + 0x124), &desired, (point2f *)&delta);
  real length = magnitude2d(&delta);
  real acceleration = (input[0x14] & 4) ? *(real *)(input + 0x148) : *(real *)(input + 0x144);
  real maximum = component_time_step() * acceleration;
  if (length > maximum)
   planar_scale(&delta, maximum / length, &delta);
  ((s_ease_output *)output)->position.i += delta.i;
  ((s_ease_output *)output)->position.j += delta.j;
 }
 if (!(input[0x14] & 2) && !(2.25f > length_sq3f(&((s_ease_output *)output)->position)))
 {
  state->field_0e = 0;
  state->field_0f = movement_counter_increment(state->field_0f);
 }
 else
 {
  state->field_0e = movement_counter_increment(state->field_0e);
  state->field_0f = 0;
 }
 if (input[0xb9]) state->field_13 = 0;
 else if (input[0xb8] && state->field_13 < 2)
 {
  long selected = function_1ec690_clear_probe(input, state);
  if (selected != NONE)
  {
   byte *current = g_51e9b8->data + (*(long *)(input + 0x18) & 0xffff) * 0xa0;
   state->field_13 = (byte)selected;
   function_1c3770(*(long *)(current + 8), 0);
  }
 }
 long count = *(long *)(component + 0x8c);
 if (count)
 {
  long rigid_body_index = havok_component_main_rigid_body_index_get((s_havok_component *)component);
  bool valid = true;
  for (long i = 0; i < count; i++)
  {
   s_movement_contact_1ed4a0 *contact = &(*(s_movement_contact_1ed4a0 **)(component + 0x88))[i];
   if (contact->field_14 != NONE && contact->field_18 != *(long *)(input + 0xc))
   {
    valid = false;
    break;
   }
  }
  if (valid && rigid_body_index != NONE)
  {
   if (PIN(((s_ease_output *)output)->position.i, -0.05f, 0.05f) == ((s_ease_output *)output)->position.i)
   {
    if (PIN(((s_ease_output *)output)->position.j, -0.05f, 0.05f) == ((s_ease_output *)output)->position.j)
    {
     real minimum = 0.0f - g_51e9c4->unknown0 - 0.05f;
     if (PIN(((s_ease_output *)output)->position.k, minimum, 0.05f) == ((s_ease_output *)output)->position.k)
      state->field_10 = movement_counter_increment(state->field_10);
    }
   }
  }
  else state->field_10 = 0;
 }
 else state->field_10 = 0;
 if (changed)
  vector3f_add(&change, &((s_ease_output *)output)->position, &((s_ease_output *)output)->position);
 if (disabled)
  vector3f_add(&((s_ease_output *)output)->position, &inherited, &((s_ease_output *)output)->position);
}

