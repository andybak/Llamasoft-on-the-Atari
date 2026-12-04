#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>

#include "kml_player.h"
#include "mac_ui.h"
#include "patch.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace trip_native {
namespace {
NSWindow* CocoaWindow(SDL_Window* window) {
  return (__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                    SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
}
}  // namespace

void KmlPlayer::Edit(SDL_Window* window, const KmlBinding* binding) {
  if (!binding) {
    machine.error = "KML editing is unavailable in this macOS build";
    return;
  }
  NSWindow* owner = CocoaWindow(window);
  if (!owner) {
    machine.error = "Could not open the KML viewer";
    return;
  }

  NSAlert* viewer = [[NSAlert alloc] init];
  viewer.icon = NSApp.applicationIconImage;
  viewer.messageText = @(binding->title.c_str());
  viewer.informativeText = [NSString stringWithFormat:@"%@ · Program %d · Key %@", @(name.c_str()),
                                                      binding->program + 1, @(binding->label.c_str())];
  NSScrollView* scroll = [NSTextView scrollableTextView];
  scroll.frame = NSMakeRect(0, 0, 480, 240);
  scroll.borderType = NSBezelBorder;
  NSTextView* text = (NSTextView*)scroll.documentView;
  text.richText = NO;
  text.editable = NO;
  text.selectable = YES;
  text.font = [NSFont monospacedSystemFontOfSize:13 weight:NSFontWeightRegular];
  text.textContainerInset = NSMakeSize(6, 6);
  const auto source = machine.bank.Source(binding->program);
  text.string = [@(source.c_str()) stringByReplacingOccurrencesOfString:@"\r\n" withString:@"\n"];
  if (source.empty()) viewer.informativeText = [viewer.informativeText stringByAppendingString:@" · Empty program"];
  viewer.accessoryView = scroll;
  [viewer addButtonWithTitle:@"Done"];
  [viewer beginSheetModalForWindow:owner completionHandler:nil];
}

SDL_Texture* MakeMacFont(SDL_Renderer* renderer, std::array<int, 95>& advances, int cell, int columns) {
  const int width = cell * columns, height = cell * ((95 + columns - 1) / columns);
  std::vector<Uint8> coverage(width * height);
  CGContextRef context = CGBitmapContextCreate(coverage.data(), width, height, 8, width, nullptr, kCGImageAlphaOnly);
  if (!context) return nullptr;
  auto font = (__bridge CTFontRef)[NSFont systemFontOfSize:32 weight:NSFontWeightMedium];
  CGContextSetGrayFillColor(context, 1, 1);
  for (int i = 0; i < 95; ++i) {
    UniChar ch = 32 + i;
    CGGlyph glyph;
    CTFontGetGlyphsForCharacters(font, &ch, &glyph, 1);
    CGSize advance{};
    CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, &glyph, &advance, 1);
    advances[i] = std::clamp(int(std::ceil(advance.width)), 1, cell);
    CGPoint origin = CGPointMake((i % columns) * cell, height - (i / columns) * cell - CTFontGetAscent(font));
    CTFontDrawGlyphs(font, &glyph, &origin, 1, context);
  }
  CGContextRelease(context);
  std::vector<Uint32> pixels(coverage.size());
  std::transform(coverage.begin(), coverage.end(), pixels.begin(),
                 [](Uint8 alpha) { return (Uint32(alpha) << 24) | 0xffffff; });
  auto texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height);
  if (texture) {
    SDL_UpdateTexture(texture, nullptr, pixels.data(), width * 4);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
  }
  return texture;
}

std::future<PatchSelection> ChoosePatchFile(SDL_Window* window, bool save, std::filesystem::path initial,
                                            bool wave_bank) {
  auto result = std::make_shared<std::promise<PatchSelection>>();
  auto future = result->get_future();
  NSWindow* owner = CocoaWindow(window);
  NSSavePanel* panel = save ? [NSSavePanel savePanel] : [NSOpenPanel openPanel];
  panel.allowedFileTypes = wave_bank ? @[ @"wav" ]
                           : save    ? @[ @"tripatch" ]
                                     : @[ @"tripatch", @"pat", @"kml", @"ewe" ];
  if (wave_bank) panel.title = save ? @"Save Atari wave bank" : @"Open Atari wave bank";
  panel.allowsOtherFileTypes = !save;
  if (!initial.empty()) {
    NSURL* url = [NSURL fileURLWithFileSystemRepresentation:initial.c_str() isDirectory:NO relativeToURL:nil];
    panel.directoryURL = url.URLByDeletingLastPathComponent;
    if (save) panel.nameFieldStringValue = url.lastPathComponent;
  } else if (save) {
    panel.nameFieldStringValue = wave_bank ? @"Untitled.wav" : @"Untitled.tripatch";
  }
  [panel beginSheetModalForWindow:owner completionHandler:^(NSModalResponse response) {
    PatchSelection selection;
    if (response == NSModalResponseOK) selection.path = panel.URL.fileSystemRepresentation;
    result->set_value(std::move(selection));
  }];
  return future;
}

bool WriteMacFile(const std::filesystem::path& path, std::string_view contents) {
  NSURL* url = [NSURL fileURLWithFileSystemRepresentation:path.c_str() isDirectory:NO relativeToURL:nil];
  NSData* data = [NSData dataWithBytes:contents.data() length:contents.size()];
  return [data writeToURL:url options:NSDataWritingAtomic error:nil];
}
}  // namespace trip_native
