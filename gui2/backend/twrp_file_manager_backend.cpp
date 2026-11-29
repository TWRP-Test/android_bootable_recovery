#include "twrp_file_manager_backend.h"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>

#include <android-base/unique_fd.h>

#include "partitions.hpp"
#include "twrp_file_list.h"
#include "twrp_operation_executor.h"

namespace gui2_backend {

create_folder_result twrp_file_manager_backend::create_folder(const std::string& folder,
                                                               const std::string& name) {
  if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos ||
      name.find('\0') != std::string::npos)
    return create_folder_result::invalid_name;
  if (folder.empty() || folder.front() != '/' || ftpfs::is_network_source(folder))
    return create_folder_result::failed;

  android::base::unique_fd parent(open(folder.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC));
  if (parent.get() < 0) return create_folder_result::failed;
  std::error_code error;
  const auto resolved =
      std::filesystem::read_symlink("/proc/self/fd/" + std::to_string(parent.get()), error);
  if (error || !resolved.is_absolute() || ftpfs::is_path(resolved.string()))
    return create_folder_result::failed;
  if (mkdirat(parent.get(), name.c_str(), 0777) == 0) return create_folder_result::success;
  if (errno == EEXIST) return create_folder_result::exists;
  if (errno == ENAMETOOLONG) return create_folder_result::invalid_name;
  return create_folder_result::failed;
}
file_listing twrp_file_manager_backend::list(const std::string& folder, const file_filter& filter) {
  if (!ftpfs::is_path(folder)) {
    {
      std::lock_guard lock(mutex_);
      if (!folder_.empty()) {
        folder_.clear();
        ++generation_;
      }
    }
    return twrp_file_list(folder, filter, false);
  }
  std::lock_guard lock(mutex_);
  if (stopping_) return { {}, {}, false, false };
  if (folder_ != folder || filter_.extn != filter.extn || filter_.prfx != filter.prfx) {
    folder_ = folder;
    filter_ = filter;
    ++generation_;
    result_ = {};
    pending_ = true;
    if (!worker_.joinable()) worker_ = std::thread(&twrp_file_manager_backend::run, this);
    wake_.notify_all();
  }
  auto snapshot = result_;
  snapshot.pending = pending_;
  return snapshot;
}
void twrp_file_manager_backend::stop() {
  {
    std::lock_guard lock(mutex_);
    stopping_ = true;
    ++generation_;
  }
  wake_.notify_all();
  if (worker_.joinable()) worker_.join();
}
void twrp_file_manager_backend::run() {
  uint64_t consumed = 0;
  while (true) {
    std::string folder;
    file_filter filter;
    uint64_t generation;
    {
      std::unique_lock lock(mutex_);
      wake_.wait(lock, [&] { return stopping_ || generation_.load() != consumed; });
      if (stopping_) return;
      generation = generation_.load();
      consumed = generation;
      folder = folder_;
      filter = filter_;
    }
    if (folder.empty()) continue;
    bool leased = false;
    {
      twrp_operation_executor::guard transaction(twrp_operation_executor::instance().mutex());
      leased = PartitionManager.MountByPath(folder, false);
      if (leased) PartitionManager.NetworkStorage().begin_read();
    }
    file_listing result;
    result.opened = false;
    if (leased) {
      result =
          twrp_file_list(folder, filter, false, [&] { return generation_.load() != generation; });
      PartitionManager.NetworkStorage().end_read();
    }
    std::lock_guard lock(mutex_);
    if (generation_.load() != generation) continue;
    result_ = std::move(result);
    pending_ = false;
    ++revision_;
  }
}
}  // namespace gui2_backend
