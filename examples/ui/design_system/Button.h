#pragma once
// SPDX-License-Identifier: MPL-2.0

/// [projectButton]
#include <AUI/Animator/ATranslationAnimator.h>
#include <AUI/ASS/Property/BackgroundSolidV2.h>
#include <AUI/View/AButton.h>

namespace my_org {
using aui::Label;
using aui::Vertical;

struct Button {
    aui::ModifierArg modifier;
    AColor accent = 0x215b50_rgb;
    std::function<void()> onClick;

    static _<AButton> render(Button p, aui::Children content = {}) {
        auto button = _new<AButton>();
        auto face = aui::singleContent(std::move(content));
        AObject::connect(button->clicked, face, [facePtr = face.get(), action = std::move(p.onClick)] {
            auto slide = _new<ATranslationAnimator>(glm::vec2 { 0, 3 });
            slide->setDuration(0.15f);
            facePtr->setAnimator(slide);
            if (action) {
                action();
            }
        });
        button->setContents(aui::Centered {} += {
            std::move(face),
        });
        std::move(p.modifier).bindTo(button, [target = button.get(), accent = p.accent](aui::Modifier modifier) {
            target->setModifier(std::move(modifier) | ass::BackgroundSolidV2 { accent });
        });
        return button;
    }
};
}   // namespace my_org
/// [projectButton]
