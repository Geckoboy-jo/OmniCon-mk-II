#pragma once

#include "ConsoleLaunchers.hpp"

class PS5ConsoleLauncher final : public ConsoleLauncher {
public:
  bool launch(const std::string &contentPath) const override;
  bool launch(const std::string &contentPath, int readyFd) const;
};
