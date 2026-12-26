/* Physics startup hands each service to Havok without adding a reference. Each setter releases the old
   service before storing the replacement, even if the two pointers are equal.
   Shutdown passes null to clear each service, releasing the allocator last. */

#ifndef HAVOK_SERVICE_REPLACEMENT_H
#define HAVOK_SERVICE_REPLACEMENT_H

class c_havok_abstract_allocator;
class c_havok_error_handler_interface;
class c_havok_output_stream_source;
class c_sized_reference_base;

extern c_sized_reference_base *g_havok_stream_factory;

void __cdecl havok_set_memory_allocator(c_havok_abstract_allocator *replacement);
void __cdecl havok_set_error_handler(c_havok_error_handler_interface *replacement);
void __cdecl havok_set_output_streams(c_havok_output_stream_source *replacement);
void __cdecl havok_set_stream_factory(c_sized_reference_base *replacement);

#endif
