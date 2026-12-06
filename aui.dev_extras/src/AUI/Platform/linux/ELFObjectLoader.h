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

#include <AUI/Common/AString.h>
#include <AUI/Common/AVector.h>
#include <AUI/IO/APath.h>
#include <AUI/Common/AOptional.h>

/**
 * @brief The linker of AHotCodeReload: links object files into the running executable and hooks its functions.
 */
class API_AUI_DEV_EXTRAS ELFObjectLoader {
public:
    /**
     * @param baseFilePath the executable of this process.
     */
    explicit ELFObjectLoader(const APath& baseFilePath);

    /**
     * @brief Links an object file into the process and hooks the functions of the executable it has new versions of.
     * @return false if the object file can't be linked (logged); the process is not changed then.
     * @details
     * The pages of the object file live as long as the loader: hooked functions jump into them.
     */
    bool load(const APath& objectFile);

    /**
     * @brief A function that must never be hooked: a continuation of a coroutine.
     * @details
     * A coroutine is compiled into a ramp (the function itself, which allocates the frame) and continuations that
     * resume and destroy a frame (GCC: `.actor`, `.destroy`; Clang: `.resume`, `.destroy`, `.cleanup`). A frame
     * suspended before the patch has the layout and the suspend point numbering of the old code: the new continuation
     * would read it as its own frame and crash. Only the ramp is hooked, so coroutines started after the patch run the
     * new code and the ones already suspended finish with the old one.
     */
    [[nodiscard]] static bool isCoroutineContinuation(AStringView name);

private:
    /**
     * @brief Local (`static`, anonymous namespace) symbols of one translation unit of the executable.
     * @details
     * Local symbols of different translation units may share a name (an `operator()` of a lambda in an anonymous
     * namespace, a `static` helper), so they are told apart by the STT_FILE symbol the linker puts before each unit's
     * locals.
     */
    struct TranslationUnit {
        AString file;
        std::unordered_map<AString, void*> symbols;

        /**
         * @brief thread_local variables: offsets in the executable's TLS block.
         */
        std::unordered_map<AString, size_t> tls;
    };

    /**
     * @brief Global symbols of the executable.
     */
    std::unordered_map<AString, void*> mSymbols;

    /**
     * @brief Local symbols of the executable no matter the translation unit, the lowest address of a name.
     * @details
     * The last resort for references an object file can't resolve otherwise: the linker turns hidden globals into
     * locals of the executable.
     */
    std::unordered_map<AString, void*> mAnyLocal;

    /**
     * @brief Sizes of functions of the executable by address: a hook needs room for a jump.
     */
    std::unordered_map<void*, size_t> mSizes;

    AVector<TranslationUnit> mUnits;

    /**
     * @brief Global thread_local variables of the executable: offsets in its TLS block.
     */
    std::unordered_map<AString, size_t> mTls;

    /**
     * @brief The executable's TLS block from the thread pointer; none if it has no thread_local variables.
     */
    AOptional<intptr_t> mTlsBlock;
    std::unordered_map<AString, void**> mGot;
    AVector<_<void>> mAllocatedPages;

    /**
     * @brief The translation unit of the executable an object file was compiled from.
     * @param file STT_FILE of the object file.
     * @param localNames names of local symbols of the object file.
     * @return the unit with this file name sharing most local symbol names with the object file; null if none.
     */
    const TranslationUnit* findUnit(AStringView file, const AVector<AString>& localNames) const;
};
