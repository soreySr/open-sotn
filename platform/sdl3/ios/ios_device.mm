// The iOS app's UIKit helpers (ios_device.h).
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <algorithm>
#include <string>
#include <vector>

#include "ios_device.h"
#include "requiem/disc_image.h"

// The document picker's delegate: copies what the player picked and reports
// back (pick_disc).
@interface RQDiscPicker : NSObject <UIDocumentPickerDelegate>
@property(nonatomic, assign) rq::ios::DiscPicked done;
@property(nonatomic, assign) void* user;
@end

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

namespace {
RQDiscPicker* g_picker = nil;  // the delegate, kept alive while the picker is up

NSURL* picked_dir() {
  return [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:@"picked-disc"] isDirectory:YES];
}

std::string utf8(NSString* s) { return s ? std::string(s.UTF8String) : std::string(); }

// Copies `from` (a picked file, read under its security-scoped access when it
// has one) to `to`.
bool copy_picked(NSURL* from, NSURL* to, std::string& error) {
  const BOOL scoped = [from startAccessingSecurityScopedResource];
  NSError* e = nil;
  NSFileManager* fm = NSFileManager.defaultManager;
  [fm createDirectoryAtURL:to.URLByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
  [fm removeItemAtURL:to error:nil];
  const BOOL ok = [fm copyItemAtURL:from toURL:to error:&e];
  if (scoped) [from stopAccessingSecurityScopedResource];
  if (!ok) error = "Could not read " + utf8(from.lastPathComponent) + ": " + utf8(e.localizedDescription);
  return ok;
}

// Copies the picked files into picked_dir(), checks the .cue's .bin files
// are all there, and returns the copied .cue's path (empty, with `error`, if not).
std::string stage_picked(NSArray<NSURL*>* urls, std::string& error) {
  NSFileManager* fm = NSFileManager.defaultManager;
  NSURL* dir = picked_dir();
  [fm removeItemAtURL:dir error:nil];
  if (![fm createDirectoryAtURL:dir withIntermediateDirectories:YES attributes:nil error:nil]) {
    error = "Could not make a folder to copy the disc into.";
    return {};
  }
  NSURL *cue = nil, *cue_from = nil;
  for (NSURL* url in urls) {
    NSURL* to = [dir URLByAppendingPathComponent:url.lastPathComponent];
    if (!copy_picked(url, to, error)) return {};
    if (!cue && [url.pathExtension.lowercaseString isEqualToString:@"cue"]) { cue = to; cue_from = url; }
  }
  if (!cue) {
    error = "No .cue file was chosen. Tap the screen and select your disc's .cue file together with its .bin files.";
    return {};
  }

  // The .bin files the .cue names: each must have been picked too (or sit
  // somewhere the app can read, such as its own folder in Files).
  NSString* text = [NSString stringWithContentsOfURL:cue usedEncoding:nil error:nil];
  if (!text) text = [NSString stringWithContentsOfURL:cue encoding:NSISOLatin1StringEncoding error:nil];
  std::vector<rq::DiscImage::Track> tracks;
  std::string parse_error;
  if (!text || !rq::parse_cue(utf8(text), utf8(dir.path), tracks, parse_error)) {
    error = "Could not read " + utf8(cue.lastPathComponent) + (parse_error.empty() ? "." : ": " + parse_error);
    return {};
  }
  std::vector<std::string> missing;
  for (const rq::DiscImage::Track& t : tracks) {
    NSString* path = [NSString stringWithUTF8String:t.file.c_str()];
    if (!path || [fm fileExistsAtPath:path]) continue;
    bool found = false;
    if ([path hasPrefix:dir.path]) {
      NSString* name = [path substringFromIndex:dir.path.length];
      while ([name hasPrefix:@"/"]) name = [name substringFromIndex:1];
      NSURL* to = [NSURL fileURLWithPath:path];
      // Picked, but the .cue names it inside a subfolder.
      NSURL* flat = [dir URLByAppendingPathComponent:name.lastPathComponent];
      if ([fm fileExistsAtPath:flat.path]) {
        [fm createDirectoryAtURL:to.URLByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
        found = [fm moveItemAtURL:flat toURL:to error:nil];
      }
      // Beside the picked .cue, where the app may read it anyway.
      std::string ignored;
      if (!found) found = copy_picked([cue_from.URLByDeletingLastPathComponent URLByAppendingPathComponent:name], to, ignored);
    }
    if (!found) {
      const size_t slash = t.file.find_last_of('/');
      const std::string name = slash == std::string::npos ? t.file : t.file.substr(slash + 1);
      if (std::find(missing.begin(), missing.end(), name) == missing.end()) missing.push_back(name);
    }
  }
  if (!missing.empty()) {
    std::string list;
    for (const std::string& m : missing) list += (list.empty() ? "" : " and ") + m;
    error = "The .cue needs " + list + " which was not chosen. Tap the screen and select the .cue together with all of its .bin files.";
    return {};
  }
  return utf8(cue.path);
}
}  // namespace

void pick_disc(SDL_Window* window, DiscPicked done, void* user) {
  UIWindow* w = (__bridge UIWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                            SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
  UIViewController* top = w.rootViewController;
  while (top.presentedViewController) top = top.presentedViewController;
  if (!top) {
    done(user, {}, "Could not open the file picker.");
    return;
  }
  NSMutableArray<UTType*>* types = [NSMutableArray array];
  for (NSString* ext in @[ @"cue", @"bin" ]) {
    UTType* t = [UTType typeWithFilenameExtension:ext];
    if (t) [types addObject:t];
  }
  UIDocumentPickerViewController* picker =
      [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types asCopy:NO];
  picker.allowsMultipleSelection = YES;  // the .cue with its .bin files
  picker.shouldShowFileExtensions = YES;
  g_picker = [RQDiscPicker new];
  g_picker.done = done;
  g_picker.user = user;
  picker.delegate = g_picker;
  [top presentViewController:picker animated:YES completion:nil];
}

void clear_picked_disc() { [NSFileManager.defaultManager removeItemAtURL:picked_dir() error:nil]; }

}  // namespace rq::ios

@implementation RQDiscPicker

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
  (void)controller;
  rq::ios::DiscPicked done = self.done;
  void* user = self.user;
  // Copying can take a moment (a file in iCloud or on another drive), so
  // not on the main thread.
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
    std::string error;
    const std::string cue = rq::ios::stage_picked(urls, error);
    done(user, cue, cue.empty() && error.empty() ? std::string("Could not copy the disc.") : error);
  });
  rq::ios::g_picker = nil;
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
  (void)controller;
  self.done(self.user, {}, {});
  rq::ios::g_picker = nil;
}

@end
