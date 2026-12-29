# From trigger to projectile

`weapon_tick` updates animations, heat and magazines before it reads the triggers. It then
updates the barrels. A trigger can request a shot during the barrel's late recovery (state 3).
When recovery ends, `weapon_barrel_reset` clears the request unless `keeps_fire_request` is
set. The barrel decides whether the shot happens.

The unit draws a weapon with `weapon_begin_draw(weapon_index, silent, immediate)`. Both flags
always get the same value. They are set only when a silent switch puts the old weapon away
at once.

## Paying for the shot

`weapon_barrel_take_shot` starts with `rounds_per_shot` for one shot. Each whole extra
shot in `shots_due` adds another `rounds_per_shot`. If the magazine can cover one shot
but not the whole burst, the barrel requests just one. If it cannot cover even one shot,
`allows_partial_shots` lets the barrel fire with at least `rounds_minimum` rounds loaded.

Above one shot per tick, `weapon_barrel_shot_is_due` adds the full rate to `shots_due` each
tick, not just the part above one. The barrel then fires one shot per tick more than its rate.

A player-held weapon deducts the requested rounds from its magazine and clamps the count
at zero. The barrel checks for random battery failure only if it has firing effects and
the fraction of battery used exceeds a threshold strictly between 0 and 1.

If the battery fails after payment, the barrel still counts the shots, adds heat once
for the burst and can apply recoil. It refunds no rounds and queues no projectile.
A rejected shot can still produce a dry fire effect.

A positive `shot_pulse_setting` lets the barrel raise `shot_pulse` to 1. With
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
or its gunner can adjust the origin and aim. With `considers_all_markers` set, the barrel then
restores the muzzle position and clips the path from the owner's eye at any obstruction.

Only the first muzzle to reach the projectile count calculation gets the extra shots.
The barrel can also damage objects around the origin even when there is no projectile.
Distributed clients skip this area damage.

[object_regions.cpp](../../src/objects/object_regions.cpp) · [weapons.cpp](../../src/weapons/weapons.cpp) · [object_lifecycle.cpp](../../src/objects/object_lifecycle.cpp) · [unit_actions.cpp](../../src/characters/unit_actions.cpp)
