#include "Xbox360Content.hpp"

#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

namespace xbox360 {
namespace {

bool buildHeader(const Package &package, std::array<unsigned char, 0x14c> &out,
                 std::string &error) {
  std::array<unsigned char, 0x511> source{};
  std::ifstream in(package.path, std::ios::binary);
  in.read(reinterpret_cast<char *>(source.data()), source.size());
  if (static_cast<size_t>(in.gcount()) != source.size()) {
    error = "Truncated Xbox 360 package header: " + package.path.string();
    return false;
  }
  auto word = [&](size_t offset) {
    return (static_cast<uint32_t>(source[offset]) << 24) |
           (static_cast<uint32_t>(source[offset + 1]) << 16) |
           (static_cast<uint32_t>(source[offset + 2]) << 8) |
           static_cast<uint32_t>(source[offset + 3]);
  };
  auto putWord = [&](size_t offset, uint32_t value) {
    out[offset] = static_cast<unsigned char>(value >> 24);
    out[offset + 1] = static_cast<unsigned char>(value >> 16);
    out[offset + 2] = static_cast<unsigned char>(value >> 8);
    out[offset + 3] = static_cast<unsigned char>(value);
  };
  putWord(0, 1);
  putWord(4, package.type);
  putWord(0x140, package.titleId);
  for (size_t i = 0; i < 0xfe; i += 2) {
    if (!source[0x411 + i] && !source[0x412 + i])
      break;
    out[8 + i] = source[0x411 + i];
    out[9 + i] = source[0x412 + i];
  }
  const std::string name = package.path.filename().string();
  std::copy(name.begin(), name.end(), out.begin() + 0x108);
  uint32_t license = 0;
  for (size_t i = 0; i < 16; ++i) {
    const size_t offset = 0x22c + i * 0x10;
    if (word(offset + 12))
      license |= word(offset + 8);
  }
  std::memcpy(out.data() + 0x148, &license, sizeof(license));
  return true;
}

bool extractPackage(const fs::path &package, const fs::path &directory,
                    std::string &error) {
  const char *home = std::getenv("HOME");
  std::string executable = "xv-stfs";
  if (home && *home) {
    for (const char *relative :
         {".local/share/omnicon/stfs-venv/bin/xv-stfs", ".local/bin/xv-stfs"}) {
      const fs::path candidate = fs::path(home) / relative;
      if (access(candidate.c_str(), X_OK) == 0) {
        executable = candidate.string();
        break;
      }
    }
  }
  const std::string input = fs::absolute(package).string();
  const std::string output = fs::absolute(directory).string();
  const pid_t pid = fork();
  if (pid < 0) {
    error = "Could not start STFS extractor: " + std::string(strerror(errno));
    return false;
  }
  if (pid == 0) {
    execlp(executable.c_str(), executable.c_str(), "extract", input.c_str(),
           output.c_str(), static_cast<char *>(nullptr));
    _exit(127);
  }
  int status = 0;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR) {
      error =
          "Could not wait for STFS extractor: " + std::string(strerror(errno));
      return false;
    }
  }
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    if (WIFEXITED(status) && WEXITSTATUS(status) == 127)
      error = "STFS extractor missing; run scripts/install_deps.sh "
              "--xbox360-content.";
    else
      error = "STFS extraction failed for " + package.string() +
              "; see the extractor error above.";
    return false;
  }
  return true;
}

bool absent(const fs::path &path, std::string &error) {
  std::error_code ec;
  const auto status = fs::symlink_status(path, ec);
  if (ec && ec != std::errc::no_such_file_or_directory) {
    error = "Could not inspect Xenia content: " + ec.message();
    return false;
  }
  if (fs::exists(status) || fs::is_symlink(status)) {
    error = "Xenia content already exists and will not be overwritten: " +
            path.string();
    return false;
  }
  return true;
}

bool writeHeader(const fs::path &path,
                 const std::array<unsigned char, 0x14c> &header,
                 std::string &error) {
  const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
  if (fd < 0) {
    error = "Could not create Xenia content header " + path.string() + ": " +
            strerror(errno);
    return false;
  }
  size_t written = 0;
  while (written < header.size()) {
    const ssize_t count =
        write(fd, header.data() + written, header.size() - written);
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0) {
      error = "Could not write Xenia content header " + path.string() + ": " +
              strerror(errno);
      close(fd);
      return false;
    }
    written += static_cast<size_t>(count);
  }
  if (close(fd) != 0) {
    error = "Could not finish Xenia content header " + path.string() + ": " +
            strerror(errno);
    return false;
  }
  return true;
}

bool publishDirectory(const fs::path &staging, const fs::path &directory,
                      std::string &error) {
  if (syscall(SYS_renameat2, AT_FDCWD, staging.c_str(), AT_FDCWD,
              directory.c_str(), RENAME_NOREPLACE) == 0)
    return true;
  const int failure = errno;
  if (failure != EINVAL && failure != ENOSYS && failure != EOPNOTSUPP) {
    error = "Could not install Xenia content without overwriting existing "
            "files: " +
            std::string(strerror(failure));
    return false;
  }
  std::error_code ec;
  if (!fs::create_directory(directory, ec)) {
    error = "Could not reserve Xenia content directory " + directory.string() +
            (ec ? ": " + ec.message() : ": it already exists");
    return false;
  }
  fs::copy(staging, directory, fs::copy_options::recursive, ec);
  if (ec) {
    error = "Could not copy Xenia content: " + ec.message() +
            ". Partial content was left at " + directory.string() + ".";
    return false;
  }
  fs::remove_all(staging, ec);
  if (ec) {
    error = "Could not remove temporary directory " + staging.string() + ": " +
            ec.message();
    return false;
  }
  return true;
}

} // namespace

bool installAddons(const fs::path &root, const fs::path &contentRoot,
                   const fs::path &gamePath, std::string &error) {
  std::vector<Package> packages;
  if (!findAddonsForGame(root, gamePath, packages, error))
    return false;
  Package game;
  const bool haveGameId = readPackage(gamePath, game) && game.titleId;
  for (const auto &package : packages) {
    if (haveGameId && package.titleId != game.titleId) {
      error = "Add-on title ID " + hexWord(package.titleId) +
              " does not match game title ID " + hexWord(game.titleId) + ".";
      return false;
    }
    if (package.path.filename().string().size() > 42) {
      error = "Add-on package filename exceeds Xenia's 42-byte limit: " +
              package.path.filename().string();
      return false;
    }
  }

  for (const auto &package : packages) {
    std::string installedError;
    if (verifyInstalledAddons(package.path, contentRoot, gamePath,
                              installedError))
      continue;
    const fs::path title =
        contentRoot / "0000000000000000" / hexWord(package.titleId);
    const fs::path directory =
        title / hexWord(package.type) / package.path.filename();
    const fs::path headerPath = title / "Headers" / hexWord(package.type) /
                                (package.path.filename().string() + ".header");
    if (!absent(directory, error) || !absent(headerPath, error))
      return false;
    std::array<unsigned char, 0x14c> header{};
    if (!buildHeader(package, header, error))
      return false;
    std::error_code ec;
    fs::create_directories(directory.parent_path(), ec);
    if (!ec)
      fs::create_directories(headerPath.parent_path(), ec);
    if (ec) {
      error = "Could not create Xenia content directories: " + ec.message();
      return false;
    }
    std::string pattern =
        (directory.parent_path() / ".omnicon-stfs-XXXXXX").string();
    std::vector<char> temp(pattern.begin(), pattern.end());
    temp.push_back('\0');
    if (!mkdtemp(temp.data())) {
      error = "Could not create STFS extraction directory: " +
              std::string(strerror(errno));
      return false;
    }
    const fs::path staging(temp.data());
    if (!extractPackage(package.path, staging, error)) {
      fs::remove_all(staging, ec);
      if (ec)
        error += " Could not remove temporary directory " + staging.string() +
                 ": " + ec.message();
      return false;
    }
    if (!publishDirectory(staging, directory, error)) {
      fs::remove_all(staging, ec);
      if (ec)
        error += " Could not remove temporary directory " + staging.string() +
                 ": " + ec.message();
      return false;
    }
    if (!writeHeader(headerPath, header, error)) {
      error += " Extracted content was left at " + directory.string() + ".";
      return false;
    }
  }
  return true;
}
} // namespace xbox360
