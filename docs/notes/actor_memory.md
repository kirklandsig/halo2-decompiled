# What an actor remembers

An actor can learn about an object without seeing it. Even with a report from another actor,
`actor_update_object_knowledge` needs the actor's own reference to the object. This is a prop
reference. The function returns false only if it cannot get one.

States 1 and 2 skip observation and timer updates. In state 0 the actor notices the prop
first. Updates require `prop_ref_can_be_remembered`. A newer report can replace the stored
observation. Without a report the actor samples motion only if its observation predates the
current tick.

The observation holds position and velocity. The tracking view holds the remembered position,
search direction and time left.

The `s_actor_object_observation` record is `0x6c` bytes long. Its `velocity` starts at `0x1c`,
its `location` at `0x28` and its `sight_point` at `0x30`. The tracking view starts at `0x70`
in `s_prop_tracking`. Within `s_prop_tracking_view`, `target_score` starts at `0x3c` and
`interest` at `0x40`.

A timer refresh gives the actor 30 seconds in game ticks. On an existing track the search
resets if there is no remembered position or the object moves beyond a radius. That radius is
1.5 units up to a distance of 10. Each additional unit of distance adds half a unit to the
radius. The squared distance must exceed the squared radius. A point on the boundary leaves
the search alone.

A reset points the search from the old position toward the new one. With no old position the
direction is zero. Outside states 1 and 2, a `type` argument of 2 announces a sound. A tracked
prop gets a fresh target score even in states 1 and 2.

See also [how the actor leads a moving target](firing.md).

[actor_object_knowledge.cpp](../../src/actor_object_knowledge.cpp) · [props.h](../../include/props.h)
