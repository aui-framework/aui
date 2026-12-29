/*
 * AUI Framework - Declarative UI toolkit for modern C++20
 * Copyright (C) 2020-2026 Alex2772 and Contributors
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <AUI/Action/AShortcut.h>
#include <AUI/Util/ACursorSelectable.h>
#include <AUI/Common/AVector.h>
#include <AUI/Geometry2D/ARect.h>

/**
 * @brief Focus-scoped connection between an editable view and a native input method.
 * @details
 * [ASurface] owns the connection; it holds only a weak reference to its view. Native adapters own their input context
 * through [AImeConnection::IServer]. A new editing focus gets a new connection and native context. Adapters retain a
 * weak connection in callbacks, and must disconnect callbacks before destroying the native context.
 *
 * All operations run on the UI thread. Text offsets are Unicode code points, never UTF-8 bytes. Caret rectangles are
 * native-window-relative pixels; adapters convert them to their toolkit's coordinates. Preedit is presentation state:
 * it must not change committed text, selection, validation state, or ordinary text-change signals.
 *
 * finish() first cancels unconfirmed preedit, suppressing any forced commit during native reset. It then keeps the old
 * client reachable while native focus-out runs, allowing genuine synchronous commits, before invalidating callbacks.
 * Neither operation transfers state to another field. Native contexts which cannot provide client-rendered preedit
 * may retain native feedback.
 */
class API_AUI_VIEWS AImeConnection {
public:
    using Selection = ACursorSelectable::Selection;

    struct Span {
        enum class Style { UNDERLINE, SELECTED };
        size_t begin = 0;
        size_t end = 0;
        Style style = Style::UNDERLINE;
    };

    struct Preedit {
        std::u32string text;
        size_t cursor = 0;
        AVector<Span> spans;
    };

    struct Surrounding {
        AString text;
        size_t cursor = 0;
        size_t anchor = 0;
        /** @brief Committed range covered by the preedit, or the current selection when idle. */
        Selection replacement = {};
    };

    /**
     * @brief Editor side of the connection, implemented by text fields and text areas.
     * @details A rejected commit leaves the complete text and original selection unchanged. Password editors do not
     * expose surrounding text. An empty preedit ends its display, but may be followed by a commit in the same native
     * transaction, so it must not discard the original replacement range.
     */
    class API_AUI_VIEWS IClient {
        friend class AImeConnection;

    public:
        virtual ~IClient();
        virtual void imePreedit(Preedit preedit, AOptional<Selection> replacement) = 0;
        virtual bool imeCommit(AString text, AOptional<Selection> replacement) = 0;
        virtual void imeCancel() = 0;
        /** @brief Completes pending geometry work before a native caret query, outside rendering. */
        virtual void imePrepareCaret() = 0;
        virtual ARect<int> imeCaretRect() = 0;
        virtual AOptional<Surrounding> imeSurrounding() const = 0;
        virtual bool imeDeleteSurrounding(int offset, unsigned count) = 0;
        virtual bool imeIsEditable() const noexcept = 0;
        virtual bool imeIsPassword() const noexcept = 0;

        _<AImeConnection> imeConnection() const noexcept { return mConnection.lock(); }

    private:
        _weak<AImeConnection> mConnection;
    };

    /**
     * @brief Native adapter, owned exclusively by its connection.
     * @details The connection calls cancel() before focusOut(), which may still synchronously commit confirmed text.
     * cancel() resets native preedit, discarding returned unconfirmed text. Destruction disconnects callbacks and
     * releases the native context. A server must not hold a strong reference to its connection or editor.
     */
    class IServer {
    public:
        virtual ~IServer() = default;
        virtual void cancel() = 0;
        virtual void focusOut() = 0;
        virtual void updateCaret(ARect<int> rect) = 0;
        /** @brief Optional native emoji chooser; unsupported adapters leave both operations disabled. */
        virtual bool supportsEmojiPicker() const { return false; }
        virtual bool showEmojiPicker() { return false; }
    };

    /**
     * @brief Modifier keys held when a key is pressed. Either side of a modifier counts.
     */
    struct Modifiers {
        bool control = false;
        bool shift = false;
        bool alt = false;
        bool system = false;

        /**
         * @return the modifiers [AInput::isKeyDown] reports as held.
         */
        static Modifiers held();
    };

    /**
     * @brief Shortcut that opens the emoji picker of a server that supports one.
     */
    static AShortcut emojiPickerShortcut() { return AInput::LCONTROL + AInput::SEMICOLON; }

    /**
     * @return whether pressing `key` with `modifiers` held is emojiPickerShortcut.
     */
    static bool isEmojiPickerShortcut(AInput::Key key, Modifiers modifiers) noexcept {
        return key == AInput::SEMICOLON && modifiers.control && !modifiers.shift && !modifiers.alt &&
               !modifiers.system;
    }

    static _<AImeConnection> create(const _<IClient>& client);

    /**
     * @brief Builds a preedit from UTF-16 offsets, as Win32 IMM and AppKit report a composition.
     * @param text composition text.
     * @param cursor caret offset in UTF-16 units.
     * @param targetBegin start of the clause being converted, in UTF-16 units.
     * @param targetEnd end of that clause; equal to `targetBegin` when no clause is targeted.
     * @details The targeted clause is drawn selected and the rest of the composition underlined. Offsets past the end
     * of `text` or inside a surrogate pair are clamped to a code point boundary.
     */
    static Preedit preeditFromUtf16(std::u16string_view text, size_t cursor, size_t targetBegin, size_t targetEnd);

    ~AImeConnection();
    AImeConnection(const AImeConnection&) = delete;
    AImeConnection& operator=(const AImeConnection&) = delete;

    void setServer(_unique<IServer> server);
    /**
     * @brief Preview or commit a replacement in committed code points, without first deleting the original text.
     * @details An omitted range keeps the active composition's range or uses the editor selection.
     */
    void preedit(Preedit preedit, AOptional<Selection> replacement = std::nullopt);
    bool commit(AString text, AOptional<Selection> replacement = std::nullopt);
    bool deleteSurrounding(int offset, unsigned count);
    AOptional<Surrounding> surrounding() const;
    bool isPassword() const;
    bool isEditable() const;
    bool active() const noexcept { return mState != State::FINISHED && !mClient.expired(); }
    void updateCaret();
    /** @brief Available only for an active editable client with a supporting native adapter. */
    bool supportsEmojiPicker() const;
    /** @brief Cancels preedit without changing selection, then opens the native chooser at the caret. */
    bool showEmojiPicker();
    void cancel();
    void finish();

private:
    enum class State { ACTIVE, RESETTING, CLOSING_RESET, CLOSING, FINISHED };

    explicit AImeConnection(const _<IClient>& client);
    _<IClient> client() const noexcept;
    void reset();
    void finishAfterReset();

    _weak<IClient> mClient;
    _unique<IServer> mServer;
    AOptional<ARect<int>> mLastCaret;
    State mState = State::ACTIVE;
};
