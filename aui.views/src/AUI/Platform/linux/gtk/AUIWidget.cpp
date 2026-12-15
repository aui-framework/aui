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
#include <string_view>
#include <utility>
#include <AUI/Platform/linux/gtk/RenderingContextGtk.h>
#include <AUI/Platform/linux/gtk/PlatformAbstractionGtk.h>
#include <AUI/Platform/linux/gtk/gdkkeysyms.h>

using namespace aui::gtk4_fake;

extern bool gKeyStates[AInput::KEYCOUNT + 1];

G_DEFINE_TYPE(AUIWidget, aui_widget, GTK_TYPE_WIDGET);

void _AUIWidget::focusActiveContext() {
    if (nativeFocused && !activeFocused && activeImContext && !disposing) {
        activeFocused = true;
        gtk_im_context_focus_in(activeImContext);
    }
}

GtkWidget* _AUIWidget::ensureEmojiChooser() {
    if (!emojiChooser && !disposing) {
        emojiChooser = gtk_emoji_chooser_new();
        gtk_widget_set_parent(emojiChooser, GTK_WIDGET(this));
        gtk_popover_set_position(reinterpret_cast<GtkPopover*>(emojiChooser), GTK_POS_BOTTOM);
    }
    return emojiChooser;
}

void _AUIWidget::prepareEmojiChooser() {
    if (emojiChooser || emojiChooserSource || disposing) {
        return;
    }
    emojiChooserSource = g_idle_add(
        +[](gpointer data) -> gboolean {
            auto self = static_cast<AUIWidget*>(data);
            self->ensureEmojiChooser();
            // GtkEmojiChooser fills its sections from default priority idle callbacks. A lower priority measures the
            // chooser once it is full, which is the size the first popup asks for.
            self->emojiChooserSource = g_idle_add_full(
                G_PRIORITY_LOW,
                +[](gpointer data) -> gboolean {
                    auto self = static_cast<AUIWidget*>(data);
                    self->emojiChooserSource = 0;
                    if (self->emojiChooser) {
                        gtk_widget_realize(self->emojiChooser);
                        // A hidden popover measures as empty; its contents keep their size cached for the popup.
                        if (auto contents = gtk_widget_get_first_child(self->emojiChooser)) {
                            GtkRequisition natural;
                            gtk_widget_get_preferred_size(contents, nullptr, &natural);
                        }
                    }
                    return G_SOURCE_REMOVE;
                },
                self, nullptr);
            return G_SOURCE_REMOVE;
        },
        this);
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

static AImeConnection::Modifiers heldModifiers(GdkModifierType modifiers) {
    return {
        .control = (modifiers & GDK_CONTROL_MASK) != 0,
        .shift = (modifiers & GDK_SHIFT_MASK) != 0,
        .alt = (modifiers & GDK_ALT_MASK) != 0,
        .system = (modifiers & (GDK_SUPER_MASK | GDK_HYPER_MASK | GDK_META_MASK)) != 0,
    };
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
                    widget->focusActiveContext();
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

    // Track modifiers across native popovers and dispatch their shortcut before IM filtering can defer the key.
    if (auto stateController = gtk_event_controller_key_new()) {
        gtk_event_controller_set_propagation_phase(stateController, GTK_PHASE_CAPTURE);
        gtk_event_controller_set_propagation_limit(stateController, GTK_LIMIT_NONE);
        g_signal_connect(
            stateController, "key-pressed",
            G_CALLBACK(+[](GtkEventController*, guint keyval, guint, GdkModifierType modifiers,
                           AUIWidget* widget) -> gboolean {
                auto key = PlatformAbstractionGtk::inputFromNative2(keyval);
                if (key != AInput::UNKNOWN) {
                    gKeyStates[key] = true;
                }
                if (!AImeConnection::isEmojiPickerShortcut(key, heldModifiers(modifiers)) ||
                    (modifiers & GDK_BUTTON1_MASK) ||
                    !gtk_widget_has_focus(GTK_WIDGET(widget))) {
                    return false;
                }
                auto view = widget->renderingContext->window().getFocusedView();
                auto client = dynamic_cast<AImeConnection::IClient*>(view.get());
                auto connection = client ? client->imeConnection() : nullptr;
                return connection && connection->showEmojiPicker();
            }),
            myWidget);
        g_signal_connect(
            stateController, "key-released",
            G_CALLBACK(+[](GtkEventController*, guint keyval, guint, GdkModifierType, gpointer) {
                auto key = PlatformAbstractionGtk::inputFromNative2(keyval);
                if (key != AInput::UNKNOWN) {
                    gKeyStates[key] = false;
                }
            }),
            nullptr);
        gtk_widget_add_controller(GTK_WIDGET(myWidget), stateController);
    }

    if (auto keyController = gtk_event_controller_key_new()) {
        myWidget->keyController = GTK_EVENT_CONTROLLER_KEY(keyController);
        auto keyPressed =
            [](GtkEventController* controller, guint keyval, guint keycode, GdkModifierType modifiers,
               AUIWidget* widget) -> gboolean {
            if (!gtk_widget_has_focus(GTK_WIDGET(widget))) {
                return false;
            }
            auto key = PlatformAbstractionGtk::inputFromNative2(keyval);
            widget->renderingContext->window().onKeyDown(key);
            // The IM context did not take this press. Return types a line break, as on the other platforms.
            if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
                widget->renderingContext->window().onCharEntered('\r');
            }
            return true;
        };
        auto keyReleased =
            [](GtkEventController* controller, guint keyval, guint keycode, GdkModifierType modifiers,
               AUIWidget* widget) {
            if (!gtk_widget_has_focus(GTK_WIDGET(widget))) {
                return;
            }
            auto key = PlatformAbstractionGtk::inputFromNative2(keyval);
            widget->renderingContext->window().onKeyUp(key);
            return;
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
                    case 8:
                        return AInput::BBUTTON;
                    case 9:
                        return AInput::FBUTTON;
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
        AUI_WIDGET_WIDGET(widget)->refreshImeScale();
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
        auto widget = AUI_WIDGET_WIDGET(object);
        const bool firstDispose = !widget->disposing;
        // Unparenting a chooser can emit closed. It must not restore focus while its native window is disposing.
        widget->disposing = true;
        if (widget->emojiChooserSource) {
            g_source_remove(std::exchange(widget->emojiChooserSource, 0));
        }
        widget->emojiChooser = nullptr;
        // popups attached to this widget are still owned by their AWindows; just detach them.
        while (auto child = gtk_widget_get_first_child(GTK_WIDGET(object))) {
            gtk_widget_unparent(child);
        }
        if (firstDispose) {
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
