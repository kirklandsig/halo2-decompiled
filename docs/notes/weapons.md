# From trigger to projectile

The [player's controls](../../src/players/README.md#how-it-works) carry the trigger pressure and fire button
to the unit. Each tick [`unit_update_weapon_control`](../../src/characters/unit_object_type.cpp) passes them
to the weapon and tells it whether firing is blocked.
A trigger requests a shot. A barrel decides whether to fire it. The game creates the projectiles
after the weapon has moved. [How a bullet hits](../../src/weapons/README.md#how-does-a-bullet-hit) follows the whole shot.

`weapon_tick` updates animations, heat and magazines before it reads the triggers. It then
updates the barrels. A trigger can request a shot during the barrel's late recovery (state 3).
When recovery ends, `weapon_barrel_reset` clears the request unless `keeps_fire_request` is
set.

The unit draws a weapon with `weapon_begin_draw(weapon_index, silent, immediate)`. Both flags
always get the same value. A silent switch sets both if the hand is empty or the old weapon
goes away at once.

## A weapon in the map

In [`s_loaded_scenario`](../../include/main/globals.h) the weapon placement count and address
are at `0x90` and `0x94`. The palette has the same pair at `0x98` and `0x9c`.
Each [`s_scenario_weapon_view`](../../src/weapons/weapons.cpp) takes `0x54` bytes.
Its first two bytes select a [palette entry](../../include/maps/scenario_object_placement.h)
of `0x28` bytes. Check that the index is nonnegative and below the palette count.

Use the entry's `tag_index` at `0x04` to [look up the tag](../../src/maps/cache_tag_instances.cpp).
The `weap` tag holds the [shared definition](../../include/weapons/weapon_definition.h).
The placement supplies the starting rounds. See the [C example](../USING_THE_SOURCE.md).

## Paying for the shot

`weapon_barrel_take_shot` starts with `rounds_per_shot` for one shot. Each whole extra
shot in `shots_due` adds another `rounds_per_shot`. If the magazine can cover one shot
but not the whole burst, the barrel requests just one and leaves the extras in `shots_due`.
With less than one full shot, it keeps the extras in the request. The magazine must
then have at least `rounds_minimum` rounds and the barrel must allow partial shots
(`allows_partial_shots`).

Above one shot per tick (`ticks_per_shot` below 1, but above `k_real_epsilon`),
`weapon_barrel_shot_is_due` adds `1 / ticks_per_shot` to `shots_due` whenever a shot is due.
The barrel already counts one shot before adding the extras.
That explains [the extra shot at high rates of fire](original_faults.md#weapons-and-damage).

A player-held weapon deducts the requested rounds from its magazine and clamps the count
at zero. The barrel checks for random battery failure only if it has firing effects and
the fraction of battery used exceeds a threshold strictly between 0 and 1.

If the battery fails after payment, the barrel still counts the shots, adds heat once
for the burst and can apply recoil. It refunds no rounds and queues no projectile.
A rejected shot can still produce a dry fire effect.

A positive `shot_pulse_setting` lets the barrel raise `shot_pulse`, an input to the
weapon model, to 1. With
`pulses_on_chambering` set, it waits for the chambering animation event. Otherwise it
raises the pulse when it counts the shots.

## Firing after movement

`weapons_fire_pending_shots` walks awake weapons. It calls `weapon_fire_pending_barrels`
if bit 0 of `status_low` at offset `0x16c` is set. The [object tick](object_tick.md) calls
this pass after physics and again after deferred updates.

`weapon_fire_pending_barrels` fires each pending barrel once and clears its pending flag.
It then clears the weapon's flag. A [remote fire event](../../src/network/simulation/weapon_fire_event.cpp)
calls this function directly after attempting the shot and starting recovery.

`weapon_barrel_create_projectiles` starts each selected muzzle at its marker, a named
position and orientation on the model. Unless `uses_marker_aim` is set, a living owner
or its gunner can adjust the origin. With a gunner or primary-only AI fire,
`unit_get_aim_origin` keeps the muzzle direction. Otherwise it uses the unit's aim.
With `considers_all_markers` set, the barrel then
restores the muzzle position. It clips the path from the owner's eye only if the hit
lies in a cluster.

Only the first muzzle to reach the projectile count calculation gets the extra shots.
The barrel can also damage objects around the origin even when there is no projectile.
Distributed clients skip this area damage.

[weapon_holder.cpp](../../src/weapons/weapon_holder.cpp) · [weapons.cpp](../../src/weapons/weapons.cpp) · [object_lifecycle.cpp](../../src/objects/object_lifecycle.cpp) · [unit_actions.cpp](../../src/characters/unit_actions.cpp)
