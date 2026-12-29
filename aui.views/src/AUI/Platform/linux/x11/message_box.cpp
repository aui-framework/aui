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
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/View/AText.h>
#include <AUI/View/AButton.h>

namespace {
class MessageBox : public AWindow {
public:
    MessageBox(
        AWindow* parent, const AString& title, const AString& message, AMessageBox::Icon icon, AMessageBox::Button b)
      : AWindow(Init {
          .title = title,
          .width = 300_dp,
          .height = 200_dp,
          .parent = parent ? AOptional<Init::Parent>(Init::Parent { .window = *parent, .modal = true }) : std::nullopt,
          .decoration = Init::DecorationDefault { .buttons = { .minimize = false, .maximize = false } },
          .resizable = false,
        }) {
        using namespace aui;
        using namespace ass;
        setContents(
            Vertical {} += {
              AText::fromString(message),
              Centered {} +=
              {
                [&]() -> _<AView> {
                    switch (b) {
                        case AMessageBox::Button::OK:
                            return Button { .onClick = [this] { onOk(); } } += {
                                Label { .text = "OK"_i18n },
                            };
                        case AMessageBox::Button::OK_CANCEL:
                            return Horizontal {} += {
                                Button { .onClick = [this] { onOk(); } } +=
                                {
                                  Label { .text = "OK"_i18n },
                                },
                                Button { .onClick = [this] { onCancel(); } } +=
                                {
                                  Label { .text = "Cancel"_i18n },
                                },
                            };
                        case AMessageBox::Button::YES_NO:
                            return Horizontal {} += {
                                Button { .onClick = [this] { onYes(); } } +=
                                {
                                  Label { .text = "Yes"_i18n },
                                },
                                Button { .onClick = [this] { onNo(); } } +=
                                {
                                  Label { .text = "No"_i18n },
                                },
                            };
                        case AMessageBox::Button::YES_NO_CANCEL:
                            return Horizontal {} += {
                                Button { .onClick = [this] { onYes(); } } +=
                                {
                                  Label { .text = "Yes"_i18n },
                                },
                                Button { .onClick = [this] { onNo(); } } +=
                                {
                                  Label { .text = "No"_i18n },
                                },
                                Button { .onClick = [this] { onCancel(); } } +=
                                {
                                  Label { .text = "Cancel"_i18n },
                                },
                            };
                        default:
                            throw AException("invalid AMessageBox::Button");
                    }
                },
              },
            });
    }
signals:
    emits<AMessageBox::ResultButton /* result */> status;

private:
    void onOk() { emit status(AMessageBox::ResultButton::OK); }
    void onCancel() { emit status(AMessageBox::ResultButton::CANCEL); }
    void onYes() { emit status(AMessageBox::ResultButton::YES); }
    void onNo() { emit status(AMessageBox::ResultButton::NO); }
};

}   // namespace

AMessageBox::ResultButton PlatformAbstractionX11::messageBoxShow(
    AWindow* parent, const AString& title, const AString& message, AMessageBox::Icon icon, AMessageBox::Button b) {
    auto a = _new<MessageBox>(parent, title, message, icon, b);
    auto& loop = AWindow::getWindowManager();
    AMessageBox::ResultButton result = AMessageBox::ResultButton::INVALID;
    AObject::connect(a->status, a, [&](AMessageBox::ResultButton r) {
        a->close();
        loop.stop();
        result = r;
    });
    a->show();

    ARaiiHelper loopStarter = [&] { loop.start(); };
    loop.loop();

    return result;
}
