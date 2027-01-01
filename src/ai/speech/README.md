# Speech: who says which line, and when

Characters call out what they see, answer each other and cry out in pain. An event, such as a sighting or a death, asks
for speech. One dialogue tag, a record in the map file, holds the rules for all. A rule names a line, its tests and who
may speak it: the unit itself, a teammate nearby, somebody in the same squad, an enemy. A unit has a dialogue tag of its
own, its voice, which lists the sounds for the lines. The player's side has a queue of lines, and everyone else another.

## How it works

1. **The request.** [`ai_dialogue_request_actor_line`](ai_dialogue_requests.cpp) asks for an actor,
   [`ai_dialogue_request_squad_line`](ai_dialogue_requests.cpp) for a squad. Both can call
   [`vocalization_request`](vocalization_requests.cpp), which other code also calls directly. With no event type,
   the actor request can send a silent message instead.
2. **The candidates.** [`vocalization_collect_event_candidates`](vocalization_selection.cpp) tries the event's rules.
   Each rule that fits can add one speaker with a line. The game tries a less specific line if the voice lacks it,
   the sound is on cooldown or the speaker's side must wait to reuse it. The side's wait starts on acceptance.
   [`vocalization_get_player_weight`](vocalization_selection.cpp) favors speakers
   close to a player and in front of that player. A speaker more than eight world units from every player unit gets
   zero weight. With no player unit, the weight defaults to 1.
3. **The draw.** [`vocalization_choose_weighted_candidate`](vocalization_selection.cpp) draws one by weight from those
   with at least 80 percent of the highest.
4. **The queue.** [`vocalization_submit_selection`](vocalization_requests.cpp) gives an urgent line straight to the
   unit. The game tries to queue any other line on the speaker's side
   ([`vocalization_create_queued_record`](vocalization_record_creation.cpp)).
5. **The start.** [`vocalization_queues_update`](vocalization_selection.cpp) checks whether a queued line can interrupt.
   For [urgent lines, direct requests and injury or death cries](../../characters/unit_animation_control.cpp),
   [`unit_dialogue_can_start`](unit_spoken_lines.cpp) checks priority. `unit_dialogue_start` reserves the voice.
6. **The listeners.** [`vocalization_notify_listeners`](vocalization_listeners.cpp) tries to arrange a reply to a queued
   line, under the same tests. It can notify nearby actors and ask the listener to face the speaker.

A script names its line itself ([`hs_command_speak`](../../scripts/hs_game_evaluators.cpp)) and skips the rules.
[`ai_dialogue_play_actor_line`](ai_dialogue_playback.cpp) then takes the line in the unit's voice.
[Follow the line to the speakers](../../../port/sound/README.md#how-it-works).

## Where to start

- [vocalization_selection.cpp](vocalization_selection.cpp) shows why a character speaks, or why it stays silent.
  `vocalization_evaluate_speaker` has most of the tests.
- [vocalization_records.h](../../../include/ai/speech/vocalization_records.h) shows what a rule, a line and a queue are
  made of.
- [unit_spoken_lines.cpp](unit_spoken_lines.cpp) shows which voice a unit has and which line may interrupt another.
- [ai_dialogue_playback.cpp](ai_dialogue_playback.cpp) shows how a scripted scene makes somebody talk.
- [ai](../README.md) leads back to the actors, whose senses and behaviors ask for most lines. How a sound is played is
  in [sound](../../sound/README.md).

## The files

### Asking for a line

| File | What it holds |
| --- | --- |
| [ai_dialogue_requests.cpp](ai_dialogue_requests.cpp) [.h](../../../include/ai/speech/ai_dialogue_requests.h) | Requests actor and squad dialogue and delivers silent messages to nearby allies |
| [vocalization_requests.cpp](vocalization_requests.cpp) [.h](../../../include/ai/speech/vocalization_requests.h) | Selects dialogue for events and replies and requests immediate or scheduled playback |
| [vocalization_conditions.cpp](vocalization_conditions.cpp) [.h](../../../include/ai/speech/vocalization_conditions.h) | Checks dialogue participants and finds fallback lines for pain and death |
| [ai_dialogue_playback.cpp](ai_dialogue_playback.cpp) [.h](../../../include/ai/speech/ai_dialogue_playback.h) | Matches scripted lines to actors' voices or plays the first recording on objects |
| [ai_weapon_trade.cpp](ai_weapon_trade.cpp) [.h](../../../include/ai/speech/ai_weapon_trade.h) | Prompts an actor to comment on a weapon trade with a player |

### Choosing, queuing and speaking it

| File | What it holds |
| --- | --- |
| [vocalization_selection.cpp](vocalization_selection.cpp) [.h](../../../include/ai/speech/vocalization_selection.h) | Tries the rules for an event, weighs speakers and lines, draws one and runs the queues |
| [actor_leader_types.cpp](actor_leader_types.cpp) [.h](../../../include/ai/speech/actor_leader_types.h) | Tells whether one actor is of the type that leads another's |
| [vocalization_record_creation.cpp](vocalization_record_creation.cpp) [.h](../../../include/ai/speech/vocalization_record_creation.h) | Chooses a recording and schedules the line in the speaker's side's queue |
| [vocalization_queue.cpp](vocalization_queue.cpp) [.h](../../../include/ai/speech/vocalization_queue.h) | Maintains each side's dialogue queue and removes invalid lines and their replies |
| [unit_spoken_lines.cpp](unit_spoken_lines.cpp) [.h](../../../include/ai/speech/unit_spoken_lines.h) | Gives a unit its voice, finds the sound of a line and says which may interrupt |
| [vocalization_listeners.cpp](vocalization_listeners.cpp) [.h](../../../include/ai/speech/vocalization_listeners.h) | Dispatches reports, schedules replies and can ask the listener to face the speaker |

### Records and declarations

| File | What it holds |
| --- | --- |
| [vocalization_records.h](../../../include/ai/speech/vocalization_records.h) | Dialogue rules, speaker candidates, line settings, replies and timed speech queues |
| [unit_dialogue_state.h](../../../include/ai/speech/unit_dialogue_state.h) | Spoken lines, interruption priorities, listener notifications and delays between injury cries |
