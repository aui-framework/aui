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

#include <map>
#include <memory>
#include <set>
#include <AUI/Common/AString.h>
#include <unordered_map>
#include <vector>
#include <glm/glm.hpp>
#include <AUI/IO/APath.h>
#include <AUI/Common/AByteBufferView.h>
#include "GlTrace.h"
#include "GlTraceRecorder.h"

/**
 * Internals of gntrace shared by the recorder, the hooks and the writer.
 */
namespace aui::gntrace::detail {

/**
 * What permanent hooks learn during the whole life of the context.
 */
struct Knowledge {
    struct Shader {
        GLenum type = 0;
        AString source;
    };
    std::unordered_map<GLuint, Shader> shaders;
    /// shaders attached to a program now
    std::unordered_map<GLuint, std::vector<GLuint>> programShaders;
    /// copies of the shaders a program was linked with: applications delete shaders after linking, and their names are
    /// reused for other shaders
    std::unordered_map<GLuint, std::vector<Shader>> programSources;
    std::unordered_map<GLuint, GLenum> textureTargets;
    std::map<std::pair<GLenum, GLuint>, AString> labels;
};

Knowledge& knowledge();

enum class Section { SETUP, STATE, FRAME };

struct Capture {
    CaptureOptions options;
    glm::uvec2 framebufferSize{};

    AString setup;
    AString state;
    AString frame;
    int frameIndent = 1;

    /// objects that exist in the trace: snapshotted, or created by the frame
    std::set<std::pair<ObjectKind, GLuint>> objects;
    std::set<AString> functions;
    std::map<AString, std::uint32_t> enums;
    std::map<GLuint, std::map<GLint, AString>> uniformNames;

    struct Mapping {
        GLintptr offset;
        GLsizeiptr length;
        void* pointer;
        bool write;
    };
    std::map<GLenum, Mapping> mappings;

    int blobs = 0;
    int draws = 0;
    int unsupported = 0;
    int errors = 0;
};

/**
 * The capture in progress; null when nothing is captured.
 */
Capture* capture();

AString& sectionText(Section section);

/**
 * Runs GL calls of the recorder itself: the hooks pass them through without recording.
 */
class InternalScope {
public:
    InternalScope() noexcept : mPrev(std::exchange(gCapturing, false)) {}
    ~InternalScope() { gCapturing = mPrev; }
    InternalScope(const InternalScope&) = delete;

private:
    bool mPrev;
};

/**
 * Name of the variable of an object in the trace; makes sure the object exists in the trace.
 */
AString objectRef(ObjectKind kind, GLuint name);
AString variableName(ObjectKind kind, GLuint name);

/**
 * Marks an object as created by the frame: it is not snapshotted.
 */
void objectCreated(ObjectKind kind, GLuint name);

AString enumName(GLenum value, EnumKind kind = EnumKind::GENERAL);
AString floatLiteral(double value);

/**
 * Writes client memory to blobs/NNNN.bin; returns the expression that loads it in the trace.
 */
AString blob(AByteBufferView data);

/**
 * Annotates the last call of the application with the GL error it raised, if any.
 */
void checkApplicationError();

AString uniformRef(GLuint program, GLint location);
void forgetUniforms(GLuint program);

/**
 * Bytes a glTexImage*-like call reads from client memory with the current unpack state.
 */
std::size_t unpackSize(GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type);

/**
 * Target of a texture: the one it was bound to, or found by probing; 0 if the name is not a texture yet.
 */
GLenum textureTarget(GLuint texture);

void snapshotState();
void writeTrace(const APath& directory);

void installCaptureHooks();
void uninstallCaptureHooks();

/**
 * Size of the color attachment 0 of the bound draw framebuffer.
 */
glm::uvec2 drawTargetSize();

/**
 * Reads the color attachment 0 of the bound draw framebuffer, top row first.
 */
std::vector<std::uint8_t> readDrawTarget(glm::uvec2 size);

void writePng(const APath& path, const void* pixels, glm::uvec2 size, int channels);

}   // namespace aui::gntrace::detail
