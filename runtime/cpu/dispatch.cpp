#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <unordered_set>
#include <vector>

#include "core/log.h"
#include "cpu/x86_ops.h"
#include "kernel/kernel.h"

#ifdef _WIN32
#include <intrin.h>
#else
#include <x86intrin.h>
#endif

#ifdef _WIN32
// the C runtime functions the game code DLL calls, passed on to the DLLs that have them
#pragma comment(linker, "/EXPORT:memcpy=vcruntime140.memcpy")
#pragma comment(linker, "/EXPORT:memmove=vcruntime140.memmove")
#pragma comment(linker, "/EXPORT:memset=vcruntime140.memset")
#pragma comment(linker, "/EXPORT:__CxxFrameHandler3=vcruntime140.__CxxFrameHandler3")
#pragma comment(linker, "/EXPORT:_CxxThrowException=vcruntime140._CxxThrowException")
#pragma comment(linker, "/EXPORT:sin=ucrtbase.sin")
#pragma comment(linker, "/EXPORT:cos=ucrtbase.cos")
#pragma comment(linker, "/EXPORT:tan=ucrtbase.tan")
#pragma comment(linker, "/EXPORT:atan2=ucrtbase.atan2")
#pragma comment(linker, "/EXPORT:fmod=ucrtbase.fmod")
#pragma comment(linker, "/EXPORT:remainder=ucrtbase.remainder")
#pragma comment(linker, "/EXPORT:sqrt=ucrtbase.sqrt")
#pragma comment(linker, "/EXPORT:sqrtf=ucrtbase.sqrtf")
#pragma comment(linker, "/EXPORT:log2=ucrtbase.log2")
#pragma comment(linker, "/EXPORT:exp2=ucrtbase.exp2")
#pragma comment(linker, "/EXPORT:ldexp=ucrtbase.ldexp")
#pragma comment(linker, "/EXPORT:frexp=ucrtbase.frexp")
#endif

namespace {

std::vector<X86Func*> g_table;  // one slot per code byte
std::vector<bool> g_continuation;
uint32_t g_lo = 0, g_hi = 0;
#ifdef _WIN32
// the recompiled code's tables, exported by the game code DLL
const X86FuncMapping* g_mappings = nullptr;
const uint32_t* g_continuations = nullptr;
uint32_t g_entry = 0;
#else
// the headless harness links them in
const X86FuncMapping* g_mappings = X86FuncMappings;
const uint32_t* g_continuations = X86Continuations;
uint32_t g_entry = X86EntryPoint;
#endif

struct Export {
    const char* name = nullptr;
    kernel::KernelFn fn = nullptr;
    uint32_t data = 0;
};
Export g_exports[400];

}  // namespace

// synthetic guest addresses for kernel functions reached through a pointer
constexpr uint32_t kKernelThunkBase = 0xFE000000;

namespace dispatch {

#ifdef _WIN32
// the game code DLL and its tables; data comes by name, as the delay loaded imports carry only functions
bool Load(const std::filesystem::path& dll) {
    HMODULE m = LoadLibraryW(dll.c_str());
    if (!m) return false;
    g_mappings = reinterpret_cast<const X86FuncMapping*>(GetProcAddress(m, "X86FuncMappings"));
    g_continuations = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "X86Continuations"));
    auto* lo = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "X86CodeBase"));
    auto* hi = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "X86CodeEnd"));
    auto* entry = reinterpret_cast<const uint32_t*>(GetProcAddress(m, "X86EntryPoint"));
    if (!g_mappings || !g_continuations || !lo || !hi || !entry) return false;
    g_lo = *lo;
    g_hi = *hi;
    g_entry = *entry;
    return true;
}
#endif

uint32_t EntryPoint() { return g_entry; }
bool InCode(uint32_t va) { return va >= g_lo && va < g_hi; }

void Init() {
#ifndef _WIN32
    g_lo = X86CodeBase;
    g_hi = X86CodeEnd;
#endif
    g_table.assign(g_hi - g_lo, nullptr);
    size_t n = 0;
    for (const X86FuncMapping* m = g_mappings; m->host; m++, n++)
        if (m->guest >= g_lo && m->guest < g_hi) g_table[m->guest - g_lo] = m->host;
    g_continuation.assign(g_hi - g_lo, false);
    for (const uint32_t* c = g_continuations; *c; c++)
        if (*c >= g_lo && *c < g_hi) g_continuation[*c - g_lo] = true;
    LOGI("dispatch: %zu functions over %08X..%08X", n, g_lo, g_hi);
}

X86Func* Find(uint32_t guest) {
    if (guest >= g_lo && guest < g_hi) return g_table[guest - g_lo];
    return nullptr;
}

// host code the guest may call through a pointer gets an address in this range
constexpr uint32_t kHostThunkBase = 0xFD000000;
static std::vector<X86Func*> g_host_thunks;
static std::mutex g_host_lock;

uint32_t HostThunk(X86Func* fn) {
    std::lock_guard<std::mutex> lock(g_host_lock);
    for (size_t i = 0; i < g_host_thunks.size(); i++)
        if (g_host_thunks[i] == fn) return kHostThunkBase + uint32_t(i) * 4;
    g_host_thunks.push_back(fn);
    return kHostThunkBase + uint32_t(g_host_thunks.size() - 1) * 4;
}

uint32_t KernelThunkAddress(uint32_t ordinal) { return kKernelThunkBase + ordinal * 4; }

}  // namespace dispatch

// DBZS_OBJECT_BOUNDARY_V35: observational F7 trace; no guest writes.
#ifdef _WIN32
namespace {
struct DBZSObjectProbe {
    std::mutex lock;
    FILE* file = nullptr;
    std::chrono::steady_clock::time_point start{};
    uint64_t lines = 0, events = 0, session = 0;
    uint32_t sequence = 0;
    bool key_down = false;
};
DBZSObjectProbe g_object_probe;
std::atomic<bool> g_object_probe_active{false};

struct DBZSObjectStart {
    std::string state_before;
    bool valid = false, outer = false, arg0_valid = false;
    uint64_t session = 0, begin_id = 0;
    uint32_t caller = 0, target = 0, frame = 0, world = 0, actor = 0;
    uint32_t esp = 0, ecx = 0, edi = 0, arg0 = 0;
    uint32_t channel = UINT32_MAX, animation = 0, active = 0;
    bool script = false;
    uint32_t raw_ms = 0, effective_ms = 0, mode = 0, shift = 0;
    float x = 0, y = 0, z = 0, dt = 0, slow_dt = 0;
};

bool DBZSProbeReadable(uint32_t address, uint32_t bytes) {
    if (!bytes || uint64_t(address) + bytes > (uint64_t(1) << 32)) return false;
    const uint32_t last = uint32_t(uint64_t(address) + bytes - 1) & ~(mem::kPage - 1);
    for (uint32_t page = address & ~(mem::kPage - 1);; page += mem::kPage) {
        if (!mem::IsCommitted(page)) return false;
        if (page == last) return true;
    }
}
bool DBZSProbeRead32(uint32_t address, uint32_t& value) {
    if (!DBZSProbeReadable(address, 4)) return false;
    value = kernel::R32(address);
    return true;
}
float DBZSProbeFloat(uint32_t bits) {
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
bool DBZSProbePosition(uint32_t actor, float& x, float& y, float& z) {
    if (!actor || actor > 0xFFFFFFFFu - 0x3Fu || !DBZSProbeReadable(actor + 0x34u, 12)) return false;
    x = DBZSProbeFloat(kernel::R32(actor + 0x34u));
    y = DBZSProbeFloat(kernel::R32(actor + 0x38u));
    z = DBZSProbeFloat(kernel::R32(actor + 0x3Cu));
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
}
std::string DBZSProbeSnapshot(uint32_t actor, uint32_t active) {
    std::string result;
    result.reserve(9000);
    auto pointer = [](uint32_t p, uint32_t off) {
        uint32_t value = 0;
        if (!p || uint64_t(p) + off + 4 > (uint64_t(1) << 32) ||
            !DBZSProbeRead32(p + off, value)) return uint32_t(0);
        return value;
    };
    auto segment = [&](const char* name, uint32_t address, uint32_t size) {
        char label[64]{};
        std::snprintf(label, sizeof(label), "%s@%08X:", name, address);
        if (!result.empty()) result += '|';
        result += label;
        if (!address || !DBZSProbeReadable(address, size)) { result += "unreadable"; return; }
        constexpr char hex[] = "0123456789ABCDEF";
        for (uint32_t i = 0; i < size; i += 4) {
            const uint32_t word = kernel::R32(address + i);
            for (uint32_t j = 0; j < 4; ++j) {
                const uint32_t byte = (word >> (j * 8)) & 255u;
                result += hex[byte >> 4]; result += hex[byte & 15];
            }
        }
    };
    segment("actor", actor, 0x740u);
    segment("active", active, 0x180u);
    segment("controller", pointer(active, 0x7Cu), 0x630u);
    segment("animation", pointer(actor, 0x80u), 0x150u);
    return result;
}
std::string DBZSProbeScriptSnapshot(uint32_t active,
                                    uint32_t animation, uint32_t channel) {
    std::string out;
    auto read = [](uint32_t p, uint32_t off) {
        uint32_t v = 0;
        if (p && uint64_t(p) + off + 4 <= (uint64_t(1) << 32))
            DBZSProbeRead32(p + off, v);
        return v;
    };
    auto add = [&](const char* name, uint32_t p, uint32_t bytes) {
        char label[64]{};
        std::snprintf(label, sizeof(label), "%s@%08X:", name, p);
        if (!out.empty()) out += '|';
        out += label;
        if (!p || !DBZSProbeReadable(p, bytes)) { out += "unreadable"; return; }
        constexpr char hex[] = "0123456789ABCDEF";
        for (uint32_t i = 0; i < bytes; i += 4) {
            uint32_t word = kernel::R32(p + i);
            for (unsigned j = 0; j < 4; ++j) {
                unsigned b = (word >> (8 * j)) & 255u;
                out += hex[b >> 4]; out += hex[b & 15];
            }
        }
    };
    const uint32_t script = channel < 3 ? read(animation, 0xF0u + 4u * channel) : 0;
    const uint32_t ip = read(script, 0x0Cu);
    // Native OverrideZVel writes active+0x80/+0x84; clip clocks are +0x108 onward.
    add("active", active, 0x90u);
    add("clip", animation && animation <= UINT32_MAX - 0x108u ? animation + 0x108u : 0, 0x3Cu);
    add("script", script, 0x44u);
    add("code", ip >= 4 ? ip - 4 : 0, 0x60u);
    add("stack", read(script, 0x30u), 0x100u);
    add("types", read(script, 0x34u), 0x40u);
    return out;
}
bool DBZSProbeStateOrigin(uint32_t caller) {
    return caller == 0x000A9BC4u || caller == 0x000A9BFCu || caller == 0x000A9DDBu;
}
bool DBZSProbeNestedOrigin(uint32_t caller) {
    // Verified return addresses in the supplied generated/game/x86_recomp.32.cpp.
    switch (caller) {
        case 0x0015D67Bu:  // physics object vtable +0x64
        case 0x0015D6BEu:  // physics object vtable +0x68, dt at ESP+4
        case 0x0015D763u:  // physics object vtable +0x6C
        case 0x0015D795u:  // alternate object +0x6C
        case 0x0015D7AEu:  // object +0x70, remaining dt
        case 0x000A9BC4u:  // selected active state +0x20
        case 0x000A9BFCu:  // selected active state +0x24
        case 0x000A9DDBu:  // selected active state +0x28
        case 0x0015AE12u:  // object vtable +0x38
        case 0x0015AE99u:  // object vtable +0x3C, main-delta substep at ESP+4
        case 0x0015AEF2u:  // object vtable +0x40
        case 0x0015AF10u:  // object vtable +0x34
        case 0x0015BD44u:  // object vtable +0xA8, slow delta at ESP+4
            return true;
        default: return false;
    }
}
void DBZSProbeClose() {
    g_object_probe_active.store(false, std::memory_order_relaxed);
    if (!g_object_probe.file) return;
    std::fclose(g_object_probe.file);
    g_object_probe.file = nullptr;
    LOGR("DBZS v35: capture finished (%llu rows)",
         static_cast<unsigned long long>(g_object_probe.lines));
}
void DBZSProbeHandleHotkey() {
    std::lock_guard<std::mutex> lock(g_object_probe.lock);
    const bool down = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
    const bool pressed = down && !g_object_probe.key_down;
    g_object_probe.key_down = down;
    if (pressed) {
        if (g_object_probe.file) DBZSProbeClose();
        else {
            SYSTEMTIME t{};
            GetLocalTime(&t);
            char path[160]{};
            std::snprintf(path, sizeof(path),
                "dbzs_object_boundary_v35_%04u%02u%02u_%02u%02u%02u_%03u_%03u.csv",
                unsigned(t.wYear), unsigned(t.wMonth), unsigned(t.wDay),
                unsigned(t.wHour), unsigned(t.wMinute), unsigned(t.wSecond),
                unsigned(t.wMilliseconds), ++g_object_probe.sequence);
            g_object_probe.file = std::fopen(path, "w");
            if (g_object_probe.file) {
                std::setvbuf(g_object_probe.file, nullptr, _IOFBF, 128 * 1024);
                g_object_probe.start = std::chrono::steady_clock::now();
                g_object_probe.lines = g_object_probe.events = 0;
                ++g_object_probe.session;
                std::fprintf(g_object_probe.file,
                    "elapsed_ms,callsite,target,frame,dt,actor,x_before,z_before,x_after,z_after,distance,"
                    "kind,world,esp,ecx,edi,arg0_valid,arg0_raw,arg0_float,raw_ms,effective_ms,"
                    "slow_dt,slow_mode,shift,begin_id,end_id,after_valid,y_before,y_after,state_before,state_after,script_channel,opcode_result\n");
                g_object_probe_active.store(true, std::memory_order_relaxed);
                LOGR("DBZS v35: capture started: %s", path);
            } else LOGE("DBZS v35: could not create %s", path);
        }
    }
    if (g_object_probe.file && std::chrono::steady_clock::now() -
        g_object_probe.start >= std::chrono::seconds(6)) DBZSProbeClose();
}
DBZSObjectStart DBZSProbeBefore(X86Context& ctx, uint32_t target) {
    DBZSObjectStart s{};
    uint32_t caller = 0;
    // Guest runtime thread stacks are in 0xD0000000..0xDFFFFFFF; heap task stacks
    // may be elsewhere. Check mapped pages instead of assuming a low address.
    if (!DBZSProbeRead32(ctx.esp, caller)) return s;
    s.outer = caller >= 0x00150FD0u && caller <= 0x0015158Cu;
    s.script = caller == 0x001738D8u;
    if (!s.outer && !s.script && !DBZSProbeNestedOrigin(caller)) return s;
    if (s.outer) DBZSProbeHandleHotkey();
    if (!g_object_probe_active.load(std::memory_order_relaxed)) return s;
    if (!DBZSProbeRead32(0x003163DCu, s.world) || !s.world ||
        s.world > 0xFFFFFFFFu - 0x277u ||
        !DBZSProbeRead32(s.world + 0x244u, s.actor) ||
        !DBZSProbeRead32(s.world + 0x274u, s.frame) ||
        !DBZSProbePosition(s.actor, s.x, s.y, s.z)) return s;
    uint32_t dt = 0, slow = 0;
    if (!DBZSProbeRead32(0x00301984u, dt) || !DBZSProbeRead32(0x00301990u, slow) ||
        !DBZSProbeRead32(0x00301974u, s.raw_ms) ||
        !DBZSProbeRead32(0x00301978u, s.effective_ms) ||
        !DBZSProbeRead32(0x003019A4u, s.mode) ||
        !DBZSProbeRead32(0x003019A8u, s.shift)) return s;
    if (s.script) {
        uint32_t instance = 0, script = 0, ip_slot = 0;
        if (ctx.esp > UINT32_MAX - 15u || s.actor > UINT32_MAX - 0x707u ||
            !DBZSProbeRead32(ctx.esp + 4u, instance) ||
            !DBZSProbeRead32(ctx.esp + 8u, s.channel) || s.channel >= 3 ||
            !DBZSProbeRead32(ctx.esp + 12u, ip_slot) ||
            !DBZSProbeRead32(s.actor + 0x80u, s.animation) || !s.animation || instance != s.animation ||
            s.animation > UINT32_MAX - 0xFBu ||
            !DBZSProbeRead32(s.animation + 0xF0u + 4u * s.channel, script) || !script ||
            uint64_t(script) + 0x0Cu != ip_slot ||
            !DBZSProbeRead32(s.actor + 0x704u, s.active) || !s.active) return s;
        s.state_before = DBZSProbeScriptSnapshot(s.active, s.animation, s.channel);
    }
    if (DBZSProbeStateOrigin(caller)) {
        uint32_t active = 0;
        if (s.actor > 0xFFFFFFFFu - 0x707u ||
            !DBZSProbeRead32(s.actor + 0x704u, active) || !active || active != ctx.ecx) return s;
    }
    if (caller == 0x000A9BFCu && target == 0x000CA170u)
        s.state_before = DBZSProbeSnapshot(s.actor, ctx.ecx);
    s.dt = DBZSProbeFloat(dt);
    s.slow_dt = DBZSProbeFloat(slow);
    s.caller = caller;
    s.target = target;
    s.esp = ctx.esp;
    s.ecx = ctx.ecx;
    s.edi = ctx.edi;
    s.arg0_valid = ctx.esp <= 0xFFFFFFFFu - 7u && DBZSProbeRead32(ctx.esp + 4u, s.arg0);
    std::lock_guard<std::mutex> lock(g_object_probe.lock);
    if (!g_object_probe.file) return s;
    s.session = g_object_probe.session;
    s.begin_id = ++g_object_probe.events;
    s.valid = true;
    return s;
}
void DBZSProbeAfter(const DBZSObjectStart& s, const X86Context* result_ctx = nullptr) {
    if (!s.valid) return;
    float x = std::numeric_limits<float>::quiet_NaN();
    float y = x, z = x;
    uint32_t world = 0, selected = 0;
    const bool after_valid = DBZSProbeRead32(0x003163DCu, world) && world == s.world &&
        DBZSProbeRead32(s.world + 0x244u, selected) && selected == s.actor &&
        DBZSProbePosition(s.actor, x, y, z);
    const float distance = after_valid ? std::hypot(x - s.x, z - s.z) :
        std::numeric_limits<float>::quiet_NaN();
    // Keep every outer call and selected-player object call. For other objects,
    // keep movement/invalid-state rows; discard unchanged rows to limit CSV size.
    if (!s.outer && !s.script && !DBZSProbeStateOrigin(s.caller) && s.ecx != s.actor && after_valid && distance == 0 && y == s.y) return;
    const std::string state_after = !s.state_before.empty() && after_valid ?
        (s.script ? DBZSProbeScriptSnapshot(s.active, s.animation, s.channel) :
                    DBZSProbeSnapshot(s.actor, s.ecx)) : std::string{};
    std::lock_guard<std::mutex> lock(g_object_probe.lock);
    if (!g_object_probe.file || s.session != g_object_probe.session) return;
    const uint64_t end_id = ++g_object_probe.events;
    const uint64_t ms = static_cast<uint64_t>(std::chrono::duration_cast<
        std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_object_probe.start).count());
    std::fprintf(g_object_probe.file,
        "%llu,%08X,%08X,%u,%.9g,%08X,%.9g,%.9g,%.9g,%.9g,%.9g,"
        "%s,%08X,%08X,%08X,%08X,%u,%08X,%.9g,%u,%u,%.9g,%u,%u,%llu,%llu,%u,%.9g,%.9g",
        static_cast<unsigned long long>(ms), s.caller, s.target, s.frame, s.dt, s.actor,
        s.x, s.z, x, z, distance, s.script ? "script" : (s.outer ? "outer" : "object"), s.world, s.esp, s.ecx, s.edi,
        unsigned(s.arg0_valid), s.arg0, DBZSProbeFloat(s.arg0), s.raw_ms, s.effective_ms,
        s.slow_dt, s.mode, s.shift, static_cast<unsigned long long>(s.begin_id),
        static_cast<unsigned long long>(end_id), unsigned(after_valid), s.y, y);
    std::fprintf(g_object_probe.file, ",%s,%s,%u,%08X\n", s.state_before.c_str(), state_after.c_str(),
        s.channel, s.script && result_ctx ? result_ctx->eax : 0u);
    ++g_object_probe.lines;
    if (ms >= 6000 || g_object_probe.lines >= 250000) DBZSProbeClose();
}
}  // namespace
#endif

void x86_icall(X86Context& ctx, uint8_t* base, uint32_t target) {
    ctx.last_icall = target;
    if (target >= g_lo && target < g_hi && g_continuation[target - g_lo]) throw X86Resume{target, ctx.esp};
    if (X86Func* f = dispatch::Find(target)) {
#ifdef _WIN32
        const DBZSObjectStart sample = DBZSProbeBefore(ctx, target);
#endif
        f(ctx, base);
#ifdef _WIN32
        DBZSProbeAfter(sample, &ctx);
#endif
        return;
    }
    if (target >= kKernelThunkBase && target < kKernelThunkBase + 400 * 4) {
        x86_kernel(ctx, base, (target - kKernelThunkBase) / 4);
        return;
    }
    if (target >= dispatch::kHostThunkBase) {
        size_t i = (target - dispatch::kHostThunkBase) / 4;
        X86Func* f = nullptr;
        {
            std::lock_guard<std::mutex> lock(dispatch::g_host_lock);
            if (i < dispatch::g_host_thunks.size()) f = dispatch::g_host_thunks[i];
        }
        if (f) {
            f(ctx, base);
            return;
        }
    }
    uint32_t ret = kernel::R32(ctx.esp);
    LOGE("indirect call to %08X has no recompiled function (return address %08X, esp %08X)", target, ret, ctx.esp);
    LOGE("add 0x%X to [functions] in the image's config/*.toml and rebuild", target);
    x86_trap(ctx, ret, "indirect call to unknown code");
}

void x86_resume(X86Context& ctx, uint8_t* base, const X86Resume& r) {
    ctx.esp = r.esp;
    dispatch::Find(r.target)(ctx, base);
}

void x86_kernel(X86Context& ctx, uint8_t* base, uint32_t ordinal) {
    if (ordinal < 400 && g_exports[ordinal].fn) {
        g_exports[ordinal].fn(ctx, base);
        return;
    }
    LOGE("kernel export %u (%s) is not implemented, return address %08X", ordinal, kernel::ExportName(ordinal),
         kernel::R32(ctx.esp));
    x86_trap(ctx, kernel::R32(ctx.esp), "unimplemented kernel export");
}

namespace kernel {

void RegisterExport(uint32_t ordinal, const char* name, KernelFn fn) {
    g_exports[ordinal].name = name;
    g_exports[ordinal].fn = fn;
}

static uint32_t g_kdata_next = mem::kKernelDataBase + 0x1000;

uint32_t RegisterData(uint32_t ordinal, const char* name, uint32_t size) {
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    if (g_exports[ordinal].data) return g_exports[ordinal].data;
    uint32_t a = (g_kdata_next + 15) & ~15u;
    g_kdata_next = a + ((size + 15) & ~15u);
    g_exports[ordinal].name = name;
    g_exports[ordinal].data = a;
    return a;
}

uint32_t DataAddress(uint32_t ordinal) { return ordinal < 400 ? g_exports[ordinal].data : 0; }
const char* ExportName(uint32_t ordinal) { return ordinal < 400 && g_exports[ordinal].name ? g_exports[ordinal].name : OrdinalName(ordinal); }
bool HasExport(uint32_t ordinal) { return ordinal < 400 && (g_exports[ordinal].fn || g_exports[ordinal].data); }

uint32_t CallGuest(X86Context& ctx, uint32_t fn, const uint32_t* args, size_t count) {
    // the D3D and DirectSound hooks call this several times a draw: no heap, only the registers put back are kept
    struct {
        uint32_t eax, ecx, edx, ebx, esi, edi, ebp;
    } saved{ctx.eax, ctx.ecx, ctx.edx, ctx.ebx, ctx.esi, ctx.edi, ctx.ebp};
    uint32_t esp = ctx.esp;
    for (const uint32_t* p = args + count; p != args;) {
        ctx.esp -= 4;
        W32(ctx.esp, *--p);
    }
    ctx.esp -= 4;
    W32(ctx.esp, 0xFFFFFFF0u);  // never used as a target, calls return through the host stack
    x86_icall(ctx, g_base, fn);
    uint32_t result = ctx.eax;
    ctx.eax = saved.eax;
    ctx.ecx = saved.ecx;
    ctx.edx = saved.edx;
    ctx.ebx = saved.ebx;
    ctx.esi = saved.esi;
    ctx.edi = saved.edi;
    ctx.ebp = saved.ebp;
    ctx.esp = esp;
    return result;
}

}  // namespace kernel

namespace kernel {
// return addresses found on the guest stack, the cheapest way to place a guest event
void LogGuestStack(X86Context& ctx, int words) {
    LOGE("  eax %08X ecx %08X edx %08X ebx %08X esp %08X ebp %08X esi %08X edi %08X", ctx.eax, ctx.ecx, ctx.edx, ctx.ebx,
         ctx.esp, ctx.ebp, ctx.esi, ctx.edi);
    for (int i = 0; i < words; i++) {
        uint32_t a = ctx.esp + uint32_t(i) * 4;
        if (!mem::IsCommitted(a)) break;
        uint32_t v = R32(a);
        if (dispatch::InCode(v)) LOGE("  [esp+%03X] %08X", i * 4, v);
    }
}
}  // namespace kernel

void x86_trap(X86Context& ctx, uint32_t va, const char* what) {
    LOGE("guest trap at %08X: %s", va, what);
    kernel::LogGuestStack(ctx, 64);
    logx::Flush();
#ifdef _WIN32
    __debugbreak();
#endif
    std::abort();
}

uint32_t x86_trace(X86Context& ctx, uint32_t va, uint32_t ret) {
    using kernel::R32;
    if (!ret) {
        ret = R32(ctx.esp);
        LOGI("trace %08X from %08X (%08X, %08X, %08X, %08X) ecx %08X", va, ret, R32(ctx.esp + 4), R32(ctx.esp + 8),
             R32(ctx.esp + 12), R32(ctx.esp + 16), ctx.ecx);
    } else {
        LOGI("trace %08X returned %08X to %08X", va, ctx.eax, ret);
    }
    return ret;
}

void x86_priv(X86Context& ctx, uint32_t va, const char* what) {
    static std::mutex m;
    static std::unordered_set<uint32_t> seen;
    std::lock_guard<std::mutex> lock(m);
    if (seen.insert(va).second) LOGW("privileged instruction %s at %08X ignored", what, va);
    (void)ctx;
}

// the guest measured time against a 733.33 MHz time stamp counter
uint64_t x86_rdtsc() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    auto ns = duration_cast<nanoseconds>(steady_clock::now() - start).count();
    uint64_t sec = uint64_t(ns) / 1000000000ull, rem = uint64_t(ns) % 1000000000ull;
    return sec * 733333333ull + rem * 733333333ull / 1000000000ull;
}

void x86_cpuid(X86Context& ctx) {
    switch (ctx.eax) {
        case 0:
            ctx.eax = 2;
            ctx.ebx = 0x756E6547;  // GenuineIntel
            ctx.edx = 0x49656E69;
            ctx.ecx = 0x6C65746E;
            break;
        case 1:
            ctx.eax = 0x0000068A;  // family 6 model 8, Pentium III Coppermine
            ctx.ebx = 0;
            ctx.ecx = 0;
            ctx.edx = 0x0383F9FF;  // fpu tsc cx8 cmov mmx fxsr sse
            break;
        default:
            ctx.eax = ctx.ebx = ctx.ecx = ctx.edx = 0;
            break;
    }
}
