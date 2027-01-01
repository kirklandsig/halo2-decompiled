# Squads, orders and scripts

The scenario, the map's list of what is in it, puts characters into squads. A squad has members, vehicles and starting
locations. Squads can belong to groups, and groups to larger groups. An order tells a squad or a group in which areas to
fight, which behaviors are allowed and which script to start. A command script is more direct: it gives one actor, the
mind of a character, one task after another.

## How it works

1. **Setup.** [`squad_load_scenario_definitions`](squad_management.cpp) creates the squads and groups for a map.
   [`squad_spawn`](squad_management.cpp) creates members and vehicles at starting locations, at the start of the map or
   when a script asks. A specific location allows at most one try. Otherwise, without an explicit count,
   `squad_spawn` uses the scenario count for the difficulty. A vehicle placed in the level
   can take over and let the actor out when it is ready.
2. **The clock.** [`squad_update_all`](squad_management.cpp) runs in each AI tick and spreads its work. Once a second it
   wakes and suspends squads. Every two seconds it adds up the groups and looks at the orders. Every half second it
   counts an active squad again.
3. **New orders.** An order lists transitions to other orders.
   [`ai_order_choose_transition`](ai_triggers_and_scenes.cpp) tests their triggers: how many are left, how healthy they
   are, how old the order is, whether a player stands in a marked place.
   [`squad_group_evaluate_orders`](squad_management.cpp) passes a change down to the groups and squads below. One that
   owns a protected order keeps it.
4. **Taking an order.** [`squad_set_orders`](squad_management.cpp) tells the members, starts the order's script and sets
   the behaviors that its style, a tag, allows.
5. **Scripts.** [`command_script_update_queue`](command_scripts.cpp) runs the first script in an actor's queue until it
   gives a task or waits. [`command_script_step_behavior`](command_scripts.cpp) carries the task out, some through a
   behavior, and [`command_script_apply_controls`](command_scripts.cpp) adds what the script says about aim, fire and
   crouching. A joint script directs up to ten actors with one thread. Danger or damage can end a script that allows it.
6. **Changing squads.** An actor that needs a new squad, as after leaving a vehicle, compares distances to squad areas
   ([`actor_update_squad_reassignment`](squad_management.cpp)). It favors its own team and its return squad. It skips enemies.

## Where to start

- [scenario_squads.h](../../../include/ai/squads/scenario_squads.h) shows what a level stores about squads, orders and
  areas.
- [squad_management.cpp](squad_management.cpp) shows most of the rest. Begin with `squad_update_all` and `squad_spawn`,
  its last two functions.
- [`ai_scene_try_start`](ai_triggers_and_scenes.cpp) casts actors for a [scripted scene](../../scripts/README.md#how-does-a-script-start-a-scene).
  The same file tests the conditions for new orders.
- [`command_script_run_thread`](command_scripts.cpp) resumes the [script interpreter](../../scripts/README.md#how-it-works) for an actor.
- [fighting_places](../fighting_places/README.md) picks a place within the areas of an order.
- [scripts](../../scripts/README.md) has the script language and the commands that reach these functions.

## The files

### Squads and their members

| File | What it holds |
| --- | --- |
| [squad_management.cpp](squad_management.cpp) [.h](../../../include/ai/squads/squad_management.h) | Spawns squads, assigns members and vehicles and passes down orders |
| [squads.cpp](squads.cpp) [.h](../../../include/ai/squads/squads.h) | Visits squad members, unassigned actors and squads within a group hierarchy |
| [squad_initialization.cpp](squad_initialization.cpp) [.h](../../../include/ai/squads/squad_initialization.h) | Chooses a squad's first order and refreshes its activity, statistics and clumps |
| [squad_actor_placement.cpp](squad_actor_placement.cpp) [.h](../../../include/ai/squads/squad_actor_placement.h) | Applies character overrides and uses vehicle markers for spawn position and facing |
| [ai_squad_relocation.cpp](ai_squad_relocation.cpp) [.h](../../../include/ai/squads/ai_squad_relocation.h) | Moves units that cannot be active to free starting locations of their squad |

### Orders and scripts

| File | What it holds |
| --- | --- |
| [squad_group_transitions.cpp](squad_group_transitions.cpp) [.h](../../../include/ai/squads/squad_group_transitions.h) | Replaces a group's order, cancels pending changes and starts the order's script |
| [ai_triggers_and_scenes.cpp](ai_triggers_and_scenes.cpp) [.h](../../../include/ai/squads/ai_triggers_and_scenes.h) | Tests squad conditions, selects new orders and casts actors for scripted scenes |
| [actor_styles.cpp](actor_styles.cpp) [.h](../../../include/ai/squads/actor_styles.h) | Finds an actor's style, from its script or its squad's order |
| [command_scripts.cpp](command_scripts.cpp) [.h](../../../include/ai/squads/command_scripts.h) | Runs queued and shared scripts that direct actors and swarms |
| [command_script_targeting.cpp](command_script_targeting.cpp) [.h](../../../include/ai/squads/command_script_targeting.h) | Sets scripted targets, firing, movement, formations and vehicle speed |

### Records and declarations

| File | What it holds |
| --- | --- |
| [scenario_squads.h](../../../include/ai/squads/scenario_squads.h) | Squad starting locations, group orders, transitions, firing areas and positions |
| [script_order_checks.h](../../../include/ai/squads/script_order_checks.h) | Tells whether a script may order a behavior (PC version only) |
