#pragma once
#include "kml.h"
#include <memory>

namespace trip_native {
class KmlMidi {
 public:
  KmlMidi();
  ~KmlMidi();
  int Command(KmlOp op, KmlArgs& v);
  void Tick(KmlMachine& machine);
  void Close();
  static std::vector<std::wstring> Devices(bool input);
  void Select(int input, int output);
  int Input() const { return input_; }
  int Output() const { return output_; }

 private:
  int input_ = -1, output_ = -1;
  struct Ports;
  std::unique_ptr<Ports> ports_;
};
}  // namespace trip_native
