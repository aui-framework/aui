// SPDX-License-Identifier: MPL-2.0
#include <AUI/Util/Declarative/Layout.h>
#include <AUI/Layout/ALinearLayout.h>
#include <AUI/Common/React.h>
#include <AUI/Thread/AThread.h>
#include <AUI/Util/kAUI.h>

namespace aui {
namespace {
using Scope = react::DependencyObserverScope;

int constrain(int value, int minimum, int maximum) {
    return std::max(minimum, maximum < 0 ? value : std::min(value, maximum));
}

int inset(int limit, int margin) {
    return limit < 0 ? -1 : std::max(0, limit - margin);
}
}   // namespace

MeasureScope::MeasureScope(std::span<const _<AView>> children, std::uint64_t pass, AConstraints bounds)
  : constraints(bounds), mChildren(children), mPass(pass) {
    for (std::size_t i = 0; i < count(); ++i) {
        mMeasured.push_back(0);
    }
}

Placeable MeasureScope::measure(std::size_t index) const {
    return measure(index, { .maxInline = constraints.maxInline, .maxBlock = constraints.maxBlock });
}

Placeable MeasureScope::measure(std::size_t index, AConstraints bounds) const {
    if (index >= count()) {
        throw AException("Layout child index out of bounds");
    }
    if (std::exchange(mMeasured[index], 1)) {
        throw AException("Layout measured a child twice in one pass");
    }

    Scope childScope(nullptr);
    const auto& child = mChildren[index];
    if (!(child->getVisibility() & Visibility::FLAG_CONSUME_SPACE)) {
        return Placeable(index, mPass, {});
    }
    const auto margin = child->getMargin().occupiedSize();
    const auto size = child->measure({
        .minInline = std::max(0, bounds.minInline - margin.x),
        .maxInline = inset(bounds.maxInline, margin.x),
        .minBlock = std::max(0, bounds.minBlock - margin.y),
        .maxBlock = inset(bounds.maxBlock, margin.y),
    });
    return Placeable(index, mPass, size + margin);
}

MeasureResult MeasureScope::layout(glm::ivec2 size, std::function<void(const PlacementScope&)> place) const {
    return {
        .size = {
            constrain(size.x, constraints.minInline, constraints.maxInline),
            constrain(size.y, constraints.minBlock, constraints.maxBlock),
        },
        .place = std::move(place),
    };
}

void PlacementScope::operator()(Placeable child, glm::ivec2 position) const {
    if (child.mPass != mPass || child.mIndex >= mChildren.size()) {
        throw AException("Placeable belongs to a different measurement pass");
    }
    Scope childScope(nullptr);
    const auto& view = mChildren[child.mIndex];
    if (!(view->getVisibility() & Visibility::FLAG_CONSUME_SPACE)) {
        return;
    }
    if (std::exchange(mPlaced[child.mIndex], 1)) {
        throw AException("Layout placed a child twice in one pass");
    }
    const auto margin = view->getMargin();
    view->layout(mOrigin + position + margin.leftTop(), child.size() - margin.occupiedSize());
}

namespace detail {
class DeclarativeLayout final : public ALinearLayout<> {
public:
    explicit DeclarativeLayout(decltype(Layout::measure) measure) : mMeasure(std::move(measure)) {
        if (!mMeasure) {
            throw AException("Layout requires a measure policy");
        }
    }

    void onAttached(AViewContainerBase& host) override {
        mMeasurement.notify = [this, &host] { invalidate(host, &AViewContainerBase::requestLayout); };
        mPlacement.notify = [this, &host] { invalidate(host, &AViewContainerBase::requestPlacement); };
    }

    void requestLayout() override {
        ALayout::requestLayout();
        mResetDependencies = true;
        mResult.reset();
    }

    glm::ivec2 onIntrinsicMeasure(AConstraints bounds) override {
        // Speculative probes must not replace the placement plan for the box already on screen.
        auto result = evaluate(bounds);
        const auto size = result.size;
        if (!mPlacing && bounds.isInlineTight() && bounds.isBlockTight()) {
            mResult = std::move(result);
        }
        return size;
    }

    AMinMaxAxis onComputeIntrinsicMinMaxAxis(int height) override {
        const auto width = evaluate({ .maxBlock = height }).size.x;
        return { width, width };
    }

    void layout(int x, int y, int width, int height) override {
        const auto size = glm::max(glm::ivec2(width, height), glm::ivec2(0));
        if (!mResult || mResult->size != size) {
            mResult = evaluate({ size.x, size.x, size.y, size.y });
        }
        // Keep captures alive if a child invalidates the plan synchronously from geometryChanged.
        auto place = std::move(mResult->place);
        mPlacing = true;
        AUI_DEFER {
            mPlacing = false;
            if (mResult) {
                mResult->place = std::move(place);
            }
        };
        Scope reads(&mPlacement, Scope::Mode::REUSE);
        mPlaced.assign(mViews.size(), 0);
        place(PlacementScope(mViews, mPlaced, mResult->pass, { x, y }));
        for (std::size_t index = 0; index < mViews.size(); ++index) {
            mViews[index]->setSkipUntilLayoutUpdate(!mPlaced[index]);
        }
    }

private:
    void invalidate(AViewContainerBase& host, void (AViewContainerBase::*request)()) const {
        if (!mPlacing) {
            (host.*request)();
            return;
        }
        // A geometryChanged slot may write to a dependency while a sibling is still being placed.
        AThread::main()->enqueue(&host, [&host, request] { (host.*request)(); });
    }

    struct Observer final : react::DependencyObserver {
        std::function<void()> notify;
        void invalidate() override { notify(); }
    };

    struct Plan : MeasureResult {
        std::uint64_t pass;
    };

    Plan evaluate(AConstraints bounds) {
        // Resolve styles before subscribing. First use may itself invalidate the host's caches.
        for (const auto& child : mViews) {
            child->ensureAssUpdated();
        }
        // Intrinsic probes and final measurement can read different branches. Retain their union until invalidation.
        const auto mode = std::exchange(mResetDependencies, false) ? Scope::Mode::RESET : Scope::Mode::ACCUMULATE;
        Scope reads(&mMeasurement, mode);
        static thread_local std::uint64_t nextPass = 0;
        const auto pass = ++nextPass;
        auto result = mMeasure(MeasureScope(mViews, pass, bounds));
        if (!result.place) {
            throw AException("Layout requires a placement callback");
        }
        return { std::move(result), pass };
    }

    decltype(Layout::measure) mMeasure;
    Observer mMeasurement;
    Observer mPlacement;
    bool mPlacing = false;
    bool mResetDependencies = true;
    AOptional<Plan> mResult;
    AVector<std::uint8_t> mPlaced;
};
}   // namespace detail

_<AViewContainer> Layout::render(Layout p, Children content) {
    auto view = _new<AViewContainer>();
    view->setLayout(std::make_unique<detail::DeclarativeLayout>(std::move(p.measure)));
    view->setViews(std::move(content));
    return withModifier(std::move(view), std::move(p.modifier));
}
}   // namespace aui
