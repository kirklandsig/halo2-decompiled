# The physics library's own tools: memory, math, streams and type descriptions

This folder holds what the rest of the physics library stands on. A *reference count* says how many holders an object has.
With the last holder gone, the object is destroyed. A *quaternion* is a rotation stored as four numbers. A *type
descriptor* describes one kind of physics object: its name, its parent type and its fields.

## How it works

- **Start and end.** The game starts the library for each section of the level, in
  [`physlib_start_structure_simulation`](../../physics/physlib_bsp_lifecycle.cpp).
  [`physlib_start_up`](physlib_startup.cpp) installs the game's allocator, a maker of file streams, two text
  outputs and an error handler. Then [`physlib_registered_services_create`](physlib_service_registration.cpp) makes eight
  shared objects called services, among them the table of object names, a clock and the solver's workspace. At the end,
  [`physlib_shut_down`](physlib_shutdown.cpp) releases the services first and the allocator last.
- **Memory.** All blocks come from the game's allocator, [`c_game_physlib_memory`](../../physics/game_physlib_memory.cpp).
  While the simulation runs, it turns first to the [page pool](physlib_page_pool_allocator.cpp): 118 pages of 8192 bytes,
  cut into blocks of 16 sizes, with a list of free blocks for each size. Short-lived memory comes from a *scratch stack*,
  which takes blocks back in reverse order and [adds pages](physlib_scratch_stack_overflow.cpp) when it is full.
- **Arrays.** The top bit of an array's capacity says that the array does not own its memory. So an array can start on the
  scratch stack or inside another object, and [`physlib_array_set_capacity`](physlib_array_growth.cpp) moves it to a block of
  its own when it grows.
- **Objects.** Each object records its reference count and the size of its block, so that it can give the block back.
  Objects that lie in the loaded map's data are never freed. Their count returns to one. One more bit says that the object
  has a name, which [physlib_object_names.cpp](physlib_object_names.cpp) keeps in a table by address.
- **Places and turns.** A transform has three axes and an origin. Moving a point uses both, turning a direction only the
  axes ([physlib_transform_points.cpp](physlib_transform_points.cpp)). Bodies keep their orientation as a quaternion.
- **Type descriptors.** The callbacks of a descriptor create an object from a *description*, a plain record of its
  settings, and write an object back into one. [physlib_class_descriptors.cpp](physlib_class_descriptors.cpp) builds
  many of them when the program starts.
- **Timing marks.** The physics code can note a label and the processor's time stamp in a shared buffer as it works. The
  game makes this buffer only when a recorder is there to save the marks. Nothing in the source installs a recorder, so
  no marks are written.

## Where to start

- [physlib_startup.cpp](physlib_startup.cpp) shows the order in which the library is set up.
- [physlib_page_pool_allocator.cpp](physlib_page_pool_allocator.cpp) follows a request from a byte count to a free block.
- [physlib_referenced_objects.h](../../../include/physics_library/base/physlib_referenced_objects.h) shows the base of
  all counted objects and what the allocator offers.
- [physlib_quaternions.h](../../../include/physics_library/base/physlib_quaternions.h) lists what can be done with a
  rotation.
- [physlib_timer_marks.h](../../../include/physics_library/base/physlib_timer_marks.h) explains labels such as "TtBoxBox".
- [Memory pools on the game's side](../../physics/physlib_memory_pools.cpp) show what happens when physics runs out of memory.
- [The physics world](../dynamics/README.md) is the place to go on for bodies and the steps of the simulation, and
  [shapes](../shapes/README.md) for what a body looks like to a collision test.

## The files

### Starting and stopping the library

| File | What it holds |
| --- | --- |
| [physlib_startup.cpp](physlib_startup.cpp) [.h](../../../include/physics_library/base/physlib_startup.h) | Installs the allocator, streams and error handler before starting registered services |
| [physlib_service_registration.cpp](physlib_service_registration.cpp) | Makes the library's shared services at the start and releases them at the end |
| [physlib_service_records.h](../../../include/physics_library/base/physlib_service_records.h) | Lists the eight shared services with the function that makes each and the global that holds it |
| [physlib_startup_hook.cpp](physlib_startup_hook.cpp) | Creates the default startup callback, which does nothing |
| [physlib_solver_startup.cpp](physlib_solver_startup.cpp) [.h](../../../include/physics_library/base/physlib_solver_startup.h) | The start of the solver, before its first step |
| [physlib_solver_startup_values.cpp](physlib_solver_startup_values.cpp) | Works out a start-up value from a text |
| [physlib_service_replacement.cpp](physlib_service_replacement.cpp) [.h](../../../include/physics_library/base/physlib_service_replacement.h) | Drops the old service's reference before installing its replacement |
| [physlib_shutdown.cpp](physlib_shutdown.cpp) [.h](../../../include/physics_library/base/physlib_shutdown.h) | Releases services and streams before dropping the allocator |

### Memory pools and temporary storage

| File | What it holds |
| --- | --- |
| [physlib_runtime_pool.cpp](physlib_runtime_pool.cpp) [.h](../../../include/physics_library/base/physlib_runtime_pool.h) | Maps byte counts to 16 block sizes and measures the fraction in use |
| [physlib_page_pool_allocator.cpp](physlib_page_pool_allocator.cpp) | Divides pages into blocks and keeps a free list for each size |
| [physlib_scratch_stack_start.cpp](physlib_scratch_stack_start.cpp) | Sets the buffer and free byte count for temporary allocations released in reverse order |
| [physlib_scratch_stack_overflow.cpp](physlib_scratch_stack_overflow.cpp) | Saves and restores the temporary stack using a 16-byte header on each extra page |
| [physlib_memory_copy.cpp](physlib_memory_copy.cpp) [.h](../../../include/physics_library/base/physlib_memory_copy.h) | Copies bytes between blocks that do not overlap |
| [physlib_memory_move.cpp](physlib_memory_move.cpp) | Copies bytes safely between overlapping blocks |
| [physlib_memory_fill.cpp](physlib_memory_fill.cpp) [.h](../../../include/physics_library/base/physlib_memory_fill.h) | Fills a buffer with a repeated byte |

### Arrays and reference counts

| File | What it holds |
| --- | --- |
| [physlib_array_growth.cpp](physlib_array_growth.cpp) | Copies live elements into a new block and frees owned storage |
| [physlib_growable_array.h](../../../include/physics_library/base/physlib_growable_array.h) | Array storage, ownership flag and operations for growth, insertion and removal |
| [physlib_stack_arrays.cpp](physlib_stack_arrays.cpp) [.h](../../../include/physics_library/base/physlib_stack_arrays.h) | Remembers the original stack allocation even when a temporary array grows |
| [physlib_shared_arrays.cpp](physlib_shared_arrays.cpp) | Creates pointer and text arrays and releases references to shared strings |
| [physlib_array_service_create.cpp](physlib_array_service_create.cpp) | Creates a service with one reference and an empty list of eight-byte entries |
| [physlib_array_service_destroy.cpp](physlib_array_service_destroy.cpp) | Uses the list destructor in `physlib_array_service.h` to free owned storage |
| [sized_reference_delete.cpp](sized_reference_delete.cpp) | Returns a destroyed object's block to the allocator using its recorded size |

### Object names and hash tables

| File | What it holds |
| --- | --- |
| [physlib_object_names.cpp](physlib_object_names.cpp) | Stores copies of names by object address and keeps each object's name flag current |
| [physlib_hash_table_construct.cpp](physlib_hash_table_construct.cpp) | Starts the name table with 16 empty slots |
| [physlib_hash_table.cpp](physlib_hash_table.cpp) [.h](../../../include/physics_library/base/physlib_hash_table.h) | Inserts keys, visits occupied slots and reads or replaces values |
| [physlib_hash_table_lookup.cpp](physlib_hash_table_lookup.cpp) | Finds keys and closes gaps after removal so later keys remain searchable |
| [physlib_hash_table_storage.cpp](physlib_hash_table_storage.cpp) | Allocates keys and values together and reinserts keys when the table grows |

### Strings

| File | What it holds |
| --- | --- |
| [physlib_string_duplicate.cpp](physlib_string_duplicate.cpp) [.h](../../../include/physics_library/base/physlib_string_duplicate.h) | Allocates independent string copies and frees shared strings with their headers |
| [physlib_string_copy.cpp](physlib_string_copy.cpp) | Copies a fixed byte count and pads short strings with zeros |
| [physlib_string_length.cpp](physlib_string_length.cpp) | Counts bytes before the first zero |
| [physlib_string_search.cpp](physlib_string_search.cpp) | Finds the last occurrence of a character, including the terminating zero |
| [physlib_string_format_and_compare.cpp](physlib_string_format_and_compare.cpp) | Formats text and compares strings ignoring the case of ASCII letters |
| [physlib_string_format_bounded.cpp](physlib_string_format_bounded.cpp) | Limits formatted output to a byte count supplied by the caller |

### Points, directions and coordinate frames

| File | What it holds |
| --- | --- |
| [physlib_transform_points.cpp](physlib_transform_points.cpp) | Converts points and directions between local and world coordinates |
| [physlib_transform_compose.cpp](physlib_transform_compose.cpp) | Combines a child's local placement with its parent's placement |
| [physlib_transform_inverse.cpp](physlib_transform_inverse.cpp) | Inverts a rigid transform or replaces the left transform with the combined result |
| [physlib_transform_relative.cpp](physlib_transform_relative.cpp) | Expresses one frame's axes and origin in another frame |
| [physlib_simd_scalar.cpp](physlib_simd_scalar.cpp) [.h](../../../include/physics_library/base/physlib_simd_scalar.h) | Puts a scalar in the first vector component and clears the other three |
| [physlib_vector_inverse_roots.cpp](physlib_vector_inverse_roots.cpp) | Computes three reciprocal square roots and keeps the results finite for parallel edges |
| [physlib_vector_threshold_selection.cpp](physlib_vector_threshold_selection.cpp) | Replaces individual vector components where a comparison exceeds one shared threshold |
| [physlib_dot_products.h](../../../include/physics_library/base/physlib_dot_products.h) | Dot products of the first three components of two vectors |
| [physlib_shuffle_orders.h](../../../include/physics_library/base/physlib_shuffle_orders.h) | Lane orders that copy one coordinate to all lanes or turn x, y and z for a cross product |

### Rotations, joint angles and inertia

| File | What it holds |
| --- | --- |
| [physlib_quaternion_from_rotation.cpp](physlib_quaternion_from_rotation.cpp) | Converts a rotation matrix to a quaternion, a rotation stored as four numbers |
| [physlib_rotation_from_quaternion.cpp](physlib_rotation_from_quaternion.cpp) | Converts a unit quaternion to three rotation matrix columns |
| [physlib_quaternion_normalization.cpp](physlib_quaternion_normalization.cpp) | Refines a reciprocal length estimate once and scales all four quaternion components |
| [physlib_quaternion_product.cpp](physlib_quaternion_product.cpp) | Combines two quaternion rotations, applying the right one first |
| [physlib_quaternion_rotation.cpp](physlib_quaternion_rotation.cpp) | Finds relative rotations, extracts rotation axes and rotates vectors |
| [physlib_quaternions.h](../../../include/physics_library/base/physlib_quaternions.h) | Calls to normalize, multiply and compare quaternions, rotate vectors and convert matrices |
| [physlib_atan2_approximation.cpp](physlib_atan2_approximation.cpp) | Estimates hinge and ragdoll angles in radians from their sines and cosines |
| [physlib_rotation_product.cpp](physlib_rotation_product.cpp) | Applies one rotation to each column of another |
| [physlib_rotation_product_transposed.cpp](physlib_rotation_product_transposed.cpp) | Combines the left rotation with the inverse of the right rotation |
| [physlib_matrix_transpose.cpp](physlib_matrix_transpose.cpp) [.h](../../../include/physics_library/base/physlib_matrix_transpose.h) | Exchanges rows and columns of a three by three matrix |
| [physlib_matrix_compare.cpp](physlib_matrix_compare.cpp) [.h](../../../include/physics_library/base/physlib_matrix_compare.h) | Checks whether corresponding matrix entries agree within a tolerance |
| [physlib_tensor_rotate.cpp](physlib_tensor_rotate.cpp) | Multiplies a matrix by a rotation on the left and its transpose on the right |
| [physlib_matrix_add.cpp](physlib_matrix_add.cpp) [.h](../../../include/physics_library/base/physlib_matrix_add.h) | Adds matrices to combine contributions to inertia |

### Clocks and timing marks

| File | What it holds |
| --- | --- |
| [physlib_timing_buffer.cpp](physlib_timing_buffer.cpp) [.h](../../../include/physics_library/base/physlib_timing_buffer.h) | Allocates the shared timing buffer and leaves room for a final complete mark |
| [physlib_timer_marks.h](../../../include/physics_library/base/physlib_timer_marks.h) | Timing records and inline calls to append labels and processor timestamps |
| [physlib_timing_buffer_create.cpp](physlib_timing_buffer_create.cpp) | Creates the reference-counted owner of the timing buffer |
| [physlib_timing_buffer_rewind.cpp](physlib_timing_buffer_rewind.cpp) [.h](../../../include/physics_library/base/physlib_timing_buffer_rewind.h) | Resets the write position without erasing previous marks |
| [physlib_timing_label_store.cpp](physlib_timing_label_store.cpp) [.h](../../../include/physics_library/base/physlib_timing_label_store.h) | Keeps one copy of each timing label per source address |
| [physlib_timing_stream_save.cpp](physlib_timing_stream_save.cpp) | Saves the labels before copying a block of timing marks |
| [physlib_clock_create.cpp](physlib_clock_create.cpp) | Creates the clock that reads the processor's time stamp counter |
| [physlib_processor_clock.cpp](physlib_processor_clock.cpp) [.h](../../../include/physics_library/base/physlib_processor_clock.h) | Caches the processor tick rate using the lowest of ten measured counter ratios |
| [physlib_system_time.cpp](physlib_system_time.cpp) | Reads wall clock time in seconds |

### Physics types and their descriptions

| File | What it holds |
| --- | --- |
| [physlib_class_descriptors.cpp](physlib_class_descriptors.cpp) [.h](../../../include/physics_library/base/physlib_class_descriptors.h) | Registers types and description callbacks for shapes, worlds, bodies, filters and joints |
| [physlib_base_type_descriptor.cpp](physlib_base_type_descriptor.cpp) [.h](../../../include/physics_library/base/physlib_base_type_descriptor.h) | Defines the common ancestor of serializable physics types |
| [physlib_type_descriptor.h](../../../include/physics_library/base/physlib_type_descriptor.h) | Type descriptors, settings, member records and inherited field lookups |
| [physlib_type_ancestry.cpp](physlib_type_ancestry.cpp) | Searches an object's type and its ancestors for a matching descriptor address |
| [physlib_type_descriptor_construct.cpp](physlib_type_descriptor_construct.cpp) | Builds static descriptors from names, parents, callbacks and declared fields |
| [physlib_type_descriptor_members.cpp](physlib_type_descriptor_members.cpp) | Counts and retrieves inherited entries before a type's own entries |
| [physlib_type_descriptor_name.cpp](physlib_type_descriptor_name.cpp) | Returns a type's name or zero for an unnamed type |
| [physlib_type_descriptor_name_copy.cpp](physlib_type_descriptor_name_copy.cpp) | Copies a type name and returns its full length even when truncated |
| [physlib_type_descriptor_own_type.cpp](physlib_type_descriptor_own_type.cpp) | Defines the type descriptor shared by the descriptors themselves |
| [physlib_type_descriptor_callbacks.cpp](physlib_type_descriptor_callbacks.cpp) [.h](../../../include/physics_library/base/physlib_type_descriptor_callbacks.h) | Connects descriptor creation and export to callbacks using eight-field records |
| [physlib_type_description_clear.cpp](physlib_type_description_clear.cpp) [.h](../../../include/physics_library/base/physlib_type_description_clear.h) | Clears all eight fields of a type description |
| [physlib_type_descriptor_from_record.cpp](physlib_type_descriptor_from_record.cpp) | Builds a descriptor that shares its settings record's item and member lists |
| [physlib_type_descriptor_export.cpp](physlib_type_descriptor_export.cpp) | Writes six fields while preserving the destination's declared item list and count |
| [physlib_type_descriptor_destroy.cpp](physlib_type_descriptor_destroy.cpp) | Uses the descriptor's inherited cleanup and returns its block with allocation tag `0x19` |
| [physlib_type_descriptor_free.cpp](physlib_type_descriptor_free.cpp) | Returns the allocated block when descriptor construction fails |
| [physlib_default_construction.cpp](physlib_default_construction.cpp) [.h](../../../include/physics_library/base/physlib_default_construction.h) | Leaves existing data untouched when constructing physics settings and temporary bounds |
| [physlib_type_descriptor_storage.h](../../../include/physics_library/base/physlib_type_descriptor_storage.h) | Raw storage in which startup builds the type descriptors of six joints and the sleep controller |

### Reading files and buffers

| File | What it holds |
| --- | --- |
| [physlib_file_reader_open.cpp](physlib_file_reader_open.cpp) | Adds a 4096-byte buffer only if the reader cannot save its position |
| [physlib_stdio_reader.cpp](physlib_stdio_reader.cpp) [.h](../../../include/physics_library/base/physlib_stdio_reader.h) | Reads binary files, tracks read status and returns to saved positions |
| [physlib_buffered_reader_lifetime.cpp](physlib_buffered_reader_lifetime.cpp) | Creates and destroys buffered readers and skips bytes in unbuffered streams |
| [physlib_buffered_reader.cpp](physlib_buffered_reader.cpp) [.h](../../../include/physics_library/base/physlib_buffered_reader.h) | Reads and skips bytes, dropping expired marks and aligning refills to 512-byte boundaries |
| [physlib_buffered_reader_position.cpp](physlib_buffered_reader_position.cpp) | Saves and restores read positions, subtracts unread bytes from `tell` and clears marks on seek |

### Writing files and buffers

| File | What it holds |
| --- | --- |
| [physlib_file_writer_open.cpp](physlib_file_writer_open.cpp) | Opens a file writer with a 4096-byte buffer |
| [physlib_stdio_writer.cpp](physlib_stdio_writer.cpp) [.h](../../../include/physics_library/base/physlib_stdio_writer.h) | Writes and flushes binary files, changes position and closes owned files |
| [physlib_memory_writer.cpp](physlib_memory_writer.cpp) | Sets up output in caller-owned memory with optional space for a terminating zero |
| [physlib_buffered_writer.cpp](physlib_buffered_writer.cpp) [.h](../../../include/physics_library/base/physlib_buffered_writer.h) | Allocates a stream buffer aligned to 64 bytes and attempts one flush during destruction |
| [physlib_buffered_writer_write.cpp](physlib_buffered_writer_write.cpp) | Buffers outgoing bytes and flushes when the next write needs room |
| [physlib_buffered_writer_flush.cpp](physlib_buffered_writer_flush.cpp) | Writes buffered bytes and clears the buffer only after a complete write |
| [physlib_buffered_writer_flush_call.cpp](physlib_buffered_writer_flush_call.cpp) | Flushes the writer's buffer without flushing the underlying stream |
| [physlib_buffered_writer_status.cpp](physlib_buffered_writer_status.cpp) | Checks the underlying stream's status or the space left in a memory buffer |
| [physlib_default_query_response.cpp](physlib_default_query_response.cpp) | Answers false for writer seek support and for reversing collision body order |
| [physlib_stream_writer_seek.cpp](physlib_stream_writer_seek.cpp) | Returns failure for every attempt to reposition the default output stream |

### Text output

| File | What it holds |
| --- | --- |
| [physlib_standard_streams.cpp](physlib_standard_streams.cpp) | Opens the two standard text outputs and gives callers access to them |
| [physlib_debug_writer.cpp](physlib_debug_writer.cpp) | Sends physics messages to the debugger and standard output |
| [physlib_text_stream_on_stream.cpp](physlib_text_stream_on_stream.cpp) | Creates a text writer with its own reference to an existing stream |
| [physlib_text_stream_on_memory.cpp](physlib_text_stream_on_memory.cpp) | Creates a text writer for a caller's memory buffer |
| [physlib_text_stream_write.cpp](physlib_text_stream_write.cpp) | Writes strings, signed and unsigned integers, and formatted text |
| [physlib_text_stream_character.cpp](physlib_text_stream_character.cpp) | Writes one byte and returns the writer for further output |
| [physlib_text_stream_flush.cpp](physlib_text_stream_flush.cpp) | Asks the destination to flush pending text |
| [physlib_text_stream_flush_chained.cpp](physlib_text_stream_flush_chained.cpp) [.h](../../../include/physics_library/base/physlib_text_stream_flush_chained.h) | Flushes pending output and returns the same text writer |
| [physlib_text_stream_destroy.cpp](physlib_text_stream_destroy.cpp) | Drops the text writer's reference to its destination |
| [physlib_output_streams.h](../../../include/physics_library/base/physlib_output_streams.h) | The standard text streams as tree queries use them to report an unknown command |

### Error reports

| File | What it holds |
| --- | --- |
| [physlib_error_report.cpp](physlib_error_report.cpp) [.h](../../../include/physics_library/base/physlib_error_report.h) | Sends plain messages to the installed error handler under a single report ID |
| [physlib_error_handler.cpp](physlib_error_handler.cpp) | Filters reports by ID and counts suppression requests for each source location |
| [physlib_error_silence_lists.cpp](physlib_error_silence_lists.cpp) | Finds, adds and removes entries by ID or by file name and line |
| [physlib_error_handler_output.cpp](physlib_error_handler_output.cpp) | Extracts file names, checks report IDs and writes to the error stream |
| [physlib_report_dispatch.cpp](physlib_report_dispatch.cpp) | Formats reports with the file, line, ID and message and selects a severity callback |
| [physlib_report_output_stubs.cpp](physlib_report_output_stubs.cpp) [.h](../../../include/physics_library/base/physlib_report_output_stubs.h) | Discards reports at every severity level |

### Records and declarations

| File | What it holds |
| --- | --- |
| [physics_allocator.h](../../../include/physics_library/base/physics_allocator.h) | Shared allocator interface for shapes, collision data and other physics objects |
| [physlib_referenced_objects.h](../../../include/physics_library/base/physlib_referenced_objects.h) | Block allocation, temporary stack space and the reference-counted object base |
| [physlib_sized_reference.h](../../../include/physics_library/base/physlib_sized_reference.h) | Reference count and saved block size for services and collision agents |
| [physlib_reference_base.h](../../../include/physics_library/base/physlib_reference_base.h) | Lets embedded services keep an existing reference count instead of starting at one |
| [physlib_object_base.h](../../../include/physics_library/base/physlib_object_base.h) | Reference-counted physics objects with optional names and type information |
| [counted_reference_objects.h](../../../include/physics_library/base/counted_reference_objects.h) | Reference counts and names for physics objects, among them the capsule of movement tests |
| [physlib_named_reference.h](../../../include/physics_library/base/physlib_named_reference.h) | Name lookup and replacement for joints and objects that test whether bodies can sleep |
| [reference_name_registry.h](../../../include/physics_library/base/reference_name_registry.h) | Table mapping object addresses to names and calls to copy or replace them |
| [physlib_array_service.h](../../../include/physics_library/base/physlib_array_service.h) | Reference-counted service with a growable list of eight-byte entries |
| [physlib_string_block.h](../../../include/physics_library/base/physlib_string_block.h) | Shared string header, text length and storage release call |
| [physlib_string_operations.h](../../../include/physics_library/base/physlib_string_operations.h) | Calls to format, copy, measure and search strings and move bytes |
| [physlib_boolean.h](../../../include/physics_library/base/physlib_boolean.h) | One-byte result returned by physics tests |
| [descriptor_callbacks.h](../../../include/physics_library/base/descriptor_callbacks.h) | Type descriptor built from a callback table alone, which nothing in the source uses |
| [physlib_stream_services.h](../../../include/physics_library/base/physlib_stream_services.h) | Startup callback, file stream factories and standard text outputs |
| [physlib_stream_reader.h](../../../include/physics_library/base/physlib_stream_reader.h) | Calls to read, skip, mark and restore byte positions |
| [physlib_text_stream.h](../../../include/physics_library/base/physlib_text_stream.h) | Text writers for memory buffers and existing streams |
| [physlib_default_error_handler.h](../../../include/physics_library/base/physlib_default_error_handler.h) | Error reports and suppression by message ID or source file and line |
| [physlib_floating_point.h](../../../include/physics_library/base/physlib_floating_point.h) | Masks that silence floating point exceptions during physics work and clear their flags afterward |
| [physlib_virtual_methods.h](../../../include/physics_library/base/physlib_virtual_methods.h) | Macros that declare virtual methods of shapes, filters, volumes and agents for the PC version |
