#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include "kml_midi.h"
#include <algorithm>
#include <deque>
#include <mutex>

namespace trip_native {
namespace {
using enum KmlOp;
struct Event {
  int status, a, b, x = 0, y = 0;
};
constexpr unsigned mousePacket = 1, wakePacket = 2;
}  // namespace
struct KmlMidi::Ports {
  int selectedIn, selectedOut;
  Ports(int input, int output) : selectedIn(input), selectedOut(output) {}
  HMIDIIN in{};
  HMIDIOUT out{};
  bool triedIn = false, triedOut = false, synth = false, send = false;
  int node = 0, link = -1, poly = -1;
  struct Note {
    int pitch = 0, velocity = 0, bend = 0;
  };
  std::array<Note, 16> notes{};
  std::array<int, 3> cursor{};
  bool cursorValid = false;
  std::mutex mutex;
  std::deque<Event> queue;
  struct Buffer {
    MIDIHDR header{};
    std::array<char, 80> bytes{};
  };
  std::array<Buffer, 2> inputBuffers{};
  std::array<Buffer, 8> outputBuffers{};
  static void CALLBACK Callback(HMIDIIN, UINT msg, DWORD_PTR ctx, DWORD_PTR data, DWORD_PTR) {
    auto& p = *reinterpret_cast<Ports*>(ctx);
    Event event{};
    if (msg == MIM_DATA) {
      event = {int(data & 255), int((data >> 8) & 127), int((data >> 16) & 127)};
    } else if (msg == MIM_LONGDATA) {
      auto& h = *reinterpret_cast<MIDIHDR*>(data);
      auto b = reinterpret_cast<const uint8_t*>(h.lpData);
      if (h.dwBytesRecorded >= 3 && b[0] == 0xf0 && b[1] == 0x64 && b[2] == 0x17)
        event = {0xf0, wakePacket, 0};
      else if (h.dwBytesRecorded == 12 && b[0] == 0xf0 && b[1] == 0x7d && b[2] == 'T' && b[3] == 'A' &&
               b[4] == 'T' && b[11] == 0xf7)
        event = {0xf0, mousePacket, b[5], b[7] + (b[8] << 7), b[9] + (b[10] << 7) + (b[6] << 16)};
      else
        return;
    } else
      return;
    std::lock_guard lock(p.mutex);
    if (p.queue.size() < 2048) p.queue.push_back(event);
  }
  void Input() {
    if (triedIn) return;
    triedIn = true;
    for (UINT i = 0; i < midiInGetNumDevs(); ++i) {
      if (selectedIn >= 0 && int(i) != selectedIn) continue;
      if (midiInOpen(&in, i, reinterpret_cast<DWORD_PTR>(Callback), reinterpret_cast<DWORD_PTR>(this),
                     CALLBACK_FUNCTION) == MMSYSERR_NOERROR)
        break;
    }
    if (!in) return;
    for (auto& b : inputBuffers) {
      b.header.lpData = b.bytes.data();
      b.header.dwBufferLength = DWORD(b.bytes.size());
      if (midiInPrepareHeader(in, &b.header, sizeof(MIDIHDR)) == MMSYSERR_NOERROR)
        midiInAddBuffer(in, &b.header, sizeof(MIDIHDR));
    }
    midiInStart(in);
  }
  void Output() {
    if (triedOut) return;
    triedOut = true;
    for (UINT i = 0; i < midiOutGetNumDevs(); ++i) {
      if (selectedOut >= 0 && int(i) != selectedOut) continue;
      MIDIOUTCAPSW caps{};
      if (midiOutGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR &&
          (selectedOut >= 0 || caps.wTechnology == MOD_MIDIPORT) &&
          midiOutOpen(&out, i, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR)
        break;
    }
  }
  void Packet(std::initializer_list<int> bytes) {
    if (!out) return;
    for (auto& b : outputBuffers) {
      if (b.header.dwFlags & MHDR_INQUEUE) continue;
      if (b.header.dwFlags & MHDR_PREPARED) midiOutUnprepareHeader(out, &b.header, sizeof(MIDIHDR));
      std::copy(bytes.begin(), bytes.end(), b.bytes.begin());
      b.header = {};
      b.header.lpData = b.bytes.data();
      b.header.dwBufferLength = DWORD(bytes.size());
      if (midiOutPrepareHeader(out, &b.header, sizeof(MIDIHDR)) == MMSYSERR_NOERROR)
        midiOutLongMsg(out, &b.header, sizeof(MIDIHDR));
      break;
    }
  }
  ~Ports() {
    if (in) {
      midiInStop(in);
      midiInReset(in);
      for (auto& b : inputBuffers)
        if (b.header.dwFlags & MHDR_PREPARED) midiInUnprepareHeader(in, &b.header, sizeof(MIDIHDR));
      midiInClose(in);
    }
    if (out) {
      midiOutReset(out);
      for (auto& b : outputBuffers)
        if (b.header.dwFlags & MHDR_PREPARED) midiOutUnprepareHeader(out, &b.header, sizeof(MIDIHDR));
      midiOutClose(out);
    }
  }
};
KmlMidi::KmlMidi() = default;
KmlMidi::~KmlMidi() = default;
void KmlMidi::Close() { ports_.reset(); }
std::vector<std::wstring> KmlMidi::Devices(bool input) {
  std::vector<std::wstring> names;
  UINT count = input ? midiInGetNumDevs() : midiOutGetNumDevs();
  for (UINT i = 0; i < count; ++i) {
    if (input) {
      MIDIINCAPSW info{};
      midiInGetDevCapsW(i, &info, sizeof(info));
      names.emplace_back(info.szPname);
    } else {
      MIDIOUTCAPSW info{};
      midiOutGetDevCapsW(i, &info, sizeof(info));
      names.emplace_back(info.szPname);
    }
  }
  return names;
}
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
      p.Input();
      p.synth = a != 0;
      p.notes = {};
      break;
    case MCHAN:
      p.Input();
      p.node = i;
      p.synth = false;
      break;
    case LINK:
      p.Input();
      p.link = a >= 1 && a <= 8 ? a - 1 : -1;
      p.cursorValid = false;
      break;
    case POLY:
      p.Input();
      p.poly = a > 0 ? i : -1;
      p.notes = {};
      break;
    case SEND:
      p.Output();
      p.send = true;
      break;
    case UNSEND:
      p.send = false;
      break;
    case MPITCH:
    case MBEND:
    case MVELOCITY:
      p.Input();
      v[1] = op == MPITCH ? p.notes[i].pitch : op == MBEND ? p.notes[i].bend : p.notes[i].velocity;
      return 2;
    case EXTERN:
      p.Output();
      if (p.out)
        midiOutShortMsg(
            p.out, (0x80 | ((a - 1) & 7)) | ((v[1] & 127) << 8) | (std::clamp(v[2], 0, 8) << 16));
      break;
    case WAKE_UP:
      p.Output();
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
  std::deque<Event> events;
  {
    std::lock_guard lock(p.mutex);
    events.swap(p.queue);
  }
  for (auto& e : events) {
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
  if (p.in)
    for (auto& b : p.inputBuffers)
      if (b.header.dwFlags & MHDR_DONE) {
        b.header.dwBytesRecorded = 0;
        midiInAddBuffer(p.in, &b.header, sizeof(MIDIHDR));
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
