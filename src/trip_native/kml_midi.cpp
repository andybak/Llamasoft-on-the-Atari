#include "kml_midi.h"
#include "kml_midi_transport.h"
#include <algorithm>

namespace trip_native {
using enum KmlOp;
void MidiTransport::Receive(std::span<const uint8_t> bytes) {
  if (bytes.size() < 3) return;
  MidiEvent e{};
  if (bytes[0] == 0xf0) {
    if (bytes[1] == 0x64 && bytes[2] == 0x17)
      e = {0xf0, wakePacket, 0};
    else if (bytes.size() == 12 && bytes[1] == 0x7d && bytes[2] == 'T' && bytes[3] == 'A' &&
             bytes[4] == 'T' && bytes[11] == 0xf7)
      e = {0xf0, mousePacket, bytes[5], bytes[7] + (bytes[8] << 7),
           bytes[9] + (bytes[10] << 7) + (bytes[6] << 16)};
    else
      return;
  } else {
    e = {bytes[0], bytes[1] & 127, bytes[2] & 127};
  }
  std::lock_guard lock(mutex_);
  if (queue_.size() < 2048) queue_.push_back(e);
}
std::deque<MidiEvent> MidiTransport::Poll() {
  RecycleInput();
  std::deque<MidiEvent> events;
  std::lock_guard lock(mutex_);
  events.swap(queue_);
  return events;
}
struct KmlMidi::Ports {
  MidiTransport io;
  Ports(int input, int output) : io(input, output) {}
  bool synth = false, send = false;
  int node = 0, link = -1, poly = -1;
  struct Note {
    int pitch = 0, velocity = 0, bend = 0;
  };
  std::array<Note, 16> notes{};
  std::array<int, 3> cursor{};
  bool cursorValid = false;
  void Packet(std::initializer_list<int> bytes) {
    std::array<uint8_t, 12> data{};
    std::copy(bytes.begin(), bytes.end(), data.begin());
    io.Send({data.data(), bytes.size()});
  }
};
KmlMidi::KmlMidi() = default;
KmlMidi::~KmlMidi() = default;
void KmlMidi::Close() { ports_.reset(); }
void KmlMidi::Select(int input, int output) {
  if (input != input_ || output != output_) {
    Close();
    input_ = input;
    output_ = output;
  }
}
int KmlMidi::Command(KmlOp op, KmlArgs& v) {
  if (!ports_) ports_ = std::make_unique<Ports>(input_, output_);
  auto& p = *ports_;
  int a = v[0], i = (a - 1) & 15;
  switch (op) {
    case SYNTH:
      p.io.Input();
      p.synth = a != 0;
      p.notes = {};
      break;
    case MCHAN:
      p.io.Input();
      p.node = i;
      p.synth = false;
      break;
    case LINK:
      p.io.Input();
      p.link = a >= 1 && a <= 8 ? a - 1 : -1;
      p.cursorValid = false;
      break;
    case POLY:
      p.io.Input();
      p.poly = a > 0 ? i : -1;
      p.notes = {};
      break;
    case SEND:
      p.io.Output();
      p.send = true;
      break;
    case UNSEND:
      p.send = false;
      break;
    case MPITCH:
    case MBEND:
    case MVELOCITY:
      p.io.Input();
      v[1] = op == MPITCH ? p.notes[i].pitch : op == MBEND ? p.notes[i].bend : p.notes[i].velocity;
      return 2;
    case EXTERN:
      p.io.Output();
      p.Packet({0x80 | ((a - 1) & 7), v[1] & 127, std::clamp(v[2], 0, 8)});
      break;
    case WAKE_UP:
      p.io.Output();
      p.Packet({0xf0, 0x64, 0x17, 0xf7});
      break;
    default:
      return -1;
  }
  return 0;
}
void KmlMidi::Tick(KmlMachine& vm) {
  if (!ports_) return;
  auto& p = *ports_;
  for (auto& e : p.io.Poll()) {
    if (e.status == 0xf0) {
      if (!p.synth && e.a == wakePacket) vm.Start(126);
      if (!p.synth && e.a == mousePacket && e.b == p.link) {
        p.cursor = {e.x, e.y & 65535, e.y >> 16};
        p.cursorValid = true;
      }
      continue;
    }
    int channel = e.status & 15, kind = e.status & 240;
    if (!p.synth) {
      if (kind == 0x80 && channel == p.node && e.b <= 8) {
        // MIDI data bytes have seven bits. Zero carries KML program 128.
        vm.Start((e.a + 127) & 127, e.b - 1);
      }
      continue;
    }
    if (p.poly >= 0 && channel != p.poly) continue;
    if (kind == 0xe0) {
      p.notes[channel].bend = e.b;
      continue;
    }
    if (kind != 0x80 && kind != 0x90) continue;
    int vel = kind == 0x80 ? 0 : e.b;
    if (p.poly >= 0) {
      auto it = std::find_if(p.notes.begin(), p.notes.end(),
                             [&](auto& note) { return note.velocity && note.pitch == e.a; });
      if (it == p.notes.end() && vel)
        it = std::find_if(p.notes.begin(), p.notes.end(), [](auto& note) { return !note.velocity; });
      if (it == p.notes.end()) continue;
      channel = int(it - p.notes.begin());
    }
    p.notes[channel].pitch = e.a;
    p.notes[channel].velocity = vel;
  }
  if (p.send) {
    int x = vm.system[0], y = vm.system[1];
    p.Packet({0xf0, 0x7d, 'T', 'A', 'T', p.node, vm.system[2] & 3, x & 127, (x >> 7) & 3, y & 127,
              (y >> 7) & 1, 0xf7});
  }
  if (p.cursorValid && p.link >= 0)
    for (int i = 0; i < 3; ++i) vm.system[i] = int16_t(p.cursor[i]);
}
}  // namespace trip_native
