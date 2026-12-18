#pragma once

// Decides when a restored plugin or standalone window should be moved or
// shrunk so its title bar sits on a connected display. Pure C++17: no JUCE
// types, so the unit tests can link it without the GUI modules.

namespace chordsmith {

struct ScreenRect
{
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    constexpr int right() const noexcept { return x + w; }
    constexpr int bottom() const noexcept { return y + h; }
    constexpr bool isEmpty() const noexcept { return w <= 0 || h <= 0; }

    constexpr bool operator== (ScreenRect other) const noexcept
    {
        return x == other.x && y == other.y && w == other.w && h == other.h;
    }
};

struct WorkArea
{
    ScreenRect bounds;
    bool primary = false;
};

// frame / titleBar / editorBounds share one y-down coordinate space.
// titleBar is the draggable strip (usually the OS title bar).
// editorBounds is the plugin UI, used to ignore a host's main window when the
// plugin view is only docked inside it.
struct PlacementInput
{
    ScreenRect frame;
    ScreenRect titleBar;
    ScreenRect editorBounds;
    int editorMinWidth = 0;
    int editorMinHeight = 0;
    int grabWidth = 80;
    int grabHeight = 12;
    float aspect = 0.f;
};

struct PlacementPlan
{
    bool moveFrame = false;
    bool titleReachable = false;
    ScreenRect frame {};
    bool resizeEditor = false;
    int editorWidth = 0;
    int editorHeight = 0;
    int editorMinWidth = 0;
    int editorMinHeight = 0;
};

struct ContentSize
{
    int width = 0;
    int height = 0;
    int minWidth = 0;
    int minHeight = 0;
};

PlacementPlan planWindowPlacement (const PlacementInput& input, const WorkArea* areas, int count);

// Fits a default editor size to the largest connected work area so the first
// window is not bigger than every attached monitor. Chrome is the frame
// outside the editor (title bar, borders). An empty display list keeps the
// requested size.
ContentSize fitContentToWorkAreas (int desiredWidth, int desiredHeight,
                                   int minWidth, int minHeight,
                                   int maxWidth, int maxHeight,
                                   const WorkArea* areas, int count,
                                   int chromeWidth, int chromeHeight);

bool nearlyEqual (ScreenRect a, ScreenRect b, int tolerance) noexcept;

} // namespace chordsmith
