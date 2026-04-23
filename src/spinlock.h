#pragma once

#include <atomic>
#include <thread>

class spinlock {
 public:
  spinlock() noexcept = default;
  ~spinlock() = default;

  void lock() noexcept {
    while (flag.test_and_set(std::memory_order_acquire)) {
#if _HAS_CXX20
      flag.wait(true, std::memory_order_relaxed);
#else
      std::this_thread::yield();
#endif
    }
  }

  bool try_lock() noexcept {
    return !flag.test_and_set(std::memory_order_acquire);
  }

  void unlock() noexcept { 
    flag.clear(std::memory_order_release);
#if _HAS_CXX20
    flag.notify_one();
#endif
  }

 private:
  std::atomic_flag flag = ATOMIC_FLAG_INIT;
};