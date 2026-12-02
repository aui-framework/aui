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

#pragma once

#include <AUI/View/AAbstractTypeableView.h>
#include "AUI/Enum/ATextInputType.h"
#include "AUI/Enum/VerticalAlign.h"
#include "AView.h"
#include "AUI/Common/ATimer.h"
#include <AUI/Common/IStringable.h>
#include <AUI/Render/IRenderer.h>

/**
 * @brief Text field implementation
 * @details ATextField is separated into the different class in order to simplify styling.
 */
class API_AUI_VIEWS AAbstractTextField : public AAbstractTypeableView<AView>, public IStringable {
public:
    AAbstractTextField();

    ~AAbstractTextField() override;

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override;

    void setText(const AString& t) override;

    void setSuffix(const AString& s);

    void render(ARenderContext ctx) override;

    AString toString() const override;

    void setTextInputType(ATextInputType textInputType) noexcept {
        mTextInputType = textInputType;
    }

    [[nodiscard]]
    ATextInputType textInputType() const noexcept override {
        return mTextInputType;
    }

    void setVerticalAlign(VerticalAlign verticalAlign) {
        if (mVerticalAlign == verticalAlign) {
            return;
        }
        mVerticalAlign = verticalAlign;
        redraw();
    }

    void setEditable(bool isEditable) {
        if (mIsEditable == isEditable) {
            return;
        }
        cancelImeComposition();
        mIsEditable = isEditable;
        if (hasFocus()) {
            if (auto window = getWindow()) {
                window->refreshImeConnection();
            }
        }
        redraw();
    }

    bool imeIsEditable() const noexcept override {
        return mIsEditable;
    }

    void setPasswordMode(bool isPasswordField) {
        if (mIsPasswordTextField == isPasswordField) {
            return;
        }
        cancelImeComposition();
        mIsPasswordTextField = isPasswordField;
        setCopyable(!isPasswordField);
        invalidateFont();
        onCursorIndexChanged();
        if (hasFocus()) {
            if (auto window = getWindow()) {
                window->refreshImeConnection();
            }
        }
        redraw();
    }

    [[nodiscard]]
    bool isPasswordField() const noexcept override {
        return mIsPasswordTextField;
    }

    bool handlesNonMouseNavigation() override;

    AString getText() const override;

    DebugInspectorInfo debugInspectorInfo() override;

    void onCharEntered(AChar c) override;

    void onLayout(glm::ivec2 size) override;

    glm::ivec2 getCursorPosition() override;

protected:
    _<IRenderer::IPrerenderedString> mPrerenderedString;
    std::u32string mContents;
    AString mSuffix;

    virtual bool isValidText(std::u32string_view text);

    void prerenderStringIfNeeded(IRenderer& render);

    void typeableErase(size_t begin, size_t end) override;

    bool typeableInsert(size_t at, const AString& toInsert) override;

    bool typeableReplace(Selection range, const AString& text) override;
    ARect<int> imeCursorRect() override;
    void onImeCompositionChanged() override;

    size_t typeableFind(AChar c, size_t startPos) override;

    size_t typeableReverseFind(AChar c, size_t startPos) override;

    size_t length() const override;

    bool typeableInsert(size_t at, AChar toInsert) override;

    std::u32string getDisplayText() override;

    void cursorSelectableRedraw() override;

    unsigned cursorIndexByPos(glm::ivec2 pos) override;
    glm::ivec2 getPosByIndex(size_t index) override;

    void doDrawString(IRenderer& render);

    void onCursorIndexChanged() override;
    void commitStyle() override;

private:
    ATextInputType mTextInputType = ATextInputType::DEFAULT;
    VerticalAlign mVerticalAlign = VerticalAlign::DEFAULT;
    bool mIsPasswordTextField = false;
    bool mIsEditable = true;
    int mTextAlignOffset = 0;
    int mHorizontalScroll = 0; // positive only
    unsigned mAbsoluteCursorPos = 0;
    ATextLayoutHelper mTextLayoutHelper;

    void invalidateFont() override;

    void updateTextAlignOffset();

    size_t displayLength() const;

    int getPosByIndexAbsolute(size_t index);

    glm::ivec2 getDisplayPosByIndex(size_t index);

    int getVerticalAlignmentOffset() noexcept;
};
