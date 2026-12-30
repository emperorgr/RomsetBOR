/* Small driver for test/test_game_db.py around common/game_db.c.
 *   gdbt lookup <lookup_file> <file> <save_dir> [off]
 * prints "match <engine>\t<name>" or "none"; log lines are printed as
 * "log: <line>". */
#include <stdio.h>
#include <string.h>

#include "game_db.h"

static void log_line(const char *line)
{
    printf("log: %s\n", line ? line : "");
    fflush(stdout);
}

int main(int argc, char **argv)
{
    gdb_match m;

    if (argc >= 5 && !strcmp(argv[1], "lookup"))
    {
        int enabled = !(argc > 5 && !strcmp(argv[5], "off"));
        gdb_configure(enabled, argv[2]);
        gdb_set_log(log_line);
        if (!gdb_lookup(argv[3], argv[4], &m))
            puts("none");
        else
            printf("match %s\t%s\n", m.engine, m.name);
        return 0;
    }
    return 2;
}
