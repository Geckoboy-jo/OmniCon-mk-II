#pragma once

#include "SystemType.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

enum class RetroArchNetplayMode { Host, Join };

struct RetroArchNetplaySession {
  RetroArchNetplayMode mode = RetroArchNetplayMode::Host;
  std::string address;
  uint16_t port = 55435;
};

class RetroArchNetplaySessionScope {
public:
  explicit RetroArchNetplaySessionScope(
      const RetroArchNetplaySession *session) noexcept;
  ~RetroArchNetplaySessionScope();

  RetroArchNetplaySessionScope(const RetroArchNetplaySessionScope &) = delete;
  RetroArchNetplaySessionScope &
  operator=(const RetroArchNetplaySessionScope &) = delete;

  static const RetroArchNetplaySession *current() noexcept;

private:
  const RetroArchNetplaySession *previous_;
};

bool parseRetroArchNetplayAddress(const std::string &input,
                                  std::string &address, uint16_t &port);
void appendRetroArchNetplayArguments(std::vector<std::string> &arguments,
                                     const RetroArchNetplaySession &session);
bool supportsRetroArchNetplay(SystemType system);

struct FreeOnlineServiceGuide {
  const char *name;
  const char *url;
};

std::optional<FreeOnlineServiceGuide> freeOnlineServiceGuide(SystemType system);
