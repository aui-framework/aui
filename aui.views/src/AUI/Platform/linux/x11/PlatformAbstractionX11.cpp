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

#include <unistd.h>
#include <clocale>
#include <langinfo.h>
#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <poll.h>
#include <fcntl.h>
#include <X11/keysym.h>

#include <AUI/Font/IFontView.h>
#include <AUI/Common/AStringView.h>
#include <AUI/Util/ACursorSelectable.h>
#include "keysym_to_unicode.h"
#include "PlatformAbstractionX11.h"
#include "AUI/Platform/AInput.h"
#include "AUI/Platform/APlatform.h"
#include "AUI/UITestState.h"
#include "RenderingContextX11.h"
#include <AUI/Action/AMenu.h>
#include "AUI/Platform/AWindowManager.h"
#include "AUI/Platform/ErrorToException.h"
#include "AUI/Platform/ARenderingContextOptions.h"
#include "OpenGLRenderingContextX11.h"
#include "SoftwareRenderingContextX11.h"

aui::assert_not_used_when_null<Display*> PlatformAbstractionX11::ourDisplay = nullptr;
Screen* PlatformAbstractionX11::ourScreen = nullptr;
PlatformAbstractionX11::Atoms PlatformAbstractionX11::ourAtoms;

// HELPER FUNCTIONS FOR XLIB

namespace {

void initializeUtf8CType() {
    // XIM's multibyte preedit callbacks use LC_CTYPE. Xlib has no per-context locale, so initialize this category
    // only when X11 is actually used; changing LC_ALL would also alter application number/date formatting.
    constexpr std::array LOCALES{ "", "C.UTF-8", "C.utf8", "en_US.UTF-8", "UTF-8" };
    constexpr std::array<AStringView, 4> UTF8_CODESETS{ "UTF-8", "UTF8", "utf-8", "utf8" };
    for (const auto* locale : LOCALES) {
        if (!std::setlocale(LC_CTYPE, locale)) {
            continue;
        }
        const AStringView codeset = nl_langinfo(CODESET);
        if (std::find(UTF8_CODESETS.begin(), UTF8_CODESETS.end(), codeset) != UTF8_CODESETS.end()) {
            return;
        }
    }
    ALogger::warn("X11") << "No UTF-8 LC_CTYPE locale is available; multibyte input may be limited";
}

struct WindowProperty {
    decltype(aui::ptr::manage_unique(static_cast<unsigned char*>(nullptr), XFree)) data{ nullptr, XFree };
    unsigned long count = 0;
};

WindowProperty xGetWindowProperty(AWindow& window, Atom property, Atom type) {
    Atom actualType;
    int actualFormat;
    unsigned long itemCount = 0;
    unsigned long bytesAfter;
    unsigned char* value = nullptr;
    XGetWindowProperty(
        PlatformAbstractionX11::ourDisplay, PlatformAbstractionX11::nativeHandle(window), property, 0,
        std::numeric_limits<long>::max(), false, type, &actualType, &actualFormat, &itemCount, &bytesAfter, &value);
    return { .data = aui::ptr::manage_unique(value, XFree), .count = itemCount };
}

static void updateImeSpotLocation(AWindow& window) {
    if (auto connection = window.imeConnection()) {
        connection->updateCaret();
        return;
    }
    auto x11ctx = dynamic_cast<RenderingContextX11*>(window.getRenderingContext().get());
    if (!x11ctx || !x11ctx->ic()) return;
    auto target = window.getFocusedView();
    if (!target) {
        return;
    }
    auto cursorSelectable = _cast<ACursorSelectable>(target);
    if (!cursorSelectable) {
        return;
    }
    auto pos = target->getPositionInWindow() + cursorSelectable->getCursorPosition() + target->getPadding().leftTop();
    if (auto fontView = _cast<IFontView>(target)) {
        pos.y += static_cast<int>(fontView->getFontStyle().size) + fontView->getFontStyle().getDescenderHeight();
    }
    pos.x = std::clamp(pos.x, 0, std::max(0, window.getWidth() - 10));
    pos.y = std::clamp(pos.y, 0, std::max(0, window.getHeight() - 10));
    x11ctx->setImeSpotLocation(pos);
}

// Return looks up as '\r', which text views turn into a line break, as they do with Return from WM_CHAR and AppKit.
constexpr bool isTypedText(char32_t codepoint) {
    return !AChar(codepoint).isAsciiControl() || codepoint == U'\r';
}

static void emitTypedCodepoint(AWindow& window, char32_t codepoint) {
    if (isTypedText(codepoint)) {
        window.onCharEntered(AChar(codepoint));
    }
}

static bool emitCommittedUtf8(
    AWindow& window, const _<AImeConnection>& connection, AStringView text, bool nativeCommit = false) {
    if (!connection) {
        for (const auto& character : text.utf8()) {
            emitTypedCodepoint(window, character.codepoint());
        }
        return false;
    }
    // Return, Backspace and Ctrl-letter lookup results remain key events, not text transactions. Return still types
    // its line break.
    const bool printable = ranges::any_of(text.utf8(), [](AChar character) {
        return !character.isAsciiControl();
    });
    if (!nativeCommit && !printable) {
        for (const auto& character : text.utf8()) {
            if (character.codepoint() == U'\r') {
                window.onCharEntered(character);
            }
        }
        return false;
    }
    connection->commit(AString(text));
    return true;
}

struct KeyLookup {
    KeySym keysym = NoSymbol;
    bool enteredText = false;
};

KeyLookup lookupKey(AWindow& window, const _<AImeConnection>& connection, XIC ic, XKeyEvent& event) {
    KeyLookup result;
    std::array<char, 0x100> stackBuffer;
    std::span<char> buffer = stackBuffer;
    Status status = XLookupBoth;
    int count = ic ?
        Xutf8LookupString(ic, &event, buffer.data(), static_cast<int>(buffer.size()), &result.keysym, &status) :
        XLookupString(&event, buffer.data(), static_cast<int>(buffer.size()), &result.keysym, nullptr);
    std::string overflow;
    if (ic && status == XBufferOverflow && count > 0) {
        overflow.resize(count);
        buffer = overflow;
        count = Xutf8LookupString(
            ic, &event, buffer.data(), static_cast<int>(buffer.size()), &result.keysym, &status);
    }
    if (count > 0 && (status == XLookupChars || status == XLookupBoth)) {
        const auto bytes = buffer.first(count);
        if (ic) {
            result.enteredText =
                emitCommittedUtf8(window, connection, AStringView(bytes.data(), bytes.size()), event.keycode == 0);
        } else if (connection) {
            // XLookupString returns Latin-1, unlike Xutf8LookupString.
            AString text;
            text.reserve(bytes.size() * 2);
            for (const auto byte : bytes) {
                text += AChar(static_cast<char32_t>(static_cast<uint8_t>(byte)));
            }
            result.enteredText = emitCommittedUtf8(window, connection, text);
        } else {
            for (const auto byte : bytes) {
                emitTypedCodepoint(window, static_cast<uint8_t>(byte));
            }
        }
    } else if (count == 0 && (!ic || status == XLookupKeySym) && result.keysym >= 0x80 &&
               (event.state & ControlMask) == 0) {
        const auto codepoint = aui::x11::keysymToUnicode(result.keysym);
        if (!AChar(codepoint).isAsciiControl()) {
            if (connection) {
                result.enteredText = emitCommittedUtf8(window, connection, AString(AChar(codepoint)));
            } else {
                emitTypedCodepoint(window, codepoint);
            }
        }
    }
    return result;
}

void processKeyPress(AWindow& window, XKeyEvent& event) {
    auto* context = dynamic_cast<RenderingContextX11*>(window.getRenderingContext().get());
    // Capture the originating session before lookup can invoke native preedit callbacks.
    auto connection = context ? context->imeConnection() : nullptr;
    if (!connection) {
        connection = window.imeConnection();
    }
    const auto result = lookupKey(window, connection, context ? context->ic() : nullptr, event);
    // Return confirming an IME candidate must not also insert a newline or submit the field.
    if (event.keycode != 0 &&
        (!connection || !result.enteredText || (result.keysym != XK_Return && result.keysym != XK_KP_Enter))) {
        window.onKeyDown(AInput::fromNative(event.keycode));
    }
    updateImeSpotLocation(window);
}

}   // namespace


static void xSendEventToWM(AWindow& window, Atom atom, long a, long b, long c, long d, long e) {
    if (!PlatformAbstractionX11::nativeHandle(window))
        return;
    XEvent event = { 0 };
    event.type = ClientMessage;
    event.xclient.window = PlatformAbstractionX11::nativeHandle(window);
    event.xclient.format = 32;   // Data is 32-bit longs
    event.xclient.message_type = atom;
    event.xclient.data.l[0] = a;
    event.xclient.data.l[1] = b;
    event.xclient.data.l[2] = c;
    event.xclient.data.l[3] = d;
    event.xclient.data.l[4] = e;

    XSendEvent(
        PlatformAbstractionX11::ourDisplay, DefaultRootWindow(PlatformAbstractionX11::ourDisplay), False,
        SubstructureNotifyMask | SubstructureRedirectMask, &event);
}

static int xerrorhandler(Display* dsp, XErrorEvent* error) {
    if (PlatformAbstractionX11::ourDisplay == dsp) {
        std::array<char, 0x100> errorString{};
        XGetErrorText(dsp, error->error_code, errorString.data(), static_cast<int>(errorString.size()));
        ALogger::info("X11") << "Error: " << errorString.data() << "\n" << AStacktrace::capture(2);
    }
    return 0;
}

void PlatformAbstractionX11::ensureXLibInitialized() {
    if (UITestState::isTesting()) {
        return;
    }
    struct DisplayInstance {
    public:
        DisplayInstance() {
            initializeUtf8CType();
            auto d = ourDisplay = XOpenDisplay(nullptr);
            if (d == nullptr)
                return;
            XSetErrorHandler(xerrorhandler);
            ourScreen = DefaultScreenOfDisplay(ourDisplay);

            ourAtoms.wmProtocols = XInternAtom(d, "WM_PROTOCOLS", False);
            ourAtoms.wmDeleteWindow = XInternAtom(d, "WM_DELETE_WINDOW", False);
            ourAtoms.wmHints = XInternAtom(d, "_MOTIF_WM_HINTS", true);
            ourAtoms.wmState = XInternAtom(d, "WM_STATE", true);
            ourAtoms.netWmState = XInternAtom(d, "_NET_WM_STATE", false);
            ourAtoms.netWmStateMaximizedVert = XInternAtom(d, "_NET_WM_STATE_MAXIMIZED_VERT", false);
            ourAtoms.netWmStateMaximizedHorz = XInternAtom(d, "_NET_WM_STATE_MAXIMIZED_HORZ", false);
            ourAtoms.clipboard = XInternAtom(d, "CLIPBOARD", False);
            ourAtoms.utf8String = XInternAtom(d, "UTF8_STRING", False);
            ourAtoms.textPlain = XInternAtom(d, "text/plain", False);
            ourAtoms.textPlainUtf8 = XInternAtom(d, "text/plain;charset=utf-8", False);
            ourAtoms.auiClipboard = XInternAtom(d, "AUI_CLIPBOARD", False);
            ourAtoms.incr = XInternAtom(d, "INCR", False);
            ourAtoms.targets = XInternAtom(d, "TARGETS", False);
            ourAtoms.stringAtom = XInternAtom(d, "STRING", False);
            ourAtoms.textAtom = XInternAtom(d, "TEXT", False);
            ourAtoms.timestampAtom = XInternAtom(d, "TIMESTAMP", False);
            ourAtoms.multiple = XInternAtom(d, "MULTIPLE", False);
            ourAtoms.netWmSyncRequest = XInternAtom(d, "_NET_WM_SYNC_REQUEST", False);
            ourAtoms.netWmSyncRequestCounter = XInternAtom(d, "_NET_WM_SYNC_REQUEST_COUNTER", False);
            ourAtoms.netWmIcon = XInternAtom(ourDisplay, "_NET_WM_ICON", False);
            ourAtoms.cardinal = XInternAtom(ourDisplay, "XA_CARDINAL", False);
        }

        ~DisplayInstance() {
            // XCloseDisplay(ourDisplay);
            // XFree(ourScreen);
        }
    };
    static DisplayInstance display;
}

void PlatformAbstractionX11::xProcessEvent(XEvent& ev) {
    struct NotFound {};
    auto locateWindow = [&](Window xWindow) -> _<AWindow> {
        for (auto& w : AWindow::getWindowManager().getWindows()) {
            if (w->nativeHandle() == xWindow) {
                setCurrentWindow(w.get());
                return w;
            }
        }
        throw NotFound();
    };
    try {
        while (XPending(ourDisplay)) {
            AWindow::getWindowManager().watchdog().runOperation([&] {
                XNextEvent(ourDisplay, &ev);
                _<AWindow> window;
                switch (ev.type) {
                    case KeyPress:
                    case KeyRelease:
                    case ButtonPress:
                    case ButtonRelease:
                    case MotionNotify:
                        // windows blocked by a modal child don't receive user input.
                        if (auto blocked = locateWindow(ev.xany.window); inputBlocked(*blocked)) {
                            return;
                        }
                        break;
                }
                // XIM may synchronously publish a preedit while filtering a key. Check modal input first.
                if (XFilterEvent(&ev, None)) {
                    return;
                }
                switch (ev.type) {
                    case Expose: {
                        window = locateWindow(ev.xexpose.window);
                        window->flagRedraw();
                        break;
                    }
                    case ClientMessage: {
                        if (ev.xclient.message_type == ourAtoms.wmProtocols) {
                            auto window = locateWindow(ev.xclient.window);
                            if (ev.xclient.data.l[0] == ourAtoms.wmDeleteWindow) {
                                // close button clicked
                                window->onCloseButtonClicked();
                            } else if (ev.xclient.data.l[0] == ourAtoms.netWmSyncRequest) {
                                // flicker-fix sync on resize
                                if (auto x11ctx =
                                        dynamic_cast<RenderingContextX11*>(window->getRenderingContext().get())) {
                                    x11ctx->sync().lo = ev.xclient.data.l[2];
                                    x11ctx->sync().hi = ev.xclient.data.l[3];
                                }
                            }
                        }
                        break;
                    }
                    case KeyPress: {
                        window = locateWindow(ev.xkey.window);
                        processKeyPress(*window, ev.xkey);
                        break;
                    }
                    case KeyRelease:
                        if (XEventsQueued(ourDisplay, QueuedAfterReading))   // check for key repeat
                        {
                            XEvent nextEvent;
                            XPeekEvent(ourDisplay, &nextEvent);

                            if (nextEvent.type == KeyPress && nextEvent.xkey.time == ev.xkey.time &&
                                nextEvent.xkey.keycode == ev.xkey.keycode) {
                                // key wasn't actually released

                                XNextEvent(ourDisplay, &nextEvent);   // consume the event from queue

                                break;
                            }
                        }

                        window = locateWindow(ev.xkey.window);
                        window->onKeyUp(AInput::fromNative(ev.xkey.keycode));
                        break;

                    case ConfigureNotify: {
                        window = locateWindow(ev.xconfigure.window);
                        glm::ivec2 size = { ev.xconfigure.width, ev.xconfigure.height };
                        if (size.x >= 10 && size.y >= 10 && size != window->getSize()) {
                            AUI_NULLSAFE(window->getRenderingContext())->beginResize(*window);
                            window->onResize(size.x, size.y);
                            AUI_NULLSAFE(window->getRenderingContext())->endResize(*window);
                        }
                        if (std::exchange(windowManagerDragging(*window), false)) {
                            // the window manager took over the pointer (move/resize started by AUI), and x11 does not
                            // send release button event
                            window->AViewContainer::onPointerReleased(
                                { { 0, 0 }, APointerIndex::button(AInput::LBUTTON) });
                        }
                        redrawFlag(*window) = true;

                        auto x11ctx = dynamic_cast<RenderingContextX11*>(window->getRenderingContext().get());
                        if (!x11ctx) {
                            break;
                        }
                        x11ctx->updateImeWindowGeometry();
                        XSyncValue syncValue;
                        XSyncIntsToValue(&syncValue, x11ctx->sync().lo, x11ctx->sync().hi);
                        XSyncSetCounter(ourDisplay, x11ctx->sync().counter, syncValue);

                        break;
                    }

                    case FocusIn:
                    case FocusOut: {
                        // pointer grabs (button press on a popup, etc.) produce synthetic focus changes
                        if (ev.xfocus.mode == NotifyGrab || ev.xfocus.mode == NotifyUngrab ||
                            ev.xfocus.detail == NotifyInferior) {
                            break;
                        }
                        window = locateWindow(ev.xfocus.window);
                        auto x11ctx = dynamic_cast<RenderingContextX11*>(window->getRenderingContext().get());
                        if (ev.type == FocusIn) {
                            if (x11ctx) {
                                x11ctx->setImeFocus(true);
                            }
                            window->onFocusAcquired();
                            updateImeSpotLocation(*window);
                        } else {
                            if (x11ctx) {
                                x11ctx->setImeFocus(false);
                            }
                            window->onFocusLost();
                        }
                        break;
                    }

                    case MappingNotify:
                        XRefreshKeyboardMapping(&ev.xmapping);
                        break;

                    case MotionNotify: {
                        window = locateWindow(ev.xmotion.window);
                        window->onPointerMove({ ev.xmotion.x, ev.xmotion.y }, {});
                        AUI_NULLSAFE(window->getCursor())->applyNativeCursor(window.get());
                        break;
                    }
                    case ButtonPress: {
                        window = locateWindow(ev.xbutton.window);

                        // popups grab the pointer (see windowShow), so a click outside of the application (window
                        // manager's titlebar, other apps, desktop) is reported to the popup with outside coordinates.
                        if (window->isPopup() &&
                            (ev.xbutton.x < 0 || ev.xbutton.y < 0 || ev.xbutton.x >= window->getWidth() ||
                             ev.xbutton.y >= window->getHeight())) {
                            AMenu::close();
                            break;
                        }

                        const auto SCROLL = 11_pt * 3.f;

                        switch (ev.xbutton.button) {
                            case 1:
                            case 2:
                            case 3:
                                window->onPointerPressed(
                                    { .position = { ev.xbutton.x, ev.xbutton.y },
                                      .pointerIndex = APointerIndex::button(
                                          static_cast<AInput::Key>(AInput::LBUTTON + ev.xbutton.button - 1)) });
                                break;
                            case 4:   // wheel down
                                window->onScroll({ .origin = { ev.xbutton.x, ev.xbutton.y }, .delta = { 0, -SCROLL } });
                                break;
                            case 5:   // wheel up
                                window->onScroll({ .origin = { ev.xbutton.x, ev.xbutton.y }, .delta = { 0, SCROLL } });
                                break;
                            case 8:   // back (mouse4)
                                window->onPointerPressed(
                                    { .position = { ev.xbutton.x, ev.xbutton.y },
                                      .pointerIndex = APointerIndex::button(
                                          static_cast<AInput::Key>(AInput::BBUTTON)) });
                                break;
                            case 9:   // forward (mouse5)
                                window->onPointerPressed(
                                    { .position = { ev.xbutton.x, ev.xbutton.y },
                                      .pointerIndex = APointerIndex::button(
                                          static_cast<AInput::Key>(AInput::FBUTTON)) });
                                break;
                        }
                        break;
                    }
                    case ButtonRelease: {
                        window = locateWindow(ev.xbutton.window);

                        switch(ev.xbutton.button) {
                            case 1:
                            case 2:
                            case 3:
                                window->onPointerReleased(
                                    { .position = { ev.xbutton.x, ev.xbutton.y },
                                      .pointerIndex = APointerIndex::button(
                                          static_cast<AInput::Key>(AInput::LBUTTON + ev.xbutton.button - 1)) });
                                updateImeSpotLocation(*window);
                                break;
                            case 8:   // back (mouse4)
                                window->onPointerReleased(
                                    { .position = { ev.xbutton.x, ev.xbutton.y },
                                      .pointerIndex = APointerIndex::button(
                                          static_cast<AInput::Key>(AInput::BBUTTON)) });
                                break;
                            case 9:   // forward (mouse5)
                                window->onPointerReleased(
                                    { .position = { ev.xbutton.x, ev.xbutton.y },
                                      .pointerIndex = APointerIndex::button(
                                          static_cast<AInput::Key>(AInput::FBUTTON)) });
                                break;
                        }
                        break;
                    }

                    case PropertyNotify: {
                        if (xClipboardPropertyNotify(ev.xproperty)) {
                            break;
                        }
                        window = locateWindow(ev.xproperty.window);
                        if (ev.xproperty.atom == ourAtoms.netWmState) {
                            auto maximized = window->isMaximized();
                            if (maximized != wasMaximized(*window)) {
                                if (wasMaximized(*window)) {
                                    AUI_EMIT_FOREIGN(window, restored);
                                } else {
                                    AUI_EMIT_FOREIGN(window, maximized);
                                }
                                wasMaximized(*window) = maximized;
                            }
                        }
                        break;
                    }

                    case SelectionClear: {
                        // lost clipboard ownership -> clean up
                        xClipboardClear(ev.xselectionclear);
                        break;
                    }

                    case SelectionRequest: {
                        xHandleClipboard(ev);
                        break;
                    }
                }
            });
        }

    } catch (NotFound e) {
    }
}

void PlatformAbstractionX11::windowRestore(AWindow& window) {
    if (PlatformAbstractionX11::ourAtoms.netWmState && PlatformAbstractionX11::ourAtoms.netWmStateMaximizedVert &&
        PlatformAbstractionX11::ourAtoms.netWmStateMaximizedHorz) {
        xSendEventToWM(window,
            PlatformAbstractionX11::ourAtoms.netWmState, 0, PlatformAbstractionX11::ourAtoms.netWmStateMaximizedVert,
            PlatformAbstractionX11::ourAtoms.netWmStateMaximizedHorz, 1, 0);
    }
}

void PlatformAbstractionX11::windowMinimize(AWindow& window) {
    if (!nativeHandle(window))
        return;
    XIconifyWindow(PlatformAbstractionX11::ourDisplay, nativeHandle(window), 0);
}

bool PlatformAbstractionX11::windowIsMinimized(AWindow& window) const {
    if (!nativeHandle(window)) {
        return false;
    }
    const auto property = xGetWindowProperty(window, ourAtoms.wmState, ourAtoms.wmState);
    // XGetWindowProperty exposes format-32 values as native longs, including on LP64.
    return property.count >= 2 && reinterpret_cast<const long*>(property.data.get())[0] == IconicState;
}

bool PlatformAbstractionX11::windowIsMaximized(AWindow& window) const {
    if (!nativeHandle(window))
        return false;
    if (!ourAtoms.netWmState || !ourAtoms.netWmStateMaximizedVert || !ourAtoms.netWmStateMaximizedHorz) {
        return false;
    }
    const auto property = xGetWindowProperty(window, ourAtoms.netWmState, XA_ATOM);
    const auto states = std::span(reinterpret_cast<const Atom*>(property.data.get()), property.count);
    return std::any_of(states.begin(), states.end(), [](Atom state) {
        return state == ourAtoms.netWmStateMaximizedVert || state == ourAtoms.netWmStateMaximizedHorz;
    });
}

void PlatformAbstractionX11::windowMaximize(AWindow& window) {
    if (!nativeHandle(window))
        return;
    // https://github.com/glfw/glfw/blob/master/src/x11_window.c#L2355

    if (!PlatformAbstractionX11::ourAtoms.netWmState || !PlatformAbstractionX11::ourAtoms.netWmStateMaximizedVert ||
        !PlatformAbstractionX11::ourAtoms.netWmStateMaximizedHorz) {
        return;
    }

    XWindowAttributes wa;
    XGetWindowAttributes(PlatformAbstractionX11::ourDisplay, nativeHandle(window), &wa);

    if (wa.map_state == IsViewable) {
        xSendEventToWM(window,
            PlatformAbstractionX11::ourAtoms.netWmState, 1, PlatformAbstractionX11::ourAtoms.netWmStateMaximizedHorz,
            PlatformAbstractionX11::ourAtoms.netWmStateMaximizedVert, 0, 0);
    } else {
        const auto property = xGetWindowProperty(window, ourAtoms.netWmState, XA_ATOM);
        const auto states = std::span(reinterpret_cast<const Atom*>(property.data.get()), property.count);

        // NOTE: We don't check for failure as this property may not exist yet
        //       and that's fine (and we'll create it implicitly with append)

        std::array missing{
            ourAtoms.netWmStateMaximizedVert,
            ourAtoms.netWmStateMaximizedHorz,
        };
        auto missingCount = missing.size();

        for (const auto state : states) {
            for (unsigned long j = 0; j < missingCount; j++) {
                if (state == missing[j]) {
                    missing[j] = missing[missingCount - 1];
                    missingCount--;
                }
            }
        }

        if (!missingCount)
            return;

        XChangeProperty(
            PlatformAbstractionX11::ourDisplay, nativeHandle(window), PlatformAbstractionX11::ourAtoms.netWmState,
            XA_ATOM, 32, PropModeAppend, reinterpret_cast<const unsigned char*>(missing.data()),
            static_cast<int>(missingCount));
    }
    XFlush(PlatformAbstractionX11::ourDisplay);
}

glm::ivec2 PlatformAbstractionX11::windowGetPosition(AWindow& window) const {
    if (!nativeHandle(window))
        return { 0, 0 };
    int x, y;
    Window child;
    XWindowAttributes xwa;
    XTranslateCoordinates(
        PlatformAbstractionX11::ourDisplay, nativeHandle(window), PlatformAbstractionX11::ourScreen->root, 0, 0, &x, &y,
        &child);
    XGetWindowAttributes(PlatformAbstractionX11::ourDisplay, nativeHandle(window), &xwa);

    return { x, y };
}

void PlatformAbstractionX11::windowFlagRedraw(AWindow& window) { redrawFlag(window) = true; }
void PlatformAbstractionX11::windowShow(AWindow& window) {
    if (bool(PlatformAbstractionX11::ourDisplay) && nativeHandle(window)) {
        AThread::current() << [&]() {
            if (!window.isPopup()) {
                // the contents are known by now: a non-resizable window is mapped at a size they fit in rather than
                // resized right after (see windowAnnounceMinMaxSize).
                window.ensureAssUpdated();
                windowAnnounceMinMaxSize(window);
            }
            XMapWindow(PlatformAbstractionX11::ourDisplay, nativeHandle(window));
            if (window.isPopup() && AMenu::isOpen()) {
                // owner_events = True: clicks in our own windows are delivered as usual, clicks elsewhere (window
                // manager's decorations, other apps) are redirected to this popup so it can dismiss itself.
                // Only menus are dismissed this way; grabbing for other popups (i.e., an overlay which stays open
                // until closed explicitly) would take the pointer away from the whole desktop.
                XGrabPointer(
                    PlatformAbstractionX11::ourDisplay, nativeHandle(window), True,
                    ButtonPressMask | ButtonReleaseMask | PointerMotionMask, GrabModeAsync, GrabModeAsync, None, None,
                    CurrentTime);
            }
        };
    }
}

void PlatformAbstractionX11::windowActivate(AWindow& window, const AString& activationToken) {
    if (!bool(PlatformAbstractionX11::ourDisplay) || !nativeHandle(window)) {
        return;
    }
    XMapRaised(PlatformAbstractionX11::ourDisplay, nativeHandle(window));
    // EWMH: source indication 1 = normal application. The WM restores minimized windows on _NET_ACTIVE_WINDOW.
    static Atom netActiveWindow = XInternAtom(PlatformAbstractionX11::ourDisplay, "_NET_ACTIVE_WINDOW", False);
    xSendEventToWM(window, netActiveWindow, 1, CurrentTime, 0, 0, 0);
    XFlush(PlatformAbstractionX11::ourDisplay);
}

void PlatformAbstractionX11::windowSetSize(AWindow& window, glm::ivec2 size) {
    if (!nativeHandle(window))
        return;
    xApplySizeHints(window, size);
}

void PlatformAbstractionX11::xApplySizeHints(AWindow& window, glm::ivec2 size) {
    XSizeHints* sizehints = XAllocSizeHints();
    long userhints;

    XGetWMNormalHints(PlatformAbstractionX11::ourDisplay, nativeHandle(window), sizehints, &userhints);

    if (!windowIsResizable(window)) {
        // we should set min size and max size the same as current size
        sizehints->min_width = sizehints->max_width = sizehints->base_width = size.x;
        sizehints->min_height = sizehints->max_height = sizehints->base_height = size.y;
        sizehints->flags |= PMinSize | PMaxSize;
    } else {
        const auto minSize = window.getMinimumSize();
        sizehints->min_width = minSize.x;
        sizehints->min_height = minSize.y;
        sizehints->flags |= PMinSize;
    }

    XSetWMNormalHints(PlatformAbstractionX11::ourDisplay, nativeHandle(window), sizehints);

    XFree(sizehints);
}

void PlatformAbstractionX11::windowSetGeometry(AWindow& window, int x, int y, int width, int height) {
    if (!nativeHandle(window))
        return;
    bool isPopupMenu = window.isPopup();

    XWindowChanges changes;
    changes.x = x;
    changes.y = y;
    // XConfigureWindow rejects zero sizes with BadValue, leaving the window where it was (0, 0 for fresh popups)
    changes.width = glm::max(width, 1);
    changes.height = glm::max(height, 1);
    changes.stack_mode = Above;

    if (isPopupMenu) {
        XSetWindowAttributes attrs;
        attrs.override_redirect = True;
        XChangeWindowAttributes(PlatformAbstractionX11::ourDisplay, nativeHandle(window),
                                CWOverrideRedirect, &attrs);
    }

    XConfigureWindow(PlatformAbstractionX11::ourDisplay, nativeHandle(window),
                     CWX | CWY | CWWidth | CWHeight | CWStackMode, &changes);

    if (!windowIsResizable(window)) {
        // a non-resizable window should be exactly of the requested size
        xApplySizeHints(window, { changes.width, changes.height });
    }

    XSync(PlatformAbstractionX11::ourDisplay, False);
}

void PlatformAbstractionX11::windowSetIcon(AWindow& window, const AImage& image) {
    if (!nativeHandle(window))
        return;

    AVector<unsigned long> icon_data(image.width() * image.height() + 2);
    icon_data[0] = image.width();
    icon_data[1] = image.height();

    size_t idx = 2;
    for (size_t y = 0; y < image.height(); y++) {
        for (size_t x = 0; x < image.width(); x++) {
            AColor col = image.get(glm::uvec2(x, y));
            icon_data[idx++] = static_cast<unsigned long>(uint8_t(col.a * 255.0f)) << 24 | static_cast<unsigned long>(uint8_t(col.r * 255.0f)) << 16 | static_cast<unsigned long>(uint8_t(col.g * 255.0f)) << 8 | static_cast<unsigned long>(uint8_t(col.b * 255.0f));
        }
    }

    XChangeProperty(PlatformAbstractionX11::ourDisplay, nativeHandle(window),ourAtoms.netWmIcon, XA_CARDINAL,32,
            PropModeReplace,
            reinterpret_cast<unsigned char*>(icon_data.data()),
            static_cast<int>(icon_data.size()));
    XFlush(PlatformAbstractionX11::ourDisplay);
}

void PlatformAbstractionX11::windowHide(AWindow& window) {
    if (!nativeHandle(window))
        return;
    XUnmapWindow(PlatformAbstractionX11::ourDisplay, nativeHandle(window));
}

void PlatformAbstractionX11::windowManagerNotifyProcessMessages() {
    if (mFastPathNotify.exchange(true)) {
        return;
    }
    char dummy = 0;
    int unused = write(mNotifyPipe.in(), &dummy, sizeof(dummy));
}

void PlatformAbstractionX11::windowManagerLoop() {
    // make sure notifyProcessMessages would not block as it syscalls write to the pipe
    fcntl(mNotifyPipe.in(), F_SETFL, O_NONBLOCK);
    pollfd ps[] = {
        {
          .fd = XConnectionNumber(PlatformAbstractionX11::ourDisplay),
          .events = POLLIN,
        },
        {
          .fd = mNotifyPipe.out(),
          .events = POLLIN,
        },
    };

    XEvent ev;
    auto& wm = AWindow::getWindowManager();
    wm.start();
    while (wm.shouldKeepRunning()) {
        try {
            xProcessEvent(ev);
        } catch (const AException& e) {
            ALogger::err("AUI") << "Uncaught exception in window proc: " << e;
        }

        AThread::processMessages();
        if (AWindow::isRedrawWillBeEfficient()) {
            for (const auto& window : wm.getWindows()) {
                if (redrawFlag(*window)) {
                    redrawFlag(*window) = false;
                    setCurrentWindow(window.get());
                    wm.watchdog().runOperation([&] { window->redraw(); });
                }
            }
        }

        // [1000 ms timeout] sometimes, leaving an always rerendering window (game) work a long time deadlocks the loop
        // in infinite poll.
        // Rendering and XIM round trips can read events into Xlib's queue after xProcessEvent().
        // The socket may no longer be readable, so drain buffered events before blocking on it.
        const auto timeout =
            mFastPathNotify || XPending(ourDisplay) ||
                    ranges::any_of(wm.getWindows(), [](const _<AWindow>& window) { return redrawFlag(*window); })
                ? 0
                : 1000;
        if (int p = poll(ps, std::size(ps), timeout); p < 0) {
            aui::impl::unix_based::lastErrorToException("eventloop poll failed");
        } else if (p == 0) {
            continue;
        }
        mFastPathNotify = false;
        if (ps[1].revents & POLLIN) {
            char unused[0xff];
            while (read(mNotifyPipe.out(), unused, std::size(unused)) == std::size(unused))
                ;
        }
    }
}

void PlatformAbstractionX11::windowManagerInitNativeWindow(const IRenderingContext::Init& init) {
    for (const auto& graphicsApi : ARenderingContextOptions::get().initializationOrder) {
        try {
            std::visit(aui::lambda_overloaded{
                [](const ARenderingContextOptions::DirectX11&) {
                  throw AException("DirectX is not supported on linux");
                },
                [&](const ARenderingContextOptions::OpenGL& config) {
                  auto context = std::make_unique<OpenGLRenderingContextX11>(config);
                  context->init(init);
                  init.setRenderingContext(std::move(context));
                },
                [&](const ARenderingContextOptions::Software&) {
                  auto context = std::make_unique<SoftwareRenderingContextX11>();
                  context->init(init);
                  init.setRenderingContext(std::move(context));
                },
            }, graphicsApi);
            xApplyInit(init.window);
            return;
        } catch (const AException& e) {
            ALogger::warn("AWindowManager") << "Unable to initialize graphics API:" << e;
        }
    }
}

float PlatformAbstractionX11::windowGetDpiRatio(AWindow& window) {
    return windowFetchDpiFromSystem(window);
}

void PlatformAbstractionX11::windowBlockUserInput(AWindow& window, bool blockUserInput) {
    inputBlocked(window) = blockUserInput;
}

void PlatformAbstractionX11::windowAllowDragNDrop(AWindow& window) {}

void PlatformAbstractionX11::windowShowTouchscreenKeyboardImpl(AWindow& window) {
}

void PlatformAbstractionX11::windowHideTouchscreenKeyboardImpl(AWindow& window) {
}

_unique<AImeConnection::IServer> PlatformAbstractionX11::createImeConnection(
    AWindow& window, const _<AImeConnection>& connection) {
    if (auto* context = dynamic_cast<RenderingContextX11*>(window.getRenderingContext().get())) {
        return context->createImeConnection(connection);
    }
    return nullptr;
}

void PlatformAbstractionX11::windowMoveToCenter(AWindow& window) {}

void PlatformAbstractionX11::windowAnnounceMinMaxSize(AWindow& window) {
    if (PlatformAbstractionX11::ourDisplay == nullptr || !nativeHandle(window)) {
        return;
    }
    if (!windowIsResizable(window)) {
        // the size is locked by size hints (see xApplySizeHints). when the contents need more (i.e., the size passed
        // to AWindow::Init is less than the minimum size, or dpi has changed), the lock is moved to the size they fit
        // in; otherwise, the window manager keeps the window smaller than its contents and they are cut off.
        auto hints = aui::ptr::manage_unique(XAllocSizeHints(), XFree);
        long userhints;
        XGetWMNormalHints(ourDisplay, nativeHandle(window), hints.get(), &userhints);
        const glm::ivec2 locked { hints->min_width, hints->min_height };
        const auto size = glm::max(locked, glm::max(window.getSize(), window.getMinimumSize()));
        if (size != locked) {
            xApplySizeHints(window, size);
            XResizeWindow(ourDisplay, nativeHandle(window), size.x, size.y);
            XFlush(ourDisplay);
        }
        return;
    }
    auto sizeHints = aui::ptr::manage_unique(XAllocSizeHints(), XFree);
    sizeHints->flags = PMinSize | PMaxSize;
    const auto minSize = window.getMinimumSize();
    sizeHints->min_width = minSize.x;
    sizeHints->min_height = minSize.y;
    sizeHints->max_width = window.getMaxSize().x == -1 ? 100000 : window.getMaxSize().x;
    sizeHints->max_height = window.getMaxSize().y == -1 ? 100000 : window.getMaxSize().y;
    XSetWMNormalHints(PlatformAbstractionX11::ourDisplay, nativeHandle(window), sizeHints.get());
}

namespace {
void sendMoveResize(AWindow& window, long direction) {
    // Hand the drag off to the window manager via the EWMH _NET_WM_MOVERESIZE client message. This gives us native
    // Aero-snap-like behaviour on KWin/Mutter (edge tiling, half-screen) while we stay in charge of the rest of the
    // window.
    Display* display = PlatformAbstractionX11::ourDisplay;
    if (!display || !PlatformAbstractionX11::nativeHandle(window)) {
        return;
    }
    static Atom atomMoveResize = XInternAtom(display, "_NET_WM_MOVERESIZE", False);
    const auto rootPos = IPlatformAbstraction::current().desktopGetMousePosition();

    XUngrabPointer(display, CurrentTime);
    XFlush(display);

    XClientMessageEvent xclient;
    std::memset(&xclient, 0, sizeof(xclient));
    xclient.type = ClientMessage;
    xclient.window = static_cast<Window>(PlatformAbstractionX11::nativeHandle(window));
    xclient.message_type = atomMoveResize;
    xclient.format = 32;
    xclient.data.l[0] = rootPos.x;
    xclient.data.l[1] = rootPos.y;
    xclient.data.l[2] = direction;
    xclient.data.l[3] = Button1;                 // button that triggered the drag
    xclient.data.l[4] = 0;                       // source indication: normal app
    XSendEvent(
        display, XRootWindow(display, DefaultScreen(display)), False,
        SubstructureRedirectMask | SubstructureNotifyMask, reinterpret_cast<XEvent*>(&xclient));
}
}   // namespace

void PlatformAbstractionX11::windowBeginMove(AWindow& window) {
    sendMoveResize(window, 8);   // _NET_WM_MOVERESIZE_MOVE
}

void PlatformAbstractionX11::windowBeginResize(AWindow& window, ResizeEdge edge) {
    // ResizeEdge values match _NET_WM_MOVERESIZE_SIZE_* directions.
    sendMoveResize(window, long(edge));
}

bool PlatformAbstractionX11::windowHasNativeResizeBorders(AWindow& window) {
    // everything except the default decoration is stripped of the window manager's frame (including resize borders)
    // via Motif hints.
    return !window.isPopup() && std::holds_alternative<AWindow::Init::DecorationDefault>(window.init().decoration);
}

namespace {
// layout of _MOTIF_WM_HINTS, as in Motif's MwmUtil.h
struct MotifHints {
    unsigned long flags;
    unsigned long functions;
    unsigned long decorations;
    long inputMode;
    unsigned long status;
};
constexpr unsigned long MWM_HINTS_FUNCTIONS = 1 << 0;
constexpr unsigned long MWM_HINTS_DECORATIONS = 1 << 1;
constexpr unsigned long MWM_FUNC_RESIZE = 1 << 1;
constexpr unsigned long MWM_FUNC_MOVE = 1 << 2;
constexpr unsigned long MWM_FUNC_MINIMIZE = 1 << 3;
constexpr unsigned long MWM_FUNC_MAXIMIZE = 1 << 4;
constexpr unsigned long MWM_FUNC_CLOSE = 1 << 5;
}   // namespace

void PlatformAbstractionX11::xApplyMotifHints(AWindow& window) {
    if (!bool(ourDisplay) || !nativeHandle(window) || !ourAtoms.wmHints) {
        return;
    }
    const bool resizable = windowIsResizable(window);
    MotifHints hints {};
    hints.flags = MWM_HINTS_FUNCTIONS | MWM_HINTS_DECORATIONS;
    std::visit(
        aui::lambda_overloaded {
          [&](const AWindow::Init::DecorationDefault& d) {
              hints.decorations = 1;   // MWM_DECOR_ALL
              hints.functions = MWM_FUNC_MOVE;
              if (resizable) hints.functions |= MWM_FUNC_RESIZE;
              if (d.buttons.minimize) hints.functions |= MWM_FUNC_MINIMIZE;
              if (d.buttons.maximize && resizable) hints.functions |= MWM_FUNC_MAXIMIZE;
              if (d.buttons.close) hints.functions |= MWM_FUNC_CLOSE;
          },
          [&](const auto&) {
              // AUI draws the window chrome (ATitlebar) and the resize borders itself.
              hints.decorations = 0;
              hints.functions = MWM_FUNC_MOVE | MWM_FUNC_MINIMIZE | MWM_FUNC_CLOSE;
              if (resizable) hints.functions |= MWM_FUNC_RESIZE | MWM_FUNC_MAXIMIZE;
          },
        },
        window.init().decoration);
    XChangeProperty(
        ourDisplay, nativeHandle(window), ourAtoms.wmHints, ourAtoms.wmHints, 32, PropModeReplace,
        reinterpret_cast<unsigned char*>(&hints), 5);
}

void PlatformAbstractionX11::xApplyInit(AWindow& window) {
    const auto& init = window.init();
    if (init.parent) {
        if (init.parent->modal && !window.isPopup()) {
            // the property is honored by window managers when set on a not yet mapped window.
            static Atom netWmStateModal = XInternAtom(ourDisplay, "_NET_WM_STATE_MODAL", False);
            XChangeProperty(
                ourDisplay, nativeHandle(window), ourAtoms.netWmState, XA_ATOM, 32, PropModeAppend,
                reinterpret_cast<unsigned char*>(&netWmStateModal), 1);
        }
    }
    if (!init.resizable) {
        const auto size = window.getSize();
        xApplySizeHints(window, size);
    }
    xApplyMotifHints(window);
}

void PlatformAbstractionX11::windowSetTitle(AWindow& window, const AString& title) {
    if (!bool(ourDisplay) || !nativeHandle(window)) {
        return;
    }
    const auto utf8 = title.toStdString();
    XStoreName(ourDisplay, nativeHandle(window), utf8.c_str());
    static Atom netWmName = XInternAtom(ourDisplay, "_NET_WM_NAME", False);
    XChangeProperty(
        ourDisplay, nativeHandle(window), netWmName, ourAtoms.utf8String, 8, PropModeReplace,
        reinterpret_cast<const unsigned char*>(utf8.c_str()), utf8.length());
    XFlush(ourDisplay);
}

void PlatformAbstractionX11::windowSetResizable(AWindow& window, bool resizable) {
    if (!bool(ourDisplay) || !nativeHandle(window)) {
        return;
    }
    if (resizable) {
        auto hints = aui::ptr::manage_unique(XAllocSizeHints(), XFree);
        long userhints;
        XGetWMNormalHints(ourDisplay, nativeHandle(window), hints.get(), &userhints);
        // windowAnnounceMinMaxSize does the rest on the next layout.
        const auto minSize = window.getMinimumSize();
        hints->min_width = minSize.x;
        hints->min_height = minSize.y;
        hints->max_width = 100000;
        hints->max_height = 100000;
        hints->flags |= PMinSize | PMaxSize;
        XSetWMNormalHints(ourDisplay, nativeHandle(window), hints.get());
    } else {
        // locks the window at its current size
        auto hints = aui::ptr::manage_unique(XAllocSizeHints(), XFree);
        long userhints;
        XGetWMNormalHints(ourDisplay, nativeHandle(window), hints.get(), &userhints);
        const auto size = window.getSize();
        hints->min_width = hints->max_width = hints->base_width = size.x;
        hints->min_height = hints->max_height = hints->base_height = size.y;
        hints->flags |= PMinSize | PMaxSize;
        XSetWMNormalHints(ourDisplay, nativeHandle(window), hints.get());
    }
    xApplyMotifHints(window);
    XFlush(ourDisplay);
}

bool PlatformAbstractionX11::windowIsResizable(AWindow& window) const {
    if (!bool(ourDisplay) || !nativeHandle(window)) {
        return window.init().resizable;
    }
    auto hints = aui::ptr::manage_unique(XAllocSizeHints(), XFree);
    long userhints;
    if (!XGetWMNormalHints(ourDisplay, nativeHandle(window), hints.get(), &userhints)) {
        return window.init().resizable;
    }
    if (!(hints->flags & PMinSize) || !(hints->flags & PMaxSize)) {
        // no restrictions; but the window may have not been laid out yet.
        return true;
    }
    return hints->min_width != hints->max_width || hints->min_height != hints->max_height;
}

void PlatformAbstractionX11::init() {
    ensureXLibInitialized();
    if (UITestState::isTesting()) {
        return;
    }
    if (ourDisplay == nullptr) {
        throw AException("Could not open X11 display");
    }
}
