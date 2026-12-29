# Progress log

The newest entry comes first.

## 2026-12-23: 11326 functions match

```
matched 11326 of 11326 game functions (2786206 of 2786206 bytes, 100.00%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 708 (#2330): `0x206090` match.

## 2026-12-23: 11325 functions match

```
matched 11325 of 11326 game functions (2779968 of 2786206 bytes, 99.78%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 707 (#2324): no new matches.

## 2026-12-23: 11325 functions match

```
matched 11325 of 11326 game functions (2779968 of 2786206 bytes, 99.78%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 706 (#2322): `0x17e670` match.

## 2026-12-23: 11324 functions match

```
matched 11324 of 11326 game functions (2778181 of 2786206 bytes, 99.71%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2319: `0xf3010` matches (#2319), the function that works out the force and the torque that drive a hovering vehicle. It had stood at 942. Several facts from retail's code carried it: the contacts are divided by the loop's own index, the share of an angle comes back unrounded, and the force and the torque change only through the shared vector helpers. No other function's body changed. Before the landing one field got a plainer name. That leaves two functions of the game: `0x206090`, which andrewnakas has, and `0x17e670`, which already matches and waits for 2026-12-25 07:00 UTC.

## 2026-12-23: 11323 functions match

```
matched 11323 of 11326 game functions (2773515 of 2786206 bytes, 99.54%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2318: `0x21a250` matches (#2318), the function that starts, updates and stops a looping sound with all its tracks. It had stood at 495. Two facts from retail's code carried it: at the end of a track the game asks once which sound comes next and then makes each choice on its own, and the locals keep retail's order. Two small functions it calls, `0x21a050` and `0x21b910`, are now written as inline functions with their text unchanged; both still match, and so does `0x21c400`. Before the landing three locals got plainer names.

## 2026-12-23: 11322 functions match

```
matched 11322 of 11326 game functions (2770997 of 2786206 bytes, 99.45%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2317: `0xf6d10` matches (#2317), the function that answers for a vehicle's named values (speed, slide, bank, height and the like). It had stood at 534. The three helpers it calls, `0xf78b0`, `0xf78e0` and `0xf8070`, are written as inline functions, so the compiler knows which registers they leave alone, and two later spellings settle which value gets the spare register. Six locals that are used once, a flag kept by reference and a second lookup of the vehicle are there only for the match, and the source says so. The three helpers still match.

## 2026-12-23: 11321 functions match

```
matched 11321 of 11326 game functions (2768023 of 2786206 bytes, 99.35%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2315: `0x1f6090` matches (#2315), a biped actor's step along its path. It had stood at 1,320 (203 in our best partial form). Reading a field through a group of the record counts as one more expression ahead of a float sum, and that decides the order the sum is added in; the record's groups and their borders are a guess, and the source says so. The function keeps one compiled-out statement and a few match-only spellings, each with a comment. `0x2702a0` now reads its position directly, and `0x1fa600` takes its flags as a `long`; both still match.

## 2026-12-23: 11320 functions match

```
matched 11320 of 11326 game functions (2760891 of 2786206 bytes, 99.09%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2314: `0x1822f0` matches (#2314). It had stood at 238. A word that a getter hands out as a record is read again at each use, a plain local is not, and that also gives `0x182b90`, `0x1c32d0`, `0x1c5400` and a helper of `0x1d4880` one shared getter. The two-word record for a pair of shapes is accepted as match-only: the source says that nothing else shows it. About 1,700 lines of trial notes are gone. Two helpers of the new header have plainer names.

## 2026-12-23: 11319 functions match

```
matched 11319 of 11326 game functions (2759648 of 2786206 bytes, 99.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2312: `0xc2d00` holds its match in every layout (#2312): it was the last of the functions whose match came and went with unrelated changes elsewhere in the image. The light's record has named fields now in place of 52 raw offsets; the few spellings that are there only for the match are named in the source.

## 2026-12-23: 11319 functions match

```
matched 11319 of 11326 game functions (2759648 of 2786206 bytes, 99.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- @andrewnakas's #2310, #2311: `0x1995a0` matches (#2310): the open-source compression library's function that it calls is in the tree as source now, with the library's authors and license named in the file, so the compiler sees that its arguments travel in registers. One more function of that library matches with it, `0x2cbbf0`. The way was found by slickwarren (#1842), who stays the commit's author. `0x12ce00` matches (#2311): the texture of a bitmap, or a stand-in; the search over its three levels stands in the function itself, and two tested getters read the cache as the console's code does. Its neighbour `0x12c990` no longer needs a compiler barrier and three volatile reads.

## 2026-12-23: 11317 functions match

```
matched 11317 of 11326 game functions (2758583 of 2786206 bytes, 99.01%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

10 new matches, none lost:
- @andrewnakas's #2274, #2275, #2286, #2287, #2288, #2289, #2290, #2292, #2294: ten of the hardest functions match, each written anew from retail's listing: the damage to a unit's parts `0xd7b80` (#2290), the biped's movement `0xdc5c0` (#2289) and dead body `0xe0ef0` (#2294), the vehicles `0xe24f0`, `0xefde0` and `0x1e55d0` (#2287) and the flying ones `0xf4800` (#2286), the projectile's step `0xf8eb0` (#2274) and collision `0xfaa60` (#2292), and the player's melee and action update `0x14f820` (#2288). `0x24cf66` and `0x185be0` hold their matches in every layout of the image (#2275). `0xb7430`'s file no longer needs its own inlining level, and `0xccd20` has a file of its own with one.

## 2026-12-23: 11307 functions match

```
matched 11307 of 11326 game functions (2729005 of 2786206 bytes, 97.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2308, #2309: `0x54590` matches in all 64 states of the symbol table, where it held in 37 before (#2308): the players of a session's membership are read as one record through a shared accessor, in place of raw offsets in eight functions. Two tests for NULL that leave no code are there for the match, and the source says so. Four matched functions, `0x1d4880`, `0x18a600`, `0x18a6c0` and `0x18a750`, no longer need a compiler barrier (#2309): the first uses its file's own material test, the others the shared flag setter.

## 2026-12-23: 11306 functions match

```
matched 11306 of 11326 game functions (2728423 of 2786206 bytes, 97.93%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2306: `0x156090` matches (#2306): the function that opens a movie, with its block of memory, its sound and its texture. Retail clears a dword in two records on the frame that nobody reads afterwards; here these are the constructors of two small records, which are a guess, and the source says so. The file builds with `/arch:SSE`, as retail's own instructions in this function show.

## 2026-12-23: 11305 functions match

```
matched 11305 of 11326 game functions (2727325 of 2786206 bytes, 97.89%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 705 (#2307): `0x47930` and `0x185be0` match.

## 2026-12-23: 11303 functions match

```
matched 11303 of 11326 game functions (2722156 of 2786206 bytes, 97.70%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2304: `0x41640` matched or not with the layout of the whole image; by its author's count it now matches in all 64 symbol table states instead of 37 (#2304: six functions read the structure bsp's table of placed objects through one shared tested getter, `include/placement_table.h`). The getter's test is there for the match; retail shows none.

## 2026-12-23: 11303 functions match

```
matched 11303 of 11326 game functions (2722156 of 2786206 bytes, 97.70%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 704 (#2302): `0x36b50` and `0x37260` match.

## 2026-12-23: 11301 functions match

```
matched 11301 of 11326 game functions (2719107 of 2786206 bytes, 97.59%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- @andrewnakas's #2298, #2300, #2301: `0x1fb510` (#2298: a second release call in the other case's arm, as retail's register order shows), `0x146a20` (#2300: the start-up allocator's memory is built in place right behind its header) and `0x1ba8c0` (#2301: one shared tested getter takes the place of a barrier and three `volatile` forms, also in three matched functions beside it) match.

## 2026-12-23: 11298 functions match

```
matched 11298 of 11326 game functions (2718283 of 2786206 bytes, 97.56%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 703 (#2299): `0x195a40` match.

## 2026-12-23: 11297 functions match

```
matched 11297 of 11326 game functions (2717183 of 2786206 bytes, 97.52%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2297: `0x21fa80` (534 to 0, 1,901 bytes, a playing sound channel's update) matches, written from the listing; two of its callees became members of the settings record they fill, and its file no longer needs its own floating-point switch.

## 2026-12-23: 11296 functions match

```
matched 11296 of 11326 game functions (2715282 of 2786206 bytes, 97.45%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, `0x54590` and `0x185be0` lost for now (two layout flippers whose matches come and go; their source is unchanged; accepted):
- @andrewnakas's #2293, #2296: `0x297d30` (4 to 0, 924 bytes, an idle actor's look away from a wall) matches, and the matchmaking hopper's record has one definition instead of two (names only); `0x54590` and `0x185be0`, two functions that come and go with unrelated layout, are lost for now.

## 2026-12-23: 11297 functions match

```
matched 11297 of 11326 game functions (2718717 of 2786206 bytes, 97.58%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 702 (#2291): `0x38450` match.

## 2026-12-22: 11296 functions match

```
matched 11296 of 11326 game functions (2715234 of 2786206 bytes, 97.45%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

4 new matches, none lost:
- @andrewnakas's #2283, #2284, #2285: three functions by andrewnakas: `0x184440` (471 to 0, 4,590 bytes, the breaking window), `0xc1d90` (290 to 0, 2,840 bytes, a light's projections) and `0x10b850` (748 to 0, 4,096 bytes, built on a form from one of our lanes); `0x41640`, a function that comes and goes with unrelated layout, matches again.

## 2026-12-22: 11292 functions match

```
matched 11292 of 11326 game functions (2702882 of 2786206 bytes, 97.01%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- @andrewnakas's #2281, #2282: two functions by andrewnakas: `0x7e210` (791 to 0, 2,828 bytes, the team balancing, written again from the listing) and `0x4e260` (127 to 0, 2,406 bytes, two values read where they are used). `0x185be0`, whose match depends on the layout of the image, matches again too.

## 2026-12-22: 11289 functions match

```
matched 11289 of 11326 game functions (2693871 of 2786206 bytes, 96.69%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

4 new matches, none lost:
- @andrewnakas's #2276, #2277, #2278, #2280: four functions by andrewnakas: `0x1e1a00` (59 to 0, 980 bytes, the standard convention), `0x1fc7e0` (1338 to 0, 5,128 bytes, the actor's decision to fire, written again from the listing), `0x146e30` (120 to 0, 411 bytes, the texture cache's update in its own loop) and `0x4ac30` (245 to 0, 1,324 bytes, the cached inputs' passes). With them the first commit of #2275, which keeps `0x24cf66` matched in every layout of the image.

## 2026-12-22: 11285 functions match

```
matched 11285 of 11326 game functions (2686028 of 2786206 bytes, 96.40%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 701 (#2279): `0x8c5f0` and `0xc2d00` match.

## 2026-12-22: 11285 functions match

```
matched 11285 of 11326 game functions (2689506 of 2786206 bytes, 96.53%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2272: `0x171d90` (172 to 0, 1,464 bytes) by andrewnakas, written again from the listing: the tilt of the view goes through the shared vector helpers. Nothing lost.

## 2026-12-22: 11284 functions match

```
matched 11284 of 11326 game functions (2688042 of 2786206 bytes, 96.48%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

8 new matches, none lost:
- @andrewnakas's #2265, #2266, #2267, #2268, #2269, #2270, #2271: Seven functions by andrewnakas, each written again from the listing: `0x2c0d60` (702 to 0), `0x1d96d0` (684), `0xf2360` (672), `0x2c41b0` (624), `0x259430` (399), `0xd37f0` (375) and `0x4f7e0` (239). `0x41640` matches again as well: it follows the layout of the image, not its source. Nothing lost.

## 2026-12-22: 11276 functions match

```
matched 11276 of 11326 game functions (2667387 of 2786206 bytes, 95.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

21 new matches, `0x41640` and `0xc2d00` lost to the layout of the image, while `0x54590` and `0x185be0` came back the same way:
- @andrewnakas's #2260, #2261, #2262, #2263, #2264: 19 functions that had resisted every earlier try match, each written again from the listing: `0x260670` (257 to 0), `0xcd7b0` (476), `0x74aa0` (633), `0x298370` (442), `0x1f0870` (110), `0xd4080` (204), `0x117dd0` (114), `0x1e5bb0` (75), `0x22c0d0` (125), `0xbd090` (18), `0x32350` (209), `0x29cbb0` (115), `0x18ae80` (302), `0xe01d0` (408), `0x16a8e0` (209), `0x1eb8a0` (567), `0x71730` (317), `0xda110` (420) and `0x1d24a0` (159). `0x2d140` no longer depends on the layout of the image. `0x54590` and `0x185be0` match again and `0x41640` and `0xc2d00` do not: all four follow the layout, not their source.

## 2026-12-22: 11257 functions match

```
matched 11257 of 11326 game functions (2621901 of 2786206 bytes, 94.10%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- @andrewnakas's #2258, #2259: `0x22cf0` (417 to 0) and `0x294380` (164 to 0) match. The first takes the light from the structure's samples as the listing does; the second steers the flock through the helpers its sibling functions already use.

## 2026-12-22: 11255 functions match

```
matched 11255 of 11326 game functions (2616063 of 2786206 bytes, 93.89%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, only `0x185be0` lost, which flips with the layout:
- @andrewnakas's #2244, #2252, #2253: `0x19c7e0`, `0x127400` and `0x24cf66` match. A shared inline walk over a data array's used slots (`include/data_slot_walk.h`) takes the place of eight hand-written copies, and `0x2d140` reads two of its values once, so it stays matched beside them. `0x185be0`, which flips with the layout, is lost again.

## 2026-12-22: 11253 functions match

```
matched 11253 of 11326 game functions (2615268 of 2786206 bytes, 93.86%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 700 (#2256): `0x104150` and `0x1ba090` match.

## 2026-12-22: 11251 functions match

```
matched 11251 of 11326 game functions (2609195 of 2786206 bytes, 93.65%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2251: `0x262ba0` match.

## 2026-12-22: 11250 functions match

```
matched 11250 of 11326 game functions (2607579 of 2786206 bytes, 93.59%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2250: `0x1fe620` match.

## 2026-12-22: 11249 functions match

```
matched 11249 of 11326 game functions (2605718 of 2786206 bytes, 93.52%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2249: `0x17dd80` match.

## 2026-12-22: 11248 functions match

```
matched 11248 of 11326 game functions (2603919 of 2786206 bytes, 93.46%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, only `0x24cf66` lost, which flips with the layout:
- @andrewnakas's #2246, #2243: `0x1f5c0` matches. Four light coefficients that several files declared on their own are one storage record now, as retail has them, so `0x22850` no longer depends on the image's layout. `0x24cf66`, which flips with the layout, is lost again.

## 2026-12-22: 11248 functions match

```
matched 11248 of 11326 game functions (2604675 of 2786206 bytes, 93.48%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 698 (#2248): `0xe0c70` match.

## 2026-12-21: 11247 functions match

```
matched 11247 of 11326 game functions (2604430 of 2786206 bytes, 93.48%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2242: `0x2922b0` matches: all four wheel rays go through the shared inline ray helper, which multiplies by the length read through its argument, and the closing cross products reuse the two basis pointers.

## 2026-12-21: 11246 functions match

```
matched 11246 of 11326 game functions (2601544 of 2786206 bytes, 93.37%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 695 (#2241): `0x4a1e0` and `0xc2d00` match.

## 2026-12-21: 11244 functions match

```
matched 11244 of 11326 game functions (2599079 of 2786206 bytes, 93.28%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 694 (#2239): `0x22850` match.

## 2026-12-21: 11243 functions match

```
matched 11243 of 11326 game functions (2598092 of 2786206 bytes, 93.25%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, `0xc2d00` lost (a layout coin flip whose match comes and goes; its source is unchanged; accepted):
- Machine 3's batch 693 (#2238): `0x213970` match.

## 2026-12-21: 11243 functions match

```
matched 11243 of 11326 game functions (2598189 of 2786206 bytes, 93.25%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 692 (#2236): `0x185be0` and `0x24cf66` match.

## 2026-12-21: 11241 functions match

```
matched 11241 of 11326 game functions (2592523 of 2786206 bytes, 93.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2227: tools only: `tools/matching/permute.py --batch` sieves its variants before building: repeats and variants that do not compile are scored without a build, and `tools/build.py` gains small helpers for a unit's inputs and link arguments, with tests; no source change.

## 2026-12-21: 11241 functions match

```
matched 11241 of 11326 game functions (2592523 of 2786206 bytes, 93.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2226: tools only: `tools/matching/steer_lint.py` is a first pass over a change to decompiled functions: it classes each hunk from the text alone as content, control: check the listing, match only or banned, by the rules in docs/MATCHING_WITH_LANES.md (with `--base` measured from the merge base), with tests and a README row; no source change.

## 2026-12-21: 11241 functions match

```
matched 11241 of 11326 game functions (2592523 of 2786206 bytes, 93.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2224: tools only: `tools/matching/retail_inlines.py` ranks the game functions retail's link may have expanded inline inside a target, from the retail bytes alone (read-only), with tests and a README row; no source change.

## 2026-12-21: 11241 functions match

```
matched 11241 of 11326 game functions (2592523 of 2786206 bytes, 93.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2233: notes only: closure records above `0x1f6090` (1320) and `0x16a8e0` (326) with what was measured on the current bodies; no code change, both claims released to the lanes.

## 2026-12-21: 11241 functions match

```
matched 11241 of 11326 game functions (2592523 of 2786206 bytes, 93.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 690 (#2232): `0xcf3d0` match.

## 2026-12-21: 11240 functions match

```
matched 11240 of 11326 game functions (2590294 of 2786206 bytes, 92.97%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, `0x24cf66` lost (a layout flipper whose match comes and goes; its source is unchanged; accepted):
- @andrewnakas's #2230: `0x16a8e0` 343 to 326 through the existing basis_dot_xzy and normalize3d helpers, no new match; `0x24cf66` lost as an accepted link-time coin flip (its source is unchanged).

## 2026-12-21: 11241 functions match

```
matched 11241 of 11326 game functions (2592183 of 2786206 bytes, 93.04%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2229: closer scores and notes, no new match.

## 2026-12-21: 11241 functions match

```
matched 11241 of 11326 game functions (2592183 of 2786206 bytes, 93.04%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2228: closer scores and notes, no new match.

## 2026-12-20: 11241 functions match

```
matched 11241 of 11326 game functions (2592183 of 2786206 bytes, 93.04%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2221: closer scores and notes, no new match.

## 2026-12-20: 11241 functions match

```
matched 11241 of 11326 game functions (2592183 of 2786206 bytes, 93.04%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2220: closer scores and notes, no new match.

## 2026-12-20: 11241 functions match

```
matched 11241 of 11326 game functions (2592183 of 2786206 bytes, 93.04%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 686 (#2218): `0x2e9e0` match.

## 2026-12-20: 11240 functions match

```
matched 11240 of 11326 game functions (2589898 of 2786206 bytes, 92.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @Roasted-Codes's #2209: `0x252554` match.

## 2026-12-19: 11239 functions match

```
matched 11239 of 11326 game functions (2589105 of 2786206 bytes, 92.93%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 683 (#2213): `0x404b0` match.

## 2026-12-19: 11238 functions match

```
matched 11238 of 11326 game functions (2588159 of 2786206 bytes, 92.89%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 682 (#2212): `0x41640` match.

## 2026-12-18: 11237 functions match

```
matched 11237 of 11326 game functions (2587333 of 2786206 bytes, 92.86%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2207: 0x404b0 103 -> 2 (the geometry bit through bit_vector_set and the flag test as matched 0x31170 spells it), no new match.

## 2026-12-18: 11237 functions match

```
matched 11237 of 11326 game functions (2587333 of 2786206 bytes, 92.86%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2205: notes on 0x262ba0 (comments only), no new match.

## 2026-12-18: 11237 functions match

```
matched 11237 of 11326 game functions (2587333 of 2786206 bytes, 92.86%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 680 (#2203): `0x27dff0` and `0x281b60` match.

## 2026-12-18: 11235 functions match

```
matched 11235 of 11326 game functions (2583938 of 2786206 bytes, 92.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2202: `0x1e34e0` match; `0x262ba0` now takes the actor index in a register as retail does (404 -> 338).

## 2026-12-17: 11234 functions match

```
matched 11234 of 11326 game functions (2583669 of 2786206 bytes, 92.73%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2197: notes on 0x195a40 (comments only), no new match.

## 2026-12-17: 11234 functions match

```
matched 11234 of 11326 game functions (2583669 of 2786206 bytes, 92.73%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2194: a first body for `0x195a40` (265, unmatched) in place of its stub and the game-build draft, and the two globals just ahead of the results object become its fields; `0x24cf66` matches again as a coin flip of the whole-program build, not this change.

## 2026-12-17: 11233 functions match

```
matched 11233 of 11326 game functions (2581780 of 2786206 bytes, 92.66%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2193: loop 2 of `0x4f7e0` through three existing shared helpers, same score, no new match.

## 2026-12-17: 11233 functions match

```
matched 11233 of 11326 game functions (2581780 of 2786206 bytes, 92.66%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2190: `0x21a100` match.

## 2026-12-16: 11232 functions match

```
matched 11232 of 11326 game functions (2581563 of 2786206 bytes, 92.66%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2180: `0xca0b0` match.

## 2026-12-16: 11231 functions match

```
matched 11231 of 11326 game functions (2579961 of 2786206 bytes, 92.60%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2173: `0x4c690` match.

## 2026-12-16: 11230 functions match

```
matched 11230 of 11326 game functions (2579084 of 2786206 bytes, 92.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 673 (#2175): no new matches.

## 2026-12-16: 11231 functions match

```
matched 11231 of 11326 game functions (2580973 of 2786206 bytes, 92.63%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, `0x54590` and `0x185be0` lost (layout coin flips whose matches come and go; their source is unchanged; accepted):
- Machine 3's batch 670 (#2167): `0x3e5a0` match.

## 2026-12-16: 11232 functions match

```
matched 11232 of 11326 game functions (2584287 of 2786206 bytes, 92.75%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 669 (#2164): `0x22fc08` match.

## 2026-12-16: 11231 functions match

```
matched 11231 of 11326 game functions (2583873 of 2786206 bytes, 92.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 667 (#2159): `0x1f2250` match.

## 2026-12-15: 11230 functions match

```
matched 11230 of 11326 game functions (2581789 of 2786206 bytes, 92.66%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 665 (#2150): `0x2f2d0` match.

## 2026-12-15: 11229 functions match

```
matched 11229 of 11326 game functions (2580977 of 2786206 bytes, 92.63%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 663 (#2144): `0x24cf66` match.

## 2026-12-15: 11228 functions match

```
matched 11228 of 11326 game functions (2579088 of 2786206 bytes, 92.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 662 (#2142): `0x13d370` match.

## 2026-12-15: 11227 functions match

```
matched 11227 of 11326 game functions (2577875 of 2786206 bytes, 92.52%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

4 new matches, none lost:
- Machine 3's batch 661 (#2141): `0x4b5d0`, `0x112070`, `0x17ef10` and `0x185be0` match.

## 2026-12-15: 11224 functions match

```
matched 11224 of 11326 game functions (2567684 of 2786206 bytes, 92.16%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2140: Notes on 0x260670 (the bound it reaches when three of the compiler's decisions are fixed, and what blocks each) and 0x21fa80 (its file flag); no body changed.

## 2026-12-15: 11224 functions match

```
matched 11224 of 11326 game functions (2567684 of 2786206 bytes, 92.16%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @DigitalEpidemic's #2109: 0xb7430 matched in its own /Ob1 file (retail calls it out of line at six sites); 0x1d3fc0's component rebuild now goes through begin and end helpers and still matches; tools/build.py walks 0x1d1260 before 0xdbc80 so the calling-convention cycle closes where retail's does.

## 2026-12-15: 11223 functions match

```
matched 11223 of 11326 game functions (2567324 of 2786206 bytes, 92.14%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 659 (#2138): `0x32ce0` and `0x46ea0` match.

## 2026-12-15: 11221 functions match

```
matched 11221 of 11326 game functions (2562998 of 2786206 bytes, 91.99%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 658 (#2137): `0x1d3f0` match.

## 2026-12-15: 11220 functions match

```
matched 11220 of 11326 game functions (2562820 of 2786206 bytes, 91.98%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 657 (#2136): `0x39e50` match.

## 2026-12-15: 11219 functions match

```
matched 11219 of 11326 game functions (2561041 of 2786206 bytes, 91.92%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 656 (#2134): `0x2d140` and `0x497a0` match.

## 2026-12-15: 11217 functions match

```
matched 11217 of 11326 game functions (2555767 of 2786206 bytes, 91.73%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 655 (#2132): `0x15b10` and `0x111650` match.

## 2026-12-15: 11215 functions match

```
matched 11215 of 11326 game functions (2553095 of 2786206 bytes, 91.63%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- Machine 3's batch 654 (#2131): `0xf44a0`, `0x1ec690` and `0x24cf66` match.

## 2026-12-15: 11212 functions match

```
matched 11212 of 11326 game functions (2548260 of 2786206 bytes, 91.46%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 652 (#2129): no new matches.

## 2026-12-15: 11214 functions match

```
matched 11214 of 11326 game functions (2553926 of 2786206 bytes, 91.66%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2128: `0x1ea5b0` match.

## 2026-12-15: 11213 functions match

```
matched 11213 of 11326 game functions (2553492 of 2786206 bytes, 91.65%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2126: `0x195ed0` match.

## 2026-12-15: 11212 functions match

```
matched 11212 of 11326 game functions (2552282 of 2786206 bytes, 91.60%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 650 (#2125): `0x31170` and `0x185be0` match.

## 2026-12-15: 11210 functions match

```
matched 11210 of 11326 game functions (2547566 of 2786206 bytes, 91.43%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2124: `0x508d0` match.

## 2026-12-15: 11209 functions match

```
matched 11209 of 11326 game functions (2543988 of 2786206 bytes, 91.31%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #2122: closer scores and notes, no new match.

## 2026-12-14: 11209 functions match

```
matched 11209 of 11326 game functions (2543988 of 2786206 bytes, 91.31%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 648 (#2120): `0x5e7f0` match.

## 2026-12-14: 11208 functions match

```
matched 11208 of 11326 game functions (2542724 of 2786206 bytes, 91.26%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2115: A follow-up to the read-only tool tools/address_fields.py: symbols that share a name are now kept apart (keyed by name, our address and object file), with two new tests and a clearer docs/RECOMPILING.md paragraph; no new match, nothing lost.

## 2026-12-14: 11208 functions match

```
matched 11208 of 11326 game functions (2542724 of 2786206 bytes, 91.26%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 645 (#2117): no new matches.

## 2026-12-14: 11209 functions match

```
matched 11209 of 11326 game functions (2546501 of 2786206 bytes, 91.40%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 644 (#2116): `0x185be0` and `0x3724b0` match.

## 2026-12-14: 11208 functions match

```
matched 11208 of 11326 game functions (2542724 of 2786206 bytes, 91.26%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2114: A read-only tool, tools/address_fields.py, that lists where the address fields pointing into a shared object imply a different start from the one most fields agree on, with a test and a paragraph in docs/RECOMPILING.md; no new match, nothing lost.

## 2026-12-14: 11208 functions match

```
matched 11208 of 11326 game functions (2542724 of 2786206 bytes, 91.26%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 643 (#2112): no new matches.

## 2026-12-14: 11209 functions match

```
matched 11209 of 11326 game functions (2546501 of 2786206 bytes, 91.40%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 638 (#2106): `0xfc030` match.

## 2026-12-14: 11208 functions match

```
matched 11208 of 11326 game functions (2545745 of 2786206 bytes, 91.37%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 637 (#2105): no new matches.

## 2026-12-14: 11209 functions match

```
matched 11209 of 11326 game functions (2546571 of 2786206 bytes, 91.40%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 635 (#2102): `0x1aa0d0` match.

## 2026-12-13: 11208 functions match

```
matched 11208 of 11326 game functions (2545022 of 2786206 bytes, 91.34%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 629 (#2093): `0x6e720` match.

## 2026-12-13: 11207 functions match

```
matched 11207 of 11326 game functions (2544539 of 2786206 bytes, 91.33%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 626 (#2090): `0xf87f0` match.

## 2026-12-13: 11206 functions match

```
matched 11206 of 11326 game functions (2543076 of 2786206 bytes, 91.27%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 623 (#2086): `0xceee0` match.

## 2026-12-13: 11205 functions match

```
matched 11205 of 11326 game functions (2542726 of 2786206 bytes, 91.26%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 622 (#2085): `0x41640` match.

## 2026-12-13: 11204 functions match

```
matched 11204 of 11326 game functions (2541900 of 2786206 bytes, 91.23%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 621 (#2084): `0xdbc80` and `0x1f99d0` match.

## 2026-12-13: 11202 functions match

```
matched 11202 of 11326 game functions (2539919 of 2786206 bytes, 91.16%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 619 (#2082): `0x29bab0` match.

## 2026-12-13: 11201 functions match

```
matched 11201 of 11326 game functions (2536420 of 2786206 bytes, 91.03%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 616 (#2079): `0x200462` match.

## 2026-12-13: 11200 functions match

```
matched 11200 of 11326 game functions (2535571 of 2786206 bytes, 91.00%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, `0x41640` lost (a layout flipper whose match comes and goes; its source is unchanged; accepted), and `0x24cf66` regained:
- @DigitalEpidemic's #2063: 0x2bcd0 matched, with 0x25dc0 moved unchanged into its own /Ob1 file (retail calls it out of line at both of its sites); 0x24cf66 regained and 0x41640 lost as accepted link-time coin flips (their source is unchanged).

## 2026-12-12: 11199 functions match

```
matched 11199 of 11326 game functions (2532870 of 2786206 bytes, 90.91%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 615 (#2078): `0x245540` match.

## 2026-12-12: 11198 functions match

```
matched 11198 of 11326 game functions (2532087 of 2786206 bytes, 90.88%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 614 (#2076): `0x1d69d0` match.

## 2026-12-12: 11197 functions match

```
matched 11197 of 11326 game functions (2531831 of 2786206 bytes, 90.87%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 613 (#2073): `0x1608e0` match.

## 2026-12-12: 11196 functions match

```
matched 11196 of 11326 game functions (2528952 of 2786206 bytes, 90.77%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 612 (#2071): `0x217c40` match.

## 2026-12-12: 11196 functions match

```
matched 11196 of 11326 game functions (2528829 of 2786206 bytes, 90.76%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- Machine 3's batch 611 (#2070): `0x12e290`, `0x185be0` and `0x23de50` match.

## 2026-12-12: 11193 functions match

```
matched 11193 of 11326 game functions (2523526 of 2786206 bytes, 90.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 609 (#2068): `0x1f1460` and `0x24cf66` match.

## 2026-12-12: 11191 functions match

```
matched 11191 of 11326 game functions (2520408 of 2786206 bytes, 90.46%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 608 (#2067): `0x46230` match.

## 2026-12-12: 11190 functions match

```
matched 11190 of 11326 game functions (2518986 of 2786206 bytes, 90.41%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 607 (#2066): `0x180d80` match.

## 2026-12-12: 11189 functions match

```
matched 11189 of 11326 game functions (2516303 of 2786206 bytes, 90.31%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 605 (#2064): `0x3ddd0` match.

## 2026-12-12: 11188 functions match

```
matched 11188 of 11326 game functions (2515785 of 2786206 bytes, 90.29%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 604 (#2062): `0x2fd90` and `0xc2d00` match.

## 2026-12-12: 11186 functions match

```
matched 11186 of 11326 game functions (2513480 of 2786206 bytes, 90.21%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 603 (#2061): `0x12a50` match.

## 2026-12-12: 11185 functions match

```
matched 11185 of 11326 game functions (2512722 of 2786206 bytes, 90.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 602 (#2057): `0x45ce0` match.

## 2026-12-12: 11184 functions match

```
matched 11184 of 11326 game functions (2511725 of 2786206 bytes, 90.15%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 600 (#2055): `0x1df20` match.

## 2026-12-12: 11183 functions match

```
matched 11183 of 11326 game functions (2511242 of 2786206 bytes, 90.13%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 599 (#2054): `0x41640` and `0x4f010` match.

## 2026-12-12: 11181 functions match

```
matched 11181 of 11326 game functions (2508416 of 2786206 bytes, 90.03%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 598 (#2053): `0x52040` match.

## 2026-12-12: 11182 functions match

```
matched 11182 of 11326 game functions (2508016 of 2786206 bytes, 90.02%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 597 (#2052): `0x37a60` match.

## 2026-12-12: 11181 functions match

```
matched 11181 of 11326 game functions (2505672 of 2786206 bytes, 89.93%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 595 (#2049): `0x13870` match.

## 2026-12-12: 11180 functions match

```
matched 11180 of 11326 game functions (2504879 of 2786206 bytes, 89.90%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 591 (#2044): `0x24cf66` match.

## 2026-12-12: 11179 functions match

```
matched 11179 of 11326 game functions (2502990 of 2786206 bytes, 89.84%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2043: `0xfc330` match.

## 2026-12-11: 11178 functions match

```
matched 11178 of 11326 game functions (2500800 of 2786206 bytes, 89.76%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 590 (#2042): `0x266640` match.

## 2026-12-11: 11178 functions match

```
matched 11178 of 11326 game functions (2499809 of 2786206 bytes, 89.72%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 589 (#2040): `0x1d000` match.

## 2026-12-11: 11177 functions match

```
matched 11177 of 11326 game functions (2499599 of 2786206 bytes, 89.71%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 588 (#2038): `0x12d50` and `0x24cf66` match.

## 2026-12-11: 11175 functions match

```
matched 11175 of 11326 game functions (2497123 of 2786206 bytes, 89.62%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 587 (#2036): `0x274a50` match.

## 2026-12-11: 11175 functions match

```
matched 11175 of 11326 game functions (2500054 of 2786206 bytes, 89.73%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @DigitalEpidemic's #1998: notes on 0x8c5f0 from eight rounds of trials (body unchanged)

## 2026-12-11: 11175 functions match

```
matched 11175 of 11326 game functions (2500054 of 2786206 bytes, 89.73%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2029: closer scores and notes, no new match.

## 2026-12-11: 11175 functions match

```
matched 11175 of 11326 game functions (2500054 of 2786206 bytes, 89.73%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2028: `0x10c880` match.

## 2026-12-11: 11174 functions match

```
matched 11174 of 11326 game functions (2499679 of 2786206 bytes, 89.72%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2026: closer scores and notes, no new match.

## 2026-12-11: 11174 functions match

```
matched 11174 of 11326 game functions (2499679 of 2786206 bytes, 89.72%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2025: closer scores and notes, no new match.

## 2026-12-11: 11174 functions match

```
matched 11174 of 11326 game functions (2499679 of 2786206 bytes, 89.72%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2024: closer scores and notes, no new match.

## 2026-12-11: 11174 functions match

```
matched 11174 of 11326 game functions (2499679 of 2786206 bytes, 89.72%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #2022: 0x1fbac0 matched: it is now built in every build with retail's signature, and the link walk enters its call cycle at 0x1fbac0 (one new line in tools/build.py, approved by the maintainer); its callers and declarations in five files follow the new signature.

## 2026-12-11: 11173 functions match

```
matched 11173 of 11326 game functions (2498849 of 2786206 bytes, 89.69%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- @andrewnakas's #2015: `0x2b5d0` and `0x2234e0` match.

## 2026-12-11: 11171 functions match

```
matched 11171 of 11326 game functions (2497942 of 2786206 bytes, 89.65%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #2020: closer scores and notes, no new match.

## 2026-12-11: 11171 functions match

```
matched 11171 of 11326 game functions (2497942 of 2786206 bytes, 89.65%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, `0x24cf66` lost (a layout flipper whose match comes and goes; its source is unchanged; accepted):
- @Scarlet-Noble's #2018: the results object at 0x510cb0 is declared once for both builds, with the input-device block kept as its field in the game build; `0x54590`, `0xc2d00` and `0x185be0` matched as accepted link-time coin flips (their source is unchanged).

## 2026-12-11: 11169 functions match

```
matched 11169 of 11326 game functions (2494445 of 2786206 bytes, 89.53%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- Machine 3's batch 583 (#2016): `0x48ee0`, `0x4cbf0` and `0x91f00` match.

## 2026-12-11: 11166 functions match

```
matched 11166 of 11326 game functions (2491572 of 2786206 bytes, 89.43%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, `0x41640` and `0x185be0` lost (layout flippers whose matches come and go; their source is unchanged; both accepted):
- @andrewnakas's #2014: 0x10cf80 matched with machine 3's held support-plane helper form, and `random_unit_vector` takes its arguments in retail's order (seed, then result) at its definition and every caller; 0x41640 and 0x185be0 lost as accepted link-time coin flips (their source is unchanged).

## 2026-12-10: 11167 functions match

```
matched 11167 of 11326 game functions (2494814 of 2786206 bytes, 89.54%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 581 (#2011): `0x185be0` and `0x239e50` match.

## 2026-12-10: 11165 functions match

```
matched 11165 of 11326 game functions (2490253 of 2786206 bytes, 89.38%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 580 (#2008): no new matches.

## 2026-12-10: 11166 functions match

```
matched 11166 of 11326 game functions (2491280 of 2786206 bytes, 89.41%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 579 (#2006): `0x4d0b0` match.

## 2026-12-09: 11165 functions match

```
matched 11165 of 11326 game functions (2489862 of 2786206 bytes, 89.36%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, 0x54590 lost as an accepted link-time coin flip (its source is unchanged):
- @Scarlet-Noble's #1985: retail's virtual table for the juggernaut engine (slots 7 and 34) in the whole-game build; no new match, and 0x54590 lost as an accepted link-time coin flip (its source is unchanged).

## 2026-12-09: 11166 functions match

```
matched 11166 of 11326 game functions (2490444 of 2786206 bytes, 89.38%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @DigitalEpidemic's #1979: macOS Wine support in both Xbox SDK build launchers (the wine prefix only on macOS; the Linux and Windows commands are unchanged), with tests and setup notes; no new match, nothing lost.

## 2026-12-09: 11166 functions match

```
matched 11166 of 11326 game functions (2490444 of 2786206 bytes, 89.38%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @DigitalEpidemic's #1995: `0xa5a60` match.

## 2026-12-09: 11165 functions match

```
matched 11165 of 11326 game functions (2490268 of 2786206 bytes, 89.38%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1992: `g_physlib_shared_deactivator` defined beside its caller in `src/physlib_entity_deactivator_selection.cpp`, so it is zero at load time and built by a startup initializer that calls `0x3192c0`, as in retail; in the whole-game build it now matches retail, and `0x3192c0` is reachable (nothing lost, no new matches).

## 2026-12-09: 11165 functions match

```
matched 11165 of 11326 game functions (2490268 of 2786206 bytes, 89.38%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 573 (#1993): `0x100520` match.

## 2026-12-08: 11164 functions match

```
matched 11164 of 11326 game functions (2489415 of 2786206 bytes, 89.35%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @NiceLikeTryce's #1981, #1990: the shape reference (`0x455dc8`) and shape library base (`0x455eb8`) virtual tables wired to their slot functions, and retail-address names and public linkage for the objects six globals point at (`g_damage_owner_none`, `g_virtual_memory_allocator`, `g_null_memory_allocator`, `g_object_type_definition_table`, `g_network_configuration_online_file`, `g_render_builtin_vertex_shader_table`), so all six point where retail does in the whole-game build; `0x24cf66` is back as the known layout flip, not a match from these changes (nothing lost).

## 2026-12-08: 11163 functions match

```
matched 11163 of 11326 game functions (2487526 of 2786206 bytes, 89.28%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #1988: five actor behavior handlers and two of their child tables stored at retail's addresses (`g_actor_behavior_command_script`, `g_actor_behavior_wait`, `g_actor_behavior_keep_distance`, `g_actor_behavior_default`, `g_actor_behavior_point_circuit`, `g_actor_behavior_default_child_table`, `g_actor_behavior_wait_child_table`) with the descriptive names kept as aliases, and `g_actor_behavior_root_child_table` made public, so `g_actor_behavior_handler_table`, `g_actor_behavior_root`, `g_actor_behavior_default` and `g_actor_behavior_wait` point where retail does in the whole-game build (no new match, nothing lost).

## 2026-12-08: 11163 functions match

```
matched 11163 of 11326 game functions (2487526 of 2786206 bytes, 89.28%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #1986: the `c_match_listing` vtable at `g_session_listings` + 0x4 brought to retail for the whole-game build: slot 8 (`0x73750`) moves to `c_party_listing`, so `c_match_listing` has retail's 8 slots (no new match, nothing lost).

## 2026-12-08: 11163 functions match

```
matched 11163 of 11326 game functions (2487526 of 2786206 bytes, 89.28%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #1983: the `c_game_engine_event` vtable `g_simulation_event_game_engine` brought to retail for the whole-game build: slots 2, 3, 4 and 7 now resolve to the same shared bodies as retail's (no new match, nothing lost).

## 2026-12-08: 11163 functions match

```
matched 11163 of 11326 game functions (2487526 of 2786206 bytes, 89.28%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Scarlet-Noble's #1957: a corrected status note on `0x185be0` (no code change, no new match).

## 2026-12-08: 11163 functions match

```
matched 11163 of 11326 game functions (2487526 of 2786206 bytes, 89.28%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 567 (#1974): no new matches.

## 2026-12-08: 11164 functions match

```
matched 11164 of 11326 game functions (2489415 of 2786206 bytes, 89.35%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Roasted-Codes's #1966: - #1966 (Roasted-Codes): game build, the class of three members of table `0x45aea8`. `0x2c52af` and `0x2c5224` move from `c_level_select_screen` to `c_campaign_loading_screen` (dispose and load), and `0x2c542b` moves from a stand-in class to `c_campaign_loading_screen::update_tree`, its two members read through the class's existing `value610` and `value614`. The class declaration moves to `include/user_interface_lists.h`; the stand-in class is removed. No body's code changed; 0 lost. In the game build with `--stubs`: still 0 compile failures and 0 unresolved symbols, and functions with source absent from the map go from 46 to 38.

## 2026-12-08: 11164 functions match

```
matched 11164 of 11326 game functions (2489415 of 2786206 bytes, 89.35%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 561 (#1967): `0x151b80` match.

## 2026-12-08: 11163 functions match

```
matched 11163 of 11326 game functions (2489279 of 2786206 bytes, 89.34%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 560 (#1964): `0xf0760` and `0x24cf66` match.

## 2026-12-08: 11161 functions match

```
matched 11161 of 11326 game functions (2485363 of 2786206 bytes, 89.20%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1963: - #1963 (NiceLikeTryce): game build, the script tables in `src/hs_script_execution.cpp`. `g_hs_external_global_definitions_table` now has external linkage, so all 1053 pointers in `g_hs_builtin_global_lookup_table` resolve. Its 49 nonzero address fields are filled with retail's targets, each a global named at its retail address. The 14 usage strings of the 25 type entries `g_hs_sequence_signature` to `g_hs_unit_filter_signature` are named at their retail addresses. No function body changed; 0 lost, and `tools/game_build.py --stubs` still has 0 compile failures and 0 unresolved symbols.

## 2026-12-08: 11161 functions match

```
matched 11161 of 11326 game functions (2485363 of 2786206 bytes, 89.20%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 559 (#1962): `0xc7840` match.

## 2026-12-07: 11160 functions match

```
matched 11160 of 11326 game functions (2482880 of 2786206 bytes, 89.11%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 557 (#1956): no new matches.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 556 (#1955): no new matches.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1953: - #1953 (coldspear): game build, retail's the physics library tables `0x412c08` and `0x412c28` (the child-object lists kept for a pair of shapes and their swapped twin) now hold the marked deleting destructors in slot 0. The markers for `0x2ede70` and `0x2ee070` move onto `c_physlib_shape_list_agent` in `src/physlib_shape_list_agent_destructor.cpp`, and those for `0x2ee1c0` and `0x2ee190` move beside `c_physlib_shape_list_agent_swapped` in `src/physlib_shape_list_registration.cpp`. The two unused stand-in views are dropped. All four stay matched, as do the factories `0x2edd00` and `0x2ee1d0`. `0x2ede70` came from Roasted-Codes's finished row; only its class changes. Full check 11161, 0 lost; the physics library 1436/1436.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1951: - #1951 (coldspear): game build, retail's the physics library table `0x415360` now has all eight slots as retail has them. Slot 3's marker `0x319290` moves onto `c_physlib_constraint::get_type_descriptor` in `src/physlib_rigid_constraint.cpp`, which already had its body, and the unused free copy in `src/physlib_class_descriptors.cpp` is dropped, as `c_physlib_entity::get_type_descriptor` already does for `0x315bd0`. `0x319290` stays matched under its new marker, and averycpawelek's `0x31b9e0` and `0x31bab0` in the same file are unchanged. Full check 11161, 0 lost; the physics library 1436/1436.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1949: - #1949 (coldspear): game build, retail's the physics library tables `0x412248` (the clock) and `0x4123d8` (an array owner) are now emitted as retail has them, bringing `0x2da0d0`, `0x2da0f0` and `0x2dc190` into the game image. The clock class moves to a new header, `include/physlib_processor_clock.h`, on retail's base, with `0x2da0d0` and `0x2da0f0` as its members and the same bytes; the array owner becomes one class in `include/c_physlib_array_service.h` with the array's constructor and destructor, and the two destructor markers name it. `src/physlib_array_service_create.cpp` gains `/GX` (approved on #9), with retail's evidence in a note under its flags line: the factory and both destructors sit back to back as one object, and `0x2dc190` calls `0x2dc1c0`. Full check 11161, 0 lost; the physics library 1436/1436; the game links with the stubs, and without them only the 17 library symbols stay unresolved.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 555 (#1950): no new matches.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1947: - #1947 (coldspear): game build, retail's table `0x412c90` is now emitted with its eight slots in retail's order, bringing `0x2ef6e0`, `0x2ef4b0` and `0x2ef220` into the game image. The physics library class `c_physlib_box_pair_agent` moves to a new header, `include/c_physlib_box_pair_agent.h`, with the types its declaration needs; `0x2ef6e0` and `0x2ef4b0` become its members with their bodies unchanged, and `0x2ef220` becomes a member reading the class's own fields with the same bytes. Slots 0, 3 and 7 are the shared forwarders, as with #1945. Full check 11161, 0 lost; the physics library 1436/1436; the game links with the stubs, and without them only the 17 library symbols stay unresolved.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1943, @coldspear's #1945: - #1943 (NiceLikeTryce): game build, the physics library table `0x4122f0`: the class `c_physlib_swept_shape` takes retail's 17 virtuals in order, with its ten matched entries as members and their code unchanged; slot 9 is a faithful copy of `0x2df110`, so the table and its functions come into the game image.
- #1945 (coldspear): game build, the physics library tables `0x412d48` and `0x412d68`: the triangle-terms pair agent and its swapped twin move to `include/c_physlib_sphere_triangle_agent.h` on lane B's single-contact base, with the six entries `0x2f1080`, `0x2f1270`, `0x2f1560`, `0x2f17d0`, `0x2f1890` and `0x2f1a50` as their slots 1, 2 and 4, code unchanged; both tables are in the game image with eight slots.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 554 (#1942): no new matches.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1941: - #1941 (coldspear): game build, retail's table `0x414fd0` is now emitted with its six slots in retail's order. The physics library class `c_physlib_simulation_island` moves to a new header with its six virtuals, the five slot bodies become its members with their code unchanged, the constructor `0x3171a0` builds it, and its three callers (`0x30c8e0`, `0x3101c0` and `0x30e720`) name it at their `new` sites. Full check 11161, 0 lost; the physics library 1436/1436; the game still links with the stubs.

## 2026-12-07: 11161 functions match

```
matched 11161 of 11326 game functions (2484769 of 2786206 bytes, 89.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 553 (#1940): no new matches.

## 2026-12-07: 11162 functions match

```
matched 11162 of 11326 game functions (2488546 of 2786206 bytes, 89.32%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 552 (#1939): no new matches.

## 2026-12-07: 11162 functions match

```
matched 11162 of 11326 game functions (2488546 of 2786206 bytes, 89.32%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 551 (#1938): no new matches.

## 2026-12-07: 11162 functions match

```
matched 11162 of 11326 game functions (2488546 of 2786206 bytes, 89.32%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1936: - #1936 (coldspear): game build, `g_impact_matching_normal_cosine` is computed at start-up as retail's initialiser at `0x378170` does (the cosine of its 45.0 literal, so the image holds 0 as retail's does; the check build keeps the static value, because the start-up code moves layout-sensitive functions there), and `g_hs_running_thread_index` starts at zero as in retail's image (every use writes it before any read). Definitions only. Full check 11162, 0 lost; the game still links with the stubs.

## 2026-12-07: 11162 functions match

```
matched 11162 of 11326 game functions (2488546 of 2786206 bytes, 89.32%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 550 (#1935): no new matches.

## 2026-12-07: 11162 functions match

```
matched 11162 of 11326 game functions (2488546 of 2786206 bytes, 89.32%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 548 (#1933): `0x3dfe0` and `0xc2d00` match.

## 2026-12-07: 11160 functions match

```
matched 11160 of 11326 game functions (2486691 of 2786206 bytes, 89.25%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1932: - #1932 (coldspear): game build, the last four behaviour slot handlers (`g_actor_behavior_swarm_scatter`, `g_actor_behavior_swarm_attack`, `g_actor_behavior_swarm_hold_distance` and `g_actor_behavior_provoke_ally`) now start with mask 0 and copy it at start-up from a constant defined at its retail address with retail's value (`0x7f8` three times, `0x402`), as retail's initialisers at `0x378580` to `0x3785c0` do. Definitions only. Full check 11160, 0 lost; the game still links with the stubs.

## 2026-12-07: 11160 functions match

```
matched 11160 of 11326 game functions (2486691 of 2786206 bytes, 89.25%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 547 (#1931): `0x23a6f0` match.

## 2026-12-07: 11159 functions match

```
matched 11159 of 11326 game functions (2485804 of 2786206 bytes, 89.22%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1929: - #1929 (coldspear): game build, the behaviour slot handlers' starting values. 41 handlers in 27 files now start with mask 0 and copy it at start-up from a constant defined at its retail address with retail's value, through the existing `c_slot_mask_initializer`, as retail's initialisers at `0x3779a0` to `0x377de0` do. Definitions only. Full check 11159, 0 lost; game build: globals that differ from retail 74 to 29, and it still links with the stubs.

## 2026-12-07: 11159 functions match

```
matched 11159 of 11326 game functions (2485804 of 2786206 bytes, 89.22%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 546 (#1928): `0x24e9c7` match.

## 2026-12-07: 11158 functions match

```
matched 11158 of 11326 game functions (2485061 of 2786206 bytes, 89.19%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 545 (#1926): no new matches.

## 2026-12-07: 11158 functions match

```
matched 11158 of 11326 game functions (2485061 of 2786206 bytes, 89.19%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1924: - #1924 (NiceLikeTryce): under the game build, g_object_widget_dispose_table now names the +0x14 column of the widget type table g_object_widget_type_table (three 0x38-byte rows, defined in src/object_widgets.cpp), the way retail lays it out, so the game build keeps one table instead of a second copy that ran past its end into the next global. The duplicate null callback and the game-build-only fields and forward declarations in src/object_lifecycle.cpp are removed. Full check 12627, 0 lost; the matched build is unchanged.

## 2026-12-07: 11158 functions match

```
matched 11158 of 11326 game functions (2485061 of 2786206 bytes, 89.19%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 541 (#1925): no new matches.

## 2026-12-07: 11158 functions match

```
matched 11158 of 11326 game functions (2485061 of 2786206 bytes, 89.19%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1923: - @NiceLikeTryce (#1923), comments only: the null callback notes that retail folds it with the two-argument `ret 8` at 0x24dc50 (the same body as the widget null callback), and the 0x4674ac range note says it is g_object_widget_type_table's column at +0x14 and ends at 0x467553. No code changes, 0 lost.

## 2026-12-06: 11158 functions match

```
matched 11158 of 11326 game functions (2485061 of 2786206 bytes, 89.19%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 540 (#1922): `0xcba50` and `0x24cf66` match.

## 2026-12-06: 11157 functions match

```
matched 11157 of 11326 game functions (2483432 of 2786206 bytes, 89.13%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1921: - @NiceLikeTryce (#1921), game build: under GAME_BUILD only, the callback table at 0x4674ac takes retail's callback addresses, and the actor table at 0x47e548 ends with retail's child-slot handler, count 26 and a new 26-row table at 0x46f848 (every row checked against retail). The game links with stubs, the 17 unresolved symbols without stubs are unchanged, globals that differ from retail 78 -> 76, and the matching build is untouched.

## 2026-12-06: 11157 functions match

```
matched 11157 of 11326 game functions (2483432 of 2786206 bytes, 89.13%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 539 (#1920): `0x226ce0` match.

## 2026-12-06: 11156 functions match

```
matched 11156 of 11326 game functions (2482760 of 2786206 bytes, 89.11%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 538 (#1919): `0xc7750` match.

## 2026-12-06: 11155 functions match

```
matched 11155 of 11326 game functions (2482533 of 2786206 bytes, 89.10%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1917: - @NiceLikeTryce (#1917), game build: under GAME_BUILD only, a static initializer constructs the cache file table at 0x557c90 with 0x2135c0, as retail's static initializer at 0x377f00 does. 0x2135c0 is now in the game image (unreachable functions 104 -> 103); the game links with stubs, the 17 unresolved symbols without stubs are unchanged, and the matching build is untouched (0 lost).

## 2026-12-06: 11155 functions match

```
matched 11155 of 11326 game functions (2482533 of 2786206 bytes, 89.10%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 537 (#1916): `0x29ab90` match.

## 2026-12-06: 11154 functions match

```
matched 11154 of 11326 game functions (2480670 of 2786206 bytes, 89.03%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 536 (#1915): no new matches.

## 2026-12-06: 11154 functions match

```
matched 11154 of 11326 game functions (2480670 of 2786206 bytes, 89.03%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 535 (#1914): `0xffc60` and `0x227af0` match.

## 2026-12-06: 11152 functions match

```
matched 11152 of 11326 game functions (2478231 of 2786206 bytes, 88.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1912: game build: `g_physlib_solver_jacobian_count_label` now takes retail's 16 bytes (the next table starts at `0x415404`). The checker build scores the same, no new matches.

## 2026-12-06: 11152 functions match

```
matched 11152 of 11326 game functions (2478231 of 2786206 bytes, 88.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 534 (#1911): no new matches.

## 2026-12-06: 11152 functions match

```
matched 11152 of 11326 game functions (2478231 of 2786206 bytes, 88.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1906, @NiceLikeTryce's #1907, @coldspear's #1909: game build: `0x4153f4` now holds its retail text (#1906); the standalone game build writes the real vtable pointers for the two tables in `0x81f80` by placement construction (#1907); the five the physics library service records join the registration list at startup the way retail initialisers do (#1909). The checker build scores the same, no new matches.

## 2026-12-06: 11152 functions match

```
matched 11152 of 11326 game functions (2478231 of 2786206 bytes, 88.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- Machine 3's batch 533 (#1910): `0xc2d00`, `0x1103a0` and `0x110ab0` match.

## 2026-12-06: 11149 functions match

```
matched 11149 of 11326 game functions (2474125 of 2786206 bytes, 88.80%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 532 (#1908): `0x158140` match.

## 2026-12-06: 11150 functions match

```
matched 11150 of 11326 game functions (2476651 of 2786206 bytes, 88.89%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 531 (#1905): `0x24cf66` match.

## 2026-12-06: 11149 functions match

```
matched 11149 of 11326 game functions (2474762 of 2786206 bytes, 88.82%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 529 (#1903): no new matches.

## 2026-12-06: 11149 functions match

```
matched 11149 of 11326 game functions (2474762 of 2786206 bytes, 88.82%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 526 (#1902): `0x151aa0` match.

## 2026-12-06: 11148 functions match

```
matched 11148 of 11326 game functions (2474552 of 2786206 bytes, 88.81%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 525 (#1901): no new matches.

## 2026-12-06: 11148 functions match

```
matched 11148 of 11326 game functions (2474552 of 2786206 bytes, 88.81%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 524 (#1900): `0xf8200` and `0x2284c0` match.

## 2026-12-06: 11146 functions match

```
matched 11146 of 11326 game functions (2473024 of 2786206 bytes, 88.76%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 523 (#1899): `0xef070` match.

## 2026-12-06: 11145 functions match

```
matched 11145 of 11326 game functions (2471880 of 2786206 bytes, 88.72%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 522 (#1898): `0x42cf0` match.

## 2026-12-06: 11144 functions match

```
matched 11144 of 11326 game functions (2469284 of 2786206 bytes, 88.63%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 521 (#1897): no new matches.

## 2026-12-06: 11144 functions match

```
matched 11144 of 11326 game functions (2469284 of 2786206 bytes, 88.63%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 520 (#1896): `0x44e90` and `0x178c80` match.

## 2026-12-06: 11143 functions match

```
matched 11143 of 11326 game functions (2468879 of 2786206 bytes, 88.61%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 519 (#1895): no new matches.

## 2026-12-06: 11143 functions match

```
matched 11143 of 11326 game functions (2468879 of 2786206 bytes, 88.61%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 518 (#1894): no new matches.

## 2026-12-06: 11143 functions match

```
matched 11143 of 11326 game functions (2468879 of 2786206 bytes, 88.61%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 517 (#1893): no new matches.

## 2026-12-06: 11143 functions match

```
matched 11143 of 11326 game functions (2468879 of 2786206 bytes, 88.61%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1890: Notes on `0xf2360` and a corrected note line on `0xd4080` (comment lines only, unchanged code); no new matches. This closes their matching row. Landing review: the one flag is a known false positive (a local variable name already used on main).

## 2026-12-06: 11143 functions match

```
matched 11143 of 11326 game functions (2468879 of 2786206 bytes, 88.61%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 516 (#1892): `0x24cf66` match.

## 2026-12-06: 11142 functions match

```
matched 11142 of 11326 game functions (2466990 of 2786206 bytes, 88.54%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 515 (#1891): `0x1aab50` match.

## 2026-12-06: 11141 functions match

```
matched 11141 of 11326 game functions (2465086 of 2786206 bytes, 88.47%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1886, #1888, #1889: `0x14f820` 693 → 686 and `0x1d24a0` 642 → 636, with notes on fourteen more functions (`0x259430` stays at 399, its reorders kept as leads); no new matches. Landing review: the one flag is a known false positive (a local variable name already used on main).

## 2026-12-05: 11141 functions match

```
matched 11141 of 11326 game functions (2465086 of 2786206 bytes, 88.47%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 514 (#1887): no new matches.

## 2026-12-05: 11141 functions match

```
matched 11141 of 11326 game functions (2465086 of 2786206 bytes, 88.47%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1884: `0x29bab0` 462 → 456, with notes on `0x16a8e0` and `0x1f6090`; no new matches. Landing review: the one flag is a known false positive (a local variable name already used on main).

## 2026-12-05: 11141 functions match

```
matched 11141 of 11326 game functions (2465086 of 2786206 bytes, 88.47%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 513 (#1885): `0x2ca284` match.

## 2026-12-05: 11140 functions match

```
matched 11140 of 11326 game functions (2464501 of 2786206 bytes, 88.45%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 512 (#1883): `0x55e10` and `0x102100` match.

## 2026-12-05: 11138 functions match

```
matched 11138 of 11326 game functions (2463306 of 2786206 bytes, 88.41%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1882: `0x12ce00` 193 → 188 (the priority as one if/else chain with no dead initializer), `0x239e50` 119 → 111 (retail's declaration and statement order in the `== 2` block) and `0x1f1460` 235 → 232 (the rotation dot through the file's `dot3f`, the rows written i, j, k); no new matches. Landing review: the one flag is a known false positive (a local variable name already used on main).

## 2026-12-05: 11138 functions match

```
matched 11138 of 11326 game functions (2463306 of 2786206 bytes, 88.41%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 511 (#1881): no new matches.

## 2026-12-05: 11138 functions match

```
matched 11138 of 11326 game functions (2463306 of 2786206 bytes, 88.41%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 510 (#1880): `0x21bd00` and `0x299460` match.

## 2026-12-05: 11136 functions match

```
matched 11136 of 11326 game functions (2459648 of 2786206 bytes, 88.28%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1879: `0x213970` 33 → 7 (the write block without a goto: the write sets its own success flag and the close runs under it; same behaviour) and `0xbd090` 20 → 18 (the no-model arm's parent defaults set in an `else` of the parent test, now the same length as retail); a note on `0x217c40`, no new matches. Landing review: the one flag is a known false positive (a local variable name already used on main).

## 2026-12-05: 11136 functions match

```
matched 11136 of 11326 game functions (2459648 of 2786206 bytes, 88.28%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 509 (#1878): `0x170630` match.

## 2026-12-05: 11135 functions match

```
matched 11135 of 11326 game functions (2458253 of 2786206 bytes, 88.23%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 508 (#1877): `0x134390` match.

## 2026-12-05: 11134 functions match

```
matched 11134 of 11326 game functions (2456896 of 2786206 bytes, 88.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1876: `0x298370` behaviour fix (the 0x11cc90 call now passes the forward copy first and the aiming copy second, as retail does; same score) and `0x17dd80` 387 → 381 (the angle test calls 0x17d900 before loading the radius term); notes on five neighbours, no new matches.

## 2026-12-05: 11134 functions match

```
matched 11134 of 11326 game functions (2456896 of 2786206 bytes, 88.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1874: `0x23a6f0` 129 → 42 (the `!negative` arm copies the points before the count is set, and the fraction is an if/else with no dead initialiser) and `0x2922b0` 265 → 219; scores only, no new matches.

## 2026-12-05: 11134 functions match

```
matched 11134 of 11326 game functions (2456896 of 2786206 bytes, 88.18%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 506 (#1875): `0x41640` match.

## 2026-12-05: 11134 functions match

```
matched 11134 of 11326 game functions (2457959 of 2786206 bytes, 88.22%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 505 (#1873): no new matches.

## 2026-12-05: 11134 functions match

```
matched 11134 of 11326 game functions (2457959 of 2786206 bytes, 88.22%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 504 (#1872): `0x1e2a90` and `0x24cf66` match.

## 2026-12-05: 11132 functions match

```
matched 11132 of 11326 game functions (2454854 of 2786206 bytes, 88.11%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @ultragi-st's #1870: `0x289e0` matches (1686 B): the filter transition state's two flags are typed `bool`, and its stub, the last one in its stubs file, is removed.

## 2026-12-05: 11131 functions match

```
matched 11131 of 11326 game functions (2453168 of 2786206 bytes, 88.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1871: for the game build only, `0x195a40` built from its draft in place of its stub (the check build is unchanged; the function stays unmatched).

## 2026-12-05: 11131 functions match

```
matched 11131 of 11326 game functions (2453168 of 2786206 bytes, 88.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 503 (#1869): no new matches.

## 2026-12-05: 11131 functions match

```
matched 11131 of 11326 game functions (2453168 of 2786206 bytes, 88.05%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, `0x41640` lost (a layout flipper whose match comes and goes; its source is unchanged; accepted):
- @coldspear's #1866, @ultragi-st's #1867: 0x8d9f0 matched (#1867, ultragi-st), with 0x662f0 and 0xb2cc0 moved into the file of their callers, the parameter orders of 0x75970 and 0x59ad0 aligned with retail, and the network search globals as one structure (its fields at +0x08 and +0x10 renamed); and, for the game build only, the results object at 0x510cb0 bound as one global with a typed layout (#1866, coldspear).

## 2026-12-05: 11131 functions match

```
matched 11131 of 11326 game functions (2453102 of 2786206 bytes, 88.04%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 502 (#1868): no new matches.

## 2026-12-05: 11131 functions match

```
matched 11131 of 11326 game functions (2453102 of 2786206 bytes, 88.04%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 501 (#1865): `0x41640` and `0x56220` match.

## 2026-12-05: 11129 functions match

```
matched 11129 of 11326 game functions (2451929 of 2786206 bytes, 88.00%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1863: Game build, the object type definitions (#1863, coldspear): the 17 object type definitions at retail's full size, with their callback and type lists filled from retail (all 17 are retail's in every slot), the creature definition view at 0x468568 as type table entry 12, and an empty three-argument stub for one callback slot. Definitions only; no function body changes and no new matches.

## 2026-12-05: 11129 functions match

```
matched 11129 of 11326 game functions (2451929 of 2786206 bytes, 88.00%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 500 (#1864): `0x41490` match.

## 2026-12-05: 11128 functions match

```
matched 11128 of 11326 game functions (2451503 of 2786206 bytes, 87.99%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1861, #1862: Game build, the missing roots: the item type definition at retail's full size, with its function and type tables filled from retail (#1861: game build 46 -> 41 missing), and the allocator overrides (`0x12280`, `0x122c0`) declared only outside the game build, so the game build links its own definitions (#1862: 46 -> 43). No new matches; nothing lost.

## 2026-12-05: 11128 functions match

```
matched 11128 of 11326 game functions (2451503 of 2786206 bytes, 87.99%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, `0x41640` and `0x24cf66` lost (the two layout flippers; neither source changes; accepted):
- @coldspear's #1860: UI lists phase 3, step 5: the pure calls. Where retail's tables hold the pure-call stub, the first declaring class's virtual becomes `= 0`; 0x2312b4 moves to its real screen class with its code unchanged; ten constructor markers get `abstract`. UI slot compare 24 -> 7 differing slots (165 of 168 pairs retail's in every slot); the unmatched 0x22850 goes 177 -> 173. No new matches.

## 2026-12-05: 11130 functions match

```
matched 11130 of 11326 game functions (2454218 of 2786206 bytes, 88.08%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1841: the network lifecycle object at 0x528000 as one global (#1841, coldspear: its constructor builds the link, sessions and simulation world in place; game build 77 to 46 missing), from our full check on r1302. Nothing lost or gained; 0x81780 and every moved function stay matched.

## 2026-12-05: 11130 functions match

```
matched 11130 of 11326 game functions (2454218 of 2786206 bytes, 88.08%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- @coldspear's #1857, @ultragi-st's #1858, @coldspear's #1859: 0x127010 87 to MATCH (#1858, ultragi-st: the decibel sum and two level aliases), the network page heap as a real c_page_heap (#1857, coldspear: game build 90 to 86 missing) and UI lists phase 3 step 4 (#1859, coldspear: 33 to 24 differing slots, 88 to 81 missing), from our joint full check on r1300. Nothing lost; the layout flipper 0x24cf66 matches again on this build (its source is unchanged), and every moved function stays matched.

## 2026-12-05: 11128 functions match

```
matched 11128 of 11326 game functions (2451651 of 2786206 bytes, 87.99%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, `0x24cf66` lost (a layout flipper whose source is unchanged; accepted):
- @coldspear's #1832: UI lists phase 3, step 3: the get_load_proc slot moves onto its real class in ten screens' tables, and two markers move off stand-ins and still match (0x232d48, 0x232d4e). UI slot compare 43 -> 33 differing slots; game build 90 -> 88 missing. 0x185be0 stays matched. No new matches.

## 2026-12-05: 11129 functions match

```
matched 11129 of 11326 game functions (2453540 of 2786206 bytes, 88.06%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @ultragi-st's #1851, #1852, #1853, #1854: 0x1ec690 313 to 110 (#1851), 0x1fc7e0 1696 to 1547 (#1852), 0x1d96d0 976 to 885 (#1853) and 0x206090 1327 to 1319 (#1854, which shares the query result struct), from our joint full check on r1298. Nothing lost; the layout flipper 0x24cf66 matches again on this build (its source is unchanged), and #1853's local rename to damage_owner was reviewed.

## 2026-12-05: 11128 functions match

```
matched 11128 of 11326 game functions (2451651 of 2786206 bytes, 87.99%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 499 (#1856): `0x29b00` and `0x41640` match.

## 2026-12-05: 11127 functions match

```
matched 11127 of 11326 game functions (2450692 of 2786206 bytes, 87.96%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 498 (#1855): `0x143600` match.

## 2026-12-05: 11126 functions match

```
matched 11126 of 11326 game functions (2439919 of 2786206 bytes, 87.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @ultragi-st's #1850: 0x10c880 closer, 23 to 18: the other item's impact definition is read through a typed pointer before the kind comparison; same behaviour, nothing lost.

## 2026-12-05: 11126 functions match

```
matched 11126 of 11326 game functions (2439919 of 2786206 bytes, 87.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @ultragi-st's #1849: 0x2284c0 closer, 50 to 6 at retail's size: in the second-material branch the two material stores take retail's order; same behaviour, nothing lost.

## 2026-12-05: 11126 functions match

```
matched 11126 of 11326 game functions (2439919 of 2786206 bytes, 87.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1847: 0x508d0 closer, 761 to 736 at retail's size (3578 bytes): declaration order, the two flag stores as one chained assignment, and the colour-curve test through a bool; same behaviour, nothing lost.

## 2026-12-05: 11126 functions match

```
matched 11126 of 11326 game functions (2439919 of 2786206 bytes, 87.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 493 (#1846): `0x2393ae` and `0x24cf66` match.

## 2026-12-05: 11124 functions match

```
matched 11124 of 11326 game functions (2437598 of 2786206 bytes, 87.49%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1845: Game build: g_sound_source_default_gain defined under GAME_BUILD as retail's 0 (verified at 0x444ae0), with the stub copy kept for the check build only; count even, nothing lost.

## 2026-12-05: 11124 functions match

```
matched 11124 of 11326 game functions (2437598 of 2786206 bytes, 87.49%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, one known layout flipper lost: 0x24cf66 (its source unchanged) goes from matched to 2:
- @andrewnakas's #1817: 0x10cf80 closer, 190 to 18 at retail's exact size (1361 bytes; the first difference moves from byte 54 to byte 586); slickwarren released it from #1791 so this could land.

## 2026-12-05: 11125 functions match

```
matched 11125 of 11326 game functions (2439487 of 2786206 bytes, 87.56%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Roasted-Codes's #1844: Game build: the listener interface's second slot takes its one pointer argument, so slot 2 of the table at 0x45a78c folds to retail's shared empty body 0x72c70 (0x412274); count even, nothing lost.

## 2026-12-05: 11125 functions match

```
matched 11125 of 11326 game functions (2439487 of 2786206 bytes, 87.56%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1837: Game build (NiceLikeTryce): c_game_state_allocator moves into its header and 0x124750 builds it in place on g_game_state_allocator, so the game build gets the real table at 0x453498 in place of a zeroed placeholder; 0x124750, 0x124700 and 0x72c70 stay matched, count even, nothing lost.

## 2026-12-05: 11125 functions match

```
matched 11125 of 11326 game functions (2439487 of 2786206 bytes, 87.56%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 492 (#1843): `0x24cf66` match.

## 2026-12-05: 11124 functions match

```
matched 11124 of 11326 game functions (2437598 of 2786206 bytes, 87.49%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #1839: 0x36580 matched (andrewnakas): the height-span block written with the idiom ultragi-st found in #1827 (short width and height, the 20 shader constants brace-initialised), and the pixel shader bound in place, as retail expands it here; nothing else moves.

## 2026-12-05: 11123 functions match

```
matched 11123 of 11326 game functions (2436835 of 2786206 bytes, 87.46%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1838: HaloScript external globals table (game build): the 1,053 entries at 0x47137c and the pointer table g_hs_builtin_global_lookup_table from retail, in place of the one-entry placeholder; every matched function in both files stays matched.

## 2026-12-05: 11123 functions match

```
matched 11123 of 11326 game functions (2436835 of 2786206 bytes, 87.46%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 491 (#1840): `0x516d0` and `0x298d90` match.

## 2026-12-05: 11121 functions match

```
matched 11121 of 11326 game functions (2432719 of 2786206 bytes, 87.31%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @ultragi-st's #1835: 0xfc330 12 -> 4 (retail declaration and store orders); not a match yet, its score note updated.

## 2026-12-05: 11121 functions match

```
matched 11121 of 11326 game functions (2432719 of 2786206 bytes, 87.31%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 490 (#1836): `0x25f290` match.

## 2026-12-05: 11120 functions match

```
matched 11120 of 11326 game functions (2431413 of 2786206 bytes, 87.27%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

4 new matches, `0x41640` lost (a layout flipper whose match comes and goes; its source is unchanged; accepted):
- @ultragi-st's #1827, @NiceLikeTryce's #1764, @ultragi-st's #1828, @ultragi-st's #1830, @NiceLikeTryce's #1831, @NiceLikeTryce's #1833, @NiceLikeTryce's #1665: 0x1eb00 and 0x40890 matched (short width/height locals), 0x2902b0 matched (per-case request locations, callee parameter orders aligned) and 0xd9110 matched (x87 rounding helper and flag setters); the HaloScript enum name tables are filled in for the game build; 0x508d0 776 -> 750; 0x4ebd0 uses the fast shader-constant setter, as retail does; and a tools check, with tests, for direct graphics calls in matched functions.

## 2026-12-04: 11117 functions match

```
matched 11117 of 11326 game functions (2428095 of 2786206 bytes, 87.15%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 489 (#1834): `0x2c9a73` match.

## 2026-12-04: 11117 functions match

```
matched 11117 of 11326 game functions (2429903 of 2786206 bytes, 87.21%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- @ultragi-st's #1825, @coldspear's #1826: 0x2e540 matched (the four corners are floored with `floorf`), and UI lists phase 3, step 2 (seven table slots get their own copy of the folded host body; UI slot compare 50 -> 43 differing slots). The layout flippers `0x41640` and `0x24cf66` match again, their source unchanged. Nothing lost.

## 2026-12-04: 11114 functions match

```
matched 11114 of 11326 game functions (2426015 of 2786206 bytes, 87.07%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #1824: 0x1fc7e0 1748 -> 1696 (the aim offset step and the minimum-range direction go through the shared `vector3f_add` and `vector3d_from_points3d`; same arithmetic). No new matches; nothing lost.

## 2026-12-04: 11114 functions match

```
matched 11114 of 11326 game functions (2426015 of 2786206 bytes, 87.07%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, `0x24cf66` lost (a layout flipper whose source is unchanged; accepted):
- @coldspear's #1823: UI lists phase 3, step 1: the lists' folded item bodies, return-4 counts and two return-true slots move onto their own classes (UI slot compare 92 -> 50 differing slots; game build 92 -> 91 missing). No new matches.

## 2026-12-04: 11115 functions match

```
matched 11115 of 11326 game functions (2427904 of 2786206 bytes, 87.14%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #1822: 0x4f7e0 325 -> 317 (the first loop normalizes its direction through the shared `normalize_inline`). No new matches; nothing lost.

## 2026-12-04: 11115 functions match

```
matched 11115 of 11326 game functions (2427904 of 2786206 bytes, 87.14%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1704, @coldspear's #1820: 0x508d0 809 -> 776 (distance through `distance3d`, effect tag read once), and UI lists phase 2b (the lists' shared item slots move onto their own classes). No new matches; nothing lost.

## 2026-12-04: 11115 functions match

```
matched 11115 of 11326 game functions (2427904 of 2786206 bytes, 87.14%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #1814, #1819: `0x2902b0` builds in every configuration again (it was a stub outside the game build), and `0x2fd90` computes its right and backward vectors through `cross3f` and `vector3f_negate_inline` (score 206 -> 122 in our full check). No new matches; nothing lost.

## 2026-12-04: 11115 functions match

```
matched 11115 of 11326 game functions (2427904 of 2786206 bytes, 87.14%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 487 (#1821): `0x2b9060` match.

## 2026-12-04: 11114 functions match

```
matched 11114 of 11326 game functions (2426367 of 2786206 bytes, 87.08%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1809: UI lists phase 2a: c_ui_item_list's eight slots move from c_widget with the same code; every matched function stays matched.

## 2026-12-04: 11114 functions match

```
matched 11114 of 11326 game functions (2426367 of 2786206 bytes, 87.08%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 486 (#1818): `0x75fc0` and `0x172ee0` match.

## 2026-12-04: 11112 functions match

```
matched 11112 of 11326 game functions (2424564 of 2786206 bytes, 87.02%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 485 (#1815): `0x41040` match.

## 2026-12-04: 11111 functions match

```
matched 11111 of 11326 game functions (2423475 of 2786206 bytes, 86.98%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 484 (#1813): `0x24cf66` match.

## 2026-12-04: 11110 functions match

```
matched 11110 of 11326 game functions (2421586 of 2786206 bytes, 86.91%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, `0x24cf66` lost (a layout flipper whose source is unchanged; accepted):
- @andrewnakas's #1801, #1806: `0xb8540` match: the build script lists call-cycle entry functions first (ENTRY_FIRST), and the debug-size sum in 0x1c4590 goes through `fixed_memory_debug_size`, so 0x1c4590 matches at every layout phase.

## 2026-12-04: 11110 functions match

```
matched 11110 of 11326 game functions (2423286 of 2786206 bytes, 86.97%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 483 (#1812): `0x279410` match.

## 2026-12-04: 11109 functions match

```
matched 11109 of 11326 game functions (2422686 of 2786206 bytes, 86.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 481 (#1810): `0x24a691` match.

## 2026-12-04: 11108 functions match

```
matched 11108 of 11326 game functions (2422476 of 2786206 bytes, 86.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- Machine 3's batch 480 (#1808): no new matches.

## 2026-12-04: 11108 functions match

```
matched 11108 of 11326 game functions (2422476 of 2786206 bytes, 86.95%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #1804, @NiceLikeTryce's #1755: a shared render handle-validity helper for the render memory functions, and retail's input counter-bit table for the game build; the layout-sensitive 0x24cf66 matches again with its source unchanged.

## 2026-12-04: 11107 functions match

```
matched 11107 of 11326 game functions (2420587 of 2786206 bytes, 86.88%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- Machine 3's batch 478 (#1805): `0x83610`, `0x224db0` and `0x296e60` match.

## 2026-12-04: 11104 functions match

```
matched 11104 of 11326 game functions (2417558 of 2786206 bytes, 86.77%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @coldspear's #1779, @NiceLikeTryce's #1780, @NiceLikeTryce's #1773, @NiceLikeTryce's #1776, @NiceLikeTryce's #1777, @NiceLikeTryce's #1763, @coldspear's #1802, @andrewnakas's #1803: retail tables and starting values for the game build, the GAME_BUILD switch for six drafts, and a timed-effect type cleanup; no new match.

## 2026-12-04: 11104 functions match

```
matched 11104 of 11326 game functions (2417558 of 2786206 bytes, 86.77%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 477 (#1800): `0x19e1c0` match.

## 2026-12-04: 11103 functions match

```
matched 11103 of 11326 game functions (2416115 of 2786206 bytes, 86.72%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #1797: closer scores and notes, no new match.

## 2026-12-04: 11103 functions match

```
matched 11103 of 11326 game functions (2416115 of 2786206 bytes, 86.72%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, losing only the layout flipper `0x24cf66`, an accepted loss:
- @andrewnakas's #1796: `0x1fc7e0` enabled in place of its stub (not yet a match); the layout flipper `0x24cf66` drops out (accepted).

## 2026-12-04: 11104 functions match

```
matched 11104 of 11326 game functions (2418004 of 2786206 bytes, 86.78%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 474 (#1795): `0x1af160` match.

## 2026-12-04: 11103 functions match

```
matched 11103 of 11326 game functions (2417030 of 2786206 bytes, 86.75%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Roasted-Codes's #1794: closer scores and notes, no new match.

## 2026-12-04: 11103 functions match

```
matched 11103 of 11326 game functions (2417030 of 2786206 bytes, 86.75%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 473 (#1793): `0x114b60` match.

## 2026-12-04: 11102 functions match

```
matched 11102 of 11326 game functions (2416784 of 2786206 bytes, 86.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Roasted-Codes's #1792: closer scores and notes, no new match.

## 2026-12-04: 11102 functions match

```
matched 11102 of 11326 game functions (2416784 of 2786206 bytes, 86.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Roasted-Codes's #1790: closer scores and notes, no new match.

## 2026-12-03: 11102 functions match

```
matched 11102 of 11326 game functions (2416784 of 2786206 bytes, 86.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 472 (#1789): `0x10d710` and `0x24cf66` match.

## 2026-12-03: 11101 functions match

```
matched 11101 of 11326 game functions (2414873 of 2786206 bytes, 86.67%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, 0x24cf66 lost (a layout-sensitive function whose loss the maintainer accepted on 12-03):
- @Roasted-Codes's #1787: closer scores and notes, no new match.

## 2026-12-03: 11102 functions match

```
matched 11102 of 11326 game functions (2416762 of 2786206 bytes, 86.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #1786: closer scores and notes, no new match.

## 2026-12-03: 11102 functions match

```
matched 11102 of 11326 game functions (2416762 of 2786206 bytes, 86.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @Roasted-Codes's #1785: retail's trivial bodies in six slots of tables 0x450cd0, 0x450cf4 and 0x450d40 for the game build, no new match.

## 2026-12-03: 11102 functions match

```
matched 11102 of 11326 game functions (2416762 of 2786206 bytes, 86.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #1783: 0x4c690 187 -> 171 here (0x3e420 takes the object index first and still matches), no new match.

## 2026-12-03: 11102 functions match

```
matched 11102 of 11326 game functions (2416762 of 2786206 bytes, 86.74%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- Machine 3's batch 470 (#1784): `0x1161f0`, `0x24cf66` and `0x270d90` match.

## 2026-12-03: 11099 functions match

```
matched 11099 of 11326 game functions (2412117 of 2786206 bytes, 86.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #1782: `0x12a50` score note now carries the full check's numbers, no new match.

## 2026-12-03: 11099 functions match

```
matched 11099 of 11326 game functions (2412117 of 2786206 bytes, 86.57%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, with `0x24cf66` off (layout only, its source unchanged; an accepted loss):
- @andrewnakas's #1781: `0x12a50` 179 -> 134 through the shared `depth_value_store`, no new match.

## 2026-12-03: 11100 functions match

```
matched 11100 of 11326 game functions (2414006 of 2786206 bytes, 86.64%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- @Roasted-Codes's #1778: game build: the tables `0x450cf4` and `0x450cd0` hold retail's members (`0x98120` in slot 0, and `0x97ab0`, `0x97d80`, `0x97f00` and `0x97f30` in slots 4 to 7) on one class instead of three views of it.

## 2026-12-03: 11098 functions match

```
matched 11098 of 11326 game functions (2411291 of 2786206 bytes, 86.54%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, 1 lost (`0x41640`, the link-order coin flip already accepted: score 4, its own source unchanged):
- @coldspear's #1774, @NiceLikeTryce's #1775: game build: `g_color_rgb_white` points at retail's white colour constant, and the data allocator pointers `g_memory_virtual_allocator` and `g_memory_noop_allocator` and the memory source `g_ui_physical_memory_source` hold retail's objects.

## 2026-12-03: 11098 functions match

```
matched 11098 of 11326 game functions (2411535 of 2786206 bytes, 86.55%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, 1 lost (`0x24cf66`, a layout flipper already accepted):
- @coldspear's #1770, #1771, #1772: game engines: the engine pointers and `g_game_engine_table`'s starting values as retail's start-up fills them, the markers table's slots 15 and 17 on its class, and the session manager's two searches on their classes; tables `0x459d18`, `0x450b44` and `0x450b68` now hold retail's functions in every slot.

## 2026-12-03: 11098 functions match

```
matched 11098 of 11326 game functions (2412598 of 2786206 bytes, 86.59%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, 1 lost (`0x41640`, a layout coin flip already accepted; its source is unchanged):
- @coldspear's #1768, @NiceLikeTryce's #1769: game-build data: the three vehicle pointers at `0x468774`, `0x468778` and `0x4687b8` now hold retail's constants, and nine colour constants in `0x4409e0`-`0x440a90` get one home, with 14 colour pointers set to them as retail has them.

## 2026-12-03: 11099 functions match

```
matched 11099 of 11326 game functions (2413424 of 2786206 bytes, 86.62%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1767: game-build data: the game variants request table at `0x46dd64` (the hopper file name, its version and the two matched callbacks), which `g_matchmaking_hopper_request` now points at as retail does. No match changes.

## 2026-12-03: 11099 functions match

```
matched 11099 of 11326 game functions (2413424 of 2786206 bytes, 86.62%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @coldspear's #1761, @Roasted-Codes's #1758, @NiceLikeTryce's #1752: game-build data (the actor behavior handler table with all 115 of retail's handlers, real network stream classes behind the vtables at `0x450db8` and `0x450dd8`, and the derived game engines' functions moved onto their own engine classes). The three held changes were measured together: nothing is lost, and the layout coin flip `0x41640` matches again.

## 2026-12-03: 11098 functions match

```
matched 11098 of 11326 game functions (2412598 of 2786206 bytes, 86.59%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, 1 lost (`0x41640`, a layout coin flip already accepted; its source is unchanged):
- @NiceLikeTryce's #1744, @NiceLikeTryce's #1753, @coldspear's #1754, @andrewnakas's #1756, @NiceLikeTryce's #1759: game-build data (the particle interface instances, sound class names and damage event handler, the engine objects in retail's slot order, and seven scalar and string globals) and `0x2e540` closer (213 to 3). The layout flipper `0x24cf66` matches again, and `0x41640` flips off (accepted).

## 2026-12-03: 11098 functions match

```
matched 11098 of 11326 game functions (2411535 of 2786206 bytes, 86.55%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 469 (#1765): `0x41640` match.

## 2026-12-03: 11099 functions match

```
matched 11099 of 11326 game functions (2413180 of 2786206 bytes, 86.61%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 468 (#1760): `0x10ff40` match.

## 2026-12-03: 11098 functions match

```
matched 11098 of 11326 game functions (2412512 of 2786206 bytes, 86.59%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @NiceLikeTryce's #1727, @coldspear's #1750, @andrewnakas's #1719: the full HaloScript dispatch table (#1727), every registry table as retail has it (#1750), and one shared axis-angle rotation builder for `0x22850` and `0x171d90` (#1719: 195 -> 173 and 325 -> 287); the layout-sensitive `0x24cf66` matches again.

## 2026-12-03: 11097 functions match

```
matched 11097 of 11326 game functions (2410623 of 2786206 bytes, 86.52%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

5 new matches, none lost:
- Machine 3's batch 464 (#1751): `0xe4d90`, `0x112e20`, `0x18d730`, `0x18dc90` and `0x209d50` match.

## 2026-12-03: 11093 functions match

```
matched 11093 of 11326 game functions (2407132 of 2786206 bytes, 86.39%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, 0x24cf66 lost (a layout-sensitive function whose loss the maintainer accepted on 12-03):
- @coldspear's #1743, @NiceLikeTryce's #1745, @NiceLikeTryce's #1725, @coldspear's #1741, @andrewnakas's #1742, @coldspear's #1748, @coldspear's #1749: `0x41640` and `0x54590` match.

## 2026-12-03: 11092 functions match

```
matched 11092 of 11326 game functions (2407613 of 2786206 bytes, 86.41%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1739: closer scores and notes, no new match.

## 2026-12-03: 11092 functions match

```
matched 11092 of 11326 game functions (2407613 of 2786206 bytes, 86.41%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 460 (#1738): `0x1e370` match.

## 2026-12-03: 11091 functions match

```
matched 11091 of 11326 game functions (2407254 of 2786206 bytes, 86.40%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 459 (#1737): `0x2a8d0` match.

## 2026-12-03: 11090 functions match

```
matched 11090 of 11326 game functions (2405525 of 2786206 bytes, 86.34%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 458 (#1736): `0x13450` match.

## 2026-12-03: 11089 functions match

```
matched 11089 of 11326 game functions (2405051 of 2786206 bytes, 86.32%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 456 (#1734): `0x6d4c0` match.

## 2026-12-03: 11088 functions match

```
matched 11088 of 11326 game functions (2403559 of 2786206 bytes, 86.27%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 453 (#1733): `0x247950` match.

## 2026-12-03: 11087 functions match

```
matched 11087 of 11326 game functions (2401907 of 2786206 bytes, 86.21%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 451 (#1731): `0x28580` and `0x3bd00` match.

## 2026-12-03: 11085 functions match

```
matched 11085 of 11326 game functions (2400642 of 2786206 bytes, 86.16%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

3 new matches, none lost:
- Machine 3's batch 450 (#1730): `0x3ca90`, `0x16a440` and `0x2294a0` match.

## 2026-12-03: 11082 functions match

```
matched 11082 of 11326 game functions (2395376 of 2786206 bytes, 85.97%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 449 (#1729): `0xfdfb0` match.

## 2026-12-03: 11081 functions match

```
matched 11081 of 11326 game functions (2389692 of 2786206 bytes, 85.77%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1724, @andrewnakas's #1720: game-build link fixes and a closer 0x52040 (805 to 792); no new match, 0 lost.

## 2026-12-03: 11081 functions match

```
matched 11081 of 11326 game functions (2389692 of 2786206 bytes, 85.77%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 447 (#1726): `0x1d48f0` match.

## 2026-12-02: 11080 functions match

```
matched 11080 of 11326 game functions (2387609 of 2786206 bytes, 85.69%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 445 (#1722): `0x29b2e0` match.

## 2026-12-02: 11079 functions match

```
matched 11079 of 11326 game functions (2385903 of 2786206 bytes, 85.63%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @ultragi-st's #1717: `0x274e70` match.

## 2026-12-02: 11078 functions match

```
matched 11078 of 11326 game functions (2385711 of 2786206 bytes, 85.63%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @ultragi-st's #1705: `0xa9f70` match.

## 2026-12-02: 11077 functions match

```
matched 11077 of 11326 game functions (2384973 of 2786206 bytes, 85.60%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @kirklandsig's #1709, #1710: Docs: a Recompiling page (what finished means, the first whole-game link test, the native port plan) linked from the README. Tools: game_build.py compiles every source with the checker's flags and links them as one program, then reports the sources that fail to compile and the symbols nothing defines; with tests.

## 2026-12-02: 11077 functions match

```
matched 11077 of 11326 game functions (2384973 of 2786206 bytes, 85.60%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @andrewnakas's #1707: closer scores and notes, no new match.

## 2026-12-02: 11077 functions match

```
matched 11077 of 11326 game functions (2384973 of 2786206 bytes, 85.60%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 435 (#1702): `0x263810` match.

## 2026-12-02: 11076 functions match

```
matched 11076 of 11326 game functions (2383665 of 2786206 bytes, 85.55%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #1699: `0x1caa0` match.

## 2026-12-02: 11075 functions match

```
matched 11075 of 11326 game functions (2383545 of 2786206 bytes, 85.55%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #1696: `0x154df0` match.

## 2026-12-02: 11074 functions match

```
matched 11074 of 11326 game functions (2382443 of 2786206 bytes, 85.51%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- Machine 3's batch 432 (#1698): `0x4ebd0` and `0x55990` match.

## 2026-12-02: 11072 functions match

```
matched 11072 of 11326 game functions (2381502 of 2786206 bytes, 85.47%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 427 (#1692): `0x23690` match.

## 2026-12-02: 11071 functions match

```
matched 11071 of 11326 game functions (2379959 of 2786206 bytes, 85.42%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1689: the 0x0c40f0 file built with /Ob1 (0x508d0 834 to 809), no new match.

## 2026-12-02: 11071 functions match

```
matched 11071 of 11326 game functions (2379959 of 2786206 bytes, 85.42%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- Machine 3's batch 425 (#1690): `0x1282d0` match.

## 2026-12-02: 11070 functions match

```
matched 11070 of 11326 game functions (2379401 of 2786206 bytes, 85.40%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

2 new matches, none lost:
- @andrewnakas's #1688: `0x1e4e0` and `0x429a0` match.

## 2026-12-02: 11068 functions match

```
matched 11068 of 11326 game functions (2378782 of 2786206 bytes, 85.38%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1687: closer scores and notes, no new match.

## 2026-12-02: 11068 functions match

```
matched 11068 of 11326 game functions (2378782 of 2786206 bytes, 85.38%)
matched 1436 of 1436 physics library functions (290362 of 290362 bytes, 100.00%)
```

1 new matches, none lost:
- @andrewnakas's #1680: `0x31c940` match.

## 2026-12-02: 11068 functions match

```
matched 11068 of 11326 game functions (2378782 of 2786206 bytes, 85.38%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1686: closer scores and notes, no new match.

## 2026-12-02: 11068 functions match

```
matched 11068 of 11326 game functions (2378782 of 2786206 bytes, 85.38%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 424 (#1685): `0x2ba100` match.

## 2026-12-02: 11067 functions match

```
matched 11067 of 11326 game functions (2378118 of 2786206 bytes, 85.35%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- Machine 3's batch 423 (#1684): `0x27aa0` and `0x10b4d0` match.

## 2026-12-02: 11065 functions match

```
matched 11065 of 11326 game functions (2374444 of 2786206 bytes, 85.22%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @kierzo89's #1681, #1682: closer scores and notes, no new match.

## 2026-12-02: 11065 functions match

```
matched 11065 of 11326 game functions (2374444 of 2786206 bytes, 85.22%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1678: closer scores and notes, no new match.

## 2026-12-02: 11065 functions match

```
matched 11065 of 11326 game functions (2374444 of 2786206 bytes, 85.22%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

4 new matches, none lost:
- Machine 3's batch 419 (#1679): `0x132d0`, `0x480a0`, `0x484b0` and `0x177040` match.

## 2026-12-01: 11061 functions match

```
matched 11061 of 11326 game functions (2371095 of 2786206 bytes, 85.10%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @coldspear's #1677: closer scores and notes, no new match.

## 2026-12-01: 11061 functions match

```
matched 11061 of 11326 game functions (2371095 of 2786206 bytes, 85.10%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 418 (#1676): `0x254490` match.

## 2026-12-01: 11060 functions match

```
matched 11060 of 11326 game functions (2369986 of 2786206 bytes, 85.06%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @coldspear's #1674: `0xef870` match.

## 2026-12-01: 11059 functions match

```
matched 11059 of 11326 game functions (2369235 of 2786206 bytes, 85.03%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 417 (#1675): `0x107ab0` match.

## 2026-12-01: 11058 functions match

```
matched 11058 of 11326 game functions (2368712 of 2786206 bytes, 85.02%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1660, #1662, #1663: Tests and tools only, no function changes: a test of the native Windows tool-timeout cleanup (#1660), a test of identical rel32 encodings that call different functions (#1662), and both claim-listing tools reading exports written by PowerShell (#1663).

## 2026-12-01: 11058 functions match

```
matched 11058 of 11326 game functions (2368712 of 2786206 bytes, 85.02%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

6 new matches, none lost:
- @andrewnakas's #1655: `0x14b60`, `0x3c3c0`, `0x3fdf0`, `0x41cc0`, `0x423c0` and `0x44370` match (one shared render pass body; the build holds the addresses of two D3D library functions so the link no longer assumes an aligned stack for them; `0x14b60` enables the earlier draft by ccgman123).

## 2026-12-01: 11052 functions match

```
matched 11052 of 11326 game functions (2364381 of 2786206 bytes, 84.86%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

3 new matches, one link-time loss: `0x41640` (score 4) no longer matches; its source is unchanged and it has flipped with link order before:
- @andrewnakas's #1659: `0x113980`, `0x1db170` and `0x1dbc80` match (sorted_array.cpp drops /GL-); `0x41640` is lost to link order, its source unchanged.

## 2026-12-01: 11050 functions match

```
matched 11050 of 11326 game functions (2359018 of 2786206 bytes, 84.67%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @andrewnakas's #1672: closer scores and notes, no new match.

## 2026-12-01: 11050 functions match

```
matched 11050 of 11326 game functions (2359018 of 2786206 bytes, 84.67%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1670: closer scores and notes, no new match.

## 2026-12-01: 11050 functions match

```
matched 11050 of 11326 game functions (2359018 of 2786206 bytes, 84.67%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @andrewnakas's #1671: `0x1cd070` match.

## 2026-12-01: 11049 functions match

```
matched 11049 of 11326 game functions (2357885 of 2786206 bytes, 84.63%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1668: closer scores and notes, no new match.

## 2026-12-01: 11049 functions match

```
matched 11049 of 11326 game functions (2357885 of 2786206 bytes, 84.63%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @andrewnakas's #1667: `0x247070` match.

## 2026-12-01: 11048 functions match

```
matched 11048 of 11326 game functions (2357777 of 2786206 bytes, 84.62%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1666: closer scores and notes, no new match.

## 2026-12-01: 11048 functions match

```
matched 11048 of 11326 game functions (2357777 of 2786206 bytes, 84.62%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @NiceLikeTryce's #1664: closer scores and notes, no new match.

## 2026-12-01: 11048 functions match

```
matched 11048 of 11326 game functions (2357777 of 2786206 bytes, 84.62%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @NiceLikeTryce's #1661: `0x2548f0` match.

## 2026-12-01: 11047 functions match

```
matched 11047 of 11326 game functions (2355525 of 2786206 bytes, 84.54%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 416 (#1657): `0xfa1a0` match.

## 2026-12-01: 11046 functions match

```
matched 11046 of 11326 game functions (2354542 of 2786206 bytes, 84.51%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 415 (#1656): `0x30830` match.

## 2026-12-01: 11045 functions match

```
matched 11045 of 11326 game functions (2353587 of 2786206 bytes, 84.47%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 413 (#1654): `0x3c650` match.

## 2026-12-01: 11044 functions match

```
matched 11044 of 11326 game functions (2352742 of 2786206 bytes, 84.44%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 412 (#1653): `0x15ae70` match.

## 2026-12-01: 11043 functions match

```
matched 11043 of 11326 game functions (2351873 of 2786206 bytes, 84.41%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 411 (#1652): `0x1cf520` match.

## 2026-12-01: 11042 functions match

```
matched 11042 of 11326 game functions (2350968 of 2786206 bytes, 84.38%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 410 (#1651): `0x3a5c0` match.

## 2026-12-01: 11041 functions match

```
matched 11041 of 11326 game functions (2346140 of 2786206 bytes, 84.21%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 409 (#1650): `0xce6b0` match.

## 2026-12-01: 11040 functions match

```
matched 11040 of 11326 game functions (2345517 of 2786206 bytes, 84.18%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 408 (#1649): `0x1988e0` match.

## 2026-12-01: 11039 functions match

```
matched 11039 of 11326 game functions (2343678 of 2786206 bytes, 84.12%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- Machine 3's batch 407 (#1648): `0x1b2c0` and `0x41640` match.

## 2026-12-01: 11037 functions match

```
matched 11037 of 11326 game functions (2342148 of 2786206 bytes, 84.06%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 406 (#1647): `0x1a8a10` match.

## 2026-11-30: 11036 functions match

```
matched 11036 of 11326 game functions (2341616 of 2786206 bytes, 84.04%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @andrewnakas's #1646: `0x118700` match.

## 2026-11-30: 11035 functions match

```
matched 11035 of 11326 game functions (2340582 of 2786206 bytes, 84.01%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @andrewnakas's #1643: `0x1c0b80` match.

## 2026-11-30: 11034 functions match

```
matched 11034 of 11326 game functions (2339313 of 2786206 bytes, 83.96%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

0 new matches, none lost:
- @andrewnakas's #1608: closer scores and notes, no new match.

## 2026-11-30: 11034 functions match

```
matched 11034 of 11326 game functions (2339313 of 2786206 bytes, 83.96%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

3 new matches, none lost:
- @andrewnakas's #1642, #1644, #1645: `0xe3910`, `0x11e000` and `0x1faa20` match.

## 2026-11-30: 11031 functions match

```
matched 11031 of 11326 game functions (2336975 of 2786206 bytes, 83.88%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 404 (#1641): `0xe5d50` match.

## 2026-11-30: 11031 functions match

```
matched 11031 of 11326 game functions (2336177 of 2786206 bytes, 83.85%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

3 new matches, none lost:
- Machine 3's batch 403 (#1640): `0x391f0`, `0x58ee0` and `0x146320` match.

## 2026-11-30: 11028 functions match

```
matched 11028 of 11326 game functions (2333756 of 2786206 bytes, 83.76%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @Roasted-Codes's #1639: `0x13f10` match.

## 2026-11-30: 11027 functions match

```
matched 11027 of 11326 game functions (2333074 of 2786206 bytes, 83.74%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 402 (#1638): `0x146660` match.

## 2026-11-30: 11026 functions match

```
matched 11026 of 11326 game functions (2332598 of 2786206 bytes, 83.72%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

4 new matches, `0x54590` lost with the maintainer's OK; machine 3's `0x13d80` (lane 14) lands with these PRs, since together they gain four and lose only that one:
- @andrewnakas's #1625, #1585, #1619: `0xb7b40`, `0xd82e0` and `0x1d3920` match, with machine 3's `0x13d80` (lane 14) in the same set; `0x54590` lost with the maintainer's OK.

## 2026-11-30: 11023 functions match

```
matched 11023 of 11326 game functions (2328336 of 2786206 bytes, 83.57%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @andrewnakas's #1637: `0xd0080` match.

## 2026-11-30: 11022 functions match

```
matched 11022 of 11326 game functions (2327526 of 2786206 bytes, 83.54%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 401 (#1636): `0x7f930` match.

## 2026-11-30: 11021 functions match

```
matched 11021 of 11326 game functions (2327268 of 2786206 bytes, 83.53%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @andrewnakas's #1635: `0x1d1540` match.

## 2026-11-30: 11020 functions match

```
matched 11020 of 11326 game functions (2326544 of 2786206 bytes, 83.50%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 400 (#1634): `0x122610` match.

## 2026-11-30: 11019 functions match

```
matched 11019 of 11326 game functions (2326040 of 2786206 bytes, 83.48%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 399 (#1633): `0x17bc40` match.

## 2026-11-29: 11018 functions match

```
matched 11018 of 11326 game functions (2325365 of 2786206 bytes, 83.46%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 398 (#1632): `0x17c0e0` match.

## 2026-11-29: 11017 functions match

```
matched 11017 of 11326 game functions (2324254 of 2786206 bytes, 83.42%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 397 (#1631): `0x1b9200` match.

## 2026-11-29: 11016 functions match

```
matched 11016 of 11326 game functions (2323713 of 2786206 bytes, 83.40%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- Machine 3's batch 396 (#1630): `0x7aec0` and `0x23f3e0` match.

## 2026-11-29: 11014 functions match

```
matched 11014 of 11326 game functions (2322846 of 2786206 bytes, 83.37%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 395 (#1629): `0x25cb60` match.

## 2026-11-29: 11013 functions match

```
matched 11013 of 11326 game functions (2322531 of 2786206 bytes, 83.36%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @andrewnakas's #1600: `0x59940` match.

## 2026-11-29: 11012 functions match

```
matched 11012 of 11326 game functions (2322425 of 2786206 bytes, 83.35%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- Machine 3's batch 394 (#1628): `0xbdef0` and `0x11dbb0` match.

## 2026-11-29: 11010 functions match

```
matched 11010 of 11326 game functions (2321237 of 2786206 bytes, 83.31%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 393 (#1627): `0x358d0` match.

## 2026-11-29: 11009 functions match

```
matched 11009 of 11326 game functions (2320967 of 2786206 bytes, 83.30%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 392 (#1626): `0x2bc990` match.

## 2026-11-28: 11008 functions match

```
matched 11008 of 11326 game functions (2320425 of 2786206 bytes, 83.28%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

4 new matches, none lost:
- @andrewnakas's #1620, #1621, #1622, #1623: `0x1c0d0`, `0x15c6f0`, `0x1da6d0` and `0x276380` match.

## 2026-11-28: 11004 functions match

```
matched 11004 of 11326 game functions (2318546 of 2786206 bytes, 83.22%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

3 new matches, none lost:
- @andrewnakas's #1614, #1615, #1616: `0xcb6d0`, `0xd9b60` and `0x14b120` match.

## 2026-11-28: 11001 functions match

```
matched 11001 of 11326 game functions (2317498 of 2786206 bytes, 83.18%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 390 (#1613): `0x171830` match.

## 2026-11-28: 11000 functions match

```
matched 11000 of 11326 game functions (2316279 of 2786206 bytes, 83.13%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 389 (#1612): `0x100130` match.

## 2026-11-28: 10999 functions match

```
matched 10999 of 11326 game functions (2315747 of 2786206 bytes, 83.11%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- Machine 3's batch 388 (#1611): `0x102fb0` and `0x2623a0` match.

## 2026-11-28: 10997 functions match

```
matched 10997 of 11326 game functions (2312919 of 2786206 bytes, 83.01%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 387 (#1610): `0x1d77d0` match.

## 2026-11-27: 10996 functions match

```
matched 10996 of 11326 game functions (2311099 of 2786206 bytes, 82.95%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, `0x1cd070` lost (MATCH to 150): the always-true `result &&` guard that kept it matched is dropped, and the maintainer accepted that loss for these two matches:
- @andrewnakas's #1605: `0x106790` and `0x166d75` match.

## 2026-11-27: 10995 functions match

```
matched 10995 of 11326 game functions (2308538 of 2786206 bytes, 82.86%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 386 (#1609): `0x12560` match.

## 2026-11-27: 10994 functions match

```
matched 10994 of 11326 game functions (2307686 of 2786206 bytes, 82.83%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 385 (#1607): `0x16ebf0` match.

## 2026-11-27: 10993 functions match

```
matched 10993 of 11326 game functions (2306733 of 2786206 bytes, 82.79%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 384 (#1606): `0x128ca0` match.

## 2026-11-27: 10992 functions match

```
matched 10992 of 11326 game functions (2305676 of 2786206 bytes, 82.75%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- @andrewnakas's #1604, #1603: `0x2cbf0` and `0x4ff50` match.

## 2026-11-27: 10990 functions match

```
matched 10990 of 11326 game functions (2303996 of 2786206 bytes, 82.69%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 382 (#1599): `0x10de40` match.

## 2026-11-27: 10989 functions match

```
matched 10989 of 11326 game functions (2302396 of 2786206 bytes, 82.64%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 381 (#1597): `0x11dd80` match.

## 2026-11-27: 10988 functions match

```
matched 10988 of 11326 game functions (2301967 of 2786206 bytes, 82.62%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- Machine 3's batch 380 (#1596): `0x15b70` and `0x2769d0` match.

## 2026-11-27: 10986 functions match

```
matched 10986 of 11326 game functions (2301320 of 2786206 bytes, 82.60%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- @andrewnakas's #1594: `0x18a90` match.

## 2026-11-27: 10985 functions match

```
matched 10985 of 11326 game functions (2300584 of 2786206 bytes, 82.57%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 379 (#1595): `0x243c00` match.

## 2026-11-27: 10984 functions match

```
matched 10984 of 11326 game functions (2299873 of 2786206 bytes, 82.54%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 378 (#1593): `0x11e800` match.

## 2026-11-27: 10983 functions match

```
matched 10983 of 11326 game functions (2299322 of 2786206 bytes, 82.53%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- @andrewnakas's #1591, #1592: `0x1bbf0` and `0xa7d50` match.

## 2026-11-27: 10981 functions match

```
matched 10981 of 11326 game functions (2298223 of 2786206 bytes, 82.49%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

1 new matches, none lost:
- Machine 3's batch 377 (#1590): `0x227810` match.

## 2026-11-27: 10980 functions match

```
matched 10980 of 11326 game functions (2297853 of 2786206 bytes, 82.47%)
matched 1435 of 1436 physics library functions (282693 of 290362 bytes, 97.36%)
```

2 new matches, none lost:
- @andrewnakas's #1587, #1588: `0x19530` and `0x318c10` match.

## 2026-11-27: 10979 functions match

```
matched 10979 of 11326 game functions (2296153 of 2786206 bytes, 82.41%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- @andrewnakas's #1583, #1584: `0x16610` and `0x52d40` match.

## 2026-11-27: 10977 functions match

```
matched 10977 of 11326 game functions (2294621 of 2786206 bytes, 82.36%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @andrewnakas's #1582, #1580, #1581: `0x4b2d0` match.

## 2026-11-27: 10976 functions match

```
matched 10976 of 11326 game functions (2294370 of 2786206 bytes, 82.35%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 376 (#1578): `0xa3df0` match.

## 2026-11-26: 10975 functions match

```
matched 10975 of 11326 game functions (2294184 of 2786206 bytes, 82.34%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 374 (#1577): `0x1a83e0` match.

## 2026-11-26: 10974 functions match

```
matched 10974 of 11326 game functions (2292606 of 2786206 bytes, 82.28%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 372 (#1575): `0x202a00` match.

## 2026-11-26: 10973 functions match

```
matched 10973 of 11326 game functions (2292130 of 2786206 bytes, 82.27%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- @andrewnakas's #1569: `0x13680` and `0x25ca0` match.

## 2026-11-26: 10971 functions match

```
matched 10971 of 11326 game functions (2291686 of 2786206 bytes, 82.25%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 371 (#1574): `0x1546f0` match.

## 2026-11-26: 10970 functions match

```
matched 10970 of 11326 game functions (2290027 of 2786206 bytes, 82.19%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 370 (#1573): `0xe5bc0` and `0x24ecae` match.

## 2026-11-26: 10968 functions match

```
matched 10968 of 11326 game functions (2288534 of 2786206 bytes, 82.14%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 368 (#1572): `0x25042d` match.

## 2026-11-26: 10967 functions match

```
matched 10967 of 11326 game functions (2287616 of 2786206 bytes, 82.11%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

3 new matches, none lost:
- Machine 3's batch 367 (#1571): `0xe5470`, `0x12efb0` and `0x246360` match.

## 2026-11-26: 10964 functions match

```
matched 10964 of 11326 game functions (2282454 of 2786206 bytes, 81.92%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @andrewnakas's #1570: closer scores and notes, no new match.

## 2026-11-26: 10964 functions match

```
matched 10964 of 11326 game functions (2282454 of 2786206 bytes, 81.92%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 366 (#1568): `0x116b00` match.

## 2026-11-26: 10963 functions match

```
matched 10963 of 11326 game functions (2281093 of 2786206 bytes, 81.87%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

5 new matches, none lost:
- Machine 3's batch 365 (#1566): `0x6d080`, `0x81780`, `0x1652e0`, `0x1c4590` and `0x26d570` match.

## 2026-11-26: 10958 functions match

```
matched 10958 of 11326 game functions (2274563 of 2786206 bytes, 81.64%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @Roasted-Codes's #1564: `0x17e490` match.

## 2026-11-26: 10957 functions match

```
matched 10957 of 11326 game functions (2274088 of 2786206 bytes, 81.62%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

4 new matches, none lost:
- Machine 3's batch 364 (#1565): `0x2c560`, `0x11e130`, `0x11ea30` and `0x228770` match.

## 2026-11-26: 10953 functions match

```
matched 10953 of 11326 game functions (2269182 of 2786206 bytes, 81.44%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @alosec's #1555: closer scores and notes, no new match.

## 2026-11-26: 10953 functions match

```
matched 10953 of 11326 game functions (2269182 of 2786206 bytes, 81.44%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 362 (#1561): `0x211060` match.

## 2026-11-26: 10952 functions match

```
matched 10952 of 11326 game functions (2267754 of 2786206 bytes, 81.39%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 361 (#1560): `0x2f970` match.

## 2026-11-26: 10951 functions match

```
matched 10951 of 11326 game functions (2267251 of 2786206 bytes, 81.37%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 360 (#1559): `0x227990` and `0x26a4f0` match.

## 2026-11-26: 10949 functions match

```
matched 10949 of 11326 game functions (2266333 of 2786206 bytes, 81.34%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 359 (#1558): `0x273200` and `0x2732e0` match.

## 2026-11-26: 10947 functions match

```
matched 10947 of 11326 game functions (2265712 of 2786206 bytes, 81.32%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 358 (#1557): `0x17ee20` and `0x29d7b0` match.

## 2026-11-26: 10945 functions match

```
matched 10945 of 11326 game functions (2264823 of 2786206 bytes, 81.29%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @alosec's #1552, #1556, #1553, #1554: closer scores and notes, no new match.

## 2026-11-26: 10945 functions match

```
matched 10945 of 11326 game functions (2264823 of 2786206 bytes, 81.29%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

4 new matches, none lost:
- Machine 3's batch 357 (#1551): `0xd4e60`, `0xd52b0`, `0xd5390` and `0xe64e0` match.

## 2026-11-26: 10941 functions match

```
matched 10941 of 11326 game functions (2263278 of 2786206 bytes, 81.23%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 356 (#1550): `0x2601f0` and `0x2b642e` match.

## 2026-11-25: 10939 functions match

```
matched 10939 of 11326 game functions (2262054 of 2786206 bytes, 81.19%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 355 (#1549): `0x17c540` match.

## 2026-11-25: 10938 functions match

```
matched 10938 of 11326 game functions (2261231 of 2786206 bytes, 81.16%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 353 (#1548): `0x24cf66` match.

## 2026-11-25: 10937 functions match

```
matched 10937 of 11326 game functions (2259342 of 2786206 bytes, 81.09%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 352 (#1547): `0x194710` match.

## 2026-11-25: 10936 functions match

```
matched 10936 of 11326 game functions (2259202 of 2786206 bytes, 81.09%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 351 (#1546): `0x2fb70` match.

## 2026-11-25: 10935 functions match

```
matched 10935 of 11326 game functions (2258673 of 2786206 bytes, 81.07%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 350 (#1545): `0x3bf20` match.

## 2026-11-25: 10934 functions match

```
matched 10934 of 11326 game functions (2257836 of 2786206 bytes, 81.04%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 348 (#1544): `0x31910` match.

## 2026-11-25: 10933 functions match

```
matched 10933 of 11326 game functions (2257288 of 2786206 bytes, 81.02%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 347 (#1543): `0xbd610` match.

## 2026-11-24: 10932 functions match

```
matched 10932 of 11326 game functions (2256432 of 2786206 bytes, 80.99%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 346 (#1541): `0x14df40` and `0x17fd20` match.

## 2026-11-24: 10930 functions match

```
matched 10930 of 11326 game functions (2252354 of 2786206 bytes, 80.84%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @Roasted-Codes's #1539: closer scores and notes, no new match.

## 2026-11-24: 10930 functions match

```
matched 10930 of 11326 game functions (2252354 of 2786206 bytes, 80.84%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 345 (#1540): `0x78e60` match.

## 2026-11-24: 10929 functions match

```
matched 10929 of 11326 game functions (2251341 of 2786206 bytes, 80.80%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 344 (#1538): `0x1197b0` match.

## 2026-11-24: 10928 functions match

```
matched 10928 of 11326 game functions (2250311 of 2786206 bytes, 80.77%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 343 (#1537): `0x501e0` match.

## 2026-11-24: 10927 functions match

```
matched 10927 of 11326 game functions (2249175 of 2786206 bytes, 80.73%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @Roasted-Codes's #1534: `0x6cd50` match.

## 2026-11-24: 10926 functions match

```
matched 10926 of 11326 game functions (2248795 of 2786206 bytes, 80.71%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 342 (#1533): `0x2c2060` match.

## 2026-11-24: 10925 functions match

```
matched 10925 of 11326 game functions (2247049 of 2786206 bytes, 80.65%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 341 (#1532): `0x1794e0` match.

## 2026-11-24: 10924 functions match

```
matched 10924 of 11326 game functions (2246470 of 2786206 bytes, 80.63%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

5 new matches, none lost:
- Machine 3's batch 340 (#1531): `0x16c840`, `0x172840`, `0x173520`, `0x21b0e0` and `0x21be20` match.

## 2026-11-24: 10920 functions match

```
matched 10920 of 11326 game functions (2241194 of 2786206 bytes, 80.44%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 339 (#1530): `0xc8290` and `0x107ed0` match.

## 2026-11-24: 10918 functions match

```
matched 10918 of 11326 game functions (2238756 of 2786206 bytes, 80.35%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

4 new matches, none lost:
- Machine 3's batch 338 (#1528): `0xc2d00`, `0xcaf00`, `0xde4c0` and `0xe4bd0` match.

## 2026-11-24: 10914 functions match

```
matched 10914 of 11326 game functions (2237233 of 2786206 bytes, 80.30%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @Roasted-Codes's #1526: `0x6fe90` match.

## 2026-11-24: 10913 functions match

```
matched 10913 of 11326 game functions (2236522 of 2786206 bytes, 80.27%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 337 (#1522): `0x14cdd0` match.

## 2026-11-24: 10912 functions match

```
matched 10912 of 11326 game functions (2235911 of 2786206 bytes, 80.25%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 336 (#1521): `0xbe240` and `0x14ac60` match.

## 2026-11-24: 10910 functions match

```
matched 10910 of 11326 game functions (2234151 of 2786206 bytes, 80.19%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 335 (#1520): `0x1cc3f0` match.

## 2026-11-24: 10909 functions match

```
matched 10909 of 11326 game functions (2232390 of 2786206 bytes, 80.12%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @Roasted-Codes's #1518: `0x174220` match.

## 2026-11-24: 10908 functions match

```
matched 10908 of 11326 game functions (2231892 of 2786206 bytes, 80.11%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 334 (#1517): `0xcd0c0` match.

## 2026-11-24: 10907 functions match

```
matched 10907 of 11326 game functions (2230840 of 2786206 bytes, 80.07%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @Roasted-Codes's #1516: `0x22e3cd` match.

## 2026-11-24: 10906 functions match

```
matched 10906 of 11326 game functions (2230183 of 2786206 bytes, 80.04%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @Roasted-Codes's #1506: `0xc86e0` match.

## 2026-11-24: 10905 functions match

```
matched 10905 of 11326 game functions (2229807 of 2786206 bytes, 80.03%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 333 (#1514): `0xdd360` match.

## 2026-11-24: 10904 functions match

```
matched 10904 of 11326 game functions (2228686 of 2786206 bytes, 79.99%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

3 new matches, none lost:
- Machine 3's batch 332 (#1513): `0x16b90`, `0xec4f0` and `0xf6060` match.

## 2026-11-24: 10901 functions match

```
matched 10901 of 11326 game functions (2225963 of 2786206 bytes, 79.89%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 331 (#1512): `0x2907d0` match.

## 2026-11-24: 10900 functions match

```
matched 10900 of 11326 game functions (2225493 of 2786206 bytes, 79.88%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 330, lanes 4 and 15 (#1511): `0x55c40` and `0x1d2280` match.

## 2026-11-24: 10898 functions match

```
matched 10898 of 11326 game functions (2224577 of 2786206 bytes, 79.84%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 329 (#1510): `0x1e7ab0` match.

## 2026-11-24: 10897 functions match

```
matched 10897 of 11326 game functions (2222269 of 2786206 bytes, 79.76%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 328 (#1509): `0x6ec80` match.

## 2026-11-24: 10896 functions match

```
matched 10896 of 11326 game functions (2221296 of 2786206 bytes, 79.72%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @Roasted-Codes's #1507: `0xa6430` match.

## 2026-11-23: 10895 functions match

```
matched 10895 of 11326 game functions (2220748 of 2786206 bytes, 79.71%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, 0xc2d00 lost, a whole-program (/GL) layout flip in a file this PR doesn't touch, which the maintainer accepted for this match:
- @Roasted-Codes's #1491: `0x215690` match.

## 2026-11-23: 10895 functions match

```
matched 10895 of 11326 game functions (2221638 of 2786206 bytes, 79.74%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 327 (#1504): `0x28dbd0` match.

## 2026-11-23: 10894 functions match

```
matched 10894 of 11326 game functions (2220429 of 2786206 bytes, 79.69%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 326 (#1502): `0x1f2a80` match.

## 2026-11-23: 10893 functions match

```
matched 10893 of 11326 game functions (2219452 of 2786206 bytes, 79.66%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 325 (#1500): `0x1e9fa0` match.

## 2026-11-23: 10892 functions match

```
matched 10892 of 11326 game functions (2217908 of 2786206 bytes, 79.60%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @Roasted-Codes's #1499: `0x221900` match.

## 2026-11-23: 10891 functions match

```
matched 10891 of 11326 game functions (2217788 of 2786206 bytes, 79.60%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 324 (#1497): `0x2689d0` match.

## 2026-11-23: 10890 functions match

```
matched 10890 of 11326 game functions (2217308 of 2786206 bytes, 79.58%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 323 (#1496): `0x779f0` match.

## 2026-11-23: 10889 functions match

```
matched 10889 of 11326 game functions (2215876 of 2786206 bytes, 79.53%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

4 new matches, none lost:
- @Roasted-Codes's #1487, #1488, #1489, #1490: `0x6dbd0`, `0xb6220`, `0x14b360` and `0x2b221d` match.

## 2026-11-23: 10885 functions match

```
matched 10885 of 11326 game functions (2215406 of 2786206 bytes, 79.51%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 322 (#1493): `0xc2d00` match.

## 2026-11-23: 10884 functions match

```
matched 10884 of 11326 game functions (2214379 of 2786206 bytes, 79.48%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 321 (#1486): `0xd1e10` match.

## 2026-11-23: 10883 functions match

```
matched 10883 of 11326 game functions (2211249 of 2786206 bytes, 79.36%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 320 (#1485): `0x296580` match.

## 2026-11-23: 10882 functions match

```
matched 10882 of 11326 game functions (2211135 of 2786206 bytes, 79.36%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 319 (#1484): `0x21c400` match.

## 2026-11-23: 10881 functions match

```
matched 10881 of 11326 game functions (2209206 of 2786206 bytes, 79.29%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 318 (#1482): `0x185be0` match.

## 2026-11-22: 10880 functions match

```
matched 10880 of 11326 game functions (2205429 of 2786206 bytes, 79.16%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 317 (#1481): `0x211cc0` match.

## 2026-11-22: 10879 functions match

```
matched 10879 of 11326 game functions (2204652 of 2786206 bytes, 79.13%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 316 (#1480): `0x224550` match.

## 2026-11-21: 10878 functions match

```
matched 10878 of 11326 game functions (2202715 of 2786206 bytes, 79.06%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 314 (#1479): `0x1417b0` match.

## 2026-11-21: 10877 functions match

```
matched 10877 of 11326 game functions (2201398 of 2786206 bytes, 79.01%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @BirchWoodGod's #1478: `0x2628f0` match.

## 2026-11-21: 10876 functions match

```
matched 10876 of 11326 game functions (2201084 of 2786206 bytes, 79.00%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 313 (#1477): `0x14f2e0` match.

## 2026-11-21: 10875 functions match

```
matched 10875 of 11326 game functions (2200055 of 2786206 bytes, 78.96%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 312 (#1476): `0xe9a20` and `0x29e0f0` match.

## 2026-11-21: 10873 functions match

```
matched 10873 of 11326 game functions (2197271 of 2786206 bytes, 78.86%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 311 (#1475): `0x189cd0` match.

## 2026-11-21: 10872 functions match

```
matched 10872 of 11326 game functions (2196750 of 2786206 bytes, 78.84%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 310 (#1474): `0x170fd0` and `0x1e0850` match.

## 2026-11-21: 10870 functions match

```
matched 10870 of 11326 game functions (2193336 of 2786206 bytes, 78.72%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

6 new matches, none lost:
- Machine 3's batch 309 (#1473): `0x965e0`, `0xc98a0`, `0xd8cb0`, `0x133050`, `0x1d87b0` and `0x224fd0` match.

## 2026-11-21: 10864 functions match

```
matched 10864 of 11326 game functions (2187243 of 2786206 bytes, 78.50%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

7 new matches, none lost:
- @andrewnakas's #1409, #1412, #1420, #1427, #1428, #1434, #1436, #1453, #1460, #1461: `0x75d30`, `0xd09c0`, `0xd5640`, `0xe6830`, `0x17cfa0`, `0x1c9830` and `0x258b60` match.

## 2026-11-20: 10857 functions match

```
matched 10857 of 11326 game functions (2184835 of 2786206 bytes, 78.42%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

7 new matches, none lost:
- Machine 3's batch 308 (#1472): `0x30ed0`, `0x402b0`, `0xd5de0`, `0xd6c80`, `0x1d7ef0`, `0x1f9760` and `0x28f8d0` match.

## 2026-11-20: 10851 functions match

```
matched 10851 of 11326 game functions (2179482 of 2786206 bytes, 78.22%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @andrewnakas's #1468: `0xb93b0` match.

## 2026-11-20: 10850 functions match

```
matched 10850 of 11326 game functions (2178246 of 2786206 bytes, 78.18%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @andrewnakas's #1467: closer scores and notes, no new match.

## 2026-11-20: 10850 functions match

```
matched 10850 of 11326 game functions (2178246 of 2786206 bytes, 78.18%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- Machine 3's batch 306 (#1469): `0x1c4c50` match.

## 2026-11-20: 10849 functions match

```
matched 10849 of 11326 game functions (2177378 of 2786206 bytes, 78.15%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- Machine 3's batch 305 (#1465): `0xe1c40` and `0x1c8df0` match.

## 2026-11-20: 10847 functions match

```
matched 10847 of 11326 game functions (2174266 of 2786206 bytes, 78.04%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @andrewnakas's #1463: closer scores and notes, no new match.

## 2026-11-20: 10847 functions match

```
matched 10847 of 11326 game functions (2174266 of 2786206 bytes, 78.04%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @andrewnakas's #1456: closer scores and notes, no new match.

## 2026-11-20: 10847 functions match

```
matched 10847 of 11326 game functions (2174266 of 2786206 bytes, 78.04%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

3 new matches, none lost:
- Machine 3's batch 304 (#1455): `0xbba80`, `0x173910` and `0x1f8a70` match.

## 2026-11-20: 10844 functions match

```
matched 10844 of 11326 game functions (2171238 of 2786206 bytes, 77.93%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @andrewnakas's #1406, #1429: closer scores and notes, no new match.

## 2026-11-20: 10844 functions match

```
matched 10844 of 11326 game functions (2171238 of 2786206 bytes, 77.93%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

3 new matches, none lost:
- Machine 3's batch 303 (#1454): `0xe3380`, `0x1295e0` and `0x2b2ed4` match.

## 2026-11-20: 10841 functions match

```
matched 10841 of 11326 game functions (2167569 of 2786206 bytes, 77.80%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @andrewnakas's #1452: closer scores and notes, no new match.

## 2026-11-20: 10841 functions match

```
matched 10841 of 11326 game functions (2167569 of 2786206 bytes, 77.80%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @andrewnakas's #1449: `0x2ca00` match.

## 2026-11-20: 10840 functions match

```
matched 10840 of 11326 game functions (2167279 of 2786206 bytes, 77.79%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

4 new matches, none lost:
- @andrewnakas's #1401, #1446, #1447, #1448: `0x10d4e0`, `0x228f30`, `0x242ba0` and `0x242e00` match.

## 2026-11-20: 10836 functions match

```
matched 10836 of 11326 game functions (2164914 of 2786206 bytes, 77.70%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- @andrewnakas's #1371, #1396, #1435: `0x106d70` and `0x1c89b0` match.

## 2026-11-20: 10834 functions match

```
matched 10834 of 11326 game functions (2163387 of 2786206 bytes, 77.65%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @andrewnakas's #1431: closer scores and notes, no new match.

## 2026-11-20: 10834 functions match

```
matched 10834 of 11326 game functions (2163387 of 2786206 bytes, 77.65%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

6 new matches, none lost:
- @andrewnakas's #1430, #1437, #1438, #1439, #1440, #1442, #1443, #1444, #1445: `0x298f0`, `0x3f660`, `0x6b4a0`, `0x121b00`, `0x12bad0` and `0x1af5c0` match.

## 2026-11-20: 10828 functions match

```
matched 10828 of 11326 game functions (2160378 of 2786206 bytes, 77.54%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

13 new matches, none lost:
- @andrewnakas's #1368, #1370, #1372, #1375, #1376, #1377, #1378, #1379, #1382, #1383, #1385, #1386, #1392, #1393, #1395: `0x34100`, `0x41640`, `0x6b890`, `0x6b950`, `0xbeb30`, `0xd5060`, `0xd5260`, `0xd5460`, `0xd5560`, `0xfd7d0`, `0x1da550`, `0x1eff40` and `0x23c300` match.

## 2026-11-20: 10815 functions match

```
matched 10815 of 11326 game functions (2154120 of 2786206 bytes, 77.31%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

11 new matches, none lost:
- Machine 3's batch 302 (#1441): `0x97d80`, `0xd6660`, `0xff5f0`, `0x1d0c20`, `0x1d0cf0`, `0x1d5120`, `0x251f8d`, `0x256810`, `0x26f3f0`, `0x2967b0` and `0x2b24ff` match.

## 2026-11-19: 10804 functions match

```
matched 10804 of 11326 game functions (2146289 of 2786206 bytes, 77.03%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- @andrewnakas's #1432, #1433: `0x17a8a0` and `0x261d20` match.

## 2026-11-19: 10802 functions match

```
matched 10802 of 11326 game functions (2144546 of 2786206 bytes, 76.97%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

11 new matches, none lost:
- @andrewnakas's #1408, #1411, #1413, #1415, #1418, #1419, #1421, #1422, #1423, #1424, #1398, #1399, #1400, #1402, #1403: `0x5efd0`, `0xc58f0`, `0xfd0e0`, `0x126000`, `0x13a3c6`, `0x165f16`, `0x187ec0`, `0x202be0`, `0x207ab0`, `0x26c590` and `0x2c8287` match.

## 2026-11-19: 10791 functions match

```
matched 10791 of 11326 game functions (2137263 of 2786206 bytes, 76.71%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

16 new matches, none lost:
- Machine 3's batch 301 (#1426): `0x64d70`, `0x73360`, `0x76ff0`, `0xbb670`, `0xbe8e0`, `0xc7300`, `0xdaaa0`, `0x15cd90`, `0x173890`, `0x189fe0`, `0x19f680`, `0x1cd070`, `0x1f9e70`, `0x215900`, `0x23aad0` and `0x2514fd` match.

## 2026-11-19: 10775 functions match

```
matched 10775 of 11326 game functions (2126381 of 2786206 bytes, 76.32%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @andrewnakas's #1394, #1397: `0x2b55ae` match.

## 2026-11-19: 10774 functions match

```
matched 10774 of 11326 game functions (2124741 of 2786206 bytes, 76.26%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @andrewnakas's #1390, #1391: `0x188180` match.

## 2026-11-19: 10773 functions match

```
matched 10773 of 11326 game functions (2124405 of 2786206 bytes, 76.25%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

3 new matches, none lost:
- @andrewnakas's #1387, #1388, #1389: `0xcc460`, `0xdbfb0` and `0x2bb04e` match.

## 2026-11-19: 10770 functions match

```
matched 10770 of 11326 game functions (2123725 of 2786206 bytes, 76.22%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- @andrewnakas's #1380, #1381: `0xd1080` and `0xdbb40` match.

## 2026-11-19: 10768 functions match

```
matched 10768 of 11326 game functions (2123024 of 2786206 bytes, 76.20%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @andrewnakas's #1374: `0xbf600` match.

## 2026-11-19: 10767 functions match

```
matched 10767 of 11326 game functions (2122680 of 2786206 bytes, 76.19%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

3 new matches, none lost:
- @andrewnakas's #1373: `0x4e0d0`, `0x54590` and `0x1ca2d0` match.

## 2026-11-19: 10764 functions match

```
matched 10764 of 11326 game functions (2120854 of 2786206 bytes, 76.12%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

8 new matches, none lost:
- Machine 3's batch 300 (#1369): `0xc2d00`, `0xc3340`, `0x158f50`, `0x175610`, `0x186ab0`, `0x1b7e40`, `0x20c440` and `0x2164c0` match.

## 2026-11-19: 10756 functions match

```
matched 10756 of 11326 game functions (2113280 of 2786206 bytes, 75.85%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

5 new matches, none lost:
- @andrewnakas's #1367: `0x79850`, `0x15eb20`, `0x1d0e50`, `0x1fa3a0` and `0x2423f0` match.

## 2026-11-19: 10751 functions match

```
matched 10751 of 11326 game functions (2111819 of 2786206 bytes, 75.80%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- @andrewnakas's #1364, #1365: `0x11e5e0` and `0x169510` match.

## 2026-11-19: 10749 functions match

```
matched 10749 of 11326 game functions (2111106 of 2786206 bytes, 75.77%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

3 new matches, none lost:
- @andrewnakas's #1366: `0x2919e0`, `0x18cbc0` and `0x3d7f0` match.

## 2026-11-19: 10746 functions match

```
matched 10746 of 11326 game functions (2108957 of 2786206 bytes, 75.69%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- @andrewnakas's #1363: `0x208070` and `0x2a05f0` match.

## 2026-11-19: 10744 functions match

```
matched 10744 of 11326 game functions (2108507 of 2786206 bytes, 75.68%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

21 new matches, none lost:
- Machine 3's batch 299 (#1362): `0x67ee0`, `0x78900`, `0xc4410`, `0xc60c0`, `0xe7fb0`, `0x108600`, `0x108670`, `0x11f0d0`, `0x12eb00`, `0x13ef40`, `0x153d10`, `0x18ca20`, `0x192a30`, `0x1a9760`, `0x1b8f30`, `0x1badc0`, `0x1edf50`, `0x1f8160`, `0x258cf0`, `0x293130` and `0x2ad7c0` match.

## 2026-11-19: 10723 functions match

```
matched 10723 of 11326 game functions (2091773 of 2786206 bytes, 75.08%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

7 new matches, none lost:
- @andrewnakas's #1360: `0x776a0`, `0xfbd40`, `0x1253d0`, `0x2090a0`, `0x215e60`, `0x2c8719` and `0x2c87fe` match.

## 2026-11-19: 10716 functions match

```
matched 10716 of 11326 game functions (2089339 of 2786206 bytes, 74.99%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

0 new matches, none lost:
- @andrewnakas's #1359: closer scores and notes, no new match.

## 2026-11-19: 10716 functions match

```
matched 10716 of 11326 game functions (2089339 of 2786206 bytes, 74.99%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

2 new matches, none lost:
- @andrewnakas's #1358: `0x94bf0` and `0x258880` match.

## 2026-11-19: 10714 functions match

```
matched 10714 of 11326 game functions (2088466 of 2786206 bytes, 74.96%)
matched 1434 of 1436 physics library functions (282112 of 290362 bytes, 97.16%)
```

1 new matches, none lost:
- @andrewnakas's #1357: `0x30ed40` match.

## 2026-11-19: 10714 functions match

```
matched 10714 of 11326 game functions (2088466 of 2786206 bytes, 74.96%)
matched 1433 of 1436 physics library functions (281366 of 290362 bytes, 96.90%)
```

1 new matches, none lost:
- @andrewnakas's #1356: `0x441b0` match.

## 2026-11-18: 10713 functions match

```
matched 10713 of 11326 game functions (2088025 of 2786206 bytes, 74.94%)
matched 1433 of 1436 physics library functions (281366 of 290362 bytes, 96.90%)
```

1 new matches, none lost:
- @andrewnakas's #1351: `0x30e720` match.

## 2026-11-18: 10713 functions match

```
matched 10713 of 11326 game functions (2088025 of 2786206 bytes, 74.94%)
matched 1432 of 1436 physics library functions (279803 of 290362 bytes, 96.36%)
```

0 new matches, none lost:
- @andrewnakas's #1355: closer scores and notes, no new match.

## 2026-11-18: 10713 functions match

```
matched 10713 of 11326 game functions (2088025 of 2786206 bytes, 74.94%)
matched 1432 of 1436 physics library functions (279803 of 290362 bytes, 96.36%)
```

6 new matches, none lost:
- Machine 3's batch 298 (#1353): `0x1b0a0`, `0x109660`, `0x1264c0`, `0x1414d0`, `0x1ae680` and `0x2211e0` match.

## 2026-11-18: 10707 functions match

```
matched 10707 of 11326 game functions (2085013 of 2786206 bytes, 74.83%)
matched 1432 of 1436 physics library functions (279803 of 290362 bytes, 96.36%)
```

3 new matches, none lost:
- @kirklandsig's #1352: `0xd1a30`, `0x1697c0` and `0x1fc4b0` match.

## 2026-11-18: 10704 functions match

```
matched 10704 of 11326 game functions (2081659 of 2786206 bytes, 74.71%)
matched 1432 of 1436 physics library functions (279803 of 290362 bytes, 96.36%)
```

1 new matches, none lost:
- @andrewnakas's #1350: `0x31be80` match.

## 2026-11-18: 10704 functions match

```
matched 10704 of 11326 game functions (2081659 of 2786206 bytes, 74.71%)
matched 1431 of 1436 physics library functions (279426 of 290362 bytes, 96.23%)
```

7 new matches, none lost:
- Machine 3's batch 296 (#1348): `0xdd990`, `0x14f040`, `0x1897c0`, `0x1edd00`, `0x21d110`, `0x23531c` and `0x261510` match.

## 2026-11-18: 10697 functions match

```
matched 10697 of 11326 game functions (2076336 of 2786206 bytes, 74.52%)
matched 1431 of 1436 physics library functions (279426 of 290362 bytes, 96.23%)
```

1 new matches, none lost:
- @andrewnakas's #1347: `0x2dc220` match.

## 2026-11-18: 10697 functions match

```
matched 10697 of 11326 game functions (2076336 of 2786206 bytes, 74.52%)
matched 1430 of 1436 physics library functions (276302 of 290362 bytes, 95.16%)
```

1 new matches, none lost:
- @andrewnakas's #1345: `0x318a90` match.

## 2026-11-18: 10697 functions match

```
matched 10697 of 11326 game functions (2076336 of 2786206 bytes, 74.52%)
matched 1429 of 1436 physics library functions (276047 of 290362 bytes, 95.07%)
```

2 new matches, none lost:
- @andrewnakas's #1328, #1343: `0x2de1b0` and `0x2e3370` match.

## 2026-11-18: 10697 functions match

```
matched 10697 of 11326 game functions (2076336 of 2786206 bytes, 74.52%)
matched 1427 of 1436 physics library functions (272679 of 290362 bytes, 93.91%)
```

0 new matches, none lost:
- @andrewnakas's #1341: closer scores and notes, no new match.

## 2026-11-18: 10697 functions match

```
matched 10697 of 11326 game functions (2076336 of 2786206 bytes, 74.52%)
matched 1427 of 1436 physics library functions (272679 of 290362 bytes, 93.91%)
```

13 new matches, none lost:
- Machine 3's batch 295 (#1340): `0x5e3f0`, `0x7a1c0`, `0x938e0`, `0xb9b90`, `0x133390`, `0x1509e0`, `0x16fe90`, `0x175a80`, `0x1ff360`, `0x215c00`, `0x2162b0`, `0x2ad480` and `0x2c5897` match.

## 2026-11-18: 10685 functions match

```
matched 10685 of 11326 game functions (2071632 of 2786206 bytes, 74.35%)
matched 1427 of 1436 physics library functions (272679 of 290362 bytes, 93.91%)
```

2 new matches, none lost:
- @andrewnakas's #1333, #1339: `0x303dd0` and `0x3048a0` match.

## 2026-11-18: 10685 functions match

```
matched 10685 of 11326 game functions (2071632 of 2786206 bytes, 74.35%)
matched 1425 of 1436 physics library functions (266353 of 290362 bytes, 91.73%)
```

11 new matches, none lost:
- @ccgman123's #1314, @ccgman123's #1316, @andrewnakas's #1317, @andrewnakas's #1318, @andrewnakas's #1321, @andrewnakas's #1323, @andrewnakas's #1326, @andrewnakas's #1331, @andrewnakas's #1334, @andrewnakas's #1336, @coldspear's #1337: `0x1733e0`, `0x2d6fe0`, `0x2dce60`, `0x2deb20`, `0x2e3d40`, `0x2e4660`, `0x2fd8d0`, `0x2fe550`, `0x2ff8b0`, `0x306580` and `0x31c100` match.

## 2026-11-18: 10684 functions match

```
matched 10684 of 11326 game functions (2071313 of 2786206 bytes, 74.34%)
matched 1415 of 1436 physics library functions (253478 of 290362 bytes, 87.30%)
```

9 new matches, none lost:
- Machine 3's batch 294 (#1315): `0x79260`, `0x1320f0`, `0x146bf0`, `0x14a8e0`, `0x1c4040`, `0x1c51c0`, `0x2342e9`, `0x255740` and `0x264b50` match.

## 2026-11-18: 10676 functions match

```
matched 10676 of 11326 game functions (2066727 of 2786206 bytes, 74.18%)
matched 1415 of 1436 physics library functions (253478 of 290362 bytes, 87.30%)
```

0 new matches, none lost:
- @andrewnakas's #1312: closer scores and notes, no new match.

## 2026-11-18: 10676 functions match

```
matched 10676 of 11326 game functions (2066727 of 2786206 bytes, 74.18%)
matched 1415 of 1436 physics library functions (253478 of 290362 bytes, 87.30%)
```

1 new matches, none lost:
- @andrewnakas's #1311, #1313: `0x312e00` match.

## 2026-11-17: 10676 functions match

```
matched 10676 of 11326 game functions (2066727 of 2786206 bytes, 74.18%)
matched 1414 of 1436 physics library functions (253009 of 290362 bytes, 87.14%)
```

1 new matches, none lost:
- @andrewnakas's #1307, #1310: `0x2d8510` match.

## 2026-11-17: 10676 functions match

```
matched 10676 of 11326 game functions (2066727 of 2786206 bytes, 74.18%)
matched 1413 of 1436 physics library functions (252874 of 290362 bytes, 87.09%)
```

5 new matches, none lost:
- @andrewnakas's #1305, #1306, #1308, #1309: `0x2e24b0`, `0x2e29b0`, `0x2e2f70`, `0x303540` and `0x315620` match.

## 2026-11-17: 10676 functions match

```
matched 10676 of 11326 game functions (2066727 of 2786206 bytes, 74.18%)
matched 1408 of 1436 physics library functions (248373 of 290362 bytes, 85.54%)
```

1 new matches, none lost:
- @andrewnakas's #1304: `0x2fb150` match.

## 2026-11-17: 10676 functions match

```
matched 10676 of 11326 game functions (2066727 of 2786206 bytes, 74.18%)
matched 1407 of 1436 physics library functions (246780 of 290362 bytes, 84.99%)
```

14 new matches, none lost:
- @andrewnakas's #1285, #1287, #1288, #1289, #1290, #1291, #1292, #1293, #1294: `0x2dd930`, `0x2ddbd0`, `0x2f3920`, `0x2f3d00`, `0x2f63d0`, `0x2f6db0`, `0x2fd260`, `0x30d480`, `0x30df80`, `0x3124c0`, `0x312fe0`, `0x315340`, `0x316dd0` and `0x31c7d0` match.

## 2026-11-17: 10676 functions match

```
matched 10676 of 11326 game functions (2066727 of 2786206 bytes, 74.18%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

0 new matches, none lost:
- @andrewnakas's #1283, #1284, #1286: closer scores and notes, no new match.

## 2026-11-17: 10676 functions match

```
matched 10676 of 11326 game functions (2066727 of 2786206 bytes, 74.18%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

6 new matches, none lost:
- Machine 3's batch 293 (#1282): `0x785d0`, `0xfdad0`, `0x133520`, `0x1ced00`, `0x269040` and `0x2c6b65` match.

## 2026-11-17: 10670 functions match

```
matched 10670 of 11326 game functions (2063487 of 2786206 bytes, 74.06%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

0 new matches, none lost:
- @averycpawelek's #1199: closer scores and notes, no new match.

## 2026-11-17: 10670 functions match

```
matched 10670 of 11326 game functions (2063487 of 2786206 bytes, 74.06%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

5 new matches, none lost:
- @coldspear's #1281: `0x158f0`, `0x159b0`, `0x15a60`, `0x1d0e0` and `0x129aa0` match.

## 2026-11-17: 10665 functions match

```
matched 10665 of 11326 game functions (2061367 of 2786206 bytes, 73.98%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

0 new matches, none lost:
- @ccgman123's #1194: closer scores and notes, no new match.

## 2026-11-17: 10665 functions match

```
matched 10665 of 11326 game functions (2061367 of 2786206 bytes, 73.98%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

3 new matches, none lost:
- Machine 3's batch 292 (#1279): `0x6ae20`, `0x132d60` and `0x173130` match.

## 2026-11-17: 10662 functions match

```
matched 10662 of 11326 game functions (2060404 of 2786206 bytes, 73.95%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

8 new matches, none lost:
- Machine 3's batch 291 (#1278): `0x41640`, `0x805e0`, `0xcaa60`, `0xcc810`, `0xe7900`, `0x1d3fc0`, `0x2136c0` and `0x291ea0` match.

## 2026-11-17: 10654 functions match

```
matched 10654 of 11326 game functions (2054373 of 2786206 bytes, 73.73%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

0 new matches, none lost:
- @coldspear's #1277: closer scores and notes, no new match.

## 2026-11-17: 10654 functions match

```
matched 10654 of 11326 game functions (2054373 of 2786206 bytes, 73.73%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, none lost:
- @coldspear's #1275: `0x2cb350` match.

## 2026-11-17: 10653 functions match

```
matched 10653 of 11326 game functions (2054229 of 2786206 bytes, 73.73%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, none lost:
- @coldspear's #1273: `0x2758b0` match.

## 2026-11-17: 10652 functions match

```
matched 10652 of 11326 game functions (2053822 of 2786206 bytes, 73.71%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

2 new matches, 0x41640 lost, the layout-only /GL match the maintainer accepted losing on 11-04:
- @coldspear's #1271: `0x1f070` and `0x4d830` match.

## 2026-11-17: 10651 functions match

```
matched 10651 of 11326 game functions (2053692 of 2786206 bytes, 73.71%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

2 new matches, none lost:
- Machine 3's batch 290 (#1270): `0x41640` and `0x152660` match.

## 2026-11-17: 10649 functions match

```
matched 10649 of 11326 game functions (2052040 of 2786206 bytes, 73.65%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, none lost:
- @coldspear's #1269: `0xf62f0` match.

## 2026-11-17: 10648 functions match

```
matched 10648 of 11326 game functions (2051151 of 2786206 bytes, 73.62%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, none lost:
- @coldspear's #1267: `0x1c8d20` match.

## 2026-11-17: 10647 functions match

```
matched 10647 of 11326 game functions (2050948 of 2786206 bytes, 73.61%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

0 new matches, none lost:
- @andrewnakas's #1265: closer scores and notes, no new match.

## 2026-11-17: 10647 functions match

```
matched 10647 of 11326 game functions (2050948 of 2786206 bytes, 73.61%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, none lost:
- @coldspear's #1264: `0x174420` match.

## 2026-11-17: 10646 functions match

```
matched 10646 of 11326 game functions (2049568 of 2786206 bytes, 73.56%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, lost 0x41640 only (the link-order-fragile function the maintainer accepted losing on 11-04):
- @andrewnakas's #1262: `0x2285d0` match.

## 2026-11-17: 10646 functions match

```
matched 10646 of 11326 game functions (2049982 of 2786206 bytes, 73.58%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, none lost:
- Machine 3's batch 289 (#1263): `0x1c50c0` match.

## 2026-11-17: 10645 functions match

```
matched 10645 of 11326 game functions (2049730 of 2786206 bytes, 73.57%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

0 new matches, none lost:
- @coldspear's #1260: closer scores and notes, no new match.

## 2026-11-17: 10645 functions match

```
matched 10645 of 11326 game functions (2049730 of 2786206 bytes, 73.57%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, none lost:
- @andrewnakas's #1259: `0x1a54a0` match.

## 2026-11-17: 10644 functions match

```
matched 10644 of 11326 game functions (2049201 of 2786206 bytes, 73.55%)
matched 1393 of 1436 physics library functions (235288 of 290362 bytes, 81.03%)
```

1 new matches, none lost:
- @andrewnakas's #1257: `0x2f3030` match.

## 2026-11-17: 10644 functions match

```
matched 10644 of 11326 game functions (2049201 of 2786206 bytes, 73.55%)
matched 1392 of 1436 physics library functions (233001 of 290362 bytes, 80.25%)
```

0 new matches, none lost:
- @andrewnakas's #1256: closer scores and notes, no new match.

## 2026-11-17: 10644 functions match

```
matched 10644 of 11326 game functions (2049201 of 2786206 bytes, 73.55%)
matched 1392 of 1436 physics library functions (233001 of 290362 bytes, 80.25%)
```

2 new matches, none lost:
- @andrewnakas's #1253, @andrewnakas's #1254, @coldspear's #1255: `0x300290` and `0x309b50` match.

## 2026-11-16: 10644 functions match

```
matched 10644 of 11326 game functions (2049201 of 2786206 bytes, 73.55%)
matched 1390 of 1436 physics library functions (228497 of 290362 bytes, 78.69%)
```

2 new matches, none lost:
- @andrewnakas's #1246: `0x306f80` and `0x307840` match.

## 2026-11-16: 10644 functions match

```
matched 10644 of 11326 game functions (2049201 of 2786206 bytes, 73.55%)
matched 1388 of 1436 physics library functions (226602 of 290362 bytes, 78.04%)
```

2 new matches, none lost:
- @andrewnakas's #1243, #1244, #1245: `0x3009e0` and `0x3072f0` match.

## 2026-11-16: 10644 functions match

```
matched 10644 of 11326 game functions (2049201 of 2786206 bytes, 73.55%)
matched 1386 of 1436 physics library functions (222649 of 290362 bytes, 76.68%)
```

2 new matches, none lost:
- @andrewnakas's #1238, #1239, #1241: `0x2e3b00` and `0x301a60` match.

## 2026-11-16: 10644 functions match

```
matched 10644 of 11326 game functions (2049201 of 2786206 bytes, 73.55%)
matched 1384 of 1436 physics library functions (218403 of 290362 bytes, 75.22%)
```

1 new matches, none lost:
- Machine 3's batch 288 (#1242): `0x6a040` match.

## 2026-11-16: 10643 functions match

```
matched 10643 of 11326 game functions (2048603 of 2786206 bytes, 73.53%)
matched 1384 of 1436 physics library functions (218403 of 290362 bytes, 75.22%)
```

4 new matches, none lost:
- @andrewnakas's #1235, #1236, #1237: `0x2f1b80`, `0x2f1ea0`, `0x2f2130` and `0x2fec10` match.

## 2026-11-16: 10643 functions match

```
matched 10643 of 11326 game functions (2048603 of 2786206 bytes, 73.53%)
matched 1380 of 1436 physics library functions (215347 of 290362 bytes, 74.17%)
```

0 new matches, none lost:
- @andrewnakas's #1234: closer scores and notes, no new match.

## 2026-11-16: 10643 functions match

```
matched 10643 of 11326 game functions (2048603 of 2786206 bytes, 73.53%)
matched 1380 of 1436 physics library functions (215347 of 290362 bytes, 74.17%)
```

2 new matches, none lost:
- @andrewnakas's #1232, #1233: `0x2fe830` and `0x307c40` match.

## 2026-11-16: 10643 functions match

```
matched 10643 of 11326 game functions (2048603 of 2786206 bytes, 73.53%)
matched 1378 of 1436 physics library functions (213511 of 290362 bytes, 73.53%)
```

2 new matches, none lost:
- @andrewnakas's #1229, #1230, #1231: `0xe8c10` and `0x306400` match.

## 2026-11-16: 10642 functions match

```
matched 10642 of 11326 game functions (2048354 of 2786206 bytes, 73.52%)
matched 1377 of 1436 physics library functions (213128 of 290362 bytes, 73.40%)
```

0 new matches, none lost:
- @andrewnakas's #1228: closer scores and notes, no new match.

## 2026-11-16: 10642 functions match

```
matched 10642 of 11326 game functions (2048354 of 2786206 bytes, 73.52%)
matched 1377 of 1436 physics library functions (213128 of 290362 bytes, 73.40%)
```

2 new matches, none lost:
- @andrewnakas's #1226, #1227: `0x316110` and `0x319230` match.

## 2026-11-16: 10642 functions match

```
matched 10642 of 11326 game functions (2048354 of 2786206 bytes, 73.52%)
matched 1375 of 1436 physics library functions (212369 of 290362 bytes, 73.14%)
```

3 new matches, none lost:
- @andrewnakas's #1222, #1225: `0x306b90`, `0x306d00` and `0x3173f0` match.

## 2026-11-16: 10642 functions match

```
matched 10642 of 11326 game functions (2048354 of 2786206 bytes, 73.52%)
matched 1372 of 1436 physics library functions (211166 of 290362 bytes, 72.73%)
```

4 new matches, none lost:
- @andrewnakas's #1216, #1221, #1223, #1224: `0x2ff210`, `0x2ff570`, `0x3008d0` and `0x307f90` match.

## 2026-11-16: 10642 functions match

```
matched 10642 of 11326 game functions (2048354 of 2786206 bytes, 73.52%)
matched 1368 of 1436 physics library functions (209010 of 290362 bytes, 71.98%)
```

4 new matches, none lost:
- @andrewnakas's #1212, #1213, #1214, #1215, #1217, #1218, #1219: `0x2e5590`, `0x2fe350`, `0x3028c0` and `0x30ae70` match.

## 2026-11-16: 10642 functions match

```
matched 10642 of 11326 game functions (2048354 of 2786206 bytes, 73.52%)
matched 1364 of 1436 physics library functions (207446 of 290362 bytes, 71.44%)
```

3 new matches, none lost:
- Machine 3's batch 287 (#1220): `0x684e0`, `0xc92c0` and `0x21cc60` match.

## 2026-11-16: 10639 functions match

```
matched 10639 of 11326 game functions (2046739 of 2786206 bytes, 73.46%)
matched 1364 of 1436 physics library functions (207446 of 290362 bytes, 71.44%)
```

0 new matches, none lost:
- @andrewnakas's #1064, @ccgman123's #1202, @ccgman123's #1203: closer scores and notes, no new match.

## 2026-11-16: 10639 functions match

```
matched 10639 of 11326 game functions (2046739 of 2786206 bytes, 73.46%)
matched 1364 of 1436 physics library functions (207446 of 290362 bytes, 71.44%)
```

8 new matches, none lost:
- @andrewnakas's #1210, #1211: `0x22c830`, `0x2e0350`, `0x2ea410`, `0x2ea530`, `0x2ea830`, `0x2ec3d0`, `0x312800` and `0x317d90` match.

## 2026-11-16: 10639 functions match

```
matched 10639 of 11326 game functions (2046739 of 2786206 bytes, 73.46%)
matched 1356 of 1436 physics library functions (201860 of 290362 bytes, 69.52%)
```

0 new matches, none lost:
- @ccgman123's #1207, @andrewnakas's #1208, @andrewnakas's #1209: closer scores and notes, no new match.

## 2026-11-16: 10639 functions match

```
matched 10639 of 11326 game functions (2046739 of 2786206 bytes, 73.46%)
matched 1356 of 1436 physics library functions (201860 of 290362 bytes, 69.52%)
```

0 new matches, none lost:
- @ccgman123's #1205, #1206: closer scores and notes, no new match.

## 2026-11-16: 10639 functions match

```
matched 10639 of 11326 game functions (2046739 of 2786206 bytes, 73.46%)
matched 1356 of 1436 physics library functions (201860 of 290362 bytes, 69.52%)
```

2 new matches, none lost:
- @andrewnakas's #1204: `0x2daae0` and `0x31bc90` match.

## 2026-11-16: 10639 functions match

```
matched 10639 of 11326 game functions (2046739 of 2786206 bytes, 73.46%)
matched 1354 of 1436 physics library functions (201109 of 290362 bytes, 69.26%)
```

1 new matches, none lost:
- @andrewnakas's #1201: `0x318bb0` match.

## 2026-11-16: 10639 functions match

```
matched 10639 of 11326 game functions (2046739 of 2786206 bytes, 73.46%)
matched 1353 of 1436 physics library functions (201021 of 290362 bytes, 69.23%)
```

2 new matches, none lost:
- Machine 3's batch 286 (#1200): `0x1a73c0` and `0x1ab4b0` match.

## 2026-11-16: 10637 functions match

```
matched 10637 of 11326 game functions (2046167 of 2786206 bytes, 73.44%)
matched 1353 of 1436 physics library functions (201021 of 290362 bytes, 69.23%)
```

4 new matches, none lost:
- Machine 3's batch 285 (#1198): `0x73530`, `0x219070`, `0x2192b0` and `0x219310` match.

## 2026-11-16: 10633 functions match

```
matched 10633 of 11326 game functions (2045310 of 2786206 bytes, 73.41%)
matched 1353 of 1436 physics library functions (201021 of 290362 bytes, 69.23%)
```

0 new matches, none lost:
- @ccgman123's #1197: closer scores and notes, no new match.

## 2026-11-16: 10633 functions match

```
matched 10633 of 11326 game functions (2045310 of 2786206 bytes, 73.41%)
matched 1353 of 1436 physics library functions (201021 of 290362 bytes, 69.23%)
```

1 new matches, none lost:
- Machine 3's batch 284 (#1196): `0x1fd20` match.

## 2026-11-16: 10632 functions match

```
matched 10632 of 11326 game functions (2043375 of 2786206 bytes, 73.34%)
matched 1353 of 1436 physics library functions (201021 of 290362 bytes, 69.23%)
```

0 new matches, none lost:
- @andrewnakas's #1195: closer scores and notes, no new match.

## 2026-11-15: 10632 functions match

```
matched 10632 of 11326 game functions (2043375 of 2786206 bytes, 73.34%)
matched 1353 of 1436 physics library functions (201021 of 290362 bytes, 69.23%)
```

0 new matches, none lost:
- @ccgman123's #1193: closer scores and notes, no new match.

## 2026-11-15: 10632 functions match

```
matched 10632 of 11326 game functions (2043375 of 2786206 bytes, 73.34%)
matched 1353 of 1436 physics library functions (201021 of 290362 bytes, 69.23%)
```

1 new matches, none lost:
- Machine 3's batch 283 (#1192): `0xf1f80` match.

## 2026-11-15: 10631 functions match

```
matched 10631 of 11326 game functions (2042384 of 2786206 bytes, 73.30%)
matched 1353 of 1436 physics library functions (201021 of 290362 bytes, 69.23%)
```

1 new matches, none lost:
- @andrewnakas's #1187: `0x31bbd0` match.

## 2026-11-15: 10631 functions match

```
matched 10631 of 11326 game functions (2042384 of 2786206 bytes, 73.30%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

0 new matches, none lost:
- @coldspear's #1191: closer scores and notes, no new match.

## 2026-11-15: 10631 functions match

```
matched 10631 of 11326 game functions (2042384 of 2786206 bytes, 73.30%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

1 new matches, none lost:
- Machine 3's batch 282 (#1190): `0x1f38c0` match.

## 2026-11-15: 10630 functions match

```
matched 10630 of 11326 game functions (2040976 of 2786206 bytes, 73.25%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

1 new matches, none lost:
- Machine 3's batch 281 (#1189): `0x2b9b10` match.

## 2026-11-15: 10629 functions match

```
matched 10629 of 11326 game functions (2039460 of 2786206 bytes, 73.20%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

1 new matches, none lost:
- Machine 3's batch 279 (#1188): `0x12d6d0` match.

## 2026-11-15: 10628 functions match

```
matched 10628 of 11326 game functions (2038992 of 2786206 bytes, 73.18%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

0 new matches, none lost:
- @andrewnakas's #1186: closer scores and notes, no new match.

## 2026-11-15: 10628 functions match

```
matched 10628 of 11326 game functions (2038992 of 2786206 bytes, 73.18%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

3 new matches, none lost:
- Machine 3's batch 278 (#1185): `0xc2d00`, `0x1bf0f0` and `0x25f7b0` match.

## 2026-11-15: 10625 functions match

```
matched 10625 of 11326 game functions (2036701 of 2786206 bytes, 73.10%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

1 new matches, none lost:
- Machine 3's batch 277 (#1184): `0x1e9ce0` match.

## 2026-11-14: 10624 functions match

```
matched 10624 of 11326 game functions (2036441 of 2786206 bytes, 73.09%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

0 new matches, none lost:
- @ccgman123's #1183: closer scores and notes, no new match.

## 2026-11-14: 10624 functions match

```
matched 10624 of 11326 game functions (2036441 of 2786206 bytes, 73.09%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

1 new matches, none lost:
- @BrassMonkey71's #1182: `0xf1320` match.

## 2026-11-14: 10623 functions match

```
matched 10623 of 11326 game functions (2036352 of 2786206 bytes, 73.09%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

0 new matches, none lost:
- @ccgman123's #1169: closer scores and notes, no new match.

## 2026-11-14: 10623 functions match

```
matched 10623 of 11326 game functions (2036352 of 2786206 bytes, 73.09%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

1 new matches, none lost:
- @BrassMonkey71's #1164: `0x685f0` match.

## 2026-11-14: 10623 functions match

```
matched 10623 of 11326 game functions (2037266 of 2786206 bytes, 73.12%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

1 new matches, none lost:
- Machine 3's batch 276 (#1181): `0x55810` match.

## 2026-11-14: 10622 functions match

```
matched 10622 of 11326 game functions (2036996 of 2786206 bytes, 73.11%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

0 new matches, none lost:
- @ccgman123's #1180: closer scores and notes, no new match.

## 2026-11-14: 10622 functions match

```
matched 10622 of 11326 game functions (2036996 of 2786206 bytes, 73.11%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

0 new matches, none lost:
- @ccgman123's #1179: closer scores and notes, no new match.

## 2026-11-14: 10622 functions match

```
matched 10622 of 11326 game functions (2036996 of 2786206 bytes, 73.11%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

0 new matches, none lost:
- @ccgman123's #1177: closer scores and notes, no new match.

## 2026-11-14: 10622 functions match

```
matched 10622 of 11326 game functions (2036996 of 2786206 bytes, 73.11%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

0 new matches, none lost:
- @ccgman123's #1168: closer scores and notes, no new match.

## 2026-11-14: 10622 functions match

```
matched 10622 of 11326 game functions (2036996 of 2786206 bytes, 73.11%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

2 new matches, none lost:
- Machine 3's batch 275 (#1178): `0xc6b90` and `0x15adb0` match.

## 2026-11-14: 10620 functions match

```
matched 10620 of 11326 game functions (2036228 of 2786206 bytes, 73.08%)
matched 1352 of 1436 physics library functions (200891 of 290362 bytes, 69.19%)
```

7 new matches, none lost:
- @andrewnakas's #1172: `0x2de0f0`, `0x2ef3b0`, `0x2ef6e0`, `0x2ef7f0`, `0x308910`, `0x311e40` and `0x315950` match.

## 2026-11-14: 10620 functions match

```
matched 10620 of 11326 game functions (2036228 of 2786206 bytes, 73.08%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

0 new matches, none lost:
- @ccgman123's #1176: closer scores and notes, no new match.

## 2026-11-14: 10620 functions match

```
matched 10620 of 11326 game functions (2036228 of 2786206 bytes, 73.08%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

0 new matches, none lost:
- @ccgman123's #1175: closer scores and notes, no new match.

## 2026-11-14: 10620 functions match

```
matched 10620 of 11326 game functions (2036228 of 2786206 bytes, 73.08%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

0 new matches, none lost:
- @ccgman123's #1174: closer scores and notes, no new match.

## 2026-11-14: 10620 functions match

```
matched 10620 of 11326 game functions (2036228 of 2786206 bytes, 73.08%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

0 new matches, none lost:
- @ccgman123's #1173: closer scores and notes, no new match.

## 2026-11-14: 10620 functions match

```
matched 10620 of 11326 game functions (2036228 of 2786206 bytes, 73.08%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

4 new matches, none lost:
- Machine 3's batch 274 (#1171): `0xc2d00`, `0xd74e0`, `0x17d9a0` and `0x1b81c0` match.

## 2026-11-14: 10616 functions match

```
matched 10616 of 11326 game functions (2032419 of 2786206 bytes, 72.95%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

0 new matches, none lost:
- @ccgman123's #1170: closer scores and notes, no new match.

## 2026-11-14: 10616 functions match

```
matched 10616 of 11326 game functions (2032419 of 2786206 bytes, 72.95%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

2 new matches, none lost:
- @BrassMonkey71's #1167: `0x35b00` and `0x4b220` match.

## 2026-11-13: 10614 functions match

```
matched 10614 of 11326 game functions (2032102 of 2786206 bytes, 72.93%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

0 new matches, none lost:
- @ccgman123's #1166: closer scores and notes, no new match.

## 2026-11-13: 10614 functions match

```
matched 10614 of 11326 game functions (2032102 of 2786206 bytes, 72.93%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

3 new matches, none lost:
- Machine 3's batch 273 (#1165): `0x4baf0`, `0xd74b0` and `0x14d8b0` match.

## 2026-11-13: 10611 functions match

```
matched 10611 of 11326 game functions (2030311 of 2786206 bytes, 72.87%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

2 new matches, none lost:
- Machine 3's batch 272 (#1163): `0x203bf0` and `0x2141f0` match.

## 2026-11-13: 10609 functions match

```
matched 10609 of 11326 game functions (2028392 of 2786206 bytes, 72.80%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

1 new matches, none lost:
- @BrassMonkey71's #1157: `0x1c8700` match.

## 2026-11-13: 10608 functions match

```
matched 10608 of 11326 game functions (2027958 of 2786206 bytes, 72.79%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

5 new matches, none lost:
- Machine 3's batch 271 (#1162): `0x9cca0`, `0xb6000`, `0x100b80`, `0x1e3b60` and `0x225ab0` match.

## 2026-11-13: 10603 functions match

```
matched 10603 of 11326 game functions (2025062 of 2786206 bytes, 72.68%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

1 new matches, none lost:
- @ccgman123's #1160: `0x869a0` match.

## 2026-11-13: 10602 functions match

```
matched 10602 of 11326 game functions (2024810 of 2786206 bytes, 72.67%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

5 new matches, none lost:
- Machine 3's batch 270 (#1161): `0x925c0`, `0xdae60`, `0xdb760`, `0x1c3d30` and `0x1e6360` match.

## 2026-11-13: 10597 functions match

```
matched 10597 of 11326 game functions (2022110 of 2786206 bytes, 72.58%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

1 new matches, none lost:
- @ccgman123's #1159: `0x61ef0` match.

## 2026-11-12: 10596 functions match

```
matched 10596 of 11326 game functions (2021271 of 2786206 bytes, 72.55%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

3 new matches, none lost:
- Machine 3's batch 269 (#1158): `0xd2f90`, `0x245850` and `0x2bdc70` match.

## 2026-11-12: 10593 functions match

```
matched 10593 of 11326 game functions (2020219 of 2786206 bytes, 72.51%)
matched 1345 of 1436 physics library functions (198690 of 290362 bytes, 68.43%)
```

3 new matches, none lost:
- Machine 3's batch 268 (#1156): `0x20fec0`, `0x21d630`, `0x23675a`, `0x2ef4b0` and `0x2ef5d0` match.

## 2026-11-12: 10590 functions match

```
matched 10590 of 11326 game functions (2018970 of 2786206 bytes, 72.46%)
matched 1343 of 1436 physics library functions (198146 of 290362 bytes, 68.24%)
```

9 new matches, none lost:
- Machine 3's batch 267 (#1155): `0x6a8a0`, `0x80e10`, `0x862e0`, `0x12d400`, `0x14cad0`, `0x18f260`, `0x194160`, `0x199740` and `0x1beb70` match.

## 2026-11-12: 10582 functions match

```
matched 10582 of 11326 game functions (2016822 of 2786206 bytes, 72.39%)
matched 1339 of 1436 physics library functions (196373 of 290362 bytes, 67.63%)
```

2 new matches, none lost:
- Machine 3's batch 263 (#1152): `0xa17d0` and `0x24f6b0` match.

## 2026-11-12: 10580 functions match

```
matched 10580 of 11326 game functions (2016445 of 2786206 bytes, 72.37%)
matched 1339 of 1436 physics library functions (196373 of 290362 bytes, 67.63%)
```

1 new matches, none lost:
- Machine 3's batch 262 (#1151): `0xca700` match.

## 2026-11-12: 10579 functions match

```
matched 10579 of 11326 game functions (2015591 of 2786206 bytes, 72.34%)
matched 1339 of 1436 physics library functions (196373 of 290362 bytes, 67.63%)
```

4 new matches, none lost:
- Machine 3's batch 261 (#1150): `0xfcea0`, `0xfd740`, `0x263210` and `0x26fc80` match.

## 2026-11-11: 10575 functions match

```
matched 10575 of 11326 game functions (2013369 of 2786206 bytes, 72.26%)
matched 1339 of 1436 physics library functions (196373 of 290362 bytes, 67.63%)
```

1 new matches, none lost:
- Machine 3's batch 260 (#1149): `0x183670` and `0x3175e0` match.

## 2026-11-11: 10574 functions match

```
matched 10574 of 11326 game functions (2012702 of 2786206 bytes, 72.24%)
matched 1337 of 1436 physics library functions (195249 of 290362 bytes, 67.24%)
```

1 new matches, none lost:
- Machine 3's batch 258 (#1147): `0x249170` match.

## 2026-11-11: 10573 functions match

```
matched 10573 of 11326 game functions (2010354 of 2786206 bytes, 72.15%)
matched 1337 of 1436 physics library functions (195249 of 290362 bytes, 67.24%)
```

3 new matches, none lost:
- @ccgman123's #1126, #1139, #1142: `0x755d0`, `0x1de6d0` and `0x2de0a0` match.

## 2026-11-11: 10571 functions match

```
matched 10571 of 11326 game functions (2009102 of 2786206 bytes, 72.11%)
matched 1336 of 1436 physics library functions (195184 of 290362 bytes, 67.22%)
```

2 new matches, none lost:
- Machine 3's batch 256 (#1143): `0xce0c0` and `0xd9d60` match.

## 2026-11-11: 10569 functions match

```
matched 10569 of 11326 game functions (2007908 of 2786206 bytes, 72.07%)
matched 1336 of 1436 physics library functions (195184 of 290362 bytes, 67.22%)
```

1 new matches, none lost:
- Machine 3's batch 255 (#1141): `0xd6a70` match.

## 2026-11-11: 10568 functions match

```
matched 10568 of 11326 game functions (2007784 of 2786206 bytes, 72.06%)
matched 1336 of 1436 physics library functions (195184 of 290362 bytes, 67.22%)
```

5 new matches, none lost:
- Machine 3's batch 254 (#1140): `0xc8bb0`, `0x14b6a0`, `0x159880`, `0x201520`, `0x271630` and `0x3728c0` match.

## 2026-11-10: 10563 functions match

```
matched 10563 of 11326 game functions (2001942 of 2786206 bytes, 71.85%)
matched 1336 of 1436 physics library functions (195184 of 290362 bytes, 67.22%)
```

52 new matches, none lost:
- @averycpawelek's #1136: `0x2e5e70`, `0x313810`, `0x313ef0`, `0x3140b0`, `0x3140e0`, `0x314220`, `0x314270`, `0x3142c0`, `0x314370`, `0x314380`, `0x3146e0`, `0x314710`, `0x3147c0`, `0x314850`, `0x314880`, `0x3149e0`, `0x314b00`, `0x314b40`, `0x314ba0`, `0x314bb0`, `0x314c20`, `0x314c80`, `0x314cd0`, `0x314ef0`, `0x314f90`, `0x314fc0`, `0x315280`, `0x3153c0`, `0x315440`, `0x315510`, `0x3155d0`, `0x315610`, `0x3156c0`, `0x3156d0`, `0x315700`, `0x315740`, `0x317950`, `0x318fb0`, `0x3190a0`, `0x319110`, `0x319190`, `0x3191c0`, `0x3192d0`, `0x31ad80`, `0x31b9e0`, `0x31c000`, `0x31c0c0`, `0x31c0d0`, `0x31c4a0`, `0x31c4f0`, `0x31c540` and `0x372500` match.

## 2026-11-10: 10564 functions match

```
matched 10564 of 11326 game functions (2002524 of 2786206 bytes, 71.87%)
matched 1285 of 1436 physics library functions (187763 of 290362 bytes, 64.67%)
```

18 new matches, none lost:
- @averycpawelek's #1134, #1135: `0x2d8780`, `0x2e5a90`, `0x2e63a0`, `0x2e6d70`, `0x2e6e90`, `0x2e7030`, `0x2e71f0`, `0x2e7370`, `0x2e7510`, `0x2e7710`, `0x2e90b0`, `0x2f4440`, `0x2f4f00`, `0x2f5960`, `0x2fd430`, `0x30b340`, `0x30dce0` and `0x30f380` match.

## 2026-11-10: 10564 functions match

```
matched 10564 of 11326 game functions (2002524 of 2786206 bytes, 71.87%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 253 (#1138): `0x7fe90`, `0x267c50`, `0x3720c0` and `0x372a80` match.

## 2026-11-10: 10562 functions match

```
matched 10562 of 11326 game functions (1999403 of 2786206 bytes, 71.76%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @BrassMonkey71's #959: closer scores and notes, no new match.

## 2026-11-10: 10562 functions match

```
matched 10562 of 11326 game functions (1999403 of 2786206 bytes, 71.76%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

9 new matches, none lost:
- Machine 3's batch 252 (#1133): `0x41640`, `0x865d0`, `0xc5460`, `0x12a9d0`, `0x1883e0`, `0x21c190`, `0x21cb90`, `0x220b90` and `0x223080` match.

## 2026-11-10: 10553 functions match

```
matched 10553 of 11326 game functions (1994510 of 2786206 bytes, 71.59%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @alosec's #961, @andrewnakas's #1006: closer scores and notes, no new match.

## 2026-11-10: 10553 functions match

```
matched 10553 of 11326 game functions (1994510 of 2786206 bytes, 71.59%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

6 new matches, none lost:
- Machine 3's batch 251 (#1132): `0x67e30`, `0x9c610`, `0xd03e0`, `0x1c54b0`, `0x23a430` and `0x290e20` match.

## 2026-11-10: 10548 functions match

```
matched 10548 of 11326 game functions (1993091 of 2786206 bytes, 71.53%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

6 new matches, none lost:
- Machine 3's batch 250 (#1125): `0x41640`, `0xc42e0`, `0xc9d00`, `0xccf20`, `0xceb30` and `0x15b650` match.

## 2026-11-10: 10542 functions match

```
matched 10542 of 11326 game functions (1990631 of 2786206 bytes, 71.45%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 249 (#1124): `0xf6670` and `0x2c9ff4` match.

## 2026-11-10: 10540 functions match

```
matched 10540 of 11326 game functions (1989113 of 2786206 bytes, 71.39%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 248 (#1123): `0x91bd0` match.

## 2026-11-10: 10539 functions match

```
matched 10539 of 11326 game functions (1988601 of 2786206 bytes, 71.37%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 247 (#1122): `0xec330` and `0x22d456` match.

## 2026-11-09: 10537 functions match

```
matched 10537 of 11326 game functions (1988361 of 2786206 bytes, 71.36%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 246 (#1121): `0xe8720`, `0x2403b0` and `0x256bd0` match.

## 2026-11-09: 10534 functions match

```
matched 10534 of 11326 game functions (1985771 of 2786206 bytes, 71.27%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 245 (#1120): `0xa9820` and `0xa99f0` match.

## 2026-11-09: 10532 functions match

```
matched 10532 of 11326 game functions (1985516 of 2786206 bytes, 71.26%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 244 (#1119): `0x1e9140`, `0x22ebc3`, `0x22ec1b`, `0x2c8f56` and `0x2c8fb4` match.

## 2026-11-09: 10527 functions match

```
matched 10527 of 11326 game functions (1983992 of 2786206 bytes, 71.21%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 243 (#1118): `0xdef60`, `0x179880` and `0x256300` match.

## 2026-11-09: 10524 functions match

```
matched 10524 of 11326 game functions (1981079 of 2786206 bytes, 71.10%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 242 (#1117): `0x39a80`, `0x712d0`, `0x150e30` and `0x1b1a90` match.

## 2026-11-08: 10520 functions match

```
matched 10520 of 11326 game functions (1978459 of 2786206 bytes, 71.01%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 241 (#1116): `0xedff0` match.

## 2026-11-08: 10519 functions match

```
matched 10519 of 11326 game functions (1978305 of 2786206 bytes, 71.00%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 240 (#1114): `0x11bd60` match.

## 2026-11-07: 10518 functions match

```
matched 10518 of 11326 game functions (1978213 of 2786206 bytes, 71.00%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 238 (#1113): `0x56c60`, `0x57eb0` and `0x174a30` match.

## 2026-11-07: 10515 functions match

```
matched 10515 of 11326 game functions (1975203 of 2786206 bytes, 70.89%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 237 (#1112): `0x204b20` match.

## 2026-11-07: 10514 functions match

```
matched 10514 of 11326 game functions (1974827 of 2786206 bytes, 70.88%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 236 (#1111): `0xc2d00`, `0xe8de0`, `0xe9190` and `0xfff40` match.

## 2026-11-07: 10510 functions match

```
matched 10510 of 11326 game functions (1972447 of 2786206 bytes, 70.79%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 234 (#1110): `0x3a550`, `0x4c450`, `0x201ea0` and `0x2675f0` match.

## 2026-11-07: 10506 functions match

```
matched 10506 of 11326 game functions (1970593 of 2786206 bytes, 70.73%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, with `0xc2d00` lost (its match comes and goes with the whole-image /GL build, a loss the maintainer accepted on 11-05):
- @BrassMonkey71's #937, @coldspear's #946: `0xdc0a0`, `0x1f7c70` and `0x26fe90` match.

## 2026-11-06: 10504 functions match

```
matched 10504 of 11326 game functions (1969590 of 2786206 bytes, 70.69%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 233 (#1108): `0x1afb30` and `0x1b89d0` match.

## 2026-11-06: 10502 functions match

```
matched 10502 of 11326 game functions (1968877 of 2786206 bytes, 70.67%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1107: closer scores and notes, no new match.

## 2026-11-06: 10502 functions match

```
matched 10502 of 11326 game functions (1968877 of 2786206 bytes, 70.67%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 232 (#1105): `0x1c95d0` match.

## 2026-11-06: 10501 functions match

```
matched 10501 of 11326 game functions (1968280 of 2786206 bytes, 70.64%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1104: closer scores and notes, no new match.

## 2026-11-06: 10501 functions match

```
matched 10501 of 11326 game functions (1968280 of 2786206 bytes, 70.64%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1102: closer scores and notes, no new match.

## 2026-11-06: 10501 functions match

```
matched 10501 of 11326 game functions (1968280 of 2786206 bytes, 70.64%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1100: closer scores and notes, no new match.

## 2026-11-06: 10501 functions match

```
matched 10501 of 11326 game functions (1968280 of 2786206 bytes, 70.64%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 231 (#1099): `0x152f80` match.

## 2026-11-06: 10500 functions match

```
matched 10500 of 11326 game functions (1966288 of 2786206 bytes, 70.57%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @coldspear's #1097: `0xc2d00` match.

## 2026-11-06: 10499 functions match

```
matched 10499 of 11326 game functions (1965261 of 2786206 bytes, 70.54%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 230 (#1095): `0x23d260` match.

## 2026-11-06: 10498 functions match

```
matched 10498 of 11326 game functions (1963935 of 2786206 bytes, 70.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1094: closer scores and notes, no new match.

## 2026-11-06: 10498 functions match

```
matched 10498 of 11326 game functions (1963935 of 2786206 bytes, 70.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1092: closer scores and notes, no new match.

## 2026-11-06: 10498 functions match

```
matched 10498 of 11326 game functions (1963935 of 2786206 bytes, 70.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1091: closer scores and notes, no new match.

## 2026-11-06: 10498 functions match

```
matched 10498 of 11326 game functions (1963935 of 2786206 bytes, 70.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1089: closer scores and notes, no new match.

## 2026-11-06: 10498 functions match

```
matched 10498 of 11326 game functions (1963935 of 2786206 bytes, 70.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 229 (#1088): `0x44c90`, `0x45560` and `0x1ac610` match.

## 2026-11-05: 10495 functions match

```
matched 10495 of 11326 game functions (1961593 of 2786206 bytes, 70.40%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1087: closer scores and notes, no new match.

## 2026-11-05: 10495 functions match

```
matched 10495 of 11326 game functions (1961593 of 2786206 bytes, 70.40%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 228 (#1086): `0xf1cd0`, `0x131030`, `0x14af40`, `0x151ea0` and `0x1a3dfe` match.

## 2026-11-05: 10490 functions match

```
matched 10490 of 11326 game functions (1957374 of 2786206 bytes, 70.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1077: closer scores and notes, no new match.

## 2026-11-05: 10490 functions match

```
matched 10490 of 11326 game functions (1957374 of 2786206 bytes, 70.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1084: closer scores and notes, no new match.

## 2026-11-05: 10490 functions match

```
matched 10490 of 11326 game functions (1957374 of 2786206 bytes, 70.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1082: closer scores and notes, no new match.

## 2026-11-05: 10490 functions match

```
matched 10490 of 11326 game functions (1957374 of 2786206 bytes, 70.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1081: closer scores and notes, no new match.

## 2026-11-05: 10490 functions match

```
matched 10490 of 11326 game functions (1957374 of 2786206 bytes, 70.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

11 new matches, none lost:
- Machine 3's batch 227 (#1079): `0x59e50`, `0x5cb80`, `0x60400`, `0xe3c90`, `0x1396c7`, `0x151320`, `0x1529a0`, `0x15f3a0`, `0x1f19c0`, `0x21ece0` and `0x29a190` match.

## 2026-11-05: 10480 functions match

```
matched 10480 of 11326 game functions (1945371 of 2786206 bytes, 69.82%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

15 new matches, none lost:
- Machine 3's batch 226 (#1078): `0x19ca0`, `0x9d450`, `0xb7060`, `0xbab40`, `0xd6800`, `0x163db0`, `0x1786f0`, `0x1c19b0`, `0x1d5940`, `0x1d6630`, `0x1ef3e0`, `0x247fd0`, `0x26d100`, `0x29c860` and `0x2bc1f0` match.

## 2026-11-05: 10466 functions match

```
matched 10466 of 11326 game functions (1933984 of 2786206 bytes, 69.41%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1076: closer scores and notes, no new match.

## 2026-11-05: 10466 functions match

```
matched 10466 of 11326 game functions (1933984 of 2786206 bytes, 69.41%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 225 (#1074): `0x2df00` and `0x248df0` match.

## 2026-11-05: 10464 functions match

```
matched 10464 of 11326 game functions (1932368 of 2786206 bytes, 69.35%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

12 new matches, none lost:
- Machine 3's batch 224 (#1073): `0x1ddd0`, `0x98fb0`, `0x121fc0`, `0x133f70`, `0x192530`, `0x1a68a0`, `0x1befd0`, `0x23aea0`, `0x248340`, `0x248970`, `0x26ae30` and `0x278f00` match.

## 2026-11-04: 10452 functions match

```
matched 10452 of 11326 game functions (1926226 of 2786206 bytes, 69.13%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1072: `0x4f7e0` 383 -> 325 (callers `0x4f010` and `0x508d0` also closer), no new match.

## 2026-11-04: 10452 functions match

```
matched 10452 of 11326 game functions (1926226 of 2786206 bytes, 69.13%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @andrewnakas's #1002: three new permuter mutations (single exit, inline helper, field bit test) with tests; tools only, no match change.

## 2026-11-04: 10452 functions match

```
matched 10452 of 11326 game functions (1926226 of 2786206 bytes, 69.13%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

31 new matches, none lost:
- Machine 3's batch 222 (#1071): `0x128c0`, `0x15780`, `0x26880`, `0x27520`, `0x34a90`, `0x34d90`, `0x3e380`, `0x43740`, `0x5ade0`, `0x5e1a0`, `0x86800`, `0x8dd70`, `0xd1850`, `0xe4770`, `0xe6b00`, `0xe9000`, `0xea1f0`, `0xecff0`, `0x109a00`, `0x126c30`, `0x133790`, `0x18c3b0`, `0x1a1e49`, `0x1b0540`, `0x20d570`, `0x242210`, `0x2430a0`, `0x2551f0`, `0x26b900`, `0x2b65b8` and `0x2c0980` match.

## 2026-11-04: 10422 functions match

```
matched 10422 of 11326 game functions (1908165 of 2786206 bytes, 68.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1070: closer scores and notes, no new match.

## 2026-11-04: 10422 functions match

```
matched 10422 of 11326 game functions (1908165 of 2786206 bytes, 68.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 221 (#1069): `0xdb110`, `0x1b69e0` and `0x214f80` match.

## 2026-11-04: 10419 functions match

```
matched 10419 of 11326 game functions (1906870 of 2786206 bytes, 68.44%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1068: closer scores and notes, no new match.

## 2026-11-04: 10419 functions match

```
matched 10419 of 11326 game functions (1906870 of 2786206 bytes, 68.44%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1067: closer scores and notes, no new match.

## 2026-11-04: 10419 functions match

```
matched 10419 of 11326 game functions (1906870 of 2786206 bytes, 68.44%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1065: closer scores and notes, no new match.

## 2026-11-04: 10419 functions match

```
matched 10419 of 11326 game functions (1906870 of 2786206 bytes, 68.44%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1063: closer scores and notes, no new match.

## 2026-11-04: 10419 functions match

```
matched 10419 of 11326 game functions (1906870 of 2786206 bytes, 68.44%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1062: closer scores and notes, no new match.

## 2026-11-04: 10419 functions match

```
matched 10419 of 11326 game functions (1906870 of 2786206 bytes, 68.44%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1060: closer scores and notes, no new match.

## 2026-11-04: 10419 functions match

```
matched 10419 of 11326 game functions (1906870 of 2786206 bytes, 68.44%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1059: closer scores and notes, no new match.

## 2026-11-04: 10419 functions match

```
matched 10419 of 11326 game functions (1906870 of 2786206 bytes, 68.44%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

8 new matches, none lost:
- Machine 3's batch 217 (#1058): `0x6e1e0`, `0x98750`, `0x120220`, `0x147160`, `0x147240`, `0x147320`, `0x1ad6a0` and `0x24cdd8` match.

## 2026-11-04: 10411 functions match

```
matched 10411 of 11326 game functions (1903246 of 2786206 bytes, 68.31%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1057: closer scores and notes, no new match.

## 2026-11-04: 10411 functions match

```
matched 10411 of 11326 game functions (1903246 of 2786206 bytes, 68.31%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1056: closer scores and notes, no new match.

## 2026-11-04: 10411 functions match

```
matched 10411 of 11326 game functions (1903246 of 2786206 bytes, 68.31%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @coldspear's #1055: `0xc49b0` match.

## 2026-11-04: 10410 functions match

```
matched 10410 of 11326 game functions (1901473 of 2786206 bytes, 68.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @@coldspear's #1054: closer scores and notes, no new match.

## 2026-11-04: 10410 functions match

```
matched 10410 of 11326 game functions (1901473 of 2786206 bytes, 68.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @@coldspear's #1053: `0xc5eb0` match.

## 2026-11-04: 10409 functions match

```
matched 10409 of 11326 game functions (1900960 of 2786206 bytes, 68.23%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @@coldspear's #1052: `0xc9e70` match.

## 2026-11-04: 10408 functions match

```
matched 10408 of 11326 game functions (1900386 of 2786206 bytes, 68.21%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- @coldspear's #1050: `0xcb500` and `0xce520` match.

## 2026-11-04: 10406 functions match

```
matched 10406 of 11326 game functions (1899538 of 2786206 bytes, 68.18%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

7 new matches, none lost:
- Machine 3's batch 216 (#1051): `0xdb810`, `0xe4a20`, `0x18bb80`, `0x1a7cc0`, `0x1ea9c0`, `0x1f55e0` and `0x2adb10` match.

## 2026-11-04: 10399 functions match

```
matched 10399 of 11326 game functions (1893553 of 2786206 bytes, 67.96%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @alosec's #858: closer scores and notes, no new match.

## 2026-11-04: 10399 functions match

```
matched 10399 of 11326 game functions (1893553 of 2786206 bytes, 67.96%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1048: closer scores and notes, no new match.

## 2026-11-03: 10399 functions match

```
matched 10399 of 11326 game functions (1893553 of 2786206 bytes, 67.96%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1047: closer scores and notes, no new match.

## 2026-11-03: 10399 functions match

```
matched 10399 of 11326 game functions (1893553 of 2786206 bytes, 67.96%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @alosec's #1009: closer scores and notes, no new match.

## 2026-11-03: 10399 functions match

```
matched 10399 of 11326 game functions (1893553 of 2786206 bytes, 67.96%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @alosec's #1008: closer scores and notes, no new match.

## 2026-11-03: 10399 functions match

```
matched 10399 of 11326 game functions (1893553 of 2786206 bytes, 67.96%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- @coldspear's #1046: `0x1d3d20` and `0x1d83e0` match.

## 2026-11-03: 10397 functions match

```
matched 10397 of 11326 game functions (1892138 of 2786206 bytes, 67.91%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @alosec's #1010: closer scores and notes, no new match.

## 2026-11-03: 10397 functions match

```
matched 10397 of 11326 game functions (1892138 of 2786206 bytes, 67.91%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 215 (#1045): `0x741f0`, `0xcafc0`, `0x1a4441` and `0x2c3680` match.

## 2026-11-03: 10393 functions match

```
matched 10393 of 11326 game functions (1888710 of 2786206 bytes, 67.79%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1042: closer scores and notes, no new match.

## 2026-11-03: 10393 functions match

```
matched 10393 of 11326 game functions (1888710 of 2786206 bytes, 67.79%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 214 (#1041): `0x10e530`, `0x152bf0` and `0x2c3030` match.

## 2026-11-03: 10390 functions match

```
matched 10390 of 11326 game functions (1886207 of 2786206 bytes, 67.70%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 213 (#1040): `0x1251e0` match.

## 2026-11-03: 10389 functions match

```
matched 10389 of 11326 game functions (1886083 of 2786206 bytes, 67.69%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 212 (#1039): `0x3eec0` and `0x41980` match.

## 2026-11-03: 10387 functions match

```
matched 10387 of 11326 game functions (1884565 of 2786206 bytes, 67.64%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @coldspear's #1038: `0x79660` match.

## 2026-11-03: 10386 functions match

```
matched 10386 of 11326 game functions (1884243 of 2786206 bytes, 67.63%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 211 (#1037): `0x127390`, `0x1b85a0` and `0x1bbf40` match.

## 2026-11-03: 10383 functions match

```
matched 10383 of 11326 game functions (1882216 of 2786206 bytes, 67.55%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 210 (#1036): `0x41640` match.

## 2026-11-03: 10382 functions match

```
matched 10382 of 11326 game functions (1881390 of 2786206 bytes, 67.53%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- @coldspear's #1035: `0x78ac0` and `0x79c00` match.

## 2026-11-03: 10380 functions match

```
matched 10380 of 11326 game functions (1880080 of 2786206 bytes, 67.48%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1034: closer scores and notes, no new match.

## 2026-11-03: 10380 functions match

```
matched 10380 of 11326 game functions (1880080 of 2786206 bytes, 67.48%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 209 (#1032): `0x21e0b0` match.

## 2026-11-03: 10379 functions match

```
matched 10379 of 11326 game functions (1879805 of 2786206 bytes, 67.47%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1031: closer scores and notes, no new match.

## 2026-11-03: 10379 functions match

```
matched 10379 of 11326 game functions (1879805 of 2786206 bytes, 67.47%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 208 (#1030): `0xde620` match.

## 2026-11-02: 10378 functions match

```
matched 10378 of 11326 game functions (1878863 of 2786206 bytes, 67.43%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 207 (#1029): `0x1bb3a0` match.

## 2026-11-02: 10377 functions match

```
matched 10377 of 11326 game functions (1878469 of 2786206 bytes, 67.42%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1028: closer scores and notes, no new match.

## 2026-11-02: 10377 functions match

```
matched 10377 of 11326 game functions (1878469 of 2786206 bytes, 67.42%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1027: closer scores and notes, no new match.

## 2026-11-02: 10377 functions match

```
matched 10377 of 11326 game functions (1878469 of 2786206 bytes, 67.42%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 205 (#1026): `0x8b110` match.

## 2026-11-02: 10376 functions match

```
matched 10376 of 11326 game functions (1878265 of 2786206 bytes, 67.41%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 204 (#1024): `0x14560`, `0x47fd0`, `0x18ab70` and `0x1c66a0` match.

## 2026-11-02: 10372 functions match

```
matched 10372 of 11326 game functions (1876780 of 2786206 bytes, 67.36%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 203 (#1023): `0x7b430`, `0x203360`, `0x204ec0` and `0x205010` match.

## 2026-11-02: 10368 functions match

```
matched 10368 of 11326 game functions (1874848 of 2786206 bytes, 67.29%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 202 (#1022): `0x1b1eb0`, `0x1b3ee0`, `0x1c0430` and `0x1e23c0` match.

## 2026-11-02: 10364 functions match

```
matched 10364 of 11326 game functions (1874044 of 2786206 bytes, 67.26%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 201 (#1021): `0x1a1faf` match.

## 2026-11-02: 10363 functions match

```
matched 10363 of 11326 game functions (1873831 of 2786206 bytes, 67.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #1020: closer scores and notes, no new match.

## 2026-11-02: 10363 functions match

```
matched 10363 of 11326 game functions (1873831 of 2786206 bytes, 67.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 200 (#1019): `0x3c270` match.

## 2026-11-02: 10362 functions match

```
matched 10362 of 11326 game functions (1873503 of 2786206 bytes, 67.24%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

9 new matches, none lost:
- Machine 3's batch 198 (#1018): `0x144f0`, `0x44040`, `0x5c720`, `0x65cb0`, `0xbc380`, `0x118510`, `0x15ce70`, `0x223b60` and `0x240ff0` match.

## 2026-11-02: 10353 functions match

```
matched 10353 of 11326 game functions (1868310 of 2786206 bytes, 67.06%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @andrewnakas's #1015, #1016: closer scores and notes, no new match.

## 2026-11-02: 10353 functions match

```
matched 10353 of 11326 game functions (1868310 of 2786206 bytes, 67.06%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 197 (#1014): `0xd6f90` match.

## 2026-11-02: 10352 functions match

```
matched 10352 of 11326 game functions (1867466 of 2786206 bytes, 67.03%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

8 new matches, none lost:
- Machine 3's batch 196 (#1013): `0x117790`, `0x118140`, `0x157de0`, `0x157ed0`, `0x15ac50`, `0x15b7c0`, `0x245ef0` and `0x2aeb20` match.

## 2026-11-02: 10344 functions match

```
matched 10344 of 11326 game functions (1863220 of 2786206 bytes, 66.87%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

10 new matches, none lost:
- Machine 3's batch 195 (#1012): `0x74800`, `0x98150`, `0xea8e0`, `0x126660`, `0x13b390`, `0x17aec0`, `0x17af30`, `0x1d5ec0`, `0x20cbd0` and `0x296d60` match.

## 2026-11-02: 10334 functions match

```
matched 10334 of 11326 game functions (1856361 of 2786206 bytes, 66.63%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

14 new matches, none lost:
- Machine 3's batch 194 (#1011): `0xd72e0`, `0xe1a80`, `0x119c10`, `0x14e200`, `0x1e0dc0`, `0x1fb6f0`, `0x201ad0`, `0x21e230`, `0x23e340`, `0x244de0`, `0x2aefe0`, `0x2af450`, `0x2af800` and `0x2af920` match.

## 2026-11-01: 10320 functions match

```
matched 10320 of 11326 game functions (1847659 of 2786206 bytes, 66.31%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @alosec's #793, #794, #795, #866, #881, #883: closer scores and notes, no new match.

## 2026-11-01: 10320 functions match

```
matched 10320 of 11326 game functions (1847659 of 2786206 bytes, 66.31%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @andrewnakas's #1005: closer scores and notes, no new match.

## 2026-11-01: 10320 functions match

```
matched 10320 of 11326 game functions (1847659 of 2786206 bytes, 66.31%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 193 (#1007): `0xe9370`, `0xe9500` and `0x11c840` match.

## 2026-11-01: 10317 functions match

```
matched 10317 of 11326 game functions (1846665 of 2786206 bytes, 66.28%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #999: closer scores and notes, no new match.

## 2026-11-01: 10317 functions match

```
matched 10317 of 11326 game functions (1846665 of 2786206 bytes, 66.28%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #990, @andrewnakas's #994, @andrewnakas's #998, @andrewnakas's #1000: closer scores and notes, no new match.

## 2026-11-01: 10317 functions match

```
matched 10317 of 11326 game functions (1846665 of 2786206 bytes, 66.28%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 192 (#1001): `0x269870` match.

## 2026-11-01: 10316 functions match

```
matched 10316 of 11326 game functions (1845337 of 2786206 bytes, 66.23%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 191 (#997): `0x3ede0` and `0x1778d0` match.

## 2026-11-01: 10314 functions match

```
matched 10314 of 11326 game functions (1844286 of 2786206 bytes, 66.19%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

8 new matches, none lost:
- Machine 3's batch 190 (#996): `0x20bb0`, `0x2ba10`, `0x336f0`, `0xeac90`, `0x18d4f0`, `0x1c10f0`, `0x239b80` and `0x253339` match.

## 2026-11-01: 10306 functions match

```
matched 10306 of 11326 game functions (1840547 of 2786206 bytes, 66.06%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 189 (#993): `0x7afd0`, `0xbf380`, `0x10b010`, `0x143360` and `0x221a70` match.

## 2026-11-01: 10301 functions match

```
matched 10301 of 11326 game functions (1837937 of 2786206 bytes, 65.97%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 188 (#992): `0x2a2f0`, `0xd88f0`, `0xe7440`, `0xeb090` and `0x1faf80` match.

## 2026-11-01: 10296 functions match

```
matched 10296 of 11326 game functions (1834020 of 2786206 bytes, 65.82%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

15 new matches, none lost:
- Machine 3's batch 187 (#991): `0x31c80`, `0x33400`, `0x335e0`, `0x95840`, `0xc0c80`, `0xde9d0`, `0x13a050`, `0x13c250`, `0x16de20`, `0x187fe0`, `0x1882d0`, `0x20d8c0`, `0x23ac30`, `0x2461a0` and `0x28dab0` match.

## 2026-11-01: 10281 functions match

```
matched 10281 of 11326 game functions (1822700 of 2786206 bytes, 65.42%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #989: closer scores and notes, no new match.

## 2026-11-01: 10281 functions match

```
matched 10281 of 11326 game functions (1822700 of 2786206 bytes, 65.42%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

26 new matches, none lost:
- Machine 3's batch 186 (#988): `0x320b0`, `0x3ebd0`, `0x5b790`, `0x61330`, `0x62640`, `0x627e0`, `0xa8f80`, `0xa9030`, `0xb5d40`, `0xc2d00`, `0xe8460`, `0xe8510`, `0xe9ed0`, `0xeaf50`, `0xebb40`, `0xebd30`, `0xed910`, `0xeda70`, `0x1269f0`, `0x14c090`, `0x14ef00`, `0x1f0450`, `0x2009d0`, `0x2148b0`, `0x250804` and `0x2afb80` match.

## 2026-11-01: 10255 functions match

```
matched 10255 of 11326 game functions (1811694 of 2786206 bytes, 65.02%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @coldspear's #987: `0x171d00` match.

## 2026-10-31: 10254 functions match

```
matched 10254 of 11326 game functions (1811564 of 2786206 bytes, 65.02%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #986: closer scores and notes, no new match.

## 2026-10-31: 10254 functions match

```
matched 10254 of 11326 game functions (1811564 of 2786206 bytes, 65.02%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #985: closer scores and notes, no new match.

## 2026-10-31: 10254 functions match

```
matched 10254 of 11326 game functions (1811564 of 2786206 bytes, 65.02%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 185 (#983): `0x2dba0`, `0x4b3d0` and `0x2c3d40` match.

## 2026-10-31: 10251 functions match

```
matched 10251 of 11326 game functions (1809920 of 2786206 bytes, 64.96%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

6 new matches, none lost:
- Machine 3's batch 184 (#982): `0x33980`, `0x64480`, `0x96910`, `0xcfec0`, `0xea6b0` and `0x1936e0` match.

## 2026-10-31: 10245 functions match

```
matched 10245 of 11326 game functions (1806072 of 2786206 bytes, 64.82%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

14 new matches, none lost:
- Machine 3's batch 183 (#981): `0x24ee0`, `0x32ac0`, `0x6d380`, `0x6e500`, `0x72700`, `0x94150`, `0xe8980`, `0xee090`, `0xee460`, `0x11d6a0`, `0x1e1f20`, `0x1e1fd0`, `0x21b940` and `0x238f3f` match.

## 2026-10-31: 10231 functions match

```
matched 10231 of 11326 game functions (1800228 of 2786206 bytes, 64.61%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- Machine 3's batch 182 (#980): `0xc3260` match.

## 2026-10-31: 10230 functions match

```
matched 10230 of 11326 game functions (1800016 of 2786206 bytes, 64.60%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 181 (#979): `0x72330`, `0xeb3c0`, `0x13cbf0`, `0x18c250` and `0x223e70` match.

## 2026-10-31: 10225 functions match

```
matched 10225 of 11326 game functions (1798464 of 2786206 bytes, 64.55%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 180 (#978): `0x125b40`, `0x15c550`, `0x194d30`, `0x1c0670` and `0x2898b0` match.

## 2026-10-31: 10220 functions match

```
matched 10220 of 11326 game functions (1794186 of 2786206 bytes, 64.40%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 179 (#977): `0x25a10`, `0xf78e0`, `0x16be50`, `0x1b3380` and `0x202e90` match.

## 2026-10-31: 10215 functions match

```
matched 10215 of 11326 game functions (1791773 of 2786206 bytes, 64.31%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

7 new matches, none lost:
- Machine 3's batch 178 (#976): `0x54590`, `0xc85c0`, `0xd1540`, `0x11bb40`, `0x1aa9f0`, `0x22b8e2` and `0x28e770` match.

## 2026-10-31: 10208 functions match

```
matched 10208 of 11326 game functions (1787068 of 2786206 bytes, 64.14%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

7 new matches, none lost:
- Machine 3's batch 177 (#975): `0x11c1b0`, `0x1476c7`, `0x1603f0`, `0x1c6470`, `0x245aa0`, `0x2556b0` and `0x25e430` match.

## 2026-10-31: 10201 functions match

```
matched 10201 of 11326 game functions (1783585 of 2786206 bytes, 64.01%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #974: closer scores and notes, no new match.

## 2026-10-31: 10201 functions match

```
matched 10201 of 11326 game functions (1783585 of 2786206 bytes, 64.01%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 176 (#973): `0x17170`, `0xec0d0`, `0x195070`, `0x1ac100` and `0x2c2a70` match.

## 2026-10-31: 10196 functions match

```
matched 10196 of 11326 game functions (1780149 of 2786206 bytes, 63.89%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #971: closer scores and notes, no new match.

## 2026-10-31: 10196 functions match

```
matched 10196 of 11326 game functions (1780149 of 2786206 bytes, 63.89%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 175 (#972): `0xc7160`, `0x161420`, `0x194ff0`, `0x1e73b0` and `0x264330` match.

## 2026-10-31: 10191 functions match

```
matched 10191 of 11326 game functions (1775685 of 2786206 bytes, 63.73%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #969: closer scores and notes, no new match.

## 2026-10-31: 10191 functions match

```
matched 10191 of 11326 game functions (1775685 of 2786206 bytes, 63.73%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

12 new matches, none lost:
- Machine 3's batch 174 (#970): `0x31b40`, `0x9c910`, `0xb4120`, `0xc0840`, `0xed710`, `0x13992a`, `0x19ec40`, `0x1fddd0`, `0x204450`, `0x250b1e`, `0x272740` and `0x272810` match.

## 2026-10-31: 10179 functions match

```
matched 10179 of 11326 game functions (1768883 of 2786206 bytes, 63.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #968: closer scores and notes, no new match.

## 2026-10-31: 10179 functions match

```
matched 10179 of 11326 game functions (1768883 of 2786206 bytes, 63.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #966: closer scores and notes, no new match.

## 2026-10-31: 10179 functions match

```
matched 10179 of 11326 game functions (1768883 of 2786206 bytes, 63.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #965: closer scores and notes, no new match.

## 2026-10-31: 10179 functions match

```
matched 10179 of 11326 game functions (1768883 of 2786206 bytes, 63.49%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 173 (#964): `0x66330`, `0xcc170`, `0xdd0d0`, `0xeec90` and `0x269580` match.

## 2026-10-31: 10174 functions match

```
matched 10174 of 11326 game functions (1763628 of 2786206 bytes, 63.30%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @coldspear's #963: `0x3f970` match.

## 2026-10-31: 10173 functions match

```
matched 10173 of 11326 game functions (1762686 of 2786206 bytes, 63.26%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 172 (#962): `0xfd4c0`, `0x1152e0`, `0x181cf0` and `0x200c20` match.

## 2026-10-31: 10169 functions match

```
matched 10169 of 11326 game functions (1760112 of 2786206 bytes, 63.17%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- Machine 3's batch 171 (#960): `0xcfc90` and `0x202720` match.

## 2026-10-31: 10167 functions match

```
matched 10167 of 11326 game functions (1758955 of 2786206 bytes, 63.13%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- Machine 3's batch 170 (#958): `0x565c0`, `0x1b0400` and `0x1ecf50` match.

## 2026-10-31: 10164 functions match

```
matched 10164 of 11326 game functions (1757179 of 2786206 bytes, 63.07%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 169 (#957): `0xe16b0`, `0xe1b60`, `0x203780`, `0x2215d0` and `0x2216f0` match.

## 2026-10-31: 10159 functions match

```
matched 10159 of 11326 game functions (1755491 of 2786206 bytes, 63.01%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

6 new matches, none lost:
- Machine 3's batch 168 (#956): `0xcb810`, `0xe8620`, `0x12c820`, `0x15f120`, `0x22aff1` and `0x272020` match.

## 2026-10-30: 10153 functions match

```
matched 10153 of 11326 game functions (1750059 of 2786206 bytes, 62.81%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 167 (#955): `0x91000`, `0xe3700`, `0x142390`, `0x16760c` and `0x1f1ee0` match.

## 2026-10-30: 10148 functions match

```
matched 10148 of 11326 game functions (1745509 of 2786206 bytes, 62.65%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

8 new matches, none lost:
- Machine 3's batch 166 (#954): `0x31660`, `0x65340`, `0xc6810`, `0xc9770`, `0xe0070`, `0xf1950`, `0x1f3430` and `0x270600` match.

## 2026-10-30: 10140 functions match

```
matched 10140 of 11326 game functions (1742385 of 2786206 bytes, 62.54%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

4 new matches, none lost:
- Machine 3's batch 165 (#953): `0xdf6c0`, `0x12aff0`, `0x1b2770` and `0x1b3070` match.

## 2026-10-30: 10136 functions match

```
matched 10136 of 11326 game functions (1740004 of 2786206 bytes, 62.45%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

9 new matches, none lost:
- Machine 3's batch 164 (#952): `0x1b580`, `0x2f6b0`, `0x35b90`, `0x467c0`, `0xaa9e0`, `0x157be0`, `0x15ff80`, `0x1ad130` and `0x1bb570` match.

## 2026-10-30: 10127 functions match

```
matched 10127 of 11326 game functions (1732202 of 2786206 bytes, 62.17%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #951: closer scores and notes, no new match.

## 2026-10-30: 10127 functions match

```
matched 10127 of 11326 game functions (1732202 of 2786206 bytes, 62.17%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

20 new matches, none lost:
- Machine 3's batch 163 (#950): `0x15370`, `0x23600`, `0x9d950`, `0xa4540`, `0xa9b40`, `0xaaca0`, `0xbb950`, `0xc8200`, `0x19188c`, `0x1b79d0`, `0x1bff80`, `0x1c32d0`, `0x1ce210`, `0x1d9240`, `0x1e2570`, `0x20c2f0`, `0x2170e0`, `0x23bd70`, `0x265050` and `0x2bf480` match.

## 2026-10-30: 10107 functions match

```
matched 10107 of 11326 game functions (1722177 of 2786206 bytes, 61.81%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @coldspear's #949: `0x4a7c0` match.

## 2026-10-30: 10106 functions match

```
matched 10106 of 11326 game functions (1721053 of 2786206 bytes, 61.77%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

3 new matches, none lost:
- @coldspear's #948: `0xc5890`, `0x1a8c30` and `0x1d56f0` match.

## 2026-10-30: 10103 functions match

```
matched 10103 of 11326 game functions (1719521 of 2786206 bytes, 61.72%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

2 new matches, none lost:
- @coldspear's #947: `0xba590` and `0xd9f70` match.

## 2026-10-30: 10101 functions match

```
matched 10101 of 11326 game functions (1719151 of 2786206 bytes, 61.70%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

1 new matches, none lost:
- @coldspear's #945: `0xe18d0` match.

## 2026-10-30: 10100 functions match

```
matched 10100 of 11326 game functions (1718730 of 2786206 bytes, 61.69%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

10 new matches, none lost:
- Machine 3's batch 162 (#943): `0xa1df0`, `0xbc470`, `0xeb5d0`, `0x128020`, `0x12a450`, `0x19a2ce`, `0x1a5370`, `0x1a5c00`, `0x1a7b30` and `0x1c27a0` match.

## 2026-10-30: 10090 functions match

```
matched 10090 of 11326 game functions (1714582 of 2786206 bytes, 61.54%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

0 new matches, none lost:
- @coldspear's #942: closer scores and notes, no new match.

## 2026-10-30: 10090 functions match

```
matched 10090 of 11326 game functions (1714582 of 2786206 bytes, 61.54%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 161 (#941): `0xbc5e0`, `0x117510`, `0x11b0c0`, `0x1debd0` and `0x264940` match.

## 2026-10-30: 10085 functions match

```
matched 10085 of 11326 game functions (1712174 of 2786206 bytes, 61.45%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

9 new matches, none lost:
- Machine 3's batch 160 (#940): `0x1027b0`, `0x1168a0`, `0x1af0a0`, `0x1b21f0`, `0x1b99d0`, `0x1cdcd0`, `0x1fe410`, `0x269250` and `0x2bde90` match.

## 2026-10-30: 10076 functions match

```
matched 10076 of 11326 game functions (1707701 of 2786206 bytes, 61.29%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

5 new matches, none lost:
- Machine 3's batch 159 (#939): `0xcb430`, `0xcbd80`, `0xcc0c0`, `0x1ac430`, `0x1bcab0`, `0x2cb5b0`, `0x2cc850`, `0x2cc890`, `0x2cc8d0`, `0x2cc9d0`, `0x2ce8e0`, `0x2ce950` and `0x2cf480` match.

## 2026-10-30: 10071 functions match

```
matched 10071 of 11326 game functions (1706460 of 2786206 bytes, 61.25%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

7 new matches, none lost:
- Machine 3's batch 158 (#936): `0x82d20`, `0xc50a0`, `0xc6fb0`, `0x184060`, `0x185a30`, `0x1a1a90` and `0x218e50` match.

## 2026-10-30: 10064 functions match

```
matched 10064 of 11326 game functions (1703853 of 2786206 bytes, 61.15%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

43 new matches, none lost:
- Machine 3's batch 157 (#929): `0x117a80`, `0x1257b0`, `0x1521d0`, `0x17a380`, `0x182d90`, `0x18c060`, `0x19d650`, `0x1bcd00`, `0x1c3b70`, `0x1de2c0`, `0x1ed4a0`, `0x212380`, `0x212c20`, `0x215f40`, `0x216120`, `0x216da0`, `0x216e50`, `0x22b7dd`, `0x2395dc`, `0x244300`, `0x24bda2`, `0x268c90`, `0x26bfa0`, `0x2958a0`, `0x297660`, `0x64310`, `0x643f0`, `0x67f60`, `0x9ee20`, `0xb6f10`, `0xc6990`, `0xc8960`, `0xcffc0`, `0xd0f30`, `0xde190`, `0xdee60`, `0xe30c0`, `0xe4050`, `0xe40d0`, `0xeab80`, `0xecdc0`, `0xf7ca0` and `0xfa820` match.

## 2026-10-30: 10021 functions match

```
matched 10021 of 11326 game functions (1679862 of 2786206 bytes, 60.29%)
matched 1267 of 1436 physics library functions (174339 of 290362 bytes, 60.04%)
```

8 new matches, none lost:
- @Roasted-Codes's #895: `0x2deda0`, `0x2dfbc0`, `0x2dfcc0`, `0x2dfdc0`, `0x2ea640`, `0x2ea940`, `0x2f0f70` and `0x303110` match.

## 2026-10-30: 10021 functions match

```
matched 10021 of 11326 game functions (1679862 of 2786206 bytes, 60.29%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

1 new matches, none lost:
- @coldspear's #927: `0xcf040` match.

## 2026-10-30: 10020 functions match

```
matched 10020 of 11326 game functions (1678953 of 2786206 bytes, 60.26%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

0 new matches, none lost:
- @coldspear's #923: closer scores and notes, no new match.

## 2026-10-30: 10020 functions match

```
matched 10020 of 11326 game functions (1678953 of 2786206 bytes, 60.26%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

0 new matches, none lost:
- @coldspear's #921: closer scores and notes, no new match.

## 2026-10-30: 10020 functions match

```
matched 10020 of 11326 game functions (1678953 of 2786206 bytes, 60.26%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

0 new matches, none lost:
- @coldspear's #918: closer scores and notes, no new match.

## 2026-10-30: 10020 functions match

```
matched 10020 of 11326 game functions (1678953 of 2786206 bytes, 60.26%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

0 new matches, none lost:
- @coldspear's #916: closer scores and notes, no new match.

## 2026-10-30: 10020 functions match

```
matched 10020 of 11326 game functions (1678953 of 2786206 bytes, 60.26%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

0 new matches, none lost:
- @coldspear's #908: closer scores and notes, no new match.

## 2026-10-30: 10020 functions match

```
matched 10020 of 11326 game functions (1678953 of 2786206 bytes, 60.26%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

13 new matches, none lost:
- Machine 3's batch 156 (#907): `0x72540`, `0xc9200`, `0xdb670`, `0xe8b20`, `0xf7a60`, `0x1058b0`, `0x155810`, `0x1ba4e0`, `0x1baae0`, `0x1bbcc0`, `0x242660`, `0x2466b0` and `0x267370` match.

## 2026-10-30: 10007 functions match

```
matched 10007 of 11326 game functions (1672839 of 2786206 bytes, 60.04%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

2 new matches, none lost:
- @coldspear's #902, #906: `0xd9640` and `0xda860` match.

## 2026-10-29: 10005 functions match

```
matched 10005 of 11326 game functions (1671040 of 2786206 bytes, 59.98%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

12 new matches, none lost:
- @ccgman123's #694, @ccgman123's #697, @ccgman123's #698, @andrewnakas's #710, @marioag0412's #728, @ccgman123's #748, @ccgman123's #764, @coldspear's #774, @coldspear's #783, @coldspear's #899: `0xba300`, `0xc5740`, `0xd6790`, `0xd9e70`, `0xf0f90`, `0xf0fd0`, `0x189210`, `0x1ac570`, `0x257630`, `0x26f060`, `0x29f400` and `0x2aa480` match.

## 2026-10-29: 9993 functions match

```
matched 9993 of 11326 game functions (1669401 of 2786206 bytes, 59.92%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

16 new matches, none lost:
- Machine 3's batch 155 (#898): `0x19be0`, `0x2b990`, `0x3f2c0`, `0xb3770`, `0xb3970`, `0xc9040`, `0xfa580`, `0x188ac0`, `0x1ad5b0`, `0x1d6d00`, `0x1e18f0`, `0x1fe120`, `0x204950`, `0x23a160`, `0x248450`, `0x26f990` and `0x2bf740` match; `0x73360` no longer matches (accepted).

## 2026-10-29: 9977 functions match

```
matched 9977 of 11326 game functions (1663585 of 2786206 bytes, 59.71%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

9 new matches, none lost:
- Machine 3's batch 154 (#892): `0xb5a70`, `0xb5ba0`, `0xef4f0`, `0xf1740`, `0x118b80`, `0x1a62e0`, `0x201c80`, `0x249d60` and `0x25eea0` match.

## 2026-10-29: 9968 functions match

```
matched 9968 of 11326 game functions (1659304 of 2786206 bytes, 59.55%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

16 new matches, none lost:
- Machine 3's batch 153 (#890): `0x4c190`, `0x82c10`, `0xccba0`, `0x1023d0`, `0x11bbf0`, `0x11fc80`, `0x130de0`, `0x157020`, `0x1a9ec0`, `0x1bba70`, `0x1c1d50`, `0x1c7bb0`, `0x1c8560`, `0x1e04a0`, `0x253ea8` and `0x295320` match.

## 2026-10-29: 9952 functions match

```
matched 9952 of 11326 game functions (1651443 of 2786206 bytes, 59.27%)
matched 1259 of 1436 physics library functions (171591 of 290362 bytes, 59.10%)
```

2 new matches, none lost:
- @averycpawelek's #878: `0x31acd0` and `0x31b700` match.

## 2026-10-29: 9952 functions match

```
matched 9952 of 11326 game functions (1651443 of 2786206 bytes, 59.27%)
matched 1257 of 1436 physics library functions (170889 of 290362 bytes, 58.85%)
```

9 new matches, none lost:
- @averycpawelek's #875: `0x31e7b0`, `0x31e900`, `0x31ea90`, `0x31ec30`, `0x31ee10`, `0x31f000`, `0x31f160`, `0x31f3e0` and `0x31f620` match.

## 2026-10-29: 9952 functions match

```
matched 9952 of 11326 game functions (1651443 of 2786206 bytes, 59.27%)
matched 1248 of 1436 physics library functions (164141 of 290362 bytes, 56.53%)
```

15 new matches, none lost:
- Machine 3's batch 152 (#887): `0xe7020`, `0xe9690`, `0xea090`, `0xfd560`, `0x122dd0`, `0x148fff`, `0x156620`, `0x1aded0`, `0x1b3fd0`, `0x1e6b00`, `0x1f57a0`, `0x1fa810`, `0x23c110`, `0x270750` and `0x270930` match.

## 2026-10-29: 9937 functions match

```
matched 9937 of 11326 game functions (1645547 of 2786206 bytes, 59.06%)
matched 1248 of 1436 physics library functions (164141 of 290362 bytes, 56.53%)
```

11 new matches, none lost:
- Machine 3's batch 151 (#886): `0x1c8c0`, `0xc4820`, `0xccab0`, `0xcce00`, `0xeb7e0`, `0x1885f0`, `0x188640`, `0x19ef40`, `0x1b1f70`, `0x1c2890` and `0x1e8d80` match.

## 2026-10-29: 9926 functions match

```
matched 9926 of 11326 game functions (1642455 of 2786206 bytes, 58.95%)
matched 1248 of 1436 physics library functions (164141 of 290362 bytes, 56.53%)
```

4 new matches, none lost:
- @averycpawelek's #880, #870: `0x3720a0`, `0x372180`, `0x372200` and `0x372390` match.

## 2026-10-29: 9926 functions match

```
matched 9926 of 11326 game functions (1642455 of 2786206 bytes, 58.95%)
matched 1248 of 1436 physics library functions (164141 of 290362 bytes, 56.53%)
```

8 new matches, none lost:
- Machine 3's batch 150 (#885): `0xe3f00`, `0xec380`, `0xed800`, `0xee680`, `0x1bc6d0`, `0x1c1160`, `0x21bd00` and `0x21ce60` match.

## 2026-10-29: 9918 functions match

```
matched 9918 of 11326 game functions (1639881 of 2786206 bytes, 58.86%)
matched 1248 of 1436 physics library functions (164141 of 290362 bytes, 56.53%)
```

23 new matches, none lost:
- @averycpawelek's #876: `0x3128d0`, `0x3128f0`, `0x312900`, `0x312920`, `0x312980`, `0x3129e0`, `0x312ab0`, `0x312b80`, `0x312d50`, `0x3132f0`, `0x313310`, `0x313320`, `0x313370`, `0x3133d0`, `0x3134a0`, `0x313550`, `0x313b00`, `0x313b20`, `0x313b30`, `0x313b60`, `0x313bc0`, `0x313c50` and `0x313de0` match.

## 2026-10-29: 9918 functions match

```
matched 9918 of 11326 game functions (1639881 of 2786206 bytes, 58.86%)
matched 1226 of 1436 physics library functions (162581 of 290362 bytes, 55.99%)
```

8 new matches, none lost:
- Machine 3's batch 149 (#882): `0x73360`, `0xa6d50`, `0xd0870`, `0xe7110`, `0xe9830`, `0xec9a0`, `0xf15d0` and `0x270640` match.

## 2026-10-29: 9910 functions match

```
matched 9910 of 11326 game functions (1636764 of 2786206 bytes, 58.75%)
matched 1226 of 1436 physics library functions (162581 of 290362 bytes, 55.99%)
```

11 new matches, none lost:
- @averycpawelek's #879: `0x3725e0`, `0x372680`, `0x3726f0`, `0x372730`, `0x372760`, `0x372790`, `0x3727d0`, `0x372800`, `0x3728b0`, `0x372a40` and `0x372b50` match.

## 2026-10-29: 9910 functions match

```
matched 9910 of 11326 game functions (1636764 of 2786206 bytes, 58.75%)
matched 1226 of 1436 physics library functions (162581 of 290362 bytes, 55.99%)
```

5 new matches, none lost:
- Machine 3's batch 148 (#877): `0x90b30`, `0xe9780`, `0x115020`, `0x2056e0` and `0x21d060` match.

## 2026-10-28: 9905 functions match

```
matched 9905 of 11326 game functions (1634469 of 2786206 bytes, 58.66%)
matched 1226 of 1436 physics library functions (162581 of 290362 bytes, 55.99%)
```

45 new matches, none lost:
- @averycpawelek's #872, #874: `0x2d73f0`, `0x2d7460`, `0x2d74d0`, `0x2d7570`, `0x2d76f0`, `0x2d7720`, `0x2d7860`, `0x2d7c00`, `0x2d7ca0`, `0x2d8080`, `0x314090`, `0x3140a0`, `0x3140c0`, `0x314140`, `0x3141b0`, `0x3141c0`, `0x3141f0`, `0x3142f0`, `0x314320`, `0x314350`, `0x314360`, `0x3143e0`, `0x314450`, `0x314480`, `0x3144b0`, `0x314580`, `0x314650`, `0x314830`, `0x314840`, `0x314860`, `0x3148e0`, `0x314950`, `0x314960`, `0x314980`, `0x3149b0`, `0x314b50`, `0x314b80`, `0x314b90`, `0x314cc0`, `0x314d50`, `0x314dd0`, `0x314e00`, `0x314fa0`, `0x3155f0` and `0x315720` match.

## 2026-10-28: 9905 functions match

```
matched 9905 of 11326 game functions (1634469 of 2786206 bytes, 58.66%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

8 new matches, none lost:
- Machine 3's batch 147 (#873): `0xcccd0`, `0xd05c0`, `0xd1000`, `0xeaad0`, `0x115a40`, `0x156960`, `0x187510` and `0x1c1320` match.

## 2026-10-28: 9897 functions match

```
matched 9897 of 11326 game functions (1631770 of 2786206 bytes, 58.57%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

2 new matches, none lost:
- @averycpawelek's #869: `0x1e9720` and `0x1f34b0` match.

## 2026-10-28: 9895 functions match

```
matched 9895 of 11326 game functions (1631501 of 2786206 bytes, 58.56%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

11 new matches, none lost:
- Machine 3's batch 146 (#868): `0xee7f0`, `0x1b8ae0`, `0x1bc5d0`, `0x1be120`, `0x213800`, `0x213e30`, `0x213e90`, `0x213f10`, `0x214100`, `0x214e40` and `0x25ccd0` match.

## 2026-10-28: 9884 functions match

```
matched 9884 of 11326 game functions (1628915 of 2786206 bytes, 58.46%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

5 new matches, none lost:
- @averycpawelek's #862: `0xcfe40`, `0xd0e60`, `0xe2d80`, `0xeccc0` and `0x168644` match.

## 2026-10-28: 9879 functions match

```
matched 9879 of 11326 game functions (1627593 of 2786206 bytes, 58.42%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

3 new matches, none lost:
- Machine 3's batch 145 (#867): `0x1b9420`, `0x1bee40` and `0x1c2130` match.

## 2026-10-28: 9876 functions match

```
matched 9876 of 11326 game functions (1626801 of 2786206 bytes, 58.39%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

4 new matches, none lost:
- Machine 3's batch 144 (#865): `0xe7320`, `0xf42f0`, `0x1a5e40` and `0x248750` match.

## 2026-10-28: 9872 functions match

```
matched 9872 of 11326 game functions (1625326 of 2786206 bytes, 58.33%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

16 new matches, none lost:
- Machine 3's batch 143 (#864): `0x53b00`, `0x56380`, `0xa1a80`, `0xd0c10`, `0xdfdb0`, `0xebf20`, `0xee9b0`, `0xfa6a0`, `0x115b10`, `0x1171a0`, `0x175270`, `0x1be4b0`, `0x1f8100`, `0x26f150`, `0x2900b0` and `0x2980d0` match.

## 2026-10-28: 9856 functions match

```
matched 9856 of 11326 game functions (1620335 of 2786206 bytes, 58.16%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

3 new matches, none lost:
- Machine 3's batch 142 (#863): `0xa73b0`, `0x1bde80` and `0x21acc0` match.

## 2026-10-28: 9853 functions match

```
matched 9853 of 11326 game functions (1619530 of 2786206 bytes, 58.13%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

3 new matches, none lost:
- Machine 3's batch 141 (#861): `0xe4c50`, `0x16e7b0` and `0x16e820` match.

## 2026-10-27: 9850 functions match

```
matched 9850 of 11326 game functions (1619004 of 2786206 bytes, 58.11%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

1 new matches, none lost:
- @averycpawelek's #860: `0xc7100` match.

## 2026-10-27: 9849 functions match

```
matched 9849 of 11326 game functions (1618920 of 2786206 bytes, 58.10%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

1 new matches, none lost:
- @averycpawelek's #854: `0xe5840` match.

## 2026-10-27: 9848 functions match

```
matched 9848 of 11326 game functions (1618765 of 2786206 bytes, 58.10%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

15 new matches, none lost:
- Machine 3's batch 140 (#859): `0xe73c0`, `0xe8d10`, `0xecb80`, `0xf4250`, `0xf5e00`, `0xf8de0`, `0x1564e0`, `0x156b30`, `0x1acda0`, `0x219c30`, `0x219ed0`, `0x21b870`, `0x2713f0`, `0x297560` and `0x297a50` match.

## 2026-10-27: 9833 functions match

```
matched 9833 of 11326 game functions (1615555 of 2786206 bytes, 57.98%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

9 new matches, none lost:
- Machine 3's batch 139 (#857): `0xd03b0`, `0xe6960`, `0xe69c0`, `0x193ba0`, `0x193c70`, `0x26e4b0`, `0x26e750`, `0x26ea10` and `0x2be050` match.

## 2026-10-27: 9824 functions match

```
matched 9824 of 11326 game functions (1612805 of 2786206 bytes, 57.89%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

22 new matches, none lost:
- Machine 3's batch 138 (#855): `0xb38d0`, `0xb3a70`, `0xbb050`, `0xd0620`, `0xd0690`, `0xd1490`, `0xdfa60`, `0xe0d70`, `0xe4450`, `0xe70b0`, `0xf1380`, `0xfd3c0`, `0x117c80`, `0x1b73b0`, `0x1c7e70`, `0x23b500`, `0x248620`, `0x26e650`, `0x26e710`, `0x26f2d0`, `0x26f360` and `0x2715a0` match.

## 2026-10-27: 9802 functions match

```
matched 9802 of 11326 game functions (1606923 of 2786206 bytes, 57.67%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

3 new matches, none lost:
- @coldspear's #852: `0xd5d20`, `0xd5d80` and `0xdb210` match.

## 2026-10-27: 9799 functions match

```
matched 9799 of 11326 game functions (1606070 of 2786206 bytes, 57.64%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

1 new matches, none lost:
- @coldspear's #850: `0xdc230` match.

## 2026-10-27: 9798 functions match

```
matched 9798 of 11326 game functions (1605846 of 2786206 bytes, 57.64%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

24 new matches, none lost:
- Machine 3's batch 137 (#851): `0x57b60`, `0xb36c0`, `0xc6ef0`, `0xccd60`, `0xcea00`, `0xd0b70`, `0xdf380`, `0xdf880`, `0xdfba0`, `0xe4330`, `0xedfa0`, `0xf06c0`, `0xf8090`, `0xfcbc0`, `0x117100`, `0x1be410`, `0x1be8f0`, `0x1c9f30`, `0x21e4b0`, `0x26e370`, `0x270130`, `0x2839d0`, `0x2959c0` and `0x29f0c0` match.

## 2026-10-27: 9774 functions match

```
matched 9774 of 11326 game functions (1597178 of 2786206 bytes, 57.32%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

32 new matches, none lost:
- Machine 3's batch 136 (#849): `0x979f0`, `0xb37f0`, `0xdffa0`, `0xe0e00`, `0xea830`, `0xeb520`, `0xefc30`, `0xf4360`, `0xf5bf0`, `0x1173e0`, `0x11bce0`, `0x19ae0f`, `0x1d35d0`, `0x1e6bd0`, `0x21bf00`, `0x2419c0`, `0x25dd50`, `0x26e600`, `0x26e6d0`, `0x26e9c0`, `0x26ecc0`, `0x26ed40`, `0x26ee40`, `0x2702a0`, `0x271e50`, `0x271fd0`, `0x297c10`, `0x298b60`, `0x298bc0`, `0x29e730`, `0x29edc0` and `0x29ef20` match.

## 2026-10-27: 9742 functions match

```
matched 9742 of 11326 game functions (1585211 of 2786206 bytes, 56.89%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

5 new matches, none lost:
- @coldspear's #848: `0xd6af0`, `0xd73c0`, `0xd7ae0`, `0xd9020` and `0xe4c10` match.

## 2026-10-27: 9737 functions match

```
matched 9737 of 11326 game functions (1584420 of 2786206 bytes, 56.87%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

1 new matches, one lost: `0x73360` (its call order shifts; the maintainer accepted the trade):
- @coldspear's #763: `0xd8ae0` match.

## 2026-10-27: 9737 functions match

```
matched 9737 of 11326 game functions (1584456 of 2786206 bytes, 56.87%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

3 new matches, none lost:
- @coldspear's #756, #791, #675: `0xd66d0`, `0x11a140` and `0x1da9e0` match.

## 2026-10-27: 9734 functions match

```
matched 9734 of 11326 game functions (1583512 of 2786206 bytes, 56.83%)
matched 1181 of 1436 physics library functions (159264 of 290362 bytes, 54.85%)
```

6 new matches, none lost:
- Machine 3's batch 135 (#847): `0x706f0`, `0x80940`, `0xc28b0`, `0x138180`, `0x15c150`, `0x1ac090` and `0x3197f0` match.

## 2026-10-27: 9728 functions match

```
matched 9728 of 11326 game functions (1579513 of 2786206 bytes, 56.69%)
matched 1180 of 1436 physics library functions (159185 of 290362 bytes, 54.82%)
```

6 new matches, none lost:
- Machine 3's batch 134 (#844): `0x14280`, `0x1e700`, `0x80bf0`, `0x98cf0`, `0xbd970` and `0xc1400` match.

## 2026-10-27: 9722 functions match

```
matched 9722 of 11326 game functions (1576995 of 2786206 bytes, 56.60%)
matched 1177 of 1436 physics library functions (158836 of 290362 bytes, 54.70%)
```

4 new matches, none lost:
- Machine 3's batch 133 (#843): `0xc0520`, `0x1b4240`, `0x201df0`, `0x244470`, `0x2d7020`, `0x2d7fb0`, `0x2d7fe0`, `0x2e6950`, `0x312430`, `0x312760`, `0x3127d0`, `0x3189f0`, `0x319750`, `0x3197a0`, `0x319840` and `0x31bc80` match.

## 2026-10-27: 9718 functions match

```
matched 9718 of 11326 game functions (1575420 of 2786206 bytes, 56.54%)
matched 1165 of 1436 physics library functions (157911 of 290362 bytes, 54.38%)
```

13 new matches, none lost:
- Machine 3's batch 132 (#842): `0x30290`, `0xc0350`, `0x1505f0`, `0x18d290`, `0x1a4900`, `0x1ac9e0`, `0x1e12b0`, `0x1ffbd0`, `0x201b70`, `0x241520`, `0x249e60`, `0x2540e8`, `0x275380`, `0x2e9210`, `0x315a10` and `0x315ba0` match.

## 2026-10-26: 9705 functions match

```
matched 9705 of 11326 game functions (1569273 of 2786206 bytes, 56.32%)
matched 1162 of 1436 physics library functions (157240 of 290362 bytes, 54.15%)
```

196 new matches, none lost:
- @Roasted-Codes's drafts #825–#839, merged as #841: 193 physics library functions and the library functions `0x2d8d80`, `0x319740` and `0x3724f0` match. Some identifiers were renamed to neutral names on merge.

## 2026-10-26: 9705 functions match

```
matched 9705 of 11326 game functions (1569273 of 2786206 bytes, 56.32%)
matched 969 of 1436 physics library functions (139357 of 290362 bytes, 47.99%)
```

No new matches; owners corrected:
- The 400 unlabelled library rows between `0x2d6fc0` and `0x3202bb`, and `0x372300`, are the physics library: decompiling shows they build without link-time code generation and use the standard calling conventions. Their 34 matched functions now count as the physics library.
- `0x183910` and the allocator functions `0x22c390`, `0x22c3e0`, `0x22cb00` and `0x22cb90` are the game's: they build with link-time code generation and use its register conventions. All five were already matched.

## 2026-10-26: 9700 functions match

```
matched 9700 of 11321 game functions (1567350 of 2784283 bytes, 56.29%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

6 new matches, none lost:
- Machine 3's batch 131 (#840): `0x85650`, `0x90c80`, `0x1b3600`, `0x216f80`, `0x268510` and `0x2bdd70` match.

## 2026-10-26: 9694 functions match

```
matched 9694 of 11321 game functions (1565414 of 2784283 bytes, 56.22%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

11 new matches, none lost:
- Machine 3's batch 130 (#824): `0x176a0`, `0x1b790`, `0x56df0`, `0x179fb0`, `0x1afe50`, `0x1b23c0`, `0x1b2bb0`, `0x1b3a80`, `0x205be0`, `0x23a220` and `0x24e59f` match.

## 2026-10-26: 9683 functions match

```
matched 9683 of 11321 game functions (1558653 of 2784283 bytes, 55.98%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

12 new matches, none lost:
- Machine 3's batch 129 (#823): `0x7e080`, `0xb98e0`, `0xeb960`, `0x128b90`, `0x1364e0`, `0x13939b`, `0x150dd0`, `0x194260`, `0x1adff0`, `0x1b57f0`, `0x1c9290` and `0x2222c0` match.

## 2026-10-26: 9671 functions match

```
matched 9671 of 11321 game functions (1554092 of 2784283 bytes, 55.82%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @marioag0412's #819: closer scores and notes, no new match.

## 2026-10-26: 9671 functions match

```
matched 9671 of 11321 game functions (1554092 of 2784283 bytes, 55.82%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

5 new matches, none lost:
- Machine 3's batch 128 (#822): `0x1b2c0`, `0x90f10`, `0xc1720`, `0x1b4680` and `0x22ef1b` match.

## 2026-10-25: 9666 functions match

```
matched 9666 of 11321 game functions (1552492 of 2784283 bytes, 55.76%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

3 new matches, none lost:
- Machine 3's batch 127 (#820): `0x5f480`, `0x7f410` and `0x159610` match.

## 2026-10-25: 9663 functions match

```
matched 9663 of 11321 game functions (1551656 of 2784283 bytes, 55.73%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @andrewnakas's #586, #607, #608: closer scores and notes, no new match.

## 2026-10-25: 9663 functions match

```
matched 9663 of 11321 game functions (1551656 of 2784283 bytes, 55.73%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

7 new matches, none lost:
- Machine 3's batch 126 (#818): `0x979b0`, `0x167e86`, `0x18bf90`, `0x18c6a0`, `0x18c720`, `0x202370` and `0x2024c0` match.

## 2026-10-25: 9656 functions match

```
matched 9656 of 11321 game functions (1549651 of 2784283 bytes, 55.66%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

7 new matches, none lost:
- Machine 3's batch 125 (#817): `0x7fb50`, `0xc8880`, `0x16e330`, `0x1782a0`, `0x1b5f30`, `0x268840` and `0x2bd460` match.

## 2026-10-25: 9649 functions match

```
matched 9649 of 11321 game functions (1547576 of 2784283 bytes, 55.58%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @andrewnakas's #585, @andrewnakas's #590, @andrewnakas's #592, @andrewnakas's #593, @marioag0412's #693: closer scores and notes, no new match.

## 2026-10-25: 9649 functions match

```
matched 9649 of 11321 game functions (1547576 of 2784283 bytes, 55.58%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

31 new matches, none lost:
- Machine 3's batch 124 (#816), mostly @BirchWoodGod's work from #513, #515 and #516, carried forward with credit: `0x905a0`, `0xb0900`, `0xb3200`, `0xc4880`, `0xc7070`, `0xc70b0`, `0xc75d0`, `0xc8a10`, `0xc8ef0`, `0xc8fc0`, `0xcbe60`, `0xcbec0`, `0xcc010`, `0xcc2b0`, `0xcc3c0`, `0xcc410`, `0xcc590`, `0xccff0`, `0xcd4e0`, `0xcd620`, `0xcdeb0`, `0xce470`, `0xce920`, `0xcea70`, `0xced30`, `0x111010`, `0x1112f0`, `0x111490`, `0x151430`, `0x1a4c00` and `0x24c1c5` match.

## 2026-10-25: 9618 functions match

```
matched 9618 of 11321 game functions (1535874 of 2784283 bytes, 55.16%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

2 new matches, none lost:
- @coldspear's #815: `0x898c0` and `0x980d0` match.

## 2026-10-25: 9616 functions match

```
matched 9616 of 11321 game functions (1535660 of 2784283 bytes, 55.15%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

2 new matches, none lost:
- @coldspear's #811: `0x86ad0` and `0x98480` match.

## 2026-10-25: 9614 functions match

```
matched 9614 of 11321 game functions (1535489 of 2784283 bytes, 55.15%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

7 new matches, none lost:
- Machine 3's batch 123 (#814): `0x646b0`, `0x162060`, `0x1ee5b0`, `0x1ef6d0`, `0x1f4f40`, `0x25c050` and `0x291b40` match.

## 2026-10-25: 9607 functions match

```
matched 9607 of 11321 game functions (1531843 of 2784283 bytes, 55.02%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @coldspear's #812: closer scores and notes, no new match.

## 2026-10-25: 9607 functions match

```
matched 9607 of 11321 game functions (1531843 of 2784283 bytes, 55.02%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

7 new matches, none lost:
- Machine 3's batch 122 (#813): `0x823d0`, `0x12d1a0`, `0x182b90`, `0x1b6120`, `0x1f58c0`, `0x211fd0` and `0x294050` match.

## 2026-10-25: 9600 functions match

```
matched 9600 of 11321 game functions (1528677 of 2784283 bytes, 54.90%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @coldspear's #810: the checker now scores a jump table that does not line up with retail's the same wherever the link places the function (tools/check.py, #86 item 90); about 60 unmatched scores re-baselined once, no status changes.

## 2026-10-25: 9600 functions match

```
matched 9600 of 11321 game functions (1528677 of 2784283 bytes, 54.90%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @coldspear's #809: closer scores and notes, no new match.

## 2026-10-25: 9600 functions match

```
matched 9600 of 11321 game functions (1528677 of 2784283 bytes, 54.90%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @coldspear's #808: closer scores and notes, no new match.

## 2026-10-25: 9600 functions match

```
matched 9600 of 11321 game functions (1528677 of 2784283 bytes, 54.90%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

2 new matches, none lost:
- @coldspear's #807: `0x8a210` and `0x2742f0` match.

## 2026-10-25: 9598 functions match

```
matched 9598 of 11321 game functions (1527927 of 2784283 bytes, 54.88%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

1 new matches, none lost:
- @coldspear's #806: `0x1b7b90` match.

## 2026-10-25: 9597 functions match

```
matched 9597 of 11321 game functions (1527704 of 2784283 bytes, 54.87%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

5 new matches, none lost:
- @coldspear's #800, @coldspear's #801, @coldspear's #802, @marioag0412's #803: `0x6c360`, `0x828b0`, `0xa1f70`, `0x1332f0` and `0x1c9a00` match.

## 2026-10-25: 9592 functions match

```
matched 9592 of 11321 game functions (1526347 of 2784283 bytes, 54.82%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

9 new matches, none lost:
- Machine 3's batch 121 (#804): `0x65530`, `0x8e240`, `0xb6c50`, `0x12e210`, `0x1a8fa0`, `0x1e5b50`, `0x1efca0`, `0x1ff200` and `0x2bf960` match.

## 2026-10-25: 9583 functions match

```
matched 9583 of 11321 game functions (1522767 of 2784283 bytes, 54.69%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

4 new matches, none lost:
- @coldspear's #797, #798, #799: `0xb5cd0`, `0x11e6f0`, `0x181db0` and `0x2773d0` match.

## 2026-10-25: 9579 functions match

```
matched 9579 of 11321 game functions (1521678 of 2784283 bytes, 54.65%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

1 new matches, none lost:
- @coldspear's #790: `0x11c470` match.

## 2026-10-25: 9578 functions match

```
matched 9578 of 11321 game functions (1521360 of 2784283 bytes, 54.64%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

11 new matches, none lost:
- Machine 3's batch 120 (#796): `0x17b60`, `0x18560`, `0x1a170`, `0x1ab50`, `0xbf760`, `0x109e00`, `0x14ee20`, `0x19a5fd`, `0x1cd6c0`, `0x244980` and `0x28f0e0` match.

## 2026-10-24: 9567 functions match

```
matched 9567 of 11321 game functions (1511987 of 2784283 bytes, 54.30%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

2 new matches, none lost:
- @coldspear's #789: `0x2b0565` and `0x2b2b40` match.

## 2026-10-24: 9565 functions match

```
matched 9565 of 11321 game functions (1510777 of 2784283 bytes, 54.26%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

2 new matches, none lost:
- @coldspear's #787, #788: `0x6b800` and `0x20a490` match.

## 2026-10-24: 9563 functions match

```
matched 9563 of 11321 game functions (1510036 of 2784283 bytes, 54.23%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @coldspear's #786: closer scores and notes, no new match.

## 2026-10-24: 9563 functions match

```
matched 9563 of 11321 game functions (1510036 of 2784283 bytes, 54.23%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

3 new matches, none lost:
- @andrewnakas's #566, @RWayne93's #567, @andrewnakas's #610, @andrewnakas's #611: `0xd9490`, `0x119280` and `0x28fc50` match.

## 2026-10-24: 9560 functions match

```
matched 9560 of 11321 game functions (1509191 of 2784283 bytes, 54.20%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @marioag0412's #785: closer scores and notes, no new match.

## 2026-10-24: 9560 functions match

```
matched 9560 of 11321 game functions (1509191 of 2784283 bytes, 54.20%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @coldspear's #782: closer scores and notes, no new match.

## 2026-10-24: 9560 functions match

```
matched 9560 of 11321 game functions (1509191 of 2784283 bytes, 54.20%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

8 new matches, none lost:
- Machine 3's batch 119 (#781): `0x21360`, `0x10ab80`, `0x11a4d0`, `0x1358e0`, `0x15e530`, `0x21ee80`, `0x224080` and `0x2b6e55` match.

## 2026-10-24: 9552 functions match

```
matched 9552 of 11321 game functions (1505562 of 2784283 bytes, 54.07%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

1 new matches, none lost:
- @coldspear's #779, #780: `0x132b80` match.

## 2026-10-24: 9551 functions match

```
matched 9551 of 11321 game functions (1505085 of 2784283 bytes, 54.06%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @coldspear's #777, #778: closer scores and notes, no new match.

## 2026-10-24: 9551 functions match

```
matched 9551 of 11321 game functions (1505085 of 2784283 bytes, 54.06%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @coldspear's #776: closer scores and notes, no new match.

## 2026-10-24: 9551 functions match

```
matched 9551 of 11321 game functions (1505085 of 2784283 bytes, 54.06%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

0 new matches, none lost:
- @andrewnakas's #771, @andrewnakas's #772, @coldspear's #773, @coldspear's #775: closer scores and notes, no new match.

## 2026-10-24: 9551 functions match

```
matched 9551 of 11321 game functions (1505085 of 2784283 bytes, 54.06%)
matched 940 of 1041 physics library functions (138665 of 234536 bytes, 59.12%)
```

5 new matches, none lost:
- Machine 3's batch 118 (#770): `0x92220`, `0xa3010`, `0xba410`, `0x105c20` and `0x179190` match.

## 2026-10-24: 9546 functions match

```
matched 9546 of 11321 game functions (1503676 of 2784283 bytes, 54.01%)
matched 937 of 1041 physics library functions (137760 of 234536 bytes, 58.74%)
```

0 new matches, none lost:
- @andrewnakas's #769: closer scores and notes, no new match.

## 2026-10-24: 9546 functions match

```
matched 9546 of 11321 game functions (1503676 of 2784283 bytes, 54.01%)
matched 937 of 1041 physics library functions (137760 of 234536 bytes, 58.74%)
```

0 new matches, none lost:
- @andrewnakas's #761, #766, #767, #768: closer scores and notes, no new match.

## 2026-10-24: 9546 functions match

```
matched 9546 of 11321 game functions (1503676 of 2784283 bytes, 54.01%)
matched 937 of 1041 physics library functions (137760 of 234536 bytes, 58.74%)
```

8 new matches, none lost:
- Machine 3's batch 117 (#765): `0x3e9c0`, `0x63e00`, `0x699a0`, `0x6f3a0`, `0xa2140`, `0xa91c0`, `0x2477b0` and `0x25b440` match.

## 2026-10-24: 9538 functions match

```
matched 9538 of 11321 game functions (1501624 of 2784283 bytes, 53.93%)
matched 937 of 1041 physics library functions (137760 of 234536 bytes, 58.74%)
```

1 new matches, none lost:
- @coldspear's #762: `0x203120` match.

## 2026-10-24: 9537 functions match

```
matched 9537 of 11321 game functions (1501351 of 2784283 bytes, 53.92%)
matched 937 of 1041 physics library functions (137760 of 234536 bytes, 58.74%)
```

0 new matches, none lost:
- @coldspear's #760: closer scores and notes, no new match.

## 2026-10-24: 9537 functions match

```
matched 9537 of 11321 game functions (1501351 of 2784283 bytes, 53.92%)
matched 937 of 1041 physics library functions (137760 of 234536 bytes, 58.74%)
```

2 new matches, none lost:
- Machine 3's batch 116 (#759): `0x13d170` and `0x1f3540` match.

## 2026-10-24: 9535 functions match

```
matched 9535 of 11321 game functions (1500970 of 2784283 bytes, 53.91%)
matched 937 of 1041 physics library functions (137760 of 234536 bytes, 58.74%)
```

3 new matches, none lost:
- Machine 3's batch 115 (#758): `0x9d1c0`, `0x120900`, `0x1e5af0`, `0x2efe60`, `0x2f1080`, `0x2f7f10` and `0x2f8110` match.

## 2026-10-24: 9532 functions match

```
matched 9532 of 11321 game functions (1500643 of 2784283 bytes, 53.90%)
matched 933 of 1041 physics library functions (135693 of 234536 bytes, 57.86%)
```

2 new matches, none lost:
- @coldspear's #754, #755, #757: `0x1d7400` and `0x1ddea0` match.

## 2026-10-24: 9530 functions match

```
matched 9530 of 11321 game functions (1498786 of 2784283 bytes, 53.83%)
matched 933 of 1041 physics library functions (135693 of 234536 bytes, 57.86%)
```

1 new matches, none lost:
- @BrassMonkey71's #464: `0x1dfb90` match.

## 2026-10-24: 9529 functions match

```
matched 9529 of 11321 game functions (1497312 of 2784283 bytes, 53.78%)
matched 933 of 1041 physics library functions (135693 of 234536 bytes, 57.86%)
```

8 new matches, none lost:
- Machine 3's batch 114 (#753): `0x83220`, `0x8bbd0`, `0x92ae0`, `0xa0e50`, `0xbee60`, `0x18a6c0`, `0x18a750` and `0x1a5910` match.

## 2026-10-24: 9521 functions match

```
matched 9521 of 11321 game functions (1495238 of 2784283 bytes, 53.70%)
matched 932 of 1041 physics library functions (134284 of 234536 bytes, 57.26%)
```

0 new matches, none lost:
- @coldspear's #749: closer scores and notes, no new match.

## 2026-10-24: 9521 functions match

```
matched 9521 of 11321 game functions (1495238 of 2784283 bytes, 53.70%)
matched 932 of 1041 physics library functions (134284 of 234536 bytes, 57.26%)
```

0 new matches, none lost:
- @coldspear's #750, #752: closer scores and notes, no new match.

## 2026-10-24: 9521 functions match

```
matched 9521 of 11321 game functions (1495238 of 2784283 bytes, 53.70%)
matched 932 of 1041 physics library functions (134284 of 234536 bytes, 57.26%)
```

1 new matches, none lost:
- Machine 3's batch 113 (#751): `0x1f3640` match.

## 2026-10-24: 9520 functions match

```
matched 9520 of 11321 game functions (1494605 of 2784283 bytes, 53.68%)
matched 931 of 1041 physics library functions (134044 of 234536 bytes, 57.15%)
```

1 new matches, none lost:
- @coldspear's #745, #746, #747: `0x24f0fc` match.

## 2026-10-24: 9519 functions match

```
matched 9519 of 11321 game functions (1493448 of 2784283 bytes, 53.64%)
matched 931 of 1041 physics library functions (134044 of 234536 bytes, 57.15%)
```

1 new matches, none lost:
- @coldspear's #742, #743: `0x73e00` match.

## 2026-10-23: 9518 functions match

```
matched 9518 of 11321 game functions (1492451 of 2784283 bytes, 53.60%)
matched 931 of 1041 physics library functions (134044 of 234536 bytes, 57.15%)
```

4 new matches, none lost:
- Machine 3's batch 112 (#744): `0x7ab60`, `0xb8d30`, `0x1763a0`, `0x1f1df0`, `0x2d8ab0`, `0x2db880`, `0x2f7b20` and `0x2f7bb0` match.

## 2026-10-23: 9514 functions match

```
matched 9514 of 11321 game functions (1491034 of 2784283 bytes, 53.55%)
matched 927 of 1041 physics library functions (132952 of 234536 bytes, 56.69%)
```

1 new matches, none lost:
- @coldspear's #741: `0x23ca0` match.

## 2026-10-23: 9513 functions match

```
matched 9513 of 11321 game functions (1490107 of 2784283 bytes, 53.52%)
matched 927 of 1041 physics library functions (132952 of 234536 bytes, 56.69%)
```

0 new matches, none lost:
- @coldspear's #740: closer scores and notes, no new match.

## 2026-10-23: 9513 functions match

```
matched 9513 of 11321 game functions (1490107 of 2784283 bytes, 53.52%)
matched 927 of 1041 physics library functions (132952 of 234536 bytes, 56.69%)
```

1 new matches, none lost:
- @coldspear's #739: `0x1d44f0` match.

## 2026-10-23: 9512 functions match

```
matched 9512 of 11321 game functions (1489204 of 2784283 bytes, 53.49%)
matched 927 of 1041 physics library functions (132952 of 234536 bytes, 56.69%)
```

0 new matches, none lost:
- @marioag0412's #733, #737: closer scores and notes, no new match.

## 2026-10-23: 9512 functions match

```
matched 9512 of 11321 game functions (1489204 of 2784283 bytes, 53.49%)
matched 927 of 1041 physics library functions (132952 of 234536 bytes, 56.69%)
```

2 new matches, none lost:
- @coldspear's #715, #734, #735: `0x1b6450` and `0x255d60` match.

## 2026-10-23: 9510 functions match

```
matched 9510 of 11321 game functions (1487689 of 2784283 bytes, 53.43%)
matched 927 of 1041 physics library functions (132952 of 234536 bytes, 56.69%)
```

1 new matches, none lost:
- @marioag0412's #718, @coldspear's #720, @coldspear's #721, @marioag0412's #723, @marioag0412's #724, @coldspear's #727, @coldspear's #729, @coldspear's #730, @coldspear's #731: `0x583c0` match.

## 2026-10-23: 9509 functions match

```
matched 9509 of 11321 game functions (1487228 of 2784283 bytes, 53.42%)
matched 927 of 1041 physics library functions (132952 of 234536 bytes, 56.69%)
```

3 new matches, none lost:
- @coldspear's #714, @marioag0412's #716, @marioag0412's #703: `0xa2ba0`, `0xee8a0` and `0x204010` match.

## 2026-10-23: 9506 functions match

```
matched 9506 of 11321 game functions (1485562 of 2784283 bytes, 53.36%)
matched 927 of 1041 physics library functions (132952 of 234536 bytes, 56.69%)
```

8 new matches, none lost:
- Machine 3's batch 111 (#719): `0x11d3b0`, `0x12b0e0`, `0x137400`, `0x1544e0`, `0x1a1100`, `0x1a7030`, `0x1cd8a0` and `0x1d1d00` match.

## 2026-10-23: 9498 functions match

```
matched 9498 of 11321 game functions (1482330 of 2784283 bytes, 53.24%)
matched 926 of 1041 physics library functions (131736 of 234536 bytes, 56.17%)
```

8 new matches, none lost:
- Machine 3's batch 110 (#713): `0x7a920`, `0xbfd20`, `0xd4ae0`, `0x159250`, `0x1b0d50`, `0x1e47d0`, `0x25a130` and `0x2c0c40` match.

## 2026-10-23: 9490 functions match

```
matched 9490 of 11321 game functions (1479780 of 2784283 bytes, 53.15%)
matched 919 of 1041 physics library functions (127789 of 234536 bytes, 54.49%)
```

5 new matches, none lost:
- Machine 3's batch 109 (#712): `0xa3420`, `0xb7930`, `0x11b710`, `0x13a720` and `0x179e80` match.

## 2026-10-23: 9485 functions match

```
matched 9485 of 11321 game functions (1478035 of 2784283 bytes, 53.08%)
matched 917 of 1041 physics library functions (126627 of 234536 bytes, 53.99%)
```

0 new matches, none lost:
- @andrewnakas's #711: closer scores and notes, no new match.

## 2026-10-23: 9485 functions match

```
matched 9485 of 11321 game functions (1478035 of 2784283 bytes, 53.08%)
matched 917 of 1041 physics library functions (126627 of 234536 bytes, 53.99%)
```

3 new matches, none lost:
- Machine 3's batch 108 (#709): `0x15b220`, `0x15dec0`, `0x2b98b0`, `0x2e96a0`, `0x2eeb40`, `0x2eeed0`, `0x2f13e0`, `0x2fa2f0`, `0x305790` and `0x317c00` match.

## 2026-10-23: 9482 functions match

```
matched 9482 of 11321 game functions (1477278 of 2784283 bytes, 53.06%)
matched 910 of 1041 physics library functions (120317 of 234536 bytes, 51.30%)
```

6 new matches, none lost:
- Machine 3's batch 107 (#706): `0xaf890`, `0xd2bf0`, `0x125260`, `0x1ff010`, `0x2bf5b0` and `0x2c2740` match.

## 2026-10-23: 9476 functions match

```
matched 9476 of 11321 game functions (1471138 of 2784283 bytes, 52.84%)
matched 901 of 1041 physics library functions (116488 of 234536 bytes, 49.67%)
```

1 new matches, none lost:
- @ccgman123's #705: `0x1f3230` match.

## 2026-10-23: 9475 functions match

```
matched 9475 of 11321 game functions (1470633 of 2784283 bytes, 52.82%)
matched 901 of 1041 physics library functions (116488 of 234536 bytes, 49.67%)
```

0 new matches, none lost:
- @ccgman123's #704: closer scores and notes, no new match.

## 2026-10-23: 9475 functions match

```
matched 9475 of 11321 game functions (1470633 of 2784283 bytes, 52.82%)
matched 901 of 1041 physics library functions (116488 of 234536 bytes, 49.67%)
```

1 new matches, none lost:
- @marioag0412's #701: `0x20bbb0` match.

## 2026-10-22: 9474 functions match

```
matched 9474 of 11321 game functions (1468781 of 2784283 bytes, 52.75%)
matched 901 of 1041 physics library functions (116488 of 234536 bytes, 49.67%)
```

1 new matches, none lost:
- @marioag0412's #699: `0x1dc8c0` match.

## 2026-10-22: 9473 functions match

```
matched 9473 of 11321 game functions (1467266 of 2784283 bytes, 52.70%)
matched 901 of 1041 physics library functions (116488 of 234536 bytes, 49.67%)
```

5 new matches, none lost:
- Machine 3's batch 106 (#695): `0x6de50`, `0x136140`, `0x1362b0`, `0x1ae820`, `0x1eea50`, `0x2f90a0`, `0x3093e0`, `0x309700`, `0x30f710`, `0x30fcb0` and `0x3101c0` match.

## 2026-10-22: 9468 functions match

```
matched 9468 of 11321 game functions (1465173 of 2784283 bytes, 52.62%)
matched 895 of 1041 physics library functions (112359 of 234536 bytes, 47.91%)
```

0 new matches, none lost:
- @marioag0412's #686, #687: closer scores and notes, no new match.

## 2026-10-22: 9468 functions match

```
matched 9468 of 11321 game functions (1465173 of 2784283 bytes, 52.62%)
matched 895 of 1041 physics library functions (112359 of 234536 bytes, 47.91%)
```

0 new matches, none lost:
- @ccgman123's #654, #663: closer scores and notes, no new match.

## 2026-10-22: 9468 functions match

```
matched 9468 of 11321 game functions (1465173 of 2784283 bytes, 52.62%)
matched 895 of 1041 physics library functions (112359 of 234536 bytes, 47.91%)
```

1 new matches, none lost:
- @marioag0412's #684, #685, #691: `0x121350` match.

## 2026-10-22: 9467 functions match

```
matched 9467 of 11321 game functions (1464639 of 2784283 bytes, 52.60%)
matched 895 of 1041 physics library functions (112359 of 234536 bytes, 47.91%)
```

10 new matches, none lost:
- Machine 3's batch 105 (#688): `0xa0700`, `0x10f430`, `0x1a264e`, `0x1a391f`, `0x1ab950`, `0x1eb440`, `0x236299`, `0x26ace0`, `0x26b120`, `0x279d80`, `0x2f28f0` and `0x2f89b0` match.

## 2026-10-22: 9457 functions match

```
matched 9457 of 11321 game functions (1462023 of 2784283 bytes, 52.51%)
matched 893 of 1041 physics library functions (109886 of 234536 bytes, 46.85%)
```

10 new matches, none lost:
- Machine 3's batch 104 (#682): `0x1ae70`, `0x83c90`, `0x86d20`, `0x94520`, `0x12ccf0`, `0x12e960`, `0x18a7b0`, `0x1bc850`, `0x24cedf` and `0x28f3b0` match.

## 2026-10-22: 9447 functions match

```
matched 9447 of 11321 game functions (1458187 of 2784283 bytes, 52.37%)
matched 888 of 1041 physics library functions (106889 of 234536 bytes, 45.57%)
```

0 new matches, none lost:
- @marioag0412's #678, #679: closer scores and notes, no new match.

## 2026-10-22: 9447 functions match

```
matched 9447 of 11321 game functions (1458187 of 2784283 bytes, 52.37%)
matched 888 of 1041 physics library functions (106889 of 234536 bytes, 45.57%)
```

11 new matches, none lost:
- Machine 3's batch 103 (#680): `0x6fd10`, `0x7b140`, `0xb6320`, `0x123f60`, `0x124c00`, `0x13cf00`, `0x162470`, `0x1cc2f0`, `0x1eb6f0`, `0x23b170` and `0x28fa60` match.

## 2026-10-22: 9436 functions match

```
matched 9436 of 11321 game functions (1453418 of 2784283 bytes, 52.20%)
matched 888 of 1041 physics library functions (106889 of 234536 bytes, 45.57%)
```

1 new matches, none lost:
- @Roasted-Codes's #627: `0x3123a0` match.

## 2026-10-22: 9436 functions match

```
matched 9436 of 11321 game functions (1453418 of 2784283 bytes, 52.20%)
matched 887 of 1041 physics library functions (106751 of 234536 bytes, 45.52%)
```

1 new matches, none lost:
- @marioag0412's #660: `0x218ca0` match.

## 2026-10-22: 9435 functions match

```
matched 9435 of 11321 game functions (1453280 of 2784283 bytes, 52.20%)
matched 887 of 1041 physics library functions (106751 of 234536 bytes, 45.52%)
```

2 new matches, none lost:
- @coldspear's #670, #676: `0xd5990` and `0xd59f0` match.

## 2026-10-22: 9433 functions match

```
matched 9433 of 11321 game functions (1453074 of 2784283 bytes, 52.19%)
matched 887 of 1041 physics library functions (106751 of 234536 bytes, 45.52%)
```

15 new matches, none lost:
- Machine 3's batch 102 (#677): `0x2c3b0`, `0x3d600`, `0x81050`, `0x1317a0`, `0x131d60`, `0x13e703`, `0x13f0e0`, `0x1907d6`, `0x1f3e40`, `0x222770`, `0x24e0e0`, `0x278b60`, `0x2909b0`, `0x2960e0` and `0x2b9750` match.

## 2026-10-22: 9418 functions match

```
matched 9418 of 11321 game functions (1446259 of 2784283 bytes, 51.94%)
matched 887 of 1041 physics library functions (106751 of 234536 bytes, 45.52%)
```

2 new matches, none lost:
- @marioag0412's #665, #666, #667, #668, #671, #672, #674: `0x6c450` and `0x101ec0` match.

## 2026-10-22: 9416 functions match

```
matched 9416 of 11321 game functions (1446094 of 2784283 bytes, 51.94%)
matched 887 of 1041 physics library functions (106751 of 234536 bytes, 45.52%)
```

9 new matches, none lost:
- Machine 3's batch 101 (#673): `0x24490`, `0x5aba0`, `0x5acc0`, `0x71f80`, `0x159690`, `0x16dad0`, `0x1a2505`, `0x1b0a10` and `0x1b1d90` match.

## 2026-10-21: 9407 functions match

```
matched 9407 of 11321 game functions (1443490 of 2784283 bytes, 51.84%)
matched 883 of 1041 physics library functions (105544 of 234536 bytes, 45.00%)
```

0 new matches, none lost:
- @marioag0412's #659: closer scores and notes, no new match.

## 2026-10-21: 9407 functions match

```
matched 9407 of 11321 game functions (1443490 of 2784283 bytes, 51.84%)
matched 883 of 1041 physics library functions (105544 of 234536 bytes, 45.00%)
```

0 new matches, none lost:
- @andrewnakas's #651, #652: closer scores and notes, no new match.

## 2026-10-21: 9407 functions match

```
matched 9407 of 11321 game functions (1443490 of 2784283 bytes, 51.84%)
matched 883 of 1041 physics library functions (105544 of 234536 bytes, 45.00%)
```

6 new matches, none lost:
- Machine 3's batch 100 (#664): `0xa7180`, `0x190a3d`, `0x1ffe00`, `0x2662f0`, `0x29df30` and `0x2bfc40` match.

## 2026-10-21: 9401 functions match

```
matched 9401 of 11321 game functions (1440185 of 2784283 bytes, 51.73%)
matched 883 of 1041 physics library functions (105544 of 234536 bytes, 45.00%)
```

1 new matches, none lost:
- @marioag0412's #657, #658, #661: `0xd0e00` match.

## 2026-10-21: 9400 functions match

```
matched 9400 of 11321 game functions (1440089 of 2784283 bytes, 51.72%)
matched 877 of 1041 physics library functions (101612 of 234536 bytes, 43.32%)
```

1 new matches, none lost:
- @marioag0412's #655: `0x1e3480` match.

## 2026-10-21: 9399 functions match

```
matched 9399 of 11321 game functions (1440003 of 2784283 bytes, 51.72%)
matched 877 of 1041 physics library functions (101612 of 234536 bytes, 43.32%)
```

16 new matches, none lost:
- Machine 3's batch 99 (#656): `0x6dae0`, `0xb4810`, `0x114c60`, `0x119020`, `0x12de70`, `0x1648d0`, `0x180b60`, `0x1b0780`, `0x1bb1d0`, `0x1be9e0`, `0x2011f0`, `0x20a2e0`, `0x23223d`, `0x247140`, `0x29f6c0`, `0x2c52e7`, `0x2ee2e0`, `0x2f8c20`, `0x302eb0`, `0x30ad20`, `0x30f030` and `0x319c20` match.

## 2026-10-21: 9383 functions match

```
matched 9383 of 11321 game functions (1431971 of 2784283 bytes, 51.43%)
matched 871 of 1041 physics library functions (99167 of 234536 bytes, 42.28%)
```

0 new matches, none lost:
- @ccgman123's #653: closer scores and notes, no new match.

## 2026-10-21: 9383 functions match

```
matched 9383 of 11321 game functions (1431971 of 2784283 bytes, 51.43%)
matched 871 of 1041 physics library functions (99167 of 234536 bytes, 42.28%)
```

0 new matches, none lost:
- @andrewnakas's #650: closer scores and notes, no new match.

## 2026-10-21: 9383 functions match

```
matched 9383 of 11321 game functions (1431971 of 2784283 bytes, 51.43%)
matched 864 of 1041 physics library functions (96316 of 234536 bytes, 41.07%)
```

11 new matches, none lost:
- Machine 3's batch 98 (#649): `0x95580`, `0xa80f0`, `0xaa4d0`, `0x140b20`, `0x178eb0`, `0x182800`, `0x2095e0`, `0x237f2a`, `0x25bcf0`, `0x262a30` and `0x26a210` match.

## 2026-10-21: 9372 functions match

```
matched 9372 of 11321 game functions (1427284 of 2784283 bytes, 51.26%)
matched 864 of 1041 physics library functions (96316 of 234536 bytes, 41.07%)
```

4 new matches, none lost:
- Machine 3's batch 97 (#648): `0x2b790`, `0xb7a40`, `0x1c8010`, `0x2bbbf6`, `0x305f60`, `0x3061c0`, `0x3062e0`, `0x307530`, `0x308590`, `0x30cc60`, `0x30ccd0`, `0x30dad0`, `0x30dba0`, `0x3111d0`, `0x3115a0`, `0x312150` and `0x31a770` match.

## 2026-10-21: 9368 functions match

```
matched 9368 of 11321 game functions (1425596 of 2784283 bytes, 51.20%)
matched 851 of 1041 physics library functions (92826 of 234536 bytes, 39.58%)
```

11 new matches, none lost:
- Machine 3's batch 96 (#647): `0x61570`, `0x71480`, `0x8e5e0`, `0x113da0`, `0x113df0`, `0x13a838`, `0x1522b0`, `0x185630`, `0x1e02f0`, `0x2b0baa` and `0x2c05f0` match.

## 2026-10-20: 9357 functions match

```
matched 9357 of 11321 game functions (1420891 of 2784283 bytes, 51.03%)
matched 844 of 1041 physics library functions (90588 of 234536 bytes, 38.62%)
```

11 new matches, none lost:
- Machine 3's batch 95 (#644): `0x78580`, `0x119650`, `0x14a370`, `0x195370`, `0x19be00`, `0x1a6a80`, `0x1dea00`, `0x1ef070`, `0x2938c0`, `0x2b0eeb` and `0x2e4ff0` match.

## 2026-10-20: 9347 functions match

```
matched 9347 of 11321 game functions (1416896 of 2784283 bytes, 50.89%)
matched 843 of 1041 physics library functions (90374 of 234536 bytes, 38.53%)
```

1 new matches, none lost:
- @Roasted-Codes's #634: `0x31b060` match.

## 2026-10-20: 9347 functions match

```
matched 9347 of 11321 game functions (1416896 of 2784283 bytes, 50.89%)
matched 842 of 1041 physics library functions (90023 of 234536 bytes, 38.38%)
```

10 new matches, none lost:
- Machine 3's batch 94 (#635): `0x9aeb0`, `0x1228f0`, `0x133ab0`, `0x184250`, `0x18eb80`, `0x1b6740`, `0x1ff7d0`, `0x20f960`, `0x2768d0` and `0x293d30` match.

## 2026-10-20: 9337 functions match

```
matched 9337 of 11321 game functions (1412211 of 2784283 bytes, 50.72%)
matched 828 of 1041 physics library functions (88826 of 234536 bytes, 37.87%)
```

11 new matches, none lost:
- Machine 3's batch 93 (#633): `0x6e410`, `0xfdd50`, `0x1701f0`, `0x1a0c90`, `0x1a3728`, `0x1a3af1`, `0x1d5bf0`, `0x2576c0`, `0x25c9d0`, `0x292e00` and `0x292f60` match.

## 2026-10-20: 9326 functions match

```
matched 9326 of 11321 game functions (1407250 of 2784283 bytes, 50.54%)
matched 828 of 1041 physics library functions (88826 of 234536 bytes, 37.87%)
```

1 new matches, none lost:
- @Roasted-Codes's #631: `0x30c330` match.

## 2026-10-20: 9326 functions match

```
matched 9326 of 11321 game functions (1407250 of 2784283 bytes, 50.54%)
matched 827 of 1041 physics library functions (88716 of 234536 bytes, 37.83%)
```

3 new matches, none lost:
- Machine 3's batch 92 (#629): `0x113e90`, `0x1b9e70` and `0x2a09c0` match.

## 2026-10-20: 9323 functions match

```
matched 9323 of 11321 game functions (1406285 of 2784283 bytes, 50.51%)
matched 827 of 1041 physics library functions (88716 of 234536 bytes, 37.83%)
```

8 new matches, none lost:
- Machine 3's batch 91 (#628): `0x61ac0`, `0xba350`, `0xbf830`, `0x1b1100`, `0x1f5ab0`, `0x225730`, `0x245400` and `0x2afeae` match.

## 2026-10-20: 9315 functions match

```
matched 9315 of 11321 game functions (1402183 of 2784283 bytes, 50.36%)
matched 827 of 1041 physics library functions (88716 of 234536 bytes, 37.83%)
```

3 new matches, none lost:
- @Roasted-Codes's #624: `0x2de890`, `0x2ded10` and `0x2df520` match.

## 2026-10-20: 9315 functions match

```
matched 9315 of 11321 game functions (1402183 of 2784283 bytes, 50.36%)
matched 824 of 1041 physics library functions (88459 of 234536 bytes, 37.72%)
```

11 new matches, none lost:
- @Roasted-Codes's #617: `0x2ecc80`, `0x2ecd00`, `0x2ecd80`, `0x2ece10`, `0x2ece90`, `0x2ecf20`, `0x2ecfa0`, `0x2ed030`, `0x2ed7f0`, `0x2ed800` and `0x2edbd0` match.

## 2026-10-20: 9315 functions match

```
matched 9315 of 11321 game functions (1402183 of 2784283 bytes, 50.36%)
matched 813 of 1041 physics library functions (87157 of 234536 bytes, 37.16%)
```

9 new matches, none lost:
- Machine 3's batch 90 (#626): `0x694c0`, `0x7a330`, `0x8ca70`, `0x132220`, `0x13a532`, `0x1b0e40`, `0x1b13b0`, `0x1b7770` and `0x261ec0` match.

## 2026-10-20: 9306 functions match

```
matched 9306 of 11321 game functions (1396943 of 2784283 bytes, 50.17%)
matched 813 of 1041 physics library functions (87157 of 234536 bytes, 37.16%)
```

0 new matches, none lost:
- @andrewnakas's #623: closer scores and notes, no new match.

## 2026-10-20: 9306 functions match

```
matched 9306 of 11321 game functions (1396943 of 2784283 bytes, 50.17%)
matched 811 of 1041 physics library functions (86547 of 234536 bytes, 36.90%)
```

9 new matches, none lost:
- Machine 3's batch 89 (#625): `0x43a40`, `0x59890`, `0x65a60`, `0x9fbf0`, `0x11eed0`, `0x1a4336`, `0x1b9640`, `0x2469b0` and `0x2c2910` match.

## 2026-10-20: 9297 functions match

```
matched 9297 of 11321 game functions (1392522 of 2784283 bytes, 50.01%)
matched 811 of 1041 physics library functions (86547 of 234536 bytes, 36.90%)
```

12 new matches, none lost:
- Machine 3's batch 88 (#622): `0x17000`, `0x119380`, `0x168f40`, `0x16c2f0`, `0x18f62b`, `0x1c2600`, `0x1d9370`, `0x212f40`, `0x232d77`, `0x258230`, `0x273ac0` and `0x2b07e2` match.

## 2026-10-20: 9285 functions match

```
matched 9285 of 11321 game functions (1386144 of 2784283 bytes, 49.78%)
matched 811 of 1041 physics library functions (86547 of 234536 bytes, 36.90%)
```

9 new matches, none lost:
- Machine 3's batch 87 (#621): `0x34770`, `0x3db00`, `0xb8ee0`, `0x170d70`, `0x178360`, `0x1aa750`, `0x1e6fe0`, `0x2243c0` and `0x23ea80` match.

## 2026-10-20: 9276 functions match

```
matched 9276 of 11321 game functions (1380509 of 2784283 bytes, 49.58%)
matched 805 of 1041 physics library functions (85346 of 234536 bytes, 36.39%)
```

9 new matches, none lost:
- Machine 3's batch 86 (#620): `0x34420`, `0x4bcc0`, `0xa0c50`, `0xd16d0`, `0x173fd0`, `0x1f8510`, `0x2118c0`, `0x22a110` and `0x23cea0` match.

## 2026-10-20: 9267 functions match

```
matched 9267 of 11321 game functions (1375353 of 2784283 bytes, 49.40%)
matched 805 of 1041 physics library functions (85346 of 234536 bytes, 36.39%)
```

0 new matches, none lost:
- Opus lane the physics library round 27: 0x22c720, 0x22c740, 0x22c780, 0x22c7b0, 0x22c800, 0x22ca00, 0x22ca70 and 0x316460 match.

## 2026-10-20: 9267 functions match

```
matched 9267 of 11321 game functions (1375353 of 2784283 bytes, 49.40%)
matched 794 of 1041 physics library functions (80813 of 234536 bytes, 34.46%)
```

6 new matches, none lost:
- Machine 3's batch 85 (#619): `0x1241b0`, `0x141590`, `0x1b1970`, `0x22c3e0`, `0x2440a0` and `0x25a380` match.

## 2026-10-20: 9262 functions match

```
matched 9262 of 11321 game functions (1372261 of 2784283 bytes, 49.29%)
matched 793 of 1041 physics library functions (79984 of 234536 bytes, 34.10%)
```

0 new matches, none lost:
- @andrewnakas's #616: closer scores and notes, no new match.

## 2026-10-19: 9262 functions match

```
matched 9262 of 11321 game functions (1372261 of 2784283 bytes, 49.29%)
matched 788 of 1041 physics library functions (77708 of 234536 bytes, 33.13%)
```

10 new matches, none lost:
- Machine 3's batch 84 (#615): `0x17960`, `0xaa260`, `0xb87b0`, `0xbb430`, `0x13c780`, `0x181800`, `0x1a6340`, `0x20ec80`, `0x265d30` and `0x26ba60` match.

## 2026-10-19: 9252 functions match

```
matched 9252 of 11321 game functions (1366058 of 2784283 bytes, 49.06%)
matched 758 of 1041 physics library functions (73825 of 234536 bytes, 31.48%)
```

0 new matches, none lost:
- @andrewnakas's #613: closer scores and notes, no new match.

## 2026-10-19: 9252 functions match

```
matched 9252 of 11321 game functions (1366058 of 2784283 bytes, 49.06%)
matched 758 of 1041 physics library functions (73825 of 234536 bytes, 31.48%)
```

10 new matches, none lost:
- Machine 3's batch 83 (#614): `0x8b4d0`, `0x92330`, `0x9dfc0`, `0xc0230`, `0x117080`, `0x156ed0`, `0x1b47b0`, `0x1e9ad0`, `0x265680` and `0x280ac0` match.

## 2026-10-19: 9242 functions match

```
matched 9242 of 11321 game functions (1359202 of 2784283 bytes, 48.82%)
matched 758 of 1041 physics library functions (73825 of 234536 bytes, 31.48%)
```

0 new matches, none lost:
- @andrewnakas's #612: closer scores and notes, no new match.

## 2026-10-19: 9242 functions match

```
matched 9242 of 11321 game functions (1359202 of 2784283 bytes, 48.82%)
matched 758 of 1041 physics library functions (73825 of 234536 bytes, 31.48%)
```

0 new matches, none lost:
- @andrewnakas's #604, #606, #609: closer scores and notes, no new match.

## 2026-10-19: 9242 functions match

```
matched 9242 of 11321 game functions (1359202 of 2784283 bytes, 48.82%)
matched 748 of 1041 physics library functions (72834 of 234536 bytes, 31.05%)
```

11 new matches, none lost:
- Machine 3's batch 82 (#605): `0x16f60`, `0x99640`, `0x142da0`, `0x1e83c0`, `0x1f4a20`, `0x225880`, `0x225910`, `0x25ec90`, `0x277b80`, `0x29da40` and `0x2b41ea` match.

## 2026-10-19: 9231 functions match

```
matched 9231 of 11321 game functions (1353371 of 2784283 bytes, 48.61%)
matched 745 of 1041 physics library functions (71560 of 234536 bytes, 30.51%)
```

0 new matches, none lost:
- @andrewnakas's #603: closer scores and notes, no new match.

## 2026-10-19: 9231 functions match

```
matched 9231 of 11321 game functions (1353371 of 2784283 bytes, 48.61%)
matched 745 of 1041 physics library functions (71560 of 234536 bytes, 30.51%)
```

8 new matches, none lost:
- Machine 3's batch 81 (#602): `0xa69a0`, `0xb69d0`, `0x15be20`, `0x16bf70`, `0x1bd610`, `0x24a190`, `0x278da0` and `0x2ae9d0` match.

## 2026-10-19: 9223 functions match

```
matched 9223 of 11321 game functions (1350211 of 2784283 bytes, 48.49%)
matched 745 of 1041 physics library functions (71560 of 234536 bytes, 30.51%)
```

0 new matches, none lost:
- @andrewnakas's #595, #596, #598, #599, #600, #601: closer scores and notes, no new match.

## 2026-10-19: 9223 functions match

```
matched 9223 of 11321 game functions (1350211 of 2784283 bytes, 48.49%)
matched 725 of 1041 physics library functions (66335 of 234536 bytes, 28.28%)
```

0 new matches, none lost:
- @andrewnakas's #591, #594: closer scores and notes, no new match.

## 2026-10-19: 9223 functions match

```
matched 9223 of 11321 game functions (1350211 of 2784283 bytes, 48.49%)
matched 725 of 1041 physics library functions (66335 of 234536 bytes, 28.28%)
```

9 new matches, none lost:
- Machine 3's batch 80 (#597): `0x84630`, `0x9bd40`, `0x1101e0`, `0x15d770`, `0x18e960`, `0x274470`, `0x2798a0`, `0x27b1d0` and `0x27bfe0` match.

## 2026-10-19: 9214 functions match

```
matched 9214 of 11321 game functions (1343436 of 2784283 bytes, 48.25%)
matched 626 of 1041 physics library functions (55835 of 234536 bytes, 23.81%)
```

13 new matches, none lost:
- Machine 3's batch 79 (#589): `0xbcc20`, `0x1a77a0`, `0x1c1e70`, `0x273480`, `0x2735c0`, `0x2736c0`, `0x273900`, `0x2739d0`, `0x273f30`, `0x274140`, `0x275a50`, `0x275b60` and `0x275d70` match.

## 2026-10-19: 9201 functions match

```
matched 9201 of 11321 game functions (1338766 of 2784283 bytes, 48.08%)
matched 565 of 1041 physics library functions (49782 of 234536 bytes, 21.23%)
```

16 new matches, none lost:
- Machine 3's batch 78 (#588): `0xb9a90`, `0x122b40`, `0x14d040`, `0x16bd10`, `0x16c110`, `0x16cfa0`, `0x1a01e0`, `0x1e75d0`, `0x226a60`, `0x284a20`, `0x285400`, `0x285e90`, `0x286a00`, `0x287590`, `0x288120` and `0x2beee0` match.

## 2026-10-19: 9185 functions match

```
matched 9185 of 11321 game functions (1328412 of 2784283 bytes, 47.71%)
matched 497 of 1041 physics library functions (42834 of 234536 bytes, 18.26%)
```

10 new matches, none lost:
- Machine 3's batch 77 (#587): `0x211a0`, `0x6fa60`, `0x14a6d0`, `0x196dd0`, `0x196e60`, `0x1970a0`, `0x1cf950`, `0x1d5500`, `0x256b00` and `0x273d30` match.

## 2026-10-19: 9175 functions match

```
matched 9175 of 11321 game functions (1325653 of 2784283 bytes, 47.61%)
matched 497 of 1041 physics library functions (42834 of 234536 bytes, 18.26%)
```

0 new matches, none lost:
- @andrewnakas's #582, #583: closer scores and notes, no new match.

## 2026-10-19: 9175 functions match

```
matched 9175 of 11321 game functions (1325653 of 2784283 bytes, 47.61%)
matched 490 of 1041 physics library functions (41489 of 234536 bytes, 17.69%)
```

1 new matches, none lost:
- @andrewnakas's 0xdc370 from #573: the base reference object's destructor matches.

## 2026-10-18: 9174 functions match

```
matched 9174 of 11321 game functions (1325610 of 2784283 bytes, 47.61%)
matched 421 of 1041 physics library functions (26508 of 234536 bytes, 11.30%)
```

0 new matches, none lost:
- @andrewnakas's #571: closer scores and notes, no new match.

## 2026-10-18: 9174 functions match

```
matched 9174 of 11321 game functions (1325610 of 2784283 bytes, 47.61%)
matched 421 of 1041 physics library functions (26508 of 234536 bytes, 11.30%)
```

1 new matches, none lost:
- @RWayne93's 0x2116c0 from #567: the creature's parent-unit conversion check matches.

## 2026-10-18: 9173 functions match

```
matched 9173 of 11321 game functions (1325568 of 2784283 bytes, 47.61%)
matched 421 of 1041 physics library functions (26508 of 234536 bytes, 11.30%)
```

10 new matches, none lost:
- Machine 3's batch 76 (#572): `0x22c30`, `0x70280`, `0x70d60`, `0x10a390`, `0x10a520`, `0x1140b0`, `0x125690`, `0x202570`, `0x2b233d` and `0x2b6db1` match.

## 2026-10-18: 9163 functions match

```
matched 9163 of 11321 game functions (1322388 of 2784283 bytes, 47.49%)
matched 363 of 1041 physics library functions (19117 of 234536 bytes, 8.15%)
```

0 new matches, none lost:
- @andrewnakas's #571 (five commits): behaviour fixes for machine 3's unmatched 0x1d96d0, 0x4ff50, 0x497a0, 0x133390 and 0x112e20.

## 2026-10-18: 9163 functions match

```
matched 9163 of 11321 game functions (1322388 of 2784283 bytes, 47.49%)
matched 318 of 1041 physics library functions (14861 of 234536 bytes, 6.34%)
```

14 new matches, none lost:
- Machine 3's batch 75 (#570): `0x209b0`, `0x95410`, `0x122bc0`, `0x1870a0`, `0x1a2965`, `0x1caa40`, `0x20f6a0`, `0x221e30`, `0x226190`, `0x23482c`, `0x234a97`, `0x262180`, `0x29db90` and `0x29ffb0` match.

## 2026-10-18: 9149 functions match

```
matched 9149 of 11321 game functions (1316539 of 2784283 bytes, 47.28%)
matched 221 of 1041 physics library functions (8932 of 234536 bytes, 3.81%)
```

0 new matches, none lost:
- @andrewnakas's #566: closer scores and notes, no new match.

## 2026-10-18: 9149 functions match

```
matched 9149 of 11321 game functions (1316539 of 2784283 bytes, 47.28%)
matched 221 of 1041 physics library functions (8932 of 234536 bytes, 3.81%)
```

12 new matches, none lost:
- Machine 3's batch 74 (#569): `0x683a0`, `0x7a9b0`, `0x9ffa0`, `0xad9e0`, `0xd30d0`, `0x1cb230`, `0x1e0fe0`, `0x1e6120`, `0x1ea770`, `0x20d0c0`, `0x28e600` and `0x2b9a00` match.

## 2026-10-18: 9137 functions match

```
matched 9137 of 11321 game functions (1312554 of 2784283 bytes, 47.14%)
matched 221 of 1041 physics library functions (8932 of 234536 bytes, 3.81%)
```

11 new matches, none lost:
- Machine 3's batch 73 (#568): `0x26ca0`, `0x5c350`, `0x5c3f0`, `0x66050`, `0xb42b0`, `0xc1a80`, `0x163400`, `0x1be840`, `0x1d1910`, `0x200110` and `0x22bbca` match.

## 2026-10-18: 9126 functions match

```
matched 9126 of 11321 game functions (1308912 of 2784283 bytes, 47.01%)
```

10 new matches, none lost:
- Machine 3's batch 72 (#565): `0xbbfc0`, `0xbc070`, `0x174f80`, `0x1abda0`, `0x1ee820`, `0x24b869`, `0x2613d0`, `0x2687a0`, `0x26d3f0` and `0x2c1c00` match.

## 2026-10-18: 9116 functions match

```
matched 9116 of 11321 game functions (1306275 of 2784283 bytes, 46.92%)
```

1 new matches, none lost:
- Our key lane's round k3r12 (machine 3's loan): `0x1e0160` match.

## 2026-10-18: 9115 functions match

```
matched 9115 of 11321 game functions (1305886 of 2784283 bytes, 46.90%)
```

9 new matches, none lost:
- Machine 3's batch 71 (#564): `0x5c010`, `0x68c00`, `0x69a00`, `0x9d110`, `0xa9570`, `0xb4670`, `0x137000`, `0x1bf230` and `0x291800` match.

## 2026-10-18: 9106 functions match

```
matched 9106 of 11321 game functions (1302419 of 2784283 bytes, 46.78%)
```

1 new matches, none lost:
- Our key lane's round k3r11 (machine 3's loan): `0x2c790` match.

## 2026-10-18: 9105 functions match

```
matched 9105 of 11321 game functions (1302156 of 2784283 bytes, 46.77%)
```

0 new matches, none lost:
- @BirchWoodGod's #562: closer scores and notes, no new match.

## 2026-10-18: 9105 functions match

```
matched 9105 of 11321 game functions (1302156 of 2784283 bytes, 46.77%)
```

1 new matches, none lost:
- Our key lane's round k3r10 (machine 3's loan): `0x2c8a0` match.

## 2026-10-18: 9104 functions match

```
matched 9104 of 11321 game functions (1301807 of 2784283 bytes, 46.76%)
```

0 new matches, none lost:
- @BirchWoodGod's #563: closer scores and notes, no new match.

## 2026-10-18: 9104 functions match

```
matched 9104 of 11321 game functions (1301807 of 2784283 bytes, 46.76%)
```

6 new matches, none lost:
- @BirchWoodGod's #560: `0x12fa0`, `0x4c2b0`, `0x4d640`, `0x4d720`, `0x4d9c0` and `0x4daa0` match.

## 2026-10-18: 9098 functions match

```
matched 9098 of 11321 game functions (1299557 of 2784283 bytes, 46.67%)
```

1 new matches, none lost:
- @BirchWoodGod's #555: `0x1892a0` match.

## 2026-10-18: 9097 functions match

```
matched 9097 of 11321 game functions (1299405 of 2784283 bytes, 46.67%)
```

1 new matches, none lost:
- @BirchWoodGod's #559: `0x16f120` match.

## 2026-10-18: 9096 functions match

```
matched 9096 of 11321 game functions (1299298 of 2784283 bytes, 46.67%)
```

1 new matches, none lost:
- @BirchWoodGod's #556: `0x12490` match.

## 2026-10-18: 9095 functions match

```
matched 9095 of 11321 game functions (1299094 of 2784283 bytes, 46.66%)
```

0 new matches, none lost:
- @andrewnakas's #557: closer scores and notes, no new match.

## 2026-10-18: 9095 functions match

```
matched 9095 of 11321 game functions (1299094 of 2784283 bytes, 46.66%)
```

10 new matches, none lost:
- Machine 3's batch 70 (#558): `0x59bd0`, `0x609e0`, `0x619b0`, `0x9f880`, `0xb4450`, `0xc3cf0`, `0x113410`, `0x1b02a0`, `0x246d80` and `0x273150` match.

## 2026-10-17: 9085 functions match

```
matched 9085 of 11321 game functions (1294047 of 2784283 bytes, 46.48%)
```

2 new matches, none lost:
- Our key lane's round k3r7 (machine 3's loan): `0x2dd30` and `0xa36a0` match.

## 2026-10-17: 9083 functions match

```
matched 9083 of 11321 game functions (1292850 of 2784283 bytes, 46.43%)
```

11 new matches, none lost:
- Machine 3's batch 69 (#554): `0x17420`, `0x658c0`, `0x698e0`, `0x82980`, `0x85140`, `0xaab40`, `0x140960`, `0x1bc980`, `0x23dc40`, `0x2ab0a0` and `0x2afdbc` match.

## 2026-10-17: 9072 functions match

```
matched 9072 of 11321 game functions (1289819 of 2784283 bytes, 46.32%)
```

10 new matches, none lost:
- Machine 3's batch 68 (#553): `0x458d0`, `0x45a80`, `0x63220`, `0x6e910`, `0x73ca0`, `0xc09c0`, `0x17bef0`, `0x1d9470`, `0x235e5e` and `0x240820` match.

## 2026-10-17: 9062 functions match

```
matched 9062 of 11321 game functions (1285831 of 2784283 bytes, 46.18%)
```

0 new matches, none lost:
- @andrewnakas's #552: closer scores and notes, no new match.

## 2026-10-17: 9062 functions match

```
matched 9062 of 11321 game functions (1285831 of 2784283 bytes, 46.18%)
```

0 new matches, none lost:
- @RWayne93's #549: closer scores and notes, no new match.

## 2026-10-17: 9062 functions match

```
matched 9062 of 11321 game functions (1285831 of 2784283 bytes, 46.18%)
```

10 new matches, none lost:
- Machine 3's batch 67 (#551): `0x22070`, `0x25e50`, `0x29080`, `0x9bad0`, `0x13a690`, `0x1829b0`, `0x1af810`, `0x220790`, `0x290f60` and `0x2912c0` match.

## 2026-10-17: 9052 functions match

```
matched 9052 of 11321 game functions (1279101 of 2784283 bytes, 45.94%)
```

11 new matches, none lost:
- Machine 3's batch 66 (#550): `0x21a80`, `0x26e50`, `0x6bff0`, `0x992d0`, `0x1821d0`, `0x1e90b0`, `0x218b00`, `0x23f990`, `0x2508a8`, `0x256070` and `0x2761d0` match.

## 2026-10-17: 9041 functions match

```
matched 9041 of 11321 game functions (1272934 of 2784283 bytes, 45.72%)
```

1 new matches, none lost:
- Our key lane's round k3r3 (machine 3's loan): `0x2af7b0` match.

## 2026-10-17: 9040 functions match

```
matched 9040 of 11321 game functions (1272869 of 2784283 bytes, 45.72%)
```

13 new matches, none lost:
- Machine 3's batch 65 (#548): `0x214f0`, `0x246a0`, `0x251b0`, `0x276d0`, `0x352e0`, `0x47ea0`, `0x9ba90`, `0xb5110`, `0xfda00`, `0x12a0b0`, `0x1b7000`, `0x1bdad0` and `0x25ab50` match.

## 2026-10-17: 9027 functions match

```
matched 9027 of 11321 game functions (1267121 of 2784283 bytes, 45.51%)
```

3 new matches, none lost:
- Our key lane's round k1r21 (machine 3's loan): `0x2641c0`, `0x276160` and `0x2a7cf0` match.

## 2026-10-17: 9024 functions match

```
matched 9024 of 11321 game functions (1266818 of 2784283 bytes, 45.50%)
```

11 new matches, none lost:
- Machine 3's batch 64 (#547): `0x8b0a0`, `0xb5920`, `0x11c120`, `0x121120`, `0x1890c0`, `0x189400`, `0x1d90e0`, `0x2151f0`, `0x22c330`, `0x2511b6` and `0x2c0740` match.

## 2026-10-17: 9013 functions match

```
matched 9013 of 11321 game functions (1264095 of 2784283 bytes, 45.40%)
```

0 new matches, none lost:
- @coldspear's #546: closer scores and notes, no new match.

## 2026-10-17: 9013 functions match

```
matched 9013 of 11321 game functions (1264095 of 2784283 bytes, 45.40%)
```

2 new matches, none lost:
- Our key lane's round k3r2 (machine 3's loan): `0x1f2e60` and `0x1f8940` match.

## 2026-10-17: 9011 functions match

```
matched 9011 of 11321 game functions (1263412 of 2784283 bytes, 45.38%)
```

10 new matches, none lost:
- Machine 3's batch 63 (#545): `0x245c0`, `0x29370`, `0x296c0`, `0x2b000`, `0x351a0`, `0xa85c0`, `0x1afcf0`, `0x1ba5c0`, `0x1bf5c0` and `0x2772b0` match.

## 2026-10-17: 9001 functions match

```
matched 9001 of 11321 game functions (1258739 of 2784283 bytes, 45.21%)
```

1 new matches, none lost:
- Our key lane's round k3r1 (machine 3's loan): `0x1b0f20` match.

## 2026-10-17: 9000 functions match

```
matched 9000 of 11321 game functions (1258402 of 2784283 bytes, 45.20%)
```

0 new matches, none lost:
- @BirchWoodGod's #537: closer scores and notes, no new match.

## 2026-10-17: 9000 functions match

```
matched 9000 of 11321 game functions (1258402 of 2784283 bytes, 45.20%)
```

2 new matches, none lost:
- @BirchWoodGod's #536: `0x2bc420` and `0x2bc4f0` match.

## 2026-10-17: 8998 functions match

```
matched 8998 of 11321 game functions (1258003 of 2784283 bytes, 45.18%)
```

1 new matches, none lost:
- @BirchWoodGod's #530: `0x1b3880` match.

## 2026-10-17: 8997 functions match

```
matched 8997 of 11321 game functions (1257651 of 2784283 bytes, 45.17%)
```

3 new matches, none lost:
- @BirchWoodGod's #543: `0x1c6f60`, `0x1c7100` and `0x1c7200` match.

## 2026-10-17: 8994 functions match

```
matched 8994 of 11321 game functions (1256759 of 2784283 bytes, 45.14%)
```

3 new matches, none lost:
- @BirchWoodGod's #542: `0xa5650`, `0xa5850` and `0xa5bd0` match.

## 2026-10-17: 8991 functions match

```
matched 8991 of 11321 game functions (1255985 of 2784283 bytes, 45.11%)
```

2 new matches, none lost:
- Our key lane's round 20 (machine 3's loan): `0x178bc0` and `0x293b30` match.

## 2026-10-17: 8989 functions match

```
matched 8989 of 11321 game functions (1255288 of 2784283 bytes, 45.08%)
```

3 new matches, none lost:
- @BirchWoodGod's #541: `0x127d00`, `0x127f10` and `0x21d5a0` match.

## 2026-10-17: 8986 functions match

```
matched 8986 of 11321 game functions (1254702 of 2784283 bytes, 45.06%)
```

1 new matches, none lost:
- @BirchWoodGod's #540: `0x22d2ee` match.

## 2026-10-17: 8985 functions match

```
matched 8985 of 11321 game functions (1254342 of 2784283 bytes, 45.05%)
```

10 new matches, none lost:
- Machine 3's batch 62 (#539): `0x78210`, `0x10dbc0`, `0x10e920`, `0x1b0020`, `0x1cb4c0`, `0x1f0230`, `0x201100`, `0x2356d8`, `0x275cb0` and `0x2aca50` match.

## 2026-10-17: 8975 functions match

```
matched 8975 of 11321 game functions (1252495 of 2784283 bytes, 44.98%)
```

1 new matches, none lost:
- @BirchWoodGod's #535: `0x1e13f0` match.

## 2026-10-17: 8974 functions match

```
matched 8974 of 11321 game functions (1252229 of 2784283 bytes, 44.97%)
```

2 new matches, none lost:
- @BirchWoodGod's #534: `0x57080` and `0x577d0` match.

## 2026-10-17: 8972 functions match

```
matched 8972 of 11321 game functions (1251355 of 2784283 bytes, 44.94%)
```

4 new matches, none lost:
- @BirchWoodGod's #533: `0x253765`, `0x2538f5`, `0x253b1a` and `0x2541b2` match.

## 2026-10-17: 8968 functions match

```
matched 8968 of 11321 game functions (1250508 of 2784283 bytes, 44.91%)
```

2 new matches, none lost:
- @BirchWoodGod's #531: `0x193010` and `0x194c10` match.

## 2026-10-17: 8966 functions match

```
matched 8966 of 11321 game functions (1249836 of 2784283 bytes, 44.89%)
```

10 new matches, none lost:
- Machine 3's batch 61 (#532): `0xb40b0`, `0x1039a0`, `0x182020`, `0x1a0b40`, `0x1ae440`, `0x1c6dc0`, `0x1d1a20`, `0x21d970`, `0x2447f0` and `0x25c440` match.

## 2026-10-17: 8956 functions match

```
matched 8956 of 11321 game functions (1247297 of 2784283 bytes, 44.80%)
```

2 new matches, none lost:
- @BirchWoodGod's #529: `0x5e210` and `0x5fb00` match.

## 2026-10-17: 8954 functions match

```
matched 8954 of 11321 game functions (1246909 of 2784283 bytes, 44.78%)
```

3 new matches, none lost:
- @BirchWoodGod's #528: `0x420a0`, `0x42760` and `0x42850` match.

## 2026-10-17: 8951 functions match

```
matched 8951 of 11321 game functions (1245545 of 2784283 bytes, 44.73%)
```

1 new matches, none lost:
- @BirchWoodGod's #526: `0x97240` match.

## 2026-10-17: 8950 functions match

```
matched 8950 of 11321 game functions (1244905 of 2784283 bytes, 44.71%)
```

0 new matches, none lost:
- @BirchWoodGod's #525: closer scores and notes, no new match.

## 2026-10-17: 8950 functions match

```
matched 8950 of 11321 game functions (1244905 of 2784283 bytes, 44.71%)
```

11 new matches, none lost:
- Machine 3's batch 60 (#527): `0x3d000`, `0x53e30`, `0x5a090`, `0x5a880`, `0x5dac0`, `0x73bc0`, `0x123d80`, `0x1c4b00`, `0x1c6c80`, `0x1ca9f0` and `0x2273d0` match.

## 2026-10-17: 8939 functions match

```
matched 8939 of 11321 game functions (1241262 of 2784283 bytes, 44.58%)
```

3 new matches, none lost:
- @BirchWoodGod's #524: `0x1ba00`, `0x1bf50` and `0x1c1b0` match.

## 2026-10-17: 8936 functions match

```
matched 8936 of 11321 game functions (1240220 of 2784283 bytes, 44.54%)
```

1 new matches, none lost:
- @BirchWoodGod's #523: `0x2135c0` match.

## 2026-10-17: 8935 functions match

```
matched 8935 of 11321 game functions (1239974 of 2784283 bytes, 44.53%)
```

1 new matches, none lost:
- @BirchWoodGod's #521: `0x249c90` match.

## 2026-10-17: 8934 functions match

```
matched 8934 of 11321 game functions (1239846 of 2784283 bytes, 44.53%)
```

1 new matches, none lost:
- @BirchWoodGod's #520: `0x2399da` match.

## 2026-10-17: 8933 functions match

```
matched 8933 of 11321 game functions (1239747 of 2784283 bytes, 44.53%)
```

1 new matches, none lost:
- @RWayne93's #522: `0x8ef60` match.

## 2026-10-16: 8932 functions match

```
matched 8932 of 11321 game functions (1239714 of 2784283 bytes, 44.53%)
```

5 new matches, none lost:
- @BirchWoodGod's #519: `0x14f60`, `0x15ec0`, `0x1d770`, `0x1dd60` and `0x1e5e0` match.

## 2026-10-16: 8927 functions match

```
matched 8927 of 11321 game functions (1235990 of 2784283 bytes, 44.39%)
```

5 new matches, none lost:
- @BirchWoodGod's #517: `0x91400`, `0x915d0`, `0x91690`, `0x916e0` and `0x91fc0` match.

## 2026-10-16: 8922 functions match

```
matched 8922 of 11321 game functions (1234823 of 2784283 bytes, 44.35%)
```

12 new matches, none lost:
- Machine 3's batch 59 (#518): `0x5fa30`, `0x63f50`, `0x63ff0`, `0x76aa0`, `0xb8ca0`, `0xbfa40`, `0xc0040`, `0x11c5f0`, `0x122c10`, `0x1f2fe0`, `0x2003dc` and `0x26c180` match.

## 2026-10-16: 8910 functions match

```
matched 8910 of 11321 game functions (1231523 of 2784283 bytes, 44.23%)
```

3 new matches, none lost:
- @BirchWoodGod's #508, #509: `0x7f190`, `0x7fa40` and `0x1b52a0` match.

## 2026-10-16: 8907 functions match

```
matched 8907 of 11321 game functions (1230810 of 2784283 bytes, 44.21%)
```

4 new matches, none lost:
- @BirchWoodGod's #514: `0x216c70`, `0x216ce0`, `0x2174b0` and `0x217520` match.

## 2026-10-16: 8903 functions match

```
matched 8903 of 11321 game functions (1230353 of 2784283 bytes, 44.19%)
```

2 new matches, none lost:
- @BirchWoodGod's #512: `0x14600` and `0x15d70` match.

## 2026-10-16: 8901 functions match

```
matched 8901 of 11321 game functions (1229438 of 2784283 bytes, 44.16%)
```

3 new matches, none lost:
- @BirchWoodGod's #511: `0x150400`, `0x1515e0` and `0x151940` match.

## 2026-10-16: 8898 functions match

```
matched 8898 of 11321 game functions (1228395 of 2784283 bytes, 44.12%)
```

1 new matches, none lost:
- @BirchWoodGod's #510: `0xe5040` match.

## 2026-10-16: 8897 functions match

```
matched 8897 of 11321 game functions (1227891 of 2784283 bytes, 44.10%)
```

1 new matches, none lost:
- Our key lane's round 40 (machine 3's loan): `0xf1070` match.

## 2026-10-16: 8896 functions match

```
matched 8896 of 11321 game functions (1227280 of 2784283 bytes, 44.08%)
```

9 new matches, none lost:
- Machine 3's batch 58 (#507): `0x13c20`, `0x54030`, `0x93aa0`, `0x2843a0`, `0x284de0`, `0x285750`, `0x286320`, `0x286e40` and `0x287a30` match.

## 2026-10-16: 8887 functions match

```
matched 8887 of 11321 game functions (1215068 of 2784283 bytes, 43.64%)
```

9 new matches, none lost:
- Machine 3's batch 57 (#504): `0x24a70`, `0x6a2e0`, `0xb89b0`, `0x1b39e0`, `0x208e10`, `0x20e190`, `0x20eeb0`, `0x20f0a0` and `0x210f00` match.

## 2026-10-16: 8878 functions match

```
matched 8878 of 11321 game functions (1212467 of 2784283 bytes, 43.55%)
```

9 new matches, none lost:
- Machine 3's batch 56 (#503): `0x991d0`, `0x128700`, `0x18ef00`, `0x20e720`, `0x210970`, `0x210a30`, `0x210ac0`, `0x210b60` and `0x26b290` match.

## 2026-10-16: 8869 functions match

```
matched 8869 of 11321 game functions (1209191 of 2784283 bytes, 43.43%)
```

9 new matches, none lost:
- Machine 3's batch 55 (#502): `0x20f30`, `0x5e030`, `0x5fac0`, `0x69110`, `0x6c1d0`, `0x212100`, `0x23c980`, `0x23ca20` and `0x23cbb0` match.

## 2026-10-15: 8860 functions match

```
matched 8860 of 11321 game functions (1205994 of 2784283 bytes, 43.31%)
```

9 new matches, none lost:
- Machine 3's batch 54 (#501): `0x65770`, `0x6d270`, `0x75a90`, `0x8e0f0`, `0xfd980`, `0x1b4e70`, `0x20fe20`, `0x21ec00` and `0x265cb0` match.

## 2026-10-15: 8851 functions match

```
matched 8851 of 11321 game functions (1204305 of 2784283 bytes, 43.25%)
```

10 new matches, none lost:
- Machine 3's batch 53 (#500): `0x564c0`, `0x61050`, `0x91800`, `0x91860`, `0x923c0`, `0x238459`, `0x267840`, `0x279e40`, `0x27a060` and `0x2b8e10` match.

## 2026-10-15: 8841 functions match

```
matched 8841 of 11321 game functions (1201429 of 2784283 bytes, 43.15%)
```

11 new matches, none lost:
- Machine 3's batch 52 (#499): `0x5f7c0`, `0x6c170`, `0x6cc10`, `0xc0b00`, `0x13c050`, `0x18ec20`, `0x18ee60`, `0x18f100`, `0x224d90`, `0x2382d6` and `0x240d70` match.

## 2026-10-15: 8830 functions match

```
matched 8830 of 11321 game functions (1199360 of 2784283 bytes, 43.08%)
```

2 new matches, none lost:
- The inventory now splits three rows that each held two retail functions (machine 3's request): `0x2b557a` and `0x2b8da0` match, and `0x238459`, `0x2b55ae` and `0x2b8e10` get rows of their own.

## 2026-10-15: 8828 functions match

```
matched 8828 of 11318 game functions (1199196 of 2784283 bytes, 43.07%)
```

12 new matches, none lost:
- Machine 3's batch 51 (#498): `0x5c9e0`, `0x649c0`, `0x64a10`, `0x94270`, `0xb1c80`, `0xb9ef0`, `0x1e8ce0`, `0x22a664`, `0x2354aa`, `0x278370`, `0x28da50` and `0x291740` match.

## 2026-10-15: 8816 functions match

```
matched 8816 of 11318 game functions (1196485 of 2784283 bytes, 42.97%)
```

1 new matches, none lost:
- Our key lane's round 36 (machine 3's loan): `0xba1d0` match.

## 2026-10-15: 8815 functions match

```
matched 8815 of 11318 game functions (1196189 of 2784283 bytes, 42.96%)
```

10 new matches, none lost:
- Machine 3's batch 50 (#497): `0x62990`, `0x6ea20`, `0x70190`, `0x79de0`, `0x8c790`, `0x95e40`, `0x129fe0`, `0x188cd0`, `0x188d60` and `0x23ed30` match.

## 2026-10-15: 8805 functions match

```
matched 8805 of 11318 game functions (1191922 of 2784283 bytes, 42.81%)
```

2 new matches, none lost:
- Our key lane's round 35 (machine 3's loan): `0x1388a0` and `0x14d3a0` match.

## 2026-10-15: 8803 functions match

```
matched 8803 of 11318 game functions (1190582 of 2784283 bytes, 42.76%)
```

16 new matches, none lost:
- Machine 3's batch 49 (#496): `0x57a80`, `0x62c20`, `0x6c6c0`, `0xb67c0`, `0x129790`, `0x12c990`, `0x13bc00`, `0x187f30`, `0x1bd890`, `0x1cbb50`, `0x1f9240`, `0x22aa16`, `0x24c93f`, `0x27b920`, `0x27c750` and `0x2b75e8` match.

## 2026-10-15: 8787 functions match

```
matched 8787 of 11318 game functions (1183374 of 2784283 bytes, 42.50%)
```

3 new matches, none lost:
- Our key lane's round 34 (machine 3's loan): `0x1234a0`, `0x1237e0` and `0x2078f0` match.

## 2026-10-15: 8784 functions match

```
matched 8784 of 11318 game functions (1182766 of 2784283 bytes, 42.48%)
```

7 new matches, none lost:
- Machine 3's batch 48 (#495): `0x586f0`, `0xc17f0`, `0x12ad30`, `0x12b850`, `0x176e40`, `0x1e1e50` and `0x1fef40` match.

## 2026-10-15: 8777 functions match

```
matched 8777 of 11318 game functions (1180345 of 2784283 bytes, 42.39%)
```

9 new matches, none lost:
- Our key lane's round 33 (machine 3's loan): `0x146fd0`, `0x1b4560`, `0x1b54d0`, `0x1fbe00`, `0x1fbff0`, `0x1fc160`, `0x1ff6c0`, `0x22cb90`, `0x255b10` and `0x255ce0` match.

## 2026-10-15: 8768 functions match

```
matched 8768 of 11318 game functions (1177540 of 2784283 bytes, 42.29%)
```

5 new matches, none lost:
- Machine 3's batch 47 (#494): `0x83db0`, `0xc0110`, `0x1b83b0`, `0x1d4880` and `0x1ee410` match.

## 2026-10-15: 8763 functions match

```
matched 8763 of 11318 game functions (1176682 of 2784283 bytes, 42.26%)
```

3 new matches, none lost:
- Machine 3's batch 46 (#492): `0x153950`, `0x12b450` (written new, with `0x217c40`'s retail-evidenced `standard` marker) and `0x20fb30` (through `0x20d570`'s retail parameter order) match.

## 2026-10-15: 8760 functions match

```
matched 8760 of 11318 game functions (1175027 of 2784283 bytes, 42.20%)
```

2 new matches, none lost:
- Machine 3's batch 45 (#491): `0x1e06b0` and `0x9fdb0` match.

## 2026-10-15: 8758 functions match

```
matched 8758 of 11318 game functions (1174515 of 2784283 bytes, 42.18%)
```

3 new matches, none lost:
- Machine 3's batch 44 (#490): `0x137ed0` (with a float angle in `0x39e50`'s rotation helper), `0x208f10` and `0x20ab60` match.

## 2026-10-15: 8755 functions match

```
matched 8755 of 11318 game functions (1173684 of 2784283 bytes, 42.15%)
```

5 new matches, none lost:
- Machine 3's batch 43 (#489): `0x2a3600` and `0x2a3670`, the twins `0x2483f0` and `0x248d90`, and `0x12e5e0` match.

## 2026-10-15: 8750 functions match

```
matched 8750 of 11318 game functions (1172405 of 2784283 bytes, 42.11%)
```

5 new matches, none lost:
- Machine 3's batch 42 (#488): `0x1dd630` matches through `0x1dd5d0` returning through an output pointer; `0x1cf120`, `0x1c5210` and the script wrappers `0x2a3520` and `0x2a3590` match too.

## 2026-10-15: 8745 functions match

```
matched 8745 of 11318 game functions (1171097 of 2784283 bytes, 42.06%)
```

2 new matches, none lost:
- Machine 3's batch 41 (#487): `0x254200` (written for the first time) and `0x20b660` match; `0x1b9200` passes forward and direction to `0x11cc90` in retail's order.

## 2026-10-15: 8743 functions match

```
matched 8743 of 11318 game functions (1169731 of 2784283 bytes, 42.01%)
```

3 new matches, none lost:
- Machine 3's batch 40 (#486): `0x80490` (through `0x7f8b0`'s retail parameter order), `0x9aff0` and `0x9d000` match.

## 2026-10-15: 8740 functions match

```
matched 8740 of 11318 game functions (1169098 of 2784283 bytes, 41.99%)
```

3 new matches, none lost:
- Machine 3's batch 39 (#485): `0x1b0110`, `0x1b3c60` and `0x6dec0`, which had no body before, are written and match.

## 2026-10-15: 8737 functions match

```
matched 8737 of 11318 game functions (1168168 of 2784283 bytes, 41.96%)
```

6 new matches, none lost:
- Machine 1's key lane round 29: machine 3's `0x18f000` (lent for the round) takes retail's `eax` parameter and matches; with it `0x18e700`, `0x1240b0`, `0x124380`, `0x12bd40` and `0x18f0a0` match.

## 2026-10-15: 8731 functions match

```
matched 8731 of 11318 game functions (1167147 of 2784283 bytes, 41.92%)
```

4 new matches, none lost:
- Machine 3's batch 38 (#484): `0x86f10` (through `0x11f4f0`'s retail parameter order), `0x1a0660`, `0x1b6930` and `0x25fee0` match; `0x1d56f0` gets its first body.

## 2026-10-15: 8727 functions match

```
matched 8727 of 11318 game functions (1166720 of 2784283 bytes, 41.90%)
```

1 new matches, none lost:
- Machine 1's key lane round 28: machine 3's `0x216da0` (lent for the round) takes retail's parameter order, and its caller `0x2ad020` matches; `0x20e190` goes from 151 to 49.

## 2026-10-15: 8726 functions match

```
matched 8726 of 11318 game functions (1166209 of 2784283 bytes, 41.89%)
```

8 new matches, none lost:
- Machine 3's batch 37 (#483): `0x59570` (machine 1's key lane body, in its own file), `0x1d3880`, `0x87e90`, `0x1f4280`, `0x295e60`, `0x1b5c00`, `0x235c4a` and `0x242ef0` match.

## 2026-10-15: 8718 functions match

```
matched 8718 of 11318 game functions (1163488 of 2784283 bytes, 41.79%)
```

6 new matches, none lost:
- Machine 1's key lane round 27: machine 3's `0xb9a90` (lent for the round) takes retail's `ebx` convention, and with it `0x13c5a0`, `0x2ac1a0`, `0x10cd50` and `0x2a1cc0` match; `0xb9a50` and `0xb83b0` match too.

## 2026-10-15: 8712 functions match

```
matched 8712 of 11318 game functions (1162704 of 2784283 bytes, 41.76%)
```

2 new matches, none lost:
- Machine 1's key lane round 26: machine 3's `0x1c54b0` (lent for the round) takes retail's convention, and with it its callers `0xba7f0` and `0xba6f0` match.

## 2026-10-14: 8710 functions match

```
matched 8710 of 11318 game functions (1162254 of 2784283 bytes, 41.74%)
```

20 new matches, none lost:
- Machine 3's batch 36 (#482): 20 functions match, among them `0x2232a0` (through `0x2f800`'s retail parameter order), `0x64060`, `0x64100` and `0x6dcc0`, `0x7a840` and four neighbours through the `0x4cf790` global record, and `0x1c2b10`, `0x215880`, `0x20ad40`, `0x1d0a20`, `0x173cb0`, `0x168470`, `0x2039d0` and `0xa9a70`.

## 2026-10-14: 8690 functions match

```
matched 8690 of 11318 game functions (1158069 of 2784283 bytes, 41.59%)
```

3 new matches, none lost:
- Machine 1's key lane round 25: a new `adjustor` marker kind in `tools/build.py` for the compiler's this-adjustor thunks; with it `0x278b30`, `0x1c58d0` and `0x1c58e0` match.

## 2026-10-14: 8687 functions match

```
matched 8687 of 11318 game functions (1158045 of 2784283 bytes, 41.59%)
```

3 new matches, none lost:
- Machine 1's key lane round 24: machine 3's `0x2a2ce0`, `0x2a2d40` and `0x2a2da0` match (lent for the round); `0x5efd0` goes from 75 to 68.

## 2026-10-14: 8684 functions match

```
matched 8684 of 11318 game functions (1157790 of 2784283 bytes, 41.58%)
```

6 new matches, none lost:
- Machine 3's batch 35 (#481): `0x16a30`, `0x2c788a`, `0x189060`, `0x189340`, `0x28d840` and `0x27a100` match; `0x27a100` through @BirchWoodGod's approved `0x11dd80` parameter order, and their approved `0x122db0` order is in too.

## 2026-10-14: 8678 functions match

```
matched 8678 of 11318 game functions (1156097 of 2784283 bytes, 41.52%)
```

4 new matches, none lost:
- Machine 1's key lane round 22: `0x94310`, `0x94330`, `0xa9ef0` and `0x2789b0` are written and match; `0x2c8a0` goes from 64 to 26.

## 2026-10-14: 8674 functions match

```
matched 8674 of 11318 game functions (1155938 of 2784283 bytes, 41.52%)
```

3 new matches, none lost:
- Machine 3's batch 34 (#480): `0x23b8e0`, `0x23b3f0` and `0x2b3a9d` match, plus two the physics library library functions; `0x2ca284` gets its first body.

## 2026-10-14: 8671 functions match

```
matched 8671 of 11318 game functions (1154472 of 2784283 bytes, 41.46%)
```

9 new matches, none lost:
- @BirchWoodGod's #474 (unit and biped update code): `0xe5300`, `0xe56f0`, `0xe5750`, `0xe57e0`, `0xe5930` and `0xe63b0` match, and with them their callers `0xea7c0`, `0xeaeb0` and `0xeb340`.

## 2026-10-14: 8662 functions match

```
matched 8662 of 11318 game functions (1153269 of 2784283 bytes, 41.42%)
```

3 new matches, none lost:
- Machine 3's batch 33 (#478): `0x69b50`, `0x57d60` and `0x26e180` match.
- Machine 1's key lane round 21: `0x2c8a0` goes from 71 to 64.

## 2026-10-14: 8659 functions match

```
matched 8659 of 11318 game functions (1152199 of 2784283 bytes, 41.38%)
```

4 new matches, none lost:
- Machine 3's batch 32 (#477): `0x3d2c0`, `0xb2fc0`, `0x273040` and `0x28cb70` match.
- A GitHub Actions workflow now runs the Python tests on pull requests and on main (#476).

## 2026-10-14: 8655 functions match

```
matched 8655 of 11318 game functions (1151254 of 2784283 bytes, 41.35%)
```

8 new matches, none lost:
- Machine 3's batch 31 (#473): `0x7acc0`, `0x7acf0`, `0x784a0`, `0x924e0`, `0xb8600`, `0x238114`, `0x22c280` and `0x22cbd0` match.
- Machine 1's key lane round 19: `0x146bf0` goes from 115 to 5 at retail's length.

## 2026-10-14: 8647 functions match

```
matched 8647 of 11318 game functions (1149856 of 2784283 bytes, 41.30%)
```

10 new matches, none lost:
- Machine 3's batch 30 (#472): `0x18e1f0`, `0x1a474c`, `0x114e80`, `0x17b5d0`, `0x2ad380`, `0x2ad400`, `0x2ad5f0`, `0x2b0328`, `0xba8c0` and `0x72950` match.

## 2026-10-14: 8637 functions match

```
matched 8637 of 11318 game functions (1147436 of 2784283 bytes, 41.21%)
```

3 new matches, none lost:
- Machine 1's key lane 1 rounds 18-19: `0xbaff0` matches once its callee `0x183910` (handed over by machine 3) takes retail's convention, and `0x25edd0` matches; `0x183910` goes from 140 to 30.
- Machine 1's key lane 2 round 17: `0x22af8d` is written and matches; `0x219070` is written at retail's length.

## 2026-10-14: 8634 functions match

```
matched 8634 of 11318 game functions (1147049 of 2784283 bytes, 41.20%)
```

3 new matches, none lost:
- Machine 3's batch 29 (#471): `0xb2a90`, `0x22cc30` and `0x5e6b0` match.

## 2026-10-14: 8631 functions match

```
matched 8631 of 11318 game functions (1146492 of 2784283 bytes, 41.18%)
```

7 new matches, none lost:
- Machine 3's batch 28 (#470): `0x2a7df0`, `0x15d00`, `0x2363d4`, `0x2651e0`, `0x2bd0b0`, `0x44720` and `0x2b81cb` match.

## 2026-10-14: 8624 functions match

```
matched 8624 of 11318 game functions (1145041 of 2784283 bytes, 41.13%)
```

9 new matches, none lost:
- Machine 3's batch 27 (#469): `0x238537`, `0x2385d6`, `0x238642`, `0x2386c5`, `0x1e1500`, `0x79a10` and `0x253b65` match.
- Machine 1's key lane 1 round 17: `0x2084c0` and `0x1c69b0` match.

## 2026-10-14: 8615 functions match

```
matched 8615 of 11318 game functions (1142699 of 2784283 bytes, 41.04%)
```

3 new matches, none lost:
- Machine 3's batch 26 (#468): `0x11a770`, `0x11b4a0` and `0x194870` match.
- `tools/check.py` now compares jump-table entries as data in its differing-line count, so near-miss counts no longer move with the layout. The match decision is unchanged: the matched set was identical before and after.

## 2026-10-14: 8612 functions match

```
matched 8612 of 11318 game functions (1142139 of 2784283 bytes, 41.02%)
```

3 new matches, none lost:
- Machine 3's batch 25 (#467): `0x10ec00`, `0x129100` and `0x19cb90` match.

## 2026-10-14: 8609 functions match

```
matched 8609 of 11318 game functions (1140661 of 2784283 bytes, 40.97%)
```

2 new matches, none lost:
- Machine 3's batch 24 (#466): `0x226f80` matches.
- Machine 1's key lane 2 round 14: `0x156b60` matches, through `0x40e30`'s `kind` parameter as a signed `short`.

## 2026-10-14: 8607 functions match

```
matched 8607 of 11318 game functions (1139213 of 2784283 bytes, 40.92%)
```

3 new matches, none lost:
- Machine 3's batch 23 (#465): `0x1b5700` and `0x1bf590` match.
- Machine 1's key lane 1 round 16: `0x11cc90` matches, with its sign test fixed; `0xa9a70` goes from 2 to 1.

## 2026-10-14: 8604 functions match

```
matched 8604 of 11318 game functions (1138895 of 2784283 bytes, 40.90%)
```

7 new matches, none lost:
- Machine 3's batch 22 (#463): `0x7ba10`, `0x1a78a0`, `0x1addd0`, `0x1c4260` and `0x25b6b0` match.
- Machine 1's key lane 2 round 13: `0x14bc80` and `0x21f8a0` match.

## 2026-10-14: 8597 functions match

```
matched 8597 of 11318 game functions (1134578 of 2784283 bytes, 40.75%)
```

5 new matches, none lost:
- Machine 3's batch 21 (#462): `0x970b0`, `0x140650`, `0x1d6ad0`, `0x2089b0` and `0x20cdc0` match.
- Machine 1's key lane 1 round 14: `0x1d6630` takes retail's convention at retail's length, and `0x1d5ec0` goes from 22 to 4.

## 2026-10-14: 8592 functions match

```
matched 8592 of 11318 game functions (1132525 of 2784283 bytes, 40.68%)
```

6 new matches, none lost:
- Machine 3's batch 20 (#461): `0x91620`, `0x91a00`, `0x91b30` and `0x12bbd0` match.
- Machine 1's key lane 2 round 11: `0xbc820` matches, and so does machine 3's `0x1bbdf0`, through `0x1e0160` (86 to 15).
- Machine 1's key lane 1 round 13: `0x209d50` 81 to 69, `0x8dd70` 57 to 55, `0x81780` 100 to 96.

## 2026-10-14: 8586 functions match

```
matched 8586 of 11318 game functions (1131272 of 2784283 bytes, 40.63%)
```

4 new matches, none lost:
- Machine 3's batch 19 (#460): `0x2411b0`, `0x241620` and `0x279740` match.
- Machine 1's Opus lane round 24: `0x25d020` matches, in `src/actor_object_knowledge.cpp` (its file name sets where link-time code generation enters a call-graph cycle); `0x1d5ec0` from 437 to 22.

## 2026-10-14: 8582 functions match

```
matched 8582 of 11318 game functions (1129424 of 2784283 bytes, 40.56%)
```

6 new matches, none lost:
- Machine 1 Opus lane round 23: `0xc35a0`
- Machine 3 batch 18 (#459): `0x1dc790`, `0x24a30e`, `0x4de20`, `0x1ce4f0` and `0x12a810`

## 2026-10-14: 8576 functions match

```
matched 8576 of 11318 game functions (1126405 of 2784283 bytes, 40.46%)
```

8 new matches, none lost:
- Machine 3 batch 17 (#458): `0x847d0`, `0x82240`, `0x1293f0`, `0x24de80`, `0x173ba0`, `0x2087e0`, `0x2b220` and `0x18f1c0`

## 2026-10-14: 8568 functions match

```
matched 8568 of 11318 game functions (1123314 of 2784283 bytes, 40.34%)
```

7 new matches, none lost:
- Machine 1 Opus lane round 22: `0x1cb0d0` and `0xc2c50`, and machine 3's `0x31590` that follows
- Machine 1 key lanes, blockers handed over by machine 3: `0x22ae21`, `0x1dd0b0`, `0x1dcfa0` and `0x11d180`

## 2026-10-14: 8561 functions match

```
matched 8561 of 11318 game functions (1121152 of 2784283 bytes, 40.27%)
```

3 new matches, none lost:
- Machine 3 batch 16 (#457): `0x20f2d0`, `0x1d0400` and `0xac250`, with new bodies and closer versions

## 2026-10-14: 8558 functions match

```
matched 8558 of 11318 game functions (1119712 of 2784283 bytes, 40.22%)
```

4 new matches, none lost:
- Machine 3 Codex lane J round 25 (#456): `0x94220`, `0x942d0` and `0x96ce0`
- Machine 3 Codex lane DL round 28 (#455): `0x58590`

## 2026-10-14: 8554 functions match

```
matched 8554 of 11318 game functions (1119080 of 2784283 bytes, 40.19%)
```

2 new matches, none lost:
- Machine 3 Codex lane AC rounds 31 to 33 (#454): `0x2784c0` and `0x1c2d40`

## 2026-10-14: 8552 functions match

```
matched 8552 of 11318 game functions (1116405 of 2784283 bytes, 40.10%)
```

5 new matches, none lost:
- Machine 1 key lane 1 round 7: `0x82a40` (its threshold values are fields of the network configuration)
- Machine 1 key lane 2 round 7: `0x137fe0` and `0x13954b` (new functions; the standard marker gives retail's unaligned entry)
- Machine 3 Codex deep lane 2 round 47 (#453): `0x1486b8` and `0x2b01eb`

## 2026-10-14: 8547 functions match

```
matched 8547 of 11318 game functions (1115025 of 2784283 bytes, 40.05%)
```

12 new matches, none lost:
- Machine 3 batch 15 (#452): `0x1239d0`, `0x12a1b0`, `0x1cac60` (in its own SSE file), `0x1d01c0`, `0x1d1b60`, `0x1d6b80`, `0x203d70`, `0x207ef0`, `0x2116f0`, `0x24ffc9`, `0x257320` and `0x258660`

## 2026-10-14: 8535 functions match

```
matched 8535 of 11318 game functions (1109957 of 2784283 bytes, 39.87%)
```

3 new matches, none lost:
- Machine 1 Opus lane round 21: `0x86f50`, and `0xa2a80` that follows it
- Machine 1 key lane 2 round 6: `0x138c10` (a new function)

## 2026-10-14: 8532 functions match

```
matched 8532 of 11318 game functions (1109206 of 2784283 bytes, 39.84%)
```

5 new matches, none lost:
- Machine 3 batch 14 (#451): `0x12ac20`, `0x12d5a0`, `0x1c59a0`, `0x257870` and `0x259ec0`; `0x19ebb0` now returns the event it fills; and a render-state fix in `0x2548f0` (it sets the depth-test function, not the alpha-test one), found by machine 1's key lane 2

## 2026-10-14: 8527 functions match

```
matched 8527 of 11318 game functions (1106806 of 2784283 bytes, 39.75%)
```

10 new matches, none lost:
- Machine 1 key lane 1 round 5: `0x137d00`, `0x137ca0` and `0x137e40` (new functions), and `0x12b6f0` once `0x2ca00` takes its callback on the stack
- Machine 1 key lane 2 round 5: `0x137da0`, `0x137d40` and `0x137c20` (new functions)
- Machine 3 Codex deep lane 4 rounds 11 and 12 (#448, #450), Codex lane B rounds 26 and 27 (#449): `0x30d10`, `0x4dfa0` and `0x1bc4f0`

## 2026-10-14: 8517 functions match

```
matched 8517 of 11318 game functions (1105550 of 2784283 bytes, 39.71%)
```

9 new matches, none lost:
- Machine 1 Opus lane round 20: `0x138110` and `0x10a660`
- Machine 1 key lane 2 round 4: `0x20b450`, `0x217370` (with one struct global for the saved-game file lock) and `0xa58d0`
- Machine 3 Codex lane J round 24 (#446): `0x90880` and `0x951c0`
- Machine 3 Codex lane D lower round 27 (#447): `0x62fe0` and `0x6dc60`

## 2026-10-14: 8508 functions match

```
matched 8508 of 11318 game functions (1102954 of 2784283 bytes, 39.61%)
```

14 new matches, none lost:
- Machine 3 batch 13 (#445): `0x126360`, `0x126df0`, `0x1c6010`, `0x1dd290`, `0x200ee0`, `0x240160` and `0x2580c0`, and through an `inline` on normalize2d `0xede60`, `0x1be6e0` and `0x1c0a30`
- Machine 3 Opus lane P round 23 (#442): `0x13f700` (a behaviour fix to its kerning call) and `0x13bb40`
- Machine 3 Codex deep lane 1 round 56 (#443): `0x191420`
- Machine 3 Codex lane Y round 22 (#444): `0x927b0`

## 2026-10-14: 8494 functions match

```
matched 8494 of 11318 game functions (1098574 of 2784283 bytes, 39.46%)
```

19 new matches, none lost:
- Machine 1 Opus lane round 19 (blockers handed over between the machines): `0x7ad80` and `0x6c8b0`, their callers `0x23643f`, `0x24b824` and `0x10a3f0`, and twelve functions that follow with no change to their bodies: `0x6e620`, `0x7ad50`, `0x105e80`, `0x10f1e0`, `0x10a1b0`, `0x18f170` and `0x2a2fd0` through `0x2a3170` (six)
- Machine 3 Codex deep lane 2 round 45 (#440): `0x2a5010`
- Machine 3 Codex deep lane 3 round 60 (#441): `0x40e30`

## 2026-10-14: 8475 functions match

```
matched 8475 of 11318 game functions (1096078 of 2784283 bytes, 39.37%)
```

4 new matches, none lost:
- Machine 1 key lane 1 round 2 (new functions in their own files): `0xb8a80` and `0xf8190`, with `0xb8a10` following
- Machine 1 key lane 2 round 2 (new functions in their own files): `0xa9f20`

## 2026-10-14: 8471 functions match

```
matched 8471 of 11318 game functions (1095650 of 2784283 bytes, 39.35%)
```

15 new matches, none lost:
- Machine 3 batch 12 (#439): `0x128920`, `0x1c2a10`, `0x1cfe70`, `0x1d1260`, `0x1dacb0`, `0x1deed0`, `0x207c20`, `0x2081e0`, `0x209520`, `0x20adf0` and `0x256520`
- Machine 3 Opus lane D upper round 22 (#438): `0x80660`, `0x824d0` and `0x8f170`
- Machine 3 Codex lane F round 28 (#437): `0x18a430`
- Restored a contributor function (`0xf8090`) to its author version until they answer on #9

## 2026-10-13: 8456 functions match

```
matched 8456 of 11318 game functions (1091062 of 2784283 bytes, 39.19%)
```

28 new matches, none lost:
- Machine 3 batch 11 (#434): `0x122570`, `0x1c35f0`, `0x1df6c0`, `0x209310`, `0x209f00`, `0x20ff50`, `0x220e00`, `0x221da0`, `0x24a886`, `0x256150`, `0x257ed0`, `0x25eb70` and `0x2764c0`
- Machine 3 lane J rounds 21 to 23 (#435): `0x940b0` and `0x9e520`
- Machine 3 lane D round 26 (#436): `0x63080` and `0x6a3b0`
- Machine 1 deep lanes, final rounds before the handover to machine 3: `0x4b160`, `0xb8940`, `0xb8b70`, `0xbffa0`, `0x1e35f0` and `0x1eb020`
- Machine 1 Opus lane round 18: `0x22e148`, `0x24b70d`, `0x2a0380`, `0x1e32e0` and `0x19060a`

## 2026-10-13: 8428 functions match

```
matched 8428 of 11318 game functions (1084596 of 2784283 bytes, 38.95%)
```

4 new matches, none lost:
- Machine 3 lane M round 28 (#433): `0x1a0560`, `0x1a07b0`, `0x1a0850` and `0x1acb50`

## 2026-10-13: 8424 functions match

```
matched 8424 of 11318 game functions (1083602 of 2784283 bytes, 38.92%)
```

8 new matches, none lost:
- Claude lane 1 round 17 (Opus): `0x2c4ea0` (the globals it reads are fields of an existing struct, as in retail), `0x1366d0` and `0x11c0b0` (handed over by machine 3), `0x1fa50` and `0x1fb10`, `0x2b102f` and `0x2b0f76`
- Deep lane 1 round 52: `0x22d68f`

## 2026-10-13: 8416 functions match

```
matched 8416 of 11318 game functions (1082400 of 2784283 bytes, 38.88%)
```

24 new matches, none lost:
- @BrassMonkey71 (#321): `0x2099f0`; giving `0x20a290` (machine 3) the retail parameters also matched seven more script functions of machine 3
- Machine 3 batch 10 (#432): 15 functions, among them `0x1c5400`, `0x203cc0`, `0x218d70` and `0x25b120` (with a behaviour fix)
- Machine 3 Codex lane F round 27 (#431): `0x188130`

## 2026-10-13: 8392 functions match

```
matched 8392 of 11318 game functions (1076158 of 2784283 bytes, 38.65%)
```

2 new matches, none lost:
- Claude lane 1 round 16 (Opus): `0x24c024` (machine 3's form, checked path by path against retail) and `0x11b520` (handed over by machine 3)

## 2026-10-13: 8390 functions match

```
matched 8390 of 11318 game functions (1075652 of 2784283 bytes, 38.63%)
```

21 new matches, none lost:
- Machine 3 batch 9 (#430): 15 functions, among them `0x215730`, `0x218f10`, `0x223d80` and `0x25d610`
- Deep lane 3 round 55: `0x1df770` (handed over by machine 3) and four near misses it and other handed-over functions had blocked: `0x2a5080`, `0x2a5540`, `0x2a8a50`, `0x2a8aa0`
- Deep lane 4 round 6: `0x25820`

## 2026-10-13: 8369 functions match

```
matched 8369 of 11318 game functions (1072398 of 2784283 bytes, 38.52%)
```

16 new matches, none lost:
- Machine 3 lane P round 22 (#425): `0x137bd0`, which unblocked machine 1's `0x3b9d0`, `0x40f60` and `0xd4bc0`, plus four more
- Machine 3 Codex lanes: B round 25 (#429) +2, D lower round 25 (#427) +2, Y round 20 (#426) +1, AC round 30 (#428) +1
- Deep lane 2 round 43: `0x1fb360` (a blocker machine 3 handed over) and `0x1e68a0`

## 2026-10-13: 8353 functions match

```
matched 8353 of 11318 game functions (1068855 of 2784283 bytes, 38.39%)
```

2 new matches, none lost:
- Claude lane 1 round 15 (Opus): `0x2b13b3` and `0x2b130a`, through a new build feature: the `standard` marker now keeps a constructor's own calling convention (here `0x2c4ea0`'s)

## 2026-10-13: 8351 functions match

```
matched 8351 of 11318 game functions (1068701 of 2784283 bytes, 38.38%)
```

19 new matches, none lost:
- Machine 3 batch 8 (#423): 17 functions, among them `0x12b070`, `0x1df640`, `0x21f960` and `0x257c60`
- Machine 2's last PR, lane M round 27 (#422): `0x1a9cf0`
- Deep lane 4 round 5: `0x14480`

## 2026-10-13: 8332 functions match

```
matched 8332 of 11318 game functions (1064514 of 2784283 bytes, 38.23%)
```

8 new matches, none lost:
- Claude lane 1 round 14 (Opus): `0xbdc40`, `0x1e9df0` (with machine 3's `0x1968b0` taking the index first), `0x2b186e`, `0x265290`, `0x2bc000`, `0x1e67a0`, `0x1e2a00` and `0x2c88d5`
- Closer: `0x1e13f0` 59 to 29, `0x44720` 140 to 34 under SSE, `0x3d2c0` 53 to 30, `0x26d3f0` 22 to 9 and more (deep lanes 2 and 3)

## 2026-10-13: 8324 functions match

```
matched 8324 of 11318 game functions (1062385 of 2784283 bytes, 38.16%)
```

47 new matches, none lost:
- Machine 3 batch 7 (#421): 37 functions, among them machine 1's blocked near misses `0x24b1fb`, `0x24b652`, `0x2ca0d9`, `0x2caf0f`, `0x2a3b20`, `0x2a3ca0` and `0xbdb60`, unblocked by matching their callees
- Machine 3 Codex lanes: Y round 19 (#417) +2, AC round 29 (#418) +5, B round 24 (#419) +2, D lower round 24 (#420) +1

## 2026-10-13: 8277 functions match

```
matched 8277 of 11318 game functions (1052439 of 2784283 bytes, 37.80%)
```

25 new matches, none lost:
- Machine 3 batch 6 (#415): 17 functions, among them `0x102540`, `0x152a50`, `0x162de0` and `0x19e0f0`
- Machine 2, lane D upper round 21 (#414): `0x8e580`, `0x83370`, `0x8d230`, `0x8ff20`, `0x8c150`
- Machine 2, lane P round 21 (#416): `0x135ca0`, `0x135880` and `0x133720`

## 2026-10-13: 8252 functions match

```
matched 8252 of 11318 game functions (1041868 of 2784283 bytes, 37.42%)
```

9 new matches, none lost:
- Claude lane 1 round 13 (Opus): `0x1f2b0`, `0xb4050` (in its own SSE file: retail's code uses `cmov`), `0x148d0d`, `0x231ae9` and `0x23f260`
- Deep lane 2 round 41: `0x2c8159`, `0xb2ea0` and `0xd2a50`, from 92 to 98 differences
- Deep lane 3 round 52: `0x1f490`

## 2026-10-13: 8243 functions match

```
matched 8243 of 11318 game functions (1039693 of 2784283 bytes, 37.34%)
```

3 new matches, none lost:
- Claude lane 1 round 12 (Opus): `0x14390` (the texture stage dimension arrays as one struct), `0x23dba0` and `0x1eb110`
- Closer: `0x23675a` 82 to 35, `0x3d000` 105 to 25, `0x2b790` 127 to 69 and thirteen more (deep lanes 1 and 3)

## 2026-10-13: 8240 functions match

```
matched 8240 of 11318 game functions (1039422 of 2784283 bytes, 37.33%)
```

3 new matches, none lost:
- Deep lane 4 round 4: `0x26710`, `0x2d000` and `0x14850`
- The permuter works in sandboxed lanes again: its scratch folders no longer get an owner-only ACL

## 2026-10-13: 8237 functions match

```
matched 8237 of 11318 game functions (1038460 of 2784283 bytes, 37.30%)
```

6 new matches, none lost:
- Deep lane 2 round 40: `0xaa7c0` and `0x1efdc0` (from 86 differences; it now has its own SSE file)
- Machine 2, lane Y rounds 17 and 18 (#412): `0x72b50`
- Machine 2, lane D lower round 23 (#413): `0x507e0`, `0x64cf0` and `0x94350`

## 2026-10-13: 8231 functions match

```
matched 8231 of 11318 game functions (1037186 of 2784283 bytes, 37.25%)
```

8 new matches, none lost:
- Claude lane 1, round 11 (+8), on Opus 5.5: `0x2360c3`, `0x2c1e70`, `0x2be880`, `0xa1520`, `0xb2790`, `0x48e70`, `0x235b9c` and `0x2b1a1c`, all functions earlier rounds had left; `0xa1520`'s node index is a `short` along its call chain, as retail's callers pass it.

## 2026-10-13: 8223 functions match

```
matched 8223 of 11318 game functions (1034419 of 2784283 bytes, 37.15%)
```

6 new matches, none lost:
- Deep lane 2, round 39 (+4): `0x2cac1a`, `0xfdc70` and `0xb77d0`, each from 51 to 59 differences, and the second machine's `0x118b10` through them, its body unchanged.
- Deep lane 3, round 50 (+1): `0x1ed70`, one of Direct3D's callers in the render range.
- Deep lane 4, rounds 2 and 3 (+1): `0x143c0` from 68 differences; Direct3D's large callers and other render functions are much closer.

## 2026-10-13: 8217 functions match

```
matched 8217 of 11318 game functions (1033217 of 2784283 bytes, 37.11%)
```

56 new matches, none lost:
- The third machine's batch 5 (#410, +36), over its lanes N, Q, R, S, T and H, with three behaviour fixes (`0x170bb0` passes its state blocks in retail's order, `0x15f120` calls the `vsnprintf` form, and `0x1583d0`'s parameters are named for the values they receive).
- The second machine's lanes (#407, #408, #409, #411, +14): lane D lower +9 (including lane J's `0x94680` and `0x946c0` and lane F's `0x18fb34` through their callees), lane J +3, lanes B and M +1 each.
- This machine's deep lanes (+6): lane 1's `0xc3220` (the partition globals at 0x4e0310 are now one struct global) and `0x269e60`, lane 2's `0x251d84` and `0x2b225a`, and lane 3's `0x1ef70` and `0x36880`.

## 2026-10-13: 8161 functions match

```
matched 8161 of 11318 game functions (1016900 of 2784283 bytes, 36.52%)
```

5 new matches, none lost:
- Claude lane 1, round 10 (+5), on Opus 5.5: `0x3ea60` and `0x1c810` match once neighbouring globals that retail treats as one block become one struct global each (the node matrix cache, and the texture stage storage in `include/texture_stage_storage.h`); `0x2c8bf5` makes its call in every switch case, `0x1e4310` inlines a copy of a matched helper, and `0x1c4a0` is a constructor run at startup.

## 2026-10-13: 8156 functions match

```
matched 8156 of 11318 game functions (1015964 of 2784283 bytes, 36.49%)
```

3 new matches, none lost:
- Deep lane 2, round 37 (+1): `0x22dcbc`, from 58 differences; `0x23dba0` is down to 10. Its round 36 gave the second machine's matched `0x1c4a80` its two `bool` parameters, as retail's callers pass them.
- Deep lane 1, rounds 44 and 45 (+1): `0xb2e30`; `0x2651e0` is 15 differences closer.
- The second machine's lane P, round 20 (#406, +1): `0x136600`.

## 2026-10-13: 8153 functions match

```
matched 8153 of 11318 game functions (1015072 of 2784283 bytes, 36.46%)
```

2 new matches, none lost:
- Claude lane 1, round 9 (+2), on Opus 5.5: `0xe5790` and `0xe6460`, two small functions on a retail call cycle that were stubs, now written. The lane found that `0xb7430`'s exact draft can go live only together with `0xb8540`, and ruled out compile order as the cause of the callers that reuse a register where retail rebuilds it.

## 2026-10-13: 8151 functions match

```
matched 8151 of 11318 game functions (1014887 of 2784283 bytes, 36.45%)
```

2 new matches, none lost:
- Deep lane 3, round 48 (+2), in the render range: `0x3e320` and `0x3e420`; `0x40e30` has retail's standard convention again, which its callers in the third machine's range need.
- Deep lane 4, round 1: six of this machine's largest unwritten functions are written (`0x423c0`, `0x31170`, `0x41cc0`, `0xbd090`, `0x2bcd0` and `0x32350`, up to 1,896 bytes each), with ten more drafted.

## 2026-10-13: 8149 functions match

```
matched 8149 of 11318 game functions (1014617 of 2784283 bytes, 36.44%)
```

10 new matches, none lost:
- The build now links the 25 members of the SDK's Direct3D library that retail holds as objects, in retail's order (+10, with no source change). Link-time code generation gives the functions of Direct3D's push-buffer cycle their calling conventions by the order in which it reaches them; in retail's order, the 53 functions that call `MakeRequestedSpace` pass its argument as retail does, and 10 functions match outright. Found and adopted by Claude lane 1 (Opus 5.5) in its rounds 7 and 8.

## 2026-10-13: 8139 functions match

```
matched 8139 of 11318 game functions (1012714 of 2784283 bytes, 36.37%)
```

54 new matches, none lost:
- The second machine's fifteen PRs (#390–#394, #396–#405, +39): lane D +22 (lower +16, upper +6), lane B +4, lane J +3, lane P +3, lanes AC and L +2 each (`0x120850` marked `inline`, which also matches the third machine's `0x14a5b0` and lane O's `0x245270`), lanes F and M +1 each, and the permuter lane +1.
- The third machine's batch 4 (#395, +13), including the scenery type table's slot 0x30, which now holds `0x10a0f0` as retail's does.
- Deep lane 3, round 47 (+2), in the render range: `0x1db10` and `0x3fd70`, on the new Codex model.

## 2026-10-12: 8085 functions match

```
matched 8085 of 11318 game functions (997681 of 2784283 bytes, 35.83%)
```

68 new matches, none lost:
- The third machine's batch 3 (#389, +63), over its lanes N, Q, R, S, T and H, with fixes that change behaviour to retail's: `0x142a60` reads both scales before its assembly block (which also brings several callers of other owners much closer), `0x105a80` takes retail's switch cases, and four call sites pass the arguments retail passes.
- The second machine's lane F, round 23 (#388, +4): `0x187df0`, and the third machine's `0x105dd0`, `0x107980` and `0x166cd1`, whose callee `0x189060` now takes retail's registers.
- Deep lane 1, round 43 (+1): `0x22f28c`; `0xbffa0` is 15 differences closer.

## 2026-10-12: 8017 functions match

```
matched 8017 of 11318 game functions (980395 of 2784283 bytes, 35.21%)
```

4 new matches, none lost:
- Claude lane 1, round 6 (+4), on Opus 5.5: `0x398d0` names the globals it keeps in registers in the order retail loads them, `0x4fe20` writes out two Direct3D state updates so a barrier can sit between them, `0xc3ad0` stores the object index in both arms of a branch, and `0x43820` forms its table entry's pointer before the test. The lane also traced 53 unmatched functions to the convention of one Direct3D library routine.

## 2026-10-12: 8013 functions match

```
matched 8013 of 11318 game functions (979136 of 2784283 bytes, 35.17%)
```

7 new matches, none lost:
- The second machine's lane M, round 24 (#387, +4): `0x1a60f0`, `0x1ae3b0`, `0x1a71f0` and `0x1a79e0`.
- Deep lane 2, round 35 (+3), writing this machine's unwritten functions in group 1: `0xa9260`, `0xb92d0` and `0xbc1d0` match on their first drafts, with retail's parameters at every call.
- Deep lane 3, round 46: no new match; six render functions are closer, two of them by about half.

## 2026-10-12: 8006 functions match

```
matched 8006 of 11318 game functions (977236 of 2784283 bytes, 35.10%)
```

9 new matches, none lost:
- Deep lane 3, round 45 (+4), in the render range: `0x1e930`, `0x460d0`, `0x3e4e0` and `0x445d0`, each from 33 to 37 differences; `0x441b0` is down to 7.
- The second machine's lane P, round 18 (#386, +4): `0x1392f8`, `0x13e1a0`, `0x13ccf0` and `0x135820`.
- The second machine's lane J, round 16 (#385, +1): `0x90f70`.

## 2026-10-12: 7997 functions match

```
matched 7997 of 11318 game functions (975262 of 2784283 bytes, 35.03%)
```

2 new matches, none lost:
- Deep lane 1, rounds 38 and 41 (+2): `0x24ad0b` and `0x24bc12` (from 105 differences) match, among this machine's least-worked functions; the second machine's `0x11b520` now takes the unit before the animation graph, with every call updated, including those in this machine's script functions.

## 2026-10-12: 7995 functions match

```
matched 7995 of 11318 game functions (974760 of 2784283 bytes, 35.01%)
```

3 new matches, none lost:
- Claude lane 1, round 5 (+3), on Opus 5.5 at extra-high effort, working functions earlier rounds couldn't move: `0x24c676` tests both list fields before reading them, which gives retail's argument register and matches its caller `0x24bd61` as well, and `0x12190` ends at its unreachable marker after the free, as retail does. The lane also found that a call cycle retail has, broken in our build by a stub, keeps some functions on the default convention.

## 2026-10-12: 7992 functions match

```
matched 7992 of 11318 game functions (974527 of 2784283 bytes, 35.00%)
```

38 new matches, none lost:
- The third machine's second batch (#384, +31), over its lanes N, Q, R, S, T and H: among them eight matches in `0x1766b0`–`0x179850`, `0x143070`, which now takes its matrix and vector in its siblings' order, and `0x1520a0`, which no longer needs a `volatile` read.
- The second machine's lane D lower, round 18 (#383, +4): `0x5b650` and `0x5e150` return one result, and the callers `0x945f0` (lane J) and `0x162d00` (the third machine) now match unchanged.
- Deep lane 3, round 44 (+3), in the render range: `0x12420`, `0x36ab0` and `0x174d0`.

## 2026-10-12: 7954 functions match

```
matched 7954 of 11318 game functions (966803 of 2784283 bytes, 34.72%)
```

3 new matches, none lost:
- The second machine's lane D upper, round 18 (#382, +3): `0x8aed0`, `0x85600` and `0x8b2a0`, and four matched functions no longer need a `volatile` access to match.

## 2026-10-12: 7951 functions match

```
matched 7951 of 11318 game functions (966210 of 2784283 bytes, 34.70%)
```

2 new matches, none lost:
- Deep lane 2, round 34 (+2), writing this machine's unwritten functions: `0x24ba99` matches on its first draft, and `0x2c3b0` replaces its stub, which gives the second machine's caller `0x22a648` retail's call and matches it. Thirteen more render and UI functions are now written, some kept disabled where a draft would cost an existing match.

## 2026-10-12: 7949 functions match

```
matched 7949 of 11318 game functions (966138 of 2784283 bytes, 34.70%)
```

2 new matches, none lost:
- Deep lane 3, round 43 (+2), in the render range: `0x3f830` matches, and `0x36880` keeps its rectangle on the stack through a named reference, the third machine's lead from #375. That matches the third machine's caller `0x1634d0` and takes `0x36880` from 76 differences to 55; `0x15720` and `0x22c30` are each about ten closer.

## 2026-10-12: 7947 functions match

```
matched 7947 of 11318 game functions (965514 of 2784283 bytes, 34.68%)
```

3 new matches, none lost:
- Claude lane 1, round 4 (+3): the two interpolator getters behind `0x2abc10` and `0x2abca0` set their default result after the lookup, as retail does, and `0xc12d0` reads its light definition through a volatile pointer to the tag data and writes its last clamp the other way round; `0xa3df0` is two differences closer.

## 2026-10-12: 7944 functions match

```
matched 7944 of 11318 game functions (964956 of 2784283 bytes, 34.66%)
```

2 new matches, none lost:
- Deep lane 3, round 42 (+2), in the render range: `0x36f50` sums its three squared lengths in single precision as retail does, and `0x2afa0` matches; `0x31590` is down to 2 differences, which wait on its callee `0xc17f0`, and `0x3ea60` to 5.

## 2026-10-12: 7942 functions match

```
matched 7942 of 11318 game functions (964104 of 2784283 bytes, 34.63%)
```

64 new matches, none lost:
- The third machine's first batch (#375, +25), over its lanes N, Q, R, S, T and H: among them `0x142eb0`, which now takes its two matrices in retail's order, and `0x1973f0`, through two input globals that now point into the record they belong to.
- The second machine's lanes (#372–#374, #376–#381, +39): lane F +10 (the shared list base now has one declaration, which also matches lane O's `0x249f85` and this machine's `0x2b19bd`), lane P +8, lane M +6, lane D +9, lanes J and Y +2 each, lane B +1, and lane AC +1 (this machine's `0x2a56e0`, through its callee `0x275380`).

## 2026-10-12: 7878 functions match

```
matched 7878 of 11318 game functions (951983 of 2784283 bytes, 34.19%)
```

1 new matches, none lost:
- Deep lane 2, rounds 31 to 33 (+1): `0x24c5f2` matches, callee first, so its caller `0x2b225a` now gets retail's call registers; the `cache_files_windows` family `0x213e30`, `0x213e90`, `0x213f10` and `0x214100` is down to 3 differences each, and eight UI-core functions are closer.

## 2026-10-12: 7877 functions match

```
matched 7877 of 11318 game functions (951953 of 2784283 bytes, 34.19%)
```

5 new matches, none lost:
- Claude lane 1, round 3 (+5): two lookups into one table read the table global a second time, as retail does (`0x1e8cb0`, `0x1e8d50`); `0x2cb001` keeps its unused argument, so it returns with `ret 4`; `0x1e3a00` copies the sample's center from the slot after its point, so the compiler loads before it stores; and `0x2b178e` stores its flag before it fills the message parameters.

## 2026-10-12: 7872 functions match

```
matched 7872 of 11318 game functions (951426 of 2784283 bytes, 34.17%)
```

1 new matches, none lost:
- Deep lane 3, round 41 (+1), in the render range: `0x48b00`, the screen-space bounds of a sphere, groups one projected product the way retail does and writes its depth clamp the other way round; `0x23600` and `0x3e9c0` are each one difference closer.

## 2026-10-12: 7871 functions match

```
matched 7871 of 11318 game functions (950609 of 2784283 bytes, 34.14%)
```

1 new matches, none lost:
- Deep lane 3, round 40 (+1): the multiplayer-settings preview update `0x2c8d7c`, one of the methods round 39 put into its retail vtable slot, keeps its child-model pointer addressable across both preview updates.

## 2026-10-12: 7870 functions match

```
matched 7870 of 11318 game functions (950496 of 2784283 bytes, 34.14%)
```

2 new matches, none lost:
- Deep lane 2, round 30 (+2): `0x214f0` calls `0x211a0` directly instead of through a volatile function pointer, and `0x211a0` copies its final pass to its output parameter; with the indirect call gone, two of its callers match (`0x222a0`, `0x235756`).

## 2026-10-12: 7868 functions match

```
matched 7868 of 11318 game functions (950393 of 2784283 bytes, 34.13%)
```

7 new matches, none lost:
- Second machine, lane AA round 9 (+2): `0x1144a0`, `0x114ec0`.
- Second machine, lane O round 25 (+2): `0x240ee0`, `0x249f0d`.
- Second machine, lane M round 22 (+3): `0x1a9bc0`, `0x1ab770`, `0x1a2084`; it also removed forbidden `volatile` from seven bodies.

## 2026-10-12: 7861 functions match

```
matched 7861 of 11318 game functions (949167 of 2784283 bytes, 34.09%)
```

14 new matches, none lost:
- Claude lane 1, round 2 (+14): the inlined next-local-player scan takes its start index in a second variable, so the compiler no longer jumps past its guard (`0x1e7800`, `0x1e78b0`, `0x1e7960`, `0x2a0840`).
- Five UI-screen and list destructors are declared `virtual` explicitly, which keeps `this` in `ecx` (`0x2b53a7`, `0x2b549d`, `0x2b6301`, `0x2b7c86`, `0x2b81a4`, and the deleting destructors `0x2b53ea`, `0x2b61b2`, `0x2b7c6a`).
- `0x69110` calls `0xab9f0` directly instead of through a local function pointer, so whole-program optimization keeps retail's register convention for it (`0xab960`, `0xab9f0`).

## 2026-10-12: 7847 functions match

```
matched 7847 of 11318 game functions (947790 of 2784283 bytes, 34.04%)
```

75 new matches, none lost:
- The second machine's lanes (#345–#348, #350, #352–#363, #365, #367, #368): lane P +18 (0x134d20, its callers and the interpolator getters), lane D +16, lane B +11, lane M +11, lane O +5, lane J +4, lane K +2, lane AA +2, lanes U and Y +1 each, and the permuter lane +4.
- @coldspear's maps of 0x1d3920 (#344), 0x25d020 (#364) and 0x119280 (#366), and the one-bit tests note in docs/DECOMPILING.md (#351).
- @Banshee64's comments on the parameter-address references from #183 and #255 (#349).

## 2026-10-12: 7772 functions match

```
matched 7772 of 11318 game functions (930371 of 2784283 bytes, 33.42%)
```

1 new matches, none lost:
- Deep lane 3, round 38: 0x22590, after retail's table of 68 subsystem records (startup, shutdown and per-map callbacks) was written as data, so the functions it holds are referenced from data as in retail.

## 2026-10-12: 7771 functions match

```
matched 7771 of 11318 game functions (930101 of 2784283 bytes, 33.41%)
```

2 new matches, none lost:
- Deep lane 2, round 29 (functions at retail's exact length): 0x1588b0 and 0x15a5b0.

## 2026-10-12: 7769 functions match

```
matched 7769 of 11318 game functions (929740 of 2784283 bytes, 33.39%)
```

1 new matches, none lost:
- Deep lane 3, round 37: 0x2bf310, once it and four sibling methods occupy their retail vtable slots.

## 2026-10-12: 7768 functions match

```
matched 7768 of 11318 game functions (929549 of 2784283 bytes, 33.39%)
```

1 new matches, none lost:
- Deep lane 1, round 37: 0x249f0.

## 2026-10-12: 7767 functions match

```
matched 7767 of 11318 game functions (929424 of 2784283 bytes, 33.38%)
```

3 new matches, none lost:
- Deep lane 2, round 28 (functions at retail's exact length): 0x199d7c, 0x10ad90 and 0x176f60.

## 2026-10-12: 7764 functions match

```
matched 7764 of 11318 game functions (928920 of 2784283 bytes, 33.36%)
```

1 new matches, none lost:
- Deep lane 1, round 35: 0xb5990.

## 2026-10-12: 7763 functions match

```
matched 7763 of 11318 game functions (928696 of 2784283 bytes, 33.35%)
```

12 new matches, none lost:
- Deep lane 2, round 26: 0x192129, 0x101d20, 0x140aa0 and 0x23169c; and eight screen functions (0x231865, 0x231995, 0x2319d6, 0x2b1942, 0x2b19dc, 0x2b2d9a, 0x2b2e6b, 0x2b3f15) once the list widget's constructor is inlined, as retail inlines it.

## 2026-10-12: 7751 functions match

```
matched 7751 of 11318 game functions (927576 of 2784283 bytes, 33.31%)
```

3 new matches, none lost:
- Deep lane 3, round 35: all 41 shared storage blocks of the renderer and object system take retail's layout; 0x12080, 0x1eff0 and 0x43890, which had waited on that storage, match.

## 2026-10-12: 7748 functions match

```
matched 7748 of 11318 game functions (927059 of 2784283 bytes, 33.30%)
```

2 new matches, none lost:
- Deep lane 1, rounds 33 and 34: 0x1e98e0 and 0x2a9e60.

## 2026-10-12: 7746 functions match

```
matched 7746 of 11318 game functions (926472 of 2784283 bytes, 33.28%)
```

2 new matches, none lost:
- Deep lane 2, round 25: 0x101fb0 and 0x10a2f0.

## 2026-10-12: 7744 functions match

```
matched 7744 of 11318 game functions (926140 of 2784283 bytes, 33.26%)
```

1 new matches, none lost:
- Deep lane 2, round 24: 0x19b62e.

## 2026-10-12: 7743 functions match

```
matched 7743 of 11318 game functions (926056 of 2784283 bytes, 33.26%)
```

3 new matches, none lost:
- Deep lane 1, round 32: 0x265c30, 0x2684f0 and 0x2a2e00.

## 2026-10-12: 7740 functions match

```
matched 7740 of 11318 game functions (925828 of 2784283 bytes, 33.25%)
```

1 new matches, none lost:
- Deep lane 2, round 23: 0x1008f0, which had 148 differing instructions two rounds earlier.

## 2026-10-12: 7739 functions match

```
matched 7739 of 11318 game functions (925241 of 2784283 bytes, 33.23%)
```

1 new matches, none lost:
- Deep lane 1, round 31: 0x1e3920.

## 2026-10-11: 7738 functions match

```
matched 7738 of 11318 game functions (925029 of 2784283 bytes, 33.22%)
```

3 new matches, none lost:
- Deep lane 1, round 30 (the closest functions in groups 1 and 3): 0x2acf80, 0x2b1ed5 and 0x2b1eef.

## 2026-10-11: 7735 functions match

```
matched 7735 of 11318 game functions (924736 of 2784283 bytes, 33.21%)
```

4 new matches, none lost:
- Deep lane 3, round 34: eight shared storage blocks of the renderer and the object system take retail's layout. 0xb3ed0, whose body had waited on that storage, matches, with its caller 0xb3e90; 0x243ed0 and 0x24da7d match as side effects.

## 2026-10-11: 7731 functions match

```
matched 7731 of 11318 game functions (923546 of 2784283 bytes, 33.17%)
```

8 new matches, none lost:
- A trial lane run by Claude Sonnet instead of Codex, on the closest functions in group 3: 0x1ed340, 0x26d0e0, 0x2c6431, 0x2c66b5, 0x2c67d7, 0x2a07c0, 0x2a06a0 and 0x2b86fa.

## 2026-10-11: 7723 functions match

```
matched 7723 of 11318 game functions (922319 of 2784283 bytes, 33.13%)
```

3 new matches, none lost:
- Deep lane 1, round 26: the object types' vtables now hold the real methods in the slots that held placeholders, as retail's do; 0xa0520 and 0xa26d0 match with that alone, and 0xa0640 with them.

## 2026-10-11: 7720 functions match

```
matched 7720 of 11318 game functions (921933 of 2784283 bytes, 33.11%)
```

1 new matches, none lost:
- Deep lane 1, round 25: 0xbeca0.

## 2026-10-11: 7719 functions match

```
matched 7719 of 11318 game functions (921493 of 2784283 bytes, 33.10%)
```

1 new matches, none lost:
- Deep lane 2, round 22 (callees that close functions wait on): 0x10a8b0.

## 2026-10-11: 7718 functions match

```
matched 7718 of 11318 game functions (921286 of 2784283 bytes, 33.09%)
```

1 new matches, none lost:
- Deep lane 1, round 24: 0xa5b80.

## 2026-10-11: 7717 functions match

```
matched 7717 of 11318 game functions (921252 of 2784283 bytes, 33.09%)
```

64 new matches, none lost:
- Outside contributors' pull requests: @Banshee64's match-tuning of the unit, biped, vehicle, damage and projectile code (#183: 56 functions) and of chain, cloth, paths, joints, looping sounds and more (#255: 7), and @BirchWoodGod's unit update helper 0xe6800 (#312).
- Also merged: analysis docs for 0x14f820 and 0x1d77d0 from @coldspear (#334, #338), and for 0x240820 from @mrv777 (#339), a first contribution.

## 2026-10-11: 7653 functions match

```
matched 7653 of 11318 game functions (911712 of 2784283 bytes, 32.74%)
```

16 new matches, none lost:
- The second machine's batch r59 (#333–#343): lanes K (+5) and AA (+5), D lower (+2), F and D upper (+1 each), and its permuter lane (two).

## 2026-10-11: 7637 functions match

```
matched 7637 of 11318 game functions (905986 of 2784283 bytes, 32.54%)
```

4 new matches, none lost:
- Deep lane 2, round 20 (the closest functions in group 2): 0x149f88, 0x155710, 0x252237 and 0x25229e.

## 2026-10-11: 7633 functions match

```
matched 7633 of 11318 game functions (905516 of 2784283 bytes, 32.52%)
```

11 new matches, none lost:
- Deep lane 1, round 23 (the closest functions outside the render code): 0xa04b0, 0xa0900, 0xa98b0 and 0xa9940; 0xa9640, 0xa96d0 and 0xa9770, which waited on their callee 0xa9820; and 0x688c0, 0x15c000, 0x15dc40 and 0x1e97b0 as side effects.

## 2026-10-11: 7622 functions match

```
matched 7622 of 11318 game functions (903388 of 2784283 bytes, 32.45%)
```

1 new matches, none lost:
- Deep lane 2, round 19: 0x173ee0.

## 2026-10-11: 7621 functions match

```
matched 7621 of 11318 game functions (903162 of 2784283 bytes, 32.44%)
```

1 new matches, none lost:
- Deep lane 1, round 22: 0x39880.

## 2026-10-11: 7620 functions match

```
matched 7620 of 11318 game functions (903086 of 2784283 bytes, 32.44%)
```

5 new matches, none lost:
- Deep lane 3, round 33 (unwritten functions, callees first): the item, device and weapon initializers 0xa02a0, 0xa3db0 and 0xa1f10, the projectile serializer 0xa0f50 and the wrapper 0xa2380.

## 2026-10-11: 7615 functions match

```
matched 7615 of 11318 game functions (902401 of 2784283 bytes, 32.41%)
```

3 new matches, none lost:
- Deep lane 2, round 18 (near-length functions): 0x10f340, 0x17ce60 and 0x251b39.

## 2026-10-11: 7612 functions match

```
matched 7612 of 11318 game functions (901785 of 2784283 bytes, 32.39%)
```

1 new matches, none lost:
- Deep lane 3, round 32: 0x2ae1d0.

## 2026-10-11: 7611 functions match

```
matched 7611 of 11318 game functions (901699 of 2784283 bytes, 32.39%)
```

10 new matches, none lost:
- Deep lane 1, round 21 (helpers, second pass): eight, including the serializer 0xa6660 and initializer callers 0xa07b0 and 0xa3b90.
- Two of the second machine's lane J functions, 0x9d360 and 0x9dd70, which now pass the serializer and initializer the second argument retail passes.

## 2026-10-11: 7601 functions match

```
matched 7601 of 11318 game functions (900241 of 2784283 bytes, 32.33%)
```

5 new matches, none lost:
- Deep lane 3, round 31 (near-length functions): 0x2a11c0, 0x2c509c and 0x1edc10, plus 0x21ebc0 and 0x25d810, which now build as retail does as a side effect.

## 2026-10-11: 7596 functions match

```
matched 7596 of 11318 game functions (899325 of 2784283 bytes, 32.30%)
```

1 new matches, none lost:
- 0x16d660, which swaps a region's permutations: the effect's tag is set before its object. The permuter can now move a statement several places in one step, which finds this kind of fix.

## 2026-10-11: 7595 functions match

```
matched 7595 of 11318 game functions (898780 of 2784283 bytes, 32.28%)
```

1 new matches, none lost:
- 0x237c04, the virtual keyboard's selection and cursor drawing: reading the timer through a const pointer in the cursor fade keeps an earlier comparison in retail's operand order.

## 2026-10-11: 7594 functions match

```
matched 7594 of 11318 game functions (898266 of 2784283 bytes, 32.26%)
```

7 new matches, none lost:
- The second machine's lanes C (+2, #331), U (+3, #332) and O (+1, #330).
- 0x16ff10, from the permuter: two source edits, a declaration order and the grouping of one expression.

## 2026-10-11: 7587 functions match

```
matched 7587 of 11318 game functions (896086 of 2784283 bytes, 32.18%)
```

21 new matches, none lost:
- Outside contributors' pull requests: @BirchWoodGod's quad renderer, shader setup and bitmap fallback (#313: 13 functions), saved profile lookup (#315, with its caller), map time helper (#316) and object callback dispatcher (#318), and @BrassMonkey71's 0x28e160 (#317) and 0xe5690 with 0x1e54d0 and 0x1fc350 (#201).
- Also merged: @BirchWoodGod's decal placement and projection fixes (#323), relocation tests (#310) and join-request codec analysis (#87).

## 2026-10-11: 7566 functions match

```
matched 7566 of 11318 game functions (893873 of 2784283 bytes, 32.10%)
```

42 new matches, none lost:
- The second machine's batch r58 (#306–#329): lanes J (+9), D lower (+6), AA (+6), B (+5 and +2), Y (+4), K (+3), and one each from F, M, AC, P, D upper and its permuter lane (two).

## 2026-10-11: 7524 functions match

```
matched 7524 of 11318 game functions (883413 of 2784283 bytes, 31.73%)
```

1 new matches, none lost:
- Deep lane 1, closest first with the fast check in lanes W, Z, AB and AD: 0xb62b0; 0x4c450 is one instruction from retail (from 170).

## 2026-10-11: 7523 functions match

```
matched 7523 of 11318 game functions (883315 of 2784283 bytes, 31.73%)
```

10 new matches, none lost:
- Deep lane 2, new code callees first and then closest first in lanes S, N, Q, T, R, H and the UI core: 0x10cdf0, 0x151110, 0x15cba0, 0x15e360, 0x173d80, 0x10c850, 0x143120, 0x146980, 0x146ac0, and 0x2bc340 as a side effect.
- 0x22dad1, which a whole-program effect of the new code had cost, matches again: its two calls are now ordered with a compiler barrier.

## 2026-10-11: 7513 functions match

```
matched 7513 of 11318 game functions (881670 of 2784283 bytes, 31.67%)
```

2 new matches, none lost:
- Deep lane 3, closest first with the new fast check in lanes V, X, A and the UI screens: 0x1ee470 and 0x2c0d00.

## 2026-10-11: 7511 functions match

```
matched 7511 of 11318 game functions (881551 of 2784283 bytes, 31.66%)
```

4 new matches, none lost:
- Deep lane 3, new code callees first in lanes V, X, A and the UI screens: 0x1e2930, 0x1e2990, 0x1e2f50 and 0x1e5a60 (922 bytes); 24 new bodies active.

## 2026-10-11: 7507 functions match

```
matched 7507 of 11318 game functions (880629 of 2784283 bytes, 31.63%)
```

7 new matches, none lost:
- Deep lane 1, closest first in lanes W, Z, AB and AD: 0xa2e90, 0xa30b0, 0xa31c0, 0xb6bb0, and 0xe7730 with no change to its body.
- Our permuter lane: 0x1e4290 and 0x26a310.

## 2026-10-10: 7500 functions match

```
matched 7500 of 11318 game functions (879080 of 2784283 bytes, 31.57%)
```

10 new matches, none lost:
- Deep lane 1, new code callees first in lanes W, Z, AB and AD: 0x12000, 0x141c0, 0x226c0, 0x40e90, 0xa0350, 0xa2120, 0xa3eb0, 0xbe760, 0xbf0f0, and 0x10af20 as a side effect; 36 new bodies active.

## 2026-10-10: 7490 functions match

```
matched 7490 of 11318 game functions (877610 of 2784283 bytes, 31.52%)
```

2 new matches, none lost:
- Deep lane 3, shared root causes across this machine's ranges: 0x24b1bf and 0x25d770, from fixes to three shared declarations that also cut the surveyed functions' differences by 54 instructions.

## 2026-10-10: 7488 functions match

```
matched 7488 of 11318 game functions (877391 of 2784283 bytes, 31.51%)
```

1 new matches, none lost:
- Deep lane 1, closest first in lanes W, Z, AB and AD: 0xada90.

## 2026-10-10: 7487 functions match

```
matched 7487 of 11318 game functions (877360 of 2784283 bytes, 31.51%)
```

6 new matches, none lost:
- Deep lane 2, helpers first in 0x160000 to 0x16ffff: the helpers 0x16c4f0 and 0x16c5f0, and their callers 0x2a89b0, 0x2a8a00, 0x2a8c70 and 0x2a8cc0, unchanged.

## 2026-10-10: 7481 functions match

```
matched 7481 of 11318 game functions (876545 of 2784283 bytes, 31.48%)
```

3 new matches, none lost:
- Deep lane 1, new code and mid-length tuning in lanes W, Z, AB and AD: 0xb9d70, 0x41c20 and 0xd4cf0; eight new bodies.

## 2026-10-10: 7478 functions match

```
matched 7478 of 11318 game functions (876188 of 2784283 bytes, 31.47%)
```

1 new matches, none lost:
- Deep lane 3, helpers first: 0x2be5d0 matches with no change to it, after its helpers were tuned.

## 2026-10-10: 7477 functions match

```
matched 7477 of 11318 game functions (876062 of 2784283 bytes, 31.46%)
```

1 new matches, none lost:
- Our permuter lane: 0xe5280, held back because it calls a function that doesn't match yet, then checked by hand and confirmed by a full build.

## 2026-10-10: 7476 functions match

```
matched 7476 of 11318 game functions (875935 of 2784283 bytes, 31.46%)
```

3 new matches, none lost:
- Deep lane 2, closest first in lanes T, R, H and the UI core: 0x176210, 0x17d690 and 0x22cd48.

## 2026-10-10: 7473 functions match

```
matched 7473 of 11318 game functions (874621 of 2784283 bytes, 31.41%)
```

1 new matches, none lost:
- Deep lane 3, second-level blockers: 0xbef30 (281 bytes, newly written); its fifth parameter is a bool, as retail's callers pass it.

## 2026-10-10: 7472 functions match

```
matched 7472 of 11318 game functions (874340 of 2784283 bytes, 31.40%)
```

1 new matches, none lost:
- Deep lane 3, closest first in lanes V, X, A and the UI screens: 0x26dc90 (334 bytes).

## 2026-10-10: 7471 functions match

```
matched 7471 of 11318 game functions (874006 of 2784283 bytes, 31.39%)
```

5 new matches, none lost:
- Our permuter lane: 0x1061c0 and 0x195720, written by the lane, and 0xbf890, 0x196390 and 0x19c120, which it held back because they call functions that don't match yet; each was checked by hand and confirmed by a full build.

## 2026-10-10: 7466 functions match

```
matched 7466 of 11318 game functions (873311 of 2784283 bytes, 31.37%)
```

30 new matches, none lost:
- Machine 2's lane D lower half, deep round 12 (#300): 0x533e0, 0x534a0, 0x544e0, 0x58b00, 0x5f6a0, 0x600f0, 0x62e70, 0x62eb0, 0x64c70, 0x64d30, 0x680c0, 0x6f050, 0x765c0 and 0x8fa80.
- Lane I, deep round 10 (#301): 0x258480, 0x25bf10, 0x25c570, 0x25e800, 0x25ed60. Lane C, deep round 45 (#303): 0x1cb410, 0x1d70d0, and 0x1086e0 and 0x1087c0 as side effects.
- Lane P, deep round 14 (#297): 0x136970, and 0x2abd80 as a side effect. Lane AC (#298): 0x277a00. Lane D upper (#302): 0x8cfe0. Lane U (#304): 0x20aa70.
- Machine 2's permuter lane: 0x18e600 (#299) and 0x90d90 (#305).

## 2026-10-10: 7436 functions match

```
matched 7436 of 11318 game functions (866949 of 2784283 bytes, 31.14%)
```

7 new matches, none lost:
- Deep lane 3, helpers first: tuning the helpers at the first difference of close callers made seven callers match with no change to them: 0x1ada70, 0x1f5110, 0x1f90f0, 0x1f9490, 0x1fed70, 0x257a90 and 0x26c240.

## 2026-10-10: 7429 functions match

```
matched 7429 of 11318 game functions (864966 of 2784283 bytes, 31.07%)
```

6 new matches, none lost:
- Deep lane 1, helpers first: the helpers 0xa9440 and 0xb9c60 match, and with them their callers 0xd0d20, 0xd2bb0, 0x14e970 and 0x2a1610, with no change to those.

## 2026-10-10: 7423 functions match

```
matched 7423 of 11318 game functions (864283 of 2784283 bytes, 31.04%)
```

1 new matches, none lost:
- Deep lane 1, closest first in lanes S, N and Q: 0x101490 (266 bytes).

## 2026-10-10: 7422 functions match

```
matched 7422 of 11318 game functions (864017 of 2784283 bytes, 31.03%)
```

2 new matches, none lost:
- Deep lane 3, closest first in lanes V, X, A, the UI screens, W, Z, AB and AD: 0xd35a0 and 0x2aa2c0.

## 2026-10-10: 7420 functions match

```
matched 7420 of 11318 game functions (863786 of 2784283 bytes, 31.02%)
```

12 new matches, none lost:
- Machine 2's lane D lower half, deep round 11 (#292): 0x61e00, 0x662f0, 0x69260, 0x6aee0.
- Lane D upper half, deep round 11 (#293): 0x80aa0, 0x87ac0, 0x8c3a0, and 0x1a4141 as a side effect; also a behaviour fix in 0x8ef60.
- Lane O, deep round 19 (#294): 0x242510. Lane K, deep round 16 (#295): 0x2277b0, and 0x2079f0 as a side effect. Lane M, deep round 17 (#296): 0x1acfd0.
- Lane B, deep round 11 (#291): 0x1f2250 now returns bool (code only).

## 2026-10-10: 7408 functions match

```
matched 7408 of 11318 game functions (860814 of 2784283 bytes, 30.92%)
```

12 new matches, none lost:
- Deep lane 2, closest first in lanes S, T, R, Q, N, H and the UI core: 0x192b90, 0x16a0a0 and 0x17b490, whose first two parameters are now swapped at the definition and every call site.
- Nine more follow from the same round's changes: 0x168a10, 0x168e20, 0x1785c0, 0x17cc60, 0x17d350, 0x194a10, 0x214a60, 0x23da00 and 0x25217b.

## 2026-10-10: 7396 functions match

```
matched 7396 of 11318 game functions (857602 of 2784283 bytes, 30.80%)
```

2 new matches, none lost:
- The permuter's first matches: 0x158a50 and 0x2b540, found by its new annealing search and @coldspear's mutations (#286), each confirmed by a full build with nothing lost.

## 2026-10-09: 7394 functions match

```
matched 7394 of 11318 game functions (857436 of 2784283 bytes, 30.80%)
```

7 new matches, none lost:
- Deep lane 1, closest first in lanes S, N and Q: 0x1e110, 0x102c60, 0x102d60, 0x14b580, 0x14b600, 0x1502e0, 0x1537a0.

## 2026-10-09: 7387 functions match

```
matched 7387 of 11318 game functions (856593 of 2784283 bytes, 30.77%)
```

24 new matches, none lost:
- Merge batch r55: the second machine's lane D lower 10 (#282), C 43 (#283, #86 item 50), D upper 10 (#284, +4), M 16 (#285, +6 and a side effect), K 15 (#287, +3), F 16 (#288, #86 item 68), L 12 (#289, +9: 0x12e3a0 and the callers of 0x12de70) and AC 23 (#290, #86 item 66). Several of machine 1's functions waiting on those helpers matched with them (0x4ede0, 0xd1d70, 0x449e0, 0x16e290, 0xb57d0, 0xb5830).
- Permuter mutations learned from the near-to-matched history, by @coldspear (#286).

## 2026-10-09: 7363 functions match

```
matched 7363 of 11318 game functions (850898 of 2784283 bytes, 30.56%)
```

7 new matches, none lost:
- Deep lane 3, closest first: 0xa5b40, 0xa74c0, 0xd2dc0 (454 bytes), 0xab7f0 (353 bytes).
- Deep lane 2, closest first: 0x16cee0, 0x235d69; and 0x1724a0 matched as a side effect.

## 2026-10-09: 7356 functions match

```
matched 7356 of 11318 game functions (849316 of 2784283 bytes, 30.50%)
```

23 new matches, none lost:
- Deep lane 2, near-length (lanes S, T, R, Q, N, H and the UI core): 16 matches including 0x1015a0, 0x10f3b0, 0x10fcd0, 0x1922a0 and 0x252ed8.
- Deep lane 1, new bodies and mid-length tuning in the same lanes: 0x10a040, 0x14bf80, 0x156fe0, 0x213d20, 0x2a1800.
- Deep lane 3, large functions: 0x2bff80 (688 bytes) and 0x15ee30 (556 bytes).

## 2026-10-09: 7333 functions match

```
matched 7333 of 11318 game functions (844696 of 2784283 bytes, 30.34%)
```

6 new matches, none lost:
- Deep lane 3, round 13 (in lanes W, Z, AB and AD): 0xa4170, 0xa23a0, 0xa1120, 0xb5f10, 0x24970, 0x3dc90; sixteen newly written bodies are active.

## 2026-10-09: 7327 functions match

```
matched 7327 of 11318 game functions (843896 of 2784283 bytes, 30.31%)
```

9 new matches, none lost:
- Merge batch r54: the second machine's lane F round 15 (#278, +2), lane AC round 22 (#279, +2; also 0x2a81b0 in machine 1's lane A, which calls the newly matched 0x276b40), lane L round 11 (#280, +2) and lane B round 10 (#281, +2).

## 2026-10-09: 7318 functions match

```
matched 7318 of 11318 game functions (841924 of 2784283 bytes, 30.24%)
```

7 new matches, none lost:
- Deep lane 1, near-length tuning (lanes W, Z, AB and AD): 0x1dc40, 0x27960, 0x3d380, 0x41c80, 0x44ac0, 0xa4e20, 0xae7f0.

## 2026-10-09: 7311 functions match

```
matched 7311 of 11318 game functions (838786 of 2784283 bytes, 30.13%)
```

11 new matches, none lost:
- Merge batch r53: the second machine's lane B round 9 (#274, +4), lane D lower round 9 (#275, +2), lane D upper round 9 (#276, +3) and lane C round 42 (#277, +2).

## 2026-10-09: 7300 functions match

```
matched 7300 of 11318 game functions (836500 of 2784283 bytes, 30.04%)
```

4 new matches, none lost:
- Deep lane 3, round 12: 0x18cb10, 0x1fb940, 0x263ed0, 0x26bc60. Two are the other machine's functions that matched once sound_cluster_pair_is_blocked and sound_cluster_pair_distance took retail's parameter order.

## 2026-10-09: 7296 functions match

```
matched 7296 of 11318 game functions (835327 of 2784283 bytes, 30.00%)
```

12 new matches, none lost:
- Deep lane 3, round 11 (closest first): 0x1aea20, 0x1b4bd0, 0x1b4d90, 0x1e3370, 0x1eb220, 0x25ac00, 0x25d420, 0x266540, 0x26d9c0, 0x272af0, 0x2a0650, 0x2bb801. Six of them are the other machine's functions that matched once the parameter order of a helper they call (ai_dialogue_request_actor_line, bsp3d_find_leaf) was corrected.

## 2026-10-09: 7284 functions match

```
matched 7284 of 11318 game functions (832782 of 2784283 bytes, 29.91%)
```

45 new matches, none lost:
- Merge batch r52: the second machine's lanes L, U, F, AC (with @coldspear's #86 fixes), B (+7), D lower (+3), D upper (+14), C (+8), M (+2), P (+1), K (+4) and O (+2); @coldspear's interface quad draw analysis (#260) and a decomp.dev progress-report workflow (#265).

## 2026-10-09: 7239 functions match

```
matched 7239 of 11318 game functions (823009 of 2784283 bytes, 29.56%)
```

4 new matches, none lost:
- Deep lane 3, round 10 (lanes V, X, A and the UI screens): 0x26c2d0, 0x26dde0, 0x265550, 0x2bacbc; eight newly written bodies are active.

## 2026-10-09: 7235 functions match

```
matched 7235 of 11318 game functions (821770 of 2784283 bytes, 29.51%)
```

11 new matches, none lost:
- Deep lane 1, round 9 (lanes W, Z, AB and AD): 0x1cdd0, 0x30710, 0x3c9a0, 0xa07f0, 0xa0a60, 0xa3c00, 0xa6810, 0xaf320, 0xaf5f0, 0xb91d0, 0xbfc30, and the retail-confirmed points of @coldspear's reviews (#86 items 29-31 and 39).

## 2026-10-09: 7224 functions match

```
matched 7224 of 11318 game functions (819704 of 2784283 bytes, 29.44%)
```

4 new matches, none lost:
- Deep lane 3, near-length tuning (lanes V, X, A and the UI screens): 0x1e4390, 0x260160, 0x2a40e0, 0x2b83db, and closer bodies for 29 more.

## 2026-10-08: 7220 functions match

```
matched 7220 of 11318 game functions (819010 of 2784283 bytes, 29.42%)
```

12 new matches, none lost:
- Deep lane 2, second exact-length pass: 0x1076e0, 0x1088a0, 0x108d30, 0x108d90, 0x10e480, 0x1520f0, 0x1523c0, 0x162c50, 0x22dfa9, 0x23ba90, 0x2520ff.
- Deep lane 3: 0x1eed40, and the retail-confirmed points of @coldspear's review of 0x2c0d60 (#86 item 38).

## 2026-10-08: 7208 functions match

```
matched 7208 of 11318 game functions (816793 of 2784283 bytes, 29.34%)
```

22 new matches, none lost:
- Merge batch r51: the second machine's lane C round 40 (#257, +2), lane B round 7 (#256, +3), lane D lower round 7 (#258, +11) and lane D upper round 7 (#259, +6).

## 2026-10-08: 7186 functions match

```
matched 7186 of 11318 game functions (812356 of 2784283 bytes, 29.18%)
```

6 new matches, none lost:
- Deep lane 1, exact-length tuning (lanes W, Z, AB and AD): 0x122c0, 0x123b0, 0xa0960, 0xa3a00, 0xa7ab0, 0xad940.

## 2026-10-08: 7180 functions match

```
matched 7180 of 11318 game functions (811828 of 2784283 bytes, 29.16%)
```

16 new matches, none lost:
- Deep lane 2, exact-length tuning (lanes S, T, R, Q, N, H and the UI core): 0xc3e90, 0x103bd0, 0x10ae60, 0x10cf50, 0x10ee20, 0x1407d0, 0x142bf0, 0x146240, 0x15ca10, 0x15cbf0, 0x163140, 0x1631f0, 0x1632a0, 0x163350, 0x16a7c0, 0x16d9c0.

## 2026-10-08: 7164 functions match

```
matched 7164 of 11318 game functions (808913 of 2784283 bytes, 29.05%)
```

13 new matches, none lost:
- Deep lane 3, exact-length tuning (lanes V, X, A and the UI screens): 0x1e3790, 0x1ec500, 0x1ef500, 0x1efb40, 0x1efbd0, 0x261280, 0x26add0, 0x26bf10, 0x2a1f40, 0x2a9640, 0x2bd020, 0x2bd140, 0x2c4030. Several needed a helper's parameter order corrected (0x20a9a0, 0xd8a40, 0x154220, recorded_animation_find, 0x1df770).

## 2026-10-08: 7151 functions match

```
matched 7151 of 11318 game functions (806412 of 2784283 bytes, 28.96%)
```

7 new matches, none lost:
- Deep lanes, helper-first rounds: deep lane 1 +5 (0xb9dd0, 0xa5e70, 0x3eb20, 0xbc100, and 0x2a2190, a near miss that matched once its callee 0xbc100 did), deep lane 2 +1 (0x15b270), deep lane 3 +1 (0x2bf8d0).

## 2026-10-08: 7144 functions match

```
matched 7144 of 11318 game functions (804185 of 2784283 bytes, 28.88%)
```

9 new matches, none lost:
- Deep lanes switch to tuning near misses: deep lane 1 +8 (0x1d2f0, 0xa1410, 0xa1670, 0xa18c0, 0xa1ba0, 0xa3600, 0xa8f10, 0xb4a90; reorders the parameters of simulation_write_position, 0x86d20), deep lane 3 +1 (0x1e22d0).

## 2026-10-08: 7135 functions match

```
matched 7135 of 11318 game functions (802521 of 2784283 bytes, 28.82%)
```

26 new matches, none lost:
- Merge batch r49: the second machine's lane K round 13 (#253, +1), lane M round 14 (#250, +5), lane P round 11 (#248, +5) and lane C round 39 (#251, +15, one of them 0x2a5250 as a side effect).
- The deep lanes' complete drafts of large functions (rounds 1-3) are on main as work in progress; none matches exactly yet.

## 2026-10-08: 7109 functions match

```
matched 7109 of 11318 game functions (796701 of 2784283 bytes, 28.61%)
```

15 new matches, none lost:
- Merge batch r48: the second machine's lane O round 16 (#244, +1), lane C round 38 (#245, +6), lane U round 11 (#246, +4) and lane AC round 20 (#247, +4, one of them a side effect); documentation follow-ups from @coldspear (#243).

## 2026-10-08: 7094 functions match

```
matched 7094 of 11318 game functions (794052 of 2784283 bytes, 28.52%)
```

28 new matches, none lost:
- Merge batch r47: the second machine's lane D rounds 2-6 (upper #227, #231, #234, #237, #240, +9; lower #229, #233, #235, #238, #241, +13), lane B rounds 2-6 (#230, #232, #236, #239, #242, +5) and lane M round 13 (#228, +1).

## 2026-10-08: 7066 functions match

```
matched 7066 of 11318 game functions (789417 of 2784283 bytes, 28.35%)
```

4 new matches, none lost:
- Merge batch r46: the second machine's first rounds of lanes D (#225, +3) and B (#226, +1).

## 2026-10-08: 7062 functions match

```
matched 7062 of 11318 game functions (788532 of 2784283 bytes, 28.32%)
```

7062 new matches, none lost:
- Merge batch r44: blocker lane BX1 (+1, 0xd47d0).

## 2026-10-08: 7061 functions match

```
matched 7061 of 11318 game functions (788448 of 2784283 bytes, 28.32%)
```

7061 new matches, none lost:
- Merge batch r45: blocker lane BX2 (+1, 0x2b7abe). The full check also showed 0x12ba90 had stopped matching after #222's new 0x12b450 body; 0x12b450 is back to its stub, which restores 0x12ba90 and matches 0x12b690.

## 2026-10-08: 7059 functions match

```
matched 7059 of 11318 game functions (788228 of 2784283 bytes, 28.31%)
```

7059 new matches, none lost:
- Merge batch r43: the second machine's #222 to #224 (lanes L, K and M; +2).

## 2026-10-08: 7057 functions match

```
matched 7057 of 11318 game functions (788080 of 2784283 bytes, 28.30%)
```

7057 new matches, none lost:
- Merge batch r41: the resting-lane sweep, round 3 (+4).

## 2026-10-08: 7053 functions match

```
matched 7053 of 11318 game functions (787749 of 2784283 bytes, 28.29%)
```

7053 new matches, none lost:
- Merge batch r42: the second machine's #219 to #221 (lanes C, P and U; +8 including 0x190e37).

## 2026-10-08: 7045 functions match

```
matched 7045 of 11318 game functions (786974 of 2784283 bytes, 28.26%)
```

7045 new matches, none lost:
- Merge batch r40: the second machine's #218 (lane K round 11, +4), #216, #217 and the #215 follow-up.

## 2026-10-08: 7041 functions match

```
matched 7041 of 11318 game functions (786455 of 2784283 bytes, 28.25%)
```

7041 new matches, none lost:
- Merge batch r39: near-match polish round 3 (+1, 0x86b40).

## 2026-10-08: 7040 functions match

```
matched 7040 of 11318 game functions (786342 of 2784283 bytes, 28.24%)
```

7040 new matches, none lost:
- Merge batch r38: the second machine's #212 to #215 (lanes M, P, O and J; +5).

## 2026-10-08: 7035 functions match

```
matched 7035 of 11318 game functions (785210 of 2784283 bytes, 28.20%)
```

7035 new matches, none lost:
- Merge batch r37: lane Z rounds 11 to 13 (+8), after fixing 0xb9b90's calling convention and the base v16 return type.

## 2026-10-08: 7027 functions match

```
matched 7027 of 11318 game functions (784651 of 2784283 bytes, 28.18%)
```

7027 new matches, none lost:
- Merge batch r36: lane D round 30 (+1).

## 2026-10-07: 7026 functions match

```
matched 7026 of 11318 game functions (784516 of 2784283 bytes, 28.18%)
```

7026 new matches, none lost:
- Merge batch r35: lane W round 20 (+1) and the second machine's #204 to #211 (lanes AC, U, C and F; +12).

## 2026-10-07: 7013 functions match

```
matched 7013 of 11318 game functions (782562 of 2784283 bytes, 28.11%)
```

7013 new matches, none lost:
- Merge batch r34: UI-core rounds 16 and 17 (+2).

## 2026-10-07: 7011 functions match

```
matched 7011 of 11318 game functions (781916 of 2784283 bytes, 28.08%)
```

7011 new matches, none lost:
- Merge batch r33: lane H rounds 5 and 6 (+7).

## 2026-10-07: 7004 functions match

```
matched 7004 of 11318 game functions (780544 of 2784283 bytes, 28.03%)
```

7004 new matches, none lost:
- Merge batch r32: the second machine's #203 (lane J round 7, +1) and #202 (lane L round 8, written code).

## 2026-10-07: 7003 functions match

```
matched 7003 of 11318 game functions (780087 of 2784283 bytes, 28.02%)
```

7003 new matches, none lost:
- Merge lane AD rounds 1 to 3 (+10): network message codecs, session search, surface queries and weapon object type, in documented gaps between finished ranges.

## 2026-10-07: 6993 functions match

```
matched 6993 of 11318 game functions (779165 of 2784283 bytes, 27.98%)
```

6993 new matches, none lost:
- Merge batch r31: lane A rounds 18 and 19 (+7).

## 2026-10-07: 6986 functions match

```
matched 6986 of 11318 game functions (777995 of 2784283 bytes, 27.94%)
```

6986 new matches, none lost:
- Merge batch r30: the resting-lane sweep, rounds 1 and 2 (+5), including seven new source files for groups that had no home.

## 2026-10-07: 6981 functions match

```
matched 6981 of 11318 game functions (777464 of 2784283 bytes, 27.92%)
```

6981 new matches, none lost:
- Merge batch r29: lane H rounds 3 and 4 (+7).

## 2026-10-07: 6974 functions match

```
matched 6974 of 11318 game functions (776356 of 2784283 bytes, 27.88%)
```

6974 new matches, none lost:
- Merge batch r28: the second machine's #196 to #200 (lanes J, K, P and O; +10) and @BrassMonkey71's #163 (0xe59e0).

## 2026-10-07: 6963 functions match

```
matched 6963 of 11318 game functions (774630 of 2784283 bytes, 27.82%)
```

6963 new matches, none lost:
- Merge batch r27: UI-core rounds 14 and 15 (+11), including the score-display group in a new src/game_engine_standings.cpp.

## 2026-10-07: 6952 functions match

```
matched 6952 of 11318 game functions (772152 of 2784283 bytes, 27.73%)
```

6952 new matches, none lost:
- Merge batch r26: lane W round 18 (+2) and the second machine's #193 to #195 (+5).

## 2026-10-07: 6945 functions match

```
matched 6945 of 11318 game functions (771250 of 2784283 bytes, 27.70%)
```

6945 new matches, none lost:
- Merge batch r25: the second machine's #180 to #192 (lanes K, Y, O, M, F, L, P and C; +33).

## 2026-10-07: 6912 functions match

```
matched 6912 of 11318 game functions (763805 of 2784283 bytes, 27.43%)
```

6912 new matches, none lost:
- Merge batch r24: lane H rounds 1 and 2 (+8), the first Codex rounds in 0x190000-0x19ffff.

## 2026-10-07: 6904 functions match

```
matched 6904 of 11318 game functions (762636 of 2784283 bytes, 27.39%)
```

6904 new matches, none lost:
- Merge batch r23: UI-screens rounds 10 and 11 (+3).

## 2026-10-07: 6901 functions match

```
matched 6901 of 11318 game functions (762446 of 2784283 bytes, 27.38%)
```

6901 new matches, none lost:
- Merge batch r21: UI-core rounds 11 to 13 (+9: the main menu and window-manager initialisers, two text-widget helpers and lobby/settings screen code).

## 2026-10-07: 6892 functions match

```
matched 6892 of 11318 game functions (760427 of 2784283 bytes, 27.31%)
```

6892 new matches, none lost:
- Merge batch r20: the second machine's #169 to #179 (lanes AC, P, U, L, K, J, M and F; +51) and lane W rounds 16 and 17 (+6).

## 2026-10-07: 6835 functions match

```
matched 6835 of 11318 game functions (752377 of 2784283 bytes, 27.02%)
```

6835 new matches, none lost:
- Merge batch r18: lane W round 15 (+5) and the second machine's #168 (lane U round 4, +3).

## 2026-10-07: 6827 functions match

```
matched 6827 of 11318 game functions (750623 of 2784283 bytes, 26.96%)
```

6827 new matches, none lost:
- Merge batch r17: the second machine's #166 (lane AC round 13, +4) and #167 (lane C round 31, +2, including 0xf06e0 in vehicles.cpp as a side effect), and the blocker hunt's one fix (0x1ee50).

## 2026-10-07: 6820 functions match

```
matched 6820 of 11318 game functions (749301 of 2784283 bytes, 26.91%)
```

6820 new matches, none lost:
- Merge batch r16: Codex lanes X round 6 (+6) and UI-core rounds 9 and 10 (+8), the second machine's #164 (lane C round 30, +6) and #165 (lane U round 3, +8), and side effects 0x2730c0 and 0x2a4e80.

## 2026-10-07: 6790 functions match

```
matched 6790 of 11318 game functions (744337 of 2784283 bytes, 26.73%)
```

6790 new matches, none lost:
- Merge batch r15: the second machine's #162 (lane AC round 12, +7) and Codex lane D round 29 (written source only).

## 2026-10-07: 6783 functions match

```
matched 6783 of 11318 game functions (743501 of 2784283 bytes, 26.70%)
```

6783 new matches, none lost:
- Merge batch r14: Codex lane B round 12 (+4) and the second machine's #161 (lane I round 6, +1).

## 2026-10-07: 6778 functions match

```
matched 6778 of 11318 game functions (742632 of 2784283 bytes, 26.67%)
```

6778 new matches, none lost:
- Merge batch r13: the second machine's #160 (lane C round 29, +11, unlocked by the caller fixes in #130) and #159 (lane O round 11, +1).

## 2026-10-07: 6766 functions match

```
matched 6766 of 11318 game functions (740974 of 2784283 bytes, 26.61%)
```

6766 new matches, none lost:
- Merge batch r12: Codex lanes D round 28 (+2), UI-screens round 9 (+4) and V round 7 (+1), and the second machine's #158 (lane I round 5, +5) and #157 (lane F round 7, +1).

## 2026-10-07: 6753 functions match

```
matched 6753 of 11318 game functions (738337 of 2784283 bytes, 26.52%)
```

6753 new matches, none lost:
- Merge batch r11: Codex lanes B round 11 (+5), W round 14 (+1) and AB round 9 (+2), and the second machine's #154 (lane F round 6, +3), #155 (lane I round 4, +5) and #156 (lane O round 10, +3).

## 2026-10-07: 6734 functions match

```
matched 6734 of 11318 game functions (736034 of 2784283 bytes, 26.44%)
```

6734 new matches, none lost:
- Merge batch r10: Codex lanes D round 27 (+6), Z round 9 (+1) and UI-screens round 8 (+7); the second machine's 19 PRs #130-#133 and #139-#153 (+40: lane Y rounds 1-7, F 4-5, O 8-9, I 3, U 1, M 5, C 28, AC 11, and caller fixes in lane C round 27); @BrassMonkey71's #129 (0xe5980).

## 2026-10-07: 6679 functions match

```
matched 6679 of 11318 game functions (728159 of 2784283 bytes, 26.15%)
```

6679 new matches, none lost:
- Merge batch r9: Codex lanes AB round 8 (+5, including 0x241900 and 0x26df40) and R round 7 (+2), the second machine's #126 (+1) and #127 (+4), @BrassMonkey71's #125 (0xe58e0) and @coldspear's #128 (docs).

## 2026-10-06: 6666 functions match

```
matched 6666 of 11318 game functions (725899 of 2784283 bytes, 26.07%)
```

6666 new matches, none lost:
- Codex lane W round 13: 0x2c340 and 0x3bf00, plus 0x11d790, 0x22a4b0 and 0x2901e0 once 0x30bf0 kept retail's call boundary.

## 2026-10-06: 6661 functions match

```
matched 6661 of 11318 game functions (725450 of 2784283 bytes, 26.06%)
```

6661 new matches, none lost:
- Codex lane D round 26: 0x5d5a0, 0x687b0, 0x68e20, 0x693a0, 0x82b30 and 0x843f0.

## 2026-10-06: 6655 functions match

```
matched 6655 of 11318 game functions (723443 of 2784283 bytes, 25.98%)
```

6655 new matches, none lost:
- @BrassMonkey71's first contributions: 0xe5240 (#119), 0xd4db0 (#122) and 0xe5670 (#115).

## 2026-10-06: 6652 functions match

```
matched 6652 of 11318 game functions (723327 of 2784283 bytes, 25.98%)
```

6652 new matches, none lost:
- Merge batch r8: the second machine's lane C rounds 22-26 (+19), lane AC rounds 6-9 (+12, plus 0x262a90), lane P round 3 (+2) and the side-effect match 0xc6740 (PRs #109, #111, #112, #114, #117, #118, #120, #121, #123, #124).

## 2026-10-06: 6617 functions match

```
matched 6617 of 11318 game functions (715693 of 2784283 bytes, 25.70%)
```

6617 new matches, none lost:
- Codex lane R rounds 5 and 6: 16 effects and decals functions (0x1730a0 to 0x17d900), plus lane K's 0x22a060 through its callee 0x177260; also fixes the inverted colour-query test in 0x17b5d0 that @coldspear found.

## 2026-10-06: 6600 functions match

```
matched 6600 of 11318 game functions (713625 of 2784283 bytes, 25.63%)
```

6600 new matches, none lost:
- Codex lane B round 10: 0x1b3f60 and 0x1bbc00.

## 2026-10-06: 6598 functions match

```
matched 6598 of 11318 game functions (713331 of 2784283 bytes, 25.62%)
```

6598 new matches, none lost:
- Codex lane U round 11: 0x204ca0, and lane L's 0x124360, 0x124790, 0x124800 and 0x124840 once their callees 0x2174b0 and 0x217520 became real code.

## 2026-10-06: 6593 functions match

```
matched 6593 of 11318 game functions (712902 of 2784283 bytes, 25.60%)
```

6593 new matches, none lost:
- Codex UI-core lane rounds 7 and 8: 16 more UI-core functions (0x22df04 to 0x23dda0).

## 2026-10-06: 6577 functions match

```
matched 6577 of 11318 game functions (709648 of 2784283 bytes, 25.49%)
```

6577 new matches, none lost:
- Codex UI-screens lane round 7: nine screen and list functions (0x2b0b96 to 0x2cad45), and lane O's 0x24a7ec through its callee 0x2b10a3.

## 2026-10-06: 6567 functions match

```
matched 6567 of 11318 game functions (708667 of 2784283 bytes, 25.45%)
```

6567 new matches, none lost:
- Codex lane Q round 6: 0x150820, 0x151c10 and 0x151c90.

## 2026-10-06: 6564 functions match

```
matched 6564 of 11318 game functions (707829 of 2784283 bytes, 25.42%)
```

6564 new matches, none lost:
- Codex UI-core lane rounds 5 and 6: 27 matches in the UI core (0x22d0e3 to 0x23c0e0, plus 0x1489b5 and 0x148c3e).

## 2026-10-06: 6537 functions match

```
matched 6537 of 11318 game functions (704840 of 2784283 bytes, 25.31%)
```

6537 new matches, none lost:
- Codex UI-screens lane round 6: 0x2b635f, 0x2b9670, 0x2be650, 0x2c5224 and 0x2c52af.
- Codex lane D round 25: 0x53610 and 0x56b70.

## 2026-10-06: 6530 functions match

```
matched 6530 of 11318 game functions (703949 of 2784283 bytes, 25.28%)
```

6530 new matches, none lost:
- Merge batch r7: the second machine's lane C rounds 20 and 21 (+27; PRs #106, #108), lane L rounds 2 and 3 (+6 including 0x2155f4; #105, #107), and written source for lanes O and J (#100, #103).

## 2026-10-06: 6497 functions match

```
matched 6497 of 11318 game functions (701247 of 2784283 bytes, 25.19%)
```

6497 new matches, none lost:
- Codex lane D round 24: 0x68f30, 0x69880, 0x69c80, 0x69d50, 0x6f700 and 0x860b0.
- Codex lane AB round 7: 0xb75a0 and 0xb8460.

## 2026-10-06: 6489 functions match

```
matched 6489 of 11318 game functions (699767 of 2784283 bytes, 25.13%)
```

6489 new matches, none lost:
- Codex lane Z round 8: four more event senders (0xa8c10, 0xa8cf0, 0xa8dd0, 0xa9120).

## 2026-10-06: 6485 functions match

```
matched 6485 of 11318 game functions (699052 of 2784283 bytes, 25.11%)
```

6485 new matches, none lost:
- Codex lane D round 23: 0x5d9e0, 0x68670, 0x69040, 0x6f940, 0x84fb0 and 0x86aa0, plus the wrappers 0xb2710 and 0xb2730.

## 2026-10-06: 6477 functions match

```
matched 6477 of 11318 game functions (698071 of 2784283 bytes, 25.07%)
```

6477 new matches, none lost:
- Codex lane Z rounds 6 and 7: 17 network event senders (0xa7c50 to 0xa9400), once 0xa76b0 and 0xa5980 kept retail's call boundaries.

## 2026-10-06: 6460 functions match

```
matched 6460 of 11318 game functions (695856 of 2784283 bytes, 24.99%)
```

6460 new matches, none lost:
- Merge batch r6: the second machine's PRs #98 (lane O round 6: 0x244610, 0x249fa3, 0x24a80d), #97 and #99 (lane AA's last functions, written), #76 (lane K) and #82 (lane I), the last four adding written source only.

## 2026-10-06: 6457 functions match

```
matched 6457 of 11318 game functions (695776 of 2784283 bytes, 24.99%)
```

6457 new matches, none lost:
- Codex lane N round 5: 0x14c320, 0x14c540 and 0x14c630, and five more through them: 0xa94b0, 0x152cf0 and 0x158090 (callers of 0x14cad0, whose parameters it fixed) and 0x24f850 and 0x24f880.

## 2026-10-06: 6449 functions match

```
matched 6449 of 11318 game functions (693834 of 2784283 bytes, 24.92%)
```

6449 new matches, none lost:
- Codex lane X round 5: 0x1e17d0, 0x1e2150, 0x1e3400 and 0x1e4570, and lane V's 0x26abd0 through 0x1e2150's argument order.
- Codex lane T round 7: 0x16f570.

## 2026-10-06: 6443 functions match

```
matched 6443 of 11318 game functions (690371 of 2784283 bytes, 24.80%)
```

6443 new matches, none lost:
- Merge batch r5: the second machine's Codex PRs #73, #74, #75, #77, #78, #79, #80, #81 and #83 (lanes O, M, I, P, L and J): +15 that main didn't already have.

## 2026-10-06: 6428 functions match

```
matched 6428 of 11318 game functions (686770 of 2784283 bytes, 24.67%)
```

6428 new matches, none lost:
- Codex lane W round 12: 0x18ee0 and 0x36560.
- Codex lane U round 10: 0x20d220 and 0x20e460.

## 2026-10-06: 6424 functions match

```
matched 6424 of 11318 game functions (684019 of 2784283 bytes, 24.57%)
```

6424 new matches, none lost:
- Codex lane D round 22: 0x6c4a0 and 0x84560.

## 2026-10-06: 6422 functions match

```
matched 6422 of 11318 game functions (683641 of 2784283 bytes, 24.55%)
```

6422 new matches, none lost:
- Codex lane C round 19: 0x1d05d0.

## 2026-10-06: 6421 functions match

```
matched 6421 of 11318 game functions (683406 of 2784283 bytes, 24.55%)
```

6421 new matches, none lost:
- Codex lane V round 6: 0x268700, 0x2691b0, 0x269de0 and 0x26a480.

## 2026-10-06: 6417 functions match

```
matched 6417 of 11318 game functions (682868 of 2784283 bytes, 24.53%)
```

6417 new matches, none lost:
- Codex lane Q round 5: 0x155b60, 0x155c60 and 0x155d80.
- Codex lane FP round 1: the inline and call boundaries around 0x214ac0 and 0x214b80 are now explicit, so those two no longer depend on inlining choices elsewhere.

## 2026-10-06: 6414 functions match

```
matched 6414 of 11318 game functions (682310 of 2784283 bytes, 24.51%)
```

6414 new matches, none lost:
- Codex lane AB round 6: 0xb6df0, 0xb7150 and 0xc1670.
- Codex near-match polish round 2: 0x2566c0.
- @coldspear's #96: retail's values for the constants, string and script definitions from #90 and #91.

## 2026-10-06: 6410 functions match

```
matched 6410 of 11318 game functions (681349 of 2784283 bytes, 24.47%)
```

6410 new matches, none lost:
- Codex near-match polish round 1: 0x3d4f0, 0x3f220, 0x191300 and 0x28c470, four near matches finished by small rewrites.

## 2026-10-06: 6406 functions match

```
matched 6406 of 11318 game functions (680567 of 2784283 bytes, 24.44%)
```

6406 new matches, none lost:
- Codex lane V round 5: 10 matches in 0x260000-0x26e36f, plus 0x1a9e00 and 0x1b3820, whose stub callees became real code.

## 2026-10-06: 6394 functions match

```
matched 6394 of 11318 game functions (678059 of 2784283 bytes, 24.35%)
```

6394 new matches, none lost:
- Codex lane AB round 5: 8 matches in the object core (0xb7300, 0xb8840, 0xb8890, 0xbd020, 0xbe690, 0xc00a0, 0xc01c0, 0xc3f90).
- Codex lane Y round 6: 0x74970.

## 2026-10-06: 6385 functions match

```
matched 6385 of 11318 game functions (677037 of 2784283 bytes, 24.32%)
```

7 new matches, none lost:
- **Codex lane D**, round 21 (4): session and network helpers in the 0x50000–0x6ffff and 0x80000–0x8ffff ranges, plus lane J's 0x94100 through a now-real callee.
- **Codex lane AA**, round 2 (3): unit and object helpers in the 0x110000–0x11ffff range.

## 2026-10-06: 6378 functions match

```
matched 6378 of 11318 game functions (676266 of 2784283 bytes, 24.29%)
```

4 new matches, none lost:
- **Codex lane U**, round 9 (4): squad and image helpers in the 0x200000–0x217fff range.

## 2026-10-06: 6374 functions match

```
matched 6374 of 11318 game functions (675720 of 2784283 bytes, 24.27%)
```

3 new matches, none lost:
- **Codex lane C**, round 18 (3): actor and physics library helpers in the 0x1c0000–0x1dffff range.

## 2026-10-06: 6371 functions match

```
matched 6371 of 11318 game functions (675272 of 2784283 bytes, 24.25%)
```

32 new matches, none lost:
- **Codex lane AA**, round 1 (25): unit, weapon, object attachment and physics helpers in the new 0x110000–0x11ffff range; its corrected prototypes and new callees also make @Banshee64's 0xce040 and the existing 0xeb5a0 match.
- **Codex lane P**, round 2 (7): three string and list helpers in the 0x130000–0x13ffff range, and four lane A callers that now match through them.

## 2026-10-06: 6339 functions match

```
matched 6339 of 11318 game functions (670909 of 2784283 bytes, 24.10%)
```

7 new matches, none lost:
- **Codex lane D**, round 20 (7): friend presence, matchmaking and voice queue helpers in the 0x50000–0x6ffff and 0x80000–0x8ffff ranges, plus two callers that now match (0x943d0, 0x2359ce).

## 2026-10-06: 6332 functions match

```
matched 6332 of 11318 game functions (668717 of 2784283 bytes, 24.02%)
```

11 new matches, none lost:
- **Codex lane W**, round 11 (1): one more core utility.
- **Codex lane F** (10): player control and looping-sound helpers in the 0x180000–0x18ffff range, and lane K's 0x21db80 through its now-real callee.

## 2026-10-06: 6321 functions match

```
matched 6321 of 11318 game functions (667886 of 2784283 bytes, 23.99%)
```

1 new matches, none lost:
- **UI-core lane**, round 4 (1): a director camera helper at 0x23d790.

## 2026-10-06: 6320 functions match

```
matched 6320 of 11318 game functions (667562 of 2784283 bytes, 23.98%)
```

5 new matches, none lost:
- **Codex lane AB**, round 4 (5): object connection, cluster and light helpers in the 0x0b3d30–0x0c42df range.

## 2026-10-06: 6315 functions match

```
matched 6315 of 11318 game functions (666928 of 2784283 bytes, 23.95%)
```

9 new matches, none lost:
- **Codex lane D**, round 19 (8): network voice, observer and session join-state helpers in the 0x50000–0x6ffff and 0x80000–0x8ffff ranges.
- **Codex lane B**, round 9 (1): an actor helper in the 0x1b0000–0x1bffff range.

## 2026-10-06: 6306 functions match

```
matched 6306 of 11318 game functions (664864 of 2784283 bytes, 23.88%)
```

12 new matches, none lost:
- **Codex lane R** (2): an effect helper in the 0x170000–0x17ffff range, and its now-matching caller 0x16f190.
- **Codex lane Y**, round 5 (10): six session and network-estimation helpers, and four codec functions that now match through them.

## 2026-10-06: 6294 functions match

```
matched 6294 of 11318 game functions (659320 of 2784283 bytes, 23.68%)
```

4 new matches, none lost:
- **Codex lane U**, round 8 (4): game variant, saved-game and image helpers in the 0x200000–0x217fff range.

## 2026-10-06: 6290 functions match

```
matched 6290 of 11318 game functions (658972 of 2784283 bytes, 23.67%)
```

10 new matches, none lost:
- **Codex lane X**, round 4 (7): actor, prop and shape helpers in the 0x1e0000–0x1effff range.
- **Codex lane C**, round 17 (3): cluster and object list helpers in the 0x1c0000–0x1dffff range.

## 2026-10-06: 6280 functions match

```
matched 6280 of 11318 game functions (657692 of 2784283 bytes, 23.62%)
```

6 new matches, none lost:
- **Codex lane J** (4): network stream and session search helpers in the 0x90000–0x9ffff range.
- **Codex lane L** (2): a font helper in the 0x120000–0x12ffff range, and its caller 0x22d7ce.

## 2026-10-06: 6274 functions match

```
matched 6274 of 11318 game functions (655763 of 2784283 bytes, 23.55%)
```

10 new matches, none lost:
- **Codex lane P** (8): team colours, palette, string and HUD helpers in the 0x130000–0x13ffff range, plus 0x7f720 and 0x7f790; a corrected prototype also makes UI functions 0x2c0400 and 0x24ce9d match.

## 2026-10-06: 6264 functions match

```
matched 6264 of 11318 game functions (653773 of 2784283 bytes, 23.48%)
```

3 new matches, none lost:
- **Codex lane S**, round 6 (3): weapon, device and item helpers in the 0x100000–0x10ffff range.

## 2026-10-06: 6261 functions match

```
matched 6261 of 11318 game functions (652805 of 2784283 bytes, 23.45%)
```

6 new matches, none lost:
- **Codex lane AC**, round 3 (6): interface constructors and callbacks in the 0x2729b0–0x29ffff range.

## 2026-10-06: 6255 functions match

```
matched 6255 of 11318 game functions (650905 of 2784283 bytes, 23.38%)
```

2 new matches, none lost:
- **Codex lane W**, round 10 (2): two more core utilities in the 0x11000–0x4ffff range.

## 2026-10-06: 6253 functions match

```
matched 6253 of 11318 game functions (650189 of 2784283 bytes, 23.35%)
```

11 new matches, none lost:
- **Codex lane Z**, round 4 (4): more object type and event helpers in the 0xa0000–0xac48f range.
- **Codex lane V**, round 4 (7): path and clump helpers in the 0x260000–0x26e36f range.

## 2026-10-06: 6242 functions match

```
matched 6242 of 11318 game functions (647596 of 2784283 bytes, 23.26%)
```

18 new matches, none lost:
- **Codex lane AC**, round 2 (18): object-chain flags, groups and interface helpers in the 0x2729b0–0x29ffff range.

## 2026-10-06: 6224 functions match

```
matched 6224 of 11318 game functions (644727 of 2784283 bytes, 23.16%)
```

4 new matches, none lost:
- **Codex lane B**, round 8 (4): actor slot handlers in the 0x1b0000–0x1bffff and 0x1f0000–0x1fffff ranges.

## 2026-10-05: 6220 functions match

```
matched 6220 of 11318 game functions (643669 of 2784283 bytes, 23.12%)
```

7 new matches, none lost:
- **Codex lane Q**, round 4 (7): player pickup, weapon and HUD helpers in the 0x150000–0x15ffff range.

## 2026-10-05: 6213 functions match

```
matched 6213 of 11318 game functions (642366 of 2784283 bytes, 23.07%)
```

10 new matches, none lost:
- **Codex lane D**, round 18 (10): network session, voice and presence helpers in the 0x50000–0x6ffff and 0x80000–0x8ffff ranges.

## 2026-10-05: 6203 functions match

```
matched 6203 of 11318 game functions (641123 of 2784283 bytes, 23.03%)
```

25 new matches, none lost:
- **Codex lane AC**, round 1 (25): interface destructors, tracking hooks, iterators and actor helpers in the new 0x2729b0–0x29ffff range.

## 2026-10-05: 6178 functions match

```
matched 6178 of 11318 game functions (639613 of 2784283 bytes, 22.97%)
```

3 new matches, none lost:
- **Codex lane U**, round 7 (3): two more helpers in the 0x200000–0x217fff range, and a prototype fix that makes lane B's 0x1bcc90 match.

## 2026-10-05: 6175 functions match

```
matched 6175 of 11318 game functions (638810 of 2784283 bytes, 22.94%)
```

8 new matches, none lost:
- **Codex lane Y**, round 4 (8): session and gateway stream helpers in the 0x70000–0x7ffff range.

## 2026-10-05: 6167 functions match

```
matched 6167 of 11318 game functions (637310 of 2784283 bytes, 22.89%)
```

3 new matches, none lost:
- **Codex lane C**, round 16 (3): physics library component and actor helpers in the 0x1c0000–0x1dffff range.

## 2026-10-05: 6164 functions match

```
matched 6164 of 11318 game functions (636418 of 2784283 bytes, 22.86%)
```

9 new matches, none lost:
- **Codex lane W**, round 9 (9): more core utilities in the 0x11000–0x4ffff range.

## 2026-10-05: 6155 functions match

```
matched 6155 of 11318 game functions (634827 of 2784283 bytes, 22.80%)
```

14 new matches, none lost:
- **Codex lane Z**, round 3 (14): object creation codecs, event definitions and device helpers in the 0xa0000–0xac48f range.

## 2026-10-05: 6141 functions match

```
matched 6141 of 11318 game functions (630928 of 2784283 bytes, 22.66%)
```

11 new matches, none lost:
- **Codex lane AB**, round 3 (11): more object core iterators, storage and light helpers; one lane O function (0x240fe0) now matches too.

## 2026-10-05: 6130 functions match

```
matched 6130 of 11318 game functions (629567 of 2784283 bytes, 22.61%)
```

10 new matches, none lost:
- **Codex lane U**, round 6 (10): actor and squad iterators, script and widget helpers in the 0x200000–0x217fff range; its callee 0x216120 also makes two UI functions (0x2380a6, 0x2380c0) match.

## 2026-10-05: 6120 functions match

```
matched 6120 of 11318 game functions (628337 of 2784283 bytes, 22.57%)
```

10 new matches, none lost:
- **Codex lane W**, round 8 (10): more core utilities in the 0x11000–0x4ffff range, including the 0x43850 callback with its shared type fixed.

## 2026-10-05: 6110 functions match

```
matched 6110 of 11318 game functions (625818 of 2784283 bytes, 22.48%)
```

12 new matches, none lost:
- **Codex lane Y**, round 3 (12): session search registration, player caches and network estimation helpers in the 0x70000–0x7ffff range.

## 2026-10-05: 6098 functions match

```
matched 6098 of 11318 game functions (622981 of 2784283 bytes, 22.37%)
```

21 new matches, none lost:
- **Codex lane Y**, round 2 (21): game-session state, network bandwidth estimation and observer helpers in the 0x70000–0x7ffff range.

## 2026-10-05: 6077 functions match

```
matched 6077 of 11318 game functions (619215 of 2784283 bytes, 22.24%)
```

14 new matches, none lost:
- **Codex lane AB**, round 2 (14): more of the object core, plus four round-1 functions finished.

## 2026-10-05: 6063 functions match

```
matched 6063 of 11318 game functions (617294 of 2784283 bytes, 22.17%)
```

16 new matches, none lost:
- **Codex lane W**, round 7 (8): more core utilities, and its new callee makes @Banshee64's 0x117060 match.
- **Codex lane C**, round 15 (8): AI, actor and physics library helpers in the 0x1c0000–0x1dffff range; one lane A caller (0x2a10d0) now matches too.

## 2026-10-05: 6047 functions match

```
matched 6047 of 11318 game functions (614962 of 2784283 bytes, 22.09%)
```

45 new matches, none lost:
- **Codex lane AB**, round 1 (43): the object core (object defaults, velocities, deletion, map connection, cluster iterators, physics library components) and lights and liquids, using @coldspear's analysis documents (#47, #61, #68) as the map.
- **Status fixes** (2): 0x240290 and 0x2432e0 already had matching source; their rows are now recorded.

## 2026-10-05: 6002 functions match

```
matched 6002 of 11318 game functions (611428 of 2784283 bytes, 21.96%)
```

20 new matches, none lost:
- **Codex lane W**, round 6 (20): more core utilities in the 0x11000–0x4ffff range; its new 0x47870 also makes @Banshee64's flexible chain function 0x116080 match.

## 2026-10-05: 5982 functions match

```
matched 5982 of 11318 game functions (608994 of 2784283 bytes, 21.87%)
```

14 new matches, none lost:
- **Codex lane Z**, round 2 (14): more game event and object creation codecs in the 0xa0000–0xac48f range.

## 2026-10-05: 5968 functions match

```
matched 5968 of 11318 game functions (605855 of 2784283 bytes, 21.76%)
```

12 new matches, none lost:
- **Codex lane U**, round 5 (12): squad and script helpers, pulse timing and vehicle rate integration in the 0x200000–0x217fff range.

## 2026-10-05: 5956 functions match

```
matched 5956 of 11318 game functions (603265 of 2784283 bytes, 21.67%)
```

17 new matches, none lost:
- **Codex lanes from the second machine** (17): lane O round 3 (12), lane M round 3 (3) and lane K round 3 (2); lane F round 3 wrote 5 functions that don't match yet.
- **Docs:** @coldspear's object core analysis, parts 1 and 2 (#47, #61), lights and liquids analysis (#68), and a synthetic link-map test fixture (#46).

## 2026-10-05: 5939 functions match

```
matched 5939 of 11318 game functions (600381 of 2784283 bytes, 21.56%)
```

49 new matches, none lost:
- **Codex lane Z**, round 1 (49): game event definitions, game engine entity definitions, device and item helpers in the new 0xa0000–0xac48f range.

## 2026-10-05: 5890 functions match

```
matched 5890 of 11318 game functions (596443 of 2784283 bytes, 21.42%)
```

22 new matches, none lost:
- **Codex lane W**, round 5 (22): more core utilities in the 0x11000–0x4ffff range.

## 2026-10-05: 5868 functions match

```
matched 5868 of 11318 game functions (594072 of 2784283 bytes, 21.34%)
```

20 new matches, none lost:
- **Codex lane Y**, round 1 (18): game-session state helpers and network bandwidth code in the new 0x70000–0x7ffff range.
- **Codex lane X**, round 3 (2): two more shape helpers.

## 2026-10-05: 5848 functions match

```
matched 5848 of 11318 game functions (591684 of 2784283 bytes, 21.25%)
```

37 new matches, none lost:
- **@Banshee64** (15): two marker accessors (#54), the online result cache and address registration (#58), and path transition geometry (#60).
- **Codex lanes from the second machine** (22): lane O round 2 (12), lane M rounds 1–2 (3), lane K round 2 (2) and lane F round 2 (5).
- **Docs:** @BirchWoodGod's session search analysis (#52) and observer field names (#53).

## 2026-10-05: 5811 functions match

```
matched 5811 of 11318 game functions (586075 of 2784283 bytes, 21.05%)
```

26 new matches, none lost:
- **Codex lane W**, round 4 (21): more core utilities in the 0x11000–0x4ffff range.
- **Codex lane U**, round 4 (5): more of the 0x200000–0x217fff range.

## 2026-10-05: 5785 functions match

```
matched 5785 of 11318 game functions (583882 of 2784283 bytes, 20.97%)
```

8 new matches, none lost:
- **Codex lane V**, round 3 (8): more of the 0x260000–0x26e36f range.

## 2026-10-05: 5777 functions match

```
matched 5777 of 11318 game functions (582240 of 2784283 bytes, 20.91%)
```

29 new matches, none lost:
- **Codex lane X**, round 2 (29): unit, biped and damage helpers and shape geometry in the 0x1e0000–0x1effff range.

## 2026-10-05: 5748 functions match

```
matched 5748 of 11318 game functions (579184 of 2784283 bytes, 20.80%)
```

33 new matches, none lost:
- **Codex lane U**, round 3 (11): input preferences, storage, and cached locations.
- **Codex lane W**, round 3 (22): core utilities in the 0x2f000–0x4efff range.

## 2026-10-05: 5715 functions match

```
matched 5715 of 11318 game functions (575151 of 2784283 bytes, 20.66%)
```

**The second machine's Codex lanes**: 12 new matches, none lost.
- **Lane F** (4): player control and sound portals.
- **Lane K** (3): the sound driver and impacts.
- **Lane O** (5).

The lanes were re-merged under the project's no-reply identity, and two of their identifiers were renamed in the provenance rescan.

## 2026-10-05: 5703 functions match

```
matched 5703 of 11318 game functions (573097 of 2784283 bytes, 20.58%)
```

32 new matches, none lost:
- **Codex lane W**, round 2 (12): core utilities, visibility slots, and a shader fallback table.
- **Codex lane X**, round 1 (20), a newly opened region (0x1e0000–0x1effff): AI and actor support.

## 2026-10-05: 5671 functions match

```
matched 5671 of 11318 game functions (568668 of 2784283 bytes, 20.42%)
```

**Codex lane V**, round 2: 9 new matches, none lost. They cover prop wrappers, hash tables, location entries and record-sector maps.

## 2026-10-05: 5662 functions match

```
matched 5662 of 11318 game functions (567386 of 2784283 bytes, 20.38%)
```

**Codex lane U**, round 2: 15 new matches, none lost. They cover storage requests, cached locations, audio queue nodes, and memory-source helpers.

## 2026-10-05: provenance clean-up, part 3

A rescan of the whole tree, now extended to comments and documents, renamed 18 source and header files whose names matched non-permitted sources. They became `unknown_<lowest address>` files. Includes, guards and the function inventory were updated to match. No match status changed.

## 2026-10-05: 5647 functions match

```
matched 5647 of 11318 game functions (566269 of 2784283 bytes, 20.34%)
```

**Codex lane W**, round 1: 22 new matches, none lost. The region, 0x011000–0x04ffff, is newly opened. It covers low-level core code: allocators and arenas, data structures and utilities.

## 2026-10-05: 5625 functions match

```
matched 5625 of 11318 game functions (564812 of 2784283 bytes, 20.29%)
```

**Codex lane V**, round 1: 23 new matches, none lost. The region, 0x260000–0x26e36f, is newly opened. The work covers props, clump iteration, AI state callbacks and a rebuilt callback table.

## 2026-10-05: 5602 functions match

```
matched 5602 of 11318 game functions (562650 of 2784283 bytes, 20.21%)
```

**Contributor pull requests**, merged after independent review: 30 new matches, none lost.
- @Banshee64: the unit object type (#33, 22 matches), cloth simulation (#48), flexible chain callbacks (#50, 7 matches), and 0x23e340's seventh argument (#51).
- @coldspear: synthetic class names in the linkmap tests (#45).

**Provenance clean-up.** A rescan found identifiers that recent merges had brought in and that match non-permitted sources exactly. 40 names were renamed to behavioural names or placeholders. The rescan now also covers names that appear only in comments and docs.

## 2026-10-05: 5572 functions match

```
matched 5572 of 11318 game functions (560032 of 2784283 bytes, 20.11%)
```

**Codex lane U**, round 1: 33 new matches, none lost. This is a newly opened region (0x200000–0x217fff) covering AI squads and memory sources, along with a dozen smaller groups.

## 2026-10-05: 5539 functions match

```
matched 5539 of 11318 game functions (557648 of 2784283 bytes, 20.03%)
```

**Codex lane D**, round 17: 4 new matches, none lost. They cover voice packet submission, the simulation-world replication reset, a session helper, and connection initialisation.

## 2026-10-05: 5535 functions match

```
matched 5535 of 11318 game functions (557104 of 2784283 bytes, 20.01%)
```

**Codex lane A**, round 17: 4 new matches, none lost. They are AI-script actor helpers and saved-game file tasks.

## 2026-10-05: 5531 functions match

```
matched 5531 of 11318 game functions (556335 of 2784283 bytes, 19.98%)
```

**Codex lane B**, round 7: 5 new matches, none lost. They are actor slot handlers and their AI support. One new function's file broke two functions in another lane under LTCG, so the function was folded into an existing file with the same flags.

## 2026-10-05: 5526 functions match

```
matched 5526 of 11318 game functions (555509 of 2784283 bytes, 19.95%)
```

**Codex lane A**, round 16: 8 new matches, none lost. They include the progress screen's remaining method, the flock helpers, an AI-script object list, and two script evaluators.

## 2026-10-05: 5518 functions match

```
matched 5518 of 11318 game functions (554367 of 2784283 bytes, 19.91%)
```

**Codex lane N**, round 4: 4 new matches, none lost. They cover cross products, structure cluster bit vectors, and a screen helper.

## 2026-10-05: 5514 functions match

```
matched 5514 of 11318 game functions (553807 of 2784283 bytes, 19.89%)
```

**Codex UI-screens lane**, round 2: 4 new matches, none lost. They are a territories update, the start of the avoidance search, a ball item-position callback, and a score update.

## 2026-10-05: 5510 functions match

```
matched 5510 of 11318 game functions (553146 of 2784283 bytes, 19.87%)
```

**Codex lane T**, round 6: 7 new matches, none lost. They cover scoreboard and score queries, loading-screen helpers, prediction clusters, and the cache-slot ordering.

## 2026-10-05: 5503 functions match

```
matched 5503 of 11318 game functions (552195 of 2784283 bytes, 19.83%)
```

**Codex lane A**, round 15: 12 new matches, none lost. Most are the progress screen's class; the rest are saved-game file helpers and the streamed-sound update.

## 2026-10-05: 5491 functions match

```
matched 5491 of 11318 game functions (551269 of 2784283 bytes, 19.80%)
```

**Codex lane D**, round 16: 9 new matches, none lost. They cover voice modes and status text, session helpers, connection allocation, and replication.

## 2026-10-05: 5482 functions match

```
matched 5482 of 11318 game functions (549732 of 2784283 bytes, 19.74%)
```

**Codex lanes S (round 5) and Q (round 3)**: 8 new matches, none lost. They cover weapon and item helpers and a game-engine helper; three callers in other lanes also match now that their callees are real code.

Reading a shared global through a `volatile` cast takes its address. Under LTCG that stops load hoisting in every function that uses the global, so the verifier rejected the one edit that did it.

## 2026-10-05: 5474 functions match

```
matched 5474 of 11318 game functions (549106 of 2784283 bytes, 19.72%)
```

**Codex lane A**, round 14: 9 new matches, none lost. Four are script built-in evaluators; the other five are scenario flock and AI-script helpers.

## 2026-10-05: 5465 functions match

```
matched 5465 of 11318 game functions (548252 of 2784283 bytes, 19.69%)
```

**Codex lane D**, round 15: 13 new matches, none lost. They cover session parameters, voice, network streams and payloads, and connection helpers.

## 2026-10-05: 5452 functions match

```
matched 5452 of 11318 game functions (547125 of 2784283 bytes, 19.65%)
```

**Codex lane T**, round 5: 4 new matches, none lost. They are a resource-type switch, two cache-copy helpers and a slot selector.

## 2026-10-05: 5448 functions match

```
matched 5448 of 11318 game functions (546434 of 2784283 bytes, 19.63%)
```

**Codex lane C**, round 14: 3 new matches, none lost. They are an animation flag reader, its caller in the weapons code, and a physics library translation helper.

## 2026-10-05: 5445 functions match

```
matched 5445 of 11318 game functions (545940 of 2784283 bytes, 19.61%)
```

**Codex UI-core lane**: 8 new matches, none lost. Two of them are the function rows split by the never-returning-call change. The others are window-manager widget helpers, a lobby handler, and a lane H caller.

## 2026-10-05: 5437 functions match

```
matched 5437 of 11318 game functions (544930 of 2784283 bytes, 19.57%)
```

**Codex lane C**, round 13: 5 new matches, none lost. They cover rotation unpacking, an animation field setter, a marker lookup, a node count and a small accessor.

## 2026-10-05: 5432 functions match

```
matched 5432 of 11318 game functions (544488 of 2784283 bytes, 19.56%)
```

**Codex lane D**, round 14: 27 new matches, none lost.
- **0x641a0 written and 0x58d90 isolated.** 0x58d90 now sits in its own file, which fixes the register its callers use; six of them now match.
- **Voice and connection helpers.**
- **Callers in other lanes:** two in lane H and two UI callers.

## 2026-10-05: 5405 functions match

```
matched 5405 of 11318 game functions (541881 of 2784283 bytes, 19.46%)
```

**Codex UI-screens lane**: 4 new matches, none lost. They are an obstacle-avoidance pass, the territories score update, the hill's spawn influences and a profile query. The rest of the territories chain is written but not yet matching.

## 2026-10-05: 5401 functions match

```
matched 5401 of 11318 game functions (540582 of 2784283 bytes, 19.42%)
```

**Codex lane T**, round 4: 13 new matches, none lost. Most cover cache-file copying and map-slot bookkeeping; there are also a frustum sphere classifier and two first-person helpers.

## 2026-10-05: 5388 functions match

```
matched 5388 of 11318 game functions (539462 of 2784283 bytes, 19.38%)
```

**Codex lane R**, round 3: 6 new matches, none lost. They are decal cell lists and links, particle counts and callbacks, and the decal sequence picker.

## 2026-10-05: 5382 functions match

```
matched 5382 of 11318 game functions (538516 of 2784283 bytes, 19.34%)
```

**Lane H**, round 9: 20 new matches, none lost. The work covers widgets, dialogs and game variant code. Two UI functions also match now: one helper is kept out of line, and another value is kept on the stack by taking its address.

## 2026-10-05: 5362 functions match

```
matched 5362 of 11318 game functions (535967 of 2784283 bytes, 19.25%)
```

**Lane D**, round 13: 48 new matches, none lost. Most are network voice functions, including the voice state re-reads; the rest are session-manager code and host requests. Fixing the session calling conventions also matched one function in lane H and one in UI-core.

## 2026-10-05: 5314 functions match

```
matched 5314 of 11318 game functions (530033 of 2784283 bytes, 19.04%)
```

**Codex lane N**, round 3: 8 new matches, none lost. They cover screen event handling, a music-silence query and two position helpers. UI-core's 0x23d030 also matches now, thanks to an `/Ob1` file flag.

## 2026-10-05: 5306 functions match

```
matched 5306 of 11318 game functions (529115 of 2784283 bytes, 19.00%)
```

**Codex lane O**, round 3: 5 new matches, none lost. They cover particle emitter transforms, a list refresh, a HUD marker test and direction encoding.

## 2026-10-05: 5301 functions match

```
matched 5301 of 11318 game functions (528478 of 2784283 bytes, 18.98%)
```

**Codex lanes M and J**: 3 new matches (0x2161d0, 0x1a3003 and 0x1a301f), none lost. Lane J's round adds written network-event and session code that does not match yet.

## 2026-10-05: 5298 functions match

```
matched 5298 of 11318 game functions (528316 of 2784283 bytes, 18.97%)
```

**Codex lane Q**, round 2: 8 new matches, none lost. They cover game-engine callbacks, player-change notifications, a label lookup, a proximity query and the round-time text, plus that text's caller in the UI.

## 2026-10-05: 5290 functions match

```
matched 5290 of 11318 game functions (527350 of 2784283 bytes, 18.94%)
```

**The UI-core lane**, stint 2: 18 new matches, none lost. They include the widget item constructor and more of the lobby, matchmaking and screen code.

## 2026-10-05: 5272 functions match

```
matched 5272 of 11318 game functions (525065 of 2784283 bytes, 18.86%)
```

**Codex lane P**, round 3: 6 new matches, none lost. They cover scenario interpolators, the HUD fade and a font escape table. 0x7f720's team argument is now `long`, as its callers show.

## 2026-10-05: 5266 functions match

```
matched 5266 of 11318 game functions (524276 of 2784283 bytes, 18.83%)
```

**Codex lane Q**, round 1: 7 new matches, none lost. Four are game-engine helpers in its region. The other three are UI-screens' ball and hill handlers, which now match because lane Q fixed the calling conventions of the callees they depend on.

## 2026-10-05: tooling, function boundaries

```
matched 5259 of 11318 game functions (523598 of 2784283 bytes, 18.81%)
```

- **Game code now ends at 0x2cb510.** The four functions above it are zlib from the SDK's D3DX library.
- **Function discovery recognises functions that never return.** A call to one ends the caller, so two rows that ran into the next function are now split. One misdetected start is excluded.
- **New marker for compiler-generated vcall thunks** (`// @retail 0x<va> vcall <offset>`). Its first use matches 0x234c5f.

## 2026-10-05: 5258 functions match

```
matched 5258 of 11321 game functions (523594 of 2785198 bytes, 18.80%)
```

34 new matches, none lost:
- **The UI-core lane**, stint 1 (31): the window manager, cameras, event sounds, the UI heap, and the lobby and matchmaking screens.
- **Codex lane J**, round 5 (3): 0x92450, 0x9b180 and 0x9bf30.

## 2026-10-05: 5224 functions match

```
matched 5224 of 11321 game functions (517738 of 2785198 bytes, 18.59%)
```

**The UI-screens lane**, stints 1 and 2: 44 new matches, none lost. They include the passcode and emblem screens, the ball, hill and territories game-engine handlers, the ground-obstacle list and avoidance heap, and the recorded unit-control reader.

## 2026-10-05: 5180 functions match

```
matched 5180 of 11321 game functions (510156 of 2785198 bytes, 18.32%)
```

**The first two Codex lanes:** 11 new matches, none lost. Codex wrote the code; a Claude agent checked and committed it.
- **Lane J (network handle tables):** 0x995c0, 0x99690 and their callers. This also completed two of lane D's functions.
- **Lane L (preference getters and font loading):** 0x121100, 0x1210a0, 0x1223a0, and the UI caller 0x2bba01.

## 2026-10-05: 5169 functions match

```
matched 5169 of 11321 game functions (508526 of 2785198 bytes, 18.26%)
```

42 new matches, none lost:
- **Lane D**, round 12: network voice, session and observer code.
- **Lane H**, round 8: input, widgets and the game variant code. 0x19a76d now matches, which finally settles its calling convention.
- **The first Codex-assisted commit:** four near misses fixed (0x1b7900, 0x1bba20, 0x223b20 and 0x248d50).

## 2026-10-05: 5127 functions match

```
matched 5127 of 11321 game functions (503104 of 2785198 bytes, 18.06%)
```

**Contributor pull requests**, merged after independent review:
- @Banshee64: bipeds (#28), Euler-vector helpers (#38), vehicle SSE tuning (#40) and the cached language getter (#42);
- @coldspear: a decomp.dev objdiff export (#30), `tools/matching/near.py` (#32) and follow-ups to earlier tooling (#41);
- @BirchWoodGod: an analysis of the network bandwidth controller (#44).

**Lane S**, round 4: weapons, devices, scenery and items.

Together: 29 new matches, none lost. Leftover include guards from the provenance renames now follow their file names.

## 2026-10-05: 5098 functions match

```
matched 5098 of 11321 game functions (499631 of 2785198 bytes, 17.94%)
```

**Lanes C (round 12) and A (round 13)**, merged together: 22 new matches, none
lost. They include render model marker lookups, actor masks, object-tree
resource prediction and script evaluators.

## 2026-10-04: 5076 functions match

```
matched 5076 of 11321 game functions (497600 of 2785198 bytes, 17.87%)
```

**The UI lane**, round 14: 14 new matches, none lost. They include game engine
handlers, playlist lists and clan member data.

## 2026-10-04: provenance clean-up, part 2

Identifiers and file names that matched non-permitted sources exactly are
renamed: 703 identifiers, mostly to address-based placeholders such as
`function_<va>` and `field_<offset>`, with descriptive names for the most
used ones (`point3f`, `string_handle`, `s_record_pool`), and 120 source files
to `unknown_<va>`. Generic idioms and single common words are kept.
[PROVENANCE.md](../PROVENANCE.md) describes the method. The match count is
unchanged at 5062, and no function changed status.

## 2026-10-04: provenance clean-up, part 1

The `name` and `object` columns of `config/functions.csv`, which came from a
third-party dataset, are now empty. Library functions are named instead by
the project's own byte-signature matching against the contributor's SDK
libraries. The tools no longer read that dataset. Comments and documents that
cited unreleased builds as a source have been revised. The match count is
unchanged at 5062. The next step renames identifiers whose names came from
those sources; see [PROVENANCE.md](../PROVENANCE.md).

## 2026-10-04: 5062 functions match; legal notice and provenance policy

```
matched 5062 of 11321 game functions (496330 of 2785198 bytes, 17.82%)
```

**Project policy.**
- New [LEGAL.md](../LEGAL.md) and [PROVENANCE.md](../PROVENANCE.md) set out the
  project's scope: it is independent, non-commercial preservation and
  research, it does not contain game files, executables or SDK files, and
  users supply their own lawfully owned copy.
- They also state the contribution rule: contributions must not contain or
  copy material from leaked or internal sources.
- Pull requests now include a provenance checklist.
- Name data that came from a third-party dataset derived from unreleased
  builds' linker maps is being removed, as PROVENANCE.md describes.

**Progress.** 58 new matches, none lost:
- **Lane L**, round 7, and **the UI lane**, round 13 (the dashboard dialog
  callbacks and more);
- **a build fix:** the compiler's link-time inliner changed its decisions as
  the program grew. A discarded "ballast" object now keeps them stable, so
  adding code no longer costs matches elsewhere.

**Tooling from @coldspear:**
- safer disc-image extraction and XBE parsing;
- jump tables shown as data in the disassembler;
- `tools/matching/ready.py --claims` to skip claimed ranges;
- fixes to the LTCG probe and the permuter.

## 2026-10-04: 5004 functions match

```
matched 5004 of 11321 game functions (492273 of 2785198 bytes, 17.67%)
```

**Lane C**, round 11: 4 new matches, none lost. They include sector geometry
for pathfinding and animation helpers.

## 2026-10-04: 5000 functions match

```
matched 5000 of 11321 game functions (491662 of 2785198 bytes, 17.65%)
```

Five thousand of the game's functions now compile to exactly retail's bytes.
This batch added 20 new matches and lost none:
- **Lane D**, round 11: network connections, the player configuration cache
  and online game invites. Lanes J, M and the UI lane gain functions as a
  result.
- **Lane I**, round 4: AI props and firing positions.
- **A research finding.** VC7.1's link-time code generation tracks which
  registers each out-of-line callee really writes. Retail's math helpers were
  `inline`, so callers assume the standard registers are clobbered. Marking
  one helper `inline` matched two more functions.

## 2026-10-04: 4980 functions match; 17.5%

```
matched 4980 of 11321 game functions (487361 of 2785198 bytes, 17.50%)
```

**The UI lane**, round 12: 40 new matches, none lost. They are the virtual
keyboard screen (31 functions) and the main menu music.

## 2026-10-04: 4940 functions match

```
matched 4940 of 11321 game functions (483661 of 2785198 bytes, 17.37%)
```

**@Banshee64**: `path.cpp` (#26), with all 18 path search routines written
and 4 new matches, and the `random_real_between` rectangle helpers (#29).

## 2026-10-04: 4935 functions match

```
matched 4935 of 11321 game functions (482890 of 2785198 bytes, 17.34%)
```

**Lane J**, round 7: 11 new matches, none lost. They are network message
handlers, link routes and transport endpoint options.

## 2026-10-04: 4924 functions match

```
matched 4924 of 11321 game functions (482034 of 2785198 bytes, 17.31%)
```

**Lane B**, round 8: 7 new matches, none lost. They are unit helpers, actor
slot handlers and path code.

## 2026-10-04: 4917 functions match

```
matched 4917 of 11321 game functions (480513 of 2785198 bytes, 17.25%)
```

**Lane M**, round 5: 9 new matches, none lost.
- They include friends-list functions, player-profile reads and AI action
  nodes.
- The friends globals are one structure, as in retail. Its address is
  taken, so fields reload after calls the way retail's do.
- Two UI functions match as a result.

## 2026-10-04: 4908 functions match

```
matched 4908 of 11321 game functions (478795 of 2785198 bytes, 17.19%)
```

**Lane T**, round 4: 17 new matches, none lost. It wrote the rest of the
first-person weapons file, models, scoreboard rows, the loading screen,
camera scripting and the Windows cache-file helpers. It also replaced many
stubs that other lanes had been calling, so two of lane A's script functions
now match.

## 2026-10-04: 4891 functions match; past 17%

```
matched 4891 of 11321 game functions (476869 of 2785198 bytes, 17.12%)
```

**The UI lane**, round 11: 43 new matches, none lost.
- The postgame statistics screen family is written: the screen, six tabs and
  their lists.
- A long-standing puzzle is solved: retail's zero-extended flag-bit test
  comes from `(bool)(((dword)flags >> bit) & 1)` on a short flags word, not
  from a bitfield. Six UI functions match with it, and the same shape turns
  up in other lanes' code.

## 2026-10-04: 4848 functions match

```
matched 4848 of 11321 game functions (473081 of 2785198 bytes, 16.99%)
```

**Lane D**, round 10: 22 new matches, none lost. They include online mute
lists, the online message block chain, voice mail and voice observers. Four
UI functions match as a result.

## 2026-10-04: 4826 functions match

```
matched 4826 of 11321 game functions (469815 of 2785198 bytes, 16.87%)
```

**Lane A**, round 12: 26 new matches, none lost. Every script built-in
function in `0x2a0000`–`0x2affff` is now written. New matches include the
object list helpers and their callers, more evaluators, and AI-script
helpers.

## 2026-10-04: 4800 functions match

```
matched 4800 of 11321 game functions (467763 of 2785198 bytes, 16.79%)
```

**Lane P**, round 4: 29 new matches, none lost.
- `ascii_string_to_unicode` takes its arguments in a different order,
  copied into locals, so six UI functions that call it now match.
- New in the region: the interface game system, new-HUD and visibility pool
  functions, game options and scenario fog.

## 2026-10-04: 4771 functions match

```
matched 4771 of 11321 game functions (464312 of 2785198 bytes, 16.67%)
```

**Lane F**, round 5: 19 new matches, none lost. They include player control
entries rebuilt in a new shape, sound cluster lookups and a batch
helper. Lanes N and A each gain one function as a result.

## 2026-10-04: 4752 functions match

```
matched 4752 of 11321 game functions (461659 of 2785198 bytes, 16.58%)
```

**Lane C**, round 10: 7 more animation samplers match (37 of 60), none lost.
Each sampler shares or copies its loop variables across the three passes in
its own pattern, and a generic loop now takes them by reference.

## 2026-10-04: 4745 functions match

```
matched 4745 of 11321 game functions (454928 of 2785198 bytes, 16.33%)
```

**The UI lane**, round 10: 33 new matches, none lost. They are the Xbox Live
message display screen and list, and six postgame statistics screens.

## 2026-10-04: 4712 functions match

```
matched 4712 of 11321 game functions (451105 of 2785198 bytes, 16.20%)
```

**Lane S**, round 3: 13 new matches, none lost. They include weapons, devices
and items code, and a lane A script function. Several functions that retail
calls out of line now live in their own `/Ob1` files.

## 2026-10-04: 4699 functions match

```
matched 4699 of 11321 game functions (449650 of 2785198 bytes, 16.14%)
```

**Lane N**, round 4: 13 new matches, none lost. They are the font cache,
player speed requests and window manager clan tasks, plus one of lane A's
script functions that matches once lane N's callee passes its reals in
retail's registers.

## 2026-10-04: 4686 functions match; past 16%

```
matched 4686 of 11321 game functions (447822 of 2785198 bytes, 16.08%)
```

**Lane J**, round 6: 19 new matches, none lost. They are the network link's
packet decode, send and receive loop, and the whole winsock transport
endpoint.

## 2026-10-04: 4667 functions match; almost 16% of the code

```
matched 4667 of 11321 game functions (444572 of 2785198 bytes, 15.96%)
```

**Lane C**, round 9: 20 new matches, none lost. Half of the 60 animation
samplers now match. These are large functions, so the matched share of the
code rose by almost a whole point. The fix was a missing root-z offset
statement and one shared sampling-state structure.

## 2026-10-04: 4647 functions match

```
matched 4647 of 11321 game functions (421089 of 2785198 bytes, 15.12%)
```

**Lane A**, round 11: 25 new matches, none lost. They are script built-in
evaluators and helpers. `location_for_point` (0x11bed0) now takes
its arguments in Halo CE's order, which matches two more callers.

## 2026-10-04: 4622 functions match; past 15%

```
matched 4622 of 11321 game functions (418535 of 2785198 bytes, 15.03%)
```

**The UI lane**, round 9: 71 new matches, none lost. They include the voice
message record screen, the online Y menu's player selected list, five more clan
tasks, and the window channel methods. Retail built those methods without
link-time code generation, so they live in a `/GL-` file.

## 2026-10-04: 4551 functions match

```
matched 4551 of 11321 game functions (412721 of 2785198 bytes, 14.82%)
```

**@Banshee64**: `vehicles.cpp` (#27). All 52 functions of the vehicle object
type are written; 2 match so far.

## 2026-10-04: 4549 functions match

```
matched 4549 of 11321 game functions (412575 of 2785198 bytes, 14.81%)
```

**Lane K**, round 5: 23 new matches, none lost. They include the rest of the
DirectSound stream code, input abstraction, the sound class lookup, sound
tracks, the attract mode and marketing screens' helpers, and S3TC texture
helpers.

## 2026-10-04: 4526 functions match

```
matched 4526 of 11321 game functions (409673 of 2785198 bytes, 14.71%)
```

**Lane H**, round 7: 8 new matches beyond those lane D's round 9 already
brought, none lost. They include HUD messaging, the multiplayer game variant
menu and a dialog helper the UI lane needed. Lane H's game variant type is
folded into the UI lane's.

## 2026-10-04: 4518 functions match

```
matched 4518 of 11321 game functions (408082 of 2785198 bytes, 14.65%)
```

**Lane D**, round 9: 26 new matches, none lost. They include voice port
checks, network session and observer code, and online Bungie.net user
functions. Eight of the UI, H and J lanes' functions match as a result.

## 2026-10-04: 4492 functions match

```
matched 4492 of 11321 game functions (405232 of 2785198 bytes, 14.55%)
```

**Lane L**, round 6: 14 new matches, none lost.
- The sound manager's table lookups now have retail's conventions.
- The main loop's byte globals turned out to be one structure, `main_globals`.
- A sound stream flush that retail calls out of line now sits in its own
  `/Ob1` file.
- Three of lane A's script functions match as a result.

## 2026-10-04: 4478 functions match; past 14%

```
matched 4478 of 11321 game functions (402586 of 2785198 bytes, 14.45%)
```

27 new matches, none lost:
- **Lane K**, round 4: the sound cache's `0x218850`, the first use of the
  `standard` marker; a dispose helper that retail calls out of line, now in its
  own `/Ob1` file; and with lane A's fixes, two DirectSound stream functions.
- **Lane C**, round 8: all 60 animation samplers written from one shared
  inline body (14 match so far), and three animation-graph functions.

## 2026-10-04: 4451 functions match

```
matched 4451 of 11321 game functions (389205 of 2785198 bytes, 13.97%)
```

**The UI lane**, round 8: 47 new matches, none lost. They include the player
selected list, the physics library's fixed memory allocator and c_physlib_abstract_allocator, the window
manager's update, and the clan (online team) tasks.

## 2026-10-04: 4404 functions match

```
matched 4404 of 11321 game functions (385576 of 2785198 bytes, 13.84%)
```

**Lane A**, round 10: 17 new matches, none lost. They are script built-in
evaluators and the sound stream class's conventions, which unblock lane K's
DirectSound code.

## 2026-10-04: 4387 functions match

```
matched 4387 of 11321 game functions (384213 of 2785198 bytes, 13.79%)
```

54 new matches, none lost:
- **@Banshee64**: `projectiles.cpp` (#15, 11 match), `unknown_207b90.cpp` (#19),
  `unit_actions.cpp` (#23, 8 of 100 written match), crates (#24) and
  the string_compare_ignore_case string comparator (#25).
- **Lane K**, round 3: the DirectSound driver layer and the sound voice pool.
- **Lane B**, round 7: ten actor getters and lane A's `0x11ade0`, now that
  the seat lookup has retail's convention.
- **Lane J**, round 5: network link sends and the message gateway flush.

Tools: a `standard` marker, a last resort for functions that retail keeps in
the stack convention although nothing takes their address (see
docs/DECOMPILING.md).

## 2026-10-03: 4333 functions match

```
matched 4333 of 11321 game functions (377820 of 2785198 bytes, 13.57%)
```

**@Banshee64**: `garbage.cpp` (#20, written, near), `machine_object_type.cpp`
(#21, 1 of 7 match) and `scenario_light_fixtures.cpp` (#22, 1 of 1).

## 2026-10-03: 4331 functions match

```
matched 4331 of 11321 game functions (377541 of 2785198 bytes, 13.56%)
```

**Lane D**, round 8: 20 new matches, none lost. They are the simulation
entity table's virtual methods, a view buffer release that keeps its size
argument on the stack because the function takes its address, voice port
flags, and the online message of the day.

## 2026-10-03: 4311 functions match; six more contributions from @Banshee64

```
matched 4311 of 11321 game functions (375948 of 2785198 bytes, 13.50%)
```

83 new matches, none lost:
- **@Banshee64**, six files:
  - `scenario_object_placement.cpp` (#12), 10 of 20 match;
  - `actor_aim_and_gaze.cpp` (#13), 3 of 17;
  - `recorded_animation_event_decoder.cpp` (#14) and its legacy v1 format (#16),
    9 of 13 and 11 of 13;
  - `equipment.cpp` (#17), 2 of 3;
  - `device_control.cpp` (#18), 3 of 4.
- **The UI lane**, round 7: squad settings, sending Xbox Live messages, the
  multiple-choice dialog, variant parameter editing, clan and friends
  handlers.

## 2026-10-03: 4228 functions match

```
matched 4228 of 11321 game functions (368996 of 2785198 bytes, 13.25%)
```

**Lane N**, round 3: 10 new matches, none lost. They include player and
structure functions, and a UI function that matches now that its callee is
real. `matrix4x3_from_position_and_axes` now takes its arguments in the debug
build's order, which gives it retail's register convention.

## 2026-10-03: 4218 functions match

```
matched 4218 of 11321 game functions (367773 of 2785198 bytes, 13.20%)
```

**Lane L**, round 5: 28 new matches, none lost. It fixed the conventions of
the datum-array unlink helper (`0x13d830`) and of `0x12d520`, which also
matched about ten simulation view functions in lane D's area. A texture cache
update now gets its own `/Ob1` file, so retail's out-of-line calls to it
match, and there is more sound manager code.

## 2026-10-03: 4190 functions match; function discovery fixes

```
matched 4190 of 11321 game functions (363435 of 2785198 bytes, 13.05%)
```

Function discovery (`tools/functions.py`, `tools/inventory.py`) now handles:
- tail jumps to the next function;
- `int3` bytes inside a looping function's own instructions;
- guessed starts that land inside an instruction;
- callbacks passed as pushed immediates;
- code reached only by a jump past the next function's start;
- library signatures that matched small game functions by chance.

The inventory gained 146 rows, mostly library code that no row covered
before. In game code, 19 rows were added and 20 removed, and 3 functions now
match because their extents are right. The checker also tells apart overloads
with pointer and class parameters.

## 2026-10-03: 4185 functions match; past 13%

```
matched 4185 of 11317 game functions (363298 of 2783395 bytes, 13.05%)
```

**The UI lane**, round 6: 69 new matches, none lost.
`c_ui_screen::build` now has retail's register convention. The fix was
reading the pane array into a local as soon as the count is known. Ten screen
functions that call it match with it. Also new: list item handlers for the
pause, main menu, handicap, difficulty and team screens, the gamertag select
screen, and controller sign-in. The checker now tells overloaded constructors
apart by their parameter types.

## 2026-10-03: 4116 functions match

```
matched 4116 of 11317 game functions (357078 of 2783395 bytes, 12.83%)
```

**Lane A**, round 9: 34 new matches, none lost. They are script built-in
functions and the AI-script, flock and unit helpers behind them.

## 2026-10-03: 4082 functions match

```
matched 4082 of 11317 game functions (353593 of 2783395 bytes, 12.70%)
```

**Lane C**, round 7: 19 new matches, none lost. They are the animation
sampler dispatcher and its ten sub-dispatchers, plus animation graph lookups
that retail inlines. A sorted-array helper that retail passes everything on
the stack to now matches when it is built without link-time code generation.

## 2026-10-03: 4063 functions match

```
matched 4063 of 11317 game functions (351907 of 2783395 bytes, 12.64%)
```

**Lane D**, round 7: 16 new matches in the simulation world, view, players
and watcher, the network observer and network sessions; none lost.

## 2026-10-03: 4047 functions match; past 4000

```
matched 4047 of 11317 game functions (349798 of 2783395 bytes, 12.57%)
```

**The UI lane**, rounds 3 to 5: 233 new matches and none lost. They include
the text parser, the virtual keyboard, the online Y menu (friends, players and
recent players lists), the press-start and four-way sign-in screens, campaign
level select, playlists, the squad browser, clan and Live message screens, and
the screen, button, bitmap and model widget classes.

## 2026-10-03: 3814 functions match; past 12%

```
matched 3814 of 11317 game functions (335076 of 2783395 bytes, 12.04%)
```

**Lane H**, rounds 5 and 6 (`0x190000`): error dialogs, input and HUD code,
78 new matches and none lost. It found that some retail functions were built
without link-time code generation: building `player_slot_get` with `/GL-` in
its own file matched it and 13 of its callers.

## 2026-10-03: 3736 functions match; the backlog of lane rounds is merged

```
matched 3736 of 11317 game functions (325759 of 2783395 bytes, 11.70%)
```

116 new matches, none lost:
- **@Banshee64**: the updated `damage.cpp` (#8, #10), now calling the
  shared functions in place of its stubs;
- **lane C**, round 6: animation codecs, sampling and AI;
- **lane D**, round 6: simulation world, view players and the transport
  layer;
- **lane Q**, round 2 (`0x150000`): the object deletion callbacks and more;
- **lane A**, rounds 7 and 8: AI-script and script built-ins, flocks and unit
  helpers.

## 2026-10-03: 3620 functions match; damage and looping sounds

```
matched 3620 of 11317 game functions (310801 of 2783395 bytes, 11.17%)
```

113 new matches, none lost:
- **@Banshee64**: all of `damage.cpp` written (#8, #10; 9 match so far)
  and `looping_sounds.cpp` (#11; 24 of 44 match);
- **lane L**, round 3 (`0x120000`): physical memory, game state globals and
  the texture cache;
- **lane F**, round 4: sound records and effects, now built on
  @Banshee64's looping sound controller;
- **lane P**, round 2 (`0x130000`): string drawing, interpolators and lists;
- **lane T**, round 2 (`0x160000`).

## 2026-10-03: 3507 functions match; past 10%

```
matched 3507 of 11317 game functions (294394 of 2783395 bytes, 10.58%)
```

One batch merge of seven lane rounds, 103 new matches and none lost:
- **lane B**, round 6: actor slot-handler callbacks;
- **lane S**, round 2 (`0x100000`): weapons, devices, scenery and items;
- **lane R**, round 2 (`0x170000`): effects and particle systems;
- **lane N**, round 2 (`0x140000`);
- **lane O**, round 2 (`0x240000`);
- **lane M**, round 3 (`0x1a0000`);
- **lane J**, round 4: network code and five unit event handlers that
  match now that the shared `0xe6900` helper is on main.

## 2026-10-03: 3404 functions match; nearly 10%

```
matched 3404 of 11317 game functions (274476 of 2783395 bytes, 9.86%)
```

One batch merge of eight lane rounds, 343 new matches and none lost:
- **lane P**, round 1 (`0x130000`): sorting, string drawing and the tag
  function evaluator;
- **lane T**, round 1 (`0x160000`): first-person weapons;
- **lane A**, round 6: script built-ins and the shared `0xe6900` helper that
  68 callers use;
- **lane C**, round 5: animation graphs and AI;
- **lane Q**, round 1 (`0x150000`);
- **lane K**, round 2: impacts;
- **UI lane**, round 2: about 170 screens, lists and their destructors;
- **lane I**, round 3: props and command scripts.

The work now runs as three agents at a time instead of a dozen or more:
one merges, two decompile.

## 2026-10-03: 3061 functions match; past 3000

```
matched 3061 of 11317 game functions (247847 of 2783395 bytes, 8.90%)
```

- **lane S**, round 1 (`0x100000`): weapons, devices, scenery and items;
- **lane R**, round 1 (`0x170000`): effects, particle systems, contrails and
  decals;
- **lane L**, round 2: the async job queue's last pieces, physical memory and
  the texture cache;
- **lane M**, round 2: the friends list and online-task screens;
- **lane H**, round 4: game engine events, and stack conventions for two
  widely used helpers.

## 2026-10-03: 2883 functions match; past 8%

```
matched 2883 of 11317 game functions (229262 of 2783395 bytes, 8.24%)
```

- **lane O**, round 1 (`0x240000`): the CTF/assault game engine and HUD
  messages;
- **lane D**, round 5: mute lists, online presence, friends, messages and
  matchmaking;
- **lane N**, round 1 (`0x140000`): the font cache and players code;
- **lane J**, round 2: the network message handlers and gateway, and the
  sequence windows.

## 2026-10-03: 2765 functions match

```
matched 2765 of 11317 game functions (217777 of 2783395 bytes, 7.82%)
```

- **the UI lane**, round 1: 114 screen, list and widget functions, the window
  manager as one object, and a new marker form for a class's implicit,
  non-deleting destructor (see docs/DECOMPILING.md);
- **lane B**, round 5: `transform4x3f_apply_point`. Retail keeps its matrix
  argument on the stack because the body takes the parameter's address; that
  one finding matched it and five functions built on it;
- **lane C**, round 4: the physics library component functions other lanes were waiting
  on;
- **lane I**, round 2: command scripts and props.

## 2026-10-03: 2604 functions match

```
matched 2604 of 11317 game functions (205329 of 2783395 bytes, 7.38%)
```

- **lane J**, round 1 (`0x090000`): network links and streams, team
  balancing, game engine entity definitions and online session search;
- **lane H**, round 3: the level list functions, the player iterators and the
  rest of the Juggernaut engine;
- **lane A**, round 5: the AI-script index register (the cause was in the
  function's own body), more script evaluators and localized text lookups;
- **lane M**, round 1 (`0x1a0000`): the motion sensor and actor behaviour
  handlers.

Two source patterns that unlocked many functions this round, now in our
notes for every lane: a getter that returns `valid ? p : NULL` matches when
written as if/else with the caller assigning its result right after the
call, and a stack parameter among register parameters usually means its
address is taken somewhere in the body.

## 2026-10-03: 2423 functions match

```
matched 2423 of 11317 game functions (191340 of 2783395 bytes, 6.87%)
```

- **lane D**, round 4: the network session manager and voice chat. It also
  found the source of a dead stack store in retail's inlined `host_check` check:
  a `volatile` local on the non-host path. That one change matched the check
  and the session setters it is inlined into.
- **lane L**, round 1 (`0x120000`): the async job queue and worker thread,
  global preferences, font loading, cache files, the sound manager and the
  texture cache.

## 2026-10-03: 2283 functions match

```
matched 2283 of 11317 game functions (179180 of 2783395 bytes, 6.44%)
```

- **lane H**, round 2 (`0x190000`): the Juggernaut game engine, game engine
  events, voice DSP effects and HUD messaging;
- **lane C**, round 3: the animation graph, which the animation channels
  and AI were waiting on;
- **lane I**, round 1 (`0x250000`): props, AI slot handlers, command scripts
  and firing-position evaluators;
- **lane K**, round 1 (`0x220000`): impacts, the sound driver and timing.

## 2026-10-03: 2152 functions match; 6% of the game's code

```
matched 2152 of 11317 game functions (167081 of 2783395 bytes, 6.00%)
```

- **lane D**, round 3: `c_network_game_session` (about 110 methods), the network
  observer, connections and transport keys;
- **lane B**, round 4: actor code at `0x1f0000`, and a finding about the build.
  An internal function's register convention comes from its own body and its
  callees, not its callers. So a function whose body is right can still be
  waiting on a callee that takes an argument differently in retail;
- **lane A**, round 4: the WMA and PCM sound codecs and the sound-effects
  class, signed saved-game file tasks and more AI-script functions;
- **lane F**, round 3: the outside functions its sound-source callbacks need.

New lanes have started on regions nobody had touched (`0x250000`, `0x090000`,
`0x220000`, `0x120000`), and lanes E and G now continue as a single UI lane.

## 2026-10-03: 2049 functions match; past 2000

```
matched 2049 of 11317 game functions (157385 of 2783395 bytes, 5.65%)
matched 2050 of 17069 functions in scope (157397 of 3731252 bytes, 4.22%)
```

Six more lane stints landed:
- **lane B**, round 3: the outside functions its slot handlers call (character
  block getters, unit seats, node points, clumps);
- **lane C**, round 2: AI scratch buffers, physics and animation channels;
- **lane E**, round 2: list constructors, settings-edit lists and the widget
  base methods;
- **lane F**, round 2: sound decibel conversion and object queries;
- **lane G**, round 1 (`0x230000`): screen widgets, window manager channels and
  2D polygon clipping;
- **lane H**, round 1 (`0x190000`): local controllers, game-variant checks and
  data compression.

A lesson from this round: in an LTCG build, a function's argument registers
follow its callers. Many functions with correct bodies wait only for more of
their callers to be decompiled before they match.

## 2026-10-03: 1809 functions match; lanes go vertical

```
matched 1809 of 11317 game functions (142921 of 2783395 bytes, 5.13%)
matched 1809 of 17069 functions in scope (142921 of 3731252 bytes, 3.83%)
```

Most functions left in each lane's region call code outside it, which takes
its arguments in registers that a stub can't reproduce. So the lanes now
decompile those outside functions first, then their callers:
- **lane A**, round 3: 98 more, among them the AI-script and squad functions
  the script evaluators call, and `function_1dee50`;
- **lane D**, round 2: network configuration, `xuid_equal` and the online game
  invite.

Contributors can see who is working where in the pinned
[Active claims](https://github.com/kirklandsig/halo2-decompiled/issues/9)
issue.

## 2026-10-02: 1703 functions match; five region lanes merged

```
matched 1703 of 11317 game functions (131004 of 2783395 bytes, 4.71%)
matched 1703 of 17069 functions in scope (131004 of 3731252 bytes, 3.51%)
```

Five region lanes landed their stints:
- **lane A** (0x2A0000): 127 more of the script engine's built-in functions;
- **lane B** (0x1B0000): 20 more actor slot handlers;
- **lane D** (0x060000): 91 functions of the simulation world, online tasks and
  network sessions;
- **lane E** (0x2B0000–0x2CB8C0): 103 UI screen, list and widget methods, three
  game engines and the uncompressed animation codecs;
- **lane F** (0x180000): 51 functions for local player slots, player control,
  looping sounds, sound sources and the loop allocator.

Two more regular batches added game-speed, camera and quaternion code. The
checker now treats libcmt's `memmove` and `memcpy` as one function, since they
are the same code.

The README and the new [CONTRIBUTING.md](../CONTRIBUTING.md) explain how to
join in.

## 2026-10-02: 1292 functions match; AI code and nine more batches

```
matched 1292 of 11317 game functions (101876 of 2783395 bytes, 3.66%)
matched 1292 of 17069 functions in scope (101876 of 3731252 bytes, 2.73%)
```

- **Lane C** (0x1C0000–0x1CFFFF) finished its first stint: 64 AI and actor
  slot-handler functions, including `src/ai.cpp`. The link now reads its
  object list from a response file, since the command line had outgrown
  Windows' 32K limit.
- **Nine regular batches** landed: geometry and axis tables, input records,
  visibility tests and render state, handle tables, aim assist, transport
  addresses and more. Their duplicated constants, inline vector helpers and
  types now live in shared headers.

## 2026-10-02: 1183 functions match; joint behaviour and Bink playback

```
matched 1183 of 11317 game functions (89984 of 2783395 bytes, 3.23%)
matched 1183 of 17069 functions in scope (89984 of 3731252 bytes, 2.41%)
```

Two more files from @Banshee64 are merged: `ai_joint_behaviors.cpp` (actor joint
behaviour, whose seven callbacks are now wired into the slot-handler tables
with their retail `__stdcall` convention) and `movie_player.cpp` (Bink movie
playback and its memory callbacks).

The checker now handles identical functions that the linker folded into one
body: a call into one of them matches through any of their names.

## 2026-10-02: 1166 functions match; shared engine headers

```
matched 1166 of 11317 game functions (88136 of 2783395 bytes, 3.17%)
matched 1166 of 17069 functions in scope (88136 of 3731252 bytes, 2.36%)
```

Six more batches landed: text formatting, game-engine marker objects,
geometry helpers, random-number users and player state. Duplicated
declarations from those batches are now shared: one `c_game_engine` class
in `include/multiplayer_mode_classes.h`, common float helpers in `include/real_math_types.h`,
and the player-state and match-globals layouts in `include/globals.h`.

## 2026-10-02: 1125 functions match; independent region lanes

```
matched 1125 of 11317 game functions (83039 of 2783395 bytes, 2.98%)
matched 1125 of 17069 functions in scope (83039 of 3731252 bytes, 2.23%)
```

**Lanes.** Work now also runs in "lanes". A lane is an independent agent that
owns one address region and works through it on its own branch, like an
outside contributor. Two lanes finished their first stint:
- one decompiled 143 of the script engine's built-in function evaluators, each
  followed by its retail definition data;
- one decompiled 65 actor slot-handler (AI behaviour) callbacks, with their
  handler structs at retail addresses.

**Contributors.** @Banshee64's `network_address_checks.cpp` is merged, and more
files are in progress. Claimed address ranges are kept free of our
automated work.

## 2026-10-02: 913 functions match; network message codecs

```
matched 913 of 11317 game functions (67094 of 2783395 bytes, 2.41%)
matched 913 of 17069 functions in scope (67094 of 3731252 bytes, 1.80%)
```

**Network messages.** Each network message type has an encoder, a decoder and
a clear/compare callback. A registration function stores them in the
message-type table. The codecs, and the bit-stream module they write
through, are now decompiled, and most of them match byte for byte.

**The data arrays are complete.** All 18 core handle-pool routines match.

**More contributors.** @Banshee64 contributed `game_allegiances.cpp` and
`input_gamepads.cpp`. Work is coordinated by address range, so contributors don't
collide.

## 2026-10-02: 723 functions match; subsystem lifecycle callbacks

```
matched 723 of 11317 game functions (40978 of 2783395 bytes, 1.47%)
matched 723 of 17069 functions in scope (40978 of 3731252 bytes, 1.10%)
```

**Subsystem lifecycle.** The engine starts and stops its subsystems through a
table of 68 entries (`0x440DD8`). Each entry has up to nine callbacks:
initialize, dispose, per-map and per-BSP set-up and teardown, and change
notifications. 55 of 58 callbacks attempted so far match. They are named after
their subsystems: `players_allocate_state`, `decals_free_vertex_memory`,
`arena_initialize_for_new_map` and so on.

**Also matching:**
- the session-state manager;
- script value casts;
- `string_format_bounded`;
- color conversions;
- binary search and short sort;
- HUD helpers;
- model variant lookups;
- path-finding heap operations.

## 2026-10-02: 612 functions match; the core data arrays

```
matched 612 of 11317 game functions (34854 of 2783395 bytes, 1.25%)
matched 612 of 17069 functions in scope (34854 of 3731252 bytes, 0.93%)
```

**Data arrays.** The engine keeps most of its runtime state in handle-addressed
pools: players, objects, effects, AI and more. 16 of the 18 core routines now
match:
- create and dispose;
- allocating an element at the next free slot or a given one;
- deleting by handle;
- handle-to-pointer lookup;
- iteration.

`include/data_array.h` is the single type every subsystem now uses.

**Also matching:**
- the unit, item, weapon, projectile and device object types;
- the game-engine player entity and breakable-surface entity definitions;
- about 25 event-definition classes;
- surface descriptions;
- tag lookups.

**Contributions.** The tools now also run on Linux under Wine, thanks to a
pull request from @Banshee64.

## 2026-10-02: 442 functions match; more than 1% of the game's code

```
matched 442 of 11317 game functions (29446 of 2783395 bytes, 1.06%)
matched 442 of 17069 functions in scope (29446 of 3731252 bytes, 0.79%)
```

**Switch statements are whole functions now.** Function discovery used to
record each `switch` case label, and the jump tables themselves, as separate
functions. Now they belong to the function that owns them: 525 fragment rows
are gone, and 126 functions have their full extent. The game-function total
dropped from 11,802 to 11,317 for that reason, not because work was lost.

**Also matching:**
- the game-engine class;
- network session state classes;
- UI widgets;
- the vehicle and turret type classes;
- table-driven data readers;
- input mapping;
- and more.

**Next.** The engine's core data-array routines (handle-addressed pools that
nearly every subsystem uses) are decompiled and waiting to merge. They
unblock many callers whose calls into those routines could not match while
the routines were stubs.

## 2026-10-02: 354 functions match; object types as C++ classes

```
matched 354 of 11802 game functions (26036 of 2782989 bytes, 0.94%)
matched 354 of 17586 functions in scope (26036 of 3730854 bytes, 0.70%)
```

**Object types are a class hierarchy.** The vtables for vehicles, turrets and
related object types share most of their slots. Every slot that two or more
of these vtables share is now a method of one base class,
`c_object_type_definition`, in `include/simulation_objects.h`. Each type's
own overrides live in its derived class. The methods decompiled so far match
with the class written as plain C++.

**Also matching:**
- two interface vtables of 21 slots each, almost entirely;
- table-driven data readers;
- 256-bit bit-vector helpers;
- string and Unicode helpers, including variadic formatting functions.

**Build fixes.** Stand-ins now handle variadic functions. Stubs for code that
is not decompiled yet are built without function-level linking, so the
linker no longer folds identical ones into one address.

## 2026-10-02 (night): 271 functions match

```
matched 271 of 11802 game functions (22986 of 2782989 bytes, 0.83%)
matched 271 of 17586 functions in scope (22986 of 3730854 bytes, 0.62%)
```

**Tables lead to whole families of functions.** Retail's data holds tables of
function pointers: callback tables and C++ vtables. The functions one table
points at usually come from one source file and share one shape. A table at
`0x470828` led to 62 field-descriptor callbacks. All 62 now match, with the
table itself rebuilt entry for entry. A scanner now finds such tables. The
next batches are drawn from them: more vtables and callback tables.

**Also matching since 163:**
- input-device state;
- timed screen effects;
- Direct3D texture and palette set-up;
- a page heap that implements a library allocator;
- object iteration helpers;
- input mapping;
- more class hierarchies, with their deleting destructors.

## 2026-10-02 (later): 163 functions match; C++ destructors and library callers

`python tools/check.py` reports:

```
matched 163 of 11802 game functions (17564 of 2782989 bytes, 0.63%)
matched 163 of 17586 functions in scope (17564 of 3730854 bytes, 0.47%)
```

**What matches now:**
- Random numbers: the seed, and random vectors in a cone.
- Hash tables, bit vectors and integer log2.
- Network-message counters.
- An actor action-slot system.
- A handle table whose classes use virtual methods.

**What the build now handles:**
- **Functions that library code calls.** the physics library, the C runtime and the XDK
  libraries were not built with link-time code generation. Any game function
  they call keeps its standard calling convention. The build reads those
  callers from the inventory and models them. Three the physics library-called methods now
  match without any changes to their source.
- **Deleting destructors.** The destructor slot of a vtable holds a function
  the compiler generates: it calls the destructor, then `operator delete`.
  A `deleting` marker now ties that function to its class, so a class is
  written as Bungie wrote it, even when its destructor is implicit.
- **Data tables of function pointers.** These are written only where retail's
  data actually holds them, at their retail addresses. For example, the
  handler struct at `0x47d930` is reproduced field for field.

**What the build taught us:**
- VC7.1 fully unrolls `for (i = 0; i < 3; i++)` over a small body. Retail's
  3-iteration loops were written `do { ... } while (i < 3);`.

## 2026-10-02: 132 functions match; virtual methods supported

`python tools/check.py` reports:

```
matched 132 of 11802 game functions (14647 of 2782989 bytes, 0.53%)
matched 132 of 17586 functions in scope (14647 of 3730854 bytes, 0.39%)
```

**How the work is organised.** Parallel workers each take a batch of
neighbouring functions. A batch is usually one source file. Workers
send their work back in waves. Each wave is merged into `main`, and the
globals that several files share are unified in `include/globals.h`. Wave 2
and wave 3 together added 91 matches.

**What matches now:**
- Object list management and the object header table.
- Localized wide-string getters.
- Game state globals, and more of the AI and animation code.
- Several C++ classes, including a class that overrides two virtual methods of
  its interface.

**What the build taught us:**
- **Bit flags:** flag words are 1-bit bitfields tested with a `bool` cast
  (`TEST_FIELD_BIT` in `base_definitions.h`). That is the only form that compiles to
  retail's `shr reg, N; test reg, 1` sequence. It appears about 385 times in the
  game.
- **Virtual methods:** stand-ins now call methods by qualified name and
  copy-construct each class that has a vtable. A virtual method's address then
  escapes into the vtable, as in retail, and LTCG keeps its `thiscall`
  convention. Virtual methods are written as Bungie wrote them, with no
  workarounds.
- **Inlining across files:** LTCG inlines a small function into callers in
  other files unless that function's own file is built with `/Ob1`. Per-file
  flags therefore matter across files.
- **Caller-driven conventions:** some near-misses differ only in which
  registers carry their arguments. LTCG picks those registers from the
  callers, which are not decompiled yet. The checker re-tests every function
  on each build, so these can turn into matches later.
- **More code outside Bungie's:** a physics library collision query inlined into game
  code at `0x183910` was excluded from game code.

## 2026-10-02: decompilation has started: 41 functions match

`python tools/check.py` reports:

```
matched 41 of 11815 game functions (4923 of 2785826 bytes, 0.18%)
matched 41 of 17599 functions in scope (4923 of 3733691 bytes, 0.13%)
```

**What matches.** 41 retail functions rebuild byte for byte:
- File path helpers: `file_path_append_name`,
  `file_path_append_extension` and `file_path_string_cut_last_part`.
- Unicode classification and UTF-8 encoding.
- 3x3 and 4x3 matrix maths, including two hand-written assembly routines.
- AI firing-position evaluation and AI clumps.
- Recorded-animation playback readers.
- S3TC and texture helpers.
- The CRC functions and the game state allocator from the spike.

About 20 more are near-misses: the same length, but the register allocation or
operand order differs.

**Where Bungie's code ends.** Bungie's code ends at `0x2cb8c0`. Everything
above that in `.text` is Xbox SDK libraries and third-party code: the physics library, Bink,
the C runtime, voice, WMA, DSOUND and compiler-generated stubs. Applying that
boundary in `config/owners.json` cut the game-code total from 12,959 to 11,815
functions. Two regions that had been taken for game code turned out to be
Physics library physics code.

**What the build taught us:**
- Floating-point code needs `/arch:SSE` (some files need `/arch:SSE2`), because
  Bungie's build used SSE.
- Callbacks stored in tables are `__stdcall`.
- Some maths routines are hand-written inline assembly.
- Game code that calls Direct3D called the public D3D API. The SDK's
  `d3d8ltcg.lib` is linked, and LTCG inlines parts of it, as in retail.

**Tooling changes:**
- Per-file compiler flags now live in the source, in a `// @flags` comment.
- The build links the SDK libraries.
- The checker also verifies call targets. A call must reach the function with
  the same retail address or the same name.
- Stand-in callers are generated inside each source file's own translation
  unit.
- `tools/matching/permute.py` searches variants of a source function for near-misses.

**Next.** Fix the near-misses, then continue up from the leaf functions with
`tools/matching/ready.py`.

## 2026-10-01: project set-up: inventory, whole-game build, checker

The set-up is in place. `python tools/check.py` reports:

```
matched 8 of 12959 game functions (421 of 2891676 bytes, 0.01%)
matched 8 of 17599 functions in scope (421 of 3733691 bytes, 0.01%)
```

Eight functions are MATCH: `crc32_add_bytes`, `crc32_build_table`,
`game_state_reserve_block`, `distance3d`, `random_real_between` and three game state
initializers. `game_state_malloc_aligned` (`0x123d80`) is the one near-miss: a
single `lea` operand order.

**The inventory** (`config/functions.csv`) has 19,509 functions. By owner:

| Owner | Functions |
| --- | ---: |
| `game` | 12,959 |
| `eh` (MSVC exception-handling stubs) | 586 |
| `third:physics_library` | 1,034 |
| `third:bink` | 290 |
| `xdk:xonline` | 915 |
| `xdk:xvoice` | 816 |
| `xdk:wmadec` | 649 |
| `xdk:dsound` | 554 |
| `xdk:xnet` | 416 |
| `xdk:libcmt` | 394 |
| `xdk:xapi` | 270 |
| `xdk:d3d8` | 254 |
| `xdk:xapilib` | 219 |
| `xdk:libcpmt` | 93 |
| `xdk:d3dx` | 36 |
| `xdk:xonlines` | 23 |
| `xdk:rockall` | 1 |

Only `game` functions are ours to decompile. "In scope" is everything except
`eh`, the physics library and Bink (19,509 less 586, 1,034 and 290 is 17,599).

**What changed from the spike's tool.** `tools/check.py` replaces
`tools/matching/match.py`:
- Exact extents. Ours come from the linker map and retail's from the
  inventory. When the rest of our function is `0xCC` fill, retail's size is
  compared.
- Exact masks. The masked bytes are the base relocations plus the linker's
  `/MAPINFO:FIXUPS` relative fields, not guesses from values.
- Each masked field is validated against retail: an absolute field must hold a
  retail-image address, a relative field must leave the function, and every
  field must lie inside both extents. A field that points inside the function
  (a jump table entry, a self-call) must point at the same offset in retail.
- Status (`matched`, `near`, `todo`) is written back to
  `config/functions.csv`.

**What we found while building the inventory:**
- Discovery needed end clamping, and had to drop weak starts that land in the
  middle of an instruction.
- Library code is recognised by byte signature from the SDK's own `.lib`
  files (CRT, XAPI, DSOUND, XONLINE, XVOICE, XNET, D3DX) and by section (D3D8,
  XPP, Bink, WMA).
- Unnamed functions take the owner of their neighbours.
- The 586 MSVC exception-handling stubs are classed `eh`: they are
  compiler-generated, not work items, and the checker does not check them.
- A bug that let the checker accept a wrong address field (an absolute field
  was masked without checking that retail held an address there) was fixed
  before first use.

**What we found about `PRIVATE`.** Bungie's static functions can be
compiled with external linkage (the `PRIVATE` macro is empty). That did not
change `crc32_build_table`'s code, which still matches. So generated stand-in
callers in other files can reach static functions.

**Note.** The disassembler is `tools/disasm.py`, not `dis.py`: a `dis.py`
would shadow Python's standard-library `dis` module.

**Next.** Decompile from the leaf functions up, picking work with
`tools/matching/ready.py`.

## 2026-10-01: the spike's answer: the LTCG build can be matched

Eight retail functions now rebuild byte for byte, and a ninth is one
instruction short:

| Function | Retail | What it tests |
| --- | --- | --- |
| `crc32_add_bytes` | `0x163ba0` | a custom calling convention |
| `crc32_build_table` | `0x163c00` | a custom calling convention |
| `game_state_reserve_block` | `0x123d40` | an argument moved from the stack to `eax` |
| a game state initializer | `0x1edbc0` | `game_state_reserve_block` inlined into a caller optimized for speed |
| two game state initializers | `0x24c819`, `0x165cc3` | callers optimized for size, which call it out of line |
| `distance3d` | `0x3ea30` | x87 floating point and evaluation order (the body only) |
| `random_real_between` | `0x259d0` | LTCG deleting unused arguments (the body only) |
| `game_state_malloc_aligned` | `0x123d80` | one instruction short: `lea eax, [ebx + ecx]` against our `[ecx + ebx]` |

The game state functions and both CRC functions match together in one LTCG
image, with each source file built with its own flags. "The body only" means
the function matches when kept out of line. What keeps retail's copies of
these two out of line is not yet known.

**What the spike found about Bungie's build:**

- **Two kinds of code.** Most is optimized for speed (`/O2`): functions
  aligned to 16 bytes, no frame pointer. Some is optimized for size (`/O1`):
  functions packed without padding, `ebp` frames, `push 4; pop ecx`. LTCG
  keeps each source file's flags.
- **Inlining follows the flags.** `game_state_reserve_block` is inlined at about 51
  call sites, all in code optimized for speed. It is called at 7, all in code
  optimized for size. Our compiler makes the same choices from the same
  flags.
- **Some files need `/Ob1`.** With `/Ob2`, our compiler inlines
  `crc32_add_bytes` into `game_state_reserve_block`, which retail does not. With
  `crc.cpp` built `/Ob1`, everything matches. Which files differ like this
  is still to be mapped.
- **The source's shape matters, as in any matching decompilation.** Examples:
  - `short` loop counters.
  - The order of the terms in `distance3d`.
  - Checksumming a local copy rather than a parameter. Taking a parameter's
    address keeps it on the stack.
- **SSE.** Retail uses `movss`, `ucomiss`, `xorps` and `fcomi` in some float
  code. We have not reproduced that in a test yet.

**The tool.** `tools/matching/match.py` now takes several source files, each with its
own flags, and links them into one image. It masks only the bytes that the
test image relocates; before, it guessed from values.

**Next.** We will design the project set-up:
- the build, with per-file flags;
- a function inventory of the retail XBE;
- a way to tell each function's flags from its code;
- progress tracking.

## 2026-10-01: the first two functions match

**LTCG can be matched.** Two retail functions now rebuild byte for byte:

| Function | Retail address | Arguments in retail |
| --- | --- | --- |
| `crc32_add_bytes` | `0x163ba0` | buffer in `eax`, size in `edi`, CRC pointer on the stack (`ret 4`) |
| `crc32_build_table` | `0x163c00` | table in `edx` |

- **The source:** Halo CE's `crc.c` from the
  [punpckhdq/halo](https://github.com/punpckhdq/halo) decompilation (CC0),
  compiled as C++.
- **The toolchain:** XDK 5849's compiler, `/O2 /GL /Gr` (fastcall by default),
  linked with `/LTCG`.
- **The calling conventions:** the compiler chose the same custom ones as the
  retail build, from the source alone.
- **What "byte for byte" means here:** every instruction and every byte is
  equal, except the data addresses, which differ because the test image lays
  out its own data.
- **One source detail mattered:** the loop counters must be `short`, as in
  Halo CE. With `long` ones, the compiler unrolls the inner loop.

This answers the spike's main question for simple functions: the XDK 5849
compiler and these flags reproduce Bungie's LTCG output. The next tests use
harder cases: floating point, C++ member functions, and functions whose
callees were inlined.

Reproduce it with `tools/matching/match.py`; the command is at the top of
`spike/crc.cpp`.

## 2026-10-01: the target, the toolchain, and LTCG

**The target build.** The retail disc's `default.xbe`:

- SHA-256 `03215919bb7163259257d361f4c7bf802a7ab12aa85e2689436369b5c427935d`.
- Internal name `c:\halo2\bin\halo2ship.exe`, linked 2004-09-28.
- Title ID `4D530064`, all regions.
- `.text` is 0x367C4C bytes (3.4 MiB) at 0x12000.
- Linked libraries:
  - XAPILIB, XBOXKRNL, LIBCMT and LIBCPMT
  - DSOUND, XVOICE, VOICMAIL and XONLINES
  - D3D8LTCG and XGRAPHCL

  Every one is version 1.0.5849.
- Its own sections hold DSOUND, WMADEC, XONLINE, XNET, Bink, D3D and XPP.

**Earlier work.** We found no existing Halo 2 decompilation.

**LTCG.** The retail game code was compiled with link-time code generation:

- `tools/matching/ltcg_probe.py` finds 9,954 direct call targets in `.text`.
- 4,232 of them (42.5%) read `eax`, `ebx`, `esi` or `edi` at entry before
  writing them. MSVC's standard conventions never pass arguments in those
  registers.

Some examples:

| Function | Arguments |
| --- | --- |
| `0x128c0` | A pointer in `eax` |
| `0x14390` | Values in `edi` and `esi` |
| `0x16b10` | A pointer in `esi` |

That rules out the usual decompilation workflow, where each function is
compiled alone and compared with the original. Under LTCG the code is
generated for the whole program at once, when it is linked.

**The toolchain.** XDK 5849 ships its own compiler in `xbox\bin\vc71`:

- `cl` 13.10.3077 and `link` 7.10.3077 (Visual C++ .NET 2003).
- Both run natively on Windows 11.
- The SDK's `d3d8ltcg.lib` and `xgraphicsltcg.lib` are the LTCG forms of the
  libraries linked into the XBE.

**Next.** The feasibility spike asks whether XDK 5849's compiler, in LTCG
mode, can reproduce retail functions byte for byte.
