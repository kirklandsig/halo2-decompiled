/* Havok releases each shared service before storing its replacement without taking another reference. */

#ifndef HAVOK_SERVICE_REPLACEMENT_H
#define HAVOK_SERVICE_REPLACEMENT_H

class c_havok_abstract_allocator;
class c_havok_error_handler_interface;
class c_havok_output_stream_source;
class c_sized_reference_base;

void __cdecl havok_set_memory_allocator(c_havok_abstract_allocator *replacement);
void __cdecl havok_set_error_handler(c_havok_error_handler_interface *replacement);
void __cdecl havok_set_output_streams(c_havok_output_stream_source *replacement);
void __cdecl havok_set_stream_factory(c_sized_reference_base *replacement);

extern c_sized_reference_base *g_havok_stream_factory;

#endif
