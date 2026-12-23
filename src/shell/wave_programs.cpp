#include "wave_programs.h"
#include <EGL/egl.h>
#include <GL/glcorearb.h>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <map>
#include <mutex>
#include <vector>

namespace {

constexpr char MAGIC[] = "zrn-xmb programs 1\n";
constexpr int SHA = 32;

struct Binary { GLenum format; QByteArray data; };
struct Source { QByteArray key, vertex, fragment; };

std::mutex lock;                        /* for the next four */
std::map<QByteArray, Binary> known;     /* by the hash of the sources */
std::vector<Source> wanted;
size_t next;
bool changed;
thread_local bool collecting, first;

/* One set of entry points for all threads: they belong to the display. */
struct Gl {
    PFNGLCREATESHADERPROC createShader;
    PFNGLSHADERSOURCEPROC shaderSource;
    PFNGLCOMPILESHADERPROC compileShader;
    PFNGLGETSHADERIVPROC getShaderiv;
    PFNGLGETSHADERINFOLOGPROC getShaderInfoLog;
    PFNGLATTACHSHADERPROC attachShader;
    PFNGLDELETESHADERPROC deleteShader;
    PFNGLCREATEPROGRAMPROC createProgram;
    PFNGLDELETEPROGRAMPROC deleteProgram;
    PFNGLLINKPROGRAMPROC linkProgram;
    PFNGLGETPROGRAMIVPROC getProgramiv;
    PFNGLGETPROGRAMINFOLOGPROC getProgramInfoLog;
    PFNGLPROGRAMPARAMETERIPROC programParameteri;
    PFNGLGETPROGRAMBINARYPROC getProgramBinary;
    PFNGLPROGRAMBINARYPROC programBinary;
    PFNGLGETSTRINGPROC getString;
    PFNGLGETINTEGERVPROC getIntegerv;
    PFNGLGETERRORPROC getError;
    template <typename F> static void find(F &f, const char *name) { f = reinterpret_cast<F>(eglGetProcAddress(name)); }
    Gl()
    {
        find(createShader, "glCreateShader");
        find(shaderSource, "glShaderSource");
        find(compileShader, "glCompileShader");
        find(getShaderiv, "glGetShaderiv");
        find(getShaderInfoLog, "glGetShaderInfoLog");
        find(attachShader, "glAttachShader");
        find(deleteShader, "glDeleteShader");
        find(createProgram, "glCreateProgram");
        find(deleteProgram, "glDeleteProgram");
        find(linkProgram, "glLinkProgram");
        find(getProgramiv, "glGetProgramiv");
        find(getProgramInfoLog, "glGetProgramInfoLog");
        find(programParameteri, "glProgramParameteri");
        find(getProgramBinary, "glGetProgramBinary");
        find(programBinary, "glProgramBinary");
        find(getString, "glGetString");
        find(getIntegerv, "glGetIntegerv");
        find(getError, "glGetError");
    }
};

const Gl &gl()
{
    static const Gl g;
    return g;
}

QByteArray sha(const QByteArray &a) { return QCryptographicHash::hash(a, QCryptographicHash::Sha256); }

QByteArray key_of(const QByteArray &vertex, const QByteArray &fragment) { return sha(sha(vertex) + sha(fragment)); }

bool linked(GLuint program)
{
    GLint ok = 0;
    gl().getProgramiv(program, GL_LINK_STATUS, &ok);
    return ok;
}

bool from_binary(GLuint program, const QByteArray &key)
{
    Binary b;
    {
        std::lock_guard hold(lock);
        const auto i = known.find(key);
        if (i == known.end())
            return false;
        b = i->second;
    }
    gl().programBinary(program, b.format, b.data.constData(), GLsizei(b.data.size()));
    if (linked(program))
        return true;
    while (gl().getError() != GL_NO_ERROR) {} /* a driver may refuse; then compile */
    std::lock_guard hold(lock);
    known.erase(key);
    return false;
}

bool build(GLuint program, const QByteArray &vertex, const QByteArray &fragment, std::string &log)
{
    char text[2048] = "";
    for (int i = 0; i < 2; i++) {
        const GLuint shader = gl().createShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        const char *source = (i ? fragment : vertex).constData();
        gl().shaderSource(shader, 1, &source, nullptr);
        gl().compileShader(shader);
        GLint ok = 0;
        gl().getShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (ok)
            gl().attachShader(program, shader);
        else
            gl().getShaderInfoLog(shader, sizeof text, nullptr, text);
        gl().deleteShader(shader);
        if (!ok) {
            log = text;
            return false;
        }
    }
    gl().programParameteri(program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    gl().linkProgram(program);
    if (!linked(program)) {
        gl().getProgramInfoLog(program, sizeof text, nullptr, text);
        log = text;
        return false;
    }
    return true;
}

void keep(GLuint program, const QByteArray &key)
{
    GLint formats = 0, size = 0;
    gl().getIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
    if (formats > 0)
        gl().getProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &size);
    if (size <= 0)
        return;
    Binary b{0, QByteArray(size, '\0')};
    GLsizei got = 0;
    gl().getProgramBinary(program, size, &got, &b.format, b.data.data());
    if (gl().getError() != GL_NO_ERROR || got <= 0)
        return;
    b.data.truncate(got);
    std::lock_guard hold(lock);
    known[key] = std::move(b);
    changed = true;
}

/* The generated fragment programs keep the console's registers in an array and
 * go through functions with a loop and a mask for every access. Compilers have
 * to undo all that: for one of them NVIDIA's takes a minute. This writes it out
 * as plain variables. The arithmetic, its order and every bit moved stay the
 * same. A source that is not exactly of the known form is left alone. */
QByteArray plain_registers(const QByteArray &source)
{
    const QByteArray store("uvec4 registers[64];\n"),
        last("    registers[n / 2][i + 1] = packHalf2x16(previous.zw);\n}\n"),
        clear("for (int i=0; i<64; ++i) registers[i] = uvec4(0u);");
    const auto from = source.indexOf(store), to = source.indexOf(last);
    if (from < 0 || to < from || source.count(clear) != 1)
        return source;
    static const QRegularExpression readR("\\breadR\\((\\d+)\\)"), readH("\\breadH\\((\\d+)\\)"),
        direct("\\bregisters\\[(\\d+)\\]"), write("^write([RH])\\((\\d+), value, enabled\\);$"),
        off("^enabled\\[([0-3])\\] = false;$");
    const auto half = [](int n) { /* two of them share a register */
        const QString r = QString("reg%1").arg(n / 2);
        return QString("vec4(unpackHalf2x16(%1.%2), unpackHalf2x16(%1.%3))").arg(r, n & 1 ? "z" : "x", n & 1 ? "w" : "y");
    };
    enum { YES, NO, ASK } mask[4] = {ASK, ASK, ASK, ASK};
    bool used[64] = {};
    QString body;
    for (QString line : QString::fromUtf8(source.mid(to + last.size())).split('\n')) {
        if (line.startsWith("bvec4 enabled = "))
            for (auto &m : mask)
                m = line == "bvec4 enabled = bvec4(true);" ? YES : ASK;
        else if (const auto m = off.match(line); m.hasMatch())
            mask[m.captured(1).toInt()] = NO;
        else if (const auto w = write.match(line); w.hasMatch()) {
            const bool full = w.captured(1) == "R";
            const int n = w.captured(2).toInt();
            const QString to_ = full ? QString("reg%1").arg(n) : QString("previous");
            line = full ? QString() : "vec4 previous = " + half(n) + "; ";
            for (int c = 0; c < 4; c++)
                if (mask[c] != NO)
                    line += QString(mask[c] == ASK ? "if (enabled.%1) " : "").replace("%1", QString("xyzw"[c])) +
                            QString(full ? "%1.%2 = floatBitsToUint(value.%2); " : "%1.%2 = value.%2; ")
                                .arg(to_, QString("xyzw"[c]));
            if (!full)
                line += QString("reg%1.%2 = packHalf2x16(previous.xy); reg%1.%3 = packHalf2x16(previous.zw);")
                            .arg(QString::number(n / 2), n & 1 ? "z" : "x", n & 1 ? "w" : "y");
            used[(full ? n : n / 2) & 63] = true;
        }
        for (auto m = readH.match(line); m.hasMatch(); m = readH.match(line)) {
            line.replace(m.capturedStart(), m.capturedLength(), half(m.captured(1).toInt()));
            used[m.captured(1).toInt() / 2 & 63] = true;
        }
        for (const auto *what : {&readR, &direct})
            for (auto m = what->match(line); m.hasMatch(); m = what->match(line)) {
                const QString r = "reg" + m.captured(1);
                used[m.captured(1).toInt() & 63] = true;
                line.replace(m.capturedStart(), m.capturedLength(), what == &readR ? "uintBitsToFloat(" + r + ")" : r);
            }
        body += line + '\n';
    }
    body.chop(1);
    QString variables;
    for (int i = 0; i < 64; i++)
        if (used[i])
            variables += QString("uvec4 reg%1 = uvec4(0u);\n").arg(i);
    body.replace(QString::fromUtf8(clear), variables);
    if (body.contains("registers") || body.contains("readR") || body.contains("readH") || body.contains("write"))
        return source;
    return source.left(from) + body.toUtf8();
}

/* Everything a result depends on besides the sources. */
QByteArray driver()
{
    QByteArray all;
    for (GLenum what : {GL_VENDOR, GL_RENDERER, GL_VERSION, GL_SHADING_LANGUAGE_VERSION}) {
        const auto *s = reinterpret_cast<const char *>(gl().getString(what));
        all += QByteArray(s ? s : "") + '\n';
    }
    return sha(all);
}

QString file_name()
{
    const QByteArray xdg = qgetenv("XDG_CACHE_HOME");
    const QString base = xdg.startsWith('/') ? QFile::decodeName(xdg) : QDir::homePath() + "/.cache";
    return base + "/zrn-xmb/programs.bin";
}

uint32_t number(const QByteArray &a, qsizetype at)
{
    uint32_t n = 0;
    for (int i = 0; i < 4; i++)
        n |= uint32_t(uint8_t(a.at(at + i))) << 8 * i;
    return n;
}

QByteArray bytes(uint32_t n)
{
    QByteArray a;
    for (int i = 0; i < 4; i++)
        a += char(n >> 8 * i & 255);
    return a;
}

}

bool programs::link(unsigned program, const QByteArray &vertex, const QByteArray &original, std::string &log)
{
    const QByteArray fragment = plain_registers(original);
    const QByteArray key = key_of(vertex, fragment);
    if (collecting && !first) {
        std::lock_guard hold(lock);
        for (const auto &w : wanted)
            if (w.key == key)
                return true;
        wanted.push_back({key, vertex, fragment});
        return true;
    }
    first = false;
    if (from_binary(program, key))
        return true;
    if (!build(program, vertex, fragment, log))
        return false;
    keep(program, key);
    return true;
}

void programs::collect(bool on) { collecting = first = on; }

void programs::compile()
{
    for (;;) {
        Source s;
        {
            std::lock_guard hold(lock);
            if (next >= wanted.size())
                return;
            s = wanted[next++];
        }
        const GLuint program = gl().createProgram();
        std::string log; /* a failure comes again, with its text, in the scene */
        link(program, s.vertex, s.fragment, log);
        gl().deleteProgram(program);
    }
}

/* Magic, hash of the rest, driver, then: key, format, length, data. */
bool programs::load()
{
    QFile file(file_name());
    if (!file.open(QIODevice::ReadOnly) || file.size() > (64 << 20))
        return false;
    const QByteArray all = file.readAll();
    const qsizetype head = qsizetype(sizeof MAGIC - 1);
    if (!all.startsWith(MAGIC) || all.size() < head + 2 * SHA)
        return false;
    const QByteArray rest = all.mid(head + SHA);
    if (sha(rest) != all.mid(head, SHA) || rest.left(SHA) != driver())
        return false;
    std::map<QByteArray, Binary> read;
    for (qsizetype at = SHA; at < rest.size();) {
        if (rest.size() - at < SHA + 8)
            return false;
        const QByteArray key = rest.mid(at, SHA);
        const uint32_t format = number(rest, at + SHA), size = number(rest, at + SHA + 4);
        at += SHA + 8;
        if (size > rest.size() - at)
            return false;
        read[key] = {format, rest.mid(at, size)};
        at += size;
    }
    std::lock_guard hold(lock);
    known = std::move(read);
    return !known.empty();
}

void programs::save()
{
    std::lock_guard hold(lock);
    if (!changed)
        return;
    changed = false;
    QByteArray rest = driver();
    for (const auto &[key, b] : known)
        rest += key + bytes(b.format) + bytes(uint32_t(b.data.size())) + b.data;
    const QString name = file_name();
    QDir().mkpath(name.left(name.lastIndexOf('/')));
    QSaveFile file(name); /* takes the place of the old one only when complete */
    if (file.open(QIODevice::WriteOnly)) {
        file.write(MAGIC + sha(rest) + rest);
        file.commit();
    }
}
