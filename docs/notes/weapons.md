# From trigger to projectile

A weapon updates triggers, barrels, magazines, heat and animations. The trigger can request a
shot during late recovery (state 3). A reset clears the request unless `keeps_fire_request` is
set. The barrel decides whether the shot happens. When following a draw from the unit code,
the arguments to `weapon_begin_draw` are the weapon index, then `silent` and `immediate`.

## Paying for the shot

`weapon_barrel_take_shot` can account for several shots together. It starts with
`rounds_minimum`. If the magazine cannot cover the larger burst but can cover the minimum, the
request drops back to that minimum. A partial shot still faces a separate test against
`rounds_per_shot`.

A player-held weapon deducts rounds on the magazine path. A later battery failure can prevent
projectile creation without restoring them. A rejection can still produce a dry fire effect. A
successful shot updates the burst count, heat and recoil. A barrel set to pulse on chambering
waits for the animation event.

## Firing after movement

`weapons_fire_pending_shots` walks awake weapons and tests bit 0 at `0x16c` before calling
`weapon_fire_pending_barrels`. The [object tick](object_tick.md) calls this pass after physics
and again after deferred updates.

`weapon_barrel_create_projectiles` works through the selected muzzles. It can take aim and
position from a marker or from the controlling unit. The barrel can also damage objects around
the origin even when there is no projectile. Distributed clients skip this area damage.

[object_regions.cpp](../../src/object_regions.cpp) · [weapons.cpp](../../src/weapons.cpp) · [object_lifecycle.cpp](../../src/object_lifecycle.cpp) · [unit_actions.cpp](../../src/unit_actions.cpp)
