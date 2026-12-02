/* UNKNOWN_2BA3E0.CPP: filling a placement (a position, a unit direction and
   a second vector) */

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "unknown_1eb550.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "reciprocal_normalize.h"

// @flags /O2 /arch:SSE /Gr

/* a placement (0x28 bytes) */
struct s_placement
{
	point3f position;
	vector3f direction;
	vector3f up;
	short value24;
};

/* the direction used when the given one cannot be normalized */
extern vector3f *g_4687bc;

real function_1201a0(vector3f *v, vector3f const *fallback);

/* the placement's word-sized value: callers build it in the stack argument slot */
class c_placement_value
{
public:
	c_placement_value(short value) : m_value(value) {}
	short m_value;
};

// @retail 0x2ba3e0
void placement_set(s_placement *placement, vector3f const *direction, point3f const *position, vector3f const *up, c_placement_value value)
{
	vector3f normal = *direction;

	function_1201a0(&normal, g_4687bc);
	placement->value24 = value.m_value;
	placement->position = *position;
	placement->direction = normal;
	placement->up = *up;
}

#include "data_array.h"
extern s_record_pool *g_51ec84;

struct s_particle_2b96
{
    long id;
    long next;
    byte unknown08[0x1c - 8];
    point3f position;
    vector3f velocity;
    byte unknown34[12];
};

// @retail 0x2b9670
s_particle_2b96 *function_2b9670(s_particle_2b96 *particle, long index)
{
    s_particle_2b96 *result = 0;
    vector3f velocity = particle->velocity;
    real squared = velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k;
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        velocity.i *= inverse;
        velocity.j *= inverse;
        velocity.k *= inverse;
    }
    real closest = 0.0f;
    while (index != NONE)
    {
        s_particle_2b96 *other = &((s_particle_2b96 *)g_51ec84->data)[index & 0xffff];
        index = other->next;
        if (other != particle)
        {
            vector3f delta;
            delta.i = particle->position.x - other->position.x;
            delta.j = particle->position.y - other->position.y;
            delta.k = particle->position.z - other->position.z;
            real distance = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k;
            if (distance < closest || !result)
            {
                result = other;
                closest = distance;
            }
        }
    }
    return result;
}

// @retail 0x2b98b0
void function_2b98b0(s_particle_2b96 const *particle, s_particle_2b96 const *other, real scale, vector3f *result)
{
    vector3f a = particle->velocity;
    vector3f b = other->velocity;
    normalize_particle_vector_2b(&a);
    normalize_particle_direction_2b(&b);
    vector3f delta;
    scaled_difference3f(a.n, b.n, scale, delta.n);
    for (long component = 0; component < 3; ++component)
        result->n[component] += delta.n[component];
}

PRIVATE __forceinline real particle_distance_estimate_2b(real squared)
{
    real estimate;
    *(long *)&estimate = (*(long *)&squared >> 1) + 0x1fc00000;
    return estimate;
}

// @retail 0x2b9750
void function_2b9750(s_particle_2b96 const *other, s_particle_2b96 const *particle, real radius, real scale, vector3f *result)
{
    if (fabs(scale) < 0.0001f)
        return;
    vector3f delta;
    vector3d_from_points3d(&particle->position, &other->position, &delta);
    real initial_squared = dot3f(&delta, &delta);
    real bounded_radius = radius > 0.1f ? radius : 0.1f;
    real ratio = particle_distance_estimate_2b(initial_squared) / bounded_radius;
    vector3d_from_points3d(&other->position, &particle->position, &delta);
    normalize_particle_direction_2b(&delta);
    vector3f force;
    if (ratio < 1.0f)
        vector3f_scale(&delta, 0.0f - ratio * scale, &force);
    else
        vector3f_scale(&delta, scale, &force);
    result->i += force.i;
    result->j += force.j;
    result->k += force.k;
}

#include "globals.h"
#include "unknown_246cd0.h"
void __stdcall function_173ba0(dword mask, void *a, void *b, void const *c, real *values);
void function_211b70(short index, real const *position, byte flags, vector3f *out);
real function_17c900(short function_type, real input);

struct s_particle_property_entry_2ba
{
    long unused;
    s_particle_property property;
};
struct s_particle_properties_2ba
{
    byte unknown00[8];
    s_particle_property_entry_2ba *properties;
    dword constant_mask;
    dword input_mask;

    void function_2b9b10(void const *origin, long first, real scale, void *system) const;
};

struct s_particle_cache_2ba
{
    real values[17];
    dword valid;
    void *current_system;
    void *current_emitter;
    s_particle_2b96 *current_particle;
};

struct s_particle_entry_group_2ba
{
    byte unknown00[8];
    long mode;
    long count;
    s_particle_properties_2ba *entries;
};

void function_2b8da0(s_particle_properties_2ba const *definition, void *system,
    long first, void const *origin, real scale, long mode);

// @retail 0x2ba3a0
void function_2ba3a0(s_particle_entry_group_2ba const *group, long first,
    void *system, void const *origin, real scale)
{
    for (long i = 0; i < group->count; ++i)
    {
        function_2b8da0(&group->entries[i], system, first, origin, scale, group->mode);
    }
}

// score 7 (was 46): M3 lane GB r43 (35 fast trials, confirmed plain): kept 7 (665/664 B, 174/174 insns, al=2, mk=2):
// time computed via existing function_146650() * device_tick_length() (existing inline rate getter in src/devices.cpp;
// unfolds both `mov ecx, [eax+8]` and `movss xmm0, [eax+4]` without reference-bound locals, wrapper structs, or any new
// helper), and velocity updated via existing vector3f_scale + vector3f_add.
// Only the i-row multiply still differs (`movss xmm1, [esp+0x28]; mulss xmm1, xmm0` vs retail `movaps xmm1, xmm0;
// mulss xmm1, [esp+0x28]`). Earlier header: score 46 (was 46): everything up to the wind call matches. Left: retail loads the clock's ticks into ECX and
// its rate into XMM0 before `cvtsi2ss xmm1, ecx; mulss xmm1, xmm0` (six bytes longer than the folded loads, a
// sequence no other retail function has), and in the velocity scale retail stores +0x34 first and forms the i row
// as the scaled amount times wind.i (copy, then the memory operand) where ours loads wind.i and runs the j/k products
// first. Tried: a file-local seconds helper taking the converted ticks (46), taking long ticks (46), fed by the
// ticks getter 0x146650 (46), forceinline (46); the time computed before the wind call (51) or before the wind lookup
// (62); compile-only, every spelling of the product (named ticks and rate, a clock pointer local, rate first, `*=`)
// folds both loads.
// 664/664 B (+0xc9, 5 int3 pad); prologue, cache, both property loops and wind lookup match retail
// byte-for-byte. Two remaining sites: (1) retail unfolds g_510c54->game_time into ecx and rate into xmm0 before
// cvtsi2ss xmm1, ecx / mulss xmm1, xmm0 (ours folds both memory loads); (2) retail copies linear amount into xmm1 and
// folds wind.i (`movaps xmm1, xmm0; mulss xmm1, [esp+0x28]`) after storing +0x34 and before mulss xmm2/xmm3.
// GB r18 (22 fast trials): function_146650() inlined ticks*rate 46, rate*ticks 46; amount/linear_amount declared before
// wind 46/46, with 0x146650 46/46; vector3f_add_scaled 61 (647 B); scale_particle_vector_2b in place + vector3f_add 58
// (677 B, dead wind stores); direct velocity+= without delta 61 (647 B); prop[0] before prop[2] 61 (647 B); delta=wind
// + scale_particle_vector_2b 225 (735 B); vector3f_scale before +0x34 store 48, +0x34 after velocity 62; delta k/j/i
// order 46; vector3f_scale + vector3f_add 47 (matches +0x34 store ahead of mulss xmm2/xmm3); swapped phase sum 46;
// double time 70 (637 B); separate linear local 47; inline ticks-to-sec with local rate 46; repeated linear expr 55;
// wind pointer 46; vector3f_scale with inline linear expr 47.
// Round 171: the clock read into two reference-bound locals (`long ticks = ...; long &t = ticks; real rate = ...;
// real &r = rate; real time = t * r;`) gives retail's whole time block (ticks in ECX, rate in XMM0, time the sum's
// destination) 10 (665 B); with `vector3f_scale(&wind, amount, &delta)` and vector3f_add for the velocity 7 (665 B: only
// the i row still loads wind.i and multiplies by the amount where retail copies the amount and multiplies by wind.i; a
// steering form without a match, not kept). With that clock: vector3f_add of vector3f_scale(&wind, ...) 36 (683 B),
// vector3f_scale and the three += 10, vector3f_scale in place 39 (683 B). The i row did not move in a reduced-link
// screen for 0-33 dead locals at the top or 1-8 before wind or amount, wind or amount declared at the top, a linear
// local (by value, reference or const reference), the scale expression passed inline, the rows in any order or
// spelling or added straight to the velocity, vector3f_add_scaled, the in-place particle scale, a direction pointer or
// reference, or the +0x34 statement after the scale or after the add. Without it: delta.i as wind.i * amount 46;
// `time += properties_values[1] * scale` before the call 56 (652 B), with the ticks getter 56; the converted ticks
// bound by reference (`real &seconds = ticks; seconds *= rate;`) 43.
// Round 233 (on round 171's clock, each product's operand order read from its operands' ranks: retail needs wind.i
// ranked below the scale and wind.j, wind.k above it; ours numbers all three wind values after the scale): manual
// rows + vector3f_add 7; vector3f_scale of `amount * properties_values[0]` + vector3f_add 7, + the three += 11 at
// 664 B (the j row then flips instead), the += in the five other orders 17-20; a linear local + scale + += 10, +
// vector3f_add 29; vector3f_add of vector3f_scale(...) 7; the matched 0x2b98b0's array-loop add after the scale 7,
// after the scale expression 7, after the manual rows 7, the rows as a loop as well 34.
// AO r6 (fast with 0x2b8da0 MATCH; control 46): the wind lookup through the existing 0x211b30 (location at +0x1c) 112
// (611 B: called, not inlined); the amount as `scale * (phase - 0.5f)` 46; no phase local 59 (647 B); a velocity
// pointer for the three adds 47; no time local (the product inside the call) 46; the ticks getter converted and then
// `time *= rate` 46; a named curve input 56 (652 B); the +0x34 product as `properties_values[2] * amount` 46.
// M3 lane GA r28 (36 fast trials with all 9 matched peers in this file MATCH throughout; control 46 at 664/664 B, +0xc9,
// 177/174 insns, al 17, mk 15): member function `s_particle_properties_2ba::function_2ba100(...) const` 46 (same code);
// value copy `s_game_time_globals gt = *g_510c54;` / by-value inline helper 184/184 (701 B); `game_time_get_seconds()`
// 57 (673 B); `s_particle_cache_2ba` inline methods 46; `vector3f_scale(&wind, amount * properties_values[0], &delta)`
// with `+=` 47 (flips `j` row to `movaps+mulss [esp+0x2c]` while `i` stays `movss+mulss`), with `vector3f_add` 52
// (655 B), `properties_values[0] * amount` 47/52, with loop add 53 (651 B); `thiscall` + `vector3f_scale` + `vector3f_add`
// 47 (al 13, mk 11), + inline mul + `+=` 47; `real wind[3]` 46; `point3f wind` + `vector3f_add` 47 (al 13, mk 11).
// Match-pursuit (same-file inline rvalue getters bound to `const &` helper parameters, not kept without match):
// `ticks_mul_cref(function_146650(), rate_getter())` 44 (664/664 B, 174/174 insns, al 9, mk 9: unfolds `movss xmm0,
// [eax+4]; mulss xmm1, xmm0` cleanly while cross-file `0x146650` folds `cvtsi2ss`), with `lvalues` / ticks-only / casts
// 46 each; with `thiscall` + `vector3f_scale(&wind, amount * properties_values[0], &delta)` + `vector3f_add` 44 (664/664
// B, 174/174 insns, al 5, mk 5: exact `+0x34` store and velocity load/add/store schedule); both same-file inline getters
// into `const &` + `vector3f_scale` + `vector3f_add` 45 (al 15), + inline mul 44 (al 5, mk 5: `long const &` still folds
// `cvtsi2ss`), + `thiscall` / `linear` pre-`wind` / `wind.n[0..2]` / `prop0`-first 44 each (al 5, mk 5), + `k,j,i` rows
// 44 (al 7, mk 5), + `wind` at top / `delta` pre-`wind` / scale-first helper / plain struct `wind` 45 each. Body unchanged at 46.
// M3 lane 7 r238 (fast, on round 171's clock with vector3f_scale + vector3f_add, 7 at 665 B: only the i row differs).
// The allocator numbers the wind components when they are first read, after the amount: with hand-written rows
// the amount ranks 197 and wind i/j/k 199/203/207, so wind.i stays the product's first operand; retail needs it
// below the amount. Dead locals before the amount or before wind shift both alike. Tried: the lookup's output passed
// as the first member's address 7 (ranks unchanged); hand-written rows on `wind.n[0..2]` 7; the amount as
// `phase - 0.5f` then `*= scale` 7; a real member at +0x34 (the particle's three uses) 7, on main's body 46 (same
// code); the amount as a const reference to the product with a separate scaled local 7.
// M3 lane 6 r254 (H2M_FAST with 0x2b8da0 and 0x2ba3a0, MATCH throughout; control 46; round 171's clock with
// vector3f_scale + vector3f_add rebuilt 7 at 665 B). Rank reading on that form: the amount ranks 197 and the wind
// members 202/206/210, numbered at their first direct mention inside the scale; retail needs wind.i below the amount
// and wind.j, wind.k above it. Diagnostic (reverted): a dead `wind.i = 0.0f;` ahead of the lookup numbers wind.i first
// and gives retail's i-row product, but the velocity i add then takes the delta first (56 at 669 B; with the add's
// operands swapped 61). Forms: the wind vector zero-initialised at its declaration 59 (674 B), with round 171's form
// 69 (680 B); a clock pointer local read twice 46 (same code), with vector3f_scale + vector3f_add 47; round 171's form
// with the add written `vector3f_add(&delta, &particle->velocity, ...)` 29.
// M3 lane 11 r179 (H2M_FAST with 0x2b8da0 and 0x2ba3a0, MATCH throughout; control 46; round 171's form rebuilt 7 at
// 665 B). Rank reading: with the scale product passed as the scale helper's argument (no `amount *=`) the helper's
// scale ranks 200, still below wind.i (202), so wind.i stays the loaded operand. Forms on main's clock: the spin and
// push products named, then vector3f_scale + vector3f_add 47; vector3f_add_scaled straight into the velocity with the
// product as its scale 61 (647 B); the clock read through a const reference to the globals record 46 (same code); the
// wind cell index as `short` 59 (647 B); the time as converted ticks, then `time *= rate` 46.
// M3 lane 7 r242 (reduced-image screen with 0x2b8da0 and 0x2ba3a0, MATCH throughout; round 171's form rebuilt 7 at 665
// B). Rank reading (pass 2): the amount ranks as symbol 197 and wind i/j/k as 202/206/210; with the product passed as
// the scale argument the helper's scale is 200; retail needs wind.i below the scale and wind.j, wind.k above it. Forms
// on round 171's form: the scale product passed as the argument 7; the existing externally linked `__forceinline` scale
// of 0x10af20's file through a declaration (as 0x1c20f0's file calls it) 7 (same ranks after the link-time inline); a
// pointer to the wind vector passed only to the scale 29 (the pointer is folded before the sort, wind ranks 207-211,
// and the velocity's i add then takes the delta first); the scaled amount written as a product in each row 41 (677 B:
// the product flattens to wind x amount x push). Reading: an offset-0 load through a pointer whose symbol is 0 mod 8
// would rank below the amount and the offset loads of j and k above it (retail's split), but the address of the local
// is always folded first, so no form here reaches it.
// M3 lane 11 r182 (fast screen with 0x2b8da0 and 0x2ba3a0; control 46, aligned 17): the ticks cast explicitly 46; the
// product rate-first 46; the clock pointer read into a local ahead of the wind lookup 46; `amount = amount * ...` 46;
// an inline product helper binding its by-value parameters to references 44 (aligned 9: the rate unfolds, the ticks
// stay folded; a one-caller helper, not kept). Compile-only, every natural spelling (by-value helper, copy built in
// place, clock pointer, converted ticks then `*=`, record by const reference, out-parameter getters, `*&` reads) folds
// both loads. Body unchanged.
// M3 lane 13 r174 (reduced-image screen with 0x2b8da0 and 0x2ba3a0, both MATCH; control 46; round 171's form with
// vector3f_scale + vector3f_add rebuilt 7 at 665 B, its one difference the i row). Rank reading of that form's last
// sort: the amount ranks 0x118a0 (symbol 197) and the wind members 0x11940, 0x119c0, 0x11a40 (202, 206, 210), so all
// three rows take the wind member first; retail's i row needs the first member at or below 196 with the other two
// above 197, that is, a direct mention of wind.i ahead of the amount's declaration that adds no expression node (the
// dead store of round 254 adds one and turns the velocity add). Forms on round 171's form: one index variable for
// both property loops 7; delta declared ahead of wind 7; wind declared at the top of the particle loop 7; the last
// two together 7 (each the same code). On main: one index variable for both loops 59. Body unchanged.
// M3 lane 5 r264 (reduced-image screen with 0x2b8da0 and 0x2ba3a0, both MATCH; control 46). Rank reading on main's
// body (last sort): the amount ranks as symbol 193 and wind i/j/k as 195/199/203, so every row takes the wind member
// first. Forms: the hand-written rows with the velocity through vector3f_add 47; the wind cell index as one
// conditional expression 60; the clock product passed straight into the curve call, re-measured, 46; one named push
// product for all three rows 46; the wind vector declared ahead of the cell index 46 (the 46s the same code). Body
// unchanged.
// M3 lane 5 r265 (reduced-image screen with 0x2b8da0 and 0x2ba3a0, both MATCH; control 46): the clock pointer read once
// at the top of the function 46; delta built by an aggregate initializer 46; the ticks named for the product, measured,
// 46 (both loads still folded); the cluster index widened to long 68 (654 B); the cluster declared ahead of the wind
// cell index 46; the amount in two steps (`phase - 0.5f`, then `*= scale`) on main's body 46 (the 46s the same code).
// Body unchanged.
// Phase offset before wind sample or cell selection, raw phase property at those points, offset between ticks or
// duration and the product, curve input accumulated in the same two orders: 46/60/46/46/46/46/56/56. The clock
// operands still fold and the wind products differ.
// M3 lane GB r40 (22 fast trials with 0x2b8da0 and 0x2ba3a0 MATCH throughout; control 46 at 664/664 B, +0xc9, al=40,
// mk=15; body unchanged): a constructor-initialised `(long ticks, real rate)` pair (or with a `.sec()` method, or fed
// by `function_146650()`) unfolds both clock loads verbatim without reference-bound locals, scoring 10 (665 B, mk=6) on
// main's tail and 7 (665 B, al=25, mk=2: only the i row differs) with `vector3f_scale` + `vector3f_add` (NOT kept:
// wrapper struct without a byte match); inline 8-byte struct return 224 (733 B); `memcpy` of ticks/rate 49 (669 B);
// template non-const lvalue-ref multiply on fields 47; const/non-const pointer helper on local ticks/rate 46/46;
// `function_146650()` + local rate into by-value ref-bound helper 44 (rate unfolds, ticks fold). On the 7 form: vector
// by-value return 262 (765 B), wind by-value arg 232 (737 B), `real wind[3]` 7, plain non-union struct wind 7 (also via
// `&wind.i` 7), inline wind-sampling wrapper returning `&wind` 7, `&wind.n[0]` 7, early unused `real const &` to
// `wind.i` 29 (664 B, flips velocity.i add) and used in `delta.i` 7, inline `amount * properties_values[0]` 7.
// First +0xc9 is the loop exit displacement. Holding the tick, duration, or converted tick across
// the wind call gives 51/47/47; retail loads both clock fields after it. System location field 46.
// Scaled add into a new velocity or the wind buffer 214/62, constant value cursor 212, dynamic
// descriptor cursor 252, publishing only the missing input bits 75.
// M3 lane GB r43 (35 fast trials with 0x2b8da0 and 0x2ba3a0 MATCH throughout; control 46 at 664/664 B): two same-file
// inline getters (ticks + rate) 10 on main tail (665 B, mk=6), + vector3f_scale + vector3f_add 7 (665 B, al=2, mk=2;
// same with __forceinline getters, ptr getters, inline `amount * properties_values[0]`, nested add(scale), loop add,
// thiscall, inlined 0x211b30 helper, ticks_to_seconds helper, scale_svo helper, or existing function_146650() +
// existing cross-file device_tick_length / biped_tick_length / component_time_step - kept device_tick_length form);
// rate-first 44 (664 B, al=5, mk=5); linear before spin / named angular+linear 16; on
// function_146650() + inline rate with inline `amount * prop[0]` + three `+=` 11 (664 B, +0x226, al=8, mk=4: flips j
// row to movaps+mulss while i stays movss+mulss; same with prop[0]-first or scale_svo), + vel pointer `+=` 10 (664 B,
// al=5, mk=2); register clock 46 (+ scale/add 47); rate-first 2-arg inline 46; function_146650() + register rate 46;
// periodic_at_time helper 44; double product 70 (637 B); on unfolded clock: register linear / wind_ptr / scale_slast /
// member scaled 7 each, apply_wind method 16, repeated `wind.* * amount * prop[0]` 41.
long function_146650(void);
real device_tick_length(); /* inline in src/devices.cpp */

// M3 lane 7 r250 (fast screen with 0x2b8da0, 0x2ba3a0, 0x1064e0 and 0x146650, MATCH throughout; control 7; without a VA
// of the tick-length getter's file in the list the reduced image calls that getter, 50). Rank reading on this body: the
// amount ranks as symbol 193 and wind i/j/k as 200/204/208. Forms: wind passed to the scale through a pointer local bound
// by `*const &` 7; through a `vector3f const &` view 7; delta copied from wind and scaled in place 237 (741 B); the amount
// bound by `real const &` for the scale 7; an unused `real const &` to wind.i right after the lookup 7 (it adds a symbol,
// amount 194 and wind 201/205/209, but binding a reference does not number wind.i), that with the velocity add's
// operands swapped 7, that reference used for the i row of hand-written rows 7. Body unchanged.
// @retail 0x2ba100
void function_2ba100(s_particle_properties_2ba const *definition, void *system, long first, real scale)
{
    s_particle_property_entry_2ba *properties = definition->properties;
    long next = first;
    s_particle_cache_2ba cache;
    cache.valid = 0;
    cache.current_system = 0;
    cache.current_emitter = 0;
    cache.current_particle = 0;
    real properties_values[3] = { 0.0f, 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.current_system = system;
        cache.valid = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    function_173ba0(requested, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
    cache.valid |= requested;
    for (dword i = 0; i < 3 && remaining; ++i)
    {
        dword bit = 1 << i;
        if (remaining & bit)
        {
            properties_values[i] = function_246cd0(&properties[i].property, cache.values);
            remaining &= ~bit;
        }
    }
    while (next != NONE)
    {
        s_particle_2b96 *particle = &((s_particle_2b96 *)g_51ec84->data)[next & 0xffff];
        next = particle->next;
        if (!(*((byte *)particle + 2) & 9) && *(real *)((byte *)particle + 8) <= 1.0f)
        {
            if (particle != cache.current_particle)
            {
                cache.current_particle = particle;
                cache.valid &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            function_173ba0(requested & ~cache.valid, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
            cache.valid |= requested;
            for (dword j = 0; j < 3; ++j)
            {
                if (!(definition->constant_mask & (1 << j)))
                    properties_values[j] = function_246cd0(&properties[j].property, cache.values);
            }
            long wind_index = NONE;
            short cluster = *(short *)((byte *)system + 0x20);
            if (cluster != NONE)
                wind_index = *(short *)(*(byte **)((byte *)g_4e0348 + 0xa0) + cluster * 0xb0 + 0x76);
            vector3f wind;
            function_211b70(wind_index, particle->position.n, 8, &wind);
            real time = (real)function_146650() * device_tick_length();
            real phase = function_17c900(10, time + properties_values[1] * scale);
            real amount = (phase - 0.5f) * scale;
            *(real *)((byte *)particle + 0x34) += amount * properties_values[2];
            amount *= properties_values[0];
            vector3f delta;
            vector3f_scale(&wind, amount, &delta);
            vector3f_add(&particle->velocity, &delta, &particle->velocity);
        }
    }
}

#include "unknown_0259a0.h"

// @retail 0x2b9a00
void function_2b9a00(s_particle_2b96 const *particle, real distance, vector3f *result)
{
    vector3f direction = particle->velocity;
    union
    {
        s_collision_result_1697c0 value;
        byte storage[0x5c];
    } collision;
    collision.value.unknown24 = NONE;
    real squared = particle_direction_squared_2b(&direction);
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        scale_particle_vector_2b(inverse, &direction);
    }
    scale_particle_vector_2b(distance, &direction);
    if (function_1697c0(0x800005, &particle->position, &direction, NONE, NONE, &collision.value))
    {
        result->i += ((vector3f const *)(collision.storage + 0x28))->i;
        result->j += ((vector3f const *)(collision.storage + 0x28))->j;
        result->k += ((vector3f const *)(collision.storage + 0x28))->k;
    }
}

PRIVATE __forceinline vector3f *normalize_particle_velocity_2b(vector3f *v)
{
    real squared = v->i * v->i + v->j * v->j + v->k * v->k;
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        v->i *= inverse;
        v->j *= inverse;
        v->k *= inverse;
    }
    return v;
}

/* normalizes the velocity for the speed limit with the approximate reciprocal square root; the
   squared length is summed i, j, k with k read first, the order retail keeps there */
PRIVATE __forceinline void normalize_particle_speed_2b(vector3f *v)
{
    real k = v->k;
    real squared = v->i * v->i;
    squared += v->j * v->j;
    squared += k * k;
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        scale_particle_vector_2b(inverse, v);
    }
}

/* steers each particle of the list by its nearest neighbour and the attraction center, then limits
   the change and the speed. The definition is the function's own object: as the object
   pointer it is the first value the compiler tracks, so at the loop's foot retail reloads it ahead of
   the first index (0x2bdc70 is the same case). */
// @retail 0x2b9b10
void s_particle_properties_2ba::function_2b9b10(void const *origin, long first, real scale, void *system) const
{
    s_particle_property_entry_2ba *properties = this->properties;
    long next = first;
    s_particle_cache_2ba cache;
    cache.valid = 0;
    cache.current_system = 0;
    cache.current_emitter = 0;
    cache.current_particle = 0;
    if (system)
    {
        cache.current_system = system;
        cache.valid = 0;
    }
    dword requested = this->input_mask & 0x107f0;
    function_173ba0(requested, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
    cache.valid |= requested;
    while (next != NONE)
    {
        s_particle_2b96 *particle = &((s_particle_2b96 *)g_51ec84->data)[next & 0xffff];
        if (particle != cache.current_particle)
        {
            cache.current_particle = particle;
            cache.valid &= 0xffff07f0;
        }
        requested = this->input_mask & 0xf80f;
        function_173ba0(requested & ~cache.valid, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
        cache.valid |= requested;
        next = particle->next;
        s_particle_2b96 *nearest = function_2b9670(particle, first);
        real minimum_speed = function_246cd0(&properties[6].property, cache.values);
        real maximum_speed = function_246cd0(&properties[7].property, cache.values);
        real maximum_change = function_246cd0(&properties[8].property, cache.values);
        vector3f change;
        change.k = change.j = change.i = 0.0f;
        if (nearest)
        {
            function_2b9750(particle, nearest,
                function_246cd0(&properties[0].property, cache.values),
                function_246cd0(&properties[1].property, cache.values), &change);
            function_2b98b0(particle, nearest,
                function_246cd0(&properties[4].property, cache.values), &change);
        }
        real attraction_scale = function_246cd0(&properties[3].property, cache.values);
        real attraction_radius = function_246cd0(&properties[2].property, cache.values);
        if (attraction_radius > 0.0f)
        {
            point3f const *center = (point3f const *)((byte const *)origin + 0x10);
            vector3f delta;
            vector3d_from_points3d(&particle->position, center, &delta);
            real squared = particle_direction_squared_2b(&delta);
            real amount = particle_distance_estimate_2b(squared) / attraction_radius * attraction_scale;
            normalize_particle_direction_2b(&delta);
            vector3f_add(&change, vector3f_scale(&delta, amount, &delta), &change);
        }
        function_2b9a00(particle, function_246cd0(&properties[5].property, cache.values), &change);
        change.i *= scale;
        change.j *= scale;
        change.k *= scale;
        real squared = change.k * change.k + change.j * change.j + change.i * change.i;
        if (particle_distance_estimate_2b(squared) > maximum_change)
        {
            if (squared != 0.0f)
            {
                real inverse = inverse_sqrt_2b96(squared);
                scale_particle_vector_2b(inverse, &change);
            }
            change.i *= maximum_change;
            change.j *= maximum_change;
            change.k *= maximum_change;
        }
        vector3f previous = particle->velocity;
        scale_particle_vector_2b(0.75f, &previous);
        vector3f_add(&particle->velocity, &change, &particle->velocity);
        scale_particle_vector_2b(0.25f, &particle->velocity);
        vector3f_add(&particle->velocity, &previous, &particle->velocity);
        squared = dot3f(&particle->velocity, &particle->velocity);
        if (squared > maximum_speed * maximum_speed)
        {
            normalize_particle_speed_2b(&particle->velocity);
            vector3f_scale(&particle->velocity, maximum_speed, &particle->velocity);
        }
        else if (minimum_speed * minimum_speed > squared)
        {
            normalize_particle_velocity_2b(&particle->velocity);
            vector3f_scale(&particle->velocity, minimum_speed, &particle->velocity);
        }
    }
}


PRIVATE __declspec(noinline) void particle_damping_update_2b(s_particle_properties_2ba const *definition,
    void *system, long first, real scale);

// @retail 0x2b8e10
PRIVATE void particle_damping_update_2b(s_particle_properties_2ba const *definition,
    void *system, long first, real scale)
{
    s_particle_property_entry_2ba *properties = definition->properties;
    long next = first;
    s_particle_cache_2ba cache;
    cache.valid = 0;
    cache.current_system = 0;
    cache.current_emitter = 0;
    cache.current_particle = 0;
    real properties_values[3] = { 0.0f, 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.current_system = system;
        cache.valid = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    function_173ba0(requested, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
    cache.valid |= requested;
    for (dword i = 0; i < 3 && remaining; ++i)
    {
        dword bit = 1 << i;
        if (remaining & bit)
        {
            properties_values[i] = function_246cd0(&properties[i].property, cache.values);
            remaining &= ~bit;
        }
    }
    while (next != NONE)
    {
        s_particle_2b96 *particle = &((s_particle_2b96 *)g_51ec84->data)[next & 0xffff];
        next = particle->next;
        if (!(*((byte *)particle + 2) & 9) && *(real *)((byte *)particle + 8) <= 1.0f)
        {
            if (particle != cache.current_particle)
            {
                cache.current_particle = particle;
                cache.valid &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            function_173ba0(requested & ~cache.valid, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
            cache.valid |= requested;
            for (dword j = 0; j < 3; ++j)
            {
                if (!(definition->constant_mask & (1 << j)))
                    properties_values[j] = function_246cd0(&properties[j].property, cache.values);
            }
            real linear = properties_values[1] * scale;
            real angular = properties_values[2] * scale;
            linear = linear < 0.0f ? 0.0f : (linear > 1.0f ? 1.0f : linear);
            angular = angular < 0.0f ? 0.0f : (angular > 1.0f ? 1.0f : angular);
            particle->velocity.k -= g_51e9c4->unknown0 * properties_values[0] * scale;
            scale_particle_vector_2b(1.0f - linear, &particle->velocity);
            *(real *)((byte *)particle + 0x34) *= 1.0f - angular;
        }
    }
}

void __stdcall function_2b9060(s_particle_properties_2ba const *definition, void *system,
    long first, real scale, long mode);

#include "effects.h"

struct s_object_246eb0;
struct s_particle_impact
{
    point3f position;
    vector3f direction;
    vector3f normal;
    short index;
};

class c_particle_collision_interface_2b
{
public:
    virtual dword group() = 0;
    virtual long tag_index() = 0;
    virtual void v2() = 0;
    virtual void v3() = 0;
    virtual void v4() = 0;
    virtual void v5() = 0;
    virtual void v6() = 0;
    virtual void v7() = 0;
    virtual void v8() = 0;
    virtual void v9() = 0;
    virtual void v10() = 0;
    virtual void v11() = 0;
    virtual void v12() = 0;
    virtual void v13() = 0;
    virtual bool stop_on_surface() = 0;
    virtual bool stop_on_object() = 0;
};

void function_246fa0(s_object_246eb0 const *particle, s_particle_impact const *impact, long tag_index);
void function_247000(s_object_246eb0 const *particle, volatile long tag_index);
void function_247070(s_object_246eb0 const *particle, s_particle_impact const *impact, long definition_index, long tag_index);

real g_55e618;

// MiniMax A (11-20): no new form, no lower score (102): the sweep and collision homes still sit twelve bytes below
// retail's (sweep +0x38 and collision +0xa4 against +0x44 and +0xb0), and the reflection block still keeps the
// perpendicular's i and k in registers and spills its j, where retail keeps the perpendicular's i and j in
// xmm5/xmm6, spills its k at +0xac and spills the tangent's i and j at +0x38/+0x3c; the dot's three products are
// still summed in the other order; the velocity read at each use and the dot written as three statements both
// measure worse, and the permuter made five tries over this body without beating its baseline of 93 differing
// instructions.
// MiniMax E (11-20): no new form, no lower score (102): the four homes still sit where this build puts them (ours sweep +0x38, perpendicular +0x44, collision +0xa4, tangent +0x100 against retail's tangent +0x38, sweep +0x44, perpendicular +0xa4, collision +0xb0), and the reflection block's spill order is unchanged.
// MiniMax E (11-20): no new form, no lower score (102): the four homes still sit where this build puts them (ours sweep +0x38, perpendicular +0x44, collision +0xa4, tangent +0x100 against retail's tangent +0x38, sweep +0x44, perpendicular +0xa4, collision +0xb0), and the reflection block's spill order is unchanged; the dot's three products written the way retail adds them measures 103, the same sum written with explicit parentheses measures 191, the tangent kept as three scalars instead of one vector3f measures 188, and a 300-second permuter run over the body (15 tries) found nothing below the baseline, so all of them were reverted and the body stands.
// score 102 (was 102): the sweep and collision homes sit twelve bytes below retail's (+0x38/+0xa4 against +0x44/+0xb0)
// because the reflection block spills differently (retail copies dot for perp.i/j, multiplies perp.k in place and spills
// tangent.i/j and perp.k). M3 lane 8 r165 (fast): perpendicular and tangent declared ahead of the dot 102 (same code);
// the rebound coefficient named once for the three final rows 102 (same code); keep computed after the tangent 197
// (1536 B, frame moves); the +0x34 scale ahead of the three rows 103; the normal pointer declared before the coefficient
// loop 102 (same code).
// MiniMax B (11-18): no new form, no lower score (102): this build still reassociates the dot product's three products to (n.k*v.k + n.j*v.j) + v.i*v.i where retail sums them as (v.i*n.i + n.k*v.k) + n.j*v.j (writing the sum with += restores retail's order but measures 103), and retail's sweep still sits at [esp+0x44] with the collision record at [esp+0xb0] where this build has [esp+0x38] and [esp+0xa4].
// MiniMax R (11-17): no new form, no lower score (102): the dot product's three products are still summed in the other order and the perpendicular vector's slot still sits below the sweep's where retail keeps it above the collision result; MSVC canonicalises the sum and allocates the slots by liveness, so neither the operand order nor the declaration order moves them (three forms tried and reverted).
// MiniMax E (11-16): no new form, no lower score (102): the sweep and collision homes still sit twelve bytes below retail's and the body is still twelve bytes longer; retail's dot product adds its terms in another order, a spelling the coordinator has already reverted.
// MiniMax I (11-17): no new form, no lower score (102): retail adds the dot's three terms as
// (v.i*n.i + n.k*v.k) + n.j*v.j while this build reassociates the same sum to (n.k*v.k + n.j*v.j) + n.i*v.i;
// writing the sum with += restores retail's order but measures 103, and the sweep and collision homes still sit
// twelve bytes below retail's, so the first difference stays at +0xfe.
// MiniMax H (11-18): score 102 (was 102): no new form, no lower score; the sweep and collision homes still sit
// twelve bytes below retail's (+0x38/+0xa4 against +0x44/+0xb0) and the dot's three products are still summed
// in the other order; the position set through the existing real_point3d_set was measured again at 245, so the
// plain stores stay. Nine spellings of the dot's three terms compile to the same instructions (102), the typed
// particle record is the same code (102), and the velocity read through a pointer measures 194.
// MiniMax G (11-10): no new form, no lower score (102): the sweep vector and the collision record both sit twelve bytes lower here than in retail (sweep +0x38 against +0x44, record +0xa4 against +0xb0), so retail's frame holds twelve bytes more before the sweep; the aggregates this body declares do not account for that gap.
// MiniMax S (11-09): no new form, no lower score (102); retail's sweep and collision homes
// sit twelve bytes higher in the frame than ours (F+0x44 against F+0x38), the local handed to
// the projection call sits at F+0xb0 against our F+0xa4 and retail's body is twelve bytes
// shorter than ours; the dot's association and the declaration orders keep the score at 102.
// MiniMax G (11-06): the dot grouped explicitly 191, the same sum written with += 103, the tangent built by an
// aggregate initialiser 102 and the dot's three terms reordered 102; retail's association is
// (v.i*n.i + n.k*v.k) + (n.j*v.j) and the source spelling does not change it; the permuter tried no variant
// in 900 s; no lower score.
// MiniMax G (11-05): retail's sweep at F+0x44 against our F+0x38 leaves twelve bytes of frame that ours does not have (the cache at seventeen values is confirmed by the matched 0x2b8e10); the declaration orders give 102, the scope-hoisted forms 110 and the grown cache 125; reading the velocity in place gives 199, the dot product as three statements gives 103 and the displacement as a whole-struct copy gives 310, and retail's union at F+0xb0 against our F+0xa4 stays unmatched; no new form, no lower score.
// MiniMax D (11-09): no new form, no lower score; retail's sweep and collision block sit twelve
// bytes higher in the frame than ours, and the body is twelve bytes longer than retail's 1537.
// MiniMax H (11-13): no new form, no lower score (102); the frame is 0x124 in both, but retail's sweep sits
// at F+0x44 and its collision record at F+0xb0 where ours keeps F+0x38 and F+0xa4, so every home from
// there up and the twelve-byte length gap that follows differ: that is the frame's allocation order. The
// permuter ran over this body for 600 s (fifteen tries) and never beat its baseline of 93 differing
// instructions, so the statement order retail used is not what the search finds.
// MiniMax R (11-14), NOT kept (coordinator: the 102 -> 57 rests on the velocity-normal dot written out in full in each
// of the three perpendicular products; retail computes that dot once (0x2b93fb-0x2b941c) and scales the normal by it,
// so the repeated expression only steers the order; R's body with the dot computed once into a local measures 195.
// LEAD: the typed record, the velocity pointer and real_point3d_set are natural; find the once-computed dot form
// that keeps 57): 57 (was 102): the particle record is typed (identifier and flags words at +0 and
// +2, the reals at +8 and +0x34), the velocity is read through a pointer, the dot is written out in
// each of the three perpendicular products and the position is set through the existing real_point3d_set.
// The frame's homes now agree with retail's (the collision record at F+0xb0, the normal at F+0xd8, the
// impact at F+0x110). Left: the order of the loads at the head of the reflection block and the last
// argument's load, which retail takes after the three sums; the plain position stores instead of the
// setter score 120, so the setter is kept.
// R's form, not kept: score 57 (was 102): the frame's homes agree now; the reflection block's load order and the last
// argument's load still differ.
// Velocity snapshot argument 676; reflection loop 102; reflected value 241; sweep scale 129;
// both scales 129; coefficient local 102; displacement scale 129; snapshot plus loop 676;
// shared tangent 190; shared start 102; both shared differences 102. Original body retained.
// Earlier: retail copies dot for perp.i/j and multiplies perp.k in place, ours
// copies the normal components. On the velocity-pointer form with the position built first
// and the products interleaved (185): velocity pointer before normal 187, normal pointer
// after velocity 189, keep after the products 190 (1537 bytes, frame 0x118); interleaved
// products on this body 209 / 211.
// Round 410: Shared full-vector response assignment, with shared projection, shared tangent, and
// both producers 191/191/191/191. Separate placement inline/noinline declarations with that
// consumer 285/191; alone 289/102. All restored; sweep/collision homes and projection spills
// remain.
// Round 293: Destructive normal-copy projection/velocity-copy tangent/both 265/283/332; scaled response 101 (one-count gain rejected); projection/response 264, tangent/response 278, all stages 337, all with direct velocity producer 285. Original vectors and complete body restored.
// Round 44: velocity read at each use 199; velocity pointer 194 (frame 0x118, sweep at +0x44); renamed
// perpendicular/tangent locals 102/102 (no code change); normal read as a union member 605, with the velocity pointer
// 601, interleaved 596. Grid of velocity copy/pointer/initialised copy, three dot-product text orders, sequential or
// per-component interleaved perpendicular/tangent, keep factor early/late, position after/before the tangent: best 102
// (this body), interleaved with the position first 124, pointer with the position first 125, the rest 194-237; the dot
// product's text order never changed the code. Retail homes tangent at +0x38 and perpendicular at +0xa4.
// Round 83: tangent/perpendicular/both declared before the sweep 102/102/102; scalar perpendicular
// 147; scalar tangent 113; both scalar 140; call-only velocity pointer 102; that pointer with a
// staged position 245. Original body restored.
// Round r4 (lane 17): velocity pointer (no copy) 194 (1541 bytes, frame 0x118): every stack home below the
// collision buffer then agrees with retail, which also homes perpendicular (perp.k spilled at +0xac) under the
// buffer, and keeps the normal in registers until the position stores, which it sinks after impact.index;
// tangent through the point-difference helper on that form 194; per-component perpendicular/tangent order 195;
// position assigned after impact.index on the pointer/copy forms 194/102 (stores already scheduled the same);
// a local copy of the normal for dot/perpendicular/position 279 (1590 bytes), with the velocity pointer 227 (1559).
// Round 105: position through the existing real_point3d_set 245; with the velocity pointer 188;
// velocity read at each use 189; pointer with interleaved perpendicular/tangent 185; the set nested
// as placement_set's position argument 185/188/245 (code identical to the separate statement).
// Retail loads the collision fields (and the call's last argument) above the particle stores; ours
// cannot, so the collision local may escape through 0x1697c0 in our build.
// Round 100 (lane 8, fast): dot3f(&velocity, normal) 102 and dot3f(normal, &velocity) 102 (same code); no velocity copy
// with dot3f on the particle velocity 200, with the dot in i/k/j text order 199, velocity operand first 199 (frame
// 0x118 each); the normal as a `vector3f const &` 102 (same code), with no copy 199; the placement's last argument read
// into a local before the position stores (diagnostic) 137. 0x1697c0's callees that receive the result are all LTCG
// bodies and none stores the pointer.
// Round 115: position through the existing vector3f_add_scaled 102 (same code); perpendicular through the
// existing vector3f_scale 102; both 102; with the velocity pointer 194 (frame 0x118: the perpendicular loses its
// home); with the velocity read at each use 199. Local names do not move the stack homes (compile-only frame
// listing unchanged for four renames); ours homes sweep, perpendicular, (cache, collision), tangent, retail
// tangent, sweep, (cache), perpendicular, (collision).
// Round 43 (one-file LTCG link of this file with the callee closure and the inlining ballast object, equal to
// the full listing, 74 there): the collision pointer does reach a non-LTCG body (0x244980 stores it in its
// ray-cast callback and hands that to the Havok cast at 0x2df720), but retail's Havok is the same, so that
// does not separate the builds. On the velocity pointer form (harness 183, frame 0x118): keep computed after
// the tangent 187; tangent declared before perpendicular 183; the impact declared at the block's top 183;
// perpendicular and tangent interleaved per component 183, with keep late 187 (all at least 185 here).
// Round 116 (lane 6, fast, LTCG build): four rename sets of perpendicular/tangent/sweep (normal/tangent
// velocity, bounce/slide, travel, along/motion/rebound) 102 each (homes unmoved, so the same-size name order
// does not apply here); tangent, tangent and perpendicular, tangent at the top with perpendicular after the
// cache 102 each; velocity read at each use with the perpendicular/tangent rows interleaved i, i, j, k, j, k
// 200 (frame changes, +0x2); the copy form with that interleave 211. Retail keeps perp.i/j, tangent.k and
// keep in xmm5/6/7/3 across the placement call (its LTCG callee leaves them) and spills only tangent.i/j and
// perp.k.
// Round 40 (lane 11, fast): retail stores the collision record's +0x24 NONE word before the start point's
// x/z stores; `collision.value.unknown24 = NONE;` ahead of `start.x -= displacement.i;` gives that order
// 100 (two-point gain, not kept), ahead of the displacement 134. On that order: the velocity read from the
// particle at each use 197 (frame 0x118), with the position stores after impact.index 197; the position
// stores after impact.index alone 100 (same code); a `vector3f *velocity = &particle->velocity` pointer
// (also passed to the placement and used for the final stores) 193 (frame 0x118; the dot's k term and
// `lea esi` then match retail, but the i product keeps the normal as its destination where retail loads
// velocity.i, and the perpendicular gets no home).
// Round 64 (lane 12; one-link LTCG env of this file with its stand-in callers and depth-10 closure, equal to
// the full listing; env positional/aligned 74/84 for this body): retail loads every velocity component twice (dot,
// then tangent) and the placement's last argument before the position stores. New: the dot read straight from
// the particle with a velocity pointer for the tangent 187/108; the velocity copy's three stores in the five
// other orders 76/88, 73/80, 73/80, 76/88, 76/86 (ikj, jik, jki, kij, kji); the perpendicular's 76/84, 76/82,
// 76/85, 76/85, 76/82; the tangent's 74/84 each; a non-escaping stand-in for 0x1697c0 (diagnostic) gives a
// 0x10c frame, so the collision record escapes in retail as in ours and the early argument read is not
// escape-driven. Re-measured in the env only (listed above): the velocity pointer, with dot3f, with
// vector3f_scale 183/102 each.
// Round 67 (lane 12, same env; positional/aligned): the tangent through the existing vector3f_assign 74/84 (same
// code); with the perpendicular through vector3f_scale 76/87; the final velocity through vector3f_assign 175/77
// (1545 bytes); the velocity pointer with perpendicular/tangent/final setters, with dot3f, or with only the final
// setter 184/103 each (1541 bytes, frame 0x118: perpendicular still gets no home); the pointer declared at the
// loop top and used for the displacement too 279/201 (1567 bytes).
// Round 36 (lane 13, fast): retail's homes follow its spills (tangent.i/j spilled twice each sit low at +0x38,
// perp.k once at +0xa4 under the collision); it holds the three position sums in xmm1/xmm4/xmm2 until after
// impact.index, so only perp.i/j, tangent.k and keep cross the call. On the velocity pointer form (194): dot3f
// 194; dot3f with the perpendicular through vector3f_scale 194; dot3f(normal, velocity) with it 194 (all the
// same code: helpers don't move the dot * normal operand order, ours keeps the normal as the destination);
// tangent written as `velocity - dot * normal` 207 (1547 bytes); on the copy form 242 (1558 bytes).
// Then 45 random dependency-respecting orders of the reflection block's 15 statements (keep, copy, dot,
// perpendicular, tangent, position, impact.index) and of the four updates after the call, a third of them on
// the pointer form, in a one-file LTCG link equal to the full build: none below this body (link positional
// 74, aligned 84; the next best 76/100 and 91/93, sizes 1543-1555).
// Round 60 (lane 16, fast): retail reads each velocity component twice from the particle (dot, then tangent)
// and keeps keep/perp.i/perp.j/tangent.k in xmm3/5/6/7 across the placement call (tangent.i/j and perp.k
// in memory); ours keeps five values in registers. The velocity pointer form 195 (frame 0x118); with the
// impact declared and its index stored before the position stores 195; with perpendicular/tangent in retail's
// computation order (perp.i, tangent.i, perp.j, perp.k, tangent.j, tangent.k) 196; on the copy form the
// collision word stored before the start stores plus the impact before the position 100 (two-point gain,
// not kept); the copy form in retail's computation order 211; keep computed after impact.index 197 (1536 bytes).
// Round 53 (lane 10, fast): the reflection block is 14 bytes longer than retail's (0x367..0x466 against
// 0x367..0x458); ours stores position.x before the normal's j/k reads, so it reloads them, where retail holds
// the normal in xmm1/4/2 and stores the three position sums together. Position into a local point copied out
// 286 (1594 bytes); the point copied from the collision and offset in place 335 (1618); the velocity pointer
// with the local point 232 (1560); the sums in three locals stored after 245 (1570), with the velocity pointer
// 189 (1536); the velocity pointer with real_point3d_set 188 (1536), with impact.index stored before it 188,
// with perpendicular/tangent interleaved per component 179 (1537 bytes, retail's length: normal held in
// registers, tangent.i/j spilled at +0x38/+0x3c as retail, but frame 0x118: ours keeps perp.k in xmm7 and
// spills tangent.k where retail spills perp.k at +0xac, because ours multiplies normal * dot, copying the
// normal, where retail multiplies dot * normal and reuses dot's register for perp.k); on that 179 form the
// dot or the perpendicular products in the other text order 179/179 (same code), the dot read from the
// particle fields 189, keep computed after the velocity pointer 188; the normal as a union member read
// directly 605 (h0, copy form), 651 (on the 179 form).
// Round 43 (lane 14, fast): collision record declared in the loop block 243 (1570 bytes), at the countdown block's
// top 243; velocity pointer 195; pointer plus loop-block collision 184 (1536 bytes, frame 0x118: tangent +0x38, sweep
// +0x44, cache +0x50, collision +0xa4 as retail, no perpendicular home, j/material/next slots rotated); that with
// retail's computation order 170 (1547), with rows i, i, j, j, k, k 179 (1537 bytes); on the last: velocity pointer
// before normal 191, keep before normal 179, both 190, normal before the coefficient loop 179, `normal->x * dot`
// 179, `keep * field` 179, keep at each use 120 (1525, keep recomputed after the call). Ours keeps the normal as the
// destination of every `dot * normal` product, so tangent.k spills where retail multiplies dot in place, spills perp.k
// (+0xac) and keeps tangent.k (that spill is what gives retail its perpendicular home and the 0x124 frame).
// Round 65 (lane 16, fast): velocity pointer with the position through the existing real_point3d_set (the three
// sums held until the stores, as retail) 189 (1536 bytes, frame 0x118; velocity read twice through `lea esi` as
// retail); final stores direct to the particle 188 (j/k stores then [ebp+0x2c]/[ebp+0x30] as retail); on that
// dot3f 188, impact first 188, tangent declared first 188, perpendicular through vector3f_scale 188; the
// perpendicular/tangent pairs interleaved per component 179 (1537 bytes; tangent.i/j spill to retail's +0x38/+0x3c
// and the sweep sits at retail's +0x44, but ours spills tangent.k where retail spills perp.k, so the perpendicular
// gets no home); on that dot3f/impact first/dot declared first/normal-first products 179 each, twelve dot term
// orders 179 each (identical code), pair orders ikj/jik/jki/kij/kji 181/183/191/183/189; the normal through a
// named header field 179 (identical), read as a direct field 651 (1749 bytes). Retail multiplies the perpendicular
// with the dot as destination (dot * n), ours copies the normal (n * dot). Retail's six-statement order (perp.i,
// tangent.i, perp.j, perp.k, tangent.j, tangent.k) on that pointer form 185 (1547 bytes; frame 0x124 and the
// collision at +0xb0 as retail, but perp.j spills to +0x3c, tangent.j to +0xa8 and perp.k to +0x40).
// Round 30 (lane 2, fast): retail loads every normal/point component and the placement's last argument
// above the position stores and reuses the dot's normal registers for the position; ours reloads the normal
// after each position store, so our particle stores may alias the collision record. The particle's +2 word read
// as a struct field (identifier/flags words) in place of the flags pointer 99 (the flags test after the call
// then hoists above the velocity stores as retail; three-point gain, not kept); on that body the impact declared
// at the hit block's top 99, the velocity pointer 196. Position stores before the dot 116 (frame 0x118); a
// position local stored after impact.index 286 (1594 bytes); a normal copy with real_point3d_set after
// impact.index 269; the normal as a union member 605.
// Round 126 (lane 5, fast; 0x2ba3e0 and 0x2b8da0 match throughout): perpendicular and tangent declared at
// function scope 102; the impact at function scope 102; the impact declared and its index stored right after
// the normal pointer 102 (all the same code); the sweep at function scope 110; the collision word stored
// before the start stores with perpendicular/tangent at function scope 100, with the early impact 100 (two
// points, not kept); the velocity pointer form re-measured 194 (1541 bytes), with the dot through a
// forceinline pointer helper 194 (identical: the helper's loads still merge, so the twice-read velocity.i of
// retail is not an inline-boundary effect).
// Round 194 (fast): the normal's three components read into named locals at the block's top with the
// velocity pointer and the position through real_point3d_set 179 (1537 bytes: retail's length, its dot
// product and its normal registers xmm1/xmm4/xmm2 held through the position; tangent.i/j spilled at +0x38/+0x3c
// as retail, but tangent.k spills where retail spills perp.k, so perpendicular gets no home and the frame
// is 0x118; perp = n * dot copies the normal where retail copies dot; the position stores go through
// the pointer, [ebx+4]/[ebx+8], where retail stores y/z through the particle); the same with the set
// nested as placement_set's argument 179; with plain position stores 223 (1541); with the velocity copy
// plain/set/nested 237/245/245; the velocity pointer with set or nested and no normal locals 188/188 (1536).
// On the 179 form: perpendicular/tangent per component 182, in retail's computation order 191, tangent
// declared first 179, tangent.k first 179, the final rows through the velocity pointer 180, the +0x34
// scale before the rows 187.
// Round 55 (lane 10, fast): the particle struct typed (flags word at +2, reals at +8 and +0x34, read as
// fields with no flags pointer) 99 (the flags test after the call then hoists as retail); that with the
// collision word stored before the start stores 97 (five points, not kept); on that typed body: the
// velocity pointer with real_point3d_set and perpendicular/tangent interleaved 195 (1539 bytes), in retail's
// computation order (perp.i, tangent.i, perp.j, perp.k, tangent.j, tangent.k) 182; the velocity pointer
// alone 194; the velocity read at each use 198; real_point3d_set alone 242 (1570 bytes). On the untyped
// body: the 179 form in retail's computation order 185 (1547 bytes, frame 0x124 again).
// Round 441: actual shared collision normal member, plus native flags/kind/fraction
// subsets 102/99/102/99; those four with the existing full response setter 191 each.
// Three-point reductions rejected. Original particle type, shared collision header and body
// restored; reflection spill ownership, sweep/collision homes and normal reloads remain.
// Round 310: Complete dot-product expression parts in all six orders 103 each; keep at the
// projection boundary 103; that with native velocity capture 219. Original expression, factor
// lifetime, velocity snapshot and complete body restored; sweep/collision homes and reflection
// spills remain.
// Round 254: Native complete collision record without byte-storage union; velocity pointer,
// complete position setter and paired projection/tangent combinations
// 102/209/245/224/194/195/188/179. Original union, shared result extent and full body restored;
// sweep/collision homes and projection spills remain.
// Round 75 (m3 lane 9, fast): MAIN LEAD, not kept because a value written out at each use needs a match: retail has no `dot` local. Writing the dot expression out in each of the three
// perpendicular products (it becomes a compiler temp, numbered after the normal's) copies dot and multiplies perp.k in place as retail, so perp.k spills, frame 0x124 and every home agree:
// with normal locals, the velocity pointer, velocity reads through it and the set: 64 (1537, aligned 12); with the particle's flags word and the reals at +8 and +0x34 as fields 47 (aligned 11);
// with the collision word stored before the start stores 44 (aligned 10); with named position sums, nested in the call 44 (aligned 7), plain stores 44 (aligned 8). Left at 44: retail loads v.i
// before n.k/n.i, loads the placement's last argument at the block's top and stores the position just before the call, and computes the x sum first. On that form: normal locals in six orders
// 44 (aligned 8-15), sums in six orders 44 (8-9), keep after velocity/perpendicular/tangent/sums/impact 44/61/44/200/222; last argument named `long` 118-131 (movsx), `short` at eight positions or
// widths 59-61 (the load and the position stores land as retail, but in EAX where retail has EDX, and eax/edx rotate in later blocks); normal through its pointer 57 (1538); normal as a direct
// field 39-44 (aligned 16-20, twelve written term orders); a one-use velocity.i local 162-170; last sum read in the store 44; plain position expressions 237 (1554), typed 238; by-value dot
// through vector3f_scale 187-198 (frame 0x118); dot3f written three times through the pointer 172 (1540); tangent after the sums 230; tangent reads through the particle 81.
// With a `dot` local: helper grid (dot text/dot3f, perpendicular text/vector3f_scale, tangent text/point difference, position text/set/add-scaled) 188-194; normal locals 179, typed 188; staged
// dot 186/185/179; `perp = dot; perp *= n` 187; `dot *= n.k` last 179; all perps set to dot then scaled 179; normal copied by fields 181; normal k,i,j 180; dot declared first 179; interleaved 182.
// AC475: Canonical repeated mode-two truth bool/byte/short/word, original sentinel
// 273/273/269/269; sentinel before start stores 271/271/269/269.
// Original raw mode mask, sentinel order, reflection inputs and complete body restored.
// Round 158 (m3 lane 4, fast): on round 75's form (dot written at each product, normal locals, velocity pointer, typed flags/+8/+0x34,
// collision word before the start stores): setter statement 50 (1537, aligned 18), nested 50; named sums with plain stores after the impact
// index 50 (y/z stores as retail, [ebp+0x20]); the first final row through the particle 44 (aligned 16, flags test hoists as retail). What is left is
// one block: v.i first, the last argument above the stores, x sum first. Named last argument: `short` 59 (aligned 42), at the impact index 59,
// through a collision pointer 59, `word` 59, dword view 59, `dword` from `word` 129 (1542), inline helper's by-value parameter 59: all land the load and
// the stores as retail but in EAX, where the unnamed read gets EDX, and every later block rotates one step. Unused named read 44; const reference 44.
// Position through vector3f_add_scaled before/after the impact 116 (1548), with the named last argument 155; assignments in a comma argument 236
// (1554: the stores still precede the load); normal direct fields 60/54, with the named argument 82/76; impact at the block's top 50/65; helper
// taking the collision point 156 (1547). Next: an unnamed read that sits ahead of the stores.
// P289: Uniform scaled-response tangent/normal/both products, row-local then staged,
// staged and row-local complete differences: 103/103/102/103/103/102/102/102. Original complete response
// restored; sweep/collision homes and cross-placement projection spills remain.
// Round 141 (m3 lane 6, fast): final rows from tangent and perpendicular each scaled in place through
// vector3f_scale 101 (not kept, one point); tangent alone scaled in place 102; tangent scaled in place
// right after it is formed 202 (1555 bytes); displacement/sweep/start and the collision call in their own
// block with a bool result 102 (homes unmoved); `vector3f velocity = particle->velocity;` 223 (1556
// bytes), with both in-place scales 223. Original body restored.
// P292: Actual owning 16-bit flag record with contact/floor/stop bitfield subsets
// 1/2/4/3/5/6/7, then all with native three-bit countdown: 99 each, 1549/1537 bytes.
// NOT kept: only three points gained; all ten other same-file users unchanged.
// Original full type layout, raw flag observations, projection and complete body restored;
// sweep/collision homes and cross-placement tangent/perpendicular spills remain.
// Lane 17 r42 (fast; all match-only, body restored): round 75's form rebuilt (dot written at each product, normal
// locals, velocity pointer, typed flags/+8/+0x34, collision word before the start stores, position setter) with the
// j/k final rows through the pointer 60 (aligned 24), all three final rows through the particle 44 (aligned 18); named
// sums nested in the call 44 (aligned 14); a named `short` last argument read before the sums, named `surface_index` or
// `a_value` 61 each (1535 bytes: the load moves to the block's top but in EAX whatever the name, so same-size name order
// does not pick its register); that read with plain position stores after the impact index 234 (frame 0x12c).
// Round 149 (m3 lane 6, fast; all match-only, body restored; aligned, masked = registers and stack offsets ignored): round 75's form rebuilt (dot written at each product, normal locals,
// velocity pointer, typed flags/+8/+0x34, the three final rows through the particle). Named sums nested in the setter, with the collision word before the sweep: 84 (1537 bytes, aligned 18, masked 17), plain stores 84
// (20, 15); the word left before the call 47 (16, 15), unnamed sums 47 (20, 15), normal locals k/i/j 47 (24, 17), unnamed sums with the early word 84 (22, 17); the word right before the start
// stores (retail's slot, among the pushes) 44 (14, 13). A `short` last argument read after the sums and nested 61 (1535, 42, 11); plain stores 59 (1535, 42, masked 9), read before the sums 59, at the impact
// index 59: load above the stores but in EAX, later blocks rotate. Direct position stores (`position.x = ...` in place of named sums) 236 (1554, frame 0x12c), with the read before them 234 (1552), after them 236;
// read first with each sum stored after its statement 234. At 44 only one block is left: v.i load first, retail's `mov edx, [esp + 0xd4]` above the position stores (ours after them), the x sum first, `lea ebx` among the
// sums. Lead, BLOCKED-BY 0x1697c0 (its file is another lane's this round): ours keeps that load behind the stores through the particle, so check what the record pointer does in 0x1697c0's source for the caller's alias
// summary; 0x1697c0 itself is at 25, first +0x314. The 44 form leans on the dot written out three times, so it is match-only.
// M380: Displacement/sweep scalar, aggregate and immutable aggregate producers,
// all eight non-original pairs: 129 each at 1549 bytes. NOT kept: all regress;
// original interleaved travel products, reflection, collision extent and full body restored.
// M3 lane 4 r164: LEAD for 0x247950: retail builds placement_set's last argument in its stack slot there (`push ecx; mov eax, esp;
// mov word ptr [eax], 0`), so it is a by-value word-sized class with a constructor. The class (2 or 4 bytes) leaves this body at 102
// (same code) and takes 0x247950 from 356 to 351, 1643 to 1653 B against retail's 1652 (not kept: five points without a match).
// The position or the value declared last 102, but 0x2ba3e0 0 -> 6. Round 75's form rebuilt: normal locals in six orders 44 (aligned
// 8 for i,j,k; j,i,k; j,k,i; 15 for the others). On it: the class read into a local at the top, keep, velocity or perpendicular 208
// (1545 B, the class gets a stack home); a named short 59 (aligned 27: load and stores land as retail, EAX for EDX, later blocks
// rotate); the position set nested as the argument with named sums 44 (aligned 7), written out 44 (aligned 9), assignments in a
// comma argument 44 (aligned 8): the stores still precede the load; a plain collision record for the union with the class member or a
// short member 44 (aligned 8); the normal as direct record fields 44 (aligned 15), with no normal pointer 647 (1745 B).
// M380: Displacement/sweep scalar, aggregate and immutable aggregate producers,
// all eight non-original pairs: 129 each at 1549 bytes. NOT kept: all regress;
// original interleaved travel products, reflection, collision extent and full body restored.
// M3 lane 12 r91 (fast; masked with registers and stack offsets): retail's particle stores do not block reads of the collision record. With 0x1697c0's capture
// of the record cut (diagnostic, wrong values: no record to 0x244980 and none through 0x169510's recursion; either alone changes nothing) our build pushes the
// last argument first and stores the position last at retail's frame offsets, but entry registers swap: 380 (1540), velocity pointer 363 (1519, frame 0x118), round
// 75's form 384 (1527). Round 75's form rebuilt 44, masked 13 of 401, every register as retail. A nested setter or comma stores still run before a plain last
// argument; an inline getter as the last argument with the setter nested evaluates right to left, so the load lands first and the push precedes the stores as
// retail: 59 (1535, masked 11), with a setter taking the particle, so y and z store through it as retail, 59 (masked 9). Left there: EAX for retail's EDX, each
// later block rotating one step and a tail cross-jump that rotation undoes (the two missing bytes), the v.i load's place and the x sum first. Getter with a named
// value, by reference, through one or two pointer locals 59/59/59/59; a placement or record pointer local 59/59; sums in six orders with normal locals i,j,k or j,k,i
// 59 each, k,i,j 66; an inline reset of the impact 59, inside the first argument 63 (masked 11); comma stores with named sums and the getter 44 (masked 11, stores
// first), without named sums 236 (1554). By-value class for the last parameter: direct read with the setter 44 (masked 11, stores first, EDX), a getter returning it
// 212 (1549). LEAD for 0x247950: that class with a converting constructor takes it 356 -> 337 at retail's 1652 bytes (its file was held; not kept).
// Round 159 (m3 lane 6, fast; all match-only, body restored; 0x2ba3e0 and 0x2b8da0 match throughout; aligned counts from an
// instruction diff): round 75's form rebuilt with the position setter 44 (1537 bytes, aligned 18); with named sums and plain
// position stores after the impact index 44 (aligned 16: left are v.i loaded first, the last argument's load above the stores
// and the x sum first); on that: the last argument built by the value type's converting constructor from the record's word 44
// (aligned 16, same code); velocity.i named once ahead of the normal locals 170 (1542 bytes, aligned 33); the velocity pointer
// and keep declared ahead of the normal locals 41 (aligned 31). Retail hoists the record's word above the particle stores,
// which ours cannot while the record escapes: BLOCKED-BY 0x1697c0 (unmatched) and 0x169510 (contributor).
// Round 107 (m3 lane 9, fast; the file's other scores unchanged throughout): the particle record typed (identifier
// and flags words, reals at +8 and +0x34, no flags pointer) re-measured 99; with the final rows scaled in place
// through vector3f_scale 103; with dot3f 99; the perpendicular as a copy of the normal scaled by the in-file
// scale_particle_vector_2b 265 (1591 B); the final rows through scale_particle_vector_2b 101 (one point, not kept);
// both 264; the typed record with the perpendicular helper 265, with both helpers 264, with the rows helper 103; only
// the tangent through the helper 102, only the perpendicular 198 (1552 B). 0x1697c0's own 25 are dot-product operand
// orders and its result byte, not the record capture.
// MiniMax A (11-12, run 63): no new form, no lower score (102); the prologue and the loop match instruction for
// instruction, but retail's locals sit twelve bytes higher and its body is twelve bytes shorter, so its epilogue
// starts at +0x5f4 where ours starts at +0x600 and the loop's exit jump differs.
// MiniMax A (11-12, run 62): no new form, no lower score (102); the frame is 0x124 in both, but retail's sweep
// vector sits at +0x44 and its collision record at +0xb0 where ours keeps the sweep at +0x38 and the record at
// +0xa4, so every home from there up (and the twelve-byte length gap that follows) differs; that is the frame's
// allocation order, which the rules bar me from reshaping.
// MiniMax A (11-14): no new form, no lower score (102); retail's sweep vector and its collision record still sit twelve bytes higher in the frame than ours, and retail's dot product still adds its three terms in another order than ours; the permuter (5 tries, 311 s) found nothing below the baseline.
// MiniMax S (11-14): no new form, no lower score (102): retail's sweep vector and its collision record still sit twelve bytes higher in the frame than ours, a twelve-byte allocation-order difference, and retail's dot product still adds its three terms in another order than ours.
// M3 lane 9 r132 (fast with 0x2ba3e0, 0x2b8da0, 0x2b8e10, all MATCH; control 102): round 75's base rebuilt without
// the typed fields (normal locals, velocity pointer, position setter, the dot written at each product) 64 (1537
// bytes, re-measured); on it the dot computed once: a named local 187 (1533 bytes), a `real const &` bound to the
// expression 179 (1537 bytes), a `real const` local from the existing dot3f 179, a `real const &` bound to dot3f's
// result 179. In all four the three products come first with a copy of the normal component as the destination
// (retail copies the dot, interleaves the tangent rows and multiplies the k row in place), so the perpendicular gets
// no home and the frame is 0x118: a reference-bound temporary behaves as a named local here. Body unchanged.
// DH397: Existing i/k/j dot with velocity snapshot, field pointer or direct field, using grouped rows, interleaved rows or the scale helper 103/211/103/194/195/194/200/201.
// NOT kept: The snapshot with grouped rows or the scale helper scores 103 at the original frame and length. The field forms change the frame and regress. None recovers the retail sweep, collision and reflection spill homes. The original body is restored.
// M3 lane 7 r179 (fast with 0x2ba3e0, 0x2b8da0 and 0x2b8e10, all MATCH each time; control 102). On the coordinator's lead (a
// once-computed dot that keeps the written-out form's code): round 75's base rebuilt (normal locals, velocity pointer, position
// setter, the dot written at each of the three products) 64 at 1537 bytes (aligned with addresses masked 14); on it the dot
// computed once: a named real from the existing dot3f 180; a function-scope real assigned in the block 189 (1533 bytes); a real
// declared ahead of the normal locals and assigned after them 189; the dot held in perpendicular.i with j and k from it and i
// scaled last 193; the named real renamed to sort after or before the normal locals (`speed_along_normal`, `a_dot`) 189 each
// (the same code: names do not order the product's operands). Every once-computed form multiplies a copy of the normal by the
// dot (frame 0x118, first difference +0x2); only the compiler's own temporary for the repeated expression is copied and scaled
// in place as retail does. Body unchanged.
// M3 lane 7 r184 (fast; control 102, aligned 60, masked 22): the projection as an inline split helper (dot written
// v.j*n.j + n.k*v.k + v.i*n.i, the along part as the normal times the dot, the across part as the velocity minus it)
// called on the particle's velocity 109 (1539 B, frame 0x118, aligned 79), with the across part behind an
// `if (across)` 109 (same code); called on the velocity copy 101 (1548 B, frame 0x124, aligned 60); on that the across
// part through vector3d_from_points3d 102, the along part through vector3f_scale 102, both 101; 1..7 dead locals
// (diagnostic) on this body 102-103 and on the copy-helper form 101-102: the homes do not move.
// M3 lane 2 r102 (fast; control 102). Reading: with any named dot ours copies each normal component and multiplies it by
// the dot (three copies, the dot kept to the end); retail copies the dot for perp.i/j and multiplies it in place for
// perp.k, which is what the compiler does only for its own temporary of a repeated expression. On the current body: the
// velocity pointer, the position setter and the dot written in each product 75 (1536 B; lead only, as before); the
// same with the dot named once 188 (frame 0x118); that with one to seven dead initialised locals 188/186/186/186/188/189/
// 189 (diagnostic: the dot's first term turns to retail's side, the products do not); the products written normal first
// 188 (same code); the normal components in named locals declared ahead of the named dot 190. Body unchanged.
// M3 lane 3 r263 (fast; base 102). LEAD: an early-evaluated value argument. On round 75's 44 form (re-measured 44 now that
// 0x1697c0 matches, so its match did not lift the block), passing the value through an inline accessor that returns the value
// type by value, or as an explicit temporary `c_placement_value(*(c_placement_value const *)&...)`, moves its load to the
// block's top and the position stores after impact.index, as retail; with the value type two bytes the load is a word into a
// temporary (accessor 211, temporary 207); with a second short member (four bytes, made up) the load is retail's dword:
// accessor 114 (1539 B), temporary 59 (1535 B, masked 46), but in EAX where retail has EDX, so every later block rotates one
// step (round 158's named short did the same). Two probe copies between dummy globals ahead of the block leave the value in
// EAX (the probe takes EDX). On the accessor form: direct position stores before/after the index 241/241 (frame changes),
// named sums 116, the setter as its own statement 165, `keep * field` 114 (same code). On lane 3 r194's 179 form: `real dot;`
// declared ahead of the normal locals 179, the dot bound to vector3f_scale's scale 179 (same code: the dot * normal operand
// sides follow neither); 1..7 dead locals 179/179/181/181/190/189/179; on the body 102/102/103/103/103/102/102.
// M3 lane 11 r120 (fast with 0x2ba3e0 and 0x2b8da0, both MATCH; control 102): on the velocity pointer with the position
// setter, the dot written at each product re-measured 75 (1536 B, aligned 24; with plain position stores 121 at 1549 B); dot
// once: a named real 188 (1536 B, frame 0x118), from dot3f either operand order 188, with the perpendicular through the
// existing vector3f_scale 188, as vector3f_scale's argument (dot3f or the written-out sum, no named dot) 188 each; with
// plain position stores 194 (1541 B). Diagnostic (reverted): K initialised dead locals at the top of the named-dot form, K
// = 1..6, 8, 10, 12, 16, 20, 24, 28, 186 to 189 each: the copied-and-scaled normal is not a symbol-count effect.
// M3 lane 14 r118 (fast with 0x2ba3e0, 0x2b8e10 and 0x246cd0; aligned 84): the velocity copied as one aggregate
// (`vector3f velocity = particle->velocity;`) 223 (1556 B, first difference +0x48, aligned 136), with the dot through
// dot3f 223; the final rows written coefficient-first 102 (same code); the tangent after the position stores 102 (same
// code); the tangent as a copy of the velocity minus the perpendicular in place 283 (1598 B). Retail reads v.j/v.k from
// memory in both the dot and the tangent and loads v.i twice, spilling tangent.i/j to the 12 bytes below the sweep.
// M3 lane 15 r106 (fast with the file's ten other functions, all unchanged): the velocity copy as one aggregate initialiser
// 223 (1556 B); displacement/sweep and perpendicular/tangent each in one declaration 102 (same code); the final rows as
// `keep * tangent - coefficients[1] * perpendicular` 102 (same code); perpendicular and tangent interleaved per component
// 209 (1550 B, frame changes); no velocity copy, the particle's velocity field read at each use 199 (1543 B). Homes on the
// base: ours sweep +0x38, perpendicular +0x44, collision +0xa4, tangent +0x100; retail tangent +0x38 (i, j spilled), sweep
// +0x44, perpendicular +0xa4 (k spilled), collision +0xb0. All restored.
// M3 lane 1 r130 (fast with 0x2ba3e0 and 0x2b8da0, both MATCH each time; control 102, aligned 60/60 instructions unmatched
// ours/retail, masked 22/22; body unchanged, all forms match-only). Reading: retail loads velocity.i twice from [ebp + 0x28]
// (the second is a reload of the dot's destroyed first term, not another access path), reads j and k through the velocity
// pointer in the dot and in the tangent rows, and multiplies the dot's copy by each normal component. On the velocity
// pointer with normal locals, the dot written at each product, named position sums and plain stores after the impact
// index: 81 (1535 B, aligned 22/22); tangent rows interleaved with the perpendicular rows 76; the dot's first term read
// as particle->velocity.i with the tangent's through the pointer 61 (1537 B, first difference +0x2e7, aligned 23/23:
// retail's two velocity.i loads), interleaved 60; the tangent's first term direct instead 81, interleaved 76; both direct
// 174 (1541 B), interleaved 173. Without the normal locals (normal->i at each use): 77 (1538 B, aligned 20/20),
// interleaved 79, with the position sums unnamed before or after the impact index 123 each (1550 B). Through existing
// helpers: the perpendicular by vector3f_scale with the written-out dot as its scale 188 (frame 0x118), with dot3f as its
// scale 189, the tangent by vector3d_from_points3d as well 189; `dot3f(velocity, normal) * normal->i` at each row 172
// (1540 B, but aligned 18/17, the closest block: the i term is then the normal's copy times memory and the j term the
// loaded one, where retail has them the other way), with normal locals 176; the dot in dot3f's i, j, k order with the
// first term direct 176 (tangent direct) and 77 (tangent through the pointer); dot3f at each row with the tangent's first
// term direct 172; dot3f(&particle->velocity, normal) with no pointer local 269 (1597 B). A compile-only build of this
// file does not reproduce the block (the particle takes another register and nothing survives the placement call in
// XMM), so forms here need the real build. Left on the 61 form: the normal components' registers (retail i XMM1, k XMM2,
// j XMM4, loaded as needed), the position sums' order with `lea ebx` among them, the value argument's load at the block
// top, and the flags test ahead of the final rows.
// AC597: Typed placement output; surface construction at call, construction before position, and copy
// before position; typed output with call construction or early copy; initialization before position
// with call or early construction: 102/102/242/242/102/242/102/242.
// M3 lane 12 r155 (fast; control 102): the dot through the existing basis_dot_xzy (i, then k, then j, retail's order)
// on the velocity copy 103 (same length); on a `vector3f const *velocity = &particle->velocity` pointer (tangent read
// through it) 194 (1541 B); with the position through real_point3d_set 188 (1536 B); on the copy with the setter 245 (1570 B);
// the perpendicular through the existing vector3f_scale with the dot as its argument (no named dot): basis_dot_xzy on the
// pointer 108 (1538 B, frame 0x118: the perpendicular loses its home), with the setter 188 (dot3f the same 188), on the
// copy 103. All restored.
// Miss guard, distant-hit guard and both guards score 231/196/225. Miss-first chains with
// the positive or negative distance test score 231/225. A saved hit with a joined failure
// store at the tail or before the response scores 141/141. Both guards with a query-local
// hit record score 274. NOT kept: sweep and collision homes remain displaced and scores rise.
// Sweep and collision homes still sit twelve bytes below retail. Complete surface offset through
// scale with separate stores 217, with vector addition 220; aggregate offset and point setter 279;
// early complete offset 261; scale offset and point setter 279. Sweep workspace reused for tangent
// 243 or perpendicular 261; displacement workspace reused for perpendicular 102.
// NOT kept: the contact-offset and sweep reuse forms raise the score. The displacement reuse ties.
// M3 lane 2 r116 (fast with 0x2ba3e0 and 0x2b8da0, both MATCH; control 102): perpendicular and tangent declared at the
// countdown block's top beside displacement and sweep 102 (same code); displacement and sweep declared at the function's
// top beside the cache 110; keep computed just ahead of the final rows 138 (1534 B, frame changes); the velocity copy as
// three scalar reals 102 (same code); the final rows as a plain component loop 102 (unrolled, same code). Ours still
// spills perp.j (+0x48) and tangent.i (+0x100), retail tangent.i/j (+0x38/+0x3c) and perp.k (+0xac).
// M3 lane 13 r128 (screened with 0x2ba3e0 and 0x2b8da0, both MATCH; control 102): the dot as `real const` 102; the velocity
// copy ahead of the normal pointer and keep 102; the perpendicular as a three-term aggregate initialiser 102 (all the
// same code); the +0x34 scale ahead of the three final rows 103; the tangent through the existing vector3d_from_points3d
// (perpendicular to velocity) 102.
// One vector for the displacement and sweep, seeded from the scaled
// components or with the shared scaler. Back up and extend per coordinate
// 247/247. Back up then extend by component stores, the in-place particle
// scaler or the point setter and shared scaler 246/246 in all three forms.
// NOT kept: all reach 1541 bytes but leave the sweep and hit record displaced.
// M3 lane 2 r121 (fast with 0x2ba3e0, 0x2b8da0, 0x2b8e10, all MATCH unless noted; control 102, aligned/masked 60/43).
// Round 75's form rebuilt 44 (1537 B, aligned/masked 9/8); on it the value as an explicit temporary of a four-byte value
// type 59 (1535 B, 30/9): its load is early but in EAX and every later scratch register is one rotation step off, so that
// temporary is not a rotating scratch value, where retail's EDX is one. Reading: retail's block is what main's plain
// body gives when the collision record does not count as captured. Diagnostics on main's body, all restored: the
// collision query 0x1697c0 handing a scratch record to both callees that take one (0x244980 and 0x169510) 380 (1540 B:
// frame homes at retail's offsets, the value pushed ahead of the position stores, x stored through the position pointer
// and y, z through the particle, as retail); only the 0x244980 call cut 102, only the 0x169510 call cut 102 (same code
// each); with the 0x169510 call cut, 0x244980's ray-cast callback given no record 380, the callback not handed to the
// cast 374; with the 0x244980 call cut, 0x169510's call to itself given no record 380, its transform helper given none
// 102, its record as a reference parameter 102 (0x169510 still MATCH); a never-taken call from 0x244980 back to the
// particle dispatcher, so that this function and the query sit on one call cycle, 104. So in this build the record is
// captured through exactly two statements: 0x244980 storing the record pointer in the callback it hands to the cast, and
// 0x169510 passing the record to itself. A compile-only build of this file orders the position stores first too, so an
// unknown callee is the pessimistic case. Retail's 0x169510 also pushes its own record parameter at the recursive call,
// so what frees retail's block is still open. BLOCKED-BY 0x169510 (a contributor's) and 0x244980.
// M3 lane 16 r162 (fast with 0x2ba3e0 and 0x2b8da0, both MATCH; control 102). LEAD 42 (1537 B, first difference +0x2e7,
// aligned 26; match-only; build/r162/lead-0x2b9060-42.patch in m3-lane16's worktree): lane 1 r130's 61 form rebuilt from
// its note (velocity pointer, normal components in locals, the dot written at each product with its first term read as
// particle->velocity.i, named position sums stored after impact.index), then (a) the normal locals declared k before j
// (orders kji/kij/ikj 59, ijk/jik/jki 61: n.k takes retail's XMM2), (b) the final rows stored as `particle->velocity.x =`
// (59, aligned 32 -> 28: retail's [ebp + 0x2c] stores and the hoisted 0x34 product), (c) the flags word read at each of
// its 14 uses as `*(word *)((byte *)particle + 2)` with no `flags` pointer (42: the `test byte ptr [ebp + 2], 2` then
// hoists above the rows as retail; a pointer local blocks it). (c) alone on this body 99. Left on 42: the dot's
// association (ours (j + k) + i, retail (i + k) + j), the value argument's load at the block top with the position
// stores after impact.index, one `mov word ptr [esp + 0xec], bx` slot earlier in the collision setup. Diagnostics:
// the five other dot term orders and both operand orders 61 each (same code); 1..8 dead initialised longs ahead of the
// normal pointer 42/42/42/47/47/47/47/47 (from 4 on the i term goes first); with the normal locals declared j, k, i and
// 4 dead longs 47 at aligned 18: retail's whole dot/perpendicular/tangent block (only the load order of v.i, the value
// load and the position sums' order differ; build/r162/diag-0x2b9060-47-retail-dot.patch); other declaration orders
// with 4 dead longs 44/42/44/42; `real x, y, z;` and/or `vector3f perpendicular, tangent;` declared at the block top
// in place of the dead longs 44/44/44 (k, i, j: 42); keep/velocity/normal declaration orders 59 each; the value
// argument copied into a local at the block top 210 (on the 47 diagnostic) / 218 (a word load, as lane 3 r263 found).
// Later, LEAD 39 (1537 B, first difference +0x36a, aligned 24; build/r162/lead-0x2b9060-39.patch): on 42,
// `collision.value.unknown24 = NONE;` ahead of `start.x -= displacement.i;` (the collision setup's word store then
// schedules as retail's); the same store ahead of the displacement block 79, after the first sweep row 75, after the
// second displacement row 74. On 39 with the normal locals j, k, i and 4 dead longs (diagnostic) 44, aligned 16: only
// v.i's load order, the value argument's load at the block top and the position stores after impact.index left. The
// value copied into a local ahead of the block: with the word-sized value type 208 (1545 B, word load into a temporary);
// with a made-up second short member (four bytes) 59 (1535 B): the dword load and the position stores then sit where
// retail has them, but the value takes EAX for retail's EDX, later scratch registers rotate one step and the miss arm's
// flag store tail-merges with the countdown arm's (two bytes short); that copy moved after the velocity pointer, among
// the normal locals, ahead of the perpendicular or of impact 59 each (same code), ahead of the coefficient loop 250.
// M3 lane 16 r166 (fast with 0x2ba3e0 and 0x2b8da0, both MATCH each run; control 102; round 162's lead re-measured 39 at
// 1537 B, aligned 24 by this round's counter; everything below is on that lead and match-only). Retail stores x through
// the position pointer (`movss [ebx], xmm1`) and y, z through the particle, the code of the existing real_point3d_set
// given `&particle->position`: that setter nested as the call's third argument 39 (aligned 23), with the sums written
// in its arguments 40, with the impact index set ahead of the sums 39, as its own statement 39, its result named 39
// (same code each: the three stores still run ahead of the value's load and all go through the pointer register).
// The value type with a second short (four bytes; retail copies a dword) passed directly 39 (same code); copied into
// a local at the block top, after the normal pointer or after `keep` 70 each (1535 B, aligned 52: the dword load and
// the stores then sit where retail has them, but the copy takes EAX for retail's EDX and every later scratch register
// is one step off, as rounds 162 and lane 3 r263 found); the two-byte type copied there 214. An inline tail helper
// taking the value by value (index store, setter, placement call; eight parameters) 68 (aligned 54, the value in EAX
// again), with the value as its first parameter 68, with the normal locals declared j, k, i 66; a five-parameter helper
// with the setter nested at its call 39 (same code as the nested setter), with j, k, i 42. Reading: with the value
// passed directly its load is retail's EDX (the scratch rotation is in step) but late; any earlier copy is a named
// value that takes EAX. Retail's early EDX load is an argument's own load made before the position stores. Body unchanged.
// M3 lane 8 r213 (H2M_FAST with 0x2ba3e0/0x2b8da0, both MATCH; control 102): the velocity copy as one aggregate
// assignment 223 (1556 B); impact.index set ahead of the position stores 102 (same code); `collision.value.unknown24 =
// NONE;` ahead of the displacement block 134; the tangent rows after the position stores 102 (same code); the tangent rows
// interleaved with the perpendicular rows 209 (1550 B, frame moves). The record's capture (0x244980's callback field, which
// reaches the cast through 0x2df720 and 0x301800's virtual callback, and 0x169510's self call) still decides the block.
// Component walks for velocity capture, perpendicular, tangent or contact position 605/605/605/600;
// perpendicular and tangent in separate or paired walks 599/591; paired with indexed velocity
// capture, and also indexed contact publication 600/595.
// NOT kept: The closest component walk pairs the projection and tangent at 591 and 1715 bytes.
// The first mismatch moves into the prologue at +0xc.
// M3 lane 2 r129 (h2m fast with 0x2ba3e0, 0x2b8da0 and 0x2b8e10, all MATCH; control 102): the displacement scoped in its own
// block inside the countdown arm 102 (same code); the final rows written `keep * tangent - coefficients[1] * perpendicular`
// 102 (same code); both coefficient loops through one forceinline helper taking the remaining mask by pointer 103 (the
// matched sibling 0x2ba100 writes its loop out); `collision.value.unknown24 = NONE;` ahead of the three start rows on this
// body 100 (-2); the countdown as a long 247 (1538 B). BLOCKED-BY 0x169510 and 0x244980 (the record's capture), as above.
// M3 lane 8 r217 (h2m fast with 0x2ba3e0, 0x2b8da0, 0x2b8e10, all MATCH; control 102). Match-only forms on lane 16 r162's lead,
// re-measured 39 at 1537 B: the dot through the existing basis_dot_xzy at each product (retail's i, k, j term order) 54 (1538 B,
// first difference back at +0xfe); with &particle->velocity as its argument 260 (1593 B); with the normal locals i, j, k or j, k, i
// 54/54; with the tangent's first term read through the particle 54; the position through real_point3d_set nested in the call 39
// (same code). Left on 39: the dot's first term (ours n.j*v.j, retail v.i*n.i) and the value argument's early EDX load,
// BLOCKED-BY 0x169510 and 0x244980 as above. Body unchanged.
// M3 lane 8 r219 (h2m fast with 0x2ba3e0, 0x2b8da0, 0x2b8e10, all MATCH; control 102): retail's dot term order (i, k, j) is the
// existing basis_dot_xzy's: through it on main's copy 103 (the `+=` order); on `&particle->velocity` with the copy kept for the
// tangent 201 (1557 B); no copy, the tangent from the particle 200 (1543 B); a velocity pointer for the helper and the tangent
// 194 (1541 B); no copy, the tangent through the existing vector3d_from_points3d 198 (1543 B). Retail reads v.i twice from the
// particle and v.j, v.k through a pointer to the velocity. Body unchanged.
// Back up the sweep origin with the shared point difference or point setter.
// direct particle position 254/254, position snapshot 102/103.
// With the shared sweep scale, direct 256/256 and snapshot 129/130.
// Frame stays 0x124 and the sweep/collision slots remain displaced.
// M3 lane 3 r297 (H2M_FAST with 0x2ba3e0 and 0x2b8da0, both MATCH unless noted; control 102, aligned [exact, stack masked,
// registers masked] 84/69/40; body unchanged). The velocity through a pointer with the dot named once: v.i read from the
// particle for the dot and the tangent, v.j and v.k through the pointer, the pointer handed to the placement call 197
// (1542 B, the frame changes) [103/75/50]; every component through the pointer 194 (1541 B) [102/75/52]; the pointer for
// the dot with the copy kept for the tangent 202 (1557 B) [68/57/46]; no pointer and no copy, the particle's fields at each
// use 199 (1543 B) [110/83/54]; the pointer typed const and not handed to the call 197 (same code as the first).
// Diagnostics, removed at once: the collision call given a scratch record, so that the record local is never handed to a
// callee, 342 (1535 B) [129/113/53]: the value's early EDX load and the tangent.i home at +0x38 are then retail's, the
// position rows still store x and y ahead of the call setup; the call's point and vector arguments cut 524 (1385 B; the
// sweep setup folds away, so it says nothing about them). BLOCKED-BY 0x169510 and 0x244980 (the record's capture) stands;
// 0x1697c0 also reads its point and vector parameters through their addresses, which captures a caller's local in the
// same way (measured on 0x1fe620 this round), and its file is on this round's avoid list.
// M3 lane 1 r159 (H2M_FAST with 0x2ba3e0 and 0x2b8da0, both MATCH; control 102): the perpendicular through the existing
// vector3f_scale 102; the contact position through the existing vector3f_add_scaled 102; the tangent through the existing
// vector3d_from_points3d with the velocity copy kept 102; the scale and the point difference together 102; the impact
// record declared at function scope 102 (the same code each: the homes do not follow these). BLOCKED-BY 0x169510 and
// 0x244980 (the record's capture) stands. Body unchanged.
// M3 lane 11 r163 (H2M_FAST with 0x2ba3e0 and 0x2b8da0, both MATCH each run; control 102, difflib-aligned 84; body
// unchanged). Reading of the frame: retail keeps tangent.k in a register across the placement call and spills perp.k
// into the perpendicular's home; this build does the reverse on every pointer form, so the perpendicular has no home
// (frame 0x118). The cause is the perpendicular rows' operand order: retail multiplies a copy of the dot by each normal
// component and the k row in place (dot first), ours multiplies a copy of the normal component by the dot, because the
// normal's components are first referenced inside the dot's own statement and so rank above the dot as product
// operands. Forms: the contact point staged in a local point and assigned whole 286 (1594 B, frame 0x130), with the
// velocity pointer 232 (1560 B), assigned after the impact index 286 / 232; the contact coordinates in three named
// reals stored after the impact index 245 (1570 B); that with the velocity through a pointer (dot, tangent and the
// placement argument) 189 (1536 B, frame 0x118, aligned 81: the normal stays in XMM1/XMM4/XMM2 for the dot, the
// perpendicular and the contact rows, the three stores sink behind the call set-up as retail, tangent.i/j sit at
// +0x38/+0x3c and the first two rows after the call are retail's bytes; left are the dot's i and j operand orders,
// the dot-first perpendicular rows, the value's late load and the frame; build/r163/lead-0x2b9060-pointer-scalar-
// contact.patch); on it the contact coordinates computed ahead of the dot 233 (1547 B, frame 0x11c), the
// perpendicular through the existing vector3f_scale 189 (same code), that with the tangent through the existing
// vector3d_from_points3d 189 (same code). Re-measured: the velocity at each use 199, through a pointer 194.
// M3 lane 12 r185 (h2m fast with 0x2ba3e0 and 0x2b8da0, both MATCH each run; control 102; body unchanged): the velocity
// bound by a const reference in place of the copy 194 (1541 B, first +0x2: the pointer forms' code); the normal through
// a const reference 102 (same code); the perpendicular as three named scalars 147 (frame 0x11c); the tangent as three
// named scalars 113 (1541 B, frame 0x118, aligned 146 against 122); the final rows written from the velocity and the
// perpendicular with no tangent vector 113 (the same code as the scalar tangent); the flags word through a reference
// 102 (same code). Lane 16 r162's lead rebuilt on this tree 39 (1537 B, frame 0x124, first +0x367): what is left on it
// is the dot's first product (ours n.j * v.j, retail v.i * n.i), the value argument's load at the block top and the
// three position stores after the impact index, the last two BLOCKED-BY 0x169510 and 0x244980 (the record's capture).
// M3 lane 11 r166 (h2m fast with 0x2ba3e0 and 0x2b8da0, both MATCH each run; control 102, with registers, XMM numbers and
// stack offsets masked 40; body unchanged). The velocity through a `vector3f *` to the particle's field handed to the
// placement call, the perpendicular through the existing vector3f_scale with basis_dot_xzy as its scale argument: with the
// tangent through the existing vector3d_from_points3d 194 (1541 B, masked 52); that with the contact position through
// the existing vector3f_add_scaled 193 (1540 B); the tangent as member statements through the pointer 108 (1538 B, masked
// 48; lane 12 r155's form re-measured); the dot named once ahead of vector3f_scale with the helper tangent 194; the member
// tangent with the vector3f_add_scaled position 193. BLOCKED-BY 0x169510 and 0x244980 (the record's capture) stands.
// M3 lane 5 r246 (H2M_FAST with 0x2ba3e0, 0x2b8da0, 0x2b8e10, all MATCH; control 102). Operand ranks (a diagnostic print
// of the back end's reassociation sort): the normal's components read through `normal` number after `dot` (0x12740+
// against 0x11fc0), so each perpendicular row copies the normal component where retail copies the dot; retail's rows
// need dot above the three normal reads. A forced-ranking search (16 single decisions) found none below 102. Forms: the
// normal copied into a local vector for the dot and the rows 229 (1564 B); the perpendicular through vector3f_scale 102
// (same code); the velocity copy as one assignment 223 (as listed); the perpendicular rows k, j, i 103; the tangent rows
// k, j, i 102. Body unchanged.
// M3 lane 12 r196 (fast screen with 0x2ba3e0, 0x2b8da0 and 0x2b8e10, all MATCH each run; control 102). Frame reading: the
// packer sorts the 12-byte objects by references per byte; ours spills tangent.i and perp.j around the placement call
// (tangent 2 references, sorted last at +0xf0; perpendicular 3, ahead of the cache), retail spills tangent.i, tangent.j
// and perp.k (the tangent then has 4 references and packs below the sweep at +0x28, the perpendicular sits above the
// cache, which is the twelve bytes the sweep and the record move up). So the homes follow the reflection block's spill
// choice. Forms: the normal's three components named ahead of the dot 102; the dot declared ahead of the normal pointer
// and assigned in place 102; the dot const 102; the perpendicular as an aggregate initialiser 102 (the same code each);
// each perpendicular row as a copy of the dot then `*=` the normal component 190 (1545 B). Body unchanged.
// M3 lane 14 r164 (H2M_FAST with 0x2ba3e0 and 0x2b8da0, both MATCH each run; control 102, difflib-aligned 84). Ranks
// (pass 2 of the back end's sort): the velocity copy's components weigh 0x1f20..0x1fa0 and `dot` 0x1fc0, while the
// normal's components, fields of the collision record whose address goes to 0x1697c0, weigh 0x2740..0x27a0, so each
// perpendicular row sorts the normal first where retail copies the dot; 0x1697c0 also reads its point and vector
// parameters through their addresses, which captures this function's start and sweep locals. Forms: `keep` computed
// after the perpendicular rows 217 (1550 B); the contact position through the existing real_point3d_set 245 (1570 B);
// the velocity copy ahead of the normal pointer 102 (same code); the rows through a `real const &` bound to the dot 102
// (same code); 6/12/18/24/30 dead initialised longs right before the dot 102 each; the dot accumulated in three
// statements (`dot = v.i * n.i; dot += n.k * v.k; dot += n.j * v.j;`) 103. Body unchanged.
// The scaled difference of velocity and perpendicular as the tangential response, with the normal scaled separately:
// tangent before/normal after placement, both after, both before, tangent after/normal before gave 190/188/211/238.
// The i/k/j dot gave 191/188/210/237. Both after match the length but shrink the frame to 0x118. Both before match
// the 0x124 frame and the sweep/collision homes (+0x44/+0xb0) but leave the body twelve bytes long.
// M3 lane 12 r209 (H2M_FAST with 0x2ba3e0 and 0x2b8da0, both MATCH each run; control 102). Round 75's lead rebuilt with
// new spellings, all match-only: the velocity pointer, normal locals, the position through real_point3d_set and the
// dot written at each product 81 (1535 B, aligned 21); the collision word stored ahead of the start stores 78; the dot's
// first term read as `particle->velocity.i` 58 (1537 B, retail's length, first +0x36a); the normal read from the
// record's fields at each use (no locals, no pointer) 61 (aligned 16: the i term is then first, as retail), through
// the normal pointer 73 (1538 B); on the field form the dot's terms written i, j, k 61 (aligned 10; j, i, k and the
// other orders 61 at aligned 10 or 16), normal locals declared in the five other orders 57-58, 1-4 dead locals at the
// block top 58 and 1-16 at the function top 58 (61 at 6): the dot order is not a symbol-count state here. With the
// record typed (flags word at +2, reals at +8 and +0x34, no flags pointer; alone 99, with the early word 97) the field
// form gives 44 with the setter, with named position sums and plain stores, and with named sums through the setter
// (aligned 7-8, every home as retail): round 75's state. Every product operand order (eight) 44 (same code); the value
// argument as a block-top local of the value type 208 (1545 B, it takes a stack home), as an explicit temporary 44 (same code).
// Left at 44, all scheduling: retail loads v.i before n.k and n.i, loads the value argument at the block top, computes
// the x sum first and stores the position after the argument set-up, which needs the stores through the particle not
// to alias the record. The record reaches 0x244980's callback object (`callback.field_1c = result`) and 0x169510's
// self call through 0x1697c0 (all three matched), so ours keeps the load behind the stores: BLOCKED-BY that capture.
// M3 lane 13 r180 (fast screens; control 102). New: the collision record's address-taken scope. Declared in the
// countdown block (not at the function top), the particle stores no longer alias it, so the value argument and the
// record's NONE word move as retail. Lead, held as a patch (match-only forms): the particle record typed (identifier
// and flags words, the reals at +8 and +0x34), the velocity through a pointer, the normal pointer, the dot written in
// each perpendicular product, plain position stores: 73 (1538 B); with the record declared in the countdown block 55
// (at the top of the loop body 73, ahead of the NONE store 55); the final velocity stores direct to the particle 39,
// the position stores plain 52, the NONE store ahead of the start rows 52, all three 33; the impact and its index ahead
// of the position stores 29; the velocity pointer declared ahead of the normal 26 (velocity, keep, normal 26; normal,
// velocity, keep 40; keep, normal, velocity 29; keep, velocity, normal 44). Left on 26: one product of the dot
// (retail multiplies a copy of n.k by v.k from memory, ours loads v.k and multiplies it by n.k) and the byte that
// costs. A rank reading of the dot: n.i, n.j and n.k sit between two steps of the velocity loads' ranks, which cycle
// with symbol numbering; with the normal declared first v.j ranks above n.j, with the velocity first v.k ranks above
// n.k. Not moved by: the dot's six term orders 29 each, the j or k operands swapped 33/33, the j term through the
// particle 42, `vector3f const *` velocity 26, the tangent through the particle 43, the record declared at four other
// places in the countdown block 26 each, the normal through a reference 26, the pointers at the hit block's top
// 26/26/40, perpendicular and tangent declared first 26, the dot through dot3f at each product 136, through
// basis_dot_xzy at each product 31/31, a named dot 193 (frame changes), dot3f or basis_dot_xzy into vector3f_scale
// 193/144, a named dot from basis_dot_xzy 194; the record typed as a plain record type that names the normal 644 (frame and
// registers change from the entry). Body unchanged.
// @retail 0x2b9060
void __stdcall function_2b9060(s_particle_properties_2ba const *definition, void *system,
    long first, real scale, long mode)
{
    s_particle_property_entry_2ba *properties = definition->properties;
    c_particle_collision_interface_2b *material = (c_particle_collision_interface_2b *)function_137bd0(
        ((s_particle_system_datum *)system)->function_1751d0()->tag_index);
    long next = first;
    union
    {
        s_collision_result_1697c0 value;
        byte storage[0x5c];
    } collision;
    s_particle_cache_2ba cache;
    cache.valid = 0;
    cache.current_system = 0;
    cache.current_emitter = 0;
    cache.current_particle = 0;
    real coefficients[2] = { 0.0f, 0.0f };
    dword remaining = definition->constant_mask;
    if (system)
    {
        cache.current_system = system;
        cache.valid = 0;
    }
    dword requested = definition->input_mask & 0x107f0;
    function_173ba0(requested, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
    cache.valid |= requested;
    for (dword i = 0; i < 2 && remaining; ++i)
    {
        dword bit = 1 << i;
        if (remaining & bit)
        {
            coefficients[i] = function_246cd0(&properties[i].property, cache.values);
            remaining &= ~bit;
        }
    }
    while (next != NONE)
    {
        s_particle_2b96 *particle = &((s_particle_2b96 *)g_51ec84->data)[next & 0xffff];
        next = particle->next;
        word *flags = (word *)((byte *)particle + 2);
        if ((*flags & 9) || !(*(real *)((byte *)particle + 8) <= 1.0f))
            continue;
        word countdown = *flags >> 13;
        if (countdown == 0)
        {
            if (particle != cache.current_particle)
            {
                cache.current_particle = particle;
                cache.valid &= 0xffff07f0;
            }
            requested = definition->input_mask & 0xf80f;
            function_173ba0(requested & ~cache.valid, cache.current_system, cache.current_emitter, cache.current_particle, cache.values);
            cache.valid |= requested;
            long mode2 = mode & 2;
            dword collision_flags = 0x800000 + (mode2 != 0);
            if (mode2) collision_flags |= 4;
            else collision_flags &= ~4;
            if (mode & 4) collision_flags |= 2;
            else collision_flags &= ~2;
            if (mode & 0x10) collision_flags |= 0x20;
            else collision_flags &= ~0x20;
            if (mode & 8) collision_flags |= 0x400;
            else collision_flags &= ~0x400;
            if (mode & 0x20) collision_flags |= 0x10;
            else collision_flags &= ~0x10;
            if (collision_flags & 0x430) collision_flags |= 8;
            if (!(mode & 1) && !mode2 && !(mode & 4) && !(mode & 8))
            {
                *flags &= ~2;
                continue;
            }
            vector3f displacement;
            vector3f sweep;
            displacement.i = particle->velocity.i * scale;
            point3f start = particle->position;
            sweep.i = displacement.i * 12.0f;
            displacement.j = particle->velocity.j * scale;
            sweep.j = displacement.j * 12.0f;
            displacement.k = particle->velocity.k * scale;
            sweep.k = displacement.k * 12.0f;
            start.x -= displacement.i;
            start.y -= displacement.j;
            start.z -= displacement.k;
            collision.value.unknown24 = NONE;
            if (function_1697c0(collision_flags, &start, &sweep, NONE, NONE, &collision.value))
            {
                if (g_55e618 > *(real *)(collision.storage + 4))
                {
                    for (dword j = 0; j < 2 && remaining; ++j)
                    {
                        dword bit = 1 << j;
                        if (remaining & bit)
                        {
                            coefficients[j] = function_246cd0(&properties[j].property, cache.values);
                            remaining &= ~bit;
                        }
                    }
                    vector3f const *normal = (vector3f const *)(collision.storage + 0x28);
                    real keep = 1.0f - coefficients[0];
                    vector3f velocity;
                    velocity.i = particle->velocity.i;
                    velocity.j = particle->velocity.j;
                    velocity.k = particle->velocity.k;
                    real dot = velocity.i * normal->i + normal->k * velocity.k + normal->j * velocity.j;
                    vector3f perpendicular;
                    perpendicular.i = dot * normal->i;
                    perpendicular.j = dot * normal->j;
                    perpendicular.k = dot * normal->k;
                    vector3f tangent;
                    tangent.i = velocity.i - perpendicular.i;
                    tangent.j = velocity.j - perpendicular.j;
                    tangent.k = velocity.k - perpendicular.k;
                    particle->position.x = normal->i * 0.005f + collision.value.point.x;
                    particle->position.y = normal->j * 0.005f + collision.value.point.y;
                    particle->position.z = normal->k * 0.005f + collision.value.point.z;
                    s_particle_impact impact;
                    impact.index = NONE;
                    /* retail copies the collision's value whole (`mov edx, [esp + x]; push edx`), so it is this class there */
                    placement_set((s_placement *)&impact, &particle->velocity, &particle->position, normal, *(c_placement_value const *)&collision.value.unknown24);
                    particle->velocity.i = tangent.i * keep - perpendicular.i * coefficients[1];
                    particle->velocity.j = tangent.j * keep - perpendicular.j * coefficients[1];
                    particle->velocity.k = tangent.k * keep - perpendicular.k * coefficients[1];
                    *(real *)((byte *)particle + 0x34) *= keep;
                    if (!(*flags & 2))
                    {
                        if (((s_particle_system_datum *)system)->function_1751d0()->location_mode != 1 && material->tag_index() != NONE)
                        {
                            long definition_index = ((s_particle_system_datum *)system)->function_1751d0()->tag_index;
                            long tag_index = material->tag_index();
                            dword group = material->group();
                            if (tag_index != NONE)
                            {
                                switch (group)
                                {
                                case 'snd!': function_247000((s_object_246eb0 *)particle, tag_index); break;
                                case 'foot': function_247070((s_object_246eb0 *)particle, &impact, definition_index, tag_index); break;
                                case 'effe': function_246fa0((s_object_246eb0 *)particle, &impact, tag_index); break;
                                }
                            }
                        }
                        *flags |= 2;
                    }
                    if (normal->k > 0.8f) *flags |= 0x10;
                    else *flags &= ~0x10;
                    if ((*(long *)collision.storage == 1 && material->stop_on_surface()) ||
                        (*(long *)collision.storage == 3 && material->stop_on_surface()) ||
                        (*(long *)collision.storage == 2 && material->stop_on_object()))
                        *flags |= 1;
                }
                else
                    *flags &= 0x1fff;
            }
            else
                *flags = (*flags & 0x1ffd) | 0xa000;
        }
        else
        {
            *flags = (*flags & 0x1fff) | ((countdown - 1) << 13);
        }
    }
}

// @retail 0x2b8da0
void function_2b8da0(s_particle_properties_2ba const *definition, void *system,
    long first, void const *origin, real scale, long mode)
{
    switch (*(word const *)definition)
    {
    case 0:
        particle_damping_update_2b(definition, system, first, scale);
        break;
    case 1:
        function_2b9060(definition, system, first, scale, mode);
        break;
    case 2:
        definition->function_2b9b10(origin, first, scale, system);
        break;
    case 3:
        function_2ba100(definition, system, first, scale);
        break;
    }
}
