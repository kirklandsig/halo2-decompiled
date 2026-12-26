/* Starting and ending a cutscene switches between two bloom fades kept by the renderer. */

#ifndef CUTSCENE_BEGIN_END_H
#define CUTSCENE_BEGIN_END_H

#include "base_definitions.h"

/* The first byte selects the cutscene fade when set and the gameplay fade when clear. */
extern byte *g_bloom_settings;

#endif
