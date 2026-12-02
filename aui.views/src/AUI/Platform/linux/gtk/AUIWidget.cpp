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

#include "AUIWidget.h"
#include "gtk_functions.h"
#include <AUI/GL/gl.h>
#include <cassert>
#include <numeric>
#include <optional>
#include <algorithm>
#include <cmath>
#include <limits>
#include <cstring>
#include <AUI/Platform/linux/gtk/RenderingContextGtk.h>
#include <AUI/Platform/linux/gtk/PlatformAbstractionGtk.h>

using namespace aui::gtk4_fake;

#define AUI_WIDGET_TYPE (aui_widget_get_type ())
G_DECLARE_FINAL_TYPE (AUIWidget, aui_widget, AUI_WIDGET, WIDGET, GtkWidget)

extern bool gKeyStates[AInput::KEYCOUNT + 1];

namespace { class GtkImeConnection; }

struct _AUIWidget {
    GtkWidget parent;
    RenderingContextGtk* renderingContext = nullptr;
    GtkIMContext* imContext = nullptr; // legacy character-input context
    GtkIMContext* activeImContext = nullptr;
    GtkEventControllerKey* keyController = nullptr;
    bool nativeFocused = false;
    bool activeFocused = false;
    bool disposing = false;
    GtkImeConnection* imeServer = nullptr;
};

G_DEFINE_TYPE(AUIWidget, aui_widget, GTK_TYPE_WIDGET);

namespace {

void focusActiveContext(AUIWidget* widget) {
    if (widget->nativeFocused && !widget->activeFocused && widget->activeImContext && !widget->disposing) {
        widget->activeFocused = true;
        gtk_im_context_focus_in(widget->activeImContext);
    }
}

double widgetScale(GtkWidget* widget) {
    auto native = gtk_widget_get_native(widget);
    auto surface = native ? gtk_native_get_surface(native) : nullptr;
    return surface ? gdk_surface_get_scale(surface) : gtk_widget_get_scale_factor(widget);
}

// Pango ranges and GTK surrounding positions are UTF-8 bytes; GTK preedit cursor and deletion offsets are characters.
size_t characterOffset(const char* text, size_t bytes, size_t byteOffset) {
    return g_utf8_pointer_to_offset(text, text + std::min(bytes, byteOffset));
}

int byteOffset(const AString& text, size_t character) {
    const auto length = size_t(g_utf8_strlen(text.c_str(), text.size()));
    return int(g_utf8_offset_to_pointer(text.c_str(), std::min(character, length)) - text.c_str());
}

class GtkImeConnection final : public AImeConnection::IServer {
public:
    GtkImeConnection(AUIWidget* widget, const _<AImeConnection>& connection)
        : mConnection(connection), mContext(gtk_im_multicontext_new()) {
        g_weak_ref_init(&mWidget, G_OBJECT(widget));
        gtk_im_context_set_client_widget(mContext, GTK_WIDGET(widget));
        gtk_im_context_set_use_preedit(mContext, true);
        g_object_set(
            mContext, "input-purpose",
            connection->isPassword() ? GTK_INPUT_PURPOSE_PASSWORD : GTK_INPUT_PURPOSE_FREE_FORM,
            "input-hints",
            connection->isPassword() ? GTK_INPUT_HINT_NO_SPELLCHECK | GTK_INPUT_HINT_PRIVATE : GTK_INPUT_HINT_NONE,
            nullptr);
        g_signal_connect(mContext, "commit", G_CALLBACK(+[](GtkIMContext*, const char* text, GtkImeConnection* self) {
            if (auto connection = self->client()) {
                connection->commit(AString::fromUtf8(text));
            }
        }), this);
        g_signal_connect(mContext, "preedit-start", G_CALLBACK(+[](GtkIMContext*, GtkImeConnection* self) {
            self->preedit();
        }), this);
        g_signal_connect(mContext, "preedit-changed", G_CALLBACK(+[](GtkIMContext*, GtkImeConnection* self) {
            self->preedit();
        }), this);
        g_signal_connect(mContext, "preedit-end", G_CALLBACK(+[](GtkIMContext*, GtkImeConnection* self) {
            if (auto connection = self->client()) {
                connection->preedit({});
            }
        }), this);
        g_signal_connect(mContext, "retrieve-surrounding", G_CALLBACK(+[](GtkIMContext* context, GtkImeConnection* self) -> gboolean {
            auto connection = self->client();
            if (!connection) {
                return false;
            }
            auto surrounding = connection->surrounding();
            if (!surrounding || connection->isPassword()) {
                gtk_im_context_set_surrounding_with_selection(context, "", 0, 0, 0);
                return false;
            }
            if (surrounding->text.size() > size_t(std::numeric_limits<int>::max())) {
                return false; // GTK's byte length and indices are signed int.
            }
            gtk_im_context_set_surrounding_with_selection(
                context, surrounding->text.c_str(), int(surrounding->text.size()),
                byteOffset(surrounding->text, surrounding->cursor),
                byteOffset(surrounding->text, surrounding->anchor));
            return true;
        }), this);
        g_signal_connect(mContext, "delete-surrounding", G_CALLBACK(+[](GtkIMContext*, gint offset, gint count, GtkImeConnection* self) -> gboolean {
            // Unlike set_surrounding, GTK already reports these offsets in Unicode characters.
            if (auto connection = self->client(); connection && count >= 0 && !connection->isPassword()) {
                return connection->deleteSurrounding(offset, unsigned(count));
            }
            return false;
        }), this);

        // Disable the legacy route before native shutdown: reset text must never become ordinary character input.
        auto legacyWasFocused = widget->activeImContext == widget->imContext && widget->activeFocused;
        widget->imeServer = this;
        widget->activeImContext = mContext;
        widget->activeFocused = false;
        if (legacyWasFocused) {
            gtk_im_context_focus_out(widget->imContext);
        }
        gtk_im_context_reset(widget->imContext);
        gtk_event_controller_key_set_im_context(widget->keyController, mContext);
        focusActiveContext(widget);
    }

    ~GtkImeConnection() override {
        // focusOut normally ran through finish(); destruction itself must not promote unfinished preedit.
        mSuppress = true;
        g_signal_handlers_disconnect_by_data(mContext, this);
        if (auto object = g_weak_ref_get(&mWidget)) {
            auto widget = AUI_WIDGET_WIDGET(object);
            if (widget->imeServer == this) {
                widget->imeServer = nullptr;
            }
            if (widget->activeImContext == mContext) {
                widget->activeImContext = nullptr;
                widget->activeFocused = false;
                if (!widget->disposing) {
                    gtk_event_controller_key_set_im_context(widget->keyController, nullptr);
                    gtk_im_context_reset(widget->imContext);
                    widget->activeImContext = widget->imContext;
                    gtk_event_controller_key_set_im_context(widget->keyController, widget->imContext);
                    focusActiveContext(widget);
                }
            }
            g_object_unref(object);
        }
        if (!mFinished) {
            gtk_im_context_focus_out(mContext);
        }
        gtk_im_context_reset(mContext);
        gtk_im_context_set_client_widget(mContext, nullptr);
        g_object_unref(mContext);
        g_weak_ref_clear(&mWidget);
    }

    void cancel() override {
        mSuppress = true;
        gtk_im_context_reset(mContext);
        mSuppress = false;
    }

    void focusOut() override {
        if (mFinished) {
            return;
        }
        mFinished = true;
        // Genuine synchronous commits still target the old connection until this call returns.
        gtk_im_context_focus_out(mContext);
        mSuppress = true;
        gtk_im_context_reset(mContext);
    }

    void updateCaret(ARect<int> rect) override {
        mCaret = rect;
        if (auto object = g_weak_ref_get(&mWidget)) {
            auto widget = GTK_WIDGET(object);
            const double scale = mScale = widgetScale(widget);
            // AUI renders its entire window content into this widget. Decorations and native surface transforms
            // are outside that coordinate space; only physical-pixel to widget-logical scaling is needed.
            const auto x = int(std::floor(rect.p1.x / scale));
            const auto y = int(std::floor(rect.p1.y / scale));
            GdkRectangle area {
                x, y, std::max(1, int(std::ceil(rect.p2.x / scale)) - x),
                std::max(1, int(std::ceil(rect.p2.y / scale)) - y),
            };
            gtk_im_context_set_cursor_location(mContext, &area);
            g_object_unref(object);
        }
    }

    void refreshScale() {
        if (mCaret) {
            if (auto object = g_weak_ref_get(&mWidget)) {
                if (widgetScale(GTK_WIDGET(object)) != mScale) {
                    updateCaret(*mCaret);
                }
                g_object_unref(object);
            }
        }
    }

private:
    _<AImeConnection> client() const {
        if (mSuppress) {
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
        gchar* text = nullptr;
        PangoAttrList* attributes = nullptr;
        gint cursor = 0;
        gtk_im_context_get_preedit_string(mContext, &text, &attributes, &cursor);
        AImeConnection::Preedit result;
        if (text) {
            const size_t bytes = strlen(text);
            for (auto c : AUtf8View(text)) {
                result.text.push_back(c);
            }
            result.cursor = std::min(result.text.size(), size_t(std::max(0, cursor)));
            if (attributes) {
                auto iterator = pango_attr_list_get_iterator(attributes);
                do {
                    int begin = 0, end = 0;
                    pango_attr_iterator_range(iterator, &begin, &end);
                    auto first = characterOffset(text, bytes, size_t(std::max(0, begin)));
                    auto last = characterOffset(text, bytes, size_t(std::max(0, end)));
                    if (first == last) {
                        continue;
                    }
                    if (auto underline = pango_attr_iterator_get(iterator, PANGO_ATTR_UNDERLINE);
                        underline && reinterpret_cast<PangoAttrInt*>(underline)->value != 0) {
                        result.spans.push_back({first, last, AImeConnection::Span::Style::UNDERLINE});
                    }
                    if (pango_attr_iterator_get(iterator, PANGO_ATTR_BACKGROUND)) {
                        result.spans.push_back({first, last, AImeConnection::Span::Style::SELECTED});
                    }
                } while (pango_attr_iterator_next(iterator));
                pango_attr_iterator_destroy(iterator);
            }
        }
        if (attributes) {
            pango_attr_list_unref(attributes);
        }
        g_free(text);
        connection->preedit(std::move(result));
    }

    _weak<AImeConnection> mConnection;
    GtkIMContext* mContext;
    GWeakRef mWidget;
    bool mSuppress = false;
    bool mFinished = false;
    AOptional<ARect<int>> mCaret;
    double mScale = 0;
};

} // namespace

_unique<AImeConnection::IServer> aui_widget_create_ime_connection(
    GtkWidget* widget, const _<AImeConnection>& connection) {
    return std::make_unique<GtkImeConnection>(AUI_WIDGET_WIDGET(widget), connection);
}

static GtkWidget* getEventWidget(GdkEvent* event) {
    auto surface = gdk_event_get_surface(event);
    if (surface && !gdk_surface_is_destroyed(surface))
        return GTK_WIDGET(gtk_native_get_for_surface(surface));

    return nullptr;
}

static glm::vec2 getEventPosition(GdkEvent* event, GtkWidget* widget) {
    double eventX, eventY;
    if (!gdk_event_get_position(event, &eventX, &eventY))
        return {};

    auto eventWidget = getEventWidget(event);
    auto native = gtk_widget_get_native(eventWidget);
    double nx, ny;
    gtk_native_get_surface_transform(native, &nx, &ny);
    eventX -= nx;
    eventY -= ny;

    graphene_point_t out { .x = 0, .y = 0 };
    if (auto p = graphene_point_t{ .x = float(eventX), .y = float(eventY) };
        !gtk_widget_compute_point(eventWidget, widget, &p, &out))
        return {};

    return glm::vec2 { out.x, out.y } * float(gdk_surface_get_scale(gtk_native_get_surface(native)));
}

static void aui_widget_init(AUIWidget* myWidget) {
    gtk_widget_set_focusable(GTK_WIDGET(myWidget), true);
    myWidget->imContext = gtk_im_multicontext_new();
    g_signal_connect(
        myWidget->imContext, "commit", G_CALLBACK(+[](GtkIMContext* im, const char* str, AUIWidget* widget) {
            if (widget->disposing || widget->activeImContext != im) {
                return;
            }
            for (auto c : AUtf8View(str)) {
                widget->renderingContext->window().onCharEntered(c);
            }
        }),
        myWidget);
    // input methods (i.e., ibus) commit text only to a context that knows its widget and has the keyboard focus.
    gtk_im_context_set_client_widget(myWidget->imContext, GTK_WIDGET(myWidget));
    myWidget->activeImContext = myWidget->imContext;
    if (auto focusController = gtk_event_controller_focus_new()) {
        g_signal_connect(
            focusController, "enter",
            G_CALLBACK(+[](GtkEventController*, AUIWidget* widget) {
                widget->nativeFocused = true;
                widget->renderingContext->window().onFocusAcquired();
                if (widget->activeImContext == widget->imContext) {
                    focusActiveContext(widget);
                }
            }),
            myWidget);
        g_signal_connect(
            focusController, "leave",
            G_CALLBACK(+[](GtkEventController*, AUIWidget* widget) {
                widget->nativeFocused = false;
                if (widget->activeImContext == widget->imContext && widget->activeFocused) {
                    widget->activeFocused = false;
                    gtk_im_context_focus_out(widget->imContext);
                }
                widget->renderingContext->window().onFocusLost();
            }),
            myWidget);
        gtk_widget_add_controller(GTK_WIDGET(myWidget), focusController);
    }

    if (auto keyController = gtk_event_controller_key_new()) {
        myWidget->keyController = GTK_EVENT_CONTROLLER_KEY(keyController);
        auto keyPressed =
            [](GtkEventController* controller, guint keyval, guint keycode, GdkModifierType modifiers,
               AUIWidget* widget) -> gboolean {
            auto key = PlatformAbstractionGtk::inputFromNative2(keyval);
            gKeyStates[key] = true;
            widget->renderingContext->window().onKeyDown(key);
            return true;
        };
        auto keyReleased =
            [](GtkEventController* controller, guint keyval, guint keycode, GdkModifierType modifiers,
               AUIWidget* widget) -> gboolean {
            auto key = PlatformAbstractionGtk::inputFromNative2(keyval);
            gKeyStates[key] = false;
            widget->renderingContext->window().onKeyUp(key);
            return true;
        };
        g_signal_connect(keyController, "key-pressed", G_CALLBACK(+keyPressed), myWidget);
        g_signal_connect(keyController, "key-released", G_CALLBACK(+keyReleased), myWidget);
        gtk_event_controller_key_set_im_context(GTK_EVENT_CONTROLLER_KEY(keyController), myWidget->imContext);
        gtk_widget_add_controller(GTK_WIDGET(myWidget), keyController);
    }

    if (auto legacyController = gtk_event_controller_legacy_new()) {
        auto handler = [](GtkEventControllerLegacy* sender, GdkEvent* event, gpointer user_data) {
            auto* widget = AUI_WIDGET_WIDGET(user_data);
            auto mouseButton = [&] {
                auto index = gdk_button_event_get_button(event);
                switch (index) {
                    default:
                    case 1:
                        return AInput::LBUTTON;
                    case 3:
                        return AInput::RBUTTON;
                    case 2:
                        return AInput::CBUTTON;
                }
            };

            switch (gdk_event_get_event_type(event)) {
                case GDK_MOTION_NOTIFY: {
                    auto position = getEventPosition(event, GTK_WIDGET(widget));
                    widget->renderingContext->window().onPointerMove(position, APointerMoveEvent {});
                    return true;
                }

                case GDK_BUTTON_PRESS: {
                    if (auto pa = dynamic_cast<PlatformAbstractionGtk*>(IPlatformAbstraction::currentSafe())) {
                        auto& press = pa->lastButtonPress;
                        press.device = gdk_event_get_device(event);
                        press.button = gdk_button_event_get_button(event);
                        press.time = gdk_event_get_time(event);
                        gdk_event_get_position(event, &press.x, &press.y);
                    }
                    auto position = getEventPosition(event, GTK_WIDGET(widget));

                    widget->renderingContext->window().onPointerPressed(APointerPressedEvent {
                      .position = position,
                      .pointerIndex = APointerIndex::button(mouseButton()),
                    });
                    return true;
                }

                case GDK_BUTTON_RELEASE: {
                    auto position = getEventPosition(event, GTK_WIDGET(widget));
                    widget->renderingContext->window().onPointerReleased(APointerReleasedEvent {
                      .position = position,
                      .pointerIndex = APointerIndex::button(mouseButton()),
                    });
                    return true;
                }

                case GDK_ENTER_NOTIFY: {
                    widget->renderingContext->window().onMouseEnter();
                    return true;
                }

                case GDK_LEAVE_NOTIFY: {
                    widget->renderingContext->window().onMouseLeave();
                    return true;
                }

                case GDK_SCROLL: {
                    auto delta = [&] {
                        double dx, dy;
                        gdk_scroll_event_get_deltas(event, &dx, &dy);
                        return glm::vec2 { dx, dy };
                    }();
                    if (gdk_scroll_event_get_unit(event) == GDK_SCROLL_UNIT_WHEEL) {
                        delta *= 120;
                    }
                    widget->renderingContext->window().onScroll({
                      .origin = widget->renderingContext->window().getMousePos(),
                      .delta = delta,
                      .kinetic = false,
                      .pointerIndex = APointerIndex::button(AInput::LBUTTON),
                    });
                    return true;
                }

                default:
                    return false;
            }
        };
        g_signal_connect(legacyController, "event", G_CALLBACK(+handler), myWidget);
        gtk_widget_add_controller(GTK_WIDGET(myWidget), legacyController);
    }

    /*
   gtk_widget_add_tick_callback(GTK_WIDGET(myWidget),
                                [](GtkWidget* widget, GdkFrameClock* frame_clock, gpointer user_data) -> gboolean {
                                    gtk_widget_queue_draw(widget);
                                    return G_SOURCE_CONTINUE; // Return TRUE to keep the callback active
                                },
                                nullptr, nullptr);
   // */
}

static void aui_widget_class_init(AUIWidgetClass* klass) {
    GTK_WIDGET_CLASS(klass)->realize = [](GtkWidget* widget) {
        GTK_WIDGET_CLASS(aui_widget_parent_class)->realize(widget);
        auto& context = *AUI_WIDGET_WIDGET(widget)->renderingContext;
        context.gtkRealize(widget);
        // the initial scale never triggers scale-factor notification, so apply it explicitly (like X11 does).
        context.gtkDoUnderContext([&] { context.window().updateDpi(); });
    };
    GTK_WIDGET_CLASS(klass)->unrealize = [](GtkWidget* widget) {
        GTK_WIDGET_CLASS(aui_widget_parent_class)->unrealize(widget);
        AUI_WIDGET_WIDGET(widget)->renderingContext->gtkUnrealize(widget);
    };
    GTK_WIDGET_CLASS(klass)->snapshot = [](GtkWidget* widget, GtkSnapshot* snapshot) {
        GTK_WIDGET_CLASS(aui_widget_parent_class)->snapshot(widget, snapshot);
        AUI_WIDGET_WIDGET(widget)->renderingContext->gtkSnapshot(widget, snapshot);
        if (auto server = AUI_WIDGET_WIDGET(widget)->imeServer) {
            server->refreshScale();
        }
    };

    GTK_WIDGET_CLASS(klass)->size_allocate = [](GtkWidget* widget, int width, int height, int baseline) {
        GTK_WIDGET_CLASS(aui_widget_parent_class)->size_allocate(widget, width, height, baseline);
        // popovers attached to this widget (popup windows, native menus) must be re-positioned and re-sized along with
        // it; GTK doesn't do that for custom widgets without a layout manager.
        for (auto child = gtk_widget_get_first_child(widget); child; child = gtk_widget_get_next_sibling(child)) {
            if (gtk_widget_get_mapped(child)) {
                gtk_popover_present(reinterpret_cast<GtkPopover*>(child));
            }
        }
    };

    G_OBJECT_CLASS(klass)->dispose = [](GObject* object) {
        // popups attached to this widget are still owned by their AWindows; just detach them.
        while (auto child = gtk_widget_get_first_child(GTK_WIDGET(object))) {
            gtk_widget_unparent(child);
        }
        auto widget = AUI_WIDGET_WIDGET(object);
        if (!widget->disposing) {
            widget->disposing = true;
            widget->nativeFocused = false;
            widget->renderingContext->window().onFocusLost();
            gtk_event_controller_key_set_im_context(widget->keyController, nullptr);
            widget->activeImContext = nullptr;
            g_signal_handlers_disconnect_by_data(widget->imContext, widget);
            gtk_im_context_reset(widget->imContext);
            gtk_im_context_set_client_widget(widget->imContext, nullptr);
            g_clear_object(&widget->imContext);
        }
        G_OBJECT_CLASS(aui_widget_parent_class)->dispose(object);
    };

    G_OBJECT_CLASS(klass)->notify = [](GObject* object, GParamSpec* pspec) {
        auto name = std::string_view(pspec->name);
        if (name == "scale-factor") {
            auto widget = AUI_WIDGET_WIDGET(object);

            widget->renderingContext->gtkDoUnderContext([&] { widget->renderingContext->window().updateDpi(); });
            gtk_widget_queue_draw(GTK_WIDGET(widget));
        }
    };
}

GtkWidget* aui_widget_new(RenderingContextGtk& renderingContext) {
    auto widget = AUI_WIDGET_WIDGET(g_object_new(AUI_WIDGET_TYPE, nullptr));
    widget->renderingContext = &renderingContext;
    renderingContext.mAUIWidget = reinterpret_cast<GtkWidget*>(widget);
    return GTK_WIDGET(widget);
}

void RenderingContextGtk::gtkDoUnderContext(const std::function<void()>& callback) { callback(); }
