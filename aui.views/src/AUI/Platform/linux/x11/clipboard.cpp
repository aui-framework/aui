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

#include "PlatformAbstractionX11.h"
#include <AUI/Util/ARaiiHelper.h>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <poll.h>
#include <string_view>

namespace {
std::string gClipboardText;
Time gClipboardTimestamp = CurrentTime;
Window gClipboardOwner = None;
unsigned long gClipboardOwnershipSerial = 0;
Atom gTimestampProperty = None;

struct PendingClipboard {
    Window owner;
    unsigned long serial;
    std::string text;
};
std::optional<PendingClipboard> gPendingClipboard;

bool timePrecedes(Time left, Time right) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(left) - static_cast<std::uint32_t>(right)) < 0;
}

struct Property {
    Atom type = None;
    int format = 0;
    unsigned long itemCount = 0;
    unsigned long bytesAfter = 0;
    std::unique_ptr<unsigned char, decltype(&XFree)> data{nullptr, &XFree};
};

Property readProperty(Display* display, Window window, Atom atom, long length, bool remove = false) {
    Property result;
    unsigned char* data = nullptr;
    const auto status = XGetWindowProperty(
        display, window, atom, 0, length, remove, AnyPropertyType, &result.type, &result.format,
        &result.itemCount, &result.bytesAfter, &data);
    result.data.reset(data);
    if (status != Success) {
        return {};
    }
    return result;
}

bool isManagedWindow(Window handle) {
    for (const auto& window : AWindow::getWindowManager().getWindows()) {
        if (window && PlatformAbstractionX11::nativeHandle(*window) == handle) {
            return true;
        }
    }
    return false;
}

AWindow* getTopLevelWindow() {
    auto basicWindow = ASurface::current();
    auto auiWindow = dynamic_cast<AWindow*>(basicWindow);
    if (auiWindow) {
        while (auto* parent = auiWindow->parentWindow()) {
            auiWindow = parent;
        }
        if (!auiWindow->isPopup()) {
            return auiWindow;
        }
    }
    for (const auto& w : AWindow::getWindowManager().getWindows()) {
        if (w && !w->isPopup()) {
            return w.get();
        }
    }
    return nullptr;
}
}

void PlatformAbstractionX11::setClipboardText(const AString& text) {
    auto* window = getTopLevelWindow();
    if (!window) {
        return;
    }
    Display* display = ourDisplay;
    if (gTimestampProperty == None) {
        gTimestampProperty = XInternAtom(display, "AUI_CLIPBOARD_TIMESTAMP", False);
    }
    gPendingClipboard = PendingClipboard{
        .owner = nativeHandle(*window),
        .serial = NextRequest(display),
        .text = text.toStdString(),
    };
    // Let the normal event loop obtain server time; never wait for a property event here.
    XChangeProperty(
        display, gPendingClipboard->owner, gTimestampProperty, XA_INTEGER, 8, PropModeAppend, nullptr, 0);
    XFlush(display);
}

bool PlatformAbstractionX11::xClipboardPropertyNotify(const XPropertyEvent& event) {
    if (gTimestampProperty == None || event.atom != gTimestampProperty) {
        return false;
    }
    if (!gPendingClipboard || event.window != gPendingClipboard->owner ||
        event.serial != gPendingClipboard->serial || event.state != PropertyNewValue) {
        return true;
    }
    // A queued timestamp can outlive its window, or an earlier copy can have been superseded.
    if (isManagedWindow(event.window)) {
        Display* display = ourDisplay;
        gClipboardOwnershipSerial = NextRequest(display);
        XSetSelectionOwner(display, ourAtoms.clipboard, event.window, event.time);
        gClipboardOwner = event.window;
        gClipboardTimestamp = event.time;
        gClipboardText = std::move(gPendingClipboard->text);
        XFlush(ourDisplay);
    }
    gPendingClipboard.reset();
    return true;
}

AString PlatformAbstractionX11::getClipboardText() {
    if (gPendingClipboard) {
        if (isManagedWindow(gPendingClipboard->owner)) {
            return AString::fromUtf8(gPendingClipboard->text);
        }
        gPendingClipboard.reset();
    }
    auto owner = XGetSelectionOwner(ourDisplay, ourAtoms.clipboard);
    if (owner == None) {
        return {};
    }
    if (owner == gClipboardOwner) {
        return AString::fromUtf8(gClipboardText);
    }
    // A private requestor keeps late replies from an earlier, timed-out conversion
    // from satisfying this read, without allocating a new server atom per request.
    const auto handle = XCreateSimpleWindow(ourDisplay, DefaultRootWindow(ourDisplay), 0, 0, 1, 1, 0, 0, 0);
    ARaiiHelper destroyRequestor = [&] { XDestroyWindow(ourDisplay, handle); };

    // A selection owner can stop responding while its X connection remains alive.
    static constexpr auto CLIPBOARD_TIMEOUT = std::chrono::seconds(1);
    const auto deadline = std::chrono::steady_clock::now() + CLIPBOARD_TIMEOUT;
    XConvertSelection(ourDisplay, ourAtoms.clipboard, ourAtoms.utf8String, ourAtoms.auiClipboard, handle, CurrentTime);
    XFlush(ourDisplay);
    struct SelectionReply {
        Window requestor;
        Atom selection;
        Atom target;
    } reply{
        .requestor = handle,
        .selection = ourAtoms.clipboard,
        .target = ourAtoms.utf8String,
    };
    XEvent event{};
    // Check without blocking so unrelated input/window events stay in Xlib's queue.
    const auto matchesReply = [](Display*, XEvent* candidate, XPointer argument) -> Bool {
        const auto& expected = *reinterpret_cast<const SelectionReply*>(argument);
        return candidate->type == SelectionNotify && candidate->xselection.requestor == expected.requestor &&
               candidate->xselection.selection == expected.selection && candidate->xselection.target == expected.target;
    };
    while (!XCheckIfEvent(ourDisplay, &event, matchesReply, reinterpret_cast<XPointer>(&reply))) {
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (remaining.count() <= 0) {
            return {};
        }
        pollfd ready{ConnectionNumber(ourDisplay), POLLIN, 0};
        const auto result = poll(&ready, 1, static_cast<int>(remaining.count()));
        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return {};
        }
        if (result == 0 || !(ready.revents & POLLIN)) {
            return {};
        }
    }
    if (event.xselection.property == None) {
        return {};
    }
    auto metadata = readProperty(ourDisplay, handle, event.xselection.property, 0);
    if (metadata.type == ourAtoms.incr) {
        ALogger::warn("Clipboard data is too large and INCR mechanism not implemented");
        return {};
    }
    auto property = readProperty(
        ourDisplay, handle, event.xselection.property, static_cast<long>((metadata.bytesAfter + 3) / 4), true);
    if (property.type != ourAtoms.utf8String || property.format != 8 || property.bytesAfter != 0 || !property.data) {
        return {};
    }
    return AString::fromUtf8(
        std::string_view(reinterpret_cast<const char*>(property.data.get()), property.itemCount));
}

void PlatformAbstractionX11::xClipboardClear(const XSelectionClearEvent& event) {
    if (event.selection == ourAtoms.clipboard && event.window == gClipboardOwner &&
        event.serial >= gClipboardOwnershipSerial && !timePrecedes(event.time, gClipboardTimestamp)) {
        gClipboardText.clear();
        gClipboardOwner = None;
        gClipboardTimestamp = CurrentTime;
    }
}

namespace {
bool convertSingleTarget(Display* dpy, Window requestor, Atom property, Atom target, std::string_view text, Time timestamp) {
    if (property == None) {
        return false;
    }
    const auto& atoms = PlatformAbstractionX11::ourAtoms;

    if (target == atoms.utf8String || target == atoms.textPlain || target == atoms.textPlainUtf8 || target == atoms.textAtom) {
        Atom responseType = (target == atoms.textAtom) ? atoms.utf8String : target;
        XChangeProperty(dpy, requestor, property, responseType, 8, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(text.data()), static_cast<int>(text.size()));
        return true;
    }
    if (target == atoms.stringAtom) {
        std::string latin1;
        latin1.reserve(text.size());
        for (const auto character : AStringView(text).utf8()) {
            const auto codepoint = character.codepoint();
            latin1 += (codepoint <= 0xff) ? static_cast<char>(codepoint) : '?';
        }
        XChangeProperty(dpy, requestor, property, target, 8, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(latin1.data()), static_cast<int>(latin1.size()));
        return true;
    }
    if (target == atoms.targets) {
        const std::array targetList = {
            atoms.targets,
            atoms.multiple,
            atoms.timestampAtom,
            atoms.utf8String,
            atoms.textPlain,
            atoms.textPlainUtf8,
            atoms.textAtom,
            atoms.stringAtom,
        };
        XChangeProperty(dpy, requestor, property, XA_ATOM, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(targetList.data()), static_cast<int>(targetList.size()));
        return true;
    }
    if (target == atoms.timestampAtom) {
        XChangeProperty(dpy, requestor, property, XA_INTEGER, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(&timestamp), 1);
        return true;
    }
    return false;
}
}   // namespace

void PlatformAbstractionX11::xHandleClipboard(const XEvent& event) {
    const auto& request = event.xselectionrequest;
    Atom property = request.property;
    if (property == None && request.target != ourAtoms.multiple) {
        property = request.target;
    }

    XEvent response{};
    response.xselection = XSelectionEvent{
        .type = SelectionNotify,
        .display = ourDisplay,
        .requestor = request.requestor,
        .selection = request.selection,
        .target = request.target,
        .property = property,
        .time = request.time,
    };

    if (request.selection != ourAtoms.clipboard || request.owner != gClipboardOwner ||
        request.serial < gClipboardOwnershipSerial ||
        (request.time != CurrentTime && timePrecedes(request.time, gClipboardTimestamp))) {
        response.xselection.property = None;
    } else if (property != None && request.target == ourAtoms.multiple) {
        auto metadata = readProperty(ourDisplay, request.requestor, property, 0);
        auto pairs = readProperty(
            ourDisplay, request.requestor, property, static_cast<long>((metadata.bytesAfter + 3) / 4));
        static const Atom atomPair = XInternAtom(ourDisplay, "ATOM_PAIR", False);
        if (pairs.data && pairs.type == atomPair && pairs.format == 32 && pairs.bytesAfter == 0 &&
            pairs.itemCount % 2 == 0) {
            auto* atomPairs = reinterpret_cast<Atom*>(pairs.data.get());
            for (unsigned long i = 0; i < pairs.itemCount; i += 2) {
                if (!convertSingleTarget(
                        ourDisplay, request.requestor, atomPairs[i + 1], atomPairs[i], gClipboardText,
                        gClipboardTimestamp)) {
                    atomPairs[i + 1] = None;
                }
            }
            XChangeProperty(
                ourDisplay, request.requestor, property, pairs.type, 32, PropModeReplace, pairs.data.get(),
                static_cast<int>(pairs.itemCount));
        } else {
            response.xselection.property = None;
        }
    } else if (!convertSingleTarget(
                   ourDisplay, request.requestor, property, request.target, gClipboardText, gClipboardTimestamp)) {
        response.xselection.property = None;
    }

    XSendEvent(ourDisplay, request.requestor, False, 0, &response);
    XFlush(ourDisplay);
}
