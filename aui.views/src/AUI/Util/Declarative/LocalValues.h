// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/View/AViewContainerBase.h>
#include <AUI/Util/ARaiiHelper.h>
#include <algorithm>
#include <any>
#include <utility>

namespace aui::detail {
// Only providers and readers need storage. Each key is the address of a shared CompositionLocal.
struct LocalValues {
    struct Entry {
        const void* key;
        std::any value;
    };
    AVector<Entry> entries;
    emits<const void*> changed;

    static LocalValues& ensure(AView& view) {
        if (!view.mLocalValues) {
            view.mLocalValues = std::make_unique<LocalValues>();
        }
        return *view.mLocalValues;
    }

    static const std::any* find(const AView& view, const void* key) {
        for (auto node = &view; node; node = node->getParent()) {
            if (node->mLocalValues) {
                for (const auto& entry : node->mLocalValues->entries) {
                    if (entry.key == key) {
                        return &entry.value;
                    }
                }
            }
        }
        return nullptr;
    }

    static void set(AView& view, Entry entry) {
        auto& entries = ensure(view).entries;
        const auto key = entry.key;
        const auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.key == entry.key; });
        if (it == entries.end()) {
            entries << std::move(entry);
        } else {
            *it = std::move(entry);
        }
        notify(view, key);
    }

    static void notifyView(AView& view, const void* key = nullptr) {
        const auto locals = view.mLocalValues.get();
        if (!locals) {
            return;
        }
        if (locals->notifying) {
            locals->refreshPending = true;
            return;
        }
        const auto keepAlive = view.weak_from_this().lock();
        locals->notifying = true;
        ARaiiHelper finish = [&] { locals->notifying = false; };
        // Local bindings must also follow disabled views, whose interaction signals are muted.
        locals->changed(key).invokeSignal(&view);
        while (std::exchange(locals->refreshPending, false)) {
            locals->changed(nullptr).invokeSignal(&view);
        }
    }

    static void notify(AView& view, const void* key = nullptr) {
        const auto keepAlive = view.weak_from_this().lock();
        notifyView(view, key);
        if (auto container = dynamic_cast<AViewContainerBase*>(&view)) {
            // A reader may change the tree while processing a new value.
            auto children = container->getViews();
            for (const auto& child : children) {
                if (child->getParent() == container) {
                    notify(*child, key);
                }
            }
        }
    }

private:
    bool notifying = false;
    bool refreshPending = false;
};
}   // namespace aui::detail
