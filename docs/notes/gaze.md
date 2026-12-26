# Aim and gaze

`actor_resolve_direction` calculates where to look or aim. For a recent sighting of the
current target, the actor looks at a player's eyes or another target's sight point. An
explicit request to look at a unit uses its eyes or head.

To aim at a point, the actor tries the active weapon's first barrel. If that fails, it aims
straight at the point from the weapon origin. An unseen target can supply its last known
position.

Without character looking settings, `actor_update_looking` leaves both directions forward. For
aim it considers cover, firing, an eligible override and the aiming mode in that order. A gaze
override can still apply while firing or at activity state 4 and above. An aim outside the
cone usually falls back to `reference_vector`. An actor peeking from cover can keep the aim in
modes 2 through 4 and request a change of pose.

Idle aim and gaze renew when their timers expire or their directions leave the look limits. When
the path ahead is blocked within 1.25 units, `actor_find_open_direction` compares eight rays up
to 5 units long. It favours openings near the facing direction, but only reports a turn beyond
about 45 degrees.

In default looking mode (0) at alert state 3 or higher, `actor_is_looking_at_target` returns
the result of `actor_is_aiming_at_target`. In requested looking mode (2), the actor must
look at the current target (direction type 2) or name its prop reference explicitly
(direction type 1 with `looking_prop_ref_index` equal to `prop_ref_index`).

`actor_reset_idle_directions` gives both timers one second in ticks and sets both
directions to forward with type 4. A driver can take the aiming limit from the character's
vehicle settings. A passenger uses the wider side of the seat's yaw range. Activity state
4 selects the moving angles for idle aim and gaze.

The three mutable angular limits `g_actor_idle_look_pitch_limit`,
`g_actor_idle_look_yaw_range`, and `g_actor_idle_look_pitch_range` start at 10°, 10° and 5°,
stored in radians.

[actor_aim_and_gaze.cpp](../../src/actor_aim_and_gaze.cpp)
