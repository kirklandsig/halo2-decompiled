/* Saves an edited game variant, alone behind a progress screen or as part of a batch.
   Each asynchronous save keeps a copy of the variant in its request until the write finishes. */

#ifndef SAVED_GAME_VARIANT_WRITER_H
#define SAVED_GAME_VARIANT_WRITER_H

/* Saves one s_game_variant. batch is the address of a c_saved_game_request_group, or zero for a single save.
   A single save shows progress if the asynchronous write starts and saves synchronously if it does not.
   A batch with a free slot keeps the request even if its write fails to start. A full batch leaves the
   new request untracked. Without memory for a request the save is always synchronous.
   A synchronous save replaces the caller's variant with Slayer defaults if validation fails. */
void __stdcall saved_game_store_variant(long controller, long file_index, void *variant, long batch);

#endif
