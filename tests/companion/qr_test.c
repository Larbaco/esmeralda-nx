/* companion_qr.c: the URL a QR code carries, the code's size for each, the refusals, and the wanted/shown cycle.
 *   qr_test                  runs the checks
 *   qr_test --matrix TEXT    prints the QR code of TEXT: its side, then one row of '#' and '.' per line
 * tests/companion/qr_check.py decodes the matrices with OpenCV when that is installed. */
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "companion_qr.h"

static int failures;
#define CHECK(cond, what)                                                                                     \
    do {                                                                                                      \
        if (!(cond)) {                                                                                        \
            printf("FAIL %s\n", what);                                                                        \
            failures++;                                                                                       \
        }                                                                                                     \
    } while (0)

static uint32_t ip(const char *text)
{
    struct in_addr a;

    inet_pton(AF_INET, text, &a);
    return a.s_addr;
}

int main(int argc, char **argv)
{
    static struct companion_qr qr, seen;
    char url[96];

    if (argc == 3 && strcmp(argv[1], "--matrix") == 0) {
        if (!companion_qr_encode(argv[2], &qr))
            return 1;
        printf("%d\n", qr.side);
        for (int y = 0; y < qr.side; y++) {
            for (int x = 0; x < qr.side; x++)
                putchar(qr.dark[y * qr.side + x] ? '#' : '.');
            putchar('\n');
        }
        return 0;
    }
    CHECK(companion_qr_url(ip("192.0.2.7"), 8765, "auto", url, sizeof url) > 0 && strcmp(url, "http://192.0.2.7:8765/?theme=auto") == 0, "the URL");
    CHECK(companion_qr_url(ip("192.168.100.200"), 8774, "night", url, sizeof url) > 0
              && strcmp(url, "http://192.168.100.200:8774/?theme=night") == 0, "the longest URL");
    CHECK(companion_qr_url(ip("192.0.2.7"), 8765, "auto", url, 10) == 0, "a buffer that is too small");
    CHECK(companion_qr_encode("http://192.0.2.7:8765/?theme=auto", &qr) && qr.side == 29, "a short address is a version 3 code (29 modules)");
    CHECK(companion_qr_encode("http://192.168.100.200:8774/?theme=night", &qr) && qr.side == 29, "the longest one is still version 3");
    {
        int dark = 0;

        for (int i = 0; i < qr.side * qr.side; i++)
            dark += qr.dark[i];
        CHECK(dark > qr.side * qr.side / 4 && dark < qr.side * qr.side * 3 / 4, "about half the modules are dark");
        /* the three finder patterns: a 7x7 dark ring around a 3x3 dark square, and the timing row between them */
        for (int c = 0; c < 3; c++) {
            int x0 = c == 1 ? qr.side - 7 : 0, y0 = c == 2 ? qr.side - 7 : 0;

            for (int y = 0; y < 7; y++)
                for (int x = 0; x < 7; x++) {
                    int ring = x == 0 || x == 6 || y == 0 || y == 6, core = x >= 2 && x <= 4 && y >= 2 && y <= 4;

                    CHECK(qr.dark[(y0 + y) * qr.side + x0 + x] == (ring || core), "a finder pattern");
                }
        }
        for (int x = 8; x < qr.side - 8; x++)
            CHECK(qr.dark[6 * qr.side + x] == (x % 2 == 0), "the timing pattern");
    }
    {
        char big[400];

        memset(big, 'x', sizeof big - 1);
        big[sizeof big - 1] = '\0';
        CHECK(!companion_qr_encode(big, &qr) && qr.side == 0, "a text too long for version 8 is refused");
    }
    /* wanted / shown / hidden: the events, the 250 ms memory and the matrix copied out */
    CHECK(!companion_qr_current(&seen), "nothing is shown before it is asked for");
    CHECK(companion_qr_wanted(true, 0, 8765) == 0 && !companion_qr_current(&seen), "no address, no code");
    CHECK(companion_qr_wanted(true, ip("192.0.2.7"), 8765) == 1, "the first ask shows it");
    CHECK(companion_qr_wanted(true, ip("192.0.2.7"), 8765) == 0, "asking again is no event");
    CHECK(companion_qr_current(&seen) && seen.side == 29 && companion_qr_side() == 29, "the render thread reads the code");
    CHECK(companion_qr_wanted(true, ip("192.0.2.9"), 8766) == 0 && companion_qr_current(&seen), "a new address re-encodes with no event");
    usleep(300 * 1000);
    CHECK(!companion_qr_current(&seen), "the page stops asking, the code goes within 250 ms");
    CHECK(companion_qr_wanted(true, ip("192.0.2.7"), 8765) == 0, "asking again after a pause is not a new event (it never hid)");
    CHECK(companion_qr_wanted(false, 0, 0) == -1 && !companion_qr_current(&seen), "the cursor leaves: hidden");
    CHECK(companion_qr_wanted(false, 0, 0) == 0, "and that is one event");
    companion_qr_set_theme("sun");
    CHECK(companion_qr_wanted(true, ip("192.0.2.7"), 8765) == 1 && companion_qr_current(&seen), "shown again");
    companion_qr_set_theme("purple");
    if (failures == 0)
        printf("ok\n");
    return failures != 0;
}
