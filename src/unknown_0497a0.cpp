// @flags /O2 /arch:SSE /Gr
#include "projection_storage.h"
/* UNKNOWN_0497A0.CPP: view parameter computation */

#include "unknown_11c920.h"
#include "camera_storage.h"
#include <math.h>
#include "unknown_11cc90.h"
#include "unknown_0494b0.h"
#include "globals.h"
#include "object_tag_definitions.h"


#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

#include "vector_products.h"
#include "normalize3d.h"
// score 35 (was 536): frame 0x60, all stack homes, x87/SSE wave sequence, perspective block, and 250-insn color clamp tail
// now match retail; remaining 35 diffs (2623/2622 B, +0x19) are the inv/shape0 prologue store swap, three operand-rank swaps in
// `cross3f_staged(&v4, &v2, &c)`, one store/mul swap in case 2 `v40`, and three `mulss` operand-rank flips in `up`/`h`/`f70`.
// Earlier header 536 (was 536; m3 lane 2 r139 unchanged, its lines just above the marker): Frame 0x54 versus retail 0x60; independent rounded-wave/cross homes
// and late x87 factor lifetimes remain, at retail length 2622.
// MiniMax A (11-20): no new form, no lower score (536): the frame is 0x64 against retail's 0x60
// MiniMax S (11-17): no new form, no lower score (536): the frame is still 0x54 against retail's 0x60, and
// retail's second (dead) uses of sin x, cos 7.8y and cos 7.75y still keep those three on the x87 stack until
// after the product, which no plain spelling of the wave expression reproduces.
// MiniMax G (11-19): no new form, no lower score (536), body unchanged. A 300 s permuter run (22 tries) reached 535 only
// by naming the 0.5 factor in a local that holds nothing else (`real tmp0 = 0.5f;` used by the wave product, the k factor,
// the default arm and the PIN calls), which is a form the coordinator rejects, so it is not kept; the frame stays 0x54 against
// retail's 0x60 and the wave's three dead x87 factors stay behind retail's product.
// MiniMax S (11-20): no new form, no lower score (536): the frame is 0x54 against retail's 0x60 and the rounded-wave and cross homes differ, because retail's link-time inlined colour packer carries the original's own assembly homes while the copy in this file is a front-end inline.
// Earlier header 536 (merged in r284): Frame 0x54 versus retail 0x60; independent rounded-wave/cross homes
// MiniMax E (11-20): no new form, no lower score (536): retail keeps the first cross's three products and two of its components in stack cells across the two sines and gives the cross result and w the same home, so retail's homes run v1, v2, w, v3, v4 against v1, v2, w, v4, v3 here and its frame is 0x60 against 0x54; spelling both crosses with matching product operands (650), the products as a local vector (650), the staged cross helper with the adds written out (663) and the adds written out alone (663) all leave the products in registers and shorten the body.
// Earlier header detail: 594 before that): earlier first lines 661 (was 661), 661 (was 661; 537 before that), 661 (was 537); frame 0x54
// against retail's 0x60 and the wave sines' x87 order remain; round 151's entry is the last one above the marker.
// MiniMax H (11-13): no new form, no lower score (536).
// MiniMax E (11-11, run 80): no new form, no lower score (536): the two perspective-row crosses through the existing
// staged helper compile to the same code (536) and the special path's two crosses through it score 537; retail
// computes the cross components in the k, j, i order and keeps the first cross's products alive for the second
// one, which gives its frame 0x60 with five vector copies against our 0x54 with four, and it holds the reciprocal
// in xmm5 where we hold it in xmm1, so the shape pointer sits at [esp+0x14] in retail and at [esp+0x1c] here.
// MiniMax G (11-11): no new form, no lower score: the permuter over this file's wave spellings produced no variant that matches retail's bytes; retail's second (dead) uses of sin x, cos 7.8y and cos 7.75y are what keep those three on the x87 stack until after the product, and no plain spelling of the wave expression gives them a second use.
// MiniMax G (11-12): no new form, no lower score (536): the permuter's search over this body (full image, annealed, 26 tries) found
// no better form; the frame is still 0x54 against retail's 0x60 and retail's second (dead) uses of sin x, cos 7.8y and cos 7.75y are
// what keep those three on the x87 stack until after the product.
// Round 16: the argument registers agree (ECX is the source, EDX the result, the camera and the
// flags on the stack); retail holds the secondary shape in EDI, the primary shape at [esp+0x14]
// and the inverse at [esp+0x10], ours holds the secondary shape at [esp+0x10] and the inverse at
// [esp+0x14], and our frame is eight bytes short of retail's.
// MiniMax R (10-31): shape0 hoisted above the inverse 712, shape0 first in the switch 581; permuter 22 tries, best 571 (baseline 571); no lower score.
// Earlier, retail keeps the primary shape in the stack slot at [esp+0x14].
// MiniMax D (11-05): retail's single test on source->type_low, with the shape0 pointer in the home at
// [esp+0x14] and the inverse scalar below it at [esp+0x10], was tried as an if/else over both shape
// pointers in three declaration orders: 621/621/626; the frame stays 0x58 against retail's 0x60, so no
// lower score.
// Earlier, at 581: the frame is 0x58 against retail's 0x60 (ret 0x20 and the EAX result agree) and the body is
// thirteen bytes longer; retail keeps the primary shape in the stack slot at [esp+0x14]
// and the secondary shape in EDI, ours keeps the inverse at [esp+0x14] and the
// secondary shape at [esp+0x10].
// Fixed in the b2E round: the sixth input product `scale * d.k` had been truncated through an integer (a score
// choice); retail (0x49f0d) is a plain mulss.
// Round 134: retail reads the wave's sine arguments from the global point: that form 701 (frame 0x60,
// s1 sinks to its use), s1 before the first cross 701, s0's only 602; both shape pointers
// NULL-initialized then set by an if/else (retail's entry, retail length 2622) 599, with s0's
// global arguments 596, with all global arguments 604; as ternaries with global arguments 716.
// frame 0x64 versus 0x60; shape/basis/scalar homes and nine excess bytes remain.
// Frame 0x64 versus 0x60; shape/basis/scalar homes and nine excess bytes remain.
// Frame 0x64 versus 0x60, primary-shape/basis homes and wave scheduling still differ.
// Earlier: Frame 0x64 versus 0x60 remains; primary-shape, basis and scalar scheduling still differ; nine excess bytes remain.
// frame 0x64 versus 0x60; basis/scalar scheduling remains, retail length recovered.
// Frame 0x64 versus 0x60 remains; primary-shape, basis and scalar scheduling still differ; nine excess bytes remain.
// Earlier: frame 0x64 versus 0x60; basis/scalar scheduling remains, retail length recovered.
// Earlier 647 from 647: frame 0x54 vs 0x60 and camera/source saved registers differ; wave vectors fix the frame but lose overall.
// primary output scale 744; default depth scale 743; alternate depth scales 727; product scale workspaces 734;
// late wave lifetime 743; wave offset workspaces 660; inverse before basis 765; direct integer component 743;
// complete shape branches 743; wave alternate scales 695; wave product scales 692; wave primary scales 659;
// wave basis copy blocks 806; shape discriminant 776; wave shape discriminant 696
// Ordinary camera reads with early/late special cross products 737/747;
// early sine amplitude 738; accumulated maxima 796; common mode publication 743.
// Earlier 604 from 647: Frame 0x60 agrees; scalar/basis scheduling and final integer conversion remain.
// wave with conditional shapes fixed 738; wave with camera offsets 634; wave with early projection
// scales 672; wave with phased cross results 691; shared wave offset 667; camera with early projection
// scales 630; camera with phased cross results 620; camera with shared wave offset 604; camera with late
// inverse 648; shared camera early scales 631; shared camera phased cross 620; shared camera early
// phased 625; shared camera late inverse 618.
// DL134: existing wave origin 599 kept; coordinate/point inputs 631/720; first phase 604;
// first/second/both saved-axis copies 604/604/604; phase with native origin 620.
// Reciprocal/shape/parallel-product names and their five combinations 599;
// reciprocal/source/projection case order and all three together 599;
// wave cross-result/offset homes 599; second input products first 598 (below threshold);
// wave homes with case order 599. Frame 0x64 versus 0x60 and wave scheduling remain;
// original native origin, products, case order and conversion retained.
// consumer-shape 594; direct-primary-field 658.
// bool-shape-domain 633; word-shape-domain 645.
// consumer-shape-wide-special 599; direct-primary-field-wide-special 662.
// bool-shape-domain-wide-special 654; word-shape-domain-wide-special 642.
// Shared double-factor wave scalers first/second/both 671/671/669; with separate
// second displacement 661/670/675; both scalers with shared integer truncation
// 683, with separate displacement 704. Second-scaler forms recover frame 0x60
// (first +6), but regress; original shared scalers and all values restored.
// Round 197: complete first/second input field reads 674/671; both camera offsets at each use 700;
// both inputs 694; first/second input with offsets 661/661; all inputs/offsets 692;
// all observations with read-only secondary shape 692. All retain frame 0x64; original body restored.
// Round 162: Secondary shape null-first/present-first/zero-arm/present-arm forms
// 676/671/594/676; reciprocal constant after the shape 679/672/596/678.
// Original shape selection and reciprocal lifetime restored; frame 0x64 remains.
// Ordinary decision bool/byte/short/long 595/595/605/600; before shape selection
// 721/721/714/727. Original decision polarity, shape scope and arithmetic restored.
// named trig factors 673; projection terms 673.
// camera offset terms 594; trig/projection terms 594.
// trig/camera terms 673; projection/camera terms 673.
// all three term families 594; named modulation 673.
// Round 211: Late special cross 707; reversed sine producers/after-amplitude sine 594/594;
// late cross with either sine order 707/707; cross at first scale 592 (two-point gain dropped);
// first-scale cross with late sine 594; complete native basis arms 727. Original body restored.
// Round 174: consume cross vector in place 673; cross at displacement 707;
// early sine factor 652, with late cross 709; factor after modulation 652, with late cross 709;
// cross after first sine 673, with early factor 652. Original cross/scaler graph restored;
// frame 0x64/0x60 and shape/basis/wave homes remain.
// Camera-shift homes, alternate shift homes, wave-result homes, wave-scale homes,
// and four paired combinations all 594; frame and initial shape homes unchanged.
// Round 201: basis/camera/input-copy consumer scopes, all seven nonempty combinations,
// and the independent wave-scratch end scope 594 each (2631/2622). Original scopes and values restored.
// Round 206: shared vector-add first/second/both wave stages 690/581/690; paired camera
// add-scaled 702, with first/second/both waves 708/703/709; all with shared default scale 708.
// Second-wave vector-add kept at plain 581 (2635 bytes); frame 0x64 and shape/basis homes remain.
// Round 88 (frame now 0x58): both shape pointers NULL then one if/else at entry 622 at retail
// length (retail's entry exactly; the 8-byte frame shift costs every slot); declarations swapped
// 622; test inverted 627; inv after the shapes 621; both ternaries at entry 708.
// Round 275: complete clamp operands 581; named lower/upper-first bounded values
// 747/755; in-place lower/upper-first fields 727/790; explicit result arms 890;
// independent lower-upper/upper-lower bounds 747/755. All restored; current frame
// 0x58 versus 0x60, thirteen excess bytes and native shape/basis/wave homes remain.
// Round 209: Intrinsic copies at history/publication/all outputs 581/581/581; conditional origin 726;
// origin and basis 825; basis 817; ordinary and late input snapshots 581; all boundaries 825. Restored;
// actual frame 0x58/0x60, shape/basis/wave homes remain; original sixth-component conversion unchanged.
// Round 385: Current 0x58-frame basis/wave-vector/wave-scalar homes, all seven subsets, and all with
// the reciprocal home 581 each. Original names and complete body restored; frame 0x58/0x60,
// shape/basis homes and thirteen excess bytes remain.
// Round 227: Complete projected add-scaled values in existing/separate cross outputs 721/721;
// with shared final scales 797/797; second cross at its consumer 699/699,
// with shared final scales 825/825. Original projection graph restored;
// frame 0x58/0x60 and shape/basis/wave homes remain.
// Round 177: Existing vector setters for source-zero/source-other/both/depth/zero+depth/
// other+depth/all 580/700/700/702/700/700/700; all plus native point setters 740.
// One-point gain dropped; original body restored; frame 0x58 versus 0x60 remains.
// Round 180: Separate second displacement, entry projection cross outputs and entry
// uninitialized primary shape, masks 1-7, then all with entry special cross output:
// 656/581/656/581/656/581/656/656. Original executable body restored.
// Round 237: existing integer truncation helper 716; first input scaled in place 581,
// with truncation helper 716; second input scaled in place 593, with helper 716;
// both input scales 593, with helper 716, with direct sixth scalar 716.
// Original snapshots, conversion and complete body restored; frame 0x58/0x60 remains.
// Round 110: retail has no integer truncation of the sixth input product (scale * d.k): written
// as a plain real product 648 (2629 bytes); with both shape pointers set at entry 620 (2622 bytes);
// plus the wave's sine arguments read from the global point, frame 0x60 agrees: 600 (2636 bytes);
// plus the first wave through vector3f_add_scaled 575 (2622 bytes, frame 0x60; v2/v4 homes,
// shape0's slot and the sine evaluation order still differ: not kept, the sines then read the
// global while the waves add to its local copy); that form with the sines reading the copy 660;
// both waves/second wave through vector3f_add_scaled 646/627 (frame 0x54); s1 before the cross
// product or after s0 575/575. The truncation is a behaviour difference retail does not have.
// Round 184: Native source/mode/flag snapshots, masks 1-7, then all plus low-word shape selector:
// [704, 691, 715, 700, 721, 695, 710, 711]. Original selector observations, shape pointers, wave
// helpers, scalar trees and sixth-component integer conversion restored.
// Round 186: Selected native basis receivers, seven subsets and the shared selected source
// 713/680/777/698/755/767/754/800. Original copies, helpers, floating trees and sixth-component
// integer conversion restored.
// Round 403: native double storage for rounded sine/modulation and complete maxima,
// masks 1-7: 580/580/581/756/753/753/756; all with both wave factors 771.
// One-point leads dropped; original scalar precision, frame graph and conversion restored.
// Round 213: existing staged cross for first/final special view and paired projection
// families, seven subsets, 581 each; all with independent second wave displacement 656.
// Original body restored; frame 0x58/0x60 and shape/basis/wave homes remain.
// Round 433: Exhaustive reciprocal result with entry shapes/source case order, four forms
// 611/678/611/678; single denominator counterparts 600/696/600/696. All restored;
// the live-through-wave inverse default is not the missing frame cause.
// Round 317: Existing shared scalar clamp for six parallel rows in mode-family masks 1-7,
// then all with force-inline declaration, 702/702/702/581/702/702/702/702. Scaled
// families grow frame to 0x64; original declarations, inputs and body restored.
// Round 93: truncation removed 648; plus both shape pointers set at entry 620; plus the sine
// arguments from the camera point 600; plus the first wave through vector3f_add_scaled 575
// (2622 bytes, frame 0x60; not kept: the sines read the global while the waves use its local
// copy). On that 575 form: first sine before the cross product 575; second wave through the
// helper 642; second cross product right after the first 679; first sine first with the
// helper 642; `w` declared before v3 or at the top 575/575; renamed locals 575 (identical:
// names and declaration order do not move these slots). Left: slot order (shape0 0x18, v2
// 0x28, v4 0x4c, a wave-shift home at 0x64 against retail's 0x14/0x40/0x64 and no home), the
// x87 sine order (retail rounds both sines to float before the SSE scaling).
// Round 49: the type switch as `if (type == 0) ... else if (type != 1) ...` 580 (retail's layout:
// case 0 inline first); with the sine arguments from the global point 701; with both shape pointers
// NULL then one if/else at entry 638 (entry exact but frame 0x58), plus global sine arguments 593
// (frame 0x60), plus the trig factors as named doubles 591; with the plain sixth product 638.
// Round 26: s1 from the global point with the 8.2x phase, sin x and both cosines as named `real`
// locals 701, as `double` locals 694 (forward-substituted, no factor stack); the same reading the
// local copy v1: `real` 581 (identical), `double` 651; both shape pointers NULL then one if/else 622
// (2622 bytes), plus the sines from the global point 604 (frame 0x60). Retail rounds s0 to float before
// an SSE `* 0.03`; ours folds `* 0.5 * 0.03` in x87.
// Round 40: `if (shape0) inv = ... else inv = ...` in the first mode switch 707 (2663 bytes); input copies d then c
// 580 (one point); the maxima as one expression 760; camera shifts read before the old20/old30 copies 581 (same
// code); md before mc 666.
// Round 460: Native three-component basis-copy loops v2/v3/v4, subsets 1-7, then all with origin,
// 688/725/716/714/763/757/777/803. Original copies and body restored; frame 0x58/0x60,
// shape/basis homes and thirteen excess bytes remain.
// Round 259: Entry uninitialized scaled-product/maxima/wave-scalar storage, seven subsets, then all plus the existing truncation carrier
// 581/581/581/581/581/581/581/581. Original body and producer sites restored.
// Round 480: Native library-copy origin/basis/fallback-axis domains, masks 1/2/4/3/5/6/7,
// then all with late input copies, 581/581/581/580/581/581/580/580. One-point lead dropped;
// original body restored; frame 0x58/0x60, shape/basis homes and excess bytes remain.
// Round 286: Native library maximum boundaries in first/second/final producer
// masks 1/2/3/4/5/6/7 give 747/760/748/790/800/769/771; all with reversed
// component-maximum production 771. Original maxima, includes and body restored.
// Round 211: existing double-factor scaler for complete primary/depth/displacement
// families and combinations 632/694/699/684/702/682/694; all with both wave scalers 768.
// The primary/depth pair reaches 2622 bytes at 684, frame 0x64; no frame 0x60 recovery.
// Original producers, shape/basis homes and sixth-product conversion restored.
// Round 259: Entry uninitialized scaled-product/maxima/wave-scalar storage, seven subsets, then all plus the existing truncation carrier
// 581/581/581/581/581/581/581/581. Original body and producer sites restored.
// Round 444: Double inverse/paired camera shifts/complete projection factors, subsets
// 1/2/4/3/5/6/7 then all with both wave factors: 774/665/716/815/820/750/877/878. Original precision, helper graph
// and sixth-component integer conversion restored; frame and shape/basis homes remain.
// Round 480: Native library-copy origin/basis/fallback-axis domains, masks 1/2/4/3/5/6/7,
// then all with late input copies, 581/581/581/580/581/581/580/580. One-point lead dropped;
// original body restored; frame 0x58/0x60, shape/basis homes and excess bytes remain.
// Round 75 (lane 12): retail stores both sines as floats and scales them in SSE (s1's fsin at its definition);
// ours folds `* 0.03`/`* 0.025` into x87. Only a sine with several uses is stored: the waves per
// component with the scale product repeated give retail's x87/SSE split but 678 (frame 0x50); with
// the plain sixth product 664, with the entry shape pointers 624, with both 635. The trig factors (and
// the 8.2x phase) as named doubles 651; named reals, an inline four-factor helper, sinf/cosf and the
// global point are forward-substituted (compile-only screens). Retail keeps the factors on the x87
// stack (fmul st(1)/st(2), fadd st(3), three late pops), order 8.2x, sin x, cos 7.8y, cos 7.75y.
// Round 509: Native horizontal/vertical/depth output receivers, subsets 1/2/4/3/5/6/7,
// 722/722/588/720/722/722/719; all with depth-offset receiver 728. Main receiver homes add
// four frame bytes but regress; original complete body and output receivers restored.
// Round 512: Complete two-bit mask admission with full-kind/projection-mode/flag
// snapshots, masks 0/1/2/4/3/5/6/7: 677/596/691/671/691/699/598/703.
// Original decision and complete body restored; shape/basis/wave homes remain.
// Round 237: Existing real-factor output scales on the retained second-wave addition graph:
// primary/depth/displacement families, masks 1/2/4/3/5/6/7, 580/702/702/701/700/701/694; all with
// complete native input scaling 693. Older real-factor forms predate this wave/frame graph.
// Original scalar expansions, inputs and integer conversion restored; frame 0x58/0x60 and shape/basis/wave homes remain.
// DL238: Complete shared six-channel clamp with branch-owned attenuation and long/dword/short/byte
// output modes 959/959/956/962; selected-factor counterparts 997/997/994/1000. Original products,
// repeated clamp arms, mode publication and sixth-component conversion restored; frame and
// shape/basis/wave homes remain.
// Round 333: Perspective rows through separate existing scale/add producers, cross/output
// receivers, complete rows/paired phases and separate/nested returned receivers:
// 772/772/844/766/925/837/909/839. All regress; original perspective expressions, helpers,
// frame graph and sixth-component conversion restored.
// Round 540: Returned scaler output consumed by first/second/both wave adds and
// point-setter/second-return contract 690/581/690/581; complete read-only basis inputs
// on those graphs 690/581/690/581. Frame stays 0x58; first-wave shared addition grows
// to 2654 bytes. All producers, basis contracts and complete body restored.
// Round 545: Native indexed input scaling/copy producers, first-scale/second-pair/copy
// subsets 1/2/4/3/5/6/7 and complete unsigned-counter graph 581/581/699/581/699/699/699/699.
// Original scalar producers, helpers, sixth conversion and body restored; frame 0x58/0x60 remains.
// Round 139 (m3 lane 5, fast; both ret 0x20 now): both shape pointers NULL then if/else 622 (2622 bytes), inv after
// them 636, shape1 declared first 622; the 575 composite (plain sixth product, entry shapes, global sine arguments,
// first wave through vector3f_add_scaled; six, under the bar) re-measured 575; on it the four trig factors as named
// doubles 615 (forward-substituted), cos 7.75y first in the sum 575, the inner product parenthesised 575, wave_shift
// declared before s1 575, second wave through vector3f_add_scaled too 642 (2600 bytes).
// Round 548: Complete memmove history/point-publication/fallback-axis boundaries,
// subsets 1/2/4/3/5/6/7, then all with both input snapshots: 709/688/677/675/725/698/659/694.
// NOT kept: library/clobber/frame shape misses; every native copy, include and full body restored.
// Round 160 (fast): both shape pointers NULL then if/else, either order, 622/622 (2622 bytes); plus the global sine
// arguments 604 (2642), plus the first wave through vector3f_add_scaled 578 (2626), the second wave instead 622; the
// sine arguments and first wave without the entry shapes 670; the 575 composite re-measured 575, on it amp written
// into the call 629 (2606), k written into the call 583, both 642 (2595), the cross product between s1 and s0 575;
// the plain sixth product alone 648. The composite stays out: its sines read the global while the waves use a copy.
// Round 203 (fast): ret 0x20 agrees (frame 0x58/0x60 and the entry shape homes remain); both shape
// pointers as entry ternaries with the default case reading shape0 708 (2650 bytes); the wave scales
// written inside the two scale calls 670; the first cross product at function scope 581 (same code);
// the inverse declared after shape1 583; the special flag computed first 715 (2657 bytes).
// Round 146 (m3 lane 5, fast; aligned 461 at 581): the 575 composite (plain sixth product, entry shapes, global sine
// arguments, first wave through vector3f_add_scaled; six, under the bar) re-measured 575 (2622 bytes, aligned 409); on it the
// sines through a named pointer to the global point 578; s1 from the local copy with s0 from the global 652 (2587 bytes);
// staged first/second cross 575/575; a separate vector for the second wave 575; the first-wave vector declared after its
// add 575; the vector locals renamed so retail's low-to-high slot order sorts by name, ascending and descending, 575/575.
// Y572: Coherent existing cross/sum forced/ordinary/plain declaration pairs,
// all eight nonoriginal policies: 581 each. NOT kept: frame remains 0x58/0x60;
// complete target and both helper bodies unchanged, original declarations restored.
// Y582: Standard array transfers for existing v2/v3/v4, seven nonempty subsets,
// then all with ordinary w transfer: 676/736/661/739/719/749/765/803. Full basis
// recovers frame 0x60 but grows to 2712 bytes. NOT kept: all regress; original
// native copies, helpers, integer conversion and complete body restored.
// AC547: Special-cross W receiver 581; first/both perspective input receivers
// across all reuse subsets 676/682/697/697/682/682; all with second projection
// first 662. NOT kept: no native frame/residence match; original body restored.
// Y585: Complete first/second/combined branch-owned maximum result subsets
// 1/2/4/3/5/6/7: 581 each; all with fallback-first arms 662. NOT kept:
// no frame recovery or eligible gain; original maxima and complete body restored.
// Y587: Actual two-axis cross table for traversal long/dword/short/word/byte/
// signed-char, then long/short while: 728/728/803/803/803/803/728/803.
// NOT kept: table/output residence regresses and grows; original direct calls and full body restored.
// M3 lane 4 r167 (fast, one-file link with ballast exact at 581, 3 s a form; masked aligned 204): entry shapes and global sine reads and
// a plain sixth product 600 (2636 bytes, aligned 392 against 460); entry shapes alone 622 (listed, 2622 bytes, aligned 396); the four trig
// factors as named doubles there 601 (2630 bytes), the 8.2 argument as a named double with the three other factors named 629 (2632 bytes,
// aligned 391, shape 203), as a real 600, the same with the 8.2 product written (x * b) * c order 600, the factors as reals with a double argument 628
// (2632 bytes). Retail's s0 leaves sin(x), cos(7.8y) and cos(7.75y) on the x87 stack and pops all three dead after
// the product (fstp st(2), st(1), st(0)), with fsin of the 8.2 argument done last; no form here forward-substitutes them that way yet.
// M3 lane 4 r170 (one-file harness with the ballast object, exact at 581; masked aligned in brackets, base [209]). Kept 537 (plain 536
// with a named `type` local, not kept: it mixes a local copy with direct field reads): both shape pointers NULL then one if/else at
// entry, the type switch as `if (source->type == 0) ... else if (source->type != 1)`, the special-flag arm first in the
// `0x20 & flags` test, the second wave through the existing vector3f_add_scaled. Each part removed alone: 706/631/602/629.
// `sin(v1.y + v1.x * 5.6f)` 537 (identical, dropped). Grid on the kept form: first/second wave as scale+copy, add_scaled, direct
// `+=` either operand order, scale+vector3f_add; amp/k named or inline; cross/sine statement orders; default-arm declaration and
// row orders: best 536 (s0 first, amp and k written inline). Type `if` with a local read everywhere 699. Older forms on this base:
// type if 580 [175], flag arm first 673 [198], both 670 [164], plain sixth product (behaviour fix) 648 [192], both with it 617.
// x87 lead (diagnostic, not kept): retail's non-popping `fmul st(1); fmul st(2); fadd st(3)` and the three late `fstp st(k)` pops
// appear only when sin x, cos 7.8y and cos 7.75y have a second use that is removed late: a dead write through a pointer to a local
// gives retail's x87 sequence exactly with the 8.2 argument named first (frame 0x60, [111], 656 at 2587 B); `if (false)`, an empty
// inline taking them, unread aggregate members 620; `if (!special)` same pops, frame 0x64. An inline helper filling a local wave
// vector from the global point (first sine, then the named factors, the unused third component written through a copy of the
// result pointer) gives the same sequence (659 at 2584 B): retail's direct global reads may come from such a helper.
// MiniMax D (11-10): 594 (was 661): the wave sines read the global point and each wave scale is written at its
// use; the frame is still 0x54 against retail's 0x60 and the sines are still not evaluated in retail's order.
// Retail's two crosses share their products, so its cross result is scalarized while its second cross is a
// vector; forms tried: the two wave values as an array 604, the cross with shared products written out 677,
// the cross moved after the two sines 655, all worse than 594 and reverted.
// At 661 (was 537): behaviour and helper fixes from the b2E walk, each raising the score: the sixth input product is
// a plain mulss as at 0x49f0d (the integer truncation was +78: 537 -> 615); the camera shifts and the vector scales
// call vector3f_add_scaled / vector3f_scale (+10, 2622 bytes); the wave's first add calls vector3f_add_scaled (+11);
// the sine of x * 5.6 + y keeps the sum on the x87 stack as at 0x498a7-0x498d7 (+25, then the sine is stored as a
// float and scaled by SSE as retail does). Every statement of retail was walked against the source: the rest agrees.
// Still differs: frame 0x64 against retail's 0x60 (2582 bytes against 2622); s0 and s1 are x87 values that retail
// rounds to float before the SSE scale by 0.03 and 0.025 (ours folds 0.5 * 0.03 in x87 for s0, a double rounding
// apart: ~1 ulp); retail leaves sin x, cos 7.8y and cos 7.75y on the x87 stack (0x49951-0x4997c) and reads the
// sine arguments from the global point at 0x4b9da0 (with the global named in the sines 654, not kept: no behaviour).
// Tried on this base: (double) casts on the other sine arguments 651/656; double constant 5.6 650; the argument
// as a named double 650; s1 before the cross product / after s0 650/650. Kept spelling (double)(x * 5.6f) + y: same score,
// and fld/fmul dword/fadd dword/fsin as retail (the (double)x * 5.6f spelling gave fmul qword). s0 stays double-rounded: retail
// 0x4995f stores the x87 sum * 0.5 as a float and 0x49963-0x49969 scales it by SSE; ours does fmul 0.5, fmul 0.03, fstp.
// M3 lane 3 r225 (fast = plain 661 here; [exact, stack-masked, register-masked] aligned counts, base [654, 592, 180]; the frame is now
// 0x5c against retail's 0x60, not 0x64, and both return with ret 0x20): global sine arguments with the 8.2 argument and the three
// factors as named doubles 665 (2575 bytes, frame 0x58) [646, 601, 176]; global sine arguments alone re-measured 654 (2579, frame
// 0x58) [655, 582, 178]. Perspective rows (retail scales r by the first reciprocal, then s by the second, then forms inv * 0.5):
// vector3f_add_scaled into r and s with named reciprocals and a named half inverse, then two vector3f_scale 677 (2568) [576, 583, 181];
// the same with the reciprocals and inv * 0.5f written in the calls 664 (2574) [610, 590, 139]; rows in place then two vector3f_scale
// 671 (2622 bytes, retail's length) [562, 557, 163]; every row as (a * b + c) * k 661 (same code). With the global sines: calls form
// 659 [618, 579, 129], in-place form 673 (2626) [549, 545, 153]. The two wave values in one two-float local read from the global
// point 641 (2602 bytes, frame 0x64) [642, 587, 175], as a two-element array 642; with the calls form 639 [622, 583, 128], with the
// in-place form 692 (2645). Not kept: a local that only groups the two values, and no match. Lead: retail stores both sines as
// floats at once (0x4990e, 0x4995f) and keeps the cross product ahead of the first fsin, as if they were written to memory the
// compiler could not sink; with the global arguments in plain locals our build sinks the first sine past the second.
// m3 lane 12 r106 (fast): with offsets and registers normalised the listings differ only in the special arm (global
// sine arguments, retail's x87 order, the cross products' order); the rest of the 661 is the 4-byte frame shift
// (sub esp 0x5c against 0x60, a cross-product spill at [esp+0x14] pushing shape0 to +0x18). On the global sine
// arguments (654, listed): s1 before the first cross and cross3f_staged for c 654 (frame 0x58, same code as without
// the reorder); plus cross3f_staged for w 655; w staged with c plain 654; c staged with s1 after the cross 654; both
// staged with s1 after the cross 655.
// M3 lane 8 r151 (fast; control 594 = plain): kept `real h = 0.5f * ((shape1->f2c - shape1->f28) * 0.025f);` 536 plain (2622
// bytes, retail's length). The earlier `(shape1->f2c - shape1->f28) * 0.025f * 0.5f` was folded into one multiply by 0.0125;
// retail multiplies by 0.025 and then by 0.5 held in a register, as this form does (masked aligned count unchanged at 104;
// the rest is the frame). Also: s0's four sine/cosine arguments as doubles (no float overloads; retail rounds none of
// them) 685 (2564 bytes, frame 0x58, the factors still pop), with 0.5 as a double 685; h as `* 0.025f / 2.0f` 594 (same
// code); the two shift fields read in the calls, no locals, 596. On 536: the shift fields in the calls 537; `0.5f * inv`
// in the default arm or in the perspective rows 536/536 (same code); sy computed after the v20 rows 550; the six input
// products all `scale * x` or all `x * scale` 536/536 (same code). Retail reads the four wave constants (8.2, 7.8,
// 7.75, 5.6) only here, so no shared retail helper accounts for the dead second uses of sin x, cos 7.8y and cos 7.75y.
// M3 lane 13 r81 (fast = plain 536; aligned exact/fully masked counts, base 519/104): perspective rows in place with each
// reciprocal just before its rows, k after both, then two vector3f_scale 612 (2622 bytes, aligned 452, masked 107: the later
// code then aligns with retail apart from inv in xmm3 for retail's xmm5, but the rows store and reload r and s, 8 extra
// instructions); the same through vector3f_add_scaled(&v2, &r, sx, &r) 637 (2604 bytes); six named row sums in that order 536
// (forward-substituted); the 8.2 argument as a named double on this base 585; s0 as `0.5f * (...)` 536 (same code); the
// second cross w computed first, ahead of c, 685 (2596 bytes).
// T86: Separate wave-origin copies, current/global before/after the cross,
// 715/646/715/646; coordinate construction 633; library copy 715; separate
// phase coordinates before/after the cross 626/619. NOT kept: no equality;
// native frame and wave residence remain; original full body restored.
// T95: Plain three-channel final-clamp loops over actual scaled input records,
// mode subsets 1/2/4/3/5/6/7 and all with unsigned ordinals: 618/617/558/656/650/632/647/647.
// NOT kept: no exact scalarized output-record graph; original six scalar products,
// clamp arms, shape/wave helpers and complete body restored.
// P436: Fixed existing view/projection/side basis, special result, both waves, both
// channel inputs, all six channel products and the complete maximum tree: eight fast
// 536s, control 536. NOT kept: frame stays 0x54 versus native 0x60 with no byte change;
// original complete body, every expression and all shared helpers restored.
// P439: Standard lower/upper six-row mode selections, masks 1/2/4/3/5/6/7,
// then complete upper-only selection: 952/940/896/1200/1145/1129/1319/1380. NOT kept: native shape/inverse,
// basis/wave homes and frame remain unresolved; original maxima, clamps, every
// floating tree, helper and complete body restored. Every form adds 12-36 calls
// against native zero while retaining frame 0x54 versus 0x60.
// P441: Existing selected v2/v3/v4 setter producers, singles/pairs/all then point setter: 693/713/646/734/701/698/758/719.
// NOT kept: Native 0x60 frame, selected-basis homes and late x87 factor pops remain. Original complete body restored.
// P462: Ordinary defaults then special overwrite for origin/view/projection/side/
// cross-output, then basis/origin-basis/all: 739/699/698/689/678/805/784/803.
// Cross-output default recovers frame 0x60 and extent 2622, first +6, but regresses.
// NOT kept: no equality; original selections, helpers, math and full body restored.
// T103: Actual first/second/both wave-position results, point then vector receivers,
// and reused sequential position receivers: 522/692/687/522/692/687/693/693.
// NOT kept: first-result forms recover frame 0x60 but grow five bytes and use
// nonmatching one-use results; original helpers and complete body restored.
// m3 lane 5 r181 (fast = plain 536; aligned 420, masked 104): no new form. The mid-body code matches retail apart from
// stack offsets: retail keeps nine dwords below v1 (+0x34: inv, shape0, s0's and s1's own float homes, the cross
// terms) where ours keeps six (+0x28: inv, one shared x87 transfer temp, shape0, three cross terms), and retail
// evaluates s1 first and stores both sines before scaling them in SSE. The wave scales written `0.03f * s0` /
// `0.025f * s1` and s1's sum written `y + (double)(x * 5.6f)` are the same code. Rounds 75 (lane 12) and 170 (lane 4)
// above trace the stored sines and the late x87 pops to a removed third wave term; the forms that reproduce it are
// dead stores, so no untried natural form is left.
// P465: Positive special-view result from native lazy tests, bool/byte/short/long,
// false-default 548/548/668/561; exhaustive test-owned 644/644/657/651. NOT kept:
// no native 0x60 frame/result recovery or equality; original complete body restored.
// P468: Special defaults then ordinary overwrite for origin/view/projection/side,
// origin-view/view-projection/basis/origin-basis: 716/686/701/718/720/731/787/815.
// NOT kept: frame/basis/wave residence remains unmatched and all regress;
// original complete body and helpers restored.
// M3 lane 1 r104 (fast): s0's sum with the cos 7.75y term first 536, its product with sin x first 536 (same code each);
// sin x, cos 7.8y and cos 7.75y as named doubles ahead of s0 in retail's evaluation order 534 (2622 B; our x87 order is
// unchanged apart from the two popped values), all four factors named with the 8.2x sine last 536; s1 computed before the
// first cross 536 (s1 is still substituted into its use after s0).
// P501: Standard whole-record history/point/input transfer boundaries, seven subsets, then complete fallback
// publications: 743/679/726/734/753/688/720/732. NOT kept: All regress and fail native frame/extent and rounded
// wave residence; original copy graph restored. Original complete executable body restored.
// M3 lane 4 r202 (fast with 0x4a1e0; base 536): ours returns with `ret 0x20` as retail. The frame gap is three scalar
// homes: retail keeps both wave values as stored floats (s0 at +0x18, s1 at +0x1c, s1 computed first) and multiplies
// them in SSE, and the first cross's j and k get homes of their own; ours folds the one-use wave values into x87
// products. The pair as one point2f local (diagnostic) 634 (2672 B, frame 0x60 as retail, the pair at +0x28/+0x2c),
// that with the first cross staged 634, declared at function scope 634; v4 declared and copied before v3 554; only the
// special path's first cross through cross3f_staged 536 (same code). Compile-only: out-pointer or twice-assigned wave
// locals are still folded, and no sin/cos spelling (float or double overloads, named terms, factor orders) keeps sin x,
// cos 7.8y and cos 7.75y on the x87 stack as retail does.
// P542: Standard scalar wave-weight providers, real/double first/second/both, then independent complete second/first-wave arithmetic: 732/743/785/779/789/823/865/790.
// NOT kept: all regress and grow away from 2622 bytes. Original complete body and includes restored; native wave-result homes, x87 residence and frame 0x60 remain.
// MiniMax D (11-15): no new form, no lower score (536): the frame is 0x54 against retail's 0x60, the constant rides in xmm3 here and in xmm1 there, and the two wave values are folded into x87 products where retail keeps both as stored floats.
// M3 lane 3 r249 (fast; base 536, ret 0x20 as retail): the second cross renamed so it sorts last 536 (identical listing:
// names do not move these slots); the special block split in two `if (special)` blocks, the cross and both wave values
// (declared at function scope) in the first, the two scaled adds and the second cross in the second, 644 (2665 B, frame
// 0x58: the second test is not threaded, but s1 is then evaluated first and both values get retail's own homes, s0 at
// +0x18 and s1 at +0x1c, so retail's values are not forward-substituted into their uses: lead); both wave values declared
// at function scope, assigned in the block, 536 (same code); s0's halving as `s0 *= 0.5f` 536 (same code); the first
// cross vector at function scope 536 (same code).
// P565: Actual paired special-cross input/output pointer tables, long/dword/short/word for,
// long/short while, then long/short staged for: 667/667/757/757/667/757/649/758.
// NOT kept: no native wave residence or exact frame/extent recovery; original full body restored.
// P579: Actual scalar memcpy at camera side/vertical offsets, horizontal/vertical extents,
// selected depth extent, reciprocal depth bounds, displacement depth bounds and output depth inputs:
// 578/578/579/579/638/624/605/605. NOT kept: no exact native rounded-wave/frame recovery; original
// complete body, scalar observations, helpers and includes restored.
// m3 lane 8 r176 (fast with 0x4a1e0; control 536): `inv` declared after the shape pointers 536 (the entry stores in retail's
// order); the three repeated wave factors as named double locals 646 (2595 B); s0 before s1 536; `w` initialised at its
// declaration without the else 678; s1 through the float sin overload 538. Compile-only lead: when the first scaled add
// stores through a pointer the compiler cannot separate from the camera global, s1 is computed first and stored to a float
// home exactly as retail; so retail's wave values are materialised because something between their definitions and their
// uses may alias that global (s0 still folds in that form).
// M3 lane 7 r172 (fast with 0x4a1e0; control 536 = plain; the full build already returns with `ret 0x20` as retail): v1
// selected by an if/else in place of the ternary 704 (2652 B); s0 halved as `/ 2.0f` 536 (same code); the sine arguments
// read through a `point3f const &` bound to the camera point 537; the first `w8e` switch as `if (w8e == 1) ... else`
// 574; the component maximum as one expression (no named partial maxima) 673 (2690 B). Retail's case-1 arm selects the
// up vector by pointer again (`mov ecx, 0x4b9dac`), as the `up` local does.
// M3 lane 13 r104 (fast with 0x4a1e0; control 536, both `ret 0x20`): the second cross computed right after the first, ahead
// of the waves and the adds, 665 (2581 B); both wave values ahead of the first cross 654 (2590 B); s1's argument as a float
// sum without the double cast 538; s1 computed after the first scaled add, just ahead of its use, 536 (VC sinks it there
// anyway); the first cross after the first scaled add, ahead of its use, 643 (2603 B). Reading: retail rounds s0 to a float
// home (fstp, movss) and multiplies by 0.03 in SSE, where ours multiplies by 0.03 on the x87 stack before the one store.
// The 0x54 frame still overlays the wave and cross scratch, twelve bytes short of retail.
// Opposite cross between position updates 579, between sines 665, before both updates 665. With the short-period
// sine delayed past the first update, opposite cross before that sine 579, opposite cross before that update 665.
// Inverse before the wave block 594, with the opposite cross between updates 636. Both staged crosses with
// overlapping lifetimes 581. NOT kept: the between-update forms reach the 0x60 frame and 2622 bytes but raise the score.
// Round 401 tested complete perspective side/up and ordinary side output values, subsets 1/2/4/3/5/6/7, then both full projection cases: 618/617/620/652/657/657/682/721.
// All retain the 0x54 frame and grow. Original vector stores restored.
// In-place wave scaling at first/combined/both definitions 642/589/653; both after
// the wave pair or at both position updates 652/655; first sine before the cross
// with scales at use 655; incremental first phase or named double combined wave
// with scales after both waves 651/651. NOT kept: the frame reaches at most 0x5c.
// Separate rounded-wave and cross homes remain.
// N405: Indexed special displacement through axis/amplitude/weight tables,
// weighted tables, split wave records and weighted wave records 635/635/704/625;
// short separate/weighted tables 753/708; separate scale then add with tables or
// weighted records 791/705. NOT kept: no exact rounded-wave or cross schedule.
// M3 lane 3 r257 (fast; control 536 = baseline, aligned differences exact / stack-offset-masked / fully masked 420 / 367 /
// 104; a compile-only screen of 234 helper spellings, 0.7 s each, picked the forms). Lead, NOT kept (the score rises):
// the two wave values from a forceinline helper `(point3f const *point, vector3f *wave)` called with the camera global,
// which stores the plain sine first, names `real phase = point->x * 8.2f;` and the three factors as reals (sin x, cos
// 7.8y, cos 7.75y, in that order), stores the mixed wave, and writes a third component `phase * sine * cosine_a +
// cosine_b` through a copy of the output pointer that the caller never reads: 629 (2606 B) with the first cross through
// cross3f_staged, 628 (2607 B) with cross3f; the frame is retail's 0x60 and the whole x87 sequence is retail's
// instruction for instruction in the real build (8.2x first, sin x, cos 7.8y, cos 7.75y, `fxch st(3); fsin; fmul st(1);
// fmul st(2); fadd st(3)`, a dword 0.5, the three late pops), aligned 376 / 347 / 86. The third component must use the
// phase as well as the three factors, the factors and the phase must be reals (doubles give a qword 0.5 or popping
// multiplies), and the write must go through the pointer copy (through the parameter, or as three `real *` outputs, the
// dead write goes early and the sequence is lost). Left on it: retail's wave values are two 4-byte cells at +0x18 and
// +0x1c (ours the helper's vector at +0x40), the first cross's i lands in w's slot at +0x4c, v2's k and i (ours j and k)
// are loaded ahead of the special test, and the registers of the perspective rows differ. Other forms: the helper with
// the third component written through the parameter 631 (2607 B); with three `real *` outputs 659 (2585 B), staged cross
// 658; named double factors with the pointer copy 635 (2605 B), staged 636 (the factors pop late but the phase is
// evaluated last); the dead store ahead of the mixed wave with unnamed factors 621 (2622 B: retail's length and frame,
// but the factors are saved with `fst` and the sequence is not retail's), with a double phase 631; a real phase with
// double or real factors and a three-factor third component 636/636, with the dead store first 636/636. On the 629 form:
// the first cross written into w and reused 626 (staged) / 626 (plain), both crosses staged 629, the wave vector
// declared ahead of the cross vector 629.
// Opposing cross products shared as three retained terms, component-by-component,
// paired terms, or separate product families 638/649/646/640. Moving the short
// wave before those forms gives the same four scores. NOT kept: every form
// shortens the body and leaves the frame and rounded-wave homes different.
// The independent rounded-wave homes and 0x60 frame remain. two-factor carrier 534; three-factor modulation
// 534; unattenuated wave 536; two scaled displacements 704; shared row zero offsets 715; perspective first
// with shared zero offsets 717; depth axis selected at use 678; scoped row crosses 594. NOT kept: Naming
// the first two modulation products saves two points at the retail extent. The frame stays 0x54, and the
// product forms fall below the keep threshold. Separate displacements and projection forms regress.
// The 0x54 frame and distinct rounded-wave/cross homes still differ. Read-only shape
// views 536; retained projection mode 669; in-place reciprocal 536; shared negative
// numerator 537; guard before depth up-vector selection 678; branch-selected normal
// address 536; named short-wave angle 577; named three-factor modulation 578; joint
// special-flag mask 625. NOT kept: the frame stays short, and neither wave expression
// reaches retail's rounded-wave homes.
// MiniMax A (11-18): no new form, no lower score (536); what still differs is the frame (0x54 against retail's 0x60, twelve
// bytes short) and the first XMM rotation (ours moves the wave through xmm3 into xmm1, retail through xmm1 into xmm5); the
// between-update forms that reach retail's frame and length score higher, so the body stands.
// M3 lane 16 r136 (fast with 0x4a1e0; control 536 = baseline, aligned 593; ours returns with `ret 0x20` as retail in the full
// build): the mixed wave through a forceinline value helper `(phase, sine, cosine_a, cosine_b)` called with `x * 8.2f`,
// sin x, cos 7.8y and cos 7.75y, real parameters 536 (same code), double parameters 586 (aligned 597: the arguments are
// substituted back and evaluated nested, not kept on the x87 stack), the parameters in the reverse order 586; a forceinline
// helper taking the camera point with a real phase and three named double factors 535 (aligned 594); the two wave values
// as a `real wave[2]` 634 (2670 B, frame 0x60, as the point pair of round 202); the two scaled amounts named before the
// adds 650 (2594 B). None keeps sin x, cos 7.8y and cos 7.75y on the x87 stack past the mixed wave as retail does.
// Running double wave 577; named modulation factors 576; named phase 577;
// both phases with staged wave 578; short wave before the cross with named modulation 576;
// separate rounded scales 636; opposite cross between adds 600; first displacement scaled separately 718.
// NOT kept: scores rise and the wave values still lack retail's two homes.
// M3 lane 16 r138 (fast with 0x4a1e0; control 536, aligned 420): the cross, both wave values and both scaled adds in a
// forceinline helper writing the position through a `point3f *` (the camera point read inside) 537 (same frame: the
// inlined pointer is still known to be the local); the mixed wave's phase and three factors as named real locals 535
// (aligned 419; they are stored with `fst`, not kept on the x87 stack), with the phase a double 582; the two scaled
// amounts named before the adds 650 (2594 B, round 136's form re-measured); s1 ahead of the first cross 536 (same code);
// s1's argument as `x * 5.6 + y` with a double constant 536 (same code).
// M3 lane 16 r140 (fast with 0x4a1e0; control 536): the second cross through cross3f_staged 536 (same code); both crosses
// staged 537; the second cross right after the first 665 (listed form re-measured); the first cross written into `w` and
// then overwritten by the second (retail keeps the first cross's i in w's slot) 533 (2622 B; three under the bar, and
// `w` would hold a value its name does not fit); the wave terms read through a `point3f const *` to the camera point 537.
// Retail's late x87 pops and stored wave cells still point at the removed third wave term (a dead store).
// The 0x54 frame, separate rounded wave slots and the origin home still differ. Component
// origin aggregate 710, selected-coordinate point setter 745, setter on regular/special/
// both arms 699/708/709, named origin coordinates 745, setter on both outputs 707,
// selected-coordinate and output setters 690. NOT kept: all regress. The last reaches
// frame 0x5c at 2587 bytes. The regular-arm setter raises the reduced caller to 344.
// M3 lane 1 r126 (fast; control 536 at 2622 B, aligned 425; both builds end `ret 0x20` here): the staged cross helper
// for the special path's first cross 536 and for its second 536 (same code: the shared products are CSE'd either way);
// the first cross's result declared at function scope 536; s1 and s0 declared ahead of the first cross 536; s0 computed
// ahead of s1 536 (all the same code). Retail keeps three of the shared products, s1 and c.j/c.k in stack cells (frame
// 0x60), ours only three cells (0x54); the vector homes are ordered v1, v2, w, v3, v4 there against v1, v2, w, v4, v3 here.
// Retail stores the first cross's i component in w's i cell; one vector for both special crosses 533 (frame still 0x54),
// with the staged helper for the first 533 (not kept: three points, and the vector would hold two different values).
// M3 lane 11 r122 (fast with the file and 0x4a1e0; control 536, `ret 0x20` as retail): the scale constants first in
// both add-scaled products 536 (same code); the two wave values as the members of one point2f 634 (2672 B, retail's
// 0x60 frame, stored and reloaded into XMM as retail but the body grows); the mixed wave halved as `/ 2` 536; the two
// wave values declared at function scope 536; the plain sine's sum written `x * 5.6f + (double)y` 536 (all same code).
// M3 lane 3 r270 (fast with 0x4a1e0; control 536 = baseline, aligned 593, masked 201; both builds end `ret 0x20`): both
// wave values passed as real arguments to a forceinline helper doing the two scaled adds 535 (the arguments are
// substituted back: the same code but for one line); the two values returned as a two-real aggregate from a forceinline
// helper 734 (2714 B, frame 0x68: s1 first and both stored as floats as retail, but the returned copy gets cells of its
// own); the two values written through a `vector2f *` by a forceinline helper taking the camera point 615 (2622 B,
// retail's frame 0x60 and retail's offsets for the first three vectors, aligned 551, masked 187: s1 is evaluated first
// and both are stored as floats and scaled in SSE as retail; left: the pair is overlaid on w's cells at +0x28 where
// retail has two 4-byte cells at +0x18/+0x1c, the fourth basis vector at +0x4c for retail's +0x64, the first cross's i
// in a cell of its own for retail's w cell, and the x87 factor order), that with the first cross through
// cross3f_staged 615 (same code), with the first cross written into w 637 (2607 B, frame 0x5c). Compile-only: the helper
// with two `real *` or two `real &` outputs, or one helper per value, compiles as this body does (folded); the two
// `real *` helper reading the local copy keeps only s1 stored. Reading: retail's cells are s0 +0x18, s1 +0x1c, the first
// cross's j and k +0x20/+0x24 and its three shared products +0x28..+0x30, with the first cross's i overlaid on w; the
// wave values are not substituted into the scaled adds, which this build does only across a block boundary or for
// memory-resident values (round 249), and the three factors popped late need a use that is removed late (rounds 170
// and 257), so no plain spelling is left here.
// m3 lane 8 r198 (fast with 0x4a1e0; control 536 at 2622 B, both builds end `ret 0x20`; difflib-aligned 593): the two
// shape pointers declared ahead of the inverse 536 (same code: retail stores the NULL shape before the inverse, ours
// after it either way); the inverse declared after the shape selection 549; declared just ahead of its switch 676 (2626
// B, frame 0x50); v4 declared ahead of v3 (retail's homes run v1, v2, w, v3, v4) 554; w declared ahead of v3 and v4 536
// (same code); w first and v4 ahead of v3 554. The frame stays 0x54 against 0x60 in all of them.
// Secondary shape selected before projection, after projection, after the side basis or after the special path:
// short discriminator 703/707/703/690; primary shape test 700/698/688/607.
// NOT kept: the earlier placements reach frame 0x58 and the late placements keep 0x54.
// The primary shape slot, rounded wave storage and x87 factor lifetimes still differ.
// M3 lane 2 r114 (fast with 0x4a1e0; control 536): the four trig arguments of s0 cast to double 665 (2576 B); s0's sum
// rounded to real before the halving 536 (same code); s0 and s1 each read through a const reference at its scaled add 645
// (2666 B: both get retail's own cells, s0 at +0x18 and s1 at +0x1c, stored early as retail, but each scaled amount is
// written back into its wave's cell and reloaded, and the three factors are still saved with `fst`); both bound by
// non-const references to separate locals 645 (same code); s1 alone through the reference 629 (2656 B); s0 alone 614
// (2627 B). The frame stays 0x58 in all of them.
// The primary shape, separate rounded-wave homes and first cross spills still differ.
// scoped origin updates 536, short wave outside cross scope 536, mixed wave scoped to first update 536,
// ordinary cross receiver setter 601, compound cosine addition 578, compound third-factor product 577,
// compound half amplitude 576, compound modulation and cosine 577.
// NOT kept: All forms tie or raise the score. The frame remains 0x54.
// Perspective direction after the waves, after the reciprocal, or in the perspective arm mutable/const
// 633/659/633/633. Special direction from the selected up vector at entry or in the perspective arm
// 541/635. Vertical axis before the origin or before the up vector 658/555. NOT kept: The early vertical
// copy reaches frame 0x58 and lengthens the body. All eight raise the score.
// Split vector declarations in retail order (shape/reciprocal initialization together or split) 536/536.
// Split cross workspace and late axes (shape/reciprocal initialization together or split) 536/536.
// Split late axes and cross workspace (shape/reciprocal initialization together or split) 536/536.
// Split all vector declarations in capture order (shape/reciprocal initialization together or split) 536/536.
// NOT kept: The assignments still give the opening frame and stack slots.
// M3 lane 2 r119 (fast; control 536 at 2622 B, both builds `ret 0x20`; aligned = rows outside a minimal diff against retail,
// addresses, stack offsets and registers masked, control 183): the two scaled adds through an intermediate point (the first
// writes it, the second reads it into v1) re-measured 522 (2627 B, frame 0x60 as retail, aligned 179; a one-use aggregate, so
// not kept: the form T103 above); s1 and s0 as `real const` 536 (same code); inv declared without an initialiser with case 1
// assigning -1.0f in an else arm 692 (2636 B, frame 0x50); the special test negated with the arms swapped 544; w initialised
// from source->v1c at its declaration (no else arm) 678 (frame 0x60, aligned 220).
// Entry shape predicate reused for the axis, default denominator, case-one test or all three
// 705/659/658/717. With primary/secondary/both guarded shapes read through the source 666/706/628.
// Both shape pointers initialized conditionally with the shared predicate 709.
// NOT kept: The forms reach frame 0x58 or 0x5c, grow past retail length and all regress.
// compound depth reciprocals 536; compound paired perspective reciprocals 536;
// compound depth and perspective reciprocals 536; independent compound perspective reciprocals 536;
// compound depth reciprocals with named extent 537; compound depth reciprocals with named span 537;
// compound depth reciprocals with named denominators 535;
// compound perspective reciprocals initialized before crosses 536.
// NOT kept: The one-point gain is below the retention threshold. The 0x54 frame and retail inverse allocation remain unresolved.
// M3 lane 15 r122 (fast; control 536, LCS-aligned 420/418 unmatched, register-masked 275/273): in the input tail retail
// scales the second input in place in its copy (each product stored back over the component and reloaded for the maxima
// and the clamps) while the first input's products stay in XMM registers, and the maxima nest right as here. Tried:
// the six products all `v * scale` or all `scale * v` 536/536 (same code); the maxima nested left 599 (690 instructions,
// register-masked 238); that with the uniform products 599; the second input scaled in place (`d.i *= scale` ...) 536
// (register-masked 265), ahead of the first input's products 534, through vector3f_scale 536; both inputs scaled in
// place, first input first 536, second first 534 (the same code as the second input alone).
// M3 lane 3 r284 (h2m fast screen; control 536): s1 and s0 ahead of the first cross 654 (2590 B); s0 before s1 536 and
// s1 between the cross and s0 536 (same code: VC evaluates s0 first and sinks s1 to its use either way); the two wave
// scales named ahead of both adds (`real offset0 = s0 * 0.03f; real offset1 = s1 * 0.025f;`) 650 (2594 B); s0 written
// `0.5f * (...)` 536 (same code).
// MiniMax H (11-20): no new form, no lower score (536); the frame is still 0x54 against retail's 0x60, and the primary shape slot, the rounded wave storage and the x87 factor lifetimes still differ.
// M3 lane 12 r165 (fast screen with 0x4a1e0; control 536 at 2622 B, aligned 420/418 unmatched instructions ours/retail,
// 104/102 with registers and stack offsets masked; both builds end `ret 0x20`; body unchanged). A test of whether the
// use that retail removes late could be a third displacement with a zero amplitude (diagnostic only, the term is
// invented): a third wave `(cos(8.2x) * cos(7.8y) * sin(x) + cos(7.75y)) * 0.5f` added along v2 scaled by `s2 * 0.0f`
// 723 (2712 B), with the zero written first 723, with the third wave computed ahead of the mixed wave 723 (same code
// each), with the third displacement added first 710 (2697 B), and a third wave on the unhalved phase product `8.2x *
// cos(7.8y) * sin(x) + cos(7.75y)` 721 (2718 B, aligned 397/385): the product by 0.0f is never folded away, so the
// whole third add is emitted and the body grows by 75 to 96 bytes. A zero-scaled add is therefore not what retail
// dropped; the dead use has to be one this compiler removes after the x87 schedule is fixed, as the pointer-copy write
// of r257 above is.
// M3 lane 4 r242 (H2M_FAST with 0x4a1e0; control 536 at 2622 B): s0's product with its last two factors parenthesised
// 536, its sum with the 7.75 cosine first 536, its three factors in reverse order 536, sin x as the second factor 536,
// the four factors through the float sin/cos overloads with the sum left in real 536 (all the same code: VC reorders
// the flat product and sum and keeps the x87 schedule). Body unchanged.
// First +0x2 reserves 0x54 against retail's 0x60 at the same extent. Retail stores both rounded waves before SSE scaling and retains the cross products across the displacement updates. Test the rounding boundary with the original cross order and with the opposite cross between the updates, which previously recovered the frame.
// Short wave rounded after the mixed wave 577.
// Short wave rounded at its update 578.
// Mixed wave rounded at its update 578.
// Both waves rounded at their updates 578.
// Short wave rounded after the mixed wave with overlapping crosses 599.
// Short wave rounded at its update with overlapping crosses 599.
// Mixed wave rounded at its update with overlapping crosses 599.
// Both waves rounded at their updates with overlapping crosses 599.
// NOT kept: The original cross order grows by five to six bytes and retains the 0x54 frame. With overlapping crosses the frame reaches 0x60 and the first difference moves to +0x6, at 599 and 2632 bytes. The two wave homes and the x87 schedule still differ. The original cross and wave lifetimes are restored.
// M3 lane 3 r291 (H2M_FAST; control 536 at 2622 B): the two wave values renamed so they keep their order (mixed/short)
// 536 and so they swap it 536, the first cross renamed so it sorts after them 536 (same code each: names do not move the
// wave or cross homes); the view flags read once into a local for the special test and the case-1 test 675 (2628 B);
// the default depth named before its reciprocal 537. The wave constants are referenced by this function alone in retail,
// so no out-of-line copy of a wave helper exists to show the removed third use.
// M3 lane 11 r151 (H2M_FAST with 0x4a1e0; control 536): retail's 12 extra frame bytes are the two wave values in separate
// cells (+0x18/+0x1c, ours share one) and the first cross's i/j components in their own cells (ours reuse w's), with the
// 12-byte homes v1, v2, w, v3, v4 in that address order (ours v1, v2, w, v4, v3). Forms: v3 defaulting to v2 and replaced
// by the shape's vector when not special 664 (2639 B), the same declared after v4 677 (2646 B); v3 copied from a selected
// pointer 536 (same code); s1's sine argument with the y term first 536 (same code); the v3/v4 names swapped 536 (same
// code: names do not move these homes). Body unchanged.
// Both saved projections via memcpy, four-field aggregates or direct component
// stores 536/687/590, with camera shifts read at use 537/687/591.
// Overlap-safe copies with shifts at use 735. Bind both projection addresses from
// copy through shift 536, or read each shift at its use 537.
// NOT kept: the aggregate grows to 2712 bytes and frame 0x58, while the other
// forms retain the 0x54 frame. The overlap-safe copies also change the caller.
// Frame 0x54 versus 0x60, with one shared rounded-wave transfer slot. Two displacement entries
// indexed or advanced by pointer, parallel direction/amplitude arrays, and two scaled offsets.
// With the later opposite cross 625/659/635/707. With the earlier cross 655/666/664/586.
// NOT kept: The best form keeps retail length but retains the frame mismatch and raises the score.
// Final origin assigned by path, separate intermediate and final origins, late selection,
// or late selection with separate intermediate 731/770/631/643. With both staged crosses
// 732/771/628/645. NOT kept: late selection alone retains retail length but raises the
// score and reserves 0x64 bytes. Separate intermediates increase the frame further.
// M3 lane 14 r145 (H2M_FAST with 0x2e9e0 281 and 0x2f2d0 142, unchanged in every run; control 536; body unchanged). With general
// registers, XMM registers and ESP offsets masked the aligned difference is 183 of 681 rows (477 with the offsets kept), so most
// of the 536 is the 0x54/0x60 frame shift. Re-measured with that count: the two wave values from a forceinline helper (point,
// wave vector) that stores the plain sine, names the 8.2 phase and the three factors as reals, stores the mixed wave and writes an
// unread third component `phase * sine * cosine_a + cosine_b` through a copy of the output pointer 628 (2607 B, masked 150); the
// same with the third component written through the parameter 621 (2622 B, masked 186); with a third component that leaves the
// phase out 635 (2605 B, masked 158); as a plain sum of the four 628 (masked 150); the same statements written in the body on a
// local wave vector, no helper 638 (2670 B, masked 321). None lowers the positional score, so none is kept; by structure the
// pointer-copy helper stays the closest form (150 masked rows: the wave cells' homes, the first cross's i home and the perspective
// rows' registers).
// M3 lane 15 r132 (H2M_FAST with 0x4a1e0; control 536 at 2622 B): retail computes the first cross k, j, i (the staged
// helper's order) with each first product stored to its own cell (+0x28/+0x2c/+0x30) while the x87 wave code runs, and the
// homes run v1 0x34, v2 0x40, w 0x4c, v3 0x58, v4 0x64. Forms: the special test without its doubled parens 536, the first
// cross through cross3f_staged 536, s1 computed ahead of the first cross 536, the second cross (w) through cross3f_staged
// 536 (the same code each); v4 declared ahead of v3 554 (register-masked 477 -> 406). Body unchanged.
// M3 lane 2 r139 (H2M_FAST with 0x4a1e0; control 536 at 2622 B, aligned 420, register-masked 437). Retail evaluates the
// 8.2 phase product, sin x, cos 7.8y and cos 7.75y first, then `fxch st(3); fsin` on the phase, and pops the other three
// after the rounded store: three common values whose second use was removed. Forms: shape1 declared ahead of shape0 536
// (same code); inv declared after the shape pointers 549; special computed ahead of the shape pointers 704 (2643 B); w
// declared ahead of v1 536 (same code); v4 declared ahead of v1 658 (2633 B). Body unchanged.
// M3 lane 14 r149 (H2M_FAST with 0x4a1e0, unchanged at 322; control 536). LEAD 476 (2630 B, frame 0x60 as retail, first
// +0x6): the special block split in two, the first holding the first cross and both wave values (declared at function
// scope; the cross vector renamed so it does not clash with the later input copy) with `w = source->v1c` as ITS else arm,
// the second holding the two scaled adds and the second cross. s1 is then evaluated first into +0x1c and s0 into +0x18,
// both scaled in SSE, shape0 at retail's +0x14. Left: the else arm laid out after the mode switch (8 extra bytes), the x87
// factor schedule, the reciprocal in XMM4. Not kept: the second `if (special)` repeats a test (match-only). The same split
// with the else arm on the second block 644 (2665 B, lane 3 r249's shape); either cross through cross3f_staged on the
// lead 476 each (same code); the waves scaled in place (`s0 *= 0.03f; s1 *= 0.025f;`) ahead of the adds 652 (2592 B).
// M3 lane 3 r304 (fast with 0x4a1e0; control 536 = baseline, 2622 B; nothing kept). Frame reading: the compiler packs this
// frame by size, then by reference count, then by which object reached its count first. Retail's 4-byte cells run inv,
// shape0, the mixed wave, the plain sine, the first cross's j and k, then the three shared cross products; its 12-byte
// homes run v1, v2, w, v3, v4, and the two input copies reuse v4's home (first input) and v1's (second input, scaled in
// place). Ours has one shared x87 transfer cell and three product cells (0x54), and puts v4 below v3: the special arm
// reloads v4.i once, a seventh reference retail does not have. On r257's wave helper lead (628 with the plain cross,
// re-measured) the helper's vector takes a 12-byte home (its own, or w's) and the first cross a 12-byte home of its own,
// so that frame is 0x60 for another reason than retail's. Forms: that lead with the first cross staged into w 626
// (listed); the helper with three real outputs, the third through a pointer copy, 659 (2586 B); two real outputs and a
// spare vector written through a pointer copy 659; the caller naming the helper's two values 626 (same code); the
// helper's vector with the mixed wave first 626; the camera shifts read in the two calls (retail reads the second one
// after the first add's stores) 537; the second input copy scaled in place 536 (retail's form, other code, same count);
// both 537; those three on the 626 form 625/626/625. Twelve forced single allocator decisions: none below 536.
// M3 lane 8 r234 (H2M_FAST with 0x4a1e0, unchanged at 322; control 536 at 2622 B, aligned 593, register- and offset-masked 183;
// body unchanged). Frame view: ours has six 4-byte cells (inv; one x87 transfer cell shared by both waves; shape0 with sx; the
// three first products) and the first cross as a 12-byte object in w's home; retail has nine (inv, shape0, the mixed wave, the
// plain sine, the cross's j and k, the three first products) with only the cross's i in w's home, which is cross3f_staged's
// shape with its k and j temporaries kept in memory across the x87 code. Forms: `inv * 0.5f` written at its six uses in the
// perspective rows (no `k` local) 536 (same code); the two reciprocals written at their uses (no sx / sy) 678 (2671 B); both wave
// values written in the add calls (no s1 / s0 locals) 536 (same code); the first input scaled through vector3f_scale into a vector
// 538; the first cross through cross3f_staged into a function-scope vector 536 (masked 183, same code).
// Wave position setters for mixed/short/both 649/645/647 through either point or vector setter;
// scaled displacement locals with point setter 648 (0x60 frame, 2650 bytes, primary shape still at +0x1c);
// both point setters with opposite cross between updates 646.
// Shared scale then vector sum on mixed wave, short wave, both, or both with overlapping crosses 698/561/664/649.
// The same four starting from the staged first cross 698/561/664/649. NOT kept: those with the 0x60 frame grow the body without separating the wave slots.
// Retail's frame still holds separate rounded waves and the first cross products.
// Perspective store order for side/up/both/both with early fourth-component clear 536/536/536/535.
// Both complete unscaled rows before the half reciprocal, divisors paired or per row, with opening
// or retail store order 536/536/536/536. NOT kept: the one-point change leaves the 0x54 frame.
// M3 lane 15 r146 (H2M_FAST; control 536). Frame reading: ours packs six 4-byte cells (inv, one x87-to-SSE transfer cell
// shared by both wave values, the three shared cross products, shape0) and retail nine: its wave values have two cells
// that overlap (the short-period one is stored first and reloaded after the other), and the first cross's j and k have
// cells of their own (only its i sits in w's cell), so retail's first cross is three scalars, not a 12-byte local. Here
// the first cross stays one 12-byte local in every form, also when returned by value: a file-local by-value cross
// (`vector3f c = cross_value(v4, v2);`) 641 (2643 B, frame 0x60 from its return copy), with the add's c term written out
// as well (diagnostic) 641, the second cross by value too 667 (2668 B), the second cross alone by value 652 (2648 B);
// the first cross staged into w (listed 533) re-measured 533; sin x and both cosines as named doubles 534, with the staged
// first cross into w 532; the second input scaled in place before its three reads 536, with both of those 532.
// The rounded waves still share a slot in the 0x54 frame. Attenuate the existing
// components in place at quarter/half/both 536/536/536. Join the mode store without
// or with quarter/half/both attenuation 593/593/593/593. Name each attenuated product
// at its clamp 537. NOT kept: the extent stays 2622 bytes and the frame does not change.
// M3 lane 16 r190 (fast screen with 0x4a1e0, unchanged at 322; control 536 at 2622 B, aligned 593, masked 183; body
// unchanged). Retail's special arm read product by product: both crosses run in the staged helper's order (k, j, i).
// The first forms v4.i * v2.j, v4.k * v2.i and v4.j * v2.k into three cells and its k and j into two more, with only
// its i written to w's first member; the second is each kept second product minus the stored first one, then w's
// three stores. Forms: the first cross through cross3f_staged straight into w with the second wave reading w 533
// (aligned 605, masked 188, frame still 0x54: this build still forms the first cross i first and gives its j and k no
// cells); both crosses staged, the first into w, 533 (same code); both staged with the first in its own vector 537;
// the second cross staged alone 536 (same code as the body); both staged into w with the plain sine declared ahead
// of the first cross 533 (same code as the second form: the sine is still substituted after the mixed wave). The
// frame's three missing cells (the cross's j and k, one more wave cell) do not appear in any of them.
// M3 lane GA r10 (fast with 0x42c50/0x42b20/0x43720/0x43740 MATCH and 0x4a1e0 at 322; control 536 at 2622/2622 B, frame
// 0x54; 18 source trials + 1 flag diagnostic; body unchanged). Flag diagnostic `/Op` 861 (frame 0x70, 2786 B, breaks 0x42c50).
// All 4 crosses via cross3f_staged with first cross into `&w` 532 (2622 B, mk 289); that + perspective rows via
// vector3f_add_scaled/vector3f_scale (named `k`) 638 (2603 B, mk 314), with `inv * 0.5f` inline and camera->f6c/f70 read at
// use 651 (2595 B, mk **213**: stops 0.5f from hoisting above source->type==0 and keeps 0.5f in retail's xmm7 through the
// m>1 tail), with d scaled in place 652 (2594 B, mk 222), with plain cross3f for r/s 652 (mk 222), with separate `c` 652 (mk
// 222), writing into result->v20/v30 then scaling in place 696 (2647 B, mk 271), with sx before s cross 643 (2643 B) or
// scaling r before s 703 (2584 B). Staged crosses + retail k,i,j perspective order 532 (2622 B); staged-into-w + d scaled in
// place + camera shifts inline 531 (2622 B, mk 277; -5, below 8-pt bar; same with `inv * 0.5f` inline 531 or v1 typed
// vector3f 531; plain cross3f base + inv*0.5f/cam/d-in-place 534); staged-into-w + add_scaled/scale + d in place /
// vector3f_scale(&d) 639/639; s1 before staged cross + named doubles + d in place 597 (2625 B); diagnostic scalar ck/cj/ci
// without union 693 (frame 0x50, 2555 B), proving c.j/c.k's 4-byte cells require separate s0/s1 homes.
// M3 lane 1 r171 (fast screen with 0x4a1e0 at 322 and 0x42c50/0x42b20/0x43720/0x43740 MATCH; control 536 at 2622 B, frame
// 0x54): the special arm's first cross renamed and declared at function scope, so it cannot share the input copy's home,
// 536; renamed only 536; the two input copies renamed 536; the two perspective crosses renamed 536; `inv` declared after
// the shape pointers 536 (each the same code: names and these scopes do not move the 12 missing frame bytes). Body unchanged.
// M3 lane 4 r265 (fast screen, control 536): `w` initialised from the source's vector at its declaration (the
// special arm then overwrites it) 678 (frame 0x60 as retail, first +0x6, the source pointer moves to EDI); the two
// colour vectors read through their pointers at each scale 639 (2571 B); case 1's scale from `&v2` in place of the
// selected up pointer 658 (2582 B); the side and vertical shifts passed as fields 537; the shape pointers'
// declarations swapped 536 (same code). Body unchanged.
// M3 lane 6 r250 (fast screen with 0x4a1e0, unchanged at 322; control 536). Reading of retail's wave code: the plain sine
// is stored to its own float cell (+0x1c) right after its fsin, the mixed wave to the cell below it (+0x18), and both
// are scaled by 0.03 and 0.025 in SSE after reloading; ours folds both scales into the x87 code. Retail's mixed wave
// leaves sin x, cos 7.8y and cos 7.75y on the x87 stack (popped after the store), where ours stores two of them to the
// transfer cell with `fst`. Lead: the two waves as two adjacent float cells, a two-element array or a point2f (plain
// sine in the second member), 634 each (2670-2672 B): frame 0x60 as retail's, both waves stored and scaled in SSE, but
// the first cross and the adds reorder. Forms: sin x and the two cosines as named doubles 578 (2629 B), the same
// declared ahead of the plain sine 578, with the fast sine named too 576; the two scales named ahead of the adds 650
// (2594 B); the point2f form with the first cross staged into w 649 or into its own vector 634. Body unchanged.
// M3 lane 14 r165 (fast screen; control 536 at 2622 B, masked aligned rows 183). The special test as one combined mask
// compare `(flags & 0x40020) == 0x40020` 624; the mixed wave's 0.5 written first 536 (same code); the first cross moved
// after the first scaled add 643 (2603 B); the first cross taken the other way round (`cross3f(&v2, &v4, &c)`, the same
// value negated) with the plain sine's scale negated 676 (2563 B: the second cross is then shared whole); the second
// cross written as the first one negated 675 (2569 B). Body unchanged.
// M3 lane 2 r162 (fast screen with 0x4a1e0, unchanged at 323, and 0x42c50/0x42b20/0x43720/0x43740 MATCH; control 536 at
// 2622 B): the inverse's mode switch as `if (w8e == 1) ... else ...` 574; the perspective arm's two reciprocals ahead
// of its two crosses 639 (2603 B); the second mode switch with case 1 ahead of the default 536 (same code); `*mode` set
// first in each range arm 577; the plain sine's argument summed in float (no double cast) 538. Body unchanged.
// M3 lane 3 r322 (fast screen with 0x4a1e0, unchanged at 323; control 536): the special path's first cross through the
// existing staged helper 536, its second cross 536 (the same code each); v3 chosen by an if/else chain 718 (2680 B);
// the default reciprocal written per shape in an if/else 602 (2623 B); one special test selecting v1 to v4 in its two
// arms 759 (2706 B). Body unchanged.
// M3 lane 4 r275 (fast screen with 0x42c50, 0x42b20, 0x43720 and 0x43740 MATCH, 0x4a1e0 unchanged at 323; control 536,
// aligned rows 578, 222 with registers masked; body unchanged): the two-cell wave leads re-measured 634 / 634 (array
// 2670 B, point2f 2672 B; aligned 789 / 788, so further away by rows as well); the two wave scales written constant
// first 536, the mixed wave's 0.5 applied outside the float cast 536, the mixed wave declared ahead of the plain sine
// 536 (the same code each); each offset through the existing vector3f_scale and vector3f_add 664 (2672 B); the three
// position rows as one statement each 646 (2640 B).
// M3 lane 16 r206 (fast screen with 0x4a1e0, unchanged at 323, and 0x42c50/0x42b20/0x43720/0x43740 MATCH; control 536
// at 2622 B; body unchanged). The differing rows are spread over the whole listing (38 to 40 of every 40 rows from the
// special arm to the range arms), so the frame and the reciprocal's register (XMM5 against XMM1 here) carry all of it.
// Retail stores the plain sine right after its fsin and ahead of the mixed wave's x87 code, which a value needs when it
// is assigned in one block and read in another; tested as a diagnostic (removed): a label between the two wave values
// and the scaled adds 536 (same code, the blocks are merged again). Forms: the two wave values `const` 536; declared
// at function scope ahead of the special test and assigned in the arm 536; the mixed wave's product grouped as the
// fast sine times (cosine times sine) 536; the mixed wave rounded to a real before the half 536 (the same code each);
// the wave point's two coordinates as named reals 619 (2608 B).
// M3 lane 11 r188 (fast screen with 0x4a1e0, unchanged at 323, and 0x42c50/0x42b20/0x43720/0x43740 MATCH; control 536
// at 2622 B, aligned 420; body unchanged). Reading of retail's special arm, product by product: the first cross runs in
// the staged helper's order with its k and j in cells of their own (+0x24, +0x20) and only its i stored, into w's
// first member (+0x4c), so it is the staged cross written into `w`, whose j and k stores are dropped because the
// second cross overwrites them and the second scaled add reads the helper's own j and k; the first product of each
// row is stored (+0x28, +0x2c, +0x30) and the second stays in XMM1 to XMM3 for the second cross (second minus stored
// first). This build keeps the j or k store into `w` as that value's home instead. Forms: the first cross staged into
// `w` with the second add reading `w` re-measured 533; that with both scaled adds written out on the locals 650
// (2654 B, frame 0x50), with only the second written out 646 (2646 B, frame 0x58); the adds written out with the
// cross in its own vector re-measured 663; both crosses staged, the first into `w`, re-measured 533. On lane 14
// r149's split lead (re-measured 476 at 2630 B, frame 0x60, retail's row count; match-only, its second
// `if (special)` repeats a test): the first cross staged into `w` with the second add reading `w` 479; both crosses
// staged 482; sin x and the two cosines as named doubles ahead of the mixed wave 580 (2654 B), the same with the
// staged cross 582 (2653 B). Left on the 476 form: v3 and v4 change homes (+0x64 / +0x58 for retail's +0x58 / +0x64),
// the reciprocal in XMM3 for XMM5, the cross's evaluation order and the x87 factor order.
// Projection direction between the wave and displacement blocks, with the first cross in
// the wave/displacement block, 716/646. Reciprocal selection there 705/684, both selections
// 732/668, shape selection with both 702/699. The 646 form keeps the length and starts
// with fsin, but the 0x58 frame and mixed wave's x87 operand lifetimes still differ.
// M3 lane 2 r172 (reduced-image screens with 0x4a1e0, unchanged at 323, and 0x42c50/0x42b20/0x43720/0x43740 MATCH;
// control 536 at 2622 B; body unchanged). Reading of the mixed wave: retail evaluates x * 8.2 first, then sin x,
// cos 7.8y and cos 7.75y in full, then takes the sine of the first with `fxch st(3); fsin`, multiplies and adds with
// the non-popping `fmul st(1)`, `fmul st(2)`, `fadd st(3)`, stores the half-scaled wave as a real, multiplies it by
// 0.03 in XMM0 and only then pops the three kept values. This build keeps nothing: it consumes each value with a
// popping operation, leaves two `fst dword` copies in a frame cell and multiplies by 0.03 on the x87 stack ahead of
// the one store. The four calls are the float forms of sine and cosine in both builds: with explicit double arguments
// the body is 46 bytes shorter (665 at 2576 B), so retail's three kept values are those calls' float results held on
// the x87 stack to the end of the statement, where ours copies them to the frame. Forms: a second, unread wave value
// sharing the three sub-terms 536 (same code: it is removed before the x87 stack is laid out); the mixed wave
// through a file-local inline taking (phase, sine, cosine, cosine) as doubles, in either parameter order, 586; the
// four inputs as named doubles 600 (2625 B), as named reals 535; both waves as real parameters of one inline that
// does the two scaled adds 535 (the 0.03 product is still formed on the x87 stack); the half written as a double
// constant 535. The three 535 forms are one point each and were not kept.
// M3 lane 6 r268 (fast screen with 0x4a1e0, unchanged at 307 in the reduced image, and 0x42c50/0x42b20/0x43720/0x43740
// MATCH; control 536 at 2622 B; body unchanged). The first cross written into `w` with the second scaled add reading `w`
// re-measured 533 (three points, under the bar); on it the plain sine computed ahead of the cross 533, the mixed wave
// written ahead of the plain sine 533, both wave values declared at function scope and assigned in the block 533 (the
// same code each); on main the plain sine alone ahead of the first cross 536 (same code: the compiler still sinks it
// to its add and folds both scales into the x87 code).
// M3 lane 5 r272 (fast with 0x4a1e0; control 536 at 2622 B, aligned 420 / 367 / 104 exact, offset-masked, fully masked;
// body unchanged): retail's perspective arm forms both crosses in k, j, i order, then sx and the r rows, then sy and the
// s rows, then inv * 0.5 and the stores v20.k, v20.i, v20.j, v30.i, v30.k, v30.j, loading -1.0 afresh for each divide
// where ours copies one load. The six stores in retail's order 536 (the screen's own aligned count 593 -> 565, masked
// 183 -> 173); that with both crosses staged 536 (same code); every row spelled `k * (row * scale + v2)` 536 (same code),
// with both crosses staged 536; r and s turned into the rows in place, each reciprocal just before its rows, k after both
// and retail's store order 612 (687 rows for 679: r and s are stored and reloaded; aligned 319 / 305 / 101, and the entry
// then loads -1.0 into XMM1 as retail).
// M3 lane 7 r256 (fast screen with 0x4a1e0 (307 in the reduced image) and 0x42c50/0x42b20/0x43720/0x43740 MATCH;
// control 536): on the 533 form (first cross staged into `w`, the second scaled add reading `w`), the mixed wave through
// sinf and cosf 533 (same code); the plain wave as `sinf(x * 5.6f + y)` 532; `w` declared ahead of v1 533 (same code);
// the reciprocal declared with its -1.0 start just ahead of the mode switch 676 (2626 B); the reciprocal uninitialised
// with case 1 as a ternary 692 (2636 B). Diagnostic: the float-consistency compile option around the body 844
// (2777 B), so retail's stored wave values do not come from it. Body unchanged.
// M3 lane 3 r340 (fast with 0x4a1e0 and 0x42c50/0x42b20/0x43720/0x43740 MATCH; control 536 at 2622 B). The wave
// values chosen by `special ? wave : 0.0f` with the other selections (v1 to v4), so each is defined in a block of its
// own: both waves are then stored as reals and scaled in SSE as in retail, but the rest moves: both after v4 630 (2622
// B, frame 0x58), s0 first 630; only the mixed wave there 644 (2602 B); only the plain sine there 630 (2657 B); both
// right after the special flag 661 (2622 B). The mixed wave keeps our x87 order in each. Body unchanged.
// M3 lane GB r56 (18 compiled fast trials across 3 batches with 0x42c50/0x42b20/0x43720/0x43740 MATCH and 0x4a1e0
// unchanged at 307; control 536 at 2622/2622 B, fr=0x54, al=758, mk=288; body unchanged): on main, perspective arm
// via vector3f_add_scaled+vector3f_scale 637 (2604 B; with all 4 crosses staged 638), in-place r/s + retail store
// order 660 (2686 B); tail color scaling via vector3f_scale straight from c_in/d_in 638 (2572 B), on copied c/d 536
// (al 758->747, moves d toward +0x34/+0x30), on copied c/d with direct PIN (no ca..dc locals) 536 (al=747), with
// vector3f_scale inside the m>2/m>1 arms 882 (2314 B); c/d declared at top 536; `source->type == 2` 678 (fr=0x58);
// v3/v4 renamed 536 (same code). Match-pursuit: x87 wave helper via `vector3f *wave` + staged first cross into w 626
// (2606 B, fr=0x60, al=603, mk=256: exact retail `fxch st(3)` x87 stack sequence; renaming wave/v1..v4/w still 626),
// same helper via scalar `real *` 654 (fr=0x58, dead third store eliminated early, losing x87 sequence), returning
// `vector3f` by value 737 (fr=0x78); on the split-if lead (re-measured 476 at 2630 B, fr=0x60, al=644, mk=233):
// renaming v3/v4 476 (same code), + perspective add_scaled/scale 634 (al=634, mk=234), + in-place r/s 676, + wave
// helper 675 (fr=0x64).
// M3 lane 3 r345 (fast with 0x4a1e0, unchanged at 307 in the reduced image, and 0x42c50/0x42b20/0x43720/0x43740 MATCH;
// control 536 at 2622 B, aligned 593, masked 183). On main: sin x, cos 7.8y and cos 7.75y named as reals and read
// through `real const &` bindings in the mixed wave 586 (2622 B: the non-popping `fmul st(2); fmul st(3); fadd st(1)`
// and three late pops appear, but sin x is evaluated first, the 0.03 product stays on the x87 stack and s1 follows);
// through non-const references 586 (same code); with `real phase = x * 8.2f;` named first 586 (same code, the phase
// still evaluated last); that with s0 and s1 read through const references at their scaled adds 633 (2659 B).
// Diagnostics (not keepable, reverted): the three named factors followed by an `__assume` bound on each 634 (2660 B):
// the plain sine first into +0x1c and the mixed wave stored at +0x18 and scaled by 0.03 in SSE as retail, with the late
// pops; with the phase named first 641 (2662 B): the whole x87 sequence is then retail's instruction for instruction
// (8.2x, sin x, cos 7.8y, cos 7.75y, `fxch st(3); fsin; fmul st(1); fmul st(2); fadd st(3)`, the dword 0.5, `fstp
// st(2); fstp st(1); fstp st(0)`), as with r257's dead write through a pointer copy, but each scaled amount is written
// back into its wave's cell and reloaded and the frame is 0x58. So any use of the factors that survives until the x87
// code is laid out gives retail's sequence; what is left is the scaled amounts' write-back and the frame. Body unchanged.
// M3 lane 6 r281 (fast with 0x4a1e0, unchanged at 307 in the reduced image, and 0x42c50/0x42b20/0x43720/0x43740 MATCH;
// control 536 at 2622 B, aligned 593, masked 183). The -1.0 as a file-scope named constant in the two perspective
// reciprocals, in the entry and mode-switch uses, and in all five 536 (same code each: the named constant folds); the
// colour tail (the two copies, the maxima and the three PIN arms) moved into a file-local routine called at the end:
// plain static or `inline` stays out of line, 1397 (1827 B), `__forceinline` 536 (same code); the half inverse as
// `inv / 2.0f` 536 (same code); diagnostic, reverted at once: the half inverse's constant changed to 0.4999 643 (2641 B),
// so the shared 0.5 register is not what keeps retail's xmm7 free; the perspective arm's r and s declared at function
// scope 536 (same code); the s cross computed ahead of the r cross 641 (2602 B, masked 164). Body unchanged.
// M3 lane 8 r273 (fast screen with 0x4a1e0, unchanged at 307; control 536 at 2622 B; body unchanged). Retail stores the
// plain sine unscaled right after its fsin and the mixed wave into a second cell, and scales both in SSE; tested whether a
// block boundary or a link-time expansion keeps them apart: an empty `do {} while (false);` (a compiled-out check) between
// the wave values and the scaled adds 536, at every statement boundary of the special arm 536, at the end of the else arm
// 536 and after the if/else 536 (the same code each: VC drops an empty block in straight-line code and at this join); both
// wave values from a helper defined in another file with this file's flags, two `real *` outputs, which the link expands,
// 654 (2590 B, frame 0x58, the mixed wave still evaluated first); the mixed wave alone from such a helper returning `real`
// 536 (same code: the link's expansion compiles as an in-file one).
// Testing the source kind around the position adds scores 589 (0x5c frame), around both waves 636, after
// depth selection 596 and around both special outputs 636. Each still spills both waves to a single slot.
// Selecting the largest scaled component by address scores 596 for scalars, 590 for vector members and
// 588 with the winning address retained. Per-row ordinals score 606/600, one descending scan 603/597 and
// separate scans 605/599, with the two selected values compared directly or by retaining the winning address.
// Using the saved projection rows as shift inputs 603, retaining both complete snapshots
// 721, constructing them from xyz and the offset 683, keeping both result-row addresses 536
// (same instructions). Saving the two directions apart from their offsets 631, staging the
// shifted directions 643. Build both rows in the saved outputs and shift from the result 796
// or from the saved outputs 781. Carry complete local rows across dispatch 938 (retail 0x60
// frame, 2840 bytes), or carry only xyz and leave the offsets in the result 798.
// M3 lane GC r1 (24 fast trials across 2 batches with 0x42c50/0x42b20/0x43720/0x43740 MATCH and 0x4a1e0 unchanged at 303;
// control 536 at 2622/2622 B, fr 0x54, al 420, mk 104; body unchanged). Combined the wave/perspective/in-place-colour
// forms and tested a k,j,i-storing cross helper (all four retail crosses compute and store k, j, i). On HEAD: all four
// crosses via staged-into-w + perspective via vector3f_add_scaled/vector3f_scale (inline `-1.0f/f14`, `inv*0.5f`) +
// camera shifts inline + in-place `vector3f_scale(&c/&d)` 653 (2593 B, fr 0x54, mk 85); with in-place r/s and retail
// store order 624 (2622 B, al 315, mk 100); inline `pin` helper + in-place c/d 537 (2622 B); k,j,i-storing cross helper
// on HEAD 626 (fr 0x50), staged-into-w 627, + GA perspective/in-place c/d 633 (fr 0x54, mk 98). Match-pursuit (not
// keepable without byte match): vector3f wave helper + GA perspective + in-place c/d 583 (2622/2622 B, fr 0x60, al 383,
// mk 67; with staged k-inline perspective 628, mk 84); point2f wave + dead store into `w->k` (reusing w instead of a 6th
// 12-byte vector) + staged k-inline 633 (2622 B, fr 0x5c, mk 87), + GA perspective + in-place c/d 636 (2598 B, first
// +0x18, fr 0x60, al 360, mk 67: matches retail's x87 `fxch st(3)` sequence, late pops, and entire colour-tail schedule/
// pop placement), wave helper before cross-into-w 640 (first +0x18, al 358, mk 73), + retail store order 684, scalar
// s0/s1 + dead store into `w->k` 649 (fr 0x58); k,j,i-storing cross on point2f/vector3f wave leads 641..646 (fr 0x50..0x5c,
// mk 74..82: stops `0.5f` hoisting above `source->type==0` and keeps `0.5f` in xmm7 at both 0x49c40 and 0x49ca9, but
// shrinks the frame); split-if lead + staged k-inline + in-place c/d 480 (2627 B, 679/679 insns, fr 0x60, mk 94), + GA
// perspective 634 (first +0x18, mk 82), + k,j,i cross 630/610 (fr 0x58).
// M3 lane 11 r209 (fast screen with 0x4a1e0, unchanged at 303 in the reduced image, and 0x42c50/0x42b20/0x43720/0x43740
// MATCH; control 536 at 2622 B, aligned 593, masked 183). Frame reading from the allocator's packing order: ours has
// six 4-byte slots (inv; one slot shared by the two wave values' x87 transfers and two expression temps, since ours
// computes and consumes the mixed wave before the plain sine; three product temps; shape0 with sx) and the first cross
// as a 12-byte object sharing w's slot; the 12-byte slots are created v1, v2, w, v4, v3 (v4 and v3 tie at 13 references,
// v4 first referenced earlier). Retail's separate wave cells need the plain sine live across the mixed wave. Forms: the
// special test repeated around the two scaled adds, around the adds and the second cross, around the second add and
// the second cross 536 each (same code: the repeated test is folded); both displacements through the existing
// point_offset_along_vector (v1 is a point) 536, the first only 536, the second only 536, that with the plain sine
// ahead of the first cross 536, with the first cross through cross3f_staged 536 (the same code each).
// M3 lane 5 r293 (reduced-image screens with 0x4a1e0 at 303 and 0x42c50/0x42b20/0x43720/0x43740 MATCH; control 536 at 2622 B):
// the special test as `(flags->flags & 0x20) && (flags->flags & 0x40000)` 536 (same code); the type block as a switch on
// `source->type` with an empty case 1 541 (2627 B); the perspective `k = inv * 0.5f` named ahead of the two crosses 626
// (2640 B); case 1's half-height as `(f2c - f28) * 0.025f * 0.5f` 594 (2608 B); the camera shifts read at their use 537.
// Retail's 0x60 frame holds nine 4-byte cells (inv, the shape pointer, the two wave values, the first cross's j and k
// and its three shared products) with the cross's i in w's slot, and the colour tail keeps two scaled inputs in those
// cells (+0x28/+0x2c) where ours uses the dead v3 slot. Body unchanged.
// M3 lane 14 r202 (fast screens with 0x42c50, 0x42b20, 0x43720 and 0x43740 MATCH, 0x4a1e0 303; control 536 at 2622 B):
// the -1 default declared after the shape selection 549; declared just ahead of the mode switch 676 (2626 B); the two
// shape pointers as conditional initialisers 710 (2657 B); v1's selection as an if/else 704 (2652 B); the
// special test ahead of the default and the shape selection 704 (2643 B). Body unchanged.
// M3 lane 8 r281 (fast screens with 0x42c50, 0x42b20, 0x43720 and 0x43740 MATCH, 0x4a1e0 303; control 536 at 2622 B):
// the special test as one mask compare `(flags & 0x40020) == 0x40020` 624; v3 copied from v2 when special or without
// shape1 659 (2608 B); v4 declared ahead of v1 658 (2633 B); v1 declared after v2 to v4 711
// (2654 B); w initialised from the source at its declaration with the else arm dropped 678 (first +0x6). Body unchanged.
// M3 lane 14 r204 (fast screens with 0x42c50, 0x42b20, 0x43720 and 0x43740 MATCH, 0x4a1e0 303; control 536 at 2622 B):
// the second displacement as the cross scaled in place by the existing vector3f_scale and then added by vector3f_add
// 561; the colour inputs read through their pointers at each use (no copies) 639 (2571 B); the overall maximum tested in
// place of its named local 593 (2625 B); both maxima grouped left to right 599; the second point stored from the first
// point's result field 536. Body unchanged.
// M3 lane 13 r205 (H2M_FAST with the file; control 536 at 2622 B). Frame view: our two x87 transfer cells for the
// wave values do not overlap in lifetime and share one cell, the first cross is one 12-byte object joined into w's
// slot, and v4 (7 references, reached first) packs ahead of v3. Forms: both wave expressions reading the local copy
// v1 621 (2646 B: the plain sine is then evaluated first and stored at retail's +0x1c, since the first add's stores
// to v1 alias its reads); the five basis vectors as members of one local record in retail's home order 606 (2662 B,
// frame 0x6c: retail's input copies reuse v4's and v1's homes, so the five are separate locals); the two scaled adds
// per component with the wave scale written in each row 663 (2658 B, frame 0x50: both wave values exactly retail's,
// the plain sine first at +0x1c and the mixed wave at +0x18 scaled in SSE, but v4 and v2 rise to 13 references and
// pack ahead of w and v3); that with the sines reading v1 653 (2646 B), and with the first cross staged into w as well
// 639 (2641 B); the v1-reading sines with the first cross staged into w 621; the per-component adds with the first
// cross staged into w 650 (2654 B, frame 0x50). Body unchanged.
// M3 lane GD r18 (12 compiled fast trials with 0x42c50, 0x42b20, 0x43720 and 0x43740 MATCH, 0x4a1e0 unchanged at 303;
// control 536 at 2622/2622 B, fr 0x54, al 758, mk 198; body unchanged): `double` wave factors (`phase`/`sx`/`cy1`/`cy2`)
// 600 (2625 B, mk 204), through `double const &` bindings 575 (2625 B, mk 202: single-use factors still pop); all four
// crosses via `cross3f_staged` on HEAD 538 (2622 B); both `w8e` switches as `if`/`else` 608 (2622 B); `old20`/`old30`
// via `memcpy` 536 (same code); scaling `d` ahead of `c` (scalars or `vector3f_scale`) 534/534 (2622 B, al 756/744,
// mk 193); case-1 `range = (f2c - f28) * 0.025f` then `range * 0.5f` 538 (2622 B); perspective `cross3f_staged` + retail
// k,i,j / i,k,j store order 536 (2622 B, al 730, mk 165). On the `vector3f wave` helper + perspective `add_scaled`/
// `scale` + in-place color scale stack (exact 2622/2622 B, fr 0x60, first +0x6, exact `shape0` +0x14/`inv` +0x10/`v3`
// +0x58): all-4 `cross3f_staged` 586 (al 653, mk 180), + `d` scaled first 587 (mk 175), plain perspective crosses + `d`
// first 587 (mk 175).
// M3 lane GD r20 (14 compiled fast trials with 0x42c50, 0x42b20, 0x43720 and 0x43740 MATCH and 0x4a1e0 at 303 except
// out-of-line helper 322; control 536 at 2622/2622 B, fr 0x54, al 615, mk 183; body unchanged): const shape pointers +
// default before case 1 in first switch 536 (same code); second w8e switch alone as `if (flags->w8e != 1)` 557 (2622 B);
// source->type==0/else nested inside `if (source->type != 1)` 655 (fr 0x58); clean combo (const shapes, default-first,
// cross3f_staged into w, point_offset_along_vector, camera shifts inline, d scaled before c in place) 531 (2622 B, fr
// 0x54, mk 179; -5, below keep bar); that + separate row0/row1 via vector3f_add_scaled/vector3f_scale 651 (2595 B,
// mk 145); direct k,j,i-storing cross helper into w 668 (2660 B, fr 0x58); clean inline wave-apply helper 889 (2396 B,
// stays out of line); single-factor color tail 925 (2289 B); `bool special = false; if (...) special = true;` 544;
// clean point2f return-by-value wave helper 734 (2714 B, fr 0x68). Match-pursuit: wave helper returning unused 3rd real
// 656 (2590 B, fr 0x58: unused scalar return drops before x87 regalloc); split-if 476 lead + default-first + d before c
// + camera shifts inline + retail persp store order 605 (2633 B, fr 0x60, first +0x6, mk 165); point2f wave + dead store
// into w->k + d before c + add_scaled/scale perspective 652 (w reused, fr 0x68) and with separate c 637 (2597 B, fr 0x60,
// first +0x18, al 543, mk 116: exact entry and x87 `fxch st(3)` sequence, but wave pair sits at +0x28/+0x2c).
// M3 lane 16 r244 (fast screens with 0x4a1e0, unchanged at 303 in the reduced image, and 0x42c50/0x42b20/0x43720/0x43740
// MATCH; control 536 at 2622 B, aligned 593, masked 183): the two point stores chained (`result->p10 = result->p0 = v1;`)
// 538; the 1.0 store after the second point 538; the default reciprocal as an if/else on the first shape with a divide in
// each arm 602 (2623 B); the overall maximum with the second colour's maximum first 536 (same code). Re-measured: the first
// cross staged into `w` with the second add reading `w` 533 (frame still 0x54), with both crosses staged 533. Body unchanged.
// M3 lane GB r87 (27 compiled untried fast trials across 3 batches with 0x42c50, 0x42b20, 0x43720 and 0x43740 MATCH
// and 0x4a1e0 unchanged at 303; control 536 at 2622/2622 B, +0x2, fr 0x54; body unchanged). Clean HEAD forms:
// in-place `vector3f_scale(&d, scale, &d)` before `c` (or `color3f` copies) 534 (`2622 B`); combined with
// `cross3f_staged` into `w`, `point_offset_along_vector`, retail perspective store order, inline camera shifts,
// `default:` first and `const` shapes 530 (`-6`, exact `2622 B`, `680/679` insns, `fr 0x54`; `d`-first scalars `531`;
// separate `c` `536`; `p0`/`p10` before `f0c` `532` or `538` on HEAD; `switch (source->type)` `537` at `679/679` insns;
// `(real)` casts on each trig call `536`). Wave x87 probes (reverted): binding named `p = x * 8.2f`, `f1 = sin(x)`,
// `f2 = cos(7.8y)`, `f3 = cos(7.75y)`, `s0`, and `s1` to `real const &` reproduces 21 consecutive retail wave
// instructions verbatim (`fstp [esp+0x1c]`, `8.2x`/`sin x`/`cos 7.8y`/`cos 7.75y`, `fxch st(3); fsin; fmul st(1);
// fmul st(2); fadd st(3); fmul 0.5f; fstp [esp+0x18]`, SSE `* 0.03f`, `fstp st(2)/st(1)/st(0)`) with zero dead store
// (`580` with `w`, `577` with separate `c` at `2622 B`, `fr 0x58`, `mk 244`; `+ add_scaled` persp `671`/`670`; without
// `rs0`/`rs1` `536` at `fr 0x54`; `rp` omitted `587`; passing args into `__forceinline`/`static inline` `real const &`
// helpers folds back to `530`/`531`/`534`, with `real *` outputs `661`); two separate `real *` outputs + dead `w->k`
// store `642..681` (`fr 0x58..0x5c`, `2578..2641 B`).
// M3 lane 13 r209 (reduced-image screen with 0x42c50, 0x42b20, 0x43720 and 0x43740, all MATCH each run; control 536).
// Frame reading: the special arm's first cross stays a 12-byte object in w's slot while the perspective arm's two
// crosses are promoted to scalars; retail keeps that first cross's components apart (k +0x14, j +0x10, i in w's slot)
// with the three products it shares with w at +0x18/+0x1c/+0x20. Forms: both scaled adds on v1 through
// point_offset_along_vector (no casts) 536 (same code, the cross still an aggregate); diagnostic, restored at once: the
// first cross and its add written by components 658 (2672 B, frame 0x50); both wave values ahead of the first cross 654
// (2590 B); the input copies `vector3f const` 536; the perspective half `real const` 536. Body unchanged.
// M3 lane GC r27 (20 untried fast trials across 2 batches with 0x42c50, 0x42b20, 0x43720 and 0x43740 MATCH and 0x4a1e0
// unchanged at 303; control 536 at 2622/2622 B, +0x2, fr 0x54, al 591, mk 475; body unchanged). Finding: storing the two
// wave values in an 8-byte `point2f wave` (or `real wave[2]`) without volatile, helpers, or dead writes forces MSVC to
// spill both `wave.y` (`fstp [esp+0x2c]`) and `wave.x` (`fstp [esp+0x28]`) as rounded floats and scale both in SSE
// (`* 0.03f`, `* 0.025f`), snapping exact frame 0x60, `-1.0f` in xmm1, `inv` +0x10, `shape0` +0x14, `v1`/`v2`/`v3`
// +0x34/+0x40/+0x58, and first diff +0x18 (`634`, 2670/2672 B, mk 357/351). Writing one scaled wave add per component
// with `point2f wave` + separate `c` collapses masked diffs from 475 to 203..206 at fr 0x60 (`612` at 2631/2622 B,
// + clean extras `605` at 2625 B, 677/679 insns; without `point2f`: c-comp 644/645 at fr 0x58, both-comp 647 at fr 0x54,
// + persp `add_scaled`/`scale` 649, diagnostic `real const &` 621 at mk 239). Reusing `w` with `point2f wave` shrinks the
// frame to 0x5c (`649`, + clean extras 577 at 679/679 insns, + k1/k0 comp 624/631 at 2622 B, + persp `add_scaled`/`scale`
// 667, diagnostic `real const &` 644). Inline `trig_sin`/`trig_cos` helpers 583 (2622 B); 4-arg `double` `wave_mix` 586
// (2622 B). Left: `v4`/`w` slot swap (+0x4c/+0x64) and retail's x87 `fxch st(3)` late pops on `sin(x)`/`cos(7.8y)`/`cos(7.75y)`.
// M3 lane GB r92 (18 compiled untried fast trials across 2 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and
// 0x43740 MATCH and 0x4a1e0 unchanged at 303; control 536 at 2622/2622 B, +0x2, fr 0x54; body unchanged): on HEAD,
// perspective arm via `cross3f_staged` + `vector3f_add_scaled`/`point_offset_along_vector` + `vector3f_scale` 638/638
// (2603 B, 673/679 insns; + `d`-first in-place + inline shifts + `default:` first 640/641), `d`-first in-place +
// inline shifts + `default:` first + `cross3f_staged` persp order 534 (2622 B; same with retail `h` factor order or
// `left_axis` declared before `up_axis`, and 536 with `point_offset_along_vector` waves + separate `c`, or with `s1`
// before `c`). On `point2f wave` + separate `c` (`fr 0x60`, repro 612 at 2631 B, `sh0` +0x18): renaming/declaring
// `left_axis` before `up_axis` stays 612 (`v4` still at +0x4c, `w` at +0x64), + retail persp/shifts/`d`-first 605
// (2625 B, same with `s1` before `c` or `s0` before `s1`; `real wave[2]` 606 at 2624 B; + `vector3f_add_scaled` persp
// 630 at 2602 B, `fr 0x64`), component-wise `v4` wave add + `vector3f_add_scaled` `c` + retail body 618 (exact 2622 B,
// `fr 0x60`, `sh0` +0x14, `v4`/`w` still swapped).
// M3 lane GB r95 (16 compiled untried fast trials with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740 all MATCH and
// 0x4a1e0 unchanged at 303; control 536 at 2622/2622 B, +0x2, fr 0x54; body unchanged): calling `sin((double)...)`/
// `cos((double)...)` in `s0` removes `sinf`/`cosf` `fst` rounding stores but widens `* 0.5f` to `fmul qword ptr`
// (proving retail's `s0` sum/product is `float`-typed): HEAD `s0` order / retail `8.2x, sin x, 7.8y, 7.75y` order /
// `* 0.5` double all 665 (2576 B, fr 0x58), named `real` locals 657 (2587 B), named `double` locals 645 (2596 B),
// `point2f wave` 640 (2608 B, fr 0x5c, mk 222; + component-wise `v4` add + clean body 672 at 2572 B, fr 0x50; + `w`
// reuse 681 at 2672 B), + clean body with separate `c` / `w` reuse 664 / 663 (2658/2657 B), + `vector3f_add_scaled`
// split persp 675 (2570 B). Splitting `sx`/`r` ahead of `sy`/`s` in perspective arm on HEAD: `vector3f_scale` 612
// (2622 B, fr 0x54), `cross3f_staged` + retail `k,i,j`/`i,k,j` order 660 (2686 B), + `double` `s0` + clean body 664
// (2658 B), + `point2f wave` (with/without `p0`/`p10` before `f0c`) 668 / 667 (2674 B, fr 0x60, +0x6). Body unchanged.
// M3 lane GC r33 (32 compiled untried fast trials across 3 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740
// all MATCH and 0x4a1e0 unchanged at 303; control 536 at 2622/2622 B, +0x2, fr 0x54; body unchanged). Structural x87 wave
// breakthrough (zero dead stores, zero `real const &`, zero pragmas, zero one-caller helpers): holding the four mixed-
// wave factors `{ x * 8.2f, (real)sin(x), (real)cos(7.8y), (real)cos(7.75y) }` in a 4-element aggregate (`real wf[4]` or
// `struct s_wf`) reproduces all 21 consecutive retail wave instructions (`8.2x`, `sin x`, `cos 7.8y`, `cos 7.75y`,
// `fxch st(3)`, `fsin`, `fmul st(1)`, `fmul st(2)`, `fadd st(3)`, `fmul 0.5f`, `fstp`, SSE `* 0.03f`, `fstp st(2)/st(1)/
// st(0)`): on HEAD `542` (`2622 B, fr 0x54`; on `530` base `536`; with `wave_pt` `538`, `mk 154`); combined with
// `point2f wave` + `point_offset_along_vector` + `cross3f_staged` + separate `c` + clean retail body (`const` shapes,
// `default:` first, retail persp store order, inline camera shifts, `d`-first `vector3f_scale`) reaches `554` (`2624 B,
// +0x6, fr 0x60, 679/679 insns, mk 121`, first 58 insns byte-exact with `inv` +0x10, `shape0` +0x14, `v1` +0x34, `v2`
// +0x40, `v3` +0x58; `real wave[2]` `555` at `mk 119`; + `vector3f_add_scaled`/`vector3f_scale` persp `582` at `al 493,
// mk 102`; reusing `w` `574` at `2622 B, fr 0x5c`; plain `cross3f` `629`; component-wise `v4`/`c`/both `640..671` at `mk
// 121..153`; `real wf[6]` `621` at `fr 0x6c`). Left on the `554` form: 8-byte `wave` overlays `w` at `+0x28`, leaving
// `v4` at `+0x4c` and `c` at `+0x64` (retail: `s0` `+0x18`, `s1` `+0x1c`, `w` `+0x4c`, `v4` `+0x64`). Match-only split-
// `if (special)` diagnostics + `real wf[4]`: on HEAD `474` (`2626 B, fr 0x60, 679/679 insns`, snapping `s0` +0x18, `s1`
// +0x1c, `c.i` +0x4c and `v1` +0x34 verbatim; + clean body `603`; + `add_scaled` persp `638` at `mk 119`; ternary `s1` +
// `wf[4]` `514` at `2622 B, fr 0x58, mk 134`). Also tried (`fx3=0`): `__forceinline` and plain `inline` `real const *`
// wave helpers `537`/`537` (+ `point2f` comp `618` at `2622 B, fr 0x60`), wave ctor struct `633`, `s`-first persp + `w`
// ahead `634`; on GB r87's `530` base: `sinf(s1)` `531`, `sinf`/`cosf` both `531`, named doubles `574`, `p0/p10` + early
// `f2c/f3c` `643` (separate `c` `644`), double `* 0.5` + named denoms `530`. Body unchanged at 536.
// M3 lane GC r35 (26 compiled untried fast trials across 2 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740
// all MATCH and 0x4a1e0 unchanged at 303; control 536 at 2622/2622 B, +0x2, fr 0x54; body unchanged). On `real wf[4]`
// with single `if (special)` (no split-if): component-wise wave adds with inline `(s0 * 0.03f)` and `(s1 * 0.025f)`
// prevent `s1` sinking and x87 folding, snapping `s1` to `[esp+0x1c]`, `s0` to `[esp+0x18]` and all 21 wave insns
// verbatim (`653` at `2653 B, fr 0x50`; `c` rows only `608` at `fr 0x58` / named `k1` `652`; `s1` before `c` `539`;
// `v1`-reading `s1` / both `612` / `620`; outer `s1`/`s0` `539`; `real wf[5]` `609`; `vector3f_add_scaled` + rename `539`;
// `w`-first split `670`). Combining `wf[4]` with a `k,j,i`-storing cross helper matches retail's `k,j,i` cross and
// shared-product `subss` order: single-`if` scale-first wave rows + `add_scaled` persp `628` (`2622 B, fr 0x58, al 472,
// mk 119`, `c` shares all 12 B of `w`; `retail_staged` persp `620` at `fr 0x50`; `w` reuse `627`; `v4` rows only `644`;
// scalar `ck/cj/ci` `697` / HEAD `664` at `fr 0x4c`), `point2f wave` + `add_scaled`/`retail_staged` `625`/`632` (`2622 B,
// fr 0x5c`). On match-only split-`if` + `wf[4]` (`fr 0x60`): renaming `v3`/`v4` either way keeps `v4` at `+0x58` and `v3`
// at `+0x64` (`474` HEAD, `603` retail / `w`-reuse, `638` at `+0x18, mk 119` with `add_scaled` persp; `point2f` `w`/`v4`
// rename `554`); + `k,j,i` cross `624` (`fr 0x58`), + scalar `ck/cj/ci` `618` (`2622 B, fr 0x64`, proving retail's `0x60`
// has `c.j`/`c.k` in two 4-byte cells while `c.i` alone shares `w.i`). Body unchanged at 536.
// M3 lane GC r37 (23 compiled untried fast trials across 2 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740
// all MATCH and 0x4a1e0 unchanged at 303 except out-of-line by-value persp 322; control 536 at 2622/2622 B, +0x2,
// fr 0x54; body unchanged). Keeping `cross3f_staged(&v2, &v4, &w)` for `w` stops `w.i` register promotion, keeps all
// three components of `v4` in registers across entry, matches retail's 10-insn `v2`/`v4` preload schedule verbatim, and
// packs `w` ahead of `v4`: on `real wf[4]` + scale-first wave rows + `add_scaled` persp + `d`-first `vector3f_scale`,
// direct `c.k, c.j, c.i` (`650`, `2593 B, fr 0x58, mk 86`, lowest masked diff yet without split-if; `k,j,i` helper on
// `c` only `622` at `2592 B, mk 87`; non-union `color3f c` identical `650`/`604`, ruling out union-vs-struct as the
// cause of `c` coalescing wholesale with `w`), + `k,j,i` helper on `r`/`s` `604` (`2622/2622 B, fr 0x58, 680/679 insns,
// al 461, mk 117`; same `604` with `s1` before `c` or `const v2/v3/v4`; `point_offset_along_vector` `v4` + comp `c`
// `602` at `mk 108`; retail persp store order `669` at `fr 0x50`). Return-by-value `cross3f_val_kji(&v4, &v2)` for `c`
// + `cross3f_staged` for `w`/`r`/`s` `620` (`2622 B, fr 0x64, mk 105`, copies return temp into `c`; + `poav` `v4` `632`);
// `cross3f_staged` all 4 + scale-first rows `647` (`2586 B, fr 0x58, mk 108`); by-value persp cross `897` (`2810 B`,
// outlines); 3-iter wave loops `650` (`fr 0x5c`); `vector3f_scale`+`vector3f_add` both waves `657` (`fr 0x60, +0x6,
// s1=s0=+0x14`); 4 plain `real`/`double` locals or 4-arg inline helper with deferred `sin(wa)` lose `fxch st(3)` (`639`/
// `626`/`639`, `fr 0x58`). On GB r87's `530` clean base: `const v2/v3/v4` `531`, `color3f` `d`-first `531`, `denom`
// `if`/`else` `532`, field-wise `old20`/`old30` `587`, `switch (source->type)` + all-4 `cross3f_staged` + sep `c` `537`.
// M3 lane GA r103 (30 compiled untried fast trials across 3 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and
// 0x43740 all MATCH and 0x4a1e0 unchanged at 303; control 536 at 2622/2622 B, +0x2, fr=0x54; body unchanged). New
// match-only structural lead (`679/679` insns, `fr=0x58`, exact relative home order `inv`/`shape0`/`s0`/`s1`/`v1`/
// `v2`/`w`/`v3`/`v4`): pairing direct `c.k, c.j, c.i` + scale-first component wave adds + `cross3f`/`cross3f_staged`
// for `w` with `vector3f_add_scaled(&v2, &r, sx, &r)` / `vector3f_scale(&r, k, &result->v20)` (and `s`) in the
// perspective arm reaches `472` (`2636 B, al=458, mk=203` on HEAD body with `wf[4]`, `481`/`482` with clean body +
// plain/`staged` `r`/`s`, `s1`-before-`c` `482`) and `498` WITHOUT `wf[4]` (`2640 B, al=480, mk=231`; clean body
// `506` at `2637 B, mk=229` -- NOT kept: writes `cross3f`/`vector3f_add_scaled` by hand and grows `2622 -> 2636..2640 B`).
// Ablations on that `472`/`498` base: replacing `vector3f c` with three scalars `real ck, cj, ci` (either decl order,
// `s1`-first, `retail`/`HEAD` persp, without `wf[4]`, or 3-out inline helper) sinks `c` past the waves (`659..694`,
// `2552..2575 B, fr=0x4c`); `cross3f`/`cross3f_staged` for `c` `618..625` (`fr=0x58`); direct `w` `k,j,i` `599`
// (`2622 B`); `vector3f_add_scaled`/`point_offset_along_vector` on both waves `637`/`667`/`671` (`fr=0x54`) or `v4`
// wave only `676`; `HEAD`/`retail` persp `656`/`666` (`fr=0x50`). Pure `HEAD` + perspective `add_scaled`/`scale` alone
// `674` (`2628 B`, + `wf[4]` `668`); clean `HEAD` + `cross3f_staged` `c`/`w` + `point_offset_along_vector` waves `536`.
// M3 lane GC r41 (42 compiled fast trials across 3 batches, 35+ untried, with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and
// 0x43740 all MATCH and 0x4a1e0 unchanged at 303; control 536 at 2622/2622 B, +0x2, fr=0x54; body unchanged). On HEAD:
// perspective `r`/`s` inline `add` + `vector3f_scale` `675` (`2629 B`), `vector3f_scale(&c, scale, &c)` before `d` `536`
// (`d` before `c` `534`, re-measured), dropping `mc`/`md` `673` (`2690 B`), inline `special ? &g_4b9dac : &camera->v28`
// arg `678` (`fr=0x58`), `cross3f_staged` persp + inline `-1.0f/f14`, `-1.0f/f18` + `k` local `638` (`2603 B`; + inline
// `inv*0.5f` + `default:` first + inline camera shifts + `d`-first `vector3f_scale` `651` at `2595 B`), inline
// `inv*0.5f` retail-order persp + clean extras `561` (`2622 B`), clean extras + `(f2c-f28)*0.025f*0.5f` `596` (`2607 B`).
// `cross3f_staged(&v2, &v4, &w)` before the `c` wave add + `cross3f_staged(&v4, &v2, &c)` + clean extras keeps retail
// `fr=0x60`, `+0x6` and `2622 B` (`580`, `mk=330`; + inline persp `651` at `2589 B`). On the `GA r103` `472` base
// (repro `473` at `2637 B, fr=0x58, 679/679` insns; + clean extras `481` at `2632 B`): named `k0`/`k1` wave scales sink
// `s1` (`634` at `2603 B, fr=0x54`, same with `d`-first `vector3f_scale`; `w` before `c` wave `647`; `w` after `c`/`s0`
// `655` at `fr=0x4c`; scalar `ck/cj/ci` + `w` before `c` wave `730` at `fr=0x50`); with inline `(s0*0.03f)`/`(s1*0.025f)`
// waves, reusing `w` via `cross3f_staged(&v4, &v2, &w)` hits `627` (`2622 B, fr=0x58`; + clean extras `638`; no `wf[4]`
// `624`; `HEAD`/retail persp `646`/`651` at `fr=0x50`; `point_offset_along_vector`/`vector3f_add_scaled` `668`/`667` at
// `fr=0x54`; `s1` first or vector-first rows `627`; direct `w.k,j,i` `597` at `2622 B, fr=0x58, 679/679, mk=229` -- moves
// `w` ahead of `v2`, proving retail's first cross is not written directly to `w`); placing `w` before `c` wave grows to
// `fr=0x64` (`622` direct `c`, `626` staged `c`); inlining `-1.0f/f14`, `-1.0f/f18` eliminates the `sy` spill and matches
// retail's two-divide persp schedule (`637`/`643`/`650` at `2593..2603 B, fr=0x58, mk=231..252`; split `r`/`s` `647`;
// `point_offset_along_vector` `v4` + inline `c` `648`/`667`; no `wf[4]` `647`). Left: `c` still coalesces 12-for-12 with
// `w` (`fr=0x58`) instead of retail's `fr=0x60` (`c.i` at `+0x4c`, `c.j` at `+0x20`, `c.k` at `+0x24`). Body unchanged.
// M3 lane 8 r295 (reduced-image screens with 0x4a1e0 (303 each run), 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740
// (MATCH each run); control 536 at 2622 B, frame 0x54). Frame reading: ours packs inv, one shared 4-byte cell, three
// 4-byte temporaries, shape0 and five vectors (v1, v2, w with the first cross, v4 with d, v3 with c); retail's 0x60 has
// nine 4-byte cells below v1 (inv, shape0, the two wave values, c.j, c.k and the first cross's three first products,
// subtracted again by the second cross, which keeps the three second products in XMM1-XMM3 across the waves). Forms:
// both crosses through the staged helper 537; only the second through it 536 (same code); the staged first cross moved
// after the two waves 654 (2590 B), with the staged second cross as well 655 (2589 B); the mixed wave ahead of the plain
// sine 536 (same code). Body unchanged.
// M3 lane GC r49 (20 compiled untried fast trials across 2 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740
// all MATCH and 0x4a1e0 unchanged at 303 throughout, 0 caveats; control 536 at 2622/2622 B, +0x2, fr 0x54; body
// unchanged): on HEAD, `vector3f_negate_ab(&c, &w)` 715 (`2558 B, fr 0x48`), split `r`-then-`s` `cross3f_staged` +
// inline-div `vector3f_add_scaled`/`vector3f_scale` 683 (`2605 B`), `s_cross_c` ctor struct 672 (`2660 B, fr 0x58`),
// function-scope `wave_c` 536 (same code), by-value `add_scaled_val(&v1, c, ...)` 638 (`2641 B, fr 0x60, +0x18`). On
// the `GA r103` `wf[4]` + perspective `add_scaled`/`scale` match-pursuit base: `real c[3]` 630 (`2622 B, fr 0x58`),
// `color3f const` agg init 630 (`2622 B, fr 0x58`), `s_cross_c` ctor 636 (`2622 B, fr 0x58, al 327`), return-by-value
// `vector3f const c` 570 (`2628 B, fr 0x64, 679/679`), function-scope `wave_c` before/after `w` 629/629 (`2622 B, fr
// 0x58`), inline-div persp 638 and split `r`-then-`s` 639 (`fr 0x58, mk 182`), `cross3f_kji_store` for `c` 642 (`2606 B,
// fr 0x58, al 320, mk 188`; + plain `cross3f(&v2, &v4, &w)` + clean extras 638 at `al 307, mk 183`; + `poav` waves 642;
// all-4 `kji_store` 642), and by-value `add_scaled_val` for `c` 537 (`exact 2622/2622 B, fr 0x60, +0x6, fx3=1`; +
// `kji_store` + clean extras 553 at `2622 B, fr 0x60, +0x6`; on both waves 695 at `fr 0x60`). All 12-byte local forms of
// `c` still coalesce 12-for-12 with `w` (`fr 0x58`), while by-value copy adds a full 12-byte slot (`fr 0x60`) rather
// than spilling `c.j`/`c.k` to `+0x20`/`+0x24` with `c.i` alone in `w`. Body unchanged at 536.
// M3 lane GC r51 (18 compiled untried fast trials + 1 repro across 2 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720
// and 0x43740 all MATCH and 0x4a1e0 unchanged at 303 throughout; control 536 at 2622/2622 B, +0x2, fr 0x54; body
// unchanged): on the `wf[4]` + `vector3f_add_scaled`/`vector3f_scale` persp + `d`-first `vector3f_scale` base (repro
// 626 at `2622 B, fr 0x58, fx3=1`): `double wf[4]` 634 (`2630 B, fr 0x58, fx3=1`), `cross3f_staged(&v4,&v2,&c)` +
// plain `cross3f(&v2,&v4,&w)` 627 (`fr 0x58`; + `vector3f_add_scaled` waves 666 at `fr 0x54`; + `w` before `c` wave
// 624 at `fr 0x64`), `s1` before `cross3f_staged` 628 (`fr 0x58`), outer `c` before `v1` or between `v2`/`v3` 626/626
// (`fr 0x58`), `point2f wave` 624 (`2622 B, fr 0x5c, mk 200`), staged `ck/cj/ci` locals into `c` + `vector3f_add_scaled`
// 643 (`fr 0x54`), `v4` retail-mul-order + `point_offset_along_vector` `c` 638 (`fr 0x54`), `vector3f_negate_ab(&c,&w)`
// 655 (`fr 0x4c`), interleaving `cross3f_staged(&v2,&v4,&w)` after `v1.y` before `v1.z` 620 (`2622 B, fr 0x64, mk 194`,
// matches `subss` placement between `v1.y` and `v1.z` while preventing `c`/`w` reuse), and scalar `ck/cj/ci` with `w`
// before `c` wave / after `v1.x` / after `v1.y` 669/692/692 (`fr 0x54`/`0x4c`/`0x4c`, still sinks `c` past the waves).
// On HEAD 536: `if/else` for `flags->w8e` 574 (`fr 0x54`), `if (w8e != 1)` + `add_scaled` persp 672, `color3f c`/`d` +
// `d`-first `vector3f_scale` 534 (`2622 B, fr 0x54`, -2 under keep bar). Body unchanged at 536.
// M3 lane GC r53 (17 compiled untried fast trials + 1 repro across 2 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720
// and 0x43740 all MATCH and 0x4a1e0 unchanged at 303 except outlined helper 322; control 536 at 2622/2622 B, +0x2,
// fr 0x54; body unchanged): on the `wf[4]` + `cross3f_staged` + perspective `vector3f_add_scaled`/`vector3f_scale` +
// `d`-first `vector3f_scale` base (repro 635 at `2607 B, fr 0x58, al 592, mk 138, fx3=1`): a file-local staged cross
// storing `i, k, j` for `c` drops `635 -> 422` (`exact 2622/2622 B, fr 0x58, ins 689/679, al 354, mk 141, fx3=1`,
// aligning the entire 200-insn color tail; NOT kept: match-only `wf[4]`, one-caller helper, `fr 0x58`, +10 insns); on
// that `422` form, inline `-1.0f/f14`, `-1.0f/f18` + `default:` first + inline camera shifts `566` (`2604 B, fr 0x58,
// al 338, mk 113`; + inline `inv*0.5f` `624` at `2590 B, mk 110`; + `vector3f_add_scaled` waves `640` at `fr 0x54`);
// two-staged (`k, j` locals, direct `result->i`) cross on `c` alone `636` (`2606 B`), on all four crosses `636`,
// reusing `w` `648` (`mk 136`), `s1` ahead of it `636`; file-local whole-special helper outlines (`1080`, `2213 B`)
// while `__forceinline` gives `667` (`2571 B, fr 0x58, mk 128`); `real waves[2]` (`waves[1]=s1; waves[0]=s0;`) `629`
// (`2622 B, fr 0x5c`); by-value scale+add helpers for both waves `676` (`2657 B, fr 0x64`); diagnostic `c.i` in
// `vector3f` + scalar `ck`/`cj` `705` (`2537 B, fr 0x4c`, `ck`/`cj` still sink past `s0`). On HEAD 536: `real
// waves[2]` `634` (`2670 B, fr 0x60`), two-staged cross on `c` + `d`-first `vector3f_scale` `535` (`2622 B, fr 0x54`),
// clean `default:` first + inline camera shifts + `d`-first `vector3f_scale` `535` (`2622 B, fr 0x54`, + inline-div
// `cross3f_staged` persp `651` at `2595 B`). Body unchanged at 536.
// M3 lane 6 r305 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740 MATCH each run and 0x4a1e0 at 303
// unless noted; control 536 at 2622 B, frame 0x54; body unchanged). Question: does the return of a value-returning
// inline give the block boundary that keeps retail's two wave values and the first cross's j and k out of the scaled
// adds (the split lead's effect with one test in the body)? A file-local inline holding the first cross and both wave
// values (two `real *` outputs) that returns true, the two adds under its test: plain `inline` 836 (2455 B, the helper
// stays out of line, 0x4a1e0 287), forced inline 654 (2590 B: the constant result folds first, the same code as r273's
// two-output helper); the same with the staged cross written into w 872 out of line / 654 forced. The inline taking
// `special`, returning false at once when it is clear, and the body's one if/else testing its result: 630 forced
// (2622 B, first difference still the frame); with the staged cross into w 825 out of line / 627 forced; with the
// cross's k and j as two more `real *` outputs, its i written into w and the second add written out on them 819 out
// of line / 647 forced (2661 B, frame 0x60 as retail, first difference at +0x6, but the wave values are still
// evaluated at their adds). An inline's return is no boundary for this build: its result test is folded or threaded
// before the values are placed, so the split lead's two visible tests remain the only form with retail's cells.
// M3 lane 7 r289 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740 MATCH and 0x4a1e0 at 303 each run;
// control 536 at 2622 B, frame 0x54; body unchanged). Question: on the split lead (frame 0x60 as retail, v3 and v4 in
// each other's homes) does the declaration order of v3 and v4 put them back? Split lead re-measured 476 (2630 B); with
// v4 declared ahead of v3 492 (2630 B: the two copies trade places, v4 stays at +0x58 and v3 at +0x64, so the homes
// follow the reference counts, not the declarations); the split lead with the four mixed-wave factors in a
// four-element array 476 (2625 B, aligned 549), with v4 declared first 492 (aligned 556); the split lead with the
// first cross through cross3f_staged and v4 declared first 492 (2630 B). Left on the 2625 B form: the -1.0 constant
// in XMM4 and the reciprocal in XMM3 at the entry (retail XMM1 and XMM5), which rotates every product register of
// the special arm, v2.j multiplied from memory twice where retail loads it into the freed XMM5, and the v3/v4 homes.
// M3 lane 14 r215 (fast screen with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740 MATCH and 0x4a1e0 at 303 each run;
// control 536 at 2622 B, frame 0x54, 593 rows apart by a line alignment): v3 chosen by an if / else if / else
// statement 718 (2680 B); the two shape pointers as two ternaries on the shape type 710 (2657 B); the four vectors
// chosen in one if/else on special 759 (2706 B); the mode stored ahead of the six pins in the first arm only 521
// (2622 B, but 624 rows apart: retail stores the mode after the pins, so this is a register coincidence, not kept);
// in all three arms 577. Body unchanged.
// M3 lane 7 r291 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740 MATCH each run; control 536 at
// 2622 B, frame 0x54). Reading: retail forms the first cross in k, j, i order with the operand order of
// cross3f_staged(&v4, &v2, ...) and keeps one product of each row (v4.i * v2.j, v4.k * v2.i, v4.j * v2.k) in a cell
// that the second cross reuses (w = row - product). Forms: the two scaled adds in the other order 652 (2594 B); the
// same with the first cross through cross3f_staged 652; the cross's add placed between s0 and the v4 add 652; the
// perspective arm's half inverse named ahead of its two crosses 626 (2640 B); the second cross formed ahead of the
// first 685 (2596 B). Body unchanged.
// M3 lane 16 r256 (H2M_FAST with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740, all MATCH each run; control 536 at
// 2622 B, frame 0x54). Forms: the special test with the flags on the left of each mask 536 (same code); the
// perspective arm's half inverse named ahead of the two reciprocals 542 (2630 B); the second reciprocal named ahead of
// the first 537 (2625 B); the first row of the perspective product as `(r.i * sx + v2.i) * k`, as its other rows, 536
// (same code); the perspective arm's two crosses in the other order 641 (2602 B). Body unchanged.
// M3 lane 1 r231 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720, 0x43740 and 0x4a1e0): retail computes the plain
// wave value first, rounds it into its own cell and scales it in SSE; ours sinks it to its scaled add. Forms: the wave
// inputs read from the position copy `v1` (the camera point on that path) in place of the camera global 621 (2646 B,
// frame 0x58; the plain wave is then computed first and stored to +0x1c as retail, -1.0 rides in XMM1 as retail and
// both values are scaled in SSE, the cost being stack reads where retail reads the global; a lead only); the position
// picked by a pointer (`origin = special ? &camera point : &source point`, `v1 = *origin`) with the wave inputs read
// through it 679 (2622 B); only the plain wave from `v1` 629 (2654 B); `inv` with no initialiser, set to -1.0 in an
// else arm of case 1, 692 (2636 B); the 621 form with the mixed wave and its add in their own block 621 (same code).
// Body unchanged.
// M3 lane 14 r219 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740 MATCH and 0x4a1e0 at 303 each run;
// control 536 at 2622 B, frame 0x54). Forms: the two wave values computed ahead of the first cross in the one special
// block 654 (2590 B); the special code split in two `if (special)` blocks with only the wave values in the first (the
// cross, both adds and the second cross in the second) 630 (2622 B). On lane 14 r149's split lead (re-measured 476 at
// 2630 B; match-only, its second test repeats the first): the wave values ahead of the first cross in its first block
// 496 (2631 B); the second block written as `if (!special) w = ...; else { adds, second cross }` with the first block
// keeping no else 476 (same code: the input copy's else arm stays laid out after the mode switch, retail has it right
// after the special code); the first block as `if (!special) w = ...; else { cross, waves }` 646 (2664 B). Body
// unchanged.
// M3 lane 6 r311 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740, all MATCH; control 536 at 2622 B,
// frame 0x54). Retail keeps -1.0 in XMM1 from the entry and the reciprocal in XMM5 through both arms; ours loads 1.0
// into XMM3 at the type-0 arm and keeps the reciprocal in XMM1. Forms: v4 declared ahead of v3 554 (2622 B); the
// special flag computed ahead of the shape pointers 701 (2643 B); the two zero stores of f2c/f3c written once after
// both arms under `if (source->type != 1)` 709 (2674 B); the second switch with `case 1` written ahead of `default`
// 536 (same code); the shape test written `type_low != 0` first 540 (2622 B). Body unchanged.
// M3 lane 11 r230 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740, all MATCH each run; control 536
// at 2622 B, frame 0x54). Forms: `inv` declared after the special flag 664 (2624 B); the first switch as an if / else
// on the mode 574; `w` initialised from the source vector at its declaration with no else arm 678; `w` declared first
// 536 (same code); both maxima nested left first (`MAX(MAX(ca, cb), cc)`) 599. Body unchanged.
// M3 lane 3 r377 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740, all MATCH each run; control 536 at
// 2622 B, frame 0x54). Retail evaluates the plain wave on the x87 stack while it forms the first cross (k, j, i, one
// product of each row kept for the second cross) and stores it before the mixed wave; ours starts with the mixed wave.
// Forms: the plain wave's phase named as a double ahead of its sine 577 (2627 B); the first cross through
// cross3f_staged 536 (same code); the mixed wave computed ahead of the first cross 654 (2590 B); the plain wave ahead
// of the first cross with the cross through cross3f_staged 536 (same code); the plain wave scaled by 0.025 where it is
// computed (its add taking it directly) 642 (2604 B). Body unchanged.
// M3 lane 11 r234 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740, all MATCH each run; control 536
// at 2622 B, frame 0x54): both side reciprocals as `-(1.0f / f)` 681 (2692 B); the colour test as `2.0f < m` 536; the
// special flag with `!= 0` on each bit test 536; the saved-row copies through `vector4f const *` casts 536 (same code
// each); case 1's up pointer declared inside its `source->type != 1` block 678 (2638 B). Body unchanged.
// M3 lane 8 r317 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740, MATCH each run; control 536 at
// 2622 B, frame 0x54): the overall maximum as `MAX(md, mc)` 536; the `d` copy ahead of `c` 536; the vertical shift
// read after the first shifted add (retail loads it there) 536 (the three the same code); `md` computed ahead of `mc`
// 596; case 1's up vector scaled from the selected copy `v2` 658 (2582 B: retail selects the pointer again). Body
// unchanged.
// M3 lane GC r78 (18 untried compiled fast trials + 1 flag diag across 2 batches with 0x42c50, 0x42cf0, 0x42b20,
// 0x43720 and 0x43740 all MATCH each run; control 536 at 2622/2622 B, +0x2, fr=0x54, al=517, mk=217; body unchanged):
// double-arg trig sum rounded to `real` before `* 0.5f` 665 (`2576 B, fr=0x58`; + float sum in `s1` 665; + `cross3f_staged`
// into `w` 663), explicit `(real)` on each double-arg trig call 654 (`2584 B, fr=0x58`); `vector3f_assign` in perspective
// arm, `g_4b9da0.n[0]`/`n[1]` wave coords, file-local inline shape-zero predicate, and `/Ob1` flag diagnostic all tie 536
// (same code); perspective arm via existing `vector3f_scale` + `vector3f_add` + `vector3f_scale` stops `0.5f` hoisting
// above `source->type == 0` and holds `0.5f` in `xmm7` through the `m > 1.0f` colour tail (`684`, `2605 B, mk=172`;
// reversed `vector3f_add(&v2, ...)` 684; inline `inv * 0.5f` 670 at `2622 B, mk=179`; named `sx`/`sy` 675 at `2622 B`;
// + `cross3f_staged` on `r`/`s` 685, all four into `c` 686, all four into `w` 685, + `d`-first `vector3f_scale` 685;
// split `r`-then-`s` staged 622 at `2604 B, al=432, mk=163`; on match-pursuit `wf[4]` with staged `w` 688 at `mk=166`
// and with `point2f` + separate `c` 671 at `2625 B, +0x16, fr=0x60, mk=155`). Body unchanged at 536.
// M3 lane GC r80 (15 untried compiled fast trials + 2 re-measures/repros with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and
// 0x43740 all MATCH throughout and 0x4a1e0 unchanged at 303; control 536 at 2622/2622 B, +0x2, fr=0x54, al=525, mk=198;
// body unchanged): on HEAD: `case 1:`/`case 2:` in both mode switches 625 (`2630 B`); `switch (source->type)` (`0`/`1`/
// `default`) 541 (`2627 B`); a file-local staged cross storing `i, k, j` on `c` alone 633 (`2622 B, mk=183`); tail-
// merging `result->f5c` via a local in switch 2 `case 1` cuts `[eax+0x5c]` stores from 3 to retail's 2 at 585 (`2622 B`,
// + `default:` first + inline shifts + `d`-first `vector3f_scale` 586, + in-place `*= scale` 586); perspective arm via
// `cross3f_staged` + `vector3f_add_scaled(&v2, &r, sx, &r)` + `vector3f_scale` re-measured 639 (`2597 B, mk=188`), and
// with scalar `r.i * k` / `k * s.i` 638 (`2598 B, mk=154`); a file-local inline clamp helper 536 (same code); in-place
// `d.i *= scale; ...; c.i *= scale; ...` 534 (`2622 B, mk=193`, -2 under keep bar); `p0 = v1; p10 = v1; f0c = 1.0f;`
// 538 (`2622 B`). On GC r53's held `422` base (repro 422 at `2622 B, fr=0x58, al=287, mk=111, fx3=1`): `f5c` tail-merge
// 424, + scalar `k * s.i` 424 (`mk=123`), + `switch (source->type)` 438, + `p0/p10` before `f0c` 426; plain `cross3f` on
// `w` 423. Body unchanged at 536.
// M3 lane 3 r386 (fast screens with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740, all MATCH each run; control 536 at
// 2622 B): the two zero stores of f2c and f3c chained (`result->f2c = result->f3c = 0.0f;`) in both arms 535 (one point,
// under the bar); v3 chosen by an if / else-if chain 718 (2680 B); both shape pointers as conditional initialisers 710
// (2657 B); the wave scales written constant first (`0.03f * s0`, `0.025f * s1`) 536 (same code); the colour level kept
// in a local and stored to `*mode` once after the three arms 593. Body unchanged.
// M3 lane GD r87 (23 untried compiled fast trials across 2 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740
// all MATCH and 0x4a1e0 unchanged at 303 throughout; control 536 at 2622/2622 B, +0x2, fr=0x54; body unchanged): on
// HEAD: three `real` locals for the mixed-wave trig factors (no phase local) `535` (`2622 B`, -1 under bar); reversed
// mixed-wave sum/product order, `((f2c - f28) * 0.025f) * 0.5f` alone, a file-local inline `short`-type shape-0
// predicate, and declaring `d` before `c` with `d`-first `vector3f_scale` all tie `536` (`2622 B`); a late-defined
// static non-inline mixed-wave helper `537` (`2622 B`); swapping `if (!(0x20 & flags->flags))` in switch 2 `case 1`
// `574` (`2622 B`); both `c` and `w` crosses ahead of the wave expressions `665` (`2581 B`, plain) / `666` (`2580 B`,
// staged); perspective `vector3f_add_scaled` directly into `result->v20`/`v30` followed by in-place `vector3f_scale`
// `754` (`2696 B`; with inline divisions `696` at `2648 B`). Placing plain `cross3f(&v2, &v4, &w)` between the `v4` and
// `c` wave adds hits retail's `fr=0x60`, `+0x6` and `2622/2622 B`: with plain `c`, `cross3f_staged` `c`, `s1` before
// `c`, or `point_offset_along_vector` waves `579` each (+ `d`-first `vector3f_scale` + right-side `* 0.5f` `578`, + 3
// `real` trig locals `578`); adding `real wf[4]` (`fx3=1`, `fr=0x60`, `+0x6`, `2622 B`) gives `572` (staged `c` or
// `point_offset_along_vector`), `573` (plain `c`), `575` (+ `d`-first `vector3f_scale`), and `665` (`+0x16`, + staged
// `vector3f_add_scaled`/`vector3f_scale` perspective arm); on GC r53's `i,k,j`-cross + inline-adds `422` form, moving
// `w` between adds grows to `fr=0x64` (`625`, `2623 B`). Body unchanged at 536.
// M3 lane GA r148 (30 untried compiled fast trials across 2 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and
// 0x43740 all MATCH and 0x4a1e0 unchanged at 303 every run; control 536 at 2622/2622 B, +0x2, fr=0x54; body
// unchanged): on main: inlining `inv * 0.5f` across all six perspective lines, writing `* k` on the right across all
// six lines, `(v2 + sx * r) * k` / `(v2 + sy * s) * k`, `* scale` on the right in all six colour products, `0.25f *`/
// `0.5f *` on the left in all 12 `PIN` calls, `vector3f const v2/v3/v4`, and `(real)(sum) * 0.5f` on float-arg `s0`
// all tie `536` (`2622 B`); `sinf`/`cosf` for both waves `538` (`2622 B`); `s0` before `s1` with `cross3f(&v2, &v4,
// &w)` between the wave adds `579` (`2622 B, +0x6, fr=0x60`); `case 1` `h = (f2c - f28) * 0.025f * 0.5f` + `0.5f +
// inv * (h * ...)` `594` (`2608 B`); prescaling both `s0 * 0.03f` and `s1 * 0.025f` `653` (`2592 B`); `s0` ahead of
// `cross3f(&v4, &v2, &c)` `654` (`2590 B`). On the `wf[4]` + file-local `i,k,j`-storing staged cross + component-wise
// wave adds (`(s0 * 0.03f) * v4.i` or `v4.i * (s0 * 0.03f)`) + `vector3f_add_scaled`/`vector3f_scale` perspective +
// `d`-first `vector3f_scale` stack (`596` at `2627 B`, identical scale-first and vector-first): without `wf[4]` `620`
// (`2631 B`), `i,k,j` cross on `c`+`w` `596`, on all four crosses `624` (`2622 B`), `point_offset_along_vector`
// perspective `596`, `c`-first `vector3f_scale` `596`, main scalar colour tail `598` (`2628 B`), reusing `w` for `c`
// `597` (`2622 B`), direct inline `i,k,j` stores into `c` `597` (`2627 B`), `k,j,i` `c` + `i,k,j` `r`/`s` `615`
// (`2608 B`), `j,k,i` `c` `623` (`2624 B`), and inline camera shifts alone `594` (`2624 B`). Body unchanged at 536.
// M3 lane GD r91 (76 compiled untried fast trials across 5 batches with 0x42c50, 0x42cf0, 0x42b20, 0x43720 and 0x43740
// MATCH and 0x4a1e0 unchanged at 303 every run; plain-verified with all 5 peers plus 0x185be0, 0x1c4590, 0x24cf66,
// 0x214ac0 and 0x214b80 all MATCH; control 536 at 2622/2622 B, +0x2, fr=0x54). KEPT 536 -> 35 (-501, plain-confirmed
// at 2623/2622 B, +0x19, fr=0x60, 679/679 insns, mk=19): exhaustive two-case `switch (flags->w8e)` (`case 1:`, `case 2:`,
// `default: __assume(0);`, matching retail's branchless `dec`/`je` dispatch) combined with existing shared helpers
// (`cross3f_staged` at all 4 cross sites, perspective `vector3f_add_scaled` + `vector3f_scale` with inline `inv * 0.5f`,
// direct `camera->f6c`/`f70` shifts, and in-place `vector3f_scale` on `c` and `d` dropping the 6 redundant `ca..dc`
// copies) plus retail's `sin(x)`-before-`cos(7.8y)` order (`0x4991f-0x49933`) recovers retail's exact `0x60` frame,
// all 14 stack homes, the `fxch st(3)` / non-popping x87 + SSE wave sequence, the perspective block, and the entire
// 250-insn color tail without declaration moves or one-caller helpers. Other forms (none kept): moving `inv` after
// `shape0`/`shape1` 33 (2623 B, +0x11b, match-only declaration move; + `ca..dc` copies 28 at 2622 B, match-only copies;
// + `copy_vector` on all 4 basis vectors 31 at 2624 B, mk=14; + `copy_vector` on `v4` 35 / `v2,v4` 33 / `c,d` 33;
// + `depth` local 35; + `point_offset_along_vector` on waves or shifts 33 each; + `((f2c - f28) * 0.025f) * 0.5f` 33;
// + `s0` before `s1` 71; + `sx, sy` locals 441; + inline `mc`/`md` 311/279; + `type_low == 0` bool 675; + `w` before
// sines 647; + `up` inline/inside `if` 675; + `v40` pointer 39/343; + `v2`/`v4` pointers in special 38/78); keeping `k`
// local 570 (`2622 B`); `vector3f_scale`+`vector3f_add` perspective 673 (`2597 B`; split `r` before `s` 495); without
// `default: __assume(0)` on switch 2 651 (`fr=0x54`; `if/else` 650/642); `cross3f` on `w`/`c`/`r,s` 481/622/639;
// reusing `w` for `c` on HEAD 533; `double` x/y coords 663; `c,d` scaled directly without local copy 317 (`2575 B`).
// Diagnostic symbol-phase sweep (+1..+7 dead locals at top, never kept) hit 24 at +2 (fixing `up->i * inv`, mk=15) and
// 28 at +6, while `v4.{i,j} * v2.{j,k}` and `h * v40.j` remained unchanged across all 8 phases.
// @retail 0x497a0
void function_0497a0(
	s_view_source *source,
	s_view_result *result,
	s_view_camera *camera,
	s_view_flags *flags,
	vector3f const *c_in,
	vector3f const *d_in,
	real scale,
	long *mode,
	vector4f *old20,
	vector4f *old30)
{
	real inv = -1.0f;
	s_view_shape_0 *shape0 = NULL;
	s_view_shape_1 *shape1 = NULL;
	if (source->type_low == 0)
		shape0 = &source->shape0;
	else
		shape1 = &source->shape1;

	bool special = ((0x20 & flags->flags)) && (0x40000 & flags->flags);
	point3f v1 = special ? g_4b9da0 : source->v2c;
	vector3f v2 = special ? g_4b9dac : camera->v28;
	vector3f v3 = special ? g_4b9dac : (shape1 ? shape1->v4 : camera->v28);
	vector3f v4 = special ? g_4b9db8 : camera->v34;
	vector3f w;

	if (special)
	{
		vector3f c;
		cross3f_staged(&v4, &v2, &c);
		/* retail 0x498a7-0x498d7 keeps x * 5.6 + y on the x87 stack up to fsin (no float rounding of the sum) */
		real s1 = (real)sin((double)(g_4b9da0.x * 5.6f) + g_4b9da0.y);
		real s0 = (real)((sin(g_4b9da0.x * 8.2f) * sin(g_4b9da0.x) * cos(g_4b9da0.y * 7.8f) + cos(g_4b9da0.y * 7.75f)) * 0.5f);
		vector3f_add_scaled((vector3f const *)&v1, &v4, s0 * 0.03f, (vector3f *)&v1);
		vector3f_add_scaled((vector3f const *)&v1, &c, s1 * 0.025f, (vector3f *)&v1);
		cross3f_staged(&v2, &v4, &w);
	}
	else
	{
		w = source->v1c;
	}

	switch (flags->w8e)
	{
		case 1:
			if (shape1)
			{
				inv = -1.0f / (shape1->f2c - shape1->f28);
			}
			break;

		case 2:
#if GAME_BUILD
		default: /* the game draws views with mode 0 (the light views when a level
		            gives way to the next); retail's dispatch tests for 1 alone,
		            so they run this case */
#endif
		{
			inv = -1.0f / (shape0 ? shape0->f0c : shape1->f2c);
			break;
		}
#if !GAME_BUILD
		default:
			__assume(0);
#endif
	}

	if (source->type != 1)
	{
		result->p0 = v1;
		result->f0c = 1.0f;
		result->p10 = v1;
	}

	if (source->type == 0)
	{
		vector3f_scale(&source->v1c, inv, &result->v20);
		vector3f_scale(&camera->v34, inv, &result->v30);
		result->f2c = 0.0f;
		result->f3c = 0.0f;
	}
	else if (source->type != 1)
	{
		vector3f r;
		vector3f s;
		cross3f_staged(&v3, &v4, &r);
		cross3f_staged(&v3, &w, &s);
		vector3f_add_scaled(&v2, &r, -1.0f / shape1->f14, &r);
		vector3f_add_scaled(&v2, &s, -1.0f / shape1->f18, &s);
		vector3f_scale(&r, inv * 0.5f, &result->v20);
		vector3f_scale(&s, inv * 0.5f, &result->v30);
		result->f2c = 0.0f;
		result->f3c = 0.0f;
	}

	switch (flags->w8e)
	{
	case 2:
#if GAME_BUILD
	default: /* mode 0, as above */
#endif
	{
		vector3f_scale(&v2, inv, &result->v40);
		result->f4c = inv * 0.5f;
		result->v50 = *g_4687a4;
		result->f5c = 0.0f;
		break;
	}
#if !GAME_BUILD
	default:
		__assume(0);
#endif

	case 1:
	{
		vector3f const * up = special ? &g_4b9dac : &camera->v28;
		if (source->type != 1)
		{
			vector3f_scale(up, inv, &result->v40);
			result->f4c = inv * (shape1->f28 + source->f28);
			if (0x20 & flags->flags)
			{
				result->v50 = *g_4687a4;
				result->f5c = 1.0f;
			}
			else
			{
				real h = 0.5f * ((shape1->f2c - shape1->f28) * 0.025f);
				vector3f_scale(&result->v40, h, &result->v50);
				result->f5c = (source->f28 + 0.0078125f) * h * inv + 0.5f;
			}
		}
		break;
	}
	}

	*old20 = *(vector4f *)&result->v20;
	*old30 = *(vector4f *)&result->v30;
	vector3f_add_scaled(&result->v20, &result->v40, camera->f6c, &result->v20);
	vector3f_add_scaled(&result->v30, &result->v40, camera->f70, &result->v30);

	vector3f c = *c_in;
	vector3f d = *d_in;
	vector3f_scale(&c, scale, &c);
	vector3f_scale(&d, scale, &d);
	real mc = MAX(c.i, MAX(c.j, c.k));
	real md = MAX(d.i, MAX(d.j, d.k));
	real m = MAX(mc, md);

	if (m > 2.0f)
	{
		result->f60 = PIN(c.i * 0.25f, 0.0f, 1.0f);
		result->f64 = PIN(c.j * 0.25f, 0.0f, 1.0f);
		result->f68 = PIN(c.k * 0.25f, 0.0f, 1.0f);
		result->f70 = PIN(d.i * 0.25f, 0.0f, 1.0f);
		result->f74 = PIN(d.j * 0.25f, 0.0f, 1.0f);
		result->f78 = PIN(d.k * 0.25f, 0.0f, 1.0f);
		*mode = 2;
	}
	else if (m > 1.0f)
	{
		result->f60 = PIN(c.i * 0.5f, 0.0f, 1.0f);
		result->f64 = PIN(c.j * 0.5f, 0.0f, 1.0f);
		result->f68 = PIN(c.k * 0.5f, 0.0f, 1.0f);
		result->f70 = PIN(d.i * 0.5f, 0.0f, 1.0f);
		result->f74 = PIN(d.j * 0.5f, 0.0f, 1.0f);
		result->f78 = PIN(d.k * 0.5f, 0.0f, 1.0f);
		*mode = 1;
	}
	else
	{
		result->f60 = PIN(c.i, 0.0f, 1.0f);
		result->f64 = PIN(c.j, 0.0f, 1.0f);
		result->f68 = PIN(c.k, 0.0f, 1.0f);
		result->f70 = PIN(d.i, 0.0f, 1.0f);
		result->f74 = PIN(d.j, 0.0f, 1.0f);
		result->f78 = PIN(d.k, 0.0f, 1.0f);
		*mode = 0;
	}
}


real function_17ca10(real value, short curve);

// Fade factor of a ribbon point from the angle between its normal and the direction to the camera. The parameters
// are in the order retail's one call (in 0x42cf0) sets them up, last to first: the mode word is read, the flags
// pointer is pushed, then the normal's address is formed.
// @retail 0x42c50
real function_42c50(point3f const *position, vector3f const *normal, byte const *flags, short mode)
{
	(void)&flags;
	real result = 1.0f;
	if (mode)
	{
		real x = g_4b9da0.x - position->x;
		real y = g_4b9da0.y - position->y;
		real z = g_4b9da0.z - position->z;
		result = (real)fabs((z * normal->k + y * normal->j + x * normal->i) / sqrt(z * z + y * y + x * x));
		if (*flags & 0x40)
			result = function_17ca10(result, 2);
		if (mode == 2)
			result = 1.0f - result;
	}
	return result;
}


extern s_record_pool *g_4ea940;
bool function_bad50(long object_index, long index, point3f *out);

struct s_ribbon_source
{
    byte unknown00[8];
    long object_index;
    short marker_index;
    byte unknown0e[6];
    real scale;
    byte unknown18[4];
    real u, v;
    byte unknown24[12];
    short point_count[4];
    long point_index[4];
};
struct s_ribbon_state
{
    byte unknown00[0x18];
    real width;
    color4f lower, upper;
    dword flags;
};
struct s_ribbon_definition
{
    word flags00, flags02;
    byte unknown04[0x14];
    short mode;
    byte unknown1a[2];
    real u_step, v_width;
    byte unknown24[0xc4];
    long state_count;
    s_ribbon_state *states;
};
struct s_ribbon_point
{
    short salt;
    byte flags;
    char state;
    real transition, unknown08, scale;
    byte unknown10[0xc];
    point3f position;
    vector3f velocity;
    long next;
};
struct s_ribbon_input
{
    s_ribbon_source *source;
    s_ribbon_definition *definition;
    short slot, unknown0a;
    byte *shader;
    bool normal;
    byte unknown11[3];
    long vertex_count;
};
struct s_ribbon_vertex
{
    point3f position;
    real u, v;
    dword color;
};

PRIVATE __forceinline dword ribbon_pixel(color4f const *color)
{
    long b, g, r, a;
    real scale = 255.0f;
    dword pixel = 0;
    __asm
    {
        mov edx, color
        fld dword ptr [edx]
        fld dword ptr [edx + 4]
        fld dword ptr [edx + 8]
        fld dword ptr [edx + 12]
        fld scale
        fmul st(4), st(0)
        fmul st(3), st(0)
        fmul st(2), st(0)
        fmulp st(1), st(0)
        fistp b
        fistp g
        fistp r
        fistp a
        mov edx, b
        mov ebx, g
        mov ecx, r
        mov eax, a
        shl ebx, 8
        shl ecx, 0x10
        shl eax, 0x18
        or edx, ebx
        or edx, ecx
        or edx, eax
        mov pixel, edx
    }
    return pixel;
}

// Fills the two vertices of each ribbon point (edge positions, u/v and the packed colour) for the vertex
// callback that 0x43740 queues. Shapes the byte match needs: the scaled u step and the V end are the two members
// of one vector (retail keeps one 8-byte home for the pair at the top of its frame, the V end in its upper half),
// the half width is formed in two steps, the outer vertex's edge point is assigned ahead of the first vertex's in
// every case, and case 4 looks its neighbour up ahead of the view rows.
// @retail 0x42cf0
bool __stdcall function_42cf0(s_ribbon_vertex *vertices, long unknown, s_ribbon_input *input)
{
    s_ribbon_vertex *vertex = vertices;
    s_ribbon_source *source = input->source;
    s_ribbon_definition *definition = input->definition;
    real u = source->u;
    vector2f texture_scale;
    texture_scale.i = definition->u_step;
    if (definition->flags02 & 0x40)
        texture_scale.i *= source->scale;
    real u_step = -texture_scale.i;
    real v = source->v;
    texture_scale.j = definition->v_width;
    if (definition->flags02 & 0x80)
        texture_scale.j *= source->scale;
    texture_scale.j += v;
    long index = source->point_index[input->slot];
    s_ribbon_point *previous = NULL;
    while (index != NONE)
    {
        s_ribbon_point *point = (s_ribbon_point *)(g_4ea940->data + (index & 0xffff) * 0x38);
        long state_index;
        if (point->state < 0)
            state_index = 0;
        else
        {
            state_index = point->state;
            if (state_index > definition->state_count - 1)
                state_index = definition->state_count - 1;
        }
        color4f color;
        real width;
        if (state_index != point->state)
        {
            width = 0.0f;
            memset(&color, 0, sizeof(color));
        }
        else
        {
            s_ribbon_state *state = &definition->states[point->state];
            real scale = 1.0f;
            if (state->flags & 0x20)
                scale = point->scale;
            real state_width = state->width;
            if (state->flags & 0x10)
                state_width *= point->scale;
            width = state_width;
            color.alpha = (state->upper.alpha - state->lower.alpha) * scale + state->lower.alpha;
            color.red = (state->upper.red - state->lower.red) * scale + state->lower.red;
            color.green = (state->upper.green - state->lower.green) * scale + state->lower.green;
            color.blue = (state->upper.blue - state->lower.blue) * scale + state->lower.blue;
            if (point->flags & 2)
            {
                s_ribbon_state *next = &definition->states[point->state + 1];
                real transition = point->transition;
                real next_width = next->width;
                if (next->flags & 0x10)
                    next_width *= point->scale;
                color4f next_color;
                next_color.alpha = (next->upper.alpha - next->lower.alpha) * scale + next->lower.alpha;
                next_color.red = (next->upper.red - next->lower.red) * scale + next->lower.red;
                next_color.green = (next->upper.green - next->lower.green) * scale + next->lower.green;
                next_color.blue = (next->upper.blue - next->lower.blue) * scale + next->lower.blue;
                width = (next_width - state_width) * transition + state_width;
                color.alpha += (next_color.alpha - color.alpha) * transition;
                color.red += (next_color.red - color.red) * transition;
                color.green += (next_color.green - color.green) * transition;
                color.blue += (next_color.blue - color.blue) * transition;
            }
        }
        long object_index = source->object_index;
        if (object_index != NONE && !(definition->flags00 & 0x80))
        {
            point3f tint = *g_468710;
            byte *object = *(byte **)(g_4e0300->data + (object_index & 0xffff) * 12 + 8);
            s_object_definition *object_tag = (s_object_definition *)g_4e3b44[(*(long *)object) & 0xffff].bytes;
            byte *markers = (byte *)object_tag->attachments.address;
            function_bad50(object_index, *(short *)(markers + source->marker_index * 24 + 12), &tint);
            for (long c = 0; c < 3; ++c)
                (&color.red)[c] *= (&tint.x)[c];
        }
        real half_width = width;
        half_width *= 0.5f;
        s_ribbon_vertex *outer = &vertex[1];
        vertex[0].u = u;
        vertex[0].v = v;
        outer->u = u;
        outer->v = texture_scale.j;
        point3f first, second;
        vector3f normal;
        switch (definition->mode)
        {
        case 0:
            second.x = point->position.x;
            second.y = point->position.y;
            second.z = point->position.z - half_width;
            first.x = point->position.x;
            first.y = point->position.y;
            first.z = point->position.z + half_width;
            if (input->normal)
            {
                if (previous)
                {
                    normal.i = previous->position.y - point->position.y;
                    normal.j = point->position.x - previous->position.x;
                }
                else
                {
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_4ea940->data + (point->next & 0xffff) * 0x38);
                    normal.i = point->position.y - neighbor->position.y;
                    normal.j = neighbor->position.x - point->position.x;
                }
                normal.k = 0.0f;
                normalize3d(&normal);
            }
            break;
        case 1:
        case 2:
            {
                vector2f side;
                if (previous)
                {
                    side.i = previous->position.y - point->position.y;
                    side.j = point->position.x - previous->position.x;
                }
                else
                {
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_4ea940->data + (point->next & 0xffff) * 0x38);
                    side.i = point->position.y - neighbor->position.y;
                    side.j = neighbor->position.x - point->position.x;
                }
                normalize2d_fast(&side);
                real offset_x = side.i * half_width;
                real offset_y = side.j * half_width;
                second.x = point->position.x - offset_x; second.y = point->position.y - offset_y; second.z = point->position.z;
                first.x = point->position.x + offset_x; first.y = point->position.y + offset_y; first.z = point->position.z;
                if (input->normal) normal = *g_4687b0;
            }
            break;
        case 4:
            {
                vector3f view, direction, side;
                if (previous)
                {
                    view.i = g_4b9da0.x - previous->position.x; view.j = g_4b9da0.y - previous->position.y; view.k = g_4b9da0.z - previous->position.z;
                    direction.i = point->position.x - previous->position.x;
                    direction.j = point->position.y - previous->position.y;
                    direction.k = point->position.z - previous->position.z;
                }
                else
                {
                    s_ribbon_point *neighbor = (s_ribbon_point *)(g_4ea940->data + (point->next & 0xffff) * 0x38);
                    view.i = g_4b9da0.x - point->position.x; view.j = g_4b9da0.y - point->position.y; view.k = g_4b9da0.z - point->position.z;
                    direction.i = neighbor->position.x - point->position.x;
                    direction.j = neighbor->position.y - point->position.y;
                    direction.k = neighbor->position.z - point->position.z;
                }
                cross3f(&view, &direction, &side);
                normalize3d(&side);
                second.x = point->position.x - side.i * half_width; second.y = point->position.y - side.j * half_width; second.z = point->position.z - side.k * half_width;
                first.x = point->position.x + side.i * half_width; first.y = point->position.y + side.j * half_width; first.z = point->position.z + side.k * half_width;
                if (input->normal)
                {
                    cross3f(&direction, &side, &normal);
                    normalize3d(&normal);
                }
            }
            break;
        default:
            return false;
        }
        vertex[0].position.x = first.x;
        vertex[0].position.y = first.y;
        vertex[0].position.z = first.z;
        outer->position.x = second.x;
        outer->position.y = second.y;
        outer->position.z = second.z;
        color.alpha *= function_42c50(&point->position, &normal, (byte *)definition, *(short *)(input->shader + 0x2c));
        color.alpha = PIN(color.alpha, 0.0f, 1.0f);
        outer->color = vertex[0].color = ribbon_pixel(&color);
        vertex += 2;
        u += u_step;
        previous = point;
        index = point->next;
    }
    vertex -= input->vertex_count;
    if (!(definition->flags00 & 1) && source->point_count[input->slot] > 2)
    {
        dword faded = vertex[0].color & 0xffffff;
        vertex[0].color = faded;
        vertex[1].color = faded;
    }
    if (!(definition->flags00 & 2))
    {
        dword faded = vertex[input->vertex_count - 1].color & 0xffffff;
        vertex[input->vertex_count - 1].color = faded;
        vertex[input->vertex_count - 2].color = faded;
    }
    return true;
}

long function_137590(long group_index, short frame_index, short sequence_index);
struct D3DTexture;
struct s_bitmap_view;
D3DTexture *function_12360(s_bitmap_view *bitmap, real priority);
void function_52d40(long bitmap_index, byte *shader, long tag, dword flags);
bool function_1e5e0(long size, long a, long b, long c,
    long d, long e, long f, long g, void const *data, point3f const *position);

struct s_43740_input
{
    s_ribbon_input vertices;
    long tag;
    long bitmap;
};

// @retail 0x43720
void __stdcall function_43720(s_43740_input *input)
{
    function_52d40(input->bitmap, input->vertices.shader, input->tag, false);
}

/* queues one slot of a ribbon for sorted drawing, once its bitmap's texture is available */
// score 62 (was 62): retail reads the object's field before the frame is set up
// and compares it with -1, ours loads it into ebp and compares ebp. Retail
// rereads the tag for input.tag (now matched), keeps the slot index in ebp after
// the texture test and tests the normal flag as shader + 0x2c. Tried: early
// return 63; the test reading the field and the tag read inside 62; the body as
// an inline helper taking the tag 62; the normal flag read through the shader
// pointer 66 (definition moves to the stack); a vertex count local first 64 (it
// swaps source and definition registers and 0x42b20 stops matching).
// Round 197 fast trials: Populated request definition readback, direct/stored source and slot x
// definition/shader normal x retained/removed slot anchor 62, 62, 67, 67, 62, 62, 67, 67.
// Round 121: the slot anchor `(void)&slot;` dropped (identical code, 0x42b20 still matches); on that:
// the tag as a dword 62; a slot index local for both arrays 62; the vertex count stored first 63; the
// parameters as (definition, source, slot) at the definition and the call 62 (identical code).
// Round 98: retail tests the tag in eax before `push ebp` and copies it to ebp after (ours keeps it
// in ebp from the load, so ebp is saved before the test). The test on the field with the tag read
// inside 62; the normal flag through the stored shader pointer or a shader pointer local 67 (the
// definition moves to the stack and 0x42b20 stops matching); the input record or the bitmap
// declared at the top 62/62; the record filled count, shader, normal, slot, tag, then source,
// definition, bitmap 63; the group lookup re-reading the tag field 62 (CSE gives the same code).
// Round 213: complete mutable request/zero aggregate/library zero/readonly request
// 91/100/105/91; direct-position counterparts 91/100/105/91. Original body restored;
// tag admission before saved EBP and signed-slot/shader-relative homes remain.
// Round 12: the tag field read at each use (test, call, group lookup) 62 and with a tag local
// inside 62 (the reads merge into one value); the normal flag read through the stored
// input.vertices.shader 67 (213 bytes, the definition moves to the stack, 0x42b20 62); the
// position computed before the input fill 62 (retail computes it before the pushes; ours
// still interleaves it); a named vertex count used for the field and the call 64, with the
// position first 64 (0x42b20 4).
// Round 443: Ordinary-inline declarations at lookup/texture/submission boundaries, seven
// subsets 62 each; all plus shader-relative normal 67 and matched caller 62. All declarations
// and original body restored; early tag/EBP and signed-slot homes remain.
// Round 49: normal flag through the stored shader member with (definition, source, slot) at the
// definition and call 67; tag field read at each use 62 (identical); shader pointer local 67, with
// the lookup rereading the field 67, with every tag use read from the field 67 (each still folds the
// read to [definition + 0x68] but makes the definition a stack argument held in EBP).
// Round 26: retail's EAX test / EBP copy head needs the tag's test read and the body's reads to be
// separate values: field test with the group lookup (field) before the index call (field) 68, or a
// tag local read before the call for the lookup only 68 (both split like retail but the tag outranks
// a parameter: ret 8, 0x42b20 60); either with the record's tag from the local 40 (head through the
// index call identical; the tag then lives across the texture call where retail re-reads the field,
// and it mixes local and field reads of one value); 36-form grid of those splits x normal read x slot
// local x fill order 68-70; early-return guard 68; recomputed count argument 68; tag local used
// everywhere 63, masked in place 62. The normal read through the stored shader (member, local,
// accessor inline) still folds to +0x68 under LTCG (compile-only harness gives [ecx+0x2c]) 67/70.
// Round 18 (m3 lane 2, fast; 0x42b20 and 0x43720 matched in each): the position through the sibling's
// `&((s_ribbon_point *)...)->position` 62; the bitmap address written `bitmap * 0x74 + base` 62; `long const tag`
// 62; the group lookup before the index call 62 (LTCG still loads it after the call); the record filled in retail's
// store order (shader, slot, normal, tag, source, definition, count, bitmap) 62.
// Round 40: record filled slot, shader, normal, count, tag, bitmap, then source and definition 64; with the normal
// read through the stored shader 67 (213 bytes, 0x42b20 62); filled count, shader, normal, slot, tag, source,
// definition, bitmap 63; arrays indexed through the stored slot 62 (same code); texture test as an early return 62.
// Round 101 (lane 8; exact LTCG harness through 0x42b20 with the generated stand-in TU, 58 = 62):
// beyond the head, retail keeps the slot index in EBP after the texture test, reads the normal flag as
// shader + 0x2c and computes the position before the pushes. The position computed before the record
// is declared 62; input.tag read through the definition parameter 62; the vertex count as `2 * count`
// 62; `NONE != tag` 62 (identical code each time; 0x42b20 still matches).
// Round 12 (lane 17, fast): the normal flag read through the stored input.vertices.shader 67 (213 bytes:
// still folded to +0x68, the definition moves to the stack, 0x42b20 62); the slot taken once into a long
// local before the texture call for both arrays 69 (215 bytes, 0x42b20 66); the position computed after
// the normal and before the tag, bitmap and count 62; that with the count right after the slot 63; the
// mid-fill position with both arrays indexed through the stored slot 62 (0x42b20 matched in the last three).
// Round 34 (lane 13, LTCG harness through 0x42b20, base 58 aligned 32 = 62; 0x42b20 0 in each): the
// definition given a typed sub-record at +0x3c with the normal flag at its +0x2c, shader and normal read
// through it 62; with the tag as a typed field 62; the typed tag alone 62; a second index local copied
// from the tag for the call and lookup 62; an early return on the field with the tag local after it 62;
// the tag as a dword 62 (all identical code); the lookup through `(word)tag` harness 60, aligned 53 (204 bytes).
// Round 188 (fast, 0x42b20 matched in each): the parameters as (slot, source, definition), (slot,
// definition, source), (source, slot, definition) and (definition, slot, source) at the definition
// and the call 62 each (identical code); the tag test on the field with a tag local for the call and
// the lookup (lookup first) in all six parameter orders 62 each.
// Round 42 (lane 11, fast): the field test with the tag local inside the block and the normal flag read
// back through the stored `input.vertices.shader + 0x2c` 67 (213 bytes; it still folds to the definition's
// +0x68, the definition becomes a stack argument in EBP, the tag takes EBX and 0x42b20 drops to 62); that
// with the record filled in retail's store order 67 (0x42b20 62); the field test with the tag local
// inside and the normal read from the definition 62, plus retail's fill order 62, plus the record declared
// at the top 62 (0x42b20 matched in each).
// Round 124 (fast, 0x42b20 checked each time): the image pointer written into the texture call 62; the
// group pointer written into the image expression 62; the call's count argument recomputed from the
// point count 62; the bitmap stored before the tag 62 (identical code each time); the slot stored
// last 64 (211 bytes, and 0x42b20 stops matching).
// Round 36 (lane 15, fast; 0x42b20 checked each time): the field test with a block-local tag used for
// the lookup (placed before the index call), the call and the record 63 (206 bytes, no split); the
// function-scope tag with the lookup first and the record's tag from it 63; the field read at each use
// with the lookup first (listed 68: the head splits like retail's, but the tag takes EBX, the source
// becomes a stack argument in EBP, ret 8, 0x42b20 60) with the record filled in retail's store order 68,
// with the position computed before the fill 68 (0x42b20 60 both); the texture test as an early return
// 62 (same code). The lookup-first field form is the only one that splits the head here; what keeps the
// split tag below both parameters in retail's colouring is open.
// Round 66 (m3 lane 16, fast; 0x42b20 checked each time): the tag assigned inside the test 62 (same
// code); the count named first with the record filled in retail's store order (shader, normal, slot,
// tag, position, then source, definition, count, bitmap) 64 (0x42b20 4); a long slot index with the
// named count for the field and the call 64 (0x42b20 4); the call's count recomputed 62 (again);
// the position computed before the record is declared 62. No matched retail function has this
// head's one-value EAX test / EBP copy.
// Round 31 (m3 lane 2, fast; 0x42b20 checked each time): on the split form (tag field tested, the
// index call on the field, a tag local for the group lookup and the record: 40, retail's head through
// the index call, a mix of field and local reads kept only with a match): the normal flag through the
// stored shader 67 (212 bytes, 0x42b20 62); the record filled in retail's store order (shader, slot,
// normal, tag, source, definition, count, bitmap) 42; a `long index = slot` for both arrays 40; the
// position computed before the record 40; the count stored first 41. The tag local for the lookup
// only 68 (the tag outranks the source: definition ESI, source stacked; 0x42b20 60).
// Round 64 (lane 9, fast; 0x42b20 checked each time): round 26's split rebuilt (field test and call
// argument, a tag local for the lookup and the record) 40, 208 bytes (retail's head through the call, but a
// field/local mix, and the local lives to the record so the lookup copies EBP where retail consumes it); the
// tag local for the lookup only with the record from the field 68 (retail's tag copy consumed in place, but
// the source parameter then takes EBP and is passed on the stack: ret 8, 0x42b20 60); that with the normal
// read through the stored shader pointer 70 (the definition takes EBP instead, 0x42b20 62); field test with
// the local for the call and lookup and the record from the field 62 (same code); the call argument from the
// field and the rest from the local 63; test, call and lookup on the field with a record-only local 50 (212
// bytes: frame 0x24, the tag spilled; positional).
// Round 68 (m3 lane 16, fast; 0x42b20 and 0x43720 checked each time): `long bitmap` declared ahead of the
// tag 62; the texture test as `!= NULL` 62 (same code each); test and call on the field with the tag local
// after the call 63; round 26's split re-measured (tag local read before the call, test and call on the
// field, the local for the lookup and the record) 40 (retail's head through the call; left: the tag kept for
// the record, so the lookup copies EBP into ECX, the slot index in EAX against retail's EBP, the normal flag
// at +0x68 and the count/position schedule; a mix of field and local reads, kept only with a match); that
// with the record's tag read through the stored definition pointer 68 (the definition takes ESI, the source
// goes to the stack: ret 8, 0x42b20 60).
// Round 135 (m3 lane 5): retail's 0x1e5e0 copies the record with an inline rep movs and calls nothing. Diagnostics
// only: the record passed to a scratch callee that stores the pointer 119 (152 bytes: VC drops the record stores),
// to one that only reads it 66. Renames (slot/register ties): tag 62, bitmap 62, group 62, image 62, the definition
// byte view 62.
// Round 509: Native tag-field/tag-entry/bitmap-table receiver subsets 1/2/4/3/5/6/7
// and all with the source array receivers 62 each. Original body restored;
// early tag EAX/EBP split, signed-slot residence and shader-relative test remain.
// Round 512: Native source snapshot mutable/read-only 81/81, definition
// snapshot mutable/read-only 100/100, both snapshots in four constness forms
// 124 each. Original body restored; all copies lose the matched caller.
// Early tag EAX/EBP admission and later slot/shader homes remain.
// Round 237: Actual owning source frame fields in short/word domains, with no additional layout,
// typed texture field, typed shader/normal record, both: 62/62/62/62/62/62/62/62. Every form includes
// the new source fields; old standalone tag/shader forms are excluded. Original layouts and full
// body restored; early tag EAX/EBP admission, signed-slot residence and shader-relative test remain.
// DL238: Entry source/definition, slot and shader request-header subsets 1/2/3/4/5/6/7/all plus
// shader-relative normal 66/59/68/67/66/73/73/79. Early slot alone reaches retail length at 59, a
// rejected three-point gain. On it, shared texture-pointer/Boolean admission 69/75; native
// count/slot/shader consumer subsets 59/59/59/69/69/69/69. Shader/admission forms lose matched
// 0x42b20. Complete original body restored; tag admission EAX/EBP split and signed-slot/shader
// homes remain.
// M319: Native subordinate header production via sparse member/mutable aggregate/
// readonly aggregate/sparse library copy, count from published request 79/105/105/79;
// count from producer header 81/105/105/81. Extra producer forms require exact
// equality; all restored. Entry tag/EBP split and signed-slot/shader homes remain.
// Y547: Fresh submitted identity reassigned to the original tag, with shader-relative
// normal/two-use signed count/direct position masks 0..7: 62/67/64/66/62/67/64/66.
// Exact-only field-result forms restored; early tag/EBP and signed-slot/shader homes remain.
// N334: Bitmap/texture phases share tag admission in bool/byte/short/long storage,
// nested then combined consumer guards: 73/73/76/75/73/73/76/75. All extend the body; original
// complete source restored. Early EAX/EBP tag admission and signed-slot/shader homes remain.
// Round 33 (m3 lane 18, fast; 0x42b20 checked each time): a long slot index declared at entry for
// both arrays 79 (223 bytes, 0x42b20 60); the record as one aggregate initializer 87 (229 bytes,
// padding zeroed); the group lookup through `(word)tag` 67 (204 bytes, 0x42b20 4); the record
// filled before the texture test 74 (218 bytes); the vertex count without the short cast 68
// (203 bytes). All restored; the early EAX/EBP tag split remains.
// Round 203 (fast; 0x42b20 checked each time): the tag field read at the test, the call and the lookup
// (no local) 62 (same code); a short vertex-count local computed first, used by the record and the call
// 64 (0x42b20 4); the position through a typed ribbon point pointer 62; the record declared at function
// scope 62; the group lookup folded into the image address 62.
// Round 35 (m3 lane 18, fast; 0x42b20 checked each time): the vertex count stored first 65; the slot
// stored after the shader and normal 62; an early `return` when the tag is NONE 62; the record declared
// at function scope 62; a block-local long point index for both arrays 62; the vertex count
// pushed from its own expression (no short store) 66 (215 bytes). All restored.
// Round 160 (fast; 0x42b20 checked each time): the tag test on the field with the tag local inside it 62 (same code);
// a long slot index for both arrays 62, with the vertex count named first 64 (0x42b20 4), the shader local and
// shader-relative normal too 65 (213 bytes, 0x42b20 62), the shader field-relative only 65 (213, 0x42b20 62); a named
// short vertex count without the slot index 64 (0x42b20 4), a long one 65. Retail's definition stays in EBX and its
// slot word in DX only without those; all restored.
// Round 146 (m3 lane 5, fast; aligned 22 at 62): the tag through a force-inline lookup helper masking its by-value
// parameter in place 62, with the test on the field and the tag local inside 62 (no split either way); the record's slot
// stored ahead of the tag test 59 (210 bytes, aligned 30: three points, not kept); a long index and a named short count
// ahead of the fill 64 (retail's slot/index/count opening, but source and definition swap EBX/ESI, 0x42b20 4); on
// that, eight fill orders with the shader, normal, tag and position in retail's sequence 62-64 (0x42b20 4 each);
// with the normal through the stored shader 66 (213 bytes, 0x42b20 62); the fill in a force-inline helper reading the
// normal through the stored shader 67 (213 bytes, 0x42b20 62).
// Y572: Joint original source/definition/slot formal-name priorities, seven
// subsets then complete tag/bitmap role names: eight 62s. NOT kept: native
// tag EAX/EBP split and signed-slot/shader homes stay wrong; body restored.
// Y583: Actual texture-return pointer/bool/byte/long ownership, original image local
// then direct image expression: 62/62/62/62/62/62/62/62. NOT kept: one-use return
// carriers miss equality; complete body restored; early tag/EBP and slot/shader homes remain.
// Y585: External tag/frame-pair/point-index field bindings, seven subsets and
// all read-only, eight 62s. NOT kept: exact-only identities do not match;
// original captured tag, field observations, complete body and matched caller preserved.
// Y587: Tag producer ending at group/image, positive/NONE admission and positive/failure
// texture admission: eight 62s. NOT kept: scoped lookup outputs do not recover
// early EAX/EBP split or signed-slot/shader homes; original full body restored.
// @retail 0x43740
void function_43740(s_ribbon_source *source, s_ribbon_definition *definition, short slot)
{
    byte *bytes = (byte *)definition;
    if (*(long *)(bytes + 0x34) != NONE)
    {
        long tag = *(long *)(bytes + 0x34);
        long bitmap = function_137590(*(long *)(bytes + 0x34), *(short *)((byte *)source + 0x1a), *(short *)((byte *)source + 0x18));
        byte *group = g_4e3b44[tag & 0xffff].bytes;
        s_bitmap_view *image = (s_bitmap_view *)(*(byte **)(group + 0x48) + bitmap * 0x74);
        if (function_12360(image, 0.0f))
        {
            s_43740_input input;
            short count = source->point_count[slot] * 2;
            input.vertices.source = source;
            input.vertices.definition = definition;
            input.vertices.shader = bytes + 0x3c;
            input.vertices.normal = *(short *)(input.vertices.shader + 0x2c) != 0;
            input.vertices.slot = slot;
            input.tag = *(long *)(bytes + 0x34);
            input.vertices.vertex_count = count;
            input.bitmap = bitmap;
            function_1e5e0(0x20, (long)function_43720, (long)function_42cf0, 0, 4, 0x28, 0x18, count, &input,
                (point3f *)(g_4ea940->data + (source->point_index[slot] & 0xffff) * 0x38 + 0x1c));
        }
    }
}

extern s_record_pool *g_4ea944;

// @retail 0x42b20
void __stdcall function_42b20(dword mask)
{
    long index = data_datum_index(g_4ea944, function_16bc00(g_4ea944, 0));
    while (index != NONE)
    {
        s_ribbon_source *source = (s_ribbon_source *)(g_4ea944->data + (index & 0xffff) * 0x48);
        long tag = *(long *)((byte *)source + 4);
        s_ribbon_definition *definition = (s_ribbon_definition *)g_4e3b44[tag & 0xffff].bytes;
        for (short slot = 0; slot < 4; slot++)
        {
            if ((mask & (1 << (byte)definition->mode)) && source->point_count[slot] >= 2)
                function_43740(source, definition, slot);
        }
        index = data_datum_index(g_4ea944,
            data_find_index(g_4ea944, index == NONE ? 0 : (index & 0xffff) + 1));
    }
}
