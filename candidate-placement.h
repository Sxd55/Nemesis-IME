#pragma once
#include <windows.h>
#include <cmath>
#include <algorithm>
// All anchors are physical screen pixels; only DOM dimensions and padding use CSS pixels.
// visibleBounds, when supplied, is the union of visible DOM bodies in physical
// window-local pixels. Transparent shadow/safe-area pixels may extend off-screen.
inline POINT PlaceCandidateWindow(const RECT& caret, const RECT& work, int width, int height,
                                  int offsetX, int offsetY, float scale,
                                  const RECT* visibleBounds = nullptr) {
    const int gap = (int)std::ceil(4 * scale);
    const int px = (int)std::ceil(offsetX * scale), py = (int)std::ceil(offsetY * scale);
    const auto clamp = [](int value, int low, int high) {
        return (std::max)(low, (std::min)(value, high));
    };
    const int left = clamp(visibleBounds ? visibleBounds->left : px, 0, width);
    const int top = clamp(visibleBounds ? visibleBounds->top : py, 0, height);
    const int right = clamp(visibleBounds ? visibleBounds->right : width - px, left, width);
    const int bottom = clamp(visibleBounds ? visibleBounds->bottom : height - py, top, height);

    const int minX = work.left - left, maxX = work.right - right;
    const int minY = work.top - top, maxY = work.bottom - bottom;
    int x = minX <= maxX ? clamp(caret.left - px, minX, maxX) : minX;
    const int belowMin = (std::max)(minY, (int)caret.bottom + gap - top);
    const int aboveMax = (std::min)(maxY, (int)caret.top - gap - bottom);
    const int belowAnchor = caret.bottom + gap - py;
    const int aboveAnchor = caret.top - gap - height + py;
    int y;
    if (belowMin <= maxY) {
        y = clamp(belowAnchor, belowMin, maxY);
    } else if (minY <= aboveMax) {
        y = clamp(aboveAnchor, minY, aboveMax);
    } else if (minY <= maxY) {
        // Neither side can avoid the whole caret line. Keep the body on-screen
        // and prefer the side with more room; do not shrink its visual material.
        const int roomBelow = work.bottom - caret.bottom;
        const int roomAbove = caret.top - work.top;
        y = clamp(roomBelow >= roomAbove ? belowAnchor : aboveAnchor, minY, maxY);
    } else {
        y = minY; // The visible body itself is too tall; show its beginning.
    }
    return {x, y};
}
