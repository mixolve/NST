#pragma once

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace window_geometry
{
struct SnapBounds
{
    int x, y, width, height;
    int right() const { return x + width; }
    int bottom() const { return y + height; }
};
struct SnapTarget { SnapBounds bounds; bool screen = false; };
struct SnapPosition { int x, y; };

inline SnapPosition snapPosition(const SnapBounds moving,
                                 const std::vector<SnapTarget>& targets,
                                 const int threshold = 8)
{
    int dx = 0, dy = 0, bestX = threshold + 1, bestY = threshold + 1;
    const auto consider = [](int delta, int& best, int& correction)
    {
        const auto distance = std::abs(delta);
        if (distance < best) { best = distance; correction = delta; }
    };
    for (const auto& target : targets)
    {
        const auto& other = target.bounds;
        if (moving.y <= other.bottom() + threshold && moving.bottom() >= other.y - threshold)
        {
            consider(other.x - moving.x, bestX, dx);
            consider(other.right() - moving.right(), bestX, dx);
            if (!target.screen)
            {
                consider(other.x - moving.right(), bestX, dx);
                consider(other.right() - moving.x, bestX, dx);
            }
        }
        if (moving.x <= other.right() + threshold && moving.right() >= other.x - threshold)
        {
            consider(other.y - moving.y, bestY, dy);
            consider(other.bottom() - moving.bottom(), bestY, dy);
            if (!target.screen)
            {
                consider(other.y - moving.bottom(), bestY, dy);
                consider(other.bottom() - moving.y, bestY, dy);
            }
        }
    }
    return { moving.x + dx, moving.y + dy };
}
}
