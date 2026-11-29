#ifndef GUI2_BACKEND_TWRP_NETWORK_STORAGE_BACKEND_H
#define GUI2_BACKEND_TWRP_NETWORK_STORAGE_BACKEND_H
#include "network_storage_backend.h"
#include "wifi_backend.h"
namespace gui2_backend {
class twrp_network_storage_backend final : public network_storage_backend {
 public:
  explicit twrp_network_storage_backend(wifi_backend* wifi = nullptr) : wifi_(wifi) {}
  ~twrp_network_storage_backend() override {
    stop();
  }
  bool available() const override;
  bool wifi_enabled() const override;
  ftpfs::status snapshot() const override;
  bool connect(ftpfs::connection value) override;
  bool disconnect() override;
  void cancel() override;
  void stop() override;

 private:
  wifi_backend* wifi_;
};
}  // namespace gui2_backend
#endif
