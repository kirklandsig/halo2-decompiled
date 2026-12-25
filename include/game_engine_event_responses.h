/* The messages and sounds with which a multiplayer game answers its events. */

#ifndef GAME_ENGINE_EVENT_RESPONSES_H
#define GAME_ENGINE_EVENT_RESPONSES_H

#include "base_definitions.h"

struct s_event;

/* Copies a string into the buffer and replaces each token, a '#' with the lower-case letters and
   underscores after it, by its text for the event. size is in characters. */
void __fastcall game_engine_event_format_text(word const *string, long size, word *buffer, s_event *event);

/* Announces an event on this machine and on the others. A client (mode 4) does nothing here, since it gets
   the events from the host. */
void __fastcall game_engine_event_send(s_event *event);

s_event *__fastcall game_engine_event_initialize(long type, long subtype, s_event *event);
void __fastcall game_engine_event_set_cause_player(long player_index, s_event *event);

#endif
