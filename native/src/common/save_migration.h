#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace heroes {
// Only upgrade a file whose entire payload authenticates under the old PC key.
// The payload itself is never changed, and a retail-signed file is unchanged.
bool UpgradeLegacySignature(std::span<uint8_t> file, const uint8_t title_key[16]);
struct SaveMigrationResult { unsigned migrated = 0, errors = 0; };
SaveMigrationResult MigrateLegacySaves(const std::filesystem::path& hdd,
    const std::filesystem::path& backup_root, const uint8_t title_key[16]);
}
