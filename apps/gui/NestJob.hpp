#pragma once
#include "nestalis/NestingSolver.hpp"

#include <QElapsedTimer>
#include <QThread>

#include <atomic>
#include <mutex>
#include <vector>

/**
 * Runs NestingSolver::solve() in a background thread so the window stays responsive.
 * The inputs are copied in; read the result after QThread::finished.
 *
 * While the optimisation runs, improved() is emitted every time a better layout is found;
 * latest() returns that layout. stop() ends the run keeping the best layout so far.
 */
class NestJob : public QThread
{
   Q_OBJECT

public:
   NestJob (std::vector<nestalis::Part> parts, nestalis::Bin bin, nestalis::NestConfig config, QObject *parent = nullptr)
      : QThread (parent)
      , parts_ (std::move (parts))
      , bin_ (std::move (bin))
      , config_ (std::move (config))
   {
   }

   /// Stops as soon as possible. The best layout found so far (if any) is kept.
   void stop () { stopped_.store (true); }

   /// Best layout found so far (thread-safe; valid after the first improved() signal).
   nestalis::Solution latest () const
   {
      std::lock_guard<std::mutex> lock (mutex_);
      return latest_;
   }

   const std::vector<nestalis::Part> &parts () const { return parts_; }
   const nestalis::Bin &bin () const { return bin_; }
   const nestalis::NestConfig &config () const { return config_; }
   const nestalis::Solution &solution () const { return solution_; }
   qint64 elapsedMs () const { return elapsedMs_; }
   QString error () const { return error_; }

signals:
   /// First pass: copies placed so far.
   void progress (int done, int total);

   /// A better layout is available through latest().
   void improved (int generation);

   /// Optimisation heartbeat.
   void generation (int generation, int evaluations);

protected:
   void run () override
   {
      QElapsedTimer timer;
      timer.start ();
      config_.onProgress = [this] (int done, int total) {
         emit progress (done, total);
         return !stopped_.load ();
      };
      config_.shouldStop = [this] { return stopped_.load (); };
      config_.onImproved = [this] (const nestalis::Solution &solution, int gen) {
         {
            std::lock_guard<std::mutex> lock (mutex_);
            latest_ = solution;
         }
         emit improved (gen);
      };
      config_.onGeneration = [this] (int gen, int evaluations) { emit generation (gen, evaluations); };
      try {
         solution_ = nestalis::NestingSolver::solve (parts_, bin_, config_);
      } catch (const std::exception &e) {
         error_ = QString::fromUtf8 (e.what ());
      } catch (...) {
         error_ = QStringLiteral ("unknown error");
      }
      elapsedMs_ = timer.elapsed ();
   }

private:
   std::vector<nestalis::Part> parts_;
   nestalis::Bin bin_;
   nestalis::NestConfig config_;
   nestalis::Solution solution_;
   nestalis::Solution latest_;
   mutable std::mutex mutex_;
   std::atomic<bool> stopped_ {false};
   qint64 elapsedMs_ {0};
   QString error_;
};
