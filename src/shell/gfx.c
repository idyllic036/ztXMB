#include "gfx.h"
#include <glib.h>
#include <math.h>
#include <string.h>

typedef struct { float x, y, u, v, r, g, b, a; } Vert;
#define MAX_VERTS (6 * 256)

static struct {
    GLuint prog, vbo, white, current;
    GLint u_size;
    Vert v[MAX_VERTS];
    int n, w, h;
    float ox, oy;
    bool npot_mip;
} G;

static GLuint compile(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = "";
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        g_printerr("shader: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint gfx_program(const char *vs, const char *fs, const char *const *attribs)
{
    GLuint a = compile(GL_VERTEX_SHADER, vs), b = compile(GL_FRAGMENT_SHADER, fs);
    if (!a || !b)
        return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, a);
    glAttachShader(p, b);
    for (int i = 0; attribs[i]; i++)
        glBindAttribLocation(p, i, attribs[i]);
    glLinkProgram(p);
    glDeleteShader(a);
    glDeleteShader(b);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = "";
        glGetProgramInfoLog(p, sizeof log, NULL, log);
        g_printerr("program: %s\n", log);
        return 0;
    }
    return p;
}

bool gfx_init(void)
{
    static const char *const attribs[] = {"pos", "uv", "col", NULL};
    G.prog = gfx_program(
        "attribute vec2 pos, uv; attribute vec4 col; uniform vec2 size;\n"
        "varying vec2 v_uv; varying vec4 v_col;\n"
        "void main() { v_uv = uv; v_col = col;\n"
        "  gl_Position = vec4(pos.x / size.x * 2.0 - 1.0, 1.0 - pos.y / size.y * 2.0, 0.0, 1.0); }\n",
        "precision mediump float; uniform sampler2D tex;\n"
        "varying mediump vec2 v_uv; varying mediump vec4 v_col;\n"
        "void main() { gl_FragColor = texture2D(tex, v_uv) * v_col; }\n",
        attribs);
    if (!G.prog)
        return false;
    G.u_size = glGetUniformLocation(G.prog, "size");
    glGenBuffers(1, &G.vbo);
    const char *ext = (const char *)glGetString(GL_EXTENSIONS);
    G.npot_mip = ext && strstr(ext, "GL_OES_texture_npot");
    uint8_t px[4] = {255, 255, 255, 255};
    G.white = gfx_upload(px, 1, 1, 4, false).id;
    return true;
}

void gfx_begin(int w, int h)
{
    G.w = w;
    G.h = h;
    G.n = 0;
    G.ox = G.oy = 0;
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

/* Something else bound a texture: do not trust the cached name. */
void gfx_dirty(void) { G.current = 0; }

void gfx_flush(void)
{
    if (!G.n)
        return;
    glUseProgram(G.prog);
    glUniform2f(G.u_size, G.w, G.h);
    glBindTexture(GL_TEXTURE_2D, G.current);
    glBindBuffer(GL_ARRAY_BUFFER, G.vbo);
    glBufferData(GL_ARRAY_BUFFER, G.n * sizeof(Vert), G.v, GL_STREAM_DRAW);
    for (int i = 0; i < 3; i++)
        glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vert), (void *)offsetof(Vert, x));
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vert), (void *)offsetof(Vert, u));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vert), (void *)offsetof(Vert, r));
    glDrawArrays(GL_TRIANGLES, 0, G.n);
    G.n = 0;
}

static Vert vert(float x, float y, float u, float v, Color c)
{
    return (Vert){x, y, u, v, c.r * c.a, c.g * c.a, c.b * c.a, c.a};
}

static void quad(GLuint id, float x, float y, float w, float h, const float uv[4],
                 const Color c[4])
{
    x += G.ox;
    y += G.oy;
    if (x > G.w || y > G.h || x + w < 0 || y + h < 0)
        return;
    if (id != G.current || G.n + 6 > MAX_VERTS) {
        gfx_flush();
        G.current = id;
    }
    Vert a = vert(x, y, uv[0], uv[1], c[0]), b = vert(x + w, y, uv[2], uv[1], c[1]);
    Vert d = vert(x, y + h, uv[0], uv[3], c[2]), e = vert(x + w, y + h, uv[2], uv[3], c[3]);
    Vert *o = &G.v[G.n];
    o[0] = a, o[1] = b, o[2] = d, o[3] = b, o[4] = e, o[5] = d;
    G.n += 6;
}

static const float whole[4] = {0, 0, 1, 1};

void gfx_tex_uv(const Tex *t, float x, float y, float w, float h, const float uv[4], Color c)
{
    if (t->id && c.a > 0.002f)
        quad(t->id, x, y, w, h, uv, (Color[4]){c, c, c, c});
}

void gfx_view(float x, float y)
{
    gfx_flush();
    G.ox = x;
    G.oy = y;
}

void gfx_tex(const Tex *t, float x, float y, float w, float h, Color c)
{
    if (t->id && c.a > 0.002f)
        quad(t->id, x, y, w, h, whole, (Color[4]){c, c, c, c});
}

void gfx_rect(float x, float y, float w, float h, Color c)
{
    if (c.a > 0.002f)
        quad(G.white, x, y, w, h, whole, (Color[4]){c, c, c, c});
}

void gfx_grad(float x, float y, float w, float h, Color tl, Color tr, Color bl, Color br)
{
    quad(G.white, x, y, w, h, whole, (Color[4]){tl, tr, bl, br});
}

Tex gfx_upload(const uint8_t *data, int w, int h, int stride, bool mipmap)
{
    Tex t = {0, w, h};
    uint8_t *rgba = g_malloc((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        const uint32_t *in = (const uint32_t *)(const void *)(data + (size_t)y * stride);
        uint8_t *out = rgba + (size_t)y * w * 4;
        for (int x = 0; x < w; x++, out += 4) {
            uint32_t p = in[x];
            out[0] = p >> 16, out[1] = p >> 8, out[2] = p, out[3] = p >> 24;
        }
    }
    /* Uploads may happen between two quads of the same batch. */
    gfx_flush();
    G.current = 0;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    g_free(rgba);
    mipmap = mipmap && G.npot_mip;
    if (mipmap)
        glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    mipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

void gfx_free(Tex *t)
{
    if (t->id) {
        gfx_flush();
        if (G.current == t->id)
            G.current = 0;
        glDeleteTextures(1, &t->id);
    }
    t->id = 0;
}

static void box_line(const uint8_t *in, uint8_t *out, int n, int step, int r)
{
    int sum = 0, div = 2 * r + 1;
    for (int i = 0; i <= r && i < n; i++)
        sum += in[i * step];
    for (int i = 0; i < n; i++) {
        out[i * step] = (sum + r) / div;
        if (i + r + 1 < n)
            sum += in[(i + r + 1) * step];
        if (i - r >= 0)
            sum -= in[(i - r) * step];
    }
}

void blur_a8(uint8_t *px, int w, int h, int radius)
{
    if (radius < 1)
        return;
    uint8_t *tmp = g_malloc((size_t)w * h);
    for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < h; y++)
            box_line(px + (size_t)y * w, tmp + (size_t)y * w, w, 1, radius);
        for (int x = 0; x < w; x++)
            box_line(tmp + x, px + x, h, w, radius);
    }
    g_free(tmp);
}
