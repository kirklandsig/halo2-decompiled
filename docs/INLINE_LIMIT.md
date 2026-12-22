# When the linker expands a call, and what `inline` changes at the call

These are measurements of the project's compiler (VC 7.1, c2 13.10.3077) and of retail's listing, made on
2026-12-22. "Inferred" marks what was not measured. They are observations, not documentation: a counter-example is
welcome. Addresses are offsets into c2.dll.

Builds: main r1606 with a stand-in for the SDK's libraries, so the counts are ours and not those of `tools/check.py`
on a machine with the real SDK. The tables behind this page are on the branch `inline-limit-data` of
andrewnakas/halo2-decompiled.

## In short

- Retail's calls and expansions fit an inlining limit of **64**, which is the compiler's own default for a program of
  this size. `tools/build.py` sets `INLINE_THRESHOLD = 81`, which gives **71**.
- A callee whose final cost is 64 to 70 is therefore expanded in our build and called in retail. About 150 of the
  `inline_depth` and `noinline` workarounds in `src/` exist only because of that.
- Switching today would lose 164 matches, because helpers written for this project were shaped at 71. With 64 files
  edited, 35 stay lost. The switch alone brings no open function much closer.
- So this page is mainly for diagnosis: when a call and an expansion disagree and the final cost is 64 to 70, the
  limit is the reason, not the source.

## 1. The cost of a call

c2 expands a callee when its final cost is below the limit (0x8d354). The same test serves plain, `inline`, static,
in-class and template functions. Only `__forceinline` skips it.

- **Cost** = bytes of the callee's final out-of-line code, less 4 for each SSE or x87 instruction, less 1, less 2 for
  each argument (5 for a constant or an address), less 10 when it has no branch and no call, plus a part for its
  largest small loop (bytes times the loop's share of the statements).
- **Final cost** = cost x (1/f + 6) / 7 at a site of frequency f up to 1, and cost x (1/f + 2) / 3 above.
- Named locals, casts, blocks, `if` against `?:` and accessors do not change the cost. So a callee that matches byte
  for byte has retail's cost, except for the loop part.
- **Frequency:** code after a `for` loop counts five times, after a `while` or `do` loop once. The body of a `for`
  counts 5, of a `while` 9, of a `do` 10. A test the compiler folds away still halves it.

## 2. The limit

- 0x8620 sets the limit to 74 unless `/d2inlT` has set it.
- 0xc9b9 to 0xca70 and 0xd526e to 0xd52e8 add up the size of the program once per link and move the limit: from +15
  for a small one to -10 above 2,500,000 size words.
- Our link sums to 6,821,782, about 2,950,000 of them without the ballast. Retail's program is larger than ours, so it
  is in the same step: 74 - 10 = 64.

To see what retail does, we removed all 454 `inline_depth` and `auto_inline` lines and all 232 `noinline` from the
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

The decision turns between 63 and 64. From 64 to 70, where a limit of 71 expands everything, retail calls 254 of 301.

**Checks that do not use the table:**
- `0x66050`, `0x73530`, `0x741f0`, `0x90880` and `0x6dcc0` hold an `inline_depth(0)` pair around a call of `0x192e60`.
  At 64 all five match without it. Four need no other edit; `0x90880` also needs `0x1931a0`'s parameters as
  (description, count).
- `0x14f820` matches at 64 with `0xccd20` in an ordinary file. At 71 it needs a file of its own with `/Ob1`.
- Nine real functions are called by open functions at a final cost of 64 to 70. Retail calls eight of them.
- Our matches of `0x260670` and `0xcd7b0` need `while` loops at 71, to keep the frequency of the code after them low.
  At 64 both match with plain `for` loops instead (reduced image only).

**What does not fit.** 117 sites of matched callers disagree with 64. 27 of them exist only in the image without the
workarounds. 79 fit a known rule (loop kind, a folded test, `/O1` or `/Ob1` files), of which 4 were tested. 11 have
no explanation; all 11 are calls below 64, so they do not fit 71 either.

## 3. What a switch would cost

| Build of r1606 | Limit | Matched | Lost |
| --- | --- | --- | --- |
| as it is | 71 | 12,681 | |
| `INLINE_THRESHOLD = 74` | 64 | 12,517 | 164 |
| the same with 64 files edited | 64 | 12,649 | 35 |

- 105 of the 164 have a helper that retail does not have as a function and that costs 64 to 70 at the site. Seven have
  `0x7af40`, sixteen another real function that is 1 to 6 too dear as written.
- The 64 files include 36 helpers marked `__forceinline`. That is a diagnostic which shows where the helper is too
  dear, not a proposal.
- Two repairs with a reason of their own: `0x7af40` with `case NONE:` and `case k_ipv4_address_length:` as two cases
  has the same bytes and costs 63 instead of 65. The online task lookup through the shared `datum_get_inlined`, which
  takes the pool as a parameter, costs 51 instead of 61.
- Our nearest forms of `0x156090`, `0x1e55d0` and `0x47930` are further away at 64. Nobody has looked for their
  spelling there yet.

The choice is the maintainers': keep 71 and accept a workaround where the final cost is 64 to 70, now with the reason
known, or move to 64 and repair the helpers.

## 4. A called `inline` function costs its caller the scratch registers

c2 records which registers each function writes when it emits it (0xb61d6), and callers of that function rely on the
record. It makes no record for a function the linker may take from another object (0xb6205), which is what an `inline`
function is. Callers of an `inline` function that was not expanded treat EAX, ECX, EDX and all XMM registers as lost.

So retail's call sites show how a callee was declared:
- A caller keeps a value in EDX, ECX or an XMM register across the call: the callee was **not** `inline`.
- A caller reloads such a register, or avoids it, although the callee never writes it: the callee was probably
  `inline`.

`0x22c0d0` is an example: it reloads EDX after `0x22c330`, which never writes EDX. With `0x22c330` as an `inline`
member it matches (80 without).

Over the whole listing, 226 functions are shown to be ordinary this way, 13 of main's `inline` marks are confirmed and
none is contradicted. Havok's functions are compiled without link-time code generation and have no record.

## 5. What makes the numbers of temporaries grow

Several last rows (operand order of an address sum or of a product) depend on the number of a temporary passing 0x400
or 0x800. The numbers grow with each operation of the body and of everything expanded in it.

- The same lookup written again at each use adds about 7 each time. The compiler folds it, and the code usually stays
  the same.
- Calling the real function where retail expands it adds its operations.
- Naming a value adds no operation, because the load's temporary becomes the symbol. But named symbols take numbers
  in groups of 32, so enough new names tip a group.

Which of the two helps depends on the function, so measure both. `0xcd7b0` went from 5 to 0 with its lookups written
at each use, as in the functions around it; naming values there moved nothing. `0xdc5c0` went from 1 to 0 with 83 more
symbols, about 40 of them named values; writing its lookups again changed the code.
