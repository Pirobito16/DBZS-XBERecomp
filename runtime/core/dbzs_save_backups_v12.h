#pragma once
// DBZS Unified v12: backups of EXISTING Xbox save files, not emulator savestates.
// All filesystem paths derive from the executable's HDD directory, never the user's Xbox assets.
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>
namespace dbzs_v12_save {
namespace fs = std::filesystem;
inline constexpr const char* kTitleId = "4947007a";
inline fs::path Saves(const fs::path& hdd) { return hdd / "E" / "UDATA" / kTitleId; }
inline fs::path Backups(const fs::path& hdd) { return hdd.parent_path() / "DBZS_SaveBackups"; }
inline bool SafeName(const std::string& s) {
    if (s.empty() || s.size() > 40) return false;
    for (char c : s) if (!((c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}
inline std::string Timestamp() {
    auto now = std::chrono::system_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
    std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif
    std::ostringstream os;
    os << std::put_time(&tm, "%Y%m%d_%H%M%S") << '_' << std::setw(3) << std::setfill('0') << ms;
    return os.str();
}
inline bool HasGameSave(const fs::path& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
         it != end && !ec; it.increment(ec)) {
        if (it->is_regular_file(ec) && it->path().extension() == ".sav") return true;
    }
    return false;
}
inline bool Backup(const fs::path& hdd, std::string& message) {
    const fs::path source = Saves(hdd);
    if (!HasGameSave(source)) { message = "No .sav found. Save normally in the game first."; return false; }
    const fs::path root = Backups(hdd);
    const std::string stamp = Timestamp();
    const fs::path dest = root / stamp;
    std::error_code ec;
    fs::create_directories(root, ec);
    if (ec) { message = "Cannot create backup directory: " + ec.message(); return false; }
    fs::copy(source, dest, fs::copy_options::recursive, ec);
    if (ec) { fs::remove_all(dest, ec); message = "Backup failed: " + ec.message(); return false; }
    std::ofstream latest(root / "latest.txt", std::ios::trunc);
    if (!latest) { message = "Backup created, but latest.txt could not be updated."; return true; }
    latest << stamp << '\n';
    message = "Backed up last MANUAL save to DBZS_SaveBackups/" + stamp;
    return true;
}
inline bool Latest(const fs::path& hdd, std::string& name) {
    std::ifstream in(Backups(hdd) / "latest.txt");
    std::getline(in, name);
    return SafeName(name) && HasGameSave(Backups(hdd) / name);
}
inline bool QueueRestore(const fs::path& hdd, std::string& message) {
    std::string name;
    if (!Latest(hdd, name)) { message = "No usable save backup exists."; return false; }
    std::ofstream marker(Backups(hdd) / "restore_next_launch.txt", std::ios::trunc);
    if (!marker) { message = "Cannot create restore request."; return false; }
    marker << name << '\n';
    message = "Restore queued. EXIT, then relaunch DBZSagas. Current saves will be backed up first.";
    return true;
}
// Call BEFORE the guest reads any save files (kernel::MountDefaults).
inline bool ApplyPending(const fs::path& hdd, std::string& message) {
    const fs::path root = Backups(hdd);
    const fs::path marker = root / "restore_next_launch.txt";
    std::ifstream in(marker);
    if (!in) return false;
    std::string name;
    std::getline(in, name);
    if (!SafeName(name) || !HasGameSave(root / name)) {
        message = "Invalid restore request; ignored.";
        std::error_code ec; fs::remove(marker, ec); return false;
    }
    const fs::path dest = Saves(hdd);
    const fs::path source = root / name;
    const fs::path rollback = root / ("pre_restore_" + Timestamp());
    std::error_code ec;
    if (fs::exists(dest, ec)) {
        fs::rename(dest, rollback, ec);
        if (ec) { message = "Restore cancelled: unable to back up existing saves: " + ec.message(); return false; }
    }
    fs::copy(source, dest, fs::copy_options::recursive, ec);
    if (ec) {
        std::error_code ignored; fs::remove_all(dest, ignored);
        if (fs::exists(rollback, ignored)) fs::rename(rollback, dest, ignored);
        message = "Restore failed, attempted rollback: " + ec.message();
        return false;
    }
    fs::remove(marker, ec);
    message = "Restored saved game from " + name + " before boot.";
    return true;
}
} // namespace dbzs_v12_save
