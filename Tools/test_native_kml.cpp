#include "../src/trip_native/kml.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace trip_native;

namespace {
struct Host : KmlHost {
  int Command(KmlOp, KmlArgs&, int) override { return -1; }
};

bool RoundTrip(const char* path, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in), {}};
  KmlBank bank;
  std::vector<uint8_t> original, rebuilt;
  if (!bank.Decode(bytes, error) || !bank.Encode(original, error)) return false;
  for (int program = 0; program < 128; ++program)
    if (!bank.Compile(program, bank.Source(program), error)) return false;
  return bank.Encode(rebuilt, error) && rebuilt == original;
}
}  // namespace

int main(int argc, char** argv) {
  std::string error;
  for (int i = 1; i < argc; ++i) {
    if (!RoundTrip(argv[i], error)) {
      std::cerr << argv[i] << ": round-trip failed " << error << '\n';
      return 1;
    }
  }
  // Results read from GA..GI after the same program ran in TRIP.PRG.
  const char* source =
      "SET 1, GA\nSINE 32, 256, GB\nCOSINE 64, 100, GC\n"
      "SPIN 50, 60, 5, 10, 32, GD, GE\nPROJECT 40, 50, 400, GF, GG\n"
      "IFLESS_THAN 1, 1\nSET 55, GH\nENDIF\nIFGREATER_THAN 1, 1\nSET 66, GI\nENDIF\n";
  KmlMachine machine;
  Host host;
  if (!machine.bank.Compile(0, source, error)) return 1;
  machine.system[20] = -1024;
  machine.Start(0, 0);
  machine.Tick(host);
  constexpr int expected[]{1, 89, 0, 1, 76, 29, 36, 55, 66};
  if (!std::equal(std::begin(expected), std::end(expected), machine.system.begin() + 24)) return 1;
  if (!machine.bank.Compile(0, "RND 30, GA\nADD 35, GA", error)) return 1;
  for (int i = 0; i < 4096; ++i) {
    machine.Start(0, 0);
    machine.Tick(host);
    if (machine.system[24] < 20 || machine.system[24] > 49) return 1;
  }
  const auto before = machine.bank.Source(0);
  if (machine.bank.Compile(0, "IFNOT_EQUAL A, B", error) || before != machine.bank.Source(0)) return 1;
  std::cout << "KML arithmetic, branches, random palette range and bank editing passed.\n";
}
