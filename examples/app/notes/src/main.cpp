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
#include "AUI/View/AButton.h"
#include "AUI/View/ADrawableView.h"
#include "AUI/Json/Conversion.h"
#include "AUI/IO/AFileInputStream.h"
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include "AUI/Platform/AMessageBox.h"
#include "AUI/View/ASpacerFixed.h"
#include <AUI/Layout/AStackedLayout.h>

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
_<AView> notePreview(const _<Note>& note, _<AProperty<_<Note>>> current) {
    auto stringOneLinePreview = [](const AString& s) -> AString {
        if (s.empty()) {
            return "Empty";
        }
        return s.restrictLength(100, "").replacedAll('\n', ' ');
    };

    const auto preview = Modifier {} | Padding { 4_dp, 8_dp } | Margin { 4_dp, 8_dp };
    const auto selected = preview | BackgroundSolidV2 { AColor::WHITE, AShapeRoundedRectangle { 8_dp } };
    return Vertical {
        .modifier = AUI_REACT(*current == note ? selected : preview),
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
        withModifier(_new<TitleTextArea>("Untitled"), Modifier {} | FontSize { 14_pt } | Expanding { 1, 0 }) AUI_LET {
            AObject::biConnect(note->title, it->text());
            if (note->content.raw.empty()) {
                it->focus();
            }
        },
        withModifier(_new<ATextArea>("Text"), Expanding {}) && note->content,
    };
    return ScrollArea {} += {
        fields,
    };
}
/// [noteEditor]

struct NotesState : AObject {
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
            for (const auto& note : *notes) {
                observeChangesForDirty(note);
            }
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
        observeChangesForDirty(note);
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
                AMessageBox::Button::OK_CANCEL)
            != AMessageBox::ResultButton::OK) {
            return;
        }

        auto it = ranges::find(*notes, *currentNote);
        it = notes.writeScope()->erase(it);
        currentNote = it != notes->end() ? *it : nullptr;
    }
    /// [deleteCurrentNote]

    void markDirty() { dirty = true; }

    void observeChangesForDirty(const _<Note>& note) {
        connect(note->title.changed, this, [this] { markDirty(); });
        connect(note->content.changed, this, [this] { markDirty(); });
    }
};

class MainWindow : public AWindow {
public:
    MainWindow() : AWindow("Notes") {
        auto state = _new<NotesState>();
        state->load();

        AObject::connect(state->notes.changed, state, &NotesState::markDirty);

        auto saveButton = Button {
            .modifier = AUI_REACT(Modifier {} | Enabled { *state->dirty }),
            .onClick = [state] { state->save(); },
        } += {
            Horizontal {} += {
                Icon { .url = ":img/save.svg" },
                SpacerFixed { .space = 2_dp },
                Label { .text = "Save" },
            },
        };
        auto newButton = Button { .onClick = [state] { state->newNote(); } } += {
            Horizontal {} += {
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
        auto notesList = Vertical {} += AUI_FOR(note, *state->notes) {
            auto preview = notePreview(note, AUI_PTR_ALIAS(state, currentNote));
            AObject::connect(preview->clicked, preview, [state, note] { state->currentNote = note; });
            return preview;
        };
        auto notes = ScrollArea {} += {
            notesList,
        };
        /// [scrollarea]

        auto sidebar = Vertical { .modifier = MinSize { 200_dp } } += {
            Centered {} += {
                toolbar,
            },
            notes,
        };

        auto deleteButton = Button {
            .modifier = AUI_REACT(Modifier {} | Enabled { state->currentNote != nullptr }),
            .onClick = [state] { state->deleteCurrentNote(); },
        } += {
            Horizontal {} += {
                Icon { .url = ":img/trash.svg" },
                SpacerFixed { .space = 2_dp },
                Label { .text = "Delete" },
            },
        };
        /// [selection]
        auto selection = Stacked { .modifier = Expanding {} } += AUI_FOR(
            note, ranges::views::single(*state->currentNote) | ranges::views::const_) {
            return noteEditor(note);
        };
        /// [selection]
        auto editor = Vertical {
            .modifier = Modifier {} | Expanding {} | MinSize { 200_dp } | BackgroundSolidV2 { AColor::WHITE },
        } += {
            Centered {} += {
                deleteButton,
            },
            selection,
        };
        setContents(
            Vertical {} += {
                withModifier(ASplitter::Horizontal().withItems({ sidebar, editor }).build(), Expanding {}),
            });

        setModifier(Padding { 0 });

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
