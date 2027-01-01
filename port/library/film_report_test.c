/* Check the app's film lines without a decoder.
   clang -Wno-ignored-attributes -ffunction-sections -Wl,--gc-sections -Iport/platform -pthread \
       port/library/film_report_test.c -o build/film_report_test
 */
#include <pthread.h>
#include <stdio.h>
#include "film_file.h"
#include "../compat/not_x86/app_calls.h"
#define PORT_APP 1
#include "film_report.h"

static char report[film_noted_line_bytes];

/* Keep the line just as the app does. */
void port_app_keep(enum port_app_kept about, const char *text)
{
    (void)about;
    snprintf(report, sizeof(report), "%s", text);
}

/* Try every legal next event for one name. The open count does not affect state transitions. */
int main(void)
{
    enum { fresh, playing, closed, missing };
    const char *paths[] = {"", "open", "open / close", "missing"};
    struct film_noted saved[4] = {0};
    struct film_file file = {.rate = 30, .rate_divisor = 1};
    for (int state = fresh; state <= missing; state++) {
        for (int next = playing; next <= missing; next++) {
            if ((state == playing) != (next == closed))
                continue;
            film_noted[0] = saved[state];
            if (next == playing) {
                film_note_file("test", &file);
                film_note_opened("test");
            } else if (next == closed)
                film_note_closed("test", 3, 0.1, -1);
            else {
                film_note_file("test", NULL);
                film_report_once("test", "missing");
            }
            if (!!strstr(report, "closed at picture 3") != (next == closed) ||
                !!strstr(report, "it plays") != (next == playing) ||
                !!strstr(report, "missing") != (next == missing)) {
                fprintf(stderr, "FAIL %s / %s gave %s", paths[state], paths[next], report);
                return 1;
            }
            saved[next] = film_noted[0];
        }
    }
    return 0;
}
