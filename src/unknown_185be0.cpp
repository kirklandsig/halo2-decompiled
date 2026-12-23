#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_1cec30.h"
#include "unknown_11cb00.h"
#include "unknown_11cc90.h"
#include "slot_handler.h"
#include "unknown_1e1f20.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"
#include "units.h"
#include <math.h>
#include <string.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_186ab2
{
    long field_0;
    long field_4;
    long field_8;
    byte field_c[0xc];
    short field_18;
    byte field_1a[2];
    real field_1c;
    real field_20;
};
struct s_186ab3
{
    real field_0;
    real field_4;
    real field_8;
    real field_c;
    real field_10;
    real field_14;
    dword field_18;
    dword field_1c;
    word field_20;
    byte field_22[2];
    real field_24;
    s_186ab2 field_28;
};
struct s_186ab4
{
    s_input_state *field_0;
    byte *field_4;
};
struct s_185be0
{
    byte field_0[0x10];
    word field_10[0x10];
    real field_30;
    real field_34;
    real field_38;
    real field_3c;
    real field_40;
    real field_44;
    real field_48;
    byte field_4c;
    byte field_4d;
    bool field_4e;
    byte field_4f;
};
struct s_185be6
{
    long field_0;
    byte field_4[8];
    word field_c;
    word field_e;
    byte field_10[0x2e - 0x10];
    short field_2e;
    byte field_30[4];
    vector3f field_34;
    long field_40;
    byte field_44[0x68 - 0x44];
    bool field_68;
    byte field_69[0x78 - 0x69];
    real field_78;
    real field_7c;
    byte field_80[8];
    byte field_88;
    byte field_89[5];
    byte field_8e;
    byte field_8f;
    byte field_90;
    byte field_91[2];
    byte field_93;
};
struct s_small_index;
struct s_havok_component;
struct s_unknown_13bf00;
struct s_player_action;
struct s_player_action_triggers;
extern s_unknown_13bf00 *g_510c50;
extern byte g_51ea18[];
real magnitude3d(vector3f const *arg_0);
real function_185b30(short arg_0, real const *arg_1, real arg_2);
real function_c8880(long arg_0, short arg_1);
short function_0b67a0(s_small_index const *arg_0);
bool function_e4050(long arg_0);
bool function_100f70(long arg_0);
vector2f *function_11df30(vector2f *arg_0, vector3f const *arg_1);
void __stdcall function_1a4900(long arg_0, s_186ab2 *arg_1, vector3f *arg_2);
void player_control_update_action_flags(s_player_action *arg_0, s_player_action_triggers const *arg_1);

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))
__forceinline byte *function_185be2(long arg_0)
{
    return *(byte **)(g_4e0300->data + (arg_0 & 0xffff) * 12 + 8);
}
__forceinline bool function_185be3(long arg_0)
{
    return arg_0 != NONE && ((1 << g_4e0300->data[(arg_0 & 0xffff) * 12 + 3]) & 1);
}
__forceinline void function_185be5(s_186ab2 *arg_0)
{
    arg_0->field_1c = 0.0f;
    arg_0->field_20 = 0.0f;
    arg_0->field_0 = NONE;
    arg_0->field_4 = NONE;
    arg_0->field_8 = NONE;
    arg_0->field_18 = 0;
}

union s_185be7
{
    real field_0[2];
    vector2f field_8;
};

/* scales one turn axis by how long its stick has been held past the threshold: the ramp is {time, maximum scale} */
static __forceinline void turn_hold_scale_185be0(real *turn, real *hold_time, real stick, real const *threshold, real const *ramp, real dt)
{
    if (fabs(stick) >= *threshold)
    {
        real fraction = PIN(*hold_time / ramp[0], 0.0f, 1.0f);
        real scale = (ramp[1] - 1.0f) * fraction + 1.0f;
        *turn *= scale;
        *hold_time += dt;
    }
    else *hold_time = 0.0f;
}

// 0x185be0 status (2026-12-08, full check, 2 differing instructions): after the pow() call retail loads
// a float constant into xmm4 and then emits `xorps xmm6, xmm6`; ours emits the xorps first. Nothing
// else differs, and the reduced image (--fast) scores 0, so only the full image shows it. What flips it, measured
// by reverting parts of 1d46e9ca1 (the commit after which it stopped matching) on this base, each with a full check:
//   - revert all of 1d46e9ca1: 0x185be0 matches, 11162 matched, 0 lost;
//   - revert only its gamepad part (g_51ea18, g_51ebcc, g_51ebd0): no change, 0x185be0 stays near;
//   - revert only its particle part (g_4f93b8 as one object in particle_direction_cells.h, in place of the separate
//     g_4f93bc in unknown_20fe20.cpp): 0x185be0 matches but 0x24cf66 stops matching, 11161 matched, the same total;
//   - the voice part was not tested alone; reverting it with the particle part gives the particle result;
//   - defining g_4f93b8 in unknown_20fe20.cpp instead of unknown_11be40.cpp: no change;
//   - an unreferenced pad after g_4f93b8, 8 bytes and then the old form's 0xd08 bytes: no change, so it is not the
//     address shift of what follows (and a referenced pad would only steer, so it was not kept);
// So one layout change trades 0x185be0 for 0x24cf66. Nothing in this function's source was found to matter: 30 permuter
// tries on the full image found nothing under 2.
// 2026-12-08 on main after batch 570: 0x185be0 and 0x24cf66 are both near on main now, so the trade above no longer
// holds; an unreferenced 0xd08-byte pad in unknown_20fe20.cpp, where the old separate g_4f93bc sat, leaves both near
// too. Other data changes since have moved it again, so no fixed layout of the cells looks stable to aim for.
// 1d46e9ca1 stays (each global defined once, one shared header), so what would count is a form of the particle cells
// that keeps that and matches both 0x185be0 and 0x24cf66, or a change in this function that matches with it in place.
// M3 lane 4 r322 (plain check of each, full image; control 2: after the pow() call retail reloads the 1.0f constant
// into xmm4 ahead of `xorps xmm6, xmm6`, ours the other way round): a named exponent local read once for the test and
// the call 888 (3784 B); the fraction declared without a value and zeroed in an else arm 244 (3784 B); the distance
// call's result in a named local ahead of the division 2 (same code); pow() with both arguments cast to double 6 (the
// reload pair moves below the result's store and reload, still reversed, and a later add's operand sides turn); the
// clamp written as two ifs 2 (same code). Body unchanged.
// M3 lane 4 r323 (plain check of each with 0x24cf66 and 0x1c4590 listed, both MATCH throughout; control 2): pow()
// without the `(real)` cast on its result 2 (same code); powf() by name 4 (the pair unchanged, and the operands of a
// later word `and` change sides); the pow() result through a named double local 200 (3780 B); `(double)` on the
// arguments of the two fabs() calls ahead of the square root 2 (same code); `(double)` on the square root's argument 4
// (the same `and` sides); `(double)` on the stick in the hold-scale helper's fabs() 8 (a store moves across the
// helper's compare, the same `and` sides); `(double)` on the first two fabs() arguments of the last test 4 (their
// limit becomes a double constant). One argument of pow() cast to double does not compile (ambiguous overload). None
// moves the pair after pow(): the two reloads keep their order whatever the float calls around them look like, and
// the reduced image still gives retail's order with main's body. Body unchanged.
// M3 lane 16 r255 (the reduced image now shows the same 2 as the full image; plain check of the diagnostic with
// 0x24cf66 and 0x1c4590 listed). Reading: the two reloads after pow() tie in the scheduler and come out in the order of
// the pieces the allocator's split pass gives the zero and the 1.0f constant (zero's piece numbered below 1.0f's, so
// zero first); the numbering follows the function's symbol count. LEAD, not kept (symbol-count steering, the layout
// flipper rule): two unused `long` locals at the top MATCH in the reduced image and in the full image (0x24cf66 and
// 0x1c4590 stay matched); one 2 (the same code), three 2 (another tie: a later `addss` operand pair turns), four, five
// and six MATCH (reduced image). Forms: the shared `object_get` in place of the file-local object getter copy 2 (the
// same code); the fraction clamped in the one statement that computes it 969 (3812 B, frame 0xe4); the fraction as one
// conditional initialiser 947 (3816 B); the exponent tested without `!= 0.0f` 2 (the same code); the two angle ranges
// read through `real_bounds` pointers 2 (the same code: two pointer locals do not move the count); `* 2.0f` on the pow()
// result (diagnostic, wrong code) 881. Body unchanged.
// M3 lane 12 r249 (plain check, full image, with 0x186ab0, 0x1c4590 and 0x24cf66, all MATCH; control 2. The reduced
// image cannot screen this function: main's body reads 2 there with 0x24cf66 listed and matches without it). Forms:
// the two angle pairs as the code base's vector2f in place of this file's own two-view overlay type 2; the action record's first
// pair as a vector2f, as the caller's file declares it 2; the gamepad pair's state pointer typed, the trigger and
// button reads through its fields (both files' copies of the record) 2; that pair's length test through the shared
// 2-D dot 2; the stick pair as a vector2f with its length test through the shared 2-D dot 4 (the two squares'
// loads turn); the stick scale through magnitude2d of a vector2f of the two absolute components 72 (reduced image).
// The end's gamepad-state lookup through the existing getter 0x1249a0 934 (3759 B; the convention moves and caller
// 0x186ab0 goes to 412), with the top's lookup through it as well 1021; the gamepad index named as a `short` at the top
// for its four uses 2 (the same code); the look-angle pair through a named pointer 60, with the short index 59.
// None moves the reload pair after pow(). Body unchanged.
// M3 lane 6 r309 (plain check, full image, with 0x186ab0, 0x24cf66 and 0x1c4590, all MATCH each run; control 2; the
// reduced image matches main's body with a CAVEAT, so it cannot screen). Forms: the one-use table-entry pointer folded
// into the element pointer's expression 4; the stick-time ratio passed straight to the vector scale (no local) 625
// (3784 B); both look-angle blends written `lo + (hi - lo) * fraction` 2; the two clamped angle copies clamped as they
// are copied 49; the blend stores through the angle pair's vector view (i, j) 2 (the same code). Body unchanged.
// M3 lane 13 r221 (plain check, full image, with 0x186ab0, 0x24cf66 and 0x1c4590, all MATCH each run; the reduced
// image matches main's body with a CAVEAT; control 2). Forms: the yaw and pitch ramp bounds as four named locals read
// at the test and the blend 812 (3768 B); the fraction clamp's lower bound as the named zero g_45dbd8 512 (3784 B); the
// exponent applied in one conditional expression 2 (the same pair); the fraction declared ahead of the distance bounds
// 8. Kept (the same code, 2): the seat block read through the typed unit definition's seat array. None moves the
// reload pair after pow().
// M3 lane 1 r258 (plain check, full image, with 0x186ab0, 0x24cf66 and 0x1c4590; control 2). Forms: the player-type
// test through the shared header getter in place of the file-local type-test helper (helper dropped) 2, and it costs
// 0x24cf66 (2); the input curve's count and values named once for both curve calls 2 (the same code). Kept (the same
// code, 2 each): the result record's real at +0x24 as a typed member; the seat's look-blend reals (0x44 to 0x5c) as
// typed members of the unit seat definition; the input pointer typed as the input state, its trigger and button reads
// through its fields. None moves the reload pair after pow().
// M3 lane 16 r284 (plain check, full image, with 0x186ab0 and 0x1c4590, both MATCH each run, and 0x24cf66, 2 in the
// baseline and each run; control 2). Fields read at each use in place of a named copy: the seat's lower speed bound
// (no copy; the range local kept) 913 (3768 B, first +0x25); the parent object index 4 (the pair, and a later
// `addss` operand pair turns); the vehicle object index 4 (the same); the seat index 4 (the same); the two object
// indices together 2 (the same pair). The unit definition pointer folded into the seat pointer's expression 4 (the
// same). None moves the reload pair after pow(). Body unchanged.
// M3 lane 5 r340 (plain check, full image, with 0x186ab0, 0x24cf66 and 0x1c4590; 0x186ab0 and 0x1c4590 MATCH each
// run, 0x24cf66 2 in the baseline; control 2). Forms: the two look-rate reads through a pointer local to the
// controller's rate pair 60 (first +0xb1); the rates read through the gamepad preferences record's two named
// sensitivities 2 (the same code); the action-record copy and the rate pair each through a file-local forceinline
// helper taking the controller and an output pointer 2 (the same pair; 0x24cf66 MATCH, a layout effect, not kept);
// the rate pair's helper alone 2 (0x24cf66 MATCH again); the control state through the view globals' typed entry
// array 2 (the same code). None moves the reload pair after pow(). Body unchanged.
// M3 lane 15 r243 (plain check, full image, with 0x186ab0, 0x24cf66 and 0x1c4590; 0x186ab0 and 0x1c4590 MATCH each
// run, 0x24cf66 2 in the baseline and each run; control 2). Forms: the stick scale initialised 1.0f at its declaration
// with no else arm 829 (first +0x134); the reset inline's two zero stores as one chained assignment 4 (the two stores
// turn, the pair stays); the two button arrays initialised `= { 0 }` in place of their memsets 964 (3787 B); the parent
// and seat indices both read ahead of one `!= NONE &&` test 17 (first +0x13f); the hold threshold read through the
// function's own controller-settings local in place of the global chain 79 (3769 B: retail reads the global again).
// None moves the reload pair after pow(). Body unchanged.
// M3 lane 15 r244 (plain check, full image, with 0x186ab0, 0x24cf66 and 0x1c4590, all MATCH each run; control 2;
// the reduced image matches main's body with a CAVEAT, so it cannot screen). Forms: one counter declared ahead of
// the mask test for both 16-step button loops 4; the fire button cleared by index with no pointer local to the
// element 4; the hold-scale helper multiplying the turn by the scale expression directly (no scale local) 4 (the
// three 4s the same code: the reload pair stays and the `addss` operand pair at the hold-time update turns); the
// unblended arm's two copies written yaw then pitch 4 (the reload pair stays and that arm's two loads turn, so
// retail's order there is pitch then yaw); the vehicle block's unit test through the file's own type-test helper
// and object getter, no header view local, 578 (3784 B, first +0x25); the four degree-to-radian products through a
// file-local forceinline taking the degrees 2 (the same pair: four more inline parameters do not move the
// numbering). None moves the reload pair after pow(). Body unchanged.
// M3 lane 15 r245 (plain check, full image, with 0x186ab0, 0x24cf66 and 0x1c4590, all MATCH each run; control 2;
// the reduced image matches main's body, so it cannot screen). Forms: the action record copied ahead of the two
// button-array clears 2 (the same code: the copy is still scheduled after the clears); the aim-assist flag in a
// named bool used for the store and the test 25 (the pair stays, the flag is built in EAX where retail uses AL);
// the current weapon by one conditional initialiser in place of the if / else 2 (the same code); the crouch latch
// assigned the test itself, no `? 1 : 0`, 18 (3774 B, first +0x72); the end's gamepad state as one conditional
// initialiser in place of NULL plus an if 2 (the same code). None moves the reload pair after pow(). Body unchanged.
// M3 lane 5 r343 (plain checks, the whole image, with 0x186ab0, 0x24cf66 and 0x1c4590, all MATCH each run; control 2).
// Forms: the no-input arm's three zero stores as one chained assignment 4 (the pair stays and one more pair turns); both
// look-limit blends through a new file-local `__forceinline` taking the lower bound, the upper bound and the fraction
// (two callers) 878 (3784 B, first +0x72); the input-state pointer chosen by if / else in place of the ternary 595
// (3784 B, first +0x72); the seat's upper speed bound named beside the lower one, the range taken as upper minus lower,
// 2 (the same code); the action record zeroed by `= { 0 }` in place of its memset 1042 (3833 B, first +0x18). None
// moves the reload pair after pow(). Body unchanged.
// M3 lane 5 r346: no body forms this round. The float constant's load and the zero that trade places after pow()
// are numbered the same way in the reduced and the whole image from this body, so their order is a numbering tie
// set by what is built ahead of this file. With this round's shared option-less write helper (0x213970 and four
// other files) the whole image gives a byte match here, wherever the helper is declared: a layout effect, not this
// body. Body unchanged.
// @retail 0x185be0
void __stdcall function_185be0(long arg_0, long arg_1, real arg_2, real arg_3, s_186ab4 *arg_4, s_186ab3 *arg_5)
{
    byte *local_0 = *(byte **)((byte *)g_4e034c + 0xf4);
    s_185be6 *local_1 = (s_185be6 *)((byte *)g_4ed284 + 0x14) + arg_1;
    s_185be0 local_2;
    memset(&local_2, 0, sizeof(local_2));
    memset(arg_5, 0, sizeof(*arg_5));
    s_186ab2 *aim = &arg_5->field_28;
    function_185be5(aim);
    if (arg_0 != NONE && g_4e61cc[(short)arg_0])
    {
        s_input_state *gamepad = g_4e61b9 ? &g_4e630c : &g_4e61dc[(short)arg_0];
        arg_4->field_0 = gamepad;
        byte local_3[16];
        word local_4[16];
        memset(local_3, 0, sizeof(local_3));
        memset(local_4, 0, sizeof(local_4));
        s_185be0 const *state = &((s_185be0 *)(g_51ea18 + 0x70))[arg_0];
        local_2 = *state;
        s_185be7 local_5;
        local_5.field_0[0] = *(real *)(g_51ea18 + arg_0 * 0x1c) * 0.01745329238474369f;
        local_5.field_0[1] = *(real *)(g_51ea18 + arg_0 * 0x1c + 4) * 0.01745329238474369f;
        long local_7 = local_1->field_0;
        if (local_7 != NONE)
        {
            byte *local_8 = function_185be2(local_7);
            long local_9 = *(long *)(local_8 + 0x14);
            if (local_9 != NONE)
            {
                if (*(short *)(local_8 + 0x1fc) != NONE)
                {
                    byte *local_11 = function_185be2(local_9);
                    s_unit_seat_definition *local_13 = (s_unit_seat_definition *)((s_unit_definition *)g_4e3b44[*(long *)local_11 & 0xffff].data)->unit.seats.address + *(short *)(local_8 + 0x1fc);
                    real local_14 = local_13->blend_speed_lower;
                    real local_15 = local_13->blend_speed_upper - local_14;
                    real local_16 = 0.0f;
                    if (local_15 > 0.0f)
                    {
                        local_16 = (magnitude3d((vector3f *)(local_11 + 0x88)) - local_14) / local_15;
                        local_16 = PIN(local_16, 0.0f, 1.0f);
                    }
                    if (local_13->blend_power != 0.0f)
                        local_16 = (real)pow(local_16, local_13->blend_power);
                    if (local_13->blend_yaw_lower > 0.0f || local_13->blend_yaw_upper > 0.0f)
                        local_5.field_0[0] = ((local_13->blend_yaw_upper - local_13->blend_yaw_lower) * local_16 + local_13->blend_yaw_lower) * 0.01745329238474369f;
                    if (local_13->blend_pitch_lower > 0.0f || local_13->blend_pitch_upper > 0.0f)
                        local_5.field_0[1] = ((local_13->blend_pitch_upper - local_13->blend_pitch_lower) * local_16 + local_13->blend_pitch_lower) * 0.01745329238474369f;
                }
            }
        }
        arg_5->field_0 = local_2.field_38;
        arg_5->field_4 = local_2.field_3c;
        if (!(g_4ed284->flags10 & 1) && (!g_510c54->active || !g_510c54->unknown01))
        {
            real local_8 = (real)fabs(local_2.field_44);
            real local_9 = (real)fabs(local_2.field_40);
            real local_10;
            if (local_8 > 0.1f && local_9 > 0.1f)
            {
                if (local_8 > local_9) { local_9 /= local_8; local_8 = 1.0f; }
                else { local_8 /= local_9; local_9 = 1.0f; }
                local_10 = (real)sqrt(local_9 * local_9 + local_8 * local_8);
            }
            else local_10 = 1.0f;
            real local_11 = PIN(local_10 * local_2.field_40, -1.0f, 1.0f);
            real local_12 = PIN(local_10 * local_2.field_44, -1.0f, 1.0f);
            s_185be7 local_13;
            local_13.field_0[0] = function_185b30(*(short *)(local_0 + 0x74), *(real **)(local_0 + 0x78), local_11) * local_5.field_0[0];
            local_13.field_0[1] = function_185b30(*(short *)(local_0 + 0x74), *(real **)(local_0 + 0x78), local_12) * local_5.field_0[1];
            turn_hold_scale_185be0(&local_13.field_0[0], &local_1->field_78, local_11, (real *)(local_0 + 0x48), (real *)(local_0 + 0x4c), arg_2);
            turn_hold_scale_185be0(&local_13.field_0[1], &local_1->field_7c, local_12, (real *)(local_0 + 0x48), (real *)(local_0 + 0x54), arg_2);
            if (local_1->field_0 != NONE && local_1->field_2e != NONE)
            {
                real local_15 = 1.0f / function_c8880(local_1->field_0, local_1->field_2e);
                local_13.field_0[0] *= local_15;
                local_13.field_0[1] *= local_15;
            }
            if (local_1->field_0 != NONE)
            {
                real local_15 = 1.0f - *(real *)(function_185be2(local_1->field_0) + 0x2e4) *
                    *(real *)(*(byte **)((byte *)g_4e034c + 0x134) + 0x7c);
                local_13.field_0[0] *= local_15;
                local_13.field_0[1] *= local_15;
            }
            vector3f local_15;
            function_1a4900(arg_1, aim, &local_15);
            local_1->field_68 = local_15.k > 0.0f;
            real local_16;
            real local_17;
            if (local_1->field_68 && arg_2 > 0.0f && (fabs(local_13.field_0[0]) > 0.0001f || fabs(local_13.field_0[1]) > 0.0001f ||
                fabs(arg_5->field_0) > 0.0001f || fabs(arg_5->field_4) > 0.0001f))
            {
                real local_18 = arg_3 / arg_2;
                real local_19 = 1.0f - PIN(*(real *)local_0, 0.0f, 1.0f) * local_15.k;
                real local_20 = PIN(*(real *)(local_0 + 4), 0.0f, 1.0f) * local_15.k;
                vector3f local_23;
                vector3f_scale(&local_15, local_18, &local_23);
                real local_21 = local_23.i;
                real local_22 = local_23.j;
                local_21 = PIN(local_21, -3.1415927410125732f, 3.1415927410125732f);
                local_22 = PIN(local_22, -1.5707963705062866f, 1.5707963705062866f);
                local_16 = local_21 * local_20 + local_19 * local_13.field_0[0];
                local_17 = local_22 * local_20 + local_19 * local_13.field_0[1];
            }
            else
            {
                local_17 = local_13.field_0[1];
                local_16 = local_13.field_0[0];
            }
            arg_5->field_10 = local_16 * arg_2;
            arg_5->field_14 = local_17 * arg_2;
            arg_5->field_24 = local_2.field_48;
            if (local_1->field_0 != NONE)
            {
                s_object_header_view *header = object_header_get(local_1->field_0);
                if ((1 << header->type) & 1)
                {
                    long local_18 = *(long *)(header->object + 0x3e4);
                    if (local_18 != NONE)
                    {
                        byte *const &parent = function_185be2(local_18);
                        long local_19 = *(long *)(parent + 0xb4);
                        if (local_19 != NONE)
                        {
                            s_havok_component *local_20 = havok_component_get(local_19);
                            long local_24 = function_0b67a0((s_small_index *)local_20);
                            if (local_24 != NONE)
                            {
                                transform4x3f local_21;
                                local_20->rigid_body_matrix_get(local_24, &local_21);
                                local_15 = local_21.forward;
                                if (local_18 == local_1->field_40)
                                {
                                    function_11df30(&local_5.field_8, &local_15);
                                    function_11df30(&local_13.field_8, &local_1->field_34);
                                    arg_5->field_10 += local_5.field_8.i - local_13.field_8.i;
                                    arg_5->field_14 += local_5.field_8.j - local_13.field_8.j;
                                }
                            }
                        }
                        local_1->field_34 = local_15;
                    }
                    local_1->field_40 = local_18;
                }
            }
        }
        else
        {
            arg_5->field_10 = 0.0f;
            arg_5->field_14 = 0.0f;
            arg_5->field_24 = 0.0f;
        }
        word local_8 = local_1->field_e & local_1->field_c;
        if (local_8)
        {
            for (long local_9 = 0; local_9 < 16; ++local_9)
            {
                if ((local_8 & (1 << local_9)) && !local_2.field_0[local_9])
                {
                    local_1->field_c &= ~(1 << local_9);
                    local_1->field_e &= ~(1 << local_9);
                }
            }
        }
        for (long local_24 = 0; local_24 < 16; local_24++)
        {
            if (!(local_1->field_c & (1 << local_24)))
            {
                local_3[local_24] = local_2.field_0[local_24];
                local_4[local_24] = local_2.field_10[local_24];
            }
        }
        bool local_9 = function_185be3(local_1->field_0) && function_e4050(local_1->field_0);
        if (local_3[10] == 1)
        {
            if (local_9 || arg_5->field_4 * arg_5->field_4 + arg_5->field_0 * arg_5->field_0 < 0.25f) local_1->field_88 = 1;
        }
        else if (!local_3[10]) local_1->field_88 = 0;
        SET_FLAG(arg_5->field_18, 0, local_1->field_88 != 0);
        bool local_10 = local_3[11] == 1;
        if (local_10 && local_1->field_2e == NONE && arg_4->field_0)
        {
            long local_11;
            if (local_1->field_0 != NONE) local_11 = unit_get_current_weapon(local_1->field_0);
            else local_11 = NONE;
            if (arg_4->field_0->analog_buttons[6] > 0x7f || arg_4->field_0->analog_buttons[7] > 0x7f) local_10 = false;
            if (local_11 != NONE && !function_100f70(local_11) && (local_2.field_44 * local_2.field_44) + local_2.field_40 * local_2.field_40 > 0.64000004529953f) local_10 = false;
        }
        SET_FLAG(arg_5->field_1c, 2, local_10);
        SET_FLAG(arg_5->field_1c, 3, local_3[11] != 0);
        if (local_2.field_4e)
        {
            arg_5->field_8 = local_2.field_30;
            arg_5->field_c = local_2.field_34;
        }
        else
        {
            arg_5->field_8 = local_2.field_34;
            arg_5->field_c = local_2.field_30;
        }
        long local_11 = local_3[local_2.field_4c];
        byte *local_12 = &local_3[local_2.field_4c];
        if (local_1->field_0 != NONE && *(char *)(function_185be2(local_1->field_0) + 0x212) != NONE && *(char *)(function_185be2(local_1->field_0) + 0x213) != NONE)
        {
            *local_12 = 0;
            local_1->field_90 = local_11 > 0;
        }
        else if (local_1->field_90)
        {
            if (local_11 > 0) { local_11 = 0; *local_12 = 0; }
            else local_1->field_90 = 0;
        }
        SET_FLAG(arg_5->field_18, 16, local_3[7] != 0);
        SET_FLAG(arg_5->field_18, 21, local_11 != 0);
        SET_FLAG(arg_5->field_18, 17, local_11 != 0);
        if (g_4e6948->state != 2) SET_FLAG(arg_5->field_18, 29, local_3[local_2.field_4d] != 0);
        SET_FLAG(arg_5->field_18, 11, local_11 != 0);
        SET_FLAG(arg_5->field_18, 14, local_11 != 0);
        SET_FLAG(arg_5->field_18, 26, local_3[6] != 0);
        SET_FLAG(arg_5->field_18, 7, local_3[12] != 0);
        SET_FLAG(arg_5->field_18, 8, local_3[13] != 0);
        SET_FLAG(arg_5->field_18, 2, local_3[5] != 0);
        SET_FLAG(arg_5->field_18, 20, local_3[5] != 0);
        SET_FLAG(arg_5->field_18, 25, local_3[5] != 0);
        local_1->field_93 = (local_3[0] && ((g_510c50 && ((byte *)g_510c50)[5]) || local_1->field_93)) ? 1 : 0;
        SET_FLAG(arg_5->field_18, 1, local_3[0] && !local_1->field_93);
        SET_FLAG(arg_5->field_18, 4, local_3[4] != 0);
        SET_FLAG(arg_5->field_18, 5, local_3[4] != 0);
        SET_FLAG(arg_5->field_18, 6, local_3[7] != 0);
        SET_FLAG(arg_5->field_1c, 1, local_3[1] == 1);
        SET_FLAG(arg_5->field_1c, 4, local_3[14] != 0);
        SET_FLAG(arg_5->field_1c, 5, local_3[15] != 0);
        SET_FLAG(arg_5->field_20, 8, local_3[14] == 1);
        s_input_state *local_14 = NULL;
        if (g_4e61cc[(short)arg_0]) local_14 = g_4e61b9 ? &g_4e630c : &g_4e61dc[(short)arg_0];
        if (local_14 && local_14->button_frames_down[1]) arg_5->field_1c |= 0x40;
        long local_15 = real_truncate(*(real *)(*(byte **)((byte *)g_4e034c + 0xf4) + 0x7c) * 1000.0f);
        SET_FLAG(arg_5->field_20, 0, local_3[2] > 0);
        SET_FLAG(arg_5->field_20, 1, local_4[2] >= local_15);
        SET_FLAG(arg_5->field_20, 4, local_3[3] > 0);
        SET_FLAG(arg_5->field_20, 5, local_4[3] >= local_15);
        if (local_3[3] > 0) local_1->field_8e = 1;
        else
        {
            if (local_1->field_8e && !local_1->field_8f) arg_5->field_1c |= 1;
            local_1->field_8e = 0;
            local_1->field_8f = 0;
        }
    }
    player_control_update_action_flags((s_player_action *)arg_5, (s_player_action_triggers *)&local_2);
}
