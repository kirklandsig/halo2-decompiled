/* Xbox Live feedback about another player. */

#ifndef ONLINE_FEEDBACK_H
#define ONLINE_FEEDBACK_H

#include <xtl.h>
#include <xonline.h>

/* Sends feedback about the player xuid if signed in and a task can start. feedback_kind is the e_feedback_kind
   of settings_and_options_screens.cpp that the chosen menu entry carries. Values 0 and 1 are praise and 2
   through 9 complaints, the last two about a message. The task, a request that runs in the background, closes
   itself. */
void __fastcall online_feedback_send(const XUID *xuid, DWORD controller_index, long feedback_kind);

#endif
