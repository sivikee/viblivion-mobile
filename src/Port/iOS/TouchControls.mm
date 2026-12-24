// On-screen touch controls for iOS (IosPort.h). They drive an SDL virtual game controller, so the game sees an Xbox
// layout pad as with any other (InputSDL.cpp): a floating left stick on the left half, drag to look on the right,
// A B X Y, the shoulders and triggers, the stick clicks, View and Menu, and the d-pad. Shown only while no other game
// controller is connected; one connecting hides them and takes the virtual pad away, so it becomes the first pad.
#import <GameController/GameController.h>
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#include "Port/Mobile/SaveSync.h"
#include "Port/iOS/IosPort.h"
#include <SDL.h>
#include <SDL_syswm.h>
#include <math.h>

namespace
{
    SDL_Joystick* g_pPad;   // the virtual pad, open while the controls show
    bool g_bVisible;

    // The virtual pad's device index, or -1.
    int VirtualIndex()
    {
        for (int i = 0, n = SDL_NumJoysticks(); i < n; ++i)
            if (SDL_JoystickIsVirtual(i))
                return i;
        return -1;
    }

    void AttachPad()
    {
        if (g_pPad)
            return;
        SDL_VirtualJoystickDesc kDesc;
        SDL_zero(kDesc);
        kDesc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        kDesc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
        kDesc.naxes = SDL_CONTROLLER_AXIS_MAX;
        kDesc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
        kDesc.name = "Touch controls";
        int iIndex = SDL_JoystickAttachVirtualEx(&kDesc);
        if (iIndex >= 0)
            g_pPad = SDL_JoystickOpen(iIndex);
        if (g_pPad)   // raw axes span both signs: triggers rest at the bottom
        {
            SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
            SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
        }
    }

    void DetachPad()
    {
        if (!g_pPad)
            return;
        SDL_JoystickClose(g_pPad);
        g_pPad = nullptr;
        int iIndex = VirtualIndex();
        if (iIndex >= 0)
            SDL_JoystickDetachVirtual(iIndex);
    }

    Sint16 AxisValue(CGFloat f)
    {
        f = f < -1 ? -1 : (f > 1 ? 1 : f);
        return (Sint16)lround(f * 32767);
    }

    // A control: an SDL button, a trigger (an axis pressed all the way), or the d-pad's four directions.
    enum class Kind { Button, Trigger };
    struct Control
    {
        Kind eKind;
        int iId;              // SDL_GameControllerButton, or SDL_GameControllerAxis for a trigger
        const char* pLabel;
        bool bPill;           // drawn as a rounded rectangle (shoulders, triggers, View and Menu)
        CGRect kFrame;        // laid out in -layoutSubviews
        int iTouches;         // fingers on it
    };
}

namespace port
{
namespace ios
{
    void TouchControlsTick();
}
}

@interface VTouchOverlay : UIView
@end

@implementation VTouchOverlay
{
    Control m_akControls[19];
    int m_iControls;
    NSMapTable<UITouch*, NSNumber*>* m_pTouches;   // touch -> control index, or kStick / kLook
    UITouch* m_pStickTouch;
    CGPoint m_kStickBase, m_kStickPos;
    UITouch* m_pLookTouch;
    CGPoint m_kLookLast;
    CFTimeInterval m_fLookMoved;
    CADisplayLink* m_pLink;
    UIImpactFeedbackGenerator* m_pHaptic;
}

static const int kStick = -1, kLook = -2;
static const CGFloat kStickRadius = 64;

- (instancetype)initWithFrame:(CGRect)akFrame
{
    if (!(self = [super initWithFrame:akFrame]))
        return nil;
    self.opaque = NO;
    self.backgroundColor = UIColor.clearColor;
    self.multipleTouchEnabled = YES;
    self.contentMode = UIViewContentModeRedraw;
    self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    m_pTouches = [NSMapTable strongToStrongObjectsMapTable];
    m_pHaptic = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
    struct { Kind e; int id; const char* label; bool pill; } const kList[] = {
        {Kind::Button, SDL_CONTROLLER_BUTTON_A, "A", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_B, "B", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_X, "X", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_Y, "Y", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, "LB", true},
        {Kind::Button, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, "RB", true},
        {Kind::Trigger, SDL_CONTROLLER_AXIS_TRIGGERLEFT, "LT", true},
        {Kind::Trigger, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, "RT", true},
        {Kind::Button, SDL_CONTROLLER_BUTTON_BACK, "View", true},
        {Kind::Button, SDL_CONTROLLER_BUTTON_START, "Menu", true},
        {Kind::Button, SDL_CONTROLLER_BUTTON_LEFTSTICK, "LS", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_RIGHTSTICK, "RS", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_DPAD_UP, "▲", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_DPAD_DOWN, "▼", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_DPAD_LEFT, "◀", false},
        {Kind::Button, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, "▶", false},
    };
    for (const auto& c : kList)
        m_akControls[m_iControls++] = {c.e, c.id, c.label, c.pill, CGRectZero, 0};
    m_pLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick:)];
    [m_pLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    return self;
}

- (void)layoutSubviews
{
    [super layoutSubviews];
    UIEdgeInsets kSafe = self.safeAreaInsets;
    CGRect b = UIEdgeInsetsInsetRect(self.bounds, kSafe);
    CGFloat W = b.size.width, H = b.size.height, x0 = b.origin.x, y0 = b.origin.y;
    CGFloat r = 30, s = 62;   // face button radius and spacing
    CGPoint kFace = CGPointMake(x0 + W - 24 - r - s, y0 + H - 24 - r - s);
    auto circle = [&](int i, CGFloat x, CGFloat y, CGFloat rr) { m_akControls[i].kFrame = CGRectMake(x - rr, y - rr, rr * 2, rr * 2); };
    circle(0, kFace.x, kFace.y + s, r);   // A
    circle(1, kFace.x + s, kFace.y, r);   // B
    circle(2, kFace.x - s, kFace.y, r);   // X
    circle(3, kFace.x, kFace.y - s, r);   // Y
    CGFloat pw = 84, ph = 40;
    m_akControls[4].kFrame = CGRectMake(x0 + 16, y0 + 16 + ph + 10, pw, ph);           // LB
    m_akControls[5].kFrame = CGRectMake(x0 + W - 16 - pw, y0 + 16 + ph + 10, pw, ph);  // RB
    m_akControls[6].kFrame = CGRectMake(x0 + 16, y0 + 16, pw, ph);                     // LT
    m_akControls[7].kFrame = CGRectMake(x0 + W - 16 - pw, y0 + 16, pw, ph);            // RT
    m_akControls[8].kFrame = CGRectMake(x0 + W / 2 - 8 - 72, y0 + 12, 72, 32);         // View
    m_akControls[9].kFrame = CGRectMake(x0 + W / 2 + 8, y0 + 12, 72, 32);              // Menu
    circle(10, x0 + 16 + pw + 40, y0 + 16 + ph + 5, 24);                               // LS
    circle(11, kFace.x - s - r - 40, kFace.y + s + 6, 24);                             // RS
    CGPoint kPad = CGPointMake(x0 + 16 + 30 + 40, y0 + H * 0.5);
    CGFloat d = 38, dr = 20;
    circle(12, kPad.x, kPad.y - d, dr);
    circle(13, kPad.x, kPad.y + d, dr);
    circle(14, kPad.x - d, kPad.y, dr);
    circle(15, kPad.x + d, kPad.y, dr);
    [self setNeedsDisplay];
}

- (int)controlAt:(CGPoint)p
{
    for (int i = 0; i < m_iControls; ++i)
        if (CGRectContainsPoint(CGRectInset(m_akControls[i].kFrame, -8, -8), p))
            return i;
    return -100;
}

- (void)press:(int)i down:(bool)abDown
{
    Control& c = m_akControls[i];
    c.iTouches += abDown ? 1 : -1;
    if (c.iTouches < 0)
        c.iTouches = 0;
    bool bOn = c.iTouches > 0;
    if (g_pPad)
    {
        if (c.eKind == Kind::Trigger)
            SDL_JoystickSetVirtualAxis(g_pPad, c.iId, bOn ? 32767 : -32768);
        else
            SDL_JoystickSetVirtualButton(g_pPad, c.iId, bOn ? 1 : 0);
    }
    if (abDown)
        [m_pHaptic impactOccurred];
    [self setNeedsDisplay];
}

- (void)touchesBegan:(NSSet<UITouch*>*)akTouches withEvent:(UIEvent*)apEvent
{
    for (UITouch* t in akTouches)
    {
        CGPoint p = [t locationInView:self];
        int i = [self controlAt:p];
        if (i >= 0)
            [self press:i down:true];
        else if (p.x < self.bounds.size.width * 0.45 && !m_pStickTouch)
        {
            i = kStick;
            m_pStickTouch = t;
            m_kStickBase = m_kStickPos = p;
        }
        else if (!m_pLookTouch)
        {
            i = kLook;
            m_pLookTouch = t;
            m_kLookLast = p;
        }
        else
            continue;
        [m_pTouches setObject:@(i) forKey:t];
    }
    [self setNeedsDisplay];
}

- (void)touchesMoved:(NSSet<UITouch*>*)akTouches withEvent:(UIEvent*)apEvent
{
    for (UITouch* t in akTouches)
    {
        CGPoint p = [t locationInView:self];
        if (t == m_pStickTouch)
        {
            CGFloat dx = p.x - m_kStickBase.x, dy = p.y - m_kStickBase.y, len = hypot(dx, dy);
            if (len > kStickRadius)   // the base follows a finger that runs past the rim
            {
                m_kStickBase.x = p.x - dx / len * kStickRadius;
                m_kStickBase.y = p.y - dy / len * kStickRadius;
            }
            m_kStickPos = p;
            if (g_pPad)
            {
                SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_LEFTX, AxisValue((p.x - m_kStickBase.x) / kStickRadius));
                SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_LEFTY, AxisValue((p.y - m_kStickBase.y) / kStickRadius));
            }
            [self setNeedsDisplay];
        }
        else if (t == m_pLookTouch)
        {
            // Finger speed as the right stick: 12 points a frame is full deflection.
            CGFloat dx = p.x - m_kLookLast.x, dy = p.y - m_kLookLast.y;
            m_kLookLast = p;
            m_fLookMoved = CACurrentMediaTime();
            if (g_pPad)
            {
                SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_RIGHTX, AxisValue(dx / 12));
                SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_RIGHTY, AxisValue(dy / 12));
            }
        }
    }
}

- (void)endTouches:(NSSet<UITouch*>*)akTouches
{
    for (UITouch* t in akTouches)
    {
        NSNumber* pRole = [m_pTouches objectForKey:t];
        if (!pRole)
            continue;
        [m_pTouches removeObjectForKey:t];
        int i = pRole.intValue;
        if (i >= 0)
            [self press:i down:false];
        else if (i == kStick)
        {
            m_pStickTouch = nil;
            if (g_pPad)
            {
                SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_LEFTX, 0);
                SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_LEFTY, 0);
            }
        }
        else if (i == kLook)
        {
            m_pLookTouch = nil;
            [self stopLook];
        }
    }
    [self setNeedsDisplay];
}

- (void)touchesEnded:(NSSet<UITouch*>*)akTouches withEvent:(UIEvent*)apEvent { [self endTouches:akTouches]; }
- (void)touchesCancelled:(NSSet<UITouch*>*)akTouches withEvent:(UIEvent*)apEvent { [self endTouches:akTouches]; }

- (void)stopLook
{
    if (g_pPad)
    {
        SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_RIGHTX, 0);
        SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_RIGHTY, 0);
    }
}

// Each frame: a resting look finger stops the camera; the controls stay on top of the window, over the views SDL
// swaps in (its view controller's view, the Metal view that comes with the Vulkan surface), at the window's size.
- (void)tick:(CADisplayLink*)apLink
{
    if (m_pLookTouch && CACurrentMediaTime() - m_fLookMoved > 0.05)
        [self stopLook];
    port::ios::TouchControlsTick();
    UIView* pParent = self.superview;
    if (!pParent)
        return;
    if (pParent.subviews.lastObject != self)
        [pParent bringSubviewToFront:self];
    if (!CGRectEqualToRect(self.frame, pParent.bounds))
        self.frame = pParent.bounds;
}

// The controls hide (a menu opened, often by a touch still on Menu): their fingers are forgotten, so the virtual pad
// lets go of everything they held too, or a button stays down when play comes back.
- (void)releaseAll
{
    [m_pTouches removeAllObjects];
    m_pStickTouch = m_pLookTouch = nil;
    for (int i = 0; i < m_iControls; ++i)
        m_akControls[i].iTouches = 0;
    if (g_pPad)
    {
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b)
            SDL_JoystickSetVirtualButton(g_pPad, b, 0);
        SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_LEFTX, 0);
        SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_LEFTY, 0);
        SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_RIGHTX, 0);
        SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_RIGHTY, 0);
        SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
        SDL_JoystickSetVirtualAxis(g_pPad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
    }
    [self setNeedsDisplay];
}

- (void)drawRect:(CGRect)akRect
{
    UIColor* pFill = [UIColor colorWithWhite:0.1 alpha:0.35];
    UIColor* pDown = [UIColor colorWithWhite:0.9 alpha:0.45];
    UIColor* pRim = [UIColor colorWithWhite:1.0 alpha:0.45];
    UIColor* pText = [UIColor colorWithWhite:1.0 alpha:0.8];
    for (int i = 0; i < m_iControls; ++i)
    {
        const Control& c = m_akControls[i];
        UIBezierPath* pPath = c.bPill ? [UIBezierPath bezierPathWithRoundedRect:c.kFrame cornerRadius:c.kFrame.size.height / 2]
                                      : [UIBezierPath bezierPathWithOvalInRect:c.kFrame];
        [(c.iTouches ? pDown : pFill) setFill];
        [pPath fill];
        [pRim setStroke];
        pPath.lineWidth = 1.5;
        [pPath stroke];
        NSString* pLabel = [NSString stringWithUTF8String:c.pLabel];
        CGFloat fSize = c.kFrame.size.height > 50 ? 22 : 15;
        NSDictionary* pAttrs = @{NSFontAttributeName: [UIFont boldSystemFontOfSize:fSize], NSForegroundColorAttributeName: pText};
        CGSize kSize = [pLabel sizeWithAttributes:pAttrs];
        [pLabel drawAtPoint:CGPointMake(CGRectGetMidX(c.kFrame) - kSize.width / 2, CGRectGetMidY(c.kFrame) - kSize.height / 2)
             withAttributes:pAttrs];
    }
    // The left stick: where the finger is, or a hint of where it goes.
    CGPoint kBase = m_pStickTouch ? m_kStickBase
                                  : CGPointMake(self.safeAreaInsets.left + 40 + kStickRadius * 2.2, self.bounds.size.height - self.safeAreaInsets.bottom - 40 - kStickRadius);
    CGPoint kKnob = m_pStickTouch ? m_kStickPos : kBase;
    UIBezierPath* pBase = [UIBezierPath bezierPathWithOvalInRect:CGRectMake(kBase.x - kStickRadius, kBase.y - kStickRadius, kStickRadius * 2, kStickRadius * 2)];
    [[UIColor colorWithWhite:0.1 alpha:m_pStickTouch ? 0.35 : 0.18] setFill];
    [pBase fill];
    [pRim setStroke];
    [pBase stroke];
    UIBezierPath* pKnob = [UIBezierPath bezierPathWithOvalInRect:CGRectMake(kKnob.x - 28, kKnob.y - 28, 56, 56)];
    [(m_pStickTouch ? pDown : pFill) setFill];
    [pKnob fill];
    [pKnob stroke];
}
@end

namespace port
{
    bool InputMenuMode();   // Port/Platform.h (not includable here): a menu, loading screen or movie is up
}

namespace
{
    VTouchOverlay* g_pOverlay;
    UIButton* g_pToggle;   // "Touch controls: On/Off", in the menus
    UIButton* g_pBack;     // "Back", in the menus: the pad's B, which closes a menu that a tap opened (Inventory)
    UIButton* g_pSync;     // "Sync saves", in the menus about saves, with a controller too; its text is how far it is
    NSString* const kEnabledKey = @"TouchControls";

    bool Enabled()
    {
        NSNumber* p = [[NSUserDefaults standardUserDefaults] objectForKey:kEnabledKey];
        return p ? p.boolValue : true;
    }

    void Update();

    void ShowToggleState()
    {
        [g_pToggle setTitle:Enabled() ? @"Touch controls: On" : @"Touch controls: Off" forState:UIControlStateNormal];
        [g_pToggle sizeToFit];
        CGRect f = g_pToggle.frame;
        f.size.width += 28;
        f.size.height = 36;
        UIView* pParent = g_pToggle.superview;
        UIEdgeInsets kSafe = pParent.safeAreaInsets;
        f.origin = CGPointMake(pParent.bounds.size.width - kSafe.right - 16 - f.size.width, kSafe.top + 12);
        g_pToggle.frame = f;
    }

    // The virtual pad is there while no other controller is and the controls are on; the controls show in play
    // only, the toggle in the menus only.
    void Update()
    {
        bool bNoPad = GCController.controllers.count == 0;
        bool bPad = bNoPad && Enabled();
        if (bPad != (g_pPad != nullptr))
        {
            if (bPad)
                AttachPad();
            else
                DetachPad();
            SDL_Log("Touch controls: %s", bPad ? "on" : (bNoPad ? "off (turned off)" : "off (a game controller is connected)"));
        }
        bool bMenu = port::InputMenuMode();
        bool bShow = bPad && !bMenu;
        if (bShow != g_bVisible)
        {
            g_bVisible = bShow;
            if (!bShow)
                [g_pOverlay releaseAll];
            g_pOverlay.hidden = !bShow;
        }
        g_pToggle.hidden = !(bNoPad && bMenu);
        bool bBack = bPad && bMenu;
        if (!bBack && !g_pBack.hidden && g_pPad)   // the menu closed under the finger: let go of B
            SDL_JoystickSetVirtualButton(g_pPad, SDL_CONTROLLER_BUTTON_B, 0);
        g_pBack.hidden = !bBack;
        if (bBack)
        {
            UIView* pParent = g_pBack.superview;
            UIEdgeInsets kSafe = pParent.safeAreaInsets;
            g_pBack.frame = CGRectMake(kSafe.left + 16, kSafe.top + 12, 96, 36);
        }
        const bool bSync = bMenu && port::SaveSyncOffered();
        g_pSync.hidden = !bSync;
        if (bSync)   // under the toggle
        {
            NSString* pLabel = [NSString stringWithUTF8String:port::SaveSyncLabel().c_str()];
            if (pLabel && ![pLabel isEqualToString:[g_pSync titleForState:UIControlStateNormal]])
                [g_pSync setTitle:pLabel forState:UIControlStateNormal];
            UIView* pParent = g_pSync.superview;
            UIEdgeInsets kSafe = pParent.safeAreaInsets;
            CGFloat fMost = pParent.bounds.size.width - kSafe.left - kSafe.right - 32;
            CGFloat fWidth = MIN(fMost, [g_pSync sizeThatFits:CGSizeZero].width + 28);
            CGRect f = CGRectMake(pParent.bounds.size.width - kSafe.right - 16 - fWidth, kSafe.top + 56, fWidth, 36);
            if (!CGRectEqualToRect(f, g_pSync.frame))
                g_pSync.frame = f;
        }
    }
}

@interface VToggleTarget : NSObject
@end
@implementation VToggleTarget
- (void)toggle:(id)apSender
{
    [[NSUserDefaults standardUserDefaults] setBool:!Enabled() forKey:kEnabledKey];
    ShowToggleState();
    Update();
}
// Back holds the virtual pad's B for as long as the finger is on it, as a pad's button is held.
- (void)backDown:(id)apSender
{
    if (g_pPad)
        SDL_JoystickSetVirtualButton(g_pPad, SDL_CONTROLLER_BUTTON_B, 1);
}
- (void)sync:(id)apSender
{
    port::SaveSyncPress(UIDevice.currentDevice.name.UTF8String);
}
- (void)backUp:(id)apSender
{
    if (g_pPad)
        SDL_JoystickSetVirtualButton(g_pPad, SDL_CONTROLLER_BUTTON_B, 0);
}
@end

namespace port
{
namespace ios
{
    // Called each frame from the overlay's display link, which also keeps both views on top of SDL's.
    void TouchControlsTick()
    {
        Update();
        UIView* pParent = g_pToggle.superview;
        if (pParent && pParent.subviews.lastObject != g_pToggle)
        {
            [pParent bringSubviewToFront:g_pBack];
            [pParent bringSubviewToFront:g_pSync];
            [pParent bringSubviewToFront:g_pToggle];
        }
    }

    void AttachTouchControls(SDL_Window* apWindow)
    {
        if (g_pOverlay)
            return;
        SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);   // before the game's own input start: the pad is there for it
        SDL_SysWMinfo kInfo;
        SDL_VERSION(&kInfo.version);
        if (!SDL_GetWindowWMInfo(apWindow, &kInfo) || !kInfo.info.uikit.window)
        {
            SDL_Log("Touch controls: no UIKit window (%s)", SDL_GetError());
            return;
        }
        // On the window itself: SDL replaces its view controller's view when it sets the window up.
        UIWindow* pWindow = kInfo.info.uikit.window;
        g_pOverlay = [[VTouchOverlay alloc] initWithFrame:pWindow.bounds];
        g_pOverlay.hidden = YES;
        [pWindow addSubview:g_pOverlay];
        static VToggleTarget* s_pTarget = [VToggleTarget new];
        g_pToggle = [UIButton buttonWithType:UIButtonTypeSystem];
        g_pToggle.backgroundColor = [UIColor colorWithWhite:0.08 alpha:0.6];
        g_pToggle.layer.cornerRadius = 18;
        g_pToggle.layer.borderWidth = 1;
        g_pToggle.layer.borderColor = [UIColor colorWithWhite:1 alpha:0.4].CGColor;
        g_pToggle.tintColor = UIColor.whiteColor;
        g_pToggle.titleLabel.font = [UIFont boldSystemFontOfSize:15];
        g_pToggle.hidden = YES;
        [g_pToggle addTarget:s_pTarget action:@selector(toggle:) forControlEvents:UIControlEventTouchUpInside];
        [pWindow addSubview:g_pToggle];
        g_pBack = [UIButton buttonWithType:UIButtonTypeSystem];
        g_pBack.backgroundColor = g_pToggle.backgroundColor;
        g_pBack.layer.cornerRadius = 18;
        g_pBack.layer.borderWidth = 1;
        g_pBack.layer.borderColor = g_pToggle.layer.borderColor;
        g_pBack.tintColor = UIColor.whiteColor;
        g_pBack.titleLabel.font = g_pToggle.titleLabel.font;
        [g_pBack setTitle:@"Back" forState:UIControlStateNormal];
        g_pBack.hidden = YES;
        [g_pBack addTarget:s_pTarget action:@selector(backDown:) forControlEvents:UIControlEventTouchDown];
        [g_pBack addTarget:s_pTarget action:@selector(backUp:)
           forControlEvents:UIControlEventTouchUpInside | UIControlEventTouchUpOutside | UIControlEventTouchCancel];
        [pWindow addSubview:g_pBack];
        g_pSync = [UIButton buttonWithType:UIButtonTypeSystem];
        g_pSync.backgroundColor = g_pToggle.backgroundColor;
        g_pSync.layer.cornerRadius = 18;
        g_pSync.layer.borderWidth = 1;
        g_pSync.layer.borderColor = g_pToggle.layer.borderColor;
        g_pSync.tintColor = UIColor.whiteColor;
        g_pSync.titleLabel.font = g_pToggle.titleLabel.font;
        g_pSync.hidden = YES;
        [g_pSync addTarget:s_pTarget action:@selector(sync:) forControlEvents:UIControlEventTouchUpInside];
        [pWindow addSubview:g_pSync];
        ShowToggleState();
        for (NSNotificationName n in @[GCControllerDidConnectNotification, GCControllerDidDisconnectNotification])
            [[NSNotificationCenter defaultCenter] addObserverForName:n object:nil queue:NSOperationQueue.mainQueue
                                                          usingBlock:^(NSNotification*) { Update(); }];
        Update();
        SDL_Log("Touch controls: attached (%d game controllers connected, %s)", (int)GCController.controllers.count,
                Enabled() ? "on" : "turned off");
    }

    bool TouchControlsVisible() { return g_bVisible; }
}
}
