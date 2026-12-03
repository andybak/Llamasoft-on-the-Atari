#include "kml_player.h"

namespace trip_native {
void KmlPlayer::Edit(SDL_Window*, const KmlBinding*) {
  machine.error = "KML editing is unavailable in this macOS build";
}

struct KmlMidi::Ports {};
KmlMidi::KmlMidi() = default;
KmlMidi::~KmlMidi() = default;
void KmlMidi::Close() {}
std::vector<std::wstring> KmlMidi::Devices(bool) { return {}; }
void KmlMidi::Select(int, int) {}
int KmlMidi::Command(KmlOp op, KmlArgs& args) {
  using enum KmlOp;
  switch (op) {
    case MPITCH:
    case MBEND:
    case MVELOCITY:
      args[1] = 0;
      return 2;
    case SYNTH:
    case MCHAN:
    case LINK:
    case POLY:
    case SEND:
    case UNSEND:
    case EXTERN:
    case WAKE_UP:
      return 0;
    default:
      return -1;
  }
}
void KmlMidi::Tick(KmlMachine&) {}
}  // namespace trip_native
