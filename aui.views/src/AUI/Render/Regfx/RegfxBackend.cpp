/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2025 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */


#include "RegfxBackend.h"

#include <AUI/Platform/AFontManager.h>
#include <AUI/Render/FontAtlas.hpp>
#include <AUI/Logging/ALogger.h>

static constexpr auto LOG_TAG = "RegfxBackend";

class RegfxBackend::OffscreenPass : public IOffscreenRenderPass {
public:
    OffscreenPass(RegfxBackend& backend, _<RegfxTexture> target)
      : target(std::move(target)), canvas(backend, backend.runtime()), renderer(canvas, backend), backend(backend) {
        this->target->makeRenderTarget();
        canvas.begin(this->target->renderTarget());
    }

    ARenderContext context() override {
        return {
            .canvas = canvas,
            .backend = backend,
            .render = renderer,
            .clipRect = ARect<float>::fromTopLeftPositionAndSize({ 0, 0 }, target->getSize()),
        };
    }

    _<RegfxTexture> target;
    RegfxCanvas canvas;
    AUIRenderer renderer;
    RegfxBackend& backend;
};

RegfxBackend::RegfxBackend(_<RegfxRuntime> runtime)
  : mRuntime(std::move(runtime)), mFontCache(AFontManager::inst().createCache(this)) {}

RegfxBackend::~RegfxBackend() = default;

_<ITexture> RegfxBackend::createTexture(glm::u32vec2 size, APixelFormat format, TextureFilter filter) {
    return _new<RegfxTexture>(mRuntime, size, format, filter);
}

_<IRenderer::IMultiStringCanvas> RegfxBackend::newMultiStringCanvas(const AFontStyle& style) {
    auto s = style;
    // regfx has no per-channel (LCD) coverage output: the grayscale atlas is used
    if (s.fontRendering == FontRendering::SUBPIXEL) {
        s.fontRendering = FontRendering::ANTIALIASING;
    }
    auto entryData = aui::getFontEntryData(s, mFontCache);
    return _new<aui::MultiStringCanvas>(*this, entryData, s);
}

_<IRenderer::IPrerenderedString> RegfxBackend::prerenderString(
    glm::vec2 position, const AString& text, const AFontStyle& fs) {
    if (text.empty()) return nullptr;
    auto c = newMultiStringCanvas(fs);
    c->addString(position, text);
    return c->finalize();
}

AImage RegfxBackend::readback(const _<ITexture>& texture) {
    if (auto t = std::dynamic_pointer_cast<RegfxTexture>(texture)) {
        encodeOffscreenAndSubmit();
        return t->readback();
    }
    return {};
}

void RegfxBackend::encodeOffscreenAndSubmit() {
    if (mPending.empty()) {
        return;
    }
    auto cmd = mRuntime->device().createCommandBuffer();
    cmd->begin();
    encodeOffscreen(*cmd);
    cmd->end();
    mRuntime->submit(*cmd);
    mRuntime->endFrame();
}

_unique<IOffscreenRenderPass> RegfxBackend::beginOffscreen(const _<ITexture>& renderTarget) {
    auto target = std::dynamic_pointer_cast<RegfxTexture>(renderTarget);
    if (!target) {
        throw AException("RegfxBackend::beginOffscreen: not a regfx texture");
    }
    return std::make_unique<OffscreenPass>(*this, std::move(target));
}

void RegfxBackend::endOffscreen(_unique<IOffscreenRenderPass> pass) {
    auto* p = dynamic_cast<OffscreenPass*>(pass.get());
    if (!p) {
        return;
    }
    pass.release();
    mPending.emplace_back(p);
}

void RegfxBackend::encodeOffscreen(regfx::CommandBuffer& commandBuffer) {
    for (auto& pass : mPending) {
        pass->canvas.encode(commandBuffer);
    }
    mPending.clear();
}
