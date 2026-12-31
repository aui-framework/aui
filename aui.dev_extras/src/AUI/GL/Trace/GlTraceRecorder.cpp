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

#include "GlTraceState.h"
#include <cmath>
#include <fmt/format.h>
#include <AUI/IO/AFileOutputStream.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Util/kAUI.h>

static const ALogCategory LOG_TAG { "gntrace" };

namespace aui::gntrace::detail {
bool gCapturing = false;

void failCapture(AStringView what, const AException& e) {
    auto c = capture();
    if (!c || !c->failure.empty()) {
        return;   // not capturing, or the failure is reported already
    }
    c->failure = "gntrace: failed to {}: {}"_format(what, e.getMessage());
    aui::logger().err(LOG_TAG) << c->failure << "; the capture is aborted, the trace will not be written";
}
}

using namespace aui::gntrace;
using namespace aui::gntrace::detail;

namespace {

const std::unordered_map<std::uint32_t, const char*>& enumNames() {
    static const auto names = [] {
        std::unordered_map<std::uint32_t, const char*> result;
        for (std::size_t i = 0; i < ENUMS_COUNT; ++i) {
            result.emplace(ENUMS[i].value, ENUMS[i].name);   // the first one wins: core names go first in glad.h
        }
        return result;
    }();
    return names;
}

AString useEnum(const char* name, std::uint32_t value) {
    capture()->enums[name] = value;
    return name;
}

}   // namespace

AString detail::enumName(GLenum value, EnumKind kind) {
    switch (kind) {
        case EnumKind::PRIMITIVE: {
            static constexpr const char* PRIMITIVES[] = {
                "GL_POINTS", "GL_LINES", "GL_LINE_LOOP", "GL_LINE_STRIP", "GL_TRIANGLES", "GL_TRIANGLE_STRIP",
                "GL_TRIANGLE_FAN",
            };
            if (value < std::size(PRIMITIVES)) {
                return useEnum(PRIMITIVES[value], value);
            }
            break;
        }
        case EnumKind::BLEND_FACTOR:
            if (value == 0) {
                return useEnum("GL_ZERO", 0);
            }
            if (value == 1) {
                return useEnum("GL_ONE", 1);
            }
            break;
        case EnumKind::INT_PARAM:
            return std::to_string(GLint(value));
        case EnumKind::GENERAL:
            break;
    }
    if (value < 0x10) {
        return std::to_string(value);
    }
    if (auto it = enumNames().find(value); it != enumNames().end()) {
        return useEnum(it->second, value);
    }
    return "GLenum(0x{:X})"_format(value);
}

AString detail::floatLiteral(double value) {
    if (std::isnan(value)) {
        return "NAN";
    }
    if (std::isinf(value)) {
        return value > 0 ? "INFINITY" : "-INFINITY";
    }
    auto text = "{:.9g}"_format(value);
    if (text.find_first_of(".e") == AString::npos) {
        text += ".0";
    }
    return text + "f";
}

AString& detail::sectionText(Section section) {
    switch (section) {
        case Section::SETUP: return capture()->setup;
        case Section::STATE: return capture()->state;
        case Section::FRAME: return capture()->frame;
    }
    return capture()->frame;
}

AString detail::blob(AByteBufferView data) {
    auto c = capture();
    if (!c->failure.empty()) {
        return "nullptr";   // the capture is aborted already: endFrame will not write it
    }
    try {
        auto path = "blobs/{:04}.bin"_format(c->blobs++);
        (c->options.directory / "blobs").makeDirs();
        AFileOutputStream(c->options.directory / AString(path)).write(data.data(), data.size());
        return "blob(\"{}\")"_format(path);
    } catch (const AException& e) {
        failCapture("write a blob", e);
        return "nullptr";
    }
}

// Call -----------------------------------------------------------------------------------------------------------------

namespace {
/// where the last call of the application went (the section and the end of its line); its GL error is checked when
/// the next call begins
AString* gLastLine = nullptr;
std::size_t gLastLineEnd = 0;

AStringView errorName(GLenum error) {
    switch (error) {
        case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
        case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
        case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
        case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
        case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
        default: return "GL error";
    }
}
}   // namespace

void detail::checkApplicationError() {
    if (!gLastLine || !capturing()) {
        return;
    }
    auto error = glGetError();
    if (error == GL_NO_ERROR) {
        return;
    }
    while (glGetError() != GL_NO_ERROR) {}
    gLastLine->insert(gLastLineEnd, " // ERROR: {} in the application"_format(errorName(error)));
    capture()->errors++;
}

Call::Call(AStringView function) : mFunction(function), mStart(Clock::now()), mRecordStart(mStart) {
    checkApplicationError();
}

// timeline -------------------------------------------------------------------------------------------------------------

Clock::duration detail::applicationTime(Clock::time_point now) {
    auto c = capture();
    return now - c->frameStart - c->overhead;
}

AString detail::timelineMark(Clock::duration at) {
    return "@ {:.3f} ms"_format(std::chrono::duration<double, std::milli>(at).count());
}

detail::OverheadScope::~OverheadScope() {
    if (auto c = capture()) {
        c->overhead += Clock::now() - mStart;
    }
}

Call& Call::at(Clock::time_point start) {
    mStart = start;
    return *this;
}

Call& Call::took(Clock::duration duration) {
    mTook = duration;
    return *this;
}

Call& Call::assignTo(AStringView variable) {
    mAssignTo = variable;
    return *this;
}

void Call::separator() {
    if (!mArgs.empty()) {
        mArgs += ", ";
    }
}

Call& Call::e(GLenum value, EnumKind kind) {
    separator();
    if (kind == EnumKind::INT_PARAM) {
        switch (mLastEnum) {
            case GL_TEXTURE_MIN_FILTER: case GL_TEXTURE_MAG_FILTER: case GL_TEXTURE_WRAP_S: case GL_TEXTURE_WRAP_T:
            case GL_TEXTURE_WRAP_R: case GL_TEXTURE_COMPARE_MODE: case GL_TEXTURE_COMPARE_FUNC:
            case GL_TEXTURE_SWIZZLE_R: case GL_TEXTURE_SWIZZLE_G: case GL_TEXTURE_SWIZZLE_B: case GL_TEXTURE_SWIZZLE_A:
            case GL_DEPTH_STENCIL_TEXTURE_MODE:
                kind = EnumKind::GENERAL;
                break;
            default:
                break;
        }
    }
    mArgs += enumName(value, kind);
    mLastEnum = value;
    return *this;
}

Call& Call::b(GLboolean value) {
    separator();
    mArgs += value ? useEnum("GL_TRUE", 1) : useEnum("GL_FALSE", 0);
    return *this;
}

Call& Call::bits(GLbitfield value, BitsKind kind) {
    separator();
    if (kind == BitsKind::OTHER || value == 0) {
        mArgs += "0x{:X}"_format(value);
        return *this;
    }
    AString text;
    for (auto [bit, name] : { std::pair { 0x4000u, "GL_COLOR_BUFFER_BIT" }, { 0x100u, "GL_DEPTH_BUFFER_BIT" },
                              { 0x400u, "GL_STENCIL_BUFFER_BIT" } }) {
        if (value & bit) {
            value &= ~bit;
            text += (text.empty() ? "" : " | ") + useEnum(name, bit);
        }
    }
    if (value) {
        text += "{}0x{:X}"_format(text.empty() ? "" : " | ", value);
    }
    mArgs += text;
    return *this;
}

Call& Call::i(long long value) {
    separator();
    mArgs += std::to_string(value);
    return *this;
}

Call& Call::u(unsigned long long value) {
    separator();
    mArgs += std::to_string(value);
    return *this;
}

Call& Call::f(double value) {
    separator();
    mArgs += floatLiteral(value);
    return *this;
}

Call& Call::d(double value) {
    separator();
    auto text = floatLiteral(value);
    if (text.ends_with('f')) {
        text.pop_back();
    }
    mArgs += text;
    return *this;
}

Call& Call::obj(ObjectKind kind, GLuint name) {
    separator();
    mArgs += objectRef(kind, name);
    return *this;
}

Call& Call::loc(GLint location) {
    GLint program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    return loc(GLuint(program), location);
}

Call& Call::loc(GLuint program, GLint location) {
    separator();
    mArgs += uniformRef(program, location);
    return *this;
}

Call& Call::raw(AStringView text) {
    separator();
    mArgs += text;
    return *this;
}

Call& Call::comment(AStringView text) {
    if (!mComment.empty()) {
        mComment += "; ";
    }
    mComment += text;
    return *this;
}

namespace {
AString indentation(Section section) {
    if (section != Section::FRAME) {
        return "    ";
    }
    return AString(capture()->frameIndent * 4, ' ');
}

/**
 * The section the calls go to: the frame, except for snapshots that run Call to write the setup.
 */
Section gSection = Section::FRAME;

class SectionScope {
public:
    explicit SectionScope(Section section) : mPrev(std::exchange(gSection, section)) {}
    ~SectionScope() { gSection = mPrev; }

private:
    Section mPrev;
};
}   // namespace

namespace {
AString formatMs(Clock::duration d) {
    return "{:.3f} ms"_format(std::chrono::duration<double, std::milli>(d).count());
}
}   // namespace

bool Call::addToTimeline() {
    // a call of the application in the frame (not the recorder's own, not a snapshot)
    if (gSection != Section::FRAME || !capturing()) {
        return false;
    }
    auto c = capture();
    const auto at = mStart - c->frameStart - c->overhead;
    c->timeline.push_back({ .name = mFunction, .at = at, .depth = c->frameIndent - 1, .took = mTook });
    comment(timelineMark(at));
    if (mTook) {
        comment("took " + formatMs(*mTook));
    }
    return true;
}

void Call::endRecording() {
    // the time since the construction is of gntrace; the time of the real call is of the application
    capture()->overhead += Clock::now() - mRecordStart;
}

void Call::write() {
    auto c = capture();
    if (!c) {
        return;
    }
    c->functions.insert(mFunction);
    const bool timed = addToTimeline();
    auto& out = sectionText(gSection);
    if (timed) {
        gLastLine = &out;
    }
    out += "{}{}{}({});"_format(indentation(gSection), mAssignTo.empty() ? AString() : mAssignTo + " = ", mFunction,
                                mArgs);
    if (!mComment.empty()) {
        out += " // " + mComment;
    }
    if (gLastLine == &out) {
        gLastLineEnd = out.size();
    }
    out += '\n';
    if (timed) {
        endRecording();
    }
}

void Call::unsupported() {
    auto c = capture();
    if (!c) {
        return;
    }
    c->unsupported++;
    const bool timed = addToTimeline();
    sectionText(gSection) += "{}// UNSUPPORTED: {}(...){}\n"_format(indentation(gSection), mFunction,
                                                                  mComment.empty() ? AString() : " // " + mComment);
    if (timed) {
        endRecording();
    }
}

void Call::writeComment() {
    auto c = capture();
    if (!c) {
        return;
    }
    const bool timed = addToTimeline();
    sectionText(gSection) += "{}// {}({}); // {}\n"_format(indentation(gSection), mFunction, mArgs, mComment);
    if (timed) {
        endRecording();
    }
}

// objects --------------------------------------------------------------------------------------------------------------

namespace {

void snapshot(ObjectKind kind, GLuint name);

constexpr AStringView prefix(ObjectKind kind) {
    switch (kind) {
        case ObjectKind::TEXTURE: return "tex";
        case ObjectKind::BUFFER: return "buf";
        case ObjectKind::PROGRAM: return "prog";
        case ObjectKind::SHADER: return "shader";
        case ObjectKind::FRAMEBUFFER: return "fb";
        case ObjectKind::RENDERBUFFER: return "rb";
        case ObjectKind::VERTEX_ARRAY: return "vao";
        case ObjectKind::SAMPLER: return "sampler";
    }
    return "obj";
}

/// emits a statement of a snapshot into the setup
void setup(AStringView text) {
    capture()->setup += "    {}\n"_format(text);
}

}   // namespace

AString detail::variableName(ObjectKind kind, GLuint name) {
    if (name == 0) {
        return kind == ObjectKind::FRAMEBUFFER ? "gDefaultFb" : "0";
    }
    return "{}_{}"_format(prefix(kind), name);
}

AString detail::objectRef(ObjectKind kind, GLuint name) {
    auto c = capture();
    if (name != 0 && !c->objects.contains({ kind, name })) {
        c->objects.insert({ kind, name });
        InternalScope internal;
        SectionScope section(Section::SETUP);
        snapshot(kind, name);
    }
    return variableName(kind, name);
}

void detail::objectCreated(ObjectKind kind, GLuint name) {
    capture()->objects.insert({ kind, name });
}

// uniforms -------------------------------------------------------------------------------------------------------------

namespace {
const std::map<GLint, AString>& uniformNames(GLuint program) {
    auto& names = capture()->uniformNames[program];
    if (!names.empty() || program == 0) {
        return names;
    }
    GLint count = 0;
    glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &count);
    for (GLint i = 0; i < count; ++i) {
        char buffer[256];
        GLsizei length = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(program, GLuint(i), sizeof(buffer), &length, &size, &type, buffer);
        AString name(buffer, length);
        if (name.ends_with("[0]")) {
            name.resize(name.size() - 3);
        }
        for (GLint element = 0; element < size; ++element) {
            auto elementName = size > 1 ? "{}[{}]"_format(name, element) : name;
            if (auto location = glGetUniformLocation(program, elementName.c_str()); location >= 0) {
                names[location] = elementName;
            }
        }
    }
    return names;
}
}   // namespace

AString detail::uniformRef(GLuint program, GLint location) {
    if (location < 0) {
        return std::to_string(location);
    }
    const auto& names = uniformNames(program);
    if (auto it = names.find(location); it != names.end()) {
        return "uniform({}, \"{}\")"_format(objectRef(ObjectKind::PROGRAM, program), it->second);
    }
    return "{} /* unknown uniform */"_format(location);
}

void detail::forgetUniforms(GLuint program) {
    capture()->uniformNames.erase(program);
}

// pixel transfer -------------------------------------------------------------------------------------------------------

namespace {
std::size_t pixelSize(GLenum format, GLenum type) {
    switch (type) {
        case GL_UNSIGNED_SHORT_5_6_5:
        case GL_UNSIGNED_SHORT_4_4_4_4:
        case GL_UNSIGNED_SHORT_5_5_5_1:
        case GL_UNSIGNED_SHORT_5_6_5_REV:
        case GL_UNSIGNED_SHORT_4_4_4_4_REV:
        case GL_UNSIGNED_SHORT_1_5_5_5_REV:
            return 2;
        case GL_UNSIGNED_INT_8_8_8_8:
        case GL_UNSIGNED_INT_8_8_8_8_REV:
        case GL_UNSIGNED_INT_2_10_10_10_REV:
        case GL_UNSIGNED_INT_24_8:
        case GL_UNSIGNED_INT_10F_11F_11F_REV:
        case GL_UNSIGNED_INT_5_9_9_9_REV:
            return 4;
        case GL_FLOAT_32_UNSIGNED_INT_24_8_REV:
            return 8;
        default:
            break;
    }
    std::size_t components = 4;
    switch (format) {
        case GL_RED:
        case GL_RED_INTEGER:
        case GL_DEPTH_COMPONENT:
        case GL_STENCIL_INDEX:
        case GL_ALPHA:
        case GL_LUMINANCE:
            components = 1;
            break;
        case GL_RG:
        case GL_RG_INTEGER:
        case GL_LUMINANCE_ALPHA:
        case GL_DEPTH_STENCIL:
            components = 2;
            break;
        case GL_RGB:
        case GL_BGR:
        case GL_RGB_INTEGER:
            components = 3;
            break;
        default:
            break;
    }
    switch (type) {
        case GL_UNSIGNED_SHORT:
        case GL_SHORT:
        case GL_HALF_FLOAT:
            return components * 2;
        case GL_UNSIGNED_INT:
        case GL_INT:
        case GL_FLOAT:
            return components * 4;
        default:
            return components;
    }
}
}   // namespace

std::size_t detail::unpackSize(GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type) {
    if (width <= 0 || height <= 0 || depth <= 0) {
        return 0;
    }
    GLint alignment = 4, rowLength = 0, imageHeight = 0, skipPixels = 0, skipRows = 0, skipImages = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &rowLength);
    glGetIntegerv(GL_UNPACK_IMAGE_HEIGHT, &imageHeight);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &skipPixels);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &skipRows);
    glGetIntegerv(GL_UNPACK_SKIP_IMAGES, &skipImages);
    const auto pixel = pixelSize(format, type);
    const auto rowPixels = std::size_t(rowLength > 0 ? rowLength : width);
    const auto rowBytes = (rowPixels * pixel + alignment - 1) / alignment * alignment;
    const auto imageRows = std::size_t(imageHeight > 0 ? imageHeight : height);
    return (skipImages + depth - 1) * imageRows * rowBytes + (skipRows + height - 1) * rowBytes +
           (skipPixels + width) * pixel;
}

// snapshots ------------------------------------------------------------------------------------------------------------

namespace {

GLenum bindingOf(GLenum textureTarget) {
    switch (textureTarget) {
        case GL_TEXTURE_1D: return GL_TEXTURE_BINDING_1D;
        case GL_TEXTURE_2D: return GL_TEXTURE_BINDING_2D;
        case GL_TEXTURE_3D: return GL_TEXTURE_BINDING_3D;
        case GL_TEXTURE_2D_ARRAY: return GL_TEXTURE_BINDING_2D_ARRAY;
        case GL_TEXTURE_CUBE_MAP: return GL_TEXTURE_BINDING_CUBE_MAP;
        case GL_TEXTURE_RECTANGLE: return GL_TEXTURE_BINDING_RECTANGLE;
        case GL_TEXTURE_2D_MULTISAMPLE: return GL_TEXTURE_BINDING_2D_MULTISAMPLE;
        default: return 0;
    }
}

}   // namespace

GLenum detail::textureTarget(GLuint texture) {
    if (auto it = knowledge().textureTargets.find(texture); it != knowledge().textureTargets.end()) {
        return it->second;
    }
    if (!glIsTexture(texture)) {
        return 0;
    }
    // GL 4.1 can't tell the target of a texture: it is the one the texture binds to without an error
    while (glGetError() != GL_NO_ERROR) {}
    for (auto target : { GL_TEXTURE_2D, GL_TEXTURE_2D_ARRAY, GL_TEXTURE_3D, GL_TEXTURE_CUBE_MAP, GL_TEXTURE_RECTANGLE,
                         GL_TEXTURE_1D, GL_TEXTURE_2D_MULTISAMPLE }) {
        GLint prev = 0;
        glGetIntegerv(bindingOf(target), &prev);
        if (glGetError() != GL_NO_ERROR) {
            continue;   // the target is not supported by the context
        }
        glBindTexture(target, texture);
        const bool fits = glGetError() == GL_NO_ERROR;
        glBindTexture(target, GLuint(prev));
        if (fits) {
            knowledge().textureTargets[texture] = target;
            return target;
        }
    }
    return 0;
}

namespace {

struct PixelFormat {
    GLenum format;
    GLenum type;
    /// channels of a png that holds the texture exactly; 0 if it goes to .bin
    int pngChannels;
};

AOptional<PixelFormat> pixelFormatOf(GLint internalFormat) {
    switch (internalFormat) {
        case GL_RGBA8: case GL_RGBA: case GL_SRGB8_ALPHA8: return PixelFormat { GL_RGBA, GL_UNSIGNED_BYTE, 4 };
        case GL_RGB8: case GL_RGB: case GL_SRGB8: return PixelFormat { GL_RGB, GL_UNSIGNED_BYTE, 3 };
        case GL_RG8: case GL_RG: return PixelFormat { GL_RG, GL_UNSIGNED_BYTE, 2 };
        case GL_R8: case GL_RED: return PixelFormat { GL_RED, GL_UNSIGNED_BYTE, 1 };
        case GL_R16F: case GL_R32F: return PixelFormat { GL_RED, GL_FLOAT, 0 };
        case GL_RG16F: case GL_RG32F: return PixelFormat { GL_RG, GL_FLOAT, 0 };
        case GL_RGB16F: case GL_RGB32F: case GL_R11F_G11F_B10F: return PixelFormat { GL_RGB, GL_FLOAT, 0 };
        case GL_RGBA16F: case GL_RGBA32F: return PixelFormat { GL_RGBA, GL_FLOAT, 0 };
        case GL_DEPTH_COMPONENT16: case GL_DEPTH_COMPONENT24: case GL_DEPTH_COMPONENT32: case GL_DEPTH_COMPONENT32F:
        case GL_DEPTH_COMPONENT:
            return PixelFormat { GL_DEPTH_COMPONENT, GL_FLOAT, 0 };
        case GL_DEPTH32F_STENCIL8:
            return PixelFormat { GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV, 0 };
        case GL_RGB10_A2: return PixelFormat { GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, 0 };
        case GL_R16: return PixelFormat { GL_RED, GL_UNSIGNED_SHORT, 0 };
        case GL_RG16: return PixelFormat { GL_RG, GL_UNSIGNED_SHORT, 0 };
        case GL_RGBA16: return PixelFormat { GL_RGBA, GL_UNSIGNED_SHORT, 0 };
        case GL_R8UI: return PixelFormat { GL_RED_INTEGER, GL_UNSIGNED_BYTE, 0 };
        case GL_R32UI: return PixelFormat { GL_RED_INTEGER, GL_UNSIGNED_INT, 0 };
        case GL_R32I: return PixelFormat { GL_RED_INTEGER, GL_INT, 0 };
        case GL_RGBA8UI: return PixelFormat { GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, 0 };
        case GL_DEPTH24_STENCIL8: case GL_DEPTH_STENCIL:
            return PixelFormat { GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, 0 };
        default: return std::nullopt;
    }
}

AString label(GLenum identifier, GLuint name) {
    const auto& labels = knowledge().labels;
    if (auto it = labels.find({ identifier, name }); it != labels.end()) {
        return " \"{}\""_format(it->second);
    }
    return {};
}

void snapshotTexture(GLuint name) {
    const auto var = variableName(ObjectKind::TEXTURE, name);
    const auto target = textureTarget(name);
    if (!target) {
        setup("glGenTextures(1, &{}); // never bound before the frame"_format(var));
        capture()->functions.insert("glGenTextures");
        return;
    }
    GLint prevBinding = 0;
    glGetIntegerv(bindingOf(target), &prevBinding);
    glBindTexture(target, name);
    AUI_DEFER { glBindTexture(target, GLuint(prevBinding)); };

    const GLenum levelTarget = target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_CUBE_MAP_POSITIVE_X : target;
    GLint width = 0, height = 0, depth = 0, internalFormat = 0, samples = 0;
    glGetTexLevelParameteriv(levelTarget, 0, GL_TEXTURE_WIDTH, &width);
    glGetTexLevelParameteriv(levelTarget, 0, GL_TEXTURE_HEIGHT, &height);
    glGetTexLevelParameteriv(levelTarget, 0, GL_TEXTURE_DEPTH, &depth);
    glGetTexLevelParameteriv(levelTarget, 0, GL_TEXTURE_INTERNAL_FORMAT, &internalFormat);
    if (target == GL_TEXTURE_2D_MULTISAMPLE) {
        glGetTexLevelParameteriv(levelTarget, 0, GL_TEXTURE_SAMPLES, &samples);
    }

    capture()->setup += "\n    // {}: {}x{}x{} {}{}\n"_format(var, width, height, depth,
                                    enumName(GLenum(internalFormat)), label(GL_TEXTURE, name));
    Call("glGenTextures").raw("1").raw("&" + var).write();
    Call("glBindTexture").e(target).raw(var).write();
    if (width == 0) {
        return;
    }
    if (target == GL_TEXTURE_2D_MULTISAMPLE) {
        Call("glTexImage2DMultisample").e(target).i(samples).e(GLenum(internalFormat)).i(width).i(height)
            .b(GL_TRUE).comment("content is not captured").write();
        return;
    }

    const auto format = pixelFormatOf(internalFormat);
    std::vector<GLenum> faces = { target };
    if (target == GL_TEXTURE_CUBE_MAP) {
        faces.clear();
        for (GLenum i = 0; i < 6; ++i) {
            faces.push_back(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i);
        }
    }

    GLint packAlignment = 4, packRowLength = 0, packBuffer = 0;
    glGetIntegerv(GL_PACK_ALIGNMENT, &packAlignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &packRowLength);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packBuffer);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    AUI_DEFER {
        glPixelStorei(GL_PACK_ALIGNMENT, packAlignment);
        glPixelStorei(GL_PACK_ROW_LENGTH, packRowLength);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(packBuffer));
    };

    const auto dir = capture()->options.directory / "textures";
    try {
        dir.makeDirs();
        if (!format) {
            setup("// UNSUPPORTED: {} has internal format {}, which gntrace can't snapshot"_format(var,
                              enumName(GLenum(internalFormat))));
            capture()->unsupported++;
        }
        for (GLint level = 0; format && level < 16; ++level) {
            GLint w = 0, h = 0, d = 0;
            glGetTexLevelParameteriv(levelTarget, level, GL_TEXTURE_WIDTH, &w);
            glGetTexLevelParameteriv(levelTarget, level, GL_TEXTURE_HEIGHT, &h);
            glGetTexLevelParameteriv(levelTarget, level, GL_TEXTURE_DEPTH, &d);
            if (w == 0) {
                break;
            }
            for (auto face : faces) {
                AString data = "nullptr";
                if (glGetTexImage) {
                    std::vector<std::uint8_t> pixels(unpackSize(w, h, d, format->format, format->type) * 2);
                    glGetTexImage(face, level, format->format, format->type, pixels.data());
                    auto file = "{}{}{}"_format(var, faces.size() > 1 ? "_face{}"_format(face - faces[0]) : "",
                                            level > 0 ? "_level{}"_format(level) : "");
                    if (format->pngChannels) {
                        // layers of an array go one under another
                        writePng(dir / AString((file + ".png")), pixels.data(), { w, h * d }, format->pngChannels);
                        data = "image(\"textures/{}.png\", {})"_format(file, format->pngChannels);
                    } else {
                        const auto size = std::size_t(w) * h * d * pixelSize(format->format, format->type);
                        AFileOutputStream(dir / AString((file + ".bin"))).write(reinterpret_cast<const char*>(pixels.data()), size);
                        data = "blob(\"textures/{}.bin\")"_format(file);
                    }
                }
                const auto& f = *format;
                if (target == GL_TEXTURE_3D || target == GL_TEXTURE_2D_ARRAY) {
                    Call("glTexImage3D").e(face).i(level).e(GLenum(internalFormat)).i(w).i(h).i(d).i(0).e(f.format)
                        .e(f.type).raw(data).write();
                } else if (target == GL_TEXTURE_1D) {
                    Call("glTexImage1D").e(face).i(level).e(GLenum(internalFormat)).i(w).i(0).e(f.format).e(f.type)
                        .raw(data).write();
                } else {
                    Call("glTexImage2D").e(face).i(level).e(GLenum(internalFormat)).i(w).i(h).i(0).e(f.format).e(f.type)
                        .raw(data).write();
                }
            }
        }
    } catch (const AException& e) {
        failCapture("snapshot a texture", e);
    }

    struct Param {
        GLenum name;
        GLint defaultValue;
        bool isEnum;
    };
    static constexpr Param PARAMS[] = {
        { GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR, true },
        { GL_TEXTURE_MAG_FILTER, GL_LINEAR, true },
        { GL_TEXTURE_WRAP_S, GL_REPEAT, true },
        { GL_TEXTURE_WRAP_T, GL_REPEAT, true },
        { GL_TEXTURE_WRAP_R, GL_REPEAT, true },
        { GL_TEXTURE_BASE_LEVEL, 0, false },
        { GL_TEXTURE_MAX_LEVEL, 1000, false },
        { GL_TEXTURE_COMPARE_MODE, GL_NONE, true },
        { GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL, true },
        { GL_TEXTURE_SWIZZLE_R, GL_RED, true },
        { GL_TEXTURE_SWIZZLE_G, GL_GREEN, true },
        { GL_TEXTURE_SWIZZLE_B, GL_BLUE, true },
        { GL_TEXTURE_SWIZZLE_A, GL_ALPHA, true },
    };
    for (const auto& param : PARAMS) {
        GLint value = param.defaultValue;
        glGetTexParameteriv(target, param.name, &value);
        if (value == param.defaultValue) {
            continue;
        }
        auto call = Call("glTexParameteri");
        call.e(target).e(param.name);
        param.isEnum ? call.e(GLenum(value)) : call.i(value);
        call.write();
    }
}

void snapshotBuffer(GLuint name) {
    const auto var = variableName(ObjectKind::BUFFER, name);
    GLint prev = 0;
    glGetIntegerv(GL_COPY_READ_BUFFER_BINDING, &prev);
    glBindBuffer(GL_COPY_READ_BUFFER, name);
    AUI_DEFER { glBindBuffer(GL_COPY_READ_BUFFER, GLuint(prev)); };
    GLint size = 0, usage = GL_STATIC_DRAW;
    glGetBufferParameteriv(GL_COPY_READ_BUFFER, GL_BUFFER_SIZE, &size);
    glGetBufferParameteriv(GL_COPY_READ_BUFFER, GL_BUFFER_USAGE, &usage);

    capture()->setup += "\n    // {}: {} bytes{}\n"_format(var, size, label(GL_BUFFER, name));
    Call("glGenBuffers").raw("1").raw("&" + var).write();
    Call("glBindBuffer").e(GL_COPY_WRITE_BUFFER).raw(var).write();
    if (size == 0) {
        return;
    }
    AString data = "nullptr";
    if (glGetBufferSubData) {
        std::vector<char> bytes(size);
        glGetBufferSubData(GL_COPY_READ_BUFFER, 0, size, bytes.data());
        auto dir = capture()->options.directory / "buffers";
        try {
            dir.makeDirs();
            AFileOutputStream(dir / AString((var + ".bin"))).write(bytes.data(), bytes.size());
            data = "blob(\"buffers/{}.bin\")"_format(var);
        } catch (const AException& e) {
            failCapture("snapshot a buffer", e);
        }
    }
    Call("glBufferData").e(GL_COPY_WRITE_BUFFER).i(size).raw(data).e(GLenum(usage)).write();
}

AStringView shaderExtension(GLenum type) {
    switch (type) {
        case GL_VERTEX_SHADER: return "vert";
        case GL_FRAGMENT_SHADER: return "frag";
        case GL_GEOMETRY_SHADER: return "geom";
        default: return "glsl";
    }
}

void snapshotShader(GLuint name) {
    const auto var = variableName(ObjectKind::SHADER, name);
    const auto& shaders = knowledge().shaders;
    auto it = shaders.find(name);
    if (it == shaders.end()) {
        setup("// {}: the source is unknown (created before gntrace hooks)"_format(var));
        return;
    }
    auto file = "shaders/{}.{}"_format(var, shaderExtension(it->second.type));
    try {
        (capture()->options.directory / "shaders").makeDirs();
        AFileOutputStream(capture()->options.directory / AString(file))
            .write(it->second.source.data(), it->second.source.size());
    } catch (const AException& e) {
        failCapture("write the source of a shader", e);
    }
    capture()->functions.insert("glCreateShader");
    setup("{} = glCreateShader({});"_format(var, enumName(it->second.type)));
    setup("shaderSource({}, \"{}\");"_format(var, file));
    Call("glCompileShader").raw(var).write();
}

void snapshotProgram(GLuint name) {
    const auto var = variableName(ObjectKind::PROGRAM, name);
    capture()->setup += "\n    // {}{}\n"_format(var, label(GL_PROGRAM, name));
    capture()->functions.insert("glCreateProgram");
    setup("{} = glCreateProgram();"_format(var));

    // the shaders it was linked with, which may be deleted already
    const auto it = knowledge().programSources.find(name);
    if (it == knowledge().programSources.end()) {
        setup("// {}: the shaders are unknown (linked before gntrace hooks)"_format(var));
    } else {
        try {
            (capture()->options.directory / "shaders").makeDirs();
            for (auto function : { "glCreateShader", "glCompileShader", "glAttachShader" }) {
                capture()->functions.insert(function);
            }
            for (std::size_t i = 0; i < it->second.size(); ++i) {
                const auto& shader = it->second[i];
                auto file = "shaders/{}_{}.{}"_format(var, i, shaderExtension(shader.type));
                AFileOutputStream(capture()->options.directory / file).write(shader.source.data(), shader.source.size());
                setup("{{ // {}"_format(file));
                setup("    GLuint shader = glCreateShader({});"_format(enumName(shader.type)));
                setup("    shaderSource(shader, \"{}\");"_format(file));
                setup("    glCompileShader(shader);");
                setup("    glAttachShader({}, shader);"_format(var));
                setup("}");
            }
        } catch (const AException& e) {
            failCapture("write the sources of a program", e);
        }
    }

    // the locations the application has, whether bound explicitly or assigned by the driver
    GLint attributes = 0;
    glGetProgramiv(name, GL_ACTIVE_ATTRIBUTES, &attributes);
    for (GLint i = 0; i < attributes; ++i) {
        char buffer[256];
        GLsizei length = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveAttrib(name, GLuint(i), sizeof(buffer), &length, &size, &type, buffer);
        AString attribute(buffer, length);
        auto location = glGetAttribLocation(name, attribute.c_str());
        if (location < 0 || attribute.starts_with("gl_")) {
            continue;
        }
        Call("glBindAttribLocation").raw(var).i(location).raw("\"{}\""_format(attribute)).write();
    }
    Call("glLinkProgram").raw(var).write();

    // uniform block bindings: set by glUniformBlockBinding, unless the shader has layout(binding = N)
    GLint blocks = 0;
    if (glGetActiveUniformBlockiv) {
        glGetProgramiv(name, GL_ACTIVE_UNIFORM_BLOCKS, &blocks);
    }
    for (GLint i = 0; i < blocks; ++i) {
        std::array<char, 256> buffer {};
        GLsizei length = 0;
        glGetActiveUniformBlockName(name, GLuint(i), GLsizei(buffer.size()), &length, buffer.data());
        GLint binding = 0;
        glGetActiveUniformBlockiv(name, GLuint(i), GL_UNIFORM_BLOCK_BINDING, &binding);
        capture()->functions.insert("glGetUniformBlockIndex");
        Call("glUniformBlockBinding").raw(var)
            .raw("glGetUniformBlockIndex({}, \"{}\")"_format(var, AStringView(buffer.data(), length)))
            .u(GLuint(binding)).write();
    }

    // uniform values
    GLint uniforms = 0;
    glGetProgramiv(name, GL_ACTIVE_UNIFORMS, &uniforms);
    bool used = false;
    for (GLint i = 0; i < uniforms; ++i) {
        char buffer[256];
        GLsizei length = 0;
        GLint size = 0;
        GLenum type = 0;
        glGetActiveUniform(name, GLuint(i), sizeof(buffer), &length, &size, &type, buffer);
        AString base(buffer, length);
        if (base.ends_with("[0]")) {
            base.resize(base.size() - 3);
        }
        for (GLint element = 0; element < size; ++element) {
            auto uniformName = size > 1 ? "{}[{}]"_format(base, element) : base;
            auto location = glGetUniformLocation(name, uniformName.c_str());
            if (location < 0) {
                continue;
            }
            capture()->uniformNames[name][location] = uniformName;
            if (!used) {
                Call("glUseProgram").raw(var).write();
                used = true;
            }
            auto ref = "uniform({}, \"{}\")"_format(var, uniformName);
            float f[16] {};
            GLint iv[4] {};
            GLuint uv[4] {};
            auto floats = [&](int count) {
                glGetUniformfv(name, location, f);
                auto call = Call("glUniform{}f"_format(count));
                call.raw(ref);
                for (int k = 0; k < count; ++k) {
                    call.f(f[k]);
                }
                call.write();
            };
            auto ints = [&](int count) {
                glGetUniformiv(name, location, iv);
                auto call = Call("glUniform{}i"_format(count));
                call.raw(ref);
                for (int k = 0; k < count; ++k) {
                    call.i(iv[k]);
                }
                call.write();
            };
            auto uints = [&](int count) {
                glGetUniformuiv(name, location, uv);
                auto call = Call("glUniform{}ui"_format(count));
                call.raw(ref);
                for (int k = 0; k < count; ++k) {
                    call.u(uv[k]);
                }
                call.write();
            };
            auto matrix = [&](int n) {
                glGetUniformfv(name, location, f);
                AString values;
                for (int k = 0; k < n * n; ++k) {
                    values += (k ? ", " : "") + floatLiteral(f[k]);
                }
                Call("glUniformMatrix{}fv"_format(n)).raw(ref).i(1).b(GL_FALSE)
                    .raw("std::array<GLfloat, {}> {{ {} }}.data()"_format(n * n, values)).write();
            };
            switch (type) {
                case GL_FLOAT: floats(1); break;
                case GL_FLOAT_VEC2: floats(2); break;
                case GL_FLOAT_VEC3: floats(3); break;
                case GL_FLOAT_VEC4: floats(4); break;
                case GL_INT_VEC2: case GL_BOOL_VEC2: ints(2); break;
                case GL_INT_VEC3: case GL_BOOL_VEC3: ints(3); break;
                case GL_INT_VEC4: case GL_BOOL_VEC4: ints(4); break;
                case GL_UNSIGNED_INT: uints(1); break;
                case GL_UNSIGNED_INT_VEC2: uints(2); break;
                case GL_UNSIGNED_INT_VEC3: uints(3); break;
                case GL_UNSIGNED_INT_VEC4: uints(4); break;
                case GL_FLOAT_MAT2: matrix(2); break;
                case GL_FLOAT_MAT3: matrix(3); break;
                case GL_FLOAT_MAT4: matrix(4); break;
                default: ints(1); break;   // int, bool and samplers
            }
        }
    }
}

void snapshotFramebuffer(GLuint name) {
    const auto var = variableName(ObjectKind::FRAMEBUFFER, name);
    GLint prevDraw = 0, prevRead = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
    glBindFramebuffer(GL_FRAMEBUFFER, name);
    AUI_DEFER {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(prevDraw));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(prevRead));
    };

    struct Attachment {
        GLenum point;
        GLint type, object, level, layer;
    };
    std::vector<Attachment> attachments;
    GLint maxColor = 1;
    glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS, &maxColor);
    std::vector<GLenum> points;
    for (GLint i = 0; i < std::min(maxColor, 8); ++i) {
        points.push_back(GL_COLOR_ATTACHMENT0 + i);
    }
    points.push_back(GL_DEPTH_ATTACHMENT);
    points.push_back(GL_STENCIL_ATTACHMENT);
    for (auto point : points) {
        Attachment a { point, GL_NONE, 0, 0, 0 };
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, point, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &a.type);
        if (a.type == GL_NONE) {
            continue;
        }
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, point, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &a.object);
        if (a.type == GL_TEXTURE) {
            glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, point, GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,
                                                  &a.level);
            glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, point, GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LAYER,
                                                  &a.layer);
        }
        attachments.push_back(a);
    }
    GLint drawBuffer = GL_COLOR_ATTACHMENT0, readBuffer = GL_COLOR_ATTACHMENT0;
    glGetIntegerv(GL_DRAW_BUFFER0, &drawBuffer);
    glGetIntegerv(GL_READ_BUFFER, &readBuffer);

    std::vector<AString> refs;
    for (const auto& a : attachments) {
        refs.push_back(objectRef(a.type == GL_TEXTURE ? ObjectKind::TEXTURE : ObjectKind::RENDERBUFFER, GLuint(a.object)));
    }

    capture()->setup += "\n    // {}{}\n"_format(var, label(GL_FRAMEBUFFER, name));
    Call("glGenFramebuffers").raw("1").raw("&" + var).write();
    Call("glBindFramebuffer").e(GL_FRAMEBUFFER).raw(var).write();
    for (std::size_t i = 0; i < attachments.size(); ++i) {
        const auto& a = attachments[i];
        if (a.type == GL_RENDERBUFFER) {
            Call("glFramebufferRenderbuffer").e(GL_FRAMEBUFFER).e(a.point).e(GL_RENDERBUFFER).raw(refs[i]).write();
            continue;
        }
        auto target = textureTarget(GLuint(a.object));
        if (target == GL_TEXTURE_2D_ARRAY || target == GL_TEXTURE_3D) {
            Call("glFramebufferTextureLayer").e(GL_FRAMEBUFFER).e(a.point).raw(refs[i]).i(a.level).i(a.layer).write();
        } else {
            Call("glFramebufferTexture2D").e(GL_FRAMEBUFFER).e(a.point).e(target).raw(refs[i]).i(a.level).write();
        }
    }
    if (drawBuffer != GL_COLOR_ATTACHMENT0) {
        Call("glDrawBuffers").i(1).raw("std::array<GLenum, 1> {{ {} }}.data()"_format(enumName(drawBuffer))).write();
    }
    if (readBuffer != GL_COLOR_ATTACHMENT0) {
        Call("glReadBuffer").e(GLenum(readBuffer)).write();
    }
}

void snapshotRenderbuffer(GLuint name) {
    const auto var = variableName(ObjectKind::RENDERBUFFER, name);
    GLint prev = 0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &prev);
    glBindRenderbuffer(GL_RENDERBUFFER, name);
    AUI_DEFER { glBindRenderbuffer(GL_RENDERBUFFER, GLuint(prev)); };
    GLint width = 0, height = 0, format = 0, samples = 0;
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &width);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &height);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_INTERNAL_FORMAT, &format);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &samples);
    capture()->setup += "\n    // {}: {}x{}{}\n"_format(var, width, height, label(GL_RENDERBUFFER, name));
    Call("glGenRenderbuffers").raw("1").raw("&" + var).write();
    Call("glBindRenderbuffer").e(GL_RENDERBUFFER).raw(var).write();
    if (width > 0) {
        Call("glRenderbufferStorageMultisample").e(GL_RENDERBUFFER).i(samples).e(GLenum(format)).i(width).i(height)
            .comment("content is not captured").write();
    }
}

void snapshotVertexArray(GLuint name) {
    const auto var = variableName(ObjectKind::VERTEX_ARRAY, name);
    GLint prev = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prev);
    glBindVertexArray(name);
    AUI_DEFER { glBindVertexArray(GLuint(prev)); };

    struct Attribute {
        GLuint index;
        GLint enabled, size, type, normalized, integer, stride, buffer, divisor;
        void* pointer;
    };
    std::vector<Attribute> attributes;
    GLint maxAttributes = 16;
    glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &maxAttributes);
    for (GLuint i = 0; i < GLuint(std::min(maxAttributes, 32)); ++i) {
        Attribute a { i };
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &a.enabled);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &a.buffer);
        if (!a.enabled && !a.buffer) {
            continue;
        }
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_SIZE, &a.size);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_TYPE, &a.type);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &a.normalized);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_INTEGER, &a.integer);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &a.stride);
        glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_DIVISOR, &a.divisor);
        glGetVertexAttribPointerv(i, GL_VERTEX_ATTRIB_ARRAY_POINTER, &a.pointer);
        attributes.push_back(a);
    }
    GLint elements = 0;
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &elements);

    const auto elementsRef = objectRef(ObjectKind::BUFFER, GLuint(elements));
    std::vector<AString> buffers;
    for (const auto& a : attributes) {
        buffers.push_back(objectRef(ObjectKind::BUFFER, GLuint(a.buffer)));
    }

    // separate attribute format (GL 4.3): attributes read from bindings, which hold the buffers
    struct Binding {
        GLuint index;
        GLint stride, divisor;
        GLint64 offset;
        AString buffer;
    };
    std::vector<Binding> bindings;
    const bool separateFormat = GLAD_GL_VERSION_4_3;
    if (separateFormat) {
        GLint maxBindings = 16;
        glGetIntegerv(GL_MAX_VERTEX_ATTRIB_BINDINGS, &maxBindings);
        for (GLuint i = 0; i < GLuint(std::min(maxBindings, 32)); ++i) {
            GLint buffer = 0;
            Binding b { i };
            glGetIntegeri_v(GL_VERTEX_BINDING_BUFFER, i, &buffer);
            glGetIntegeri_v(GL_VERTEX_BINDING_STRIDE, i, &b.stride);
            glGetIntegeri_v(GL_VERTEX_BINDING_DIVISOR, i, &b.divisor);
            glGetInteger64i_v(GL_VERTEX_BINDING_OFFSET, i, &b.offset);
            if (buffer == 0 && b.divisor == 0) {
                continue;
            }
            b.buffer = objectRef(ObjectKind::BUFFER, GLuint(buffer));
            bindings.push_back(std::move(b));
        }
    }

    capture()->setup += "\n    // {}{}\n"_format(var, label(GL_VERTEX_ARRAY, name));
    Call("glGenVertexArrays").raw("1").raw("&" + var).write();
    Call("glBindVertexArray").raw(var).write();
    if (elements) {
        Call("glBindBuffer").e(GL_ELEMENT_ARRAY_BUFFER).raw(elementsRef).write();
    }
    if (separateFormat) {
        for (const auto& a : attributes) {
            GLint binding = 0, relativeOffset = 0;
            glGetVertexAttribiv(a.index, GL_VERTEX_ATTRIB_BINDING, &binding);
            glGetVertexAttribiv(a.index, GL_VERTEX_ATTRIB_RELATIVE_OFFSET, &relativeOffset);
            if (a.integer) {
                Call("glVertexAttribIFormat").u(a.index).i(a.size).e(GLenum(a.type)).u(GLuint(relativeOffset)).write();
            } else {
                Call("glVertexAttribFormat").u(a.index).i(a.size).e(GLenum(a.type)).b(GLboolean(a.normalized))
                    .u(GLuint(relativeOffset)).write();
            }
            Call("glVertexAttribBinding").u(a.index).u(GLuint(binding)).write();
            if (a.enabled) {
                Call("glEnableVertexAttribArray").u(a.index).write();
            }
        }
        for (const auto& b : bindings) {
            Call("glBindVertexBuffer").u(b.index).raw(b.buffer).i(b.offset).i(b.stride).write();
            if (b.divisor) {
                Call("glVertexBindingDivisor").u(b.index).u(GLuint(b.divisor)).write();
            }
        }
        return;
    }
    for (std::size_t i = 0; i < attributes.size(); ++i) {
        const auto& a = attributes[i];
        if (a.buffer) {
            Call("glBindBuffer").e(GL_ARRAY_BUFFER).raw(buffers[i]).write();
            auto offset = "offset({})"_format(reinterpret_cast<std::uintptr_t>(a.pointer));
            if (a.integer) {
                Call("glVertexAttribIPointer").u(a.index).i(a.size).e(GLenum(a.type)).i(a.stride).raw(offset).write();
            } else {
                Call("glVertexAttribPointer").u(a.index).i(a.size).e(GLenum(a.type)).b(GLboolean(a.normalized))
                    .i(a.stride).raw(offset).write();
            }
        }
        if (a.enabled) {
            Call("glEnableVertexAttribArray").u(a.index).write();
        }
        if (a.divisor) {
            Call("glVertexAttribDivisor").u(a.index).u(GLuint(a.divisor)).write();
        }
    }
}

void snapshotSampler(GLuint name) {
    const auto var = variableName(ObjectKind::SAMPLER, name);
    capture()->setup += "\n    // {}{}\n"_format(var, label(GL_SAMPLER, name));
    Call("glGenSamplers").raw("1").raw("&" + var).write();

    struct Param {
        GLenum name;
        GLint defaultValue;
    };
    static constexpr Param ENUMS[] = {
        { GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR },
        { GL_TEXTURE_MAG_FILTER, GL_LINEAR },
        { GL_TEXTURE_WRAP_S, GL_REPEAT },
        { GL_TEXTURE_WRAP_T, GL_REPEAT },
        { GL_TEXTURE_WRAP_R, GL_REPEAT },
        { GL_TEXTURE_COMPARE_MODE, GL_NONE },
        { GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL },
    };
    for (const auto& param : ENUMS) {
        GLint value = param.defaultValue;
        glGetSamplerParameteriv(name, param.name, &value);
        if (value != param.defaultValue) {
            Call("glSamplerParameteri").raw(var).e(param.name).e(GLenum(value)).write();
        }
    }

    struct FloatParam {
        GLenum name;
        GLfloat defaultValue;
    };
    static constexpr FloatParam FLOATS[] = {
        { GL_TEXTURE_MIN_LOD, -1000.f },
        { GL_TEXTURE_MAX_LOD, 1000.f },
    };
    for (const auto& param : FLOATS) {
        GLfloat value = param.defaultValue;
        glGetSamplerParameterfv(name, param.name, &value);
        if (value != param.defaultValue) {
            Call("glSamplerParameterf").raw(var).e(param.name).f(value).write();
        }
    }
}

void snapshot(ObjectKind kind, GLuint name) {
    switch (kind) {
        case ObjectKind::TEXTURE: snapshotTexture(name); break;
        case ObjectKind::BUFFER: snapshotBuffer(name); break;
        case ObjectKind::PROGRAM: snapshotProgram(name); break;
        case ObjectKind::SHADER: snapshotShader(name); break;
        case ObjectKind::FRAMEBUFFER: snapshotFramebuffer(name); break;
        case ObjectKind::RENDERBUFFER: snapshotRenderbuffer(name); break;
        case ObjectKind::VERTEX_ARRAY: snapshotVertexArray(name); break;
        case ObjectKind::SAMPLER: snapshotSampler(name); break;
    }
}

}   // namespace

// global state ---------------------------------------------------------------------------------------------------------

void detail::snapshotState() {
    InternalScope internal;
    SectionScope section(Section::STATE);
    const bool desktop = GLAD_GL_VERSION_2_0;

    auto geti = [](GLenum pname) {
        GLint v = 0;
        glGetIntegerv(pname, &v);
        return v;
    };
    auto getf = [](GLenum pname) {
        GLfloat v = 0;
        glGetFloatv(pname, &v);
        return v;
    };

    GLint box[4];
    glGetIntegerv(GL_VIEWPORT, box);
    Call("glViewport").i(box[0]).i(box[1]).i(box[2]).i(box[3]).write();
    glGetIntegerv(GL_SCISSOR_BOX, box);
    Call("glScissor").i(box[0]).i(box[1]).i(box[2]).i(box[3]).write();

    std::vector<GLenum> caps = { GL_BLEND, GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE,
                                 GL_POLYGON_OFFSET_FILL, GL_SAMPLE_ALPHA_TO_COVERAGE, GL_DITHER, GL_RASTERIZER_DISCARD };
    if (desktop) {
        caps.insert(caps.end(), { GL_FRAMEBUFFER_SRGB, GL_MULTISAMPLE, GL_PROGRAM_POINT_SIZE, GL_PRIMITIVE_RESTART });
    }
    for (auto cap : caps) {
        Call(glIsEnabled(cap) ? "glEnable" : "glDisable").e(cap).write();
    }

    Call("glBlendFuncSeparate")
        .e(geti(GL_BLEND_SRC_RGB), EnumKind::BLEND_FACTOR).e(geti(GL_BLEND_DST_RGB), EnumKind::BLEND_FACTOR)
        .e(geti(GL_BLEND_SRC_ALPHA), EnumKind::BLEND_FACTOR).e(geti(GL_BLEND_DST_ALPHA), EnumKind::BLEND_FACTOR)
        .write();
    Call("glBlendEquationSeparate").e(geti(GL_BLEND_EQUATION_RGB)).e(geti(GL_BLEND_EQUATION_ALPHA)).write();
    GLfloat color[4];
    glGetFloatv(GL_BLEND_COLOR, color);
    Call("glBlendColor").f(color[0]).f(color[1]).f(color[2]).f(color[3]).write();
    GLboolean mask[4];
    glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    Call("glColorMask").b(mask[0]).b(mask[1]).b(mask[2]).b(mask[3]).write();
    glGetBooleanv(GL_DEPTH_WRITEMASK, mask);
    Call("glDepthMask").b(mask[0]).write();
    Call("glDepthFunc").e(geti(GL_DEPTH_FUNC)).write();
    Call("glStencilFuncSeparate").e(GL_FRONT).e(geti(GL_STENCIL_FUNC)).i(geti(GL_STENCIL_REF))
        .u(GLuint(geti(GL_STENCIL_VALUE_MASK))).write();
    Call("glStencilFuncSeparate").e(GL_BACK).e(geti(GL_STENCIL_BACK_FUNC)).i(geti(GL_STENCIL_BACK_REF))
        .u(GLuint(geti(GL_STENCIL_BACK_VALUE_MASK))).write();
    Call("glStencilOpSeparate").e(GL_FRONT).e(geti(GL_STENCIL_FAIL)).e(geti(GL_STENCIL_PASS_DEPTH_FAIL))
        .e(geti(GL_STENCIL_PASS_DEPTH_PASS)).write();
    Call("glStencilOpSeparate").e(GL_BACK).e(geti(GL_STENCIL_BACK_FAIL)).e(geti(GL_STENCIL_BACK_PASS_DEPTH_FAIL))
        .e(geti(GL_STENCIL_BACK_PASS_DEPTH_PASS)).write();
    Call("glStencilMaskSeparate").e(GL_FRONT).u(GLuint(geti(GL_STENCIL_WRITEMASK))).write();
    Call("glStencilMaskSeparate").e(GL_BACK).u(GLuint(geti(GL_STENCIL_BACK_WRITEMASK))).write();
    Call("glCullFace").e(geti(GL_CULL_FACE_MODE)).write();
    Call("glFrontFace").e(geti(GL_FRONT_FACE)).write();
    glGetFloatv(GL_COLOR_CLEAR_VALUE, color);
    Call("glClearColor").f(color[0]).f(color[1]).f(color[2]).f(color[3]).write();
    if (desktop) {
        Call("glClearDepth").d(getf(GL_DEPTH_CLEAR_VALUE)).write();
    } else {
        Call("glClearDepthf").f(getf(GL_DEPTH_CLEAR_VALUE)).write();
    }
    Call("glClearStencil").i(geti(GL_STENCIL_CLEAR_VALUE)).write();
    Call("glPolygonOffset").f(getf(GL_POLYGON_OFFSET_FACTOR)).f(getf(GL_POLYGON_OFFSET_UNITS)).write();
    for (auto pname : { GL_UNPACK_ALIGNMENT, GL_UNPACK_ROW_LENGTH, GL_UNPACK_IMAGE_HEIGHT, GL_UNPACK_SKIP_PIXELS,
                        GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_IMAGES, GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH }) {
        Call("glPixelStorei").e(pname).i(geti(pname)).write();
    }

    // bindings
    std::vector<GLenum> targets = { GL_TEXTURE_2D, GL_TEXTURE_2D_ARRAY, GL_TEXTURE_3D, GL_TEXTURE_CUBE_MAP };
    if (desktop) {
        targets.insert(targets.end(), { GL_TEXTURE_1D, GL_TEXTURE_RECTANGLE, GL_TEXTURE_2D_MULTISAMPLE });
    }
    const auto activeTexture = geti(GL_ACTIVE_TEXTURE);
    const auto units = std::min(geti(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS), 32);
    for (GLint unit = 0; unit < units; ++unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        bool activated = false;
        for (auto target : targets) {
            auto texture = GLuint(geti(bindingOf(target)));
            if (texture == 0) {
                continue;
            }
            knowledge().textureTargets.try_emplace(texture, target);
            if (!activated) {
                Call("glActiveTexture").e(GL_TEXTURE0 + unit).write();
                activated = true;
            }
            Call("glBindTexture").e(target).obj(ObjectKind::TEXTURE, texture).write();
        }
        if (glBindSampler) {
            if (auto sampler = GLuint(geti(GL_SAMPLER_BINDING))) {
                Call("glBindSampler").u(GLuint(unit)).obj(ObjectKind::SAMPLER, sampler).write();
            }
        }
    }
    glActiveTexture(activeTexture);
    Call("glActiveTexture").e(activeTexture).write();

    Call("glBindVertexArray").obj(ObjectKind::VERTEX_ARRAY, geti(GL_VERTEX_ARRAY_BINDING)).write();
    for (auto [target, binding] : { std::pair { GL_ARRAY_BUFFER, GL_ARRAY_BUFFER_BINDING },
                                    { GL_COPY_READ_BUFFER, GL_COPY_READ_BUFFER_BINDING },
                                    { GL_COPY_WRITE_BUFFER, GL_COPY_WRITE_BUFFER_BINDING },
                                    { GL_PIXEL_UNPACK_BUFFER, GL_PIXEL_UNPACK_BUFFER_BINDING },
                                    { GL_PIXEL_PACK_BUFFER, GL_PIXEL_PACK_BUFFER_BINDING },
                                    { GL_UNIFORM_BUFFER, GL_UNIFORM_BUFFER_BINDING } }) {
        Call("glBindBuffer").e(target).obj(ObjectKind::BUFFER, geti(binding)).write();
    }
    Call("glBindRenderbuffer").e(GL_RENDERBUFFER).obj(ObjectKind::RENDERBUFFER, geti(GL_RENDERBUFFER_BINDING)).write();
    Call("glBindFramebuffer").e(GL_DRAW_FRAMEBUFFER).obj(ObjectKind::FRAMEBUFFER, geti(GL_DRAW_FRAMEBUFFER_BINDING))
        .write();
    Call("glBindFramebuffer").e(GL_READ_FRAMEBUFFER).obj(ObjectKind::FRAMEBUFFER, geti(GL_READ_FRAMEBUFFER_BINDING))
        .write();
    Call("glUseProgram").obj(ObjectKind::PROGRAM, geti(GL_CURRENT_PROGRAM)).write();
}
