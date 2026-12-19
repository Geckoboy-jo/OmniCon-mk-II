#pragma once

#include "QueuedDownload.hpp"
#include <condition_variable>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

// Manages a persistent download queue and the on-disk ROM cache.
// - Queue persisted to saves/download_queue.json
// - Downloaded URL→path map persisted to saves/downloaded.json
// - Storage limit and favorites persisted to saves/download_settings.json
// - Configurable cap (default 20 GB); evicts oldest non-favorited downloads
//   when space is needed. Favorited downloads are never evicted; if evicting
//   every other download cannot make room, the download is cancelled.
class DownloadManager {
public:
  static DownloadManager &instance();

  static constexpr long long kDefaultMaxStorageBytes =
      20LL * 1024 * 1024 * 1024; // 20 GB
  // Prefix of the error reported when a download is cancelled because the
  // storage limit cannot be met without deleting favorited games.
  static constexpr const char *kStorageLimitError = "Storage limit reached";

  // Call once at startup.
  void init(const std::string &queuePath, const std::string &romsDir);

  struct Status {
    std::string name;
    long long received = 0;
    // total: 0 unknown, -1 extracting, -2 assembling.
    // While extracting, received is percent or -1 when unknown.
    long long total = 0;
    size_t waiting = 0;
    bool active = false;
  };
  struct Result {
    QueuedDownload entry;
    std::string path;
    std::string resolvedUrl;
    std::string error;
  };

  // Start processing the persisted queue. The callback runs on the worker.
  void startWorker(std::function<void(const Result &)> onComplete = nullptr);
  Status status() const;
  std::vector<Result> takeResults();

  // Add a game to the download queue (no-op if already queued/downloaded).
  void enqueue(const QueuedDownload &entry);
  void enqueueBatch(const std::vector<QueuedDownload> &entries);

  // Remove a game from the queue and delete its local file (if any).
  // The library entry is left intact so the game can be re-downloaded later.
  void dequeue(const std::string &url);

  // Download a specific entry right now, blocking until complete.
  // progress(received, total) is called periodically (total=0 if unknown;
  // total=-1 while extracting (received=percent, or -1 when unknown),
  // total=-2 while assembling parallel ranges).
  // errorOut (optional) receives a failure message, or a cleanup warning
  // when the download succeeded but temporary files could not be removed.
  // resolvedUrlOut (optional) is set to the URL that actually succeeded;
  //   differs from entry.url when an archive.org fallback was used.
  // Returns local ROM path on success, "" on failure.
  std::string
  downloadBlocking(const QueuedDownload &entry,
                   std::function<void(long long, long long)> progress = nullptr,
                   std::string *errorOut = nullptr,
                   std::string *resolvedUrlOut = nullptr);

  // Return local ROM path for a URL, "" if not yet downloaded.
  std::string localPath(const std::string &url) const;
  bool isDownloaded(const std::string &url) const;

  // Download multiple entries concurrently.
  // maxWorkers controls parallel downloads (0 = one per entry).
  // progress(url, received, total) is called from worker threads.
  // Returns url → local path map ("" on failure).
  std::map<std::string, std::string> downloadBatch(
      const std::vector<QueuedDownload> &entries, int maxWorkers = 8,
      std::function<void(const std::string &, long long, long long)> progress =
          nullptr);

  // Flush queue and downloaded map to disk.
  void flush();

  // ── Favorites ──────────────────────────────────────────────────────────
  // Favorited downloads are never evicted to free space. A game is
  // identified by its local ROM path, or by its download URL when the path
  // is not known. Returns false when the game is not a managed download.
  bool setFavorite(const std::string &romPath, const std::string &url,
                   bool favorite);
  bool isFavorite(const std::string &romPath,
                  const std::string &url = "") const;
  std::vector<std::string> favorites() const; // local paths, sorted
  // True when the game is a cached download that can be favorited. Uses only
  // in-memory state (no disk access), so it is cheap enough to call per frame.
  bool isManagedDownload(const std::string &romPath,
                         const std::string &url = "") const;

  // ── Storage allotment ──────────────────────────────────────────────────
  struct StorageInfo {
    long long usedBytes = 0;
    long long maxBytes = 0;
    long long favoriteBytes = 0;
    size_t favoriteCount = 0;
  };
  StorageInfo storageInfo() const;
  long long maxStorageBytes() const;
  // Returns false (and leaves the limit unchanged) for non-positive values.
  bool setMaxStorageBytes(long long bytes);

private:
  DownloadManager() = default;
  ~DownloadManager();
  void workerLoop();
  void loadFromDisk();
  void saveToDisk();
  // reasonOut (optional) receives a user-facing explanation on failure.
  bool ensureSpace(long long neededBytes, std::string *reasonOut = nullptr);
  long long managedBytes(const std::string &path) const;
  bool isFavoritePathLocked(const std::string &path) const;
  std::string extractRom(const std::string &archivePath,
                         const std::string &destDir, bool allowGbaFallback,
                         bool preferPcContent,
                         const std::function<void(long long, long long)>
                             &progress);
  long long usedStorageBytes() const;
  static bool isPcSystem(const std::string &system);
  static bool ensurePcCue(const std::string &path);

  std::string queuePath_;
  std::string downloadedPath_;
  std::string settingsPath_;
  std::string romsDir_;
  long long maxStorageBytes_ = kDefaultMaxStorageBytes;
  std::set<std::string> favorites_; // normalized local paths
  // Normalized urlToLocal_ values; rebuilt lazily after the map changes.
  mutable std::set<std::string> managedPaths_;
  mutable bool managedPathsDirty_ = true;
  std::string cookieFile_;
  std::string runtimeCookieFile_;
  std::vector<QueuedDownload> queue_;
  std::map<std::string, std::string> urlToLocal_; // url → local rom path
  std::map<std::string, std::set<std::string>> addonParents_;

  mutable std::recursive_mutex mutex_;
  // Serialize storage checks without blocking readers during directory scans.
  std::mutex spaceMutex_;
  std::condition_variable_any queueChanged_;
  std::thread worker_;
  bool stopping_ = false;
  std::string activeUrl_;
  std::function<void(const Result &)> onComplete_;
  mutable std::mutex statusMutex_;
  Status status_;
  std::vector<Result> results_;
};
