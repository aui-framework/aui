// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <AUI/Animator/Curves/bezier.h>
#include <AUI/Common/AException.h>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

namespace aui {
enum class RepeatMode { RESTART, REVERSE };

/** Duration per iteration. A delay applies once, before the first iteration. */
struct Tween {
    static constexpr unsigned FOREVER = (std::numeric_limits<unsigned>::max)();


    std::chrono::milliseconds duration { 300 };
    std::chrono::milliseconds delay {};
    std::function<float(float)> easing = animation_curves::Standard {};
    unsigned iterations = 1;
    RepeatMode repeatMode = RepeatMode::RESTART;
};

/** Instant transition, optionally after a delay. */
struct Snap {
    std::chrono::milliseconds delay {};
    operator Tween() const { return { .duration = {}, .delay = delay }; }
};

/** Piecewise linear progress for Tween::easing. The endpoints (0, 0) and (1, 1) are implicit. */
class Keyframes {
public:
    struct Frame {
        float time;
        float progress;
    };

    Keyframes(std::initializer_list<Frame> frames) : mFrames(frames) {
        float last = 0.f;
        for (auto frame : mFrames) {
            if (!(frame.time > last && frame.time < 1.f && std::isfinite(frame.progress))) {
                throw AException("Keyframe times must increase strictly between 0 and 1, with finite progress");
            }
            last = frame.time;
        }
    }

    float operator()(float time) const noexcept {
        Frame previous { 0.f, 0.f };
        for (auto frame : mFrames) {
            if (time <= frame.time) {
                return std::lerp(previous.progress, frame.progress, (time - previous.time) / (frame.time - previous.time));
            }
            previous = frame;
        }
        return std::lerp(previous.progress, 1.f, (time - previous.time) / (1.f - previous.time));
    }

private:
    std::vector<Frame> mFrames;
};

/** A unit-mass spring. A damping ratio of 1 is critical, smaller values allow overshoot. */
struct Spring {
    float stiffness = 400.f;
    float dampingRatio = 1.f;
    float visibilityThreshold = 0.01f;
};

namespace detail {
struct SpringSample {
    double displacement;
    double velocity;
};

// Exact homogeneous solution. Sample from the last target change, independent of the frame interval.
inline SpringSample sampleSpring(Spring spring, double x, double velocity, double seconds) {
    const double omega = std::sqrt(double(spring.stiffness));
    const double decay = omega * spring.dampingRatio;
    const double discriminant = decay * decay - spring.stiffness;
    double c;
    double s;
    if (spring.dampingRatio > 1.f) {
        const double d = std::sqrt(discriminant);
        const double slow = std::exp(-spring.stiffness * seconds / (decay + d));
        const double fast = std::exp(-(decay + d) * seconds);
        c = (slow + fast) * 0.5;
        s = (slow - fast) / (2 * d);
    } else {
        const double envelope = std::exp(-decay * seconds);
        const double d = spring.dampingRatio == 1.f ? 0. : std::sqrt(-discriminant);
        c = envelope * std::cos(d * seconds);
        s = envelope * (d == 0. ? seconds : std::sin(d * seconds) / d);
    }
    return { x * c + (velocity + decay * x) * s, velocity * c - (spring.stiffness * x + decay * velocity) * s };
}
}   // namespace detail
}   // namespace aui
