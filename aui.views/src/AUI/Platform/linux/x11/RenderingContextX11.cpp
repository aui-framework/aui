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

#include "RenderingContextX11.h"
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <utility>
#include <array>
#include <climits>
#include <cwchar>
#include <cwctype>
#include <AUI/Common/AOptional.h>
#include <span>
#include <AUI/Platform/AProcess.h>
#include <AUI/Util/ARaiiHelper.h>
#include <AUI/Util/ARandom.h>
#include "AUI/GL/OpenGLRenderer.h"
#include "AUI/Util/kAUI.h"
#include "AUI/Logging/ALogger.h"
#include <AUI/UITestState.h>
#include <AUI/AppInfo.h>

void aui::x11::FontSetDeleter::operator()(XFontSet fontSet) const noexcept {
    XFreeFontSet(PlatformAbstractionX11::ourDisplay, fontSet);
}

namespace {

void discardPreedit(XIC ic) {
    // Keep the user's conversion/input mode, but never turn unfinished phonetic input into a commit.
    XSetICValues(ic, XNResetState, XIMPreserveState, nullptr);
    auto unfinished = aui::ptr::manage_unique(Xutf8ResetIC(ic), XFree);
}

void updateInputContextGeometry(XIC ic, XIMStyle style, ARect<int> rect, glm::ivec2 size) {
    if (!ic || !(style & (XIMPreeditArea | XIMPreeditPosition | XIMPreeditCallbacks))) {
        return;
    }
    XPoint spot{
        .x = static_cast<short>(std::clamp(rect.leftBottom().x, 0, std::min(std::max(0, size.x - 1), SHRT_MAX))),
        .y = static_cast<short>(std::clamp(rect.leftBottom().y, 0, std::min(std::max(0, size.y - 1), SHRT_MAX)))
    };
    auto attributes = aui::ptr::manage_unique(static_cast<XVaNestedList>(nullptr), XFree);
    if (style & XIMPreeditArea) {
        const int top = std::clamp(rect.leftTop().y, 0, std::min(std::max(0, size.y - 1), SHRT_MAX));
        XRectangle area{
            .x = spot.x,
            .y = static_cast<short>(top),
            .width = static_cast<unsigned short>(std::clamp(size.x - spot.x, 1, USHRT_MAX)),
            .height = static_cast<unsigned short>(
                std::clamp(rect.size().y, 1, std::min(USHRT_MAX, std::max(1, size.y - top)))),
        };
        attributes.reset(XVaCreateNestedList(0, XNArea, &area, nullptr));
    } else {
        // An area can override Position's caret spot. External IM servers also commonly use spots with Callbacks.
        attributes.reset(XVaCreateNestedList(0, XNSpotLocation, &spot, nullptr));
    }
    if (attributes) {
        XSetICValues(ic, XNPreeditAttributes, attributes.get(), nullptr);
    }
}

aui::x11::StyledInputContext createInputContext(
    XIM im, Window window, XFontSet fontSet, glm::ivec2 size,
    AOptional<std::span<const XIMCallback, 4>> callbacks = {}) {
    XIMStyles* supportedStyles = nullptr;
    const auto* queryError = XGetIMValues(im, XNQueryInputStyle, &supportedStyles, nullptr);
    auto supported = aui::ptr::manage_unique(supportedStyles, XFree);
    if (queryError) {
        supported.reset();
    }
    constexpr std::array<XIMStyle, 10> STYLES{
        XIMPreeditCallbacks | XIMStatusNothing,
        XIMPreeditCallbacks | XIMStatusNone,
        XIMPreeditPosition | XIMStatusNothing,
        XIMPreeditPosition | XIMStatusNone,
        XIMPreeditArea | XIMStatusNothing,
        XIMPreeditArea | XIMStatusNone,
        XIMPreeditNothing | XIMStatusNothing,
        XIMPreeditNothing | XIMStatusNone,
        XIMPreeditNone | XIMStatusNothing,
        XIMPreeditNone | XIMStatusNone,
    };
    for (const auto style : STYLES) {
        if ((style & XIMPreeditCallbacks) && !callbacks) {
            continue;
        }
        if (supported) {
            const auto available = std::span(supported->supported_styles, supported->count_styles);
            if (std::find(available.begin(), available.end(), style) == available.end()) {
                continue;
            }
        }
        XPoint spot{ .x = 0, .y = 0 };
        auto preedit = aui::ptr::manage_unique(static_cast<XVaNestedList>(nullptr), XFree);
        if (style & XIMPreeditCallbacks) {
            preedit.reset(XVaCreateNestedList(
                0, XNPreeditStartCallback, &(*callbacks)[0], XNPreeditDrawCallback, &(*callbacks)[1],
                XNPreeditCaretCallback, &(*callbacks)[2], XNPreeditDoneCallback, &(*callbacks)[3], nullptr));
        } else if (style & (XIMPreeditPosition | XIMPreeditArea)) {
            if (!fontSet) {
                continue;
            }
            if (style & XIMPreeditPosition) {
                preedit.reset(XVaCreateNestedList(0, XNFontSet, fontSet, XNSpotLocation, &spot, nullptr));
            } else {
                XRectangle area{
                    .x = 0, .y = 0,
                    .width = static_cast<unsigned short>(std::clamp(size.x, 1, USHRT_MAX)),
                    .height = static_cast<unsigned short>(std::clamp(size.y, 1, USHRT_MAX))
                };
                preedit.reset(XVaCreateNestedList(0, XNFontSet, fontSet, XNArea, &area, nullptr));
            }
        }
        auto ic = aui::ptr::manage_unique(static_cast<XIC>(nullptr), aui::x11::InputContextDeleter{});
        if (preedit) {
            ic.reset(XCreateIC(
                im, XNInputStyle, style, XNClientWindow, window, XNFocusWindow, window,
                XNPreeditAttributes, preedit.get(), nullptr));
        } else if (!(style & (XIMPreeditCallbacks | XIMPreeditPosition | XIMPreeditArea))) {
            ic.reset(XCreateIC(im, XNInputStyle, style, XNClientWindow, window, XNFocusWindow, window, nullptr));
        }
        if (!ic) {
            continue;
        }
        XSetICValues(ic.get(), XNResetState, XIMPreserveState, nullptr);
        unsigned long filterEvents = 0;
        XWindowAttributes attributes{};
        if (XGetICValues(ic.get(), XNFilterEvents, &filterEvents, nullptr) == nullptr &&
            XGetWindowAttributes(PlatformAbstractionX11::ourDisplay, window, &attributes)) {
            XSelectInput(PlatformAbstractionX11::ourDisplay, window, attributes.your_event_mask | filterEvents);
        }
        return { .handle = std::move(ic), .style = style };
    }
    return {};
}

} // namespace

class XImeConnection final : public AImeConnection::IServer {
public:
    XImeConnection(RenderingContextX11& context, const _<AImeConnection>& connection)
        : mContext(context), mState{ .connection = connection } {
        // Xlib copies the callbacks, but borrows client_data until XDestroyIC finishes. mState outlives the XIC.
        const auto data = reinterpret_cast<XPointer>(&mState);
        const std::array<XIMCallback, 4> callbacks{
            XIMCallback{ .client_data = data, .callback = reinterpret_cast<XIMProc>(preeditStart) },
            XIMCallback{ .client_data = data, .callback = reinterpret_cast<XIMProc>(preeditDraw) },
            XIMCallback{ .client_data = data, .callback = reinterpret_cast<XIMProc>(preeditCaret) },
            XIMCallback{ .client_data = data, .callback = reinterpret_cast<XIMProc>(preeditDone) }
        };
        mInputContext = createInputContext(
            context.mIM, PlatformAbstractionX11::nativeHandle(dynamic_cast<AWindow&>(*context.mImeWindow)),
            context.mFontSet.get(), context.mImeWindow->getSize(), std::span<const XIMCallback, 4>(callbacks));
    }

    ~XImeConnection() override {
        focusOut();
    }

    XIC ic() const { return mInputContext.handle.get(); }
    _<AImeConnection> connection() const { return mState.connection.lock(); }

    void focus() {
        if (ic() && !mFocused) {
            mFocused = true;
            XSetICFocus(ic());
        }
    }

    void unfocus() {
        if (ic() && std::exchange(mFocused, false)) {
            XUnsetICFocus(ic());
        }
    }

    void cancel() override {
        if (!ic() || mState.lifecycle != State::Lifecycle::ACTIVE) {
            return;
        }
        mState.lifecycle = State::Lifecycle::RESETTING;
        ARaiiHelper restoreLifecycle = [&] {
            if (mState.lifecycle == State::Lifecycle::RESETTING) {
                mState.lifecycle = State::Lifecycle::ACTIVE;
            }
        };
        discardPreedit(ic());
        mState.clear();
    }

    void focusOut() override {
        if (!ic() || mState.lifecycle == State::Lifecycle::CLOSING ||
            mState.lifecycle == State::Lifecycle::CLOSED) {
            return;
        }
        // The old weak connection remains live during native focus-out, including synchronous callbacks.
        mState.lifecycle = State::Lifecycle::CLOSING;
        unfocus();
        mState.lifecycle = State::Lifecycle::CLOSED;
        mState.connection.reset();
        discardPreedit(ic());
        mInputContext.handle.reset();
        mState.clear();
        if (mContext.mIme == this) {
            mContext.mIme = nullptr;
            if (mContext.mHasNativeFocus && mContext.mInputContext.handle) {
                XSetICFocus(mContext.mInputContext.handle.get());
            }
        }
    }

    void updateCaret(ARect<int> rect) override {
        mCaret = rect;
        if (!ic()) {
            return;
        }
        updateInputContextGeometry(ic(), mInputContext.style, rect, mContext.mImeWindow->getSize());
    }

    void updateWindowGeometry() {
        updateCaret(mCaret);
    }

private:
    struct State {
        enum class Lifecycle { ACTIVE, RESETTING, CLOSING, CLOSED };
        _weak<AImeConnection> connection;
        std::u32string text;
        AVector<XIMFeedback> feedback;
        size_t cursor = 0;
        Lifecycle lifecycle = Lifecycle::ACTIVE;

        void clear() {
            text.clear();
            feedback.clear();
            cursor = 0;
        }

        void publish() const {
            auto client = connection.lock();
            if (lifecycle != Lifecycle::ACTIVE || !client || !client->active()) {
                return;
            }
            AImeConnection::Preedit preedit{ .text = text, .cursor = cursor };
            const auto appendSpans = [&](XIMFeedback mask, AImeConnection::Span::Style style) {
                for (size_t begin = 0; begin < feedback.size();) {
                    if (!(feedback[begin] & mask)) {
                        ++begin;
                        continue;
                    }
                    auto end = begin + 1;
                    while (end < feedback.size() && (feedback[end] & mask)) {
                        ++end;
                    }
                    preedit.spans.push_back({ begin, end, style });
                    begin = end;
                }
            };
            appendSpans(XIMUnderline | XIMSecondary | XIMTertiary, AImeConnection::Span::Style::UNDERLINE);
            appendSpans(XIMReverse | XIMHighlight | XIMPrimary, AImeConnection::Span::Style::SELECTED);
            client->preedit(std::move(preedit));
        }
    };

    static int preeditStart(XIC, XPointer data, XPointer) {
        auto& state = *reinterpret_cast<State*>(data);
        auto connection = state.connection.lock();
        if (state.lifecycle != State::Lifecycle::ACTIVE || !connection || !connection->active() ||
            !connection->isEditable()) {
            return 0;
        }
        state.clear();
        return -1;
    }

    static std::u32string decode(const XIMText& text) {
        std::u32string result;
        result.reserve(text.length);
        if (text.encoding_is_wchar) {
            for (size_t i = 0; i < text.length; ++i) {
                result.push_back(static_cast<char32_t>(text.string.wide_char[i]));
            }
        } else {
            const char* bytes = text.string.multi_byte;
            std::mbstate_t shift{};
            // XIMText::length counts locale characters, not UTF-8 bytes. The locale is initialized as UTF-8.
            for (size_t i = 0; i < text.length; ++i) {
                wchar_t character = 0;
                const auto consumed = std::mbrtowc(&character, bytes, MB_CUR_MAX, &shift);
                if (consumed == static_cast<size_t>(-1) || consumed == static_cast<size_t>(-2)) {
                    result.push_back(U'\ufffd');
                    ++bytes;
                    shift = {};
                } else {
                    result.push_back(static_cast<char32_t>(character));
                    bytes += std::max<size_t>(consumed, 1);
                }
            }
        }
        return result;
    }

    static void preeditDraw(XIC, XPointer data, XPointer callData) {
        auto& state = *reinterpret_cast<State*>(data);
        if (state.lifecycle != State::Lifecycle::ACTIVE || state.connection.expired() || !callData) {
            return;
        }
        auto& change = *reinterpret_cast<XIMPreeditDrawCallbackStruct*>(callData);
        const auto first = std::min<size_t>(std::max(0, change.chg_first), state.text.size());
        const bool hasText = change.text && (change.text->encoding_is_wchar
            ? change.text->string.wide_char != nullptr : change.text->string.multi_byte != nullptr);
        if (change.text && !hasText) {
            // A null string with non-null XIMText updates highlighting without replacing any characters.
            const auto count = std::min<size_t>(change.text->length, state.text.size() - first);
            if (change.text->feedback) {
                std::copy_n(change.text->feedback, count, state.feedback.begin() + first);
            }
        } else {
            const auto count = std::min<size_t>(std::max(0, change.chg_length), state.text.size() - first);
            auto replacement = change.text ? decode(*change.text) : std::u32string{};
            const auto inherited = first < state.feedback.size() ? state.feedback[first] :
                first > 0 ? state.feedback[first - 1] : XIMUnderline;
            state.text.replace(first, count, replacement);
            state.feedback.erase(state.feedback.begin() + first, state.feedback.begin() + first + count);
            state.feedback.insert(state.feedback.begin() + first, replacement.size(), inherited);
            if (change.text && change.text->feedback) {
                std::copy_n(change.text->feedback, replacement.size(), state.feedback.begin() + first);
            }
        }
        state.cursor = std::min<size_t>(std::max(0, change.caret), state.text.size());
        state.publish();
    }

    static void preeditCaret(XIC, XPointer data, XPointer callData) {
        auto& state = *reinterpret_cast<State*>(data);
        if (state.lifecycle != State::Lifecycle::ACTIVE || state.connection.expired() || !callData) {
            return;
        }
        auto& caret = *reinterpret_cast<XIMPreeditCaretCallbackStruct*>(callData);
        auto position = state.cursor;
        const auto lineStart = [&](size_t index) {
            const auto newline = index == 0 ? std::u32string::npos : state.text.rfind(U'\n', index - 1);
            return newline == std::u32string::npos ? size_t(0) : newline + 1;
        };
        const auto lineEnd = [&](size_t index) {
            const auto newline = state.text.find(U'\n', index);
            return newline == std::u32string::npos ? state.text.size() : newline;
        };
        const auto word = [](char32_t c) { return c == U'_' || std::iswalnum(static_cast<wint_t>(c)); };
        switch (caret.direction) {
            case XIMForwardChar:
                position = std::min(position + 1, state.text.size());
                break;
            case XIMBackwardChar:
                if (position > 0) --position;
                break;
            case XIMForwardWord:
                while (position < state.text.size() && word(state.text[position])) ++position;
                while (position < state.text.size() && !word(state.text[position])) ++position;
                break;
            case XIMBackwardWord:
                while (position > 0 && !word(state.text[position - 1])) --position;
                while (position > 0 && word(state.text[position - 1])) --position;
                break;
            case XIMCaretUp:
            case XIMPreviousLine: {
                const auto start = lineStart(position);
                if (start > 0) {
                    const auto previous = lineStart(start - 1);
                    position = caret.direction == XIMPreviousLine ? previous :
                        std::min(previous + position - start, start - 1);
                }
                break;
            }
            case XIMCaretDown:
            case XIMNextLine: {
                const auto end = lineEnd(position);
                if (end < state.text.size()) {
                    const auto next = end + 1;
                    position = caret.direction == XIMNextLine ? next :
                        std::min(next + position - lineStart(position), lineEnd(next));
                }
                break;
            }
            case XIMLineStart:
                position = lineStart(position);
                break;
            case XIMLineEnd:
                position = lineEnd(position);
                break;
            case XIMAbsolutePosition:
                position = std::min<size_t>(std::max(0, caret.position), state.text.size());
                break;
            case XIMDontChange:
                break;
        }
        state.cursor = position;
        caret.position = static_cast<int>(position);
        state.publish();
    }

    static void preeditDone(XIC, XPointer data, XPointer) {
        auto& state = *reinterpret_cast<State*>(data);
        state.clear();
        // A native commit may follow this callback; preserve the editor's saved replacement range.
        state.publish();
    }

    RenderingContextX11& mContext;
    State mState;
    aui::x11::StyledInputContext mInputContext;
    ARect<int> mCaret{};
    bool mFocused = false;
};

XIC RenderingContextX11::ic() const {
    return mIme ? mIme->ic() : mInputContext.handle.get();
}

_<AImeConnection> RenderingContextX11::imeConnection() const {
    return mIme ? mIme->connection() : nullptr;
}

_unique<AImeConnection::IServer> RenderingContextX11::createImeConnection(const _<AImeConnection>& connection) {
    // A reset observer can move focus while the old core connection is still unwinding.
    if (mIme) {
        mIme->focusOut();
    }
    if (!mIM || !mImeWindow) {
        return nullptr;
    }
    auto server = std::make_unique<XImeConnection>(*this, connection);
    if (!server->ic()) {
        ALogger::warn("X11") << "Could not create an editing input context; retaining native keyboard fallback";
        return nullptr;
    }
    if (mInputContext.handle) {
        XUnsetICFocus(mInputContext.handle.get());
        discardPreedit(mInputContext.handle.get());
    }
    mIme = server.get();
    if (mHasNativeFocus) {
        server->focus();
    }
    return server;
}

void RenderingContextX11::setImeFocus(bool focused) {
    mHasNativeFocus = focused;
    if (mIme) {
        if (focused) {
            mIme->focus();
        } else {
            mIme->unfocus();
        }
    } else if (mInputContext.handle) {
        if (focused) {
            XSetICFocus(mInputContext.handle.get());
        } else {
            XUnsetICFocus(mInputContext.handle.get());
        }
    }
}

void RenderingContextX11::updateImeWindowGeometry() {
    if (mIme) {
        mIme->updateWindowGeometry();
    }
}

void RenderingContextX11::xInitNativeWindow(
    const IRenderingContext::Init& init, XSetWindowAttributes& swa, XVisualInfo* vi) {
    PlatformAbstractionX11::ensureXLibInitialized();
    AUI_DO_ONCE {
        if (!XSupportsLocale()) {
            throw AException("Your X server does not support locales.");
        }
    }
    auto& window = init.window;
    mImeWindow = &window;

    static XIM im = nullptr;

    if (im == nullptr) {
        const auto xmodifiers = AProcess::getEnvironmentVariable("XMODIFIERS");
        std::array modifiers{ "@im=fcitx", "@im=ibus", "", "@im=local", "@im=none" };
        if (xmodifiers && !xmodifiers->empty()) {
            // Honor an explicitly configured server before trying discovered servers or local fallbacks.
            std::rotate(modifiers.begin(), modifiers.begin() + 2, modifiers.begin() + 3);
        }
        for (const auto* modifier : modifiers) {
            if (!XSetLocaleModifiers(modifier)) {
                continue;
            }
            im = XOpenIM(PlatformAbstractionX11::ourDisplay, nullptr, nullptr, nullptr);
            if (im) {
                break;
            }
        }
        if (im == nullptr) {
            throw AException("Could not open input method");
        }
    }
    mIM = im;

    auto handle = XCreateWindow(
        PlatformAbstractionX11::ourDisplay, PlatformAbstractionX11::ourScreen->root, 0, 0, init.width, init.height, 0,
        vi->depth, InputOutput, vi->visual, CWColormap | CWEventMask | CWCursor, &swa);
    if (handle == 0) {
        throw AException("Could not create window");
    }

    PlatformAbstractionX11::setNativeHandle(window, handle);

    // Set WM_CLASS from app_id or fallback to random class
    mWindowClass = aui::app_info::app_id;
    // Use the part after the last dot as the instance name (e.g., "AUI" from "com.example.AUI")
    auto lastDot = mWindowClass.rfind('.');
    AString instanceName = (lastDot != AString::npos) ? AString(mWindowClass.substr(lastDot + 1)) : mWindowClass;
    
    XClassHint classHint;
    classHint.res_name = const_cast<char*>(instanceName.c_str());
    classHint.res_class = const_cast<char*>(mWindowClass.c_str());
    XSetClassHint(PlatformAbstractionX11::ourDisplay, handle, &classHint);

    // XSync
    {
        XSyncValue value;
        XSyncIntToValue(&value, 0);
        mXsyncRequestCounter.counter = XSyncCreateCounter(PlatformAbstractionX11::ourDisplay, value);
        XChangeProperty(
            PlatformAbstractionX11::ourDisplay, handle, PlatformAbstractionX11::ourAtoms.netWmSyncRequestCounter, XA_CARDINAL, 32, PropModeReplace,
            (const unsigned char*) &mXsyncRequestCounter.counter, 1);
    }

    if (!mFontSet) {
        char** missingList = nullptr;
        int missingCount = 0;
        char* defaultString = nullptr;
        mFontSet = aui::ptr::manage_unique(
            XCreateFontSet(
                PlatformAbstractionX11::ourDisplay, "-*-*-*-*-*-*-*-*-*-*-*-*-*-*",
                &missingList, &missingCount, &defaultString),
            aui::x11::FontSetDeleter{});
        auto missing = aui::ptr::manage_unique(missingList, XFreeStringList);
    }

    mInputContext = createInputContext(im, handle, mFontSet.get(), { init.width, init.height });
    if (mInputContext.handle) {
        XSetICFocus(mInputContext.handle.get());
    } else {
        ALogger::warn("X11") << "XCreateIC failed for all input styles; retaining keysym keyboard fallback";
    }
    auto title = init.name.toStdString();
    XStoreName(PlatformAbstractionX11::ourDisplay, handle, title.c_str());
    XChangeProperty(
        PlatformAbstractionX11::ourDisplay, handle, XInternAtom(PlatformAbstractionX11::ourDisplay, "_NET_WM_NAME", false),
        XInternAtom(PlatformAbstractionX11::ourDisplay, "UTF8_STRING", false), 8, PropModeReplace,
        reinterpret_cast<const unsigned char*>(title.c_str()), title.length());

    XSetWMProtocols(PlatformAbstractionX11::ourDisplay, handle, &PlatformAbstractionX11::ourAtoms.wmDeleteWindow, 1);
    init.window.updateDpi();
}

void RenderingContextX11::xDestroyNativeWindow(ASurface& window) {
    mHasNativeFocus = false;
    if (mIme) {
        mIme->focusOut();
    }
    mImeWindow = nullptr;
    mIM = nullptr;
    mInputContext.handle.reset();
    mFontSet.reset();
    if (auto w = dynamic_cast<AWindow*>(&window)) {
        XDestroyWindow(PlatformAbstractionX11::ourDisplay, PlatformAbstractionX11::nativeHandle(*w));
    }
}

void RenderingContextX11::setImeSpotLocation(glm::ivec2 pos) {
    if (!mImeWindow) {
        return;
    }
    updateInputContextGeometry(
        mInputContext.handle.get(), mInputContext.style,
        ARect<int>::fromTopLeftPositionAndSize({ pos.x, pos.y - 1 }, { 1, 1 }), mImeWindow->getSize());
}
