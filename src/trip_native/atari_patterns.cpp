#include "atari_patterns.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <span>
#include <string_view>
#include <cstring>
extern "C" {
#include "../../third_party/lhasa/lha_decoder.h"
extern const LHADecoderType lha_lh1_decoder;
}

namespace trip_native {
namespace {
using Bytes = std::span<const uint8_t>;
struct BadPattern {};

int BigWord(Bytes data, size_t offset) {
  if (offset + 2 > data.size()) throw BadPattern{};
  return (data[offset] << 8) | data[offset + 1];
}
size_t Offset(Bytes data, int index) {
  size_t p = 4 * index;
  return (size_t(BigWord(data, p)) << 16) | BigWord(data, p + 2);
}
struct Words {
  Bytes data;
  int Next() {
    int value = BigWord(data, 0);
    data = data.subspan(2);
    return value >= 32768 ? value - 65536 : value;
  }
  int Bounded(int low, int high) {
    int value = Next();
    if (value < low || value > high) throw BadPattern{};
    return value;
  }
};

// The 68000 plotter adds each signed colour offset to the trace's base
// colour, which decrements once per step. Use swatch 15 as the native base.
constexpr int base_colour = 15;
bool Decode(Words& input, DecayPattern& out) {
  out.ClearMarks();
  int last = input.Next();
  if (last == -1000) return false;
  if (last < 0 || last >= out.kMaxDecayLevels) throw BadPattern{};
  out.decay_levels = last + 1;
  for (int level = 0; level <= last; ++level) {
    for (;;) {
      int width = input.Next();
      if (width == -500) break;
      int height = input.Next(), colour = input.Next(), x = input.Next(), y = input.Next();
      if (width < 0) continue;  // Non-plotting entries in the original level.
      if (width > 7 || height < 0 || height >= 100 || std::max(std::abs(x), std::abs(y)) > kMaxPatternRadius)
        throw BadPattern{};
      out.decay_radius = std::max({out.decay_radius, std::abs(x), std::abs(y)});
      out.decay.push_back({level, float(x), float(y), float(width + 1), float(height + 1),
                           (base_colour + colour - level) & 15});
    }
  }
  return true;
}

bool Decode(Words& input, ExpandorPattern& out) {
  out.ClearMarks();
  int life = input.Next();
  if (life == -1000) return false;
  if (life < 1 || life > out.kMaxExpandorLifetime) throw BadPattern{};
  out.expandor_lifetime = life;
  for (;;) {
    int x = input.Next();
    if (x == -500) break;
    int y = input.Bounded(-kMaxPatternRadius, kMaxPatternRadius), colour = input.Next();
    int width = input.Bounded(0, 7), height = input.Bounded(0, 99);
    int vx = input.Bounded(-13, 13), vy = input.Bounded(-13, 13);
    if (std::abs(x) > kMaxPatternRadius || out.expandor.size() >= out.kMaxExpandorPoints) throw BadPattern{};
    out.expandor_radius = std::max({out.expandor_radius, std::abs(x), std::abs(y)});
    out.expandor.push_back({float(x), float(y), float(vx), float(vy), (base_colour + colour) & 15,
                            float(width + 1), float(height + 1)});
  }
  return true;
}

bool Decode(Words& input, LineDefinition& out) {
  bool occupied = false;
  for (auto& slot : out.line.mask) {
    int colour = input.Bounded(0, 15);
    slot = colour ? colour : -1;
    occupied |= colour != 0;
  }
  return occupied;
}

template <class T>
void DecodeBank(Bytes file, int table, size_t arena_end, PatternBank<T>& bank) {
  size_t first = Offset(file, table);
  if (first < 792 || first != Offset(file, table + 1) || arena_end > file.size()) throw BadPattern{};
  int keep = 1;
  for (int i = 0; i < kPatternSlots; ++i) {
    const size_t end = i == kPatternSlots - 1 ? arena_end : Offset(file, table + 2 + i);
    if (end <= first || end > arena_end || ((first | end) & 1)) throw BadPattern{};
    Words input{file.subspan(first, end - first)};
    T slot;
    if (Decode(input, slot)) keep = i + 1;
    if (i < kPatternSlots - 1 && !input.data.empty()) throw BadPattern{};
    if (i == 0)
      static_cast<T&>(bank) = std::move(slot);
    else
      bank.slots.push_back(std::make_shared<const T>(std::move(slot)));
    first = end;
  }
  bank.slots.resize(keep);
}

std::vector<uint8_t> ReadFile(const std::filesystem::path& path, size_t limit) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  if (!file) return {};
  auto length = file.tellg();
  if (length <= 0 || length > static_cast<std::streamoff>(limit)) return {};
  std::vector<uint8_t> bytes(static_cast<size_t>(length));
  file.seekg(0);
  if (!file.read(reinterpret_cast<char*>(bytes.data()), length)) return {};
  return bytes;
}

bool Import(Bytes bytes, PatternDefinitions& dest) {
  try {
    PatternDefinitions parsed;
    DecodeBank(bytes, 0, Offset(bytes, 65), static_cast<DecayBank&>(parsed));
    DecodeBank(bytes, 65, Offset(bytes, 130), static_cast<ExpandorBank&>(parsed));
    DecodeBank(bytes, 130, bytes.size(), static_cast<LineBank&>(parsed));
    dest = std::move(parsed);
    return true;
  } catch (const BadPattern&) {
    return false;
  }
}

size_t ReadCompressed(void* buffer, size_t n, void* context) {
  auto& input = *static_cast<Bytes*>(context);
  n = std::min(n, input.size());
  std::memcpy(buffer, input.data(), n);
  input = input.subspan(n);
  return n;
}

std::vector<uint8_t> ReadInstaller(const std::filesystem::path& path, std::string_view name) {
  auto data = ReadFile(path, 2 * 1024 * 1024);
  Bytes file(data);
  // TRIP1.TOS is a self-extracting level-0 LHarc archive. Members are stored under the original installation directory.
  std::string member = "\\disk\\trip\\";
  member += name;
  constexpr std::string_view method = "-lh1-";
  auto at = std::search(file.begin(), file.end(), member.begin(), member.end());
  if (at == file.end() || at - file.begin() < 22) return {};
  Bytes h = file.subspan(static_cast<size_t>(at - file.begin()) - 22);
  if (h.size() < 24 + member.size() || h[20] != 0 || h[21] != member.size() || h[0] != member.size() + 22 ||
      std::memcmp(h.data() + 2, method.data(), method.size()) != 0)
    return {};
  auto little32 = [&](int p) {
    return uint32_t(h[p]) | (uint32_t(h[p + 1]) << 8) | (uint32_t(h[p + 2]) << 16) |
           (uint32_t(h[p + 3]) << 24);
  };
  const auto packed = little32(7), length = little32(11);
  const size_t header = 2 + h[0];
  if (packed > h.size() - header || length == 0 || length > 1024 * 1024) return {};
  Bytes input = h.subspan(header, packed);
  const auto& decoder = lha_lh1_decoder;
  // The upstream decoder's private state needs malloc alignment.
  std::unique_ptr<void, decltype(&std::free)> state(std::calloc(1, decoder.extra_size), &std::free);
  if (!state || !decoder.init(state.get(), ReadCompressed, &input)) return {};
  std::vector<uint8_t> decoded(length + decoder.max_read);
  size_t done = 0;
  while (done < length) {
    const auto n = decoder.read(state.get(), decoded.data() + done);
    if (!n || n > length - done) return {};
    done += n;
  }
  decoded.resize(length);
  unsigned crc = 0;
  for (uint8_t byte : decoded) {
    crc ^= byte;
    for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ ((crc & 1) ? 0xa001 : 0);
  }
  if (crc != (h[header - 2] | (h[header - 1] << 8))) return {};
  return decoded;
}
}  // namespace

bool DecodeAtariPatterns(Bytes data, PatternDefinitions& patterns) { return Import(data, patterns); }
bool LoadAtariPatterns(const std::filesystem::path& file, PatternDefinitions& patterns) {
  return Import(ReadFile(file, 1024 * 1024), patterns);
}
std::vector<uint8_t> ReadAtariAsset(const std::filesystem::path& dir, std::string_view name) {
  auto base = dir.has_filename() ? dir : dir.parent_path();
  std::vector<std::filesystem::path> roots{base, base / "game" / "Trip-A-Tron"};
#ifdef __APPLE__
  auto bundle = base.parent_path().parent_path();
  if (base.filename() == "Resources" && base.parent_path().filename() == "Contents" && bundle.extension() == ".app") {
    base = bundle.parent_path();
    roots.push_back(base);
    roots.push_back(base / "game" / "Trip-A-Tron");
  }
#endif
  roots.push_back(base.parent_path() / "Private" / "new" / "trip_a_t" / "TRIP_A_T.RON");
  for (const auto& root : roots) {
    auto bytes = ReadFile(root / name, 32 * 1024 * 1024);
#ifdef __APPLE__
    if (bytes.empty()) {
      std::string upper(name);
      std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return std::toupper(c); });
      if (upper != name) bytes = ReadFile(root / upper, 32 * 1024 * 1024);
    }
#endif
    if (!bytes.empty()) return bytes;
    bytes = ReadInstaller(root / "TRIP1.TOS", name);
    if (!bytes.empty()) return bytes;
  }
  return {};
}
bool LoadStartupPatterns(const std::filesystem::path& dir, PatternDefinitions& patterns) {
  return Import(ReadAtariAsset(dir, "demo.pat"), patterns);
}
}  // namespace trip_native
