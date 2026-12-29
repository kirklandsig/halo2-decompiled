# The tools that all other code uses

Pools of records, strings, files, messages packed bit by bit, compression: this folder holds the plain tools under the game's rules.
Almost nothing here knows about weapons or players.
The word to know is pool: most things that come and go, such as objects, actors and threads of scripts, are records in a pool of fixed size.
`NONE`, which is -1, means a missing index everywhere in the source.

The subfolder [math](math/README.md) holds vectors, rotations, shapes, colors, curves and random numbers.

## How it works

1. **Records in pools.** [`data_new`](record_pool.cpp) makes a pool with room for a fixed number of records.
   [`record_pool_allocate`](record_pool.cpp) hands one out and returns its index. The low 16 bits of the index name the place. The high 16
   hold a salt, a number that changes with each new record. [`record_pool_lookup`](record_pool.cpp) compares it with the record's own and
   returns nothing if the old record is gone. So other code can keep an index and ask whether the thing still exists.
2. **Names as numbers.** Markers, animations, menu labels and other names are numbers, called string identifiers.
   [string_handles.h](../../include/base/string_handles.h) lists those that the code uses. The highest byte is the length of the string.
3. **Work in the background.** [`async_queue_start`](async.cpp) starts one worker thread at startup. A function such as
   [`async_read_queue_task`](async_file_tasks.cpp) puts a file operation in the queue with a priority and the address of a flag.
   [`async_work_loop`](async.cpp) always takes the first task, gives it a turn and sets the flag when the task is complete. Long
   operations go in steps, so an urgent one can pass between two of them.
4. **Bit streams.** A network message uses only as many bits as each value needs.
   [`bitstream_write_number`](bitstream_reading_and_writing.cpp) writes a number in a given count of bits. If a part of a message does
   not fit, the writer can go back to a saved position. [`bitstream_write_direction_and_length`](bitstream_vectors.cpp) packs a velocity.
5. **Compression.** [`zlib_block_compress`](zlib_block_compress.cpp) packs uploads and the game state for a machine that joins a game.
   It puts the original size in front, and [`zlib_block_decompress`](zlib_block_decompress.cpp) unpacks the block again.

Some headers serve only the version for the PC. Where that version differs from the console's, the source says so with a macro of
[port_differences.h](../../include/base/port_differences.h).

## Where to start

- [base_definitions.h](../../include/base/base_definitions.h) shows the short type names and macros used all over the source.
- [data_array.h](../../include/base/data_array.h) shows how to walk through a pool and look up a record.
- [async_file_tasks.cpp](async_file_tasks.cpp) shows each file operation as a pair: a function that queues it and one that does it.
- [unicode_strings.cpp](unicode_strings.cpp) shows conversions between kinds of text. Fonts and translations are in [menus_and_screens/text](../menus_and_screens/text/README.md).
- [fixed_hash_table.cpp](fixed_hash_table.cpp) shows the table behind the font letters and other quick lookups.
- The blocks of memory that pools live in come from [memory](../memory/README.md). The messages that use bit streams are in [network](../network/README.md).

## The files

### Record pools and tables

| File | What it holds |
| --- | --- |
| [record_pool.cpp](record_pool.cpp) [.h](../../include/base/record_pool.h) | Allocates and frees records, checks salts and walks occupied slots |
| [data_iterator.cpp](data_iterator.cpp) [.h](../../include/base/data_iterator.h) | Advances to the next occupied record and remembers its address and indices |
| [record_pool_last.cpp](record_pool_last.cpp) [.h](../../include/base/record_pool_last.h) | Walks forward through occupied slots to find the last one |
| [record_pool_previous.cpp](record_pool_previous.cpp) [.h](../../include/base/record_pool_previous.h) | Scans slot salts backwards to find the preceding occupied record |
| [record_pool_dispose.cpp](record_pool_dispose.cpp) | Clears the pool header and frees the block if the pool has an allocator |
| [fixed_hash_table.cpp](fixed_hash_table.cpp) [.h](../../include/base/fixed_hash_table.h) | Stores, finds and removes entries by key in fixed-size tables |
| [reference_lists.cpp](reference_lists.cpp) [.h](../../include/base/reference_lists.h) | Lists of keyed references in a pool, as for scripts' object lists and a level's areas |

### Arrays, bits and blocks of memory

| File | What it holds |
| --- | --- |
| [array_construction.cpp](array_construction.cpp) [.h](../../include/base/array_construction.h) | Constructs array elements in order from first to last |
| [array_sort.cpp](array_sort.cpp) [.h](../../include/base/array_sort.h) | Uses quicksort, selection sort for small partitions and binary search for sorted arrays |
| [array_fill.cpp](array_fill.cpp) [.h](../../include/base/array_fill.h) | Sets sixteen numbers to one value, for the rows of the profile selection screen |
| [cseries_memory.cpp](cseries_memory.cpp) [.h](../../include/base/cseries_memory.h) | Compares two memory blocks for equality and order |
| [bitset.cpp](bitset.cpp) [.h](../../include/base/bitset.h) | Calculates index widths, unions bit sets, counts set bits and finds the highest |
| [bit_vector.cpp](bit_vector.cpp) [.h](../../include/base/bit_vector.h) | Tests and sets single bits, in the header, and intersects whole 32-bit words |

### Strings and text

| File | What it holds |
| --- | --- |
| [unicode_strings.cpp](unicode_strings.cpp) [.h](../../include/base/unicode_strings.h) | Copies, joins, formats and converts Unicode text and finds permitted line breaks |
| [unicode_string_format.cpp](unicode_string_format.cpp) [.h](../../include/base/unicode_string_format.h) | Formats Unicode text and limits the result to 255 code units |
| [utf8_string.cpp](utf8_string.cpp) [.h](../../include/base/utf8_string.h) | Converts UTF-16 text to UTF-8, encoding surrogate halves separately |
| [string_format.cpp](string_format.cpp) [.h](../../include/base/string_format.h) | Writes or appends formatted text and cuts it off at the end of the buffer |
| [string_length_limited.cpp](string_length_limited.cpp) [.h](../../include/base/string_length_limited.h) | Counts bytes up to the first zero or the end of the buffer |
| [string_append.cpp](string_append.cpp) [.h](../../include/base/string_append.h) | Appends as much of a suffix as fits in a 256-byte string |
| [string_compare_ignore_case.cpp](string_compare_ignore_case.cpp) [.h](../../include/base/string_compare_ignore_case.h) | Compares two strings without distinguishing uppercase from lowercase letters |
| [string_id_numbers.cpp](string_id_numbers.cpp) [.h](../../include/base/string_id_numbers.h) | Converts numbers from zero through 100 into identifiers for numbered text entries |

### Files and background work

| File | What it holds |
| --- | --- |
| [async.cpp](async.cpp) [.h](../../include/base/async.h) | Manages free task records, orders work by priority and runs the worker thread |
| [async_work.cpp](async_work.cpp) | Queues a callback with a copy of up to 35 bytes of arguments |
| [async_file_tasks.cpp](async_file_tasks.cpp) [.h](../../include/base/async_file_tasks.h) | Opens, reads, writes, copies, resizes, measures, flushes and closes files in the background |
| [files.cpp](files.cpp) [.h](../../include/base/files.h) | Creates and deletes files and directories, reads and writes files and checks timestamps |
| [file_reference_path.cpp](file_reference_path.cpp) [.h](../../include/base/file_reference_path.h) | Rebuilds an absolute path from a file reference, preserving an explicit drive |
| [file_search.cpp](file_search.cpp) [.h](../../include/base/file_search.h) | Searches directories and subdirectories and joins or separates parts of a path |

### Bit streams, checksums and compression

| File | What it holds |
| --- | --- |
| [bitstream_reading_and_writing.cpp](bitstream_reading_and_writing.cpp) [.h](../../include/base/bitstream_reading_and_writing.h) | Reads and writes packed numbers, text and directions and rolls back unfinished writes |
| [bitstream_vectors.cpp](bitstream_vectors.cpp) [.h](../../include/base/bitstream_vectors.h) | Packs and unpacks velocities, writes orientations and compares directions and lengths within tolerances |
| [crc.cpp](crc.cpp) [.h](../../include/base/crc.h) | Builds a lookup table on first use and updates a running CRC-32 |
| [checksum_mmx.cpp](checksum_mmx.cpp) [.h](../../include/base/checksum_mmx.h) | XORs eight-byte words, starting from a seed for an odd count of them, then XORs the two halves |
| [zlib_block_compress.cpp](zlib_block_compress.cpp) [.h](../../include/base/zlib_block_compress.h) | Compresses uploads and game state for joining machines and records the original size |
| [zlib_block_decompress.cpp](zlib_block_decompress.cpp) [.h](../../include/base/zlib_block_decompress.h) | Unpacks compressed blocks and reports the number of bytes recovered |
| [zlib_deflate_block.cpp](zlib_deflate_block.cpp) | Compresses a complete buffer and releases the compression stream's memory |
| [zlib_inflate_streams.cpp](zlib_inflate_streams.cpp) [.h](../../include/base/zlib_inflate_streams.h) | Unpacks complete buffers and creates, resets and frees decompression streams |
| [zlib_inflate_loop.cpp](zlib_inflate_loop.cpp) | Decodes blocks and checks the header and final checksum for wrapped streams |

### Time

| File | What it holds |
| --- | --- |
| [local_time.cpp](local_time.cpp) [.h](../../include/base/local_time.h) | Reads the local date and time for holiday checks and object behavior |
| [timing_counters_and_fixups.cpp](timing_counters_and_fixups.cpp) | Starts, stops and resumes a stopwatch and converts processor counter ticks to seconds |
| [timing_counters.h](../../include/base/timing_counters.h) | Record of a stopwatch that counts processor ticks, with calls to start, stop and resume it |

### Headers for the PC version

| File | What it holds |
| --- | --- |
| [port_differences.h](../../include/base/port_differences.h) | Macros that mark where the PC version differs from the console's, line by line |
| [game_notes.h](../../include/base/game_notes.h) | Call that writes a note to the PC version's log, once per run for each text |
| [port_startup_values.h](../../include/base/port_startup_values.h) | Startup values that the PC version has to set for a handful of variables |
| [whole_byte.h](../../include/base/whole_byte.h) | Type of a byte that the console's code calls a bool although it holds other values |

### Records and declarations

| File | What it holds |
| --- | --- |
| [base_definitions.h](../../include/base/base_definitions.h) | Common numeric types, missing values, array sizes, table access and flag tests |
| [layout_checks.h](../../include/base/layout_checks.h) | Compile-time checks for console record sizes and field offsets |
| [data_array.h](../../include/base/data_array.h) | Fixed-size record pools, iterators and calls to allocate and look up records |
| [record_pool_slot.h](../../include/base/record_pool_slot.h) | Salt that distinguishes successive occupants and a way to locate each slot |
| [data_slot_walk.h](../../include/base/data_slot_walk.h) | Calls to find occupied slots and walk through a record pool |
| [fixed_hash_table_layout.h](../../include/base/fixed_hash_table_layout.h) | Table and entry records with buckets, a free list and key comparison callbacks |
| [bitstream.h](../../include/base/bitstream.h) | Bit stream records and calls for buffers, flags, strings, checkpoints and overflow tests |
| [job_queue.h](../../include/base/job_queue.h) | File and font task records, queue nodes and the call to queue a callback |
| [async_write.h](../../include/base/async_write.h) | Call to queue a file write without forcing a disk flush |
| [string_handles.h](../../include/base/string_handles.h) | String identifiers for animations, markers, shader inputs, HUD elements and menu labels |
| [unicode_characters.h](../../include/base/unicode_characters.h) | Character codes, decoded character record and call to copy text into a fixed buffer |
