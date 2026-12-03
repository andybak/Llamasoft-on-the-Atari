#include "kml.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <charconv>
#include <sstream>
#include <bitset>
#include <cctype>

namespace trip_native {
namespace {
struct Definition {
  const char* name;
  int count;
};
constexpr Definition commands[] = {
#define KML_COMMAND(name, count) {#name, count},
#include "kml_commands.inc"
#undef KML_COMMAND
};
using enum KmlOp;
bool Conditional(KmlOp op) { return op == IFEQUAL || (op >= IFNOT_EQUAL && op <= IFMINUS); }
}  // namespace
const char* KmlName(KmlOp op) { return commands[int(op)].name; }

bool KmlBank::Decode(std::span<const uint8_t> bytes, std::string& error) {
  auto fail = [&](const char* message) {
    error = message;
    return false;
  };
  if (bytes.size() != 8916) return fail("Expected an 8916-byte Atari KML bank");
  auto word = [&](int offset) { return int(bytes[offset]) * 256 + bytes[offset + 1]; };
  KmlBank parsed;
  int start = 0;
  if (word(8000) || word(8002)) return fail("Invalid KML program directory");
  for (int i = 0; i < 128; ++i) {
    int entry = 8004 + 4 * i, end = word(entry + 2);
    if (word(entry) || end > 8000 || end < start + 2 || (end & 1) || word(end - 2) != 65535)
      return fail("Invalid KML program boundary");
    auto& program = parsed.programs[i];
    std::vector<int> conditions;
    for (int p = start; p < end - 2;) {
      int code = word(p);
      if (code >= std::size(commands)) return fail("Unknown KML opcode");
      p += 2;
      if (p + 2 * commands[code].count > end - 2) return fail("Truncated KML instruction");
      KmlInstruction ins{static_cast<KmlOp>(code)};
      for (int j = 0; j < commands[code].count; ++j, p += 2) {
        auto arg = word(p);
        if ((arg >> 14 == 1 && (arg & 16383) >= 26) || (arg >> 14 == 2 && (arg & 16383) >= 53))
          return fail("Unknown KML variable");
        ins.args[j] = static_cast<uint16_t>(arg);
      }
      int line = static_cast<int>(program.size());
      if (Conditional(ins.op)) conditions.push_back(line);
      if (ins.op == ELSE || ins.op == ENDIF) {
        if (conditions.empty()) return fail("Unmatched conditional");
        program[conditions.back()].skip = line + 1;
        conditions.pop_back();
        if (ins.op == ELSE) conditions.push_back(line);
      }
      program.push_back(ins);
    }
    if (!conditions.empty()) return fail("Unclosed KML conditional");
    start = end;
  }
  for (int i = 0; i < 100; ++i) {
    parsed.keys[i] = int16_t(word(8516 + 2 * i));
    parsed.channels[i] = int16_t(word(8716 + 2 * i));
    if (parsed.keys[i] >= 128 || (parsed.keys[i] >= 0 && parsed.channels[i] >= 8))
      return fail("Invalid KML key assignment");
  }
  *this = std::move(parsed);
  error.clear();
  return true;
}

void KmlMachine::Stop() { tracks_ = {}; }
void KmlMachine::Start(int program, int channel) {
  if (program < 0 || program >= 128 || channel >= 8) return;
  if (channel < 0) {
    channel = 0;
    while (channel < 8 && Active(channel)) ++channel;
    if (channel == 8) return;
  }
  tracks_[channel] = {};
  tracks_[channel].pc = {program, 0};
}

void KmlMachine::Tick(KmlHost& host) {
  for (int ch = 0; ch < 8; ++ch) {
    auto& t = tracks_[ch];
    if (!Active(ch) || (t.delay > 0 && --t.delay > 0)) continue;
    // Yield long computations cooperatively so even a WAIT-free loop leaves the UI responsive.
    for (int budget = 8192; budget && Active(ch) && !t.delay; --budget) {
      const auto& program = bank.programs[t.pc.program];
      if (t.pc.line >= int(program.size())) {
        t.pc = {};
        break;
      }
      const auto& ins = program[t.pc.line++];
      const auto op = ins.op;
      auto fault = [&](std::string detail) {
        error = "Program " + std::to_string(t.pc.program + 1) + ", " + KmlName(op) + ": " + detail;
        t.pc = {};
      };
      auto variable = [&](uint16_t arg) -> int16_t* {
        if ((arg >> 14) == 1) return &t.local[arg & 16383];
        if ((arg >> 14) == 2) return &system[arg & 16383];
        return nullptr;
      };
      KmlArgs v{};
      const int argc = commands[int(op)].count;
      for (int i = 0; i < argc; ++i) {
        auto a = ins.args[i];
        auto ptr = variable(a);
        int raw = ptr ? *ptr : a;
        v[i] = (raw & 16383) - ((raw & 8192) ? 16384 : 0);
      }
      int out = 0;
      int a = v[0], b = v[1];
      auto angle = [](int n) { return n * (std::numbers::pi / 128); };
      switch (op) {
        case WAIT:
          t.delay = std::max(1, a);
          break;
        case SET:
          v[1] = a;
          out = 2;
          break;
        case ADD:
          v[1] += a;
          out = 2;
          break;
        case SUBTRACT:
          v[1] -= a;
          out = 2;
          break;
        case MULTIPLY:
          v[1] *= a;
          out = 2;
          break;
        case DIVIDE:
        case MOD:
          if (!a) {
            fault("division by zero");
            break;
          }
          v[1] = op == MOD ? b % a : b / a;
          out = 2;
          break;
        case OR:
          v[1] |= a;
          out = 2;
          break;
        case AND:
          v[1] &= a;
          out = 2;
          break;
        case XOR:
          v[1] ^= a;
          out = 2;
          break;
        case NEGATE:
          v[0] = -a;
          out = 1;
          break;
        case XREFLECT:
          v[0] = 319 - a;
          out = 1;
          break;
        case YREFLECT:
          v[0] = 199 - a;
          out = 1;
          break;
        case RND:
          v[1] = (int(static_cast<int16_t>(random_())) * a) >> 16;
          out = 2;
          break;
        case TWEEN:
          v[4] = v[3] >= v[2] ? b
                 : v[3] <= 1  ? a
                              : a + int(((int64_t(b - a) * 256 / (v[2] - 1)) * (v[3] - 1)) >> 8);
          out = 16;
          break;
        case SCALE:
          if (!b) {
            fault("zero range");
            break;
          }
          v[3] = a * v[2] / b;
          out = 8;
          break;
        case SINE:
        case COSINE:
          v[2] = (int(127 * (op == SINE ? std::sin(angle(a)) : std::cos(angle(a)))) * b) >> 8;
          out = 4;
          break;
        case SPIN: {
          int s = int(std::sin(angle(v[4])) * 16384), c = int(std::cos(angle(v[4])) * 16384);
          v[5] = v[2] + (((a - v[2]) * c) >> 14) - (((b - v[3]) * s) >> 14);
          v[6] = v[3] + (((a - v[2]) * s) >> 14) + (((b - v[3]) * c) >> 14);
          out = 96;
          break;
        }
        case PROJECT: {
          int depth = system[20];
          int z = depth - v[2];
          v[3] = z ? a + a * v[2] / z : 0;
          v[4] = z ? b + b * v[2] / z : 0;
          out = 24;
          break;
        }
        case LOOP:
          if (t.loops.size() >= 16)
            fault("loop stack full");
          else
            t.loops.push_back(t.pc);
          break;
        case FOREVER:
        case UEQUAL:
        case UNEQUAL:
        case ULESS_THAN:
        case UGREATER_THAN:
          if (t.loops.empty()) {
            fault("missing LOOP");
            break;
          }
          if ((op == UEQUAL && b == a) || (op == UNEQUAL && b != a) || (op == ULESS_THAN && b < a) ||
              (op == UGREATER_THAN && b > a))
            t.loops.pop_back();
          else
            t.pc = t.loops.back();
          break;
        case IFEQUAL:
        case IFNOT_EQUAL:
        case IFLESS_THAN:
        case IFGREATER_THAN:
        case IFPOSITIVE:
        case IFMINUS:
          if (!((op == IFEQUAL && a == b) || (op == IFNOT_EQUAL && a != b) || (op == IFLESS_THAN && b <= a) ||
                (op == IFGREATER_THAN && b >= a) || (op == IFPOSITIVE && a >= 0) || (op == IFMINUS && a < 0)))
            t.pc.line = ins.skip;
          break;
        case ELSE:
          t.pc.line = ins.skip;
          break;
        case ENDIF:
          break;
        case PARALLEL:
          if (a >= 1 && a <= 8) Start(b - 1, a - 1);
          break;
        case ROUTINE:
        case JUMP_TO:
          if (a < 1 || a > 128) {
            fault("invalid program");
            break;
          }
          if (op == ROUTINE) {
            if (t.calls.size() >= 18) {
              fault("call stack full");
              break;
            }
            t.calls.push_back(t.pc);
          }
          t.pc = {a - 1, 0};
          break;
        case RETURN:
          if (!t.calls.empty()) {
            t.pc = t.calls.back();
            t.calls.pop_back();
          }
          break;
        case KILLALL:
          Stop();
          break;
        default:
          out = host.Command(op, v, ch);
          if (out < 0) {
            fault("unavailable");
            out = 0;
          }
      }
      for (int i = 0; i < argc; ++i)
        if (out & (1 << i)) {
          if (auto ptr = variable(ins.args[i])) *ptr = static_cast<int16_t>(v[i]);
        }
    }
  }
}
}  // namespace trip_native
namespace trip_native {
namespace {
constexpr std::string_view sysNames[] = {
    "CX",      "CY",       "BUTTONS",  "SVX",       "SVY",    "SVZ",    "ANG_VELOCITY",
    "ROX",     "ROY",      "TRAIL",    "SCLOW",     "SCHIGH", "SCMODE", "SCRATE",
    "INX",     "INY",      "INZ",      "ABS_ANGLE", "INRATE", "ZCLIP",  "PROJECT_DEPTH",
    "PATTERN", "SFX_SIZE", "SFY_SIZE", "GA",        "GB",     "GC",     "GD",
    "GE",      "GF",       "GG",       "GH",        "GI",     "GJ",     "GK",
    "GL",      "GM",       "GN",       "GO",        "GP",     "GQ",     "GR",
    "GS",      "GT",       "GU",       "GV",        "GW",     "GX",     "GY",
    "GZ",      "ROZ",      "AN1",      "AN2"};
bool ParseArg(std::string_view text, uint16_t& out) {
  if (text.size() == 1 && text[0] >= 'A' && text[0] <= 'Z') {
    out = 0x4000 + text[0] - 'A';
    return true;
  }
  for (size_t i = 0; i < std::size(sysNames); ++i)
    if (text == sysNames[i] || (text.size() >= 3 && sysNames[i].starts_with(text))) {
      out = uint16_t(0x8000 + i);
      return true;
    }
  bool bits = text.starts_with("]");
  if (bits || text.starts_with("+")) text.remove_prefix(1);
  int n = 0;
  auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), n, bits ? 2 : 10);
  if (ec != std::errc{} || end != text.data() + text.size() || n < (bits ? 0 : -8192) ||
      n > (bits ? 16383 : 8191))
    return false;
  out = (bits ? 0xc000 : 0) | (n & 16383);
  return true;
}
}  // namespace
std::string KmlBank::Source(int program) const {
  std::string text;
  for (const auto& ins : programs.at(program)) {
    text += KmlName(ins.op);
    for (int i = 0; i < commands[int(ins.op)].count; ++i) {
      text += i ? ", " : " ";
      int a = ins.args[i], n = a & 16383;
      switch (a >> 14) {
        case 0:
          text += std::to_string(n - (n & 8192 ? 16384 : 0));
          break;
        case 1:
          text += char('A' + n);
          break;
        case 2:
          text += sysNames[n];
          break;
        case 3: {
          auto bits = std::bitset<14>(n).to_string();
          auto first = bits.find('1');
          text += "]" + bits.substr(std::min<size_t>(8, first));
          break;
        }
      }
    }
    text += "\r\n";
  }
  return text;
}
bool KmlBank::Encode(std::vector<uint8_t>& bytes, std::string& error) const {
  std::vector<uint8_t> data(8916);
  auto put = [&](int p, int n) {
    data[p] = uint8_t(n >> 8);
    data[p + 1] = uint8_t(n);
  };
  int cursor = 0;
  for (int p = 0; p < 128; ++p) {
    put(8002 + 4 * p, cursor);
    for (auto& ins : programs[p]) {
      int n = commands[int(ins.op)].count;
      if (cursor + 2 * (n + 2) > 8000) {
        error = "The bank exceeds its 8000-byte program space";
        return false;
      }
      put(cursor, int(ins.op));
      cursor += 2;
      for (int i = 0; i < n; ++i) {
        put(cursor, ins.args[i]);
        cursor += 2;
      }
    }
    if (cursor + 2 > 8000) {
      error = "The bank exceeds its 8000-byte program space";
      return false;
    }
    put(cursor, 65535);
    cursor += 2;
  }
  put(8514, cursor);
  for (int i = 0; i < 100; ++i) {
    put(8516 + i * 2, keys[i]);
    put(8716 + i * 2, channels[i]);
  }
  bytes = std::move(data);
  error.clear();
  return true;
}
bool KmlBank::Compile(int p, const std::string& source, std::string& error) {
  std::vector<KmlInstruction> lines;
  std::istringstream input(source);
  std::string line;
  int lineno = 0;
  auto fail = [&](std::string message) {
    error = "Line " + std::to_string(lineno) + ": " + message;
    return false;
  };
  while (std::getline(input, line)) {
    ++lineno;
    if (auto comment = line.find(';'); comment != std::string::npos) line.resize(comment);
    for (char& c : line) c = c == ',' ? ' ' : char(std::toupper(static_cast<unsigned char>(c)));
    std::istringstream words(line);
    std::string word;
    if (!(words >> word)) continue;
    int op = -1;
    for (int i = 0; i < std::size(commands); ++i) {
      std::string_view name = commands[i].name;
      if (name == word) {
        op = i;
        break;
      }
      if (word.size() >= 3 && name.starts_with(word) && op == -1) op = i;
    }
    if (op < 0) return fail("Unknown command " + word);
    KmlInstruction ins{static_cast<KmlOp>(op)};
    for (int i = 0; i < commands[op].count; ++i) {
      if (!(words >> word)) return fail("Missing operand for " + std::string(commands[op].name));
      if (!ParseArg(word, ins.args[i])) return fail("Unknown operand " + word);
    }
    if (words >> word) return fail("Unexpected operand " + word);
    lines.push_back(ins);
  }
  KmlBank edited = *this;
  edited.programs.at(p) = std::move(lines);
  std::vector<uint8_t> bytes;
  if (!edited.Encode(bytes, error)) return false;
  return Decode(bytes, error);
}
}  // namespace trip_native
