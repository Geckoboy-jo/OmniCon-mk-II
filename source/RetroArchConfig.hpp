#pragma once

#include <filesystem>
#include <string>

// Copy the shared frontend configuration without overwriting the local login.
bool syncRetroArchFrontendConfig(const std::filesystem::path &source,
                                 const std::filesystem::path &destination,
                                 std::string &error);
