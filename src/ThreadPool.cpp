// src/ThreadPool.cpp
#include "nestalis/ThreadPool.hpp"
using namespace nestalis;

ThreadPool::ThreadPool (size_t threads)
{
   for (size_t i = 0; i < threads; ++i) {
      workers.emplace_back ([this] {
         for (;;) {
            std::function<void ()> task;
            {
               std::unique_lock<std::mutex> lock (queue_mutex);
               condition.wait (lock, [this] {
                  return stop || !tasks.empty ();
               });
               if (stop && tasks.empty ()) {
                  return;
               }
               task = std::move (tasks.front ());
               tasks.pop ();
            }
            task ();
         }
      });
   }
}

ThreadPool::~ThreadPool ()
{
   {
      std::unique_lock<std::mutex> lock (queue_mutex);
      stop = true;
   }
   condition.notify_all ();
   for (auto &t : workers) {
      t.join ();
   }
}

void ThreadPool::waitIdle ()
{
   for (;;) {
      std::unique_lock<std::mutex> lock (queue_mutex);
      if (tasks.empty ()) {
         break;
      }
      lock.unlock ();
      std::this_thread::sleep_for (std::chrono::milliseconds (5));
   }
}

template <class F, class... Args>
auto ThreadPool::enqueue (F &&f, Args &&...args) -> std::future<decltype (f (args...))>
{
   using Ret = decltype (f (args...));
   auto task = std::make_shared<std::packaged_task<Ret ()>> (std::bind (std::forward<F> (f), std::forward<Args> (args)...));
   std::future<Ret> res = task->get_future ();
   {
      std::unique_lock<std::mutex> lock (queue_mutex);
      tasks.emplace ([task] () {
         (*task) ();
      });
   }
   condition.notify_one ();
   return res;
}