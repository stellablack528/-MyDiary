#pragma once

#include <filesystem>

namespace api {
void initializeCapsuleVault(const std::filesystem::path &keyFile, bool existingCapsules);
void registerCapsuleVault();
}
