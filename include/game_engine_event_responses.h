/* The messages and sounds with which a multiplayer game answers its events. */

#ifndef GAME_ENGINE_EVENT_RESPONSES_H
#define GAME_ENGINE_EVENT_RESPONSES_H

#include "base_definitions.h"

struct s_event;

/* Starts an announcement for everyone and returns event. The group (type) and subtype select
   the message. Neither side has a player or team yet, the count is zero and there is no territory. */
s_event *__fastcall game_engine_event_initialize(long type, long subtype, s_event *event);

/* Records the player who caused the event and that player's current team. */
void __fastcall game_engine_event_set_cause_player(long player_index, s_event *event);

/* Expands a '#' followed by lower-case letters and underscores. An empty substitution also skips
   the next character. Allow size wide characters for the full message including the zero, since
   the final zero goes at the full length even if the last stretch of text is cut short. */
void __fastcall game_engine_event_format_text(word const *string, long size, word *buffer, s_event *event);

/* Announces the event here and forwards it from the host. A distributed client waits for the
   host's announcement and does nothing here. */
void __fastcall game_engine_event_send(s_event *event);

#endif
