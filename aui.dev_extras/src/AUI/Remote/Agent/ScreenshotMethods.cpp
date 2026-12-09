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

#include <AUI/GL/Trace/GlTrace.h>
#include "Methods.h"

#include <algorithm>
#include <atomic>
#include <chrono>

#include "AUI/Image/AImage.h"
#include "AUI/Image/png/PngImageLoader.h"
#include "AUI/Canvas/Trace/CanvasTrace.h"
#include "AUI/IO/AFileInputStream.h"
#include "AUI/IO/AFileOutputStream.h"
#include "AUI/IO/APath.h"
#include "AUI/Platform/ASurface.h"
#include "AUI/Platform/AWindow.h"
#include "AUI/Util/ARaiiHelper.h"
#include "AUI/View/AScrollArea.h"
#include "Marks.h"
#include "RemoteOverlay.h"
#include "ViewJson.h"

namespace aui::remote {

namespace {

APath screenshotsFolder() {
    auto folder = APath::getDefaultPath(APath::TEMP) / "aui-remote";
    folder.makeDirs();
    return folder;
}

APath nextScreenshotPath() {
    static std::atomic<unsigned> counter = 0;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch())
                        .count();
    return screenshotsFolder() / ("screenshot-" + AString::number(static_cast<long long>(ms)) + "-" +
                            AString::number(++counter) + ".png");
}

ARect<int> rectInWindow(const AView& view) {
    return ARect<int>::fromTopLeftPositionAndSize(view.getPositionInWindow(), view.getSize());
}

ARect<int> intersection(const ARect<int>& a, const ARect<int>& b) {
    return { glm::max(a.p1, b.p1), glm::min(a.p2, b.p2) };
}

bool isEmpty(const ARect<int>& r) { return r.p2.x <= r.p1.x || r.p2.y <= r.p1.y; }

/// The part of the view that is on the screen: inside the window and inside the scroll areas around it.
ARect<int> visiblePart(const AWindow& window, const _<AView>& view) {
    auto rect = intersection(rectInWindow(*view), ARect<int>::fromTopLeftPositionAndSize({}, window.getSize()));
    for (auto parent = view->getParent(); parent; parent = parent->getParent()) {
        if (auto area = dynamic_cast<AScrollArea*>(parent)) {
            rect = intersection(rect, rectInWindow(*area));
        }
    }
    return rect;
}

struct Candidate {
    _<AView> view;
    AString role;
    ARect<int> rect;   // logical pixels of the window
};

/// Interactive views that can be seen, in the order of the tree. A view inside a view that is already marked (the label
/// of a button) is left out: its mark would cover the outer one and click the same thing.
AVector<Candidate> interactiveCandidates(const _<AWindow>& window) {
    AVector<Candidate> result;
    view_json::visit(window, [&](const _<AView>& view) {
        if (view->getVisibility() != Visibility::VISIBLE) {
            return false;
        }
        const bool insideMarked = std::any_of(result.begin(), result.end(), [&](const Candidate& marked) {
            for (auto parent = view->getParent(); parent; parent = parent->getParent()) {
                if (parent == marked.view.get()) {
                    return true;
                }
            }
            return false;
        });
        if (insideMarked) {
            return true;
        }
        if (auto role = view_json::interactiveRole(view); !role.empty()) {
            if (auto rect = visiblePart(*window, view); !isEmpty(rect)) {
                result << Candidate { view, std::move(role), rect };
            }
        }
        return true;
    });
    return result;
}

}   // namespace

namespace {
AFuture<AJson> captureFrame(_<AWindow> window, aui::gntrace::CaptureOptions options) {
    const auto capture = [&] {
        try {
            return aui::gntrace::captureFrame(*window, std::move(options));
        } catch (const AException& e) {
            throw RpcException(rpc_code::INTERNAL_ERROR, e.getMessage(),
                               "frame capture works with OpenGL only: ARender, or regfx with GraphicsApi::OPENGL");
        }
    }();
    // the remote control overlay must not appear in the trace; the frame is drawn later, on this thread
    RemoteOverlay::setHidden(*window, true);
    return AFuture<AJson>::create([&](AFuture<AJson>::Resolver resolver) {
        capture.onFinally([window] {
            RemoteOverlay::setHidden(*window, false);
            window->flagRedraw();
        });
        capture.onValue([resolver](const APath& path) { resolver.supplyValue(AJson(AJson::Object { { "path", path } })); });
        capture.onException([resolver](const AException& e) {
            resolver.supplyException(std::make_exception_ptr(RpcException(
                rpc_code::INTERNAL_ERROR, e.getMessage(), "see the log of the application")));
        });
        capture.keepAlive();   // the frame is captured even if the client leaves; the overlay comes back
    });
}

AFuture<AJson> captureCanvas(_<AWindow> window, APath directory) {
    const auto capture = [&] {
        try {
            return aui::canvastrace::captureFrame(*window, std::move(directory));
        } catch (const AException& e) {
            throw RpcException(rpc_code::INTERNAL_ERROR, e.getMessage(), "see the log of the application");
        }
    }();
    RemoteOverlay::setHidden(*window, true);
    return AFuture<AJson>::create([&](AFuture<AJson>::Resolver resolver) {
        capture.onFinally([window] {
            RemoteOverlay::setHidden(*window, false);
            window->flagRedraw();
        });
        capture.onValue([resolver](const APath& path) { resolver.supplyValue(AJson(AJson::Object { { "path", path } })); });
        capture.onException([resolver](const AException& e) {
            resolver.supplyException(std::make_exception_ptr(RpcException(
                rpc_code::INTERNAL_ERROR, e.getMessage(), "see the log of the application")));
        });
        capture.keepAlive();
    });
}
}   // namespace

void registerScreenshotMethods(JsonRpcDispatcher& dispatcher, RefTable& refs) {
    // params: windowId?, path? (the .gntrace folder to create; a new one in the working directory by default),
    //         draws? (save the target after each draw),
    //         frames? (capture that many consecutive frames, each into path/frame-NNN; 1 by default),
    //         canvas? (record ACanvas calls into a .canvastrace folder instead, any renderer)
    // result: { path }
    dispatcher.registerMethod("render.capture", JsonRpcDispatcher::Handler([&refs](const AJson& params) {
        return AThread::main()->async([&refs, params = params] {
            aui::gntrace::CaptureOptions options;
            if (auto path = params.containsOpt("path"); path && path->isString()) {
                options.directory = APath(path->asString());
                if (options.directory.isRelative()) {
                    options.directory = APath::workingDir() / options.directory;
                }
            }
            options.drawSnapshots = params.containsOpt("draws") && params["draws"].asBool();
            if (auto frames = params.containsOpt("frames"); frames && frames->isInt()) {
                options.frames = std::size_t(std::max(frames->asInt(), 1));
            }
            if (params.containsOpt("canvas") && params["canvas"].asBool()) {
                return captureCanvas(windowFromParams(params, refs), std::move(options.directory));
            }
            return captureFrame(windowFromParams(params, refs), std::move(options));
        });
    }));

    // params: windowId?, ref? (crop to the view), padding? (logical pixels around the view, default 0),
    //         crop? ({ x, y, width, height } in logical pixels, instead of ref), scale? (downscale, (0, 1]),
    //         annotate? (numbered boxes over the interactive views, listed in `marks`),
    //         inline? (the PNG in `data` as base64 instead of a file at `path`)
    // result: { path | data, width, height, scale, crop?, marks? }; `scale` is pixels of the saved image per logical pixel
    dispatcher.registerMethod("screenshot", JsonRpcDispatcher::Handler([&refs](const AJson& params) {
        return AThread::main()->async([&refs, params = params] {
            auto window = windowFromParams(params, refs);

            const auto ref = params.containsOpt("ref");
            const auto crop = params.containsOpt("crop");
            if (ref && crop) {
                throw RpcException(rpc_code::INVALID_PARAMS, "ref and crop can't be used together", "pass one of them");
            }
            const float downscale = params.containsOpt("scale") ? params["scale"].asNumber() : 1.f;
            if (!(downscale > 0.f && downscale <= 1.f)) {
                throw RpcException(rpc_code::INVALID_PARAMS, "scale must be in (0, 1]", "0.5 gives half of the size");
            }

            // the remote control overlay must not appear in screenshots: render a clean frame to capture.
            RemoteOverlay::setHidden(*window, true);
            AUI_DEFER {
                RemoteOverlay::setHidden(*window, false);
                window->flagRedraw();
            };
            if (RemoteOverlay::isEnabled(*window)) {
                window->redraw();
            }

            AImage image;
            try {
                image = window->getRenderingContext()->makeScreenshot();
            } catch (const AException& e) {
                throw RpcException(rpc_code::NOT_SUPPORTED, "screenshot failed: " + e.getMessage(),
                                   "the rendering context of this platform can't capture the window");
            }
            if (image.width() == 0 || image.height() == 0) {
                throw RpcException(rpc_code::NOT_SUPPORTED, "the rendering context returned an empty screenshot",
                                   "screenshots are not implemented for this platform");
            }

            AJson result;
            // the screenshot is in device pixels; geometry everywhere else is in logical ones.
            const auto windowSize = glm::max(window->getSize(), glm::ivec2(1));
            auto scale = float(image.width()) / float(windowSize.x);
            const auto deviceScale = scale;

            glm::ivec2 cropOrigin { 0, 0 };   // logical pixels
            if (ref || crop) {
                ARect<int> wanted;
                if (ref) {
                    auto view = refs.resolve(ref->asString());
                    const int padding = params.containsOpt("padding") ? params["padding"].asInt() : 0;
                    wanted = { view->getPositionInWindow() - glm::ivec2(padding),
                               view->getPositionInWindow() + view->getSize() + glm::ivec2(padding) };
                } else {
                    wanted = ARect<int>::fromTopLeftPositionAndSize(
                        { (*crop)["x"].asInt(), (*crop)["y"].asInt() },
                        { (*crop)["width"].asInt(), (*crop)["height"].asInt() });
                }
                const auto area = intersection(wanted, ARect<int>::fromTopLeftPositionAndSize({}, windowSize));
                if (isEmpty(area)) {
                    throw RpcException(rpc_code::INVALID_PARAMS,
                                       ref ? "the view is outside of the window" : "crop is outside of the window",
                                       ref ? "scroll it into view or check view.properties" : "check window.list");
                }
                const auto topLeft = area.p1;
                const auto size = area.p2 - area.p1;
                const glm::uvec2 pixelPosition(glm::vec2(topLeft) * scale);
                glm::uvec2 pixelSize(glm::vec2(size) * scale);
                pixelSize = glm::min(pixelSize, image.size() - pixelPosition);
                image = image.cropped(pixelPosition, pixelSize);
                cropOrigin = topLeft;
                result["crop"] = AJson {
                    { "x", topLeft.x },
                    { "y", topLeft.y },
                    { "width", size.x },
                    { "height", size.y },
                };
            }

            // resizedLinearDownscale reads the next pixel of both axes, so a line of pixels stays as it is
            if (const auto newSize = glm::max(glm::uvec2(glm::vec2(image.size()) * downscale), glm::uvec2(1));
                newSize != image.size() && image.width() > 1 && image.height() > 1) {
                scale *= float(newSize.x) / float(image.width());
                image = image.resizedLinearDownscale(newSize);
            }
            result["scale"] = scale;

            if (params.containsOpt("annotate") && params["annotate"].asBool()) {
                // the refs of the marks are of a new generation, valid right after this call
                refs.newGeneration();
                const auto imageRect = ARect<int>::fromTopLeftPositionAndSize({}, glm::ivec2(image.size()));
                AVector<marks::Mark> drawn;
                aui::impl::JsonArray listed;
                for (auto& candidate : interactiveCandidates(window)) {
                    const ARect<int> pixels {
                        glm::ivec2(glm::floor(glm::vec2(candidate.rect.p1 - cropOrigin) * scale)),
                        glm::ivec2(glm::ceil(glm::vec2(candidate.rect.p2 - cropOrigin) * scale)),
                    };
                    const auto onImage = intersection(pixels, imageRect);
                    if (isEmpty(onImage)) {
                        continue;
                    }
                    const int label = int(drawn.size()) + 1;
                    drawn << marks::Mark { label, onImage };
                    const auto size = candidate.rect.size();
                    listed.push_back(AJson {
                      { "label", label },
                      { "ref", refs.add(candidate.view) },
                      { "role", candidate.role },
                      { "text", view_json::labelOf(candidate.view) },
                      { "rect", AJson { { "x", candidate.rect.p1.x }, { "y", candidate.rect.p1.y },
                                        { "w", size.x }, { "h", size.y } } },
                    });
                }
                // of the same size on a downscaled image: the numbers have to stay readable
                marks::draw(image, drawn, deviceScale * window->getDpiRatio());
                result["marks"] = AJson(std::move(listed));
            }

            const auto path = nextScreenshotPath();
            PngImageLoader::save(AFileOutputStream(path), image);
            if (params.containsOpt("inline") && params["inline"].asBool()) {
                // the client can't read the file system of this machine (a device behind adb, another computer)
                result["data"] = AByteBuffer::fromStream(AFileInputStream(path)).toBase64String();
                path.removeFile();
            } else {
                result["path"] = path.toStdString();
            }
            result["width"] = int(image.width());
            result["height"] = int(image.height());
            return result;
        });
    }));
}

}   // namespace aui::remote
