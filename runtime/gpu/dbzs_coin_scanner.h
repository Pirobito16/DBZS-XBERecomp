#pragma once
// DBZ Sagas v6: one-click confirmed Z Coin address plus v5 guest-memory scanner.
// All operations occur on the UI/render thread. Only committed, readable guest pages
// are read, using ReadProcessMemory so a bad candidate cannot access-violate the host.
// No guest data is modified unless the user explicitly enables Freeze.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <windows.h>
#include <imgui.h>
#include "kernel/kernel.h"

namespace dbzs_coin_scanner {

struct Range { uint32_t first, last; };
inline constexpr Range kRanges[] = {
    {0x00010000u, 0x10000000u}, // XBE image and game heap
    {0x80000000u, 0x84000000u}, // physical memory
    {0xB0000000u, 0xB1000000u}, // additional system heap
};
inline constexpr std::size_t kMaxMatches = 2000000;
inline constexpr uint32_t kPageBytes = 4096;
// Confirmed by an in-game 32-bit value test in this particular game build.
// This is a guest virtual address, NOT a Windows process absolute address.
inline constexpr uint32_t kVerifiedCoinAddress = 0x003182A8u;

struct State {
    bool quickFreeze = false;
    uint32_t quickAmount = 9999;
    bool quickReadable = false;
    uint32_t quickLive = 0;
    std::string quickMessage;
    int observed = 1;
    int bytes = 4;
    uint32_t searchValue = 1;
    int searchBytes = 4;
    int mode = 0;           // 0 idle, 1 full scan, 2 filter
    int rangeIndex = 0;
    uint32_t cursor = kRanges[0].first;
    std::size_t filteredIndex = 0;
    std::vector<uint32_t> matches;
    std::vector<uint32_t> oldMatches;
    std::string status = "Start with value 1; collect another coin, then filter for 2.";
    bool truncated = false;
    std::size_t checked = 0;
    uint32_t selected = 0;
    bool freeze = false;
    uint32_t freezeValue = 9999;
    bool liveValid = false;
    uint32_t liveValue = 0;
};
inline State& S() { static State s; return s; }

inline bool ReadAt(uint32_t addr, int width, uint32_t& result) {
    if (!kernel::g_base || (width != 2 && width != 4) ||
        uint64_t(addr) + uint32_t(width) > 0x100000000ULL) return false;
    uint8_t data[4]{};
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), kernel::g_base + addr, data,
                           SIZE_T(width), &got) || got != SIZE_T(width)) return false;
    result = 0;
    std::memcpy(&result, data, SIZE_T(width));
    return true;
}

inline bool WriteAt(uint32_t addr, int width, uint32_t value) {
    if (!kernel::g_base || (width != 2 && width != 4) ||
        uint64_t(addr) + uint32_t(width) > 0x100000000ULL) return false;
    SIZE_T wrote = 0;
    return WriteProcessMemory(GetCurrentProcess(), kernel::g_base + addr, &value,
                              SIZE_T(width), &wrote) && wrote == SIZE_T(width);
}

inline void BeginSearch(int kind) {
    State& s = S();
    if (!kernel::g_base) { s.status = "Guest memory is not initialized."; return; }
    if (s.mode) { s.status = "Previous search is still running."; return; }
    if (kind == 2 && s.matches.empty()) { s.status = "No candidates yet. Use New search."; return; }
    s.searchValue = uint32_t(std::clamp(s.observed, 0, 99999999));
    s.searchBytes = s.bytes;
    s.mode = kind;
    s.checked = 0;
    s.truncated = false;
    s.freeze = false;
    s.selected = 0;
    if (kind == 1) {
        s.oldMatches.clear();
        s.matches.clear();
        s.rangeIndex = 0;
        s.cursor = kRanges[0].first;
        s.status = "Scanning readable Xbox memory (incrementally)...";
    } else {
        s.oldMatches.swap(s.matches);
        s.matches.clear();
        s.filteredIndex = 0;
        s.status = "Filtering previous results...";
    }
}

inline void FinishSearch() {
    State& s = S();
    s.mode = 0;
    s.oldMatches.clear();
    s.status = std::to_string(s.matches.size()) + " candidate address(es).";
    if (s.truncated) s.status += " Result cap hit: address may be missing. Restart with a rarer value.";
    if (s.matches.empty()) s.status += " Try a new search after another in-game change.";
    if (s.matches.size() == 1) s.status += " Select the address and verify its live value.";
}

// Memory scanning is spread over frames to avoid one long render stall.
inline void Tick() {
    State& s = S();
    if (!kernel::g_base) return;

    // Fast path: do not require a memory scan each time the executable starts.
    // Never write before the user explicitly enables the checkbox.
    s.quickReadable = ReadAt(kVerifiedCoinAddress, 4, s.quickLive);
    if (!s.quickReadable) {
        s.quickFreeze = false;
    } else if (s.quickFreeze) {
        // Stop rather than overwrite memory that no longer resembles a coin balance.
        if (s.quickLive > 99999999u) {
            s.quickFreeze = false;
            s.quickMessage = "Unexpected value at address; one-click freeze disabled.";
        } else if (!WriteAt(kVerifiedCoinAddress, 4, s.quickAmount)) {
            s.quickFreeze = false;
            s.quickMessage = "Memory write failed; one-click freeze disabled.";
        }
    }

    if (s.selected) {
        s.liveValid = ReadAt(s.selected, s.searchBytes, s.liveValue);
        if (!s.liveValid) s.freeze = false;
        if (s.liveValid && s.freeze) {
            uint32_t amount = std::min(s.freezeValue, 99999999u);
            if (!WriteAt(s.selected, s.searchBytes, amount)) {
                s.freeze = false;
                s.status = "Freeze write failed; disabled for safety.";
            }
        }
    }

    if (s.mode == 1) {
        // At most 256 pages (1 MB) per frame. Most pages are reserved/uncommitted.
        for (int pages = 0; pages < 256 && s.mode == 1; ++pages) {
            if (s.rangeIndex >= int(sizeof(kRanges) / sizeof(kRanges[0]))) {
                FinishSearch(); break;
            }
            Range range = kRanges[s.rangeIndex];
            if (s.cursor >= range.last) {
                ++s.rangeIndex;
                if (s.rangeIndex < int(sizeof(kRanges) / sizeof(kRanges[0])))
                    s.cursor = kRanges[s.rangeIndex].first;
                continue;
            }
            uint32_t page = s.cursor;
            s.cursor += kPageBytes;
            ++s.checked;
            uint8_t data[kPageBytes];
            SIZE_T got = 0;
            // An unreadable or decommitted page fails cleanly here.
            if (!ReadProcessMemory(GetCurrentProcess(), kernel::g_base + page,
                                   data, sizeof(data), &got) || got != sizeof(data)) continue;
            for (uint32_t off = 0; off + uint32_t(s.searchBytes) <= kPageBytes; off += uint32_t(s.searchBytes)) {
                uint32_t value = 0;
                std::memcpy(&value, data + off, SIZE_T(s.searchBytes));
                if (value == s.searchValue) {
                    s.matches.push_back(page + off);
                    if (s.matches.size() >= kMaxMatches) {
                        s.truncated = true;
                        FinishSearch(); break;
                    }
                }
            }
        }
    } else if (s.mode == 2) {
        // Filter in batches to avoid repeatedly reading large numbers of candidates per frame.
        for (int n = 0; n < 4000 && s.filteredIndex < s.oldMatches.size(); ++n) {
            uint32_t candidate = s.oldMatches[s.filteredIndex++];
            uint32_t value = 0;
            if (ReadAt(candidate, s.searchBytes, value) && value == s.searchValue)
                s.matches.push_back(candidate);
        }
        if (s.filteredIndex == s.oldMatches.size()) FinishSearch();
    }
}

inline void DrawUi() {
    State& s = S();
    ImGui::Separator();
    ImGui::TextUnformatted("Z Coins - one-click (v6)");
    ImGui::TextDisabled("Verified guest address: 0x003182A8 (your current XBE)");
    if (s.quickReadable) ImGui::Text("Live Z Coins: %u", s.quickLive);
    else ImGui::TextDisabled("Coin address is not currently readable");
    ImGui::SetNextItemWidth(120.f);
    int quickWanted = int(s.quickAmount);
    if (ImGui::InputInt("Set coins to##quick", &quickWanted))
        s.quickAmount = uint32_t(std::clamp(quickWanted, 0, 99999999));
    if (!s.quickReadable) ImGui::BeginDisabled();
    if (ImGui::Checkbox("Infinite Z Coins - one click", &s.quickFreeze) && s.quickFreeze)
        s.freeze = false; // Only one freeze mode may write to the game.
    if (!s.quickReadable) ImGui::EndDisabled();
    if (!s.quickMessage.empty()) ImGui::TextWrapped("%s", s.quickMessage.c_str());
    ImGui::TextDisabled("Use a backed-up save; may need re-verification after game updates.");

    // DBZS_MENU_CLEANUP_V56: quick coin controls only.

}
} // namespace dbzs_coin_scanner
