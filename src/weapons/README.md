# Weapons, projectiles and damage

A *unit* is a character or a vehicle. It carries a *weapon* in one of its slots. The weapon's *triggers* read the pull, its
*barrels* decide when a shot leaves, and its *magazines* hold the rounds. Every bullet, rocket or thrown grenade is a
*projectile*, an object of its own with a place and a speed. Weapons, equipment and debris are all *items*.
A grenade on the ground is equipment.
[Picking it up](../characters/unit_object_type.cpp) adds one to the unit's count, up to the limit. Distributed clients skip this step.
On tick two of an [animated throw](../characters/unit_actions.cpp), the game tries to create a projectile in the unit's hand.
An immediate throw creates and releases it at once.
A *tick* is one step of the game's clock. In a distributed network game the
host decides about damage, and the clients show it.

## How it works

### How does a bullet hit?

1. **Trigger.** [`player_control_read_gamepad`](../players/player_control_gamepad_input.cpp) sets `main_fire_pressure`
   and `_input_primary_fire_held_bit`. [`player_control_build_action`](../players/player_control_action_builder.cpp)
   copies the pressure into `main_weapon_pressure` in the [player's action](../players/README.md#how-it-works).
   On a unit's tick, [`unit_update_weapon_control`](../characters/unit_object_type.cpp) sends the player's or AI's trigger pull
   to [`weapon_set_control_input`](weapons.cpp). A throw or melee attack blocks both hands. A switch blocks only the hand changing weapons.
2. **Shot.** [`weapon_tick`](weapons.cpp) reads the triggers. What a pull does depends on the kind: fire while held, fire once,
   charge or lock on to a target. [`weapon_barrel_shot_is_due`](weapon_holder.cpp) keeps to the rate of fire, and
   [`weapon_barrel_take_shot`](weapons.cpp) takes a player's rounds from the magazine. If the battery then fails,
   the rounds are lost. Only accepted shots without battery failure become pending.
3. **Muzzle.** [`weapons_fire_pending_shots`](weapons.cpp) runs [after physics and again after deferred updates](../objects/object_lifecycle.cpp).
   `weapon_fire_pending_barrels` clears each barrel's pending flag as it fires, so the second pass skips shots already fired.
   [`weapon_barrel_create_projectiles`](weapons.cpp) uses the muzzle or the unit's aim, adds spread and
   creates the projectiles. For players, tracking takes precedence over [`player_adjust_shot_direction`](../players/aim_assist.cpp).
   Only the host creates replicated shots.
4. **Flight.** [`weapon_barrel_create_projectiles`](weapons.cpp) gives a guided shot a target object. AI shots can lack a marker.
   [`projectile_advance_flight`](projectiles.cpp) steers only if the target still exists and the turn rate is positive.
   Steering toward a point behind the shot also requires `_projectile_guide_behind_bit`. The two seconds in
   [`projectile_compute_guidance_point`](projectiles.cpp) limit prediction. Guidance has no separate countdown.
   Flight also applies gravity and runs the fuse, which can wait for a floor hit, any hit or near rest.
   Some shots start in [`projectile_run_launch_tick`](projectiles.cpp).
5. **Collision.** [`projectile_path_has_collision`](projectiles.cpp) traces a line from the old place to the new one through
   level geometry, fog planes and objects, skipping surfaces marked for shots to pass through.
   If the line misses and a player fired the shot with a
   `collision_radius` of at least 0.0001, the game tests for objects one radius to either side. It stops at the first hit.
6. **Hit.** If the shot deals damage on impact, [`projectile_resolve_collision`](projectiles.cpp) applies an
   [`s_damage_event`](../../include/weapons/damage_event.h) to the object it hit. Distributed clients skip this step.
   [`projectile_get_material_response`](projectiles.cpp) looks up the rules for the material hit. The shot can detonate,
   vanish, pass through, stick or bounce. The response also selects effects and sounds. After a bounce, flight can continue
   for the rest of the tick. A further step after ten hits requests detonation.
7. **Damage.** For an ordinary hit, [`damage_apply_to_object`](damage.cpp) begins with the outermost object that carries
   the target, such as its vehicle, because that can protect it. Blasts, outright kills and damage passed to riders
   skip the carriers. Unless the hit bypasses either, [`damage_apply_to_shield`](damage.cpp) takes the shield's share
   first and [`damage_apply_to_body`](damage.cpp) gets the rest.
8. **Aftermath.** [`damage_apply_aftermath`](damage.cpp) can push the target, reports eligible unit deaths to the
   [score](../game_rules/README.md) and lets the unit react.

Distributed clients skip direct and area damage on detonation.
Otherwise, [`projectile_trigger_explosion`](projectiles.cpp) first applies any direct damage to the object the shot
is stuck to. For area damage it calls [`damage_apply_in_radius`](damage.cpp), which finds the objects around the blast.
Distance and angle can weaken the blast, and cover can stop it.

### How does a grenade stick?

In [projectiles.cpp](projectiles.cpp), search for `_response_attach` in `projectile_resolve_collision`.

1. `projectile_get_material_response` looks for the surface material, then its parents, in the
   [projectile's rules](../../include/weapons/projectile_impact_rules.h). The default is detonation.
   An alternate response can depend on impact angle, speed, whether the target is a unit and chance.
   Even a pass-through response becomes attachment on level geometry if `maximum_fuse_time` is nonzero.
2. For `_response_attach`, `projectile_attach_at_impact` stops the grenade at contact and marks it attached.
   On an object, [`object_link_to_parent_node`](../objects/object_attachment.cpp) makes it move with the part
   it hit. On the level it stays at the impact point. For a replicated grenade the host decides when it sticks.
3. Once attached, the grenade's fuse runs in `projectile_advance_flight` even if it was waiting to start.
   With [`uses_attachment_timer`](../../include/weapons/projectile_datum.h), the new duration is
   `maximum_fuse_time`. A duration of at least one tick changes the rate and keeps the fraction already spent.

When boarding, [`unit_action_release_grenade`](../characters/unit_actions.cpp) can call
`projectile_attach_at_impact` directly at a vehicle marker. The duration then comes from `seat_grenade_fuse_time`.

### Other ways to do damage, and items

- **Melee.** [`unit_apply_melee_damage`](../characters/unit_object_type.cpp) can break a surface or send a strike
  to `damage_apply_to_object`, which can test for [a hit from behind](../../docs/notes/damage_and_shields.md#a-melee-hit-from-behind).
- **Collisions.** [impact_damage_events.cpp](impact_damage_events.cpp) turns hard contacts into damage.
  [`impacts_update`](impacts.cpp) gives contacts their sounds and effects.
- **Breakable surfaces.** [`breakable_surface_try_shatter`](breakable_surface_destruction.cpp) decides if a hit shatters one.
- **Items.** [`item_advance_tick`](items.cpp) lets a dropped item fall, bounce and come to rest.
  [`item_set_owner_unit`](items.cpp) handles pickup and drop.

## Where to start

- [weapons.cpp](weapons.cpp) shows a weapon's tick. Follow `is_fire_requested` and `has_pending_shot`.
  `weapon_barrel_take_shot` adds heat. `weapon_barrel_can_fire` checks the overheat flag, which `weapon_tick`
  clears when the weapon cools below `overheat_recovery_threshold`.
- [projectiles.cpp](projectiles.cpp) shows flight, bounce and detonation, from `projectile_on_simulation_tick`.
- [damage.cpp](damage.cpp) shows how a hit spreads over shield, body, riders and parts of a model.
- [weapon_definition.h](../../include/weapons/weapon_definition.h) gives the weapon settings.
- [projectile_datum.h](../../include/weapons/projectile_datum.h) gives the projectile settings, including the fuse after attachment.

Notes: [from trigger to projectile](../../docs/notes/weapons.md), [damage and shields](../../docs/notes/damage_and_shields.md),
[firing at a moving target](../../docs/notes/firing.md), [contact impacts](../../docs/notes/impacts.md).

## The files

### Carrying and firing weapons

| File | What it holds |
| --- | --- |
| [weapons.cpp](weapons.cpp) [.h](../../include/weapons/weapons.h) | Updates triggers, barrels, magazines and heat each tick and fires queued shots |
| [weapon_holder.cpp](weapon_holder.cpp) [.h](../../include/weapons/weapon_holder.h) | Finds the carrier and gunner and checks trigger charge, shot timing and burst limits |
| [weapon_magazine_busy.cpp](weapon_magazine_busy.cpp) [.h](../../include/weapons/weapon_magazine_busy.h) | Checks whether a magazine is reloading, chambering or waiting between stages |
| [weapon_target_lock.cpp](weapon_target_lock.cpp) [.h](../../include/weapons/weapon_target_lock.h) | Checks lock eligibility and which targets a charged shot can track |
| [weapon_objective_type.cpp](weapon_objective_type.cpp) [.h](../../include/weapons/weapon_objective_type.h) | Reads the weapon category for ordinary weapons, flags and bombs, or balls |

### Projectiles and grenades

| File | What it holds |
| --- | --- |
| [projectiles.cpp](projectiles.cpp) [.h](../../include/weapons/projectiles.h) | Calculates trajectories, advances projectile flight and resolves collisions, bounces and explosions |
| [projectile_datum.h](../../include/weapons/projectile_datum.h) | Current flight and fuse state alongside shared speed, damage and material response settings |
| [projectile_impact_rules.h](../../include/weapons/projectile_impact_rules.h) | Says for each material whether a shot detonates, sticks, bounces, passes through or vanishes |
| [projectile_cleanup.cpp](projectile_cleanup.cpp) [.h](../../include/weapons/projectile_cleanup.h) | Requests deletion of all projectiles at cutscene start except on distributed clients |

### Damage and breakable surfaces

| File | What it holds |
| --- | --- |
| [damage.cpp](damage.cpp) [.h](../../include/weapons/damage.h) | Applies hits and blasts to shields, bodies, riders and breakable parts |
| [damage_event.h](../../include/weapons/damage_event.h) | One hit or blast on its way: its source, place, direction and strength |
| [damage_report.h](../../include/weapons/damage_report.h) | Hit credit, damage received and the target's reaction |
| [damage_screen_response.h](../../include/weapons/damage_screen_response.h) | Defines the screen flash, rumble and sound change that a hit gives the player |
| [object_vitality_floor.cpp](object_vitality_floor.cpp) [.h](../../include/weapons/object_vitality_floor.h) | Tells whether an object that may not die has no health left |
| [breakable_surface_destruction.cpp](breakable_surface_destruction.cpp) [.h](../../include/weapons/breakable_surface_destruction.h) | Tests hits against surface resistance, shatters surfaces and wakes nearby objects |
| [breakable_surface_places.h](../../include/weapons/breakable_surface_places.h) | Tells whether a breakable surface has a place in the tables (PC version only) |
| [breakable_surface_state.cpp](breakable_surface_state.cpp) [.h](../../include/weapons/breakable_surface_state.h) | Reserves space for which surfaces are whole and resets it at the start of a map |
| [object_damage_info.cpp](object_damage_info.cpp) | Finds the damage settings in an object's model, if it has any |

### Collision damage and impact effects

| File | What it holds |
| --- | --- |
| [impact_damage_events.cpp](impact_damage_events.cpp) [.h](../../include/weapons/impact_damage_events.h) | Turns hard contacts into damage for both sides and into hits on breakable surfaces |
| [collision_damage_eligibility.cpp](collision_damage_eligibility.cpp) [.h](../../include/weapons/collision_damage_eligibility.h) | Keeps a biped (a character on legs) out of collision damage during a lunge |
| [collision_damage_entry.cpp](collision_damage_entry.cpp) [.h](../../include/weapons/collision_damage_entry.h) | Clears the contact material when preparing damage records for breakable surfaces |
| [impacts.cpp](impacts.cpp) [.h](../../include/weapons/impacts.h) | Groups contacts and plays material sounds and effects for hits, sliding and rolling |

### Items and equipment

| File | What it holds |
| --- | --- |
| [items.cpp](items.cpp) [.h](../../include/weapons/items.h) | Tracks item ownership, inventory, bouncing, settling, impact effects and delayed explosions |
| [equipment.cpp](equipment.cpp) [.h](../../include/weapons/equipment.h) | Sets placed equipment's height, rest state and response to impulses. Plays pickup sounds |
| [unit_carried_item_removal.cpp](unit_carried_item_removal.cpp) [.h](../../include/weapons/unit_carried_item_removal.h) | Calls the shared equipment deletion helper when a player uses a carried item |
| [unit_equipment.h](../../include/weapons/unit_equipment.h) | Requests deletion of carried equipment and clears the slot immediately if occupied |

### Records and declarations

| File | What it holds |
| --- | --- |
| [weapon_definition.h](../../include/weapons/weapon_definition.h) | A weapon's settings: triggers, barrels, magazines, heat and melee |
| [weapon_status.h](../../include/weapons/weapon_status.h) | Ammunition, heat, battery use, charge and target lock for the player's display |
