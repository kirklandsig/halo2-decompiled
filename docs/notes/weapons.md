# From trigger to projectile

A weapon updates triggers, barrels, magazines, heat and animations. The trigger can request a
shot during the barrel's late recovery (state 3). `weapon_barrel_reset` clears the request
unless `keeps_fire_request` is set. The barrel decides whether the shot happens.

The unit draws a weapon with `weapon_begin_draw(weapon_index, silent, immediate)`.

## Paying for the shot

`weapon_barrel_take_shot` starts with `rounds_minimum` for one shot. Each whole extra
shot in `shots_due` adds another `rounds_minimum`. If the magazine can cover one shot
but not the whole burst, the barrel requests just one. Even when `allows_partial_shots`
is set, the magazine must contain at least `rounds_per_shot`.

A player-held weapon deducts rounds from its magazine before checking for battery failure.
If the battery fails, the barrel still counts the shots, adds heat and can apply recoil.
It keeps the spent rounds and queues no projectile. A rejected shot can still produce a
dry fire effect. A barrel set to pulse on chambering waits for the animation event.

## Firing after movement

`weapons_fire_pending_shots` walks awake weapons and tests bit 0 at `0x16c` before calling
`weapon_fire_pending_barrels`. The [object tick](object_tick.md) calls this pass after physics
and again after deferred updates.

`weapon_barrel_create_projectiles` works through the selected muzzles. It can take aim and
position from a marker or from the controlling unit. The barrel can also damage objects around
the origin even when there is no projectile. Distributed clients skip this area damage.

[object_regions.cpp](../../src/object_regions.cpp) · [weapons.cpp](../../src/weapons.cpp) · [object_lifecycle.cpp](../../src/object_lifecycle.cpp) · [unit_actions.cpp](../../src/unit_actions.cpp)
