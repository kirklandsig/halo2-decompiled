// Check that the text parser takes the gamertag of the user who opens the online menu from the window
// manager's own copy of the user record. Capture the source pointer and the output limit without reading the name.

#include "../../../src/menus_and_screens/text/user_interface_text_parser.cpp"
#include "check.h"

/* A hard-coded console address may be unreadable here. Save the pointer without dereferencing it. */
static char const *port_name;
static long port_output_limit;

void ascii_string_to_unicode(const char *source, word *, long maximum_count)
{
	port_name = source;
	port_output_limit = maximum_count;
}

/* the window manager as plain memory, so that its constructor need not run */
char port_window_manager[sizeof(c_window_manager)] __asm__("?g_window_manager@@3Vc_window_manager@@A");

static void port_test(void)
{
	word buffer[k_parse_buffer_length];
	char const *owner = (char const *)&g_window_manager;

	parse_live_ui_driver_gamertag(_text_token_driver_gamertag, buffer);
	printf("the name is read at %p; the window manager's object starts at %p\n", port_name, owner);
	/* Subtract the console's window manager address from its gamertag address to get the field offset. */
	port_check(port_name == owner + (0x54e438 - 0x54d598), "the name comes from the window manager's own record");
	port_check(port_output_limit == k_parse_buffer_length, "and at most the buffer's length of it");
}
