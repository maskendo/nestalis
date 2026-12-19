#pragma once
#include "nestalis/NestingSolver.hpp"

#include <QElapsedTimer>
#include <QThread>
#include <QTimer>

// A web browser without threads, where the program can pause and let the page run (asyncify): Qt 6.4
// built for it says so (QT_HAVE_EMSCRIPTEN_ASYNCIFY); with Qt 6.5 and later it is chosen when
// linking, and apps/gui/CMakeLists.txt says so (NESTALIS_WASM_ASYNCIFY).
#if defined(QT_HAVE_EMSCRIPTEN_ASYNCIFY) || defined(NESTALIS_WASM_ASYNCIFY)
#define NESTALIS_CAN_YIELD 1
/// Pauses until the page has drawn a frame (and taken the clicks), then goes on (main.cpp).
void nestalisLetThePageDraw ();
#endif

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

   /// Starts the work: in its own thread; where there are none (a web browser), here, a moment
   /// later, and then finishedHere() says it is done.
   void begin ()
   {
#if QT_CONFIG(thread)
      start ();
#else
      QTimer::singleShot (0, this, [this] {
         run ();
         emit finishedHere ();
      });
#endif
   }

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

   /// The work is done, where it ran without a thread of its own (see begin()).
   void finishedHere ();

protected:
   void run () override
   {
      QElapsedTimer timer;
      timer.start ();
      config_.onProgress = [this] (int done, int total) {
         emit progress (done, total);
         giveTheBrowserATurn ();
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
      config_.onGeneration = [this] (int gen, int evaluations) {
         emit generation (gen, evaluations);
         giveTheBrowserATurn ();
      };
#if defined(NESTALIS_CAN_YIELD) && !QT_CONFIG(thread)
      // Also inside every layout tried (the turned versions of the first one, each fill of the
      // search): without it the browser waited for whole layouts and said the page was stuck.
      config_.onTick = [this] { giveTheBrowserATurn (); };
#endif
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
   /// In a web browser, now and then, the page is let redraw the window and take the clicks
   /// (Stop): the work goes on where it was. Elsewhere it runs in its own thread: nothing to do.
   void giveTheBrowserATurn ()
   {
#if defined(NESTALIS_CAN_YIELD) && !QT_CONFIG(thread)
      if (turn_.isValid () && turn_.elapsed () < 150) {
         return;
      }
      nestalisLetThePageDraw (); // the window shows the progress and Stop can be clicked
      turn_.start ();
#endif
   }

   QElapsedTimer turn_;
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
