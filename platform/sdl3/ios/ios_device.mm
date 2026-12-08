// The iOS app's UIKit helpers (ios_device.h).
#import <UIKit/UIKit.h>

#include "ios_device.h"

namespace rq::ios {

namespace {
Fold g_fold;
bool g_watching = false;
id g_interaction = nil;  // the hinge interaction, kept alive

UIView* main_view(SDL_Window* window) {
  UIWindow* w = (__bridge UIWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                            SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
  if (!w) return nil;
  return w.rootViewController.view ? w.rootViewController.view : w;
}

// The fold's band, from the view's division regions (iOS 27.1).
void read_band(UIView* view) {
  g_fold.band = SDL_FRect{};
  if (@available(iOS 27.1, *)) {
    NSArray<UIViewReservedRegion*>* regions = [view reservedRegionsOfKind:[UIViewReservedRegionKind divisionRegionKind]];
    for (UIViewReservedRegion* r in regions) {
      if (!r.active) continue;
      const CGRect f = r.frame;
      g_fold.band = SDL_FRect{float(f.origin.x), float(f.origin.y), float(f.size.width), float(f.size.height)};
      break;
    }
  }
}
}  // namespace

Fold fold(SDL_Window* window) {
  UIView* view = main_view(window);
  if (!view) return g_fold;
  if (!g_watching) {
    g_watching = true;
    if (@available(iOS 27.1, *)) {
      UIHingeInteraction* hinge = [[UIHingeInteraction alloc]
          initWithUpdateHandler:^(UIHingeInteraction* interaction, UIHingeInteractionUpdate* update) {
            (void)interaction;
            UIHinge* h = update.hinge;  // nil: no hinge on this device
            g_fold.status = h ? int(h.status) : 0;
            g_fold.angle = h ? float(h.angle) : 0.0f;
          }];
      [view addInteraction:hinge];
      g_interaction = hinge;
    }
  }
  read_band(view);  // the regions follow the view's layout, so read them each time
  return g_fold;
}

std::string documents_dir() {
  NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
  return dirs.count ? std::string([dirs.firstObject UTF8String]) : std::string();
}

}  // namespace rq::ios
