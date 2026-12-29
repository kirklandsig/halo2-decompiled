// @flags /O1 /Oi /Gr
// Supports single saves and batches. The only caller, game_variant_commit_changes, saves one variant at a time.
// Each asynchronous request owns a copy of the variant so the caller can clear its edit buffer immediately.

#include "base_definitions.h"
#include "game_variant_validation.h"
#include "saved_game_file_tasks.h"
#include <string.h>
#include "saved_game_variant_writer.h"
#include "saved_game_progress.h"
#include "saved_game_request_release.h"
#include "saved_game_variant_task.h"
#include "saved_game_catalog.h"

#define k_saving_variant_title 0x13000714

// Saves a copy of the variant. batch is the address of a c_saved_game_request_group or zero for a single
// save with a progress screen. A full batch leaves the request untracked. A batch with a free slot keeps
// the request even if the write fails to start. A failed batch write gets no synchronous retry.
// Falls back to a synchronous save if allocation fails or a standalone write fails to start.
// Synchronous fallback can reset the caller's variant to Slayer defaults.
// @retail 0x215367
void __stdcall saved_game_store_variant(long controller, long file_index, void *variant, long batch)
{
	s_storage_request *pending_request = NULL;
	s_storage_request *request = saved_game_request_allocate((c_saved_game_request_group *)batch,
		_storage_request_variant);
	pending_request = request;
	if (request)
	{
		s_game_variant *variant_copy = (s_game_variant *)request->data;
		memcpy(variant_copy, variant, sizeof(*variant_copy));
		if (game_variant_store_async(file_index, variant_copy, (s_saved_game_file_task *)request))
		{
			if (!batch)
				saved_game_show_progress(controller, request, k_saving_variant_title);
		}
		else if (!batch)
		{
			saved_game_request_free(request);
			pending_request = NULL;
		}
	}
	if (!pending_request)
		game_variant_store((s_game_variant *)variant, file_index);
}
