# Particles, decals, trails and other effects

An effect is a timed sequence of events at markers. Each marker gives a position and direction on a model or in the world.
Its events can play a sound, light the scene, leave a decal (a mark on a surface), throw out particles or do damage.
The folder also holds what objects trail or carry (contrails, antennas, cloth, arcs of liquid), the wind,
and what happens to a player's view, such as flashes and shakes.
The settings of each effect come from a tag, a record in the map file.

## How it works

1. **Start.** [`effect_new_from_parameters`](effect_instances.cpp) checks the source's range unless the caller forces
   creation. It sets the first event's delay twice, before and after setting up the markers.
   For a footstep, an item that lands or a particle that hits something,
   [`material_effects_play`](material_impact_response.cpp) chooses the effects and sounds by the material of the surface.

2. **Events.** In each game tick [`game_loop_tick_update`](../main/game_loop.cpp) calls
   [`effects_advance_tick`](effect_instances.cpp). An event waits for its delay, then lasts for its duration. When the
   delay ends, `effect_create_event_parts` makes its sounds, lights, decals, objects and damage at the markers.
   `effect_hide_or_end_unseen` hides an effect with no cluster. Outside cutscenes and sky attachments, the cluster
   must be visible locally for ordinary effects and in the shared view for deterministic ones.
   A hidden effect creates no parts and emits no particles.
   When it first hides the effect, the game calls `effect_finish` unless the caller renews the effect or named values
   on its object control it.

3. **Particles.** During the event, `effect_emit_event_particles` feeds the event's particle systems.
   A system has locations, a location has emitters and an emitter has particles.
   [`particle_emitter_update_emission`](particle_emitter_update.cpp) adds the emission rate times the elapsed time
   to a running count. Some emitters add to it only while empty. The emitter tries to create each whole particle
   and carries the remainder forward. A count of 0.9999 is enough for one.
   Once a frame, [`particle_systems_advance_roots`](particle_simulation_and_rendering.cpp) moves the particles and removes
   the dead ones. A finishing effect waits for its last system. Releasing an effect outright deletes its systems too.
   The [pools](particle_simulation_and_rendering.cpp) hold 128 systems, 256 locations, 256 emitters and 1,024 particles.
   [Spawning](particle_spawning.cpp) skips a particle if no slot is free. When all 256 effect slots are full,
   a forced deterministic effect can replace the first nondeterministic one in pool order ([`effects_delete_one_cosmetic`](effect_instances.cpp)).

4. **Everything else that moves.** When game time advances, [`game_loop_frame_update`](../main/game_loop.cpp)
   also advances contrails, decals, the wind and object widgets, which are antennas, cloth and liquids.

5. **Drawing.** For each view, [`render_queues_build`](../rendering/render_device.cpp) queues the lens flares, beams and
   particles of effects. [`contrails_queue_all_ribbons`](contrail_rendering.cpp) queues contrails with the transparent
   geometry. Decals have layers that the renderer draws between its passes.

6. **The player's view.** [`camera_effects_on_damage`](camera_effects.cpp) can start a flash, a kick and a shake after a hit.
   `camera_effects_update` counts them down each tick.

## Where to start

- [effect_instances.cpp](effect_instances.cpp) shows the life of an effect. Follow `effect_new_from_parameters` into
  `effect_advance_single`, then `effect_advance_events`.
- [particle_simulation_and_rendering.cpp](particle_simulation_and_rendering.cpp) shows how systems and their children
  live. A child system can outlive the particle that it follows.
- [particle_motion_rules.cpp](particle_motion_rules.cpp) shows gravity, wind, flocking and collisions of particles.
- [decal_placement.cpp](decal_placement.cpp) shows how a flat picture is cut to the faces that it covers.
- [object_widgets.cpp](object_widgets.cpp) shows how one object carries cloth, antennas and liquids.
- [camera_effects.cpp](camera_effects.cpp) shows how damage and scripts move a player's view.

[Rendering](../rendering/README.md) has the order of drawing and the particles of the weather.
[Weapons](../weapons/README.md) has hits and damage.
The notes cover [contact impacts](../../docs/notes/impacts.md), [decals](../../docs/notes/decals.md),
[shattering](../../docs/notes/shattering.md), [contrails](../../docs/notes/contrails.md),
[cloth](../../docs/notes/cloth.md), [antennas](../../docs/notes/antennas.md) and
[liquid arcs](../../docs/notes/lights_and_arcs.md).

## The files

### Effects, impacts and debris

| File | What it holds |
| --- | --- |
| [effect_instances.cpp](effect_instances.cpp) [.h](../../include/effects/effect_instances.h) | Plays timed events that create lights, sounds, decals, particles and damage at markers |
| [effects.h](../../include/effects/effects.h) | Definitions and live records for effects, events, markers, parts and particle systems |
| [effect_owner.h](../../include/effects/effect_owner.h) | Player, object and team credited for an effect |
| [effect_new_from_impact.h](../../include/effects/effect_new_from_impact.h) | Declares effect creation with six impact markers and an optional fallback marker |
| [material_impact_response.cpp](material_impact_response.cpp) [.h](../../include/effects/material_impact_response.h) | Plays the sounds and effects of a contact, chosen by material and inherited from parent materials |
| [breakable_surface_effects.cpp](breakable_surface_effects.cpp) [.h](../../include/effects/breakable_surface_effects.h) | Samples connected faces for fragments and plays an optional sound at their center |
| [material_effect_events.h](../../include/effects/material_effect_events.h) | Numbers what can happen to a surface: footsteps, impacts, sliding, rolling and projectile hits |

### Particle systems and emission

| File | What it holds |
| --- | --- |
| [particle_simulation_and_rendering.cpp](particle_simulation_and_rendering.cpp) [.h](../../include/effects/particle_simulation_and_rendering.h) | Creates, advances, queues and removes particle systems and their children |
| [particle_records.h](../../include/effects/particle_records.h) | Live particles and emitters, emitter shapes and initial property definitions |
| [particle_locations.cpp](particle_locations.cpp) [.h](../../include/effects/particle_locations.h) | Creates emission locations, links emitters and calculates how particles fade with distance |
| [particle_location_emission.cpp](particle_location_emission.cpp) [.h](../../include/effects/particle_location_emission.h) | Combines camera distance fades, adds missing emitters and advances emission |
| [particle_emitter_placement.cpp](particle_emitter_placement.cpp) [.h](../../include/effects/particle_emitter_placement.h) | Places an emitter by its source's transform |
| [particle_emitter_transforms.cpp](particle_emitter_transforms.cpp) [.h](../../include/effects/particle_emitter_transforms.h) | Moves existing emitters with their parent effect without spawning particles |
| [particle_emitter_update.cpp](particle_emitter_update.cpp) | Moves an emitter, carries fractional counts forward and schedules particle births |
| [particle_spawning.cpp](particle_spawning.cpp) [.h](../../include/effects/particle_spawning.h) | Creates particles at points or along moving emitters and starts their child systems |
| [particle_spawn_parameters.cpp](particle_spawn_parameters.cpp) [.h](../../include/effects/particle_spawn_parameters.h) | Sets particle lifetime, spin and motion from an emitter shape or supplied point |
| [particle_properties.cpp](particle_properties.cpp) [.h](../../include/effects/particle_properties.h) | Evaluates curves that control particle color, size and emission rate |
| [particle_property_inputs.cpp](particle_property_inputs.cpp) [.h](../../include/effects/particle_property_inputs.h) | Supplies ages, random values, effect scales, view-dependent rotation and time to curves |

### Particle motion and death

| File | What it holds |
| --- | --- |
| [particle_simulation.cpp](particle_simulation.cpp) | Moves particles, removes dead ones and updates the bounds of each location |
| [particle_motion_rules.cpp](particle_motion_rules.cpp) [.h](../../include/effects/particle_motion_rules.h) | Applies gravity, drag, wind, flocking and collisions to particles |
| [particle_effects.cpp](particle_effects.cpp) [.h](../../include/effects/particle_effects.h) | Chooses sounds, material responses or effects and scales them by particle speed |
| [particle_death.h](../../include/effects/particle_death.h) | Declares the function for a dying particle, which particle_death_and_bsp_shapes.cpp holds |
| [particle_death_and_bsp_shapes.cpp](particle_death_and_bsp_shapes.cpp) | Triggers the death response, clears the next link and reduces the emitter's count |

### Particle tags and drawing

| File | What it holds |
| --- | --- |
| [particle_tag_interface.cpp](particle_tag_interface.cpp) [.h](../../include/effects/particle_tag_interface.h) | Finds the interface, for sprites or for models, through which particle code reads a tag |
| [visual_effects_particle_interfaces.cpp](visual_effects_particle_interfaces.cpp) | Reads impact and death settings and dispatches drawing for sprites and models |
| [particle_tag_views.h](../../include/effects/particle_tag_views.h) | Sprite and model settings for particle appearance, orientation and child systems |
| [particle_render_passes.cpp](particle_render_passes.cpp) [.h](../../include/effects/particle_render_passes.h) | Prepares shaders, textures and geometry for particle sprites or models |
| [particle_shader_inputs.cpp](particle_shader_inputs.cpp) [.h](../../include/effects/particle_shader_inputs.h) | Supplies the particle system age or random value a shader requests |
| [particle_sprite.cpp](particle_sprite.cpp) [.h](../../include/effects/particle_sprite.h) | Draws a sprite with animated textures, rotation and flipping |
| [particle_mesh.cpp](particle_mesh.cpp) [.h](../../include/effects/particle_mesh.h) | Picks a mesh from the particle's random seed, then turns, scales and colors it |
| [effect_sprite_drawing.cpp](effect_sprite_drawing.cpp) [.h](../../include/effects/effect_sprite_drawing.h) | Draws the textured quads of particles and beams: shader pass, constants and four corners |

### Decals

| File | What it holds |
| --- | --- |
| [decal_placement.cpp](decal_placement.cpp) [.h](../../include/effects/decal_placement.h) | Chooses a sprite, size and angle and clips the decal against nearby faces |
| [decal_frame_geometry.cpp](decal_frame_geometry.cpp) [.h](../../include/effects/decal_frame_geometry.h) | Calculates a sprite frame's texture bounds and dimensions around its pivot |
| [decal_quad_creation.cpp](decal_quad_creation.cpp) [.h](../../include/effects/decal_quad_creation.h) | Converts clipped polygons to quads and assigns decal color, lifetime and fade |
| [decal_cluster_spread.cpp](decal_cluster_spread.cpp) [.h](../../include/effects/decal_cluster_spread.h) | Copies a decal to the other areas (clusters) it reaches and packs vectors |
| [decal_records.cpp](decal_records.cpp) [.h](../../include/effects/decal_records.h) | Groups decals by layer and cluster, fades them and removes expired marks |
| [cluster_decals.cpp](cluster_decals.cpp) [.h](../../include/effects/cluster_decals.h) | Places a level's own decals when their cluster comes into view |
| [decal_render_state.cpp](decal_render_state.cpp) [.h](../../include/effects/decal_render_state.h) | Sets textures, shaders, blending and depth tests for each decal layer |
| [decal_vertex_block_owners.h](../../include/effects/decal_vertex_block_owners.h) | Table linking each cached vertex block to the first decal that uses it |

### Contrails, beams and lens flares

| File | What it holds |
| --- | --- |
| [contrail_points.cpp](contrail_points.cpp) [.h](../../include/effects/contrail_points.h) | Emits, moves and ages trails of points behind moving object markers |
| [contrail_rendering.cpp](contrail_rendering.cpp) [.h](../../include/effects/contrail_rendering.h) | Queues contrails for drawing and turns their points into ribbons with two vertices per point |
| [effect_beam_render.cpp](effect_beam_render.cpp) [.h](../../include/effects/effect_beam_render.h) | Draws beams whose color, opacity, width and length change during an event |
| [effect_beam_shader.cpp](effect_beam_shader.cpp) [.h](../../include/effects/effect_beam_shader.h) | Gives beam shaders the progress of the event that created the beam |
| [beam_shader_inputs.h](../../include/effects/beam_shader_inputs.h) | Shader input record linking each beam to its event's progress |
| [light_beams.h](../../include/effects/light_beams.h) | Beam definitions and drawing requests for sprite placement, size, color and fading |
| [lens_flares.h](../../include/effects/lens_flares.h) | Flare images, light visibility records and glows saved for later drawing |

### Antennas, cloth and liquids

| File | What it holds |
| --- | --- |
| [object_widgets.cpp](object_widgets.cpp) [.h](../../include/effects/object_widgets.h) | Links antennas, cloth and liquids to objects and calls each type's update |
| [flexible_chain.cpp](flexible_chain.cpp) [.h](../../include/effects/flexible_chain.h) | Swings antennas with at least two segments for the first four updates. The draw callback is empty |
| [flexible_surface.cpp](flexible_surface.cpp) [.h](../../include/effects/flexible_surface.h) | Pins cloth to markers, applies gravity and wind and draws both sides |
| [cloth_pool.cpp](cloth_pool.cpp) [.h](../../include/effects/cloth_pool.h) | Keeps up to eight cloths attached to objects and looks up their materials |
| [liquids.cpp](liquids.cpp) [.h](../../include/effects/liquids.h) | Attaches liquid arcs to objects, redirects them toward projectiles and updates their fading |
| [liquid_draw.cpp](liquid_draw.cpp) [.h](../../include/effects/liquid_draw.h) | Draws rippling strips of sprites that fade with distance and viewing angle |

### Wind and weather

| File | What it holds |
| --- | --- |
| [level_wind.cpp](level_wind.cpp) [.h](../../include/effects/level_wind.h) | Varies each wind source in small random steps and samples the wind with moving noise |
| [level_wind_lifecycle.cpp](level_wind_lifecycle.cpp) [.h](../../include/effects/level_wind_lifecycle.h) | Clears wind cells, fills noise samples and marks wind inactive on map exit |

### Camera and screen effects

| File | What it holds |
| --- | --- |
| [camera_effects.cpp](camera_effects.cpp) [.h](../../include/effects/camera_effects.h) | Applies screen fades, flashes, camera motion and rumble from scripts and damage |
| [camera_effects_memory.cpp](camera_effects_memory.cpp) [.h](../../include/effects/camera_effects_memory.h) | Reserves space for screen fades and each player's flashes, kicks and shakes |
| [timed_effects.cpp](timed_effects.cpp) [.h](../../include/effects/timed_effects.h) | Updates depth blur, a fade from a saved picture and unused fades and color scales |
| [timed_effect.h](../../include/effects/timed_effect.h) | Frame settings and transitions for fades, blur, colors and screen images |
| [timed_effect_values.cpp](timed_effect_values.cpp) [.h](../../include/effects/timed_effect_values.h) | Changes a value toward a script's target. Only the next timed change reads the value |
| [bloom_overrides.h](../../include/effects/bloom_overrides.h) | Cutscene settings for the brightness, spread and blending of screen glow |
| [screen_flash.h](../../include/effects/screen_flash.h) | Color, strength, fade and priority of a flash over a player's view |
