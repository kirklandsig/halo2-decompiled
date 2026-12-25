# Where the notes come from

Each note began as a record that somebody kept while matching a few functions. This page names the first author of each
record and keeps what they said about their sources, in their own words. A statement speaks for that record alone, not
for the note that grew out of it or for the project: [PROVENANCE.md](../../PROVENANCE.md) does that.

The records themselves are in the history of this repository, in `docs/` as of commit `1c7b9bf62a`.
Two statements name calls of the console in words where the record has their names.

## [Aim and gaze](gaze.md)

- `actor_aim_and_gaze.md`, first written by Banshee64.

  > Layouts and behavioral interpretations are checked against retail code.

## [Antennas](antennas.md)

- `flexible_chain.md`, first written by Banshee64.

## [Attached lights and liquid arcs](lights_and_arcs.md)

- `lights_and_liquids.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with `tools/disasm.py` at `8adcc51` (capstone 5.0.9).

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

- `liquid_draw_callback.md`, first written by coldspear.

  > The function was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

## [Axes and bounds](axes_and_bounds.md)

- `euler_vector_conversion.md`, first written by Banshee64.
- `global_matrix_two_axis_turn.md`, first written by coldspear.

  > `0x39e50` was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`, at `e02c566`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

- `rectangle_helpers.md`, first written by Banshee64.

## [Channel bandwidth](bandwidth.md)

- `channel_bandwidth_controller.md`, first written by BirchWoodGod.

  > Our own disassembly and emulation of the retail executable. The leads came from our own published functional
  > recovery, [BirchWoodGod/halo2-decomp](https://github.com/BirchWoodGod/halo2-decomp) (CC0). Its function names
  > were not used here. The type and field names come from this repository's own headers. No leaked, internal or
  > third-party symbol data was used. Game and SDK files remain outside the contribution.

## [Cloth](cloth.md)

- `flexible_surface.md`, first written by Banshee64.

## [Contact impacts](impacts.md)

- `havok_contact_impact.md`, first written by coldspear.

## [Contrail ribbons](contrails.md)

- `interface_shader_setup.md`, first written by BirchWoodGod.

  > Independent disassembly of the repository's SHA-256-pinned retail executable and existing CC0 graphics code,
  > with public SDK API calls. No SDK implementation or files are copied. The independent behavioral harness is in
  > BirchWoodGod/halo2-decomp; its symbol names were not used. AI assistance: Codex. This analysis and source
  > contribution are released under CC0 1.0.

## [Crates and equipment](crates_and_pickups.md)

- `crates.md`, first written by Banshee64.

  > The retail XBE supplies the disassembly and named type definition. No crate counterpart was used from Halo CE.
  > Game and SDK files remain outside the contribution.

- `equipment.md`, first written by Banshee64.

  > The [Halo CE reference](https://github.com/punpckhdq/halo) (CC0 when this was written; AGPL-3.0 since
  > 2026-10-17), `source/items/equipment.c`, independently has this same three-function order and placement/pickup
  > behavior. Retail Halo 2 uses its existing physics helper for placement rather than the older direct at-rest flag
  > write.

## [Creature death](creature_death.md)

- `creature_death_timer.md`, first written by coldspear.

## [Decal placement](decals.md)

- `decal_placement.md`, first written by BirchWoodGod.

  > Independent disassembly of the project's SHA-256-pinned retail executable and the existing CC0 repository source
  > and inventory. No leaked symbols or proprietary SDK implementation is used. AI assistance: Codex. This analysis
  > is released under CC0 1.0.

## [Depth fading](depth_ramp.md)

- `depth_range_pixel_shader.md`, first written by coldspear.

  > The function and its callees were disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.

## [Finding games](finding_games.md)

- `session_search.md`, first written by BirchWoodGod.

  > Our own disassembly and emulation of the retail executable. The leads came from our own published functional
  > recovery, [BirchWoodGod/halo2-decomp](https://github.com/BirchWoodGod/halo2-decomp) (CC0). Its function names
  > were not used here. The type, field and function names in backticks come from this repository's own headers and
  > sources. No leaked, internal or third-party symbol data was used. Game and SDK files remain outside the
  > contribution.

## [Finishing sign-in](sign_in.md)

- `online_logon_finish.md`, first written by coldspear.

## [Firing at a moving target](firing.md)

- `actor_firing_update.md`, first written by coldspear.

  > The function and its callees were disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.

## [Flags and bombs](flags_and_bombs.md)

- `flag_and_assault_object_tick.md`, first written by mrv777.
  Objective analysis by @mrv777.

  > The function, its caller and the functions cited were disassembled from the retail XBE (the README's SHA-256)
  > with capstone 5.0.7, through `tools/xbe.py` and `tools/disasm.py`.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.

## [Footsteps](footsteps.md)

- `biped_footstep_events.md`, first written by coldspear.
  Biped code by @Banshee64. Physics mode, airborne and support checks by @BrassMonkey71.

  > Every entry was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.

## [From bodies to animation nodes](poses_from_bodies.md)

- `havok_component_node_matrices.md`, first written by coldspear.

  > The function was disassembled with capstone 5.0.7 through `tools/xbe.py`. The XBE used has a header edited after
  > signing; its 33 section digests verify.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

## [From trigger to projectile](weapons.md)

- `weapon_barrel_shot.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`, at `e02c566`.

  > The function and its callees were disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

- `weapon_barrel_take_shot.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`, at `e02c566`.

  > The function and its callees were disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

- `weapon_object_type.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`, at `e02c566`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

## [Joining a game and choosing a host](joining_games.md)

- `join_and_election_messages.md`, first written by BirchWoodGod.

  > Our own disassembly and analysis of the retail executable. The lead came from our own published functional
  > recovery, [BirchWoodGod/halo2-decomp](https://github.com/BirchWoodGod/halo2-decomp) (CC0), especially
  > `ENGINE.md`'s join-request codec notes. Its names were not used here. Each behavioural statement was checked
  > against retail. `"join-request"` is the retail registration string; field roles here are descriptions of
  > accesses, not recovered original symbols. No leaked, internal or third-party symbol data was used. Game and SDK
  > files remain outside the contribution.

## [Language and text comparison](language.md)

- `cached_language.md`, first written by Banshee64.
- `string_compare_ignore_case.md`, first written by Banshee64.

  > Implementation follows retail disassembly. The CC0 Halo CE string_compare_ignore_case reference was inspected,
  > but it does not supply this comparator's body. Game and SDK files remain outside the contribution.

## [Light and colour at a surface](surface_lighting.md)

- `object_lighting.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.

- `surface_colour_queries.md`, first written by coldspear.

  > Every entry and the three callees were disassembled from the retail XBE with capstone 5.0.9, through
  > `tools/xbe.py`.

  > Every entry was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.

## [Looping sound tracks](sound_tracks.md)

- `looping_sounds.md`, first written by Banshee64.

  > Addresses, storage layouts, and behavioral interpretations were checked against retail disassembly.

## [Multiplayer results](multiplayer_results.md)

- `object_at_510cb0.md`, first written by coldspear.

## [Object positions and parents](object_positions.md)

- `marker_accessors.md`, first written by Banshee64.
- `object_queries.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with `tools/disasm.py` at `8adcc51` (capstone 5.0.9).

  > Every entry was disassembled from the retail XBE with `tools/disasm.py` at `119b4df` (capstone 5.0.9).

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

- `object_transforms.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with `tools/disasm.py` at `8adcc51` (capstone 5.0.9).

  > Every entry was disassembled from the retail XBE with `tools/disasm.py` at `119b4df` (capstone 5.0.9).

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

## [Object storage and debris](object_memory.md)

- `garbage.md`, first written by Banshee64.

  > Source was reconstructed from retail disassembly with the CC0 reference; game and SDK files remain outside the
  > contribution.

  > The [Halo CE reference](https://github.com/punpckhdq/halo) (CC0 when this was written; AGPL-3.0 since
  > 2026-10-17), `source/items/garbage.c`, identifies the corresponding `garbage_create` behavior: garbage-list
  > membership, shadowless/deactivation flags, and a randomized lifetime. Halo 2's retail callback has a different
  > lifetime calculation.

- `object_core_part_2.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with `tools/disasm.py` at `8adcc51` (capstone 5.0.9).

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

## [Path search and obstacle markers](paths.md)

- `path.md`, first written by Banshee64.

  > [Halo CE's path.h/path.c](https://github.com/punpckhdq/halo/tree/master/source/ai) (CC0) provide terminology and
  > hash constants (511, 8, 4095). The retail instructions determine this implementation's types, offsets, and
  > behavior.

- `path_transitions.md`, first written by Banshee64.

  > All behavior and layout evidence comes from the retail executable and current project source. No historical
  > symbol sources were consulted.

## [Player input and unit actions](actions.md)

- `player_action_applied_to_unit.md`, first written by coldspear.

  > The function was disassembled with capstone 5.0.7 through `tools/xbe.py`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

- `unit_request_ticks.md`, first written by BirchWoodGod.

  > The retail instructions were read from the executable identified by the project's published SHA-256. The table
  > layout is consistent with the existing `s_unit_request_definition` in `src/unit_request_dispatch.cpp`.

## [Points in air and water](bouncing_points.md)

- `physics_point_motion.md`, first written by coldspear.

## [Recorded animation playback](recorded_animation.md)

- `recorded_animation_event_decoder.md`, first written by Banshee64.

  > Boundaries and names are inferred from retail code and remain provisional.

- `recorded_animation_legacy_decoder.md`, first written by Banshee64.

  > Boundaries are inferred from retail code and remain provisional.

## [Results servers](results_servers.md)

- `online_result_cache.md`, first written by Banshee64.

  > API identities and diagnostic strings came from the retail executable. The two search calls were confirmed using
  > the repository's documented SDK library-signature workflow. Existing project calls corroborate the address and
  > key calls. No SDK header contents or library implementation code were copied, and no historical game symbols
  > were used. Public API declarations were also corroborated in [Ultimate ASI Loader's compatibility
  > header](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/master/source/xlive/xliveless.h); no
  > implementation from that project was copied.

## [Rigid bodies and joints](joints.md)

- `havok_component_constraints.md`, first written by coldspear.
  Review of main body selection and joint overrides by @mrv777.

  > @mrv777 mapped the function independently from their own retail copy, and their map agrees wherever the two
  > overlap.

  > The function was disassembled with capstone 5.0.7 through `tools/xbe.py`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, retail's strings,
  > or describe behaviour.

## [Rotating directional lighting](lighting_rotation.md)

- `spherical_harmonics_rotation.md`, first written by coldspear.

  > `0x143600` was disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`, at `4c377fb`.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

## [Screen rectangles](screen_quads.md)

- `interface_quad_draw.md`, first written by coldspear.

  > The two entries were disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

- `quad_vertex_copy.md`, first written by BirchWoodGod.

  > These observations come from independent disassembly of the retail executable identified by the project's
  > published SHA-256 and comparisons with the locally compiled source. No original source or leaked symbols were
  > used.

## [Shattering a surface](shattering.md)

- `breakable_surface_effects.md`, first written by coldspear.

  > The function, its callers and its callees were disassembled from the retail XBE with capstone 5.0.9, through
  > `tools/xbe.py`.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.

## [Sound scenery](placed_sounds.md)

- `scenery_with_sound.md`, first written by Banshee64.

  > Source was reconstructed from retail disassembly with the CC0 reference. Game and SDK files remain outside the
  > contribution.

  > The CC0 [Halo CE reference](https://github.com/punpckhdq/halo), `source/sound/unknown_207b90.c`, corroborates
  > the creation routine's shadowless flag and true return. There is no distinct delete callback in this retail
  > range. The placement name is inferred from its type-table slot and its scenario-to-object copies.

## [Switches and light fixtures](devices.md)

- `device_control.md`, first written by Banshee64.

  > Source was reconstructed from retail disassembly with the CC0 reference; game and SDK files remain outside the
  > contribution.

  > The [Halo CE reference](https://github.com/punpckhdq/halo) (CC0 when this was written; AGPL-3.0 since
  > 2026-10-17), `source/devices/device_control.c`, corroborates placement, touch handling, and the four toggle
  > modes.

- `scenario_light_fixtures.md`, first written by Banshee64.

  > Source was reconstructed from retail disassembly with the CC0 reference; game and SDK files remain outside the
  > contribution.

  > The [Halo CE reference](https://github.com/punpckhdq/halo) (CC0 when this was written; AGPL-3.0 since
  > 2026-10-17), `source/devices/device_control.c`, corroborates placement, touch handling, and the four toggle
  > modes.

  > Its `light_fixture_place_from_scenario` name and field meanings are inferred from the callback slot, the copied
  > layout, and the corresponding routine in the [Halo CE reference](https://github.com/punpckhdq/halo) (CC0 when
  > this was written; AGPL-3.0 since 2026-10-17), `source/devices/scenario_light_fixtures.c`.

## [The object tick](object_tick.md)

- `object_lifecycle.md`, first written by coldspear.

  > Every entry was disassembled from the retail XBE with `tools/disasm.py` at `3ea6394` (capstone 5.0.9).

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

## [Walking and jumping](walking.md)

- `actor_biped_steering.md`, first written by coldspear.

  > The function and its callees were disassembled from the retail XBE with capstone 5.0.9, through `tools/xbe.py`.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.

## [What an actor remembers](actor_memory.md)

- `actor_knowledge_of_object.md`, first written by coldspear.

  > The function and its callees were disassembled with capstone 5.0.7 through `tools/xbe.py`, by `tools/disasm.py`.
  > A workspace wrapper runs it, and accepts the workspace's XBE by the hash of its bytes after the header.

  > No emulator, runtime testing, SDK or outside dataset was used. Names are the repository's own, or describe
  > behaviour.

## [Wheels and hover points](wheels_and_hover_points.md)

- `vehicle_ground_forces.md`, first written by coldspear.

  > The function, its callees, its caller and `vehicle_prepare_physics_state` were disassembled from the retail XBE
  > with capstone 5.0.9, through `tools/xbe.py`.

  > No SDK or outside dataset was used. Names are the repository's own, or describe behaviour.
