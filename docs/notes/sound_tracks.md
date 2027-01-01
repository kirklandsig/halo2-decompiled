# Looping sound tracks

A looping sound has tracks that repeat and detail sounds that play from time to time.
A controller can start several sounds together and give them the same Doppler shift.

A level script starts music with [`hs_looping_sound_start`](../../src/scripts/hs_game_evaluators.cpp).
It calls [`looping_sound_start_by_tag`](../../src/sound/object_looping_sound_playback.cpp).
If any track's normal loop [belongs to a music class](../../src/sound/sound_playback_lookup.cpp),
the whole loop plays detached from the object. `hs_looping_sound_set_alternate` requests a track change.
[`looping_sound_start_or_continue`](../../src/sound/looping_sounds.cpp) chooses the next phase.
A crossfade can overlap two sounds or fade to silence.

To follow a change in volume, see [`sound_classes_fade_by_name`](../../src/sound/sound_driver_voices_and_fades.cpp).
It looks for a substring. The name `music` matches both `music` and `cinematic_music`.
See [where the game applies those levels](../../port/sound/docs/music.md#music-volume).

The game has room for 128 loops and 64 pooled controllers. For loops attached to an
object, definition flag `0x10` or `0x20` makes the object the controller owner. With
`0x20` and no owning object, the game marks the loop's own index as the owner.
A loop that a sound effect starts takes the effect's owner instead.
Loops with the same owner share a controller. The first user seeds its random sequence. The
last release frees it. Loops without a controller index use a shared fallback outside
the pool.

In `c_looping_sound_control`, the first two bytes hold a salt that distinguishes uses of
the same pool slot. A seven-bit reference count shares byte 2 with the source update flag.
A seven-bit count of sounds waiting to start shares byte 3 with the playback flag. The owner
handle starts at byte 4, the generator state at 8 and the four Doppler shifts in cents at
`0xc`.

Definition flag `0x20` synchronizes track starts through a pooled controller.
The controller counts individual sounds on the tracks. A looping sound leaves the
count when its voice queues the first chunk of audio or stops. A sound that a track
plays only once counts until it stops. At zero, `looping_sound_controllers_synchronize`
can start the streams together. The fallback has no owner and skips this count.

A controller uses the low bit of the source update count to distinguish phases. On the
first update of a new phase, a pooled controller sets the Doppler shift from a world
source for each local user with a player. Other sources clear all four shifts.
With definition flag `0x80`, spatial
sources of the same definition share one loop. It adds their gains at each of four corner
speakers and skips Doppler shift.

## Inside a loop

In `s_looping_sound_instance`, 12 deadlines give the next times at which occasional sounds
may play, in milliseconds on the sound clock. The three track
states start at `0x88`. Each takes `0x14` bytes, so the speaker gains start at `0xc4`. Sounds on
one track form a ring. More than one can play during a crossfade.

Track phases 0, 1 and 2 play the normal start, loop and end. Phases 3, 4 and 6 play their
alternates. Phase 5 leads back to the normal loop.

`looping_sounds_update` clears each track's `voice_notification_count` before voice assignment.
When a sound gets or keeps a voice, `sound_playbacks_assign_voices` calls
`looping_sound_track_notify` if the source is still present. The callback increments the
count if the loop still exists and the sound is not fading out.

A request to stop can take several updates while endings or
fades play. A true result from `looping_sound_start_or_continue` lets the source stop updating
the loop.

## Detail sounds

Flag `0x4` on a detail sound skips the first random delay. Otherwise the game draws a
delay between the two period limits, converts seconds to milliseconds and adds the delay
to the sound clock. The clock must pass the deadline before the sound can play. A successful
start or a random skip sets a new random delay.

`looping_sound_choose_offset` draws distance first. Zero distance
gives the zero vector and consumes no further draws. Otherwise pitch comes next and yaw last.

[looping_sounds.h](../../include/sound/looping_sounds.h) · [object_looping_sound_playback.cpp](../../src/sound/object_looping_sound_playback.cpp) · [sound_playback.cpp](../../src/sound/sound_playback.cpp) · [looping_sounds.cpp](../../src/sound/looping_sounds.cpp)
