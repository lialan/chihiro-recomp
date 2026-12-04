/*
 * The Display menu:
 *
 *   Display > Internal Resolution > 1x (640x480), 1.5x, 2x, 3x, 4x (2560x1920)
 *   Display > Aspect Ratio        > 4:3 / 16:9
 *   Display > Frame Rate          > 60 fps / 120 fps, Toggle (F10)
 *   Display > Light Gun Border (Sinden)
 *   Controls > Auto Reload, Recoil and Rumble, MAME Outputs (display_settings.h)
 *   Arcade   > Insert Coin (P1, P2), Test Button, Service Button, Sound
 *   Controls > one item per cabinet action (coin, start, fire, reload, test,
 *              service, the frame-rate toggle) showing its key; choosing
 *              one takes the next key pressed in the game window (Escape:
 *              no key). Reset Keys to Defaults.
 *
 * with a check on each current choice.
 *
 * SDL owns the Cocoa application and builds the menu bar when its video
 * starts; the toolkit's window calls vc3_menu_install on the main thread
 * once the window is up (xbox_HostWindowOnOpen), and this adds one more menu
 * to it. The items' actions run on the main thread and only set a value
 * (display_settings.c), an atomic the executor reads at its next flip; the
 * setting is saved there too. The checks are set when the menu opens
 * (validateMenuItem:), so F10 pressed in the game shows up there as well.
 */
#import <Cocoa/Cocoa.h>
#include <stdio.h>

#include <SDL.h>

#include "display_settings.h"
#include "host_input.h"

@interface VC3MenuTarget : NSObject <NSMenuItemValidation>
@end

/* Hide Mouse Cursor: SDL hides it over the game only, so the menu bar
 * keeps its arrow. On the main thread, as menu actions and the install are. */
static void apply_cursor(void)
{
    SDL_ShowCursor(vc3_switch_get(VC3_SW_HIDE_CURSOR) || vc3_switch_get(VC3_SW_CROSSHAIR)
                   ? SDL_DISABLE : SDL_ENABLE);
}

@implementation VC3MenuTarget
- (void)pickRate:(NSMenuItem *)item
{
    vc3_fps_set((int)item.tag);
}

- (void)toggleRate:(NSMenuItem *)item
{
    (void)item;
    vc3_fps_toggle();
}

- (void)pickScale:(NSMenuItem *)item
{
    vc3_scale10_set((int)item.tag);    /* tags in tenths */
}

- (void)pickAspect:(NSMenuItem *)item
{
    vc3_wide_set((int)item.tag);
}

- (void)toggleGunBorder:(NSMenuItem *)item
{
    (void)item;
    vc3_gun_border_set(vc3_gun_border_get() > 0 ? 0 : 2);
}

- (void)toggleSwitch:(NSMenuItem *)item
{
    vc3_switch_set((int)item.tag, !vc3_switch_get((int)item.tag));
    apply_cursor();
}

- (void)press:(NSMenuItem *)item
{
    vc3_input_press((int)item.tag);
}

- (void)learnKey:(NSMenuItem *)item
{
    vc3_key_learn((int)item.tag);
}

- (void)keyDefaults:(NSMenuItem *)item
{
    (void)item;
    vc3_key_defaults();
}

- (BOOL)validateMenuItem:(NSMenuItem *)item
{
    int on = -1;

    if (item.action == @selector(pickRate:))
        on = item.tag == vc3_fps_get();
    else if (item.action == @selector(pickScale:))
        on = item.tag == vc3_scale10_get();
    else if (item.action == @selector(pickAspect:))
        on = item.tag == vc3_wide_get();
    else if (item.action == @selector(toggleGunBorder:))
        on = vc3_gun_border_get() > 0;
    else if (item.action == @selector(toggleSwitch:))
        on = vc3_switch_get((int)item.tag);
    else if (item.action == @selector(learnKey:)) {
        int a = (int)item.tag;
        const char *k = vc3_key_name(a);
        item.title = [NSString stringWithFormat:@"%s:  %s", vc3_key_action_name(a),
                      vc3_key_learning() == a ? "press a key in the game window..."
                      : *k ? k : "(none)"];
    } else if (item.action == @selector(toggleRate:)) {
        const char *k = vc3_key_name(VC3_KEY_FPS);
        item.title = *k ? [NSString stringWithFormat:@"Toggle 60/120 fps (%s)", k]
                        : @"Toggle 60/120 fps";
    }
    if (on >= 0)
        item.state = on ? NSControlStateValueOn : NSControlStateValueOff;
    return YES;
}
@end

static VC3MenuTarget *s_target;

static NSMenuItem *choice(NSString *title, SEL action, NSInteger tag)
{
    NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:title action:action
                                         keyEquivalent:@""];
    it.tag = tag;
    it.target = s_target;
    return it;
}

static void add_submenu(NSMenu *parent, NSMenu *sub)
{
    NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:sub.title action:nil
                                         keyEquivalent:@""];
    it.submenu = sub;
    [parent addItem:it];
}

void vc3_menu_install(void)
{
    @autoreleasepool {
        NSMenu *bar = [NSApp mainMenu];
        NSMenu *display, *res, *aspect, *rates, *controls, *arcade;
        NSMenuItem *top, *it;
        static const int fps[] = { 60, 120 };
        int i;

        if (!bar || s_target)
            return;
        s_target = [VC3MenuTarget new];

        res = [[NSMenu alloc] initWithTitle:@"Internal Resolution"];
        {
            static const int tenths[] = { 10, 15, 20, 30, 40 };
            for (i = 0; i < (int)(sizeof tenths / sizeof tenths[0]); i++)
                [res addItem:choice([NSString stringWithFormat:@"%gx (%dx%d)",
                                     tenths[i] / 10.0, 64 * tenths[i], 48 * tenths[i]],
                                    @selector(pickScale:), tenths[i])];
        }

        aspect = [[NSMenu alloc] initWithTitle:@"Aspect Ratio"];
        [aspect addItem:choice(@"4:3", @selector(pickAspect:), 0)];
        [aspect addItem:choice(@"16:9 (wider view)",
                               @selector(pickAspect:), 1)];

        rates = [[NSMenu alloc] initWithTitle:@"Frame Rate"];
        for (i = 0; i < (int)(sizeof fps / sizeof fps[0]); i++)
            [rates addItem:choice([NSString stringWithFormat:@"%d fps", fps[i]],
                                  @selector(pickRate:), fps[i])];
        [rates addItem:[NSMenuItem separatorItem]];
        /* The key is the game window's (Controls; F10 by default), shown in
         * the title rather than held by the menu, so a remapped key and the
         * menu never both toggle. */
        it = [[NSMenuItem alloc] initWithTitle:@"Toggle 60/120 fps"
                                        action:@selector(toggleRate:)
                                 keyEquivalent:@""];
        it.target = s_target;
        [rates addItem:it];

        display = [[NSMenu alloc] initWithTitle:@"Display"];
        add_submenu(display, res);
        add_submenu(display, aspect);
        add_submenu(display, rates);
        [display addItem:[NSMenuItem separatorItem]];
        [display addItem:choice(@"Light Gun Border (Sinden)", @selector(toggleGunBorder:), 0)];

        controls = [[NSMenu alloc] initWithTitle:@"Controls"];
        it = [[NSMenuItem alloc] initWithTitle:@"Mouse: aim; left button fires, right reloads"
                                        action:nil keyEquivalent:@""];
        it.enabled = NO;
        [controls addItem:it];
        [controls addItem:[NSMenuItem separatorItem]];
        /* Light Guns: two guns read apart is Windows' and Linux's; here a
         * gun is the mouse. */
        for (i = VC3_SW_AUTO_RELOAD; i <= VC3_SW_CROSSHAIR; i++)
            if (i != VC3_SW_LIGHTGUNS)
                [controls addItem:choice([NSString stringWithUTF8String:vc3_switch_title(i)],
                                         @selector(toggleSwitch:), i)];
        [controls addItem:[NSMenuItem separatorItem]];
        for (i = 0; i < VC3_KEY_COUNT; i++)
            [controls addItem:choice([NSString stringWithUTF8String:vc3_key_action_name(i)],
                                     @selector(learnKey:), i)];
        [controls addItem:[NSMenuItem separatorItem]];
        [controls addItem:choice(@"Reset Keys to Defaults", @selector(keyDefaults:), 0)];

        arcade = [[NSMenu alloc] initWithTitle:@"Arcade"];
        [arcade addItem:choice(@"Insert Coin (Player 1)", @selector(press:), VC3_PRESS_COIN1)];
        [arcade addItem:choice(@"Insert Coin (Player 2)", @selector(press:), VC3_PRESS_COIN2)];
        [arcade addItem:choice(@"Test Button (operator menu: difficulty, lives, free play)",
                               @selector(press:), VC3_PRESS_TEST)];
        [arcade addItem:choice(@"Service Button", @selector(press:), VC3_PRESS_SERVICE)];
        [arcade addItem:[NSMenuItem separatorItem]];
        [arcade addItem:choice([NSString stringWithUTF8String:vc3_switch_title(VC3_SW_SOUND)],
                               @selector(toggleSwitch:), VC3_SW_SOUND)];

        /* Before SDL's Window menu, where a View menu would go. */
        {
            NSInteger at = [bar indexOfItemWithSubmenu:[NSApp windowsMenu]];
            if (at < 0)
                at = bar.numberOfItems;
            top = [[NSMenuItem alloc] initWithTitle:@"Display" action:nil
                                      keyEquivalent:@""];
            top.submenu = display;
            [bar insertItem:top atIndex:at];
            top = [[NSMenuItem alloc] initWithTitle:@"Controls" action:nil
                                      keyEquivalent:@""];
            top.submenu = controls;
            [bar insertItem:top atIndex:at + 1];
            top = [[NSMenuItem alloc] initWithTitle:@"Arcade" action:nil
                                      keyEquivalent:@""];
            top.submenu = arcade;
            [bar insertItem:top atIndex:at + 2];
        }
        apply_cursor();
        fprintf(stderr, "[VC3] Display menu: Internal Resolution, Aspect Ratio,"
                " Frame Rate, Light Gun Border; Controls menu: Auto Reload, Recoil,"
                " MAME Outputs, Hide Mouse Cursor, Crosshair, key bindings; Arcade menu: coins, Test, Service, Sound\n");
    }
}
