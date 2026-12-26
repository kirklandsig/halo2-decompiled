/* Sends feedback about another player, asks the online service whether it has new content to download, and
   walks through the downloaded content on the hard disk. */

#ifndef ONLINE_FEEDBACK_H
#define ONLINE_FEEDBACK_H

#include <xtl.h>
#include <xonline.h>

/* Sends feedback about the player with the given identifier through an online task that disposes of itself. kind
   selects the feedback: the first two are praise, the others complaints. */
void __fastcall online_feedback_send(const XUID *xuid, DWORD controller_index, long kind);

/* Starts the online task that asks for new content; the task or NONE. */
long __fastcall online_offering_check_new_content(void);

extern bool g_online_offering_has_unseen_downloads;

#endif
