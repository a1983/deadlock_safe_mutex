#pragma once

#include <atomic>

class deadlock_safe_mutex3 {
 public:
  deadlock_safe_mutex3() noexcept;
  ~deadlock_safe_mutex3();

  void lock() noexcept;
  bool try_lock() noexcept;
  void unlock() noexcept;

  struct data;

 private:
  std::atomic<data*> data_;
};