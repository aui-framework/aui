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

#include <AUI/View/AView.h>
#include <AUI/Common/AOptional.h>
#include <AUI/GL/gl.h>

class FractalView : public AView {
private:
    // raw OpenGL objects, made on the first draw
    GLuint mProgram = 0;
    GLuint mTexture = 0;
    GLuint mVertexArray = 0;
    GLuint mVertexBuffer = 0;
    GLint mUniformTr = -1;
    GLint mUniformRatio = -1;
    GLint mUniformIterations = -1;
    GLint mUniformTransform = -1;
    glm::mat4 mTransform;

    float mAspectRatio;
    unsigned mIterations = 100;

    void handleMatrixUpdated();
    void initGl();

public:
    FractalView();
    ~FractalView() override;
    void render(ARenderContext context) override;

    void reset();

    void setIterations(unsigned it);

    void onKeyDown(AInput::Key key) override;

    void onKeyRepeat(AInput::Key key) override;

    void onScroll(const AScrollEvent& event) override;

    void onLayout(glm::ivec2 size) override;

    glm::dvec2 getPlotPosition() const;
    double getPlotScale() const;

    void setPlotPositionAndScale(glm::dvec2 position, double scale);

signals:

    emits<glm::dvec2, double> centerPosChanged;
};
