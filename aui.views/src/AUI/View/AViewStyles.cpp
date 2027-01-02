// SPDX-License-Identifier: MPL-2.0
#include "AView.h"
#include <AUI/ASS/AAssHelper.h>
#include <AUI/ASS/AStylesheet.h>
#include <AUI/Platform/ASurface.h>
#include <AUI/Util/ARaiiHelper.h>
#include <tuple>

void AView::addAssName(const AString& assName) {
    AUI_ASSERTX(!assName.empty(), "empty ass name");
    if (mAssNames.contains(assName)) {
        return;
    }
    mAssNames << assName;
    invalidateAssHelper();
}

void AView::invalidateAssHelper() {
    mStylesResolved = false;
    mAssHelper = nullptr;
    redraw();
}

void AView::removeAssName(const AString& assName) {
    AUI_ASSERTX(!assName.empty(), "empty ass name");
    mAssNames.removeAll(assName);
    invalidateAssHelper();
}

void AView::ensureAssUpdated() {
    if (!mStylesResolved) {
        invalidateAllStyles();
    }
}

ass::legacy::IPropertyBase* AView::styleProperty(ass::legacy::PropertySlot slot) const {
    return mAssHelper ? mAssHelper->mDrawing[int(slot)] : nullptr;
}

const ass::PropertyListRecursive& AView::getCustomAss() const {
    static const ass::PropertyListRecursive empty {};
    return mCustomStyleRule ? *mCustomStyleRule : empty;
}

void AView::setCustomStyle(ass::PropertyListRecursive rule) {
    AUI_ASSERT_UI_THREAD_ONLY();
    const bool empty = rule.declarations().empty() && rule.conditionalPropertyLists().empty();
    mCustomStyleRule = empty ? nullptr : std::make_shared<const ass::PropertyListRecursive>(std::move(rule));
    if (mStylesResolved) {
        // Replacing conditional declarations must also replace their selector subscriptions.
        invalidateAllStyles();
    }
}

void AView::setExtraStylesheet(AStylesheet&& extraStylesheet) {
    mExtraStylesheet = _new<AStylesheet>(std::move(extraStylesheet));
    invalidateAssHelper();
}

void AView::invalidateAllStyles() {
    mStylesResolved = true;
    mAssHelper = AAssHelper::resolve(*this, mCustomStyleRule);
    invalidateStateStylesImpl();
}

void AView::applyStyleRules() {
    // A selector may invalidate the cache synchronously while applying a declaration.
    if (auto helper = mAssHelper) {
        helper->applyRules(*this);
    }
    if (mExplicitMinSize) {
        mMinSize = *mExplicitMinSize;
    }
}

void AView::invalidateStateStylesImpl() {
    if (!mStylesResolved) {
        return;
    }
    const auto layoutRelevantStyle = [&] { return std::tuple(mMargin, mMinSize, mMaxSize); };
    const auto before = layoutRelevantStyle();
    mCursor.reset();
    mOverflow = AOverflow::VISIBLE;
    mMargin = {};
    mMinSize = {};
    mBorderRadius = 0.f;
    mMaxSize = { -1, -1 };
    mOpacity = 1;
    mTextColor = AColor::BLACK;
    AUI_NULLSAFE(mAssHelper)->resetDrawing();

    const auto wasApplyingStyles = std::exchange(mApplyingStyles, true);
    AUI_DEFER { mApplyingStyles = wasApplyingStyles; };

    applyStyleRules();
    mModifier.reapply(*this);

    commitStyle();

    if (before != layoutRelevantStyle()) {
        mLayoutContributionChanged = true;
    }
    requestLayout();
    redraw();
}
