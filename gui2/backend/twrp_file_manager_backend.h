#ifndef GUI2_BACKEND_TWRP_FILE_MANAGER_BACKEND_H
#define GUI2_BACKEND_TWRP_FILE_MANAGER_BACKEND_H

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "file_manager_backend.h"

namespace gui2_backend {

class twrp_file_manager_backend final : public file_manager_backend {
 public:
  ~twrp_file_manager_backend() override { stop(); }
  file_listing list(const std::string& folder, const file_filter& filter) override;
  create_folder_result create_folder(const std::string& folder, const std::string& name) override;
  uint64_t revision() const override {
    return revision_.load();
  }
  void stop() override;

 private:
  void run();
  std::thread worker_;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stopping_ = false;
  std::atomic<uint64_t> generation_{ 0 }, revision_{ 0 };
  std::string folder_;
  file_filter filter_;
  file_listing result_;
  bool pending_ = false;
};

}  // namespace gui2_backend

#endif  // GUI2_BACKEND_TWRP_FILE_MANAGER_BACKEND_H
