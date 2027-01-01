# When the linker expands a call, and what `inline` changes at the call

These are measurements of the project's compiler (VC 7.1, c2 13.10.3077) and of retail's listing, made on
2026-12-22. These are observations of compiler behavior. Counter-examples are welcome.
Addresses of compiler routines are offsets into `c2.dll`. Game functions use their retail virtual addresses.

Builds: main r1606 with a stand-in for the SDK's libraries, so the counts are ours and not those of `tools/check.py`
on a machine with the real SDK. The tables behind this page are on the branch `inline-limit-data` of
andrewnakas/halo2-decompiled.

## In short

- Retail's calls and expansions fit an inlining limit of **64**, which is the compiler's own default for a program of
  this size. `tools/build.py` sets `INLINE_THRESHOLD = 81`, which gives **71**.
- At a final cost of 64 to 70, our build normally expands the call. Retail keeps the call at 254 of the 301 sites
  measured. The difference accounts for about 150 `inline_depth` and `noinline` workarounds in `src/`.
- Lowering the limit from 71 to 64 in the measured build loses 164 matches. Many helpers in this project depend
  on a limit of 71. After edits to 64 files, 35 of the original matches are still lost.
- When our build expands a call that retail keeps, check the limit first if the final cost is 64 to 70.

## 1. The cost of a call

A final cost below the limit passes c2's cost test (0x8d354). The same test serves plain, `inline`, static,
in-class and template functions. Only `__forceinline` skips it.

- **Cost** = bytes of the callee's final out-of-line code, less 4 for each SSE or x87 instruction, less 1, less 2 for
  each argument (5 for a constant or an address), less 10 when it has no branch and no call, plus a part for its
  largest small loop (bytes times the loop's share of the statements).
- **Final cost** = cost x (1/f + 6) / 7 at a site of frequency f up to 1, and cost x (1/f + 2) / 3 above.
- Named locals, casts, blocks, `if` against `?:` and accessors have no cost of their own. For a byte-matched callee,
  the cost can still differ with the arguments and the loop part.
- **Frequency:** code after a `for` loop counts five times, after a `while` or `do` loop once. The body of a `for`
  counts 5, of a `while` 9, of a `do` 10. A test the compiler folds away still halves it.

## 2. The limit

- 0x8620 sets the limit to 74 unless `/d2inlT` has set it.
- 0xc9b9 to 0xca70 and 0xd526e to 0xd52e8 add up the size of the program once per link and move the limit: from +15
  for a small one to -10 above 2,500,000 size words.
- Our link sums to 6,821,782, about 2,950,000 of them without the ballast. Retail's program is larger than ours, so it
  is in the same step: 74 - 10 = 64.

To see what retail does, we removed all 454 `inline_depth` and `auto_inline` lines and all `noinline` annotations from the
sources and listed every site whose callee has a copy of its own in retail and whose caller matches on main:

| Final cost | Called in retail | Expanded in retail |
| --- | --- | --- |
| up to 49 | 23 | 749 |
| 50 to 59 | 24 | 177 |
| 60 to 61 | 14 | 21 |
| 62 to 63 | 9 | 27 |
| **64** | **41** | **7** |
| 65 to 67 | 109 | 17 |
| 68 to 70 | 104 | 23 |
| 71 to 74 | 182 | 20 |
| 75 to 79 | 263 | 19 |

The balance shifts from mostly expansions to mostly calls between 63 and 64.
At costs of 64 to 70, all 301 sites pass the cost test at 71. Retail keeps 254 calls and expands 47.

**Checks that do not use the table:**
- In r1606, `0x66050`, `0x73530`, `0x741f0`, `0x90880` and `0x6dcc0` disable inlining around a call to
  `0x192e60` (`matchmaking_hopper_get`). At 64 all five match without the `inline_depth` pragmas.
  Four need no other edit. In that experiment `0x90880` also needs the arguments to `0x1931a0` in the
  order `(description, count)`. In the current source, `session_search_get_lowest_level` takes the hopper
  first and passes it second to `0x1931a0` (`matchmaking_hopper_lowest_matched_level`).
- At 64, `0x14f820` matches with its callee `0xccd20` in an ordinary file. At 71 the callee needs
  its own file with `/Ob1` (`src/weapons/unit_carried_item_removal.cpp`).
- In the measured build, nine callees of functions that differed from retail cost 64 to 70. Retail calls eight of them.
- Our matches of `0x260670` and `0xcd7b0` need `while` loops at 71, to keep the frequency of the code after them low.
  At 64 both match with plain `for` loops instead (reduced image only).

**What does not fit.** 117 sites of matched callers disagree with 64. 27 of them exist only in the image without the
workarounds. 79 fit a known rule (loop kind, a folded test, `/O1` or `/Ob1` files), of which 4 were tested. 11 have
no explanation; all 11 are calls below 64, so they do not fit 71 either.

## 3. What a switch would cost

| Build of r1606 | Limit | Matched | Lost |
| --- | --- | --- | --- |
| r1606 baseline | 71 | 12,681 | |
| `INLINE_THRESHOLD = 74` | 64 | 12,517 | 164 |
| the same with 64 files edited | 64 | 12,649 | 35 |

- Of the 164 lost matches, 105 use a helper that costs 64 to 70 at the call site and has no separate function
  in retail. Seven use `0x7af40`. Another sixteen use a function present in retail whose cost needs to fall
  by 1 to 6 for c2 to expand it.
- The 64 edited files include 36 helpers marked `__forceinline` to test whether their cost prevents expansion.
  The experiment does not recommend keeping those annotations.
- Two repairs with a reason of their own: `0x7af40` with `case NONE:` and `case k_ipv4_address_length:` as two cases
  has the same bytes and costs 63 instead of 65. The online task lookup through the shared `datum_get_inlined`, which
  takes the pool as a parameter, costs 51 instead of 61.

## 4. A called `inline` function costs its caller the scratch registers

c2 records which registers each function writes when it emits it (0xb61d6), and callers of that function rely on the
record. It makes no record for a function the linker may take from another object (0xb6205), which is what an `inline`
function is. Callers of an `inline` function that was not expanded treat EAX, ECX, EDX and all XMM registers as lost.

For callees built with LTCG, retail's call sites give clues to the declaration:
- A caller keeps a value in EDX, ECX or an XMM register across the call: the callee was **not** `inline`.
- A caller reloads such a register, or avoids it, although the callee never writes it: the callee was probably
  `inline`.

In `src/physics/physlib_fixed_memory.cpp`, `0x22c0d0` (`allocate_aligned`) reloads EDX after calling `0x22c330`
(`physlib_fixed_memory_place_block`), which never writes EDX. The caller matches when the member is `inline`.
Without `inline`, the caller's difference score is 80.

Across the listing, this test identifies 226 functions as non-`inline`. It supports 13 `inline` declarations
on main and contradicts none. The physics library is compiled without link-time code generation (`/GL-`), so its
functions have no register record. The allocator above is compiled with `/GL`.

## 5. What makes the numbers of temporaries grow

Some of the last differences in the listings are in the order of operands in an address sum or a product.
That order can change when the compiler's ID for a temporary crosses 0x400 or 0x800. Each operation in the
function, including operations from calls expanded into it, advances the numbering.

- The same lookup written again at each use adds about 7 each time. The compiler folds it, and the code usually stays
  the same.
- Calling the real function adds its operations when the compiler expands the call.
- Naming a value adds no operation, because the load's temporary becomes the symbol. But named symbols take numbers
  in groups of 32, so enough new names tip a group.

Try both repeating lookups and naming their results. Measure the difference score each time.

- At `0xcd7b0`, repeating the lookups at each use, as neighboring functions do, brings the score from 5 to 0.
  Naming values has no effect.
- At `0xdc5c0`, adding 83 symbols, about 40 of them named values, brings the score from 1 to 0.
  Repeating the lookups changes the generated code.
