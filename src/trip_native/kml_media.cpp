#include "kml_media.h"
#include "atari_patterns.h"
#include <algorithm>
#include <cctype>

namespace trip_native {
namespace {
using Bytes = std::span<const uint8_t>;
uint16_t Word(Bytes b, size_t p) { return uint16_t(b[p]) * 256 + b[p + 1]; }
uint32_t Long(Bytes b, size_t p) { return (uint32_t(Word(b, p)) << 16) | Word(b, p + 2); }
bool Picture(Bytes bytes, size_t palette, size_t start, int encoding, KmlPicture& out) {
  if (bytes.size() < palette + 32 || bytes.size() < start) return false;
  KmlPicture pic;
  for (int i = 0; i < 16; ++i) {
    int c = Word(bytes, palette + 2 * i);
    pic.palette[i] = {Uint8(((c >> 8) & 7) * 255 / 7), Uint8(((c >> 4) & 7) * 255 / 7),
                      Uint8((c & 7) * 255 / 7), 255};
  }
  pic.pixels.reserve(64000);
  while (pic.pixels.size() < 64000) {
    size_t count = 1;
    if (encoding == 1) {
      if (start >= bytes.size()) return false;
      count = bytes[start++] + 1;
    }
    if (encoding == 2) {
      if (start + 2 > bytes.size()) return false;
      count = Word(bytes, start) + 1;
      start += 2;
    }
    if (start + 8 > bytes.size() || count > (64000 - pic.pixels.size()) / 16) return false;
    std::array<uint8_t, 16> group{};
    for (int plane = 0; plane < 4; ++plane) {
      int bits = Word(bytes, start + 2 * plane);
      for (int x = 0; x < 16; ++x) group[x] |= ((bits >> (15 - x)) & 1) << plane;
    }
    start += 8;
    for (size_t i = 0; i < count; ++i) pic.pixels.insert(pic.pixels.end(), group.begin(), group.end());
  }
  out = std::move(pic);
  return true;
}
std::string Member(Bytes record, const char* extension) {
  if (!record[0]) return {};
  auto pathEnd = std::find(record.begin() + 1, record.end(), 0);
  if (pathEnd == record.end()) return {};
  auto stem = pathEnd + 1, end = std::find(stem, record.end(), 0);
  if (stem == end || end == record.end()) return {};
  std::string path(record.begin() + 1, pathEnd);
  std::replace(path.begin(), path.end(), '\\', '/');
  while (!path.empty() && path.front() == '/') path.erase(0, 1);
  auto relative = std::filesystem::path(path) / std::string(stem, end);
  if (relative.is_absolute() || relative.has_root_name()) return {};
  for (const auto& part : relative)
    if (part == ".." || part == ".") return {};
  auto name = relative.generic_string() + extension;
  for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
  return name;
}
}  // namespace
bool KmlMedia::ReadMacro(const std::filesystem::path& dir, Bytes records, std::string& error) {
  if (records.size() != 2000) {
    error = "Invalid EWE macro";
    return false;
  }
  KmlMedia parsed;
  const char* ext[] = {".neo", ".pi1", ".rle", ".kml", ".map", ".pat",
                       ".pal", ".yak", ".baa", ".pre", ".wav", ".ewe"};
  size_t pos = 0;
  for (int type = 0; type < 12; ++type)
    for (int i = 0; i < ((type < 3 || type == 4) ? 8 : 1); ++i, pos += 50) {
      auto record = records.subspan(pos, 50);
      if (!record[0]) continue;
      auto member = Member(record, ext[type]);
      if (member.empty()) {
        error = "Invalid EWE filename";
        return false;
      }
      switch (type) {
        case 3:
          parsed.bank = member;
          continue;
        case 5:
          parsed.patterns = member;
          continue;
        case 6:
          parsed.palettes = member;
          continue;
        case 10:
          parsed.waves = member;
          continue;
        case 11:
          parsed.next = member;
          continue;
      }
      if (type <= 2) {
        auto star = member.find('*');
        for (int frame = 0; frame < 100; ++frame) {
          std::string file = member;
          if (star != std::string::npos)
            file.replace(star, 1, std::string(1, char('0' + frame / 10)) + char('0' + frame % 10));
          auto bytes = ReadAtariAsset(dir, file);
          if (bytes.empty() && frame > 0) break;
          KmlPicture pic;
          bool ok = false;
          if (type == 0 && bytes.size() >= 32128 && Word(bytes, 2) == 0) ok = Picture(bytes, 4, 128, 0, pic);
          if (type == 1 && bytes.size() >= 32034 && Word(bytes, 0) == 0) ok = Picture(bytes, 2, 34, 0, pic);
          if (type == 2 && bytes.size() >= 36) {
            auto magic = Long(bytes, 0);
            if (magic == 0x77387d0e || magic == 0x2112baaa)
              ok = Picture(bytes, 4, 36, magic == 0x77387d0e, pic);
          }
          if (!ok || parsed.frames.size() >= 200) {
            error = "Could not load VSEQ picture " + file;
            return false;
          }
          parsed.frames.push_back(std::move(pic));
          if (star == std::string::npos) break;
        }
        continue;
      }
      auto bytes = ReadAtariAsset(dir, member);
      bool ok = false;
      if (type == 4 && bytes.size() == 256000) {
        auto& map = parsed.maps.emplace_back();
        for (int p = 0; p < 64000; ++p) {
          int x = int16_t(Word(bytes, 2 * p)), y = int16_t(Word(bytes, 128000 + 2 * p));
          if (x != p % 320 || y != p / 320) map.emplace(p, SDL_Point{x, y});
        }
        ok = true;
      } else if (type == 7 && bytes.size() == 32000) {
        for (int track = 0; track < 8; ++track) {
          size_t base = track * 4000;
          int ch = Word(bytes, base + 4) - 1;
          if (ch < 0 || ch >= 8) continue;
          for (size_t p = base + 6; p + 6 <= base + 3996; p += 6) {
            auto time = Long(bytes, p);
            if (time >= 0x80000000) break;
            int program = bytes[p + 5] - 1;
            if (program >= 0 && program < 128)
              parsed.sequence.push_back({time, program, ch, int8_t(bytes[p + 4])});
          }
        }
        std::stable_sort(parsed.sequence.begin(), parsed.sequence.end(),
                         [](auto& a, auto& b) { return a.time < b.time; });
        ok = true;
      } else if (type == 8 && bytes.size() >= 8002 && bytes.size() == 2 + size_t(Word(bytes, 0)) * 32000) {
        parsed.stash = std::move(bytes);
        ok = true;
      } else if (type == 9 && bytes.size() == 16 * 160) {
        for (int bank = 0; bank < 16; ++bank) {
          size_t base = bank * 160;
          auto& g = parsed.globals[bank];
          g.trailback = std::clamp<int>(Word(bytes, base + 2), 0, 511);
          g.paint = Word(bytes, base + 8);
          g.rest = Word(bytes, base + 10);
          g.windows.clear();
          for (int j = 0; j < 16; ++j) {
            auto at = base + 16 + 2 * j;
            int w = int16_t(Word(bytes, at));
            if (w < 0) break;
            g.windows.push_back({int16_t(Word(bytes, at + 64)), int16_t(Word(bytes, at + 96)), w,
                                 int16_t(Word(bytes, at + 32))});
          }
        }
        ok = true;
      }
      if (!ok) {
        error = "Could not read " + member;
        return false;
      }
    }
  *this = std::move(parsed);
  return true;
}
bool KmlMedia::Unpack(int frame, KmlPicture& pic) const {
  if (frame < 0 || frame >= 1999 || stash.size() < 8002) return false;
  uint32_t first = Long(stash, 2 + frame * 4), end = Long(stash, 6 + frame * 4);
  if (first < 8000 || end > stash.size() - 2 || end <= first || end - first < 34) return false;
  auto b = Bytes(stash).subspan(first + 2, end - first);
  return Picture(b, 2, 34, Word(b, 0) ? 2 : 0, pic);
}
}  // namespace trip_native
