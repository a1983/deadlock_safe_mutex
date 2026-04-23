#include <assert.h>

#include <atomic>
#include <mutex>
#include <thread>

#include "deadlock_safe_mutex2.h"

struct deadlock_safe_mutex2::data {
  std::mutex mtx;
  std::condition_variable cv;
  std::atomic<data*> owner{nullptr};
};

namespace {

static constexpr uint32_t spin_repeat_count = 256 * 2 - 1;

using data = deadlock_safe_mutex2::data;

thread_local data this_thread;

void park(std::atomic<data*>* data_out) noexcept {
  data* expected = data_out->load();

  {
    std::unique_lock<std::mutex> lock(this_thread.mtx);
    do {
      this_thread.owner.store(expected, std::memory_order_release);
      std::this_thread::yield();
    } while (!data_out->compare_exchange_strong(expected, &this_thread));

    // Park the thread only if there is an owner. If there is no owner, it means
    // the mutex was freed.
    if (this_thread.owner.load(std::memory_order_acquire) != nullptr) {
      // Check deadlock by traversing the owner chain using atomic loads.
      auto owner = this_thread.owner.load(std::memory_order_acquire);
      while (owner != nullptr) {
        if (owner == &this_thread) [[unlikely]] {
          std::abort();
        }
        owner = owner->owner.load(std::memory_order_acquire);
      }

      // Wait until unparked
      do {
        this_thread.cv.wait(lock);
      } while (this_thread.owner.load(std::memory_order_acquire) != nullptr);
    }
  }
}

void unpark(data* data) noexcept {
  assert(data);
  assert(this_thread.owner.load(std::memory_order_acquire) == nullptr);

  // We don't lock queue mutex here because we are guaranteed that the thread is
  // parked and won't modify the head of queue.
  auto data_to_unpark = data;
  while (data_to_unpark->owner.load(std::memory_order_acquire) != &this_thread) {
    data_to_unpark = data_to_unpark->owner.load(std::memory_order_acquire);
    assert(data_to_unpark != nullptr);
  }

  {
    std::unique_lock<std::mutex> lock(data_to_unpark->mtx);
    data_to_unpark->owner.store(nullptr, std::memory_order_release);
    data_to_unpark->cv.notify_one();
  }
}

}  // namespace

deadlock_safe_mutex2::deadlock_safe_mutex2() noexcept : data_(nullptr) {}

deadlock_safe_mutex2::~deadlock_safe_mutex2() {
  if (data_ != nullptr) {
    std::abort();
  }
}

void deadlock_safe_mutex2::lock() noexcept {
  // Try fast spinlock acquisition
  int repeat_count = spin_repeat_count;
  data* last_owner = nullptr;
  do {
    last_owner = nullptr;
    if (data_.compare_exchange_strong(last_owner, &this_thread)) {
      return;
    }
    std::this_thread::yield();
  } while (--repeat_count > 0);

  // Check for recursive locking
  if (data_.load() == &this_thread) [[unlikely]] {
    std::abort();
  }

  // Park the thread
  park(&data_);
}

bool deadlock_safe_mutex2::try_lock() noexcept {
  data* expected = nullptr;
  return data_.compare_exchange_strong(expected, &this_thread);
}

void deadlock_safe_mutex2::unlock() noexcept {
  // Try fast unlock first
  data* expected = &this_thread;
  if (data_.compare_exchange_strong(expected, nullptr)) {
    assert(this_thread.owner.load(std::memory_order_acquire) == nullptr);
    return;
  }

  // Double unlock ?
  if (expected == nullptr) {
    std::abort();
  }

  // If data does not contain this thread, then it is an awaiter.
  unpark(expected);
}
