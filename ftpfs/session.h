#ifndef RECOVERY_FTPFS_SESSION_H
#define RECOVERY_FTPFS_SESSION_H

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ftpfs {
// Android init makes /linkerconfig private even when / and /mnt are shared.
inline constexpr char runtime_parent[] = "/linkerconfig";
inline constexpr char runtime_base[] = "/linkerconfig/twrp-ftp";
inline constexpr char mountpoint[] = "/linkerconfig/twrp-ftp/volume";
inline constexpr char legacy_mountpoint[] = "/mnt/ftp";
inline bool is_path(const std::string& path) {
  const auto protected_path = [](const std::string& value) {
    for (const auto* base : { mountpoint, legacy_mountpoint })
      if (value == base || value.starts_with(std::string(base) + "/")) return true;
    return false;
  };
  if (protected_path(path)) return true;
  return protected_path(std::filesystem::path(path).lexically_normal().string());
}
// Resolve local symlinks component by component, stopping before any access to
// the FTP subtree. This also rejects aliases to a currently disconnected mount.
inline bool is_network_source(const std::string& value) {
  if (is_path(value)) return true;
  std::error_code error;
  auto absolute = std::filesystem::absolute(value, error);
  if (error) return false;
  std::deque<std::filesystem::path> pending;
  for (const auto& component : absolute) pending.push_back(component);
  std::filesystem::path resolved = "/";
  unsigned links = 0;
  while (!pending.empty()) {
    const auto component = pending.front();
    pending.pop_front();
    if (component == "/" || component == ".") continue;
    if (component == "..") {
      resolved = resolved.parent_path();
      continue;
    }
    resolved /= component;
    if (is_path(resolved.string())) return true;
    const auto status = std::filesystem::symlink_status(resolved, error);
    if (error) return false;
    if (!std::filesystem::is_symlink(status)) continue;
    if (++links > 40) return true;  // Invalid alias cannot be a destructive source.
    const auto target = std::filesystem::read_symlink(resolved, error);
    if (error) return true;
    const auto destination = target.is_absolute() ? target : resolved.parent_path() / target;
    auto candidate = destination;
    for (const auto& part : pending) candidate /= part;
    // Reject a disconnected network alias even if an earlier target component
    // (for example /linkerconfig on a host) does not currently exist.
    if (is_path(destination.string()) || is_path(candidate.string())) return true;
    resolved = target.is_absolute() ? "/" : resolved.parent_path();
    std::vector<std::filesystem::path> components;
    for (const auto& part : target) components.push_back(part);
    for (auto it = components.rbegin(); it != components.rend(); ++it) pending.push_front(*it);
  }
  return false;
}
enum class phase { disconnected, connecting, connected, disconnecting, error };
enum class failure { none, invalid_config, local_setup, probe, mount, busy, cleanup, died };
struct connection {
  std::string host, port = "21", path = "/", user = "anonymous", password;
  std::string tls = "explicit", encoding = "auto", ca;
  unsigned timeout = 10;
};
struct status {
  phase state = phase::disconnected;
  failure error = failure::none;
};
// Only tests inject paths. Recovery always uses these defaults.
struct paths {
  std::string executable = "/system/bin/ftpfsd";
  std::string mountpoint = ftpfs::mountpoint;
  std::string temporary = runtime_base;
#ifdef FTPFS_SESSION_TEST
  // Test-only deterministic synchronization. Called on the worker.
  std::function<void(const char*, int)> barrier = {};
  std::function<bool(const char*)> fault = {};
#endif
};

// Owns the foreground daemon, all helper children, private config and worker.
// publish is called on the worker WITHOUT the state mutex. It must apply the
// storage transaction before publishing volume metadata; false rejects detach
// while an operation is active. No callback may call stop().
class session {
 public:
  using publisher = std::function<bool(bool)>;
  explicit session(publisher publish, paths location = {});
  ~session();
  session(const session&) = delete;
  session& operator=(const session&) = delete;
  bool available() const;
  bool connect(connection value);
  void cancel();
  bool disconnect();
  void stop();
  status snapshot() const;
  bool ready() const {
    return ready_.load();
  }
#ifdef FTPFS_SESSION_TEST
  bool test_cancelled() const {
    return cancel_.load();
  }
  // Read only at a worker barrier, after terminal status, or after stop/join.
  int test_mount_fd() const {
    return mount_fd_;
  }
  std::string test_mount_identity() const {
    return mount_identity_;
  }
#endif
  // Recovery storage transaction serializes lease acquisition with withdrawal.
  void begin_read() {
    readers_.fetch_add(1);
  }
  void end_read() {
    readers_.fetch_sub(1);
  }
  bool reading() const {
    return readers_.load() != 0;
  }

 private:
  void run(connection value);
  bool configure(const connection& value);
  int spawn(const std::string& mode);
  bool wait_child(int& pid, unsigned seconds);
  bool occupied() const;
  bool mounted() const;
  bool layout_private() const;
  bool publication_safe(bool staged) const;
  bool receive(unsigned type, unsigned seconds);
  bool attach();
  bool accessible();
  bool cleanup();
  void barrier(const char* point);
  bool injected(const char* point);
  void set_status(phase state, failure error = failure::none);
  static void terminate(int& pid, bool graceful = true);
  publisher publish_;
  paths paths_;
  mutable std::mutex mutex_;
  std::condition_variable wake_;
  std::thread worker_;
  status status_;
  std::atomic<bool> cancel_{ false }, exit_{ false }, ready_{ false };
  std::atomic<unsigned> readers_{ 0 };
  bool disconnect_ = false;
  int daemon_ = -1;
  std::string mount_identity_;
  int mount_fd_ = -1;
  int control_ = -1;
  int child_control_ = -1;
  int cancel_pipe_[2] = { -1, -1 };
  enum class mount_state { none, detached, attached };
  mount_state mount_state_ = mount_state::none;
  std::string directory_, config_, stage_;
};
}  // namespace ftpfs
#endif
