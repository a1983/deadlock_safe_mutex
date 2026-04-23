#pragma once

#include <atomic>

class deadlock_safe_mutex {
 public:
  deadlock_safe_mutex() noexcept;
  ~deadlock_safe_mutex();

  void lock() noexcept;
  bool try_lock() noexcept;
  void unlock() noexcept;

 private:
  std::atomic<uint32_t> owner_id;
  int32_t waiter_id;
};