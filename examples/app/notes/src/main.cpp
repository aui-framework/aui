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

#include <range/v3/all.hpp>

#include <AUI/Platform/AWindow.h>
#include <AUI/Platform/Entry.h>
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/AScrollArea.h>
#include <AUI/View/ASplitter.h>
#include <AUI/View/ATextArea.h>
#include <AUI/Model/AListModel.h>
#include "AUI/View/AButton.h"
#include "AUI/View/ADrawableView.h"
#include "AUI/Json/Conversion.h"
#include "AUI/IO/AFileInputStream.h"
#include "AUI/Reflect/for_each_field.h"
#include "AUI/Platform/AMessageBox.h"
#include "AUI/View/ASpacerFixed.h"
#include "AUI/View/Dynamic.h"

#include <AUI/View/AForEachUI.h>
#include <AUI/Util/AWordWrappingEngineImpl.h>

static constexpr auto LOG_TAG = "Notes";

using namespace aui;
using namespace ass;

struct Note {
    AProperty<AString> title;
    AProperty<AString> content;
};

AJSON_FIELDS(Note, AJSON_FIELDS_ENTRY(title) AJSON_FIELDS_ENTRY(content))

class TitleTextArea : public ATextArea {
public:
    using ATextArea::ATextArea;
    void onCharEntered(AChar c) override {
        if (c == '\r') {
            ASurface::current()->focusNextView();
            return;
        }
        ATextArea::onCharEntered(c);
    }
};

/// [notePreview]
_<AView> notePreview(const _<Note>& note) {
    auto stringOneLinePreview = [](const AString& s) -> AString {
        if (s.empty()) {
            return "Empty";
        }
        return s.restrictLength(100, "").replacedAll('\n', ' ');
    };

    return Vertical {
        .modifier = Modifier {} | Padding { 4_dp, 8_dp } | BorderRadius { 8_dp } | Margin { 4_dp, 8_dp }
    } += {
        Label {
          .modifier = Modifier {} | FontSize { 10_pt } | ATextOverflow::ELLIPSIS,
          .text = AUI_REACT(stringOneLinePreview(note->title)),
        },
        Label {
          .modifier = Modifier {} | ATextOverflow::ELLIPSIS | Opacity { 0.7f },
          .text = AUI_REACT(stringOneLinePreview(note->content)),
        },
    };
}
/// [notePreview]

/// [noteEditor]
_<AView> noteEditor(const _<Note>& note) {
    if (note == nullptr) {
        return Centered {} += {
            Label { .text = "No note selected" },
        };
    }
    auto fields = Vertical { .modifier = Padding { 8_dp, 16_dp } } += {
        _new<TitleTextArea>("Untitled") AUI_LET {
                it->setCustomStyle({ FontSize { 14_pt }, Expanding { 1, 0 } });
                AObject::biConnect(note->title, it->text());
                if (note->content.raw.empty()) {
                    it->focus();
                }
            },
        _new<ATextArea>("Text") AUI_OVERRIDE_STYLE { Expanding {} } && note->content,
    };
    return ScrollArea {} += {
        fields,
    };
}
/// [noteEditor]

struct NotesState {
    AProperty<AVector<_<Note>>> notes;
    AProperty<_<Note>> currentNote;
    AProperty<bool> dirty = false;

    /// [load]
    void load() {
        try {
            if (!"notes.json"_path.isRegularFileExists()) {
                return;
            }
            aui::from_json(AJson::fromStream(AFileInputStream("notes.json")), notes);
        } catch (const AException& e) {
            ALogger::info(LOG_TAG) << "Can't load notes: " << e;
        }
    }
    /// [load]

    /// [save]
    void save() {
        AFileOutputStream("notes.json") << aui::to_json(*notes);
        dirty = false;
    }
    /// [save]

    /// [newNote]
    void newNote() {
        auto note = aui::ptr::manage_shared(new Note { .title = "Untitled" });
        notes.writeScope()->push_back(note);
        currentNote = std::move(note);
    }
    /// [newNote]

    /// [deleteCurrentNote]
    void deleteCurrentNote() {
        if (currentNote == nullptr) {
            return;
        }
        if (AMessageBox::show(
                dynamic_cast<AWindow*>(AWindow::current()), "Do you really want to delete this note?",
                "{}\n\nThis operation is irreversible!"_format((*currentNote)->title), AMessageBox::Icon::NONE,
                AMessageBox::Button::OK_CANCEL) != AMessageBox::ResultButton::OK) {
            return;
        }

        auto it = ranges::find(*notes, *currentNote);
        it = notes.writeScope()->erase(it);
        currentNote = it != notes->end() ? *it : nullptr;
    }
    /// [deleteCurrentNote]

    void markDirty() { dirty = true; }

    void observeChangesForDirty(const _<Note>& note) {
        aui::reflect::for_each_field_value(
            *note,
            aui::lambda_overloaded {
              [&](auto& field) {},
              [&](APropertyReadable auto& field) {
                  ALOG_DEBUG(LOG_TAG) << "Observing for changes " << &field;
                  AObject::connect(field.changed, AObject::GENERIC_OBSERVER, [this] { markDirty(); });
              },
            });
    }
};

class MainWindow : public AWindow {
public:
    MainWindow() : AWindow("Notes") {
        setExtraStylesheet(AStylesheet {
          {
            c(".plain_bg"),
            BackgroundSolid { AColor::WHITE },
          },
          {
            t<AWindow>(),
            Padding { 0 },
          },
        });

        auto state = _new<NotesState>();
        state->load();

        AObject::connect(state->notes.changed, [state] { state->markDirty(); });

        auto saveButton =
            Button {
                .modifier = AUI_REACT(Modifier {} | Enabled { *state->dirty }),
                .onClick = [state] { state->save(); },
            } += {
                Horizontal {} +=
                {
                  Icon { .url = ":img/save.svg" },
                  SpacerFixed { .space = 2_dp },
                  Label { .text = "Save" },
                },
            };
        auto newButton = Button { .onClick = [state] { state->newNote(); } } += {
            Horizontal {} +=
            {
              Icon { .url = ":img/new.svg" },
              SpacerFixed { .space = 2_dp },
              Label { .text = "New Note" },
            },
        };
        auto toolbar = Horizontal { .modifier = Modifier {} | LayoutSpacing { 4_dp } | Padding { 4_dp } } += {
            saveButton,
            newButton,
        };

        /// [scrollarea]
        auto notesList = AUI_DECLARATIVE_FOR(note, *state->notes, AVerticalLayout) {
            state->observeChangesForDirty(note);
            return notePreview(note) AUI_LET {
                AObject::connect(it->clicked, AObject::GENERIC_OBSERVER, [state, note] { state->currentNote = note; });
                it & state->currentNote > [note](AView& view, const _<Note>& currentNote) {
                    ALOG_DEBUG(LOG_TAG) << "currentNote == note " << currentNote << " == " << note;
                    view.setAssName(".plain_bg", currentNote == note);
                };
            };
        };
        auto notes = ScrollArea {} += {
            notesList,
        };
        /// [scrollarea]

        auto sidebar = Vertical { .modifier = MinSize { 200_dp } } += {
            Centered {} +=
            {
              toolbar,
            },
            notes,
        };

        auto deleteButton =
            Button {
                .modifier = AUI_REACT(Modifier {} | Enabled { state->currentNote != nullptr }),
                .onClick = [state] { state->deleteCurrentNote(); },
            } += {
                Horizontal {} +=
                {
                  Icon { .url = ":img/trash.svg" },
                  SpacerFixed { .space = 2_dp },
                  Label { .text = "Delete" },
                },
            };
        auto editor = Vertical { .modifier = Modifier {} | Expanding {} | MinSize { 200_dp } } += {
            Centered {} +=
            {
              deleteButton,
            },
            Dynamic { .modifier = Expanding {}, .content = AUI_REACT(noteEditor(state->currentNote)) },
        };
        setContents(
            Vertical {} += {
              ASplitter::Horizontal().withItems({ sidebar, editor << ".plain_bg" }).build() AUI_OVERRIDE_STYLE { Expanding {} },
            });

        if (state->notes->empty()) {
            state->newNote();
        }

        mState = state;
    }

    ~MainWindow() {
        if (mState->dirty) {
            mState->save();
        }
    }

private:
    _<NotesState> mState;
};

AUI_ENTRY {
    auto w = _new<MainWindow>();
    w->show();
    return 0;
}
