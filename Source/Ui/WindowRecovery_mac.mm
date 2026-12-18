#include "WindowRecovery.h"

#import <Cocoa/Cocoa.h>

#include <algorithm>
#include <cmath>

namespace chordsmith {
namespace {

double globalScale() noexcept
{
    const double scale = static_cast<double> (juce::Desktop::getInstance().getGlobalScaleFactor());
    return scale > 0.01 ? scale : 1.0;
}

NSWindow* hostWindow (juce::Component& editor)
{
    auto* peer = editor.getPeer();
    if (peer == nullptr)
        return nil;

    auto* view = static_cast<NSView*> (peer->getNativeHandle());
    if (view == nil)
        return nil;

    return [view window];
}

NativeWindowSnapshot readMacWindow (juce::Component& editor)
{
    NativeWindowSnapshot snap;
    auto* peer = editor.getPeer();
    if (peer == nullptr)
        return snap;

    @autoreleasepool
    {
        auto* view = static_cast<NSView*> (peer->getNativeHandle());
        if (view == nil)
            return snap;

        auto* window = [view window];
        if (window == nil)
            return snap;

        if ([window isMiniaturized] || ([window styleMask] & NSWindowStyleMaskFullScreen) != 0)
        {
            snap.valid = true;
            snap.leaveAlone = true;
            return snap;
        }

        snap.maximized = [window isZoomed];

        const double scale = globalScale();
        const NSRect frame = [window frame];
        const NSRect viewScreen = [window convertRectToScreen:[view convertRect:[view bounds] toView:nil]];
        const double topOffset = static_cast<double> (NSMaxY (frame) - NSMaxY (viewScreen));
        const double leftOffset = static_cast<double> (NSMinX (viewScreen) - NSMinX (frame));
        const auto anchor = peer->getComponent().getScreenBounds();

        snap.frame.w = static_cast<int> (std::lround (static_cast<double> (NSWidth (frame)) / scale));
        snap.frame.h = static_cast<int> (std::lround (static_cast<double> (NSHeight (frame)) / scale));
        snap.frame.x = anchor.getX() - static_cast<int> (std::lround (leftOffset / scale));
        snap.frame.y = anchor.getY() - static_cast<int> (std::lround (topOffset / scale));
        if (snap.frame.w <= 0 || snap.frame.h <= 0)
            return snap;

        const NSRect content = [window contentRectForFrameRect:frame];
        int title = static_cast<int> (std::lround (static_cast<double> (NSHeight (frame) - NSHeight (content)) / scale));
        if (title < 8)
            title = std::min (snap.frame.h, 28);
        title = std::max (1, std::min (title, snap.frame.h));
        snap.titleBar = { snap.frame.x, snap.frame.y, snap.frame.w, title };
        snap.valid = true;
    }

    return snap;
}

void applyMacFrame (juce::Component& editor, const NativeWindowSnapshot& current, ScreenRect target)
{
    @autoreleasepool
    {
        auto* window = hostWindow (editor);
        if (window == nil || [window isMiniaturized])
            return;

        // zoom: toggles. Only an unreachable zoomed window reaches this, and
        // it has to leave the zoomed state before a frame change will stick.
        if ([window isZoomed])
            [window zoom:nil];

        const double scale = globalScale();
        const double dx = static_cast<double> (target.x - current.frame.x) * scale;
        const double dy = static_cast<double> (target.y - current.frame.y) * scale;
        const double dw = static_cast<double> (target.w - current.frame.w) * scale;
        const double dh = static_cast<double> (target.h - current.frame.h) * scale;

        NSRect frame = [window frame];
        frame.origin.x += static_cast<CGFloat> (dx);
        frame.size.width = std::max<CGFloat> (1.0, frame.size.width + static_cast<CGFloat> (dw));
        frame.size.height = std::max<CGFloat> (1.0, frame.size.height + static_cast<CGFloat> (dh));
        // Cocoa's origin is the bottom-left and y grows upward. A y-down move
        // of the top edge, plus a height change, both shift that origin.
        frame.origin.y -= static_cast<CGFloat> (dy + dh);

        if (dw < -0.5 || dh < -0.5)
        {
            const NSRect content = [window contentRectForFrameRect:frame];
            const NSSize minimum = [window contentMinSize];
            if (minimum.width > content.size.width || minimum.height > content.size.height)
            {
                [window setContentMinSize:NSMakeSize (std::min (minimum.width, content.size.width),
                                                      std::min (minimum.height, content.size.height))];
            }
        }

        if (std::abs (dw) < 0.5 && std::abs (dh) < 0.5)
            [window setFrameOrigin:frame.origin];
        else
            [window setFrame:frame display:YES animate:NO];
    }
}

} // namespace

void recoverTopLevelWindow (juce::Component& editor,
                            EditorLimits limits,
                            float aspectRatio,
                            const EditorResizer& resizeEditor)
{
    recoverUsing (editor, limits, aspectRatio, resizeEditor, readMacWindow, applyMacFrame);
}

} // namespace chordsmith
