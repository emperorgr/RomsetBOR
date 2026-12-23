/* Unit tests for common/ob_json.h and reading it back with common/gameinfo.c.
 * cc -Wno-unused-function -Icommon test/test_json.c common/gameinfo.c -o test_json
 * Usage: test_json <tmp folder>/out.json
 * Writes a JSON array of the sample strings for a second check:
 * python3 -c "import json,sys; json.load(open(sys.argv[1], encoding='utf-8'))" out.json */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gameinfo.h"
#include "ob_json.h"

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static const char *esc(const char *in, int style)
{
    static char out[512];
    ob_json_escape(in, out, sizeof(out), style);
    return out;
}

int main(int argc, char **argv)
{
    const char *samples[] = {
        "data/levels/0/\xd0\xc2\xd1\xa9\xc9\xbd.txt",
        "plain \"q\" \\ \n\r\t\b\f\x01\x1f\x7f",
        "\xc3\xa9 \xe4\xb8\xad \xf0\x9f\x98\x80 \xf4\x8f\xbf\xbf",
        "\xc0\xaf \xe0\x80\xaf \xed\xa0\x80 \xf0\x80\x80\x80 \xf4\x90\x80\x80 \xf5 \x80 \xff",
        "cut \xe4\xb8", "\xf0\x9f\x98", "\xc3", ""
    };
    size_t n = sizeof(samples) / sizeof(samples[0]), i, cap;
    char raw[256];
    FILE *f;

    CHECK(!strcmp(esc("a/b c.txt", 0), "a/b c.txt"));
    CHECK(!strcmp(esc("\xd0\xc2.txt", 0), "\\u00d0\\u00c2.txt"));
    CHECK(!strcmp(esc("\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80", 0), "\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80"));
    CHECK(!strcmp(esc("\xc0\xaf", 0), "\\u00c0\\u00af"));
    CHECK(!strcmp(esc("\xed\xa0\x80", 0), "\\u00ed\\u00a0\\u0080"));
    CHECK(!strcmp(esc("\xf4\x90\x80\x80", 0), "\\u00f4\\u0090\\u0080\\u0080"));
    CHECK(!strcmp(esc("\"\\\n\b", OB_JSON_PLAIN), "\\\"\\\\\\u000a\\u0008"));
    CHECK(!strcmp(esc("\n\r\t\b\f", OB_JSON_NRT), "\\n\\r\\t\\u0008\\u000c"));
    CHECK(!strcmp(esc("\n\b\f", OB_JSON_NRT | OB_JSON_BF), "\\n\\b\\f"));
    CHECK(!strcmp(esc(NULL, 0), ""));

    /* every buffer size: no overrun (exact-size heap block), whole units only */
    for (i = 0; i < n; i++)
        for (cap = 1; cap <= 200; cap++)
        {
            char *out = (char *)malloc(cap), full[512];
            size_t len, pos = 0, unit_end = 0;
            const unsigned char *p = (const unsigned char *)samples[i];
            char unit[8];
            strcpy(full, esc(samples[i], OB_JSON_NRT));
            ob_json_escape(samples[i], out, cap, OB_JSON_NRT);
            len = strlen(out);
            CHECK(len < cap && !strncmp(out, full, len));
            while (*p)
            {
                p += ob_json_unit(p, OB_JSON_NRT, unit);
                pos += strlen(unit);
                if (pos < cap)
                    unit_end = pos;
            }
            CHECK(len == unit_end);
            free(out);
        }

    CHECK(ob_json_latin1_bytes("\xc3\x90\xc3\x82.x", raw, sizeof(raw)) && !strcmp(raw, "\xd0\xc2.x"));
    CHECK(!ob_json_latin1_bytes("abc", raw, sizeof(raw)));
    CHECK(!ob_json_latin1_bytes("\xc3\xa9\xe4\xb8\xad", raw, sizeof(raw)));

    /* info.json escapes give the file's bytes back; a user.json that repeats
     * them as ordinary characters still matches */
    if (argc > 1)
    {
        char info_path[1024], user_path[1024];
        gi_info info;
        snprintf(info_path, sizeof(info_path), "%s.info", argv[1]);
        snprintf(user_path, sizeof(user_path), "%s.user", argv[1]);
        CHECK((f = fopen(info_path, "wb")) != NULL);
        fputs("{\"schema\":1,\"characters\":[{\"id\":", f);
        ob_json_write(f, "\xd0\xc2", OB_JSON_NRT);
        fputs(",\"name\":", f);
        ob_json_write(f, "\xd1\xa9 \xc3\xa9", OB_JSON_NRT);
        fputs(",\"moves\":[{\"id\":", f);
        ob_json_write(f, "\xc9\xfd-1", OB_JSON_NRT);
        fputs("}]}]}", f);
        fclose(f);
        CHECK((f = fopen(user_path, "wb")) != NULL);
        fputs("{\"moves\":{\"\\u00d0\\u00c2\":{"
              "\"\xc3\x89\xc3\xbd-1\":{\"name\":\"caf\\u00e9\"}}}}", f);
        fclose(f);
        CHECK(gi_load_files(info_path, user_path, &info) && info.char_count == 1);
        CHECK(!strcmp(info.characters[0].id, "\xd0\xc2"));
        CHECK(!strcmp(info.characters[0].name, "\xd1\xa9 \xc3\xa9"));
        CHECK(info.characters[0].move_count == 1 &&
              !strcmp(info.characters[0].moves[0].name, "caf\xc3\xa9"));
        gi_info_free(&info);
        remove(info_path);
        remove(user_path);
    }

    if (argc > 1 && (f = fopen(argv[1], "wb")) != NULL)
    {
        fputc('[', f);
        for (i = 0; i < n; i++)
        {
            if (i)
                fputc(',', f);
            ob_json_write(f, samples[i], i & 1 ? OB_JSON_NRT : OB_JSON_PLAIN);
        }
        fputs("]\n", f);
        fclose(f);
    }
    printf("%s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
