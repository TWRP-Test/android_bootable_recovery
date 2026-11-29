#include "session.h"
#include "session_wire.h"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/vfs.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstdio>
#include <map>
#include <set>
#if __has_include(<linux/mount.h>)
#include <linux/mount.h>
#endif

#include <cerrno>
#include <chrono>
#include <fstream>
#include <sstream>
#include <vector>

namespace ftpfs {
namespace {
using clock_type = std::chrono::steady_clock;
// Only target UAPI definitions enable this path. Missing headers/syscalls are
// a controlled capability failure, never an invitation to guess syscall IDs.
#if defined(SYS_fsopen) && defined(SYS_fsconfig) && defined(SYS_fsmount) &&           \
    defined(SYS_move_mount) && defined(FSOPEN_CLOEXEC) && defined(FSMOUNT_CLOEXEC) && \
    defined(MOVE_MOUNT_F_EMPTY_PATH) && defined(MOUNT_ATTR_RDONLY) &&                 \
    defined(MOUNT_ATTR_NOSUID) && defined(MOUNT_ATTR_NODEV) && defined(MOUNT_ATTR_NOEXEC)
int detached_mount(int fuse) {
  const int context = syscall(SYS_fsopen, "fuse", FSOPEN_CLOEXEC);
  if (context < 0) return -1;
  const std::pair<const char*, std::string> values[] = { { "fd", std::to_string(fuse) },
                                                         { "rootmode", "40000" },
                                                         { "user_id", std::to_string(geteuid()) },
                                                         { "group_id", std::to_string(getegid()) },
                                                         { "source", "ftpfsd" } };
  bool ok = true;
  for (const auto& [key, value] : values)
    if (ok && syscall(SYS_fsconfig, context, FSCONFIG_SET_STRING, key, value.c_str(), 0) != 0)
      ok = false;
  if (ok && syscall(SYS_fsconfig, context, FSCONFIG_SET_FLAG, "ro", nullptr, 0) != 0) ok = false;
  if (ok && syscall(SYS_fsconfig, context, FSCONFIG_CMD_CREATE, nullptr, nullptr, 0) != 0)
    ok = false;
  const int result =
      ok ? syscall(SYS_fsmount, context, FSMOUNT_CLOEXEC,
                   MOUNT_ATTR_RDONLY | MOUNT_ATTR_NOSUID | MOUNT_ATTR_NODEV | MOUNT_ATTR_NOEXEC)
         : -1;
  const int error = errno;
  close(context);
  errno = error;
  return result;
}
int move_mount_fd(int fd, const std::string& target) {
  return syscall(SYS_move_mount, fd, "", AT_FDCWD, target.c_str(), MOVE_MOUNT_F_EMPTY_PATH);
}
#else
int detached_mount(int) {
  errno = ENOSYS;
  return -1;
}
int move_mount_fd(int, const std::string&) {
  errno = ENOSYS;
  return -1;
}
#endif
bool fd_identity(int fd, std::string& identity) {
  std::ifstream info("/proc/self/fdinfo/" + std::to_string(fd));
  if (!info) return false;
  std::string line, result;
  while (std::getline(info, line)) {
    if (!line.starts_with("mnt_id:")) continue;
    std::istringstream row(line.substr(7));
    std::string value, extra;
    if (!(row >> value) || row >> extra || !result.empty() || value.front() == '0') return false;
    for (char c : value)
      if (c < '0' || c > '9') return false;
    result = value;
  }
  if (info.bad() || result.empty()) return false;
  identity = result;
  return true;
}
void pause() {
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
}
bool literal(const std::string& value) {
  if (value.size() > 2048) return false;
  for (unsigned char c : value)
    if (c < 32 || c == 127) return false;
  return true;
}
void erase(std::string& value) {
  volatile char* bytes = value.empty() ? nullptr : value.data();
  for (size_t i = 0; i < value.size(); ++i) bytes[i] = 0;
  value.clear();
}
std::string unescape(const std::string& value) {
  std::string result;
  for (size_t i = 0; i < value.size(); ++i) {
    if (value[i] == '\\' && i + 3 < value.size() && value[i + 1] >= '0' && value[i + 1] <= '7' &&
        value[i + 2] >= '0' && value[i + 2] <= '7' && value[i + 3] >= '0' && value[i + 3] <= '7') {
      result += static_cast<char>((value[i + 1] - '0') * 64 + (value[i + 2] - '0') * 8 +
                                  value[i + 3] - '0');
      i += 3;
    } else
      result += value[i];
  }
  return result;
}
struct mount_record {
  std::string id, parent, target, type;
  bool private_mount = true;
};
bool parse_topology(std::istream& info, std::vector<mount_record>& result) {
  if (!info) return false;
  std::string line;
  std::set<std::string> ids;
  while (std::getline(info, line)) {
    std::istringstream row(line);
    mount_record record;
    std::string device, root, target, options, field;
    if (!(row >> record.id >> record.parent >> device >> root >> target >> options) ||
        !ids.insert(record.id).second)
      return false;
    record.target = unescape(target);
    bool separator = false;
    while (row >> field) {
      if (field == "-") {
        separator = true;
        break;
      }
      // No propagation peers, masters or unbindable anchors in v1.
      record.private_mount = false;
    }
    if (!separator || !(row >> record.type)) return false;
    result.push_back(std::move(record));
  }
  if (info.bad() || result.empty()) return false;
  // Every parent chain must reach the namespace root. A cycle or missing
  // non-root parent makes absence of foreign descendants unprovable.
  std::map<std::string, const mount_record*> indexed;
  for (const auto& record : result) indexed[record.id] = &record;
  std::string namespace_root;
  for (const auto& record : result) {
    const mount_record* current = &record;
    std::set<std::string> seen;
    while (true) {
      if (!seen.insert(current->id).second) return false;
      const auto parent = indexed.find(current->parent);
      if (parent == indexed.end() || parent->second == current) {
        // Android rootfs can report its namespace root as self-parent. Only
        // the common root of every chain may terminate this way. Other
        // self-parent records, cycles and disconnected roots remain invalid.
        if (current->target != "/" || (!namespace_root.empty() && namespace_root != current->id))
          return false;
        namespace_root = current->id;
        break;
      }
      current = parent->second;
    }
  }
  return true;
}
bool topology(std::vector<mount_record>& result) {
  std::ifstream info("/proc/self/mountinfo");
  return parse_topology(info, result);
}
bool mount_at(const std::string& path, mount_record& result) {
  std::vector<mount_record> records;
  if (!topology(records)) return false;
  unsigned matches = 0;
  for (const auto& record : records)
    if (record.target == path) {
      result = record;
      ++matches;
    }
  if (!matches) result = {};
  return matches <= 1;
}
bool below(const std::string& target, const std::string& base) {
  return base == "/" || target == base || target.starts_with(base + "/");
}
bool safe_owned(const std::vector<mount_record>& records, const std::string& id) {
  std::map<std::string, std::string> parents;
  std::string target;
  for (const auto& record : records) {
    parents[record.id] = record.parent;
    if (record.id == id) target = record.target;
  }
  if (target.empty()) return false;
  for (const auto& record : records) {
    if (record.id == id) continue;
    if (below(record.target, target)) return false;  // Also reject conservative path descendants.
    std::string current = record.parent;
    std::set<std::string> visited;
    while (visited.insert(current).second) {
      if (current == id) return false;
      auto it = parents.find(current);
      if (it == parents.end() || it->second == current) break;
      current = it->second;
    }
  }
  return true;
}
bool private_layout(const std::vector<mount_record>& records, const std::string& public_path,
                    const std::string& directory) {
  for (const auto& path : { public_path, directory }) {
    const mount_record* parent = nullptr;
    for (const auto& record : records)
      if (below(path, record.target) && (!parent || record.target.size() > parent->target.size()))
        parent = &record;
    if (!parent || !parent->private_mount) return false;
    // Equal-length ancestor records are ambiguous even if both are private.
    for (const auto& record : records)
      if (&record != parent && record.target == parent->target) return false;
  }
  return true;
}
bool empty_subtree(const std::vector<mount_record>& records, const std::string& path) {
  for (const auto& record : records)
    if (below(record.target, path)) return false;
  return true;
}
bool prepare_runtime(const paths& location) {
  // No new mount boundary: use Android init's existing private tmpfs. Open
  // its directory without following symlinks; never chmod or modify siblings.
  const std::filesystem::path base(location.temporary);
  const auto parent = base.parent_path();
  const auto name = base.filename().string();
  if (name.empty() || name == "." || name == "..") return false;
  const int fd = open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return false;
  struct stat st{};
  bool ok = fstat(fd, &st) == 0 && st.st_uid == 0 && !(st.st_mode & 0022);
  if (ok && mkdirat(fd, name.c_str(), 0700) != 0 && errno != EEXIST) ok = false;
  const int directory =
      ok ? openat(fd, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC) : -1;
  ok =
      directory >= 0 && fstat(directory, &st) == 0 && st.st_uid == 0 && (st.st_mode & 0777) == 0700;
  if (directory >= 0) close(directory);
  close(fd);
  return ok;
}
bool private_directory(const std::string& path) {
  struct stat st{};
  if (lstat(path.c_str(), &st) != 0) return false;
  return S_ISDIR(st.st_mode) && st.st_uid == geteuid() && !(st.st_mode & 0022);
}
}  // namespace

session::session(publisher publish, paths location)
    : publish_(std::move(publish)), paths_(std::move(location)) {
  if (pipe2(cancel_pipe_, O_CLOEXEC | O_NONBLOCK) != 0) cancel_pipe_[0] = cancel_pipe_[1] = -1;
}
session::~session() {
  stop();
  if (mount_state_ != mount_state::none)
    std::fprintf(stderr, "ftpfs: cleanup pending mount=%s public=%s stage=%s\n",
                 mount_identity_.c_str(), paths_.mountpoint.c_str(), stage_.c_str());
  if (mount_fd_ >= 0) close(mount_fd_);
  for (int fd : cancel_pipe_)
    if (fd >= 0) close(fd);
}
bool session::available() const {
  return access(paths_.executable.c_str(), X_OK) == 0;
}
status session::snapshot() const {
  std::lock_guard lock(mutex_);
  return status_;
}
void session::set_status(phase state, failure error) {
  std::lock_guard lock(mutex_);
  status_ = { state, error };
}
bool session::connect(connection value) {
  // The owner serializes API requests on its event thread. The worker never
  // joins, and cancellation never waits for its mutex or storage transaction.
  auto current = snapshot().state;
  if (current == phase::connecting || current == phase::connected ||
      current == phase::disconnecting || exit_.load())
    return false;
  if (worker_.joinable()) worker_.join();
  cancel_.store(false);
  char bytes[64];
  if (cancel_pipe_[0] >= 0)
    while (read(cancel_pipe_[0], bytes, sizeof(bytes)) > 0) {
    }
  {
    std::lock_guard lock(mutex_);
    disconnect_ = false;
    status_ = { phase::connecting, failure::none };
  }
  worker_ = std::thread(&session::run, this, std::move(value));
  return true;
}
void session::cancel() {
  cancel_.store(true);
  const char byte = 1;
  if (cancel_pipe_[1] >= 0) {
    const auto ignored = write(cancel_pipe_[1], &byte, 1);
    (void)ignored;
  }
  wake_.notify_all();
}
bool session::disconnect() {
  std::lock_guard lock(mutex_);
  if (status_.state != phase::connected) return false;
  disconnect_ = true;
  wake_.notify_all();
  return true;
}
void session::stop() {
  exit_.store(true);
  cancel();
  if (worker_.joinable()) worker_.join();
  if (mount_state_ != mount_state::none || !directory_.empty()) {
    worker_ = std::thread([this] {
      const bool cleaned = cleanup();
      set_status(cleaned ? phase::disconnected : phase::error,
                 cleaned ? failure::none : failure::cleanup);
    });
    worker_.join();
  }
}

bool session::configure(const connection& value) {
  const std::string* fields[] = { &value.host,     &value.port, &value.path,     &value.user,
                                  &value.password, &value.tls,  &value.encoding, &value.ca };
  for (const auto* field : fields)
    if (!literal(*field)) return false;
  if (value.host.empty() || value.user.empty() || value.timeout < 1 || value.timeout > 300 ||
      (value.tls != "off" && value.tls != "explicit" && value.tls != "implicit") ||
      (value.encoding != "auto" && value.encoding != "utf-8" && value.encoding != "gbk") ||
      value.path.empty() || value.path.front() != '/' ||
      (!value.ca.empty() && value.ca.front() != '/'))
    return false;
  // The daemon's strict --check-config remains the authority for host/port/path.
  std::string pattern = paths_.temporary + "/ftpfs-XXXXXX";
  std::vector<char> name(pattern.begin(), pattern.end());
  name.push_back(0);
  if (!mkdtemp(name.data())) return false;
  directory_ = name.data();
  config_ = directory_ + "/session.conf";
  const int fd = open(config_.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (fd < 0) return false;
  std::string text = "host=" + value.host + "\nport=" + value.port + "\npath=" + value.path +
                     "\nuser=" + value.user + "\npass=" + value.password + "\ntls=" + value.tls +
                     "\ntls_verify=1\nencoding=" + value.encoding +
                     "\ntimeout=" + std::to_string(value.timeout) + "\n";
  if (!value.ca.empty()) text += "cainfo=" + value.ca + "\n";
  size_t written = 0;
  while (written < text.size()) {
    const ssize_t n = write(fd, text.data() + written, text.size() - written);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    written += static_cast<size_t>(n);
  }
  bool ok = written == text.size();
  erase(text);
  if (close(fd) != 0) ok = false;
  return ok;
}

int session::spawn(const std::string& mode) {
  const std::string conf = "--conf=" + config_;
  const bool serving = mode == "--session-fd=3";
  const char* argv[] = { paths_.executable.c_str(), conf.c_str(), mode.c_str(),
                         serving ? "-f" : nullptr, nullptr };
  const int nullfd = open("/dev/null", O_RDWR | O_CLOEXEC);
  if (nullfd < 0) return -1;
  const pid_t child = fork();
  if (child == 0) {
    dup2(nullfd, STDIN_FILENO);
    dup2(nullfd, STDOUT_FILENO);
    dup2(nullfd, STDERR_FILENO);
    if (nullfd > STDERR_FILENO) close(nullfd);
    if (serving) {
      if (child_control_ != 3 && dup2(child_control_, 3) < 0) _exit(127);
      if (fcntl(3, F_SETFD, 0) != 0) _exit(127);
    }
    execv(argv[0], const_cast<char* const*>(argv));
    _exit(127);
  }
  close(nullfd);
  return child;
}
void session::terminate(int& pid, bool graceful) {
  if (pid <= 0) return;
  const pid_t child = pid;
  int status = 0;
  // Never signal an already reaped/reused PID.
  pid_t result;
  do {
    result = waitpid(child, &status, WNOHANG);
  } while (result < 0 && errno == EINTR);
  if (result == 0) {
    kill(child, graceful ? SIGTERM : SIGKILL);
    const auto deadline = clock_type::now() + std::chrono::milliseconds(500);
    while (result == 0 && clock_type::now() < deadline) {
      pause();
      do {
        result = waitpid(child, &status, WNOHANG);
      } while (result < 0 && errno == EINTR);
    }
    if (result == 0) {
      kill(child, SIGKILL);
      do {
        result = waitpid(child, &status, 0);
      } while (result < 0 && errno == EINTR);
    }
  }
  pid = -1;
}
bool session::wait_child(int& pid, unsigned seconds) {
  if (pid <= 0) return false;
  const auto deadline = clock_type::now() + std::chrono::seconds(seconds);
  while (!cancel_.load() && clock_type::now() < deadline) {
    int status = 0;
    const pid_t result = waitpid(pid, &status, WNOHANG);
    if (result == pid) {
      pid = -1;
      return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
    if (result < 0 && errno != EINTR) {
      pid = -1;
      return false;
    }
    pause();
  }
  terminate(pid);
  return false;
}
bool session::occupied() const {
  mount_record record;
  return !mount_at(paths_.mountpoint, record) || !record.id.empty();
}
bool session::mounted() const {
  std::vector<mount_record> records;
  if (mount_identity_.empty() || mount_fd_ < 0 || !topology(records) ||
      !safe_owned(records, mount_identity_))
    return false;
  for (const auto& record : records)
    if (record.id == mount_identity_) return record.target == paths_.mountpoint;
  return false;
}
bool session::layout_private() const {
  std::vector<mount_record> records;
  if (!topology(records)) return false;
  return private_layout(records, paths_.mountpoint, directory_);
}
bool session::publication_safe(bool staged) const {
  std::vector<mount_record> records;
  if (mount_fd_ < 0 || mount_identity_.empty() || !topology(records) ||
      !private_layout(records, paths_.mountpoint, directory_) ||
      !empty_subtree(records, paths_.mountpoint))
    return false;
  if (!staged) return empty_subtree(records, stage_);
  if (!safe_owned(records, mount_identity_)) return false;
  for (const auto& record : records)
    if (record.id == mount_identity_) return record.target == stage_;
  return false;
}
void session::barrier(const char* point) {
#ifdef FTPFS_SESSION_TEST
  if (paths_.barrier) paths_.barrier(point, daemon_);
#else
  (void)point;
#endif
}
bool session::injected(const char* point) {
#ifdef FTPFS_SESSION_TEST
  return paths_.fault && paths_.fault(point);
#else
  (void)point;
  return false;
#endif
}
bool session::receive(unsigned type, unsigned seconds) {
  const auto deadline = clock_type::now() + std::chrono::seconds(seconds);
  while (!cancel_.load() && clock_type::now() < deadline) {
    struct pollfd descriptors[2] = { { control_, POLLIN, 0 }, { cancel_pipe_[0], POLLIN, 0 } };
    const auto left =
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - clock_type::now()).count();
    const int rc = poll(descriptors, 2, static_cast<int>(left > 0 ? left : 0));
    if (rc < 0 && errno == EINTR) continue;
    if (rc <= 0 || descriptors[1].revents || cancel_.load()) return false;
    if (descriptors[0].revents) return ftpfs_wire_recv(control_, type, 0, nullptr) == 0;
  }
  return false;
}
bool session::attach() {
  stage_ = directory_ + "/stage";
  if (mkdir(stage_.c_str(), 0700) != 0 || !layout_private() || occupied() || cancel_.load())
    return false;
  barrier("before-mount");
  if (cancel_.load()) return false;
  const int fd = open("/dev/fuse", O_RDWR | O_CLOEXEC);
  if (fd < 0) return false;
  // fsmount returns our object before any path in this namespace can name it.
  // The fd/ID pair remains unchanged throughout attachment and cleanup.
  if (injected("api-unavailable")) {
    errno = ENOSYS;
    mount_fd_ = -1;
  } else
    mount_fd_ = injected("mount") ? -1 : detached_mount(fd);
  if (mount_fd_ < 0) {
    std::fprintf(stderr, "ftpfs: detached mount API failed errno=%d\n", errno);
    close(fd);
    return false;
  }
  mount_state_ = mount_state::detached;
  barrier("detached-before-id");
  if (cancel_.load() || injected("pin") || !fd_identity(mount_fd_, mount_identity_) ||
      !publication_safe(false) || injected("stage-move") || move_mount_fd(mount_fd_, stage_) != 0) {
    close(fd);
    return false;
  }
  // Account for successful namespace attachment before responding to cancel.
  mount_state_ = mount_state::attached;
  // Historical name: the pin now exists before this visible-stage barrier.
  barrier("mount-before-pin");
  std::vector<mount_record> records;
  bool staged = false;
  if (topology(records) && safe_owned(records, mount_identity_))
    for (const auto& record : records)
      if (record.id == mount_identity_ && record.target == stage_) staged = true;
  if (!staged || cancel_.load()) {
    close(fd);
    return false;
  }
  barrier("before-attach");
  const bool sent = !cancel_.load() && ftpfs_wire_send(control_, FTPFS_ATTACH, fd, 0) == 0;
  close(fd);
  barrier("after-attach");
  if (!sent || !receive(FTPFS_RUNNING, 4) || !accessible() || cancel_.load()) return false;
  barrier("before-public-move");
  // One full snapshot checks source identity, all foreign descendants/stack,
  // destination emptiness and private ancestors immediately before MOVE.
  if (cancel_.load() || !publication_safe(true) || injected("move") ||
      move_mount_fd(mount_fd_, paths_.mountpoint) != 0)
    return false;
  barrier("move-before-ready");
  return !cancel_.load() && mounted();
}
bool session::accessible() {
  // A bounded helper performs the initial FUSE access; killing it cannot stall
  // the owner worker on an unresponsive getattr. No GUI thread enters FUSE.
  int child = fork();
  if (child == 0) {
    struct stat st{};
    struct statfs fs{};
    const std::string target = "/proc/self/fd/" + std::to_string(mount_fd_);
    const bool ok = stat(target.c_str(), &st) == 0 && S_ISDIR(st.st_mode) &&
                    statfs(target.c_str(), &fs) == 0 && fs.f_type == 0x65735546;
    _exit(ok ? 0 : 1);
  }
  return wait_child(child, 3);
}
bool session::cleanup() {
  ready_.store(false);
  bool ok = true;
  if (mount_state_ == mount_state::detached) {
    // A never-published detached mount is reclaimed by closing its original fd.
    if (mount_fd_ >= 0) close(mount_fd_);
    mount_fd_ = -1;
    mount_identity_.clear();
    mount_state_ = mount_state::none;
  }
  if (mount_state_ == mount_state::attached) {
    std::vector<mount_record> records;
    if (mount_fd_ < 0 || mount_identity_.empty() || injected("topology") || !topology(records))
      ok = false;
    else {
      const mount_record* own = nullptr;
      for (const auto& record : records)
        if (record.id == mount_identity_) own = &record;
      // Absence means somebody detached our object. Never claim its replacement.
      if (own) {
        if ((own->target != stage_ && own->target != paths_.mountpoint) ||
            !safe_owned(records, mount_identity_)) {
          ok = false;
          for (const auto& record : records)
            if (below(record.target, own->target))
              std::fprintf(stderr, "ftpfs: retained topology id=%s parent=%s target=%s\n",
                           record.id.c_str(), record.parent.c_str(), record.target.c_str());
        } else {
          const std::string pin = "/proc/self/fd/" + std::to_string(mount_fd_);
          if (injected("unmount") || umount2(pin.c_str(), MNT_DETACH) != 0)
            ok = false;
          else {
            records.clear();
            if (injected("topology") || !topology(records))
              ok = false;
            else
              for (const auto& record : records)
                if (record.id == mount_identity_) ok = false;
          }
        }
      }
    }
    if (ok) {
      close(mount_fd_);
      mount_fd_ = -1;
      mount_identity_.clear();
      mount_state_ = mount_state::none;
    } else
      std::fprintf(
          stderr,
          "ftpfs: cleanup pending mount=%s public=%s stage=%s (topology/descendant/unmount)\n",
          mount_identity_.c_str(), paths_.mountpoint.c_str(), stage_.c_str());
  }
  if (control_ >= 0) {
    (void)ftpfs_wire_send(control_, FTPFS_STOP, -1, 0);
    close(control_);
    control_ = -1;
  }
  if (child_control_ >= 0) {
    close(child_control_);
    child_control_ = -1;
  }
  terminate(daemon_, false);
  // Credentials do not survive pending topology; mount ownership does.
  if (!config_.empty()) {
    if (unlink(config_.c_str()) != 0 && errno != ENOENT)
      ok = false;
    else
      config_.clear();
  }
  if (mount_state_ == mount_state::none) {
    if (!stage_.empty()) {
      if (rmdir(stage_.c_str()) != 0 && errno != ENOENT)
        ok = false;
      else
        stage_.clear();
    }
    if (!directory_.empty()) {
      if (rmdir(directory_.c_str()) != 0 && errno != ENOENT)
        ok = false;
      else
        directory_.clear();
    }
  }
  return ok;
}
void session::run(connection value) {
  const auto fail = [&](failure reason) {
    ready_.store(false);
    publish_(false);
    const bool cleaned = cleanup();
    set_status(cancel_.load() && cleaned ? phase::disconnected : phase::error,
               cleaned ? reason : failure::cleanup);
  };
  if ((mount_state_ != mount_state::none || !directory_.empty()) && !cleanup()) {
    erase(value.password);
    set_status(phase::error, failure::cleanup);
    return;
  }
  if (!available() || cancel_pipe_[0] < 0) {
    erase(value.password);
    fail(failure::local_setup);
    return;
  }
  if (!prepare_runtime(paths_)) {
    erase(value.password);
    fail(failure::local_setup);
    return;
  }
  if (!configure(value)) {
    erase(value.password);
    fail(failure::invalid_config);
    return;
  }
  const unsigned timeout = value.timeout;
  erase(value.password);
  int child = spawn("--check-config");
  if (!wait_child(child, 3)) {
    fail(failure::invalid_config);
    return;
  }
  if (mkdir(paths_.mountpoint.c_str(), 0700) != 0 && errno != EEXIST) {
    fail(failure::local_setup);
    return;
  }
  if (occupied() || !private_directory(paths_.mountpoint)) {
    fail(failure::local_setup);
    return;
  }
  DIR* directory = opendir(paths_.mountpoint.c_str());
  bool empty = directory != nullptr;
  if (directory) {
    while (auto* entry = readdir(directory)) {
      const std::string name = entry->d_name;
      if (name != "." && name != "..") {
        empty = false;
        break;
      }
    }
    closedir(directory);
  }
  if (!empty) {
    fail(failure::local_setup);
    return;
  }
  child = spawn("--probe");
  if (!wait_child(child, timeout + 2)) {
    fail(failure::probe);
    return;
  }
  if (occupied() || !private_directory(paths_.mountpoint) || !layout_private()) {
    fail(failure::local_setup);
    return;
  }
  int controls[2];
  if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, controls) != 0) {
    fail(failure::mount);
    return;
  }
  control_ = controls[0];
  child_control_ = controls[1];
  daemon_ = spawn("--session-fd=3");
  close(child_control_);
  child_control_ = -1;
  if (daemon_ <= 0 || !receive(FTPFS_HELLO, timeout + 4) || !attach()) {
    fail(failure::mount);
    return;
  }
  int child_status = 0;
  if (waitpid(daemon_, &child_status, WNOHANG) == daemon_) {
    daemon_ = -1;
    fail(failure::died);
    return;
  }
  ready_.store(true);
  if (!publish_(true)) {
    fail(failure::busy);
    return;
  }
  set_status(phase::connected);
  while (!exit_.load() && !cancel_.load()) {
    bool disconnect = false;
    {
      std::unique_lock lock(mutex_);
      wake_.wait_for(lock, std::chrono::milliseconds(200),
                     [&] { return disconnect_ || cancel_.load() || exit_.load(); });
      disconnect = disconnect_;
      disconnect_ = false;
    }
    int status = 0;
    if (waitpid(daemon_, &status, WNOHANG) == daemon_) {
      daemon_ = -1;
      fail(failure::died);
      return;
    }
    if (!mounted()) {
      fail(failure::died);
      return;
    }
    // After RUNNING no daemon-to-parent records are legal. Drain through the
    // strict receiver so any attached descriptors are closed before failing.
    struct pollfd control_event = { control_, POLLIN, 0 };
    if (poll(&control_event, 1, 0) > 0 && control_event.revents) {
      (void)ftpfs_wire_recv(control_, 0, 0, nullptr);
      fail(failure::died);
      return;
    }
    if (disconnect) {
      if (!publish_(false)) {
        set_status(phase::connected, failure::busy);
        continue;
      }
      set_status(phase::disconnecting);
      if (!cleanup()) {
        set_status(phase::error, failure::cleanup);
        return;
      }
      set_status(phase::disconnected);
      return;
    }
  }
  ready_.store(false);
  publish_(false);
  const bool cleaned = cleanup();
  set_status(cleaned ? phase::disconnected : phase::error,
             cleaned ? failure::none : failure::cleanup);
}
}  // namespace ftpfs
