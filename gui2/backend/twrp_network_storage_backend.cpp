#include "twrp_network_storage_backend.h"
#include "partitions.hpp"
namespace gui2_backend {
bool twrp_network_storage_backend::available() const {
#ifdef TW_INCLUDE_FTPFS
  return wifi_ != nullptr && wifi_->available() && PartitionManager.NetworkStorage().available();
#else
  return false;
#endif
}
bool twrp_network_storage_backend::wifi_enabled() const {
  return available() && wifi_->service_running();
}
ftpfs::status twrp_network_storage_backend::snapshot() const {
  return PartitionManager.NetworkStorage().snapshot();
}
bool twrp_network_storage_backend::connect(ftpfs::connection value) {
  return wifi_enabled() && PartitionManager.NetworkStorage().connect(std::move(value));
}
bool twrp_network_storage_backend::disconnect() {
  return PartitionManager.NetworkStorage().disconnect();
}
void twrp_network_storage_backend::cancel() {
  PartitionManager.NetworkStorage().cancel();
}
void twrp_network_storage_backend::stop() {
  PartitionManager.StopNetworkStorage();
}
}  // namespace gui2_backend
