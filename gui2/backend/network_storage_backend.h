#ifndef GUI2_BACKEND_NETWORK_STORAGE_BACKEND_H
#define GUI2_BACKEND_NETWORK_STORAGE_BACKEND_H
#include "ftpfs/session.h"
namespace gui2_backend {
class network_storage_backend {
 public:
  virtual ~network_storage_backend() = default;
  virtual bool available() const = 0;
  virtual bool wifi_enabled() const = 0;
  virtual ftpfs::status snapshot() const = 0;
  virtual bool connect(ftpfs::connection value) = 0;
  virtual bool disconnect() = 0;
  virtual void cancel() = 0;
  virtual void stop() = 0;
};
}  // namespace gui2_backend
#endif
