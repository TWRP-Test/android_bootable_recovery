#include "twrp_file_manager_backend.h"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>

#include <android-base/unique_fd.h>

#include "twrp_file_list.h"

namespace gui2_backend {

create_folder_result twrp_file_manager_backend::create_folder(const std::string& folder,
                                                               const std::string& name) {
  if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos ||
      name.find('\0') != std::string::npos)
    return create_folder_result::invalid_name;
  if (folder.empty() || folder.front() != '/')
    return create_folder_result::failed;

  android::base::unique_fd parent(open(folder.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC));
  if (parent.get() < 0) return create_folder_result::failed;
  if (mkdirat(parent.get(), name.c_str(), 0777) == 0) return create_folder_result::success;
  if (errno == EEXIST) return create_folder_result::exists;
  if (errno == ENAMETOOLONG) return create_folder_result::invalid_name;
  return create_folder_result::failed;
}

file_listing twrp_file_manager_backend::list(const std::string& folder, const file_filter& filter) {
  return twrp_file_list(folder, filter, false);
}

}  // namespace gui2_backend
