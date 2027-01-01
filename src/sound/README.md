# Sound, music and voice chat

A sound tag is the map's record of one sound. It can offer several recordings, called permutations, grouped by pitch range.
The game loads their samples in pieces called chunks. To be heard, a sound needs a voice, one of a limited number of slots
that play at the same time. The listeners follow the local players' cameras. In a vehicle a seat can move the listener
toward the rider's head and turn it toward the rider's gaze. Voice chat has an engine of its own.

See how [a shot and a scripted line](../../port/sound/README.md#how-it-works) reach `sound_play_request`.

## How it works

1. **Start.** [`sound_play_request`](sound_play_requests.cpp) takes a place in the world, an object to follow, or neither.
   [`sound_playback_start`](sound_playback.cpp) checks audibility and the sound's rate limit.
   Forced audibility and added output without direction each bypass the loudness test.
   Then `sound_playback_new` uses the requested permutation or chooses one. It asks for the first chunk.
   A sound from far away can start later, by the time that it needs to travel.

2. **Loops and surroundings.** Whenever game time advances, [`game_looping_sounds_update`](sound_frame_sources.cpp)
   goes through the loops of objects, effects, impacts and scripts. It updates an attached loop only if a listener
   can hear the object's root cluster.
   A loop has tracks that repeat and can add occasional detail sounds.
   [`sound_listener_update_environments`](sound_looping_paths.cpp) fades background loops and reverbs as the first
   player's camera moves through the clusters, the regions of the level.

3. **Voices.** After each picture [`main_loop_run_frame`](../main/main_loop_frame.cpp) calls
   [`sound_system_update`](sound_playback.cpp), also while game time stands still.
   `sound_system_initialize` requests 36 mono voices, 36 stereo and one WMA. For a loaded sound due to play,
   `sound_playbacks_assign_voices` calls `sound_voice_acquire` and stops the sound if no voice is available.

4. **What the listener hears.** `sound_source_find_listener` tests the nearest active listener for a sound in the world.
   It can reject that listener. Forced audibility or an added copy without direction lets it fall back to the first local player.
   [`sound_listener_test_voice_obstruction`](sound_transmission_and_effects.cpp) works out what walls, doors and the
   openings between clusters hold back.

5. **Output.** [`sound_voices_update_output`](sound_playback.cpp) puts together fades, the loss with distance
   (`sound_get_distance_gain`) and the master volume. [`sound_stream_update`](sound_stream_codecs.cpp) feeds the sound
   device with chunks from the [sound cache](sound_cache.cpp), read from the map or its dependencies.
   In the port, `Process` sends each packet to [`submit`](../../port/sound/stream.c). Follow [the mixer to the speakers](../../port/sound/README.md#how-it-works).

6. **Voice chat.** [`voice_run_frame`](network_voice.cpp) runs with the network, before the game's ticks.
   With chat enabled, it decides who hears whom, by team, distance, radio and death, and which machine relays speech to others.

## Where to start

- [sound_play_requests.cpp](sound_play_requests.cpp) shows the ways to start a sound.
- [sound_playback.cpp](sound_playback.cpp) shows how a sound gets its voice and what happens to it each frame.
- [looping_sounds.cpp](looping_sounds.cpp) shows how the tracks of a loop, such as music, start together and change.
- [sound_permutation_selection.cpp](sound_permutation_selection.cpp) shows how a sound avoids the recordings
  that it has already played.
- [sound_portal_paths.cpp](sound_portal_paths.cpp) shows how background sounds reach the listener from other rooms.
- [sound_stream_codecs.cpp](sound_stream_codecs.cpp) shows how samples get from the cache to the device.
- [network_voice.cpp](network_voice.cpp) lists its parts at the top, from the engine to the packets.

Sounds that a level places are objects, see [sound_emitter.cpp](../objects/sound_emitter.cpp) and the note on [sound
scenery](../../docs/notes/placed_sounds.md). [Looping sound tracks](../../docs/notes/sound_tracks.md) explains
controllers, transitions and detail sounds. The sounds of footsteps and hits are chosen in
[effects](../effects/README.md).

## The files

### Starting sounds and following their sources

| File | What it holds |
| --- | --- |
| [sound_play_requests.cpp](sound_play_requests.cpp) [.h](../../include/sound/sound_play_requests.h) | Starts sounds at world positions, on moving objects or relative to cameras |
| [sound_sources.h](../../include/sound/sound_sources.h) | Sound markers, locations, playback requests and source callbacks |
| [sound_script_playback.cpp](sound_script_playback.cpp) [.h](../../include/sound/sound_script_playback.h) | Plays sounds around the camera or starts several copies together. For [music changes](../../docs/notes/sound_tracks.md) see the level scripts |
| [sound_impulse_playback.cpp](sound_impulse_playback.cpp) [.h](../../include/sound/sound_impulse_playback.h) | Plays and tracks one-shot script sounds and dialogue, optionally at an object's head |
| [game_event_sounds.cpp](game_event_sounds.cpp) [.h](../../include/sound/game_event_sounds.h) | Queues up to five announcements or plays them immediately, allowing repeated respawn cues |
| [sound_frame_sources.cpp](sound_frame_sources.cpp) [.h](../../include/sound/sound_frame_sources.h) | Updates listeners, ambience, effects and object loops as game time advances |
| [sound_source_updates.cpp](sound_source_updates.cpp) [.h](../../include/sound/sound_source_updates.h) | Tracks moving sources, finds audible clusters and synchronizes unit animations with playback |
| [sound_source_callbacks.cpp](sound_source_callbacks.cpp) [.h](../../include/sound/sound_source_callbacks.h) | Compares markers and weapon holders, sets stereo gains and clears animation triggers |
| [sound_spatialization.cpp](sound_spatialization.cpp) [.h](../../include/sound/sound_spatialization.h) | Chooses whether local players hear their own sounds directionally and checks hearing range |
| [local_cameras.h](../../include/sound/local_cameras.h) | Positions, orientations and velocities of the four local listeners |
| [sound_listener_math.h](../../include/sound/sound_listener_math.h) | Builds listener axes and expresses world velocity relative to them |

### Playback, voices and sound tags

| File | What it holds |
| --- | --- |
| [sound_playback.cpp](sound_playback.cpp) [.h](../../include/sound/sound_playback.h) | Schedules sounds, assigns voices and mixes them by distance and direction for the listener |
| [sound_voice_sharing.cpp](sound_voice_sharing.cpp) [.h](../../include/sound/sound_voice_sharing.h) | Shares positional buffers between compatible sounds while keeping their streams separate |
| [sound_definition_records.h](../../include/sound/sound_definition_records.h) | Sound tags, pitch ranges, recording variations, playback settings and rate limits |
| [sound_class_definitions.cpp](sound_class_definitions.cpp) [.h](../../include/sound/sound_class_definitions.h) | Looks up playback settings shared by sounds of the same class |
| [sound_definition_bounds.cpp](sound_definition_bounds.cpp) [.h](../../include/sound/sound_definition_bounds.h) | Finds recording duration, maximum audible distance and gain limits |
| [sound_playback_lookup.cpp](sound_playback_lookup.cpp) [.h](../../include/sound/sound_playback_lookup.h) | Finds the filters and effects for a sound by a label, and detects music tracks |
| [sound_default_platform_playback.cpp](sound_default_platform_playback.cpp) [.h](../../include/sound/sound_default_platform_playback.h) | Finds the filters and effects that a sound uses by default |

### Choosing a recording

| File | What it holds |
| --- | --- |
| [sound_permutations.cpp](sound_permutations.cpp) [.h](../../include/sound/sound_permutations.h) | Chooses recordings for sounds with one pitch range and spaces repeats |
| [sound_permutation_selection.cpp](sound_permutation_selection.cpp) [.h](../../include/sound/sound_permutation_selection.h) | Draws unused recordings and marks even randomly rejected choices as used |
| [sound_permutation_playback.cpp](sound_permutation_playback.cpp) [.h](../../include/sound/sound_permutation_playback.h) | Retries a recording that missed its first chunk before drawing another |
| [sound_permutation_timing.cpp](sound_permutation_timing.cpp) [.h](../../include/sound/sound_permutation_timing.h) | Calculates recording sizes and durations and selects pitch ranges for playback |
| [sound_permutation_choice.h](../../include/sound/sound_permutation_choice.h) | Pitch range and recording choice for dialogue and one-shot sounds |
| [sound_permutation_history.cpp](sound_permutation_history.cpp) [.h](../../include/sound/sound_permutation_history.h) | Holds which recordings were tried and a replay timer for some sound classes |
| [sound_cooldown.cpp](sound_cooldown.cpp) [.h](../../include/sound/sound_cooldown.h) | Stores a five-bit replay timer alongside the recording history |
| [sound_permutation_samples.cpp](sound_permutation_samples.cpp) | Tells how strongly a unit's animation, such as its lips, follows a recording |
| [sound_animation_data.h](../../include/sound/sound_animation_data.h) | Animation curves, sampled weights and a function to read a recording's weight |

### Loops and music

| File | What it holds |
| --- | --- |
| [looping_sounds.cpp](looping_sounds.cpp) [.h](../../include/sound/looping_sounds.h) | Synchronizes tracks, crossfades recordings, plays occasional sounds and adjusts pitch as sources move |
| [object_looping_sound_playback.cpp](object_looping_sound_playback.cpp) [.h](../../include/sound/object_looping_sound_playback.h) | Starts and stops attached, ambient and detached loops and times one-shot sounds |
| [object_looping_sound_lifecycle.cpp](object_looping_sound_lifecycle.cpp) [.h](../../include/sound/object_looping_sound_lifecycle.h) | Resets looping sounds and door acoustics between maps and fades multiplayer audio |
| [object_looping_sound_disposal.cpp](object_looping_sound_disposal.cpp) [.h](../../include/sound/object_looping_sound_disposal.h) | Clears the reference to the shared looping sound pool at shutdown |
| [looping_sound_tag_lookup.cpp](looping_sound_tag_lookup.cpp) [.h](../../include/sound/looping_sound_tag_lookup.h) | Finds the first loop marked active for a tag in pool order |
| [looping_sound_tag_control.cpp](looping_sound_tag_control.cpp) [.h](../../include/sound/looping_sound_tag_control.h) | Marks the loop of a tag that scripts control, stops it and fades out music |
| [looping_sound_preload.cpp](looping_sound_preload.cpp) [.h](../../include/sound/looping_sound_preload.h) | Requests the first chunk of each track's normal loop before playback |
| [sound_records.h](../../include/sound/sound_records.h) | Calls to share controllers between loops and start sounds with companion effects |

### Rooms, portals and speakers

| File | What it holds |
| --- | --- |
| [sound_looping_paths.cpp](sound_looping_paths.cpp) [.h](../../include/sound/sound_looping_paths.h) | Fades ambient loops and selects reverb as the camera moves between clusters |
| [sound_portal_paths.cpp](sound_portal_paths.cpp) [.h](../../include/sound/sound_portal_paths.h) | Finds the shortest paths and gains of background sounds and reverbs through portals |
| [sound_portal_angles.cpp](sound_portal_angles.cpp) [.h](../../include/sound/sound_portal_angles.h) | Calculates how the audible arc changes as a listener crosses a portal |
| [sound_cluster_audibility.cpp](sound_cluster_audibility.cpp) [.h](../../include/sound/sound_cluster_audibility.h) | Looks up travel distances, blocked paths and doors between level clusters |
| [sound_transmission_and_effects.cpp](sound_transmission_and_effects.cpp) [.h](../../include/sound/sound_transmission_and_effects.h) | Measures sound loss through walls, portals and doors and configures audio effects |
| [sound_speaker_gains.cpp](sound_speaker_gains.cpp) [.h](../../include/sound/sound_speaker_gains.h) | Distributes a sound among the speakers by direction, and has the loss with distance for loops |
| [sound_gain_curves.cpp](sound_gain_curves.cpp) [.h](../../include/sound/sound_gain_curves.h) | Converts between gain and decibels and blends volume along fade curves |
| [sound_level_constants.cpp](sound_level_constants.cpp) [.h](../../include/sound/sound_level_constants.h) | Three constants: silence at -64 decibels, the number 1 and a factor for HUD warnings |
| [first_player_camera.cpp](first_player_camera.cpp) | Returns the sound listener that follows the first local player's camera, if active |

### Sample cache and streaming

| File | What it holds |
| --- | --- |
| [sound_cache.cpp](sound_cache.cpp) [.h](../../include/sound/sound_cache.h) | Loads chunks from map files and keeps samples in use from eviction |
| [sound_cache_dispose.cpp](sound_cache_dispose.cpp) [.h](../../include/sound/sound_cache_dispose.h) | Frees sound cache entries and their allocator at shutdown |
| [sound_stream_codecs.cpp](sound_stream_codecs.cpp) [.h](../../include/sound/sound_stream_codecs.h) | Streams packed samples (ADPCM), decodes compressed ones (WMA) and routes sound |
| [sound_stream_flush.cpp](sound_stream_flush.cpp) | Lets a stream fade out and takes no more samples for it |
| [sound_wma_memory.cpp](sound_wma_memory.cpp) [.h](../../include/sound/sound_wma_memory.h) | Reserves two WMA decoding buffers while shared memory is available |

### Sound driver and mix

| File | What it holds |
| --- | --- |
| [sound_driver.h](../../include/sound/sound_driver.h) | Driver records for voices, channels, reverb, muffling and effects |
| [sound_driver_initialization.cpp](sound_driver_initialization.cpp) [.h](../../include/sound/sound_driver_initialization.h) | Opens the sound device, loads effects and creates streams, voices and buffers |
| [sound_driver_channels.cpp](sound_driver_channels.cpp) [.h](../../include/sound/sound_driver_channels.h) | Feeds streams and updates channel effects, listener settings and reverb each frame |
| [sound_driver_channel_properties.cpp](sound_driver_channel_properties.cpp) [.h](../../include/sound/sound_driver_channel_properties.h) | Prepares channels and updates their volume, pitch and output routing |
| [sound_driver_voices_and_fades.cpp](sound_driver_voices_and_fades.cpp) [.h](../../include/sound/sound_driver_voices_and_fades.h) | Positions voices, muffles sounds behind obstacles and fades entire sound classes |
| [sound_driver_listener.h](../../include/sound/sound_driver_listener.h) | The driver's listener position, orientation, velocity and surrounding sound environments |
| [sound_mixbins.cpp](sound_mixbins.cpp) [.h](../../include/sound/sound_mixbins.h) | Adds an output destination and its volume to a voice's mix |
| [sound_effect_sends.h](../../include/sound/sound_effect_sends.h) | Routes a sound to the speakers and the reverb through mix bins, the device's collecting points |
| [sound_driver_static_block.cpp](sound_driver_static_block.cpp) [.h](../../include/sound/sound_driver_static_block.h) | Reserves one block at startup for one kind of request by the sound library |

### Companion sounds and processor effects

| File | What it holds |
| --- | --- |
| [sound_effect_playback.cpp](sound_effect_playback.cpp) [.h](../../include/sound/sound_effect_playback.h) | Plays companion sounds and loops independently or alongside their original sound |
| [sound_effect_tracks.cpp](sound_effect_tracks.cpp) [.h](../../include/sound/sound_effect_tracks.h) | Runs the two effects that change the whole mix, for damage and for scripts |
| [sound_effect_impulses.cpp](sound_effect_impulses.cpp) [.h](../../include/sound/sound_effect_impulses.h) | Finds the short curve that the sound driver repeats for an effect |
| [sound_effects_image.cpp](sound_effects_image.cpp) [.h](../../include/sound/sound_effects_image.h) | Loads processor effects, routes named effects and restores unused speaker settings |
| [sound_random_parameters.cpp](sound_random_parameters.cpp) [.h](../../include/sound/sound_random_parameters.h) | Interpolates parameter bounds and adds fixed and seeded random offsets |
| [sound_filter_coefficients.cpp](sound_filter_coefficients.cpp) | Converts filter frequencies and gains into settings for the sound device |
| [sound_dsp_fixed_point.cpp](sound_dsp_fixed_point.cpp) [.h](../../include/sound/sound_dsp_fixed_point.h) | Converts effect parameters into signed 24-bit fractions for the sound processor |

### Voice chat

| File | What it holds |
| --- | --- |
| [network_voice.cpp](network_voice.cpp) [.h](../../include/sound/network_voice.h) | Captures, routes and plays voices according to teams, distance, radio use and mutes |
| [network_voice_mail.cpp](network_voice_mail.cpp) [.h](../../include/sound/network_voice_mail.h) | Checks whether a controller is busy playing or recording voice mail |
| [network_voice_state.h](../../include/sound/network_voice_state.h) | Voice chat records for listeners, mutes, controller outputs and relay limits |
| [voice_radio_effects.cpp](voice_radio_effects.cpp) [.h](../../include/sound/voice_radio_effects.h) | Controls team radio transmissions, plays cutoff sounds and positions nearby voices |
| [voice_recent_talker.cpp](voice_recent_talker.cpp) [.h](../../include/sound/voice_recent_talker.h) | Finds the talker whom the HUD names for each local user |
