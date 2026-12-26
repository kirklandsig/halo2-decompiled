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

Talkers 0 to 15 are the game's, 16 to 19 its voice mail. Each is mixed like any voice
of the game's.

**Keeping a talk whole.** The game sends speech 12 times a second, several pieces of
20 ms at a time, and it comes later than that when the network or one of the two
programs was held up. So each talker has a queue:

- A talk starts with 120 ms in hand, or when its first sample has waited that long.
  The first send of a talk holds only 60 ms, and the next comes 83 ms after it.
- When the queue runs dry in the middle of a word, the word fades over 10 ms. It goes
  on as soon as 60 ms are there, and comes up over 5 ms. The next talk (what comes
  more than half a second later) waits 20 ms longer, up to 400 ms. After each talk
  without a break, and each six seconds of one, the wait is 20 ms shorter again.
- Sound that came late would stay late for as long as the talker makes no long pause.
  So the least that was in hand in six seconds is looked at. What that is over 80 ms
  (one send of the game's, so that a lost one is covered), and over what the breaks
  have added to the wait, was not needed: as much is left out of the pauses that
  follow, 20 ms at a time. Past 600 ms every fifth piece goes, whatever it holds.
- A queue holds a second at most; then the oldest samples give way.

Voice mail comes from this PC, so nothing of it is ever left out.

The numbers were tried on talks of 57 s with hardly a pause, sent as the game sends
them over made-up networks:

| Network | Breaks inside words | Sound that waits, on average |
| --- | --- | --- |
| each send up to 5, 30 or 60 ms late | none, none, 0.2 in a talk | 0.09 s |
| up to 100 ms late | 1.5 | 0.12 s |
| up to 200 ms late | 3.3 | 0.15 s |
| good, but nothing comes for 0.7 s once | that one | 0.18 s |

**Where the line is.** `port/online` has everything from the microphone to these
five calls: the headset, the voice mask, the packing for the network, the order in
which the pieces come, and who may be heard. This folder has everything from the
calls on: the queue, the way to the speakers by the bins, and the mix. So a
voice that is wrong before the calls is `port/online`'s, one that is wrong after
them is this folder's.

From one player's microphone to the other's mix a voice takes about 0.15 s, on one PC.
On the team's radio the game gives the voice the front pair and the centre at full
level, near and far, for 10 s at most.

The engine holds the pieces after a lost one back for 0.2 s, but gives the lost one up
when `sound_voice_left` says that the talk is about to run dry. That takes most of the
silence out of a talk with losses: 0.05 to 0.1 s in place of 0.2 to 0.35 s in each
minute, with 1 to 5 pieces in 100 lost.
