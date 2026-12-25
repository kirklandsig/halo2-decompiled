# Firing at a moving target

Follow `actor_update_weapon_fire` from the decision to fire to the direction of a shot. A
pending grenade attempt takes priority over gunfire. The ordinary firing path checks the
inhibit timer, stance and stun state. A point target can bypass the paired aim and gaze tests.
A positive safety radius prompts a search for friends near the aim point with an extra unit of
clearance.

The firing pattern separates two corrections. Tracking moves the base point part of the way
toward the observed target. Lead uses the target's velocity multiplied by the estimated flight
time for the selected barrel. The actor scales that displacement by `lead_fraction`. A
stationary target can still need tracking, but its velocity contributes no lead.

The actor adds the changing burst offset to the base point. It calls `actor_aim_weapon_barrel`
and tests the firing line with `ai_firing_line_is_clear`. This test checks friendly bipeds
along the shot from its origin. The earlier visibility test starts at the head.

If the aim point is too close, the actor pushes it out to minimum range unless it coincides with
the origin. The final rate also depends on the game. In campaign, modifier 13 doubles the
primary fire rate for enemies of team 1.

The final firing line runs straight from the origin to the aim point even when the launch
direction follows an arc. A clear line resets `blocked_ticks` and selects primary or secondary
fire. A blocked line increments that counter up to 60 seconds in ticks. It also adds one tick
to the burst timer, extending the burst.

[ai.cpp](../../src/ai.cpp) · [actor_firing_update.cpp](../../src/actor_firing_update.cpp)
