#ifndef RECORD_POOL_LAST_H
#define RECORD_POOL_LAST_H

struct s_record_pool;

/* Returns the index of the last element in use of a data array, or NONE if it is empty. */
long __fastcall data_last_index(s_record_pool *data);

#endif
