# Operand order, register ties and frame slots under c2 (VC 7.1)

These are rules we measured on traced compiles with the project's compiler (VC 7.1, c2 back end), on plain `/GL-`
probes and on a reduced LTCG image of the game. Each rule says what decides the outcome and what a source edit can and cannot move. They are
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
  every user. See `actor_find_open_direction` in [actor aim](../src/actor_aim_and_gaze.cpp) and
  `light_shape_build_projections` in [lights](../src/dynamic_lights.cpp).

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

## 4. Reading a compiler trace

These examples from @andrewnakas describe choices in traced variants of
functions that now match. The numbers belong to those variants.

| Function | Decision visible in the trace |
| --- | --- |
| `animation_blend_masked_inherited_frames` and `animation_overlay_masked_inherited_frames` | At the loop bottom the scheduler can put the EBX spill reload ahead of the ECX reload by height or ready time. |
| `bungienet_user_access_level_apply` | The request and kind tie at priority 20. A single priority unit changes the choice. |
| `new_hud_warning_icons_draw` | Both candidates have priority 162. The earlier definition gives the half height XMM4. Moving the other definition also changes product order. |
| `render_model_draw_with_nodes` | An in-place multiply contributes to the priority of the section index. The competing value gets its priority on a different pass. |
| `cache_files_open_slots` | The register choice for one temporary holding the write flags decides whether it uses ECX. |

### How these were measured

- A licensed VC 7.1, with c2 traced to print its operand ranks, colouring candidates (priority, tie stamp, pick) and
  frame packing.
- "Forcing a decision" means replaying the compile with one recorded decision changed and comparing bytes with retail.
