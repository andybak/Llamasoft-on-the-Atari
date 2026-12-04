#import <AppKit/AppKit.h>
#include "kml_player.h"
#include "patch.h"
#include <algorithm>

using namespace trip_native;
static constexpr NSModalResponse ApplyAndRun = 2;

@interface TripKmlEditor : NSObject <NSWindowDelegate> {
 @public
  KmlBank bank;
  int program;
  NSPopUpButton *midiIn, *midiOut;
 @private
  NSPanel* panel;
  NSTextView* source;
  NSString* displayed;
  NSTextField* status;
  NSPopUpButton *programs, *keys, *assignment, *channel;
  std::vector<int> keySlots;
}
- (NSModalResponse)runFor:(NSWindow*)owner key:(int)key input:(int)input output:(int)output;
@end

@implementation TripKmlEditor
- (void)label:(NSString*)title x:(CGFloat)x y:(CGFloat)y width:(CGFloat)width {
  NSTextField* field = [NSTextField labelWithString:title];
  field.frame = NSMakeRect(x, y, width, 20);
  [panel.contentView addSubview:field];
}

- (NSPopUpButton*)popup:(NSRect)frame action:(SEL)action {
  NSPopUpButton* popup = [[NSPopUpButton alloc] initWithFrame:frame pullsDown:NO];
  popup.target = self;
  popup.action = action;
  [panel.contentView addSubview:popup];
  return popup;
}

- (NSButton*)button:(NSString*)title x:(CGFloat)x width:(CGFloat)width action:(SEL)action {
  NSButton* button = [NSButton buttonWithTitle:title target:self action:action];
  button.frame = NSMakeRect(x, 12, width, 32);
  [panel.contentView addSubview:button];
  return button;
}

- (void)showSource {
  auto code = bank.Source(program);
  displayed = [@(code.c_str()) stringByReplacingOccurrencesOfString:@"\r\n" withString:@"\n"];
  source.string = displayed;
  [source.undoManager removeAllActions];
  [source setSelectedRange:NSMakeRange(0, 0)];
  [source scrollRangeToVisible:NSMakeRange(0, 0)];
}

- (BOOL)compileSource {
  if ([source.string isEqualToString:displayed]) return YES;
  std::string error;
  if (!bank.Compile(program, source.string.UTF8String, error)) {
    status.stringValue = @(error.c_str());
    [panel makeFirstResponder:source];
    return NO;
  }
  displayed = [source.string copy];
  status.stringValue = @"";
  return YES;
}

- (void)changeProgram:(id)sender {
  if (![self compileSource]) {
    [programs selectItemAtIndex:program];
    return;
  }
  program = (int)programs.indexOfSelectedItem;
  [self showSource];
}

- (void)showKey:(id)sender {
  int slot = keySlots[keys.indexOfSelectedItem];
  [assignment selectItemAtIndex:std::clamp(bank.keys[slot] + 1, 0, 128)];
  [channel selectItemAtIndex:std::clamp(bank.channels[slot] + 1, 0, 8)];
}

- (void)assignKey:(id)sender {
  int slot = keySlots[keys.indexOfSelectedItem];
  bank.keys[slot] = (int)assignment.indexOfSelectedItem - 1;
  bank.channels[slot] = (int)channel.indexOfSelectedItem - 1;
}

- (void)save:(id)sender {
  if (![self compileSource]) return;
  std::vector<uint8_t> bytes;
  std::string error;
  if (!bank.Encode(bytes, error)) {
    status.stringValue = @(error.c_str());
    return;
  }
  NSSavePanel* save = [NSSavePanel savePanel];
  save.title = @"Save Atari KML bank";
  save.allowedFileTypes = @[ @"kml" ];
  save.nameFieldStringValue = @"Untitled.kml";
  if ([save runModal] == NSModalResponseOK) {
    bool ok = WriteBankFile(save.URL.fileSystemRepresentation, bytes);
    status.stringValue = ok ? @"Bank saved" : @"Could not save the bank";
  }
}

- (void)apply:(NSButton*)sender {
  if ([self compileSource]) [NSApp stopModalWithCode:sender.tag];
}
- (void)cancel:(id)sender {
  [NSApp stopModalWithCode:NSModalResponseCancel];
}
- (BOOL)windowShouldClose:(NSWindow*)sender {
  [self cancel:sender];
  return NO;
}

- (NSModalResponse)runFor:(NSWindow*)owner key:(int)key input:(int)input output:(int)output {
  panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, 650, 500)
                                     styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                       backing:NSBackingStoreBuffered
                                         defer:NO];
  panel.title = @"KML editor";
  panel.delegate = self;
  panel.releasedWhenClosed = NO;
  [self label:@"Program" x:16 y:462 width:65];
  programs = [self popup:NSMakeRect(84, 460, 100, 26) action:@selector(changeProgram:)];
  NSScrollView* scroll = [NSTextView scrollableTextView];
  scroll.frame = NSMakeRect(16, 160, 618, 291);
  scroll.borderType = NSBezelBorder;
  source = (NSTextView*)scroll.documentView;
  source.richText = NO;
  source.allowsUndo = YES;
  source.automaticQuoteSubstitutionEnabled = NO;
  source.automaticDashSubstitutionEnabled = NO;
  source.automaticTextReplacementEnabled = NO;
  source.continuousSpellCheckingEnabled = NO;
  source.font = [NSFont monospacedSystemFontOfSize:13 weight:NSFontWeightRegular];
  source.textContainerInset = NSMakeSize(6, 6);
  [panel.contentView addSubview:scroll];

  [self label:@"Key" x:16 y:126 width:36];
  keys = [self popup:NSMakeRect(53, 124, 105, 26) action:@selector(showKey:)];
  [self label:@"Runs program" x:173 y:126 width:94];
  assignment = [self popup:NSMakeRect(267, 124, 118, 26) action:@selector(assignKey:)];
  [self label:@"Channel" x:400 y:126 width:60];
  channel = [self popup:NSMakeRect(461, 124, 173, 26) action:@selector(assignKey:)];
  [assignment addItemWithTitle:@"Unassigned"];
  for (int p = 1; p <= 128; ++p) {
    NSString* number = [@(p) stringValue];
    [programs addItemWithTitle:number];
    [assignment addItemWithTitle:number];
  }
  [channel addItemWithTitle:@"Automatic"];
  for (int i = 1; i <= 8; ++i) [channel addItemWithTitle:[@(i) stringValue]];
  for (const auto& binding : KmlPlayer::Keyboard()) {
    keySlots.push_back(KmlPlayer::KeySlot(binding.scan));
    [keys.menu addItemWithTitle:@(binding.label.c_str()) action:nullptr keyEquivalent:@""];
  }
  auto pos = std::find(keySlots.begin(), keySlots.end(), key);
  [keys selectItemAtIndex:pos == keySlots.end() ? 0 : pos - keySlots.begin()];
  [self showKey:nil];
  [programs selectItemAtIndex:program];
  [self showSource];

  [self label:@"MIDI in" x:16 y:89 width:58];
  [self label:@"MIDI out" x:331 y:89 width:64];
  midiIn = [self popup:NSMakeRect(75, 87, 233, 26) action:nullptr];
  midiOut = [self popup:NSMakeRect(396, 87, 238, 26) action:nullptr];
  for (bool isInput : {true, false}) {
    NSPopUpButton* popup = isInput ? midiIn : midiOut;
    [popup addItemWithTitle:@"Automatic"];
    for (const auto& name : KmlMidi::Devices(isInput)) {
      NSString* label = [[NSString alloc] initWithBytes:name.data()
                                                 length:name.size() * sizeof(wchar_t)
                                               encoding:NSUTF32LittleEndianStringEncoding];
      // Separate items preserve device indices even for identical endpoint names.
      [popup.menu addItemWithTitle:label ?: @"MIDI device" action:nullptr keyEquivalent:@""];
    }
    NSInteger selected = (isInput ? input : output) + 1;
    [popup selectItemAtIndex:selected >= 0 && selected < popup.numberOfItems ? selected : 0];
  }

  status = [NSTextField labelWithString:@""];
  status.frame = NSMakeRect(16, 54, 618, 23);
  [panel.contentView addSubview:status];
  NSButton* save = [self button:@"Save bank as..." x:12 width:138 action:@selector(save:)];
  save.keyEquivalent = @"s";
  save.keyEquivalentModifierMask = NSEventModifierFlagCommand;
  [self button:@"Apply and run" x:302 width:132 action:@selector(apply:)].tag = ApplyAndRun;
  NSButton* apply = [self button:@"Apply" x:437 width:94 action:@selector(apply:)];
  apply.tag = NSModalResponseOK;
  apply.keyEquivalent = @"\r";
  [self button:@"Cancel" x:537 width:101 action:@selector(cancel:)].keyEquivalent = @"\033";
  NSRect parent = owner.frame;
  [panel setFrameTopLeftPoint:NSMakePoint(NSMidX(parent) - NSWidth(panel.frame) / 2,
                                          NSMidY(parent) + NSHeight(panel.frame) / 2)];
  [panel makeFirstResponder:source];
  // SDL supplies application and window menus. AppKit routes these editing actions to the first responder.
  NSMenuItem* editItem = [[NSMenuItem alloc] initWithTitle:@"Edit" action:nullptr keyEquivalent:@""];
  NSMenu* edit = [[NSMenu alloc] initWithTitle:@"Edit"];
  [edit addItemWithTitle:@"Undo" action:@selector(undo:) keyEquivalent:@"z"];
  [edit addItemWithTitle:@"Redo" action:@selector(redo:) keyEquivalent:@"z"].keyEquivalentModifierMask =
      NSEventModifierFlagCommand | NSEventModifierFlagShift;
  [edit addItem:NSMenuItem.separatorItem];
  [edit addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
  [edit addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
  [edit addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
  [edit addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
  editItem.submenu = edit;
  [NSApp.mainMenu insertItem:editItem atIndex:MIN(1, NSApp.mainMenu.numberOfItems)];
  NSModalResponse result = [NSApp runModalForWindow:panel];
  [NSApp.mainMenu removeItem:editItem];
  [panel orderOut:nil];
  return result;
}
@end

namespace trip_native {
void KmlPlayer::Edit(SDL_Window* window, const KmlBinding* binding) {
  NSWindow* owner = (__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                               SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
  if (!owner) {
    machine.error = "Could not open the KML editor";
    return;
  }
  TripKmlEditor* editor = [[TripKmlEditor alloc] init];
  editor->bank = machine.bank;
  editor->program = binding ? binding->program : last_program_;
  NSModalResponse result = [editor runFor:owner
                                      key:binding ? KeySlot(binding->scan) : -1
                                    input:midi_.Input()
                                   output:midi_.Output()];
  if (result == NSModalResponseOK || result == ApplyAndRun) {
    ApplyEditor(std::move(editor->bank), editor->program, (int)editor->midiIn.indexOfSelectedItem - 1,
                (int)editor->midiOut.indexOfSelectedItem - 1, result == ApplyAndRun);
  }
}
}  // namespace trip_native
