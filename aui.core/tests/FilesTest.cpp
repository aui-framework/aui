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

//
// Created by alex2772 on 9/10/20.
//


#include <gtest/gtest.h>
#include <AUI/IO/APath.h>
#include <AUI/IO/AFileOutputStream.h>
#include <AUI/IO/AFileInputStream.h>


TEST(Path, Unix) {
    APath p = "/home";
    ASSERT_EQ(p.parent(), "");
    ASSERT_EQ(p.parent().parent(), "");
    for (auto str: {"/home/user/work/", "/home/user/work"}) {
        p = str;
        ASSERT_EQ(p.parent(), "/home/user");
        ASSERT_EQ(p.file("one.cpp"), "/home/user/work/one.cpp");
    }

    ASSERT_EQ(APath("/home/user/file.txt").filename(), "file.txt");
}

TEST(Path, Copy) {
    // [core_file_copy]
    _new<AFileOutputStream>("test.txt")->write("test", 4);

    APath::copy("test.txt", "test-copy.txt");

    char buf[0x100];
    auto s = _new<AFileInputStream>("test-copy.txt")->read(buf, sizeof(buf));
    ASSERT_TRUE(s == 4);
    ASSERT_TRUE(memcmp(buf, "test", 4) == 0);
    // [core_file_copy]
}

TEST(Path, Windows) {
    APath p = "C:/home";
    ASSERT_EQ(p.parent(), "C:");
    ASSERT_EQ(p.parent().parent(), "");
    for (auto str: {"C:/home/user/work/", "C:/home/user/work"}) {
        p = str;
        ASSERT_EQ(p.parent(), "C:/home/user");
        ASSERT_EQ(p.file("one.cpp"), "C:/home/user/work/one.cpp");
    }
    ASSERT_EQ(APath("C:/home/user/file.txt").filename(), "file.txt");
}

TEST(Path, Extension) {
    // [core_path_extension]
    EXPECT_EQ(APath("test.txt").extension(), "txt");
    EXPECT_EQ(APath("te.st.txt").extension(), "txt");
    EXPECT_EQ(APath("C:/te.st.txt").extension(), "txt");
    // [core_path_extension]
}

TEST(Path, ModifyTimeNanos) {
    // timestamp resolution varies per platform (1 second on Windows), so the lower bound is truncated to whole
    // seconds; on nanosecond-precision platforms the assertion is tighter than that
    const auto before = std::chrono::system_clock::now().time_since_epoch();

    // nextRandomTemporary() hands out a path that did not exist before this run: overwriting a file left by a
    // previous run may serve stale attributes on some filesystems, defeating the freshly-written bounds
    const auto file = APath::nextRandomTemporary();
    _new<AFileOutputStream>(file)->write("test", 4);
    const auto dir = APath::nextRandomTemporary();
    dir.makeDirs();

    const auto after = std::chrono::system_clock::now().time_since_epoch();

    for (const auto& path : { file, dir }) {
        const auto mtime = path.fileModifyTimeNanos();
        EXPECT_GE(mtime, std::chrono::floor<std::chrono::seconds>(before));
        EXPECT_LE(mtime, after);

        // the whole-second fileModifyTime() must agree with the precise one
        EXPECT_EQ(path.fileModifyTime(), std::chrono::duration_cast<std::chrono::seconds>(mtime).count());
    }
}

TEST(Path, ModifyTimeNanosMissingPath) {
    // a missing path keys as zero, same as the whole-second fileModifyTime()
    EXPECT_EQ(APath("test-mtime-nonexistent").fileModifyTimeNanos(), std::chrono::nanoseconds::zero());
    EXPECT_EQ(APath("test-mtime-nonexistent").fileModifyTime(), 0);
}
