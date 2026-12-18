#include "WindowRecovery.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace chordsmith {
namespace {

ScreenRect fromJuceRect (juce::Rectangle<int> r) noexcept
{
    return { r.getX(), r.getY(), r.getWidth(), r.getHeight() };
}

#if JUCE_WINDOWS

// Reject a native move when the JUCE screen position and the OS window rect
// disagree by more than this. A real title-bar inset is a few dozen pixels;
// anything larger means the coordinate spaces did not line up and guessing
// would throw the window somewhere worse.
constexpr int kMaxCoordinateBias = 64;

double scaleAt (juce::Point<int> logicalPoint) noexcept
{
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    if (const auto* display = displays.getDisplayForPoint (logicalPoint.toFloat(), false))
        if (display->scale > 0.0)
            return display->scale;
    return 1.0;
}

struct RootWindow
{
    HWND root = nullptr;
    HWND view = nullptr;
    RECT bounds {};
};

RootWindow rootWindowFor (juce::Component& editor)
{
    RootWindow window;
    auto* peer = editor.getPeer();
    if (peer == nullptr)
        return window;

    window.view = static_cast<HWND> (peer->getNativeHandle());
    if (window.view == nullptr || ! IsWindow (window.view))
        return window;

    window.root = GetAncestor (window.view, GA_ROOT);
    if (window.root == nullptr)
        window.root = window.view;
    if (! IsWindow (window.root) || ! GetWindowRect (window.root, &window.bounds))
        window.root = nullptr;
    return window;
}

NativeWindowSnapshot readWindowsWindow (juce::Component& editor)
{
    NativeWindowSnapshot snap;
    const auto window = rootWindowFor (editor);
    if (window.root == nullptr)
        return snap;

    if (IsIconic (window.root))
    {
        snap.valid = true;
        snap.leaveAlone = true;
        return snap;
    }

    snap.maximized = IsZoomed (window.root) != FALSE;

    auto* peer = editor.getPeer();
    const auto anchor = peer->getComponent().getScreenBounds();
    const double scale = std::max (0.01, scaleAt (anchor.getCentre()));

    RECT viewRect {};
    if (! GetWindowRect (window.view, &viewRect))
        return snap;

    const int left = juce::roundToInt (static_cast<double> (viewRect.left - window.bounds.left) / scale);
    const int top = juce::roundToInt (static_cast<double> (viewRect.top - window.bounds.top) / scale);
    snap.frame.w = juce::roundToInt (static_cast<double> (window.bounds.right - window.bounds.left) / scale);
    snap.frame.h = juce::roundToInt (static_cast<double> (window.bounds.bottom - window.bounds.top) / scale);
    snap.frame.x = anchor.getX() - left;
    snap.frame.y = anchor.getY() - top;
    if (snap.frame.w <= 0 || snap.frame.h <= 0)
        return snap;

    POINT clientOrigin { 0, 0 };
    const int titlePhysical = ClientToScreen (window.root, &clientOrigin) ? clientOrigin.y - window.bounds.top : 0;
    int title = juce::roundToInt (static_cast<double> (titlePhysical) / scale);
    if (title < 8)
        title = std::min (snap.frame.h, 28);
    title = std::max (1, std::min (title, snap.frame.h));
    snap.titleBar = { snap.frame.x, snap.frame.y, snap.frame.w, title };
    snap.valid = true;
    return snap;
}

void applyWindowsFrame (juce::Component& editor, const NativeWindowSnapshot& current, ScreenRect target)
{
    const auto window = rootWindowFor (editor);
    if (window.root == nullptr)
        return;

    const auto physical = juce::Rectangle<int> (static_cast<int> (window.bounds.left),
                                                static_cast<int> (window.bounds.top),
                                                static_cast<int> (window.bounds.right - window.bounds.left),
                                                static_cast<int> (window.bounds.bottom - window.bounds.top));
    const auto reported = juce::Desktop::getInstance().getDisplays().physicalToLogical (physical);
    const int biasX = current.frame.x - reported.getX();
    const int biasY = current.frame.y - reported.getY();
    const int biasW = current.frame.w - reported.getWidth();
    const int biasH = current.frame.h - reported.getHeight();
    if (std::abs (biasX) > kMaxCoordinateBias || std::abs (biasY) > kMaxCoordinateBias
        || std::abs (biasW) > kMaxCoordinateBias || std::abs (biasH) > kMaxCoordinateBias)
        return;

    // A maximized window ignores moves until it is restored. Only unreachable
    // maximized windows get here; a reachable one is left maximized.
    if (IsZoomed (window.root))
        ShowWindow (window.root, SW_RESTORE);

    const auto desired = juce::Rectangle<int> (target.x - biasX,
                                               target.y - biasY,
                                               std::max (1, target.w - biasW),
                                               std::max (1, target.h - biasH));
    const auto placed = juce::Desktop::getInstance().getDisplays().logicalToPhysical (desired);
    SetWindowPos (window.root, nullptr,
                  placed.getX(), placed.getY(),
                  std::max (1, placed.getWidth()),
                  std::max (1, placed.getHeight()),
                  SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

#elif ! JUCE_MAC

juce::Rectangle<int> toJuceRect (ScreenRect r) noexcept
{
    return { r.x, r.y, r.w, r.h };
}

juce::BorderSize<int> frameBorder (juce::ComponentPeer& peer)
{
    if (const auto border = peer.getFrameSizeIfPresent())
        return *border;
    return {};
}

NativeWindowSnapshot readDesktopWindow (juce::Component& editor)
{
    NativeWindowSnapshot snap;
    auto* top = editor.getTopLevelComponent();
    if (top == nullptr || ! top->isOnDesktop())
        return snap;

    auto* peer = top->getPeer();
    if (peer == nullptr)
        return snap;

    if (peer->isMinimised() || peer->isFullScreen())
    {
        snap.valid = true;
        snap.leaveAlone = true;
        return snap;
    }

    const auto border = frameBorder (*peer);
    const auto outer = border.addedTo (top->getScreenBounds());
    snap.frame = fromJuceRect (outer);
    if (snap.frame.isEmpty())
        return snap;

    int title = border.getTop();
    if (title < 8)
        title = std::min (snap.frame.h, 28);
    title = std::max (1, std::min (title, snap.frame.h));
    snap.titleBar = { snap.frame.x, snap.frame.y, snap.frame.w, title };
    snap.valid = true;
    return snap;
}

void applyDesktopFrame (juce::Component& editor, const NativeWindowSnapshot&, ScreenRect target)
{
    auto* top = editor.getTopLevelComponent();
    if (top == nullptr || top->getPeer() == nullptr)
        return;

    const auto border = frameBorder (*top->getPeer());
    auto inner = border.subtractedFrom (toJuceRect (target));
    if (inner.getWidth() < 1)
        inner.setWidth (1);
    if (inner.getHeight() < 1)
        inner.setHeight (1);
    top->setBounds (inner);
}

#endif

} // namespace

int collectDisplayWorkAreas (WorkArea* dest, int capacity)
{
    if (dest == nullptr || capacity <= 0)
        return 0;

    auto* manager = juce::MessageManager::getInstanceWithoutCreating();
    if (manager == nullptr || ! manager->isThisTheMessageThread())
        return 0;

    // getDisplays() asserts that the message manager is locked. The message
    // thread already holds it inside a callback; take it only when a caller
    // such as the screenshot tool constructs the editor outside one.
    std::unique_ptr<juce::MessageManagerLock> lock;
    if (! manager->currentThreadHasLockedMessageManager())
    {
        lock = std::make_unique<juce::MessageManagerLock>();
        if (! lock->lockWasGained())
            return 0;
    }

    const auto& displays = juce::Desktop::getInstance().getDisplays();
    int count = 0;
    for (const auto& display : displays.displays)
    {
        if (count >= capacity)
            break;

        const auto bounds = display.userBounds.toNearestInt();
        if (bounds.isEmpty())
            continue;

        dest[count++] = WorkArea { { bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight() },
                                   display.isMain };
    }
    return count;
}

void recoverUsing (juce::Component& editor,
                   EditorLimits limits,
                   float aspectRatio,
                   const EditorResizer& resizeEditor,
                   const std::function<NativeWindowSnapshot (juce::Component&)>& readSnapshot,
                   const std::function<void (juce::Component&, const NativeWindowSnapshot&, ScreenRect)>& applyFrame)
{
    static bool inRecovery = false;
    if (inRecovery || ! editor.isShowing() || readSnapshot == nullptr || applyFrame == nullptr)
        return;

    inRecovery = true;
    struct Reset { ~Reset() { inRecovery = false; } } reset;

    const auto before = readSnapshot (editor);
    if (! before.valid || before.leaveAlone)
        return;

    WorkArea areas[16];
    const int count = collectDisplayWorkAreas (areas, static_cast<int> (sizeof (areas) / sizeof (areas[0])));

    PlacementInput input;
    input.frame = before.frame;
    input.titleBar = before.titleBar;
    input.editorBounds = fromJuceRect (editor.getScreenBounds());
    input.editorMinWidth = limits.minWidth;
    input.editorMinHeight = limits.minHeight;
    input.aspect = aspectRatio;

    auto plan = planWindowPlacement (input, areas, count);
    // A maximized window the user can already grab should stay maximized.
    // One whose title bar is off every current display is still brought back.
    if (before.maximized && plan.titleReachable)
        return;

    if (plan.resizeEditor && resizeEditor != nullptr)
        resizeEditor (plan.editorWidth, plan.editorHeight, plan.editorMinWidth, plan.editorMinHeight);

    if (! plan.moveFrame)
        return;

    const auto after = readSnapshot (editor);
    if (! after.valid || after.leaveAlone)
        return;
    if (nearlyEqual (after.frame, plan.frame, 2))
        return;

    applyFrame (editor, after, plan.frame);
}

#if ! JUCE_MAC

void recoverTopLevelWindow (juce::Component& editor,
                            EditorLimits limits,
                            float aspectRatio,
                            const EditorResizer& resizeEditor)
{
 #if JUCE_WINDOWS
    recoverUsing (editor, limits, aspectRatio, resizeEditor, readWindowsWindow, applyWindowsFrame);
 #else
    recoverUsing (editor, limits, aspectRatio, resizeEditor, readDesktopWindow, applyDesktopFrame);
 #endif
}

#endif

} // namespace chordsmith
