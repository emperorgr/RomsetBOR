/* Small driver for test/test_known_games.py around common/known_games.c.
 *   kgt fp <file>                          print the fingerprint or "-"
 *   kgt find <file> <list|-> [off]         print "<status> <engine> <source> <title>"
 *   kgt sorted                             check the built-in table's order */
#include <stdio.h>
#include <string.h>

#include "known_games.h"

int main(int argc, char **argv)
{
    unsigned char fp[KG_FINGERPRINT_LEN];
    kg_match m;
    size_t i;
    int status;

    if (argc >= 3 && !strcmp(argv[1], "fp"))
    {
        if (!kg_fingerprint(argv[2], fp))
        {
            puts("-");
            return 0;
        }
        for (i = 0; i < sizeof(fp); i++)
            printf("%02x", fp[i]);
        putchar('\n');
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "find"))
    {
        if (argc > 4 && !strcmp(argv[4], "off"))
            kg_configure(0, NULL);
        status = kg_find_for_pak(argv[2], strcmp(argv[3], "-") ? argv[3] : NULL, &m);
        if (status == KG_NONE)
            puts("none");
        else
        {
            printf("%s %s %s %s", status == KG_MATCH ? "match" : "overridden",
                   m.engine, m.from_file ? "file" : "builtin", m.title);
            if (m.builtin_engine[0])
                printf(" [built-in %s]", m.builtin_engine);
            putchar('\n');
        }
        return 0;
    }
    if (argc >= 2 && !strcmp(argv[1], "sorted"))
    {
        for (i = 1; i < kg_table_count; i++)
            if (memcmp(kg_table[i - 1].fp, kg_table[i].fp, KG_FINGERPRINT_LEN) >= 0)
                return 1;
        printf("%lu\n", (unsigned long)kg_table_count);
        return 0;
    }
    return 2;
}
