#include "deadlock_safe_mutex.h"

#include <assert.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

namespace {

static constexpr uint32_t has_awaiters = 1 << 31;
static constexpr uint32_t owner_mask = ~has_awaiters;
static constexpr uint32_t no_owner = 0xFFFF'FFFF & owner_mask;
static constexpr uint32_t spin_repeat_count = 1;
static constexpr int32_t no_index = -1;

struct thread_data {
  int32_t owner = no_index;
  int32_t waiter = no_index;
  std::unique_ptr<std::condition_variable> cv =
      std::make_unique<std::condition_variable>();
  int32_t next_free_id = no_index;
};

std::mutex mtx;

int next_free_index = no_index;
std::vector<thread_data> threads_data{};

int add_thread_data_index() {
  std::unique_lock<std::mutex> lock(mtx);
  if (next_free_index == no_index) {
    threads_data.push_back(thread_data());
    return threads_data.size() - 1;
  }

  const auto result = next_free_index;
  next_free_index = threads_data[result].next_free_id;
  threads_data[result].next_free_id = no_index;
  return result;
}

void remove_thread_data_index(int index) {
  std::unique_lock<std::mutex> lock(mtx);

  auto& thread_data = threads_data[index];

  if (thread_data.waiter != no_index || thread_data.owner != no_index) {
    std::abort();  // Thread being removed is still waiting
  }

  thread_data.next_free_id = next_free_index;
  next_free_index = index;
}

struct thread_local_data {
  int index;
  thread_local_data() : index(add_thread_data_index()) {}
  ~thread_local_data() { remove_thread_data_index(index); }
};

thread_local thread_local_data this_thread;

void park(std::atomic<uint32_t>* owner_out, int32_t* waiter_out, const int32_t waiter_index) noexcept {
  std::unique_lock<std::mutex> lock(mtx);

  auto& waiter_data = threads_data[waiter_index];

  assert(waiter_data.waiter == no_index);

  // Set awaiter mark
  uint32_t owner = owner_out->load();
  while ((owner & has_awaiters) == 0) {
    if (owner == no_owner) {
      // It looks like previous owner thread freed mutex, try to become the
      // owner directly
      assert(*waiter_out == no_index);
      const auto new_owner = static_cast<uint32_t>(waiter_index);
      if (owner_out->compare_exchange_strong(owner, new_owner)) {
        // Successfully became the owner, no need to park
        return;
      }
    } else if (owner_out->compare_exchange_strong(owner,
                                                  owner | has_awaiters)) {
      // Successfully marked that there are awaiters, proceed to parking
      break;
    }
    std::this_thread::yield();
  }

  // Owner can be changed during marking
  const auto owner_index = owner & owner_mask;

  {
    // Deadlock detection
    auto it = &threads_data[owner_index];
    while (it->owner != no_index) {
      if (it->owner == waiter_index) [[unlikely]] {
        std::abort();  // Deadlock detected
      }
      it = &threads_data[it->owner];
    }
  }

  if (*waiter_out == no_index) {
    // Add the waiter as the first waiter
    *waiter_out = waiter_index;
    waiter_data.owner = owner_index;
  } else {
    // Add the waiter to the end of the waiters list
    auto it = &threads_data[*waiter_out];
    while (it->waiter != no_index) {
      it = &threads_data[it->waiter];
    }
    it->waiter = waiter_index;
    auto new_owner_index = it - threads_data.data();
    waiter_data.owner = new_owner_index;
  }

  // Wait until unparked
  auto cv = waiter_data.cv.get();
  do {
    cv->wait(lock);
  } while (threads_data[waiter_index].owner != no_index);
}

void unpark(std::atomic<uint32_t>* owner_out, int32_t* waiter_out, uint32_t owner) noexcept {
  std::unique_lock<std::mutex> lock(mtx);

  // Pick the next owner
  auto& old_owner = threads_data[owner];
  assert(old_owner.owner == no_index);
  assert(old_owner.waiter == no_index);
  assert(*waiter_out != no_index);

  auto new_owner_index = *waiter_out;
  auto& new_owner = threads_data[new_owner_index];
  new_owner.owner = no_index;
  owner_out->store(new_owner.waiter == no_index
                       ? new_owner_index
                       : new_owner_index | has_awaiters);
  *waiter_out = new_owner.waiter;
  new_owner.waiter = no_index;

  lock.unlock();

  // Notify the new owner
  new_owner.cv->notify_one();
}

}  // namespace

deadlock_safe_mutex::deadlock_safe_mutex() noexcept
    : owner_id(no_owner), waiter_id(no_index) {}

deadlock_safe_mutex::~deadlock_safe_mutex() { assert(owner_id == no_owner); }

void deadlock_safe_mutex::lock() noexcept {
  const uint32_t this_index = this_thread.index;

  // Try fast spinlock acquisition
  uint32_t last_owner = no_owner;
  uint32_t repeat_count = spin_repeat_count;
  do {
    last_owner = no_owner;
    if (owner_id.compare_exchange_strong(last_owner, this_index)) {
      return;
    }
    std::this_thread::yield();
  } while (--repeat_count > 0);

  // Check for self-deadlock
  if ((owner_id.load() & owner_mask) == this_index) [[unlikely]] {
    std::abort();
  }

  // Park the thread
  park(&owner_id, &waiter_id, this_index);

  assert((owner_id.load() & owner_mask) == this_index);
}

bool deadlock_safe_mutex::try_lock() noexcept {
  const uint32_t this_index = this_thread.index;
  auto old_owner = no_owner;
  return owner_id.compare_exchange_strong(old_owner, this_index);
}

void deadlock_safe_mutex::unlock() noexcept {
  // Try fast unlock first
  const uint32_t this_index = this_thread.index;
  uint32_t current_index = this_index;
  if (owner_id.compare_exchange_strong(current_index, no_owner)) {
    return;
  }

  if ((owner_id.load() & owner_mask) != this_index) [[unlikely]] {
    std::abort();  // Unlock of unowned mutex
  }

  unpark(&owner_id, &waiter_id, this_index);
}
