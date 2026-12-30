// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Util/Declarative/Component.h>
#include <AUI/View/AViewContainer.h>
#include <array>
#include <span>

namespace aui {
namespace detail {
class DeclarativeLayout;
}

/** The measured outer box of one child. Copy it into the placement lambda by value. */
class Placeable {
    friend class MeasureScope;
    friend class PlacementScope;

public:
    [[nodiscard]] glm::ivec2 size() const noexcept { return mSize; }
    [[nodiscard]] int width() const noexcept { return mSize.x; }
    [[nodiscard]] int height() const noexcept { return mSize.y; }

private:
    Placeable(std::size_t index, std::uint64_t pass, glm::ivec2 size)
      : mIndex(index), mPass(pass), mSize(size) {}

    std::size_t mIndex;
    std::uint64_t mPass;
    glm::ivec2 mSize;
};

/** A callable valid for the duration of a placement pass. Positions are content-relative pixels. */
class API_AUI_VIEWS PlacementScope {
    friend class detail::DeclarativeLayout;

public:
    PlacementScope(const PlacementScope&) = delete;
    void operator()(Placeable child, glm::ivec2 position = {}) const;

private:
    PlacementScope(std::span<const _<AView>> children, std::span<std::uint8_t> placed,
                   std::uint64_t pass, glm::ivec2 origin)
      : mChildren(children), mPlaced(placed), mPass(pass), mOrigin(origin) {}

    std::span<const _<AView>> mChildren;
    std::span<std::uint8_t> mPlaced;
    std::uint64_t mPass;
    glm::ivec2 mOrigin;
};

struct MeasureResult {
    glm::ivec2 size;
    std::function<void(const PlacementScope&)> place;
};

/** One measurement pass. A child can be measured at most once in this pass. */
class API_AUI_VIEWS MeasureScope {
    friend class detail::DeclarativeLayout;

public:
    MeasureScope(const MeasureScope&) = delete;
    const AConstraints constraints;

    [[nodiscard]] std::size_t count() const noexcept { return mChildren.size(); }
    [[nodiscard]] Placeable measure(std::size_t index, AConstraints bounds) const;
    [[nodiscard]] Placeable measure(std::size_t index) const;

    /** Measure a fixed set of siblings in declaration order, ready for structured binding. */
    template <std::size_t N>
    [[nodiscard]] auto measure() const {
        if (count() != N) {
            throw AException("Layout child count does not match measure<N>()");
        }
        return [this]<std::size_t... I>(std::index_sequence<I...>) {
            return std::array<Placeable, N> { measure(I)... };
        }(std::make_index_sequence<N> {});
    }

    [[nodiscard]] MeasureResult layout(glm::ivec2 size, std::function<void(const PlacementScope&)> place) const;

private:
    MeasureScope(std::span<const _<AView>> children, std::uint64_t pass, AConstraints bounds);

    std::span<const _<AView>> mChildren;
    std::uint64_t mPass;
    mutable ASmallVector<std::uint8_t, 8> mMeasured;
};

/** A component with a custom measurement policy and independently reactive placement. */
struct Layout {
    contract::In<Modifier> modifier;
    std::function<MeasureResult(const MeasureScope&)> measure;

    static API_AUI_VIEWS _<AViewContainer> render(Layout p, Children content = {});
};
}   // namespace aui
