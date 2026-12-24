# Operand order, register ties and frame slots under c2 (VC 7.1)

These are rules we measured on traced compiles with the project's compiler (VC 7.1, c2 back end), on plain `/GL-`
probes and on a reduced LTCG image of the game. Some of the remaining residue in the open game functions comes from these
three places. Each rule says what decides the outcome and what a source edit can and cannot move. They are
observations, not documentation: a counter-example is welcome.

## 1. Commutative operand order (float add and multiply)

c2 sorts the operands of a commutative `ADD`/`MUL` by a rank, highest first, and the sort is stable.

**Ids come from the first appearance.** A symbol gets its id where it first appears in the function's IL, not where it
is declared.

- `a + b` walks `a` first.
- `x += y` walks `y` first.
- A member first named inside an inlined helper gets a late id.
- An early initializer that is later read gives an early id. In 0xfc330 (#2043), `real inverse = 1.0f;` at the top
  of the block, later `inverse /= count`, ranks the scale below the centre's fields. That is retail's load order.

**Variable ids come in chunks of 32**: 1..0x1f, then 0x100.., then 0x1e0... A local whose first appearance is past
the 31st symbol lands in the next chunk.

**A float load's rank** is `0x10000 | (8 + ((h << 8) & 0xffff))`, where `h` comes from the *address* symbol of the
load:

| Load | Address symbol | Resulting "class" (`low16 >> 13`) |
|---|---|---|
| `p->first_field` (offset 0) through a named pointer or parameter | the pointer itself, `h = id * 0x20` | `id & 7` |
| any field at a non-zero offset | a CSE temp for `p + off`, `h = id << 6` | `2 * (temp id & 3)`, even classes only |

So the class is a few bits of the address symbol's id. It is not a property of the load or of where the field is
written.

**Temp ids are value-table entry numbers.**

- They move in steps of 0x20 as IL size changes elsewhere, which leaves the class unchanged.
- They move by 1 to 3 when the number of distinct expressions created before them changes.
- A CSE'd address met earlier gets a lower id. Naming the pointer at the top turns its later field loads into named or
  early-temp leaves.

**Products and sums of products.** In a product, the higher-ranked operand is loaded first:
`movss xmm, [hi]; mulss xmm, [lo]`. In a sum of two products, the lower-ranked product is computed first. A product's
rank is `(max + 2*min + 0x30) & 0xffff`, which wraps.

**What this means for source work.**

- Declaration order, per-component spellings, `a = a + b` versus `+=`, and naming a pointer move ids without changing
  code.
- Spellings that exist only to shift a temp id are not proposed here; the review rules already exclude them.
- Members referenced inside a shared inline helper take ids the caller cannot steer without changing the helper for
  every user. This is the remaining block for 0x297d30 (`vector3d_apply_axis_rotation`) and for 0xc1d90 (`cross3f_staged`,
  `normalize3d`).

## 2. Register colouring ties

When two candidates have the same colouring priority, the tie stamp decides.

- The stamp follows each value's **earliest definition in the block**, walking the block backwards: the earlier
  definition gets the higher stamp and is coloured first.
- Ids, first mentions and declaration order do not change it. A `/arch:SSE` probe with two equal-use float locals shows
  this: swapping the declarations or the operand order at the first use leaves the code, ids, priorities and stamps
  unchanged, while swapping the definitions swaps the stamps.
- For integer candidates, ids do not break colouring ties either.

## 3. Frame slots

- Each IL operand reference to a stack object counts 1, with no loop weighting.
- **Packing order:** size ascending, then reference count descending. On equal counts, the object that reached that
  count first goes first.
- **Slot choice:** an object joins the most recently created slot it does not interfere with; otherwise it opens a new
  slot.
- **Interference is recorded at definition points, on one side only.** X's list holds the objects that are live at
  one of X's own stores. A slot refuses X if X's list holds a member of the slot, *or* a member's list holds X.
- **Layout:** frames of 0x80 bytes or less keep slot creation order. Larger frames sort slots by density
  (refs*1000/size, summed over the slot's sharers), densest lowest, with an unstable sort for equal densities.

A slot pair therefore flips only by changing which slot an object joins. That takes one more reference reached
earlier, a store inside the other object's lifetime, or one variable doing both jobs.

## 4. Open functions one decision away from a byte match

For these functions, forcing **one** decision in a traced compile gives a byte match. No source form that is
acceptable here has been found to produce that decision.

| Function | Score | Form measured | The one decision |
|---|---|---|---|
| 0x27dff0, 0x281b60 (`src/animation_node_sampling.cpp`) | 2 | main | Scheduler. The EBX spill reload must rank above the ECX one at the loop bottom of the shared `function_288572` (+0x276 / +0x268, around `g_animation_rotation_channel_index++`). Any one of three scheduler decisions (height or ready-time) for that pair gives the match. |
| 0x8c5f0 (`src/bungienet_user_settings.cpp`) | 4 | main | A 20/20 colouring tie between the request and the kind in the entry block: request -1 or kind +1 priority unit gives the match. |
| 0x200462 (`src/new_hud_warning_icons.cpp`) | 12 | the 12 form in the notes (named draw-bounds pointer) | `local_25`'s copy (the half height) takes XMM4 instead of XMM3. Both rivals have priority 162; the tie goes to `local_25` because its copy is defined first in the IL. Defining the stepped x first fixes the tie, but every such order moves the height chain after the product (18). |
| 0x4c690 (`src/render_device.cpp`) | 44 on our form | `<= 0` section-word tests plus `count` declared ahead of `vertices` | `section_index` takes EBX instead of EAX: pass-1 priority 124 must drop to ≤ 71, or the section piece's pass-4 priority 102 must rise to ≥ 143. The B9 weight comes from the in-place multiply on `section_index`'s web. (Upstream's newer 3-point lead was not measured.) |
| 0x213970 (`src/disc_error_overlay.cpp`) | 7 | main | The write's flags temporary in ECX (one forced pick). |

A comparable MSVC decomp, reccmp, shows functions that match up to one register bijection as "effective matches"
(`100%*`). This table is offered in the same spirit: it records how close each function is, and it is not a request to
count them as matched.

### How these were measured

- A licensed VC 7.1, with c2 traced to print its operand ranks, colouring candidates (priority, tie stamp, pick) and
  frame packing.
- "Forcing a decision" means replaying the compile with one recorded decision changed and comparing bytes with retail.
- Scores are from a reduced LTCG image of the function's file; the full build agrees on the functions where we ran both.
