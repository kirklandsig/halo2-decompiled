# Damage and shields

The host works out the damage in a network match. In a local game the machine running the game
does it. For an ordinary hit the game takes a number from the damage definition and scales it.
The shield takes the hit first. What it cannot absorb goes on to the body. A body that runs out
of vitality normally dies. The host tells the other machines the outcome.
Nearly all of this stands in [damage.cpp](../../src/weapons/damage.cpp).

Shield and body are fractions. In `shield_vitality` and `body_vitality`, 1 means one full shield
or body, however strong the object is. Its strength in points is `maximum_shield_vitality` and
`maximum_body_vitality`. For a unit the difficulty normally scales that strength
(`object_shield_capacity`, `object_body_capacity`). Damage category 1 ignores this scaling.

## How a shield fills up again

The wait is `shield_stun_time` seconds. It comes from the model's
[`s_damage_info`](../../include/objects/model_tag.h). An AI actor's
[`s_character_vitality_settings`](../../include/ai/character_tag_accessors.h) can override it.
The map supplies both values. There is no single wait in the source.

1. [`damage_apply_to_shield`](../../src/weapons/damage.cpp) multiplies the time by `ticks_per_second`
   and rounds to whole ticks. Each qualifying hit resets `shield_stun_ticks` to that full count
   unless the delay is permanent. The delays do not add up.
2. Any of these three conditions qualifies a hit.
   - Shield damage after the material multiplier exceeds `shield_stun_damage_threshold`.
     The test includes any overflow.
   - The shield ends empty with more than `k_real_epsilon` damage left for the body.
   - A shield drain hits inside `shield_bypass_radius`.
3. For ordinary recharge below the limit, [`object_advance_timers`](../../src/weapons/damage.cpp)
   takes one tick off a temporary delay. Recharge begins on the first tick that **starts** at zero.
   In network play the host counts down and [tells clients when to start](#what-goes-over-the-network).
4. Each tick then adds `shield_recharge_rate` times the length of a tick. The rate is the part of a
   full shield that comes back in a second. An actor's vitality settings can override the model's rate.
   For units, the difficulty factor `_allegiance_recharge` scales both shield and body recovery.
5. Recharge normally stops at 1. In multiplayer the player's limit is 0, 1 or 3 before the
   handicap applies. The juggernaut needs a separate option for triple shields
   ([`game_engine_get_maximum_shield`](../../src/game_rules/game_engine_shared_rules.cpp)).

### Other ways the wait can change

- An overshield (`object_start_shield_overcharge`) starts only at 1 or below. It clears the wait,
  raises an empty shield to 0.01 and adds one full shield per second until there are three.
  While it charges, `damage_apply_to_shield` protects both shield and body. Blasts and
  collisions can still damage regions through markers. In multiplayer the excess drains at two
  full shields in 90 seconds (`k_overcharge_drain_seconds`). The drain measures the excess
  above 1 even when the player's limit is lower. When less than one tick's drain remains
  above 1, the shield drops to the player's limit.
- A script can hold a shield back for a time or for good (`object_delay_shield_recharge` and
  `hs_object_suspend_shield_recharge` in [hs_game_evaluators.cpp](../../src/scripts/hs_game_evaluators.cpp)).
- Lowering a player's handicap adds a one-tick wait if the count was zero
  ([`game_engine_on_player_handicap_changed`](../../src/game_rules/game_engine_shared_rules.cpp)).
- The campaign modifier `_campaign_modifier_shields_by_melee` stops automatic shield recharge
  for players. A player with a primary weapon gains a full shield for each ordinary melee kill, up to three.

The body recovers in the same way with values of its own, but only up to `body_recharge_limit`.

## From the hit to the damage code

A `s_damage_event` ([damage_event.h](../../include/weapons/damage_event.h)) describes the hit: the definition, who
is behind it, the place, the direction and the scale. It goes to one of two functions.

- `damage_apply_to_object` takes one direct target.
- `damage_apply_in_radius` is a blast. It collects up to 64 objects and tests eligible targets for distance,
  angle and cover. For a unit with `ray_spread` above 0.0001 in the damage definition,
  `damage_path_is_blocked` tests up to four rays, stopping at the first clear one.
  Otherwise it tests one. Cover must stop every ray. Objects reached through a parent skip
  the cover test.

| What hits | Function |
| --- | --- |
| A shot, or a grenade that bounces | [`projectile_resolve_collision`](../../src/weapons/projectiles.cpp) |
| An explosion of a shot or a grenade | `projectile_trigger_explosion`, same file |
| A blow or a sword | [`unit_strike_melee`](../../src/characters/unit_object_type.cpp), then `unit_apply_melee_damage` |
| A crash | [`physlib_collision_apply_speed_damage`](../../src/weapons/impact_damage_events.cpp), `physlib_collision_apply_transferred_damage` |
| A fall in the campaign can kill outright when adjusted downward speed exceeds [`fatal_fall_speed`](../../include/weapons/damage.h) in the globals tag. The test never measures height. | [`biped_check_fatal_descent`](../../src/characters/bipeds.cpp) |
| A script or a rule that kills | `damage_apply_default_kill` |

## How large it is

[`damage_calculate_base_amount`](../../src/weapons/damage.cpp) makes the number in this order.

1. Take a random value between `damage_lower` and `damage_upper`. Equal bounds need no random draw.
2. At `scale` 0 use `minimum_damage`. At 1 use the value from step 1. Interpolate between them
   for intermediate values. The scale normally falls with distance from a blast, and for some
   projectiles with the distance flown.
3. Multiply by the event's `damage_multiplier`. For a blast with a cone this factor falls from
   1 at the inner angle to 0 at the outer angle.
4. If the event has `k_damage_scale_for_actor`, apply the actor's `outgoing_damage_scale` if
   positive. A gunner takes the owner's place here. Melee hits and grenade blasts lack this flag.
5. In multiplayer comes the factor between two players
   ([`game_engine_damage_scale_between_players`](../../src/game_rules/game_engine_shared_rules.cpp)): the attacker's
   handicap, 1.5 for a damage bonus, 0.5 for resistance, 0.1 against somebody who has just come back,
   and 0 against a teammate without friendly fire. In a campaign the difficulty scales what enemies
   deal.

Then the material counts. A definition belongs to one or two damage groups, and a material to one or
two armor groups. A table in the globals has a factor for each pair, and `damage_get_armor_multiplier`
multiplies all that it finds. A shield has a material of its own. This is why a weapon can be good
against shields and poor against bodies: the two factors differ.

## Shield before body

`damage_apply_to_object` applies the hit in this order.

1. A direct hit on a rider normally visits the carriers from the outside in. A hit marked
   to kill outright skips them. A vehicle that covers its riders takes its part, and the rest goes
   on. A blast or a blow does not take this way. It hits each object by itself.
2. A hit marked to kill outright or [a melee hit from behind](#a-melee-hit-from-behind) can kill before
   the shield absorbs damage.
3. The shield takes the hit, times the factor for its material. If that factor exceeds
   `k_real_epsilon`, the game divides any overflow by it and passes the result to the body.
4. A hit on the vehicle itself can also hurt riders whose seats have matching entries in the
   model's damage settings. `damage_propagate_to_riders` calculates a separate hit for each
   eligible rider, scaled by seat and distance. The vehicle takes no less for it.
5. Unless `k_hit_rule_skip_body` is set, the body takes the rest, times the factor for the
   material that was hit.

The event can skip the shield (`k_damage_skip_shield`), as can the definition
(`k_hit_rule_skip_shield`). An unshielded region also skips it except inside
`shield_bypass_radius`. Inside that radius the shield can still take damage, but the body
keeps the full hit plus any overflow from the shield.

### A melee hit from behind

In [unit_object_type.cpp](../../src/characters/unit_object_type.cpp), `unit_strike_melee` finds the target
and damage definition. `unit_apply_melee_damage` puts the attacker's aim in `damage.direction`.
For `_damage_side_effect_kill_from_behind`, [`damage_apply_to_object`](../../src/weapons/damage.cpp)
checks the direct target. It must be a hostile biped with no parent. Damage passed to a rider cannot qualify.

`unit_is_facing_along_direction` in [unit_object_type.cpp](../../src/characters/unit_object_type.cpp)
compares the victim's look with that aim. Only the horizontal components count. Their dot product
must be positive, so a right angle fails. The unit definition can block the test and the animation
mode `_unit_mode_ignores_facing` can waive the angle check.

If the victim is vulnerable and allowed to die, the hit zeros both shield and body.
The damage code carries `k_damage_from_behind_or_attachment`. For a credited melee kill,
[`game_engine_player_death`](../../src/game_rules/game_engine_shared_rules.cpp) awards the stealth medal.

## Headshots and parts of the body

The material at the point of the hit names a region of the model. A region can have a strength of its
own and break in stages. It can also be lethal.

A headshot is a hit on a lethal region by a definition that uses them (`k_hit_rule_lethal_regions`).
In `damage_apply_to_body` the hit must still do positive damage after body resistance.
It then sets body vitality to zero, subject to the [rules for death](#the-end).

- While a shield covers the head and holds, there is no headshot, because nothing reaches the body.
- A shot that breaks the shield with something left over can still be one.
- In a campaign player-controlled bipeds are exempt.

The report marks the kill with `k_damage_lethal_region`, and the tables after a game count it
(`game_engine_record_kill` in [multiplayer_score_tracking.cpp](../../src/game_rules/multiplayer_score_tracking.cpp)).

## Stun

The word stands for three things.

- The wait before a shield or a body recovers, as above.
- In multiplayer a hit can slow a player's walk, turn and jump for a time (`stun_strength`, set in
  `unit_on_damaged` in [unit_object_type.cpp](../../src/characters/unit_object_type.cpp)).
- Some bodies can be knocked out by a hit that drains shields, or by a vehicle
  ([`biped_start_stun`](../../src/characters/bipeds.cpp)).

## The end

When nothing is left, `object_mark_body_depleted` sets `body_depleted` once. The model or a
script can forbid death. Ordinary body damage then leaves at least 0.0001 vitality.

An occupied vehicle can defer death. The last seated rider's death can mark the vehicle
for death on a later tick. An unscored outright kill skips this step.
If a living rider leaves and no biped remains,
`damage_on_vehicle_exit` cancels the deferral and restores at least a quarter of the vehicle's
body vitality. It cannot cancel a death already requested.

The outcome goes into a `s_damage_report`. The unit can pick a flinch or a death from it.
`damage_apply_aftermath` can push a direct target and [score a kill](#who-gets-the-kill).
For units it then calls `unit_on_damaged`. For a dead unit
`unit_on_death` lets go of the player or the actor. Held weapons can drop later,
and grenades can be scattered or deleted.
For the body left behind, see [Dead bodies and cleanup](object_memory.md#dead-bodies-and-cleanup).
A creature has [a countdown of its own](creature_death.md).

### Who gets the kill?

Suppose two players shoot an enemy. If the fatal hit names the second shooter and a hostile team,
[`game_engine_score_unit_death`](../../src/game_rules/multiplayer_score_tracking.cpp) picks that shooter
even if the first did more damage. Credit requires a valid player whose current team is hostile to the victim.

**The assist calculation leaves out the fatal hit.** [`damage_apply_aftermath`](../../src/weapons/damage.cpp)
scores the death before [`unit_on_damaged`](../../src/characters/unit_object_type.cpp) calls
`unit_remember_attacker`. The latter adds shield and body damage to matching player or object records.

- **Assist.** The killer needs a positive recorded total. The other enemy needs **more than 40%**
  of that total, or must be the player named in the report. All four records count regardless of age.
  If the killer's only hit was the fatal shot, the first shooter gets no damage assist.
  A driver hostile to the victim can still earn an assist for driving the killer.
- **No hostile player in the report.** The game compares records for the reported player and the
  victim's current enemies. After the first six seconds it takes the largest total whose last
  hit was **less than six seconds** ago. Earlier hits still count toward that total.
  The first record wins a tie. If none qualifies, the game falls back to the reported player.
  See [the first six seconds](original_faults.md#multiplayer).

## What goes over the network

- Offline games use `_session_simulation_local`. For network matches
  [`game_variant_get_simulation_kind`](../../src/network/session_states.cpp) selects
  `_session_simulation_distributed` for the seven multiplayer game types it lists.
  The host decides the damage. [`_session_simulation_synchronous`](../../src/network/simulation/README.md)
  is meant to run the game in step on every machine, but the host leaves out the `running` flag, so a client stands still.
  A campaign can start on only one machine
  ([`network_session_start_game`](../../src/network/network_session_start_game.cpp)).
- A guest's machine shows its own shots, but they do no damage there. The host has the shot too and
  works out the hit.
- A blow is different. The machine of the player who strikes says whom it hit
  (`simulation_event_request_melee_damage` in [object_attachment.cpp](../../src/objects/object_attachment.cpp)). The
  host needs a living biped as attacker, a target or breakable surface and a valid damage tag.
- The host sends shield and body vitality as 8 bits each. The shield update includes one more
  bit, `can_recharge_shield`, which says whether `shield_stun_ticks` is zero
  ([`simulation_object_write_update`](../../src/network/simulation/simulation_objects.cpp)).
  The guest's machine uses that bit to run shield recharge until the next update.
- For units and crates a separate message can give the definition, the attacker, the direction if
  available, the amounts and the flinch
  ([`simulation_event_send_damage_aftermath`](../../src/network/simulation/simulation_event_senders.cpp)). It kills nobody.
  Death comes with the state of the object, and `damage_force_object_death` plays it out.

[Damage that goes wrong](original_faults.md#weapons-and-damage) has the cases where the numbers are off.
