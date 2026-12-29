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

// Hooks of the functions whose arguments point to memory or that need special treatment; the rest is generated
// (GlTraceHooks.gen.cpp).

#include <cstring>
#include <fmt/format.h>
#include "GlTraceHooks.gen.h"
#include "GlTraceState.h"
#include <AUI/IO/AFileOutputStream.h>

using namespace aui::gntrace;
using namespace aui::gntrace::detail;

namespace {

AByteBufferView view(const void* data, std::size_t size) {
    return { reinterpret_cast<const char*>(data), size };
}

template <typename T>
AString array(const T* values, std::size_t count, AStringView type) {
    AString text = "std::array<{}, {}> {{ "_format(type, count);
    for (std::size_t i = 0; i < count; ++i) {
        if (i) {
            text += ", ";
        }
        if constexpr (std::is_floating_point_v<T>) {
            text += floatLiteral(values[i]);
        } else if constexpr (std::is_same_v<T, GLenum>) {
            text += enumName(values[i]);
        } else {
            text += std::to_string(values[i]);
        }
    }
    return text + " }.data()";
}

/// values of a glUniform*v call: inline when short, a blob otherwise
template <typename T>
AString values(const T* data, std::size_t count, AStringView type) {
    if (count <= 64) {
        return array(data, count, type);
    }
    return "static_cast<const {}*>({})"_format(type, blob(view(data, count * sizeof(T))));
}

bool boundTo(GLenum binding) {
    GLint value = 0;
    glGetIntegerv(binding, &value);
    return value != 0;
}

AString offsetOrBlob(const void* pointer, GLenum binding, std::size_t size) {
    if (boundTo(binding)) {
        return "offset({})"_format(reinterpret_cast<std::uintptr_t>(pointer));
    }
    if (pointer == nullptr) {
        return "nullptr";
    }
    return blob(view(pointer, size));
}

AString pixels(const void* pointer, GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type) {
    return offsetOrBlob(pointer, GL_PIXEL_UNPACK_BUFFER_BINDING, unpackSize(width, height, depth, format, type));
}

std::size_t indexSize(GLenum type) {
    switch (type) {
        case GL_UNSIGNED_BYTE: return 1;
        case GL_UNSIGNED_SHORT: return 2;
        default: return 4;
    }
}

AString indices(const void* pointer, GLsizei count, GLenum type) {
    return offsetOrBlob(pointer, GL_ELEMENT_ARRAY_BUFFER_BINDING, std::size_t(count) * indexSize(type));
}

void gen(AStringView function, ObjectKind kind, GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        objectCreated(kind, names[i]);
        Call(function).raw("1").raw("&" + variableName(kind, names[i])).write();
    }
}

void del(AStringView function, ObjectKind kind, GLsizei n, const GLuint* names) {
    for (GLsizei i = 0; i < n; ++i) {
        if (names[i] != 0) {
            Call(function).raw("1").raw("&" + objectRef(kind, names[i])).write();
        }
    }
}

GLenum mapDefaultBuffer(GLenum buffer) {
    // the replay draws into a framebuffer object instead of the window
    switch (buffer) {
        case GL_BACK:
        case GL_FRONT:
        case GL_BACK_LEFT:
        case GL_FRONT_LEFT:
        case GL_COLOR:
            return GL_COLOR_ATTACHMENT0;
        default:
            return buffer;
    }
}

}   // namespace

namespace aui::gntrace::detail {

// objects --------------------------------------------------------------------------------------------------------------

#define AUI_GNTRACE_GEN_DELETE(Gen, Delete, kind)                         \
    void APIENTRY hook_##Gen(GLsizei n, GLuint* names) {                  \
        real::Gen(n, names);                                              \
        if (capturing()) {                                                \
            gen(#Gen, kind, n, names);                                    \
        }                                                                 \
    }                                                                     \
    void APIENTRY hook_##Delete(GLsizei n, const GLuint* names) {         \
        if (capturing()) {                                                \
            del(#Delete, kind, n, names);                                 \
        }                                                                 \
        real::Delete(n, names);                                           \
    }

AUI_GNTRACE_GEN_DELETE(glGenTextures, glDeleteTextures, ObjectKind::TEXTURE)
AUI_GNTRACE_GEN_DELETE(glGenBuffers, glDeleteBuffers, ObjectKind::BUFFER)
AUI_GNTRACE_GEN_DELETE(glGenFramebuffers, glDeleteFramebuffers, ObjectKind::FRAMEBUFFER)
AUI_GNTRACE_GEN_DELETE(glGenRenderbuffers, glDeleteRenderbuffers, ObjectKind::RENDERBUFFER)
AUI_GNTRACE_GEN_DELETE(glGenVertexArrays, glDeleteVertexArrays, ObjectKind::VERTEX_ARRAY)
AUI_GNTRACE_GEN_DELETE(glGenSamplers, glDeleteSamplers, ObjectKind::SAMPLER)
#undef AUI_GNTRACE_GEN_DELETE

void APIENTRY hook_glBindTexture(GLenum target, GLuint texture) {
    if (texture != 0) {
        knowledge().textureTargets.try_emplace(texture, target);
    }
    if (capturing()) {
        Call("glBindTexture").e(target).obj(ObjectKind::TEXTURE, texture).write();
    }
    real::glBindTexture(target, texture);
}

GLuint APIENTRY hook_glCreateProgram() {
    auto program = real::glCreateProgram();
    if (capturing()) {
        objectCreated(ObjectKind::PROGRAM, program);
        capture()->functions.insert("glCreateProgram");
        sectionText(Section::FRAME) += "{}{} = glCreateProgram();\n"_format(AString(capture()->frameIndent * 4, ' '),
                                                   variableName(ObjectKind::PROGRAM, program));
    }
    return program;
}

GLuint APIENTRY hook_glCreateShader(GLenum type) {
    auto shader = real::glCreateShader(type);
    knowledge().shaders[shader] = { .type = type };
    if (capturing()) {
        objectCreated(ObjectKind::SHADER, shader);
        capture()->functions.insert("glCreateShader");
        sectionText(Section::FRAME) += "{}{} = glCreateShader({});\n"_format(AString(capture()->frameIndent * 4, ' '),
                                                   variableName(ObjectKind::SHADER, shader), enumName(type));
    }
    return shader;
}

void APIENTRY hook_glDeleteProgram(GLuint program) {
    if (capturing() && program) {
        Call("glDeleteProgram").obj(ObjectKind::PROGRAM, program).write();
    }
    real::glDeleteProgram(program);
}

void APIENTRY hook_glDeleteShader(GLuint shader) {
    if (capturing() && shader) {
        Call("glDeleteShader").obj(ObjectKind::SHADER, shader).write();
    }
    real::glDeleteShader(shader);
}

void APIENTRY hook_glShaderSource(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length) {
    AString source;
    for (GLsizei i = 0; i < count; ++i) {
        if (length && length[i] >= 0) {
            source.append(string[i], length[i]);
        } else {
            source.append(string[i]);
        }
    }
    knowledge().shaders[shader].source = source;
    if (capturing()) {
        auto c = capture();
        auto file = "shaders/{}_{}.glsl"_format(variableName(ObjectKind::SHADER, shader), c->blobs++);
        try {
            (c->options.directory / "shaders").makeDirs();
            AFileOutputStream(c->options.directory / AString(file)).write(source.data(), source.size());
            sectionText(Section::FRAME) += "{}shaderSource({}, \"{}\");\n"_format(AString(c->frameIndent * 4, ' '),
                                                       objectRef(ObjectKind::SHADER, shader), file);
        } catch (const AException& e) {
            failCapture("write the source of a shader", e);
        }
    }
    real::glShaderSource(shader, count, string, length);
}

void APIENTRY hook_glCompileShader(GLuint shader) {
    if (capturing()) {
        Call("glCompileShader").obj(ObjectKind::SHADER, shader).write();
    }
    real::glCompileShader(shader);
}

void APIENTRY hook_glAttachShader(GLuint program, GLuint shader) {
    knowledge().programShaders[program].push_back(shader);
    if (capturing()) {
        Call("glAttachShader").obj(ObjectKind::PROGRAM, program).obj(ObjectKind::SHADER, shader).write();
    }
    real::glAttachShader(program, shader);
}

void APIENTRY hook_glDetachShader(GLuint program, GLuint shader) {
    // the program is recreated in the trace from the copies made by glLinkProgram
    std::erase(knowledge().programShaders[program], shader);
    if (capturing()) {
        Call("glDetachShader").obj(ObjectKind::PROGRAM, program).obj(ObjectKind::SHADER, shader).write();
    }
    real::glDetachShader(program, shader);
}

void APIENTRY hook_glLinkProgram(GLuint program) {
    if (capturing()) {
        Call("glLinkProgram").obj(ObjectKind::PROGRAM, program).write();
    }
    real::glLinkProgram(program);
    auto& sources = knowledge().programSources[program];
    sources.clear();
    for (auto shader : knowledge().programShaders[program]) {
        sources.push_back(knowledge().shaders[shader]);
    }
    if (capturing()) {
        forgetUniforms(program);
    }
}

void APIENTRY hook_glBindAttribLocation(GLuint program, GLuint index, const GLchar* name) {
    if (capturing()) {
        Call("glBindAttribLocation").obj(ObjectKind::PROGRAM, program).u(index).raw("\"{}\""_format(name)).write();
    }
    real::glBindAttribLocation(program, index, name);
}

void APIENTRY hook_glBindFragDataLocation(GLuint program, GLuint color, const GLchar* name) {
    if (capturing()) {
        Call("glBindFragDataLocation").obj(ObjectKind::PROGRAM, program).u(color).raw("\"{}\""_format(name))
            .write();
    }
    real::glBindFragDataLocation(program, color, name);
}

// buffers --------------------------------------------------------------------------------------------------------------

void APIENTRY hook_glBufferData(GLenum target, GLsizeiptr size, const void* data, GLenum usage) {
    if (capturing()) {
        Call("glBufferData").e(target).i(size).raw(data ? blob(view(data, size)) : "nullptr").e(usage).write();
    }
    real::glBufferData(target, size, data, usage);
}

void APIENTRY hook_glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void* data) {
    if (capturing()) {
        Call("glBufferSubData").e(target).i(offset).i(size).raw(blob(view(data, size))).write();
    }
    real::glBufferSubData(target, offset, size, data);
}

void* APIENTRY hook_glMapBufferRange(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access) {
    auto pointer = real::glMapBufferRange(target, offset, length, access);
    if (capturing() && pointer) {
        capture()->mappings[target] = { offset, length, pointer, (access & GL_MAP_WRITE_BIT) != 0 };
    }
    return pointer;
}

void* APIENTRY hook_glMapBuffer(GLenum target, GLenum access) {
    auto pointer = real::glMapBuffer(target, access);
    if (capturing() && pointer) {
        GLint size = 0;
        glGetBufferParameteriv(target, GL_BUFFER_SIZE, &size);
        capture()->mappings[target] = { 0, size, pointer, access != GL_READ_ONLY };
    }
    return pointer;
}

GLboolean APIENTRY hook_glUnmapBuffer(GLenum target) {
    if (capturing()) {
        // what the application wrote through the mapping, as an upload
        if (auto it = capture()->mappings.find(target); it != capture()->mappings.end()) {
            const auto& m = it->second;
            if (m.write) {
                Call("glBufferSubData").e(target).i(m.offset).i(m.length).raw(blob(view(m.pointer, m.length)))
                    .comment("written through glMapBufferRange").write();
            }
            capture()->mappings.erase(it);
        }
    }
    return real::glUnmapBuffer(target);
}

// textures -------------------------------------------------------------------------------------------------------------

void APIENTRY hook_glTexImage1D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLint border,
                                GLenum format, GLenum type, const void* data) {
    if (capturing()) {
        Call("glTexImage1D").e(target).i(level).e(GLenum(internalformat)).i(width).i(border).e(format).e(type)
            .raw(pixels(data, width, 1, 1, format, type)).write();
    }
    real::glTexImage1D(target, level, internalformat, width, border, format, type, data);
}

void APIENTRY hook_glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height,
                                GLint border, GLenum format, GLenum type, const void* data) {
    if (capturing()) {
        Call("glTexImage2D").e(target).i(level).e(GLenum(internalformat)).i(width).i(height).i(border).e(format)
            .e(type).raw(pixels(data, width, height, 1, format, type)).write();
    }
    real::glTexImage2D(target, level, internalformat, width, height, border, format, type, data);
}

void APIENTRY hook_glTexImage3D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height,
                                GLsizei depth, GLint border, GLenum format, GLenum type, const void* data) {
    if (capturing()) {
        Call("glTexImage3D").e(target).i(level).e(GLenum(internalformat)).i(width).i(height).i(depth).i(border)
            .e(format).e(type).raw(pixels(data, width, height, depth, format, type)).write();
    }
    real::glTexImage3D(target, level, internalformat, width, height, depth, border, format, type, data);
}

void APIENTRY hook_glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width,
                                   GLsizei height, GLenum format, GLenum type, const void* data) {
    if (capturing()) {
        Call("glTexSubImage2D").e(target).i(level).i(xoffset).i(yoffset).i(width).i(height).e(format).e(type)
            .raw(pixels(data, width, height, 1, format, type)).write();
    }
    real::glTexSubImage2D(target, level, xoffset, yoffset, width, height, format, type, data);
}

void APIENTRY hook_glTexSubImage3D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset,
                                   GLsizei width, GLsizei height, GLsizei depth, GLenum format, GLenum type,
                                   const void* data) {
    if (capturing()) {
        Call("glTexSubImage3D").e(target).i(level).i(xoffset).i(yoffset).i(zoffset).i(width).i(height).i(depth)
            .e(format).e(type).raw(pixels(data, width, height, depth, format, type)).write();
    }
    real::glTexSubImage3D(target, level, xoffset, yoffset, zoffset, width, height, depth, format, type, data);
}

void APIENTRY hook_glCompressedTexImage2D(GLenum target, GLint level, GLenum internalformat, GLsizei width,
                                          GLsizei height, GLint border, GLsizei imageSize, const void* data) {
    if (capturing()) {
        Call("glCompressedTexImage2D").e(target).i(level).e(internalformat).i(width).i(height).i(border).i(imageSize)
            .raw(offsetOrBlob(data, GL_PIXEL_UNPACK_BUFFER_BINDING, imageSize)).write();
    }
    real::glCompressedTexImage2D(target, level, internalformat, width, height, border, imageSize, data);
}

namespace {
std::size_t texParameterCount(GLenum pname) {
    switch (pname) {
        case GL_TEXTURE_BORDER_COLOR:
        case GL_TEXTURE_SWIZZLE_RGBA:
            return 4;
        default:
            return 1;
    }
}
}   // namespace

void APIENTRY hook_glTexParameterfv(GLenum target, GLenum pname, const GLfloat* params) {
    if (capturing()) {
        Call("glTexParameterfv").e(target).e(pname).raw(array(params, texParameterCount(pname), "GLfloat")).write();
    }
    real::glTexParameterfv(target, pname, params);
}

void APIENTRY hook_glTexParameteriv(GLenum target, GLenum pname, const GLint* params) {
    if (capturing()) {
        Call("glTexParameteriv").e(target).e(pname).raw(array(params, texParameterCount(pname), "GLint")).write();
    }
    real::glTexParameteriv(target, pname, params);
}

// uniforms -------------------------------------------------------------------------------------------------------------

#define AUI_GNTRACE_UNIFORM_V(function, T, components)                                              \
    void APIENTRY hook_##function(GLint location, GLsizei count, const T* value) {                  \
        if (capturing()) {                                                                          \
            Call(#function).loc(location).i(count).raw(values(value, count * (components), #T)).write(); \
        }                                                                                           \
        real::function(location, count, value);                                                    \
    }

AUI_GNTRACE_UNIFORM_V(glUniform1fv, GLfloat, 1)
AUI_GNTRACE_UNIFORM_V(glUniform2fv, GLfloat, 2)
AUI_GNTRACE_UNIFORM_V(glUniform3fv, GLfloat, 3)
AUI_GNTRACE_UNIFORM_V(glUniform4fv, GLfloat, 4)
AUI_GNTRACE_UNIFORM_V(glUniform1iv, GLint, 1)
AUI_GNTRACE_UNIFORM_V(glUniform2iv, GLint, 2)
AUI_GNTRACE_UNIFORM_V(glUniform3iv, GLint, 3)
AUI_GNTRACE_UNIFORM_V(glUniform4iv, GLint, 4)
#undef AUI_GNTRACE_UNIFORM_V

#define AUI_GNTRACE_UNIFORM_MATRIX(function, n)                                                                \
    void APIENTRY hook_##function(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value) {  \
        if (capturing()) {                                                                                     \
            Call(#function).loc(location).i(count).b(transpose).raw(values(value, count * (n) * (n), "GLfloat")) \
                .write();                                                                                       \
        }                                                                                                      \
        real::function(location, count, transpose, value);                                                     \
    }

AUI_GNTRACE_UNIFORM_MATRIX(glUniformMatrix2fv, 2)
AUI_GNTRACE_UNIFORM_MATRIX(glUniformMatrix3fv, 3)
AUI_GNTRACE_UNIFORM_MATRIX(glUniformMatrix4fv, 4)
#undef AUI_GNTRACE_UNIFORM_MATRIX

// vertex specification and drawing -------------------------------------------------------------------------------------

void APIENTRY hook_glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride,
                                         const void* pointer) {
    if (capturing()) {
        if (boundTo(GL_ARRAY_BUFFER_BINDING)) {
            Call("glVertexAttribPointer").u(index).i(size).e(type).b(normalized).i(stride)
                .raw("offset({})"_format(reinterpret_cast<std::uintptr_t>(pointer))).write();
        } else {
            Call("glVertexAttribPointer").unsupported();   // client memory: its size is known only at the draw
        }
    }
    real::glVertexAttribPointer(index, size, type, normalized, stride, pointer);
}

void APIENTRY hook_glVertexAttribIPointer(GLuint index, GLint size, GLenum type, GLsizei stride, const void* pointer) {
    if (capturing()) {
        if (boundTo(GL_ARRAY_BUFFER_BINDING)) {
            Call("glVertexAttribIPointer").u(index).i(size).e(type).i(stride)
                .raw("offset({})"_format(reinterpret_cast<std::uintptr_t>(pointer))).write();
        } else {
            Call("glVertexAttribIPointer").unsupported();
        }
    }
    real::glVertexAttribIPointer(index, size, type, stride, pointer);
}

void APIENTRY hook_glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices) {
    if (capturing()) {
        Call("glDrawElements").e(mode, EnumKind::PRIMITIVE).i(count).e(type).raw(::indices(indices, count, type)).write();
    }
    real::glDrawElements(mode, count, type, indices);
    if (capturing()) {
        afterDraw();
    }
}

void APIENTRY hook_glDrawElementsInstanced(GLenum mode, GLsizei count, GLenum type, const void* indices,
                                           GLsizei instancecount) {
    if (capturing()) {
        Call("glDrawElementsInstanced").e(mode, EnumKind::PRIMITIVE).i(count).e(type)
            .raw(::indices(indices, count, type)).i(instancecount).write();
    }
    real::glDrawElementsInstanced(mode, count, type, indices, instancecount);
    if (capturing()) {
        afterDraw();
    }
}

void APIENTRY hook_glDrawElementsBaseVertex(GLenum mode, GLsizei count, GLenum type, const void* indices,
                                            GLint basevertex) {
    if (capturing()) {
        Call("glDrawElementsBaseVertex").e(mode, EnumKind::PRIMITIVE).i(count).e(type)
            .raw(::indices(indices, count, type)).i(basevertex).write();
    }
    real::glDrawElementsBaseVertex(mode, count, type, indices, basevertex);
    if (capturing()) {
        afterDraw();
    }
}

void APIENTRY hook_glDrawRangeElements(GLenum mode, GLuint start, GLuint end, GLsizei count, GLenum type,
                                       const void* indices) {
    if (capturing()) {
        Call("glDrawRangeElements").e(mode, EnumKind::PRIMITIVE).u(start).u(end).i(count).e(type)
            .raw(::indices(indices, count, type)).write();
    }
    real::glDrawRangeElements(mode, start, end, count, type, indices);
    if (capturing()) {
        afterDraw();
    }
}

// framebuffers ---------------------------------------------------------------------------------------------------------

void APIENTRY hook_glDrawBuffers(GLsizei n, const GLenum* bufs) {
    if (capturing()) {
        std::vector<GLenum> mapped(bufs, bufs + n);
        for (auto& b : mapped) {
            b = mapDefaultBuffer(b);
        }
        Call("glDrawBuffers").i(n).raw(array(mapped.data(), mapped.size(), "GLenum")).write();
    }
    real::glDrawBuffers(n, bufs);
}

void APIENTRY hook_glDrawBuffer(GLenum buf) {
    if (capturing()) {
        Call("glDrawBuffer").e(mapDefaultBuffer(buf)).write();
    }
    real::glDrawBuffer(buf);
}

void APIENTRY hook_glReadBuffer(GLenum src) {
    if (capturing()) {
        Call("glReadBuffer").e(mapDefaultBuffer(src)).write();
    }
    real::glReadBuffer(src);
}

void APIENTRY hook_glClearBufferfv(GLenum buffer, GLint drawbuffer, const GLfloat* value) {
    if (capturing()) {
        Call("glClearBufferfv").e(buffer).i(drawbuffer).raw(array(value, buffer == GL_COLOR ? 4 : 1, "GLfloat"))
            .write();
    }
    real::glClearBufferfv(buffer, drawbuffer, value);
    if (capturing()) {
        afterDraw();
    }
}

void APIENTRY hook_glClearBufferiv(GLenum buffer, GLint drawbuffer, const GLint* value) {
    if (capturing()) {
        Call("glClearBufferiv").e(buffer).i(drawbuffer).raw(array(value, buffer == GL_COLOR ? 4 : 1, "GLint")).write();
    }
    real::glClearBufferiv(buffer, drawbuffer, value);
    if (capturing()) {
        afterDraw();
    }
}

void APIENTRY hook_glClearBufferuiv(GLenum buffer, GLint drawbuffer, const GLuint* value) {
    if (capturing()) {
        Call("glClearBufferuiv").e(buffer).i(drawbuffer).raw(array(value, buffer == GL_COLOR ? 4 : 1, "GLuint"))
            .write();
    }
    real::glClearBufferuiv(buffer, drawbuffer, value);
    if (capturing()) {
        afterDraw();
    }
}

void APIENTRY hook_glInvalidateFramebuffer(GLenum target, GLsizei numAttachments, const GLenum* attachments) {
    if (capturing()) {
        std::vector<GLenum> mapped(attachments, attachments + numAttachments);
        for (auto& a : mapped) {
            a = mapDefaultBuffer(a);
        }
        Call("glInvalidateFramebuffer").e(target).i(numAttachments).raw(array(mapped.data(), mapped.size(), "GLenum"))
            .write();
    }
    real::glInvalidateFramebuffer(target, numAttachments, attachments);
}

// sync objects ---------------------------------------------------------------------------------------------------------

// The sync objects go to the trace for the timeline: a wait of the application on the GPU (glClientWaitSync) is the
// time the frame stands still. A sync created before the frame is not in the trace: the calls with it are comments.

namespace {
std::optional<AString> syncRef(GLsync sync) {
    const auto& syncs = capture()->syncs;
    if (auto it = syncs.find(sync); it != syncs.end()) {
        return "sync_{}"_format(it->second);
    }
    return std::nullopt;
}

constexpr AStringView SYNC_BEFORE_FRAME = "/* a sync from before the frame */ nullptr";

AStringView waitResultName(GLenum result) {
    switch (result) {
        case GL_ALREADY_SIGNALED: return "GL_ALREADY_SIGNALED";
        case GL_CONDITION_SATISFIED: return "GL_CONDITION_SATISFIED";
        case GL_TIMEOUT_EXPIRED: return "GL_TIMEOUT_EXPIRED";
        case GL_WAIT_FAILED: return "GL_WAIT_FAILED";
        default: return "unknown result";
    }
}
}   // namespace

GLsync APIENTRY hook_glFenceSync(GLenum condition, GLbitfield flags) {
    if (!capturing()) {
        return real::glFenceSync(condition, flags);
    }
    const auto start = Clock::now();
    auto sync = real::glFenceSync(condition, flags);
    auto c = capture();
    const auto index = c->syncCount++;
    c->syncs[sync] = index;
    Call("glFenceSync").at(start).e(condition).bits(flags, BitsKind::OTHER).assignTo("sync_{}"_format(index)).write();
    return sync;
}

GLenum APIENTRY hook_glClientWaitSync(GLsync sync, GLbitfield flags, GLuint64 timeout) {
    if (!capturing()) {
        return real::glClientWaitSync(sync, flags, timeout);
    }
    const auto start = Clock::now();
    auto result = real::glClientWaitSync(sync, flags, timeout);
    const auto took = Clock::now() - start;
    auto ref = syncRef(sync);
    Call call("glClientWaitSync");
    call.at(start).took(took).raw(ref.value_or(SYNC_BEFORE_FRAME)).bits(flags, BitsKind::OTHER).u(timeout)
        .comment(waitResultName(result));
    if (ref) {
        call.write();
    } else {
        call.writeComment();
    }
    return result;
}

void APIENTRY hook_glWaitSync(GLsync sync, GLbitfield flags, GLuint64 timeout) {
    if (capturing()) {
        auto ref = syncRef(sync);
        Call call("glWaitSync");
        call.raw(ref.value_or(SYNC_BEFORE_FRAME)).bits(flags, BitsKind::OTHER).u(timeout);
        if (ref) {
            call.write();
        } else {
            call.writeComment();
        }
    }
    real::glWaitSync(sync, flags, timeout);
}

void APIENTRY hook_glDeleteSync(GLsync sync) {
    if (capturing() && sync) {
        auto ref = syncRef(sync);
        Call call("glDeleteSync");
        call.raw(ref.value_or(SYNC_BEFORE_FRAME));
        if (ref) {
            call.write();
            capture()->syncs.erase(sync);   // the driver may give the handle to the next sync
        } else {
            call.writeComment();
        }
    }
    real::glDeleteSync(sync);
}

// annotations ----------------------------------------------------------------------------------------------------------

// These hooks are installed even if the driver has no KHR_debug (i.e., macOS): the trace gets the groups and labels
// anyway. The debug groups are hooked only for the captured frame.

void APIENTRY hook_glPushDebugGroup(GLenum source, GLuint id, GLsizei length, const GLchar* message) {
    if (capturing()) {
        auto c = capture();
        const auto at = applicationTime();
        OverheadScope overhead;
        AString text = length < 0 ? AString(message) : AString(message, length);
        c->timeline.push_back({ .name = "{ " + text, .at = at, .depth = c->frameIndent - 1 });
        auto indent = AString(c->frameIndent * 4, ' ');
        c->frame += "{}// {} {}\n{}{{\n"_format(indent, text, timelineMark(at), indent);
        c->frameIndent++;
    }
    if (real::glPushDebugGroup) {
        real::glPushDebugGroup(source, id, length, message);
    }
}

void APIENTRY hook_glPopDebugGroup() {
    if (capturing()) {
        auto c = capture();
        const auto at = applicationTime();
        OverheadScope overhead;
        c->frameIndent = std::max(c->frameIndent - 1, 1);
        c->timeline.push_back({ .name = "}", .at = at, .depth = c->frameIndent - 1 });
        c->frame += AString(c->frameIndent * 4, ' ') + "} // " + timelineMark(at) + "\n";
    }
    if (real::glPopDebugGroup) {
        real::glPopDebugGroup();
    }
}

void APIENTRY hook_glObjectLabel(GLenum identifier, GLuint name, GLsizei length, const GLchar* label) {
    if (label) {
        knowledge().labels[{ identifier, name }] = length < 0 ? AString(label) : AString(label, length);
    } else {
        knowledge().labels.erase({ identifier, name });
    }
    if (real::glObjectLabel) {
        real::glObjectLabel(identifier, name, length, label);
    }
}

}   // namespace aui::gntrace::detail
