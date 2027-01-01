# What an actor remembers

An actor can learn about an object without seeing it. Nearby actors on the same team form
a group called a clump. The clump shares a record called a prop for each known object or
swarm. Each actor gets its own reference to the prop if the pool has room.

Even with a report from another actor, `actor_update_object_knowledge` needs the listener's
own prop reference. If the caller supplies none, the function tries to find or create one.
It returns false only if that fails.

The observation holds position and velocity. For allies, projectiles and untracked props,
the listener uses the clump's observation. Otherwise it uses its own copy. An actor that
tracks a prop also has a tracking view. It holds the remembered position, search direction
and time left.

The actor skips observation and timer updates for a prop it perceives (state 1) or has
just lost (state 2). For an unnoticed prop (state 0), it first calls `actor_notice_prop`.
`actor_notice_prop` sets state 1 and samples motion even if there is a report. It can
also allocate a tracking record and move the observation into the actor's own record.
The actor therefore looks up the observation and tracking view again.

The next steps require `prop_ref_can_be_remembered`. A tracked prop qualifies unless
its actor is a mounted weapon or a passenger who is not a gunner. An untracked prop
qualifies only if a player controls it and it is not hostile.

On first notice `actor_remember_prop` sets state 3. If there is a tracking view, it
saves the position and resets the search before the listener processes the report.

The listener copies a report only if the reported observation is a separate record with a
later `sample_ticks` value than its own. On first notice it has usually just sampled the
object itself and copies nothing. If both actors have tracking views, it also copies the search
direction. It recalculates the distance from its own point of perception if available.
Without a report, this step samples motion only if the stored observation predates the
current tick. It requests a tracking update if it can find the point of perception.

The `s_actor_object_observation` record is `0x6c` bytes long. Its `velocity` starts at `0x1c`,
its `location` at `0x28` and its `sight_point` at `0x30`. The tracking view starts at `0x70`
in `s_prop_tracking`. Within `s_prop_tracking_view`, `target_score` starts at `0x3c` and
`interest` at `0x40`.

If the prop qualifies for memory and has a tracking view, the actor refreshes the timer
to 30 seconds in game ticks, even if the report is stale. Except on first notice, the search resets if there is no
remembered position or the observed position falls outside a sphere centered on it.

The radius depends on the distance from the actor to the prop. It is 1.5 units for the
first 10 units of distance and grows by half a unit for each additional unit. The code
compares squared distances. A point on the boundary leaves the search alone.

This reset points the search from the remembered position toward the observed one.
With no remembered position the direction is zero. The actor then stores the observed
position as the remembered one.

Outside states 1 and 2, `knowledge_type` 2 (`_knowledge_heard`) calls
`actor_announce_heard_prop` even if the prop cannot be remembered. It requests a
spoken line only if the actor belongs to a group that has not spotted an enemy since it was
last idle. The line depends on whether this is the first notice.

A tracked prop gets a fresh target score even in states 1 and 2.

See also [how the actor leads a moving target](firing.md).

[actor_object_knowledge.cpp](../../src/ai/actor_object_knowledge.cpp) · [actor_props.cpp](../../src/ai/actor_props.cpp) · [props.h](../../include/ai/props.h)
