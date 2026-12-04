#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <span>

namespace trip_native {
struct MidiEvent {
  int status, a, b, x = 0, y = 0;
};
enum { mousePacket = 1, wakePacket = 2 };

// Device callbacks enqueue complete MIDI messages. Only the playback thread touches the KML machine.
class MidiTransport {
 public:
  MidiTransport(int input, int output);
  ~MidiTransport();
  void Input();
  void Output();
  void Send(std::span<const uint8_t> bytes);
  std::deque<MidiEvent> Poll();
  void Receive(std::span<const uint8_t> bytes);

 private:
  void RecycleInput();
  std::mutex mutex_;
  std::deque<MidiEvent> queue_;
  struct Device;
  std::unique_ptr<Device> device_;
};
}  // namespace trip_native
