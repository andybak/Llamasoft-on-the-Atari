#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include "kml_midi.h"
#include <algorithm>
#include "kml_midi_transport.h"

namespace trip_native {
struct MidiTransport::Device {
  int selectedIn, selectedOut;
  MidiTransport& transport;
  Device(MidiTransport& transport, int input, int output)
      : selectedIn(input), selectedOut(output), transport(transport) {}
  HMIDIIN in{};
  HMIDIOUT out{};
  bool triedIn = false, triedOut = false;
  struct Buffer {
    MIDIHDR header{};
    std::array<char, 80> bytes{};
  };
  std::array<Buffer, 2> inputBuffers{};
  std::array<Buffer, 8> outputBuffers{};
  static void CALLBACK Callback(HMIDIIN, UINT msg, DWORD_PTR ctx, DWORD_PTR data, DWORD_PTR) {
    auto& d = *reinterpret_cast<Device*>(ctx);
    if (msg == MIM_DATA) {
      const uint8_t bytes[]{uint8_t(data), uint8_t(data >> 8), uint8_t(data >> 16)};
      d.transport.Receive(bytes);
    } else if (msg == MIM_LONGDATA) {
      auto& h = *reinterpret_cast<MIDIHDR*>(data);
      d.transport.Receive({reinterpret_cast<const uint8_t*>(h.lpData), h.dwBytesRecorded});
    }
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
  void Send(std::span<const uint8_t> bytes) {
    if (!out || bytes.empty()) return;
    if (bytes[0] != 0xf0 && bytes.size() == 3) {
      midiOutShortMsg(out, bytes[0] | (DWORD(bytes[1]) << 8) | (DWORD(bytes[2]) << 16));
      return;
    }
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
  ~Device() {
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
MidiTransport::MidiTransport(int input, int output)
    : device_(std::make_unique<Device>(*this, input, output)) {}
MidiTransport::~MidiTransport() = default;
void MidiTransport::Input() { device_->Input(); }
void MidiTransport::Output() { device_->Output(); }
void MidiTransport::Send(std::span<const uint8_t> bytes) { device_->Send(bytes); }
void MidiTransport::RecycleInput() {
  if (!device_->in) return;
  for (auto& b : device_->inputBuffers)
    if (b.header.dwFlags & MHDR_DONE) {
      b.header.dwBytesRecorded = 0;
      midiInAddBuffer(device_->in, &b.header, sizeof(MIDIHDR));
    }
}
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
}  // namespace trip_native
