"""The storage buffer pass's legacy base search keeps to the 64-bit pointer the address's high half pairs with (issue #9).

TotK's Depths terrain pulls its vertices from memory in its vertex stages (c77578b3eaadee11 and its kin): the address is
c6's 64-bit pointer plus 32-bit offsets read from c16, low = c6.lo + (c16[0] + i * 4), high = c6.hi + the carry. The legacy
search (Track, a breadth-first search visiting the right-most addend first) met c16[0] before c6's word and took that
offset for the base: the storage buffer was bound at 0xe8000000e4000, no buffer, every vertex read 0, the terrain drew no
triangle and the Depths ground stayed black under its grass. PreferPairedPointer takes instead the one summed word whose
next word is summed into the high half, and leaves the search's base alone when it is such a pointer itself, when no word
pairs, or when two do.

Track, BreadthFirstSearch, ForEachSummedWord, CbufWord, PreferPairedPointer and the pass's small structs are cut from the
real sources and compiled against a stand-in IR.
python -I -B tests/test_storage_buffer_paired.py [--cxx clang++]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import between, block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]   # (the runner's own C++ compiler)

ROOT = Path(__file__).resolve().parents[1]
EDEN = ROOT / "gpu" / "vk" / "eden" / "shader_recompiler"

PRELUDE = r'''#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <compare>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <queue>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <vector>
#include <algorithm>
#include <boost/container/flat_set.hpp>
#include <boost/container/small_vector.hpp>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s32 = std::int32_t;
using boost::container::flat_set;
using boost::container::small_vector;
namespace Common {
template <typename T> constexpr bool IsAligned(T value, std::size_t alignment) { return (value & (alignment - 1)) == 0; }
}
namespace Shader::IR {   // (a stand-in for the IR: what the searches use of it)
enum class Opcode { GetCbufU32, GetCbufU32x2, IAdd32, ShiftLeftLogical32, SelectU32, ULessThan, LoadGlobal32,
                    LoadGlobal64, CompositeExtractU32x2, Phi };
enum class Type { Void, U1, U32, U64 };
class Inst;
class Value {
public:
    Value() = default;
    Value(Inst* i) : inst_{i} {}
    explicit Value(u32 v) : imm_{true}, value_{v} {}
    bool IsImmediate() const { return imm_; }
    Inst* InstRecursive() const { return inst_; }
    u32 U32() const { return value_; }
private:
    Inst* inst_{};
    bool imm_{};
    u32 value_{};
};
using U32 = Value;
class Inst {
public:
    Inst(Opcode op, Type type, std::vector<Value> args) : op_{op}, type_{type}, args_{std::move(args)} {}
    Opcode GetOpcode() const { return op_; }
    IR::Type Type() const { return type_; }
    std::size_t NumArgs() const { return args_.size(); }
    Value Arg(std::size_t i) const { return args_[i]; }
private:
    Opcode op_;
    IR::Type type_;
    std::vector<Value> args_;
};
'''

MIDDLE = r'''
}   // namespace Shader::IR
namespace Shader::Optimization {
namespace IR = Shader::IR;
bool IsGlobalMemory(const IR::Inst& inst) {
    return inst.GetOpcode() == IR::Opcode::LoadGlobal32 || inst.GetOpcode() == IR::Opcode::LoadGlobal64;
}
struct TrackingConditions {   // (ForEachSummedWord asks it about loops' phis only; none here)
    bool IsBackEdge(const IR::Inst*, size_t) const { return false; }
    bool AllowsPhi(const IR::Inst*, size_t) const { return true; }
};
'''

FIXTURE = r'''
}   // namespace Shader::Optimization
using namespace Shader;
using Op = IR::Opcode;
using Ty = IR::Type;
using Optimization::LowAddrInfo;
using Optimization::PreferPairedPointer;
using Optimization::StorageBufferAddr;
using Optimization::Track;
static std::vector<std::unique_ptr<IR::Inst>> pool;
static IR::Inst* mk(Op op, Ty type, std::vector<IR::Value> args) {
    pool.push_back(std::make_unique<IR::Inst>(op, type, std::move(args)));
    return pool.back().get();
}
static IR::Value imm(u32 v) { return IR::Value{v}; }
static IR::Inst* cbuf(u32 index, u32 offset) { return mk(Op::GetCbufU32, Ty::U32, {imm(index), imm(offset)}); }
static IR::Inst* half(IR::Inst* pair, u32 which) { return mk(Op::CompositeExtractU32x2, Ty::U32, {pair, imm(which)}); }
static IR::Inst* add(IR::Value a, IR::Value b) { return mk(Op::IAdd32, Ty::U32, {a, b}); }
static bool is(const std::optional<StorageBufferAddr>& found, u32 index, u32 offset) {
    return found && found->index == index && found->offset == offset;
}
int main() {
    IR::Inst* const vertex_id{mk(Op::GetCbufU32, Ty::U32, {imm(15), imm(52)})};   // (a run-time value; any non-constant)
    IR::Inst* const index4{mk(Op::ShiftLeftLogical32, Ty::U32, {vertex_id, imm(2)})};
    {   // the Depths terrain: low = c6.lo + (i * 4 + c16[0]), high = c6.hi + carry
        IR::Inst* const pointer{mk(Op::GetCbufU32x2, Ty::U32, {imm(6), imm(0)})};
        IR::Inst* const low{add(half(pointer, 0), add(index4, cbuf(16, 0)))};
        IR::Inst* const carry{mk(Op::ULessThan, Ty::U1, {low, half(pointer, 0)})};
        IR::Inst* const high{add(half(pointer, 1), mk(Op::SelectU32, Ty::U32, {carry, imm(1), imm(0)}))};
        const LowAddrInfo addr{.value = IR::Value{low}, .high = IR::Value{high}, .imm_offset = 0};
        const auto tracked{Track(IR::Value{low}, nullptr)};
        CHECK(is(tracked, 16, 0));   // (the search alone takes the offset: what drew no terrain)
        CHECK(is(PreferPairedPointer(addr, tracked), 6, 0));
        // its second buffer: low = c6.lo + (i * 8 + c16[16])
        IR::Inst* const index8{mk(Op::ShiftLeftLogical32, Ty::U32, {vertex_id, imm(3)})};
        IR::Inst* const low2{add(half(pointer, 0), add(index8, cbuf(16, 16)))};
        const LowAddrInfo addr2{.value = IR::Value{low2}, .high = IR::Value{high}, .imm_offset = 0};
        CHECK(is(PreferPairedPointer(addr2, Track(IR::Value{low2}, nullptr)), 6, 0));
    }
    {   // a base that is a pointer itself (two 32-bit reads, c0+0x110 and +0x114) stays, beside another paired one
        IR::Inst* const low{add(cbuf(0, 0x110), add(index4, cbuf(4, 0x20)))};
        IR::Inst* const high{add(cbuf(0, 0x114), cbuf(4, 0x24))};
        const LowAddrInfo addr{.value = IR::Value{low}, .high = IR::Value{high}, .imm_offset = 0};
        CHECK(is(PreferPairedPointer(addr, StorageBufferAddr{.index = 0, .offset = 0x110}), 0, 0x110));
    }
    {   // no word pairs with the high half (an immediate high): the search's base stays
        IR::Inst* const low{add(cbuf(5, 0x60), add(index4, cbuf(16, 0)))};
        const LowAddrInfo addr{.value = IR::Value{low}, .high = imm(0x10), .imm_offset = 0};
        const auto tracked{Track(IR::Value{low}, nullptr)};
        CHECK(is(PreferPairedPointer(addr, tracked), tracked->index, tracked->offset));
    }
    {   // two words pair: ambiguous, the search's base stays
        IR::Inst* const low{add(cbuf(6, 0), add(cbuf(7, 8), cbuf(16, 0)))};
        IR::Inst* const high{add(cbuf(6, 4), cbuf(7, 12))};
        const LowAddrInfo addr{.value = IR::Value{low}, .high = IR::Value{high}, .imm_offset = 0};
        CHECK(is(PreferPairedPointer(addr, StorageBufferAddr{.index = 16, .offset = 0}), 16, 0));
    }
    {   // a c1 word is an offset, never a base, even when it pairs
        IR::Inst* const low{add(cbuf(1, 8), cbuf(16, 0))};
        IR::Inst* const high{cbuf(1, 12)};
        const LowAddrInfo addr{.value = IR::Value{low}, .high = IR::Value{high}, .imm_offset = 0};
        CHECK(is(PreferPairedPointer(addr, StorageBufferAddr{.index = 16, .offset = 0}), 16, 0));
    }
    CHECK(!PreferPairedPointer(LowAddrInfo{.value = imm(0), .high = imm(0), .imm_offset = 0}, std::nullopt));
    std::printf("PASS: the legacy storage buffer search keeps to the pointer the high half pairs with\n");
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default=os.environ.get("CXX") or shutil.which("clang++") and "clang++" or "g++")
    a = p.parse_args()
    bfs_src = (EDEN / "frontend" / "ir" / "breadth_first_search.h").read_text(encoding="utf-8")
    bfs = between(bfs_src, "template <typename Pred, typename Resolve = std::identity>", "} // namespace Shader::IR")
    pass_src = (EDEN / "ir_opt" / "global_memory_to_storage_buffer_pass.cpp").read_text(encoding="utf-8")
    parts = [block(pass_src, "struct StorageBufferAddr {") + ";",
             between(pass_src, "using StorageBufferSet =", "using StorageInstVector"),
             block(pass_src, "struct Bias {") + ";",
             block(pass_src, "bool MeetsBias(const StorageBufferAddr& storage_buffer, const Bias& bias) noexcept {"),
             block(pass_src, "struct LowAddrInfo {") + ";",
             block(pass_src, "std::optional<StorageBufferAddr> Track(const IR::Value& value, const Bias* bias"),
             block(pass_src, "std::optional<StorageBufferAddr> CbufWord(const IR::Inst* inst) {"),
             "template <typename Func>\n" + block(pass_src, "void ForEachSummedWord(const IR::Value& value, Func&& func,"),
             block(pass_src, "std::optional<StorageBufferAddr> PreferPairedPointer(")]
    with tempfile.TemporaryDirectory(prefix="storage-buffer-paired-") as tmp:
        cpp = Path(tmp) / "fixture.cpp"
        exe = Path(tmp) / "fixture"
        cpp.write_text(PRELUDE + bfs + MIDDLE + "\n".join(parts) + FIXTURE, encoding="utf-8")
        subprocess.run([a.cxx, "-std=c++20", "-O1", "-Wno-everything" if "clang" in a.cxx else "-w",
                        "-I" + str(ROOT / "gpu" / "compat"),
                        str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
