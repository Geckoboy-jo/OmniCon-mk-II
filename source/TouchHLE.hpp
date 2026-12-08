#pragma once

#include "ConsoleLaunchers.hpp"

class TouchHLEConsoleLauncher final : public ConsoleLauncher {
public:
  bool launch(const std::string &contentPath) const override;
};
