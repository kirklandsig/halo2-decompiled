// @flags /O2 /Gr /arch:SSE
// The speed math sits in the two inline helpers below, not in the body, because of the whole-program pass: a function
// that itself declares a 16-aligned local (`__m128`) is marked before inlining, and the functions it calls then stop
// taking arguments in ebx; the mark passes on through a callee built with /Ob1 to that callee's own callees. With the
// `__m128` locals written in this body, 0x1cfd10 (called here, an /Ob1 file) passed the mark on to 0x182b90, whose
// fourth argument moved from ebx to the stack, and matched 0x1cfd10 and 0x277ec0 were lost (the earlier BLOCKED-BY
// 0x182b90). A helper's locals join this frame only after inlining: the body's code is byte for byte what it was (frame
// aligned to 16 as in retail, 600 of 600 bytes, score 149 in the full check) and 0x182b90 keeps its ebx argument. The
// helpers take the result's address because a returned value changes the body's stores (193).
#include "unknown_1cec30.h"

struct s_2792c0_context;
struct s_component_contact_pair;
bool function_2792c0(s_2792c0_context *);
void function_1cfd10(s_component_contact_pair const *, s_havok_component *, real);

/* an entity's property value read as a real (0 when it has no such property) */
static inline real havok_entity_property_real_get(hkEntity const *entity, dword key)
{
    for (long i = 0; i < entity->m_property_count; i++)
    {
        if (entity->m_properties[i].m_key == key)
            return *(real const *)&entity->m_properties[i].m_value.m_data;
    }
    return 0.0f;
}

/* the length of a vector's first three components */
static __forceinline void havok_vector_length3(hkVector4 const &vector, real *length)
{
    __m128 squared = vector.m_quad;
    squared = _mm_mul_ps(squared, squared);
    __m128 accumulated = _mm_add_ss(_mm_shuffle_ps(squared, squared, 0x55), squared);
    accumulated = _mm_add_ss(_mm_shuffle_ps(squared, squared, 0xaa), accumulated);
    accumulated = _mm_sqrt_ss(accumulated);
    _mm_store_ss(length, accumulated);
}

/* the length of the difference of two vectors (first three components) */
static __forceinline void havok_vector_distance3(hkVector4 const &a, hkVector4 const &b, real *length)
{
    __m128 difference = _mm_sub_ps(a.m_quad, b.m_quad);
    difference = _mm_mul_ps(difference, difference);
    __m128 sum = _mm_add_ss(_mm_shuffle_ps(difference, difference, 0x55), difference);
    sum = _mm_add_ss(_mm_shuffle_ps(difference, difference, 0xaa), sum);
    sum = _mm_sqrt_ss(sum);
    _mm_store_ss(length, sum);
}

// score 149 (was 149): retail copies the 0x2002 property into the absolute-speed slot as integer bits on each path
// (zero as an immediate), branches for the second entity and re-reads the component's object index where ours folds it
// into a cmov, squares the velocity straight from memory, and returns a literal false from the early exit and the plain
// speed test but the result from the projected arm.
// M3 lane 1 r189 (fast screen with 0x1cfd10, 0x2792c0 and the Havok caller 0x2daae0, all MATCH; without 0x2daae0 the
// screen reads 162). Property forms: its bits stored through a long cast of the speed local 155; read into a named long
// or an overlay of a long and a real, then as a real 198 each; kept in the property word type 155; returned by value and
// read as a real 198; returned by value and never read 193 (lookup dropped); constructed in the speed slot 155; an
// out-pointer helper storing per path (property word or long) 173 (zero then shared in EBX); mixed real and long
// per-path stores 159/159/175; a real out-pointer helper 149 (same code, merged through XMM0), zero stored first 176;
// length helpers returning the value 193 (the lookup dropped). Second entity: computed before the entity 175, as a
// ternary or if/else 153, the entity through a second component lookup 175 (aligned 153 rows of 191 against 131), with
// the if/else 153, the accessor at every use 184. Stacked: the second lookup + if/else + the long out-pointer helper
// 115; + the length helper's product as `_mm_mul_ps(v.m_quad, v.m_quad)` 72 (alone 155); + the projected arm as
// `result = projected > limit; if (!result && speed > limit && !...) result = true;` and the plain arms as `else if
// (speed > limit) result = true; else return false;` 51-53 (the two plain arms stay two copies); + the plain test
// written once after the projected arm with a goto to the record test 9 at 600 bytes (all instructions retail's but
// the speed and absolute-speed homes, 0x14/0x18 swapped). That stack is all match-only forms (a second lookup, a pointer
// cast, a goto, a result set inside a test) and is recorded here as a lead. The swapped homes: under 0x80 bytes the
// slots keep creation order, and the absolute speed (two property stores, the address, two loads: 5 refs) founds the
// lowest slot before the speed (its spill code: 4 refs); retail needs it at 3 or fewer, or the speed at 6. Renaming
// either local (two schemes) 72, the relative test on `speed` 72/9 (copy-propagated), the property in its own object
// then copied 178, the speed declared first 9; a forced-ranking search over scheduling and alias decisions moves
// nothing (all 9). Other tails on the stack: a second record call 108/116, results stored as main 75/86, a flag for the
// plain arm 204, the entity test repeated 72-88.
// M3 lane GA r49 (63 untried fast trials across 6 batches with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90 all
// MATCH; control 149 at 600/600 B, +0x28; body unchanged): on the match-only 9 lead, `other_part = opposite_slot != NONE
// ? havok_component_get(slot) : NULL;` replaces the duplicate entity lookup and `do { ... break; } while (0);` replaces
// `goto record;` for identical 600 B code (score 9; with main's real property helper 50 at 601 B, +0x55; main head +
// `do/while(0)` 163); two-call tails without `goto` (5 variants, including shared/local `bool result = true` in the plain
// arm) do not tail-merge 84/89/92/93/113 (630-647 B; main head + two-call 185); `speed = absolute_speed > relative_speed ?
// relative_speed : absolute_speed` (or `else speed = absolute_speed` or `min_real`) flips `[esp+0x14]`/`[esp+0x18]` to
// retail's exact layout (+0x145, 69 at 606 B, differing only by the extra `movss [esp+0x14], xmm1` store on `jbe`,
// proving `speed` wins a 5==5 ref tie; `speed` self-ternary/else/cmp/uninit/init-zero/proj-approach/helper/addr all 9 or
// 56-103); separate `long body_index` via forceinline/inline/opt pair helpers or non-POD copy-ctor/dtor property word
// drops the dead 0x2002 stores (171-232, 551-605 B) while recovering `[esp+0x14]`/`[esp+0x18]` for `speed`/`absolute_speed`;
// calling existing 0x1cf280/0x1cf300 stays out of line (286/300, 486-500 B); returning a POD struct `{ comp, body }` (8 B,
// 90 at 600 B, +0x55, also with by-value `length3`/`distance3`, per-path out, body-first, temp expr, no slot local or
// scoped block) or `{ comp, body, other }` (12 B, 87 at 600 B, +0x28) by value preserves the unused 0x2002 store without
// casting `&absolute_speed` and recovers `speed`/`absolute_speed`/`relative_speed` at `[esp+0x14]/[esp+0x18]/[esp+0x1c]`,
// though `body` overlays `[esp+0x20..0x2f]` (`[esp+0x24]`) and stores once via EDX; union out-ptr 9.
// M3 lane GA r52 (31 fast trials with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0, 0x182b90 all MATCH; control 149 at 600/600 B):
// separate 0x2002 local via pointer-out `{ comp, body }` / `{ body, comp }`, `s_havok_property_word` ptr/ref/thiscall/plain-inline,
// 4B POD return, custom `operator=`, or by-value `length3` drops the dead 0x2002 stores (188/178 at 575/585 B; plain-inline
// pair helpers stay out of line 259/264 at 520 B); `prop_out` storing outside the `for` loop (break/cond) 173 (600 B, abs still
// at +0x14, proving no loop-depth weight); `{ body, comp }` return + `{ abs, rel }` struct 94 (600 B, overlays `mp.body` directly
// onto `sp.abs` at +0x10 with `speed` at +0xc and `sp.rel` at +0x14); `bool plain = true` tail without `goto`/`do/while(0)`
// eliminates the flag and merges `1cfd10` into 606 B (48 on the 9 lead, mk 8, only duplicating `mov bl, 1`; `bool result = true`
// 136 at 613 B; on main head 86/152/156); on the 9 lead: by-value `distance3`, inline projected ternary, `relative_speed < absolute_speed`,
// `void *` or `s_havok_property_word *` out-ptr, and projected `if/else` all 9 (600 B, mk 0); on main head: `other_part` + direct
// `_mm_mul_ps` 110 (612 B), + split tail 89 (611 B, not kept: grows away from 600 B with duplicate component lookup); `speed`
// declared first on main 149 (same code); `speed`/`absolute_speed` before `{ comp, body }` 90. Body unchanged.
// M3 lane 16 r215 (fast screen with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90, all MATCH; control 149): the 9
// lead rebuilt (9). Frame reading: under 0x80 bytes the 4-byte homes go in packing order (references descending), and
// the absolute speed's 5 (two property stores, the length's address, two loads) beat the speed's 4. A forced compile that
// reloads the speed at the record block's top counts the speed 6 times and gives retail's homes, and a later pass then
// deletes the reload after the 0x2792c0 call as dead (one extra reload is left, 37): references are counted before dead
// reloads are removed, so retail's source most likely left two dead reloads of the speed. The ternary min re-measured 69
// (counted 6 times, 5 in the code). On the lead: the absolute and relative speeds as one 8-byte record with the speed on
// its own 7 (every home retail's; the absolute speed's load then waits for the relative store, the record being one
// object to alias analysis); with `relative < absolute` 7; the relative read into a local after the distance 7; the
// absolute read into a local before the distance 11 (the load then goes to the block's top); the test on `speed` 74;
// `relative < speed` 74. On the lead: the property bits stored once through a long cast 89 (zero merged in a register);
// the speeds read or written through `real const &` or `real &` bindings 9 each (same code); the speed set in both arms
// 94, with an else store 69 or 82; the kind code named before the speed's definition 9 and the kind test with an empty
// then-arm 9 (same code each); tails on the lead keep the speed at 4 counted references: the projected arm as one
// `||` assignment or an if/else 56 (609 B), `result = !0x2792c0(...)` under the speed test 51 (612 B), the record test
// returning literals 66. A forced-ranking search over allocation costs and reload cuts (207 single decisions) finds none
// with retail's code, and the permuter on the lead (113 variants) none below 9. Body unchanged.
// M3 lane GA r55 (28 fast trials with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90 MATCH except the SIMD scalar trial;
// control 149 at 600/600 B): thiscall hkVector4::length3 / dot3(*this) 155 at 600 B (emits retail's dead `add eax, 0x40`
// via direct `_mm_mul_ps(m_quad, m_quad)`); a SIMD scalar struct return propagates 16-byte alignment and breaks 0x182b90,
// 0x1cfd10 and 0x277ec0; clean no-goto `bool result = true` tail 164 (591 B on main, 172 at 617 B with other_part +
// thiscall, 168 at 621 B on lead head); `min_real_ref` taking `real const &` 164/168/181; 2-call and 3-call tails with
// `result = true` before/after 0x1cfd10 do not tail-merge (180-186, 621-650 B, slots stay swapped); `{ long body; long
// comp; }` return without `{ abs, rel }` struct 174 (615 B with clean tail) / 114 (611 B on do-while lead); split break
// on lead 149 (610 B); ternary projected on lead 100 (615 B); `if (opposite_slot != NONE)` other_part + direct length3
// on main 172 (624 B). Body unchanged.
// M3 lane 2 r181 (fast screen with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90, all MATCH; control 149; the 9
// lead rebuilt, 9). Frame reading: the speed is a spilled register value, its four references the two definition
// stores and two reloads; one edge block carries the reload for both the kind-7 path and the failed relative test.
// The ternary min (or `else speed = absolute_speed`) is counted 6 because its else arm is a block of its own that
// hosts a second reload, which cross-jumping later merges with the kind-7 one; its extra store stays (69, 606 B), and
// a forced-ranking search over cut and cost decisions on it finds nothing below 67. So retail's packer most likely
// saw two speed references that vanish later, with no store in that else path. On the lead: the minimum as a
// forceinline helper writing through a pointer or a reference 9 each (speed still 4); returning the minimum 69 (the
// ternary's code); a plain `inline` helper 159 (534 B, out of line); the relative speed declared outside the kind block
// 9; `relative_speed < absolute_speed` 9; `speed = absolute_speed` in a kind-7 arm with the relative block as its else
// 107 (612 B; absolute speed counted 6 too); `speed -= reduction` before the record call 9 and a zero initialiser 9
// (both dead stores go before packing); the two speeds as a two-element array 7 (every home retail's, but the absolute
// load waits for the relative store, one object to alias analysis, as with lane 16's record); that array with the
// absolute value passed by value to a forceinline relative-speed helper 11 (the load hoisted to the block's top);
// the absolute and relative speeds as one-member float records (diagnostic) pack like plain floats (no change); the
// relative test as a forceinline bool helper joined to the kind test with `&&` (bool returned directly or through
// if/else) 9 each (speed still 4: the failed test still shares the kind-7 path's reload block).
// M3 lane 2 r183 (fast screen with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90, all MATCH; the 9 lead rebuilt,
// 9; frame view: absolute speed 5 packing references, speed 4, relative 2, so the absolute speed founds the lowest
// slot). On the lead: the plain test as `if (!(speed > limit)) return false; result = true;` 43 (602 B); the
// projected arm's call test as `if (!result && speed > limit) result = !function_2792c0(...)` 51 (612 B); the
// projected minimum tested `speed < projected` 9 and as an if/else into an uninitialised local 9 (same code each);
// the speed copy written in each kind arm (`speed = absolute_speed;` ahead of the relative test, and in an else) 100
// (606 B, first +0x130). Body unchanged.
// M3 lane 11 r201 (fast screen with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90, all MATCH each run; the 9
// lead rebuilt, 9). Frame reading: references are counted on the allocated code in block order, and on equal counts
// the first to reach the count packs first; the absolute speed reaches 5 at the relative compare, ahead of the speed's
// fourth reference, so retail's homes need the speed at 6 (or the absolute speed at 3). On the lead: the length helper
// returning its stored value with the speed initialised from the call 9, the distance helper returning it and compared
// directly 9, both 9, a pointer local to the length's slot read at both loads 9, the three speeds renamed 9 (same code
// each; names do not order these homes). Body unchanged.
// M3 lane GA r61 (32 fast trials across 2 batches with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90 MATCH;
// control 149 at 600/600 B, +0x28; true 9 lead rebuilt at 9, 600/600 B, 191/191 insns, mk 0): on the true 9 lead,
// split projected goto, switch(entity[0xaa]), record_impact_ptr(&speed), kind==7 goto, self-ternary min, and
// `else speed = speed` all compile identically to 9 (600 B); two plain goto arms 51 (610 B; with split projected 51),
// two negated plain arms 43 (602 B), `impact_speed` local 39 (605 B), `test_biped_impact(&speed)` helper 49 (610 B),
// 2-call and 3-call `return result` tails 89-92 (630-634 B; no tail-merge); earlier `if (result) goto record;` tail
// variants (14 trials) 51-99 (`s_havok_entity_property` 8B return drops 0x2002 stores, 189 at 570 B); on clean main:
// 2-call `return result` tail 176 (617 B), typed object/biped structs 153 (602 B). Body unchanged.
// M3 lane 1 r200 (fast screen with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90, all MATCH; control 149; the 9
// lead rebuilt, 9). Frame reading on the lead: the absolute speed founds the lowest 4-byte slot (5 references, the first
// at the property store) ahead of the speed (4). On the lead: the plain test as `result = speed > limit; if (!result)
// return false;` 48 (606 B); the second-entity test with `part` first 12; `result` declared at the top 9 (same code);
// the projected minimum started from the speed (`projected = speed; if (approach < projected) projected = approach;`)
// 54 (603 B); the projected result as `limit < projected` 9 (same code). Body unchanged.
// M3 lane 1 r204 (fast screen with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90; the 9 lead rebuilt, 9; frame
// view: absolute speed 5, speed 4). On the lead: the 0x2002 property read into an unread long local in a block of its
// own, the absolute speed then counting 3, 188 (575 B: the dead stores are dropped, so the property must go into the
// length's own object); the speed chosen by a ternary in the kind arm with the copy in an else 103 (608 B); both length
// helpers writing through `real &` 9 (same code); both taking the quads by value 106; the relative speed as the length
// of a named difference vector through the one length helper 9 for this body, but the 16-aligned local moves 0x182b90's
// fourth argument to the stack (0x182b90 164, 0x1cfd10 23, 0x277ec0 106). Body unchanged.
// Searching for the first matching property by stopping index, saved record, range cursor, or
// stopping cursor scores 181/163/172/172 by value and 181/163/172/172 through the output. Copying its four bytes
// scores 155/159. Copying the shared integer lookup's result scores 155/155 (value/output).
// Clearing the output on absence, before the scan, or after choosing the record scores 173/206/190.
// The integer lookup reaches a dword store at ESP+0x14. Retail stores at ESP+0x18 on both paths.
// Writing the relative length into the absolute-length slot or the selected speed scored 165 (591 bytes).
// Both spill the selected speed at ESP+0x18 across the virtual kind query. Using the length helper inside
// the distance helper, or clamping the approach parameter in place, scored 149. Splitting by the limiting
// speed scored 164, with direct rejection on both paths 156. Gating the contact test on measured speed scored
// 153, simplifying that gate with the unordered case preserved 150, refining an initial threshold result 162,
// and returning the projected decision from an inline predicate 158.
// The existing two-property helper for the moving body scored 155 with a bit copy or a union, and 193
// with a separate integer output. The dword lands at ESP+0x14. Using the helper for both bodies scored
// 188/188/163 and retained a second 0x2002 scan. The dedicated second-property and component accessors
// scored 216/258, and the moving-body pair with the opposing component accessor scored 202.
// The shared three-lane sum scored 155 at 600 bytes and kept the property at +0x14. The scalar XYZ norm after
// packed subtraction scored 204, or 224 with the point-difference helper. A scalar self-dot before the SSE root
// scored 170. Publishing the low lane directly gave 200. Scalar roots of the three-lane sum and the self-dot
// scored 235/229, and the motion vector's XYZ length scored 193. Those four forms drop the property-value store.
// M3 lane GC r2 (29 fast trials across 4 batches with 0x1cfd10, 0x2792c0, 0x2daae0, 0x277ec0 and 0x182b90 all MATCH;
// control 149 at 600/600 B, +0x28; L9 rebuilt at 9, 600/600 B, 191/191 insns, al 0, mk 0): on L9, separating the 0x2002
// target via 4B non-POD copy-ctor/dtor/plain-inline/scoped-union return, 2-word/4-byte/union/bitfield/memcpy out-ptr or
// by-value return, or forward-declared LTCG-inlined helper (defined below function_279410) all drop the dead 0x2002 stores
// (188 at 575 B, al 7, mk 6, recovering exact retail [esp+0x14]/[esp+0x18]/[esp+0x1c] homes; forward-declared pair
// helpers stay out of line 264 at 515-520 B); even with `(long *)&absolute_speed`, separating `_mm_store_ss` into a
// value-returning `length3` local drops the 0x2002 stores (188 at 575 B), proving MSVC keeps the dead 0x2002 stores only
// when the same 4B slot stays address-taken by `_mm_store_ss`. Also on L9: `pair_out`, `compute_contact_speed` helper,
// and `real s = speed` copy tie 9 (al 0, mk 0); no-`goto` 2-call/3-call `result = true; return result` tails 84/112/81
// (630-638 B, no tail-merge); two-`goto` `record:` 74 (602 B); `biped_projected_impact` helper 49 (610 B); early-return
// `kind == 7` / relative-return speed helpers 107 (612 B) / 109 (591 B, fr 0x14). Body unchanged.
// @retail 0x279410
bool __cdecl function_279410(s_component_contact_pair const *pair, hkEntity *moving,
    hkEntity *opposing, real limit, real reduction, real approach)
{
    long slot = havok_entity_property_get(moving, 0x2001);
    real absolute_speed = havok_entity_property_real_get(moving, 0x2002);
    long opposite_slot = havok_entity_property_get(opposing, 0x2001);
    s_havok_component *part = havok_component_get(slot);
    byte *entity = (byte *)havok_object_get(part->object_index);
    byte *second_entity = NULL;
    if (opposite_slot != NONE && part)
        second_entity = (byte *)havok_object_get(part->object_index);

    havok_vector_length3(((hkRigidBody *)moving)->m_motion->m_linear_velocity, &absolute_speed);
    real speed = absolute_speed;
    if (((hkRigidBody *)opposing)->m_motion->kind_code() != 7)
    {
        real relative_speed;
        havok_vector_distance3(((hkRigidBody *)moving)->m_motion->m_linear_velocity,
            ((hkRigidBody *)opposing)->m_motion->m_linear_velocity, &relative_speed);
        if (absolute_speed > relative_speed)
            speed = relative_speed;
    }
    bool result;
    if (entity[0xaa] == 0)
    {
        byte *current = (byte *)havok_object_get(part->object_index);
        if (current[0x3dd] && second_entity && second_entity[0xaa] == 0)
            return false;
        if (!current[0x34b])
        {
            real projected = approach;
            if (projected > speed)
                projected = speed;
            result = projected > limit || speed > limit && !function_2792c0((s_2792c0_context *)pair);
        }
        else
            result = speed > limit;
    }
    else
        result = speed > limit;
    if (result)
        function_1cfd10(pair, part, speed - reduction);
    return result;
}

