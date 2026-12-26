/* Leaving the game for the Xbox dashboard or a program on the disc. The game checks for each
   disc program only once. If a disc launch returns, the game tries the dashboard.
   Once it tries the dashboard it never returns to play. */

#ifndef XBOX_IMAGE_LAUNCH_H
#define XBOX_IMAGE_LAUNCH_H

#include "base_definitions.h"

/* Opens the demo menu. A missing demo program leaves the game running. */
void __fastcall xbox_start_disc_demo_menu(void);

/* Starts the downloader if present, passing the online logon along if it could be saved. */
void __fastcall xbox_launch_content_downloader(void);

/* Opens an e_dashboard_page (0 through 5 in dialog_callbacks.h). Only account management keeps the
   online logon. Callers pass zero for context. To free space on the memory page, they pass
   the user data drive ('u') in parameter1 and the number of blocks needed in parameter2. */
void __fastcall xbox_open_system_menu(long page, dword context, dword parameter1, dword parameter2);

#endif
