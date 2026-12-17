#pragma once

#include "ConsoleLaunchers.hpp"

constexpr const char *kAndroidStoreId = "ANDROIDSTORE";

class AndroidConsoleLauncher final : public ConsoleLauncher {
public:
  static bool isAppId(const std::string &contentPath);
  bool launch(const std::string &contentPath) const override;
};
