#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include <random>

namespace trip_native {
enum class KmlOp {
#define KML_COMMAND(name, count) name,
#include "kml_commands.inc"
#undef KML_COMMAND
};
using KmlArgs = std::array<int, 7>;
const char* KmlName(KmlOp op);

struct KmlInstruction {
  KmlOp op{};
  std::array<uint16_t, 7> args{};
  int skip = -1;
};
struct KmlBank {
  std::array<std::vector<KmlInstruction>, 128> programs;
  std::array<int, 100> keys, channels;
  KmlBank() {
    keys.fill(-1);
    channels.fill(-1);
  }
  std::string Source(int program) const;
  bool Compile(int program, const std::string& source, std::string& error);
  bool Encode(std::vector<uint8_t>& bytes, std::string& error) const;
  bool Decode(std::span<const uint8_t> bytes, std::string& error);
};
class KmlHost {
 public:
  // Return a mask identifying destination operands, or -1 on unavailable resources.
  virtual int Command(KmlOp op, KmlArgs& args, int channel) = 0;
};
class KmlMachine {
 public:
  KmlBank bank;
  std::array<int16_t, 53> system{};
  std::string error;
  void Start(int program, int channel = -1);
  void Stop();
  void Tick(KmlHost& host);
  bool Active(int channel) const { return tracks_[channel].pc.program >= 0; }

 private:
  struct Position {
    int program = -1, line = 0;
  };
  struct Track {
    Position pc;
    int delay = 0;
    std::array<int16_t, 26> local{};
    std::vector<Position> loops, calls;
  };
  std::array<Track, 8> tracks_;
  std::mt19937 random_{std::random_device{}()};
};
}  // namespace trip_native
