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

#pragma once
#pragma warning(disable: 4251)

#include "AUI/api.h"

/**
* @defgroup xml aui::xml
* @brief XML parser library.
 * @details
 *
 * Read an XML file and log the name of its root element.
 *
 * ```cpp
 * #include <AUI/IO/AFileInputStream.h>
 * #include <AUI/Logging/ALogger.h>
 * #include <AUI/Xml/AXml.h>
 *
 * void logRootElement(const APath& path) {
 *     struct Visitor : IXmlDocumentVisitor {
 *         _<IXmlEntityVisitor> visitEntity(AString name) override {
 *             ALogger::info("XML") << name;
 *             return nullptr;
 *         }
 *     };
 *     AXml::read(_new<AFileInputStream>(path), _new<Visitor>());
 * }
 * ```
*/
