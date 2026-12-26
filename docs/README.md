# Reading the game

Start with [Reading the source](READING_THE_SOURCE.md) to find a function, follow a name or read a record.
For a particular part of the game, choose a note below. Each links to the files it describes.
[Where the notes come from](notes/SOURCES.md) names their first authors and sources.

## Guides

- [Start here](START_HERE.md) covers setup and a first contribution.
- [Recompiling](RECOMPILING.md) explains the whole game build and its remaining gaps.
- [Native port](../port/README.md) covers building and running the game on a computer.
- [Decompiling](DECOMPILING.md) explains the byte comparison and how to check an edit.
- [Matching with lanes](MATCHING_WITH_LANES.md) shows how to divide near misses among agents, score variants and check for lost matches.
- [ByteMatch](DECOMP_DEV.md) explains how the inventory becomes a progress report.
- [Post-mortem](POSTMORTEM.md) describes how the last functions came to match.

[Renames](RENAMES.tsv) maps old names to current ones. [Progress](PROGRESS.md) and [scores](scores.csv) record the work.
The [function inventory](../config/functions.csv) has each function's address, size, owner, source file and match status.
The original [design](history/2026-10-01-project-setup-design.md) and [plan](history/2026-10-01-project-setup-plan.md) describe the first tools.

## The whole game

- [Faults of the original game](notes/original_faults.md) · What the shipped game does wrong, and which faults the port mends.

## Characters

- [What an actor remembers](notes/actor_memory.md) · How reports from other actors affect a search.
- [Aim and gaze](notes/gaze.md) · Why a unit can look and shoot in different directions.
- [Firing at a moving target](notes/firing.md) · How tracking, lead and a clear line of fire affect a burst.
- [Path search and obstacle markers](notes/paths.md) · How the game compares routes, chooses a vault marker and lines up two animations.
- [Walking and jumping](notes/walking.md) · When a biped slows down, turns or leaves the ground.
- [Footsteps](notes/footsteps.md) · How animation frames, speed and blending select an effect.
- [Player input and unit actions](notes/actions.md) · How one press is consumed and how an action continues.
- [Creature death](notes/creature_death.md) · Why a lethal hit can leave a countdown.
- [Recorded animation playback](notes/recorded_animation.md) · How two formats encode the delay before an event.

## Objects

- [The object tick](notes/object_tick.md) · Why carriers update before riders and some objects wait.
- [Object storage and debris](notes/object_memory.md) · When objects move in memory and how cleanup decides to continue.
- [Object positions and parents](notes/object_positions.md) · How to find a world transform, velocity or nearby object.
- [Crates and equipment](notes/crates_and_pickups.md) · How placement affects motion and where a pickup sound comes from.
- [Switches and light fixtures](notes/devices.md) · What a touch requests and what a fixture copies from the map.
- [From trigger to projectile](notes/weapons.md) · Why spending ammunition and spawning a shot are separate.
- [Flags and bombs](notes/flags_and_bombs.md) · When an objective returns and which players see a warning.
- [Multiplayer results](notes/multiplayer_results.md) · Why player views start four bytes into the entries array.

## Physics

- [Points in air and water](notes/bouncing_points.md) · How drag, buoyancy and bounces share a time step.
- [Antennas](notes/antennas.md) · How a chain follows a marker and catches up after a pause.
- [Cloth](notes/cloth.md) · How pins, links and wind shape a hanging surface.
- [Rigid bodies and joints](notes/joints.md) · How the game chooses a main body and when a joint to the world clears that choice.
- [From bodies to animation nodes](notes/poses_from_bodies.md) · Which parts of a pose physics can replace.
- [Contact impacts](notes/impacts.md) · Why two moving bodies can touch at speed without an impact.
- [Wheels and hover points](notes/wheels_and_hover_points.md) · How ground forces affect grip, engine load and the parking brake.

## Rendering

- [Axes and bounds](notes/axes_and_bounds.md) · How to read a rotation and enumerate the edges of a box.
- [Rotating directional lighting](notes/lighting_rotation.md) · How a rotation acts on each band of spherical harmonics.
- [Light and color at a surface](notes/surface_lighting.md) · Which samples are usable and when the game tries another ray.
- [Attached lights and liquid arcs](notes/lights_and_arcs.md) · How a marker drives a light or a strip of sprites.
- [Depth fading](notes/depth_ramp.md) · How sprites, fog and weather map depth to a fade.
- [Shattering a surface](notes/shattering.md) · How one hit spreads particles across neighboring faces.
- [Decal placement](notes/decals.md) · How the game chooses a projection and clips it across faces.
- [Contrail ribbons](notes/contrails.md) · How shader fields control sampling and which transform ribbons use.

## Sound

- [Sound scenery](notes/placed_sounds.md) · Where the map sets distance, height, cone angles and gain.
- [Looping sound tracks](notes/sound_tracks.md) · How loops start together, crossfade and add occasional sounds.

## Network

- [Finding games](notes/finding_games.md) · How the browser refreshes a host and reuses a full list.
- [Joining a game and choosing a host](notes/joining_games.md) · How message order differs from record order.
- [Channel bandwidth](notes/bandwidth.md) · How the observer decides whether a faster rate helps.
- [Finishing sign-in](notes/sign_in.md) · Which requests run only for a new sign-in.
- [Results servers](notes/results_servers.md) · How the game caches a list and registers one server's key at a time.

## Interface

- [Screen rectangles](notes/screen_quads.md) · How the request selects textures, colors and vertex data.
- [Language and text comparison](notes/language.md) · When the game asks the console and how it compares letters.

## The compiler

- [Calling conventions](DECOMPILING.md#when-the-signature-and-the-call-disagree) explains why an unused argument can survive a link.
- [Operand order and storage](C2_ORDER_RULES.md) explains register ties, expression order and stack slots.
- [Inlining](INLINE_LIMIT.md) shows how the linker decides which calls to expand.
