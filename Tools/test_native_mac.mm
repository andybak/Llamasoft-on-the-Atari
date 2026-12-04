#import <AppKit/AppKit.h>
#include <CoreMIDI/CoreMIDI.h>
#include "../src/trip_native/kml_player.h"
#include "../src/trip_native/atari_patterns.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace trip_native;
namespace {
void Check(bool ok, const char* description) {
  if (!ok) {
    std::fprintf(stderr, "Failed: %s\n", description);
    std::exit(1);
  }
}
void CheckEditor(SDL_Window* owner) {
  auto player = std::make_unique<KmlPlayer>();
  KmlBinding key{SDL_SCANCODE_A, 17, 0, "A"};
  // Drive the real AppKit modal loop, including a failed compile and a change of binding.
  auto edit = [&](bool cancel) {
    NSTimer* timer = [NSTimer
        timerWithTimeInterval:0.1
                      repeats:NO
                        block:^(NSTimer*) {
                          NSWindow* window = NSApp.modalWindow;
                          NSTextView* text = nil;
                          NSButton* done = nil;
                          NSPopUpButton *programs = nil, *assign = nil, *channel = nil;
                          for (NSView* view in window.contentView.subviews) {
                            if ([view isKindOfClass:NSScrollView.class])
                              text = (NSTextView*)((NSScrollView*)view).documentView;
                            if ([view isKindOfClass:NSPopUpButton.class]) {
                              NSPopUpButton* popup = (NSPopUpButton*)view;
                              if (popup.numberOfItems == 128) programs = popup;
                              if (popup.numberOfItems == 129) assign = popup;
                              if (popup.action == @selector(assignKey:) && popup.numberOfItems == 9)
                                channel = popup;
                            } else if ([view isKindOfClass:NSButton.class]) {
                              NSButton* button = (NSButton*)view;
                              if ([button.title isEqualToString:cancel ? @"Cancel" : @"Apply and run"])
                                done = button;
                            }
                          }
                          Check(text && done && programs && assign && channel, "editor controls");
                          Check(programs.indexOfSelectedItem == 17, "selected binding program");
                          if (!cancel) {
                            text.string = @"BOGUS";
                            [programs selectItemAtIndex:18];
                            [programs sendAction:programs.action to:programs.target];
                            Check(
                                programs.indexOfSelectedItem == 17 && [text.string isEqualToString:@"BOGUS"],
                                "invalid source retained");
                            [assign selectItemAtIndex:18];
                            [channel selectItemAtIndex:4];
                            [channel sendAction:channel.action to:channel.target];
                          }
                          text.string = cancel ? @"SET 4, GA" : @"SET 73, GA";
                          [done performClick:nil];
                        }];
    [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSModalPanelRunLoopMode];
    player->Edit(owner, cancel ? nullptr : &key);
  };
  edit(false);
  auto slot = KmlPlayer::KeySlot(key.scan);
  Check(player->machine.Active(0) && player->machine.bank.keys[slot] == 17 &&
            player->machine.bank.channels[slot] == 3,
        "apply and run with binding");
  auto saved = player->machine.bank.Source(17);
  Check(saved.find("73") != std::string::npos, "edited source");
  edit(true);
  Check(player->machine.bank.Source(17) == saved && player->machine.Active(0), "cancel keeps running bank");
}

void CheckMidi() {
  MIDIClientRef client{};
  MIDIEndpointRef src{}, dst{};
  Check(MIDIClientCreate(CFSTR("Trip KML test"), nullptr, nullptr, &client) == noErr, "MIDI client");
  Check(MIDISourceCreate(client, CFSTR("Trip KML test input"), &src) == noErr, "virtual source");
  auto echo = [](const MIDIPacketList* list, void* context, void*) {
    MIDIReceived(*static_cast<MIDIEndpointRef*>(context), list);
  };
  Check(MIDIDestinationCreate(client, CFSTR("Trip KML test output"), echo, &src, &dst) == noErr,
        "virtual destination");
  auto index = [](bool input, MIDIEndpointRef target) {
    auto names = KmlMidi::Devices(input);
    for (size_t i = 0; i < names.size(); ++i)
      if ((input ? MIDIGetSource(i) : MIDIGetDestination(i)) == target && !names[i].empty()) return int(i);
    return -1;
  };
  int input = index(true, src), output = index(false, dst);
  Check(input >= 0 && output >= 0, "enumerated MIDI devices");
  {
    KmlMidi midi;
    KmlMachine vm;
    midi.Select(input, output);
    auto command = [&](KmlOp op, int a = 0, int b = 0, int c = 0) {
      KmlArgs args{a, b, c};
      midi.Command(op, args);
      return args[1];
    };
    auto wait = [&](auto predicate) {
      for (int i = 0; i < 150; ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, .01, false);
        midi.Tick(vm);
        if (predicate()) return true;
      }
      return false;
    };
    command(KmlOp::SYNTH, 1);
    const UInt8 data[]{0x91, 60, 72, 0xe1, 0, 81};
    MIDIPacketList list{};
    Check(MIDIPacketListAdd(&list, sizeof(list), MIDIPacketListInit(&list), 0, sizeof(data), data) != nullptr,
          "MIDI packet");
    Check(MIDIReceived(src, &list) == noErr, "MIDI input injection");
    Check(wait([&] {
            return command(KmlOp::MPITCH, 2) == 60 && command(KmlOp::MVELOCITY, 2) == 72 &&
                   command(KmlOp::MBEND, 2) == 81;
          }),
          "notes, velocity and pitch bend");
    command(KmlOp::MCHAN, 2);
    command(KmlOp::EXTERN, 2, 9, 4);
    Check(wait([&] { return vm.Active(3); }), "EXTERN over CoreMIDI");
    vm.Stop();
    command(KmlOp::WAKE_UP);
    Check(wait([&] { return vm.Active(0); }), "WAKE_UP SysEx over CoreMIDI");
    command(KmlOp::LINK, 2);
    vm.system[0] = 301;
    vm.system[1] = 178;
    vm.system[2] = 2;
    command(KmlOp::SEND);
    midi.Tick(vm);
    command(KmlOp::UNSEND);
    vm.system[0] = vm.system[1] = vm.system[2] = 0;
    Check(wait([&] { return vm.system[0] == 301 && vm.system[1] == 178 && vm.system[2] == 2; }),
          "SEND and LINK cursor loopback");
  }
  MIDIClientDispose(client);
}
}  // namespace
int main() {
  @autoreleasepool {
    Check(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
    auto window = SDL_CreateWindow("Trip-A-Tron test", 800, 600, SDL_WINDOW_HIDDEN);
    Check(window != nullptr, SDL_GetError());
    CheckEditor(window);
    CheckMidi();
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::puts("Mac KML editor and CoreMIDI input/output checks passed.");
  }
}
