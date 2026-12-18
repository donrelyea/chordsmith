#include "Ui/WindowPlacement.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace chordsmith {
namespace {

constexpr int kHostSlackPx = 480;
constexpr int kContainSlopPx = 16;
constexpr int kWrapperChromeMaxW = 200;
constexpr int kWrapperChromeMaxH = 240;
constexpr int kApplyTolerancePx = 2;

ScreenRect intersectionOf (ScreenRect a, ScreenRect b) noexcept
{
    const int x1 = std::max (a.x, b.x);
    const int y1 = std::max (a.y, b.y);
    const int x2 = std::min (a.right(), b.right());
    const int y2 = std::min (a.bottom(), b.bottom());
    if (x2 <= x1 || y2 <= y1)
        return {};
    return { x1, y1, x2 - x1, y2 - y1 };
}

bool containsWithSlop (ScreenRect outer, ScreenRect inner, int slop) noexcept
{
    return inner.x >= outer.x - slop
        && inner.y >= outer.y - slop
        && inner.right() <= outer.right() + slop
        && inner.bottom() <= outer.bottom() + slop;
}

long long areaOf (ScreenRect r) noexcept
{
    if (r.isEmpty())
        return 0;
    return static_cast<long long> (r.w) * static_cast<long long> (r.h);
}

long long distanceSquared (int px, int py, ScreenRect r) noexcept
{
    long long dx = 0;
    if (px < r.x)
        dx = static_cast<long long> (r.x) - px;
    else if (px > r.right())
        dx = static_cast<long long> (px) - r.right();

    long long dy = 0;
    if (py < r.y)
        dy = static_cast<long long> (r.y) - py;
    else if (py > r.bottom())
        dy = static_cast<long long> (py) - r.bottom();

    return dx * dx + dy * dy;
}

bool comfortableOn (ScreenRect title, ScreenRect work, int grabWidth, int grabHeight) noexcept
{
    if (title.isEmpty() || work.isEmpty())
        return false;

    const int needW = std::max (1, std::min (grabWidth, title.w));
    const int needH = std::max (1, std::min (grabHeight, title.h));
    const auto overlap = intersectionOf (title, work);
    return overlap.w >= needW && overlap.h >= needH;
}

int bestComfortableDisplay (ScreenRect title, const WorkArea* areas, int count, int grabWidth, int grabHeight) noexcept
{
    int best = -1;
    long long bestArea = -1;
    bool bestPrimary = false;

    for (int i = 0; i < count; ++i)
    {
        if (! comfortableOn (title, areas[i].bounds, grabWidth, grabHeight))
            continue;

        const long long overlap = areaOf (intersectionOf (title, areas[i].bounds));
        const bool better = best < 0
                         || overlap > bestArea
                         || (overlap == bestArea && areas[i].primary && ! bestPrimary);
        if (! better)
            continue;

        best = i;
        bestArea = overlap;
        bestPrimary = areas[i].primary;
    }

    return best;
}

int nearestDisplay (ScreenRect frame, const WorkArea* areas, int count) noexcept
{
    int best = -1;
    long long bestOverlap = -1;
    long long bestDistance = 0;
    bool bestPrimary = false;
    const int cx = frame.x + frame.w / 2;
    const int cy = frame.y + frame.h / 2;

    for (int i = 0; i < count; ++i)
    {
        const long long overlap = areaOf (intersectionOf (frame, areas[i].bounds));
        const long long distance = distanceSquared (cx, cy, areas[i].bounds);
        bool better = false;

        if (best < 0)
            better = true;
        else if (overlap > bestOverlap)
            better = true;
        else if (overlap == bestOverlap && overlap == 0 && distance < bestDistance)
            better = true;
        else if (overlap == bestOverlap && overlap == 0 && distance == bestDistance && areas[i].primary && ! bestPrimary)
            better = true;
        else if (overlap == bestOverlap && overlap > 0 && areas[i].primary && ! bestPrimary)
            better = true;

        if (! better)
            continue;

        best = i;
        bestOverlap = overlap;
        bestDistance = distance;
        bestPrimary = areas[i].primary;
    }

    return best;
}

bool intersectsAny (ScreenRect frame, const WorkArea* areas, int count) noexcept
{
    for (int i = 0; i < count; ++i)
        if (! intersectionOf (frame, areas[i].bounds).isEmpty())
            return true;
    return false;
}

void subtractRect (ScreenRect source, ScreenRect cutter, std::vector<ScreenRect>& out)
{
    const auto cut = intersectionOf (source, cutter);
    if (cut.isEmpty())
    {
        out.push_back (source);
        return;
    }

    if (cut.y > source.y)
        out.push_back ({ source.x, source.y, source.w, cut.y - source.y });
    if (cut.bottom() < source.bottom())
        out.push_back ({ source.x, cut.bottom(), source.w, source.bottom() - cut.bottom() });
    if (cut.x > source.x)
        out.push_back ({ source.x, cut.y, cut.x - source.x, cut.h });
    if (cut.right() < source.right())
        out.push_back ({ cut.right(), cut.y, source.right() - cut.right(), cut.h });
}

ScreenRect insetForCover (ScreenRect frame) noexcept
{
    constexpr int slop = 2;
    if (frame.w <= slop * 2 || frame.h <= slop * 2)
        return frame;
    return { frame.x + slop, frame.y + slop, frame.w - slop * 2, frame.h - slop * 2 };
}

bool containedInUnion (ScreenRect frame, const WorkArea* areas, int count)
{
    if (frame.isEmpty())
        return true;

    std::vector<ScreenRect> rest;
    rest.push_back (frame);

    for (int i = 0; i < count && ! rest.empty(); ++i)
    {
        std::vector<ScreenRect> next;
        next.reserve (rest.size() * 2);
        for (const auto& piece : rest)
            subtractRect (piece, areas[i].bounds, next);
        rest.swap (next);
    }

    for (const auto& piece : rest)
        if (areaOf (piece) > 0)
            return false;
    return true;
}

int fitDimension (int current, int work, int minimum) noexcept
{
    if (current <= 0 || work <= 0)
        return std::max (current, 0);

    int fitted = std::min (current, work);
    if (minimum > 0)
        fitted = std::max (fitted, std::min (minimum, work));
    fitted = std::min (fitted, current);
    return std::max (1, fitted);
}

void fitAspect (int& width, int& height, int currentW, int currentH, int workW, int workH, float aspect) noexcept
{
    if (aspect <= 0.01f || currentW <= 0 || currentH <= 0 || workW <= 0 || workH <= 0)
    {
        width = std::max (1, std::min (currentW, workW));
        height = std::max (1, std::min (currentH, workH));
        return;
    }

    double w = currentW;
    double h = currentH;
    if (w / h > static_cast<double> (aspect))
        w = h * static_cast<double> (aspect);
    else
        h = w / static_cast<double> (aspect);

    auto clampTo = [&] (double maxW, double maxH)
    {
        if (w > maxW)
        {
            w = maxW;
            h = w / static_cast<double> (aspect);
        }
        if (h > maxH)
        {
            h = maxH;
            w = h * static_cast<double> (aspect);
        }
    };

    clampTo (workW, workH);
    clampTo (currentW, currentH);
    clampTo (workW, workH);

    width = std::max (1, static_cast<int> (std::lround (w)));
    height = std::max (1, static_cast<int> (std::lround (h)));
    width = std::min (width, std::min (currentW, workW));
    height = std::min (height, std::min (currentH, workH));
    width = std::max (1, width);
    height = std::max (1, height);
}

ScreenRect fitInside (ScreenRect frame, ScreenRect work, int minWidth, int minHeight, float aspect, bool center) noexcept
{
    int width = frame.w;
    int height = frame.h;
    if (aspect > 0.01f)
        fitAspect (width, height, frame.w, frame.h, work.w, work.h, aspect);
    else
    {
        width = fitDimension (frame.w, work.w, minWidth);
        height = fitDimension (frame.h, work.h, minHeight);
    }

    int x = 0;
    int y = 0;
    if (center)
    {
        x = work.x + (work.w - width) / 2;
        y = work.y + (work.h - height) / 2;
    }
    else
    {
        x = frame.x;
        y = frame.y;
        if (x < work.x)
            x = work.x;
        if (y < work.y)
            y = work.y;
        if (x + width > work.right())
            x = work.right() - width;
        if (y + height > work.bottom())
            y = work.bottom() - height;
    }

    return { x, y, width, height };
}

bool manageableHostWindow (const PlacementInput& input) noexcept
{
    if (input.frame.isEmpty() || input.editorBounds.isEmpty())
        return false;
    if (! containsWithSlop (input.frame, input.editorBounds, kContainSlopPx))
        return false;
    if (input.frame.w > input.editorBounds.w + kHostSlackPx)
        return false;
    if (input.frame.h > input.editorBounds.h + kHostSlackPx)
        return false;
    return true;
}

} // namespace

bool nearlyEqual (ScreenRect a, ScreenRect b, int tolerance) noexcept
{
    const int t = std::max (0, tolerance);
    return std::abs (a.x - b.x) <= t
        && std::abs (a.y - b.y) <= t
        && std::abs (a.w - b.w) <= t
        && std::abs (a.h - b.h) <= t;
}

PlacementPlan planWindowPlacement (const PlacementInput& input, const WorkArea* areas, int count)
{
    PlacementPlan plan;
    plan.frame = input.frame;
    plan.editorWidth = input.editorBounds.w;
    plan.editorHeight = input.editorBounds.h;
    plan.editorMinWidth = input.editorMinWidth;
    plan.editorMinHeight = input.editorMinHeight;

    if (areas == nullptr || count <= 0 || ! manageableHostWindow (input))
        return plan;

    const int grabW = input.grabWidth > 0 ? input.grabWidth : 80;
    const int grabH = input.grabHeight > 0 ? input.grabHeight : 12;
    const int titleDisplay = bestComfortableDisplay (input.titleBar, areas, count, grabW, grabH);
    plan.titleReachable = titleDisplay >= 0;

    const int chromeW = input.frame.w - input.editorBounds.w;
    const int chromeH = input.frame.h - input.editorBounds.h;
    const bool wrapper = chromeW >= -8 && chromeW <= kWrapperChromeMaxW
                      && chromeH >= -8 && chromeH <= kWrapperChromeMaxH;

    const int minFrameW = wrapper ? std::max (0, input.editorMinWidth) + std::max (0, chromeW) : 0;
    const int minFrameH = wrapper ? std::max (0, input.editorMinHeight) + std::max (0, chromeH) : 0;

    ScreenRect target = input.frame;
    bool adjust = false;

    if (titleDisplay >= 0)
    {
        const auto work = areas[titleDisplay].bounds;
        const bool covered = containedInUnion (insetForCover (input.frame), areas, count);
        const bool sizeFits = input.frame.w <= work.w && input.frame.h <= work.h;
        // Reachable and either fully on the work areas (including a window that
        // straddles two monitors) or small enough to sit on this display: leave
        // the position alone so a later drag is not pulled back.
        if (! covered && ! sizeFits)
        {
            target = fitInside (input.frame, work, minFrameW, minFrameH, input.aspect, false);
            adjust = ! nearlyEqual (target, input.frame, kApplyTolerancePx);
        }
    }
    else
    {
        const int dest = nearestDisplay (input.frame, areas, count);
        if (dest < 0)
            return plan;

        const bool completelyOff = ! intersectsAny (input.frame, areas, count);
        target = fitInside (input.frame, areas[dest].bounds, minFrameW, minFrameH, input.aspect, completelyOff);
        adjust = ! nearlyEqual (target, input.frame, kApplyTolerancePx);
    }

    if (! adjust)
        return plan;

    plan.moveFrame = true;
    plan.frame = target;

    if (wrapper && (target.w != input.frame.w || target.h != input.frame.h))
    {
        const int newW = target.w - chromeW;
        const int newH = target.h - chromeH;
        if (newW > 0 && newH > 0
            && (newW != input.editorBounds.w || newH != input.editorBounds.h))
        {
            plan.resizeEditor = true;
            plan.editorWidth = newW;
            plan.editorHeight = newH;
            plan.editorMinWidth = input.editorMinWidth > 0 ? std::min (input.editorMinWidth, newW) : newW;
            plan.editorMinHeight = input.editorMinHeight > 0 ? std::min (input.editorMinHeight, newH) : newH;
            plan.editorMinWidth = std::max (1, plan.editorMinWidth);
            plan.editorMinHeight = std::max (1, plan.editorMinHeight);
        }
    }

    return plan;
}

ContentSize fitContentToWorkAreas (int desiredWidth, int desiredHeight,
                                   int minWidth, int minHeight,
                                   int maxWidth, int maxHeight,
                                   const WorkArea* areas, int count,
                                   int chromeWidth, int chromeHeight)
{
    int availW = std::max (1, desiredWidth);
    int availH = std::max (1, desiredHeight);

    if (areas != nullptr && count > 0)
    {
        long long bestScore = -1;
        bool bestPrimary = false;
        int bestW = availW;
        int bestH = availH;
        const int chromeW = std::max (0, chromeWidth);
        const int chromeH = std::max (0, chromeHeight);

        for (int i = 0; i < count; ++i)
        {
            const int cw = std::max (1, areas[i].bounds.w - chromeW);
            const int ch = std::max (1, areas[i].bounds.h - chromeH);
            const long long score = static_cast<long long> (cw) * static_cast<long long> (ch);
            const bool better = bestScore < 0
                             || score > bestScore
                             || (score == bestScore && areas[i].primary && ! bestPrimary);
            if (! better)
                continue;
            bestScore = score;
            bestPrimary = areas[i].primary;
            bestW = cw;
            bestH = ch;
        }

        availW = bestW;
        availH = bestH;
    }

    int width = std::max (1, desiredWidth);
    int height = std::max (1, desiredHeight);
    if (maxWidth > 0)
        width = std::min (width, maxWidth);
    if (maxHeight > 0)
        height = std::min (height, maxHeight);
    width = std::max (1, std::min (width, availW));
    height = std::max (1, std::min (height, availH));

    const int floorW = std::max (1, minWidth > 0 ? std::min (minWidth, width) : width);
    const int floorH = std::max (1, minHeight > 0 ? std::min (minHeight, height) : height);
    return { width, height, floorW, floorH };
}

} // namespace chordsmith
