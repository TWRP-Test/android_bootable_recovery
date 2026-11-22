#include "status_backend.h"

#include "settings_store.h"

namespace gui2_backend {

status_snapshot status_backend::snapshot(battery_status battery) const {
  status_snapshot snapshot;
  if (settings_ == nullptr) return snapshot;
  snapshot.time_text = settings_->get_string("tw_time", "");

  snapshot.battery_percentage = battery.capacity;
  snapshot.charging = battery.charging;
  snapshot.battery_valid = battery.capacity > 0 && battery.capacity <= 100 &&
                           settings_->get_int("tw_no_battery_percent", 0) == 0;
  return snapshot;
}

}  // namespace gui2_backend
