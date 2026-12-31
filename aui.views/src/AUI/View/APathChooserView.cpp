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

//
// Created by alex2 on 15.04.2021.
//

#include <AUI/Layout/AHorizontalLayout.h>
#include <AUI/Platform/ADesktop.h>
#include "APathChooserView.h"
#include "AButton.h"
#include <AUI/Util/UIBuildingHelpers.h>
#include <AUI/ASS/ASS.h>

ADirChooserView::ADirChooserView(const APath& defaultPath) {
    setLayout(std::make_unique<AHorizontalLayout>());
    addView(mPathField = aui::makeView(aui::TextField {}));
    mPathField->setExpanding({ 2, 0 });
    addView(aui::Button {
        .modifier = ass::MinSize { 15_dp, {} },
        .onClick = [this] {
            auto result = ADesktop::browseForDir(getWindow(), *mPathField->text());
            mAsync << std::move(result).onValue([field = mPathField](const AString& path) {
                if (!path.empty()) {
                    field->getThread()->enqueue([path, field] { field->setText(path); });
                }
            });
        },
    } += {
        aui::Label { .text = "..." },
    });

    setPath(defaultPath);

    connect(mPathField->textChanged, this, [&](const AString& t) { emit changed(APath(t)); });
}

void ADirChooserView::setPath(const APath& path) { mPathField->setText(path); }

APath ADirChooserView::getPath() const { return *mPathField->text(); }

AFileChooserView::AFileChooserView(const APath& defaultPath, AVector<ADesktop::FileExtension> extensions) {
    setLayout(std::make_unique<AHorizontalLayout>());
    addView(mPathField = aui::makeView(aui::TextField {}));
    mPathField->setExpanding({ 2, 0 });
    addView(aui::Button {
        .modifier = ass::MinSize { 15_dp, {} },
        .onClick = [this, extensions = std::move(extensions)] {
            auto result = ADesktop::browseForFile(getWindow(), *mPathField->text(), extensions);
            mAsync << std::move(result).onValue([field = mPathField](const AString& path) {
                if (!path.empty()) {
                    field->getThread()->enqueue([path, field] { field->setText(path); });
                }
            });
        },
    } += {
        aui::Label { .text = "..." },
    });

    setPath(defaultPath);

    connect(mPathField->textChanged, this, [&](const AString& t) { emit changed(APath(t)); });
}

void AFileChooserView::setPath(const APath& path) { mPathField->setText(path); }

APath AFileChooserView::getPath() const { return *mPathField->text(); }
