# Looping sound tracks

The game has room for 128 loops and 64 pooled controllers. For loops attached to an
object, definition flag `0x10` or `0x20` makes the object the controller owner. Loops
with the same owner share a controller. The first user seeds its random sequence. The
last release frees it. Loops without a controller index use a shared fallback outside
the pool.

In `c_synchronized_sound_group`, the salt takes the first two bytes. A seven-bit reference count
shares byte 2 with the source update flag. A seven-bit synchronization count shares byte 3 with
the playback flag. The owner handle starts at byte 4, the generator state at 8 and the four
Doppler shifts at `0xc`.

Definition flag `0x20` synchronizes starts. A controller waits until each counted sound queues
its first chunk or stops. The first source update of a phase sets Doppler shift for each
active local listener. With flag `0x80`, spatial sources share a loop that uses four speaker
gains and skips Doppler shift.

## Inside a loop

In `s_looping_sound_instance`, 12 deadlines in milliseconds precede the tracks. The three track
states start at `0x88`. Each takes `0x14` bytes, so the speaker gains start at `0xc4`. Sounds on
one track form a ring. More than one can play during a crossfade.

Track phases 0, 1 and 2 play the normal start, loop and end. Phases 3, 4 and 6 play their
alternates. Phase 5 leads back to the normal loop.

`looping_sound_track_notify` increments `voice_start_count` when a sound gets a voice or keeps
one, unless it is fading out. A request to stop can take several updates while endings or
fades play. A true result from `looping_sound_start_or_continue` lets the source stop updating
the loop.

## Detail sounds

Flag `0x4` on a detail sound skips the first random delay. Otherwise the game draws a
delay between the two period limits, converts seconds to milliseconds and adds the delay
to the sound clock. `looping_sound_choose_offset` draws distance first. Zero distance
gives the zero vector and consumes no further draws. Otherwise pitch comes next and yaw last.

[sound_playback.cpp](../../src/sound_playback.cpp) · [looping_sounds.cpp](../../src/looping_sounds.cpp)
