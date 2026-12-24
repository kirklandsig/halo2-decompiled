/* These settings tell the path search which surfaces and obstacles an actor can cross. */

#ifndef ACTOR_PATH_SETTINGS_H
#define ACTOR_PATH_SETTINGS_H

#include "base_definitions.h"
#include "path.h"

bool actor_build_path_settings(long actor_index, s_path_settings *settings);

#endif
