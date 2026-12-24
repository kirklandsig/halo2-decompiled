/* port/macos/host/table.h: the Mac's functions the image may call, by the game's names (table.c) */
struct host_function {
    const char *name;
    void *function;
};
extern const struct host_function host_functions[];
