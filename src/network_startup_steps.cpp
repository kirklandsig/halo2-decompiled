// @flags /O2 /Ob0 /Gr
/* Two steps of network startup in network_startup.cpp: loading the built-in network settings and registering
   the game results message. Inlining is disabled to match the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "network_configuration_records.h"
#include "pending_messages.h"
#include "network_message_types.h"
#include "simulation_message_codecs.h"

/* Loads the built-in network settings through the set_defaults callback of the file request.
   A new sign-in uses the same request to download replacement settings from Xbox Live.
   Sets the file's data and defaults flags if the callback succeeds and clears both if it fails.
   Without a callback it changes nothing. */
// @retail 0x662f0
void network_configuration_initialize()
{
	if (g_network_configuration_online_file.definition && g_network_configuration_online_file.definition->set_defaults)
	{
		bool success = g_network_configuration_online_file.definition->set_defaults(&g_network_configuration_online_file);

		if (success)
			g_network_configuration_online_file.flags |= _pending_request_has_data_flag;
		else
			g_network_configuration_online_file.flags &= ~_pending_request_has_data_flag;
		if (success)
			g_network_configuration_online_file.flags |= _pending_request_has_defaults_flag;
		else
			g_network_configuration_online_file.flags &= ~_pending_request_has_defaults_flag;
	}
}

/* Registers the game results message. Its size in memory is fixed, but its encoded size varies. */
// @retail 0xb2cc0
void network_message_types_register_game_results(c_network_message_type_table *collection)
{
	REGISTER_MESSAGE_TYPE(collection, _network_message_type_game_results, "game-results",
		k_game_results_message_size, message_game_results_encode, message_game_results_decode);
}
