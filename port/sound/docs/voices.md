# Voices of other players

`voice_source.c` is one more source of the mix, for the players' voices that the
game sends to the speakers. The voice engine in `port/online` feeds it:

| Call | What it does |
| --- | --- |
| `sound_voice_route(talker, bins)` | the talker's bins, as the game gave them; none: the front pair |
| `sound_voice_enable(talker, on)` | plays the talker, or drops what it holds |
| `sound_voice_feed(talker, samples, count)` | more of its voice: 8,000 samples a second, one channel |
| `sound_voice_held(talker)` | how many samples have not been played |
| `sound_voice_left(talker)` | in how many milliseconds the talk runs dry; 0 when it just did in the middle of a word, -1 with no talk there. An engine that holds later pieces back for a missing one should give that one up when this gets low |

Talkers 0 to 15 are players. They start disabled and ignore samples until
`sound_voice_enable` turns them on. Talkers 16 to 19 are voice mail, one per
controller port. They start enabled. Each talker is mixed like a mono game
sound through [its bins](mixing.md#levels-and-the-way-to-the-speakers).

**Keeping a talk whole.** A *talk* is one stretch of a player's speech. It ends when the
queue runs dry in a quiet moment, or stays dry for half a second after a break in a word.
The game sends speech 12 times a second, several pieces of
20 ms at a time, and it comes later than that when the network or one of the two
programs was held up. So each talker has a queue:

- A talk starts with 120 ms in hand, or when its first sample has waited that long.
  The first send of a talk holds only 60 ms, and the next comes 83 ms after it.
- If the queue runs dry in the middle of a word, the sound fades over 10 ms.
  If more speech arrives within half a second, playback resumes when the queue
  holds 60 ms or the first new sample has waited 60 ms. It fades in over 5 ms.
- Each such break adds 20 ms to the next talk's starting wait, up to 400 ms.
  A quiet end takes 20 ms off, down to 120 ms. Each six seconds of live
  speech also takes 20 ms off.
- To catch up after a delay, the mixer checks the least sound it had queued
  during the last six seconds. It keeps 80 ms plus the extra wait for past
  breaks. It cuts the excess from later pauses, 20 ms at a time. With more
  than 600 ms queued it can even cut 20 ms of speech, then plays at least
  80 ms before cutting speech again.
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

**Where to look for a fault.** For the microphone, headset, voice mask,
network packets, missing pieces or who may be heard, see
[the voice engine](../../online/docs/how_it_works.md#voice). For the samples
already handed to `sound_voice_feed`, look here at the queue, the bins and
the mix.

From one player's microphone to the other's mix a voice takes about 0.15 s, on one PC.
The team's radio has a default limit of 10 s per transmission. When the game
routes it to the speakers, it uses [the same levels](mixing.md#placed-sounds)
at any distance.
