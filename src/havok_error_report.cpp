// @flags /O2 /GL- /GX
// Havok (third-party physics library): reporting an error message through
// the error handler the game installs.
#include "stream_holder_2d8e70.h"

// the game's error handler; its third slot reports a message
class c_havok_error_handler_interface
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void report(char const *title, unsigned long id, char const *message, char const *file, long line) {}
};

c_havok_error_handler_interface *g_havok_error_handler;

__declspec(nothrow) void __cdecl havok_report_error_message(char const *message);

// Reports a message as an error through the shared error handler.
// @retail 0x2d97d0
void __cdecl havok_report_error_message(char const *message)
{
	char buffer[0x200];
	c_havok_text_stream stream(buffer, sizeof(buffer), true);
	stream.havok_text_stream_write_string(message);
	g_havok_error_handler->report("Error", 0x2636fe25, buffer, ".\\error\\hkError.cpp", 27);
}
