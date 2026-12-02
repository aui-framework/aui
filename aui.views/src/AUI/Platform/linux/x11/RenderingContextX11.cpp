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
#include <vector>
#include <AUI/Platform/Entry.h>
#include <AUI/Util/ARandom.h>
#include "AUI/GL/OpenGLRenderer.h"
#include "AUI/Util/kAUI.h"
#include "AUI/Logging/ALogger.h"
#include <AUI/UITestState.h>
#include <AUI/AppInfo.h>

namespace {

void discardPreedit(XIC ic) {
    // Keep the user's conversion/input mode, but never turn unfinished phonetic input into a commit.
    XSetICValues(ic, XNResetState, XIMPreserveState, nullptr);
    if (auto* unfinished = Xutf8ResetIC(ic)) {
        XFree(unfinished);
    }
}

void updateInputContextGeometry(XIC ic, XIMStyle style, ARect<int> rect, glm::ivec2 size) {
    if (!ic) {
        return;
    }
    XPoint spot{
        static_cast<short>(std::clamp(rect.leftBottom().x, 0, std::min(std::max(0, size.x - 1), SHRT_MAX))),
        static_cast<short>(std::clamp(rect.leftBottom().y, 0, std::min(std::max(0, size.y - 1), SHRT_MAX)))
    };
    XRectangle area{
        0, 0,
        static_cast<unsigned short>(std::clamp(size.x, 1, USHRT_MAX)),
        static_cast<unsigned short>(std::clamp(size.y, 1, USHRT_MAX))
    };
    XVaNestedList attributes = nullptr;
    if (style & XIMPreeditArea) {
        area.x = spot.x;
        area.y = static_cast<short>(std::clamp(rect.leftTop().y, 0, std::min(std::max(0, size.y - 1), SHRT_MAX)));
        area.width = static_cast<unsigned short>(std::clamp(size.x - area.x, 1, USHRT_MAX));
        area.height = static_cast<unsigned short>(
            std::clamp(rect.size().y, 1, std::min(USHRT_MAX, std::max(1, size.y - area.y))));
        attributes = XVaCreateNestedList(0, XNArea, &area, nullptr);
    } else if (style & XIMPreeditPosition) {
        // The preedit clipping area is the window, not the one-pixel-wide caret rectangle.
        attributes = XVaCreateNestedList(0, XNSpotLocation, &spot, XNArea, &area, nullptr);
    } else if (style & XIMPreeditCallbacks) {
        // XIM specifies spots only for Position; external IM servers commonly also use this for candidate popups.
        attributes = XVaCreateNestedList(0, XNSpotLocation, &spot, nullptr);
    }
    if (attributes) {
        XSetICValues(ic, XNPreeditAttributes, attributes, nullptr);
        XFree(attributes);
    }
}

XIC createInputContext(
    XIM im, Window window, XFontSet fontSet, glm::ivec2 size,
    const std::array<XIMCallback, 4>* callbacks, XIMStyle& selectedStyle) {
    XIMStyles* supported = nullptr;
    if (XGetIMValues(im, XNQueryInputStyle, &supported, nullptr) != nullptr) {
        supported = nullptr;
    }
    constexpr XIMStyle styles[] = {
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
    XIC ic = nullptr;
    for (auto style : styles) {
        if ((style & XIMPreeditCallbacks) && !callbacks) {
            continue;
        }
        if (supported && !std::any_of(
            supported->supported_styles, supported->supported_styles + supported->count_styles,
            [style](XIMStyle available) { return available == style; })) {
            continue;
        }
        XPoint spot{ 0, 0 };
        XRectangle area{
            0, 0,
            static_cast<unsigned short>(std::clamp(size.x, 1, USHRT_MAX)),
            static_cast<unsigned short>(std::clamp(size.y, 1, USHRT_MAX))
        };
        XVaNestedList preedit = nullptr;
        if (style & XIMPreeditCallbacks) {
            preedit = XVaCreateNestedList(
                0, XNPreeditStartCallback, &(*callbacks)[0], XNPreeditDrawCallback, &(*callbacks)[1],
                XNPreeditCaretCallback, &(*callbacks)[2], XNPreeditDoneCallback, &(*callbacks)[3], nullptr);
        } else if ((style & (XIMPreeditPosition | XIMPreeditArea)) && fontSet) {
            if (style & XIMPreeditPosition) {
                preedit = XVaCreateNestedList(0, XNFontSet, fontSet, XNSpotLocation, &spot, XNArea, &area, nullptr);
            } else {
                preedit = XVaCreateNestedList(0, XNFontSet, fontSet, XNArea, &area, nullptr);
            }
        } else if (style & (XIMPreeditPosition | XIMPreeditArea)) {
            continue;
        }
        if (preedit) {
            ic = XCreateIC(
                im, XNInputStyle, style, XNClientWindow, window, XNFocusWindow, window,
                XNPreeditAttributes, preedit, nullptr);
            XFree(preedit);
        } else if (!(style & XIMPreeditCallbacks)) {
            ic = XCreateIC(im, XNInputStyle, style, XNClientWindow, window, XNFocusWindow, window, nullptr);
        }
        if (ic) {
            selectedStyle = style;
            XSetICValues(ic, XNResetState, XIMPreserveState, nullptr);
            unsigned long filterEvents = 0;
            XWindowAttributes attributes{};
            if (XGetICValues(ic, XNFilterEvents, &filterEvents, nullptr) == nullptr &&
                XGetWindowAttributes(PlatformAbstractionX11::ourDisplay, window, &attributes)) {
                XSelectInput(PlatformAbstractionX11::ourDisplay, window, attributes.your_event_mask | filterEvents);
            }
            break;
        }
    }
    if (supported) {
        XFree(supported);
    }
    return ic;
}

} // namespace

class XImeConnection final : public AImeConnection::IServer {
public:
    XImeConnection(RenderingContextX11& context, const _<AImeConnection>& connection) : mContext(&context) {
        mState.connection = connection;
        const auto data = reinterpret_cast<XPointer>(&mState);
        const std::array<XIMCallback, 4> callbacks{
            XIMCallback{ data, reinterpret_cast<XIMProc>(preeditStart) },
            XIMCallback{ data, reinterpret_cast<XIMProc>(preeditDraw) },
            XIMCallback{ data, reinterpret_cast<XIMProc>(preeditCaret) },
            XIMCallback{ data, reinterpret_cast<XIMProc>(preeditDone) }
        };
        mIC = createInputContext(
            context.mIM, PlatformAbstractionX11::nativeHandle(static_cast<AWindow&>(*context.mImeWindow)),
            context.mFontSet, context.mImeWindow->getSize(), &callbacks, mStyle);
    }

    ~XImeConnection() override {
        focusOut();
    }

    XIC ic() const { return mIC; }
    _<AImeConnection> connection() const { return mState.connection.lock(); }

    void focus() {
        if (mIC && !mFocused) {
            mFocused = true;
            XSetICFocus(mIC);
        }
    }

    void unfocus() {
        if (mIC && std::exchange(mFocused, false)) {
            XUnsetICFocus(mIC);
        }
    }

    void cancel() override {
        if (!mIC) {
            return;
        }
        mState.resetting = true;
        discardPreedit(mIC);
        mState.clear();
        mState.resetting = false;
    }

    void focusOut() override {
        if (!mIC) {
            return;
        }
        // The old weak connection remains live during native focus-out, including synchronous callbacks.
        unfocus();
        mState.resetting = true;
        mState.connection.reset();
        discardPreedit(mIC);
        XDestroyIC(mIC);
        mIC = nullptr;
        mState.clear();
        if (mContext && mContext->mIme == this) {
            mContext->mIme = nullptr;
            if (mContext->mHasNativeFocus && mContext->mIC) {
                XSetICFocus(mContext->mIC);
            }
        }
        mContext = nullptr;
    }

    void updateCaret(ARect<int> rect) override {
        mCaret = rect;
        if (mContext) {
            updateInputContextGeometry(mIC, mStyle, rect, mContext->mImeWindow->getSize());
        }
    }

    void updateWindowGeometry() {
        updateCaret(mCaret);
    }

private:
    struct State {
        _weak<AImeConnection> connection;
        std::u32string text;
        std::vector<XIMFeedback> feedback;
        size_t cursor = 0;
        bool resetting = false;

        void clear() {
            text.clear();
            feedback.clear();
            cursor = 0;
        }

        void publish() const {
            auto client = connection.lock();
            if (resetting || !client || !client->active()) {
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
        if (state.resetting || !connection || !connection->active() || !connection->isEditable()) {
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
        if (state.resetting || state.connection.expired() || !callData) {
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
        if (state.resetting || state.connection.expired() || !callData) {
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

    RenderingContextX11* mContext;
    XIC mIC = nullptr;
    XIMStyle mStyle = 0;
    State mState;
    ARect<int> mCaret{};
    bool mFocused = false;
};

XIC RenderingContextX11::ic() const {
    return mIme ? mIme->ic() : mIC;
}

_<AImeConnection> RenderingContextX11::imeConnection() const {
    return mIme ? mIme->connection() : nullptr;
}

_unique<AImeConnection::IServer> RenderingContextX11::createImeConnection(const _<AImeConnection>& connection) {
    AUI_ASSERT(mIme == nullptr);
    if (!mIM || !mImeWindow) {
        return nullptr;
    }
    auto server = std::make_unique<XImeConnection>(*this, connection);
    if (!server->ic()) {
        ALogger::warn("X11") << "Could not create an editing input context; retaining native keyboard fallback";
        return nullptr;
    }
    if (mIC) {
        XUnsetICFocus(mIC);
        discardPreedit(mIC);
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
    } else if (mIC) {
        if (focused) {
            XSetICFocus(mIC);
        } else {
            XUnsetICFocus(mIC);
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
    AUI_DO_ONCE {
        aui::detail::initUtf8Locale();
        if (!XSupportsLocale() || (XSetLocaleModifiers("") == nullptr && XSetLocaleModifiers("@im=none") == nullptr)) {
            throw AException("Your X server does not support locales.");
        }
    }
    auto& window = init.window;
    mImeWindow = &window;
    PlatformAbstractionX11::ensureXLibInitialized();

    static XIM im = nullptr;

    if (im == nullptr) {
        const char* xmodifiers = std::getenv("XMODIFIERS");
        if (xmodifiers != nullptr && *xmodifiers != '\0') {
            XSetLocaleModifiers("");
            im = XOpenIM(PlatformAbstractionX11::ourDisplay, nullptr, nullptr, nullptr);
        }
        if (im == nullptr) {
            XSetLocaleModifiers("@im=fcitx");
            im = XOpenIM(PlatformAbstractionX11::ourDisplay, nullptr, nullptr, nullptr);
        }
        if (im == nullptr) {
            XSetLocaleModifiers("@im=ibus");
            im = XOpenIM(PlatformAbstractionX11::ourDisplay, nullptr, nullptr, nullptr);
        }
        if (im == nullptr && (xmodifiers == nullptr || *xmodifiers == '\0')) {
            XSetLocaleModifiers("");
            im = XOpenIM(PlatformAbstractionX11::ourDisplay, nullptr, nullptr, nullptr);
        }
        if (im == nullptr) {
            XSetLocaleModifiers("@im=local");
            im = XOpenIM(PlatformAbstractionX11::ourDisplay, nullptr, nullptr, nullptr);
        }
        if (im == nullptr) {
            XSetLocaleModifiers("@im=none");
            im = XOpenIM(PlatformAbstractionX11::ourDisplay, nullptr, nullptr, nullptr);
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

    if (mFontSet == nullptr) {
        char** missingList = nullptr;
        int missingCount = 0;
        char* defString = nullptr;
        mFontSet = XCreateFontSet(
            PlatformAbstractionX11::ourDisplay, "-*-*-*-*-*-*-*-*-*-*-*-*-*-*", &missingList, &missingCount, &defString);
        if (missingList) {
            XFreeStringList(missingList);
        }
    }

    mIC = createInputContext(im, handle, mFontSet, { init.width, init.height }, nullptr, mICStyle);
    if (mIC) {
        XSetICFocus(mIC);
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
    if (mIC) {
        XDestroyIC(mIC);
        mIC = nullptr;
    }
    if (mFontSet) {
        XFreeFontSet(PlatformAbstractionX11::ourDisplay, mFontSet);
        mFontSet = nullptr;
    }
    if (auto w = dynamic_cast<AWindow*>(&window)) {
        XDestroyWindow(PlatformAbstractionX11::ourDisplay, PlatformAbstractionX11::nativeHandle(*w));
    }
}

void RenderingContextX11::setImeSpotLocation(glm::ivec2 pos) {
    if (mImeWindow) {
        updateInputContextGeometry(
            mIC, mICStyle, ARect<int>::fromTopLeftPositionAndSize({ pos.x, pos.y - 1 }, { 1, 1 }),
            mImeWindow->getSize());
    }
}
