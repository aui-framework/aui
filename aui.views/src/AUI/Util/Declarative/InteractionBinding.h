// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Common/ABoxFields.h>
#include <AUI/Common/ASmallVector.h>
#include <AUI/Platform/AInput.h>
#include <AUI/Util/Declarative/AInteractionSource.h>
#include <AUI/Common/AOptional.h>

namespace ass {
class Modifier;
}

namespace aui::detail {
struct InteractionOptions;

class InteractionBinding final : public AObject {
public:
    ~InteractionBinding() override;
    [[nodiscard]] bool update(AView& view, const ass::Modifier& modifier);
    [[nodiscard]] bool hasAction() const { return bool(mClick.value); }
    void keyDown(AInput::Key key);
    [[nodiscard]] bool keyUp(AInput::Key key);
    void cancelKey() { mActivationKey.reset(); }
    [[nodiscard]] bool hitsClickable(glm::vec2 position, glm::ivec2 size) const;
    void move(glm::vec2 position, glm::ivec2 size);
    void press(APointerIndex pointer, glm::vec2 position, AOptional<glm::ivec2> size);
    std::function<void()> release(APointerIndex pointer, glm::vec2 position, AOptional<glm::ivec2> size, bool clicked);
    void emitPointerClick(AView& view, std::function<void()> action);
    void cancelPresses();
    void reset();
    void detach();
    void draw(IRenderer& render, glm::vec2 size) const;

private:
    struct Target {
        ABoxFields insets;
        _<AInteractionSource> source;
        std::function<void()> onClick;

        [[nodiscard]] bool contains(glm::vec2 position, AOptional<glm::ivec2> size) const;
    };

    struct Press {
        APointerIndex pointer;
        glm::vec2 localPosition;
        _<Target> target;
    };

    _<InteractionOptions> mOptions;
    ASmallVector<_<Target>, 1> mTargets;
    AUnique<Indication> mIndication;
    ABoxFields mIndicationInsets;
    _<Target> mIndicationTarget;
    _<AInteractionSource> mIndicationSource;
    AAbstractSignal::AutoDestroyedConnection mClick;
    AAbstractSignal::AutoDestroyedConnection mEvents;
    ASmallVector<Press, 1> mPresses;
    AOptional<AInput::Key> mActivationKey;
    AOptional<std::function<void()>> mPointerAction;
    AOptional<glm::vec2> mHoverPosition;
    glm::ivec2 mViewSize {};
    _<Target> mHoverTarget;
    _<Target> mFocusTarget;
    bool mObservingView = false;
    bool mDetached = false;
    bool mHovered = false;
    bool mFocused = false;

    void hover(bool value);
    void focus(bool value);
    void refreshHover();
    void refreshFocus();
    void setTarget(_<Target>& current, Interaction::Type enter, Interaction::Type exit, const auto& desired);
    void dispatch(const _<Target>& target, Interaction event);
    void indicate(Interaction event, glm::ivec2 sourceOrigin);
    [[nodiscard]] _<Target> targetAt(glm::vec2 position, AOptional<glm::ivec2> size) const;
    [[nodiscard]] _<Target> defaultTarget() const;
};
}   // namespace aui::detail
