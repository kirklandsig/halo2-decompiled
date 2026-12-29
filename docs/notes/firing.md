# Firing at a moving target

Follow `actor_update_weapon_fire` from the decision to fire to the direction of a shot. A
pending grenade attempt takes priority over gunfire, even if the attempt fails.

The actor counts down the firing inhibit timer before testing it. Gunfire requires an
expired timer, a usable weapon and a raised weapon animation. A crouching actor in a
vehicle or a stunned biped cannot fire. Timed primary fire needs no target.

For a burst, the actor must be aiming. A request to fire at a point skips the separate
tests for aiming and looking at the target. The actor first checks aim with the first
barrel. The check fails, and clears the target, only if the weapon has no barrel.

The blast check uses the first barrel's projectile even for secondary fire. A positive
`hazard_radius` sets a safety distance of that radius plus one world unit from the aim
point, before tracking and lead. A friend strictly inside that distance prevents firing.

The check visits nonhostile groups of actors, called clumps, whose centers are less than
six units beyond the safety distance. It tests each member's unit position, including the
shooter's own. If it finds no friend and the player team is not an enemy, it also tests
the center of each player unit's bounds.

For an observed object, the firing pattern separates two corrections to the point saved
at the start of the burst. Neither applies to a fixed point target.

Tracking takes the displacement from the saved point to the current observed aim point
and scales it by `tracking_fraction`. The actor skips tracking during scatter fire or if
the fraction plus the difficulty modifier is zero or less. The modifier affects only
that test.

Lead applies when `lead_fraction` is positive, even during scatter fire. The actor uses
the distance from the first barrel's aim check to estimate flight time for the selected
barrel. It adds the target's velocity times that flight time times `lead_fraction` to
the base point. A stationary target can still need tracking, but its velocity contributes
no lead.

The actor adds the changing burst offset to the base point. If the aim point is too close,
the actor pushes it out to minimum range unless it is less than 0.0001 world units
from the origin.

`actor_aim_weapon_barrel` calculates the launch direction for the selected barrel. Even
for an arcing shot, `ai_firing_line_is_clear` tests the straight segment from the shot
origin to the adjusted aim point. It skips the object excluded by the target observation.

Possible blockers include other bipeds on foot in the shooter's clump and perceived
nonhostile bipeds on foot with body vitality left. If the player team is not an enemy,
the check also includes player bipeds outside the shooter's vehicle.

The earlier visibility check uses the target's stored visibility when available.
Otherwise the actor tests sight from its head about three times a second. A burst
already in progress skips the visibility, range and aim tolerance requirements.

A clear line resets `blocked_ticks` and selects primary or secondary fire. A blocked line
increments that counter up to 60 seconds in ticks. It also extends the burst by one tick.

In campaign, modifier 13 doubles the primary rate in shots per second for enemies of
the player team (team 1). A rate below 0.0001 holds the trigger down. Otherwise the
actor converts the interval between shots to ticks and waits at least two ticks. While a
special shot is held back (`special_pending`), the actor instead holds the primary trigger
down and releases it on the tick that would fire.

[ai.cpp](../../src/ai/ai.cpp) · [actor_firing_update.cpp](../../src/ai/actor_firing_update.cpp)
