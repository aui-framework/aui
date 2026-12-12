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

#if AUI_PLATFORM_LINUX

#include <AUI/Platform/linux/AGlibPtr.h>
#include <gtest/gtest.h>
#include <type_traits>
#include <utility>

static_assert(std::is_nothrow_move_constructible_v<AGlibPtr<GObject>>);
static_assert(std::is_nothrow_move_assignable_v<AGlibPtr<GObject>>);
static_assert(std::is_constructible_v<AGlibPtr<GObject>, GObject*>);
static_assert(!std::is_convertible_v<GObject*, AGlibPtr<GObject>>);

namespace {

// The observer owns a separate reference, so ref_count remains safe to inspect after an owner releases its reference.
class ObservedObject {
public:
    ObservedObject() : mObject(G_OBJECT(g_object_new(G_TYPE_OBJECT, nullptr))) {
        g_object_weak_ref(mObject, [](gpointer data, GObject*) { *static_cast<bool*>(data) = true; }, &mFinalized);
    }

    ~ObservedObject() {
        g_object_unref(mObject);
        EXPECT_TRUE(mFinalized);
    }

    AGlibPtr<GObject> owner() { return AGlibPtr<GObject>(G_OBJECT(g_object_ref(mObject))); }
    GObject* value() const { return mObject; }
    guint refCount() const { return mObject->ref_count; }

private:
    GObject* mObject;
    bool mFinalized = false;
};

}   // namespace

TEST(AGlibPtr, AdoptsAndFinalizes) {
    bool finalized = false;
    {
        auto object = G_OBJECT(g_object_new(G_TYPE_OBJECT, nullptr));
        g_object_weak_ref(object, [](gpointer data, GObject*) { *static_cast<bool*>(data) = true; }, &finalized);
        AGlibPtr<GObject> owner(object);
        EXPECT_EQ(object->ref_count, 1u);
        EXPECT_TRUE(static_cast<bool>(owner));
        EXPECT_FALSE(finalized);
    }
    EXPECT_TRUE(finalized);
}

TEST(AGlibPtr, CopyConstructionRetainsReference) {
    ObservedObject object;
    {
        auto source = object.owner();
        {
            auto copy = source;
            EXPECT_EQ(copy.value(), object.value());
            EXPECT_EQ(object.refCount(), 3u);
        }
        EXPECT_EQ(object.refCount(), 2u);
        EXPECT_EQ(source.value(), object.value());
    }
    EXPECT_EQ(object.refCount(), 1u);
}

TEST(AGlibPtr, MoveConstructionTransfersReference) {
    ObservedObject object;
    {
        auto source = object.owner();
        auto destination = std::move(source);
        EXPECT_FALSE(static_cast<bool>(source));
        EXPECT_EQ(destination.value(), object.value());
        EXPECT_EQ(object.refCount(), 2u);
    }
    EXPECT_EQ(object.refCount(), 1u);
}

TEST(AGlibPtr, CopyAssignmentOverwritesAndRetainsReference) {
    ObservedObject oldObject;
    ObservedObject newObject;
    {
        auto destination = oldObject.owner();
        auto source = newObject.owner();
        destination = source;
        EXPECT_EQ(oldObject.refCount(), 1u);
        EXPECT_EQ(newObject.refCount(), 3u);
        EXPECT_EQ(destination.value(), newObject.value());
        EXPECT_EQ(source.value(), newObject.value());
    }
    EXPECT_EQ(newObject.refCount(), 1u);
}

TEST(AGlibPtr, CopyAssignmentFromSharedObjectPreservesOwners) {
    ObservedObject object;
    auto source = object.owner();
    auto destination = source;
    destination = source;
    EXPECT_EQ(object.refCount(), 3u);
    EXPECT_EQ(destination.value(), source.value());
}

TEST(AGlibPtr, MoveAssignmentOverwritesAndTransfersReference) {
    ObservedObject oldObject;
    ObservedObject newObject;
    {
        auto destination = oldObject.owner();
        auto source = newObject.owner();
        destination = std::move(source);
        EXPECT_EQ(oldObject.refCount(), 1u);
        EXPECT_EQ(newObject.refCount(), 2u);
        EXPECT_EQ(destination.value(), newObject.value());
        EXPECT_FALSE(static_cast<bool>(source));
    }
    EXPECT_EQ(newObject.refCount(), 1u);
}

TEST(AGlibPtr, SelfAssignmentPreservesSoleReference) {
    bool finalized = false;
    {
        auto object = G_OBJECT(g_object_new(G_TYPE_OBJECT, nullptr));
        g_object_weak_ref(object, [](gpointer data, GObject*) { *static_cast<bool*>(data) = true; }, &finalized);
        AGlibPtr<GObject> owner(object);
        auto& alias = owner;
        owner = alias;
        ASSERT_FALSE(finalized);
        ASSERT_TRUE(static_cast<bool>(owner));
        EXPECT_EQ(owner.value()->ref_count, 1u);
        owner = std::move(alias);
        ASSERT_FALSE(finalized);
        ASSERT_TRUE(static_cast<bool>(owner));
        EXPECT_EQ(owner.value()->ref_count, 1u);
    }
    EXPECT_TRUE(finalized);
}

TEST(AGlibPtr, EmptyConstructionAndSelfAssignment) {
    AGlibPtr<GObject> empty;
    auto copy = empty;
    auto moved = std::move(empty);
    auto& alias = empty;
    empty = alias;
    empty = std::move(alias);
    EXPECT_FALSE(static_cast<bool>(empty));
    EXPECT_FALSE(static_cast<bool>(copy));
    EXPECT_FALSE(static_cast<bool>(moved));
}

TEST(AGlibPtr, CopyAssignmentWithEmptySourceAndDestination) {
    ObservedObject object;
    AGlibPtr<GObject> source;
    AGlibPtr<GObject> destination;
    destination = source;
    EXPECT_FALSE(static_cast<bool>(destination));
    source = object.owner();
    destination = source;
    EXPECT_EQ(object.refCount(), 3u);
    source.release();
    destination = source;
    EXPECT_FALSE(static_cast<bool>(destination));
    EXPECT_EQ(object.refCount(), 1u);
}

TEST(AGlibPtr, MoveAssignmentWithEmptySourceAndDestination) {
    ObservedObject object;
    AGlibPtr<GObject> source;
    AGlibPtr<GObject> destination;
    destination = std::move(source);
    EXPECT_FALSE(static_cast<bool>(destination));
    source = object.owner();
    destination = std::move(source);
    EXPECT_FALSE(static_cast<bool>(source));
    EXPECT_EQ(destination.value(), object.value());
    EXPECT_EQ(object.refCount(), 2u);
    destination = std::move(source);
    EXPECT_FALSE(static_cast<bool>(destination));
    EXPECT_FALSE(static_cast<bool>(source));
    EXPECT_EQ(object.refCount(), 1u);
}

TEST(AGlibPtr, RetainKeepsCallerReference) {
    ObservedObject object;
    {
        auto owner = AGlibPtr<GObject>::retain(object.value());
        EXPECT_EQ(owner.value(), object.value());
        EXPECT_EQ(object.refCount(), 2u);
    }
    EXPECT_EQ(object.refCount(), 1u);
    EXPECT_FALSE(static_cast<bool>(AGlibPtr<GObject>::retain(nullptr)));
}

TEST(AGlibWeakPtr, LocksOnlyWhileAlive) {
    auto object = G_OBJECT(g_object_new(G_TYPE_OBJECT, nullptr));
    AGlibWeakPtr<GObject> weak(object);
    {
        auto locked = weak.lock();
        EXPECT_EQ(locked.value(), object);
        EXPECT_EQ(object->ref_count, 2u);
    }
    EXPECT_EQ(object->ref_count, 1u);
    g_object_unref(object);
    EXPECT_FALSE(static_cast<bool>(weak.lock()));
}

TEST(AGlibSignalConnection, DisconnectsOnDestruction) {
    ObservedObject object;
    const auto handler = g_signal_connect(object.value(), "notify", G_CALLBACK(+[] {}), nullptr);
    {
        AGlibSignalConnection connection(object.value(), handler);
        EXPECT_EQ(object.refCount(), 2u);
        AGlibSignalConnection moved = std::move(connection);
        EXPECT_TRUE(g_signal_handler_is_connected(object.value(), handler));
    }
    EXPECT_FALSE(g_signal_handler_is_connected(object.value(), handler));
    EXPECT_EQ(object.refCount(), 1u);
}

#endif
