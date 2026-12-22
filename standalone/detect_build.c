/*
 * FartsBOR - --detect-build / --detect-build-batch.
 *
 * Reads a .pak or an unpacked game folder without starting an engine and
 * writes the per-engine vocabulary analysis, hints and recommendation as
 * JSON. Batch mode walks a folder of loose paks and game folders.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <sys/stat.h>
#include <dirent.h>

#include "detect.h"
#include "fb_content.h"
#include "known_games.h"

#ifdef _WIN32
typedef struct _stat64 db_stat_t;
static int db_stat(const char *path, db_stat_t *st) { return _stat64(path, st) == 0; }
#else
typedef struct stat db_stat_t;
static int db_stat(const char *path, db_stat_t *st) { return stat(path, st) == 0; }
#endif

#define MAX_ENGINES 64

/* ------------------------------------------------------------------------ */
/* Small helpers                                                            */
/* ------------------------------------------------------------------------ */

static int ci_equal(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

static int ci_ends_with(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix), i;
    if (m > n) return 0;
    s += n - m;
    for (i = 0; i < m; i++)
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)suffix[i]))
            return 0;
    return 1;
}

static int is_dir(const char *path)
{
    db_stat_t st;
    return db_stat(path, &st) && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int has_file(const char *dir, const char *name)
{
    char path[2048];
    FILE *f;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static const char *basename_of(const char *p)
{
    const char *b = p, *q;
    for (q = p; *q; q++)
        if (*q == '/' || *q == '\\') b = q + 1;
    return b;
}

/* ------------------------------------------------------------------------ */
/* Engine list from the core option ("auto|8025_webm|8025|...|3711")        */
/* ------------------------------------------------------------------------ */

static int collect_engines(const char *values, int *ids,
                           char names[MAX_ENGINES][32], int max)
{
    char buf[4096], *tok;
    int n = 0, i;

    if (!values || !values[0]) return 0;
    snprintf(buf, sizeof(buf), "%s", values);
    for (tok = strtok(buf, "|"); tok && n < max; tok = strtok(NULL, "|"))
    {
        if (!tok[0] || ci_equal(tok, "auto")) continue;
        snprintf(names[n], 32, "%s", tok);
        n++;
    }
    /* engine_values is newest first; detection wants oldest first */
    for (i = 0; i < n / 2; i++)
    {
        char t[32];
        snprintf(t, sizeof(t), "%s", names[i]);
        snprintf(names[i], 32, "%s", names[n - 1 - i]);
        snprintf(names[n - 1 - i], 32, "%s", t);
    }
    for (i = 0; i < n; i++)
        ids[i] = atoi(names[i]);
    return n;
}

/* ------------------------------------------------------------------------ */
/* JSON output                                                              */
/* ------------------------------------------------------------------------ */

static void json_string(FILE *f, const char *s)
{
    fputc('"', f);
    for (; s && *s; s++)
    {
        unsigned char c = (unsigned char)*s;
        switch (c)
        {
        case '"':  fputs("\\\"", f); break;
        case '\\': fputs("\\\\", f); break;
        case '\n': fputs("\\n", f); break;
        case '\r': fputs("\\r", f); break;
        case '\t': fputs("\\t", f); break;
        default:
            if (c < 0x20) fprintf(f, "\\u%04x", c);
            else fputc(c, f);
        }
    }
    fputc('"', f);
}

static void write_hints(FILE *f, const ob_detect_hints *h)
{
    fputs("\"hints\":{", f);
    fprintf(f, "\"log_build\":%d,\"log_source\":", h->log_build);
    json_string(f, h->log_source);
    fprintf(f, ",\"exe_build\":%d,\"exe_source\":", h->exe_build);
    json_string(f, h->exe_source);
    fprintf(f, ",\"name_tag\":%d,\"name_source\":", h->name_tag);
    json_string(f, h->name_source);
    fprintf(f, ",\"override_build\":%d,\"override_source\":", h->override_build);
    json_string(f, h->override_source);
    fputc('}', f);
}

static void write_recommended(FILE *f, const ob_detect_report *r)
{
    fputs("\"recommended\":{", f);
    fputs("\"engine\":", f);
    json_string(f, r->recommended_name);
    fprintf(f, ",\"build\":%d,\"confidence\":%d,\"reason\":",
            r->recommended_build, r->confidence);
    json_string(f, r->reason);
    fputc('}', f);
}

static void write_engine(FILE *f, const ob_engine_analysis *a, int compact)
{
    int i;
    fputc('{', f);
    fputs("\"engine\":", f);
    json_string(f, a->name);
    fprintf(f, ",\"build\":%d,\"unknown_count\":%d,\"fatal_risk\":%d",
            a->build, a->unknown_count, a->fatal_risk);
    if (!compact)
    {
        fputs(",\"unknown_by_category\":{", f);
        fprintf(f, "\"models_txt\":%d,\"model\":%d,\"level\":%d,\"level_order\":%d,"
                   "\"script_function\":%d,\"script_constant\":%d,"
                   "\"script_property\":%d,\"menu_video\":%d",
                a->unknown_by_category[0], a->unknown_by_category[1],
                a->unknown_by_category[2], a->unknown_by_category[3],
                a->unknown_by_category[4], a->unknown_by_category[5],
                a->unknown_by_category[6], a->unknown_by_category[7]);
        fputs("},\"unknown_examples\":[", f);
        for (i = 0; i < a->example_count; i++)
        {
            if (i) fputc(',', f);
            json_string(f, a->examples[i]);
        }
        fputs("],\"known_features_used\":[", f);
        for (i = 0; i < a->feature_count; i++)
        {
            if (i) fputc(',', f);
            json_string(f, a->features[i]);
        }
        fputc(']', f);
    }
    fputc('}', f);
}

/* The pak and engine list of the report being written. */
static const char *kg_report_pak;
static const char *const *kg_report_engines;
static int kg_report_engine_count;

/* Optional "known_game" member, present only when the table would be used. */
static void write_known_game(FILE *f)
{
    kg_match match;
    int i, available = 0;

    if (!kg_report_pak || kg_find_for_pak(kg_report_pak, NULL, &match) != KG_MATCH)
        return;
    for (i = 0; i < kg_report_engine_count; i++)
        if (ci_equal(kg_report_engines[i], match.engine))
            available = 1;
    fputs(",\"known_game\":{\"engine\":", f);
    json_string(f, match.engine);
    fputs(",\"title\":", f);
    json_string(f, match.title);
    fprintf(f, ",\"source\":\"%s\",\"available\":%s}",
            match.from_file ? "file" : "built-in", available ? "true" : "false");
}

static void write_report(FILE *f, const ob_detect_report *r, const char *kind)
{
    int i;
    fputc('{', f);
    fputs("\"source\":", f);
    json_string(f, r->source);
    fprintf(f, ",\"kind\":\"%s\",\"is_folder\":%d,\"files_scanned\":%d,"
               "\"text_files\":%d,\"script_files\":%d,\"tokens\":%d,"
               "\"webm_files\":%d,\"fab_calls\":%d",
            kind, r->is_folder, r->files_scanned, r->text_files,
            r->script_files, r->tokens, r->webm_files, r->fab_calls);
    fputc(',', f);
    write_hints(f, &r->hints);
    fputs(",\"engines\":[", f);
    for (i = 0; i < r->engine_count; i++)
    {
        if (i) fputc(',', f);
        write_engine(f, &r->engines[i], 0);
    }
    fputs("],", f);
    write_recommended(f, r);
    if (r->error[0])
    {
        fputs(",\"error\":", f);
        json_string(f, r->error);
    }
    write_known_game(f);
    fputc('}', f);
}

static void write_report_compact(FILE *f, const ob_detect_report *r, const char *kind)
{
    int i;
    fputc('{', f);
    fputs("\"source\":", f);
    json_string(f, r->source);
    fprintf(f, ",\"kind\":\"%s\",\"files_scanned\":%d,\"tokens\":%d,"
               "\"webm_files\":%d,\"fab_calls\":%d",
            kind, r->files_scanned, r->tokens, r->webm_files, r->fab_calls);
    fputc(',', f);
    write_hints(f, &r->hints);
    fputs(",\"engines\":[", f);
    for (i = 0; i < r->engine_count; i++)
    {
        if (i) fputc(',', f);
        write_engine(f, &r->engines[i], 1);
    }
    fputs("],", f);
    write_recommended(f, r);
    if (r->error[0])
    {
        fputs(",\"error\":", f);
        json_string(f, r->error);
    }
    write_known_game(f);
    fputc('}', f);
}

/* ------------------------------------------------------------------------ */
/* Source resolution and single analysis                                    */
/* ------------------------------------------------------------------------ */

static int find_pak_in(const char *dir, char *out, size_t out_size)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    long long best = -1;
    int found = 0;

    if (!d) return 0;
    while ((e = readdir(d)) != NULL)
    {
        db_stat_t st;
        char full[2048];
        long long size;
        if (!ci_ends_with(e->d_name, ".pak")) continue;
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        size = db_stat(full, &st) ? (long long)st.st_size : 1;
        if (size > best)
        {
            best = size;
            snprintf(out, out_size, "%s", full);
            found = 1;
        }
    }
    closedir(d);
    return found;
}

static int find_first_pak(const char *dir, char *out, size_t out_size)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char paks[2048];

    if (!d) return 0;

    /* Paks/ or paks/ first, then the game folder itself. */
    while ((e = readdir(d)) != NULL)
    {
        db_stat_t st;
        char full[2048];
        if (!ci_equal(e->d_name, "Paks")) continue;
        snprintf(full, sizeof(full), "%s/%s", dir, e->d_name);
        if (db_stat(full, &st) && (st.st_mode & S_IFMT) == S_IFDIR)
        {
            snprintf(paks, sizeof(paks), "%s", full);
            closedir(d);
            if (find_pak_in(paks, out, out_size)) return 1;
            return find_pak_in(dir, out, out_size);
        }
    }
    closedir(d);
    return find_pak_in(dir, out, out_size);
}

static int resolve_source(const char *path, char *actual, size_t actual_size)
{
    if (!is_dir(path))
    {
        snprintf(actual, actual_size, "%s", path);
        return 1;
    }
    if (has_file(path, "data/models.txt"))
    {
        snprintf(actual, actual_size, "%s", path);
        return 1;
    }
    if (find_first_pak(path, actual, actual_size))
        return 1;
    return 0;
}

int detect_build_run(const char *path, const char *engine_values, int legacy,
                     const char *openbor_root)
{
    int ids[MAX_ENGINES];
    char names[MAX_ENGINES][32];
    const char *nameptrs[MAX_ENGINES];
    int count = collect_engines(engine_values, ids, names, MAX_ENGINES);
    char actual[2048];
    const char *hint = path;
    const char *extra_hint = NULL;
    fb_content_result content;
    int have_content = 0;
    ob_detect_report rep;
    const char *kind;
    int i;

    if (count <= 0)
    {
        fprintf(stderr, "detect-build: no engines in this build\n");
        return 1;
    }
    if (fb_content_resolve(path, openbor_root, &content))
    {
        have_content = 1;
        snprintf(actual, sizeof(actual), "%s", content.path);
        hint = content.hint_path;
        if (content.from_zip)
            extra_hint = content.content_hint;
    }
    else if (ci_ends_with(path, ".zip"))
    {
        const char *msg = content.error[0] ? content.error : "unsupported zip archive";
        fprintf(stderr, "detect-build: %s\n", msg);
        fputs("{\"source\":", stdout);
        json_string(stdout, path);
        fputs(",\"kind\":\"zip\",\"error\":", stdout);
        json_string(stdout, msg);
        fputs("}\n", stdout);
        return 1;
    }
    else if (!resolve_source(path, actual, sizeof(actual)))
    {
        fprintf(stderr, "detect-build: no game data in '%s' (%s)\n", path,
                content.error[0] ? content.error : "unsupported content");
        return 1;
    }

    for (i = 0; i < count; i++) nameptrs[i] = names[i];
    ob_detect_set_legacy(legacy);
    fprintf(stderr, "detect-build: analysing '%s' (%d engines)\n", actual, count);
    if (!ob_detect_analyze_hints(actual, hint, extra_hint, ids, nameptrs, count, &rep))
    {
        fprintf(stderr, "detect-build: %s\n", rep.error[0] ? rep.error : "analysis failed");
        fputs("{\"source\":", stdout);
        json_string(stdout, rep.source);
        fputs(",\"error\":", stdout);
        json_string(stdout, rep.error[0] ? rep.error : "analysis failed");
        fputs("}\n", stdout);
        return 1;
    }
    kind = have_content ? (content.from_zip ? "zip" : (content.is_folder ? "folder" : "pak"))
                        : (rep.is_folder ? "folder" : "pak");
    kg_report_pak = (have_content && content.from_zip) ? NULL : actual;
    kg_report_engines = nameptrs;
    kg_report_engine_count = count;
    write_report(stdout, &rep, kind);
    fputc('\n', stdout);
    return 0;
}

/* ------------------------------------------------------------------------ */
/* Batch mode                                                               */
/* ------------------------------------------------------------------------ */

typedef struct
{
    char name[32];
    int count;
} dist_entry;

typedef struct
{
    dist_entry items[MAX_ENGINES];
    int count;
} distribution;

static void dist_add(distribution *d, const char *name)
{
    int i;
    for (i = 0; i < d->count; i++)
        if (!strcmp(d->items[i].name, name))
        {
            d->items[i].count++;
            return;
        }
    if (d->count >= MAX_ENGINES) return;
    snprintf(d->items[d->count].name, sizeof(d->items[d->count].name), "%s", name);
    d->items[d->count].count = 1;
    d->count++;
}

static int compare_names(const void *a, const void *b)
{
    return strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

int detect_build_batch(const char *folder, const char *out_path,
                       const char *engine_values, int legacy,
                       const char *openbor_root)
{
    int ids[MAX_ENGINES];
    char names[MAX_ENGINES][32];
    const char *nameptrs[MAX_ENGINES];
    int count = collect_engines(engine_values, ids, names, MAX_ENGINES);
    char **entries = NULL;
    int nentries = 0, cap = 0;
    int pak_count = 0, folder_count = 0, zip_count = 0, errors = 0;
    distribution dist;
    clock_t start = clock();
    FILE *out;
    DIR *d;
    struct dirent *e;
    int i;

    if (count <= 0)
    {
        fprintf(stderr, "detect-build-batch: no engines in this build\n");
        return 1;
    }
    d = opendir(folder);
    if (!d)
    {
        fprintf(stderr, "detect-build-batch: cannot open '%s'\n", folder);
        return 1;
    }
    while ((e = readdir(d)) != NULL)
    {
        char full[2048];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(full, sizeof(full), "%s/%s", folder, e->d_name);
        if (nentries == cap)
        {
            int nc = cap ? cap * 2 : 256;
            char **ne = (char **)realloc(entries, (size_t)nc * sizeof(char *));
            if (!ne) break;
            entries = ne;
            cap = nc;
        }
        entries[nentries++] = strdup(full);
    }
    closedir(d);
    qsort(entries, (size_t)nentries, sizeof(char *), compare_names);
    for (i = 0; i < count; i++) nameptrs[i] = names[i];

    out = fopen(out_path, "wb");
    if (!out)
    {
        fprintf(stderr, "detect-build-batch: cannot write '%s'\n", out_path);
        for (i = 0; i < nentries; i++) free(entries[i]);
        free(entries);
        return 1;
    }

    memset(&dist, 0, sizeof(dist));
    fputs("{\"root\":", out);
    json_string(out, folder);
    fputs(",\"results\":[", out);

    for (i = 0; i < nentries; i++)
    {
        const char *child = entries[i];
        char actual[2048];
        const char *kind = NULL;
        const char *hint = child;
        const char *extra_hint = NULL;
        fb_content_result content;
        ob_detect_report rep;
        int have_content = 0;

        if (is_dir(child))
        {
            if (fb_content_resolve(child, openbor_root, &content))
            {
                snprintf(actual, sizeof(actual), "%s", content.path);
                hint = content.hint_path;
                have_content = 1;
            }
            else if (!resolve_source(child, actual, sizeof(actual)))
                continue;   /* not a game folder */
            kind = "folder";
            folder_count++;
        }
        else if (ci_ends_with(child, ".pak"))
        {
            snprintf(actual, sizeof(actual), "%s", child);
            kind = "pak";
            pak_count++;
        }
        else if (ci_ends_with(child, ".zip"))
        {
            if (!fb_content_resolve(child, openbor_root, &content))
            {
                if (pak_count + folder_count + zip_count > 0) fputc(',', out);
                fputc('\n', out);
                fputs("{\"source\":", out);
                json_string(out, child);
                fputs(",\"kind\":\"zip\",\"error\":", out);
                json_string(out, content.error[0] ? content.error : "cannot read zip");
                fputc('}', out);
                errors++;
                zip_count++;
                continue;
            }
            snprintf(actual, sizeof(actual), "%s", content.path);
            hint = content.hint_path;
            extra_hint = content.content_hint;
            have_content = 1;
            kind = "zip";
            zip_count++;
        }
        else
            continue;

        if (pak_count + folder_count + zip_count > 1) fputc(',', out);
        fputc('\n', out);
        ob_detect_set_legacy(legacy);
        if (!ob_detect_analyze_hints(actual, hint, extra_hint, ids, nameptrs, count, &rep))
        {
            fputs("{\"source\":", out);
            json_string(out, child);
            fputs(",\"error\":", out);
            json_string(out, rep.error[0] ? rep.error : "analysis failed");
            fputc('}', out);
            errors++;
            continue;
        }
        if (have_content && content.from_zip)
            kind = "zip";
        kg_report_pak = (have_content && content.from_zip) ? NULL : actual;
        kg_report_engines = nameptrs;
        kg_report_engine_count = count;
        write_report_compact(out, &rep, kind);
        dist_add(&dist, rep.recommended_name);
        fprintf(stderr, "detect-build-batch: %s -> %s (%d%%)\n",
                child, rep.recommended_name, rep.confidence);
    }

    fputs("\n],\"elapsed_seconds\":", out);
    fprintf(out, "%.3f", (double)(clock() - start) / CLOCKS_PER_SEC);
    fprintf(out, ",\"pak_count\":%d,\"folder_count\":%d,\"zip_count\":%d,\"error_count\":%d",
            pak_count, folder_count, zip_count, errors);
    fputs(",\"distribution\":[", out);
    for (i = 0; i < dist.count; i++)
    {
        if (i) fputc(',', out);
        fputs("{\"engine\":", out);
        json_string(out, dist.items[i].name);
        fprintf(out, ",\"count\":%d}", dist.items[i].count);
    }
    fputs("]}\n", out);
    fclose(out);

    for (i = 0; i < nentries; i++) free(entries[i]);
    free(entries);
    fprintf(stderr, "detect-build-batch: %d paks, %d folders, %d zips, %d errors, %.2f s -> %s\n",
            pak_count, folder_count, zip_count, errors,
            (double)(clock() - start) / CLOCKS_PER_SEC, out_path);
    return 0;
}
