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

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <AUI/Common/AString.h>
#include <AUI/Render/ARender/GL/gl.h>

/**
 * Recording side of gntrace, used by the GL hooks. See GlTrace.h.
 */
namespace aui::gntrace {

enum class ObjectKind { TEXTURE, BUFFER, PROGRAM, SHADER, FRAMEBUFFER, RENDERBUFFER, VERTEX_ARRAY, SAMPLER };

enum class EnumKind {
    GENERAL,
    PRIMITIVE,
    BLEND_FACTOR,
    /// a parameter passed as GLint (glTexParameteri): an enum or a number, depending on the parameter name before it
    INT_PARAM,
};

enum class BitsKind { BUFFER, OTHER };

namespace detail {
extern bool gCapturing;
}

/**
 * Whether the current frame is being captured. The hooks of non-permanent functions are installed only for the
 * captured frame, so this is true for them anyway; permanent hooks check it.
 */
[[nodiscard]]
inline bool capturing() noexcept {
    return detail::gCapturing;
}

/**
 * Called after each command that changes pixels: numbers it and takes the snapshot of the target, if requested.
 */
void afterDraw();

/**
 * One call written to trace.h as a C++ statement. Arguments are appended in order.
 */
class Call {
public:
    explicit Call(AStringView function);

    Call& e(GLenum value, EnumKind kind = EnumKind::GENERAL);
    Call& b(GLboolean value);
    Call& bits(GLbitfield value, BitsKind kind);
    Call& i(long long value);
    Call& u(unsigned long long value);
    Call& f(double value);
    Call& d(double value);

    /**
     * An object name; the object is snapshotted (its state before the frame goes to the setup of the trace) when it is
     * met the first time.
     */
    Call& obj(ObjectKind kind, GLuint name);

    /**
     * A uniform location of the current program, written as a lookup by name: locations differ between drivers.
     */
    Call& loc(GLint location);
    Call& loc(GLuint program, GLint location);

    /**
     * Argument as is.
     */
    Call& raw(AStringView text);

    /**
     * Text for the comment after the statement.
     */
    Call& comment(AStringView text);

    /**
     * The moment of the call on the timeline, for a call written after the real one (by default, the construction of
     * Call is the moment).
     */
    Call& at(std::chrono::steady_clock::time_point start);

    /**
     * Time the real call took (a wait on a sync object): goes to the comment and to timeline.csv.
     */
    Call& took(std::chrono::steady_clock::duration duration);

    /**
     * Writes the statement as `variable = function(...);`.
     */
    Call& assignTo(AStringView variable);

    /**
     * Writes the statement. A call of the frame goes to the timeline (timeline.csv) and gets its moment in the comment.
     */
    void write();

    /**
     * Writes the call as a comment: the trace can't represent its arguments.
     */
    void unsupported();

    /**
     * Writes the call as a comment that is not replayed (an argument is from before the frame), with its moment.
     */
    void writeComment();

private:
    AString mFunction;
    AString mArgs;
    AString mComment;
    /// the last enum argument, i.e., the parameter name of glTexParameteri
    GLenum mLastEnum = 0;
    /// when the application made the call
    std::chrono::steady_clock::time_point mStart;
    /// construction: the time from it until write() is the time of gntrace
    std::chrono::steady_clock::time_point mRecordStart;
    std::optional<std::chrono::steady_clock::duration> mTook;
    AString mAssignTo;

    /// puts the call on the timeline and its moment to the comment; false for a call that is not of the frame
    bool addToTimeline();
    void endRecording();

    void separator();
};

namespace detail {

struct HookEntry {
    const char* name;
    void** glad;
    void** real;
    void* hook;
    /// calls the glad pointer; given to GL code with its own loader (regfx), so the hooks see its calls
    void* forward;
    bool permanent;
};

struct FunctionSignature {
    const char* name;
    const char* returns;
    const char* args;
};

struct EnumName {
    std::uint32_t value;
    const char* name;
};

extern const HookEntry HOOKS[];
extern const std::size_t HOOKS_COUNT;
extern const FunctionSignature SIGNATURES[];
extern const std::size_t SIGNATURES_COUNT;
extern const EnumName ENUMS[];
extern const std::size_t ENUMS_COUNT;

}   // namespace detail
}   // namespace aui::gntrace
