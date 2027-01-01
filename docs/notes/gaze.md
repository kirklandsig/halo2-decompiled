# Aim and gaze

`actor_resolve_direction` calculates where to look or aim. For a current target in sight
or just lost, the actor looks at a player-controlled unit's eyes or another target's sight
point. It aims at a marker on the target's root object or, failing that, the torso.

A direct request to look at an object bypasses the actor's observations. For a unit it
uses the eyes if a player controls it and the head otherwise. A request through a prop
reference, the actor's record of an object, uses the same rule while the unit is in sight
or just lost.

For an older observation, both aim and gaze need a recorded sample. An explicit prop
reference also needs a state of at least `_prop_perceived`. Aim uses the last recorded
path position. Gaze predicts the standing eye position for a living biped without a
parent, shifts the head position for another unit and uses the present center of the
bounds for another object.

To aim at a point, the actor tries the active weapon's first barrel. If that fails, it aims
straight from the origin supplied by `actor_get_aim_origin`. This can be the muzzle, the
unit's eyes or its recorded head position. Gaze and unarmed aim start at the actor's head.

For an actor outside a swarm, `actor_run_behavior_tick` calls `actor_update_looking` after
movement and before weapon fire. Without character looking settings, both directions stay
forward.

In cover, the actor takes its horizontal aim from the head marker if available and looks along its aim.
Otherwise a burst at a target takes priority unless the actor ignores the firing direction.
Below alert activity (`_activity_alert`, mode 4), a temporary override comes next.
Otherwise the actor uses its aiming mode.

An override needs time left on its timer. In aiming mode 4 (`_actor_aim_to_fire`) or higher it also needs priority
1 or higher. Outside cover it can direct gaze even during a burst or at activity mode 4
and above.

The aiming cone limits the angle from the actor's forward direction. Only flying actors
include pitch in this test. Free turns, resolved aim overrides and default path aim bypass
it. A missing or rejected aim falls back to `reference_facing`, the direction the body
should face.
A peeking actor with a resolved aim in modes 2 through 4 keeps it even outside the 45° cone.
Unless free to turn, it requests an exit if the animation allows a new action.

Airborne actors, bipeds in vertical animation and actors whose animation blocks a new action
cannot choose idle directions. Neither can moving actors at activity mode 4 or above.

An idle update renews aim when its timer expires or its direction exceeds the applicable
yaw or pitch limit by more than 0.01 radians. A free turn skips the limit test. Renewing
aim also resets both timers and copies aim to gaze. A gaze update can then renew gaze
alone if its timer expires or it fails the limit test.

Before these tests, an idle aim update can turn both directions toward an opening. The
actor must be free to turn and able to update its path. `actor_find_open_direction` needs
a grounded actor outside a vehicle, a valid path sector and a horizontal facing direction.
If the path ahead is blocked within 1.25 units, it compares eight rays up to 5 units long.
It favors openings near the facing direction, but only reports a turn beyond about 45°.

In default looking mode (0) at alert state 3 or higher, `actor_is_looking_at_target` returns
the result of `actor_is_aiming_at_target`. That test requires active aim in aiming mode 2
or higher. The aim must request the current target (direction type 2) or its prop reference
(type 1 with `aiming_prop_ref_index` equal to `current_target_prop_ref_index`).

In requested looking mode (2), the gaze test checks the request directly. It accepts type 2
or type 1 with `looking_prop_ref_index` equal to `current_target_prop_ref_index`.
All other cases return false. Neither test requires a current target or compares the
final direction with the direction to the target.

When looking settings exist but neither direction uses an idle choice,
`actor_reset_idle_directions` gives both timers one second in ticks and sets both idle
directions to forward with type 4 (a vector).

A driver can take the aiming limit from the character's vehicle settings. A passenger
with a seat index uses the wider side of the seat's yaw range.

When choosing a random idle aim around the horizontal facing, the actor uses the
character's aiming yaw and pitch limits. It also caps pitch at `g_actor_idle_look_pitch_limit`.
A gaze update can instead choose a new idle aim around the current aim. It uses both
yaw limits for that sweep. A glance around the idle aim uses the negative yaw limit
on both sides. Both choices use the alert yaw settings in activity mode 4 and the
idle settings in all others.

The three mutable angular limits `g_actor_idle_look_pitch_limit`,
`g_actor_idle_look_yaw_range`, and `g_actor_idle_look_pitch_range` start at 10°, 10° and 5°,
stored in radians.

[actor_aim_and_gaze.cpp](../../src/ai/actor_aim_and_gaze.cpp) · [actor_lifecycle.cpp](../../src/ai/actor_lifecycle.cpp) · [actor_unit_management.cpp](../../src/ai/actor_unit_management.cpp)
