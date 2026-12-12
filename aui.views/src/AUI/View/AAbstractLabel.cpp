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

#include "AAbstractLabel.h"
#include <AUI/Render/RenderHints.h>
#include <glm/gtc/matrix_transform.hpp>
#include <utility>

#include "AViewContainer.h"

#include <AUI/Platform/AWindow.h>
#include <AUI/Util/kAUI.h>

static constexpr char32_t ELLIPSIS = U'…';

AAbstractLabel::AAbstractLabel() {

}


void AAbstractLabel::render(ARenderContext context) {
    AView::render(context);

    doRenderText(context);
}

glm::ivec2 AAbstractLabel::onIntrinsicMeasure(AConstraints constraints) {
    AString text = getTransformedText();
    AFontStyle& style = getFontStyle();
    int measuredWidth = style.getWidth(text);
    if (mTextOverflow != ATextOverflow::NONE && !constraints.isUnlimitedInline() && measuredWidth > constraints.maxInline) {
        const int availableWidth = constraints.maxInline;
        measuredWidth = availableWidth;
        processTextOverflow(text, availableWidth);
    }
    return {
        measuredWidth,
        style.getLineHeight(),
    };
}

AMinMaxAxis AAbstractLabel::onComputeIntrinsicMinMaxAxis(int height) {
    int width = mPrerendered ? mPrerendered->getWidth() : getFontStyle().getWidth(mText);
    if (mIcon) {
        width += getIconSize().x * 2;
    }
    return {
        .min = width,
        .max = width,
    };
}

void AAbstractLabel::onLayout(glm::ivec2 size) {
    AView::onLayout(size);
    if (mTextOverflow != ATextOverflow::NONE) {
        mPrerendered = nullptr;
        redraw();
    }
}

template<class Iterator>
Iterator findFirstOverflowedIndex(const Iterator& begin, const Iterator& end, int maxWidth, const AFontStyle& fontStyle) {
    maxWidth = std::max(maxWidth, 0);
    size_t gotWidth = 0;
    for (Iterator it = begin; it != end; ++it) {
        gotWidth += fontStyle.getWidth(it, it + 1);
        if (gotWidth <= maxWidth) continue;
        return it;
    }
    return end;
}

template<class Iterator>
Iterator findTruncationPoint(Iterator begin, Iterator end, int maxWidth, ATextOverflow text_overflow, const AFontStyle& fontStyle) {
    int availableWidth = maxWidth;
    if (text_overflow == ATextOverflow::ELLIPSIS) {
        availableWidth -= fontStyle.getWidth({&ELLIPSIS, 1});
    }
    return findFirstOverflowedIndex(begin, end, availableWidth, fontStyle);
}

bool AAbstractLabel::processTextOverflow(AString& text, int maxWidth) {
    if (mTextOverflow == ATextOverflow::NONE) return false;

    bool isTextTooLarge = getFontStyle().getWidth(text) > maxWidth;
    if (!isTextTooLarge) return false;

    auto utf8_view = text.utf8();
    auto truncation_point = findTruncationPoint(utf8_view.begin(), utf8_view.end(), maxWidth, mTextOverflow, getFontStyle());
    text.erase(truncation_point.data() - text.data());

    if (mTextOverflow == ATextOverflow::ELLIPSIS) {
        auto ending = AChar(ELLIPSIS).toUtf8();
        text.append(AStringView(ending.begin(), ending.end()));
    }
    return true;
}

void AAbstractLabel::doPrerender(ACanvas& render, int maxWidth) {
    auto fs = getFontStyle();
    if (!mText.empty()) {
        AString transformedText = getTransformedText();
        mIsTextTooLarge = processTextOverflow(transformedText, maxWidth);
        mPrerendered = render.prerenderString({0, 0}, transformedText, fs);
    }
}

void AAbstractLabel::doRenderText(ARenderContext ctx, AOptional<AColor> color) {
    auto& render = ctx.canvas;
    if (!mPrerendered) {
        doPrerender(render, getSize().x);
    }

    auto prerendered = mPrerendered;
    if (color && mPrerendered) {
        if (mRecolored.source != mPrerendered || mRecolored.color != *color) {
            auto fs = getFontStyle();
            fs.color = *color;
            AString text = getTransformedText();
            processTextOverflow(text, getSize().x);
            mRecolored = { .source = mPrerendered, .color = *color, .string = render.prerenderString({0, 0}, text, fs) };
        }
        prerendered = mRecolored.string;
    }


    if (mPrerendered) {
        mTextLeftOffset = 0;
        auto requiredSpace = getIconSize();
        auto iconY = glm::ceil((getHeight() - requiredSpace.y) / 2.0);
        auto alignLeft = [&] {
            if (mIcon) {
                requiredSpace *= getHeight() / requiredSpace.y;
                mTextLeftOffset += requiredSpace.x + 4_dp;
                if (color) {
                    return;
                }
                RenderHints::PushState s(render);
                render.setTransform(glm::translate(glm::mat4(1.f),
                                                   glm::vec3(mPadding.left, iconY, 0)));
                IDrawable::Params p;
                p.size = requiredSpace;
                mIcon->draw(ctx, p);
            }
        };

        if (mIsTextTooLarge) {
            alignLeft();
        } else {
            switch (getFontStyle().align) {
                case ATextAlign::LEFT:
                    alignLeft();
                    break;
                case ATextAlign::CENTER:
                    mTextLeftOffset += (getContentWidth() - mPrerendered->getWidth()) / 2;
                    if (mIcon) {
                        mTextLeftOffset += requiredSpace.x / 2;
                    }
                    if (mIcon && !color) {
                        RenderHints::PushState s(render);
                        render.setTransform(glm::translate(glm::mat4(1.f),
                                                           glm::vec3(mTextLeftOffset - (mPrerendered->getWidth()) / 2 -
                                                                     requiredSpace.x,
                                                                     iconY, 0)));

                        IDrawable::Params p;
                        p.size = requiredSpace;
                        mIcon->draw(ctx, p);
                    }

                    break;

                case ATextAlign::RIGHT:
                    mTextLeftOffset += getContentWidth() - mPrerendered->getWidth();
                    if (mIcon && !color) {
                        RenderHints::PushState s(render);
                        render.setTransform(glm::translate(glm::mat4(1.f),
                                                           glm::vec3(mPadding.left + mTextLeftOffset -
                                                                     (mPrerendered ? mPrerendered->getWidth() : 0) -
                                                                     requiredSpace.x / 2,
                                                                     iconY, 0)));

                        IDrawable::Params p;
                        p.size = requiredSpace;
                        mIcon->draw(ctx, p);
                    }

                    break;
                case ATextAlign::JUSTIFY:
                    break;
            }
        }

        if (mPrerendered) {
            const int y = getFontStyle().getBaselineY(mPadding.top, getContentHeight(), mVerticalAlign);
            RenderHints::PushMatrix m(render);
            render.translate({mTextLeftOffset + mPadding.left, y});
            prerendered->draw(render);
        }
    }
}

AString AAbstractLabel::getTransformedText() {
    if (text()->empty())
        return {};
    switch (mTextTransform) {
        case TextTransform::UPPERCASE:
            return text()->uppercase();
        case TextTransform::LOWERCASE:
            return text()->lowercase();
        case TextTransform::NONE:
            break;
    }
    return text();
}

void AAbstractLabel::onDpiChanged() {
    AView::onDpiChanged();
    AThread::main()->enqueue(this, [this] {
        mPrerendered = nullptr;
        redraw();
    });
}

void AAbstractLabel::invalidateFont() {
    mPrerendered = nullptr;
    requestLayout();
    redraw();
}

glm::ivec2 AAbstractLabel::getIconSize() const {
    if (mIcon) {
        return {mIcon->getSizeHint().x * getContentHeight() / mIcon->getSizeHint().y, getContentHeight()};
    }
    return {};
}

AString AAbstractLabel::toString() const {
    return mText;
}

void AAbstractLabel::setText(AString newText) {
    AUI_ASSERT_UI_THREAD_ONLY();
    if (mText == newText) {
        return;
    }
    mText = std::move(newText);
    mPrerendered = nullptr;

    requestLayout();
    redraw();

    emit mTextChanged(mText);
}

void AAbstractLabel::invalidateAllStyles() {
    invalidateAllStylesFont();
    AView::invalidateAllStyles();
}

void AAbstractLabel::commitStyle() {
    AView::commitStyle();
    getFontStyle().color = textColor();
    commitStyleFont();
}

IInspectable::DebugInspectorInfo AAbstractLabel::debugInspectorInfo() {
    auto info = AView::debugInspectorInfo();
    info.push_back({ "text", mText });
    return info;
}
