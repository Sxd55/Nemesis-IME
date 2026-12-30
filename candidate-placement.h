#pragma once
#include <windows.h>
#include <cmath>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

enum class OccluderSidePref : int {
    None = 0,
    Left = 1,
    Right = 2,
    Above = 3,
    Below = 4
};

namespace placement_detail {

inline int ClampInt(int value, int low, int high) {
    return (std::max)(low, (std::min)(value, high));
}

inline int64_t RectIntersectionArea(const RECT& a, const RECT& b) {
    const int64_t iw = (int64_t)(std::min)(a.right, b.right) - (int64_t)(std::max)(a.left, b.left);
    const int64_t ih = (int64_t)(std::min)(a.bottom, b.bottom) - (int64_t)(std::max)(a.top, b.top);
    return (iw > 0 && ih > 0) ? (iw * ih) : 0;
}

struct PlacementMetrics {
    int gap = 0;
    int px = 0;
    int py = 0;
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    int minX = 0;
    int maxX = 0;
    int minY = 0;
    int maxY = 0;
    int belowMin = 0;
    int aboveMax = 0;
    int belowAnchor = 0;
    int aboveAnchor = 0;
    POINT base = {0, 0};
};

inline PlacementMetrics ComputeBasePlacement(const RECT& caret, const RECT& work, int width, int height,
                                             int offsetX, int offsetY, float scale,
                                             const RECT* visibleBounds) {
    PlacementMetrics m;
    m.gap = (int)std::ceil(4 * scale);
    m.px = (int)std::ceil(offsetX * scale);
    m.py = (int)std::ceil(offsetY * scale);
    m.left = ClampInt(visibleBounds ? visibleBounds->left : m.px, 0, width);
    m.top = ClampInt(visibleBounds ? visibleBounds->top : m.py, 0, height);
    m.right = ClampInt(visibleBounds ? visibleBounds->right : width - m.px, m.left, width);
    m.bottom = ClampInt(visibleBounds ? visibleBounds->bottom : height - m.py, m.top, height);

    m.minX = work.left - m.left;
    m.maxX = work.right - m.right;
    m.minY = work.top - m.top;
    m.maxY = work.bottom - m.bottom;
    const int x = m.minX <= m.maxX ? ClampInt(caret.left - m.px, m.minX, m.maxX) : m.minX;
    m.belowMin = (std::max)(m.minY, (int)caret.bottom + m.gap - m.top);
    m.aboveMax = (std::min)(m.maxY, (int)caret.top - m.gap - m.bottom);
    m.belowAnchor = caret.bottom + m.gap - m.py;
    m.aboveAnchor = caret.top - m.gap - height + m.py;
    int y;
    if (m.belowMin <= m.maxY) {
        y = ClampInt(m.belowAnchor, m.belowMin, m.maxY);
    } else if (m.minY <= m.aboveMax) {
        y = ClampInt(m.aboveAnchor, m.minY, m.aboveMax);
    } else if (m.minY <= m.maxY) {
        // Neither side can avoid the whole caret line. Keep the body on-screen
        // and prefer the side with more room; do not shrink its visual material.
        const int roomBelow = work.bottom - caret.bottom;
        const int roomAbove = caret.top - work.top;
        y = ClampInt(roomBelow >= roomAbove ? m.belowAnchor : m.aboveAnchor, m.minY, m.maxY);
    } else {
        y = m.minY; // The visible body itself is too tall; show its beginning.
    }
    m.base = {x, y};
    return m;
}

inline std::vector<RECT> FilterActiveOccluders(const RECT& work, const RECT* occluders, size_t occluderCount) {
    std::vector<RECT> activeOcc;
    if (!occluders || occluderCount == 0) return activeOcc;
    const int64_t workW = (std::max)(static_cast<int64_t>(0), static_cast<int64_t>(work.right) - work.left);
    const int64_t workH = (std::max)(static_cast<int64_t>(0), static_cast<int64_t>(work.bottom) - work.top);
    const int64_t workArea = workW * workH;
    activeOcc.reserve(occluderCount);
    for (size_t i = 0; i < occluderCount; ++i) {
        const RECT& r = occluders[i];
        if (r.right <= r.left || r.bottom <= r.top) continue;
        // 忽略几乎铺满整个工作区的全屏浮层，避免候选框被无意义地推到角落
        if (workArea > 0 && RectIntersectionArea(r, work) * 10 >= workArea * 9) continue;
        activeOcc.push_back(r);
    }
    return activeOcc;
}

} // namespace placement_detail

// All anchors are physical screen pixels; only DOM dimensions and padding use CSS pixels.
// visibleBounds, when supplied, is the union of visible DOM bodies in physical
// window-local pixels. Transparent shadow/safe-area pixels may extend off-screen.
// occluders, when supplied, are screen-space rectangles of unbeatable higher-band
// windows (e.g. Shell flyouts / UIAccess Always-on-Top windows) that sit above our
// topmost band and should be avoided whenever a non-occluded slot exists in work.
inline POINT PlaceCandidateWindow(const RECT& caret, const RECT& work, int width, int height,
                                  int offsetX, int offsetY, float scale,
                                  const RECT* visibleBounds = nullptr,
                                  const RECT* occluders = nullptr,
                                  size_t occluderCount = 0,
                                  OccluderSidePref preferredSide = OccluderSidePref::None,
                                  OccluderSidePref* outChosenSide = nullptr) {
    using namespace placement_detail;
    if (outChosenSide) *outChosenSide = OccluderSidePref::None;

    const PlacementMetrics m = ComputeBasePlacement(caret, work, width, height, offsetX, offsetY, scale, visibleBounds);
    const POINT base = m.base;
    if (!occluders || occluderCount == 0 || m.right <= m.left || m.bottom <= m.top) {
        return base;
    }

    const std::vector<RECT> activeOcc = FilterActiveOccluders(work, occluders, occluderCount);
    if (activeOcc.empty()) return base;

    const auto bodyRectAt = [&](POINT p) -> RECT {
        return {p.x + m.left, p.y + m.top, p.x + m.right, p.y + m.bottom};
    };
    const auto overlapAreaAt = [&](POINT p) -> int64_t {
        const RECT body = bodyRectAt(p);
        int64_t total = 0;
        for (const RECT& occ : activeOcc) total += RectIntersectionArea(body, occ);
        return total;
    };

    const int64_t baseOverlap = overlapAreaAt(base);
    if (baseOverlap == 0) return base;

    const RECT caretBand = {
        caret.left,
        caret.top,
        caret.right > caret.left ? caret.right : caret.left + 1,
        caret.bottom > caret.top ? caret.bottom : caret.top + 1
    };
    const auto clampPoint = [&](int cx, int cy) -> POINT {
        return {
            m.minX <= m.maxX ? ClampInt(cx, m.minX, m.maxX) : m.minX,
            m.minY <= m.maxY ? ClampInt(cy, m.minY, m.maxY) : m.minY
        };
    };

    struct CandidateSlot {
        POINT pt;
        OccluderSidePref side;
    };
    std::vector<CandidateSlot> candidates;
    candidates.reserve(4 + activeOcc.size() * 10);
    candidates.push_back({base, OccluderSidePref::None});
    if (m.minY <= m.aboveMax) {
        candidates.push_back({clampPoint(base.x, ClampInt(m.aboveAnchor, m.minY, m.aboveMax)), OccluderSidePref::Above});
    }
    if (m.belowMin <= m.maxY) {
        candidates.push_back({clampPoint(base.x, ClampInt(m.belowAnchor, m.belowMin, m.maxY)), OccluderSidePref::Below});
    }

    const RECT baseBody = bodyRectAt(base);
    for (const RECT& occ : activeOcc) {
        if (RectIntersectionArea(baseBody, occ) == 0) continue;
        const int yAbove = occ.top - m.gap - m.bottom;
        const int yBelow = occ.bottom + m.gap - m.top;
        const int xLeft = occ.left - m.gap - m.right;
        const int xRight = occ.right + m.gap - m.left;
        const int yBottomAlign = (std::min)(work.bottom, occ.bottom) - m.bottom;
        candidates.push_back({clampPoint(base.x, yBelow), OccluderSidePref::Below});
        candidates.push_back({clampPoint(base.x, yAbove), OccluderSidePref::Above});
        candidates.push_back({clampPoint(xRight, base.y), OccluderSidePref::Right});
        candidates.push_back({clampPoint(xLeft, base.y), OccluderSidePref::Left});
        candidates.push_back({clampPoint(xRight, yBottomAlign), OccluderSidePref::Right});
        candidates.push_back({clampPoint(xLeft, yBottomAlign), OccluderSidePref::Left});
        candidates.push_back({clampPoint(xRight, yBelow), OccluderSidePref::Right});
        candidates.push_back({clampPoint(xLeft, yBelow), OccluderSidePref::Left});
        candidates.push_back({clampPoint(xRight, yAbove), OccluderSidePref::Right});
        candidates.push_back({clampPoint(xLeft, yAbove), OccluderSidePref::Left});
    }

    const int64_t largeVertJump = static_cast<int64_t>(std::ceil(240.0f * (scale > 0.5f ? scale : 1.0f)));
    const int64_t vertJumpPenalty = static_cast<int64_t>(std::ceil(600.0f * (scale > 0.5f ? scale : 1.0f)));
    const int64_t stickyBonus = static_cast<int64_t>(std::ceil(240.0f * (scale > 0.5f ? scale : 1.0f)));

    const auto scoreDist = [&](const CandidateSlot& slot, int64_t ov, int64_t caretOv) -> int64_t {
        const int64_t dx = std::llabs((int64_t)slot.pt.x - base.x);
        const int64_t dy = std::llabs((int64_t)slot.pt.y - base.y);
        int64_t cost = dx + dy;
        // 大面板场景下，优先贴同侧外缘，避免无必要地弹射到屏顶
        if (dy > largeVertJump && (slot.side == OccluderSidePref::Above || slot.side == OccluderSidePref::Below)) {
            cost += vertJumpPenalty;
        }
        // 边粘滞：在同样零遮挡/零盖字时优先维持上次选定方向，防止打字过程中左右/上下横跳
        if (preferredSide != OccluderSidePref::None && slot.side == preferredSide && ov == 0 && caretOv == 0) {
            cost = cost > stickyBonus ? (cost - stickyBonus) : 0;
        }
        return cost;
    };

    POINT best = base;
    OccluderSidePref bestSide = OccluderSidePref::None;
    int64_t bestOverlap = baseOverlap;
    int64_t bestCaretOverlap = RectIntersectionArea(baseBody, caretBand);
    int64_t bestCost = scoreDist(candidates[0], bestOverlap, bestCaretOverlap);

    for (size_t i = 1; i < candidates.size(); ++i) {
        const CandidateSlot& slot = candidates[i];
        const int64_t ov = overlapAreaAt(slot.pt);
        const int64_t caretOv = RectIntersectionArea(bodyRectAt(slot.pt), caretBand);
        const int64_t cost = scoreDist(slot, ov, caretOv);
        if (ov < bestOverlap ||
            (ov == bestOverlap && caretOv < bestCaretOverlap) ||
            (ov == bestOverlap && caretOv == bestCaretOverlap && cost < bestCost)) {
            best = slot.pt;
            bestSide = slot.side;
            bestOverlap = ov;
            bestCaretOverlap = caretOv;
            bestCost = cost;
        }
    }
    if (outChosenSide) *outChosenSide = bestSide;
    return best;
}

// 判定在存在高 ZBID 面板遮挡时是否应临时切为紧凑竖排贴侧避让：
// 当横排与高 ZBID 面板重叠且左右均放不下横排（被迫弹飞到屏顶 |y - base.y| > 240*scale 或仍有残余重叠），
// 但左或右侧存在 >= 260*scale 的可用空隙时返回 true。
inline bool ShouldUseNarrowVerticalForOccluders(const RECT& caret, const RECT& work,
                                                 int horizWidth, int horizHeight,
                                                 int offsetX, int offsetY, float scale,
                                                 const RECT* horizVisibleBounds,
                                                 const RECT* occluders, size_t occluderCount,
                                                 bool currentlyNarrowVertical = false) {
    using namespace placement_detail;
    if (!occluders || occluderCount == 0 || horizWidth <= 0 || horizHeight <= 0) return false;
    const float safeScale = scale >= 0.5f ? scale : 1.0f;
    const std::vector<RECT> activeOcc = FilterActiveOccluders(work, occluders, occluderCount);
    if (activeOcc.empty()) return false;

    const PlacementMetrics m = ComputeBasePlacement(caret, work, horizWidth, horizHeight,
                                                    offsetX, offsetY, safeScale, horizVisibleBounds);
    if (m.right <= m.left || m.bottom <= m.top) return false;
    const RECT baseBody = {m.base.x + m.left, m.base.y + m.top, m.base.x + m.right, m.base.y + m.bottom};

    bool overlapsBase = false;
    LONG unionLeft = work.right;
    LONG unionRight = work.left;
    for (const RECT& occ : activeOcc) {
        if (RectIntersectionArea(baseBody, occ) > 0) {
            overlapsBase = true;
            unionLeft = (std::min)(unionLeft, occ.left);
            unionRight = (std::max)(unionRight, occ.right);
        }
    }
    if (!overlapsBase) return false;

    const int minSideGap = (int)std::ceil(260.0f * safeScale);
    const int leftGap = (int)(unionLeft - work.left) - m.gap;
    const int rightGap = (int)(work.right - unionRight) - m.gap;
    const bool hasNarrowSideRoom = (leftGap >= minSideGap) || (rightGap >= minSideGap);
    if (!hasNarrowSideRoom) return false;

    // 已经进入窄缝竖排态后保持粘滞，直到高 ZBID 遮挡解除或隐藏，避免打字中横竖来回跳变
    if (currentlyNarrowVertical) return true;

    const int bodyW = m.right - m.left;
    const bool horizFitsSide = (leftGap >= bodyW) || (rightGap >= bodyW);
    if (horizFitsSide) return false;

    const POINT avoided = PlaceCandidateWindow(caret, work, horizWidth, horizHeight,
                                               offsetX, offsetY, safeScale,
                                               horizVisibleBounds,
                                               activeOcc.data(), activeOcc.size());
    const RECT avoidedBody = {avoided.x + m.left, avoided.y + m.top, avoided.x + m.right, avoided.y + m.bottom};
    int64_t avoidedOverlap = 0;
    for (const RECT& occ : activeOcc) avoidedOverlap += RectIntersectionArea(avoidedBody, occ);

    const int64_t vertThreshold = static_cast<int64_t>(std::ceil(240.0f * safeScale));
    const int64_t dy = std::llabs((int64_t)avoided.y - m.base.y);
    return (dy > vertThreshold) || (avoidedOverlap > 0);
}
