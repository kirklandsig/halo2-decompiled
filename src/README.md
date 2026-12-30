# The game's source: a map of the folders

Each folder's page explains the subject and lists its sources and [headers](../include/README.md).
For `physlib_`, see [the game's calls](physics/README.md) and [the library](physics_library/README.md).

## You want to know how ...

| Question | Where to read |
| --- | --- |
| one tick fits into a frame | [From input to the picture](main/README.md) in a solo campaign |
| the game makes, moves and removes an object | [Follow a projectile](objects/README.md#one-projectile-from-creation-to-removal) |
| the game shares out memory | [What stays in memory and what goes with the map](memory/README.md) |
| a level loads as you walk | [Reading ahead and changing sections](maps/README.md#loading-as-you-walk) |
| a character decides what to do | [From senses to controls](ai/README.md) and [how the actor chooses](ai/behaviors/README.md) |
| a player's jump works | [characters](characters/README.md#how-does-a-players-jump-work), above all [bipeds.cpp](characters/bipeds.cpp) |
| a bullet hits | [weapons](weapons/README.md#how-does-a-bullet-hit): [projectiles.cpp](weapons/projectiles.cpp), then [damage.cpp](weapons/damage.cpp) |
| a grenade sticks | [The surface, the attachment and the fuse](weapons/README.md#how-does-a-grenade-stick) |
| a shield starts to recharge | [What resets the wait](../docs/notes/damage_and_shields.md#how-a-shield-fills-up-again) |
| a melee hit from behind kills | [The attacker's aim and the victim's gaze](../docs/notes/damage_and_shields.md#a-melee-hit-from-behind) |
| two shooters share credit | [Who gets the kill and the assist](../docs/notes/damage_and_shields.md#who-gets-the-kill) |
| a match counts points and decides who wins | [Scoring and round limits](game_rules/README.md#how-a-match-counts-its-score) |
| a checkpoint keeps the state of play | [What the game copies](../docs/notes/saving_and_checkpoints.md#what-a-checkpoint-keeps) |
| a saved campaign is loaded | [saves](saves/README.md#how-a-saved-campaign-is-loaded): [game_state_memory.cpp](saves/game_state_memory.cpp) |
| an enemy spots you | [From a clear view to first notice](ai/README.md#how-does-an-enemy-spot-you) |
| an enemy takes cover | [Deciding to hide and when to leave](ai/behaviors/README.md#how-an-enemy-decides-to-take-cover) and [scoring hiding places](ai/fighting_places/README.md#what-makes-a-good-hiding-place) |
| the physics finds a contact | [physics_library/overlaps](physics_library/overlaps/README.md#how-does-the-physics-find-a-contact), then [physics_library/contacts](physics_library/contacts/README.md) |
| a vehicle drives or flies | [From controls to motion](vehicles/README.md#how-it-works) |
| the game detects an overturned vehicle | [The angle test](vehicles/README.md#when-is-a-vehicle-overturned) |
| a level script starts a scene | [Cutscenes and AI scenes](scripts/README.md#how-does-a-script-start-a-scene) |
| time passes in the game | [main](main/README.md): [game_loop.cpp](main/game_loop.cpp) runs the ticks, [game_options_defaults.cpp](main/game_options_defaults.cpp) says how long one lasts |
| a dead player comes back | [players](players/README.md#how-it-works) for the new body, [game_rules](game_rules/README.md#before-and-between-points) for the wait in a match, [saves](saves/README.md#how-a-revert-works) for the way back to a checkpoint |
| machines in one game stay in step | [network/simulation](network/simulation/README.md) |
| a picture is drawn | [The game's passes](rendering/README.md#how-it-works) and [the port's device](../port/graphics/README.md#how-a-frame-is-drawn) |

[Where do I find ...?](../docs/README.md#where-do-i-find-) answers many more, word by word.

## The folders

| Folder | What is in it |
| --- | --- |
| [main](main/README.md) | Startup, the frame loop, and the tick, the step in which the game moves on |
| [players](players/README.md) | Who plays: controllers and input, spawning and coming back, picking up and using things, aim assistance |
| [characters](characters/README.md) | The bodies that players and the AI control: walking, jumping, actions, animation, seats |
| [vehicles](vehicles/README.md) | Wheels, hover points, steering, flight and turning a vehicle upright |
| [weapons](weapons/README.md) | Weapons, projectiles and grenades, damage and shields, items |
| [cameras](cameras/README.md) | Each player's view, and the arms and weapons seen in first person |
| [ai](ai/README.md) | Characters that the game controls: their senses, aim and fire. Below it [behaviors](ai/behaviors/README.md), [fighting_places](ai/fighting_places/README.md) (places to fight from and to hide in), [movement](ai/movement/README.md), [speech](ai/speech/README.md), [squads](ai/squads/README.md) and [swarms](ai/swarms/README.md) |
| [game_rules](game_rules/README.md) | The rules of a match and of the campaign: rounds, scores, flags, who may come back and when, difficulty |
| [objects](objects/README.md) | What all things in a level share, and doors, lifts, switches, crates and scenery |
| [maps](maps/README.md) | Levels, their map files and sections |
| [scripts](scripts/README.md) | The scripts of a level, its cutscenes and trigger volumes |
| [saves](saves/README.md) | Profiles, saved games, checkpoints and the stored state of a running game |
| [physics](physics/README.md) | The game's side of the physics: the bodies of its objects, tests against the level |
| [physics_library](physics_library/README.md) | The physics library: shapes, contacts, joints and the step of the physics world |
| [animation](animation/README.md) | Playing, blending and decoding animations |
| [rendering](rendering/README.md) | Drawing the level: views, visibility, light, shadow, fog and textures |
| [effects](effects/README.md) | Particles, decals, trails, cloth, wind and what shakes or colors a player's view |
| [sound](sound/README.md) | Sounds, music and voices, from a request to the [port's mixer and speakers](../port/sound/README.md#how-it-works) |
| [menus_and_screens](menus_and_screens/README.md) | Menus and windows. Below it [hud](menus_and_screens/hud/README.md), the display during play, and [text](menus_and_screens/text/README.md), fonts and languages |
| [network](network/README.md) | Connections, sessions and messages. Below it [online](network/online/README.md), the online service, and [simulation](network/simulation/README.md) |
| [memory](memory/README.md) | Allocators and the stages of the game's memory |
| [base](base/README.md) | Record pools, strings, files, compression. Below it [math](base/math/README.md) |
| [stubs](stubs) | Stand-ins for library functions outside this source, for the byte comparison alone |
