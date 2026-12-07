// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/render/Effects.hpp"

#include "camawesome/core/Filters.hpp"
#include "camawesome/render/ShapeRenderer.hpp"

#include <QFile>
#include <rhi/qrhi.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
#include <tuple>

namespace camawesome::render {

namespace {

// The shader's kinds (filter.frag).
enum Kind {
    COPY = 0, GRAY = 1, SEPIA = 2, INVERT = 3, HUE = 4, ADJUST = 5, CURVES = 6, FILL = 7, VIGNETTE = 8, CHROMATIC = 9,
    CHANNELS = 10, SHAKE = 11, WAVE = 12, FUNHOUSE = 13, BLUR1D = 14, RADIALBLUR = 15, DIRBLUR = 16, BOKEH = 17,
    TILTSHIFT = 18, THRESHOLD = 19, ADDGLOW = 20, CRT = 21, VHS = 22, CONSOLE = 23, GLITCH = 24, ARTIFACTS = 25, TOON = 26,
    EDGES = 27, HALFTONE = 28, DISPLACE = 29, FLARE = 30, FILM = 31, BEZEL = 32, RAIN = 33, CHROMAKEY = 34, GRAIN = 35,
    // particles.frag
    DOTS = 100, SMOKE = 101, FOG = 102, DATA = 103, BLOCKS = 104,
};
// DOTS shapes.
enum Shape { SOFT = 0, DISC = 1, STREAK = 2, FLAKE = 3, SPARK = 4, RING = 5, CONFETTI = 6, FIREFLY = 7, STAR = 8 };

constexpr double kPi = 3.14159265358979;

QShader loadShader(const char* path)
{
    QFile f(QString::fromLatin1(path));
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error(std::string("missing shader ") + path);
    return QShader::fromSerialized(f.readAll());
}

struct PassUniforms {
    float info[4];  // kind, time, mix, seed
    float size[4];  // width, height, 1/width, 1/height
    float frame[4]; // x, y, w, h (0..1)
    float flags[4]; // y up in NDC, y up in framebuffers, unit, 0
    float p[24];
};
static_assert(sizeof(PassUniforms) == 160);

// A smooth wobble from -1 to 1: a few sines at unrelated rates.
double wobble(double t, double seed)
{
    return 0.5 * std::sin(t * 1.0 + seed) + 0.3 * std::sin(t * 2.31 + seed * 1.7) + 0.2 * std::sin(t * 4.73 + seed * 2.9);
}

} // namespace

std::vector<FilterPass> filterPasses(const core::Json& filter, double seconds, double unit, double aspect)
{
    (void)aspect;
    std::vector<FilterPass> out;
    const std::string type = filter.value("type", std::string());
    const core::FilterType* t = core::findFilterType(type);
    if (t == nullptr) return out;
    const auto v = [&](const char* name) {
        for (const auto& p : t->params)
            if (std::strcmp(p.name, name) == 0) return static_cast<float>(core::filterValue(filter, p));
        return 0.0f;
    };
    const auto rgb = [&](const char* name) {
        for (const auto& p : t->params)
            if (std::strcmp(p.name, name) == 0) return core::filterColor(core::filterColorValue(filter, p));
        return std::array<float, 3>{0, 0, 0};
    };
    const auto u = static_cast<float>(unit);
    const auto secs = static_cast<float>(seconds);
    const auto one = [&](int kind, std::initializer_list<float> values) {
        FilterPass p;
        p.kind = kind;
        std::size_t i = 0;
        for (float x : values) p.p[i++] = x;
        out.push_back(p);
        return &out.back();
    };
    const auto withColor = [&](FilterPass* p, std::size_t at, std::array<float, 3> c) {
        p->p[at] = c[0];
        p->p[at + 1] = c[1];
        p->p[at + 2] = c[2];
    };

    if (type == "grayscale") one(GRAY, {v("amount")});
    else if (type == "sepia") one(SEPIA, {v("amount")});
    else if (type == "invert") one(INVERT, {v("threshold")});
    else if (type == "hue") one(HUE, {v("degrees") + v("speed") * secs});
    else if (type == "adjust") one(ADJUST, {v("brightness"), v("contrast"), v("saturation"), v("gamma")});
    else if (type == "curves") one(CURVES, {v("shadows"), v("midtones"), v("highlights"), v("red"), v("green"), v("blue")});
    else if (type == "fill") {
        const auto c = rgb("color");
        one(FILL, {c[0], c[1], c[2], v("opacity"), v("blend")});
    } else if (type == "crt") one(CRT, {v("scanlines"), v("curvature"), v("mask"), v("vignette"), v("flicker")});
    else if (type == "vhs") one(VHS, {v("wobble"), v("noise"), v("bleed"), v("tracking"), v("fade")});
    else if (type == "console") one(CONSOLE, {v("pixel") * u, v("levels"), v("dither"), v("palette")});
    else if (type == "film") one(FILM, {v("grain"), v("scratches"), v("jitter"), v("flicker"), v("sprockets")});
    else if (type == "grain") one(GRAIN, {v("amount"), v("size") * u, v("colour")});
    else if (type == "glitch") one(GLITCH, {v("amount"), v("block"), v("speed"), v("split")});
    else if (type == "artifacts") one(ARTIFACTS, {v("amount"), v("block") * u, v("speed")});
    else if (type == "chromatic") one(CHROMATIC, {v("amount"), v("edges")});
    else if (type == "channels") one(CHANNELS, {v("redX"), v("redY"), v("greenX"), v("greenY"), v("blueX"), v("blueY")});
    else if (type == "shake") {
        const double amp = v("amount") * 0.03;
        const double s = seconds * v("speed");
        const double rot = v("rotation");
        one(SHAKE, {static_cast<float>(amp * wobble(s, 0.0)), static_cast<float>(amp * wobble(s * 1.13, 4.0)),
                    static_cast<float>(rot * 0.04 * wobble(s * 0.9, 8.0)), static_cast<float>(1.0 + amp * 2.2 + rot * 0.04)});
    } else if (type == "wave")
        one(WAVE, {v("mode"), v("amplitude"), v("frequency"), static_cast<float>(v("speed") * seconds * 2 * kPi), v("x"), v("y")});
    else if (type == "funhouse") one(FUNHOUSE, {v("mode"), v("amount"), v("x"), v("y"), v("radius")});
    else if (type == "displace") one(DISPLACE, {v("amount"), v("scale"), v("speed") * secs});
    else if (type == "rain") one(RAIN, {v("amount"), v("size"), v("speed"), v("blur")});
    else if (type == "blur") {
        const float r = v("radius") * u;
        if (r < 0.5f) one(COPY, {});
        else {
            one(BLUR1D, {1, 0, r});
            one(BLUR1D, {0, 1, r});
        }
    } else if (type == "radialblur") one(RADIALBLUR, {v("mode"), v("amount"), v("x"), v("y")});
    else if (type == "motionblur") {
        const double a = v("angle") * kPi / 180.0;
        const double len = v("length") * unit;
        one(DIRBLUR, {static_cast<float>(len * std::cos(a)), static_cast<float>(len * std::sin(a))});
    } else if (type == "bokeh") one(BOKEH, {v("radius") * u, v("highlights")});
    else if (type == "dof") one(TILTSHIFT, {v("focus"), v("band"), v("radius") * u, static_cast<float>(v("angle") * kPi / 180.0)});
    else if (type == "glow") {
        const float r = v("radius") * u;
        one(THRESHOLD, {v("threshold"), v("warmth")});
        one(BLUR1D, {1, 0, r});
        one(BLUR1D, {0, 1, r});
        one(ADDGLOW, {v("strength")});
    } else if (type == "flare") {
        const auto c = rgb("color");
        auto* p = one(FLARE, {v("mode"), v("x"), v("y"), v("strength")});
        withColor(p, 4, c);
        p->p[8] = v("speed") * secs;
    } else if (type == "vignette") one(VIGNETTE, {v("shape"), v("size"), v("softness"), v("darkness"), v("blur")});
    else if (type == "toon") one(TOON, {v("levels"), v("edges"), v("threshold")});
    else if (type == "edges") {
        auto* p = one(EDGES, {v("strength"), v("mode")});
        withColor(p, 4, rgb("color"));
    } else if (type == "halftone") one(HALFTONE, {v("mode"), v("size") * u, static_cast<float>(v("angle") * kPi / 180.0), v("colour")});
    else if (type == "bezel") {
        auto* p = one(BEZEL, {v("style"), v("thickness")});
        withColor(p, 4, rgb("color"));
    } else if (type == "chromakey") {
        const auto c = rgb("color");
        const float cb = -0.1146f * c[0] - 0.3854f * c[1] + 0.5f * c[2];
        const float cr = 0.5f * c[0] - 0.4542f * c[1] - 0.0458f * c[2];
        one(CHROMAKEY, {cb, cr, v("tolerance") * 1.2f, v("softness") * 0.6f, v("spill")});
    }
    else {
        // Particles.
        static const std::map<std::string, int> shapes = {{"dust", SOFT},       {"bokehorbs", DISC}, {"rainfall", STREAK},
                                                          {"snowfall", FLAKE},  {"sparks", SPARK},   {"ash", FLAKE},
                                                          {"confetti", CONFETTI}, {"bubbles", RING}, {"fireflies", FIREFLY},
                                                          {"starfield", STAR}};
        const auto rad = [&](const char* n) { return static_cast<float>(v(n) * kPi / 180.0); };
        if (const auto s = shapes.find(type); s != shapes.end()) {
            const auto c = rgb("color");
            // A seed from the settings, so two clouds of the same kind do not line up.
            const float seed = std::fmod(v("size") * 7.31f + v("speed") * 0.013f + v("amount") * 3.7f, 50.0f);
            FilterPass* p = one(DOTS, {v("amount"), v("size"), v("speed"), rad("direction"), v("wander"), v("depth"),
                                       static_cast<float>(s->second), v("layers") + 1, c[0], c[1], c[2], v("opacity"), v("variety"),
                                       v("twinkle"), v("spin"), seed, v("blend")});
            (void)p;
        } else if (type == "smoke" || type == "fog") {
            const auto c = rgb("color");
            one(type == "smoke" ? SMOKE : FOG, {v("amount"), v("scale"), v("speed"), rad("direction"), v("height"), v("detail"), 0, 0,
                                                 c[0], c[1], c[2], v("opacity"), 0, 0, 0, 0, v("blend")});
        } else if (type == "datastream") {
            const auto c = rgb("color");
            one(DATA, {v("amount"), v("size"), v("speed"), v("trail"), v("head"), 0, 0, 0, c[0], c[1], c[2], v("opacity"), 0, 0, 0, 0, v("blend")});
        } else if (type == "glitchblocks") {
            const auto c = rgb("color");
            one(BLOCKS, {v("amount"), v("size"), v("speed"), 0, v("variety"), 0, 0, 0, c[0], c[1], c[2], v("opacity"), 0, 0, 0, 0, v("blend")});
        }
    }
    if (!out.empty()) out.back().lastOfFilter = true;
    return out;
}

FilterScope filterScopeOf(const std::string& name)
{
    if (name == "above") return FilterScope::Above;
    if (name == "layer") return FilterScope::Layer;
    if (name == "frame") return FilterScope::Frame;
    return FilterScope::Below;
}

std::vector<FilterStep> filterStepsAt(std::span<const FilterClip> clips, std::span<const std::string> trackKinds, std::int64_t t)
{
    std::vector<FilterStep> out;
    for (const FilterClip& c : clips) {
        if (t < c.startNs || t >= c.startNs + c.durationNs || !c.params.is_object()) continue;
        FilterStep s;
        s.scope = filterScopeOf(c.params.value("scope", std::string("below")));
        s.track = c.track;
        if (s.scope == FilterScope::Layer) {
            for (int i = std::min(c.track - 1, static_cast<int>(trackKinds.size()) - 1); i >= 0; --i) {
                if (trackKinds[static_cast<std::size_t>(i)] == "video") {
                    s.target = i;
                    break;
                }
            }
            if (s.target < 0) continue;
        }
        s.seconds = static_cast<double>(t - c.startNs) / 1e9;
        const double fade = c.params.value("fade", 0.0);
        if (fade > 0) {
            const double left = static_cast<double>(c.startNs + c.durationNs - t) / 1e9;
            s.strength = std::clamp(std::min(s.seconds, left) / fade, 0.0, 1.0);
        }
        for (const auto& f : c.params.value("filters", core::Json::array())) {
            try {
                s.filters.push_back(core::normalizeFilter(f));
            } catch (const std::exception&) {
                // A filter this build does not know (a newer project): left out.
            }
        }
        if (!s.filters.empty()) out.push_back(std::move(s));
    }
    std::stable_sort(out.begin(), out.end(), [](const FilterStep& a, const FilterStep& b) { return a.track < b.track; });
    return out;
}

struct Effects::Resources {
    QRhi* rhi = nullptr;
    QShader vs;
    QShader fs;
    QShader particles;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiTexture> dummy;
    std::unique_ptr<QRhiBuffer> layoutUbuf;
    std::unique_ptr<QRhiShaderResourceBindings> layoutSrb;
    QSize size;
    struct Tex {
        std::unique_ptr<QRhiTexture> texture;
        std::unique_ptr<QRhiTextureRenderTarget> clear;
        std::unique_ptr<QRhiRenderPassDescriptor> clearPass;
        std::unique_ptr<QRhiTextureRenderTarget> keep;
        std::unique_ptr<QRhiRenderPassDescriptor> keepPass;
        bool busy = false;
    };
    std::vector<std::unique_ptr<Tex>> pool;
    std::vector<std::unique_ptr<QRhiBuffer>> ubufs;
    std::size_t ubufsUsed = 0;
    std::map<std::tuple<QRhiBuffer*, QRhiTexture*, QRhiTexture*>, std::unique_ptr<QRhiShaderResourceBindings>> srbs;
    std::map<std::tuple<QList<quint32>, bool, bool>, std::unique_ptr<QRhiGraphicsPipeline>> pipelines;

    Tex* make()
    {
        auto t = std::make_unique<Tex>();
        t->texture.reset(rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget));
        if (!t->texture->create()) throw std::runtime_error("cannot create a filter texture");
        t->clear.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(t->texture.get())}));
        t->clearPass.reset(t->clear->newCompatibleRenderPassDescriptor());
        t->clear->setRenderPassDescriptor(t->clearPass.get());
        if (!t->clear->create()) throw std::runtime_error("cannot create a filter target");
        t->keep.reset(rhi->newTextureRenderTarget({QRhiColorAttachment(t->texture.get())}, QRhiTextureRenderTarget::PreserveColorContents));
        t->keepPass.reset(t->keep->newCompatibleRenderPassDescriptor());
        t->keep->setRenderPassDescriptor(t->keepPass.get());
        if (!t->keep->create()) throw std::runtime_error("cannot create a filter target");
        pool.push_back(std::move(t));
        return pool.back().get();
    }

    void resize(QSize s)
    {
        if (s == size) return;
        srbs.clear();
        pool.clear();
        size = s;
        make(); // the first one is also what renderers are prepared against
    }

    Tex* take()
    {
        for (auto& t : pool) {
            if (!t->busy) {
                t->busy = true;
                return t.get();
            }
        }
        Tex* t = make();
        t->busy = true;
        return t;
    }

    QRhiBuffer* nextUbuf()
    {
        if (ubufsUsed == ubufs.size()) {
            std::unique_ptr<QRhiBuffer> b(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(PassUniforms)));
            if (!b->create()) throw std::runtime_error("cannot create a filter uniform buffer");
            ubufs.push_back(std::move(b));
        }
        return ubufs[ubufsUsed++].get();
    }

    QRhiShaderResourceBindings* srbFor(QRhiBuffer* ub, QRhiTexture* src, QRhiTexture* aux)
    {
        auto& slot = srbs[{ub, src, aux}];
        if (!slot) {
            slot.reset(rhi->newShaderResourceBindings());
            slot->setBindings({
                QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage, ub),
                QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, src, sampler.get()),
                QRhiShaderResourceBinding::sampledTexture(2, QRhiShaderResourceBinding::FragmentStage, aux, sampler.get()),
            });
            if (!slot->create()) throw std::runtime_error("cannot create filter bindings");
        }
        return slot.get();
    }

    QRhiGraphicsPipeline* pipeline(QRhiRenderTarget* target, bool blend, bool particle)
    {
        QRhiRenderPassDescriptor* rp = target->renderPassDescriptor();
        auto& slot = pipelines[{rp->serializedFormat(), blend, particle}];
        if (!slot) {
            slot.reset(rhi->newGraphicsPipeline());
            slot->setShaderStages({{QRhiShaderStage::Vertex, vs}, {QRhiShaderStage::Fragment, particle ? particles : fs}});
            slot->setVertexInputLayout({});
            slot->setTopology(QRhiGraphicsPipeline::Triangles);
            if (blend) {
                QRhiGraphicsPipeline::TargetBlend b;
                b.enable = true;
                b.srcColor = QRhiGraphicsPipeline::One;
                b.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;
                b.srcAlpha = QRhiGraphicsPipeline::One;
                b.dstAlpha = QRhiGraphicsPipeline::OneMinusSrcAlpha;
                slot->setTargetBlends({b});
            }
            slot->setShaderResourceBindings(layoutSrb.get());
            slot->setRenderPassDescriptor(rp);
            slot->setSampleCount(target->sampleCount());
            if (!slot->create()) throw std::runtime_error("cannot create the filter pipeline");
        }
        return slot.get();
    }
};

Effects::Effects(QRhi* rhi) : res_(std::make_unique<Resources>())
{
    Resources& r = *res_;
    r.rhi = rhi;
    r.vs = loadShader(":/camawesome/render/shaders/filter.vert.qsb");
    r.fs = loadShader(":/camawesome/render/shaders/filter.frag.qsb");
    r.particles = loadShader(":/camawesome/render/shaders/particles.frag.qsb");
    r.sampler.reset(rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
    r.sampler->create();
    r.dummy.reset(rhi->newTexture(QRhiTexture::RGBA8, QSize(1, 1)));
    r.dummy->create();
    r.layoutUbuf.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(PassUniforms)));
    r.layoutUbuf->create();
    r.layoutSrb.reset(rhi->newShaderResourceBindings());
    r.layoutSrb->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage, r.layoutUbuf.get()),
        QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, r.dummy.get(), r.sampler.get()),
        QRhiShaderResourceBinding::sampledTexture(2, QRhiShaderResourceBinding::FragmentStage, r.dummy.get(), r.sampler.get()),
    });
    r.layoutSrb->create();
}

Effects::~Effects() = default;

QRhiRenderTarget* Effects::sceneTarget(QSize size)
{
    res_->resize(size);
    return res_->pool.front()->keep.get();
}

void Effects::render(QRhiCommandBuffer* cb, QRhiResourceUpdateBatch* updates, const SceneParts& parts, std::span<const FilterStep> steps,
                     QRhiRenderTarget* out)
{
    Resources& r = *res_;
    QRhi* rhi = r.rhi;
    r.resize(out->pixelSize());
    for (auto& t : r.pool) t->busy = false;
    r.ubufsUsed = 0;
    using Tex = Resources::Tex;
    const QSize size = r.size;

    QRhiResourceUpdateBatch* pending = updates;
    Tex* open = nullptr;
    const auto endPass = [&] {
        if (open != nullptr) cb->endPass();
        open = nullptr;
    };
    const auto batch = [&] {
        QRhiResourceUpdateBatch* b = pending;
        pending = nullptr;
        return b;
    };
    // Starts drawing onto `t`: cleared to `color`, or keeping what it holds (one pass for consecutive draws).
    const auto drawOn = [&](Tex* t, bool clear, QColor color) {
        if (open == t && !clear) return;
        endPass();
        cb->beginPass(clear ? static_cast<QRhiRenderTarget*>(t->clear.get()) : t->keep.get(), color, {1.0f, 0}, batch());
        open = t;
    };

    PassUniforms base{};
    base.size[0] = static_cast<float>(size.width());
    base.size[1] = static_cast<float>(size.height());
    base.size[2] = 1.0f / static_cast<float>(std::max(1, size.width()));
    base.size[3] = 1.0f / static_cast<float>(std::max(1, size.height()));
    QRectF frame = parts.frame.isEmpty() ? QRectF(0, 0, size.width(), size.height()) : parts.frame;
    base.frame[0] = static_cast<float>(frame.x() / size.width());
    base.frame[1] = static_cast<float>(frame.y() / size.height());
    base.frame[2] = static_cast<float>(frame.width() / size.width());
    base.frame[3] = static_cast<float>(frame.height() / size.height());
    base.flags[0] = rhi->isYUpInNDC() ? 1.0f : 0.0f;
    base.flags[1] = rhi->isYUpInFramebuffer() ? 1.0f : 0.0f;
    base.flags[2] = static_cast<float>(parts.unit);
    const double aspect = frame.width() / std::max(1.0, frame.height());

    // One pass of the filter shader from `from` (and `input`) into `to` (cleared), or blended over what `to`
    // holds; or into the final target.
    const auto pass = [&](QRhiRenderTarget* target, bool clear, bool blend, Tex* from, Tex* input, const FilterPass& fp, float time,
                          float mix) {
        PassUniforms u = base;
        u.info[0] = static_cast<float>(fp.kind);
        u.info[1] = time;
        u.info[2] = mix;
        std::memcpy(u.p, fp.p.data(), sizeof(u.p));
        QRhiBuffer* ub = r.nextUbuf();
        QRhiResourceUpdateBatch* b = batch();
        if (b == nullptr) b = rhi->nextResourceUpdateBatch();
        b->updateDynamicBuffer(ub, 0, sizeof(PassUniforms), &u);
        endPass();
        cb->beginPass(target, clear ? QColor(0, 0, 0, 0) : parts.clear, {1.0f, 0}, b);
        cb->setGraphicsPipeline(r.pipeline(target, blend, fp.kind >= DOTS));
        cb->setViewport(QRhiViewport(0, 0, static_cast<float>(target->pixelSize().width()), static_cast<float>(target->pixelSize().height())));
        cb->setShaderResources(r.srbFor(ub, from->texture.get(), input->texture.get()));
        cb->draw(3);
        cb->endPass();
    };
    // Runs a step's filters over `x`, which then holds the result.
    const auto applyStep = [&](Tex*& x, const FilterStep& step) {
        for (const core::Json& f : step.filters) {
            const auto passes = filterPasses(f, step.seconds, parts.unit, aspect);
            if (passes.empty()) continue;
            const float mix = static_cast<float>(std::clamp(f.value("mix", 1.0) * step.strength, 0.0, 1.0));
            Tex* input = x;
            Tex* prev = x;
            for (const FilterPass& fp : passes) {
                Tex* to = r.take();
                pass(to->clear.get(), true, false, prev, input, fp, static_cast<float>(step.seconds), fp.lastOfFilter ? mix : 1.0f);
                if (prev != input) prev->busy = false;
                prev = to;
            }
            input->busy = false;
            x = prev;
        }
    };
    const auto composite = [&](Tex* from, Tex* onto) {
        FilterPass copy;
        pass(onto->keep.get(), false, true, from, from, copy, 0, 1);
        from->busy = false;
    };

    // Filters on one video track.
    std::map<int, std::vector<const FilterStep*>> layerSteps;
    std::vector<const FilterStep*> structure; // below and above, by track
    std::vector<const FilterStep*> frameSteps;
    for (const FilterStep& s : steps) {
        if (s.scope == FilterScope::Layer) layerSteps[s.target].push_back(&s);
        else if (s.scope == FilterScope::Frame) frameSteps.push_back(&s);
        else structure.push_back(&s);
    }

    struct Level {
        Tex* tex;
        const FilterStep* step;
    };
    std::vector<Level> levels;
    Tex* root = r.take();
    drawOn(root, true, parts.clear);
    if (parts.background != nullptr) parts.background->draw(cb, size);
    levels.push_back({root, nullptr});

    std::size_t next = 0;
    bool shapesDrawn = parts.shapes == nullptr;
    // Draws everything on tracks before `track`, back to front, onto the top level.
    const auto drawBefore = [&](long long track) {
        for (;;) {
            const long long layerTrack = next < parts.layers.size() ? parts.layers[next].track : LLONG_MAX;
            const long long shapeTrack = shapesDrawn ? LLONG_MAX : parts.shapesTrack;
            if (std::min(layerTrack, shapeTrack) >= track) return;
            if (layerTrack <= shapeTrack) {
                std::size_t end = next;
                while (end < parts.layers.size() && parts.layers[end].track == layerTrack) ++end;
                const auto own = layerSteps.find(static_cast<int>(layerTrack));
                if (own != layerSteps.end()) {
                    Tex* t = r.take();
                    drawOn(t, true, QColor(0, 0, 0, 0));
                    parts.compositor->draw(cb, size, next, end - next);
                    endPass();
                    for (const FilterStep* s : own->second) applyStep(t, *s);
                    composite(t, levels.back().tex);
                } else {
                    drawOn(levels.back().tex, false, parts.clear);
                    parts.compositor->draw(cb, size, next, end - next);
                }
                next = end;
            } else {
                drawOn(levels.back().tex, false, parts.clear);
                parts.shapes->draw(cb, size);
                shapesDrawn = true;
            }
        }
    };
    for (const FilterStep* s : structure) {
        drawBefore(s->track);
        if (s->scope == FilterScope::Below) {
            endPass();
            applyStep(levels.back().tex, *s);
        } else {
            Tex* t = r.take();
            drawOn(t, true, QColor(0, 0, 0, 0));
            levels.push_back({t, s});
        }
    }
    drawBefore(LLONG_MAX);
    endPass();
    while (levels.size() > 1) {
        Level top = levels.back();
        levels.pop_back();
        applyStep(top.tex, *top.step);
        composite(top.tex, levels.back().tex);
    }
    if (parts.captions != nullptr) {
        drawOn(levels.front().tex, false, parts.clear);
        parts.captions->draw(cb, size);
        endPass();
    }
    for (const FilterStep* s : frameSteps) applyStep(levels.front().tex, *s);

    FilterPass copy;
    pass(out, false, false, levels.front().tex, levels.front().tex, copy, 0, 1);
    if (pending != nullptr) pending->release();
}

} // namespace camawesome::render
