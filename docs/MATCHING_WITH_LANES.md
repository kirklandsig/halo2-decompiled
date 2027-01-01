# Matching near misses with an agent and parallel lanes

All game and physics library functions in this tree match. If you have a fork
with unfinished functions, this guide shows how to divide near misses among
agents, test variants and read the differences in the instruction listings.

First follow [Before you start](DECOMPILING.md#before-you-start). Even the
fast check needs the Xbox Development Kit (XDK) compiler and libraries.
Run the commands from the repository root. Replace `<va>` with the function's
retail address in hex.

The examples show what MSVC 7.1 (13.10.3077) did with this project's flags.
Use the function addresses to [find the source](READING_THE_SOURCE.md#where-to-start).

## The setup in one paragraph

One agent coordinates four to eight background agents, called lanes here.

Each lane gets a short list of functions and a theme. Lanes never edit the
repository or run git. They write complete variants of a source file in a
scratch folder, score them and report back. The coordinator merges the best
variant and runs `python tools/check.py --fast <va> [<va> ...]` with all the
`// @retail` addresses in the file. After verification the coordinator writes
a [score note](DECOMPILING.md#near-misses) for any function
still unmatched, commits and [finishes the draft pull request](START_HERE.md#4-finish-the-pull-request).

## Planning sessions: adapting the setup to each chunk of code

Before starting a library, subsystem or family of functions, the coordinator
reads the code and writes a plan that answers six questions.

1. **How is this code built, and how quickly can we score a variant reliably?**
   Check the file's `@flags`. With `/GL-`, the compiler emits machine code
   in the `.obj` file. You can compare the function in that file with retail,
   ignoring the address bytes the linker fills in. With `/GL`, the default,
   the linker generates the code. Use
   [the fast check](DECOMPILING.md#the-fast-check) to link a smaller program
   containing the function and its dependencies. Time a few variants before
   choosing how many to try in one batch.
2. **Does the quicker check agree with the full check?** Before starting
   any lane, try both checks on a dozen matched functions and a handful of
   unmatched ones. Both must report the same matches and the same difference
   scores. If they disagree, fix the quicker check or use the full one.
3. **Which other functions must we check?** Check every other `@retail`
   marker in the file. With `/GL`, the linker can change functions in other
   files too. Before editing, run `python tools/check.py` without addresses
   and copy `build/report.json` to `build/before.json`. After editing,
   [compare the full reports](#game-functions).
4. **Which functions belong together?** Group by cause, not by score. Find
   the first difference in each unmatched function's listing and sort by cause,
   such as a wrong callee-saved register, wrong scratch register, wrong stack
   slot, operand order, block order, or an expression the compiler folded.
   Functions with the same cause go to the same lane, because one fix usually
   moves all of them (the four-byte key read below fixed four functions at
   once).
5. **What does each lane get?** A list of functions, a theme (fresh rewrite
   from the retail listing; one shared problem as a compiler lab; a sweep of
   one technique over many functions; finishing near misses), the dead ends
   already known for each function, and a time limit. Themed lanes found the
   matches; lanes told only "try again" found almost nothing.
6. **Which files are others working on?** Check the open pull requests
   and leave those files alone. Before starting the lanes,
   [open a draft pull request](../CONTRIBUTING.md#say-what-you-are-working-on)
   naming the files you intend to change.

Plan one round per theme. Start a second round only if a lane has found
a new way to organize the code.

Two habits make the planning sessions pay off:

- **Keep a shared guide.** Before starting the lanes, write down the rules,
  commands and techniques to try. Give an example function for each technique.
  Each lane reads the guide first. Add new findings before the next round.
- **Revisit dead ends when a new technique appears.** Binding a reference
  to a local can stop the compiler from folding its value back into an
  expression. With this technique, new lanes matched two functions that
  earlier lanes had given up on.

## Scoring

The lanes use three measures. Lower is better. `tools/check.py` gives the
first as `score`. The other two need a separate comparison of the listings.

- `lock` is the project's [difference score](DECOMPILING.md#the-score).
  The checker compares instructions in order, so an early insertion can put
  the rest of the listing out of step. A better rewrite can score worse.
- `dist` measures how many edits it takes to align the two listings.
- `sem` counts the instructions each side has in excess of the other,
  ignoring their order and register choices. Repeated instructions count.

Use `sem` and `dist` to choose variants, then compare their `lock` scores.
Run the fast check on the function and the file's other markers. Confirm
the result with `python tools/check.py <va> [<va> ...]` before keeping it.

Keep a shared record of variants and scores keyed by a hash of the source.
Check it before compiling a variant. The [h2m workbench](DECOMPILING.md#an-outside-tool-the-h2m-workbench)
can score whole files in a scratch folder and keep this record.

## The loop for one function

1. Run `python tools/disasm.py <va>` for the retail listing and
   `python tools/check.py --fast <va>` for the comparison. A `DIFF` line
   gives the offset of the first difference. Which instructions are missing
   from your build? What source would make the compiler emit them?
2. Write a script that varies a few independent choices, such as which reads
   become locals, where to declare them and which helper to use. Write one
   complete source file for each combination. Together these form a family.
3. Score the family in one batch. Read the best variant's listing, not only
   its number.
4. Stop after about 30 minutes without movement and report what did not work,
   one line per idea, so nobody repeats it.

When small edits stop helping a large function, find a matched function
with the same opening or shape in the retail listing. Rewrite the body
using the same constructors, member helpers and declaration order.

## Real source or a score steer?

A form is kept only if all of these hold:

- A person would write it: an accessor, a setter, a constructor, a helper that
  takes a member by reference, a block scope, a base class.
- It removes a difference; it does not move one somewhere else.
- No other marker of the file gets worse.
- A one-use local or a reference local is kept only with a byte match.
- A change that does not match is submitted only when the score drops by 8 or
  more.

Run `python tools/matching/steer_lint.py --base upstream/main` for a first
review. Replace `upstream/main` with your base branch if it has another name.
By default it checks the `.cpp` files under `src/` that `git diff` lists as
added or changed since the branches split.
In marked functions it looks for orders, moved and one-use locals, written-out
helpers, `volatile`, dead stores, unused locals and identical arms, giving
each group of changed lines a verdict and each function its worst verdict.
Changes outside those functions get one verdict per file.

- `content` allows a score gain of 8 or more.
- `control: check the listing` means a new `if` with no new call, such as an
  early return or a skipped store, needs a corresponding test in retail's
  listing.
- `match only` requires a byte match. This includes `volatile` on a parameter,
  a local or data reached through a pointer. Keep a comment saying why.
- `banned` means never keep the change. One example is `volatile` on a global.

The tool exits 0 only when every verdict is `content`. Read the diff and
the listing too. The tool can miss a wrapper that changes a function's
signature or a second copy of a helper written out inline.

## What the compiler was seen to do

### A reference can keep a local from being folded away

Binding a reference or pointer to a local can stop the compiler from
substituting the local's value back into the expressions that use it.

- **Keeping two sub-expressions apart.** Retail built a four-byte key as
  `shl edx, 0x10; shl edi, 8; add eax, edx; lea edx, [eax + edi]`; every
  single-expression spelling folded into a nested shift chain one byte shorter,
  which shifted the jump tables. Matched in `0x2ff210` and `0x2ff570`:

  ```cpp
  long &sum = offset;
  sum = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1) << 16;
  sum += PHYSLIB_LEAF_READ_TWO_BYTES(p + 3);
  ```

- **Choosing the destination of an SSE operation.** Intrinsic operands are
  evaluated right to left and named locals fold back, so `and(sum, mask)`
  hoists the mask load and `and(mask, sum)` makes the mask the destination.
  Matched in `0x306b90`:

  ```cpp
  __m128 signs = _mm_add_ps(axis_direction, _mm_mul_ps(physlib_box_face_broadcast_side(side_value), nudge));
  __m128 &signs_ref = signs;
  signs_ref = _mm_and_ps(signs_ref, *(__m128 const *)g_physlib_vector_sign_mask);
  ```

- **Keeping a pointer chain in one register** (the lookup of `owner` and
  `held->island` in eax at `0x316110`), and **keeping a register busy** past a value's last use so
  the next value is allocated elsewhere (`0x319230`).
- **Stopping two inlined lookups from merging** (game function `0xe8c10`).

It does not stop strength reduction of a loop counter (`0x2fe550`).

### Callee-saved registers follow weighted use counts

To estimate a value's priority, count each use with a weight of 2 raised to
the loop depth of its block, as measured in the compiler back end. Divide
the total by the number of basic blocks the value spans. The compiler assigns
esi, edi, ebx and ebp in that order. The order of the pushes does not tell
you which value got priority. Two consequences follow.

- A redundant loop guard written `if (0 < n) { for (...) }` (for a
  down-counting loop, `if (0 <= n - 1)`) emits no code but changes the
  assignment. `0x2e5590` matched on that alone. The spelling matters: `n > 0`
  adds code.
- When two values fight for a register, give the rival one fewer use. In
  `0x2fb150` a list pointer with six uses took ebx from a parameter; stepping
  the count through the original pointer (five uses of the local) gave it
  back.

### Scratch registers rotate

eax, ecx, edx are handed out in turn, skipping busy ones; a fixed-register need
(ecx for a receiver) does not advance the turn. A trivial accessor or setter
shifts the rotation without emitting code. `0x3173f0` matched when the
collision input was read through `world->get_collision_input()` and the
listener set through `world->dispatcher->set_body_pair_listener(this)`.
Either change alone left a difference.

### XMM registers

The lowest free register is taken, the right operand first. A named copy
changes nothing, but `_mm_set_ss(constant)` named as a local is a real
operation, and its declaration order sets the registers (`0x306b90`,
`0x306d00`: zero first, then the tiny value).

### Stack layout

In these examples, four-byte cells sit at the bottom and aggregates above
them. The compiler packs objects in increasing size order. Frames up to
`0x80` bytes keep the order in which slots were created. Larger frames put
the slots with the most references per byte lowest. See the
[frame slot rules](C2_ORDER_RULES.md#3-frame-slots).

Reordering uninitialized declarations alone leaves the slots in place.
The following changes can move them.

- Locals in separate `{}` blocks can share or separate slots. At `0x306580`,
  each of three blocks has its own `edge_separation` and `inverse_lengths`.
- A one-byte struct result read through an inline member (`found.is_set()`
  at `0x307c40`) is laid out as an aggregate. Reading the field directly
  puts a one-byte scalar at the bottom and shifts every four-byte slot.
- Spills reuse dead parameters' argument homes first.

### Shapes that point at their source

| Retail shows | The source had |
| --- | --- |
| A member's address formed, then read through (`add reg, N; mov reg, [reg]`) | That member passed by reference to an inline helper (`0x2e3370`, `0x2daae0`) |
| `dec dword ptr [reg + N]` in place | `long &size = points.size; --size;` (`0x31bc90`) |
| `fdivr [1.0]; fmulp` | A named reciprocal: `float const inverse = 1.0f / sqrt(x)` |
| The shared loop step right after the first branch | The step written in each branch; the compiler merges into the first copy (`0x3072f0`) |
| A fresh `xor reg, reg` on a failure path, result pointer in eax | An inline member returning a literal, in a function that returns the pointer it was given (`0x307f90`) |
| A member address in the wrong register and stores in the wrong order | The member is really a base class: pass `this` (`0x3173f0`) |
| Several values loaded before a sum that ours folds | A constructor taking them as parameters; parameter order matters (`0x30e720`) |
| `sub reg, K; mov reg, [reg + N]` unfolded | A pointer local stepped back in place inside a helper (`0x30e720`) |
| `mov eax, [mem]; cmp eax, ecx` where ours has `cmp [mem], eax` | The bound read through an accessor (`0x2fb150`) |
| A call and its EH state that ours lacks | An empty destructor defined in the same file is dropped; define it in another file (`0x30e720`) |

### Things that did not work

- The [permuter](DECOMPILING.md#near-functions-the-permuter) rarely helped
  with these functions.
- Reordering statements did not fix these register differences. The use
  counts and scratch-register rotation mattered here. When priorities tie,
  the order of definitions can decide which value gets a register first.
- Duplicate `if` guards (only loop guards move registers).
- Compiler flags for the folding cases: `/G5`, `/G6`, `/G7`, `/O1`, `/Oa`,
  `/Ow` all fold the same way.

## Game functions

Use the fast check while trying variants. Before proposing a change, run
`python tools/check.py` without addresses to refresh the whole report.
A check with addresses updates only those entries. Compare the new report
with the copy saved before editing:

```
python tools/check.py --compare-reports build/before.json build/report.json
```

Look for `Lost matches: 0`. Read the changes by address too. The target
must improve and every other score must stay the same.

At `0xe8c10`, binding `pool` to the local `objects` kept the two inlined
lookups separate. The function matched and every other score stayed the same.

## Limits

- These are observations from about fifty functions. A rule that held ten
  times can still fail on the eleventh; check it against the listing.
- A helper can compile differently in different callers. Check where it
  was inlined if changes to the helper alone stop improving the score.
