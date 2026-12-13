// @flags /O2 /Oi /arch:SSE /Gr
#include "unknown_11c920.h"
#include "globals.h"
#include <math.h>

struct s_gamepad_preferences
{
    real look_sensitivity_horizontal;
    real look_sensitivity_vertical;
    char button_map[16];
    short unknown18;
    bool unknown1a;
    bool unknown1b;
};

struct s_217c40
{
    byte field_0[16];
    word field_10[16];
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

bool function_218510(long arg_0);

PRIVATE real const g_4570a0[4] =
{
    0.7853981852531433f, 2.356194496154785f,
    -0.7853981852531433f, -2.356194496154785f
};

PRIVATE __forceinline real function_217c41(real arg_0)
{
    return arg_0 < -1.0f ? -1.0f : (arg_0 > 1.0f ? 1.0f : arg_0);
}

/* standard marker before the body matches (frame alignment): retail's
   prologue self-aligns its frame (`push ebp; mov ebp, esp; and esp, -8`),
   takes no arguments and returns with a bare `ret`. Our build self-aligns
   such a function only when its address escapes (a scan of the 170
   self-aligning functions showed this). Retail holds no reference to its
   address, and its caller 0x12b450 is LTCG code. With the marker 0x12b450 and
   0x12b690 match; without it they don't. The body itself doesn't match yet. */
// score 25 (was 25; earlier 474): the x87 order of the first offset (retail keeps `angle - table` on the stack past both magnitudes), then the two hoisted
// constant loads (retail loads the coordinate scale first; ours 1.0, which
// the D3D library defines; retail's copy of the scale lies in the Bink object's data at 0x43ba70). Earlier: frame 0x38 versus 0x40; angle homes and snap-work lifetimes differed.
// Earlier 501 from 541.
// Role names 564; four-controller bound 541; ordinary snap inline 1438; short quadrant 564; shared default 548; combined 562.
// Iteration-wide axes 541; direct double-angle helper 541; offset before magnitude 556;
// shared axis signs 735; reverse layout-case order 541.
// Native short coordinates 603; native long coordinates 551; quadrant through tests 555;
// preference rereads 543; late preference/output bases 598.
// Snap magnitude value parameter 541; snap axes by value 541; short four-controller ordinal 554; byte selected button 539; shared mapping index 541.
// Shared coordinate/trig/coordinate-trig workspaces 541/541/540; shared normalization scale 501;
// coordinates-scale 541; trig-scale 501; all scratch values/scoped normalization 540/540. Scale workspace retained.
// Separate rounded-angle double formal 541; paired clamps before stores 548;
// reversed final axis stores 541 at retail length; double/paired, double/reversed,
// paired/reversed, all three and native quadrant on all three 548/541/548/548/548.
// Round 197: Eight snap-helper pointer/real-angle/double-angle/threshold formal orders 501 each. Frame 0x38, helper and complete original body restored; both callers remain matched.
// Shared prepare/apply stages, each called twice: immediate 501; both prepared 564; magnitude
// first 561; original double-angle preparation 559 (retail frame 0x40); absolute offset 531;
// absolute/magnitude-first 531; native quadrant 564; value-input application 564. All restored.
// Round 368: complete four-axis scaled/normalized/both products 501/501/501; shared snap attenuation alone
// or with each/all product forms and angle role names 566 each. Original body and helpers restored.
// Raw coordinates reused as first/second/both normalized component locals 501/501/501;
// vertical normalized components first on original/first/second/both reuse 551/551/551/551;
// both coordinate reuses with shared trig magnitudes 501. All restored; frame 0x38 remains.
// Round 161: First/second/both double coordinate carriers 564/553/586;
// native double trig magnitudes alone/first/second/both coordinates 557/588/576/580;
// actual input axes with all carriers 580; early first/second/both real angles 562/543/566.
// All original carriers, observations, casts and arithmetic restored.
// Round 208: existing shared controller successor 515 at 2024/2012 bytes; independent
// raw/angle/trig/normalization phase schedules 546/537/537/536/536/543/560/508. Both exact callers
// preserved in all nine comparisons. All restored; frame 0x38/0x40, rounded angle homes and
// simultaneous snap work remain.
// Round 370: double threshold, rounded absolute-angle carrier and rounded-angle formal
// domains, then all with short quadrant 501/508/508/501/501/508/508/508; helpers and body restored.
// Round 254: native short copy/first-inverse/both/second-inverse/copy-second/both-inverse/all
// mapping induction 625/538/626/535/646/544/648; all byte 648. Original long loops restored.
// Round 220: Selected trig magnitude in shared/separate native phase scalars, with long/word/byte/char
// controller induction, 501/548/539/539 each. Byte/char recover frame 0x40 and first +0x1b but regress;
// every form retains 2012 bytes and both matched callers. Original body restored.
// Round 27: retail's instruction order is followed closely, but our frame is 0x38 against retail's
// 0x40: retail holds one more dword local below the angles, so its dwords sit four bytes higher and
// its double angle at 0x48 against our 0x40, and every stack reference differs; no form found.
// MiniMax S (10-31): no new form, no lower score. Our branch condition is retail's; the apparent inversion
// comes from the constant pool order (our 0x4a7f28 is 2.356194496154785 and 0x4a7f2c is 0.7853981852531433,
// so the compiler swapped the two against their order in the source). What remains is the frame (0x38
// against 0x40), the shared quadrant/magnitude preparation and the slot and register rotations.
// Retained output/preferences declaration order: the per-controller block and the preferences are declared in retail's order,
// so the block pointer keeps the register retail loads it into. The frame 0x38 versus 0x40, the loop
// counter's home and the remaining field and register rotations remain.
// Round 222: first/second/both native coordinate reads at every use 550/474/550;
// normalized-output/double-angle/both/coordinate-trig/all scalar identities 474 each
// on the shared-scale, output-first graph. Original body and both helpers restored.
// Earlier 474 from 501: the per-controller block and the preferences are declared in retail's order,
// Round 338: native external input axes/channel-word/trigger views in seven subsets,
// then all with a read-only receiver, 474/474/474/474/474/474/474/474. Original input layout,
// observations, helper input copies and complete body restored; frame/angle/snap homes remain.
// AC474: Existing snap-producer input-pair/angular-scratch/magnitude lexical identities,
// seven subsets then complete quadrant identity: 474/474/474/474/474/474/474/474.
// Original helper and full body restored; frame 0x38/0x40 and angle/snap homes remain.
// AC484: Separate native short/word/byte/long quadrant components with a short total
// 474/474/488/474; with a long total 474/474/488/474. Original components, helper
// and body restored; frame 0x38/0x40, rounded angles and simultaneous snap homes remain.
// B398: Native axis-pair snap returns with scalar/value/pointer/reference inputs,
// component publication 586/706/586/586; aggregate publication 586/706/586/586.
// NOT kept: native pair storage does not match and grows the frame/length.
// Original helper, body and includes restored; both exact callers stay matched.
// B400: One rounded snap angle for offset/absolute-angle consumers, with first/second/both
// atan2-producer lifetimes 485/558/558/561; producer-only first/second/both 501/499/563;
// complete rounded-angle graph with entry declarations 561. NOT kept: no exact match or gain;
// original helper, full double inputs and complete body restored; frame/angle/snap homes remain.
// B410: Existing clamp result-first branch/default/complete/lower-default/upper-default/
// bound-predicate/lower-expression/upper-first results: 577/474/483/545/549/826/558/538.
// NOT kept: neutral or nonretail result/compare shape and frame/length regressions.
// Original six-use clamp, snap helper, complete body and alignment evidence restored.
// P304: Existing snap-input observations at quadrant/magnitude/dominance-sign consumers,
// masks 1/2/4/3/5/6/7, and immutable input/output separation: eight forms 474 each.
// Original helper and body restored; frame 0x38/0x40 and angle/snap homes remain.
// M358: Two-mode snap admission, positive/complementary bool/byte/short/long:
// 474 each. NOT kept: one-use admission predicates do not match; original helpers
// and complete body restored; frame 0x38/0x40, angle and snap-work homes remain.
// DH332: Standard lower/upper clamps and paired divisor selection, seven subsets then real magnitude API:
// 980/1001/1211/555/982/992/1250/1250. NOT kept: all regress and miss native frame/length; original helper and standard alignment evidence retained.
// Original complete body and contracts restored.
// DH336: Native coordinate/axis/double-angle array subsets, then point pairs:
// 474/474/473/475/474/474/475/475. NOT kept: the one-point angle-array gain
// and grouped storage need equality; original helpers and complete body restored.
// F367: Complete snap squared components/norm in real or double storage: six forms 474; rounded magnitude in double with component or sum node 616 each (native 0x40 frame, 1932/2012 bytes). NOT kept: storage/precision nonmatches; original helpers, full body and standard alignment evidence restored.
// Round 149 (m3 lane 5; fast at 2012 bytes unless marked, kept forms marked): the structure, read from retail: loop on a NONE
// sentinel with a named next (kept) 113; prepared snap (both quadrants, offsets, magnitudes first) with an apply helper 568 (2040),
// with the clamp as one conditional expression 309 (1996), macro or if/else if 309/568; flat apply, no pointer helper (kept)
// 149; fabs written at each use of the offset (kept) 140, a named absolute with early fabs 381-384; field_38 stored after the first
// subtraction in cases 0, 2, default (kept) 103; coordinates read at each use, so they are defined after the scale (kept; product
// loads the coordinate) 89; separate scale per stick 569 (1972); the two sticks as point2f (kept; every slot retail's) 4; an array of
// two pairs 21; real angles straight from atan2, no doubles (kept; fixes the qword/dword `fst` order) 2 plain, as `(real)fabs(first_offset)` at each
// use of the offset, not kept without a match (a named absolute 25, kept; in place on the offset 88, first only 25; named in the branch 404
// at 2024 bytes). Named constant at
// 0x43ba70 (private, extern or local static) 2 plain, MATCH only on a one-function reduced image: not retail's code (a literal
// from a library object), so a literal is kept. Also the constant in the Bink stub (diagnostic) 2 plain. Lead: load order follows
// where the constant's COMDAT comes from at link; it needs a non-LTCG object holding it ahead of the D3D library's object. Identity pointers 1-5/6-7 ahead
// of the first angle, an input-bytes pointer: 2/3/2. Consecutive retail constant loads run both ways (208 ascending, 249 descending), so address order is no general rule.
// On the kept body: the apply step as a by-value or reference helper 629 (2148 bytes)/538 (1996); offsets written at their use, both/first only 405 (1996)/25.
// DL261: Shared negative-axis predicates; existing value/output and in-place clamp completion: 652/652/652/652/623/623/640/640/474/474.
// NOT kept: no exact native form; original complete body and all temporary contracts/types restored.
// P340: Common dominant-axis selection across snap and fallback, branch-owned then conditional
// bool/byte/short/long results: 665/665/665/665/585/585/585/585. NOT kept: native branch ownership/frame
// and extent are not recovered; original helper and complete body restored. Frame 0x38/0x40 and
// angle/snap homes remain; both exact callers survive.
// AC551: Double first/second/both offsets, double first/second/both absolute offsets, all four
// doubles, all four immutable real offsets: 25/395/395/471/388/521/514/25. NOT kept: no qualifying
// supported improvement; complete executable source restored. First offset x87 retention and
// hoisted literal-load order remain.
// DL268: Native sqrtf first/second/both magnitudes, fabsf paired offsets/angles/trig magnitudes,
// float trig functions and atan2f producer: 25/25/25/25/25/25/25/25. NOT kept: no gain;
// original scalar interfaces and complete body restored. First offset x87 retention and literal-load order remain.
// DH378: Paired real-angle identities (two orders), offset identities and absolute-offset identities 25 each;
// first/second/both compound offset subtraction producers 25/25/25; existing paired magnitude API 26.
// NOT kept: no exact match or improvement; original complete body, helper, inputs and includes restored.
// Round 97 (m3 lane 12, fast, on the fabs-at-each-use 2 form): the two hoisted loads follow each constant's first mention in
// the loop body (a probe use of the scale ahead of the first `1.0f /` flips them to retail's order, one after it does not), so
// retail's body reaches the scale first. Division by a named maximum 20 (one reciprocal from 1.0, 1.0 still first); the scale
// as `/ 32767.0f` 2; named maximum then `1.0f / maximum` 2; `coordinate * scale * (1.0f / maximum)` 20 (the constant is
// reassociated to the end, 1.0 still first); scaled stick locals ahead of the angles 562 (1988 bytes).
// MiniMax B (11-04): no new form, no lower score.
// Round 143 (m3 lane 8, fast, all on the fabs-at-each-use 2 form): `coordinate * scale / maximum` 20 (one reciprocal
// from 1.0, still loaded first); scaled stick locals between the trig and the reciprocal 536 (2020 bytes; scale loads
// first, products early); a named scale local at the top of the stick block 2 (folded, no flip); a two-use inline stick
// helper taking the scale as an argument 537 (1996 bytes, 1.0 first); named float coordinates with
// `x * scale * (1.0f / maximum)` 581 (2036 bytes). Diagnostic (reverted): the scale used in a separate function earlier
// in this file 2, so the order is set inside this function after inlining and the reciprocal rewrite, not by the module.
// Round 74 (m3 lane 2, fast, on the fabs-at-each-use 2 form): reciprocal as `scale / maximum` with one product per
// coordinate 588 (1972 bytes, a real divss); the clamp helper defined after the function 2 (same code, so not a per-file
// constant order); scaled axes stored first and normalized after the trig 562 (1988 bytes; re-measured, as round 97's
// scaled stick locals); the reciprocal taken in each arm of the maximum 458; a `real const` coordinate scale at the loop
// top 2 (same code; re-measured, as round 143's named scale local). Map: our 1.0 comes from the D3D library's state
// member and the scale from src/unknown_157450.cpp; retail's scale lies in the Bink library's data. Then: atan2 over
// coordinates already scaled by 1/32767 (named, products from them) 571 (1972 bytes); the raw coordinates as a named
// point2f for atan2 and the products 554 (1996 bytes).
// Round 115 (m3 lane 9, fast, all on the fabs-at-each-use 2 form, which the fast image reproduces): the scaled
// coordinate passed to a two-argument forceinline boost helper that holds the reciprocal (`value * (1.0f / maximum)`
// or `value / maximum`) 20/20 (1.0 still first; the product becomes inverse * coordinate); the scaled x named ahead of
// the reciprocal, y in place 557 (1988 bytes: computed ahead of the trig), the same after a named maximum 6 (the scale
// product then precedes the inverse product in both sticks, 1.0 still first: a one-use value is forwarded to its use,
// behind the reciprocal); the reciprocal written in place in both products, as `coordinate * (1.0f / maximum) * scale`,
// `scale * (coordinate * (1.0f / maximum))` or `(1.0f / maximum) * coordinate * scale` 20/20/20, as
// `coordinate * ((1.0f / maximum) * scale)` 578 (1972 bytes); the reciprocal assigned inside the x product, after the
// coordinate 2, after `coordinate * scale` 2, after `scale * coordinate` 2, the last with y as `coordinate * inverse *
// scale` 2 (all same code); the reciprocal, or only the maximum, through a two-argument forceinline helper 2/2 (same
// code); the clamp as a macro 2 (same code); the numerator as the integer 1, 2 (same code), as a double 1.0, 561 (2044
// bytes, a double division). In every form the 1.0 of the first reciprocal is reached before the scale.
// Round 119 (m3 lane 9, fast, on the kept 25 body): the two offsets as one point2f pair 90, as a `real [2]` array 90:
// either gives retail's offset block instruction for instruction (first offset subtracted on the x87 stack ahead of
// both magnitudes, second offset by SSE), but the pair takes an 8-byte slot after the double angle, so every home
// below the axes moves down 4 and the axes and the double 8 (the pair named to sort first or last: 90/90). The two
// magnitudes as a point2f pair 51 (the offset is still forwarded to its use).
// Round 128 (m3 lane 9, fast, all on the fabs-at-each-use 2 form): fabsf for the offsets 2; the clamp as a single-exit
// if/else-if 577 (2048 bytes); the products written constant first (`scale * coordinate * boost`) 2 (reassociated, 1.0
// still first); a separate first/second boost local 2; the absolute angles written at each use 537 (1996 bytes).
// Diagnostic (plain, reverted): the scale literal used in a function added to the stub file (built without LTCG) 2: the
// link keeps the LTCG module's copy of the constant (our link map: src/unknown_157450.cpp's object), not the stub's. Retail's pool matches
// ours (1/255, 2^32, 0.5, 1.0, -0.5 at 0x45dbb4-0x45dbc4); only the scale lies outside it, in the library's data.
// Round 189 (m3 lane 5): on the fabs-at-each-use 2 form, the scale as `(1.0f / 32767.0f)` 2 (same code); the scale as a
// file-private named constant fast MATCH, plain 2 (re-measured with the map: the reduced image links no non-LTCG object ahead
// of the D3D state member, while the full link's 63rd object, a /GL- Havok file, already defines 1.0 in the first pass and no
// non-LTCG object defines the scale; the entry loads follow that symbol order, and retail's scale is a library's data defined
// ahead of 1.0). BLOCKED-BY the link's object order, not this source. On the kept 25 body: both absolute offsets declared
// after the magnitudes 530 (2000 bytes); offset and fabs through a two-use inline helper 405 (1996 bytes); the magnitudes
// first in the snap block 47. All restored.
// Round 116 (m3 lane 10, fast, on the kept 25 body): why retail computes the first offset ahead of the magnitudes: the
// offset must have two uses for VC not to forward it into its single `fabs`, which the at-each-use 2 form gives (its
// two fabs are CSE'd into the one stored absolute, as retail's `fabs; fst`); so that form is retail's source shape and
// only the link-order block keeps it from matching. Tried: the first absolute offset taken straight from
// `first_angle - table` with no offset local 25, both 405; the first absolute offset ahead of the magnitudes 342, both
// 531; the two angles renamed so they sort the other way (move/look) 25 (their homes stay swapped).
// Round 212 (m3 lane 4, fast unless marked): the fabs-at-each-use form re-measured plain 2 (only the two hoisted loads:
// ours 1.0 at 0x862fc8 then the scale at 0x8632bc, retail the scale at 0x43ba70 then 1.0 at 0x45dbc0, so in both builds
// the lower address loads first); on the kept body: each stick prepared in turn (quadrant, offset, magnitude) 415 (2028
// bytes); the second offset ahead of the first 25; each stick's snap step in its own block scope 25; both angles declared
// at the top of the controller block and assigned at the atan2 25 (all three the same code). All restored.
// Round 173 (m3 lane 12; fast unless marked): the two hoisted loads follow the first reference to each constant in the
// loop body, in the full link as well, so the link-order reading above does not hold: a probe store of `raw x * scale`
// into the output block at the loop top gives retail's load order plain and fast (482, the store is extra code), one
// between the trig and the maximum too (552), one at the end of the body does not (496). Retail's source reaches the
// scale before the first `1.0f /` without emitting code there; a one-use value is forwarded behind the reciprocal, so
// the reference has to survive forwarding. On the fabs-at-each-use 2 form: both sticks' axes stored as `raw * scale`
// ahead of the angle, then boosted and clamped 562 (1988 bytes, products ahead of the trig). On the kept body: the first
// offset read through a `real const &` before its fabs 2 (the offset block and angle homes become retail's, as the
// at-each-use form; a steering form, kept only with a match); on the 2 form, an unused `raw x * scale` local ahead of
// the angle 550 (1996 bytes, no flip: a dead reference does not count). Body unchanged.
// Round 228 (m3 lane 6, fast, all on the fabs-at-each-use 2 form): products as `raw / 32767.0f / maximum` (reciprocal
// made by the compiler) 20; the clamp testing the upper bound first 45; products as `boost * scale * raw` 2 (same
// code); the first stick's raw coordinates named as float locals for atan2 and the products 535; products as
// `raw / maximum * scale` 20. 1.0 still loads first in every form.
// Round 181 (m3 lane 16, h2m fast, all on the fabs-at-each-use 2 form): a `real` scale local at the function top (ahead of
// the loop) 2 (folded); products as `raw * scale * reciprocal` with the named reciprocal 2; products ending `/ 32767.0f`
// 2 (made the same multiply); the maximum named and the products as `raw / maximum / 32767.0f` 20 (the compiler's
// reciprocal then multiplies the coordinate from memory, registers move; 1.0 still first); the maximum as a local set
// by an `if` 7. 1.0 still loads first in every form.
// Round 230 (m3 lane 8, h2m fast, all on the fabs-at-each-use 2 form): products as `raw * scale / (s > c ? s : c)` with the
// maximum written in place 541 (2020 bytes); the boosted products stored into the axes and clamped in place afterwards 525
// (2028 bytes); the scale as `(real)(1.0 / 32767.0)` 2; the maximum as an if/else local 2; the trig magnitudes written in
// place in the maximum 2 (all three the same code). 1.0 still loads first; retail reloads only the scale (xmm7) near the
// loop's end, 1.0 stays in xmm6, so the two entry loads are the only difference left.
// Round 191 (m3 lane 12, h2m fast, on the kept 25 body): both magnitudes through the existing magnitude2d 26; the two
// offsets in one declaration 25 (same code); each quadrant written as a sum `(x < 0) + 2 * (y < 0)` 347; each stick's
// quadrant declared just ahead of its own offset 410 (2028 bytes); the table indexed by the quadrant expression with no
// quadrant local 402 (2016 bytes). Diagnostic (reverted): the at-each-use 2 form with the scale as an extern constant
// defined in an early-linking source 9 (an extern is no longer a known value, so each product multiplies by the scale
// first). Link reading for the two entry loads: our 1.0 resolves to the graphics library's object and the scale to the first
// LTCG object that uses it; with no data dependency between the two hoisted loads they keep the order their symbols
// were created in, which source in this file cannot change.
// M3 lane 1 r176 (fast with 0x12b450/0x12b690, both MATCH each run; on the kept 25 body): both quadrants as long
// 352; the first absolute offset as `fabs((double)first_offset)` 25 (same code); that absolute declared at the top of
// the snap block and assigned in place 25 (same code); both magnitudes summed x first 25 (same code); the first
// absolute offset taken from `first_angle - table` with the offset local dropped and the second offset kept 334 (2016
// B). The first offset is still forwarded into its one fabs behind the magnitudes.
// M3 lane 6 r253 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; all on the fabs-at-each-use 2 form,
// re-measured 2): the reciprocal through a one-argument inline helper taking the angle, marked forceinline 2, as a plain
// static function defined after this function 2, defined ahead of it 2 (all the same code: where the helper stands does
// not move the constants); a whole-stick forceinline helper taking the raw pair's address, the axes and the scale as an
// argument, scale last or first, 537/537 (1996 bytes: 1.0 still first, the scale and -1.0 then both held in registers);
// a per-axis forceinline helper taking (raw short, boost, scale) 2 (same code). Back-end reading: every float literal
// gets an entry definition in the reverse of its first appearance in the optimized body (1.0, scale, -1.0, 1/255, 0 ...),
// and the two that stay in registers are loaded in first-appearance order; an argument or a helper's position is
// propagated away before that numbering. With the scale as a file-private named constant the two entry definitions swap
// when this file's own symbol is older than the 1.0 literal: MATCH on a one-function image, 2 with the two callers
// listed and in the full image, where an earlier object already holds 1.0 (re-measured; lane 5 r189's reading).
// M3 lane 13 r168 (h2m fast with 0x12b450/0x12b690, both MATCH each run; on the kept 25 body): the snap products
// written constant first, `1.0f - 1.637f * absolute`, 25; the second offset after both magnitudes 25; both offsets and
// both magnitudes in second-first order 25 (all three the same code); the sign factors as `-1.0f : 1.0f` 656 (1908 B);
// the two quadrants in second-first order 29.
// M3 lane 7 r241 (fast screen with 0x12b450/0x12b690, both MATCH each run; on the kept 25 body): the trigger conversions
// moved ahead of the first stick 583 (1984 B); the clamp as a single-exit if/else-if with a result local 579 (2048 B);
// both maxima written `c < s ? s : c` 25; the clamp taking its bounds as defaulted parameters 25; the first atan2 result
// named as a double with the real angle converted from it 25 (the last three the same code).
// M3 lane 3 r324 (fast with 0x12b450/0x12b690 MATCH; control 25, the fabs-at-each-use form re-measured 2). Forms: the
// controller loop as `for (long local_0 = 0; local_0 != NONE; )` 25, on the at-each-use form 2; the input state chosen
// by an if/else-if chain (NULL, the shared state, the indexed state) 25, on the at-each-use form 2; the second stick's
// absolute offset also written at each use (both sticks alike) on the at-each-use form 2 (all the same code). Only the
// two hoisted constant loads differ in each 2.
// M3 lane 16 r205 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; control 25): the first absolute offset as a
// ternary negation (`offset < 0.0f ? -offset : offset`) 501 (2040 B), `offset > 0.0f ? offset : -offset` 501, both
// sticks that way 564 (2076 B); the first absolute offset taken right after the first offset (ahead of the second
// offset and the magnitudes) 334 (2016 B); offsets and magnitudes per stick (first offset, first magnitude, second
// offset, second magnitude) 25 (same code). On the fabs-at-each-use 2 form the allocator numbers 1.0 candidate 37 (27
// references) and the scale as candidate 112 (4 references), both live through the loop; a forced-ranking search
// (12 single decisions) leaves the two entry loads, the first difference, in the first scheduler region.
// M3 lane 2 r169 (reduced-image screen; control 25, the fabs-at-each-use form re-measured 2 with 0x12b450/0x12b690
// MATCH; every form below on that 2 form). Allocator trace of the 2 form: the float literals are candidates created in
// first-appearance order (1.0f, the scale, -1.0f, ..., zero) and stamped in the reverse, the entry loads come out by
// falling stamp (1.0f, scale, zero), and the scale's register copy is a separate late-numbered candidate live through
// the whole loop like 1.0f; so only the scale appearing ahead of the first `1.0f /` in the optimized body gives
// retail's entry pair, as the earlier rounds found. Forms: the no-input arm written first (`if (!local_1) { clear }
// else { ... }`) 546; the scaled coordinates in named locals ahead of the angle, boosted by `*=` and then clamped 521
// (frame 0x48, the scale no longer held in a register); the input state chosen by one nested conditional expression 2
// (same code); the scale folded into the boost (`scale * (1.0f / maximum)` with the maximum named) 529 (1988 B); the
// products written `scale * (coordinate * boost)` 2 (same code). Diagnostics (dead probe locals at the function top,
// restored at once): 1-5 of them 2 each, 6-7 3, 8-9 4, 10-16 537 (1996 B): the symbol count moves other things in
// steps of two but never the entry pair (first difference +0xc in every one).
// M3 lane 8 r257 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; control 25, the fabs-at-each-use
// form re-measured 2: only the two entry loads). Forms: each stick's angle, boost and two clamped products in one
// file-local helper taking the raw pair's address and the axes (the scale literal inside it, the angle returned),
// called for both sticks, as a forceinline on the at-each-use form 537 (1996 B: 1.0 still first, the scale and -1.0
// then both held in registers), on the kept body 538, as a plain `inline` 797 (1772 B: called, not expanded); the
// first stick's raw coordinates read once into named `short` locals for atan2 and the products 604 (1948 B) on
// either body (the conversions are then shared and the products move ahead of the trig). Body unchanged.
// M3 lane 4 r281 (reduced-image screen; control 25, the fabs-at-each-use form re-measured 2: only the two entry loads).
// Retail's scale literal at 0x43ba70 has two readers in the video library's own code besides the game's three, so the
// link took that library object's copy; our link has no such object. Forms, all on the at-each-use form and all the
// same code (2): a per-axis forceinline helper (raw short, boost) holding the scale literal and the clamp; a
// forceinline unit helper returning `raw * scale` with the products as `boost * unit(raw)`; the boosted product stored
// into the axis and then scaled and clamped from the axis; the boosted product rounded to real ahead of the scale; a
// forceinline scaled-clamp helper with the scale as a defaulted second parameter. Still BLOCKED-BY the link's inputs.
// Signed snap windows for first/second/both sticks 512/479/546, center-minus-angle 546,
// shared window predicate 546, weights alongside signed tests 486. Weight-output queries
// using absolute/signed tests 458/485. Existing gamepad-state getter 578, with per-use
// absolutes 578, with native stick and trigger fields 578. Two-axis conversion loop 577,
// also 577 with per-use absolutes. The getter stays a call and the loop grows the frame to 0x50.
// The entry constant loads and first angular subtraction still differ. Heading-vector conversion 570.
// Shared planar scale for the boundary gain 324, device units 521, and both 516. Restoring the signed snap
// direction's magnitude 651, with absolute offsets at use 651, with planar device conversion 576. Heading
// conversion with planar boundary gain 588, with snap absolutes at use 570.
// Magnitude of the signed attenuation at use 481, weighted once on acceptance 463, magnitude prepared
// before the test 335, signed product kept across it 504, weight by side of the diagonal 491. Clamping
// in device units 573, direct saturated endpoints 180, device clamp with snap distances at use 573.
// Angular distance by ordered subtraction 550, upper minus lower 460, oriented by side of center 537.
// Vertical or horizontal center banks 390/394. Selected value, reflected center or 2D sign table
// 512/492/404. Per-stick subtraction using the vertical or horizontal bank 399/401. Adding the positive
// center below the horizontal axis 504. Reusing quadrant bits for the signed magnitudes 679. The vertical
// bank keeps retail length but puts the first angle at ESP+0x28. The entry scale still loads second.
// Choosing the near axis from the quadrant and signed offset scored 576, from the two signs 602,
// or against the selected center 567. Orienting the subtraction toward horizontal scored 562. Reflecting opposite-sign offsets
// scored 619. Absolute heading and center spans gave 531, retaining
// both spans for the test 539, orienting the spans 535. Clipping unsigned device magnitudes
// before restoring their signs scored 577, or 568 with magnitudes prepared ahead of the gain.
// Per-use snap absolutes gave the same scores. The latter keeps the frame but loses the scale load.
// Taking the magnitude before or after the signed boundary reciprocal scored 585/585. Dividing the
// signed unit edge by the boundary scored 545. Choosing the boundary by squared components scored
// 609/559 for magnitude or signed-unit division. Signed or absolute device-quantum division scored
// 328/530, the projected device span 563. With snap distances at use the two reciprocal forms
// scored 583/583, signed-unit division 544, signed-quantum division 306. The quantum and span
// divisions round at a different stage. The two original entry loads still differ.
// The two entry constants still load in reverse order and the first offset is forwarded. Squared
// angular windows 534, remaining margin for admission 360, attenuation from the remaining margin
// 186, distance in falloff units 371, fraction of each snap window 457, strength at the window
// boundary 449, branchwise device-quantum division 576, same division with per-use angular
// distances 576, branchwise edge reciprocal on the quantum 576, same reciprocal with per-use
// distances 576.
// Signed output and quadrant from raw, unboosted unit, or boosted unclamped coordinates scored
// 656/614/556, also boosting the unit coordinates 577. Raw or unit quadrant alone scored 553/599,
// unclamped or raw restored signs 493/590, unit polarity with per-use snap distances 615. Horizontal
// sector before offsets, after headings, or before offsets with per-use distances scored 432/579/432.
// Compact unit quadrants for the table, for restored signs too, or before the boundary division scored
// 429/624/437. Keeping the selected center, keeping the offset at heading acquisition, or using the same
// unit coordinates for the quadrant and the boosted products scored 594/428/561. Unboosted
// unit-coordinate polarity gives the two retail entry loads but reserves 0x58 bytes.
// One-sided saturation using the unit-coordinate sign before the gain or heading scored 650/645, raw sign 615.
// Choosing the clipped endpoint by magnitude from those same signs scored 718/707/653. Projecting onto the
// signed endpoint scored 648/649 (device scale first, frame 0x50). Sign or magnitude clipping with snap
// distances at each use scored 649/718. Saving absolute headings together or per stick before reusing
// the angles for diagonal offsets scored 357/357 (retail length, frame 0x38), saving sectors 452/436.
// Taking absolute headings after the subtraction scored 491, taking the relative magnitude in place
// 366. Saved headings or sectors with snap distances at use scored 357/452. Signed binary fractions
// with endpoint correction after the gain scored 540, also used for heading 543, read before the
// gain 594. A full-span boundary gain scored 560, sharing fractions with heading 553, fractions
// for heading alone 544. With distances at use, endpoint correction and full-span gain scored
// 541/562 for the products and 551/552 for heading and products. The product-only gain loaded 1/32768 and -1.
// Sharing those fractions with the headings restored both retail entry constants but added a 32768 load.
// Lower signed boundary before or after selection scored 557/561. Positive and negative supporting edges,
// signed edge division, negative edge distances or signed component carried to division scored 604/593/621/680.
// Float or double power inverses scored 683/683, integer powers on float or double 619/692,
// with the branch choosing the power or with snap distances evaluated at use 619/619.
// Calibrated full travel in the gain, saturation and output scored 25/25/25. At-use distances with
// the calibrated gain or saturation scored 2/2. Lower or signed supporting edges with at-use distances scored 556/592.
// Scalar SSE boundary division, device multiplication, both, shared operands, or a scalar maximum scored 569/593/600/598/558.
// SSE division or shared operands with at-use distances scored 571/599.
// Degree-derived windows with a divisor or a rounded reciprocal scored 25/25. Table-based sector bounds alone,
// with that divisor, or with at-use distances scored 25/25/2. Wide degree gates using absolute error,
// signed error, or signed error and degree sectors scored 349/346/359.
// Full angular span for gate and response, response only, signed gate, or gate only scored 340/344/547/344.
// Signed error divided by the common window, or division with at-use distances, scored 481/2.
// The 2-point forms still load unity before the device step. NOT kept: repeated angular-distance calculation.
// Wide absolute of a real offset, rounding the distance, loss or response, scored 521/521/521.
// A rounded gate with wide loss or response scored 521/521. A direct absolute gate with stored
// distance scored 10. With double subtraction those six forms scored 509/558/558/569/569/532.
// Sharing component squares for radius and fallback, by direct comparison, saved direction or signed
// excess, scored 380/330, 482/514, 538/551 (stored/direct gate). Absolute sizes scored 282/422,
// 392/390, 473/515. A saved direction can put +1 and -1 in the retail entry registers.
// Projecting a device count onto both edges, the larger edge or only the chosen arm scored
// 532/534/572/572, 518/519/576/574, 518/519/549/549 (real then double, saved/at-use distances).
// Signed projections scored 533/535/569/569, a separate gain per projected edge 533/535/567/565.
// Projecting both edges as real loads the retail constants in order but adds an x87 multiply after each trig absolute.
// NOT kept: the 10-point form repeats the absolute at the gate. The subtraction precedes both
// square roots, but the entry loads and eight stack-slot operands still differ.
// Selecting the unscaled divisor by one-count projections, by reciprocal branch, by signed projections,
// in double, or by a projected point scored 543/536/579/545/576. With angular distances at use those
// scored 540/536/579/542/573. Selecting by raw, unit-space, or shared product samples with a trig
// comparison on diagonals scored 672/711/693 with either distance form.
// A minor radius, radial loss, radial slope, or signed radii computed on admission scored 444/435/435/680,
// before admission 555/559/559/623. Centered and heading-relative windows scored 621/632, translated
// sector edges 680, reconstructing the sector heading 607. Range decoding for triggers, unit sticks,
// boosted sticks, centered samples, signed magnitudes, both inputs, or one device count scored
// 658/710/728/762/852/836/25; with distances at use 635/710/728/762/852/836/2. NOT kept: the
// two-point form repeats the angular absolutes and still loads unity before the device quantum.
// With stored / at-use snap distances, direct cardinal pairs scored 656/656, unit limiting
// projection 734/733, separate horizontal and vertical axes 701/701, and centered pairs 572/591.
// Cardinal unit gain scored 553/595, inverting only nonunit boundaries 550/549, and an unboosted
// coordinate when its companion is zero 615/615. The extra negative device code, symmetric
// sample clipping and both travel endpoints scored 588/595, 543/544 and 608/640.
// The lesser of two signed response ramps, a reflected half ramp, distance from the nearer window
// edge, and strength from that edge scored 450/601/604/563. The device step still loads after unity
// in the opening body, and the first angular subtraction follows the two square roots.
// Wide unit-coordinate bearings from the device step or full-travel division scored 552/552,
// sharing the unit inputs with the boosted output 598/598. Diagonal projection and two-sided
// cone gates scored 586/599, raw or unit amplitudes 654/572, shared wide inputs 564, and a
// sine gate 529. Reflecting horizontal counts, boosted or clamped values, both pre-snap
// axes, or both layout inputs scored 622/565/553/516/332. The two entry loads still differ.
// Selecting the nearer square-face intersection scored 677, with explicit parallel cases 633,
// with double reaches 701. One-count intersections selecting the divisor scored 709/686
// in real/double, or 645 as the sample gain. Clipping against the other face in unit, one-count
// or double one-count space scored 612/624/617. Unit reaches selecting the divisor scored 711.
// Returning admission and the angular distance, storing distance only on admission, or returning
// distance with admission as an output scored 25/25/25. Measuring from the center in the query
// scored 405, signed admission 546, an optional distance or strength 495/516, a clipped distance 25.
// At 25 the first offset follows both roots. At 516 the entry puts unity in XMM7 and the step in XMM6.
// M3 lane 5 r287 (fast screen with 0x12b450/0x12b690, both MATCH each run; control 25): case 0 sharing the default arm
// (their stores are the same) 574 (1939 B); the reverse flag as one `||`/`&&` expression 133 (2020 B); fabsf for both
// offsets 25 and the magnitudes' squares written x first 25 (each the same code); `long` quadrants 352. No lower score.
// M3 lane 3 r352 (fast screen with 0x12b450/0x12b690, both MATCH each run; control 25; each form on the 2-point body
// that writes the two angular absolutes at each use, re-measured 2): the reciprocals with a double literal (`1.0 /`)
// 561 (2044 B); the device step as a double literal in the four products 606 (2052 B); the products as `step * (raw
// * gain)` 2 (same code); the step as a `const real` named at the function's top 2, as a plain `real` local set just
// ahead of the first reciprocal 2 (both the same code: a named constant is not a reference that moves the hoisted
// load); the products as `raw / larger * step` with the larger of the two absolutes named 20 (2012 B: the compiler
// forms the same reciprocal itself, still loading 1.0f ahead of the step, and the first stick's registers move);
// as `raw * step / larger` 20. The two entry loads stay reversed in every one. Body unchanged.
// M3 lane 2 r192 (fast screen with 0x12b450/0x12b690, both MATCH each run; control 25, the at-each-use body re-measured
// 2: only the two entry loads). The input-state pick through the existing gamepad-state getter 0x1249a0 with `inline`
// on that getter's definition (its file is built /Ob1, so without the keyword the call stays: 578 at 1980 B) 25, on
// the at-each-use body 2 (each the same code as the hand-written pick; 0x1249a0, 0x1e83c0 and 0x1907d6 MATCH): a
// match-only change to the getter, not kept. Diagnostics on the at-each-use body (reverted), looking for a value
// numbered ahead of 1.0f and removed before allocation that would hand the scale's register copy a lower number: a
// second pointer to the output block built from the same expression and used for one store 3 (the block's `add`
// becomes a `lea`), a second pointer to the preferences used for one test 29, one or both of the boolean stores
// through a file-local inline taking the field's address 2, a second pointer to the input state for one trigger read
// 2 (the last three the same code). The entry pair does not move in any of them. Body unchanged.
// M3 lane 2 r193 (fast screen with 0x12b450/0x12b690, both MATCH each run; control 25): the snap test on `fabs(first_offset)`
// written in the condition with the named absolute declared inside the arm for the two products 366 (2024 B: the test's
// fabs and the arm's are not merged), both sticks so 404 (2024 B); both offsets `real const` 25; the first stick's
// quadrant centre read into a named local ahead of its offset 25; both centres through a file-local inline accessor on
// the quadrant 25 (the last three the same code). Body unchanged.
// M3 lane 11 r210 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; control 25): both absolute offsets as
// `offset < 0.0f ? -offset : offset` 564 (2076 B); both absolute angles so 580 (2028 B); both absolute angles through
// `fabsf` 25; both absolute offsets declared bare at the top of the snap block and assigned where they were 25; the first
// offset in two steps (`first_offset = first_angle; first_offset -= table[quadrant];`) 25 (the three 25s the same code:
// the offset is still forwarded into its one fabs). Body unchanged.
// w3e r1320 (fast with 0x12b450/0x12b690/0x218510, all MATCH; control 25). LEAD, not kept without a byte match (ruling
// on #1879, as for lane 2 round 192): each offset's `(real)fabs(offset)` written at its three uses (the gate and the two
// snap products) in place of a named absolute is 2 (2012 B; only the two hoisted constant loads differ, the link-order
// block above). The recorded `raw / larger * step` with a named larger absolute (20) is not plain: it scores above 2
// and the named larger exists only to move registers.
// M3 lane 11 r215 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; every form on the fabs-at-each-use
// body, re-measured 2). A forced-ranking search over scheduler decisions finds one byte match: the scale's entry load
// given one more level of height. The three entry loads (1.0, the scale, zero) have equal priority and go out in
// code-generation order, which follows the constants' stamps. Forms, all 2 (same code): both reciprocals through a plain
// function in another file, inlined at link; the products as `raw / 32767.0f * boost`; the scale bound to a
// `real const &` at the top of the stick block; the controller loop as a do-while; the clamp helper plain `inline`.
// Body unchanged.
// M3 lane 6 r298 (fast screen with 0x12b450/0x12b690, both MATCH each run; control 25, the at-each-use form re-measured 2):
// on the at-each-use form the scale and the reciprocal's 1.0 as file-scope named constants, the scale defined first, 2 (same
// code: both fold into the shared literals, the entry pair unchanged); on the kept body the quadrants built by `|=` under
// two ifs each 387 (1988 B); the clamp helper as two early returns 25 (same code); the clamp tests as `<=` / `>=` 41; both
// gates as `!(absolute >= limit)` 343 (2020 B). Body unchanged.
// M3 lane 7 r285 (fast screen with 0x12b450/0x12b690, both MATCH each run; control 25, the at-each-use body
// re-measured 2). The link map gives the entry pair's cause: the constants are laid out in creation order, and ours
// takes the 1.0 from a graphics library object (pre-defined, so created first) while the 1/32767 scale is first created
// by the link-time compile of 0x157450's file; retail takes the scale from the video library's own data (0x43ba70, a
// library object our link replaces with stubs) and the 1.0 from the link-time constants (0x45dbc0, beside this
// function's). So retail's scale was created first, and no source form in this file can move it. On the at-each-use
// body: the clamp helper defined after this function (declared ahead) 2; that with the scale as a named `real const`
// at the function's top 2 (both the same code). On main: both absolutes taken straight from the subtraction ahead of the
// magnitudes (no offset locals) 531 (2000 B); both absolutes named right after the offsets 531 (2000 B); the snap
// block (gate, arms, fallback, clamps) through one inline called for each stick 538 (1996 B). Body unchanged.
// M3 lane 8 r293 (fast screen with 0x12b450/0x12b690, both MATCH each run; control 25, the at-each-use body re-measured
// 2: only the two entry loads). On the at-each-use body: the clamp helper taking its value by `real const &` 2; the
// quadrant table defined after this function (declared ahead) 2; only the reciprocal's numerator as a file-scope named
// constant 2 (folds into the literal); the whole per-controller body as a new forced-inline helper taking the input
// state and the index 2 (the four the same code); the next controller index computed at the top of the loop body 551
// (2028 B). On main: the clamp helper taking `real const &` 26. Body unchanged.
// M3 lane 5 r307 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; control 25). Link order: objects link
// sorted by name, and the video library's stub object links 1824th of 1888, long after the first non-link-time object
// that defines 1.0, so a literal in a stub cannot be created ahead of it. Forms on the kept body: both offsets declared
// bare at the top of the snap block and assigned in place 25; the four plain sign products written magnitude first 25;
// both magnitudes ahead of both offsets 25; the quadrant-centre table as a static const local of the snap block 25
// (the four the same code); both quadrants with the y term first 33. Body unchanged.
// M3 lane 14 r212 (reduced-image screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25): both
// absolute offsets taken straight from the subtraction where the body names them, no offset locals, 405 (1996 B); each
// offset declared just ahead of its absolute, after the magnitudes, 405 (1996 B); both magnitudes ahead of the
// quadrants 47; the stick-layout preference read from its field at the snap test and the switch, no short local, 25
// (same code); the inversion flag as one `a || b && call` expression 133 (2020 B). Body unchanged.
// M3 lane 12 r244 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; control 25): both absolute offsets
// `real const` 25; the first offset typed `double` 25; the first absolute offset assigned inside its gate's test 25 (the
// three the same code: the offset is still forwarded into its one fabs); the first offset declared between the two
// quadrants 410 (2028 B); each stick's `1.0f - absolute * 1.637f` named once ahead of its inner angle test 494 (2032 B).
// Body unchanged.
// M3 lane 6 r304 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; control 25): the second stick's
// absolute offset written at its three uses with the first stick's named 25; both angles declared at function scope
// ahead of the controller loop and assigned at the atan2 25; both axis pairs declared at function scope 25; both angles
// `real const` 25 (the four the same code as main); the two axis pairs as one `point2f [2]` array 35. Body unchanged.
// M3 lane 7 r288 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; control 25). On the kept body:
// both quadrant centres bound to `real const &` ahead of the offsets 25; both gates written threshold first 25; both
// centres read as `*(g_4570a0 + quadrant)` 25; both offsets as `-centre + angle` 25 (the four the same code: the first
// offset is still forwarded into its one fabs); both magnitudes kept as `double` 554 (2012 B). Body unchanged.
// M3 lane 11 r224 (reduced-image screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25). On the
// kept body: the larger absolute named with the products as `raw * scale * (1.0f / larger)` 43 and as `scale * raw *
// (1.0f / larger)` 43 (the scale's first reference ahead of the reciprocal's 1.0 in one expression; the entry loads
// keep their order, so it follows the constants' symbol order, not reference order); the larger absolute chosen by an
// `if` 30; the larger absolute named for `1.0f / larger` 25; the products as `raw * scale * axis_scale` 25 (the last
// two the same code). Body unchanged.
// M3 lane 3 r372 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; control 25): both quadrants typed
// `byte` 27; both magnitudes `real const` 25; the second absolute offset named beside the first, after both magnitudes
// and ahead of the first gate, 530 (2000 B); both offsets declared bare at the top of the controller block and assigned
// in place 25; both absolutes assigned from `fabs` without the `(real)` cast 25 (the 25s the same code). Body unchanged.
// M3 lane 6 r308 (fast screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25). Reading: the first
// offset has one use, in the same block, so it is forwarded into its fabs after both magnitudes; the second's use sits in
// a later block, so it is computed early and spilled (both builds). Forms: both absolute offsets through `fabsf` 25; the
// two offset statements swapped 25 (both the same code); both quadrants `long` 352; both magnitudes through the shared
// 2-D magnitude helper 26 (the sum still y first, the offset still late, one store moves); both axis pairs typed as the
// shared 2-D vector (i, j members) 25 (same code). Body unchanged.
// M3 lane 6 r309 (reduced-image screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25). Retail's
// listing: the first offset's `fld angle; fsub centre` sits ahead of the magnitudes and stays on the x87 stack until its
// `fabs`; ours moves the subtraction down to the `fabs`. Forms: the first gate as a signed window test on the offset
// (`> -limit && < limit`) with the named absolute for the products 512 (2040 B); the first absolute offset named right
// after its offset, ahead of the second offset, 334 (2016 B); named after both offsets, ahead of the magnitudes, 342
// (2016 B); the first offset reassigned to its absolute and copied into the named absolute 25 (diagnostic, same code);
// the quadrant-centre table without `const` 25 (same code). Body unchanged.
// M3 lane 13 r221 (reduced-image screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25): the four
// stick coordinates read through the input state's thumbstick array 25 and the two triggers through its analog button
// array 25 (both the same code, kept as named fields; the per-button time stays a raw word read, since a typed read
// would index past the 8-entry analog array); the next controller index as one conditional expression 53; the
// preferences pointer declared ahead of the output pointer 135; both axis pairs declared after the two pointers 25
// (same code). Still BLOCKED-BY the link order of the two hoisted constants.
// M3 lane 5 r316 (reduced-image screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25): the snap
// block per stick (first offset, first magnitude, second offset, second magnitude) 25; per stick magnitude first 25;
// both attenuations as `1.0f - absolute / 0.6108652353286743f` (the 1.637 factor is the reciprocal of the first
// stick's 35-degree window, and the second stick uses it too) 25 (the three the same code: the division folds into the
// same product); the first absolute angle named beside its absolute offset, ahead of the gate, 468; both so 472 (2020 B).
// Body unchanged; still BLOCKED-BY the link order of the two hoisted constants.
// M3 lane 8 r306 (reduced-image screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25): each
// stick's quadrant and offset through a new file-local always-inline (axes pointer, angle) returning the offset from
// the quadrant centre, called for both sticks, 410 (2028 B), with the axes by value 552 (2068 B); the two angles as a
// `real [2]` array 36; the angles and the offsets as two-element arrays 90; angles, offsets and magnitudes as
// two-element arrays 90 (first +0x8). Body unchanged; still BLOCKED-BY the link order of the two hoisted constants.
// AC676: with snap absolutes at use, converting both coordinates between edge selection and the
// reciprocal still loads 1.0 into XMM7. Unit axes/separate point 540/540, both multiplied in place
// 576, both divided in place on axes/separate point 575/522. Applying the gain with planar_scale
// from the unit point/in place 576/576, scaling raw counts from a point/in place 559/571, both
// stages through planar_scale 575.
// Vertical scale before the reciprocal and x at the clamp 504, x scaled just after the reciprocal
// 506, x corrected before its final scaling 504. All three get XMM7 then XMM6 with the right
// values at 2012 bytes, but also hoist -1.0 into XMM5 at +0x19.
// Early y only on the first stick 473 (entry loads agree, x reuses ESP+0x24 at +0x71). Both early
// y samples in scalars or converted by division 504/504.
// With only the first y early, read raw x into the point first 131 (both slots correct, first
// +0xbd at the loaded sine magnitude), raw point shared with atan2 72 (0x48 frame).
// From the 131 form, first gain applied in place on x/both axes 131/521, scalar x count and y
// fraction 473. The x-only correction generates the same extra copy before the x clamp.
// M3 lane 2 r224 (reduced-image screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25). Reading: the scale's
// and 1.0's first uses share one block (the reciprocal and the products), so the entry pair follows the constants'
// symbol order; only a use in an earlier block flips it. Forms: both quadrants `char` 27; both angles declared
// second-first at the top of the controller block and assigned at the atan2 25 (same code); every sign factor as
// `x >= 0.0f ? 1 : -1` 85; the layout preference in a `long` local 137; both fallback tests as `fabs(y) < fabs(x)` 278
// (2016 B). Body unchanged; still BLOCKED-BY the link order of the two hoisted constants.
// M3 lane 11 r236 (reduced-image screen with 0x12b450, 0x12b690 and 0x218510, all MATCH each run; control 25): the first
// stick's absolute offset written at its three uses with the second stick's named 2 (the reverse of r304's 25); the
// named absolute kept for the gate and `fabs(offset)` written in the two snap products, first stick 2, both sticks 2
// (each gives the offset a second use, so its subtraction stays ahead of the magnitudes; a mix of a named value and
// at-use reads, not kept without a match); both absolutes bound to `real const &` 25; the first absolute declared at
// the controller block's top and assigned in place 25 (both the same code). As before, any form
// with two uses of the offset leaves only the two hoisted constant loads. Body unchanged; still BLOCKED-BY the link
// order of the two hoisted constants.
// M3 lane 8 r310 (reduced-image screen with 0x12b450/0x12b690/0x218510, all MATCH each run; control 25): quadrants as
// `(x < 0.0f) | ((y < 0.0f) << 1)` 348 (2016 B); the two angle locals renamed for the move and look sticks 25; every
// first/second local renamed the same way 25 (the homes do not follow names); the offsets written `-(centre - angle)`
// 340 (2020 B); `fabs((double)offset)` 25 (the 25s the same code). Body unchanged; still BLOCKED-BY the link order of
// the two hoisted constants.
// First stick with raw x and unit y, dividing both by the edge or only y 131/131, only x 523.
// Unit x and raw y by gain/division 520/520. Shared g_45dbc0 for positive unity with snap
// distances at use/stored 224/247, dividing by both edges with distances at use 556.
// Converting x into the point after edge selection with y fetched at its clamp 4, correcting x
// in place 470, dividing x or both by the edge 497/497, x before selection 534, x by full-travel
// division with gain first 4. NOT kept: the 4s reverse the entry loads and the first x multiplies
// and repeat the angular absolutes. The 131s load y ahead of the x clamp.
// M3 lane 15 r223 (reduced-image screen with 0x12b450/0x12b690, both MATCH each run; on the kept 25 body): the first
// snap test on `fabs(first_offset)` with the absolute named inside the arm 366 (2024 B); the same for the second stick
// 384 (2024 B); the clamp helper as plain `inline` 25 (same code); case 0 folded into the default 574 (1939 B: the
// table loses an arm); the active flag stored without its test 125 (2032 B). Body unchanged; still BLOCKED-BY the
// link's inputs for the two entry loads.
// @retail 0x217c40 standard
void function_217c40(void)
{
    long local_0 = 0;
    while (local_0 != NONE)
    {
        s_input_state *local_1 = NULL;
        if (g_4e61cc[(short)local_0])
            local_1 = g_4e61b9 ? &g_4e630c : &g_4e61dc[(short)local_0];
        if (local_1)
        {
            point2f first_axes;
            point2f second_axes;
            s_217c40 *local_21 = &((s_217c40 *)(g_51ea18 + 0x70))[local_0];
            s_gamepad_preferences *local_20 = &((s_gamepad_preferences *)g_51ea18)[local_0];
            real first_angle = (real)atan2((real)local_1->thumbsticks[1], (real)local_1->thumbsticks[0]);
            real local_6 = (real)fabs(sin(first_angle));
            real local_7 = (real)fabs(cos(first_angle));
            real axis_scale = 1.0f / (local_6 > local_7 ? local_6 : local_7);
            first_axes.x = function_217c41((real)local_1->thumbsticks[0] * axis_scale * 0.000030518509447574615f);
            first_axes.y = function_217c41((real)local_1->thumbsticks[1] * axis_scale * 0.000030518509447574615f);
            real second_angle = (real)atan2((real)local_1->thumbsticks[3], (real)local_1->thumbsticks[2]);
            real local_15 = (real)fabs(sin(second_angle));
            real local_16 = (real)fabs(cos(second_angle));
            axis_scale = 1.0f / (local_15 > local_16 ? local_15 : local_16);
            second_axes.x = function_217c41((real)local_1->thumbsticks[2] * axis_scale * 0.000030518509447574615f);
            second_axes.y = function_217c41((real)local_1->thumbsticks[3] * axis_scale * 0.000030518509447574615f);
            for (long local_22 = 0; local_22 < 16; local_22++)
            {
                long local_23 = (byte)local_20->button_map[local_22];
                local_21->field_0[local_22] = local_1->values[local_23];
                local_21->field_10[local_22] = *(word *)((byte *)local_1 + local_23 * 2 + 0x20);
            }
            local_21->field_30 = local_1->analog_buttons[6] * 0.003921568859368563f;
            local_21->field_34 = local_1->analog_buttons[7] * 0.003921568859368563f;
            local_21->field_4e = false;
            long local_24 = 6;
            if (local_20->button_map[7] == 6)
            {
                local_24 = 7;
                local_21->field_4e = true;
            }
            local_21->field_4c = 6;
            for (long local_25 = 0; local_25 < 16; local_25++)
            {
                if ((byte)local_20->button_map[local_25] == local_24)
                {
                    local_21->field_4c = (byte)local_25;
                    break;
                }
            }
            local_21->field_4d = 4;
            for (long local_26 = 0; local_26 < 16; local_26++)
            {
                if (local_20->button_map[local_26] == 1)
                {
                    local_21->field_4d = (byte)local_26;
                    break;
                }
            }
            short local_27 = local_20->unknown18;
            if (local_27 == 2 || local_27 == 3)
            {
                short first_quadrant = (first_axes.x < 0.0f ? 1 : 0) | (first_axes.y < 0.0f ? 2 : 0);
                short second_quadrant = (second_axes.x < 0.0f ? 1 : 0) | (second_axes.y < 0.0f ? 2 : 0);
                real first_offset = first_angle - g_4570a0[first_quadrant];
                real second_offset = second_angle - g_4570a0[second_quadrant];
                real first_magnitude = (real)sqrt(first_axes.y * first_axes.y + first_axes.x * first_axes.x);
                real second_magnitude = (real)sqrt(second_axes.y * second_axes.y + second_axes.x * second_axes.x);
                real first_absolute_offset = (real)fabs(first_offset);
                if (first_absolute_offset < 0.6108652353286743f)
                {
                    real first_absolute_angle = (real)fabs(first_angle);
                    if (first_absolute_angle < 0.7853981852531433f || first_absolute_angle > 2.356194496154785f)
                    {
                        first_axes.x = (first_axes.x < 0.0f ? -1 : 1) * first_magnitude;
                        first_axes.y = (1.0f - first_absolute_offset * 1.6370222568511963f) * (first_axes.y < 0.0f ? -1 : 1) * first_magnitude;
                    }
                    else
                    {
                        first_axes.y = (first_axes.y < 0.0f ? -1 : 1) * first_magnitude;
                        first_axes.x = (1.0f - first_absolute_offset * 1.6370222568511963f) * (first_axes.x < 0.0f ? -1 : 1) * first_magnitude;
                    }
                }
                else if (fabs(first_axes.x) > fabs(first_axes.y))
                {
                    first_axes.x = (first_axes.x < 0.0f ? -1 : 1) * first_magnitude;
                    first_axes.y = 0.0f;
                }
                else
                {
                    first_axes.y = (first_axes.y < 0.0f ? -1 : 1) * first_magnitude;
                    first_axes.x = 0.0f;
                }
                first_axes.x = function_217c41(first_axes.x);
                first_axes.y = function_217c41(first_axes.y);
                real second_absolute_offset = (real)fabs(second_offset);
                if (second_absolute_offset < 0.1745329201221466f)
                {
                    real second_absolute_angle = (real)fabs(second_angle);
                    if (second_absolute_angle < 0.7853981852531433f || second_absolute_angle > 2.356194496154785f)
                    {
                        second_axes.x = (second_axes.x < 0.0f ? -1 : 1) * second_magnitude;
                        second_axes.y = (1.0f - second_absolute_offset * 1.6370222568511963f) * (second_axes.y < 0.0f ? -1 : 1) * second_magnitude;
                    }
                    else
                    {
                        second_axes.y = (second_axes.y < 0.0f ? -1 : 1) * second_magnitude;
                        second_axes.x = (1.0f - second_absolute_offset * 1.6370222568511963f) * (second_axes.x < 0.0f ? -1 : 1) * second_magnitude;
                    }
                }
                else if (fabs(second_axes.x) > fabs(second_axes.y))
                {
                    second_axes.x = (second_axes.x < 0.0f ? -1 : 1) * second_magnitude;
                    second_axes.y = 0.0f;
                }
                else
                {
                    second_axes.y = (second_axes.y < 0.0f ? -1 : 1) * second_magnitude;
                    second_axes.x = 0.0f;
                }
                second_axes.x = function_217c41(second_axes.x);
                second_axes.y = function_217c41(second_axes.y);
            }
            bool local_28 = local_20->unknown1a;
            if (!local_28 && local_20->unknown1b)
                local_28 = function_218510(local_0);
            switch (local_27)
            {
            case 0:
                local_21->field_3c = 0.0f - first_axes.x;
                local_21->field_38 = first_axes.y;
                local_21->field_40 = 0.0f - second_axes.x;
                local_21->field_48 = second_axes.y;
                local_21->field_44 = (local_28 ? -1.0f : 1.0f) * second_axes.y;
                break;
            case 1:
                local_21->field_40 = 0.0f - first_axes.x;
                local_21->field_48 = first_axes.y;
                local_21->field_44 = (local_28 ? -1.0f : 1.0f) * first_axes.y;
                local_21->field_3c = 0.0f - second_axes.x;
                local_21->field_38 = second_axes.y;
                break;
            case 2:
                local_21->field_40 = 0.0f - first_axes.x;
                local_21->field_38 = first_axes.y;
                local_21->field_3c = 0.0f - second_axes.x;
                local_21->field_48 = second_axes.y;
                local_21->field_44 = (local_28 ? -1.0f : 1.0f) * second_axes.y;
                break;
            case 3:
                local_21->field_3c = 0.0f - first_axes.x;
                local_21->field_48 = first_axes.y;
                local_21->field_44 = (local_28 ? -1.0f : 1.0f) * first_axes.y;
                local_21->field_40 = 0.0f - second_axes.x;
                local_21->field_38 = second_axes.y;
                break;
            default:
                local_21->field_3c = 0.0f - first_axes.x;
                local_21->field_38 = first_axes.y;
                local_21->field_40 = 0.0f - second_axes.x;
                local_21->field_48 = second_axes.y;
                local_21->field_44 = (local_28 ? -1.0f : 1.0f) * second_axes.y;
                break;
            }
            if (!g_51ebcc[local_0])
                g_51ebcc[local_0] = true;
        }
        else
            g_51ebcc[local_0] = false;
        long next = NONE;
        if (local_0 >= 0 && local_0 < 3)
            next = local_0 + 1;
        local_0 = next;
    }
}
