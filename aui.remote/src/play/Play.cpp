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

#include "Play.h"

#include <iostream>

#if AUI_REMOTE_PLAYER
#include <AUI/Canvas/Trace/CanvasTrace.h>
#include <AUI/IO/AFileOutputStream.h>
#include <AUI/Image/png/PngImageLoader.h>
#include <AUI/Platform/ARenderingContextOptions.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Thread/AThread.h>
#include <AUI/Util/UIBuildingHelpers.h>

#include "cli/ImageCompare.h"

using namespace declarative;
using namespace ass;
#endif

namespace aui_remote::play {

static constexpr auto USAGE =
    "aui-remote play <folder.canvastrace> [--renderer arender|regfx] [--api opengl|opengles|vulkan|d3d12|metal|software]\n"
    "                [--screenshot out.png]\n"
    "Draws a frame recorded by `aui-remote cli capture --canvas`. With --screenshot, saves what it drew, compares it\n"
    "with the frame of the application and exits.\n";

#if AUI_REMOTE_PLAYER
namespace {

struct Options {
    APath trace;
    AOptional<APath> screenshot;
    AOptional<ARenderingContextOptions::Renderer> renderer;
    ARenderingContextOptions::GraphicsApi api = ARenderingContextOptions::GraphicsApi::AUTO;
};

Options parse(const AStringVector& args) {
    using Api = ARenderingContextOptions::GraphicsApi;
    Options result;
    for (size_t i = 2; i < args.size(); ++i) {
        const auto& arg = args[i];
        const auto value = [&]() -> const AString& {
            if (i + 1 >= args.size()) {
                throw AException("{} needs a value"_format(arg));
            }
            return args[++i];
        };
        if (arg == "--screenshot") {
            result.screenshot = APath(value());
        } else if (arg == "--renderer") {
            const auto& name = value();
            if (name != "arender" && name != "regfx") {
                throw AException("unknown renderer " + name);
            }
            result.renderer = name == "regfx" ? ARenderingContextOptions::Renderer::REGFX
                                              : ARenderingContextOptions::Renderer::ARENDER;
        } else if (arg == "--api") {
            static const std::pair<const char*, Api> APIS[] = {
                { "opengl", Api::OPENGL }, { "opengles", Api::OPENGL_ES }, { "vulkan", Api::VULKAN },
                { "d3d12", Api::D3D12 },   { "metal", Api::METAL },        { "software", Api::SOFTWARE },
            };
            const auto& name = value();
            const auto it = std::find_if(std::begin(APIS), std::end(APIS), [&](auto& a) { return name == a.first; });
            if (it == std::end(APIS)) {
                throw AException("unknown graphics API " + name);
            }
            result.api = it->second;
        } else if (result.trace.empty() && !arg.startsWith("--")) {
            result.trace = APath(arg);
        } else {
            throw AException("unexpected argument " + arg);
        }
    }
    if (result.trace.empty()) {
        throw AException("no folder to play");
    }
    if (result.api != Api::AUTO && !result.renderer) {
        throw AException("--api needs --renderer");
    }
    return result;
}

void saveAndCompare(AWindow& window, const aui::canvastrace::Trace& trace, const Options& options) {
    const auto image = window.getRenderingContext()->makeScreenshot();
    if (image.width() == 0) {
        std::cerr << "this renderer can't take screenshots\n";
        return;
    }
    {
        AFileOutputStream stream(*options.screenshot);
        PngImageLoader::save(stream, image);
    }
    std::cout << "captured with: " << trace.capturedWith() << "\nplayed with:   "
              << window.getRenderingContext()->rendererName() << "\nsaved:         " << *options.screenshot << "\n";
    if (const auto path = options.trace / "reference.png"; path.isRegularFileExists()) {
        if (const auto reference = AImage::fromFile(path)) {
            // anti-aliasing differs between renderers: small differences don't count
            const auto diff = cli::compareImages(image, *reference, 32);
            if (diff.sizeMismatch) {
                std::cout << "difference:    sizes differ, " << image.width() << "x" << image.height() << " and "
                          << reference->width() << "x" << reference->height() << "\n";
            } else {
                std::cout << "difference:    {:.3f}% of pixels differ from the application's\n"_format(diff.percent());
            }
        }
    }
}

int run(const Options& options) {
    if (options.renderer) {
        ARenderingContextOptions::selectRendering(*options.renderer, options.api);
    }
    const auto trace = aui::canvastrace::Trace::load(options.trace);
    const auto size = trace->size();
    auto window = _new<AWindow>("{} - {}"_format(options.trace.filename(), trace->capturedWith()),
                                AMetric(float(size.x), AMetric::T_PX), AMetric(float(size.y), AMetric::T_PX));
    window->setContents(Stacked {
      aui::canvastrace::Trace::view(trace) AUI_OVERRIDE_STYLE { Expanding(), Margin { 0 } },
    });
    // the frame is drawn from the corner of the window
    window->setCustomStyle({ Padding { 0 } });
    window->show();

    if (options.screenshot) {
        AObject::connect(window->postRender, *window, [window = window.get(), trace, options, frame = 0]() mutable {
            // the first frames may come before the window has its size
            if (++frame < 3) {
                AThread::current()->enqueue([window] { window->flagRedraw(); });
                return;
            }
            if (frame > 3) {
                return;
            }
            AThread::current()->enqueue([window, trace, options] {
                try {
                    saveAndCompare(*window, *trace, options);
                } catch (const AException& e) {
                    std::cerr << "screenshot failed: " << e.getMessage() << "\n";
                }
                window->close();
            });
        });
    }
    return 0;
}

}   // namespace
#endif

AOptional<int> tryRun(const AStringVector& args) {
    if (args.size() < 2 || args[1] != "play") {
        return std::nullopt;
    }
#if AUI_REMOTE_PLAYER
    try {
        return run(parse(args));
    } catch (const AException& e) {
        std::cerr << e.getMessage() << "\n" << USAGE;
        return 1;
    }
#else
    std::cerr << "this aui-remote is built without aui.dev_extras, which has the player\n";
    return 1;
#endif
}

}   // namespace aui_remote::play
