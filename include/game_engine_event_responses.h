/* The messages and sounds with which a multiplayer game answers its events. */

#ifndef GAME_ENGINE_EVENT_RESPONSES_H
#define GAME_ENGINE_EVENT_RESPONSES_H

#include "base_definitions.h"

struct s_event;

/* Initializes event for a broadcast and returns it. The group (type) and subtype select
   the message. Neither side has a player or team yet, the count is zero and there is no territory. */
s_event *__fastcall game_engine_event_initialize(long type, long subtype, s_event *event);

/* Records the player who caused the event and that player's current team. */
void __fastcall game_engine_event_set_cause_player(long player_index, s_event *event);

/* Expands tokens beginning with '#' followed by lower-case letters and underscores. Status messages
   pass NULL for event. Local player tokens use the current view. Unknown tokens are copied literally.
   An empty substitution also skips the next character. size is the capacity in wide characters,
   including the zero. Allow room for the full message because truncating the last stretch of text
   still writes the zero at its untruncated end. */
void __fastcall game_engine_event_format_text(word const *string, long size, word *buffer, s_event *event);

/* Announces the event here and forwards it from the host. A distributed client waits for the
   host's announcement and does nothing here. */
void __fastcall game_engine_event_send(s_event *event);

#endif
