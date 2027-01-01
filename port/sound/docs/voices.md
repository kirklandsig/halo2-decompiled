# Voices of other players

For a character's voice, follow [a scripted line](../README.md#how-it-works).

[voice_source.c](../voice_source.c) queues other players' speech and voice mail and mixes them
with the game's sound on the speakers. The voice engine in `port/online`
gives each talker a number and a list of [bins](mixing.md#what-the-port-knows-and-what-it-chose),
the destinations of the sound.

| Call | What it does |
| --- | --- |
| `sound_voice_route(talker, bins)` | sets the talker's bins. `NULL` restores the front pair. An empty list silences the talker. |
| `sound_voice_enable(talker, on)` | plays the talker, or drops what it holds |
| `sound_voice_feed(talker, samples, count)` | more of its voice: 8,000 samples a second, one channel |
| `sound_voice_held(talker)` | how many samples have not been played |
| `sound_voice_left(talker)` | estimated milliseconds left, including the wait before playback. For half a second from the start of the block where a word broke off it gives 0 until playback resumes, even with samples waiting. Otherwise an empty queue gives -1, as does a disabled or invalid talker. An engine that holds later pieces back for a missing one should give that one up when this gets low |

Talkers 0 to 15 are players. They start disabled and ignore samples until
`sound_voice_enable` turns them on. Talkers 16 to 19 are voice mail, one per
controller port. They start enabled. The mixer uses linear interpolation for each talker and
routes it through [its bins](mixing.md#levels-and-the-way-to-the-speakers) like a mono game sound.

**Keeping a talk whole.** A *talk* is one stretch of a player's speech. It ends when the
queue runs dry in a quiet moment or no speech arrives for half a second after a word breaks off.
Count from the start of the block where it broke off.
The game sends several 20 ms pieces of speech together about 12 times a second.
The network or either player's program can delay a send. Each talker has a
queue to cover these delays.

- Playback starts when the queue holds enough speech or the first sample has
  waited that long. The starting wait is 120 ms at first. The first send can hold
  just 60 ms of speech and the next comes about 83 ms later.
- If the queue runs dry in the middle of a word, the sound fades over 10 ms.
  If more speech arrives in less than half a second, playback resumes when the queue
  holds 60 ms or the first new sample has waited 60 ms. It fades in over 5 ms.
- Each such break adds 20 ms to the next talk's starting wait, up to 400 ms.
  A quiet end takes 20 ms off, down to 120 ms.
- About every six seconds of uninterrupted live playback, the mixer checks
  how little speech the queue held at its lowest point. It allows 80 ms plus
  the extra wait for past breaks and cuts any excess from later pauses, 20 ms
  at a time. Each check also takes 20 ms off the extra wait.
- Whenever the queue holds more than 600 ms, the mixer can cut 20 ms even
  from speech. It waits about 80 ms after cutting speech and 5 ms after cutting a pause.
- A queue holds a second at most; then the oldest samples give way.

Voice mail comes from this PC. The mixer skips the cuts used to catch up,
but the one-second queue limit still applies.

The numbers were tried on talks of 57 s with hardly a pause, sent as the game sends
them over made-up networks:

| Network | Breaks inside words, in one talk | Sound that waits, on average |
| --- | --- | --- |
| each send up to 5, 30 or 60 ms late | none, none, 0.2 in a talk | 0.09 s |
| up to 100 ms late | 1.5 | 0.12 s |
| up to 200 ms late | 3.3 | 0.15 s |
| good, but nothing comes for 0.7 s once | that one | 0.18 s |

To check the queues, run `python3 port/sound/test.py --only voices` from
the repository's root on Linux. Look for `0 failed` on the `Total` line
([what the tests need](../README.md#build-and-test)).
`late_batches` in `voice_source_test.c` delays sends by up to 100 ms for
a minute. It allows at most three breaks in words, all in the first ten seconds.

**Where to look for a fault.** For the microphone, headset, voice mask,
network packets, missing pieces or who may be heard, see
[the voice engine](../../online/docs/how_it_works.md#voice). For samples
already handed to `sound_voice_feed`, start at `start_when_ready` for the
wait, `catch_up` for cuts and `mix_talker` for playback in `voice_source.c`.

From one player's microphone to the other's mix a voice takes about 0.15 s, on one PC.
The team's radio has a default limit of 10 s per transmission. On the speakers
the game sends radio speech to [the front pair and the center](mixing.md#placed-sounds)
at full level, whatever the distance.

The [headset](../../online/docs/how_it_works.md#voice) has its own mixer.
When its player speaks, the console lowers the other voices from 1/8 to
1/32 of full level. The port already plays the decoded samples at the
resting level, so the earpiece fades them to a quarter of that in 340 ms
and back over another 340 ms. If the player stops sooner, the fade reverses early.
This leaves the speaker mix and voice mail alone.
