#include "benchmarks.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

// #include "deadlock_safe_mutex.h"

#include "deadlock_safe_mutex2.h"
using deadlock_safe_mutex = deadlock_safe_mutex2;

//#include "deadlock_safe_mutex3.h"
// using deadlock_safe_mutex = deadlock_safe_mutex3;

#include "spinlock.h"

static int num_threads = std::thread::hardware_concurrency() + 1;
constexpr int repeat_count = 5;

namespace {

template <typename MutexType>
void run_benchmark_one_mutex_many_threads(const char* name) {
  constexpr int iterations_per_thread = 10;

  MutexType mtx{};
  int counter{0};

  auto start = std::chrono::high_resolution_clock::now();
  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&]() {
      for (int i = 0; i < iterations_per_thread; ++i) {
        mtx.lock();
        ++counter;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        mtx.unlock();
      }
    });
  }
  for (auto& th : threads) th.join();

  auto end = std::chrono::high_resolution_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();

  std::cout << name << " (one mutex, many threads): " << std::setw(10)
            << duration << " ms, counter=" << counter << std::endl;
}

template <typename MutexType>
void run_benchmark_many_mutexes(const char* name) {
  constexpr int iterations_per_thread = 10000;
  constexpr int num_mutexes = 100;
  constexpr int num_test_thread = 6;
  std::vector<MutexType> mutexes(num_mutexes);
  int counter{0};
  auto start = std::chrono::high_resolution_clock::now();
  std::vector<std::thread> threads;
  for (int t = 0; t < num_test_thread; ++t) {
    threads.emplace_back([&]() {
      for (int i = 0; i < iterations_per_thread; ++i) {
        for (auto it = mutexes.begin(); it != mutexes.end(); ++it) {
          it->lock();
        }
        ++counter;
        for (auto it = mutexes.rbegin(); it != mutexes.rend(); ++it) {
          it->unlock();
        }
      }
    });
  }

  for (auto& th : threads) th.join();
  auto end = std::chrono::high_resolution_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();
  std::cout << name << " (many mutexes): " << std::setw(10) << duration
            << " ms, counter=" << counter << std::endl;
}

template <typename MutexType>
void benchmark_one_writer_many_readers(const char* name) {
  constexpr int iterations_per_thread = 10;
  const int num_readers = num_threads - 1;
  MutexType mtx, mtx2;
  int64_t acc{0}, counter{0};
  auto start = std::chrono::high_resolution_clock::now();
  std::vector<std::thread> threads;

  int64_t write_iterations = 0;

  std::atomic<bool> is_work{true};
  std::thread writer_thread([&] {
    while (is_work.load(std::memory_order_relaxed)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      mtx.lock();
      counter += std::rand() % 9;
      ++write_iterations;
      mtx.unlock();
    }
  });

  for (int t = 0; t < num_readers; ++t) {
    threads.emplace_back([&]() {
      for (int i = 0; i < iterations_per_thread; ++i) {
        mtx.lock();
        auto counter_copy = counter;
        mtx.unlock();

        std::this_thread::sleep_for(std::chrono::milliseconds(1));

        mtx2.lock();
        acc += counter_copy;
        mtx2.unlock();
      }
    });
  }
  for (auto& th : threads) th.join();
  is_work.store(false, std::memory_order_relaxed);
  writer_thread.join();
  auto end = std::chrono::high_resolution_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();
  std::cout << name << " (one writer, many readers): " << std::setw(10)
            << duration << " ms, acc=" << acc / 1e9
            << ", write_iterations=" << write_iterations << std::endl;
}

template <typename MutexType>
void benchmark_high_contention(const char* name) {
  MutexType mtx1, mtx2, mtx3;
  int counter{0};
  auto start = std::chrono::high_resolution_clock::now();
  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&]() {
      for (int i = 0; i < 100000; ++i) {
        if (i % 2 == 0) {
          mtx1.lock();
          mtx2.lock();
          mtx3.lock();
          ++counter;
          mtx1.unlock();
          mtx2.unlock();
          mtx3.unlock();
        } else {
          mtx1.lock();
          mtx2.lock();
          mtx3.lock();
          ++counter;
          mtx3.unlock();
          mtx2.unlock();
          mtx1.unlock();
        }
      }
    });
  }
  for (auto& th : threads) th.join();
  auto end = std::chrono::high_resolution_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();
  std::cout << name << " (high contention): " << std::setw(10) << duration
            << " ms, counter=" << counter << std::endl;
}

template <typename MutexType>
void benchmark_low_contention(const char* name) {
  MutexType mtx1, mtx2, mtx3;
  MutexType mtx4, mtx5, mtx6;
  int counter1{0}, counter2{0};
  auto start = std::chrono::high_resolution_clock::now();
  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads * 2; ++t) {
    threads.emplace_back([&, t] {
      for (int i = 0; i < 100000; ++i) {
        if (t % 2 == 0) {
          mtx1.lock();
          mtx2.lock();
          mtx3.lock();
          ++counter1;
          mtx1.unlock();
          mtx2.unlock();
          mtx3.unlock();
        } else {
          mtx4.lock();
          mtx5.lock();
          mtx6.lock();
          ++counter2;
          mtx6.unlock();
          mtx5.unlock();
          mtx4.unlock();
        }
      }
    });
  }
  for (auto& th : threads) th.join();
  const auto total_counter = counter1 + counter2;
  auto end = std::chrono::high_resolution_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();
  std::cout << name << " (low contention): " << std::setw(10) << duration
            << " ms, counter=" << total_counter << std::endl;
}

template <typename MutexType>
void benchmark_uncontended_latency(const char* name) {
  constexpr int iterations = 1'000'000;
  MutexType mtx{};
  int counter{0};

  auto start = std::chrono::high_resolution_clock::now();
  for (int i = 0; i < iterations; ++i) {
    mtx.lock();
    ++counter;
    mtx.unlock();
  }
  auto end = std::chrono::high_resolution_clock::now();

  auto ns =
      std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
  std::cout << name << " (uncontended latency): " << std::setw(10)
            << ns / iterations << " ns/op" << std::endl;
}

template <typename MutexType>
void benchmark_contended_latency(const char* name) {
  constexpr int iterations = 100'000;
  MutexType mtx{};
  int counter{0};
  std::atomic<int64_t> total_wait_ns{0};

  auto start = std::chrono::high_resolution_clock::now();
  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&]() {
      for (int i = 0; i < iterations; ++i) {
        auto before = std::chrono::high_resolution_clock::now();
        mtx.lock();
        auto after = std::chrono::high_resolution_clock::now();
        total_wait_ns.fetch_add(
            std::chrono::duration_cast<std::chrono::nanoseconds>(after - before)
                .count(),
            std::memory_order_relaxed);
        ++counter;
        before = std::chrono::high_resolution_clock::now();
        mtx.unlock();
        auto after_unlock = std::chrono::high_resolution_clock::now();
        total_wait_ns.fetch_add(
            std::chrono::duration_cast<std::chrono::nanoseconds>(after_unlock -
                                                                  before)
                .count(),
            std::memory_order_relaxed);
      }
    });
  }
  for (auto& th : threads) th.join();
  auto end = std::chrono::high_resolution_clock::now();

  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();
  int64_t total_ops = static_cast<int64_t>(num_threads) * iterations;
  std::cout << name << " (contended latency):   " << std::setw(10)
            << total_wait_ns.load() / total_ops << " ns/op, " << duration
            << " ms total" << std::endl;
}

template <typename MutexType>
void benchmark_handoff_latency(const char* name) {
  constexpr int iterations = 100'000;
  MutexType mtx{};
  std::atomic<int> turn{0};
  std::atomic<int64_t> total_wait_ns{0};

  std::thread t1([&]() {
    for (int i = 0; i < iterations; ++i) {
      while (turn.load(std::memory_order_relaxed) != 0)
        ;
      auto before = std::chrono::high_resolution_clock::now();
      mtx.lock();
      auto after = std::chrono::high_resolution_clock::now();
      total_wait_ns.fetch_add(
          std::chrono::duration_cast<std::chrono::nanoseconds>(after - before)
              .count(),
          std::memory_order_relaxed);
      turn.store(1, std::memory_order_release);
      mtx.unlock();
    }
  });

  std::thread t2([&]() {
    for (int i = 0; i < iterations; ++i) {
      while (turn.load(std::memory_order_relaxed) != 1)
        ;
      auto before = std::chrono::high_resolution_clock::now();
      mtx.lock();
      auto after = std::chrono::high_resolution_clock::now();
      total_wait_ns.fetch_add(
          std::chrono::duration_cast<std::chrono::nanoseconds>(after - before)
              .count(),
          std::memory_order_relaxed);
      turn.store(0, std::memory_order_release);
      mtx.unlock();
    }
  });

  t1.join();
  t2.join();

  int64_t total_ops = 2LL * iterations;
  std::cout << name << " (handoff latency):     " << std::setw(10)
            << total_wait_ns.load() / total_ops << " ns/op" << std::endl;
}

template <typename MutexType>
void real_life_cache(const char* name) {
  constexpr int iterations = 100'000;
  constexpr int cache_size = 1000;

  MutexType mtx;
  std::unordered_map<int, std::string> cache;

  for (int i = 0; i < cache_size; ++i) {
    cache[i] = "value_" + std::to_string(i);
  }

  std::atomic<int64_t> hits{0}, misses{0};
  auto start = std::chrono::high_resolution_clock::now();

  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&, t] {
      for (int i = 0; i < iterations; ++i) {
        int key = (t * 7 + i * 13) % (cache_size + 100);

        mtx.lock();
        auto it = cache.find(key);
        if (it != cache.end()) {
          auto len = it->second.size();
          (void)len;
          ++hits;
        } else {
          if (i % 10 == 0) {
            cache[key] = "new_" + std::to_string(key);
          }
          ++misses;
        }
        mtx.unlock();
      }
    });
  }
  for (auto& th : threads) th.join();

  auto end = std::chrono::high_resolution_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();
  std::cout << name << " (cache r/w):           " << std::setw(10) << duration
            << " ms, hits=" << hits << ", misses=" << misses << std::endl;
}

template <typename MutexType>
void real_life_stats_accumulator(const char* name) {
  constexpr int iterations = 500'000;

  struct Stats {
    int64_t count = 0;
    double sum = 0.0;
    double min_val = std::numeric_limits<double>::max();
    double max_val = std::numeric_limits<double>::lowest();
  };

  MutexType mtx;
  Stats stats;

  auto start = std::chrono::high_resolution_clock::now();

  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&, t] {
      double local_val = static_cast<double>(t);
      for (int i = 0; i < iterations; ++i) {
        local_val = local_val * 0.999 + static_cast<double>(i % 100) * 0.001;

        mtx.lock();
        ++stats.count;
        stats.sum += local_val;
        if (local_val < stats.min_val) stats.min_val = local_val;
        if (local_val > stats.max_val) stats.max_val = local_val;
        mtx.unlock();
      }
    });
  }
  for (auto& th : threads) th.join();

  auto end = std::chrono::high_resolution_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();
  std::cout << name << " (stats accumulator):   " << std::setw(10) << duration
            << " ms, count=" << stats.count
            << ", avg=" << stats.sum / stats.count << std::endl;
}

template <typename MutexType>
void real_life_bank_transfers(const char* name) {
  constexpr int num_accounts = 6400;
  constexpr int iterations = 5'000'000;

  struct Account {
    MutexType mtx;
    int64_t balance = 1000;
  };

  std::vector<Account> accounts(num_accounts);
  std::atomic<int64_t> total_transfers{0};

  auto start = std::chrono::high_resolution_clock::now();

  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&, t] {
      for (int i = 0; i < iterations; ++i) {
        int from = (t * 7 + i * 3) % num_accounts;
        int to = (t * 13 + i * 11 + 1) % num_accounts;
        if (from == to) to = (to + 1) % num_accounts;

        int first = std::min(from, to);
        int second = std::max(from, to);

        accounts[first].mtx.lock();
        accounts[second].mtx.lock();

        int amount = (i % 50) + 1;
        if (accounts[from].balance >= amount) {
          accounts[from].balance -= amount;
          accounts[to].balance += amount;
          ++total_transfers;
        }

        accounts[second].mtx.unlock();
        accounts[first].mtx.unlock();
      }
    });
  }
  for (auto& th : threads) th.join();

  auto end = std::chrono::high_resolution_clock::now();
  auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();

  int64_t total_balance = 0;
  for (auto& a : accounts) total_balance += a.balance;

  std::cout << name << " (bank transfers):      " << std::setw(10) << duration
            << " ms, transfers=" << total_transfers
            << ", balance=" << total_balance << std::endl;
}

template <typename MutexType>
void benchmark_try_lock_pressure(const char* name) {
  constexpr int iterations = 200;
  MutexType mtx{};
  std::atomic<int64_t> successful{0};
  std::atomic<int64_t> failed{0};

  auto start = std::chrono::high_resolution_clock::now();
  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&]() {
      for (int i = 0; i < iterations; ++i) {
        if (mtx.try_lock()) {
          successful.fetch_add(1, std::memory_order_relaxed);
          // Keep lock briefly to create contention windows.
          std::this_thread::sleep_for(std::chrono::nanoseconds(200));
          mtx.unlock();
        } else {
          failed.fetch_add(1, std::memory_order_relaxed);
          std::this_thread::yield();
        }
      }
    });
  }
  for (auto& th : threads) th.join();
  auto end = std::chrono::high_resolution_clock::now();

  const auto duration =
      std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
          .count();
  const auto total_ops = successful.load() + failed.load();
  const auto success_rate =
      total_ops == 0 ? 0.0 : (100.0 * successful.load() / total_ops);
  std::cout << name << " (try_lock pressure):   " << std::setw(10) << duration
            << " ms, success=" << successful << ", fail=" << failed
            << ", success_rate=" << std::fixed << std::setprecision(1)
            << success_rate << "%" << std::defaultfloat << std::endl;
}

template <typename MutexType>
void benchmark_fairness_distribution(const char* name) {
  constexpr int run_ms = 1500;
  MutexType mtx{};
  std::atomic<bool> stop{false};
  std::vector<int64_t> per_thread_locks(num_threads, 0);

  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&, t]() {
      while (!stop.load(std::memory_order_relaxed)) {
        mtx.lock();
        ++per_thread_locks[t];
        mtx.unlock();
      }
    });
  }

  std::this_thread::sleep_for(std::chrono::milliseconds(run_ms));
  stop.store(true, std::memory_order_relaxed);
  for (auto& th : threads) th.join();

  int64_t min_count = per_thread_locks.empty() ? 0 : per_thread_locks[0];
  int64_t max_count = min_count;
  int64_t total = 0;
  for (auto count : per_thread_locks) {
    if (count < min_count) min_count = count;
    if (count > max_count) max_count = count;
    total += count;
  }
  const double imbalance =
      min_count == 0 ? 0.0 : static_cast<double>(max_count) / min_count;
  std::cout << name << " (fairness dist):       " << std::setw(10) << total
            << " ops, min=" << min_count << ", max=" << max_count
            << ", max/min=" << std::fixed << std::setprecision(2) << imbalance
            << std::defaultfloat << std::endl;
}

template <typename MutexType>
void benchmark_hold_time_sensitivity(const char* name, int hold_ns) {
  constexpr int iterations = 100;
  MutexType mtx{};
  std::atomic<int64_t> ops{0};

  auto start = std::chrono::high_resolution_clock::now();
  std::vector<std::thread> threads;
  for (int t = 0; t < num_threads; ++t) {
    threads.emplace_back([&]() {
      for (int i = 0; i < iterations; ++i) {
        mtx.lock();
        if (hold_ns > 0) {
          std::this_thread::sleep_for(std::chrono::nanoseconds(hold_ns));
        }
        mtx.unlock();
        ops.fetch_add(1, std::memory_order_relaxed);
      }
    });
  }
  for (auto& th : threads) th.join();
  auto end = std::chrono::high_resolution_clock::now();
  const auto duration_ns =
      std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
  const auto ns_per_op =
      ops.load() == 0 ? 0 : static_cast<int64_t>(duration_ns / ops.load());

  std::cout << name << " (hold " << std::setw(4) << hold_ns
            << " ns):        " << std::setw(10) << ns_per_op << " ns/op"
            << std::endl;
}

}  // namespace

int run_all_benchmarks() {
  const auto& deadlock_safe_mutex_text = "deadlock_safe_mutex";
  const auto& spinlock_text = "           spinlock";
  const auto& std_mutex_text = "         std::mutex";

  int repeat = repeat_count;
  while (repeat-- > 0) {
    //std::cout << "\n--- Basic Benchmarks ---\n";
    //std::cout << "\n";
    //run_benchmark_one_mutex_many_threads<deadlock_safe_mutex>(
    //    deadlock_safe_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //run_benchmark_one_mutex_many_threads<std::mutex>(std_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //run_benchmark_one_mutex_many_threads<spinlock>(spinlock_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));

    //std::cout << "\n";
    //run_benchmark_many_mutexes<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //run_benchmark_many_mutexes<std::mutex>(std_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //run_benchmark_many_mutexes<spinlock>(spinlock_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));

    //std::cout << "\n";
    //benchmark_one_writer_many_readers<deadlock_safe_mutex>(
    //    deadlock_safe_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //benchmark_one_writer_many_readers<std::mutex>(std_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //benchmark_one_writer_many_readers<spinlock>(spinlock_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));

    //std::cout << "\n";
    //benchmark_high_contention<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //benchmark_high_contention<std::mutex>(std_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //benchmark_high_contention<spinlock>(spinlock_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));

    //std::cout << "\n";
    //benchmark_low_contention<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //benchmark_low_contention<std::mutex>(std_mutex_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));
    //benchmark_low_contention<spinlock>(spinlock_text);
    //std::this_thread::sleep_for(std::chrono::milliseconds(500));

    std::cout << "\n--- Latency Benchmarks ---\n";
    benchmark_uncontended_latency<deadlock_safe_mutex>(
        deadlock_safe_mutex_text);
    benchmark_uncontended_latency<std::mutex>(std_mutex_text);
    benchmark_uncontended_latency<spinlock>(spinlock_text);

    std::cout << "\n";
    benchmark_contended_latency<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    benchmark_contended_latency<std::mutex>(std_mutex_text);
    benchmark_contended_latency<spinlock>(spinlock_text);

    std::cout << "\n";
    benchmark_handoff_latency<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    benchmark_handoff_latency<std::mutex>(std_mutex_text);
    benchmark_handoff_latency<spinlock>(spinlock_text);

    std::cout << "\n--- Tradeoff Benchmarks ---\n";
    benchmark_try_lock_pressure<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    benchmark_try_lock_pressure<std::mutex>(std_mutex_text);
    benchmark_try_lock_pressure<spinlock>(spinlock_text);

    std::cout << "\n";
    benchmark_fairness_distribution<deadlock_safe_mutex>(
        deadlock_safe_mutex_text);
    benchmark_fairness_distribution<std::mutex>(std_mutex_text);
    benchmark_fairness_distribution<spinlock>(spinlock_text);

    std::cout << "\n";
    benchmark_hold_time_sensitivity<deadlock_safe_mutex>(
        deadlock_safe_mutex_text, 0);
    benchmark_hold_time_sensitivity<std::mutex>(std_mutex_text, 0);
    benchmark_hold_time_sensitivity<spinlock>(spinlock_text, 0);

    std::cout << "\n";
    benchmark_hold_time_sensitivity<deadlock_safe_mutex>(
        deadlock_safe_mutex_text, 2'000);
    benchmark_hold_time_sensitivity<std::mutex>(std_mutex_text, 2'000);
    benchmark_hold_time_sensitivity<spinlock>(spinlock_text, 2'000);

    std::cout << "\n--- Real-life Benchmarks ---\n";
    real_life_cache<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    real_life_cache<std::mutex>(std_mutex_text);
    real_life_cache<spinlock>(spinlock_text);

    std::cout << "\n";
    real_life_stats_accumulator<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    real_life_stats_accumulator<std::mutex>(std_mutex_text);
    real_life_stats_accumulator<spinlock>(spinlock_text);

    std::cout << "\n";
    real_life_bank_transfers<deadlock_safe_mutex>(deadlock_safe_mutex_text);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    real_life_bank_transfers<std::mutex>(std_mutex_text);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    real_life_bank_transfers<spinlock>(spinlock_text);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  return 0;
}
