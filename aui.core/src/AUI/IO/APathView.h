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
// Created by nelonn on 9/12/25.
//

#pragma once

#include <chrono>

#include <AUI/Reflect/AEnumerate.h>
#include <AUI/Common/AString.h>
#include <AUI/Common/ADeque.h>
#include <AUI/Common/AVector.h>

/**
 * @brief Flag enum for APath::find
 * @ingroup io
 */
AUI_ENUM_FLAG(APathFinder) {
    NONE,

    /**
     * In addition to specified paths, use the system paths (PATH environment variable)
     */
    USE_SYSTEM_PATHS = 1 << 0,

    /**
     * Do scan recursively (slow)
     */
    RECURSIVE = 1 << 1,

    /**
     * Return only one file
     */
    SINGLE = 1 << 2
};

/**
 * @brief Flag enum for APath::listDir
 * @ingroup io
 */
AUI_ENUM_FLAG(AFileListFlags) {
    NONE = 0,

    /**
     * @brief Some file systems include ". " and " .. " to the list of files. In AUI, these elements are skipped by
     *        default. This flag overrides this behaviour.
     */
    DONT_IGNORE_DOTS = 1 << 0,

    /**
     * @brief Include folders to the list of files.
     */
    DIRS = 1 << 1,

    /**
     * @brief Include regular files to the list of files.
     */
    REGULAR_FILES = 1 << 2,

    /**
     * @brief Walk thru the folder recursively (i.e. include the contents of child folders). The paths of child files
     * are set relative to the folder where the <code>listDir()</code> is called.
    * @details
     *
     * <ul>
     *     <li>/home</li>
     *     <li>/home/user</li>
     *     <li>/home/user/file1.txt</li>
     *     <li>/home/user/file2.txt</li>
     *     <li>/home/other</li>
     *     <li>/home/other/code1.cpp</li>
     *     <li>/home/other/code2.cpp</li>
     * </ul>
     */
    RECURSIVE = 1 << 3,

    DEFAULT_FLAGS = AFileListFlags::DIRS | AFileListFlags::REGULAR_FILES
};

/**
 * @brief Flag enum for APath::isEffectivelyAccessible
 * @ingroup io
 */
AUI_ENUM_FLAG(AFileAccess) {
    /**
     * @brief File is Readable flag.
     */
    R = 0b100,

    /**
     * @brief File is Writeable flag.
     */
    W = 0b010,

    /**
     * @brief File is eXecutable flag.
     */
    X = 0b001,
};

class APath;

/**
 * @brief An add-on to AStringView with functions for working with the path.
 * @ingroup io
 * @details
 * !!! note
 *
 *     In most file systems, both a regular file and a folder with the same name can exist on the same path.
 *
 * Example usage:
 *
 * ```cpp
 * APathView someDir = "someDir";
 * APath filePath = someDir / "myfile.txt"; // "/" replaced with a system file separator
 * ```
 *
 * !!! note
 *
 *     Sometimes the word "file" refers to both a <i>regular file</i> (txt, png, jpeg, etc.) and a <i>folder</i>
 *     (directory, a file that contains other regular files and folders), i.e. a unit of the file system, which is
 *     often a confusion in terminology. Here and further:
 *     <ul>
 *        <li><b>file</b> - a unit of the file system.</li>
 *        <li><b>regular file</b> - a file that can be read or written to. You can think of as a sequence of bytes
 *                                  or a stream of bytes.</li>
 *        <li><b>folder</b> (directory) - a file that may have child files (both regular files and folders)</li>
 *     </ul>
 */
class API_AUI_CORE APathView: public AStringView {
private:
    using super = AStringView;

    APath ensureSlashEnding() const;
    APathView ensureNonSlashEnding() const;

#if AUI_PLATFORM_WIN
    struct _stat64 stat() const;
#else
    struct stat stat() const;
#endif


public:
    APathView();
    APathView(const APathView& other);
    APathView(APathView&& other) noexcept;
    APathView(const APath& path);
    APathView(std::string_view str);
    APathView(AStringView str);

    /**
     * Creates a file.
     * @return this.
     */
    const APathView& touch() const;

    /**
     * @brief Transforms this path to string with platform's native slashes.
     * @details
     * @specificto{windows}
     * Returns path with backward slashes `\\`.
     *
     * On any other platform, returns path with forward slashes `/`.
     */
    AString systemSlashDirection() const;

    /**
     * @brief Get the absolute (full) path to the file.
     * @return the absolute (full) path to the file
     */
    APath absolute() const;

    /**
     * @brief Get list of (by default) direct children of this folder. This function outputs paths including the path
     *        listDir was called on.
     * See also: `relativelyTo`.
     * @return list of children of this folder.
     * @details
     * Use AFileListFlags enum flags to customize behaviour of this function.
     */
    ADeque<APath> listDir(AFileListFlags f = AFileListFlags::DEFAULT_FLAGS) const;

    /**
     * @details
     * `/home/user -> /home`
     * @return path to parent folder
     */
    [[nodiscard]] APathView parent() const;

    /**
     * @brief Path of the child element. Relevant only for folders.
     * @details
     * with `fileName = work`: `/home/user -> /home/user/work`
     *
     * It's convient to use `/` syntax instead:
     *
     * ```cpp
     * APath("/home/user") / "work"
     * ```
     *
     * @param fileName name of child file
     * @return path to child file relatively to this folder
     */
    [[nodiscard]] APath file(AStringView fileName) const;

    /**
     * @brief File name.
     * @details
     * `/home/user/file.cpp -> file.cpp`
     * @return file name
     */
    [[nodiscard]] APathView filename() const;

    /**
     * @brief File name without extension.
     * @details
     * `/home/user/file.cpp -> file
     * @return file name without extension
     */
    [[nodiscard]] APathView filenameWithoutExtension() const;

    /**
     * @brief File extension.
     * @details
     * `/home/user/file.cpp -> cpp
     * @return file extension
     */
    [[nodiscard]] AStringView extension() const;

    /**
     * @brief Remove the uppermost folder from this path
     * @details
     * v1.0.0/client/azaza.zip -> client/azaza.zip
     * @return The same path except uppermost folder
     */
    [[nodiscard]] APath withoutUppermostFolder() const;

    /**
     * @return true if whether regular file or a folder exists on this path
     * @details
     *
     * A file can exist as a regular file or(and) as a folder. This function will return false only if neither
     * the folder nor the file does not exists on this path.
     *
     * Checkout the <code>isRegularFileExists</code> or <code>isDirectoryExists</code> function to check which
     * type of the file exists on this path.
     */
    bool exists() const;


    /**
     * @return true if regular file exists on this path
     * @details
     * A file can exist as a regular file or(and) as a folder. This function will return false only if regular
     * file does not exists on this path.
     */
    bool isRegularFileExists() const;

    /**
     * @return true if folder exists on this path
     * @details
     * A file can exist as a regular file or(and) as a folder. This function will return false only if folder does
     * not exists on this path.
     */
    bool isDirectoryExists() const;

    /**
     * @brief Delete file. Relevant for empty folders and regular files.
     * @return this
     * @details
     * Unlike remove*Recursive functions, this function has no checks before proceeding, thus, it might throw
     * AIOException (including if the target does not exist).
     *
     * See also: `APath::removeFileRecursive()`.
     * See also: `APath::removeDirContentsRecursive()`.
     */
    APathView removeFile() const;

    /**
     * @brief Delete files recursively, including itself.
     * @return this
     * @details
     * If this APath points to a regular file, it deletes the file directly. If this APath points to a directory, it
     * first removes all its contents (recursively) before potentially deleting the directory itself.
     *
     * If the target does not exist, this function has no effect.
     *
     * See also: `APath::removeDirContentsRecursive()`.
     */
    APathView removeFileRecursive() const;

    /**
     * @brief Delete directory contents (recursively).
     * @return this
     * @details
     * If this APath points to a regular file, the function has no effect. If this APath points to a directory, it
     * removes all contained files (recursively) within that directory but does not remove the directory itself.
     *
     * If the target does not exist, this function has no effect.
     *
     * See also: `APath::removeFileRecursive()`.
     */
    APathView removeDirContentsRecursive() const;

    /**
     * @brief Create folder.
     * @return this
     */
    APathView makeDir() const;

    /**
     * @brief Create all nonexistent folders on the path.
     * @return this
     */
    APathView makeDirs() const;

    /**
     * @brief Returns same path but without <code>dir</code>
     * @param dir some parent, grandparent, grandgrandparent... dir
     * @details
     * APath("C:/work/mon/test.txt").relativelyTo("C:/work") -> mon/test.txt
     * @return same path but without <code>dir</code>
     */
    AString relativelyTo(APathView dir) const;

    /**
     * @brief Returns same path but with extension changed.
     */
    APath extensionChanged(AStringView newExtension) const;

    /**
     * @brief Checks whether path absolute or not.
     * @return true if path is absolute
     */
    bool isAbsolute() const;
    /**
     * @brief Checks whether path absolute or not.
     * @return true if path is relative
     */
    bool isRelative() const {
        return !isAbsolute();
    }

    time_t fileModifyTime() const;

    /**
     * @brief Modification time of the file in nanoseconds since the Unix epoch.
     * @return Nanoseconds since the epoch. If there's no file on this path, zero is returned, exactly as
     *         `fileModifyTime()` reports it.
     * @details
     * `fileModifyTime()` has whole-second resolution, which is not enough to notice a file that changed twice within
     * one second. This function exposes the nanosecond field of `stat()` where the platform provides it
     * (`st_mtim`/`st_mtimespec`); on Windows the resolution is limited to 1 second.
     */
    std::chrono::nanoseconds fileModifyTimeNanos() const;

    size_t fileSize() const;

    /**
     * @brief Changes mode (permissions) on file
     * @param newMode new mode.
     * @details
     * It's convenient to use octet literal on `newMode`:
     * ```cpp
     * APath p("file.txt");
     * p.chmod(0755); // -rwxr-xr-x
     * ```
     */
    APathView chmod(int newMode) const;

    /**
     * @brief Path of the child element. Relevant only for folders.
     * @param filename child to produce path to
     * ```cpp
     * AString filename = "file.txt";
     * APath path = "path" / "to" / "your" / filename;
     * ```
     * Which would supplyValue into "path/to/your/file.txt"
     * @return path to child file relatively to this folder
     */
    [[nodiscard]]
    APath operator/(AStringView filename) const;

    /**
     * @brief Return true if the current process has specified access flags to path.
     * @details
     * Checks permissions and existence of the file identified by this APath using the real user and group
     * identifiers of the process, like if the file were opened by open().
     *
     * Using this function to check a process's permissions on a file before performing some operation based on that
     * information leads to race conditions: the file permissions may change between the two steps. Generally, it is
     * safer just to attempt the desired operation and handle any permission error that occurs.
     */
    [[nodiscard]]
    bool isEffectivelyAccessible(AFileAccess flags) const noexcept;

    const AStringView& string() const noexcept {
        return *this;
    }

};
