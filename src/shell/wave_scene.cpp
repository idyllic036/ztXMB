#include "wave_scene.h"
#include "OriginalScene.h"
#include "wave_programs.h"
#include <QFile>
#include <cstdio>
#include <memory>
#include <thread>

namespace {

class Target : QOpenGLFunctions_4_3_Core {
public:
    Target() { if (!initializeOpenGLFunctions()) throw std::runtime_error("OpenGL 4.2 is required"); }
    GLuint framebuffer = 0, texture = 0;
    void resize(QSize size)
    {
        if (size == size_)
            return;
        if (!texture) {
            glGenTextures(1, &texture);
            glGenFramebuffers(1, &framebuffer);
        }
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        /* The passes write light, not opacity, into alpha. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("no target for the wave");
        size_ = size;
    }
private:
    QSize size_;
};

/* Never destroyed: at exit the driver is gone before they would be, and the
 * calls to delete what they own would end in unloaded code. */
auto &scene = *new std::unique_ptr<OriginalScene>;
auto &target = *new std::unique_ptr<Target>;
double shownMonth, shownHour;

void fail(const std::exception &e)
{
    std::fprintf(stderr, "wave: %s; drawing the simple one\n", e.what());
    scene.reset();
}

std::array<uint8_t, 4> bytes(const float c[3])
{
    std::array<uint8_t, 4> out{0, 0, 0, 255};
    for (int i = 0; i < 3; i++)
        out[i] = uint8_t(std::lround(std::clamp(c[i], 0.0f, 1.0f) * 255));
    return out;
}

}

bool wave_scene_init(const char *dir, double month, double hour)
{
    try {
        const QString data = QFile::decodeName(dir);
        target = std::make_unique<Target>();
        scene = std::make_unique<OriginalScene>(data + "/shaders", data + "/reference", data + "/cpu", QString(),
                                                "clock", month, hour);
        shownMonth = month;
        shownHour = hour;
        programs::save();
        return true;
    } catch (const std::exception &e) {
        fail(e);
        return false;
    }
}

bool wave_scene_compiled(void) { return programs::load(); }

void wave_scene_compile(const char *dir, double month, double hour, int n, bool (*use)(int), void (*drop)(int))
{
    /* A scene that is thrown away tells which programs there are. */
    if (use(0)) {
        try {
            const QString data = QFile::decodeName(dir);
            programs::collect(true);
            OriginalScene once(data + "/shaders", data + "/reference", data + "/cpu", QString(), "clock", month, hour);
        } catch (const std::exception &) {
            /* The real one will fail as well, and say why. */
        }
        programs::collect(false);
    }
    std::vector<std::thread> others;
    for (int i = 1; i < n; i++)
        others.emplace_back([=] {
            if (use(i))
                programs::compile();
            drop(i);
        });
    programs::compile();
    drop(0);
    for (auto &t : others)
        t.join();
}

unsigned wave_scene_draw(int w, int h, double dt, const SceneLook *look)
{
    if (!scene)
        return 0;
    try {
        std::vector<PresetLayer> layers;
        for (const auto &l : look->layer)
            if (l.preset && l.weight > 0)
                layers.push_back({l.preset, std::min(l.weight, 1.0f)});
        if (setPresetLayers(std::move(layers)))
            scene->remix();
        /* A minute, or a day of a month, cannot be seen as a step. */
        if (std::abs(look->hour - shownHour) >= 1.0 / 60 || look->month != shownMonth) {
            scene->setTime(look->month, look->hour);
            shownMonth = look->month;
            shownHour = look->hour;
        }
        scene->setColour(look->own_colour ? std::optional(bytes(look->colour)) : std::nullopt);
        scene->setParticleHeightFactor(look->small_screen);
        const QSize size(w, h);
        target->resize(size);
        scene->advance(dt, size);
        scene->render(target->framebuffer, size);
        return target->texture;
    } catch (const std::exception &e) {
        fail(e);
        return 0;
    }
}
