// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/render/Accumulator.hpp"

#include <QFile>

#include <stdexcept>
#include <string>

namespace awesomecam::render {

namespace {

QShader loadBlitShader(const char* path)
{
    QFile f(QString::fromLatin1(path));
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error(std::string("missing shader ") + path);
    return QShader::fromSerialized(f.readAll());
}

} // namespace

struct Accumulator::Resources {
    QShader vs;
    QShader fs;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiTexture> sceneTexture;
    std::unique_ptr<QRhiTextureRenderTarget> sceneTarget;
    std::unique_ptr<QRhiRenderPassDescriptor> scenePass;
    std::unique_ptr<QRhiTexture> sum;
    std::unique_ptr<QRhiTextureRenderTarget> sumClear; // the first moment of a frame clears the sum
    std::unique_ptr<QRhiRenderPassDescriptor> sumClearPass;
    std::unique_ptr<QRhiTextureRenderTarget> sumKeep;  // the others add to it
    std::unique_ptr<QRhiRenderPassDescriptor> sumKeepPass;
    std::unique_ptr<QRhiShaderResourceBindings> fromScene;
    std::unique_ptr<QRhiShaderResourceBindings> fromSum;
    std::unique_ptr<QRhiGraphicsPipeline> add;
    std::unique_ptr<QRhiGraphicsPipeline> copy;
    QList<quint32> copyFormat;
};

Accumulator::Accumulator(QRhi* rhi, QSize size, QRhiTexture::Format sceneFormat)
    : rhi_(rhi), size_(size), res_(std::make_unique<Resources>())
{
    Resources& r = *res_;
    r.vs = loadBlitShader(":/awesomecam/render/shaders/blit.vert.qsb");
    r.fs = loadBlitShader(":/awesomecam/render/shaders/blit.frag.qsb");
    r.sampler.reset(rhi_->newSampler(QRhiSampler::Nearest, QRhiSampler::Nearest, QRhiSampler::None, QRhiSampler::ClampToEdge,
                                     QRhiSampler::ClampToEdge));
    r.sampler->create();

    r.sceneTexture.reset(rhi_->newTexture(sceneFormat, size, 1, QRhiTexture::RenderTarget));
    if (!r.sceneTexture->create()) throw std::runtime_error("cannot create the motion blur scene");
    r.sceneTarget.reset(rhi_->newTextureRenderTarget({QRhiColorAttachment(r.sceneTexture.get())}));
    r.scenePass.reset(r.sceneTarget->newCompatibleRenderPassDescriptor());
    r.sceneTarget->setRenderPassDescriptor(r.scenePass.get());
    if (!r.sceneTarget->create()) throw std::runtime_error("cannot create the motion blur scene target");

    // Half floats, so adding eight moments loses nothing an 8-bit frame can show.
    r.sum.reset(rhi_->newTexture(QRhiTexture::RGBA16F, size, 1, QRhiTexture::RenderTarget));
    if (!r.sum->create()) throw std::runtime_error("cannot create the motion blur buffer");
    r.sumClear.reset(rhi_->newTextureRenderTarget({QRhiColorAttachment(r.sum.get())}));
    r.sumClearPass.reset(r.sumClear->newCompatibleRenderPassDescriptor());
    r.sumClear->setRenderPassDescriptor(r.sumClearPass.get());
    if (!r.sumClear->create()) throw std::runtime_error("cannot create the motion blur target");
    r.sumKeep.reset(rhi_->newTextureRenderTarget({QRhiColorAttachment(r.sum.get())}, QRhiTextureRenderTarget::PreserveColorContents));
    r.sumKeepPass.reset(r.sumKeep->newCompatibleRenderPassDescriptor());
    r.sumKeep->setRenderPassDescriptor(r.sumKeepPass.get());
    if (!r.sumKeep->create()) throw std::runtime_error("cannot create the motion blur target");

    const auto bindings = [&](QRhiTexture* t) {
        std::unique_ptr<QRhiShaderResourceBindings> srb(rhi_->newShaderResourceBindings());
        srb->setBindings({QRhiShaderResourceBinding::sampledTexture(0, QRhiShaderResourceBinding::FragmentStage, t, r.sampler.get())});
        srb->create();
        return srb;
    };
    r.fromScene = bindings(r.sceneTexture.get());
    r.fromSum = bindings(r.sum.get());

    // sum += scene * weight (the blend constant).
    r.add.reset(rhi_->newGraphicsPipeline());
    r.add->setShaderStages({{QRhiShaderStage::Vertex, r.vs}, {QRhiShaderStage::Fragment, r.fs}});
    QRhiGraphicsPipeline::TargetBlend blend;
    blend.enable = true;
    blend.srcColor = QRhiGraphicsPipeline::ConstantColor;
    blend.dstColor = QRhiGraphicsPipeline::One;
    blend.srcAlpha = QRhiGraphicsPipeline::ConstantAlpha;
    blend.dstAlpha = QRhiGraphicsPipeline::One;
    r.add->setTargetBlends({blend});
    r.add->setShaderResourceBindings(r.fromScene.get());
    r.add->setRenderPassDescriptor(r.sumClearPass.get());
    if (!r.add->create()) throw std::runtime_error("cannot create the motion blur pipeline");
}

Accumulator::~Accumulator() = default;

QRhiTextureRenderTarget* Accumulator::scene() const
{
    return res_->sceneTarget.get();
}

void Accumulator::add(QRhiCommandBuffer* cb, float weight, bool first)
{
    Resources& r = *res_;
    cb->beginPass(first ? r.sumClear.get() : r.sumKeep.get(), QColor(0, 0, 0, 0), {1.0f, 0});
    cb->setGraphicsPipeline(r.add.get());
    cb->setBlendConstants(QColor::fromRgbF(weight, weight, weight, weight));
    cb->setViewport({0, 0, static_cast<float>(size_.width()), static_cast<float>(size_.height())});
    cb->setShaderResources(r.fromScene.get());
    cb->draw(3);
    cb->endPass();
}

void Accumulator::resolve(QRhiCommandBuffer* cb, QRhiRenderTarget* out)
{
    Resources& r = *res_;
    const QList<quint32> format = out->renderPassDescriptor()->serializedFormat();
    if (r.copy == nullptr || format != r.copyFormat) {
        r.copy.reset(rhi_->newGraphicsPipeline());
        r.copy->setShaderStages({{QRhiShaderStage::Vertex, r.vs}, {QRhiShaderStage::Fragment, r.fs}});
        r.copy->setShaderResourceBindings(r.fromSum.get());
        r.copy->setRenderPassDescriptor(out->renderPassDescriptor());
        if (!r.copy->create()) throw std::runtime_error("cannot create the motion blur copy pipeline");
        r.copyFormat = format;
    }
    cb->beginPass(out, QColor(0, 0, 0), {1.0f, 0});
    cb->setGraphicsPipeline(r.copy.get());
    cb->setViewport({0, 0, static_cast<float>(size_.width()), static_cast<float>(size_.height())});
    cb->setShaderResources(r.fromSum.get());
    cb->draw(3);
    cb->endPass();
}

} // namespace awesomecam::render
