#!/usr/bin/env python3
# AUI Framework - Declarative UI toolkit for modern C++20
# Copyright (C) 2020-2025 Alex2772 and Contributors
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

"""
Generates the GL hooks of gntrace (frame capture) from glad.h.

    python3 aui.dev_extras/tools/gntrace/gen_hooks.py

Every function glad loads gets a "real" pointer. Functions that change GL state or draw get a hook that writes the call
to the trace and calls the real function; queries (glGet*, glIs*, ...) are not hooked. Functions whose arguments point
to memory are hooked by hand in GlTraceCustomHooks.cpp; the list of them is here (CUSTOM).
"""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
GLAD_H = ROOT / "aui.views" / "src" / "glad" / "glad.h"
OUT_DIR = ROOT / "aui.dev_extras" / "src" / "AUI" / "GL" / "Trace"

# hooked by hand: arguments point to memory, or the call needs special treatment
CUSTOM = {
    "glGenTextures", "glGenBuffers", "glGenFramebuffers", "glGenRenderbuffers", "glGenVertexArrays", "glGenSamplers",
    "glDeleteTextures", "glDeleteBuffers", "glDeleteFramebuffers", "glDeleteRenderbuffers", "glDeleteVertexArrays",
    "glDeleteSamplers",
    "glCreateProgram", "glCreateShader", "glDeleteProgram", "glDeleteShader", "glShaderSource", "glCompileShader",
    "glAttachShader", "glDetachShader", "glLinkProgram", "glBindAttribLocation", "glBindFragDataLocation",
    "glBufferData", "glBufferSubData", "glMapBufferRange", "glMapBuffer", "glUnmapBuffer",
    "glTexImage1D", "glTexImage2D", "glTexImage3D", "glTexSubImage2D", "glTexSubImage3D", "glCompressedTexImage2D",
    "glUniform1fv", "glUniform2fv", "glUniform3fv", "glUniform4fv", "glUniform1iv", "glUniform2iv", "glUniform3iv",
    "glUniform4iv", "glUniformMatrix2fv", "glUniformMatrix3fv", "glUniformMatrix4fv",
    "glVertexAttribPointer", "glVertexAttribIPointer",
    "glDrawElements", "glDrawElementsInstanced", "glDrawElementsBaseVertex", "glDrawRangeElements",
    "glDrawBuffers", "glDrawBuffer", "glReadBuffer",
    "glClearBufferfv", "glClearBufferiv", "glClearBufferuiv",
    "glTexParameterfv", "glTexParameteriv",
    "glInvalidateFramebuffer",
    "glPushDebugGroup", "glPopDebugGroup", "glObjectLabel",
    "glBindTexture",
    "glFenceSync", "glClientWaitSync", "glWaitSync", "glDeleteSync",
}

# hooks installed for the whole life of the context: the trace needs what they see before the captured frame (shader
# sources are deleted right after linking, labels are set at creation). They are called rarely.
PERMANENT = {
    "glCreateShader", "glShaderSource", "glAttachShader", "glDetachShader", "glLinkProgram", "glObjectLabel",
}

# not written to the trace: no effect on what is drawn (the sync functions are in CUSTOM anyway: their waits are on the
# timeline)
SKIP = re.compile(
    r"^gl(Get|Is|CheckFramebufferStatus|ReadPixels|ReadnPixels|FenceSync|ClientWaitSync|WaitSync|DeleteSync|"
    r"DebugMessage|QueryCounter|BeginQuery|EndQuery|ObjectPtrLabel|FlushMappedBufferRange|ValidateProgram|"
    r"ReleaseShaderCompiler|Hint)"
)
SUFFIXED = re.compile(r"(ARB|EXT|KHR|OES|NV|AMD|APPLE|INTEL|ANGLE|IMG|QCOM)$")
# feature macros: #define GL_VERSION_1_0 1, #define GL_ARB_sample_shading 1
ENUM_NOT_A_VALUE = re.compile(r"^GL_(VERSION_|ES_VERSION_|(ARB|EXT|KHR|OES|NV|AMD|APPLE|INTEL|ANGLE|IMG|QCOM)_)")

OBJECT_ARGS = {
    "texture": "TEXTURE",
    "buffer": "BUFFER",
    "program": "PROGRAM",
    "shader": "SHADER",
    "framebuffer": "FRAMEBUFFER",
    "renderbuffer": "RENDERBUFFER",
    "array": "VERTEX_ARRAY",
    "sampler": "SAMPLER",
}
BLEND_ARGS = {"sfactor", "dfactor", "srcRGB", "dstRGB", "srcAlpha", "dstAlpha", "sfactorRGB", "dfactorRGB", "sfactorAlpha", "dfactorAlpha"}
INT_TYPES = {"GLint", "GLsizei", "GLshort", "GLbyte", "GLintptr", "GLsizeiptr", "GLint64", "GLfixed"}
UINT_TYPES = {"GLuint", "GLushort", "GLubyte", "GLuint64", "GLhalf"}
FLOAT_TYPES = {"GLfloat", "GLclampf"}
DOUBLE_TYPES = {"GLdouble", "GLclampd"}


def parse():
    text = GLAD_H.read_text()
    typedef = re.compile(r"^typedef (.+?) \(APIENTRYP PFN(GL\w+)PROC\)\((.*)\);$")
    pointer = re.compile(r"^GLAPI PFN(GL\w+)PROC glad_(gl\w+);$")
    signatures = {}
    functions = {}
    for line in text.splitlines():
        if m := typedef.match(line):
            signatures[m.group(2)] = (m.group(1).strip(), m.group(3).strip())
        elif m := pointer.match(line):
            if m.group(2) not in functions:
                functions[m.group(2)] = signatures[m.group(1)]

    enums = []
    seen = set()
    for m in re.finditer(r"^#define (GL_\w+) (0x[0-9A-Fa-f]+|\d+)$", text, re.M):
        name, value = m.group(1), int(m.group(2), 0)
        if value > 0xFFFFFFFF or name in seen or SUFFIXED.search(name) or ENUM_NOT_A_VALUE.match(name):
            continue
        seen.add(name)
        enums.append((name, value))
    return functions, enums


def split_args(args):
    if args in ("", "void"):
        return []
    result = []
    for arg in args.split(","):
        arg = arg.strip()
        m = re.match(r"^(.*?)(\w+)$", arg)
        result.append((m.group(1).strip(), m.group(2)))
    return result


def recorder_expr(function, args, index):
    type_, name = args[index]
    names = {n for _, n in args}
    if "*" in type_ or type_ in ("GLsync", "GLDEBUGPROC"):
        return None
    if type_ == "GLenum":
        if name == "mode" and function.startswith("glDraw"):
            return f".e({name}, EnumKind::PRIMITIVE)"
        if name in BLEND_ARGS:
            return f".e({name}, EnumKind::BLEND_FACTOR)"
        return f".e({name})"
    if type_ == "GLboolean":
        return f".b({name})"
    if type_ == "GLbitfield":
        if function in ("glClear", "glBlitFramebuffer"):
            return f".bits({name}, BitsKind::BUFFER)"
        return f".bits({name}, BitsKind::OTHER)"
    if type_ == "GLuint" and name in OBJECT_ARGS:
        return f".obj(ObjectKind::{OBJECT_ARGS[name]}, {name})"
    if type_ == "GLint" and name == "location":
        return f".loc(program, {name})" if "program" in names else f".loc({name})"
    if type_ == "GLint" and name == "param" and function in ("glTexParameteri", "glSamplerParameteri"):
        return f".e(GLenum({name}), EnumKind::INT_PARAM)"
    if type_ in INT_TYPES:
        return f".i({name})"
    if type_ in UINT_TYPES:
        return f".u({name})"
    if type_ in FLOAT_TYPES:
        return f".f({name})"
    if type_ in DOUBLE_TYPES:
        return f".d({name})"
    return None


def is_draw(function):
    return (function.startswith("glDraw") and not function.startswith("glDrawBuffer")) or function in (
        "glClear", "glBlitFramebuffer")


HEADER = """\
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

// Generated by aui.dev_extras/tools/gntrace/gen_hooks.py from glad.h. Do not edit.
"""


def params(raw):
    """the parameter list of a hook; `(void)` is C, clang-tidy wants `()`"""
    return "" if raw.strip() == "void" else raw


def main():
    functions, enums = parse()
    hooked = {}
    unsupported = []
    for function, (ret, args) in functions.items():
        if SUFFIXED.search(function) or (SKIP.match(function) and function not in CUSTOM):
            continue
        hooked[function] = (ret, split_args(args), args)

    missing = CUSTOM - hooked.keys()
    assert not missing, f"CUSTOM functions absent in glad.h: {missing}"

    h = [HEADER, "#pragma once\n", "#include <glad/glad.h>\n", "namespace aui::gntrace::real {"]
    for function, (ret, args, raw) in hooked.items():
        h.append(f"extern PFN{function.upper()}PROC {function};")
    h.append("}\n")
    h.append("namespace aui::gntrace::detail {")
    for function in sorted(CUSTOM):
        ret, args, raw = hooked[function]
        h.append(f"{ret} APIENTRY hook_{function}({params(raw)});")
    h.append("}\n")
    (OUT_DIR / "GlTraceHooks.gen.h").write_text("\n".join(h))

    c = [HEADER, '#include "GlTraceHooks.gen.h"', '#include "GlTraceRecorder.h"\n',
         "namespace aui::gntrace::real {"]
    for function in hooked:
        c.append(f"PFN{function.upper()}PROC {function} = nullptr;")
    c.append("}\n")
    c.append("namespace aui::gntrace::detail {\n")
    for function, (ret, args, raw) in hooked.items():
        if function in CUSTOM:
            continue
        exprs = [recorder_expr(function, args, i) for i in range(len(args))]
        names = ", ".join(n for _, n in args)
        returns = ret != "void"
        body = []
        if any(e is None for e in exprs):
            unsupported.append(function)
            body.append(f'    if (capturing()) {{ Call("{function}").unsupported(); }}')
        else:
            body.append(f'    if (capturing()) {{ Call("{function}"){"".join(exprs)}.write(); }}')
        call = f"real::{function}({names})"
        if returns:
            body.append(f"    auto result = {call};")
        else:
            body.append(f"    {call};")
        if is_draw(function):
            body.append("    if (capturing()) { afterDraw(); }")
        if returns:
            body.append("    return result;")
        c.append(f"{ret} APIENTRY hook_{function}({params(raw)}) {{")
        c.extend(body)
        c.append("}\n")
    c.append("} // namespace aui::gntrace::detail\n")

    # for GL code with its own loader (regfx): calls AUI's glad pointer, which the hooks replace
    c.append("namespace {\n")
    for function, (ret, args, raw) in hooked.items():
        names = ", ".join(n for _, n in args)
        c.append(f"{ret} APIENTRY forward_{function}({params(raw)}) {{ return glad_{function}({names}); }}")
    c.append("\n} // namespace\n")

    c.append("namespace aui::gntrace::detail {\n")
    c.append("const HookEntry HOOKS[] = {")
    for function in hooked:
        permanent = "true" if function in PERMANENT else "false"
        c.append(f"    {{ \"{function}\", reinterpret_cast<void**>(&glad_{function}), "
                 f"reinterpret_cast<void**>(&real::{function}), reinterpret_cast<void*>(&hook_{function}), "
                 f"reinterpret_cast<void*>(&forward_{function}), {permanent} }},")
    c.append("};")
    c.append("const std::size_t HOOKS_COUNT = std::size(HOOKS);\n")

    # every function, queries included: the replay host calls some of them itself
    c.append("const FunctionSignature SIGNATURES[] = {")
    for function, (ret, raw) in functions.items():
        if SUFFIXED.search(function):
            continue
        c.append(f"    {{ \"{function}\", \"{ret}\", \"{raw}\" }},")
    c.append("};")
    c.append("const std::size_t SIGNATURES_COUNT = std::size(SIGNATURES);\n")

    c.append("const EnumName ENUMS[] = {")
    for name, value in enums:
        c.append(f"    {{ 0x{value:X}u, \"{name}\" }},")
    c.append("};")
    c.append("const std::size_t ENUMS_COUNT = std::size(ENUMS);\n")
    c.append("} // namespace aui::gntrace::detail")
    (OUT_DIR / "GlTraceHooks.gen.cpp").write_text("\n".join(c) + "\n")

    print(f"{len(hooked)} hooks ({len(CUSTOM)} custom), {len(enums)} enums")
    print(f"unsupported (written as comments): {' '.join(unsupported)}")


if __name__ == "__main__":
    main()
