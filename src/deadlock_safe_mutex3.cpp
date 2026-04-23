#include <assert.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include "deadlock_safe_mutex3.h"

std::mutex mtx;

struct deadlock_safe_mutex3::data {
  std::condition_variable cv;
  data* owner = nullptr;
};

namespace {

static constexpr uint32_t spin_repeat_count = 256 * 2 - 1;

using data = deadlock_safe_mutex3::data;

thread_local data this_thread;

void park(std::atomic<data*>* data_out) noexcept {
  data* expected = data_out->load();

  {
    std::unique_lock<std::mutex> lock(mtx);
    do {
      this_thread.owner = expected;
      std::this_thread::yield();
    } while (!data_out->compare_exchange_strong(expected, &this_thread));

    if (this_thread.owner != nullptr) {
      // Check deadlock
      auto owner = this_thread.owner;
      do {
        if (owner == &this_thread) [[unlikely]] {
          std::abort();
        }
        owner = owner->owner;
      } while (owner != nullptr);

      // Wait until unparked
      do {
        this_thread.cv.wait(lock);
      } while (this_thread.owner != nullptr);
    }
  }
}

void unpark(data* data) noexcept {
  assert(data);
  assert(this_thread.owner == nullptr);

  auto data_to_unpark = data;
  while (data_to_unpark->owner != &this_thread) {
    assert(data_to_unpark != nullptr);
    data_to_unpark = data_to_unpark->owner;
  }

  {
    std::unique_lock<std::mutex> lock(mtx);
    data_to_unpark->owner = nullptr;
  }
  data_to_unpark->cv.notify_one();
}

}  // namespace

deadlock_safe_mutex3::deadlock_safe_mutex3() noexcept : data_(nullptr) {}

deadlock_safe_mutex3::~deadlock_safe_mutex3() {
  if (data_ != nullptr) {
    std::abort();
  }
}

void deadlock_safe_mutex3::lock() noexcept {
  // Try fast spinlock acquisition
  data* last_owner = nullptr;
  uint32_t repeat_count = spin_repeat_count;
  do {
    last_owner = nullptr;
    if (data_.compare_exchange_strong(last_owner, &this_thread)) {
      return;
    }
    std::this_thread::yield();
    if ((repeat_count & 1023) == 0)
      std::this_thread::sleep_for(std::chrono::nanoseconds(1));
  } while (--repeat_count > 0);

  // Check for recursive locking
  if (data_.load() == &this_thread) [[unlikely]] {
    std::abort();
  }

  // Park the thread
  park(&data_);
}

bool deadlock_safe_mutex3::try_lock() noexcept {
  data* expected = nullptr;
  return data_.compare_exchange_strong(expected, &this_thread);
}

void deadlock_safe_mutex3::unlock() noexcept {
  // Try fast unlock first
  data* expected = &this_thread;
  if (data_.compare_exchange_strong(expected, nullptr)) {
    assert(this_thread.owner == nullptr);
    return;
  }

  // Double unlock ?
  if (expected == nullptr) {
    std::abort();
  }

  // If data does not contain this thread, then it is an awaiter.
  unpark(expected);
}
