/* Makes an event of a multiplayer game, announces it and puts its names and scores into message text.
   Start with game_engine_event_initialize, set the players and teams, then call game_engine_event_send.
   game_engine_events.h has the record (s_event) and the function that sets the affected player. */

#ifndef GAME_ENGINE_EVENT_RESPONSES_H
#define GAME_ENGINE_EVENT_RESPONSES_H

#include "base_definitions.h"

struct s_event;

/* Initializes event for a broadcast and returns it. The group (type) and subtype select the message.
   Neither the cause nor the effect names a player or team yet. The display count is zero and
   there is no territory. */
s_event *__fastcall game_engine_event_initialize(long type, long subtype, s_event *event);

/* Records the player who caused the event and that player's current team. */
void __fastcall game_engine_event_set_cause_player(long player_index, s_event *event);

/* Copies string into buffer and replaces each token, such as #cause_player, with its text for the event.
   A token is a '#' with the lower-case letters and underscores after it.
   The first eligible name that starts with the token wins. Local player tokens use the current view.
   If neither the shared rules nor the game mode recognizes the token, the text keeps it literally.
   Status messages pass NULL for event. In team games the console needs an event for
   #cause_team_opponent_score to exclude the team that caused it. The port checks for NULL.
   An empty substitution skips the next character. At the end of the string the console
   skips past the terminating zero. The port stops there.
   size is the capacity in wide characters, including the zero. The full message must fit.
   If the final stretch of text is too long, the console writes the zero where the full text
   would end. The port writes it at the end of the shortened text. */
void __fastcall game_engine_event_format_text(word const *string, long size, word *buffer, s_event *event);

/* Announces the event here and forwards it from the host. A distributed client waits for the
   host's announcement and does nothing here. */
void __fastcall game_engine_event_send(s_event *event);

#endif
