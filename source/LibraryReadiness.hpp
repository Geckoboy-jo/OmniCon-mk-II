#pragma once
#include "SystemType.hpp"

#include <atomic>
#include <cstddef>
#include <optional>
#include <string>
#include <sys/types.h>
#include <vector>

enum class ReadinessState {
  Ready,
  NeedsSetup,
  Optional,
  NotChecked,
  Checking,
  Waiting
};
enum class ReadinessAction {
  Documentation,
  SteamAccount,
  EpicAccount,
  ItchAccount,
  RuntimeDependencies
};
inline constexpr size_t kLocalReadinessChecks = 9;

struct ReadinessCheck {
  std::string name;
  ReadinessState state = ReadinessState::NotChecked;
  std::string detail;
  std::string helpUrl;
  std::string setupCommand{};
  bool required = false;
  ReadinessAction action = ReadinessAction::Documentation;
  bool automaticInstall = false;
  std::optional<SystemType> sourceSystem = std::nullopt;
};

std::vector<ReadinessCheck>
checkLibraryReadiness(const std::string &coversDir,
                      const std::atomic<bool> &cancel,
                      std::atomic<size_t> *completed = nullptr);
std::vector<ReadinessCheck>
checkModernConsoleReadiness(const std::vector<SystemType> &systems,
                            const std::atomic<bool> &cancel,
                            std::atomic<size_t> *completed = nullptr);
bool readSetupSeen(bool &seen, std::string &error);
bool rememberSetupSeen(std::string &error);
pid_t startDependencyInstall(std::string &logPath, std::string &error);
