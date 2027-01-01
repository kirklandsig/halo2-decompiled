# The game's headers

Look under the same folder name as in `src/`. For example, `src/weapons/projectiles.cpp` has its header at
`include/weapons/projectiles.h`. The [map of the folders](../src/README.md) says what each subject is.
The matching folder's page in `src/` lists the headers, including those shared by several source files.

In `src/` and `include/`, an `#include` gives a header's name without a folder. No two headers here share a name.
[Reading the source](../docs/READING_THE_SOURCE.md#where-to-start) shows how to find one by name.

## The records to know first

A record groups related fields in a struct, class or union. These are useful places to start:

| Record | What it describes |
| --- | --- |
| `s_object_common_datum` in [object_datum.h](objects/object_datum.h) | Fields all objects share, including position, velocity and a parent index |
| `s_unit_record` in [unit_record.h](characters/unit_record.h) | A unit, the body that a player or the AI controls, with its weapons, aim and health. A biped and a vehicle add fields of their own |
| `s_player_datum` in [player_datum.h](players/player_datum.h) | A player, who can have a unit or wait for the next one |
| `s_player_action` in [player_action.h](players/player_action.h) | What a player wants in one tick, a step of the game's clock |
| `s_actor_view` in [actor_datum.h](ai/actor_datum.h) | An actor, the mind that controls a unit or leads a swarm |
| `s_weapon_definition` in [weapon_definition.h](weapons/weapon_definition.h) | The settings that all copies of a weapon share |
| `s_projectile` in [projectile_datum.h](weapons/projectile_datum.h) | A shot or thrown grenade, even after it sticks |
| `s_damage_event` in [damage_event.h](weapons/damage_event.h) | A hit or blast on its way to what it hurts |
| `s_game_variant` in [game_variant_validation.h](game_rules/game_variant_validation.h) | The rules chosen for a match |
| `s_current_game` and `s_loaded_scenario` in [globals.h](main/globals.h) | The running game, and the level with all that it places |
| `c_network_game_session` in [network_session_records.h](network/network_session_records.h) | A group of machines that play together, with its players and settings |
| `c_physlib_world` in [physlib_world.h](physics/physlib_world.h) | The world of the physics library, with its groups of active, sleeping and fixed bodies |
| `s_record_pool` in [data_array.h](base/data_array.h) | A pool of fixed-size records and how to walk through it |
| `point3f`, `vector3f` and more in [real_math_types.h](base/math/real_math_types.h) | Points, vectors, colors and transforms |
