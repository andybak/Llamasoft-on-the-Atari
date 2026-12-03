#include "kml.h"
#include <algorithm>
#include <cmath>
#include <numbers>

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
        v[i] = ptr ? *ptr : int(a & 16383) - ((a >> 14 == 0 && (a & 8192)) ? 16384 : 0);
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
          v[1] = a > 0 ? int(random_() % a) : 0;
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
          double s = std::sin(angle(v[4])), c = std::cos(angle(v[4]));
          v[5] = v[2] + int((a - v[2]) * c - (b - v[3]) * s);
          v[6] = v[3] + int((a - v[2]) * s + (b - v[3]) * c);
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
          if (!((op == IFEQUAL && a == b) || (op == IFNOT_EQUAL && a != b) || (op == IFLESS_THAN && b < a) ||
                (op == IFGREATER_THAN && b > a) || (op == IFPOSITIVE && a >= 0) || (op == IFMINUS && a < 0)))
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
