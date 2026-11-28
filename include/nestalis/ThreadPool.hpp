#pragma once
#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace nestalis
{

class ThreadPool
{
public:
   explicit ThreadPool (size_t threads = std::thread::hardware_concurrency ());
   ~ThreadPool ();

   template <class F, class... Args> auto enqueue (F &&f, Args &&...args) -> std::future<decltype (f (args...))>;

   void waitIdle ();

private:
   std::vector<std::thread> workers;
   std::queue<std::function<void ()>> tasks;
   std::mutex queue_mutex;
   std::condition_variable condition;
   bool stop = false;
};

} // namespace nestalis