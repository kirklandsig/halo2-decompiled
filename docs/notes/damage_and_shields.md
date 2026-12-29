# Damage and shields

One machine works out every hit: the host, or the only console if there is no network. It draws a
number from the definition of the damage and scales it. The shield takes the hit first, and what it
cannot hold goes on to the body. An empty body is dead. The other machines are told how it ended.
Nearly all of this stands in [damage.cpp](../../src/weapons/damage.cpp).

Shield and body are fractions. `shield_vitality` and `body_vitality` are 1 when full, however strong
the object is. Its strength in points is `maximum_shield_vitality` and `maximum_body_vitality`. For a
unit the difficulty changes that strength (`object_shield_capacity`, `object_body_capacity`).

## How a shield fills up again

[`object_advance_timers`](../../src/weapons/damage.cpp) does it, once a tick for each object that is awake.

1. A hit starts a wait. `damage_apply_to_shield` puts the ticks into `shield_stun_ticks`. The time is
   `shield_stun_time` of the model, or of the character if the game controls it.
2. Not every hit does so. It has to take more than `shield_stun_damage_threshold` points from the
   shield, or reach the body through an empty shield, or be a draining blast close by (inside
   `shield_bypass_radius`). The next such hit starts the full time again. The times do not add up.
3. Each tick takes one off the wait. At zero the shield begins to fill, and its sound and effect start
   (`shield_recharge_effect`).
4. Each tick then adds `shield_recharge_rate` times the length of a tick. The rate is the part of a
   full shield that comes back in a second. For a unit the difficulty has a factor here too.
5. At 1 it stops. In multiplayer the rules set another limit: nothing without shields, 3 with extra
   shields, less with a handicap ([`game_engine_get_maximum_shield`](../../src/game_rules/game_engine_shared_rules.cpp)).

The times and rates are part of each level's data. The source has their names, in `s_damage_info`
([model_tag.h](../../include/objects/model_tag.h)) and `s_character_vitality_settings`
([character_tag_accessors.h](../../include/ai/character_tag_accessors.h)).

Three things change this:

- An overshield (`object_start_shield_overcharge`) adds one full shield per second until there are
  three. While it charges it lets nothing through. In multiplayer what is above the limit drains
  away again, two full shields in 90 seconds (`k_overcharge_drain_seconds`).
- A script can hold a shield back for a time or for good (`object_delay_shield_recharge` and
  `hs_object_suspend_shield_recharge` in [hs_game_evaluators.cpp](../../src/scripts/hs_game_evaluators.cpp)).
- Under one campaign modifier the shields of players never fill by themselves. Each kill with an
  ordinary blow adds a full shield instead, up to three (`_campaign_modifier_shields_by_melee`).

The body recovers in the same way with values of its own, but only up to `body_recharge_limit`.

## From the hit to the damage code

A `s_damage_event` ([damage_event.h](../../include/weapons/damage_event.h)) describes the hit: the definition, who
is behind it, the place, the direction and the scale. It goes to one of two functions.

- `damage_apply_to_object` hits one object.
- `damage_apply_in_radius` is a blast. It finds up to 64 objects and rates each by its distance, its
  angle and its cover. Cover saves a unit only if it stops all four test rays, where the definition
  asks for them (`damage_path_is_blocked`).

| What hits | Function |
| --- | --- |
| A shot, or a grenade that bounces | [`projectile_resolve_collision`](../../src/weapons/projectiles.cpp) |
| An explosion of a shot or a grenade | `projectile_trigger_explosion`, same file |
| A blow or a sword | [`unit_strike_melee`](../../src/characters/unit_object_type.cpp), then `unit_apply_melee_damage` |
| A crash | [`physlib_collision_apply_speed_damage`](../../src/weapons/impact_damage_events.cpp), `physlib_collision_apply_transferred_damage` |
| A deep fall, in a campaign only. It kills outright | [`biped_check_fatal_descent`](../../src/characters/bipeds.cpp) |
| A script or a rule that kills | `damage_apply_default_kill` |

## How large it is

[`damage_calculate_base_amount`](../../src/weapons/damage.cpp) makes the number in this order.

1. A random value between `damage_lower` and `damage_upper` of the definition.
2. The scale of the hit moves it toward `minimum_damage`. The scale falls with the distance from a
   blast, and for some shots with the way they have flown.
3. A blast with a cone hits less outside its inner angle.
4. A character controlled by the game can have a factor for its shots. Its blows and the blasts of its
   grenades do not get it.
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

`damage_apply_to_object` takes the object apart in this order.

1. A direct hit on a rider first visits what carries the rider, from the outside in. A vehicle that
   covers its riders takes its part, and the rest goes on. A blast or a blow does not take this way. It
   hits each object by itself.
2. Some hits kill at once: those that are marked so, and a blow from behind at an enemy on foot if the
   definition has that side effect (`_damage_side_effect_kill_from_behind`).
3. The shield takes the hit, times the factor for its material. If it runs empty, the part that it
   could not hold is counted back to what it was before that factor and goes on to the body.
4. If the vehicle itself was hit, everybody in it is hurt too, by the seat and the distance
   (`damage_propagate_to_riders`). The vehicle takes no less for it.
5. The body takes the rest, times the factor for the material that was hit.

The shield is left out if the definition says so (`k_hit_rule_skip_shield`) or if the part of the
model that was hit is marked as unshielded. Very near a blast, inside `shield_bypass_radius`, the body
takes the full damage as well.

## Headshots and parts of the body

The material at the point of the hit names a region of the model. A region can have a strength of its
own and break in stages. It can also be lethal.

A headshot is a hit on a lethal region by a definition that uses them (`k_hit_rule_lethal_regions`).
In `damage_apply_to_body` it empties the body at once. Three things follow from the order above:

- While a shield covers the head and holds, there is no headshot, because nothing reaches the body.
- A shot that breaks the shield with something left over can still be one.
- In a campaign the players themselves are exempt.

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

When nothing is left, `object_mark_body_depleted` sets `body_depleted`, once. An occupied vehicle waits
for that until its last rider dies. If the riders get out alive, it lives on with at least a quarter of
its body (`damage_on_vehicle_exit`). The model or a script can forbid death. The body then stops just
above zero.

The outcome goes into a `s_damage_report`. The unit picks a flinch or a death from it, and
`damage_apply_aftermath` does the rest: the push, the score and `unit_on_damaged`. For a dead unit
`unit_on_death` lets go of the player or the actor, drops the weapons and scatters the grenades.
A creature has [a countdown of its own](creature_death.md).

`game_engine_score_unit_death` decides whose kill it is. If the last hit came from an enemy player, it
is that player's. If not, for example when a place of the level killed, the most damage decides among
those who hit within the last 6 seconds: the enemies, and the player behind the last hit. An assist
takes more than 40 percent of the killer's damage. A driver gets one for the kill of a passenger.

## What goes over the network

- In every type of multiplayer game the host decides (`_session_simulation_distributed`). The code has
  a second kind, in which every machine works out every hit itself (`_session_simulation_synchronous`).
  It is meant for a campaign, but a campaign starts on one machine only
  ([`network_session_start_game`](../../src/network/network_session_start_game.cpp)).
- A guest's machine shows its own shots, but they do no damage there. The host has the shot too and
  works out the hit.
- A blow is different. The machine of the player who strikes says whom it hit
  (`simulation_event_request_melee_damage` in [object_attachment.cpp](../../src/objects/object_attachment.cpp)). The
  host checks that the attacker is alive and applies the damage.
- The host sends shield and body as 8 bits each, and one more bit that says whether it may fill
  ([`simulation_object_write_update`](../../src/network/simulation/simulation_objects.cpp)). With that bit the guest's machine
  runs the filling by itself until the next message.
- A second message tells how the hit looked: the definition, the attacker, the direction, the amounts
  and the flinch
  ([`simulation_event_send_damage_aftermath`](../../src/network/simulation/simulation_event_senders.cpp)). It kills nobody.
  Death comes with the state of the object, and `damage_force_object_death` plays it out.

[Damage that goes wrong](original_faults.md#weapons-and-damage) has the cases where the numbers are off.
