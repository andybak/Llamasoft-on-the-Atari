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

 private:
  struct Ports;
  std::unique_ptr<Ports> ports_;
};
}  // namespace trip_native
