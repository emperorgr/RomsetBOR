/* Checks the AnyBOR-style build routing used by RomsetBOR detection. */
#include <stdio.h>
#include "detect.h"

int main(void)
{
    static const int main_ids[] = { 3711, 4153, 6391, 7555, 7735, 8025 };
    static const int full_ids[] = {
        3711, 4153, 4432, 4453, 4456, 4574, 4580, 4583, 4596, 4624, 4626,
        4642, 4665, 4682, 4696, 4742, 4750, 4905, 5134, 6119, 6175, 6187,
        6196, 6212, 6223, 6238, 6258, 6271, 6276, 6291, 6297, 6315, 6325,
        6330, 6384, 6385, 6391, 7142, 7530, 7555, 7735, 8025
    };
    int failures = 0;

#define CHECK(label, got, want) do { \
        int g_ = (got), w_ = (want); \
        if (g_ != w_) { \
            fprintf(stderr, "FAIL %s: got %d, want %d\n", label, g_, w_); \
            failures++; \
        } else printf("ok %s = %d\n", label, g_); \
    } while (0)

    CHECK("6392 full -> 6391", ob_detect_route_build(6392, full_ids, 42), 6391);
    CHECK("6400 full -> 6391", ob_detect_route_build(6400, full_ids, 42), 6391);
    CHECK("6412 main -> 6391", ob_detect_route_build(6412, main_ids, 6), 6391);
    CHECK("6391 exact stays normal", ob_detect_route_build(6391, full_ids, 42), 0);
    CHECK("6390 alias full -> 6391", ob_detect_route_build(6390, full_ids, 42), 6391);
    CHECK("7533 alias full -> 7530", ob_detect_route_build(7533, full_ids, 42), 7530);
    CHECK("7532 full -> 7530", ob_detect_route_build(7532, full_ids, 42), 7530);
    CHECK("7532 main -> 7555", ob_detect_route_build(7532, main_ids, 6), 7555);
    CHECK("7556 full -> 7555", ob_detect_route_build(7556, full_ids, 42), 7555);
    CHECK("7556 main -> 7555", ob_detect_route_build(7556, main_ids, 6), 7555);
    CHECK("8026 full -> 8025", ob_detect_route_build(8026, full_ids, 42), 8025);
    CHECK("8026 main -> 8025", ob_detect_route_build(8026, main_ids, 6), 8025);
    CHECK("6240 alias full -> 6238", ob_detect_route_build(6240, full_ids, 42), 6238);
    CHECK("6245 alias full -> 6238", ob_detect_route_build(6245, full_ids, 42), 6238);
    CHECK("6203 alias full -> 6212", ob_detect_route_build(6203, full_ids, 42), 6212);
    CHECK("4699 alias full -> 4696", ob_detect_route_build(4699, full_ids, 42), 4696);
    CHECK("4701 alias full -> 4696", ob_detect_route_build(4701, full_ids, 42), 4696);
    CHECK("6240 main alias absent -> normal", ob_detect_route_build(6240, main_ids, 6), 0);
    CHECK("4086 normal rule", ob_detect_route_build(4086, full_ids, 42), 0);
    CHECK("5926 normal rule", ob_detect_route_build(5926, full_ids, 42), 0);
    CHECK("invalid build", ob_detect_route_build(0, full_ids, 42), 0);

    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    puts("all route checks passed");
    return 0;
}
