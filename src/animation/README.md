# Reading and blending animation

A model has a skeleton of nodes. A pose gives each node a rotation, a position and a scale.
A clip is one animation: the poses of its frames, the way it moves the whole object, and events at certain frames, such as
the foot reaching the ground. An animation graph is the map's record that lists the clips of a skeleton.
It finds them by mode (the stance), weapon and set (the action).

## How it works

1. **Choose a clip.** An object gets an `s_animation_state` if its animation graph and model have the same number of nodes.
   [`animation_set`](animation_state.cpp) looks up the clip for a mode, a weapon and a set.
   It tries the exact names first and then more general ones. It can play a transition first and hold the new clip at
   its start until the transition ends.

2. **Play it.** The state has three channels: the base clip, a slower stride to blend with it, and the transition.
   Unless the state is frozen, `update` counts down delays and advances playing channels.
   A [`c_animation_channel`](animation_playback_sampling.cpp) plays at 30 frames per
   second times its rate. [`animation_events_dispatch`](animation_playback_sampling.cpp) reports enabled
   events, sounds and effects between the old frame and the new one.

3. **Match the speed.** For a biped, a unit that walks on two legs,
   [`animation_blend_by_speed`](animation_state.cpp) compares its speed with the average speeds of the two strides.
   It sets the rate of the base clip and the weight of the slow one. With movement blending on, `update` brings
   the slow stride to the same fraction of its length as the base clip.

4. **Build the pose.** [`object_nodes_build_from_pose`](../objects/object_transforms.cpp) lets physics place nodes first.
   A fresh pose starts from the model's defaults.
   `object_sample_animation_pose` applies the animation, including [device channels for a door](../objects/devices.cpp).
   [`animation_sample_clip_nodes`](animation_node_sampling.cpp) decodes the clip for the nodes that a mask selects.
   A timed blend from the previous pose comes last. Nodes that physics has placed keep their places.

5. **Reach for things.** [`render_model_reach_marker_target`](render_model_attachment_transforms.cpp) bends a limb to bring
   a named point on it, a marker, to a marker on another object, such as the grip of a weapon.

6. **Load the data.** The data of a clip can stay in the map file until it is needed. The
   [animation cache](animation_cache.cpp) reads it ahead of time, or at once if a pose cannot wait.

## Where to start

- [animation_state.cpp](animation_state.cpp) shows how two strides stay in step and how a transition takes over.
- [animation_playback_sampling.cpp](animation_playback_sampling.cpp) shows one clip in one tick, with its events and loops.
- [animation_graph_lookups.cpp](animation_graph_lookups.cpp) shows how an action's name leads to a clip and its bytes.
- [animation_node_sampling.cpp](animation_node_sampling.cpp) shows how a clip is written, blended or laid over a pose. Its
  `g_animation_codec_table` lists the storage formats with their decoders.
- [render_model_attachment_transforms.cpp](render_model_attachment_transforms.cpp) shows how a hand finds a grip.

[Characters](../characters/README.md) has the code that decides what a unit plays, in
[unit_animation_control.cpp](../characters/unit_animation_control.cpp).
The notes follow [a footstep](../../docs/notes/footsteps.md) from its frame to its sound, explain
[poses from physics bodies](../../docs/notes/poses_from_bodies.md) and give the order of
[the object tick](../../docs/notes/object_tick.md).

## The files

### Choosing and playing clips

| File | What it holds |
| --- | --- |
| [animation_state.cpp](animation_state.cpp) [.h](../../include/animation/animation_state.h) | Selects and advances object animations, synchronizes strides and blends poses between actions |
| [animation_graph_lookups.cpp](animation_graph_lookups.cpp) [.h](../../include/animation/animation_graph_lookups.h) | Finds clips by mode, weapon and action, follows inherited graphs and supplies a clip's bytes |
| [sorted_array.cpp](sorted_array.cpp) | Finds entries by binary search in sorted animation graph tables |
| [animation_playback_sampling.cpp](animation_playback_sampling.cpp) [.h](../../include/animation/animation_playback_sampling.h) | Advances clips, samples poses and reports frame events, sounds and effects |
| [animation_channel_state.cpp](animation_channel_state.cpp) [.h](../../include/animation/animation_channel_state.h) | Checks for assigned clips on individual channels and an object's base channel |
| [animation_channel_status.cpp](animation_channel_status.cpp) [.h](../../include/animation/animation_channel_status.h) | Tests whether playback has stopped, counting pauses but ignoring start delays |
| [channel_start_out_of_line.h](../../include/animation/channel_start_out_of_line.h) | Call to start an animation channel with a clip from its graph |
| [animation_cache.cpp](animation_cache.cpp) [.h](../../include/animation/animation_cache.h) | Loads animation data ahead of playback or on demand and reclaims older blocks |

### Movement and changes of pose

| File | What it holds |
| --- | --- |
| [animation_frame_motion.cpp](animation_frame_motion.cpp) [.h](../../include/animation/animation_frame_motion.h) | Reads how a clip moves and turns the whole object |
| [animation_movement_input.cpp](animation_movement_input.cpp) [.h](../../include/animation/animation_movement_input.h) | Converts movement control strength into a speed for blending strides |
| [animation_blend_counter.cpp](animation_blend_counter.cpp) [.h](../../include/animation/animation_blend_counter.h) | Times a blend and mixes selected nodes of the previous and current poses |

### From clip data to a pose

| File | What it holds |
| --- | --- |
| [animation_node_sampling.cpp](animation_node_sampling.cpp) [.h](../../include/animation/animation_node_sampling.h) | Decodes, blends and overlays poses on selected nodes, including clips from inherited graphs |
| [animation_sampling.h](../../include/animation/animation_sampling.h) | Shared sampling settings, blend methods, node selections and decoder callbacks |
| [animation_node_decoders.h](../../include/animation/animation_node_decoders.h) | Decoder tables and output records for node rotations, positions and scales |
| [animation_channel_decoders.cpp](animation_channel_decoders.cpp) [.h](../../include/animation/animation_channel_decoders.h) | Reads constant and per-frame tracks and interpolates keys with eight-bit frame numbers |
| [animation_keyframe_decoders.cpp](animation_keyframe_decoders.cpp) [.h](../../include/animation/animation_keyframe_decoders.h) | Decodes node poses from tracks whose keys have eight-bit or sixteen-bit frame numbers |
| [animation_uncompressed_decoders.cpp](animation_uncompressed_decoders.cpp) [.h](../../include/animation/animation_uncompressed_decoders.h) | Reads uncompressed node transforms from a single frame without interpolation |
| [scratch_pose.h](../../include/animation/scratch_pose.h) | Node rotation, position and scale records and a shared buffer for one object pose |

### Unit poses and limbs that reach

| File | What it holds |
| --- | --- |
| [unit_animation_layers.cpp](unit_animation_layers.cpp) [.h](../../include/animation/unit_animation_layers.h) | Moves the lips with a sound, fades between thirteen named poses and resets overlays |
| [unit_animation_layer_sampling.cpp](unit_animation_layer_sampling.cpp) [.h](../../include/animation/unit_animation_layer_sampling.h) | Samples weighted speech and pose frames and marks the nodes they affect |
| [render_model_attachment_transforms.cpp](render_model_attachment_transforms.cpp) [.h](../../include/animation/render_model_attachment_transforms.h) | Places visible attachment markers and bends two bones to reach a target |
