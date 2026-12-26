// @flags /O2 /GL- /GX
// Havok sends plain error messages to the error handler installed by the game.
#include "havok_text_stream.h"
#include "havok_error_report.h"

enum
{
	k_havok_error_message_buffer_size = 0x200
};

class c_havok_error_handler_interface
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void report(char const *title, unsigned long id, char const *message, char const *file, long line) {}
};

c_havok_error_handler_interface *g_havok_error_handler;

__declspec(nothrow) void __cdecl havok_report_error_message(char const *message);

// All messages sent here share one report ID and source location, so a single filter covers them all.
// @retail 0x2d97d0
void __cdecl havok_report_error_message(char const *message)
{
	char buffer[k_havok_error_message_buffer_size];
	c_havok_text_stream stream(buffer, sizeof(buffer), true);
	stream.havok_text_stream_write_string(message);
	g_havok_error_handler->report("Error", 0x2636fe25, buffer, ".\\error\\hkError.cpp", 27);
}
