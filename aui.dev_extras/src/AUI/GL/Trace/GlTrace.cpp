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

#include "GlTrace.h"
#include <algorithm>
#include <chrono>
#include <ranges>
#include <fmt/chrono.h>
#include <fmt/format.h>
#include <AUI/GL/IOpenGLObserver.h>
#include <AUI/Image/png/PngImageLoader.h>
#include <AUI/IO/AFileOutputStream.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Platform/AWindow.h>
#include <AUI/Util/ABuiltinFiles.h>
#include <AUI/Util/kAUI.h>
#include "GlTraceHooks.gen.h"
#include "GlTraceState.h"

static const ALogCategory LOG_TAG { "gntrace" };

using namespace aui::gntrace;
using namespace aui::gntrace::detail;

namespace {
/// a capture of one or several consecutive frames
struct Sequence {
    CaptureOptions options;
    AFuture<APath>::Resolver resolver;
    std::weak_ptr<AObject> window;
    std::size_t frame = 0;

    [[nodiscard]]
    APath frameDirectory() const {
        return options.frames > 1 ? options.directory / "frame-{:03}"_format(frame) : options.directory;
    }
};
std::unique_ptr<Capture> gCapture;
/// the sequence waiting for its next frame
AOptional<Sequence> gPending;
/// the sequence of the frame being captured
AOptional<Sequence> gSequence;

AString indent() {
    return AString(gCapture->frameIndent * 4, ' ');
}
}   // namespace

detail::Knowledge& detail::knowledge() {
    static Knowledge k;
    return k;
}

detail::Capture* detail::capture() {
    return gCapture.get();
}

// hooks ----------------------------------------------------------------------------------------------------------------

namespace {
bool alwaysInstalled(const HookEntry& entry) {
    // the trace gets annotations and labels even if the driver has no KHR_debug
    return AStringView(entry.name) == "glPushDebugGroup" || AStringView(entry.name) == "glPopDebugGroup" ||
           AStringView(entry.name) == "glObjectLabel";
}

void install(const HookEntry& entry) {
    if (*entry.glad == entry.hook) {
        return;
    }
    if (*entry.glad == nullptr && !alwaysInstalled(entry)) {
        return;   // the code checks the pointers to know what the driver supports
    }
    *entry.real = *entry.glad;
    *entry.glad = entry.hook;
}

/// the hooks that live with the context: shader sources and labels, which the frame may use long after they are set
void installPermanentHooks() {
    for (std::size_t i = 0; i < HOOKS_COUNT; ++i) {
        if (HOOKS[i].permanent) {
            install(HOOKS[i]);
        }
    }
}
}   // namespace

void detail::installCaptureHooks() {
    for (std::size_t i = 0; i < HOOKS_COUNT; ++i) {
        install(HOOKS[i]);
    }
}

void detail::uninstallCaptureHooks() {
    for (std::size_t i = 0; i < HOOKS_COUNT; ++i) {
        const auto& entry = HOOKS[i];
        if (!entry.permanent && *entry.glad == entry.hook) {
            *entry.glad = *entry.real;
        }
    }
}

// readbacks ------------------------------------------------------------------------------------------------------------

void detail::writePng(const APath& path, const void* pixels, glm::uvec2 size, int channels) {
    static constexpr APixelFormat FORMATS[] = { APixelFormat::R8_UNORM, APixelFormat::R8G8_UNORM,
                                                APixelFormat::R8G8B8_UNORM, APixelFormat::R8G8B8A8_UNORM };
    AImageView image(AByteBufferView(reinterpret_cast<const char*>(pixels), std::size_t(size.x) * size.y * channels),
                     size, FORMATS[channels - 1]);
    AFileOutputStream stream(path);
    PngImageLoader::save(stream, image);
}

glm::uvec2 detail::drawTargetSize() {
    GLint framebuffer = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
    if (framebuffer == 0) {
        return gCapture->framebufferSize;
    }
    GLint type = GL_NONE, object = 0, level = 0;
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                          GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &object);
    GLint width = 0, height = 0;
    if (type == GL_RENDERBUFFER) {
        GLint prev = 0;
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &prev);
        glBindRenderbuffer(GL_RENDERBUFFER, object);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &width);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &height);
        glBindRenderbuffer(GL_RENDERBUFFER, prev);
    } else if (type == GL_TEXTURE) {
        glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                              GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL, &level);
        const auto target = textureTarget(GLuint(object));
        if (target != GL_TEXTURE_2D && target != GL_TEXTURE_2D_ARRAY) {
            return {};
        }
        GLint prev = 0;
        glGetIntegerv(target == GL_TEXTURE_2D ? GL_TEXTURE_BINDING_2D : GL_TEXTURE_BINDING_2D_ARRAY, &prev);
        glBindTexture(target, object);
        glGetTexLevelParameteriv(target, level, GL_TEXTURE_WIDTH, &width);
        glGetTexLevelParameteriv(target, level, GL_TEXTURE_HEIGHT, &height);
        glBindTexture(target, prev);
    }
    return { width, height };
}

std::vector<std::uint8_t> detail::readDrawTarget(glm::uvec2 size) {
    GLint draw = 0, read = 0, readBuffer = 0, packAlignment = 4, packRowLength = 0, packBuffer = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_PACK_ALIGNMENT, &packAlignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &packRowLength);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, draw);
    glGetIntegerv(GL_READ_BUFFER, &readBuffer);
    glReadBuffer(draw == 0 ? GL_BACK : GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    const auto row = std::size_t(size.x) * 4;
    std::vector<std::uint8_t> pixels(row * size.y);
    glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    glReadBuffer(readBuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glPixelStorei(GL_PACK_ALIGNMENT, packAlignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, packRowLength);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, packBuffer);

    // GL's first row is the bottom one
    for (std::size_t y = 0; y < size.y / 2; ++y) {
        std::swap_ranges(pixels.begin() + y * row, pixels.begin() + (y + 1) * row,
                         pixels.begin() + (size.y - 1 - y) * row);
    }
    return pixels;
}

void aui::gntrace::afterDraw() {
    auto c = capture();
    OverheadScope overhead;
    const auto draw = c->draws++;
    if (!c->timeline.empty()) {
        c->timeline.back().draw = draw;
    }
    InternalScope internal;
    const auto size = drawTargetSize();
    c->functions.insert("checkpoint");
    c->frame += "{}checkpoint({}, {}, {});\n"_format(indent(), draw, size.x, size.y);
    if (c->options.drawSnapshots && size.x > 0 && size.y > 0) {
        try {
            auto pixels = readDrawTarget(size);
            (c->options.directory / "draws").makeDirs();
            writePng(c->options.directory / "draws" / "{:04}.png"_format(draw), pixels.data(), size, 4);
        } catch (const AException& e) {
            failCapture("write a snapshot of a draw", e);
        }
    }
}

// capture --------------------------------------------------------------------------------------------------------------

namespace {
bool gEnabled = false;
}

AFuture<APath> aui::gntrace::captureFrame(AWindow& window, CaptureOptions options) {
    if (!gEnabled) {
        throw AException("gntrace: not enabled; call aui::gntrace::enable()");
    }
    // only OpenGL frames reach gntrace (ARender / OpenGL, regfx / OpenGL, regfx / OpenGL ES)
    if (const auto& context = window.getRenderingContext();
        !context || !context->rendererName().contains("OpenGL")) {
        throw AException("gntrace: captures OpenGL only; the window renders with {}"_format(
            context ? context->rendererName() : AString("nothing")));
    }
    if (options.directory.empty()) {
        const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        options.directory = APath::workingDir() / "{:%Y-%m-%d_%H-%M-%S}.gntrace"_format(now);
    }
    if (gPending || gSequence) {
        throw AException("gntrace: a capture is in progress already");
    }
    options.frames = std::max<std::size_t>(options.frames, 1);
    auto future = AFuture<APath>::create([&](AFuture<APath>::Resolver resolver) {
        gPending = Sequence {
            .options = std::move(options), .resolver = std::move(resolver), .window = window.weak_from_this() };
    });
    window.flagRedraw();
    return future;
}

namespace {
void beginFrame(glm::uvec2 framebufferSize) {
    try {
        installPermanentHooks();   // glad may have been loaded again
        if (!gPending) {
            return;
        }
        gSequence = std::move(*gPending);
        gPending.reset();
        gCapture = std::make_unique<Capture>();
        gCapture->options = gSequence->options;
        gCapture->options.directory = gSequence->frameDirectory();
        gCapture->framebufferSize = framebufferSize;
        gCapture->options.directory.makeDirs();
        installCaptureHooks();
        snapshotState();
        while (glGetError() != GL_NO_ERROR) {}   // errors of the previous frames are not of this one
        gCapture->frameStart = Clock::now();   // the snapshot above is not of the frame
        gCapturing = true;
        aui::logger().info(LOG_TAG) << "Capturing frame " << gSequence->frame + 1 << "/" << gSequence->options.frames
                               << " into " << gCapture->options.directory;
    } catch (const AException& e) {
        // the exception must not escape into the frame of the application: it would abort it (on iOS literally,
        // through glkView:drawInRect:); the resolver of the capture is notified instead
        aui::logger().err(LOG_TAG) << "Failed to begin the capture: " << e;
        if (gSequence) {
            gSequence->resolver.supplyException();
        } else if (gPending) {
            gPending->resolver.supplyException();
        }
        gCapturing = false;
        uninstallCaptureHooks();
        gCapture.reset();
        gSequence.reset();
        gPending.reset();
    }
}

void endFrame() {
    if (!gCapture) {
        return;
    }
    gCapture->frameEnd = applicationTime();
    checkApplicationError();
    gCapturing = false;
    uninstallCaptureHooks();
    auto sequence = std::move(*gSequence);
    gSequence.reset();
    AUI_DEFER { gCapture.reset(); };

    if (!gCapture->failure.empty()) {
        // a hook could not write its data; the reason is in the log already, and an incomplete trace is misleading
        sequence.resolver.supplyException(std::make_exception_ptr(AException(gCapture->failure)));
        return;
    }
    try {
        {
            // the frame is what the application has in its draw framebuffer at the end of it: the default framebuffer
            // on the desktop. Rebinding FBO 0 is not needed (readDrawTarget reads the bound draw framebuffer) and on
            // iOS (GLKit) it is wrong: the application presents in an FBO of its own, FBO 0 has no picture there.
            auto pixels = readDrawTarget(gCapture->framebufferSize);
            writePng(gCapture->options.directory / "debugee-reference.png", pixels.data(), gCapture->framebufferSize, 4);
        }
        writeTrace(gCapture->options.directory);
    } catch (const AException& e) {
        aui::logger().err(LOG_TAG) << "Failed to write the trace: " << e;
        sequence.resolver.supplyException();
        return;
    }
    aui::logger().info(LOG_TAG)
        << "Captured " << gCapture->draws << " draws into " << gCapture->options.directory << ": "
                           << gCapture->errors << " GL errors (// ERROR), " << gCapture->unsupported
                           << " unsupported calls (// UNSUPPORTED)";
    if (++sequence.frame < sequence.options.frames) {
        auto window = std::dynamic_pointer_cast<AWindow>(sequence.window.lock());
        if (!window) {
            aui::logger().warn(LOG_TAG) << "The window is gone; captured " << sequence.frame << " frames";
            sequence.resolver.supplyValue(sequence.options.directory);
            return;
        }
        gPending = std::move(sequence);
        window->flagRedraw();
        return;
    }
    sequence.resolver.supplyValue(sequence.options.directory);
}

class Observer : public gl::IOpenGLObserver {
public:
    void onContextCreated() override { installPermanentHooks(); }
    void onFrameBegin(glm::uvec2 framebufferSize) override { beginFrame(framebufferSize); }
    void onFrameEnd() override { endFrame(); }
    bool wantsDebugGroups() const noexcept override { return gCapture != nullptr; }

    void* forwarder(const char* name) noexcept override {
        static const auto byName = [] {
            std::unordered_map<AStringView, const HookEntry*> result;
            for (std::size_t i = 0; i < HOOKS_COUNT; ++i) {
                result[HOOKS[i].name] = &HOOKS[i];
            }
            return result;
        }();
        auto it = byName.find(name);
        if (it == byName.end() || *it->second->glad == nullptr) {
            return nullptr;   // a query, or not supported by the driver
        }
        return it->second->forward;
    }
};
}   // namespace

void aui::gntrace::enable() {
    if (std::exchange(gEnabled, true)) {
        return;
    }
    gl::IOpenGLObserver::setCurrent(_new<Observer>());
    installPermanentHooks();   // the context may exist already
}

// writer ---------------------------------------------------------------------------------------------------------------

namespace {

/// functions and enums the replay host (main.cpp) uses itself
constexpr const char* HOST_FUNCTIONS[] = {
    "glGetString", "glGetError", "glGetIntegerv", "glGenFramebuffers", "glBindFramebuffer", "glGenTextures",
    "glBindTexture", "glTexImage2D", "glTexParameteri", "glFramebufferTexture2D", "glGenRenderbuffers",
    "glBindRenderbuffer", "glRenderbufferStorage", "glFramebufferRenderbuffer", "glCheckFramebufferStatus",
    "glReadPixels", "glReadBuffer", "glPixelStorei", "glBindBuffer", "glFinish", "glGetUniformLocation",
    "glShaderSource", "glGetShaderiv", "glGetShaderInfoLog", "glGetProgramiv", "glGetProgramInfoLog",
    "glViewport", "glClearColor", "glClear", "glGenVertexArrays", "glBindVertexArray",
};
constexpr const char* HOST_ENUMS[] = {
    "GL_VERSION", "GL_RENDERER", "GL_NO_ERROR", "GL_FRAMEBUFFER", "GL_DRAW_FRAMEBUFFER", "GL_READ_FRAMEBUFFER",
    "GL_DRAW_FRAMEBUFFER_BINDING", "GL_READ_FRAMEBUFFER_BINDING", "GL_READ_BUFFER", "GL_TEXTURE_2D", "GL_RGBA8",
    "GL_RGBA", "GL_UNSIGNED_BYTE", "GL_TEXTURE_MIN_FILTER", "GL_TEXTURE_MAG_FILTER", "GL_NEAREST",
    "GL_COLOR_ATTACHMENT0", "GL_RENDERBUFFER", "GL_DEPTH24_STENCIL8", "GL_DEPTH_STENCIL_ATTACHMENT",
    "GL_FRAMEBUFFER_COMPLETE", "GL_PACK_ALIGNMENT", "GL_PACK_ROW_LENGTH", "GL_PIXEL_PACK_BUFFER",
    "GL_PIXEL_PACK_BUFFER_BINDING", "GL_PACK_SKIP_ROWS", "GL_PACK_SKIP_PIXELS", "GL_COMPILE_STATUS",
    "GL_INFO_LOG_LENGTH", "GL_COLOR_BUFFER_BIT", "GL_TEXTURE_BINDING_2D",
};

const FunctionSignature* signature(AStringView name) {
    static const auto map = [] {
        std::unordered_map<AStringView, const FunctionSignature*> result;
        for (std::size_t i = 0; i < SIGNATURES_COUNT; ++i) {
            result[SIGNATURES[i].name] = &SIGNATURES[i];
        }
        return result;
    }();
    auto it = map.find(name);
    return it != map.end() ? it->second : nullptr;
}

std::uint32_t enumValue(AStringView name) {
    for (std::size_t i = 0; i < ENUMS_COUNT; ++i) {
        if (name == ENUMS[i].name) {
            return ENUMS[i].value;
        }
    }
    throw AException("gntrace: unknown enum {}"_format(name));
}

void writeFile(const APath& path, AStringView text) {
    AFileOutputStream(path).write(text.data(), text.size());
}

void copyBuiltin(AStringView name, const APath& destination) {
    auto stream = ABuiltinFiles::open(name);
    if (!stream) {
        throw AException("gntrace: no builtin file {}"_format(name));
    }
    auto data = AByteBuffer::fromStream(stream);
    AFileOutputStream(destination).write(data.data(), data.size());
}

AString glString(GLenum name) {
    auto value = reinterpret_cast<const char*>(glGetString(name));
    return value ? value : "";
}

}   // namespace

namespace {
double ms(Clock::duration d) {
    return std::chrono::duration<double, std::milli>(d).count();
}

/**
 * timeline.csv: each call and debug group of the frame with its moment and the time until the next one; returns the
 * summary for trace.h.
 */
AString writeTimeline(const Capture& c, const APath& directory) {
    AString csv = "index,name,start_ms,until_next_ms,took_ms,draw,depth\n";
    Clock::duration waited{};
    int waits = 0;
    struct Stretch {
        Clock::duration length;
        AString what;
    };
    std::vector<Stretch> stretches;
    const auto& events = c.timeline;
    if (!events.empty()) {
        stretches.push_back({ events.front().at, "from onFrameBegin to the first call" });
    }
    for (std::size_t i = 0; i < events.size(); ++i) {
        const auto& e = events[i];
        const auto next = i + 1 < events.size() ? events[i + 1].at : c.frameEnd;
        auto name = e.name;
        name.replaceAll("\"", "\"\"");
        csv += "{},\"{}\",{:.4f},{:.4f},{},{},{}\n"_format(
            i, name, ms(e.at), ms(next - e.at), e.took ? "{:.4f}"_format(ms(*e.took)) : AString(),
            e.draw >= 0 ? std::to_string(e.draw) : "", e.depth);
        if (e.took) {
            waited += *e.took;
            waits++;
        }
        stretches.push_back({ next - e.at, i + 1 < events.size() ? "after {} {}"_format(e.name, timelineMark(e.at))
                                                                 : "after the last call until onFrameEnd" });
    }
    writeFile(directory / "timeline.csv", csv);

    std::ranges::sort(stretches, std::greater {}, &Stretch::length);
    AString summary = "// timeline.csv: the moments of the calls ('@ t' in the comments below). The frame took {:.3f} ms of "
                      "the application\n// from onFrameBegin to onFrameEnd ({:.3f} ms of gntrace itself excluded). The "
                      "longest stretches until the next call\n// (the call and the work of the application after it):\n"_format(
                          ms(c.frameEnd), ms(c.overhead));
    for (const auto& s : stretches | std::views::take(8)) {
        summary += "//   {:8.3f} ms {}\n"_format(ms(s.length), s.what);
    }
    summary += "// Waits on the GPU (glClientWaitSync, grep \"took\"): {}, {:.3f} ms.\n"_format(waits, ms(waited));
    return summary;
}
}   // namespace

void detail::writeTrace(const APath& directory) {
    auto c = capture();
    const bool es = !GLAD_GL_VERSION_2_0;
    // a compatibility context draws with vertex array 0, a core one (and the replay's) can't
    const bool compatibility = [&] {
        if (es) {
            return false;
        }
        if (!GLAD_GL_VERSION_3_2) {
            return true;
        }
        GLint mask = 0;
        glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &mask);
        return (mask & GL_CONTEXT_COMPATIBILITY_PROFILE_BIT) != 0;
    }();

    // the replay asks for the same version: the trace may call functions of it
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);

    // functions.h: the GL the trace needs, with no GL headers
    AString functions = "// GL functions and constants used by trace.h and main.cpp. Generated by gntrace.\n"
        "#pragma once\n\n"
        "#include <cstdint>\n#include <cstddef>\n\n"
        "#if defined(_WIN32)\n#define APIENTRY __stdcall\n#else\n#define APIENTRY\n#endif\n\n"
        "typedef unsigned int GLenum;\ntypedef unsigned char GLboolean;\ntypedef unsigned int GLbitfield;\n"
        "typedef void GLvoid;\ntypedef std::int8_t GLbyte;\ntypedef std::uint8_t GLubyte;\ntypedef std::int16_t GLshort;\n"
        "typedef std::uint16_t GLushort;\ntypedef int GLint;\ntypedef unsigned int GLuint;\ntypedef int GLsizei;\n"
        "typedef float GLfloat;\ntypedef float GLclampf;\ntypedef double GLdouble;\ntypedef double GLclampd;\n"
        "typedef char GLchar;\ntypedef std::intptr_t GLintptr;\ntypedef std::ptrdiff_t GLsizeiptr;\n"
        "typedef std::int64_t GLint64;\ntypedef std::uint64_t GLuint64;\ntypedef std::uint16_t GLhalf;\n"
        "typedef std::int32_t GLfixed;\ntypedef struct __GLsync* GLsync;\n"
        "typedef void (APIENTRY* GLDEBUGPROC)(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, "
        "const GLchar* message, const void* userParam);\n\n"
        "constexpr bool GNTRACE_GLES = {};\nconstexpr bool GNTRACE_COMPATIBILITY = {};\n"
        "constexpr int GNTRACE_GL_MAJOR = {};\nconstexpr int GNTRACE_GL_MINOR = {};\n"
        "constexpr int GNTRACE_WIDTH = {};\nconstexpr int GNTRACE_HEIGHT = {};\n\n"_format(
            es, compatibility, major, minor, c->framebufferSize.x, c->framebufferSize.y);

    auto enums = c->enums;
    for (auto name : HOST_ENUMS) {
        enums[name] = enumValue(name);
    }
    for (const auto& [name, value] : enums) {
        functions += "constexpr GLenum {} = 0x{:X};\n"_format(name, value);
    }
    functions += "\n";

    std::set<AString> used(c->functions.begin(), c->functions.end());
    used.insert(std::begin(HOST_FUNCTIONS), std::end(HOST_FUNCTIONS));
    std::vector<AString> loaded;
    for (const auto& name : used) {
        auto s = signature(name);
        if (!s) {
            continue;   // helpers of main.cpp
        }
        functions += "inline {} (APIENTRY* {})({}) = nullptr;\n"_format(s->returns, name, s->args);
        loaded.push_back(name);
    }
    functions += "\ninline void loadFunctions(void* (*getProcAddress)(const char*)) {\n";
    for (const auto& name : loaded) {
        functions += "    {0} = reinterpret_cast<decltype({0})>(getProcAddress(\"{0}\"));\n"_format(name);
    }
    functions += "}\n";
    writeFile(directory / "functions.h", functions);

    // trace.h
    AString trace = "// gntrace: one frame of {}x{} pixels on {} ({}).\n"
        "// traceSetup() recreates the objects the frame uses and the state before the frame; traceFrame() is the frame.\n"
        "// checkpoint(n, width, height) follows each draw: the replay compares the target with draws/n.png, if any.\n"
        "// {} calls raised GL errors in the application (grep \"// ERROR\"), {} calls are not replayed (grep "
        "UNSUPPORTED).\n"_format(
            c->framebufferSize.x, c->framebufferSize.y, glString(GL_RENDERER), glString(GL_VERSION), c->errors,
            c->unsupported);
    trace += writeTimeline(*c, directory);
    trace += "#pragma once\n\n";
    for (const auto& [kind, name] : c->objects) {
        AString comment;
        static constexpr std::pair<ObjectKind, GLenum> IDENTIFIERS[] = {
            { ObjectKind::TEXTURE, GL_TEXTURE }, { ObjectKind::BUFFER, GL_BUFFER },
            { ObjectKind::PROGRAM, GL_PROGRAM }, { ObjectKind::SHADER, GL_SHADER },
            { ObjectKind::FRAMEBUFFER, GL_FRAMEBUFFER }, { ObjectKind::RENDERBUFFER, GL_RENDERBUFFER },
            { ObjectKind::VERTEX_ARRAY, GL_VERTEX_ARRAY }, { ObjectKind::SAMPLER, GL_SAMPLER },
        };
        for (auto [k, identifier] : IDENTIFIERS) {
            if (k != kind) {
                continue;
            }
            if (auto it = knowledge().labels.find({ identifier, name }); it != knowledge().labels.end()) {
                comment = " // " + it->second;
            }
        }
        trace += "inline GLuint {} = 0;{}\n"_format(variableName(kind, name), comment);
    }
    for (int i = 0; i < c->syncCount; ++i) {
        trace += "inline GLsync sync_{} = nullptr;\n"_format(i);
    }
    trace += "\ninline void traceSetup() {\n"
             "    // unpacking of the snapshots below\n"
             "    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);\n"
             "    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);\n"
             "    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);\n";
    trace += c->setup;
    trace += "\n    // state at the beginning of the frame\n";
    trace += c->state;
    trace += "}\n\ninline void traceFrame() {\n";
    trace += c->frame;
    trace += "}\n";
    writeFile(directory / "trace.h", trace);

    copyBuiltin("gntrace/main.cpp", directory / "main.cpp");
    copyBuiltin("gntrace/CMakeLists.txt", directory / "CMakeLists.txt");
}
