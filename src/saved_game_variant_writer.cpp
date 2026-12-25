// @flags /O1 /Oi /Gr
// Each asynchronous save keeps a copy of the variant in the request until the write finishes.

#include "base_definitions.h"
#include "game_variant_validation.h"
#include "saved_game_file_tasks.h"
#include <string.h>
#include "saved_game_variant_writer.h"
#include "saved_game_progress.h"
#include "saved_game_request_release.h"
#include "saved_game_variant_task.h"
#include "saved_game_catalog.h"

class c_saved_game_request_group;

// If allocation fails, the game saves synchronously. A standalone save also retries
// synchronously if the write fails to start. Otherwise its progress screen handles cleanup.
// Grouped saves leave cleanup to the batch even when the write fails to start.
// @retail 0x215367
void __stdcall saved_game_store_variant(long controller, long file_index, void *variant, long slots)
{
    s_storage_request *pending_request = NULL;
    s_storage_request *request = saved_game_request_allocate((c_saved_game_request_group *)slots, 2);
    pending_request = request;
    if (request)
    {
        s_game_variant *variant_copy = (s_game_variant *)((byte *)request + 0x114);
        memcpy(variant_copy, variant, sizeof(*variant_copy));
        if (game_variant_store_async(file_index, variant_copy, (s_saved_game_file_task *)request))
        {
            if (!slots)
                saved_game_show_progress(controller, request, 0x13000714);
        }
        else if (!slots)
        {
            saved_game_request_free(request);
            pending_request = NULL;
        }
    }
    if (!pending_request)
        game_variant_store((s_game_variant *)variant, file_index);
}
