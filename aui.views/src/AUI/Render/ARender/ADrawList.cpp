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

#include "ADrawList.hpp"
#include <AUI/Render/ARender/IRendererBackend.h>
#include <AUI/Render/ACanvas.hpp>
#include <AUI/Traits/callables.h>
#include <AUI/Util/kAUI.h>

namespace {

bool isBarrier(const ADrawList::StoredCommand::Command& cmd) {
    return std::visit(aui::lambda_overloaded {
        [](const ADrawList::PushLayer&)           { return true; },
        [](const ADrawList::PopLayer&)            { return true; },
        [](const ADrawList::Clear&)               { return true; },
        // CustomGlCallback may touch arbitrary GL state, so it must never be reordered, merged with
        // neighboring commands, or treated as occluded/occluding.
        [](const ADrawList::CustomGlCallback&)    { return true; },
        [](const auto&)                           { return false; }
    }, cmd);
}

bool tryMerge(ADrawList::StoredCommand& l, const ADrawList::StoredCommand::Command& r_cmd, const glm::mat4& r_transform, const APaint& r_paint, bool dryRun = false) {
    if (l.transform != r_transform) return false;
    if (l.paint != r_paint)         return false;
    if (l.command.index() != r_cmd.index()) return false;

    return std::visit(aui::lambda_overloaded {
        [&](ADrawList::SolidRectangles& ld, const ADrawList::SolidRectangles& rd) {
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::GradientRectangles& ld, const ADrawList::GradientRectangles& rd) {
            if (ld.colors != rd.colors || ld.rotation != rd.rotation) return false;
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::TexturedRectangles& ld, const ADrawList::TexturedRectangles& rd) {
            if (ld.texture != rd.texture || ld.uv1 != rd.uv1 || ld.uv2 != rd.uv2 || ld.premultiplied != rd.premultiplied) return false;
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::SolidRoundedRectangles& ld, const ADrawList::SolidRoundedRectangles& rd) {
            if (ld.radius != rd.radius) return false;
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::GradientRoundedRectangles& ld, const ADrawList::GradientRoundedRectangles& rd) {
            if (ld.radius != rd.radius || ld.colors != rd.colors || ld.rotation != rd.rotation) return false;
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::TexturedRoundedRectangles& ld, const ADrawList::TexturedRoundedRectangles& rd) {
            if (ld.radius != rd.radius || ld.texture != rd.texture || ld.uv1 != rd.uv1 || ld.uv2 != rd.uv2 || ld.premultiplied != rd.premultiplied) return false;
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::RectangleBorders& ld, const ADrawList::RectangleBorders& rd) {
            if (ld.lineWidth != rd.lineWidth) return false;
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::RoundedRectangleBorders& ld, const ADrawList::RoundedRectangleBorders& rd) {
            if (ld.radius != rd.radius || ld.borderWidth != rd.borderWidth) return false;
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::Glyphs& ld, const ADrawList::Glyphs& rd) {
            if (ld.texture != rd.texture || ld.isSubpixel != rd.isSubpixel) return false;
            if (!dryRun) ld.instances << rd.instances;
            return true;
        },
        [&](ADrawList::Lines& ld, const ADrawList::Lines& rd) {
            if (ld.style != rd.style || ld.width != rd.width) return false;
            if (!dryRun) ld.points << rd.points;
            return true;
        },
        [&](ADrawList::LineBatches& ld, const ADrawList::LineBatches& rd) {
            if (ld.style != rd.style || ld.width != rd.width) return false;
            if (!dryRun) ld.points << rd.points;
            return true;
        },
        [&](ADrawList::Points& ld, const ADrawList::Points& rd) {
            if (ld.size != rd.size) return false;
            if (!dryRun) ld.points << rd.points;
            return true;
        },
        [&](auto&, auto&) { return false; }
    }, l.command, r_cmd);
}

bool rectsOverlap(const ARect<float>& a, const ARect<float>& b) {
    return a.p1.x < b.p2.x && a.p2.x > b.p1.x &&
           a.p1.y < b.p2.y && a.p2.y > b.p1.y;
}

inline void hash_combine(std::size_t& seed, std::size_t hash) {
    seed ^= hash + 0x9e3779b9 + (seed << 6) + (seed >> 2);
}

std::size_t hashLogicalMask(const ADrawList::LogicalMask& m) {
    std::size_t seed = 0;

    hash_combine(seed, std::hash<int>()(static_cast<int>(m.type)));
    hash_combine(seed, std::hash<int>()(static_cast<int>(m.op)));

    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            hash_combine(seed, std::hash<float>()(m.transform[i][j]));
        }
    }

    if (m.type == ADrawList::LogicalMask::Type::Rect || m.type == ADrawList::LogicalMask::Type::RoundedRect) {
        hash_combine(seed, std::hash<float>()(m.rect.p1.x));
        hash_combine(seed, std::hash<float>()(m.rect.p1.y));
        hash_combine(seed, std::hash<float>()(m.rect.p2.x));
        hash_combine(seed, std::hash<float>()(m.rect.p2.y));

        if (m.type == ADrawList::LogicalMask::Type::RoundedRect) {
            hash_combine(seed, std::hash<float>()(m.radius));
        }
    } else if (m.type == ADrawList::LogicalMask::Type::Texture) {
        hash_combine(seed, std::hash<void*>()(m.texture.get()));
        hash_combine(seed, std::hash<float>()(m.maskRect.x));
        hash_combine(seed, std::hash<float>()(m.maskRect.y));
        hash_combine(seed, std::hash<float>()(m.maskRect.z));
        hash_combine(seed, std::hash<float>()(m.maskRect.w));
    }

    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            hash_combine(seed, std::hash<float>()(m.transform[i][j]));
        }
    }

    return seed;
}

ARect<float> transformRect(const ARect<float>& rect, const glm::mat4& transform) {
    if (transform == glm::mat4(1.f)) return rect;
    glm::vec2 corners[4] = {
        rect.p1,
        {rect.p2.x, rect.p1.y},
        rect.p2,
        {rect.p1.x, rect.p2.y}
    };
    glm::vec2 lo(std::numeric_limits<float>::max());
    glm::vec2 hi(std::numeric_limits<float>::lowest());
    for (auto& c : corners) {
        glm::vec4 tp = transform * glm::vec4(c, 0.f, 1.f);
        lo = glm::min(lo, glm::vec2(tp));
        hi = glm::max(hi, glm::vec2(tp));
    }
    return { lo, hi };
}

ADrawList::LogicalMask::Type effectiveMaskType(const ADrawList::LogicalMask& mask) {
    if (mask.type == ADrawList::LogicalMask::Type::RoundedRect && mask.radius == 0.f) {
        return ADrawList::LogicalMask::Type::Rect;
    }
    return mask.type;
}

/**
 * Whether the transform keeps rects axis aligned rects: then the world rect of a clip is the clip itself, not just its
 * bounding box.
 */
bool keepsRectsAxisAligned(const glm::mat4& transform) {
    return ACanvas::isSimple(transform);
}

bool isMaskScissorOnly(const ADrawList::LogicalMask& mask) {
    return effectiveMaskType(mask) == ADrawList::LogicalMask::Type::Rect &&
           mask.op == AClipOp::OP_INTERSECT && keepsRectsAxisAligned(mask.transform);
}

bool overlaps(const ADrawList::StoredCommand& command, const ARect<float>& rect) {
    if (!rectsOverlap(command.worldBoundingBox, rect)) return false;
    if (command.pieces.empty()) return true;
    return std::any_of(command.pieces.begin(), command.pieces.end(), [&](const auto& piece) { return rectsOverlap(piece, rect); });
}

bool overlaps(const ADrawList::StoredCommand& l, const ADrawList::StoredCommand& r) {
    if (!rectsOverlap(l.worldBoundingBox, r.worldBoundingBox)) return false;
    if (l.pieces.empty()) return overlaps(r, l.worldBoundingBox);
    return std::any_of(l.pieces.begin(), l.pieces.end(), [&](const auto& piece) { return overlaps(r, piece); });
}

/**
 * Whether r can be appended to l to be drawn by one draw call: same kind, parameters, transform, paint, scissor and no
 * masks.
 */
bool canMergeCommands(ADrawList::StoredCommand& l, const ADrawList::StoredCommand& r) {
    return l.command.index() == r.command.index() && l.clipRect == r.clipRect && l.activeMasks.empty() &&
           r.activeMasks.empty() && tryMerge(l, r.command, r.transform, r.paint, true);
}

/**
 * Appends r to l. Requires canMergeCommands(l, r).
 */
void mergeCommands(ADrawList::StoredCommand& l, const ADrawList::StoredCommand& r) {
    tryMerge(l, r.command, r.transform, r.paint);
    if (l.pieces.empty()) {
        l.pieces << l.worldBoundingBox;
    }
    if (r.pieces.empty()) {
        l.pieces << r.worldBoundingBox;
    } else {
        l.pieces << r.pieces;
    }
    l.worldBoundingBox.p1 = glm::min(l.worldBoundingBox.p1, r.worldBoundingBox.p1);
    l.worldBoundingBox.p2 = glm::max(l.worldBoundingBox.p2, r.worldBoundingBox.p2);
}

// ─────────────────────────────────────────────────────────────────────────────
// Batching of a segment (draw commands between two barriers)
//
// Each command carries its own scissor and masks, so commands may be reordered freely as long as the visible result
// is the same: a command must stay after every earlier command it overlaps (painter's algorithm).
//
// For each command i, walk back over the earlier ones and merge i into the first compatible command j such that
// either
// - nothing between j and i overlaps i: i is drawn earlier, at j's place, or
// - nothing between j and i overlaps j: j is drawn later, at i's place.
// The second case collects i.e. the counters of inventory cells into one command although an icon of other texture
// lies between each two of them.
//
// A merged command remembers the boxes of its pieces, so that its bounding box (which spans all the pieces) does not
// block unrelated commands between them.
// ─────────────────────────────────────────────────────────────────────────────

constexpr std::size_t BATCH_LOOKBACK = 256;

void reorderSegment(AVector<ADrawList::StoredCommand>& cmds, std::size_t segment_begin, std::size_t segment_end) {
    if (segment_end <= segment_begin + 1) return;

    std::vector<char> merged(segment_end - segment_begin, false);
    auto isMerged = [&](std::size_t k) { return merged[k - segment_begin] != 0; };

    for (std::size_t i = segment_begin + 1; i < segment_end; ++i) {
        auto& incoming = cmds[i];
        bool incomingBlocked = false;
        std::size_t looked = 0;

        for (std::size_t j = i; j-- > segment_begin && looked < BATCH_LOOKBACK;) {
            if (isMerged(j)) continue;
            ++looked;
            auto& candidate = cmds[j];
            if (canMergeCommands(candidate, incoming)) {
                if (!incomingBlocked) {
                    mergeCommands(candidate, incoming);
                    merged[i - segment_begin] = true;
                    break;
                }
                bool candidateMovable = true;
                for (std::size_t k = j + 1; k < i; ++k) {
                    if (!isMerged(k) && overlaps(cmds[k], candidate)) {
                        candidateMovable = false;
                        break;
                    }
                }
                if (candidateMovable) {
                    mergeCommands(candidate, incoming);
                    incoming = std::move(candidate);
                    merged[j - segment_begin] = true;
                    break;
                }
            }
            if (!incomingBlocked && overlaps(candidate, incoming)) {
                incomingBlocked = true;
            }
        }
    }

    std::size_t write = segment_begin;
    for (std::size_t read = segment_begin; read < segment_end; ++read) {
        if (isMerged(read)) continue;
        if (write != read) cmds[write] = std::move(cmds[read]);
        ++write;
    }
    cmds.erase(cmds.begin() + std::ptrdiff_t(write), cmds.begin() + std::ptrdiff_t(segment_end));
}

} // namespace

void ADrawList::applyOpacity(StoredCommand::Command& command, float opacity) {
    auto apply = [&](AColor& color) { color.a *= opacity; };
    auto applyInstances = [&](auto& instances) {
        for (auto& inst : instances) {
            apply(inst.color);
        }
    };
    std::visit(aui::lambda_overloaded {
        [&](SolidRectangles& v) { applyInstances(v.instances); },
        [&](GradientRectangles& v) { applyInstances(v.colors); },
        [&](TexturedRectangles& v) { applyInstances(v.instances); },
        [&](SolidRoundedRectangles& v) { applyInstances(v.instances); },
        [&](GradientRoundedRectangles& v) { applyInstances(v.colors); },
        [&](TexturedRoundedRectangles& v) { applyInstances(v.instances); },
        [&](RectangleBorders& v) { applyInstances(v.instances); },
        [&](RoundedRectangleBorders& v) { applyInstances(v.instances); },
        [&](BoxShadow& v) { apply(v.color); },
        [&](BoxShadowInner& v) { apply(v.color); },
        [&](Glyphs& v) { applyInstances(v.instances); },
        [&](auto&) {},   // lines, points and sectors take the color from APaint; other commands carry no color
    }, command);
}

void ADrawList::applyTransform(StoredCommand::Command& command, const glm::mat4& transform) {
    if (transform == glm::mat4(1.f)) return;
    std::visit(aui::lambda_overloaded {
        [&](ADrawList::SolidRectangles& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::GradientRectangles& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::TexturedRectangles& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::SolidRoundedRectangles& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::GradientRoundedRectangles& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::TexturedRoundedRectangles& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::RectangleBorders& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::RoundedRectangleBorders& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::Glyphs& v) {
            for (auto& inst : v.instances) {
                auto r = transformRect({inst.position, inst.position + inst.size}, transform);
                inst.position = r.p1;
                inst.size = r.size();
            }
        },
        [&](ADrawList::BoxShadow& v) {
            auto r = transformRect({v.position, v.position + v.size}, transform);
            v.position = r.p1;
            v.size = r.size();
        },
        [&](ADrawList::BoxShadowInner& v) {
            auto r = transformRect({v.position, v.position + v.size}, transform);
            v.position = r.p1;
            v.size = r.size();
        },
        [&](ADrawList::SquareSector& v) {
            auto r = transformRect({v.position, v.position + v.size}, transform);
            v.position = r.p1;
            v.size = r.size();
        },
        [&](ADrawList::Lines& v) {
            for (auto& p : v.points) {
                p = glm::vec2(transform * glm::vec4(p, 0.f, 1.f));
            }
        },
        [&](ADrawList::LineBatches& v) {
            for (auto& p : v.points) {
                p.first  = glm::vec2(transform * glm::vec4(p.first,  0.f, 1.f));
                p.second = glm::vec2(transform * glm::vec4(p.second, 0.f, 1.f));
            }
        },
        [&](ADrawList::Points& v) {
            for (auto& p : v.points) {
                p = glm::vec2(transform * glm::vec4(p, 0.f, 1.f));
            }
        },
        [&](ADrawList::PushMask& v) {
            auto r = transformRect(ARect<float>::fromTopLeftPositionAndSize({v.maskRect.x, v.maskRect.y}, {v.maskRect.z, v.maskRect.w}), transform);
            v.maskRect = glm::vec4(r.p1.x, r.p1.y, r.size().x, r.size().y);
        },
        [&](ADrawList::PushClipRect& v) {
            v.rect = transformRect(v.rect, transform);
        },
        [&](ADrawList::PushClipRoundedRect& v) {
            v.rect = transformRect(v.rect, transform);
        },
        [&](ADrawList::Backdrop& v) {
            auto r = transformRect({glm::vec2(v.position), glm::vec2(v.position) + glm::vec2(v.size)}, transform);
            auto lower = glm::floor(r.p1);
            auto upper = glm::ceil(r.p2);
            v.position = glm::ivec2(lower);
            v.size     = glm::ivec2(upper - lower);
        },
        [&](auto&) {}
    }, command);
}

ARect<float> ADrawList::boundingBoxOfCommand(const StoredCommand::Command& cmd, const glm::mat4& transform) {
    glm::vec2 lo(std::numeric_limits<float>::max());
    glm::vec2 hi(std::numeric_limits<float>::lowest());

    auto expandInstances = [&](const auto& v) {
        for (const auto& inst : v.instances) {
            lo = glm::min(lo, inst.position);
            hi = glm::max(hi, inst.position + inst.size);
        }
    };

    std::visit(aui::lambda_overloaded {
        [&](const ADrawList::SolidRectangles& v)          { expandInstances(v); },
        [&](const ADrawList::GradientRectangles& v)        { expandInstances(v); },
        [&](const ADrawList::TexturedRectangles& v)        { expandInstances(v); },
        [&](const ADrawList::SolidRoundedRectangles& v)    { expandInstances(v); },
        [&](const ADrawList::GradientRoundedRectangles& v) { expandInstances(v); },
        [&](const ADrawList::TexturedRoundedRectangles& v) { expandInstances(v); },
        [&](const ADrawList::RectangleBorders& v)          { expandInstances(v); },
        [&](const ADrawList::RoundedRectangleBorders& v)   { expandInstances(v); },
        [&](const ADrawList::Glyphs& v) {
            for (const auto& inst : v.instances) {
                lo = glm::min(lo, inst.position);
                hi = glm::max(hi, inst.position + inst.size);
            }
        },
        [&](const ADrawList::BoxShadow& v) {
            // the backends draw the shadow with padding of 2 * blurRadius
            lo = v.position - glm::vec2(v.blurRadius * 2.f);
            hi = v.position + v.size + glm::vec2(v.blurRadius * 2.f);
        },
        [&](const ADrawList::BoxShadowInner& v) {
            lo = v.position; hi = v.position + v.size;
        },
        // a stroke and a point reach half of their width beyond their points
        [&](const ADrawList::Lines& v) {
            for (auto p : v.points) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
            const auto half = glm::vec2(v.width.getValuePx() * 0.5f + 1.f);
            lo -= half; hi += half;
        },
        [&](const ADrawList::LineBatches& v) {
            for (auto& p : v.points) {
                lo = glm::min(lo, p.first);  lo = glm::min(lo, p.second);
                hi = glm::max(hi, p.first);  hi = glm::max(hi, p.second);
            }
            const auto half = glm::vec2(v.width.getValuePx() * 0.5f + 1.f);
            lo -= half; hi += half;
        },
        [&](const ADrawList::Points& v) {
            for (auto p : v.points) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
            const auto half = glm::vec2(v.size.getValuePx() * 0.5f + 1.f);
            lo -= half; hi += half;
        },
        [&](const ADrawList::SquareSector& v) {
            lo = v.position; hi = v.position + v.size;
        },
        [&](const ADrawList::Backdrop& v) {
            lo = glm::vec2(v.position); hi = glm::vec2(v.position + v.size);
        },
        [&](const auto&) {}
    }, cmd);

    if (lo.x > hi.x) return ARect<float>{ .p1 = {0,0}, .p2 = {0,0} };

    return transformRect({ lo, hi }, transform);
}

void ADrawList::add(StoredCommand::Command cmd, const glm::mat4& transform, APaint paint) {
    // ── Clip and mask state ───────────────────────────────────────────────────
    // Draw commands carry the clip and the masks active when they were added, so these commands only update the state
    // and are not stored: they must not split batches.
    static constexpr auto NO_CLIP = ARect<float>{ {-1e6, -1e6}, {1e6, 1e6} };
    const bool isState = std::visit(aui::lambda_overloaded {
        [&](const PushClipRect& v) {
            ARect<float> world_rect = transformRect(v.rect, transform);
            const bool intersects = v.op == AClipOp::OP_INTERSECT;
            mClipStack << mCurrentClipRect;
            mClipRawStack << (intersects ? world_rect : NO_CLIP);
            if (intersects) {
                // the bounding box of a rotated clip is a scissor around it; the mask below cuts the rest
                mCurrentClipRect = mCurrentClipRect.intersect(world_rect);
            }
            const bool pushesMask = !intersects || !keepsRectsAxisAligned(transform);
            if (pushesMask) {
                mMaskStack.push_back({ LogicalMask::Type::Rect, v.op, v.rect, 0.f, nullptr, {}, transform });
            }
            mClipPushedMask << pushesMask;
            return true;
        },
        [&](const PushClipRoundedRect& v) {
            ARect<float> world_rect = transformRect(v.rect, transform);
            const bool intersects = v.op == AClipOp::OP_INTERSECT;
            mClipStack << mCurrentClipRect;
            mClipRawStack << (intersects ? world_rect : NO_CLIP);
            if (intersects) {
                mCurrentClipRect = mCurrentClipRect.intersect(world_rect);
            }
            const LogicalMask::Type mask_type = (v.radius == 0.f)
                ? LogicalMask::Type::Rect
                : LogicalMask::Type::RoundedRect;
            mMaskStack.push_back({ mask_type, v.op, v.rect, v.radius, nullptr, {}, transform });
            mClipPushedMask << true;
            return true;
        },
        [&](const PopClipRect&) {
            if (mClipStack.empty()) {
                return true;
            }
            mCurrentClipRect = mClipStack.last();
            mClipStack.pop_back();
            mClipRawStack.pop_back();
            const bool pushedMask = mClipPushedMask.back();
            mClipPushedMask.pop_back();
            if (pushedMask && !mMaskStack.empty()) {
                mMaskStack.pop_back();
            }
            return true;
        },
        [&](const PushMask& v) {
            mMaskStack.push_back({ LogicalMask::Type::Texture, AClipOp::OP_INTERSECT, {}, 0.f, v.mask, v.maskRect, transform });
            return true;
        },
        [&](const PopMask&) {
            if (!mMaskStack.empty()) mMaskStack.pop_back();
            return true;
        },
        [&](const auto&) { return false; }
    }, cmd);
    if (isState) {
        return;
    }

    if (isBarrier(cmd)) {
        // Flush reordering for the segment that just ended, then emit the barrier.
        if (mCurrentSegmentStart < mCommands.size()) {
            reorderSegment(mCommands, mCurrentSegmentStart, mCommands.size());
        }

        mCommands << StoredCommand{.command = std::move(cmd), .transform = transform, .paint = std::move(paint), .clipRect = mCurrentClipRect};
        mCurrentSegmentStart = mCommands.size();
        return;
    }

    // ── Draw command ──────────────────────────────────────────────────────────
    auto final_transform = transform;
    auto final_command   = std::move(cmd);

    if (ACanvas::isSimple(final_transform)) {
        applyTransform(final_command, final_transform);
        final_transform = glm::mat4(1.f);
    }

    auto bbox = boundingBoxOfCommand(final_command, final_transform);

    // Trivial clip-rect cull
    if (bbox.p2.x <= mCurrentClipRect.p1.x || bbox.p1.x >= mCurrentClipRect.p2.x ||
        bbox.p2.y <= mCurrentClipRect.p1.y || bbox.p1.y >= mCurrentClipRect.p2.y) {
        return;
    }

    auto isFullyInside = [](const ARect<float>& inner, const ARect<float>& outer) {
        return inner.p1.x >= outer.p1.x && inner.p2.x <= outer.p2.x &&
               inner.p1.y >= outer.p1.y && inner.p2.y <= outer.p2.y;
    };

    // The scissor of the command is made of the clips that actually cut it, so that commands inside of different
    // clips (i.e., contents of list items) share the scissor and can be batched. Only commands whose bounding box
    // covers everything they draw qualify.
    ARect<float> clip = mCurrentClipRect;
    const bool exactBoundingBox = std::visit(aui::lambda_overloaded {
        [](const SolidRectangles&) { return true; },
        [](const GradientRectangles&) { return true; },
        [](const TexturedRectangles&) { return true; },
        [](const SolidRoundedRectangles&) { return true; },
        [](const GradientRoundedRectangles&) { return true; },
        [](const TexturedRoundedRectangles&) { return true; },
        [](const RectangleBorders&) { return true; },
        [](const RoundedRectangleBorders&) { return true; },
        [](const BoxShadow&) { return true; },
        [](const Glyphs&) { return true; },
        [](const auto&) { return false; },
    }, final_command);
    if (exactBoundingBox) {
        clip = NO_CLIP;
        for (const auto& raw : mClipRawStack) {
            if (!isFullyInside(bbox, raw)) {
                clip = clip.intersect(raw);
            }
        }
    }

    // what is outside of the clip is not visible and does not affect the order of commands
    const auto visibleBox = bbox.intersect(mCurrentClipRect);

    // ── Build StoredCommand ───────────────────────────────────────────────────
    StoredCommand sc{
        .command = std::move(final_command),
        .transform = final_transform,
        .paint = std::move(paint),
        .worldBoundingBox = visibleBox,
        .clipRect = clip,
    };

    auto isFullyOutside = [](const ARect<float>& a, const ARect<float>& b) {
        return a.p2.x <= b.p1.x || a.p1.x >= b.p2.x ||
               a.p2.y <= b.p1.y || a.p1.y >= b.p2.y;
    };

    for (const auto& mask : mMaskStack) {
        if (isMaskScissorOnly(mask)) continue;

        const LogicalMask::Type eff_type = effectiveMaskType(mask);

        ARect<float> mask_world;
        if (eff_type == LogicalMask::Type::Texture) {
            mask_world = transformRect(ARect<float>::fromTopLeftPositionAndSize(
                {mask.maskRect.x, mask.maskRect.y}, {mask.maskRect.z, mask.maskRect.w}), mask.transform);
        } else {
            mask_world = transformRect(mask.rect, mask.transform);
        }

        if (!keepsRectsAxisAligned(mask.transform) && eff_type != LogicalMask::Type::Texture) {
            // mask_world is only the bounding box of the shape: nothing is known to be inside of it
            if (mask.op == AClipOp::OP_INTERSECT && isFullyOutside(bbox, mask_world)) return;
            if (mask.op == AClipOp::OP_DIFFERENCE && isFullyOutside(bbox, mask_world)) continue;
        } else if (eff_type == LogicalMask::Type::RoundedRect) {
            const float radius = mask.radius * std::max(mask.transform[0][0], mask.transform[1][1]);
            ARect<float> safe_inner = { mask_world.p1 + glm::vec2(radius), mask_world.p2 - glm::vec2(radius) };

            if (mask.op == AClipOp::OP_INTERSECT) {
                if (isFullyOutside(bbox, mask_world))  return;
                if (isFullyInside(bbox, safe_inner))   continue;
            } else if (mask.op == AClipOp::OP_DIFFERENCE) {
                if (isFullyInside(bbox, safe_inner))   return;
                if (isFullyOutside(bbox, mask_world))  continue;
            }
        } else if (eff_type == LogicalMask::Type::Rect) {
            if (mask.op == AClipOp::OP_INTERSECT) {
                if (isFullyOutside(bbox, mask_world))  return;
                if (isFullyInside(bbox, mask_world))   continue;
            } else if (mask.op == AClipOp::OP_DIFFERENCE) {
                if (isFullyInside(bbox, mask_world))   return;
                if (isFullyOutside(bbox, mask_world))  continue;
            }
        }

        sc.activeMasks.push_back(mask);
    }

    mCommands << std::move(sc);
}

void ADrawList::reorderAndBatch() {
    // Flush any open segment at the end of the command list.
    if (mCurrentSegmentStart < mCommands.size()) {
        reorderSegment(mCommands, mCurrentSegmentStart, mCommands.size());
        mCurrentSegmentStart = mCommands.size();
    }
}

void ADrawList::computeOverlaps() {
    mOpaqueRects.clear();
    for (auto it = mCommands.rbegin(); it != mCommands.rend(); ++it) {
        it->isObscured = false;

        if (isBarrier(it->command)) continue;

        const auto& bb = it->worldBoundingBox;

        if (it->mask) {
            float mx1 = it->maskRect.x;
            float my1 = it->maskRect.y;
            float mx2 = mx1 + it->maskRect.z;
            float my2 = my1 + it->maskRect.w;
            if (bb.p2.x <= mx1 || bb.p1.x >= mx2 ||
                bb.p2.y <= my1 || bb.p1.y >= my2) {
                it->isObscured = true;
                continue;
            }
        }

        bool obscured = false;
        for (const auto& opaque : mOpaqueRects) {
            if (bb.p1.x >= opaque.p1.x && bb.p2.x <= opaque.p2.x &&
                bb.p1.y >= opaque.p1.y && bb.p2.y <= opaque.p2.y) {
                obscured = true;
                break;
            }
        }

        if (obscured) {
            it->isObscured = true;
        } else {
            bool opaque = std::visit(
                aui::lambda_overloaded {
                    [](const SolidRectangles& v) {
                        return v.instances.size() == 1 && v.instances[0].color.a >= 0.999f;
                    },
                    [](const auto&) { return false; }
                }, it->command);
            if (opaque) mOpaqueRects << bb;
        }
    }
}

void ADrawList::resolvePhysicalMasks(IRendererBackend& renderer) {
    struct PhysicalMaskState {
        _<ITexture> texture;
        glm::vec4   rect;
    };

    std::unordered_map<std::size_t, PhysicalMaskState> mask_cache;

    for (auto& entity : mCommands) {
        if (entity.culled || entity.activeMasks.empty() || isBarrier(entity.command)) {
            entity.mask     = nullptr;
            entity.maskRect = glm::vec4(0.f);
            continue;
        }

        std::size_t combined_hash = 0;
        for (const auto& mask : entity.activeMasks) {
            hash_combine(combined_hash, hashLogicalMask(mask));
        }
        // Для DIFFERENCE маски хэш должен включать bounding box entity,
        // так как mask_bounds зависит от него.
        bool has_difference = false;
        for (const auto& mask : entity.activeMasks) {
            if (mask.op == AClipOp::OP_DIFFERENCE && !isMaskScissorOnly(mask)) {
                has_difference = true;
                break;
            }
        }
        if (has_difference) {
            hash_combine(combined_hash, std::hash<float>()(entity.worldBoundingBox.p1.x));
            hash_combine(combined_hash, std::hash<float>()(entity.worldBoundingBox.p1.y));
            hash_combine(combined_hash, std::hash<float>()(entity.worldBoundingBox.p2.x));
            hash_combine(combined_hash, std::hash<float>()(entity.worldBoundingBox.p2.y));
        }

        if (auto it = mask_cache.find(combined_hash); it != mask_cache.end()) {
            entity.mask     = it->second.texture;
            entity.maskRect = it->second.rect;
            continue;
        }

        _<ITexture> composite_texture = nullptr;
        glm::vec4   composite_rect(0.f);

        auto applyMask = [&](const _<ITexture>& new_mask, const glm::vec4& new_rect) {
            if (!composite_texture) {
                composite_texture = new_mask;
                composite_rect    = new_rect;
            } else {
                auto merged       = renderer.mergeMasks(composite_texture, composite_rect, new_mask, new_rect);
                composite_texture = merged.texture;
                composite_rect    = merged.rect;
            }
        };

        for (const auto& mask : entity.activeMasks) {
            const LogicalMask::Type eff_type = effectiveMaskType(mask);

            if (eff_type == LogicalMask::Type::Texture) {
                auto r = transformRect(ARect<float>::fromTopLeftPositionAndSize(
                    {mask.maskRect.x, mask.maskRect.y}, {mask.maskRect.z, mask.maskRect.w}), mask.transform);
                glm::vec4 display_list_rect(r.p1.x, r.p1.y, r.size().x, r.size().y);
                applyMask(mask.texture, display_list_rect);
            } else {
                ARect<float> world_rect = transformRect(mask.rect, mask.transform);

                // Для DIFFERENCE маски текстура должна покрывать весь entity,
                // иначе пиксели за пределами mask_bounds окажутся за границей
                // текстуры и будут некорректно обрезаны (баг с "кропнутой" маской).
                ARect<float> mask_bounds;
                if (mask.op == AClipOp::OP_DIFFERENCE) {
                    // Объединяем area маски и area самого элемента + небольшой padding.
                    mask_bounds = {
                        glm::min(world_rect.p1, entity.worldBoundingBox.p1) - glm::vec2(2.f),
                        glm::max(world_rect.p2, entity.worldBoundingBox.p2) + glm::vec2(2.f)
                    };
                } else {
                    // OP_INTERSECT: достаточно покрыть только саму маску.
                    mask_bounds = {
                        world_rect.p1 - glm::vec2(2.f),
                        world_rect.p2 + glm::vec2(2.f)
                    };
                }

                if (mask_bounds.size().x > 0.f && mask_bounds.size().y > 0.f) {
                    _<ITexture> generated_mask = nullptr;
                    glm::vec4   rect_for_apply(mask_bounds.p1.x, mask_bounds.p1.y,
                                               mask_bounds.size().x, mask_bounds.size().y);

                    // the shape is drawn in its own space, so that rotated and scaled clips (and their radii) are exact
                    if (eff_type == LogicalMask::Type::RoundedRect) {
                        generated_mask = renderer.createRoundedRectMask(
                            mask.rect, mask.radius,
                            mask.op == AClipOp::OP_DIFFERENCE,
                            mask_bounds, mask.transform);
                    } else {
                        generated_mask = renderer.createRectMask(
                            mask.rect,
                            mask.op == AClipOp::OP_DIFFERENCE,
                            mask_bounds, mask.transform);
                    }

                    if (generated_mask) {
                        applyMask(generated_mask, rect_for_apply);
                    }
                }
            }
        }

        mask_cache[combined_hash] = { composite_texture, composite_rect };
        entity.mask     = composite_texture;
        entity.maskRect = composite_rect;
    }
}

void ADrawList::resolvePasses(IRendererBackend& renderer, const _<ITexture>& windowTarget) {
    mPasses.clear();
    glm::uvec2 sz = windowTarget ? windowTarget->getSize() : glm::uvec2(0);
    mPasses << RenderPass{ .target = windowTarget, .size = sz, .entities = mCommands };
}

namespace {
/// what a frame capture shows above the GL calls of a command
AString describe(const ADrawList::StoredCommand& entity, std::size_t index) {
    AString text = "ADrawList #{}"_format(index);
    std::visit(
        [&](const auto& v) {
            if constexpr (requires { v.instances.size(); }) {
                text += ": {} instances"_format(v.instances.size());
            }
        },
        entity.command);
    if (!entity.pieces.empty()) {
        text += ", batch of {} commands"_format(entity.pieces.size());
    }
    if (const auto& c = entity.clipRect; c.p1.x > -1e5f) {
        text += ", scissor {},{} {}x{}"_format(c.p1.x, c.p1.y, c.p2.x - c.p1.x, c.p2.y - c.p1.y);
    }
    if (entity.mask) {
        text += ", masked";
    }
    return text;
}
}   // namespace

void ADrawList::draw(IRendererBackend& renderer, const _<ITexture>& windowTarget) {
    resolvePhysicalMasks(renderer);
    resolvePasses(renderer, windowTarget);
    const bool annotate = renderer.debugGroupsEnabled();

    for (const auto& pass : mPasses) {
        renderer.beginRenderPass(pass.target);
        renderer.setRenderTarget(pass.target, pass.size);
        renderer.setRenderMaskMode(pass.target && pass.target->getFormat() == APixelFormat::R8_UNORM);

        for (std::size_t index = 0; index < pass.entities.size(); ++index) {
            const auto& entity = pass.entities[index];
            bool isControl = std::visit(
                aui::lambda_overloaded {
                    [&](const PushLayer&)            { return true; },
                    [&](const PopLayer&)             { return true; },
                    [&](const PushMask&)             { return true; },
                    [&](const PopMask&)              { return true; },
                    [&](const PushClipRect&)         { return true; },
                    [&](const PushClipRoundedRect&)  { return true; },
                    [&](const PopClipRect&)          { return true; },
                    [&](const Clear& v)              { renderer.clear(v.color); return true; },
                    [&](const auto&)                 { return false; }
                },
                entity.command);

            if (!isControl) {
                if (annotate) {
                    renderer.pushDebugGroup(describe(entity, index));
                }
                AUI_DEFER {
                    if (annotate) {
                        renderer.popDebugGroup();
                    }
                };
                renderer.setClipRect(entity.clipRect);
                renderer.setMask(entity.mask, entity.maskRect);
                std::visit(
                    aui::lambda_overloaded {
                        [&](const SolidRectangles& v)         { renderer.solidRectangles(v, entity.transform, entity.paint); },
                        [&](const GradientRectangles& v)      { renderer.gradientRectangles(v, entity.transform, entity.paint); },
                        [&](const TexturedRectangles& v) {
                            if (v.texture && v.texture->getOrigin() == TextureOrigin::BOTTOM_LEFT) {
                                auto copy = v;
                                copy.uv1.y = 1.f - copy.uv1.y;
                                copy.uv2.y = 1.f - copy.uv2.y;
                                renderer.texturedRectangles(copy, entity.transform, entity.paint);
                            } else {
                                renderer.texturedRectangles(v, entity.transform, entity.paint);
                            }
                        },
                        [&](const SolidRoundedRectangles& v)  { renderer.solidRoundedRectangles(v, entity.transform, entity.paint); },
                        [&](const GradientRoundedRectangles& v){ renderer.gradientRoundedRectangles(v, entity.transform, entity.paint); },
                        [&](const TexturedRoundedRectangles& v) {
                            if (v.texture && v.texture->getOrigin() == TextureOrigin::BOTTOM_LEFT) {
                                auto copy = v;
                                copy.uv1.y = 1.f - copy.uv1.y;
                                copy.uv2.y = 1.f - copy.uv2.y;
                                renderer.texturedRoundedRectangles(copy, entity.transform, entity.paint);
                            } else {
                                renderer.texturedRoundedRectangles(v, entity.transform, entity.paint);
                            }
                        },
                        [&](const RectangleBorders& v)        { renderer.rectangleBorders(v, entity.transform, entity.paint); },
                        [&](const RoundedRectangleBorders& v) { renderer.roundedRectangleBorders(v, entity.transform, entity.paint); },
                        [&](const BoxShadow& v)               { renderer.boxShadow(v, entity.transform, entity.paint); },
                        [&](const BoxShadowInner& v)          { renderer.boxShadowInner(v, entity.transform, entity.paint); },
                        [&](const Glyphs& v)                  { renderer.glyphs(v, entity.transform, entity.paint); },
                        [&](const Lines& v)                   { renderer.lines(v, entity.transform, entity.paint); },
                        [&](const Points& v)                  { renderer.points(v, entity.transform, entity.paint); },
                        [&](const LineBatches& v)             { renderer.lines(v, entity.transform, entity.paint); },
                        [&](const SquareSector& v)            { renderer.squareSector(v, entity.transform, entity.paint); },
                        [&](const Backdrop& v)                { renderer.backdrops(v, entity.transform); },
                        [&](const CustomGlCallback& v)        { renderer.customGlCallback(v, entity.transform); },
                        [&](const auto&)                      {}
                    },
                    entity.command);
            }
        }
        renderer.endRenderPass();
    }
}

void ADrawList::optimize() {
    computeOverlaps();
    reorderAndBatch();
}
