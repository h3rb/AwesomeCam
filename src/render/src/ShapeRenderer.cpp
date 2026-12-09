// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/render/ShapeRenderer.hpp"

#include "awesomecam/render/Models.hpp"

#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QImage>
#include <QMatrix4x4>
#include <QPainter>
#include <rhi/qrhi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace awesomecam::render {

// The scissor for `clip` (output pixels, top-left origin), or the whole output when it is empty. QRhi
// scissors count from the bottom left.
inline QRhiScissor scissorFor(QRect clip, QSize output)
{
    if (clip.isEmpty()) return QRhiScissor(0, 0, output.width(), output.height());
    return QRhiScissor(clip.x(), output.height() - clip.y() - clip.height(), clip.width(), clip.height());
}

namespace {

using plugins::Shape;
using plugins::ShapeKind;

QShader loadShader(const char* path)
{
    QFile f(QString::fromLatin1(path));
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error(std::string("missing shader ") + path);
    return QShader::fromSerialized(f.readAll());
}

struct Instance {
    float geom[4];   // centre, half size
    float fill[4];   // premultiplied
    float stroke[4]; // premultiplied
    float params[4]; // kind, radius, stroke width, rotation
    float tri01[4];
    float tri2[4];
};
static_assert(sizeof(Instance) == 96);

struct Uniforms {
    float mvp[16];
    float info[4];
};
static_assert(sizeof(Uniforms) == 80);

constexpr std::array<float, 8> kCorners = {-1, -1, 1, -1, -1, 1, 1, 1};
constexpr std::array<float, 8> kUnit = {0, 0, 1, 0, 0, 1, 1, 1};
constexpr int kTextPad = 2;
constexpr int kEvictAfterFrames = 180;

void premultiplied(const plugins::Color& c, float opacity, float out[4])
{
    const float a = c.a * opacity;
    out[0] = c.r * a;
    out[1] = c.g * a;
    out[2] = c.b * a;
    out[3] = a;
}

// Text is rasterised at sizes on a 1.25x ladder and scaled to the exact size, so an animated size does
// not lay out text on every frame.
float sizeStep(float px)
{
    const float step = std::round(std::log(std::max(px, 4.0f)) / std::log(1.25f));
    return std::pow(1.25f, step);
}

// A text shape's font: a family name as it is, or a .ttf / .otf file loaded once and named by its family.
// Empty when the file cannot be loaded (the default font is used).
QString fontFamily(const std::string& font)
{
    const QString name = QString::fromStdString(font);
    const QString low = name.toLower();
    if (!low.endsWith(QLatin1String(".ttf")) && !low.endsWith(QLatin1String(".otf"))) return name;
    static std::mutex lock;
    static std::map<std::string, QString> loaded;
    const std::lock_guard g(lock);
    if (const auto it = loaded.find(font); it != loaded.end()) return it->second;
    QString family;
    const int id = QFontDatabase::addApplicationFont(name);
    if (id >= 0) {
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        if (!families.isEmpty()) family = families.front();
    }
    loaded.emplace(font, family);
    return family;
}

// A model is drawn at most this many pixels across; it is scaled up past that.
constexpr int kMaxModelPixels = 1024;

} // namespace

struct ShapeRenderer::Impl {
    QRhi* rhi;
    QShader shapeVs, shapeFs, textVs, textFs;
    std::unique_ptr<QRhiBuffer> corners, unit, instances, canvasUbuf;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiTexture> dummy;
    std::unique_ptr<QRhiShaderResourceBindings> shapeSrb, textLayoutSrb;
    std::unique_ptr<QRhiBuffer> textLayoutUbuf;
    std::unique_ptr<QRhiGraphicsPipeline> shapePipeline, textPipeline;
    QList<quint32> passFormat;
    bool staticUploaded = false;
    std::vector<Instance> instanceData;

    struct TextEntry {
        std::unique_ptr<QRhiTexture> texture;
        QSize pixels;
        float rasterPx = 0;
        float ascent = 0;
        float width = 0;
        std::uint64_t lastUsed = 0;
        bool model = false; // a model's picture, not text
    };
    std::unordered_map<std::string, TextEntry> textCache;

    struct TextSlot {
        std::unique_ptr<QRhiBuffer> ubuf;
        std::unique_ptr<QRhiShaderResourceBindings> srb;
        QRhiTexture* bound = nullptr;
    };
    std::vector<std::unique_ptr<TextSlot>> textSlots;

    struct Batch {
        bool text = false;
        int first = 0; // shapes: first instance; text: slot index
        int count = 0;
    };
    std::vector<Batch> batches;
    std::uint64_t frame = 0;

    explicit Impl(QRhi* r) : rhi(r)
    {
        shapeVs = loadShader(":/awesomecam/render/shaders/shape.vert.qsb");
        shapeFs = loadShader(":/awesomecam/render/shaders/shape.frag.qsb");
        textVs = loadShader(":/awesomecam/render/shaders/text.vert.qsb");
        textFs = loadShader(":/awesomecam/render/shaders/text.frag.qsb");
        corners.reset(rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, sizeof(kCorners)));
        corners->create();
        unit.reset(rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, sizeof(kUnit)));
        unit->create();
        canvasUbuf.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(Uniforms)));
        canvasUbuf->create();
        sampler.reset(rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None, QRhiSampler::ClampToEdge,
                                      QRhiSampler::ClampToEdge));
        sampler->create();
        dummy.reset(rhi->newTexture(QRhiTexture::RGBA8, QSize(1, 1)));
        dummy->create();
        const auto both = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
        shapeSrb.reset(rhi->newShaderResourceBindings());
        shapeSrb->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, both, canvasUbuf.get())});
        shapeSrb->create();
        textLayoutUbuf.reset(rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(Uniforms)));
        textLayoutUbuf->create();
        textLayoutSrb.reset(rhi->newShaderResourceBindings());
        textLayoutSrb->setBindings({
            QRhiShaderResourceBinding::uniformBuffer(0, both, textLayoutUbuf.get()),
            QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, dummy.get(), sampler.get()),
        });
        textLayoutSrb->create();
    }

    static QRhiGraphicsPipeline::TargetBlend premultipliedBlend()
    {
        QRhiGraphicsPipeline::TargetBlend b;
        b.enable = true;
        b.srcColor = QRhiGraphicsPipeline::One;
        b.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;
        b.srcAlpha = QRhiGraphicsPipeline::One;
        b.dstAlpha = QRhiGraphicsPipeline::OneMinusSrcAlpha;
        return b;
    }

    void ensurePipelines(QRhiRenderTarget* target)
    {
        QRhiRenderPassDescriptor* rp = target->renderPassDescriptor();
        const QList<quint32> format = rp->serializedFormat();
        if (shapePipeline != nullptr && format == passFormat) return;

        shapePipeline.reset(rhi->newGraphicsPipeline());
        shapePipeline->setShaderStages({{QRhiShaderStage::Vertex, shapeVs}, {QRhiShaderStage::Fragment, shapeFs}});
        QRhiVertexInputLayout input;
        input.setBindings({QRhiVertexInputBinding(2 * sizeof(float)),
                           QRhiVertexInputBinding(sizeof(Instance), QRhiVertexInputBinding::PerInstance)});
        input.setAttributes({
            {0, 0, QRhiVertexInputAttribute::Float2, 0},
            {1, 1, QRhiVertexInputAttribute::Float4, 0},
            {1, 2, QRhiVertexInputAttribute::Float4, 16},
            {1, 3, QRhiVertexInputAttribute::Float4, 32},
            {1, 4, QRhiVertexInputAttribute::Float4, 48},
            {1, 5, QRhiVertexInputAttribute::Float4, 64},
            {1, 6, QRhiVertexInputAttribute::Float4, 80},
        });
        shapePipeline->setVertexInputLayout(input);
        shapePipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
        shapePipeline->setFlags(QRhiGraphicsPipeline::UsesScissor);
        shapePipeline->setTargetBlends({premultipliedBlend()});
        shapePipeline->setShaderResourceBindings(shapeSrb.get());
        shapePipeline->setRenderPassDescriptor(rp);
        shapePipeline->setSampleCount(target->sampleCount());
        if (!shapePipeline->create()) throw std::runtime_error("cannot create the shape pipeline");

        textPipeline.reset(rhi->newGraphicsPipeline());
        textPipeline->setShaderStages({{QRhiShaderStage::Vertex, textVs}, {QRhiShaderStage::Fragment, textFs}});
        QRhiVertexInputLayout textInput;
        textInput.setBindings({QRhiVertexInputBinding(2 * sizeof(float))});
        textInput.setAttributes({{0, 0, QRhiVertexInputAttribute::Float2, 0}});
        textPipeline->setVertexInputLayout(textInput);
        textPipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
        textPipeline->setFlags(QRhiGraphicsPipeline::UsesScissor);
        textPipeline->setTargetBlends({premultipliedBlend()});
        textPipeline->setShaderResourceBindings(textLayoutSrb.get());
        textPipeline->setRenderPassDescriptor(rp);
        textPipeline->setSampleCount(target->sampleCount());
        if (!textPipeline->create()) throw std::runtime_error("cannot create the text pipeline");
        passFormat = format;
    }

    TextEntry& text(QRhiResourceUpdateBatch* updates, const Shape& s, float outputPx, std::uint64_t& rasterized)
    {
        const float raster = sizeStep(outputPx);
        const auto& c = s.fill;
        std::string key = s.text;
        key += '\x1f';
        key += std::to_string(static_cast<int>(raster * 100)) + (s.bold ? "b" : "r") + s.font;
        key += std::to_string(static_cast<int>(c.r * 255)) + "," + std::to_string(static_cast<int>(c.g * 255)) + "," +
               std::to_string(static_cast<int>(c.b * 255)) + "," + std::to_string(static_cast<int>(c.a * 255));
        auto [it, inserted] = textCache.try_emplace(key);
        TextEntry& e = it->second;
        e.lastUsed = frame;
        if (!inserted) return e;

        QFont font;
        if (!s.font.empty()) {
            if (const QString family = fontFamily(s.font); !family.isEmpty()) font.setFamily(family);
        }
        font.setPixelSize(std::max(1, static_cast<int>(std::lround(raster))));
        font.setBold(s.bold);
        const QFontMetricsF fm(font);
        const QString str = QString::fromUtf8(s.text.data(), static_cast<qsizetype>(s.text.size()));
        e.width = static_cast<float>(fm.horizontalAdvance(str));
        e.ascent = static_cast<float>(fm.ascent());
        e.rasterPx = raster;
        e.pixels = QSize(std::max(1, static_cast<int>(std::ceil(e.width)) + 2 * kTextPad),
                         std::max(1, static_cast<int>(std::ceil(fm.height())) + 2 * kTextPad));
        QImage img(e.pixels, QImage::Format_RGBA8888_Premultiplied);
        img.fill(Qt::transparent);
        {
            QPainter p(&img);
            p.setRenderHint(QPainter::TextAntialiasing);
            p.setFont(font);
            p.setPen(QColor::fromRgbF(c.r, c.g, c.b, c.a));
            p.drawText(QPointF(kTextPad, kTextPad + e.ascent), str);
        }
        e.texture.reset(rhi->newTexture(QRhiTexture::RGBA8, e.pixels));
        if (!e.texture->create()) throw std::runtime_error("cannot create a text texture");
        updates->uploadTexture(e.texture.get(), img);
        ++rasterized;
        return e;
    }

    // An image shape's picture, read once at about the size it is drawn; null when it cannot be read.
    TextEntry* image(QRhiResourceUpdateBatch* updates, const Shape& s, float outputW, float outputH, std::uint64_t& rasterized)
    {
        const int w = std::clamp(static_cast<int>(std::lround(outputW)), 1, 4096), h = std::clamp(static_cast<int>(std::lround(outputH)), 1, 4096);
        // On a ladder of sizes, so a growing picture is not read again every frame.
        const float step = sizeStep(static_cast<float>(std::max(w, h)));
        const std::string key = "image" + s.model + '' + std::to_string(std::lround(step));
        auto [it, inserted] = textCache.try_emplace(key);
        TextEntry& e = it->second;
        e.lastUsed = frame;
        if (!inserted) return e.texture ? &e : nullptr;
        QImage img(QString::fromStdString(s.model));
        if (img.isNull()) return nullptr;
        const float k = step / static_cast<float>(std::max(img.width(), img.height()));
        if (k < 1) img = img.scaled(std::max(1, static_cast<int>(static_cast<float>(img.width()) * k)), std::max(1, static_cast<int>(static_cast<float>(img.height()) * k)),
                                    Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        img = img.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        e.pixels = img.size();
        e.rasterPx = step;
        e.texture.reset(rhi->newTexture(QRhiTexture::RGBA8, e.pixels));
        if (!e.texture->create()) throw std::runtime_error("cannot create an image texture");
        updates->uploadTexture(e.texture.get(), img);
        ++rasterized;
        return &e;
    }

    // A model shape's picture: drawn for this frame (models turn, so a picture is rarely drawn twice), or null
    // when the file cannot be read. Kept in textCache under a key of its own; one not drawn this frame goes.
    TextEntry* model(QRhiResourceUpdateBatch* updates, const Shape& s, float outputPx, std::uint64_t& rasterized)
    {
        const int px = std::clamp(static_cast<int>(std::lround(outputPx)), 8, kMaxModelPixels);
        const auto& c = s.fill;
        const std::string key = "\x1emodel\x1f" + s.model + '\x1f' + std::to_string(px) + ',' + std::to_string(std::lround(s.rotation * 4)) + ',' +
                                std::to_string(std::lround(s.tilt * 4)) + ',' + std::to_string(static_cast<int>(c.r * 255)) + ',' +
                                std::to_string(static_cast<int>(c.g * 255)) + ',' + std::to_string(static_cast<int>(c.b * 255));
        auto [it, inserted] = textCache.try_emplace(key);
        TextEntry& e = it->second;
        e.lastUsed = frame;
        e.model = true;
        if (!inserted) return e.texture ? &e : nullptr;
        const std::shared_ptr<const Mesh> mesh = cachedMesh(s.model);
        if (mesh == nullptr) return nullptr;
        const QImage img = drawMesh(*mesh, px, s.rotation, s.tilt, QColor::fromRgbF(c.r, c.g, c.b));
        e.pixels = img.size();
        e.rasterPx = static_cast<float>(px);
        e.texture.reset(rhi->newTexture(QRhiTexture::RGBA8, e.pixels));
        if (!e.texture->create()) throw std::runtime_error("cannot create a model texture");
        updates->uploadTexture(e.texture.get(), img);
        ++rasterized;
        return &e;
    }
};

ShapeRenderer::ShapeRenderer(QRhi* rhi) : d_(std::make_unique<Impl>(rhi)) {}
ShapeRenderer::~ShapeRenderer() = default;

void ShapeRenderer::prepare(QRhiResourceUpdateBatch* updates, QRhiRenderTarget* target, std::span<const plugins::Shape> shapes,
                            QRectF canvas)
{
    Impl& d = *d_;
    d.ensurePipelines(target);
    ++d.frame;
    if (!d.staticUploaded) {
        updates->uploadStaticBuffer(d.corners.get(), kCorners.data());
        updates->uploadStaticBuffer(d.unit.get(), kUnit.data());
        d.staticUploaded = true;
    }

    const QSize out = target->pixelSize();
    const float k = static_cast<float>(canvas.width() / 1920.0); // output pixels per canvas pixel
    QMatrix4x4 proj = d.rhi->clipSpaceCorrMatrix();
    proj.ortho(0, static_cast<float>(out.width()), static_cast<float>(out.height()), 0, -1, 1);
    QMatrix4x4 toCanvas = proj;
    toCanvas.translate(static_cast<float>(canvas.x()), static_cast<float>(canvas.y()));
    toCanvas.scale(k, k);
    Uniforms u{};
    std::memcpy(u.mvp, toCanvas.constData(), sizeof(u.mvp));
    u.info[0] = k > 0 ? 1.0f / k : 1.0f;
    updates->updateDynamicBuffer(d.canvasUbuf.get(), 0, sizeof(Uniforms), &u);

    d.instanceData.clear();
    d.batches.clear();
    int textCount = 0;
    for (const Shape& s : shapes) {
        if (s.opacity <= 0) continue;
        if (s.kind == ShapeKind::Text || s.kind == ShapeKind::Model || s.kind == ShapeKind::Image) {
            const bool model = s.kind == ShapeKind::Model;
            const bool picture = s.kind == ShapeKind::Image;
            if (model || picture ? s.model.empty() : (s.text.empty() || s.fill.a <= 0)) continue;
            if (picture && (s.w <= 0 || s.h <= 0)) continue;
            Impl::TextEntry* entry = picture ? d.image(updates, s, s.w * k, s.h * k, textRasterized_)
                                   : model   ? d.model(updates, s, s.size * k, textRasterized_)
                                             : &d.text(updates, s, s.size * k, textRasterized_);
            if (entry == nullptr) continue;
            Impl::TextEntry& e = *entry;
            if (static_cast<std::size_t>(textCount) >= d.textSlots.size()) {
                auto slot = std::make_unique<Impl::TextSlot>();
                slot->ubuf.reset(d.rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(Uniforms)));
                slot->ubuf->create();
                d.textSlots.push_back(std::move(slot));
            }
            Impl::TextSlot& slot = *d.textSlots[static_cast<std::size_t>(textCount)];
            if (slot.bound != e.texture.get()) {
                slot.srb.reset(d.rhi->newShaderResourceBindings());
                slot.srb->setBindings({
                    QRhiShaderResourceBinding::uniformBuffer(
                        0, QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage, slot.ubuf.get()),
                    QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, e.texture.get(),
                                                              d.sampler.get()),
                });
                slot.srb->create();
                slot.bound = e.texture.get();
            }
            // Canvas units per texture pixel: the texture was laid out at rasterPx output pixels.
            const float f = (k > 0 ? s.size * k / e.rasterPx : 1.0f) / (k > 0 ? k : 1.0f);
            const float w = picture ? s.w : static_cast<float>(e.pixels.width()) * f;
            const float h = picture ? s.h : static_cast<float>(e.pixels.height()) * f;
            const float textW = e.width * f;
            // A model is centred on x, y and fills size across.
            const float left = picture ? s.x : model ? s.x - s.size / 2 : s.x - (s.align < 0 ? 0.0f : s.align == 0 ? textW / 2 : textW) - kTextPad * f;
            const float top = picture ? s.y : model ? s.y - s.size / 2 : s.y - (kTextPad + e.ascent) * f;
            QMatrix4x4 m = toCanvas;
            m.translate(left, top);
            m.scale(w, h);
            Uniforms tu{};
            std::memcpy(tu.mvp, m.constData(), sizeof(tu.mvp));
            tu.info[0] = s.opacity;
            updates->updateDynamicBuffer(slot.ubuf.get(), 0, sizeof(Uniforms), &tu);
            d.batches.push_back({true, textCount, 1});
            ++textCount;
            continue;
        }

        Instance in{};
        float kind = 0;
        float cx = 0, cy = 0, hx = 0, hy = 0, rot = 0;
        switch (s.kind) {
        case ShapeKind::Rect:
        case ShapeKind::Ellipse:
            kind = s.kind == ShapeKind::Rect ? 0.0f : 1.0f;
            cx = s.x + s.w / 2;
            cy = s.y + s.h / 2;
            hx = std::abs(s.w) / 2;
            hy = std::abs(s.h) / 2;
            rot = s.rotation * 3.14159265f / 180.0f;
            premultiplied(s.fill, s.opacity, in.fill);
            premultiplied(s.stroke, s.opacity, in.stroke);
            break;
        case ShapeKind::Line: {
            kind = 2;
            const float dx = s.x2 - s.x, dy = s.y2 - s.y;
            const float r = std::max(s.strokeWidth, 0.5f) / 2;
            cx = (s.x + s.x2) / 2;
            cy = (s.y + s.y2) / 2;
            hx = std::hypot(dx, dy) / 2 + r;
            hy = r;
            rot = std::atan2(dy, dx);
            // A line is drawn in its stroke colour, or its fill if it has no stroke.
            premultiplied(s.stroke.a > 0 ? s.stroke : s.fill, s.opacity, in.fill);
            break;
        }
        case ShapeKind::Triangle: {
            kind = 3;
            const float minX = std::min({s.x, s.x2, s.x3}), maxX = std::max({s.x, s.x2, s.x3});
            const float minY = std::min({s.y, s.y2, s.y3}), maxY = std::max({s.y, s.y2, s.y3});
            cx = (minX + maxX) / 2;
            cy = (minY + maxY) / 2;
            hx = (maxX - minX) / 2;
            hy = (maxY - minY) / 2;
            in.tri01[0] = s.x - cx;
            in.tri01[1] = s.y - cy;
            in.tri01[2] = s.x2 - cx;
            in.tri01[3] = s.y2 - cy;
            in.tri2[0] = s.x3 - cx;
            in.tri2[1] = s.y3 - cy;
            premultiplied(s.fill, s.opacity, in.fill);
            premultiplied(s.stroke, s.opacity, in.stroke);
            break;
        }
        default:
            continue;
        }
        in.geom[0] = cx;
        in.geom[1] = cy;
        in.geom[2] = hx;
        in.geom[3] = hy;
        in.params[0] = kind;
        in.params[1] = s.radius;
        in.params[2] = s.kind == ShapeKind::Line ? 0.0f : s.strokeWidth;
        in.params[3] = rot;
        if (d.batches.empty() || d.batches.back().text) {
            d.batches.push_back({false, static_cast<int>(d.instanceData.size()), 0});
        }
        ++d.batches.back().count;
        d.instanceData.push_back(in);
    }

    if (!d.instanceData.empty()) {
        const auto bytes = static_cast<quint32>(d.instanceData.size() * sizeof(Instance));
        if (d.instances == nullptr || d.instances->size() < bytes) {
            d.instances.reset(d.rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, std::max<quint32>(bytes * 2, 64 * sizeof(Instance))));
            if (!d.instances->create()) throw std::runtime_error("cannot create the shape instance buffer");
        }
        updates->updateDynamicBuffer(d.instances.get(), 0, bytes, d.instanceData.data());
    }

    // Drop text nobody has drawn for a while (an animation's in-between sizes, edited captions).
    for (auto it = d.textCache.begin(); it != d.textCache.end();) {
        if (d.frame - it->second.lastUsed > (it->second.model ? 1u : static_cast<unsigned>(kEvictAfterFrames))) {
            for (auto& slot : d.textSlots) {
                if (slot->bound == it->second.texture.get()) slot->bound = nullptr; // rebinds next time
            }
            it = d.textCache.erase(it);
        } else {
            ++it;
        }
    }
}

void ShapeRenderer::draw(QRhiCommandBuffer* cb, QSize outputPixels)
{
    Impl& d = *d_;
    lastDrawCalls_ = 0;
    if (d.shapePipeline == nullptr || d.batches.empty()) return;
    const QRhiViewport viewport(0, 0, static_cast<float>(outputPixels.width()), static_cast<float>(outputPixels.height()));
    bool shapeBound = false, textBound = false;
    for (const Impl::Batch& b : d.batches) {
        if (!b.text) {
            if (!shapeBound) {
                cb->setGraphicsPipeline(d.shapePipeline.get());
                cb->setViewport(viewport);
                cb->setScissor(scissorFor(clip_, outputPixels));
                cb->setShaderResources(d.shapeSrb.get());
                shapeBound = true;
                textBound = false;
            }
            const QRhiCommandBuffer::VertexInput inputs[2] = {
                {d.corners.get(), 0},
                {d.instances.get(), static_cast<quint32>(static_cast<std::size_t>(b.first) * sizeof(Instance))}};
            cb->setVertexInput(0, 2, inputs);
            cb->draw(4, static_cast<quint32>(b.count));
        } else {
            if (!textBound) {
                cb->setGraphicsPipeline(d.textPipeline.get());
                cb->setViewport(viewport);
                cb->setScissor(scissorFor(clip_, outputPixels));
                textBound = true;
                shapeBound = false;
            }
            Impl::TextSlot& slot = *d.textSlots[static_cast<std::size_t>(b.first)];
            if (slot.srb == nullptr || slot.bound == nullptr) continue;
            cb->setShaderResources(slot.srb.get());
            const QRhiCommandBuffer::VertexInput input(d.unit.get(), 0);
            cb->setVertexInput(0, 1, &input);
            cb->draw(4);
        }
        ++lastDrawCalls_;
    }
}

} // namespace awesomecam::render
