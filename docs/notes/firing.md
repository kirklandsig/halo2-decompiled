# Firing at a moving target

Follow `actor_update_weapon_fire` from the decision to fire to the direction of a shot. A
pending grenade attempt takes priority over gunfire. The ordinary firing path checks the
inhibit timer, stance and stun state. A point target can bypass the paired aim and gaze tests.
The safety check uses the first barrel's projectile even for secondary fire. If its
`hazard_radius` is positive, a friend within that radius plus one unit of the aim point
prevents firing.

The firing pattern separates two corrections. Tracking moves the base point part of the way
toward the observed target. Lead uses the target's velocity multiplied by the estimated flight
time for the selected barrel. The actor scales that displacement by `lead_fraction`. A
stationary target can still need tracking, but its velocity contributes no lead.

The actor adds the changing burst offset to the base point. If the aim point is too close,
the actor pushes it out to minimum range unless it coincides with the origin.

`actor_aim_weapon_barrel` calculates the launch direction. Even for an arcing shot,
`ai_firing_line_is_clear` checks for friendly bipeds along the straight line from the shot
origin to the adjusted aim point. The earlier visibility test starts at the head.

A clear line resets `blocked_ticks` and selects primary or secondary fire. A blocked line
increments that counter up to 60 seconds in ticks. It also extends the burst by one tick.

In campaign, modifier 13 doubles the primary fire rate for enemies of team 1.

[ai.cpp](../../src/ai.cpp) · [actor_firing_update.cpp](../../src/actor_firing_update.cpp)
