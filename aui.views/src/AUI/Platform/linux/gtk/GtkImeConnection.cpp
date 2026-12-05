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

#include "AUIWidgetPrivate.h"
#include <AUI/Common/AStringView.h>
#include <AUI/Platform/linux/AGlibPtr.h>
#include <AUI/Util/ARaiiHelper.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>

using namespace aui::gtk4_fake;

namespace {

double widgetScale(GtkWidget* widget) {
    auto native = gtk_widget_get_native(widget);
    auto surface = native ? gtk_native_get_surface(native) : nullptr;
    return surface ? gdk_surface_get_scale(surface) : gtk_widget_get_scale_factor(widget);
}

std::pair<GdkRectangle, double> caretArea(GtkWidget* widget, ARect<int> rect) {
    const double scale = widgetScale(widget);
    // AUI renders its entire window content into this widget. Decorations and native surface transforms
    // are outside that coordinate space; only physical-pixel to widget-logical scaling is needed.
    const auto x = static_cast<int>(std::floor(rect.p1.x / scale));
    const auto y = static_cast<int>(std::floor(rect.p1.y / scale));
    return {
        GdkRectangle {
            .x = x,
            .y = y,
            .width = std::max(1, static_cast<int>(std::ceil(rect.p2.x / scale)) - x),
            .height = std::max(1, static_cast<int>(std::ceil(rect.p2.y / scale)) - y),
        },
        scale,
    };
}

// Pango ranges and GTK surrounding positions are UTF-8 bytes; GTK preedit cursor and deletion offsets are characters.
size_t characterOffset(const char* text, size_t bytes, size_t byteOffset) {
    return g_utf8_pointer_to_offset(text, text + std::min(bytes, byteOffset));
}

int byteOffset(AStringView text, size_t character) {
    return static_cast<int>(text.utf8().substr(0, character).sizeBytes());
}

} // namespace

class GtkImeConnection final : public AImeConnection::IServer {
public:
    GtkImeConnection(AUIWidget* widget, const _<AImeConnection>& connection)
        : mConnection(connection), mContext(gtk_im_multicontext_new()) {
        g_weak_ref_init(&mWidget, G_OBJECT(widget));
        gtk_im_context_set_client_widget(mContext.value(), GTK_WIDGET(widget));
        gtk_im_context_set_use_preedit(mContext.value(), true);
        g_object_set(
            mContext.value(), "input-purpose",
            connection->isPassword() ? GTK_INPUT_PURPOSE_PASSWORD : GTK_INPUT_PURPOSE_FREE_FORM,
            "input-hints",
            connection->isPassword() ? GTK_INPUT_HINT_NO_SPELLCHECK | GTK_INPUT_HINT_PRIVATE : GTK_INPUT_HINT_NONE,
            nullptr);
        g_signal_connect(mContext.value(), "commit", G_CALLBACK(+[](GtkIMContext*, const char* text, GtkImeConnection* self) {
            if (auto connection = self->client()) {
                connection->commit(AString::fromUtf8(text));
            }
        }), this);
        g_signal_connect(mContext.value(), "preedit-start", G_CALLBACK(+[](GtkIMContext*, GtkImeConnection* self) {
            self->preedit();
        }), this);
        g_signal_connect(mContext.value(), "preedit-changed", G_CALLBACK(+[](GtkIMContext*, GtkImeConnection* self) {
            self->preedit();
        }), this);
        g_signal_connect(mContext.value(), "preedit-end", G_CALLBACK(+[](GtkIMContext*, GtkImeConnection* self) {
            if (auto connection = self->client()) {
                connection->preedit({});
            }
        }), this);
        g_signal_connect(mContext.value(), "retrieve-surrounding", G_CALLBACK(+[](GtkIMContext* context, GtkImeConnection* self) -> gboolean {
            auto connection = self->client();
            if (!connection) {
                return false;
            }
            auto surrounding = connection->surrounding();
            if (!surrounding || connection->isPassword()) {
                gtk_im_context_set_surrounding_with_selection(context, "", 0, 0, 0);
                return false;
            }
            if (surrounding->text.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
                return false; // GTK's byte length and indices are signed int.
            }
            gtk_im_context_set_surrounding_with_selection(
                context, surrounding->text.c_str(), static_cast<int>(surrounding->text.size()),
                byteOffset(surrounding->text, surrounding->cursor),
                byteOffset(surrounding->text, surrounding->anchor));
            return true;
        }), this);
        g_signal_connect(mContext.value(), "delete-surrounding", G_CALLBACK(+[](GtkIMContext*, gint offset, gint count, GtkImeConnection* self) -> gboolean {
            // Unlike set_surrounding, GTK already reports these offsets in Unicode characters.
            if (auto connection = self->client(); connection && count >= 0 && !connection->isPassword()) {
                return connection->deleteSurrounding(offset, static_cast<unsigned>(count));
            }
            return false;
        }), this);

        // Disable the legacy route before native shutdown: reset text must never become ordinary character input.
        auto legacyWasFocused = widget->activeImContext == widget->imContext && widget->activeFocused;
        widget->imeServer = this;
        widget->activeImContext = mContext.value();
        widget->activeFocused = false;
        if (legacyWasFocused) {
            gtk_im_context_focus_out(widget->imContext);
        }
        gtk_im_context_reset(widget->imContext);
        gtk_event_controller_key_set_im_context(widget->keyController, mContext.value());
        widget->focusActiveContext();
    }

    ~GtkImeConnection() override {
        // focusOut normally ran through finish(); destruction itself must not promote unfinished preedit.
        const bool finished = mState == State::FINISHED;
        mState = State::FINISHED;
        g_signal_handlers_disconnect_by_data(mContext.value(), this);
        if (auto object = AGlibPtr<GObject>(static_cast<GObject*>(g_weak_ref_get(&mWidget)))) {
            auto widget = AUI_WIDGET_WIDGET(object.value());
            if (widget->imeServer == this) {
                widget->imeServer = nullptr;
            }
            if (widget->activeImContext == mContext.value()) {
                widget->activeImContext = nullptr;
                widget->activeFocused = false;
                if (!widget->disposing) {
                    gtk_event_controller_key_set_im_context(widget->keyController, nullptr);
                    gtk_im_context_reset(widget->imContext);
                    widget->activeImContext = widget->imContext;
                    gtk_event_controller_key_set_im_context(widget->keyController, widget->imContext);
                    widget->focusActiveContext();
                }
            }
        }
        if (!finished) {
            gtk_im_context_focus_out(mContext.value());
        }
        gtk_im_context_reset(mContext.value());
        gtk_im_context_set_client_widget(mContext.value(), nullptr);
        g_weak_ref_clear(&mWidget);
    }

    void cancel() override {
        if (mState != State::ACTIVE) {
            return;
        }
        mState = State::RESETTING;
        ARaiiHelper restoreState = [&] {
            if (mState == State::RESETTING) {
                mState = State::ACTIVE;
            }
        };
        gtk_im_context_reset(mContext.value());
    }

    void focusOut() override {
        if (mState == State::FINISHING || mState == State::FINISHED) {
            return;
        }
        mState = State::FINISHING;
        ARaiiHelper finishState = [&] { mState = State::FINISHED; };
        // Genuine synchronous commits still target the old connection until this call returns.
        gtk_im_context_focus_out(mContext.value());
        mState = State::FINISHED;
        gtk_im_context_reset(mContext.value());
    }

    void updateCaret(ARect<int> rect) override {
        mCaret = rect;
        if (auto object = AGlibPtr<GObject>(static_cast<GObject*>(g_weak_ref_get(&mWidget)))) {
            auto widget = GTK_WIDGET(object.value());
            const auto [area, scale] = caretArea(widget, rect);
            mScale = scale;
            gtk_im_context_set_cursor_location(mContext.value(), &area);
        }
    }

    void refreshScale() {
        if (!mCaret) {
            return;
        }
        auto object = AGlibPtr<GObject>(static_cast<GObject*>(g_weak_ref_get(&mWidget)));
        if (!object || widgetScale(GTK_WIDGET(object.value())) == mScale) {
            return;
        }
        updateCaret(*mCaret);
    }

private:
    enum class State { ACTIVE, RESETTING, FINISHING, FINISHED };

    _<AImeConnection> client() const {
        if (mState != State::ACTIVE && mState != State::FINISHING) {
            return nullptr;
        }
        auto connection = mConnection.lock();
        return connection && connection->active() ? connection : nullptr;
    }

    void preedit() {
        auto connection = client();
        if (!connection) {
            return;
        }
        auto [text, attributes, cursor] = [&] {
            gchar* text = nullptr;
            PangoAttrList* attributes = nullptr;
            gint cursor = 0;
            gtk_im_context_get_preedit_string(mContext.value(), &text, &attributes, &cursor);
            return std::tuple {
                aui::ptr::manage_unique(text, [](gchar* value) { g_free(value); }),
                aui::ptr::manage_unique(attributes, [](PangoAttrList* value) { pango_attr_list_unref(value); }),
                cursor,
            };
        }();
        AImeConnection::Preedit result;
        if (text) {
            const AStringView view(text.get());
            const auto bytes = view.size();
            for (auto c : view.utf8()) {
                result.text.push_back(c);
            }
            result.cursor = std::min(result.text.size(), static_cast<size_t>(std::max(0, cursor)));
            if (attributes) {
                auto iterator = aui::ptr::manage_unique(
                    pango_attr_list_get_iterator(attributes.get()),
                    [](PangoAttrIterator* value) { pango_attr_iterator_destroy(value); });
                do {
                    int begin = 0, end = 0;
                    pango_attr_iterator_range(iterator.get(), &begin, &end);
                    auto first = characterOffset(text.get(), bytes, static_cast<size_t>(std::max(0, begin)));
                    auto last = characterOffset(text.get(), bytes, static_cast<size_t>(std::max(0, end)));
                    if (first == last) {
                        continue;
                    }
                    if (auto underline = pango_attr_iterator_get(iterator.get(), PANGO_ATTR_UNDERLINE);
                        underline && reinterpret_cast<PangoAttrInt*>(underline)->value != 0) {
                        result.spans.push_back({
                            .begin = first,
                            .end = last,
                            .style = AImeConnection::Span::Style::UNDERLINE,
                        });
                    }
                    if (pango_attr_iterator_get(iterator.get(), PANGO_ATTR_BACKGROUND)) {
                        result.spans.push_back({
                            .begin = first,
                            .end = last,
                            .style = AImeConnection::Span::Style::SELECTED,
                        });
                    }
                } while (pango_attr_iterator_next(iterator.get()));
            }
        }
        connection->preedit(std::move(result));
    }

    _weak<AImeConnection> mConnection;
    AGlibPtr<GtkIMContext> mContext;
    GWeakRef mWidget;
    State mState = State::ACTIVE;
    AOptional<ARect<int>> mCaret;
    double mScale = 0;
};

void _AUIWidget::refreshImeScale() {
    if (imeServer) {
        imeServer->refreshScale();
    }
}

_unique<AImeConnection::IServer> aui_widget_create_ime_connection(
    GtkWidget* widget, const _<AImeConnection>& connection) {
    return std::make_unique<GtkImeConnection>(AUI_WIDGET_WIDGET(widget), connection);
}
