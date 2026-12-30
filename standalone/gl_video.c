/*
 * FartsBOR - OpenGL 3.x-compatible presentation and libretro GLSL preset
 * chain. The SDL renderer remains the fallback.
 *
 * Supported preset features: multiple passes, filter_linearN, scale_typeN
 * (source/viewport/absolute), scaleN/scale_xN/scale_yN, wrap_modeN,
 * srgb_framebufferN, float_framebufferN, mipmap_inputN, aliasN, LUT textures
 * with per-texture filter/wrap/mipmap, #pragma parameter defaults and preset
 * overrides, common RetroArch uniforms and PassN/PassPrevN sampler names.
 * True previous-frame feedback is not implemented; PassPrevN aliases the
 * current frame's pass output.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <dirent.h>
#include <sys/stat.h>

#include "SDL_opengl.h"
#include "gl_video.h"
#include "image_io.h"

#define MAX_PASSES 16
#define MAX_TEXTURES 16
#define MAX_PARAMS 128
#define MAX_UNIFORMS 192
#define MAX_KV 512
#define MAX_EXT_SHADERS 512

typedef struct
{
    char name[96];
    GLint loc;
    GLenum type;
} glv_uniform;

typedef struct
{
    char path[1200];
    char alias[64];
    float scale_x, scale_y;
    int scale_type_x, scale_type_y;   /* 0 source, 1 viewport, 2 absolute */
    int filter_linear;
    int wrap_mode;
    int srgb_fb;
    int float_fb;
    int mipmap_input;

    GLuint program;
    GLuint fbo;
    GLuint tex;
    int out_w, out_h;
    int in_w, in_h;

    int uniform_count;
    glv_uniform uniforms[MAX_UNIFORMS];
} glv_pass;

typedef struct
{
    char name[64];
    char label[96];
    float value;            /* default from #pragma parameter, or an override */
    float min, max, step;
    int has_range;
} glv_param;

typedef struct
{
    char name[128];         /* file name without ".glsl"/".glslp"; "folder/name" one level down */
    char path[1200];
    int is_preset;          /* 1: a .glslp preset, loaded through gl_video_set_preset */
} glv_ext_shader;

typedef struct
{
    char name[64];
    char path[1200];
    int linear;
    int wrap_mode;
    int mipmap;
    GLuint tex;
    int width, height;
} glv_texture;

typedef struct
{
    char dir[1024];
    int pass_count;
    glv_pass pass[MAX_PASSES];
    int texture_count;
    glv_texture texture[MAX_TEXTURES];
    int param_count;
    glv_param param[MAX_PARAMS];
    int override_count;
    glv_param override[MAX_PARAMS];
    int feedback_pass;
} glv_preset;

typedef struct
{
    char key[128];
    char value[1200];
} glv_kv;

static SDL_Window *g_window;
static SDL_GLContext g_context;
static int g_ready;
static char g_renderer[160];
static int g_enabled = 1;
static int g_have_preset;
static int g_shader_failed;
static char g_current_preset[1200];

static glv_preset g_preset;
static glv_preset g_scratch;            /* preset being loaded; swapped into g_preset */
static glv_ext_shader g_ext[MAX_EXT_SHADERS];
static int g_ext_count;
static int g_cur_ext = -1;              /* index into g_ext of the loaded shader, -1 if none */
static int g_cycle_pos;                 /* F3 position: built-ins first, then external */
static int g_src_w, g_src_h;
static int g_scale_mode = GLV_SCALE_FIT;
static int g_aspect_mode = GLV_ASPECT_ORIGINAL;
static int g_aspect_w = 4, g_aspect_h = 3;
static GLuint g_game_tex;
static int g_game_tex_w, g_game_tex_h;
static GLuint g_overlay_tex;
static int g_overlay_tex_w, g_overlay_tex_h;
static GLuint g_black_tex;
static GLuint g_present_program;
static GLuint g_present_texture_loc;
static unsigned g_frame_count;
static int g_preview_override_w, g_preview_override_h;
static int g_preview_viewport_w, g_preview_viewport_h;
static int g_max_texture_size = 2048;
static uint32_t *g_flip_argb;
static size_t g_flip_argb_size;
static unsigned char *g_flip_rgba;
static size_t g_flip_rgba_size;
static GLuint g_final_tex;
static int g_final_w, g_final_h;
static GLuint g_last_tex;
static int g_last_w, g_last_h, g_last_linear;

static const char *g_preset_names[] = {
    "sharp-bilinear",
    "xbr-lv2",
    "super-xbr",
    "scalefx",
    "hq2x",
    "hq3x",
    "crt-easymode",
    "crt-lottes",
    "crt-geom",
    "crt-guest-dr-venom-fast",
    "scanlines-simple"
};
#define PRESET_NAME_COUNT ((int)(sizeof(g_preset_names) / sizeof(g_preset_names[0])))

/* --------------------------------------------------------------- GL loader */

static PFNGLCREATESHADERPROC pglCreateShader;
static PFNGLSHADERSOURCEPROC pglShaderSource;
static PFNGLCOMPILESHADERPROC pglCompileShader;
static PFNGLGETSHADERIVPROC pglGetShaderiv;
static PFNGLGETSHADERINFOLOGPROC pglGetShaderInfoLog;
static PFNGLDELETESHADERPROC pglDeleteShader;
static PFNGLCREATEPROGRAMPROC pglCreateProgram;
static PFNGLATTACHSHADERPROC pglAttachShader;
static PFNGLLINKPROGRAMPROC pglLinkProgram;
static PFNGLGETPROGRAMIVPROC pglGetProgramiv;
static PFNGLGETPROGRAMINFOLOGPROC pglGetProgramInfoLog;
static PFNGLUSEPROGRAMPROC pglUseProgram;
static PFNGLDELETEPROGRAMPROC pglDeleteProgram;
static PFNGLBINDATTRIBLOCATIONPROC pglBindAttribLocation;
static PFNGLGETUNIFORMLOCATIONPROC pglGetUniformLocation;
static PFNGLUNIFORM1IPROC pglUniform1i;
static PFNGLUNIFORM1FPROC pglUniform1f;
static PFNGLUNIFORM2FPROC pglUniform2f;
static PFNGLUNIFORM4FPROC pglUniform4f;
static PFNGLUNIFORMMATRIX4FVPROC pglUniformMatrix4fv;
static PFNGLGETACTIVEUNIFORMPROC pglGetActiveUniform;
static PFNGLGENFRAMEBUFFERSPROC pglGenFramebuffers;
static PFNGLBINDFRAMEBUFFERPROC pglBindFramebuffer;
static PFNGLFRAMEBUFFERTEXTURE2DPROC pglFramebufferTexture2D;
static PFNGLCHECKFRAMEBUFFERSTATUSPROC pglCheckFramebufferStatus;
static PFNGLDELETEFRAMEBUFFERSPROC pglDeleteFramebuffers;
static PFNGLGENERATEMIPMAPPROC pglGenerateMipmap;
static PFNGLACTIVETEXTUREPROC pglActiveTexture;
static PFNGLENABLEVERTEXATTRIBARRAYPROC pglEnableVertexAttribArray;
static PFNGLVERTEXATTRIBPOINTERPROC pglVertexAttribPointer;

static void *gl_get(const char *name)
{
    return SDL_GL_GetProcAddress(name);
}

static int gl_load_functions(void)
{
#define LOAD(t, n) do { p##n = (t)gl_get(#n); if (!p##n) { fprintf(stderr, "[GL] missing %s\n", #n); return 0; } } while (0)
    LOAD(PFNGLCREATESHADERPROC, glCreateShader);
    LOAD(PFNGLSHADERSOURCEPROC, glShaderSource);
    LOAD(PFNGLCOMPILESHADERPROC, glCompileShader);
    LOAD(PFNGLGETSHADERIVPROC, glGetShaderiv);
    LOAD(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog);
    LOAD(PFNGLDELETESHADERPROC, glDeleteShader);
    LOAD(PFNGLCREATEPROGRAMPROC, glCreateProgram);
    LOAD(PFNGLATTACHSHADERPROC, glAttachShader);
    LOAD(PFNGLLINKPROGRAMPROC, glLinkProgram);
    LOAD(PFNGLGETPROGRAMIVPROC, glGetProgramiv);
    LOAD(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog);
    LOAD(PFNGLUSEPROGRAMPROC, glUseProgram);
    LOAD(PFNGLDELETEPROGRAMPROC, glDeleteProgram);
    LOAD(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation);
    LOAD(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation);
    LOAD(PFNGLUNIFORM1IPROC, glUniform1i);
    LOAD(PFNGLUNIFORM1FPROC, glUniform1f);
    LOAD(PFNGLUNIFORM2FPROC, glUniform2f);
    LOAD(PFNGLUNIFORM4FPROC, glUniform4f);
    LOAD(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv);
    LOAD(PFNGLGETACTIVEUNIFORMPROC, glGetActiveUniform);
    LOAD(PFNGLACTIVETEXTUREPROC, glActiveTexture);
    LOAD(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray);
    LOAD(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer);

    pglGenFramebuffers = (PFNGLGENFRAMEBUFFERSPROC)gl_get("glGenFramebuffers");
    if (!pglGenFramebuffers)
        pglGenFramebuffers = (PFNGLGENFRAMEBUFFERSPROC)gl_get("glGenFramebuffersEXT");
    pglBindFramebuffer = (PFNGLBINDFRAMEBUFFERPROC)gl_get("glBindFramebuffer");
    if (!pglBindFramebuffer)
        pglBindFramebuffer = (PFNGLBINDFRAMEBUFFERPROC)gl_get("glBindFramebufferEXT");
    pglFramebufferTexture2D = (PFNGLFRAMEBUFFERTEXTURE2DPROC)gl_get("glFramebufferTexture2D");
    if (!pglFramebufferTexture2D)
        pglFramebufferTexture2D = (PFNGLFRAMEBUFFERTEXTURE2DPROC)gl_get("glFramebufferTexture2DEXT");
    pglCheckFramebufferStatus = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)gl_get("glCheckFramebufferStatus");
    if (!pglCheckFramebufferStatus)
        pglCheckFramebufferStatus = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)gl_get("glCheckFramebufferStatusEXT");
    pglDeleteFramebuffers = (PFNGLDELETEFRAMEBUFFERSPROC)gl_get("glDeleteFramebuffers");
    if (!pglDeleteFramebuffers)
        pglDeleteFramebuffers = (PFNGLDELETEFRAMEBUFFERSPROC)gl_get("glDeleteFramebuffersEXT");
    if (!pglGenFramebuffers || !pglBindFramebuffer || !pglFramebufferTexture2D ||
        !pglCheckFramebufferStatus || !pglDeleteFramebuffers)
    {
        fprintf(stderr, "[GL] framebuffer objects are not available\n");
        return 0;
    }
    pglGenerateMipmap = (PFNGLGENERATEMIPMAPPROC)gl_get("glGenerateMipmap");
    if (!pglGenerateMipmap)
        pglGenerateMipmap = (PFNGLGENERATEMIPMAPPROC)gl_get("glGenerateMipmapEXT");
#undef LOAD
    return 1;
}

/* ------------------------------------------------------------------ strings */

typedef struct
{
    char *data;
    size_t len;
    size_t cap;
} glv_sb;

static int sb_reserve(glv_sb *sb, size_t extra)
{
    size_t need = sb->len + extra + 1;
    if (need <= sb->cap)
        return 1;
    {
        size_t cap = sb->cap ? sb->cap * 2 : 4096;
        char *p;
        while (cap < need)
            cap *= 2;
        p = (char *)realloc(sb->data, cap);
        if (!p)
            return 0;
        sb->data = p;
        sb->cap = cap;
    }
    return 1;
}

static int sb_append(glv_sb *sb, const char *text)
{
    size_t n = strlen(text);
    if (!sb_reserve(sb, n))
        return 0;
    memcpy(sb->data + sb->len, text, n + 1);
    sb->len += n;
    return 1;
}

static int sb_appendf(glv_sb *sb, const char *fmt, ...)
{
    char buf[4096];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0)
        return 0;
    if ((size_t)n >= sizeof(buf))
        n = (int)sizeof(buf) - 1;
    return sb_append(sb, buf);
}

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

static void dir_name(const char *path, char *out, size_t size)
{
    size_t n;
    if (!path || !path[0])
    {
        snprintf(out, size, ".");
        return;
    }
    snprintf(out, size, "%s", path);
    n = strlen(out);
    while (n > 0 && out[n - 1] != '/' && out[n - 1] != '\\')
        n--;
    while (n > 1 && (out[n - 1] == '/' || out[n - 1] == '\\'))
        n--;
    if (n == 0)
        snprintf(out, size, ".");
    else
        out[n] = 0;
}

static void join_path(char *out, size_t size, const char *dir, const char *name)
{
    size_t n;
    if (!name || !name[0])
    {
        snprintf(out, size, "%s", dir ? dir : "");
        return;
    }
    if (name[0] == '/' || name[0] == '\\' ||
        (strlen(name) > 2 && name[1] == ':'))
    {
        snprintf(out, size, "%s", name);
        return;
    }
    snprintf(out, size, "%s", dir ? dir : ".");
    n = strlen(out);
    if (n && out[n - 1] != '/' && out[n - 1] != '\\' && n + 1 < size)
    {
        out[n++] = '/';
        out[n] = 0;
    }
    snprintf(out + n, size - n, "%s", name);
}

static int read_file(const char *path, char **text)
{
    FILE *f = fopen(path, "rb");
    long size;
    char *buf;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    rewind(f);
    if (size < 0 || size > 16 * 1024 * 1024)
    {
        fclose(f);
        return 0;
    }
    buf = (char *)malloc((size_t)size + 1);
    if (!buf)
    {
        fclose(f);
        return 0;
    }
    if (size > 0 && fread(buf, 1, (size_t)size, f) != (size_t)size)
    {
        free(buf);
        fclose(f);
        return 0;
    }
    fclose(f);
    buf[size] = 0;
    *text = buf;
    return 1;
}

static char *trim(char *s)
{
    char *e;
    while (*s && isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

static void unquote(char *s)
{
    size_t n = strlen(s);
    if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') ||
                   (s[0] == '\'' && s[n - 1] == '\'')))
    {
        memmove(s, s + 1, n - 2);
        s[n - 2] = 0;
    }
}

/* Largest expanded shader text (after #include) that is loaded. */
#define GLV_SHADER_TEXT_MAX (4u * 1024u * 1024u)

static int load_shader_includes(const char *path, int depth, glv_sb *out)
{
    char *text;
    char *line;
    char dir[1024];
    if (depth > 12 || !read_file(path, &text))
        return 0;
    dir_name(path, dir, sizeof(dir));
    line = text;
    while (*line)
    {
        char *nl = strchr(line, '\n');
        char *next = nl ? nl + 1 : line + strlen(line);
        char save = nl ? *nl : 0;
        char *t = trim(line);
        if (!strncmp(t, "#include", 8))
        {
            char *q = t + 8;
            char inc[1024];
            char full[1200];
            while (*q && isspace((unsigned char)*q)) q++;
            if (*q == '"' || *q == '<')
            {
                char end = (*q == '"') ? '"' : '>';
                char *p = q + 1;
                size_t n = 0;
                while (*p && *p != end && n + 1 < sizeof(inc))
                    inc[n++] = *p++;
                inc[n] = 0;
                if (*p == end)
                {
                    join_path(full, sizeof(full), dir, inc);
                    if (!load_shader_includes(full, depth + 1, out))
                        sb_appendf(out, "// missing include: %s\n", inc);
                    if (nl) *nl = save;
                    line = next;
                    continue;
                }
            }
        }
        if (out->len + (size_t)(next - line) + 2 > GLV_SHADER_TEXT_MAX)
        {
            fprintf(stderr, "[GL] shader include expansion is over %u bytes\n",
                    GLV_SHADER_TEXT_MAX);
            if (nl) *nl = save;
            free(text);
            return 0;
        }
        if (!sb_reserve(out, (size_t)(next - line) + 2))
        {
            if (nl) *nl = save;
            free(text);
            return 0;
        }
        memcpy(out->data + out->len, line, (size_t)(next - line));
        out->len += (size_t)(next - line);
        out->data[out->len++] = '\n';
        out->data[out->len] = 0;
        if (nl) *nl = save;
        line = next;
    }
    free(text);
    return 1;
}

static int build_stage_source(const char *source, int fragment, char **out)
{
    glv_sb sb;
    char *copy;
    char *line;
    int had_version = 0;
    int has_own_version = 0;
    const char *scan;
    memset(&sb, 0, sizeof(sb));
    /* A #version line may follow a licence comment: only add one when the
     * shader has none at all. */
    for (scan = source; scan && !has_own_version; scan = strchr(scan, '\n'))
    {
        while (*scan == '\n' || *scan == '\r' || *scan == ' ' || *scan == '\t')
            scan++;
        has_own_version = !strncmp(scan, "#version", 8);
    }
    copy = (char *)malloc(strlen(source) + 1);
    if (!copy)
        return 0;
    strcpy(copy, source);
    line = copy;
    while (*line)
    {
        char *nl = strchr(line, '\n');
        char *next = nl ? nl + 1 : line + strlen(line);
        char save = nl ? *nl : 0;
        char *t = trim(line);
        if (!had_version && !strncmp(t, "#version", 8))
        {
            sb_append(&sb, t);
            sb_append(&sb, "\n");
            sb_appendf(&sb, "#define %s 1\n", fragment ? "FRAGMENT" : "VERTEX");
            sb_append(&sb, "#define PARAMETER_UNIFORM 1\n");
            had_version = 1;
        }
        else if (strncmp(t, "#pragma parameter", 17) &&
                 strncmp(t, "#pragma name", 12) &&
                 strncmp(t, "#pragma stage", 13) &&
                 strncmp(t, "#pragma format", 14))
        {
            if (!had_version && !has_own_version && *t)
            {
                sb_appendf(&sb, "#version 120\n#define %s 1\n#define PARAMETER_UNIFORM 1\n",
                           fragment ? "FRAGMENT" : "VERTEX");
                had_version = 1;
            }
            if (sb.len + (size_t)(next - line) + 2 > sb.cap)
            {
                if (!sb_reserve(&sb, (size_t)(next - line) + 2))
                {
                    if (nl) *nl = save;
                    free(copy);
                    free(sb.data);
                    return 0;
                }
            }
            memcpy(sb.data + sb.len, line, (size_t)(next - line));
            sb.len += (size_t)(next - line);
            sb.data[sb.len++] = '\n';
            sb.data[sb.len] = 0;
        }
        if (nl) *nl = save;
        line = next;
    }
    if (!had_version)
        sb_appendf(&sb, "#version 120\n#define %s 1\n#define PARAMETER_UNIFORM 1\n",
                   fragment ? "FRAGMENT" : "VERTEX");
    free(copy);
    *out = sb.data;
    return sb.data != NULL;
}

/* ------------------------------------------------------------------ textures */

static GLenum wrap_to_gl(int wrap)
{
    switch (wrap)
    {
    case 1: return GL_REPEAT;
    case 2: return GL_MIRRORED_REPEAT;
    case 3: return GL_CLAMP_TO_BORDER;
    default: return GL_CLAMP_TO_EDGE;
    }
}

static void set_texture_params(int linear, int wrap, int mipmap)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap_to_gl(wrap));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap_to_gl(wrap));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    mipmap ? GL_LINEAR_MIPMAP_LINEAR : (linear ? GL_LINEAR : GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
}

static GLuint make_texture(int w, int h, GLint internal, GLenum format,
                           const void *data, int linear, int wrap, int mipmap)
{
    GLuint tex = 0;
    if (w <= 0 || h <= 0)
        return 0;
    if (w > g_max_texture_size) w = g_max_texture_size;
    if (h > g_max_texture_size) h = g_max_texture_size;
    glGenTextures(1, &tex);
    if (!tex)
        return 0;
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, GL_UNSIGNED_BYTE, data);
    set_texture_params(linear, wrap, mipmap && pglGenerateMipmap);
    if (mipmap && pglGenerateMipmap)
        pglGenerateMipmap(GL_TEXTURE_2D);
    return tex;
}

static void delete_texture(GLuint *tex)
{
    if (*tex)
    {
        glDeleteTextures(1, tex);
        *tex = 0;
    }
}

static uint32_t *flip_argb(const uint32_t *src, int w, int h)
{
    size_t n = (size_t)w * h;
    int y;
    if (n > g_flip_argb_size)
    {
        uint32_t *p = (uint32_t *)realloc(g_flip_argb, n * sizeof(uint32_t));
        if (!p)
            return NULL;
        g_flip_argb = p;
        g_flip_argb_size = n;
    }
    for (y = 0; y < h; y++)
        memcpy(g_flip_argb + (size_t)y * w, src + (size_t)(h - 1 - y) * w,
               (size_t)w * sizeof(uint32_t));
    return g_flip_argb;
}

static unsigned char *flip_rgba(const unsigned char *src, int w, int h)
{
    size_t row = (size_t)w * 4;
    size_t n = row * h;
    int y;
    if (n > g_flip_rgba_size)
    {
        unsigned char *p = (unsigned char *)realloc(g_flip_rgba, n);
        if (!p)
            return NULL;
        g_flip_rgba = p;
        g_flip_rgba_size = n;
    }
    for (y = 0; y < h; y++)
        memcpy(g_flip_rgba + (size_t)y * row, src + (size_t)(h - 1 - y) * row, row);
    return g_flip_rgba;
}

/* ------------------------------------------------------------------ shaders */

static int scan_parameters(const char *source, glv_preset *preset)
{
    char *copy = (char *)malloc(strlen(source) + 1);
    char *line;
    if (!copy)
        return 0;
    strcpy(copy, source);
    line = copy;
    while (*line)
    {
        char *nl = strchr(line, '\n');
        char *next = nl ? nl + 1 : line + strlen(line);
        char lbuf[2048];
        size_t ln = (size_t)(next - line);
        char *t;
        if (ln >= sizeof(lbuf)) ln = sizeof(lbuf) - 1;
        memcpy(lbuf, line, ln);
        lbuf[ln] = 0;
        line = next;
        t = trim(lbuf);
        if (!strncmp(t, "#pragma parameter", 17))
        {
            /* #pragma parameter NAME "Label" default [min max [step]] */
            char *p = t + 17;
            char name[64];
            char label[96] = "";
            float vals[4];
            int nv = 0, i, found = 0;
            size_t n = 0, m = 0;
            while (*p && isspace((unsigned char)*p)) p++;
            while (*p && !isspace((unsigned char)*p) && n + 1 < sizeof(name))
                name[n++] = *p++;
            name[n] = 0;
            while (*p && isspace((unsigned char)*p)) p++;
            if (*p == '"')
            {
                p++;
                while (*p && *p != '"')
                {
                    if (m + 1 < sizeof(label))
                        label[m++] = *p;
                    p++;
                }
                label[m] = 0;
                if (*p == '"') p++;
            }
            while (nv < 4)
            {
                char *end;
                double d;
                while (*p && isspace((unsigned char)*p)) p++;
                if (!*p)
                    break;
                d = strtod(p, &end);
                if (end == p)
                    break;
                vals[nv++] = (float)d;
                p = end;
            }
            if (!name[0] || nv == 0)
                continue;
            for (i = 0; i < preset->param_count; i++)
                if (!strcmp(preset->param[i].name, name))
                {
                    found = 1;
                    break;
                }
            if (!found && preset->param_count < MAX_PARAMS)
            {
                glv_param *dst = &preset->param[preset->param_count++];
                snprintf(dst->name, sizeof(dst->name), "%s", name);
                snprintf(dst->label, sizeof(dst->label), "%s", label[0] ? label : name);
                dst->value = vals[0];
                dst->has_range = nv >= 3 && vals[2] > vals[1];
                dst->min = nv >= 3 ? vals[1] : 0.0f;
                dst->max = nv >= 3 ? vals[2] : 0.0f;
                dst->step = nv >= 4 && vals[3] > 0.0f ? vals[3]
                            : (dst->has_range ? (dst->max - dst->min) / 100.0f : 0.0f);
            }
        }
    }
    free(copy);
    return 1;
}

static GLuint compile_stage(GLenum type, const char *source, const char *label,
                            char *err, size_t errsz)
{
    GLuint shader = pglCreateShader(type);
    GLint ok = 0;
    if (!shader)
        return 0;
    pglShaderSource(shader, 1, &source, NULL);
    pglCompileShader(shader);
    pglGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[4096];
        GLsizei len = 0;
        pglGetShaderInfoLog(shader, sizeof(log), &len, log);
        snprintf(err, errsz, "%s: %s", label, log[0] ? log : "compile failed");
        fprintf(stderr, "[GL] %s\n", err);
        pglDeleteShader(shader);
        return 0;
    }
    return shader;
}

static int build_program(const char *source, const char *label,
                         char *err, size_t errsz, GLuint *program,
                         glv_pass *pass)
{
    char *vs_src = NULL, *fs_src = NULL;
    GLuint vs = 0, fs = 0, prog = 0;
    GLint ok = 0;

    if (!build_stage_source(source, 0, &vs_src) ||
        !build_stage_source(source, 1, &fs_src))
    {
        snprintf(err, errsz, "%s: out of memory", label);
        free(vs_src);
        free(fs_src);
        return 0;
    }
    vs = compile_stage(GL_VERTEX_SHADER, vs_src, label, err, errsz);
    fs = compile_stage(GL_FRAGMENT_SHADER, fs_src, label, err, errsz);
    free(vs_src);
    free(fs_src);
    if (!vs || !fs)
        goto fail;
    prog = pglCreateProgram();
    if (!prog)
        goto fail;
    pglAttachShader(prog, vs);
    pglAttachShader(prog, fs);
    pglBindAttribLocation(prog, 0, "VertexCoord");
    pglBindAttribLocation(prog, 1, "TexCoord");
    pglBindAttribLocation(prog, 2, "COLOR");
    pglLinkProgram(prog);
    pglGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[4096];
        GLsizei len = 0;
        pglGetProgramInfoLog(prog, sizeof(log), &len, log);
        snprintf(err, errsz, "%s: %s", label, log[0] ? log : "link failed");
        fprintf(stderr, "[GL] %s\n", err);
        goto fail;
    }

    if (pass)
    {
        GLint count = 0, i;
        pass->program = prog;
        pass->uniform_count = 0;
        pglGetProgramiv(prog, GL_ACTIVE_UNIFORMS, &count);
        for (i = 0; i < count && pass->uniform_count < MAX_UNIFORMS; i++)
        {
            char name[128];
            GLint size;
            GLenum type;
            GLint loc;
            pglGetActiveUniform(prog, (GLuint)i, sizeof(name), NULL, &size, &type, name);
            {
                char *b = strchr(name, '[');
                if (b) *b = 0;
            }
            loc = pglGetUniformLocation(prog, name);
            if (loc < 0)
                continue;
            snprintf(pass->uniforms[pass->uniform_count].name,
                     sizeof(pass->uniforms[pass->uniform_count].name), "%.95s", name);
            pass->uniforms[pass->uniform_count].loc = loc;
            pass->uniforms[pass->uniform_count].type = type;
            pass->uniform_count++;
        }
    }
    pglDeleteShader(vs);
    pglDeleteShader(fs);
    *program = prog;
    return 1;

fail:
    if (prog) pglDeleteProgram(prog);
    if (vs) pglDeleteShader(vs);
    if (fs) pglDeleteShader(fs);
    return 0;
}

/* Reads, scans and compiles pass `index` of p (its path must be set).
 * Never leaves a half-built program behind; errors are reported in err. */
static int compile_pass(glv_preset *p, int index, char *err, size_t errsz)
{
    glv_pass *pass = &p->pass[index];
    glv_sb src;
    char label[1200];
    int ok;

    if (!pass->path[0])
    {
        snprintf(err, errsz, "shader%d has no path", index);
        return 0;
    }
    memset(&src, 0, sizeof(src));
    if (!load_shader_includes(pass->path, 0, &src) || src.len > GLV_SHADER_TEXT_MAX)
    {
        snprintf(err, errsz, "cannot read shader%d (%s)", index, pass->path);
        free(src.data);
        return 0;
    }
    if (!src.data)
    {
        /* an empty file: give the compiler an empty string, not NULL */
        if (!sb_reserve(&src, 1))
        {
            snprintf(err, errsz, "shader%d: out of memory", index);
            return 0;
        }
        src.data[0] = 0;
    }
    scan_parameters(src.data, p);
    snprintf(label, sizeof(label), "pass%d %.900s", index, pass->path);
    ok = build_program(src.data, label, err, errsz, &pass->program, pass);
    free(src.data);
    return ok;
}

/* ------------------------------------------------------------------ preset */

static void free_preset(glv_preset *p)
{
    int i;
    for (i = 0; i < p->pass_count; i++)
    {
        if (p->pass[i].program)
            pglDeleteProgram(p->pass[i].program);
        if (p->pass[i].fbo)
            pglDeleteFramebuffers(1, &p->pass[i].fbo);
        delete_texture(&p->pass[i].tex);
    }
    for (i = 0; i < p->texture_count; i++)
        delete_texture(&p->texture[i].tex);
    memset(p, 0, sizeof(*p));
}

static void preset_set_defaults(glv_preset *p)
{
    int i;
    memset(p, 0, sizeof(*p));
    for (i = 0; i < MAX_PASSES; i++)
    {
        snprintf(p->pass[i].alias, sizeof(p->pass[i].alias), "Pass%d", i);
        p->pass[i].scale_x = p->pass[i].scale_y = 1.0f;
        p->pass[i].scale_type_x = p->pass[i].scale_type_y = 0;
    }
}

static void preset_param_set(glv_preset *p, const char *name, float v)
{
    int i;
    for (i = 0; i < p->override_count; i++)
        if (!strcmp(p->override[i].name, name))
        {
            p->override[i].value = v;
            return;
        }
    if (p->override_count < MAX_PARAMS)
    {
        snprintf(p->override[p->override_count].name,
                 sizeof(p->override[p->override_count].name), "%s", name);
        p->override[p->override_count].value = v;
        p->override_count++;
    }
}

static void preset_param_override(glv_preset *p, const char *name, const char *value)
{
    char *end = NULL;
    double v = strtod(value, &end);
    if (end == value)
        return;
    preset_param_set(p, name, (float)v);
}

static int param_value(glv_preset *p, const char *name, float *value)
{
    int i;
    for (i = 0; i < p->override_count; i++)
        if (!strcmp(p->override[i].name, name))
        {
            *value = p->override[i].value;
            return 1;
        }
    for (i = 0; i < p->param_count; i++)
        if (!strcmp(p->param[i].name, name))
        {
            *value = p->param[i].value;
            return 1;
        }
    return 0;
}

static void set_common_uniforms(glv_pass *pass, int in_w, int in_h,
                                int out_w, int out_h)
{
    static const GLfloat identity[16] = {
        1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
    };
    GLint loc;
    int i;

    for (i = 0; i < pass->uniform_count; i++)
    {
        glv_uniform *u = &pass->uniforms[i];
        loc = u->loc;
        if (!strcmp(u->name, "MVPMatrix"))
            pglUniformMatrix4fv(loc, 1, GL_FALSE, identity);
        else if (!strcmp(u->name, "FrameCount"))
            pglUniform1i(loc, (GLint)g_frame_count);
        else if (!strcmp(u->name, "FrameDirection"))
            pglUniform1i(loc, 1);
        else if (!strcmp(u->name, "OutputSize"))
            pglUniform2f(loc, (float)out_w, (float)out_h);
        else if (!strcmp(u->name, "TextureSize") || !strcmp(u->name, "InputSize"))
            pglUniform2f(loc, (float)in_w, (float)in_h);
        else if (!strcmp(u->name, "OriginalSize"))
            pglUniform2f(loc, (float)g_src_w, (float)g_src_h);
        else if (!strcmp(u->name, "UpscaleFactor") ||
                 !strcmp(u->name, "UpscaleFactor2"))
        {
            float fx = in_w ? (float)out_w / (float)in_w : 1.0f;
            float fy = in_h ? (float)out_h / (float)in_h : 1.0f;
            if (u->type == GL_FLOAT_VEC2)
                pglUniform2f(loc, fx, fy);
            else
                pglUniform1f(loc, fx);
        }
        else if (!strcmp(u->name, "OriginalAspect"))
            pglUniform1f(loc, g_src_h ? (float)g_src_w / (float)g_src_h : 1.0f);
        else if (!strcmp(u->name, "OriginalAspectRotated"))
            pglUniform1f(loc, g_src_w ? (float)g_src_h / (float)g_src_w : 1.0f);
        else if (!strcmp(u->name, "Time"))
            pglUniform1f(loc, (float)g_frame_count / 60.0f);
    }
}

static int parse_index_suffix(const char *key, const char *prefix, int *index)
{
    size_t n = strlen(prefix);
    if (strncmp(key, prefix, n))
        return 0;
    if (!isdigit((unsigned char)key[n]))
        return 0;
    *index = atoi(key + n);
    return 1;
}

static int preset_load(glv_preset *p, const char *path, char *err, size_t errsz)
{
    char *text;
    static glv_kv kv[MAX_KV];   /* static: keeps the ~670 KB table off the stack */
    int kv_count = 0;
    char *line;
    char dir[1024];
    int i;
    char textures_list[1024] = "";

    preset_set_defaults(p);
    dir_name(path, dir, sizeof(dir));
    snprintf(p->dir, sizeof(p->dir), "%s", dir);
    if (!read_file(path, &text))
    {
        snprintf(err, errsz, "cannot read preset %s", path);
        return 0;
    }
    line = text;
    while (*line && kv_count < MAX_KV)
    {
        char *nl = strchr(line, '\n');
        char *next = nl ? nl + 1 : line + strlen(line);
        char lbuf[2048];
        size_t ln = (size_t)(next - line);
        char *t;
        if (ln >= sizeof(lbuf)) ln = sizeof(lbuf) - 1;
        memcpy(lbuf, line, ln);
        lbuf[ln] = 0;
        line = next;
        t = trim(lbuf);
        if (!*t || *t == '#' || *t == ';' || (t[0] == '/' && t[1] == '/'))
            ;
        else
        {
            char *hash = strchr(t, '#');
            if (hash) *hash = 0;
            t = trim(t);
            if (*t)
            {
                char *eq = strchr(t, '=');
                if (eq)
                {
                    *eq = 0;
                    snprintf(kv[kv_count].key, sizeof(kv[kv_count].key), "%s", trim(t));
                    snprintf(kv[kv_count].value, sizeof(kv[kv_count].value), "%s", trim(eq + 1));
                    unquote(kv[kv_count].value);
                    kv_count++;
                }
            }
        }
    }
    free(text);

    for (i = 0; i < kv_count; i++)
    {
        char key[128];
        snprintf(key, sizeof(key), "%s", kv[i].key);
        {
            char *s = key;
            while (*s) { *s = (char)tolower((unsigned char)*s); s++; }
        }
        if (!strcmp(key, "shaders"))
        {
            p->pass_count = atoi(kv[i].value);
            if (p->pass_count < 0) p->pass_count = 0;
            if (p->pass_count > MAX_PASSES) p->pass_count = MAX_PASSES;
        }
        else if (!strcmp(key, "textures"))
        {
            snprintf(textures_list, sizeof(textures_list), "%s", kv[i].value);
        }
        else if (!strcmp(key, "feedback_pass"))
        {
            p->feedback_pass = atoi(kv[i].value);
        }
    }

    for (i = 0; i < kv_count; i++)
    {
        char key[128];
        int idx;
        snprintf(key, sizeof(key), "%s", kv[i].key);
        {
            char *s = key;
            while (*s) { *s = (char)tolower((unsigned char)*s); s++; }
        }
        if (!strncmp(key, "shader", 6) && isdigit((unsigned char)key[6]))
        {
            idx = atoi(key + 6);
            if (idx >= 0 && idx < MAX_PASSES)
            {
                char full[1200];
                join_path(full, sizeof(full), dir, kv[i].value);
                snprintf(p->pass[idx].path, sizeof(p->pass[idx].path), "%s", full);
            }
        }
        else if (parse_index_suffix(key, "filter_linear", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
                p->pass[idx].filter_linear = !strcmp(kv[i].value, "true") || atoi(kv[i].value);
        }
        else if (parse_index_suffix(key, "scale_type_x", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
            {
                if (!strcmp(kv[i].value, "viewport")) p->pass[idx].scale_type_x = 1;
                else if (!strcmp(kv[i].value, "absolute")) p->pass[idx].scale_type_x = 2;
                else p->pass[idx].scale_type_x = 0;
            }
        }
        else if (parse_index_suffix(key, "scale_type_y", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
            {
                if (!strcmp(kv[i].value, "viewport")) p->pass[idx].scale_type_y = 1;
                else if (!strcmp(kv[i].value, "absolute")) p->pass[idx].scale_type_y = 2;
                else p->pass[idx].scale_type_y = 0;
            }
        }
        else if (parse_index_suffix(key, "scale_type", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
            {
                int t = 0;
                if (!strcmp(kv[i].value, "viewport")) t = 1;
                else if (!strcmp(kv[i].value, "absolute")) t = 2;
                p->pass[idx].scale_type_x = p->pass[idx].scale_type_y = t;
            }
        }
        else if (parse_index_suffix(key, "scale_x", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
                p->pass[idx].scale_x = (float)atof(kv[i].value);
        }
        else if (parse_index_suffix(key, "scale_y", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
                p->pass[idx].scale_y = (float)atof(kv[i].value);
        }
        else if (parse_index_suffix(key, "scale", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
                p->pass[idx].scale_x = p->pass[idx].scale_y = (float)atof(kv[i].value);
        }
        else if (parse_index_suffix(key, "wrap_mode", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
            {
                if (!strcmp(kv[i].value, "repeat")) p->pass[idx].wrap_mode = 1;
                else if (!strcmp(kv[i].value, "mirrored_repeat")) p->pass[idx].wrap_mode = 2;
                else if (!strcmp(kv[i].value, "clamp_to_border")) p->pass[idx].wrap_mode = 3;
                else p->pass[idx].wrap_mode = 0;
            }
        }
        else if (parse_index_suffix(key, "srgb_framebuffer", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
                p->pass[idx].srgb_fb = !strcmp(kv[i].value, "true") || atoi(kv[i].value);
        }
        else if (parse_index_suffix(key, "float_framebuffer", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
                p->pass[idx].float_fb = !strcmp(kv[i].value, "true") || atoi(kv[i].value);
        }
        else if (parse_index_suffix(key, "mipmap_input", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
                p->pass[idx].mipmap_input = !strcmp(kv[i].value, "true") || atoi(kv[i].value);
        }
        else if (parse_index_suffix(key, "alias", &idx))
        {
            if (idx >= 0 && idx < MAX_PASSES)
                snprintf(p->pass[idx].alias, sizeof(p->pass[idx].alias), "%s", kv[i].value);
        }
    }

    if (p->pass_count <= 0)
    {
        snprintf(err, errsz, "%s: no shader passes", path);
        return 0;
    }

    /* LUT texture names and properties */
    if (textures_list[0])
    {
        char *tok = strtok(textures_list, ";");
        while (tok && p->texture_count < MAX_TEXTURES)
        {
            tok = trim(tok);
            if (*tok)
            {
                snprintf(p->texture[p->texture_count].name,
                         sizeof(p->texture[p->texture_count].name), "%s", tok);
                p->texture_count++;
            }
            tok = strtok(NULL, ";");
        }
    }
    for (i = 0; i < p->texture_count; i++)
    {
        int j;
        char name[128];
        snprintf(name, sizeof(name), "%s", p->texture[i].name);
        for (j = 0; j < kv_count; j++)
        {
            char key[128];
            snprintf(key, sizeof(key), "%s", kv[j].key);
            if (!strcmp(key, name))
            {
                char full[1200];
                join_path(full, sizeof(full), dir, kv[j].value);
                snprintf(p->texture[i].path, sizeof(p->texture[i].path), "%s", full);
            }
            else
            {
                char suffix[64];
                size_t nl = strlen(name);
                if (!strncmp(key, name, nl) && key[nl] == '_')
                {
                    snprintf(suffix, sizeof(suffix), "%s", key + nl + 1);
                    if (!strcmp(suffix, "linear"))
                        p->texture[i].linear = !strcmp(kv[j].value, "true") || atoi(kv[j].value);
                    else if (!strcmp(suffix, "mipmap"))
                        p->texture[i].mipmap = !strcmp(kv[j].value, "true") || atoi(kv[j].value);
                    else if (!strcmp(suffix, "wrap_mode"))
                    {
                        if (!strcmp(kv[j].value, "repeat")) p->texture[i].wrap_mode = 1;
                        else if (!strcmp(kv[j].value, "mirrored_repeat")) p->texture[i].wrap_mode = 2;
                        else if (!strcmp(kv[j].value, "clamp_to_border")) p->texture[i].wrap_mode = 3;
                    }
                }
            }
        }
    }

    /* Unknown numeric values are parameter overrides (only names used later). */
    for (i = 0; i < kv_count; i++)
    {
        char key[128];
        snprintf(key, sizeof(key), "%s", kv[i].key);
        {
            char *s = key;
            while (*s) { *s = (char)tolower((unsigned char)*s); s++; }
        }
        if (!strncmp(key, "shader", 6) || !strcmp(key, "shaders") ||
            !strcmp(key, "textures") || !strcmp(key, "feedback_pass") ||
            !strncmp(key, "filter_linear", 13) || !strncmp(key, "scale", 5) ||
            !strncmp(key, "wrap_mode", 9) || !strncmp(key, "srgb_framebuffer", 16) ||
            !strncmp(key, "float_framebuffer", 17) || !strncmp(key, "mipmap_input", 12) ||
            !strncmp(key, "alias", 5) || !strcmp(key, "parameters"))
            continue;
        {
            int is_tex = 0, t;
            for (t = 0; t < p->texture_count; t++)
            {
                size_t nl = strlen(p->texture[t].name);
                if (!strncmp(kv[i].key, p->texture[t].name, nl) &&
                    (kv[i].key[nl] == 0 || kv[i].key[nl] == '_'))
                {
                    is_tex = 1;
                    break;
                }
            }
            if (!is_tex)
                preset_param_override(p, kv[i].key, kv[i].value);
        }
    }

    /* Load and compile passes. */
    for (i = 0; i < p->pass_count; i++)
    {
        if (!compile_pass(p, i, err, errsz))
            return 0;
    }

    /* Load LUTs. */
    for (i = 0; i < p->texture_count; i++)
    {
        unsigned char *rgba = NULL;
        int w = 0, h = 0;
        unsigned char *flipped;
        if (!p->texture[i].path[0])
        {
            fprintf(stderr, "[GL] texture %s has no path\n", p->texture[i].name);
            continue;
        }
        if (!fb_load_png_rgba(p->texture[i].path, &rgba, &w, &h))
        {
            fprintf(stderr, "[GL] cannot load LUT %s\n", p->texture[i].path);
            continue;
        }
        flipped = flip_rgba(rgba, w, h);
        if (flipped)
            p->texture[i].tex = make_texture(w, h, GL_RGBA8, GL_RGBA, flipped,
                                             p->texture[i].linear,
                                             p->texture[i].wrap_mode,
                                             p->texture[i].mipmap);
        free(rgba);
        p->texture[i].width = w;
        p->texture[i].height = h;
    }
    return 1;
}

/* --------------------------------------------------------------- renderer */

static const float g_quad_vertex[16] = {
    -1.0f, -1.0f, 0.0f, 1.0f,
     1.0f, -1.0f, 0.0f, 1.0f,
    -1.0f,  1.0f, 0.0f, 1.0f,
     1.0f,  1.0f, 0.0f, 1.0f
};
static const float g_quad_tex[16] = {
    0.0f, 0.0f, 0.0f, 1.0f,
    1.0f, 0.0f, 0.0f, 1.0f,
    0.0f, 1.0f, 0.0f, 1.0f,
    1.0f, 1.0f, 0.0f, 1.0f
};
static const float g_quad_color[16] = {
    1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1
};

static void bind_quad(void)
{
    pglEnableVertexAttribArray(0);
    pglEnableVertexAttribArray(1);
    pglEnableVertexAttribArray(2);
    pglVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, g_quad_vertex);
    pglVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 0, g_quad_tex);
    pglVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 0, g_quad_color);
}

static int create_present_program(void)
{
    static const char *vs =
        "#version 120\n"
        "attribute vec4 VertexCoord;\n"
        "attribute vec4 TexCoord;\n"
        "varying vec2 vTexCoord;\n"
        "void main(){ gl_Position = VertexCoord; vTexCoord = TexCoord.xy; }\n";
    static const char *fs =
        "#version 120\n"
        "varying vec2 vTexCoord;\n"
        "uniform sampler2D Texture;\n"
        "void main(){ gl_FragColor = texture2D(Texture, vTexCoord); }\n";
    char err[1024];
    {
        GLuint v = compile_stage(GL_VERTEX_SHADER, vs, "present-vertex", err, sizeof(err));
        GLuint f = compile_stage(GL_FRAGMENT_SHADER, fs, "present-fragment", err, sizeof(err));
        GLuint prog;
        if (!v || !f)
        {
            if (v) pglDeleteShader(v);
            if (f) pglDeleteShader(f);
            return 0;
        }
        prog = pglCreateProgram();
        pglAttachShader(prog, v);
        pglAttachShader(prog, f);
        pglBindAttribLocation(prog, 0, "VertexCoord");
        pglBindAttribLocation(prog, 1, "TexCoord");
        pglLinkProgram(prog);
        {
            GLint ok = 0;
            pglGetProgramiv(prog, GL_LINK_STATUS, &ok);
            if (!ok)
            {
                char log[1024];
                pglGetProgramInfoLog(prog, sizeof(log), NULL, log);
                fprintf(stderr, "[GL] present link: %s\n", log);
                pglDeleteProgram(prog);
                pglDeleteShader(v);
                pglDeleteShader(f);
                return 0;
            }
        }
        pglDeleteShader(v);
        pglDeleteShader(f);
        g_present_program = prog;
        g_present_texture_loc = pglGetUniformLocation(prog, "Texture");
    }
    return g_present_program != 0;
}

static int ensure_pass_target(glv_pass *pass, int w, int h)
{
    GLint internal;
    GLenum status;
    GLuint tex, fbo;
    if (pass->tex && pass->out_w == w && pass->out_h == h)
        return 1;
    if (pass->fbo)
        pglDeleteFramebuffers(1, &pass->fbo);
    delete_texture(&pass->tex);
    pass->fbo = 0;
    pass->out_w = pass->out_h = 0;
    if (w <= 0) w = 1;
    if (h <= 0) h = 1;
    if (w > g_max_texture_size) w = g_max_texture_size;
    if (h > g_max_texture_size) h = g_max_texture_size;
    internal = pass->float_fb ? GL_RGBA16F : (pass->srgb_fb ? GL_SRGB8_ALPHA8 : GL_RGBA8);
    glGenTextures(1, &tex);
    if (!tex)
        return 0;
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    set_texture_params(pass->filter_linear, pass->wrap_mode, 0);
    pglGenFramebuffers(1, &fbo);
    if (!fbo)
    {
        glDeleteTextures(1, &tex);
        return 0;
    }
    pglBindFramebuffer(GL_FRAMEBUFFER, fbo);
    pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    status = pglCheckFramebufferStatus(GL_FRAMEBUFFER);
    pglBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        fprintf(stderr, "[GL] pass framebuffer incomplete (0x%x), using RGBA8\n", status);
        pglDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &tex);
        if (internal != GL_RGBA8)
        {
            pass->float_fb = pass->srgb_fb = 0;
            return ensure_pass_target(pass, w, h);
        }
        return 0;
    }
    pass->tex = tex;
    pass->fbo = fbo;
    pass->out_w = w;
    pass->out_h = h;
    return 1;
}

static void compute_pass_size(int index, int in_w, int in_h, int *out_w, int *out_h)
{
    glv_pass *p = &g_preset.pass[index];
    int dw = 640, dh = 480;
    if (g_preview_viewport_w > 0 && g_preview_viewport_h > 0)
    {
        dw = g_preview_viewport_w;
        dh = g_preview_viewport_h;
    }
    else if (g_window)
        SDL_GL_GetDrawableSize(g_window, &dw, &dh);
    if (p->scale_type_x == 2)
        *out_w = (int)(p->scale_x + 0.5f);
    else if (p->scale_type_x == 1)
        *out_w = (int)(dw * p->scale_x + 0.5f);
    else
        *out_w = (int)(in_w * p->scale_x + 0.5f);
    if (p->scale_type_y == 2)
        *out_h = (int)(p->scale_y + 0.5f);
    else if (p->scale_type_y == 1)
        *out_h = (int)(dh * p->scale_y + 0.5f);
    else
        *out_h = (int)(in_h * p->scale_y + 0.5f);
    if (index == g_preset.pass_count - 1 && g_preview_override_w > 0)
    {
        *out_w = g_preview_override_w;
        *out_h = g_preview_override_h;
    }
    if (*out_w < 1) *out_w = 1;
    if (*out_h < 1) *out_h = 1;
}

static GLuint black_texture(void)
{
    if (!g_black_tex)
    {
        unsigned char black[4] = { 0, 0, 0, 255 };
        g_black_tex = make_texture(1, 1, GL_RGBA8, GL_RGBA, black, 0, 0, 0);
    }
    return g_black_tex;
}

static int parse_pass_number(const char *name, const char *prefix, int *num)
{
    size_t n = strlen(prefix);
    if (strncmp(name, prefix, n))
        return 0;
    if (!isdigit((unsigned char)name[n]))
        return 0;
    *num = atoi(name + n);
    return 1;
}

static int name_has_suffix(const char *name, const char *suffix)
{
    size_t n = strlen(name), s = strlen(suffix);
    return n >= s && !strcmp(name + n - s, suffix);
}

static void bind_pass_uniforms(glv_pass *pass, int pass_index,
                               GLuint input_tex, int in_w, int in_h,
                               int out_w, int out_h)
{
    int i, t;
    GLuint unit = 0;
    int max_unit = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &max_unit);

    pglUseProgram(pass->program);
    set_common_uniforms(pass, in_w, in_h, out_w, out_h);

    /* Parameter uniforms */
    for (i = 0; i < pass->uniform_count; i++)
    {
        glv_uniform *u = &pass->uniforms[i];
        float value;
        if (u->type == GL_SAMPLER_2D || u->type == GL_SAMPLER_2D_ARRAY)
            continue;
        if (param_value(&g_preset, u->name, &value))
        {
            if (u->type == GL_INT || u->type == GL_BOOL)
                pglUniform1i(u->loc, (GLint)(value + (value >= 0 ? 0.5f : -0.5f)));
            else
                pglUniform1f(u->loc, value);
        }
    }

    /* Samplers */
    for (i = 0; i < pass->uniform_count; i++)
    {
        glv_uniform *u = &pass->uniforms[i];
        GLuint tex = 0;
        int num;
        if (u->type != GL_SAMPLER_2D && u->type != GL_SAMPLER_2D_ARRAY)
            continue;
        if (!strcmp(u->name, "Texture") || !strcmp(u->name, "Source") ||
            !strcmp(u->name, "InputTexture") || !strcmp(u->name, "SourceTexture"))
            tex = input_tex;
        else if (!strcmp(u->name, "OrigTexture") || !strcmp(u->name, "Original") ||
                 !strcmp(u->name, "OriginalTexture") || !strcmp(u->name, "ORIGTexture"))
            tex = g_game_tex;
        else if (parse_pass_number(u->name, "Pass", &num) &&
                 name_has_suffix(u->name, "Texture") &&
                 num >= 0 && num < g_preset.pass_count)
        {
            if (num < pass_index && g_preset.pass[num].tex)
                tex = g_preset.pass[num].tex;
            else
                tex = input_tex;
        }
        else if (parse_pass_number(u->name, "PassPrev", &num) &&
                 name_has_suffix(u->name, "Texture"))
        {
            /* the current pass's own target is never bound: it is being rendered */
            if (num >= 0 && num < pass_index && g_preset.pass[num].tex)
                tex = g_preset.pass[num].tex;
            else if (num >= g_preset.pass_count)
                tex = g_game_tex;
            else
                tex = input_tex;
        }
        else
        {
            for (t = 0; t < g_preset.pass_count; t++)
            {
                const char *alias = g_preset.pass[t].alias;
                char want[128];
                if (!alias[0])
                    continue;
                snprintf(want, sizeof(want), "%stexture", alias);
                if (!strcasecmp(u->name, want))
                {
                    tex = g_preset.pass[t].tex;
                    break;
                }
            }
            if (!tex)
                for (t = 0; t < g_preset.texture_count; t++)
                    if (!strcasecmp(u->name, g_preset.texture[t].name))
                    {
                        tex = g_preset.texture[t].tex;
                        break;
                    }
        }
        if (!tex)
            tex = input_tex;
        if (unit >= (GLuint)(max_unit > 0 ? max_unit : 16))
            unit = (GLuint)((max_unit > 0 ? max_unit : 16) - 1);
        pglActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, tex);
        pglUniform1i(u->loc, (GLint)unit);
        unit++;
    }

    /* Pass and alias size uniforms */
    for (i = 0; i < pass->uniform_count; i++)
    {
        glv_uniform *u = &pass->uniforms[i];
        int num;
        if (u->type != GL_FLOAT_VEC2 && u->type != GL_FLOAT_VEC4)
            continue;
        if (parse_pass_number(u->name, "Pass", &num) &&
            name_has_suffix(u->name, "TextureSize"))
        {
            if (num >= 0 && num < pass_index && num < g_preset.pass_count)
                pglUniform2f(u->loc, (float)g_preset.pass[num].out_w,
                             (float)g_preset.pass[num].out_h);
            else
                pglUniform2f(u->loc, (float)in_w, (float)in_h);
        }
        else if (parse_pass_number(u->name, "Pass", &num) &&
                 name_has_suffix(u->name, "InputSize"))
        {
            if (num >= 0 && num < pass_index && num < g_preset.pass_count)
                pglUniform2f(u->loc, (float)g_preset.pass[num].in_w,
                             (float)g_preset.pass[num].in_h);
            else
                pglUniform2f(u->loc, (float)in_w, (float)in_h);
        }
        else if (parse_pass_number(u->name, "PassPrev", &num) &&
                 name_has_suffix(u->name, "TextureSize"))
        {
            if (num >= 0 && num < pass_index && num < g_preset.pass_count)
                pglUniform2f(u->loc, (float)g_preset.pass[num].out_w,
                             (float)g_preset.pass[num].out_h);
            else if (num >= g_preset.pass_count)
                pglUniform2f(u->loc, (float)g_src_w, (float)g_src_h);
            else
                pglUniform2f(u->loc, (float)in_w, (float)in_h);
        }
        else if (parse_pass_number(u->name, "PassPrev", &num) &&
                 name_has_suffix(u->name, "InputSize"))
        {
            if (num >= 0 && num < pass_index && num < g_preset.pass_count)
                pglUniform2f(u->loc, (float)g_preset.pass[num].in_w,
                             (float)g_preset.pass[num].in_h);
            else if (num >= g_preset.pass_count)
                pglUniform2f(u->loc, (float)g_src_w, (float)g_src_h);
            else
                pglUniform2f(u->loc, (float)in_w, (float)in_h);
        }
        else
        {
            for (t = 0; t < g_preset.pass_count; t++)
            {
                const char *alias = g_preset.pass[t].alias;
                char want[128];
                if (!alias[0])
                    continue;
                snprintf(want, sizeof(want), "%stexture_size", alias);
                if (!strcasecmp(u->name, want))
                {
                    pglUniform2f(u->loc, (float)g_preset.pass[t].out_w,
                                 (float)g_preset.pass[t].out_h);
                    break;
                }
                snprintf(want, sizeof(want), "%svideo_size", alias);
                if (!strcasecmp(u->name, want))
                {
                    pglUniform2f(u->loc, (float)g_preset.pass[t].in_w,
                                 (float)g_preset.pass[t].in_h);
                    break;
                }
            }
        }
    }
}

static int render_chain(void)
{
    int i;
    GLuint input_tex = g_game_tex;
    int in_w = g_src_w, in_h = g_src_h;

    if (!g_ready || !g_enabled || !g_have_preset || g_shader_failed)
        return -1;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);

    for (i = 0; i < g_preset.pass_count; i++)
    {
        glv_pass *p = &g_preset.pass[i];
        int out_w, out_h;
        int mip_input = 0;
        GLint prev_min = GL_NEAREST;
        compute_pass_size(i, in_w, in_h, &out_w, &out_h);
        if (!ensure_pass_target(p, out_w, out_h))
            return -1;
        p->in_w = in_w;
        p->in_h = in_h;
        pglBindFramebuffer(GL_FRAMEBUFFER, p->fbo);
        glViewport(0, 0, p->out_w, p->out_h);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        if (p->srgb_fb)
            glEnable(GL_FRAMEBUFFER_SRGB);
        else
            glDisable(GL_FRAMEBUFFER_SRGB);
        mip_input = p->mipmap_input && pglGenerateMipmap;
        if (mip_input)
        {
            pglActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, input_tex);
            pglGenerateMipmap(GL_TEXTURE_2D);
            /* the levels are only sampled when the minification filter uses them */
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &prev_min);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        }
        bind_pass_uniforms(p, i, input_tex, in_w, in_h, p->out_w, p->out_h);
        bind_quad();
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        if (mip_input)
        {
            pglActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, input_tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, prev_min);
        }
        input_tex = p->tex;
        in_w = p->out_w;
        in_h = p->out_h;
    }
    glDisable(GL_FRAMEBUFFER_SRGB);
    pglBindFramebuffer(GL_FRAMEBUFFER, 0);
    g_final_tex = input_tex;
    g_final_w = in_w;
    g_final_h = in_h;
    return g_preset.pass_count - 1;
}

static void dest_rect(int dw, int dh, int *dx, int *dy, int *dw_out, int *dh_out)
{
    int src_w = g_src_w > 0 ? g_src_w : 320;
    int src_h = g_src_h > 0 ? g_src_h : 240;
    double aspect = (double)src_w / (double)src_h;
    if (g_aspect_mode == GLV_ASPECT_4_3)
        aspect = 4.0 / 3.0;
    else if (g_aspect_mode == GLV_ASPECT_16_9)
        aspect = 16.0 / 9.0;
    else if (g_aspect_mode == GLV_ASPECT_CUSTOM && g_aspect_h > 0)
        aspect = (double)g_aspect_w / (double)g_aspect_h;

    if (g_scale_mode == GLV_SCALE_STRETCH)
    {
        *dx = 0; *dy = 0; *dw_out = dw; *dh_out = dh;
        return;
    }
    if (g_scale_mode == GLV_SCALE_INTEGER)
    {
        int scale = (int)floor((double)dw / (double)src_w);
        int sy = (int)floor((double)dh / (double)src_h);
        if (sy < scale) scale = sy;
        if (scale < 1) scale = 1;
        *dw_out = src_w * scale;
        *dh_out = src_h * scale;
        /* keep the requested aspect by adjusting the limiting axis */
        if (fabs(aspect - (double)src_w / (double)src_h) > 0.001)
        {
            *dw_out = (int)(*dh_out * aspect + 0.5);
            if (*dw_out > dw)
            {
                *dw_out = dw;
                *dh_out = (int)(*dw_out / aspect + 0.5);
            }
        }
    }
    else
    {
        *dw_out = dw;
        *dh_out = (int)(*dw_out / aspect + 0.5);
        if (*dh_out > dh)
        {
            *dh_out = dh;
            *dw_out = (int)(*dh_out * aspect + 0.5);
        }
    }
    *dx = (dw - *dw_out) / 2;
    *dy = (dh - *dh_out) / 2;
}

static void draw_texture_quad(GLuint tex, int linear, int dx, int dy, int dw, int dh,
                              int win_w, int win_h, int blend)
{
    float v[16];
    float l, r, b, t;
    if (win_w <= 0 || win_h <= 0)
        return;
    l = (float)dx / (float)win_w * 2.0f - 1.0f;
    r = (float)(dx + dw) / (float)win_w * 2.0f - 1.0f;
    b = 1.0f - (float)(dy + dh) / (float)win_h * 2.0f;
    t = 1.0f - (float)dy / (float)win_h * 2.0f;
    v[0] = l; v[1] = b; v[2] = 0; v[3] = 1;
    v[4] = r; v[5] = b; v[6] = 0; v[7] = 1;
    v[8] = l; v[9] = t; v[10] = 0; v[11] = 1;
    v[12] = r; v[13] = t; v[14] = 0; v[15] = 1;

    glViewport(0, 0, win_w, win_h);
    pglUseProgram(g_present_program);
    if (g_present_texture_loc >= 0)
    {
        pglActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
        pglUniform1i(g_present_texture_loc, 0);
    }
    if (blend)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    else
        glDisable(GL_BLEND);
    pglEnableVertexAttribArray(0);
    pglEnableVertexAttribArray(1);
    pglVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, v);
    pglVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 0, g_quad_tex);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);
}

/* ------------------------------------------------------------------- public */

int gl_video_init(SDL_Window *window)
{
    int major = 3, minor = 0;
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
    g_context = SDL_GL_CreateContext(window);
    if (!g_context)
    {
        major = 2; minor = 1;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
        g_context = SDL_GL_CreateContext(window);
    }
    if (!g_context)
    {
        fprintf(stderr, "[GL] cannot create context: %s\n", SDL_GetError());
        return 0;
    }
    g_window = window;
    SDL_GL_MakeCurrent(window, g_context);
    SDL_GL_SetSwapInterval(1);
    if (!gl_load_functions())
    {
        SDL_GL_DeleteContext(g_context);
        g_context = NULL;
        return 0;
    }
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &g_max_texture_size);
    if (g_max_texture_size < 1024)
        g_max_texture_size = 1024;
    snprintf(g_renderer, sizeof(g_renderer), "%s / %s",
             (const char *)glGetString(GL_VERSION),
             (const char *)glGetString(GL_RENDERER));
    fprintf(stderr, "[GL] %s\n", g_renderer);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (!create_present_program())
    {
        SDL_GL_DeleteContext(g_context);
        g_context = NULL;
        return 0;
    }
    g_ready = 1;
    gl_video_shader_rescan();
    return 1;
}

void gl_video_shutdown(void)
{
    free_preset(&g_preset);
    delete_texture(&g_game_tex);
    delete_texture(&g_overlay_tex);
    delete_texture(&g_black_tex);
    if (g_present_program)
        pglDeleteProgram(g_present_program);
    g_present_program = 0;
    free(g_flip_argb);
    g_flip_argb = NULL;
    g_flip_argb_size = 0;
    free(g_flip_rgba);
    g_flip_rgba = NULL;
    g_flip_rgba_size = 0;
    if (g_context)
        SDL_GL_DeleteContext(g_context);
    g_context = NULL;
    g_window = NULL;
    g_ready = 0;
    g_have_preset = 0;
    g_shader_failed = 0;
    g_cur_ext = -1;
    g_final_tex = 0;
    g_final_w = g_final_h = 0;
    g_game_tex_w = g_game_tex_h = 0;
    g_overlay_tex_w = g_overlay_tex_h = 0;
}

int gl_video_ready(void)
{
    return g_ready;
}

const char *gl_video_renderer_name(void)
{
    return g_renderer;
}

static int resolve_preset_path(const char *name, char *out, size_t size)
{
    char base[1024];
    char path[1200];
    char *b;
    if (!name || !name[0])
        return 0;
    if (strchr(name, '/') || strchr(name, '\\') || strstr(name, ".glslp"))
    {
        snprintf(out, size, "%s", name);
        return file_exists(out);
    }
    b = SDL_GetBasePath();
    base[0] = 0;
    if (b)
    {
        snprintf(base, sizeof(base), "%s", b);
        SDL_free(b);
    }
    if (base[0])
    {
        snprintf(path, sizeof(path), "%sshaders%c%s.glslp", base,
                 strchr(base, '\\') ? '\\' : '/', name);
        if (file_exists(path)) { snprintf(out, size, "%s", path); return 1; }
        snprintf(path, sizeof(path), "%sshaders%c%s", base,
                 strchr(base, '\\') ? '\\' : '/', name);
        if (file_exists(path)) { snprintf(out, size, "%s", path); return 1; }
    }
    snprintf(path, sizeof(path), "shaders/%s.glslp", name);
    if (file_exists(path)) { snprintf(out, size, "%s", path); return 1; }
    snprintf(path, sizeof(path), "shaders/%s", name);
    if (file_exists(path)) { snprintf(out, size, "%s", path); return 1; }
    snprintf(path, sizeof(path), "%s.glslp", name);
    if (file_exists(path)) { snprintf(out, size, "%s", path); return 1; }
    snprintf(out, size, "%s", name);
    return file_exists(out);
}

/* ------------------------------------------------ external GLSL shaders */

/* <exe folder>/shaders, the same folder the built-in .glslp presets use */
static void shader_dir(char *out, size_t size)
{
    char *b = SDL_GetBasePath();
    if (b)
    {
        snprintf(out, size, "%sshaders", b);
        SDL_free(b);
    }
    else
        snprintf(out, size, "shaders");
}

static int ext_name_compare(const void *a, const void *b)
{
    return strcasecmp(((const glv_ext_shader *)a)->name, ((const glv_ext_shader *)b)->name);
}

/* Adds one .glsl or .glslp file of a folder. prefix is "" or "subfolder/". */
static void ext_add_file(const char *folder, const char *file, const char *prefix, int *n)
{
    size_t len = strlen(file);
    size_t stem;
    glv_ext_shader *s;
    int preset;

    if (*n >= MAX_EXT_SHADERS || file[0] == '.')
        return;
    if (len > 6 && !strcasecmp(file + len - 6, ".glslp"))
        preset = 1;
    else if (len > 5 && !strcasecmp(file + len - 5, ".glsl"))
        preset = 0;
    else
        return;
    stem = len - (preset ? 6 : 5);
    s = &g_ext[*n];
    snprintf(s->name, sizeof(s->name), "%s%.*s", prefix, (int)stem, file);
    join_path(s->path, sizeof(s->path), folder, file);
    s->is_preset = preset;
    (*n)++;
}

/* Lists the shaders folder: .glsl and .glslp files, and the same one level
 * down (a RetroArch category folder such as "crt/crt-royale.glslp"). */
int gl_video_shader_rescan(void)
{
    char dir[1200];
    char cur_path[1200] = "";
    DIR *d;
    struct dirent *de;
    int n = 0, i;

    shader_dir(dir, sizeof(dir));
    if (g_cur_ext >= 0 && g_cur_ext < g_ext_count)
        snprintf(cur_path, sizeof(cur_path), "%s", g_ext[g_cur_ext].path);

    d = opendir(dir);
    if (d)
    {
        while ((de = readdir(d)) != NULL)
        {
            char sub[1200], prefix[160];
            struct stat st;

            if (de->d_name[0] == '.')
                continue;
            join_path(sub, sizeof(sub), dir, de->d_name);
            if (stat(sub, &st) == 0 && S_ISDIR(st.st_mode))
            {
                DIR *sd = opendir(sub);
                struct dirent *se;
                snprintf(prefix, sizeof(prefix), "%s/", de->d_name);
                if (sd)
                {
                    while ((se = readdir(sd)) != NULL)
                        ext_add_file(sub, se->d_name, prefix, &n);
                    closedir(sd);
                }
            }
            else
                ext_add_file(dir, de->d_name, "", &n);
        }
        closedir(d);
    }
    qsort(g_ext, (size_t)n, sizeof(g_ext[0]), ext_name_compare);
    g_ext_count = n;

    /* keep pointing at the loaded shader if it is still there */
    g_cur_ext = -1;
    for (i = 0; cur_path[0] && i < g_ext_count; i++)
        if (!strcmp(g_ext[i].path, cur_path))
        {
            g_cur_ext = i;
            break;
        }
    if (g_ext_count)
        fprintf(stderr, "[GL] %d external shader(s) in %s\n", g_ext_count, dir);
    return g_ext_count;
}

int gl_video_shader_count(void)
{
    return g_ext_count;
}

const char *gl_video_shader_name(int index)
{
    if (index < 0 || index >= g_ext_count)
        return "";
    return g_ext[index].name;
}

int gl_video_shader_current(void)
{
    return g_cur_ext;
}

/* Puts a compiled preset in place of the one shown. Only called on success. */
static void install_preset(const char *resolved)
{
    free_preset(&g_preset);
    g_preset = g_scratch;
    memset(&g_scratch, 0, sizeof(g_scratch));
    g_have_preset = 1;
    g_shader_failed = 0;
    g_cur_ext = -1;
    snprintf(g_current_preset, sizeof(g_current_preset), "%s", resolved);
    fprintf(stderr, "[GL] shader preset loaded: %s (%d passes)\n", resolved, g_preset.pass_count);
    if (g_preset.feedback_pass)
        fprintf(stderr, "[GL] feedback_pass is not implemented; PassPrev uses current-frame outputs\n");
}

/* A RetroArch-style single file: one pass, nearest filtering unless the
 * shader asks otherwise, no .glslp needed. */
static int external_load(glv_preset *p, const char *path, char *err, size_t errsz)
{
    preset_set_defaults(p);
    dir_name(path, p->dir, sizeof(p->dir));
    snprintf(p->pass[0].path, sizeof(p->pass[0].path), "%s", path);
    p->pass_count = 1;
    return compile_pass(p, 0, err, errsz);
}

/* On failure the previous picture is replaced by plain scaling, not a crash. */
static int apply_external(int index, char *err, size_t errsz)
{
    if (!g_ready)
    {
        snprintf(err, errsz, "OpenGL is not ready");
        return 0;
    }
    if (index < 0 || index >= g_ext_count)
    {
        snprintf(err, errsz, "no external shader %d", index);
        return 0;
    }
    if (g_ext[index].is_preset)
    {
        /* a .glslp preset goes through the same path as the built-in presets */
        if (!gl_video_set_preset(g_ext[index].path, err, errsz))
            return 0;
        g_cur_ext = index;
        return 1;
    }
    g_cur_ext = -1;
    if (!external_load(&g_scratch, g_ext[index].path, err, errsz))
    {
        free_preset(&g_scratch);
        g_shader_failed = 1;
        fprintf(stderr, "[GL] external shader '%s' failed: %s (plain scaling)\n",
                g_ext[index].name, err);
        return 0;
    }
    install_preset(g_ext[index].path);
    g_cur_ext = index;
    return 1;
}

int gl_video_set_preset(const char *path, char *err, size_t errsz)
{
    char resolved[1200];
    char msg[1024];

    if (!err || !errsz)
    {
        err = msg;
        errsz = sizeof(msg);
    }
    err[0] = 0;
    if (!g_ready)
    {
        snprintf(err, errsz, "OpenGL is not ready");
        return 0;
    }
    g_cur_ext = -1;
    if (!path || !path[0] || !strcmp(path, "none"))
    {
        free_preset(&g_preset);
        g_have_preset = 0;
        g_shader_failed = 0;
        g_current_preset[0] = 0;
        return 1;
    }
    if (!resolve_preset_path(path, resolved, sizeof(resolved)))
    {
        snprintf(err, errsz, "preset not found: %s", path);
        fprintf(stderr, "[GL] preset not found: %s\n", path);
        g_shader_failed = 1;
        return 0;
    }
    if (!preset_load(&g_scratch, resolved, err, errsz))
    {
        free_preset(&g_scratch);
        g_shader_failed = 1;
        fprintf(stderr, "[GL] shader preset failed: %s\n", err);
        return 0;
    }
    install_preset(resolved);
    return 1;
}

void gl_video_set_enabled(int enabled)
{
    g_enabled = enabled ? 1 : 0;
}

int gl_video_enabled(void)
{
    return g_enabled;
}

const char *gl_video_current_preset(void)
{
    return g_current_preset;
}

void gl_video_set_scale_mode(int mode)
{
    g_scale_mode = mode;
}

void gl_video_set_aspect(int mode, int custom_w, int custom_h)
{
    g_aspect_mode = mode;
    g_aspect_w = custom_w;
    g_aspect_h = custom_h;
}

void gl_video_set_source_size(int width, int height)
{
    if (width > 0 && height > 0)
    {
        g_src_w = width;
        g_src_h = height;
    }
}

static void upload_frame(const uint32_t *argb, int w, int h)
{
    uint32_t *flipped;
    GLint internal = GL_RGBA8;
    int linear;
    if (!argb || w <= 0 || h <= 0)
        return;
    flipped = flip_argb(argb, w, h);
    if (!flipped)
        return;
    if (!g_game_tex || g_game_tex_w != w || g_game_tex_h != h)
    {
        delete_texture(&g_game_tex);
        glGenTextures(1, &g_game_tex);
        glBindTexture(GL_TEXTURE_2D, g_game_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, flipped);
        g_game_tex_w = w;
        g_game_tex_h = h;
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, g_game_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, flipped);
    }
    linear = g_enabled && g_have_preset && !g_shader_failed && g_preset.pass_count > 0
                 ? g_preset.pass[0].filter_linear
                 : (g_scale_mode != GLV_SCALE_INTEGER);
    set_texture_params(linear, 0, 0);
    g_src_w = w;
    g_src_h = h;
}

void gl_video_present(const uint32_t *argb, int width, int height)
{
    int dw = 640, dh = 480, dx, dy, outw, outh;
    int used_shader = 0;
    if (!g_ready)
        return;
    if (argb)
        upload_frame(argb, width, height);
    g_frame_count++;
    if (g_window)
        SDL_GL_GetDrawableSize(g_window, &dw, &dh);
    if (dw <= 0) dw = 640;
    if (dh <= 0) dh = 480;

    used_shader = render_chain() >= 0;
    {
        GLuint tex = used_shader ? g_final_tex : g_game_tex;
        int tw = used_shader ? g_final_w : g_game_tex_w;
        int th = used_shader ? g_final_h : g_game_tex_h;
        int linear = used_shader ? g_preset.pass[g_preset.pass_count - 1].filter_linear
                                 : (g_scale_mode != GLV_SCALE_INTEGER);
        pglBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, dw, dh);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        dest_rect(dw, dh, &dx, &dy, &outw, &outh);
        draw_texture_quad(tex, linear, dx, dy, outw, outh, dw, dh, 0);
        g_last_tex = tex;
        g_last_w = tw;
        g_last_h = th;
        g_last_linear = linear;
        (void)tw; (void)th;
    }
}

void gl_video_end_frame(void)
{
    if (g_ready && g_window)
        SDL_GL_SwapWindow(g_window);
}


int gl_video_capture_rgba(unsigned char **rgba, int *width, int *height)
{
    GLuint fbo = 0, tex = 0;
    GLenum status;
    unsigned char *pixels;
    int w, h, y;

    if (rgba) *rgba = NULL;
    if (width) *width = 0;
    if (height) *height = 0;
    if (!g_ready || !g_last_tex || g_last_w <= 0 || g_last_h <= 0)
        return 0;
    w = g_last_w;
    h = g_last_h;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    set_texture_params(0, 0, 0);
    pglGenFramebuffers(1, &fbo);
    pglBindFramebuffer(GL_FRAMEBUFFER, fbo);
    pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    status = pglCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        pglBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (fbo) pglDeleteFramebuffers(1, &fbo);
        if (tex) glDeleteTextures(1, &tex);
        return 0;
    }
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    draw_texture_quad(g_last_tex, g_last_linear, 0, 0, w, h, w, h, 0);
    pixels = (unsigned char *)malloc((size_t)w * h * 4);
    if (pixels)
    {
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        for (y = 0; y < h / 2; y++)
        {
            unsigned char *a = pixels + (size_t)y * w * 4;
            unsigned char *b = pixels + (size_t)(h - 1 - y) * w * 4;
            unsigned char *tmp = (unsigned char *)malloc((size_t)w * 4);
            if (!tmp)
                break;
            memcpy(tmp, a, (size_t)w * 4);
            memcpy(a, b, (size_t)w * 4);
            memcpy(b, tmp, (size_t)w * 4);
            free(tmp);
        }
        *rgba = pixels;
        if (width) *width = w;
        if (height) *height = h;
    }
    pglBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (fbo) pglDeleteFramebuffers(1, &fbo);
    if (tex) glDeleteTextures(1, &tex);
    return pixels != NULL;
}

void gl_video_present_overlay(const uint32_t *argb, int width, int height)
{
    int dw = 640, dh = 480, dx, dy, outw, outh;
    uint32_t *flipped;
    if (!g_ready || !argb || width <= 0 || height <= 0)
        return;
    if (g_window)
        SDL_GL_GetDrawableSize(g_window, &dw, &dh);
    if (dw <= 0) dw = 640;
    if (dh <= 0) dh = 480;
    flipped = flip_argb(argb, width, height);
    if (!flipped)
        return;
    if (!g_overlay_tex || g_overlay_tex_w != width || g_overlay_tex_h != height)
    {
        delete_texture(&g_overlay_tex);
        glGenTextures(1, &g_overlay_tex);
        glBindTexture(GL_TEXTURE_2D, g_overlay_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA,
                     GL_UNSIGNED_BYTE, flipped);
        g_overlay_tex_w = width;
        g_overlay_tex_h = height;
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, g_overlay_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA,
                        GL_UNSIGNED_BYTE, flipped);
    }
    set_texture_params(1, 0, 0);
    dest_rect(dw, dh, &dx, &dy, &outw, &outh);
    pglBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (g_last_tex)
    {
        glViewport(0, 0, dw, dh);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        draw_texture_quad(g_last_tex, g_last_linear, dx, dy, outw, outh, dw, dh, 0);
    }
    draw_texture_quad(g_overlay_tex, 1, dx, dy, outw, outh, dw, dh, 1);
}

/* Menu overlay: the F1 menu is drawn at window size over the whole drawable
 * with nearest filtering, so its text stays sharp. The game frame is drawn
 * underneath with the usual scaling. */
void gl_video_present_menu_overlay(const uint32_t *argb, int width, int height)
{
    int dw = 640, dh = 480, dx, dy, outw, outh;
    uint32_t *flipped;
    if (!g_ready || !argb || width <= 0 || height <= 0)
        return;
    if (g_window)
        SDL_GL_GetDrawableSize(g_window, &dw, &dh);
    if (dw <= 0) dw = 640;
    if (dh <= 0) dh = 480;
    flipped = flip_argb(argb, width, height);
    if (!flipped)
        return;
    if (!g_overlay_tex || g_overlay_tex_w != width || g_overlay_tex_h != height)
    {
        delete_texture(&g_overlay_tex);
        glGenTextures(1, &g_overlay_tex);
        glBindTexture(GL_TEXTURE_2D, g_overlay_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA,
                     GL_UNSIGNED_BYTE, flipped);
        g_overlay_tex_w = width;
        g_overlay_tex_h = height;
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, g_overlay_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA,
                        GL_UNSIGNED_BYTE, flipped);
    }
    set_texture_params(0, 0, 0);
    pglBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (g_last_tex)
    {
        dest_rect(dw, dh, &dx, &dy, &outw, &outh);
        glViewport(0, 0, dw, dh);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        draw_texture_quad(g_last_tex, g_last_linear, dx, dy, outw, outh, dw, dh, 0);
    }
    draw_texture_quad(g_overlay_tex, 0, 0, 0, dw, dh, dw, dh, 1);
}

/* F3. Walks built-in presets then external shaders, one step per press, and
 * skips any that fail. On success err holds the reason the first skipped entry
 * failed (empty if none); on failure err holds that reason. */
int gl_video_cycle_preset(char *name, size_t namesz, char *err, size_t errsz)
{
    int total = PRESET_NAME_COUNT + g_ext_count;
    char first_fail[1024] = "";
    int tries;

    if (name && namesz) name[0] = 0;
    if (err && errsz) err[0] = 0;
    for (tries = 0; tries < total; tries++)
    {
        int pos = g_cycle_pos % total;
        char msg[1024] = "";
        int ok;
        const char *shown = "";

        g_cycle_pos = (pos + 1) % total;
        if (pos < PRESET_NAME_COUNT)
        {
            ok = gl_video_set_preset(g_preset_names[pos], msg, sizeof(msg));
            shown = g_preset_names[pos];
        }
        else
        {
            ok = apply_external(pos - PRESET_NAME_COUNT, msg, sizeof(msg));
            shown = g_ext[pos - PRESET_NAME_COUNT].name;
        }
        if (ok)
        {
            if (name && namesz)
                snprintf(name, namesz, "%s", shown);
            if (err && errsz)
                snprintf(err, errsz, "%s", first_fail);
            return 1;
        }
        if (!first_fail[0])
            snprintf(first_fail, sizeof(first_fail), "%s", msg[0] ? msg : "failed");
    }
    if (err && errsz)
        snprintf(err, errsz, "%s", first_fail);
    return 0;
}

int gl_video_preset_count(void)
{
    return PRESET_NAME_COUNT;
}

const char *gl_video_preset_name(int index)
{
    if (index < 0 || index >= PRESET_NAME_COUNT)
        return "";
    return g_preset_names[index];
}

/* ------------------------------------------- external shader menu API */

int gl_video_shader_select(int index, char *err, size_t errsz)
{
    char msg[1024];
    if (!err || !errsz)
    {
        err = msg;
        errsz = sizeof(msg);
    }
    err[0] = 0;
    if (index < 0)
    {
        /* no external shader: plain scaling, or the built-in chosen at start */
        if (!gl_video_set_preset(NULL, err, errsz))
            return 0;
        return 1;
    }
    if (!apply_external(index, err, errsz))
        return 0;
    /* the next F3 press moves on from here */
    g_cycle_pos = (PRESET_NAME_COUNT + index + 1) % (PRESET_NAME_COUNT + g_ext_count);
    return 1;
}

/* Parameters of the shader now on screen (zero while plain scaling). */
static glv_param *active_param(int index)
{
    if (!g_have_preset || g_shader_failed || index < 0 || index >= g_preset.param_count)
        return NULL;
    return &g_preset.param[index];
}

int gl_video_param_count(void)
{
    return g_have_preset && !g_shader_failed ? g_preset.param_count : 0;
}

const char *gl_video_param_name(int index)
{
    glv_param *p = active_param(index);
    return p ? p->name : "";
}

const char *gl_video_param_label(int index)
{
    glv_param *p = active_param(index);
    if (!p)
        return "";
    return p->label[0] ? p->label : p->name;
}

int gl_video_param_range(int index, float *min, float *max, float *step)
{
    glv_param *p = active_param(index);
    if (!p || !p->has_range)
        return 0;
    if (min) *min = p->min;
    if (max) *max = p->max;
    if (step) *step = p->step;
    return 1;
}

float gl_video_param_default(int index)
{
    glv_param *p = active_param(index);
    return p ? p->value : 0.0f;
}

float gl_video_param_get(int index)
{
    glv_param *p = active_param(index);
    float v = 0.0f;
    if (!p)
        return 0.0f;
    if (!param_value(&g_preset, p->name, &v))
        v = p->value;
    return v;
}

/* Takes effect on the next frame; the value is clamped to the declared range. */
int gl_video_param_set(int index, float value)
{
    glv_param *p = active_param(index);
    if (!p || value != value)
        return 0;
    if (p->has_range)
    {
        if (value < p->min) value = p->min;
        if (value > p->max) value = p->max;
    }
    preset_param_set(&g_preset, p->name, value);
    return 1;
}

int gl_video_render_preview(const char *in_png, const char *preset,
                            const char *out_png, int out_w, int out_h)
{
    SDL_Window *win;
    unsigned char *rgba = NULL;
    int w = 0, h = 0, ok = 0;
    char err[1024];
    unsigned char *flipped;

    if (!in_png || !preset || !out_png)
        return 0;
    if (!fb_load_png_rgba(in_png, &rgba, &w, &h))
    {
        fprintf(stderr, "[GL] preview: cannot read %s\n", in_png);
        return 0;
    }
    win = SDL_CreateWindow("RomsetBOR shader preview", SDL_WINDOWPOS_UNDEFINED,
                           SDL_WINDOWPOS_UNDEFINED,
                           out_w > 0 ? out_w : w, out_h > 0 ? out_h : h,
                           SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL);
    if (!win)
    {
        fprintf(stderr, "[GL] preview: window: %s\n", SDL_GetError());
        free(rgba);
        return 0;
    }
    if (!gl_video_init(win))
    {
        SDL_DestroyWindow(win);
        free(rgba);
        return 0;
    }
    gl_video_set_source_size(w, h);
    g_preview_override_w = out_w > 0 ? out_w : 0;
    g_preview_override_h = out_h > 0 ? out_h : 0;
    g_preview_viewport_w = out_w > 0 ? out_w : w;
    g_preview_viewport_h = out_h > 0 ? out_h : h;
    flipped = flip_rgba(rgba, w, h);
    if (!flipped)
        goto done;
    if (!g_game_tex || g_game_tex_w != w || g_game_tex_h != h)
    {
        delete_texture(&g_game_tex);
        glGenTextures(1, &g_game_tex);
        glBindTexture(GL_TEXTURE_2D, g_game_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, flipped);
        g_game_tex_w = w;
        g_game_tex_h = h;
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, g_game_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA,
                        GL_UNSIGNED_BYTE, flipped);
    }
    set_texture_params(1, 0, 0);
    if (!gl_video_set_preset(preset, err, sizeof(err)))
        fprintf(stderr, "[GL] preview: preset failed: %s (using plain scaling)\n", err);
    g_enabled = 1;
    {
        int used = render_chain() >= 0;
        GLuint tex = used ? g_final_tex : g_game_tex;
        int tw = used ? g_final_w : w;
        int th = used ? g_final_h : h;
        int ow = out_w > 0 ? out_w : tw;
        int oh = out_h > 0 ? out_h : th;
        GLuint fbo = 0, out_tex = 0;
        unsigned char *pixels;
        int y;
        GLenum status;

        glGenTextures(1, &out_tex);
        glBindTexture(GL_TEXTURE_2D, out_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ow, oh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        set_texture_params(0, 0, 0);
        pglGenFramebuffers(1, &fbo);
        pglBindFramebuffer(GL_FRAMEBUFFER, fbo);
        pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out_tex, 0);
        status = pglCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (status != GL_FRAMEBUFFER_COMPLETE)
        {
            fprintf(stderr, "[GL] preview: output framebuffer incomplete 0x%x\n", status);
            pglBindFramebuffer(GL_FRAMEBUFFER, 0);
            goto done;
        }
        glViewport(0, 0, ow, oh);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        draw_texture_quad(tex, 1, 0, 0, ow, oh, ow, oh, 0);
        pixels = (unsigned char *)malloc((size_t)ow * oh * 4);
        if (!pixels)
        {
            pglBindFramebuffer(GL_FRAMEBUFFER, 0);
            goto done;
        }
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, ow, oh, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        /* Flip from GL bottom-up to PNG top-down. */
        {
            unsigned char *row = (unsigned char *)malloc((size_t)ow * 4);
            if (row)
            {
                for (y = 0; y < oh / 2; y++)
                {
                    unsigned char *a = pixels + (size_t)y * ow * 4;
                    unsigned char *b = pixels + (size_t)(oh - 1 - y) * ow * 4;
                    memcpy(row, a, (size_t)ow * 4);
                    memcpy(a, b, (size_t)ow * 4);
                    memcpy(b, row, (size_t)ow * 4);
                }
                free(row);
            }
        }
        ok = fb_save_png_rgba(out_png, pixels, ow, oh);
        free(pixels);
        pglBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (out_tex) glDeleteTextures(1, &out_tex);
        if (fbo) pglDeleteFramebuffers(1, &fbo);
    }
    if (ok)
        fprintf(stderr, "[GL] preview written: %s (%dx%d)\n", out_png,
                out_w > 0 ? out_w : g_final_w, out_h > 0 ? out_h : g_final_h);

done:
    g_preview_override_w = g_preview_override_h = 0;
    g_preview_viewport_w = g_preview_viewport_h = 0;
    gl_video_shutdown();
    SDL_DestroyWindow(win);
    free(rgba);
    return ok;
}
