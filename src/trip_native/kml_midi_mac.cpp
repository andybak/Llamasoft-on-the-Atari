#include "kml_midi.h"
#include "kml_midi_transport.h"
#include <CoreMIDI/CoreMIDI.h>
#include <array>
#include <cstring>

namespace trip_native {
namespace {
ItemCount Count(bool input) { return input ? MIDIGetNumberOfSources() : MIDIGetNumberOfDestinations(); }
MIDIEndpointRef Endpoint(bool input, ItemCount index) {
  return input ? MIDIGetSource(index) : MIDIGetDestination(index);
}
}  // namespace

std::vector<std::wstring> KmlMidi::Devices(bool input) {
  std::vector<std::wstring> names;
  for (ItemCount i = 0, n = Count(input); i < n; ++i) {
    CFStringRef label = nullptr;
    std::wstring name;
    if (auto endpoint = Endpoint(input, i);
        endpoint && MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &label) == noErr &&
        label) {
      auto length = CFStringGetLength(label);
      name.resize(length);
      CFIndex used = 0;
      CFStringGetBytes(label, CFRangeMake(0, length), kCFStringEncodingUTF32LE, 0, false,
                       reinterpret_cast<UInt8*>(name.data()), length * sizeof(wchar_t), &used);
      name.resize(used / sizeof(wchar_t));
      CFRelease(label);
    }
    if (name.empty()) name = (input ? L"Source " : L"Destination ") + std::to_wstring(i + 1);
    names.push_back(std::move(name));
  }
  return names;
}

struct MidiTransport::Device {
  MidiTransport& transport;
  int selectedIn, selectedOut;
  MIDIClientRef client = 0;
  MIDIPortRef input = 0, output = 0;
  MIDIEndpointRef destination = 0;
  bool triedIn = false, triedOut = false;
  Device(MidiTransport& transport, int in, int out)
      : transport(transport), selectedIn(in), selectedOut(out) {}
  ~Device() {
    if (input) MIDIPortDispose(input);
    if (output) MIDIPortDispose(output);
    if (client) MIDIClientDispose(client);
  }
  bool OpenClient() {
    return client || MIDIClientCreate(CFSTR("Trip-A-Tron"), nullptr, nullptr, &client) == noErr;
  }
  // A packet can contain several channel messages, or just part of a SysEx.
  uint8_t status = 0;
  std::array<uint8_t, 12> message{};
  size_t used = 0;
  bool sysex = false;
  void Byte(uint8_t byte) {
    if (byte >= 0xf8) return;  // Realtime messages may interrupt any other message.
    if (byte == 0xf7) {
      if (sysex && used < message.size()) {
        message[used++] = byte;
        transport.Receive({message.data(), used});
      }
      used = 0;
      sysex = false;
    } else if (byte & 0x80) {
      sysex = byte == 0xf0;
      status = byte < 0xf0 ? byte : 0;
      used = 0;
      if (sysex || status) message[used++] = byte;
    } else if (sysex) {
      if (used < message.size()) message[used++] = byte;
    } else if (status) {
      message[used++] = byte;
      size_t length = (status & 0xe0) == 0xc0 ? 2 : 3;
      if (used == length) {
        transport.Receive({message.data(), used});
        used = 1;  // Running status reuses the previous channel status.
      }
    }
  }
  static void Read(const MIDIPacketList* packets, void* context, void*) {
    auto& device = *static_cast<Device*>(context);
    const MIDIPacket* packet = &packets->packet[0];
    for (UInt32 i = 0; i < packets->numPackets; ++i) {
      for (UInt16 n = 0; n < packet->length; ++n) device.Byte(packet->data[n]);
      packet = MIDIPacketNext(packet);
    }
  }
};

MidiTransport::MidiTransport(int input, int output)
    : device_(std::make_unique<Device>(*this, input, output)) {}
MidiTransport::~MidiTransport() = default;
void MidiTransport::Input() {
  auto& d = *device_;
  if (d.triedIn) return;
  d.triedIn = true;
  if (!d.OpenClient() || MIDIInputPortCreate(d.client, CFSTR("KML input"), Device::Read, &d, &d.input))
    return;
  for (ItemCount i = 0, n = Count(true); i < n; ++i) {
    if (d.selectedIn >= 0 && int(i) != d.selectedIn) continue;
    if (auto source = Endpoint(true, i); source && MIDIPortConnectSource(d.input, source, nullptr) == noErr)
      break;
  }
}
void MidiTransport::Output() {
  auto& d = *device_;
  if (d.triedOut) return;
  d.triedOut = true;
  if (!d.OpenClient() || MIDIOutputPortCreate(d.client, CFSTR("KML output"), &d.output)) return;
  for (ItemCount i = 0, n = Count(false); i < n; ++i) {
    if (d.selectedOut >= 0 && int(i) != d.selectedOut) continue;
    if ((d.destination = Endpoint(false, i))) break;
  }
}
void MidiTransport::Send(std::span<const uint8_t> bytes) {
  auto& d = *device_;
  if (!d.destination || bytes.empty()) return;
  MIDIPacketList list{};
  if (MIDIPacketListAdd(&list, sizeof(list), MIDIPacketListInit(&list), 0, bytes.size(), bytes.data()))
    MIDISend(d.output, d.destination, &list);
}
void MidiTransport::RecycleInput() {}
}  // namespace trip_native
