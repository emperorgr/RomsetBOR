/* Unit tests for common/save_choice.c. Usage: test_save_choice <tmp folder> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "save_choice.h"

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

static void slurp(const char *path, char *out, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(out, 1, size - 1, f) : 0;
    out[n] = 0;
    if (f)
        fclose(f);
}

int main(int argc, char **argv)
{
    char file[1024], text[4096], key[SC_KEY_MAX], key2[SC_KEY_MAX];
    /* build, webm, save_states, analysed, unknown, fatal */
    sc_candidate c[] = {
        { 3711, 0, 1, 1, 9, 0, 0 },    /* 0 too many unknown items */
        { 4153, 0, 1, 1, 0, 0, 0 },    /* 1 */
        { 4456, 0, 0, 1, 0, 0, 0 },    /* 2 the engine that would be used */
        { 4750, 0, 0, 1, 0, 0, 0 },    /* 3 closer, but no save states */
        { 6330, 0, 1, 1, 0, 0, 0 },    /* 4 */
        { 7735, 0, 1, 1, 0, 1, 0 },    /* 5 fatal risk */
        { 8025, 0, 1, 1, 2, 0, 0 },    /* 6 */
        { 8025, 1, 1, 1, 2, 0, 0 },    /* 7 webm */
    };
    int n = (int)(sizeof(c) / sizeof(c[0])), i;

    if (argc < 2)
        return 2;
    CHECK(sc_mode_parse("Ask") == SC_ASK && sc_mode_parse("ALWAYS") == SC_ALWAYS);
    CHECK(sc_mode_parse("never") == SC_NEVER && sc_mode_parse("on") == -1 && sc_mode_parse(NULL) == -1);

    CHECK(sc_pick_alternative(c, n, 2, 0, 0) == 1);         /* 4153 is nearest */
    CHECK(sc_pick_alternative(c, n, 2, 1, 0) == 7);         /* videos */
    CHECK(sc_pick_alternative(c, n, 2, 1, 8025) == 7);
    CHECK(sc_pick_alternative(c, n, 2, 0, 3711) == -1);
    c[1].unknown_count = 1;
    CHECK(sc_pick_alternative(c, n, 2, 0, 0) == 4);         /* fewer unknown wins */
    c[1].unknown_count = 5; c[4].unknown_count = 6; c[6].analysed = c[7].analysed = 0;
    CHECK(sc_pick_alternative(c, n, 2, 0, 0) == 1);         /* 5 is the limit */
    c[1].unknown_count = 6;
    CHECK(sc_pick_alternative(c, n, 2, 0, 0) == -1);        /* nothing trustworthy */
    for (i = 0; i < n; i++)
        c[i].save_states = 0;
    CHECK(sc_pick_alternative(c, n, 2, 0, 0) == -1);

    snprintf(file, sizeof(file), "%s/choices.txt", argv[1]);
    CHECK(sc_store_get(file, "fp:aa", NULL, 0) == SC_NONE);
    CHECK(sc_store_reset(file));                            /* nothing to forget */
    CHECK(sc_store_put(file, "fp:aa", SC_YES, "4153") && sc_store_get(file, "fp:aa", NULL, 0) == SC_YES);
    CHECK(sc_store_put(file, "path:/g/\xce\x91 b.pak", SC_NO, "4153"));
    CHECK(sc_store_get(file, "path:/g/\xce\x91 b.pak", NULL, 0) == SC_NO && sc_store_get(file, "fp:aa", NULL, 0) == SC_YES);
    CHECK(sc_store_put(file, "fp:aa", SC_PENDING, "4153") && sc_store_get(file, "fp:aa", NULL, 0) == SC_PENDING);
    CHECK(sc_store_put(file, "fp:aa", SC_NONE, "4153") && sc_store_get(file, "fp:aa", NULL, 0) == SC_NONE);
    CHECK(sc_store_get(file, "path:/g/\xce\x91 b.pak", NULL, 0) == SC_NO);
    CHECK(sc_store_reset(file) && sc_store_get(file, "path:/g/\xce\x91 b.pak", NULL, 0) == SC_NONE);

    {
        char e[SC_ENGINE_MAX];
        CHECK(sc_store_put(file, "fp:bb", SC_NO, "8025_webm"));
        CHECK(sc_store_get(file, "fp:bb", e, sizeof(e)) == SC_NO && !strcmp(e, "8025_webm"));
        CHECK(!sc_store_put(file, "fp:cc", SC_YES, ""));       /* an answer needs its engine */
        CHECK(!sc_store_put(file, "fp:cc", SC_YES, "a\tb"));
        CHECK(sc_store_put(file, "fp:cc", SC_FAILED, NULL));
        CHECK(sc_store_get(file, "fp:cc", e, sizeof(e)) == SC_FAILED && !e[0]);
        CHECK(sc_store_reset(file));
    }
    c[1].save_states = c[4].save_states = 1;
    c[1].unknown_count = 0; c[4].unknown_count = 3;
    c[4].analysed = 1;
    CHECK(sc_pick_alternative(c, n, 2, 0, 0) == 1);
    c[4].has_progress = 1;                                  /* its saves win */
    CHECK(sc_pick_alternative(c, n, 2, 0, 0) == 4);
    c[4].unknown_count = 6;                                 /* but not if unfit */
    CHECK(sc_pick_alternative(c, n, 2, 0, 0) == 1);
    CHECK(sc_config_set(file, "save_state_question", "never"));
    slurp(file, text, sizeof(text));
    CHECK(!strcmp(text, "save_state_question=never\n"));
    {
        FILE *f = fopen(file, "wb");
        fputs("\xEF\xBB\xBF" "Save-State-Question=ask\r\n; c\r\nsave_state_question_x=1\r\nscale=3", f);
        fclose(f);
    }
    CHECK(sc_config_set(file, "save_state_question", "always"));
    slurp(file, text, sizeof(text));
    CHECK(!strcmp(text, "\xEF\xBB\xBF" "save_state_question=always\r\n; c\r\nsave_state_question_x=1\r\nscale=3"));

    CHECK(sc_key(NULL, argv[1], key, sizeof(key)) && !strncmp(key, "path:", 5) &&
          key[5] && !strchr(key, '\\') && strchr(key + 5, '/') != NULL);
    snprintf(file, sizeof(file), "%s/./", argv[1]);
    CHECK(sc_key("/no/such.pak", file, key2, sizeof(key2)) && !strcmp(key, key2));
    CHECK(!sc_key(NULL, "", key, sizeof(key)));

    snprintf(file, sizeof(file), "%s/", argv[1]);
    printf("%s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
