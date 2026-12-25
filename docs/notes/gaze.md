# Aim and gaze

`actor_resolve_direction` answers different questions for the eyes and the weapon. For a look at
a unit it finds the eyes or head. For a shot it solves for the active weapon's barrel. An unseen
target can supply its last known position.

Without character looking settings, `actor_update_looking` leaves both directions forward. For
aim it considers cover, firing, an eligible override and the aiming mode in that order. A gaze
override can still apply while firing or at activity state 4 and above. An aim outside the
cone usually falls back to `reference_vector`. An actor peeking from cover can keep the aim in
modes 2 through 4 and request a change of pose.

Idle aim and gaze renew when their timers expire or their directions leave the look limits. When
the path ahead is blocked within 1.25 units, `actor_find_open_direction` compares eight rays up
to 5 units long. It favours openings near the facing direction, but only reports a turn beyond
about 45 degrees.

The test for looking at a target can itself use aim. In looking mode 0 at alert state 3 or
higher, `actor_is_looking_at_target` returns the aiming test. In mode 2 direction type 2
qualifies, as does type 1 when the prop indices agree.

`actor_reset_idle_directions` gives both timers one second in ticks and sets both
directions to forward with type 4. A driver can take the aiming limit from the character's
vehicle settings. A passenger uses the wider side of the seat's yaw range. Activity state
4 selects the moving angles for idle aim and gaze.

The three mutable angular limits `g_actor_idle_look_pitch_limit`,
`g_actor_idle_look_yaw_range`, and `g_actor_idle_look_pitch_range` start at 10°, 10° and 5°,
stored in radians.

[actor_aim_and_gaze.cpp](../../src/actor_aim_and_gaze.cpp)
