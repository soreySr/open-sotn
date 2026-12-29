// A joined television or monitor (external_display.h).
//
// iOS gives an app a scene for it, with the role "external display,
// non-interactive". Up to iOS 26 it comes by itself, to the delegate that
// Info.plist names for the role. In an app built with the iOS 27 SDK it comes
// only once a view controller has registered a scene accessory for it. Both
// ways lead to RQExternalDisplayScene below. The app must say that it supports
// several scenes for it (Info.plist), which on an iPad also lets the player open
// a second window of the app itself: SDL has nothing for that one, so it is
// closed again.
#import <UIKit/UIKit.h>

#include "external_display.h"

// The external display's scene delegate (Info.plist names it, too).
@interface RQExternalDisplayScene : UIResponder <UIWindowSceneDelegate>
@end

namespace {
UIWindowScene* g_scene = nil;  // connected now
int g_connections = 0;
id g_registration = nil;       // the UISceneAccessoryRegistration, kept alive
id g_scene_watch = nil;

// Shown on all of the display: iOS otherwise shrinks the picture a little on
// a television that says it cuts off the edges, with black around it.
void use_all_of(UIScreen* screen) {
  if (screen && screen.overscanCompensation != UIScreenOverscanCompensationNone)
    screen.overscanCompensation = UIScreenOverscanCompensationNone;
}

UIWindow* ui_window(SDL_Window* window) {
  return (__bridge UIWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                    SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
}

// A second window of the app itself goes. Not while the first has lost its own
// scene: then this is iOS bringing the app back.
void close_second_window(UIScene* scene, UIWindow* first) {
  UIWindowScene* own = first.windowScene;
  if (![scene.session.role isEqualToString:UIWindowSceneSessionRoleApplication] || scene == own) return;
  if (!own || own.activationState == UISceneActivationStateUnattached) return;
  [UIApplication.sharedApplication requestSceneSessionDestruction:scene.session
                                                          options:nil
                                                     errorHandler:^(NSError* error) {
                                                       SDL_Log("a second window stays: %s", error.localizedDescription.UTF8String);
                                                     }];
}
}  // namespace

@implementation RQExternalDisplayScene

- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
  (void)session;
  (void)options;
  if (![scene isKindOfClass:[UIWindowScene class]]) return;
  g_scene = (UIWindowScene*)scene;
  ++g_connections;
  use_all_of(g_scene.screen);
  // The window is opened by the game's loop, once the app is in front.
}

- (void)sceneDidDisconnect:(UIScene*)scene {
  if (scene == g_scene) g_scene = nil;
}

@end

namespace rq::ios {

void offer_external_display(SDL_Window* window) {
  if (g_scene_watch) return;
  __weak UIWindow* first = ui_window(window);
  g_scene_watch = [NSNotificationCenter.defaultCenter addObserverForName:UISceneWillConnectNotification
                                                                  object:nil
                                                                   queue:nil
                                                              usingBlock:^(NSNotification* note) {
                                                                close_second_window((UIScene*)note.object, first);
                                                              }];
  if (@available(iOS 27.0, *)) {
    UIViewController* controller = ui_window(window).rootViewController;
    if (!controller) {
      SDL_Log("external display: no view controller to offer it from");
      return;
    }
    UISceneConfiguration* configuration =
        [[UISceneConfiguration alloc] initWithName:nil sessionRole:UIWindowSceneSessionRoleExternalDisplayNonInteractive];
    configuration.delegateClass = [RQExternalDisplayScene class];
    UISceneAccessory* accessory = [UISceneAccessory externalNonInteractiveSceneAccessoryWithConfiguration:configuration];
    g_registration = [controller registerSceneAccessory:accessory];
  }
}

ExternalDisplay external_display() {
  ExternalDisplay out;
  if (!g_scene) return out;
  UIScreen* screen = g_scene.screen;
  use_all_of(screen);
  out.screen = g_connections;
  out.scene = (__bridge void*)g_scene;
  const UIEdgeInsets in = screen.overscanCompensationInsets;
  out.hidden = {float(in.left), float(in.top), float(in.right), float(in.bottom)};
  // SDL lists the phone's screen first, and allows one window on each.
  int count = 0;
  if (SDL_DisplayID* displays = SDL_GetDisplays(&count)) {
    if (count > 1) out.display = displays[count - 1];
    SDL_free(displays);
  }
  return out;
}

void keep_keys(SDL_Window* window) { [ui_window(window) makeKeyWindow]; }

}  // namespace rq::ios
