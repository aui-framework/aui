#pragma once

#include <AUI/Platform/linux/IPlatformAbstraction.h>
#include "AUI/Platform/ACursor.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysymdef.h>
#include <GL/gl.h>
//#include <GL/glx.h>
#include <X11/Xatom.h>
#include <X11/extensions/sync.h>


class PlatformAbstractionX11: public IPlatformAbstraction {
public:
    static void ensureXLibInitialized();
    static aui::assert_not_used_when_null<Display*> ourDisplay;
    static Screen* ourScreen;
    void init() override;

    static Window nativeHandle(AWindow& window) {
        return static_cast<Window>(window.nativeHandle());
    }

    static void setNativeHandle(AWindow& window, Window x11Window) {
        IPlatformAbstraction::nativeHandle(window) = x11Window;
    }

    static struct Atoms {
        Atom wmProtocols;
        Atom wmDeleteWindow;
        Atom wmHints;
        Atom wmState;
        Atom netWmState;
        Atom netWmStateMaximizedVert;
        Atom netWmStateMaximizedHorz;
        Atom clipboard;
        Atom utf8String;
        Atom textPlain;
        Atom textPlainUtf8;
        Atom auiClipboard;
        Atom incr;
        Atom targets;
        Atom stringAtom;
        Atom textAtom;
        Atom timestampAtom;
        Atom multiple;
        Atom netWmSyncRequest;
        Atom netWmSyncRequestCounter;
        Atom netWmIcon;
        Atom cardinal;
    } ourAtoms;

    ~PlatformAbstractionX11() override = default;

    // CURSOR
    void applyNativeCursor(const ACursor &cursor, AWindow *pWindow) override;
    _<ACursor::Custom> createCustomCursor(AImageView image, glm::ivec2 hotspot) override;

    // CLIPBOARD
    void setClipboardText(const AString& text) override;
    AString getClipboardText() override;

    // INPUT
    AInput::Key inputFromNative(int k) override;
    int inputToNative(AInput::Key key) override;
    bool inputIsKeyDown(AInput::Key k) override;
    _unique<AImeConnection::IServer> createImeConnection(
        AWindow& window, const _<AImeConnection>& connection) override;

    // PLATFORM/DESKTOP
    glm::ivec2 desktopGetMousePosition() override;
    void desktopSetMousePosition(glm::ivec2 pos) override;


    // WINDOW
    void windowSetTitle(AWindow& window, const AString& title) override;
    void windowSetResizable(AWindow& window, bool resizable) override;
    bool windowIsResizable(AWindow& window) const override;
    float windowFetchDpiFromSystem(AWindow& window) override;
    void windowRestore(AWindow& window) override;
    void windowMinimize(AWindow& window) override;
    bool windowIsMinimized(AWindow& window) const override;
    bool windowIsMaximized(AWindow& window) const override;
    void windowMaximize(AWindow& window) override;
    glm::ivec2 windowGetPosition(AWindow& window) const override;
    void windowFlagRedraw(AWindow& window) override;
    void windowShow(AWindow& window) override;
    void windowActivate(AWindow& window, const AString& activationToken) override;
    void windowSetSize(AWindow& window, glm::ivec2 size) override;
    void windowSetGeometry(AWindow& window, int x, int y, int width, int height) override;
    void windowSetIcon(AWindow& window, const AImage& image) override;
    void windowHide(AWindow& window) override;
    void windowManagerNotifyProcessMessages() override;
    void windowManagerLoop() override;
    void windowBlockUserInput(AWindow& window, bool blockUserInput) override;
    void windowAllowDragNDrop(AWindow& window) override;
    void windowShowTouchscreenKeyboardImpl(AWindow& window) override;
    void windowHideTouchscreenKeyboardImpl(AWindow& window) override;
    void windowMoveToCenter(AWindow& window) override;
    void windowAnnounceMinMaxSize(AWindow& window) override;
    void windowBeginMove(AWindow& window) override;
    void windowBeginResize(AWindow& window, ResizeEdge edge) override;
    bool windowHasNativeResizeBorders(AWindow& window) override;
    void windowManagerInitNativeWindow(const IRenderingContext::Init& init) override;
    float windowGetDpiRatio(AWindow& window) override;
    AMessageBox::ResultButton messageBoxShow(
        AWindow* parent, const AString& title, const AString& message, AMessageBox::Icon icon,
        AMessageBox::Button b) override;

private:
    void xApplyInit(AWindow& window);
    void xApplyMotifHints(AWindow& window);
    void xApplySizeHints(AWindow& window, glm::ivec2 size);
    void xProcessEvent(XEvent& ev);
    void xClipboardClear(const XSelectionClearEvent& event);
    bool xClipboardPropertyNotify(const XPropertyEvent& event);
    void xHandleClipboard(const XEvent& ev);

    Pipe mNotifyPipe;
    std::atomic_bool mFastPathNotify = false;
};