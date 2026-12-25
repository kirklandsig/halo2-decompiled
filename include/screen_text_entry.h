/* The virtual keyboard edits names and messages in place. */

#ifndef SCREEN_TEXT_ENTRY_H
#define SCREEN_TEXT_ENTRY_H

#include "base_definitions.h"

/* Opens the shared keyboard window for one controller. The caller's buffer stays in use until the keyboard
   closes. */
void __fastcall virtual_keyboard_open(long controller, long type, word *name, long maximum_count);

/* The mode selects a new variant (5), a save (6) or a copy (7). The file type determines which saved names
   can conflict with the proposed name. */
void __fastcall virtual_keyboard_open_for_variant(
	long controller, long mode, long type, word *name, long maximum_count);

#endif
