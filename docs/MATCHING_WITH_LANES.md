# Matching near misses with an agent and parallel lanes

This guide supplements [DECOMPILING.md](DECOMPILING.md). It explains how to
divide up near misses, test variants and recognise compiler behaviour from
the differences in the listings.

The examples come from the matches of the physics library on 2026-11-16 (#1204
to #1228). The compiler rules come from measurements on MSVC 7.1 (13.10.3077)
with this project's flags. The function addresses let you check the examples.

## The setup in one paragraph

One Claude Code session coordinates four to eight background subagents,
called lanes here. The runs for the physics library used Claude Fable 5.2 or,
when unavailable, Claude Opus 5.5, both with default settings.

Each lane gets a short list of functions and a theme. Lanes never edit the
repository or run git. They write complete variants of a source file in a
scratch folder, score them and report back. The coordinator merges the best
variant and runs `python tools/check.py --fast <va> [<va> ...]` with all the
`// @retail` addresses in the file. After verification the coordinator writes
the score note, commits and opens the pull request.

## Planning sessions: adapting the setup to each chunk of code

Before starting a library, subsystem or family of functions, the coordinator
plans how the lanes will work. In Fable 5.2's plan mode the model may only
read until it returns a written plan. The plan answers six questions.

1. **How is this code built, and how quickly can we score a variant reliably?**
   Check the file's `@flags`. The physics library uses `/GL-`, so the compiler
   emits the machine code in the `.obj` file. Read the function from that COFF
   object and compare it with retail, ignoring the address bytes the linker
   fills in. This takes about two seconds per variant. Most game files use
   `/GL`, which leaves code generation to the linker.
   `python tools/check.py --fast <va>` links a smaller program containing the
   function and its dependencies. This takes 10 to 40 seconds per variant.
   The time per variant sets the batch size, about 200 for the physics library
   and 8 to 12 for game code.
2. **Does the cheap score agree with the project's check?** Calibrate before
   any lane starts: score a dozen functions that are already matched (they must
   come out matched) and a handful of unmatched ones (the number must equal
   what `tools/check.py` prints). A backend that disagrees is fixed or dropped
   in the planning session, not discovered by a lane three hours in.
3. **Which other functions must we check?** For the physics library, check every
   other marked function in the file. For game code, the linker can change
   functions in other files too. Save the full check's `build/report.json`
   before editing. Run the full check again after editing and compare the two
   reports by address. The target must improve, every previous match must hold
   and every other score must stay the same.
4. **Which functions, and grouped by what?** Not by score. The session reads
   the first divergence of each open function and sorts them by cause: wrong
   callee-saved register, wrong scratch register, wrong stack slot, operand
   order, block order, an expression the compiler folded. Functions with the
   same cause go to the same lane, because one fix usually moves all of them
   (the four-byte key read below fixed four functions at once).
5. **What does each lane get?** A list of functions, a theme (fresh rewrite
   from the retail listing; one shared problem as a compiler lab; a sweep of
   one technique over many functions; finishing near misses), the dead ends
   already known for each function, and a time box. Themed lanes found the
   matches. Lanes told only "try again" found almost nothing.
6. **Which functions are others working on?** Check the open pull requests
   and exclude those functions before starting any lane. The runs for the
   physics library also checked the issue where contributors claimed
   unfinished functions.

The plan also fixes the stop rule (one round per theme; a second round only
where a lane reports a new structural lead) so the work ends instead of
grinding.

Two habits make the planning sessions pay off:

- **The lane guide is the memory.** Every lane begins by reading one file that
  holds the hard rules, the command lines, and every technique found so far
  with the function that proved it. When a lane reports a new rule, the
  coordinator adds it to the guide before starting the next lane. Seven of the
  later matches came from a rule that an earlier lane had found the same
  evening on a different function.
- **Revisit dead ends when a new technique appears.** Binding a reference
  to a local can stop the compiler from folding its value back into an
  expression. With this technique, new lanes matched two functions that
  earlier lanes had given up on.

## Scoring

The lanes use three measures. Lower is better.

- `lock` is the project's difference score. For a listing it counts the `!!`
  lines and adds the absolute difference in length in bytes. If the bytes
  match but address targets differ, each differing field costs one point.
  The checker compares instructions in order, so an early insertion can put
  the rest of the listing out of step. A correct rewrite can score 250 where
  a wrong body scores 240.
- `dist` measures how many edits it takes to align the two listings.
- `sem` counts the instructions each side has in excess of the other,
  ignoring their order and register choices. Repeated instructions count.

Use `sem` and `dist` to choose variants, then compare their `lock` scores.
Run the fast check on the function and the file's other markers. Confirm
the result with `python tools/check.py <va> [<va> ...]` before keeping it.

Several earlier attempts looked worse by `lock` alone. At `0x2fb150` the
clean rewrite scored 257 against the old body's 243, but two more changes
brought it down to 22.

Every scored variant goes into a small database keyed by the hash of its
source, so no lane compiles the same text twice and the next lane can read
what was tried.

## The loop for one function

1. Find the first difference in the listings and the instructions missing
   from your build. What source would make the compiler emit them?
2. Write a script that varies a few independent choices, such as which reads
   become locals, where to declare them and which helper to use. Write one
   complete source file for each combination. Together these form a family.
3. Score the family in one batch. Read the best variant's listing, not only
   its number.
4. Stop after about 30 minutes without movement and report what did not work,
   one line per idea, so nobody repeats it.

When a large function is stuck, do not patch it. Print retail's listing, find
an already matched function with the same opening or shape, and write the body
again in that function's style: the same constructors, the same member
helpers, the same declaration order. That took `0x307840` from 254 to 100,
`0x301a60` from 806 to 68, `0x2dc220` from 406 to 71 and `0x2fb150` from 244
to 22.

## Real source or a score steer?

A form is kept only if all of these hold:

- A person would write it: an accessor, a setter, a constructor, a helper that
  takes a member by reference, a block scope, a base class.
- It removes a difference; it does not move one somewhere else.
- No other marker of the file gets worse.
- A one-use local or a reference local is kept only with a byte match.
- A change that does not match is submitted only when the score drops by 8 or
  more.

`python tools/matching/steer_lint.py --base upstream/main` is a first pass over a
change for the author and the reviewer, not the whole rule set. It compares
the change with the point the branch left `upstream/main` and looks for the
text patterns it lists in each hunk: orders, moved and one-use locals,
written-out helpers, `volatile`, dead stores, unused locals and identical arms.
It classes each hunk as content (fine in a score gain of 8 or more), control:
check the listing (a new `if` with no new call, such as an early return or a
skipped store: real only when retail's listing has the test), match only (kept
only with a byte match, which includes a `volatile` on a parameter, a local or
data reached through a pointer, still with its comment saying why) or banned
(never kept, such as a `volatile` on a global). Other forms in this guide, such
as signature wrappers or a helper's inline twin, are not caught: the reviewer
still reads for them, and for what only the listing shows.

## What the compiler was seen to do

### A local with a reference bound to it is not folded away

The most useful single fact. If a reference (or pointer) is bound to a local,
the compiler does not substitute that local back into the expressions that use
it. Four uses:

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
  __m128 &kept = signs;
  kept = _mm_and_ps(kept, *(__m128 const *)g_physlib_vector_sign_mask);
  ```

- **Keeping a pointer chain in one register** (`entity->owner->island` all in
  eax, `0x316110`), and **keeping a register busy** past a value's last use so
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
collision input was read through `world->get_collision_input()` and the handler stored
through `dispatcher->set_handler(this)`; either alone did not match.

### XMM registers

The lowest free register is taken, the right operand first. A named copy
changes nothing, but `_mm_set_ss(constant)` named as a local is a real
operation, and its declaration order sets the registers (`0x306b90`,
`0x306d00`: zero first, then the tiny value).

### Stack layout

In these examples, four-byte cells sit at the bottom and aggregates above
them. The compiler packs objects in increasing size order. Frames up to
`0x80` bytes keep the order in which slots were created. Larger frames put
the slots with the most references per byte lowest. See `C2_ORDER_RULES.md`
for the packing rules.

Reordering uninitialised declarations alone leaves the slots in place.
The following changes can move them.

- Locals in separate `{}` blocks can share or separate slots. Giving each of
  three groups its own `edge_separation` and `inverse_lengths` took `0x306580`
  from 149 to 101.
- A one-byte struct result read through an inline member (`found.is_set()`)
  is laid out as an aggregate; read as a field it is a narrow scalar at the
  bottom, which shifts every four-byte home (`0x307c40`, 24 to 5).
- Spills reuse dead parameters' argument homes first.

### Shapes that point at their source

| Retail shows | The source had |
| --- | --- |
| A member's address formed, then read through (`add reg, N; mov reg, [reg]`) | That member passed by reference to an inline helper (`0x2e3370`, `0x2daae0`) |
| `dec dword ptr [reg + N]` in place | `long &size = list.size; --size;` (`0x31bc90`) |
| `fdivr [1.0]; fmulp` | A named reciprocal: `float const inverse = 1.0f / sqrt(x)` |
| The shared loop step right after the first branch | The step written in each branch; the compiler merges into the first copy (`0x3072f0`) |
| A fresh `xor reg, reg` on a failure path, result pointer in eax | An inline member returning a literal, in a function that returns the pointer it was given (`0x307f90`) |
| A member address in the wrong register and stores in the wrong order | The member is really a base class: pass `this` (`0x3173f0`) |
| Several values loaded before a sum that ours folds | A constructor taking them as parameters; parameter order matters (`0x30e720`) |
| `sub reg, K; mov reg, [reg + N]` unfolded | A pointer local stepped back in place inside a helper (`0x30e720`) |
| `mov eax, [mem]; cmp eax, ecx` where ours has `cmp [mem], eax` | The bound read through an accessor (`0x2fb150`) |
| A call and its EH state that ours lacks | An empty destructor defined in the same file is dropped; define it in another file (`0x30e720`) |

### Things that did not work

- The permuter on these functions: almost nothing in many hours.
- Reordering statements did not fix these register differences. The use
  counts and scratch-register rotation mattered here. When priorities tie,
  the order of definitions can decide which value gets a register first.
- Duplicate `if` guards (only loop guards move registers).
- Compiler flags for the folding cases: `/G5`, `/G6`, `/G7`, `/O1`, `/Oa`,
  `/Ow` all fold the same way.

## Game functions

Score game variants on the reduced image. Before proposing a change, compare
the full reports with
`python tools/check.py --compare-reports build/before.json build/report.json`.
Here `build/before.json` is the full report saved before editing.

At `0xe8c10`, binding `pool` to the local `objects` kept the two inlined
lookups separate. The function matched and every other score stayed the same.

## Limits

- These are observations from about fifty functions. A rule that held ten
  times can still fail on the eleventh; check it against the listing.
- In these runs, hundreds of variants failed to match `0x2f3030`, `0x300290`
  and `0x3072f0`. The differences depended on the context in which the
  compiler inlined a helper. All three functions match in the finished tree.
- The authors report working without the Xbox Development Kit (XDK) and
  leaving the full check of the physics library to the maintainers. They used
  `tools/check.py --fast` for verification. In this tree even the fast check
  requires the XDK compiler and libraries.
