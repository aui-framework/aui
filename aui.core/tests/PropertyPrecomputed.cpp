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

#include <AUI/Common/AProperty.h>
#include <AUI/Logging/ALogger.h>
#include <AUI/Util/kAUI.h>
#include <gmock/gmock.h>
#include "AUI/Util/AEvaluationLoopException.h"

class PropertyPrecomputedTest : public testing::Test {
public:
     template<typename... Args>
     static auto& connections(ASignal<Args...>& signal) {
         return signal.mOutgoingConnections;
     }

     static auto& connections(AObject& object) {
         return object.mIngoingConnections;
     }
};

namespace {
//
// ## Declaration
// Declare a property with custom expression determining it's value as follows:
// AUI_DOCS_CODE_BEGIN
/// [APropertyPrecomputed User]
struct User {
    AProperty<AString> name;
    AProperty<AString> surname;
    APropertyPrecomputed<AString> fullName = [&] { return "{} {}"_format(name, surname); };
};
/// [APropertyPrecomputed User]
// AUI_DOCS_CODE_END

class LogObserver : public AObject {
public:
    LogObserver() {
        ON_CALL(*this, log(testing::_)).WillByDefault([](const AString& msg) {});
    }
    MOCK_METHOD(void, log, (const AString& msg), ());
};
}

TEST_F(PropertyPrecomputedTest, APropertyPrecomputed) {
    // Let's make little observer object for demonstration:
    {
        // AUI_DOCS_CODE_BEGIN
        class LogObserver : public AObject {
        public:
            void log(const AString& msg) {
                ALogger::info("LogObserver") << "Received value: " << msg;
            }
        };
        // AUI_DOCS_CODE_END
    }
    testing::InSequence s;

    // Usage:
    // AUI_DOCS_CODE_BEGIN
    auto u = aui::ptr::manage_shared(new User {
        .name = "Emma",
        .surname = "Watson",
    });

    auto observer = _new<LogObserver>();
    EXPECT_CALL(*observer, log(AString("Emma Watson"))).Times(1);
    AObject::connect(u->fullName, AUI_SLOT(observer)::log);
    // AUI_DOCS_CODE_END
    EXPECT_EQ(u->fullName, "Emma Watson");
    //
    // The example above prints "Emma Watson". If we try to update one of dependencies of `APropertyPrecomputed` (i.e.,
    // `name` or `surname`), `APropertyPrecomputed` responds immediately:

    // AUI_DOCS_CODE_BEGIN
    EXPECT_CALL(*observer, log(AString("Emma Stone"))).Times(1);
    u->surname = "Stone";
    // AUI_DOCS_CODE_END
    //
    // The example above prints "Emma Stone".
    EXPECT_EQ(u->fullName, "Emma Stone");
}

TEST_F(PropertyPrecomputedTest, Valid_Expressions) { // HEADER_H2
    // Any C++ callable evaluating to `T` can be used as an expression for `APropertyPrecomputed<T>`. However, to
    // formulate correct expression, some rules must be satisfied.
    //
    // Dependency tracking only works on other properties. It is the developer's responsibility to ensure all values
    // referenced in the expression are properties, or, at least, non-property values that wouldn't change or whose
    // changes are not interesting. You definitely can use branching inside the expression, but you must be confident
    // about what are you doing. Generally speaking, use as trivial expressions as possible.
    //
    // AUI_DOCS_CODE_BEGIN
    struct User {
        AProperty<AString> name;
        AProperty<AString> surname;
        APropertyPrecomputed<AString> fullName = [&]() -> AString {
            if (name->empty()) {
                return "-";
            }
            if (surname->empty()) {
                return "-";
            }
            return "{} {}"_format(name, surname);
        };
    };
    // AUI_DOCS_CODE_END
    //
    // In this expression, we have a fast path return if `name` is empty.
    // AUI_DOCS_CODE_BEGIN
    User u = {
        .name = "Emma",
        .surname = "Watson",
    };
    // trivial: we've accessed all referenced properties
    EXPECT_EQ(u.fullName, "Emma Watson");
    // AUI_DOCS_CODE_END

    EXPECT_EQ(connections(u.name.changed).size(), 1);
    EXPECT_EQ(connections(u.surname.changed).size(), 1);

    // As soon as we set `name` to `""`, we don't access `surname`. If we try to trigger the fast path return:
    // AUI_DOCS_CODE_BEGIN
    u.name = "";
    // AUI_DOCS_CODE_END
    EXPECT_EQ(u.fullName, "-");
    EXPECT_EQ(connections(u.name.changed).size(), 1);
    EXPECT_EQ(connections(u.surname.changed).size(), 0);
    // `surname` can't trigger re-evaluation anyhow. Re-evaluation can be triggered by `name` only. So, at the moment,
    // we are interested in `name` changes only.
    //
    // `APropertyPrecomputed` might evaluate its expression several times during its lifetime. The developer must make
    // sure that all objects referenced in the expression live longer than `APropertyPrecomputed`.
    //
}

TEST_F(PropertyPrecomputedTest, Evaluation_Loop) {
    //
    // The expression should not read from the property it's a binding for, including other referenced
    // APropertyPrecomputes. Otherwise, there's an infinite evaluation loop, and [AEvaluationLoopException] is
    // thrown.

    AOptional<APropertyPrecomputed<int>> v1 ,v2;
    v1.emplace([&]{ return **v2; });
    v2.emplace([&]{ return **v1; });
    EXPECT_THROW({ [[maybe_unused]] auto unused = **v1;}, AEvaluationLoopException);
}

// ## Copying and moving APropertyPrecomputed
//
// !!! warning

//     Despite the underlying value and factory callback are both copy constructible and movable, the **copy and move
//     constructor are explicitly deleted** to avoid potential object lifetime errors created by the lambda capture and
//     prevent non-intuitive behavior.
//
//
// <!-- aui:snippet aui.core/tests/PropertyPrecomputed.cpp APropertyPrecomputed --> User
//
// If copy construction of `APropertyPrecomputed` were possible, consider the following code:
// ```cpp
// User user { .name = "Hello" };
// auto copy = user;             // WON'T COMPILE
// auto moved = std::move(user); // WON'T COMPILE
// ```
// `copy` has copied factory function of `user`, which refers to fields of `user`, not to `copy`'s fields. Copy
// construction of a class or struct discards default values of all fields - this is the way `APropertyPrecomputed`'s
// factory function is set to APropertyPrecomputed.

static_assert(!std::is_copy_constructible_v<APropertyPrecomputed<AString>>, "APropertyPrecomputed must not be copyable");
static_assert(!std::is_copy_assignable_v<APropertyPrecomputed<AString>>, "APropertyPrecomputed must not be copyable");
static_assert(!std::is_move_constructible_v<APropertyPrecomputed<AString>>, "APropertyPrecomputed must not be moveable");
static_assert(!std::is_move_assignable_v<APropertyPrecomputed<AString>>, "APropertyPrecomputed must not be moveable");

TEST_F(PropertyPrecomputedTest, PaintPassReusesSubscriptionsAndDropsUnusedBranches) {
    using Scope = aui::react::DependencyObserverScope;
    struct Observer final : aui::react::DependencyObserver {
        int changes = 0;
        void invalidate() override { ++changes; }
    } observer;
    AProperty<int> a = 0;
    AProperty<int> b = 0;
    AProperty<int> c = 0;
    {
        Scope pass(&observer, Scope::Mode::REUSE);
        (void)*a;
        (void)*b;
        (void)*a;
    }
    ASSERT_EQ(connections(a.changed).size(), 1);
    ASSERT_EQ(connections(b.changed).size(), 1);
    auto original = connections(b.changed).front().value;
    {
        Scope pass(&observer, Scope::Mode::REUSE);
        (void)*b;
        (void)*c;
        {
            Scope pause(nullptr);
            (void)*a;
        }
        (void)*b;
    }
    EXPECT_TRUE(connections(a.changed).empty());
    ASSERT_EQ(connections(b.changed).size(), 1);
    EXPECT_EQ(connections(b.changed).front().value, original);
    EXPECT_EQ(connections(c.changed).size(), 1);
    a = 1;
    b = 1;
    c = 1;
    EXPECT_EQ(observer.changes, 2);
    {
        Scope pass(&observer, Scope::Mode::REUSE);
    }
    EXPECT_TRUE(connections(b.changed).empty());
    EXPECT_TRUE(connections(c.changed).empty());
}

TEST_F(PropertyPrecomputedTest, EagerEvaluationReusesTheEmittingConnection) {
    AProperty<int> source = 0;
    APropertyPrecomputed<int> result = [&] { return *source + *source; };
    auto receiver = _new<AObject>();
    int observed = -1;
    AObject::connect(result.changed, receiver, [&](int value) { observed = value; });
    EXPECT_EQ(*result, 0);
    ASSERT_EQ(connections(source.changed).size(), 1);
    auto original = connections(source.changed).front().value;
    for (int i = 1; i <= 60; ++i) {
        source = i;
        ASSERT_EQ(observed, 2 * i);
        ASSERT_EQ(connections(source.changed).size(), 1);
        ASSERT_EQ(connections(source.changed).front().value, original);
    }
}

TEST_F(PropertyPrecomputedTest, ReconnectsWhenSourceIsReconstructedAtTheSameAddress) {
    AOptional<AProperty<int>> source;
    source.emplace(1);
    APropertyPrecomputed<int> result = [&] { return **source; };
    EXPECT_EQ(*result, 1);
    source.emplace(2);
    result.invalidate();
    EXPECT_EQ(*result, 2);
    *source = 3;
    EXPECT_EQ(*result, 3);
}

TEST_F(PropertyPrecomputedTest, SharedPropertyCanLoseItsLastExternalOwnerDuringNotification) {
    auto input = _new<AProperty<int>>(1);
    auto marker = _new<int>(1);
    auto weak = marker.weak();
    auto value = _new<APropertyPrecomputed<int>>([input, marker = std::move(marker)] { return **input + *marker; });
    EXPECT_EQ(**value, 2);
    AObject receiver;
    int delivered = 0;
    AObject::connect(value->changed, &receiver, [&](int next) {
        delivered = next;
        value = nullptr;
        EXPECT_FALSE(weak.expired());
    });
    *input = 2;
    EXPECT_EQ(delivered, 3);
    EXPECT_TRUE(weak.expired());
    *input = 3;
    EXPECT_EQ(delivered, 3);
}

TEST_F(PropertyPrecomputedTest, DisconnectsBeforeReleasingExpressionCaptures) {
    AProperty<int> source = 1;
    auto onRelease = [&] {
        // Releasing a view can change a dependency, for example when it loses focus.
        EXPECT_TRUE(connections(source.changed).empty());
        source = 2;
    };
    {
        auto owner = _new<ARaiiHelper<decltype(onRelease)>>(std::move(onRelease));
        APropertyPrecomputed<int> result = [&, owner = std::move(owner)] { return *source; };
        EXPECT_EQ(*result, 1);
        ASSERT_EQ(connections(source.changed).size(), 1u);
    }
    EXPECT_EQ(*source, 2);
}

TEST_F(PropertyPrecomputedTest, DroppingCachedValueCanReleaseLastPropertyOwner) {
    using Guard = ARaiiHelper<std::function<void()>>;
    AProperty<int> source = 1;
    _<APropertyPrecomputed<_<Guard>>> property;
    property = _new<APropertyPrecomputed<_<Guard>>>([&] {
        (void)*source;
        return _new<Guard>([&] { property = nullptr; });
    });
    ASSERT_TRUE(**property);
    source = 2;
    EXPECT_FALSE(property);
}

TEST_F(PropertyPrecomputedTest, ReplacingExpressionKeepsSubscribersAndSwitchesDependencies) {
    auto first = _new<AProperty<int>>(1);
    auto second = _new<AProperty<int>>(2);
    APropertyPrecomputed<int> result = [first] { return **first; };
    AVector<int> values;
    AObject observer;
    AObject::connect(result.changed, &observer, [&](int value) { values << value; });
    EXPECT_EQ(*result, 1);
    result = AUI_REACT(**second * 10);
    *first = 3;
    *second = 4;
    result = [] { return 5; };
    *second = 6;
    EXPECT_THAT(values, testing::ElementsAre(20, 40, 5));
}

TEST_F(PropertyPrecomputedTest, ReplacingUnobservedExpressionStaysLazyAndReleasesCaptures) {
    auto first = _new<AProperty<int>>(1);
    _weak<AProperty<int>> weak = first;
    APropertyPrecomputed<int> result = [first] { return **first; };
    first = nullptr;
    EXPECT_EQ(*result, 1);
    int reads = 0;
    result = [&] { return ++reads; };
    EXPECT_TRUE(weak.expired());
    EXPECT_EQ(reads, 0);
    EXPECT_EQ(*result, 1);
    EXPECT_EQ(*result, 1);
}

TEST_F(PropertyPrecomputedTest, RejectsReplacementDuringEvaluation) {
    APropertyPrecomputed<int> result = [] { return 1; };
    result = [&] {
        result = [] { return 2; };
        return 3;
    };
    EXPECT_THROW(result.value(), AEvaluationLoopException);
    result = [] { return 4; };
    EXPECT_EQ(*result, 4);
}
