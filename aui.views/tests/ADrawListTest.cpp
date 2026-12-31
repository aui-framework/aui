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

#include <gtest/gtest.h>
#include <AUI/Render/ARender/ADrawList.hpp>

namespace {

class FakeTexture : public ITexture {
public:
    void upload(AImageView image) override {}
    [[nodiscard]] glm::u32vec2 getSize() const override { return { 16, 16 }; }
    [[nodiscard]] APixelFormat getFormat() const override { return APixelFormat::R8G8B8A8_UNORM; }
};

constexpr glm::mat4 IDENTITY(1.f);

ADrawList::TexturedRectangles textured(_<ITexture> texture, glm::vec2 position, glm::vec2 size) {
    return { .instances = { { position, size, AColor::WHITE } }, .texture = std::move(texture) };
}

/**
 * A grid cell like an inventory slot, in the order AView draws: background, border, then the children inside of a
 * rounded clip: an icon and a counter on top of it.
 */
void cell(ADrawList& list, glm::vec2 position, const _<ITexture>& icon, const _<ITexture>& font) {
    constexpr glm::vec2 SIZE = { 50, 50 };
    list.add(ADrawList::SolidRoundedRectangles { .instances = { { position, SIZE, AColor::GRAY } }, .radius = 4 }, IDENTITY, {});
    list.add(ADrawList::RoundedRectangleBorders { .instances = { { position, SIZE, AColor::WHITE } }, .radius = 4, .borderWidth = 1 }, IDENTITY, {});
    list.add(ADrawList::PushClipRoundedRect { .rect = { position, position + SIZE }, .radius = 4, .op = AClipOp::OP_INTERSECT }, IDENTITY, {});
    list.add(textured(icon, position + glm::vec2(5), { 40, 40 }), IDENTITY, {});
    list.add(ADrawList::Glyphs { .instances = { { position + glm::vec2(35, 35), { 8, 10 }, {}, { 1, 1 }, AColor::WHITE } }, .texture = font }, IDENTITY, {});
    list.add(ADrawList::PopClipRect {}, IDENTITY, {});
}

template<typename T>
size_t countOf(const ADrawList& list) {
    return std::count_if(list.commands().begin(), list.commands().end(), [](const auto& c) { return std::holds_alternative<T>(c.command); });
}

} // namespace

TEST(ADrawList, CellsOfGridAreBatched) {
    ADrawList list;
    auto font = _new<FakeTexture>();
    for (int i = 0; i < 10; ++i) {
        cell(list, { 60.f * i, 0.f }, _new<FakeTexture>(), font);
    }
    list.optimize();

    // icons have distinct textures; everything else of all cells is drawn at once
    EXPECT_EQ(countOf<ADrawList::TexturedRectangles>(list), 10);
    EXPECT_EQ(countOf<ADrawList::SolidRoundedRectangles>(list), 1);
    EXPECT_EQ(countOf<ADrawList::Glyphs>(list), 1);
    EXPECT_EQ(countOf<ADrawList::RoundedRectangleBorders>(list), 1);
    EXPECT_EQ(list.commands().size(), 13);

    // painter's order: backgrounds, then icons, then counters on top of them
    const auto& cmds = list.commands();
    EXPECT_TRUE(std::holds_alternative<ADrawList::SolidRoundedRectangles>(cmds.first().command));
    auto glyphs = std::find_if(cmds.begin(), cmds.end(), [](const auto& c) { return std::holds_alternative<ADrawList::Glyphs>(c.command); });
    EXPECT_TRUE(std::none_of(glyphs, cmds.end(), [](const auto& c) { return std::holds_alternative<ADrawList::TexturedRectangles>(c.command); }));
}

TEST(ADrawList, OverlappingCommandsKeepOrder) {
    ADrawList list;
    auto a = _new<FakeTexture>();
    auto b = _new<FakeTexture>();
    list.add(textured(a, { 0, 0 }, { 10, 10 }), IDENTITY, {});
    list.add(textured(b, { 5, 5 }, { 10, 10 }), IDENTITY, {});
    list.add(textured(a, { 8, 8 }, { 10, 10 }), IDENTITY, {});
    list.optimize();

    // the second "a" overlaps "b" which overlaps the first "a": no way to merge
    ASSERT_EQ(list.commands().size(), 3);
    EXPECT_EQ(std::get<ADrawList::TexturedRectangles>(list.commands()[1].command).texture, b);
}

TEST(ADrawList, ScissorIsMadeOfClipsThatCut) {
    ADrawList list;
    list.add(ADrawList::PushClipRect { .rect = { { 0, 0 }, { 100, 100 } }, .op = AClipOp::OP_INTERSECT }, IDENTITY, {});
    list.add(ADrawList::PushClipRect { .rect = { { 10, 10 }, { 50, 50 } }, .op = AClipOp::OP_INTERSECT }, IDENTITY, {});
    list.add(ADrawList::SolidRectangles { .instances = { { { 20, 20 }, { 10, 10 }, AColor::RED } } }, IDENTITY, {});
    list.add(ADrawList::SolidRectangles { .instances = { { { 40, 40 }, { 20, 20 }, AColor::RED } } }, IDENTITY, {});
    list.add(ADrawList::PopClipRect {}, IDENTITY, {});
    list.add(ADrawList::PopClipRect {}, IDENTITY, {});
    list.optimize();

    // the first rect is inside of both clips, the second one is cut by the inner one; they do not merge
    ASSERT_EQ(list.commands().size(), 2);
    EXPECT_TRUE(list.commands()[0].clipRect.p1.x < -1e5);
    EXPECT_EQ(list.commands()[1].clipRect, (ARect<float>{ { 10, 10 }, { 50, 50 } }));
    EXPECT_EQ(list.commands()[1].worldBoundingBox, (ARect<float>{ { 40, 40 }, { 50, 50 } }));
}
