/* port/macos/host/table.h: the Mac's functions the image may call, by the game's names. The list itself, table.c, is
   written by build_host.py; it ends with an empty name. */
struct host_function {
    const char *name;
    void *function;
};
extern const struct host_function host_functions[];
