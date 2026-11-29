#include "partitions.hpp"

#include "data.hpp"
#include "twrp_operation_executor.h"
#include "variables.h"

void TWPartitionManager::InitializeNetworkStorage() {
  // Startup only: SetupFstabPartitions finishes before MTP and GUI workers.
  // The session never appends/removes a partition at runtime.
  if (network_partition_) return;
  for (const auto* partition : partitions_)
    if (partition->mount_point_ == ftpfs::mountpoint) return;
  auto* volume = new TWPartition;
  volume->storage_kind_ = TWPartition::StorageKind::network_read_only;
  volume->capacity_state_ = TWPartition::CapacityState::unknown;
  volume->mount_point_ = volume->storage_path_ = ftpfs::mountpoint;
  volume->display_name_ = volume->storage_name_ = "FTP / FTPS";
  volume->current_file_system_ = "ftpfs";
  volume->can_be_mounted_ = volume->is_storage_ = true;
  volume->can_be_wiped_ = volume->can_be_backed_up_ = false;
  volume->wipe_available_in_gui_ = volume->wipe_during_factory_reset_ = false;
  volume->is_settings_storage_ = volume->removable_ = volume->is_present_ = false;
  volume->mount_read_only_ = true;
  volume->mtp_storage_id_ = 0;
  volume->size_ = volume->used_ = volume->free_ = volume->backup_size_ = 0;
  network_partition_ = volume;
  partitions_.push_back(volume);
}

bool TWPartitionManager::PublishNetworkStorage(bool connected) {
  twrp_operation_executor::guard transaction(twrp_operation_executor::instance().mutex());
  // An explicit disconnect may not interrupt an install, restore, file copy,
  // or any other recovery operation. Death/owner exit has already cleared
  // ready(), so an invalid volume is always withdrawn even while busy.
  if (!connected && network_storage_.ready() &&
      (network_storage_.reading() || DataManager::GetIntValue(TW_ACTION_BUSY)))
    return false;
  if (connected && DataManager::GetIntValue(TW_ACTION_BUSY)) return false;
  if (connected && !network_partition_) return false;
  if (network_partition_) network_partition_->is_present_ = connected;
  if (!connected && ftpfs::is_path(DataManager::GetCurrentStoragePath())) {
    // A real local mount is preferred; /tmp is an explicit ramdisk fallback.
    // The empty underlying FTP directory is never selected as local storage.
    auto* local = GetDefaultStoragePartition();
    const std::string path = local && local->Mount(false) ? local->storage_path_ : "/tmp";
    DataManager::SetValue("tw_storage_path", path);
    DataManager::SetValue("tw_zip_location", path);
    DataManager::SetValue("tw_file_location1", path);
  }
  InvalidatePartitionListSnapshot("storage");
  InvalidatePartitionListSnapshot("mount");
  RefreshPartitionListSnapshots();
  return true;
}
