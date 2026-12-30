/* Set the low-pass filters for the sample comparisons. In filter.c a
   cutoff of zero leaves the filter open and 0xf000 (-4096) halves the
   step. Both use 0x8000 for damping of 1. */
#ifndef PORT_SOUND_SAMPLE_FILTERS_TEST_H
#define PORT_SOUND_SAMPLE_FILTERS_TEST_H

#include "state.h"

static const DSFILTERDESC open_filter = {DSFILTER_MODE_DLS2, 0, {0, 0x8000}};
static const DSFILTERDESC wall = {DSFILTER_MODE_DLS2, 0, {0xf000, 0x8000}};

#endif
