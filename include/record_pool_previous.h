/* Walking backwards through the occupied slots of a record pool. */

#ifndef RECORD_POOL_PREVIOUS_H
#define RECORD_POOL_PREVIOUS_H

struct s_record_pool;

/* Searches backwards from the preceding slot, or from the highest used slot for -1. */
long __fastcall record_pool_previous_used(s_record_pool *data, long datum_index);

#endif
