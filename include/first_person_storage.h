#ifndef FIRST_PERSON_STORAGE_H
#define FIRST_PERSON_STORAGE_H

/* 0x165cc3 allocates four 0x20cc-byte groups and a separate aligned
   orientation buffer. Each allocation has one pointer shared by its users. */
extern void *g_4e9bc8;
extern void *g_165cc3_aligned_data;

#endif
