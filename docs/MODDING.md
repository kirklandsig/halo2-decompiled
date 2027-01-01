# Make a mod in a fork

[This project keeps the original game](../README.md#what-this-repository-is-for).
Fork it, clone **your fork** and run these commands at its root.
Here `origin` is your fork and `upstream` is the original project.

    git switch -c mod
    git remote add upstream https://github.com/kirklandsig/halo2-decompiled.git

On 64-bit x86 Linux, install [the build tools](../port/docs/building.md#the-tools).
Build once before editing and again after each change. You need no game files for this step.

    python3 port/link.py --tag mod --game-opt 2 --port-opt 3 --reuse --jobs 8

Look for `build/port/mod/image-run.elf`. See [other builds](../port/docs/building.md) for Windows, Android and the Mac.

[Find a rule](README.md#where-do-i-find-) in `src/`. The headers in `include/` describe
[tags](READING_THE_SOURCE.md#tags), records whose values come from the map.

- **Higher jumps.** In [`biped_apply_takeoff_velocity`](../src/characters/bipeds.cpp),
  add `jump *= 1.25f;` inside `if (biped->player_index != NONE)` before the stun penalty.
  This raises the player's [target takeoff speed](../src/characters/README.md#how-does-a-players-jump-work) by 25%.
- **Twice the magazine.** In [`cache_files_load_map`](../src/maps/map_tags_and_load_progress.cpp),
  after setting `g_globals_tag`, check for a multiplayer map. Use `multiplayer_starting_weapons.h`
  and follow [`multiplayer_weapon_from_setting`](../src/game_rules/multiplayer_starting_weapons.cpp)
  to get the tag index for `_listed_weapon_battle_rifle`. Skip missing tags or magazines.
  In the [weapon definition](../include/weapons/weapon_definition.h), double `magazines[0].rounds_loaded_maximum`
  once per load. All copies share it. Set `rounds_reloaded` to that capacity so
  [`weapon_magazine_load_rounds`](../src/weapons/weapons.cpp) can fill it from reserves. This leaves `initial_rounds` unchanged.
- **Deaf enemies.** In campaign, test the listener's team against `k_ai_player_team` with `game_is_team_hostile`
  (`game_allegiances.h` and `ai_team_sides.h`). For a hostile listener, return `_detection_none`
  from [`prop_rate_audibility`](../src/ai/actor_props.cpp) before it scores gunfire.
  Also return `false` from [`ai_event_actor_can_hear`](../src/ai/ai_event_dispatch.cpp)
  to block reports of shots and explosions. Sight and messages can still alert them.

[Compare the two runs](../port/docs/playing.md#try-a-mod). To undo a trial, review `git diff`,
use `git restore -p` to discard just the unstaged edits you choose and rebuild.

**To keep up with the original**, commit your work on `mod`. With a clean tree on that branch,
run `git fetch upstream`, then `git merge upstream/main`. Resolve any conflicts, rebuild and
test again before `git push -u origin mod`.
