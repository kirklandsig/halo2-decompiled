# What an actor remembers

An actor can learn about an object without seeing it. In `actor_update_object_knowledge` the
actor needs its own reference to the object, called a prop reference, even when another actor supplies the observation. Failure to
get that reference is the only false return.

Outside states 1 and 2, a newer report can replace the stored observation. Without a report the
actor samples motion only if its observation predates the current tick. The two records have different jobs. The observation holds
position and velocity. The tracking view holds the remembered position, search direction and
time left.

The offsets here are relative to separate records. The `s_actor_object_observation` record is `0x6c` bytes. Its
`velocity` starts at `0x1c`, its `location` at `0x28` and its `sight_point` at `0x30`. The
tracking view starts at `0x70` in `s_prop_tracking`. Within that `s_prop_tracking_view` `target_score` starts at
`0x3c` and `interest` at `0x40`.

For a prop the actor can remember, the timer gets 30 seconds in game ticks. On an existing
track the search resets if there is no remembered position or the object moves beyond a
radius. That radius is 1.5 units up to a distance of 10. Each additional unit of distance
adds half a unit to the radius. The code compares squared distances, so a point exactly on
the boundary leaves the search alone.

A reset points the search from the old position toward the new one. With no old position
the direction is zero. Type 2 announces a sound. A tracked prop gets a fresh target score
even in states 1 and 2.

See also [how the actor leads a moving target](firing.md).

[actor_object_knowledge.cpp](../../src/actor_object_knowledge.cpp) · [props.h](../../include/props.h)
