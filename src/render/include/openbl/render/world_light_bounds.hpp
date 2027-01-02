#pragma once

#include "openbl/render/dynamic_light.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <span>

namespace openbl::render {

// A flat lightmap receives dynamic light at the four luxels around each
// fragment (world.hlsl, luxels_around), including luxels OUTSIDE the face.
// Bound their reach once, per range of triangles, in world units. This is
// only used to reject lights; the full shader handles every uncertain case.
struct WorldLightBounds {
    float margin = 0;

    template<class Vertex>
    void include(const Vertex& a, const Vertex& b, const Vertex& c, float width, float height) {
        // Directional lightmaps use a different metric in the tangent frame.
        // Only the flat shader has the spherical cutoff we use below.
        if (a.bump_step != 0 || b.bump_step != 0 || c.bump_step != 0) {
            margin = std::numeric_limits<float>::infinity();
            return;
        }
        // Use the actual packed and clamped atlas coordinates, including on
        // displacement triangles. Invert the two triangle edges in luxels.
        const float u = (b.lightmap_uv[0] - a.lightmap_uv[0]) * width;
        const float v = (b.lightmap_uv[1] - a.lightmap_uv[1]) * height;
        const float s = (c.lightmap_uv[0] - a.lightmap_uv[0]) * width;
        const float t = (c.lightmap_uv[1] - a.lightmap_uv[1]) * height;
        const float det = std::abs(u * t - v * s);
        if (!(det > 1e-4f * std::max(1.f, u * u + v * v + s * s + t * t))) {
            margin = std::numeric_limits<float>::infinity();
            return;
        }
        for (int k = 0; k < 3; ++k) {
            const float x = b.position[k] - a.position[k], y = c.position[k] - a.position[k];
            // Each sample is at most one luxel away along each axis. Double
            // that span and add a unit of slack for interpolation roundoff.
            const float span = (std::abs(t * x - v * y) + std::abs(u * y - s * x)) / det;
            margin = std::isfinite(span) ? std::max(margin, 2.f * span + 1.f) : std::numeric_limits<float>::infinity();
        }
    }

    bool outside_lights(const std::array<float, 3>& lo, const std::array<float, 3>& hi,
                        std::span<const DynamicLight> lights) const {
        if (!(margin > 0) || !std::isfinite(margin)) return false;
        for (const auto& light : lights) {
            const float r = light.radius + margin;
            bool separate = false;
            for (std::size_t k = 0; k < 3; ++k) {
                separate |= light.origin[k] < lo[k] - r || light.origin[k] > hi[k] + r;
            }
            if (!separate) return false;
        }
        return true;
    }
};

} // namespace openbl::render
