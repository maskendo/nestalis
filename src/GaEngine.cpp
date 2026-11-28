#include "nestalis/GaEngine.hpp"

#include <algorithm>
#include <atomic>
#include <numeric>
#include <thread>

namespace nestalis
{

std::vector<Individual> GaEngine::initialize (int nPieces, int population, unsigned seed)
{
   std::vector<int> base (static_cast<size_t> (std::max (0, nPieces)));
   std::iota (base.begin (), base.end (), 0);

   std::mt19937 rng (seed);
   std::vector<Individual> pop (static_cast<size_t> (std::max (0, population)));
   for (auto &ind : pop) {
      ind.order = base;
      std::shuffle (ind.order.begin (), ind.order.end (), rng);
      ind.rotIndex.assign (base.size (), -1);
      ind.fitness = 0.0;
      ind.evaluated = false;
   }
   return pop;
}

int GaEngine::evaluate (std::vector<Individual> &pop, const std::function<double (const Individual &)> &fitness,
                        int threads)
{
   std::vector<Individual *> todo;
   for (auto &ind : pop) {
      if (!ind.evaluated) {
         todo.push_back (&ind);
      }
   }
   if (todo.empty ()) {
      return 0;
   }

   std::atomic<size_t> next {0};
   auto work = [&] {
      for (;;) {
         const size_t i = next.fetch_add (1);
         if (i >= todo.size ()) {
            return;
         }
         todo[i]->fitness = fitness (*todo[i]);
         todo[i]->evaluated = true;
      }
   };

   const size_t n = std::min (todo.size (), static_cast<size_t> (std::max (1, threads)));
   std::vector<std::thread> workers;
   for (size_t t = 1; t < n; ++t) {
      workers.emplace_back (work);
   }
   work ();
   for (auto &w : workers) {
      w.join ();
   }
   return static_cast<int> (todo.size ());
}

Individual GaEngine::crossover (const Individual &a, const Individual &b, std::mt19937 &rng)
{
   const size_t n = a.order.size ();
   Individual child;
   child.order.assign (n, -1);
   child.rotIndex = a.rotIndex;
   if (n == 0) {
      return child;
   }

   std::uniform_int_distribution<size_t> pick (0, n - 1);
   size_t lo = pick (rng), hi = pick (rng);
   if (lo > hi) {
      std::swap (lo, hi);
   }

   std::vector<char> used (n, 0);
   for (size_t i = lo; i <= hi; ++i) {
      child.order[i] = a.order[i];
      used[static_cast<size_t> (a.order[i])] = 1;
   }
   size_t pos = (hi + 1) % n;
   for (size_t k = 0; k < n; ++k) {
      const int gene = b.order[(hi + 1 + k) % n];
      if (!used[static_cast<size_t> (gene)]) {
         child.order[pos] = gene;
         used[static_cast<size_t> (gene)] = 1;
         pos = (pos + 1) % n;
      }
   }

   // Rotation genes: taken from either parent, copy by copy.
   std::bernoulli_distribution coin (0.5);
   for (size_t c = 0; c < child.rotIndex.size () && c < b.rotIndex.size (); ++c) {
      if (coin (rng)) {
         child.rotIndex[c] = b.rotIndex[c];
      }
   }
   return child;
}

void GaEngine::mutate (Individual &ind, std::mt19937 &rng, const GaParams &params)
{
   const size_t n = ind.order.size ();
   if (n < 2) {
      return;
   }
   std::uniform_int_distribution<size_t> pick (0, n - 1);
   std::uniform_int_distribution<int> kind (0, params.rotations > 1 ? 3 : 2);
   std::geometric_distribution<int> count (0.6); // usually 1 change, sometimes a few

   for (int k = 0, changes = 1 + count (rng); k < changes; ++k) {
      switch (kind (rng)) {
         case 0: { // swap two copies
            std::swap (ind.order[pick (rng)], ind.order[pick (rng)]);
            break;
         }
         case 1: { // move one copy somewhere else
            const size_t from = pick (rng), to = pick (rng);
            const int gene = ind.order[from];
            ind.order.erase (ind.order.begin () + static_cast<std::ptrdiff_t> (from));
            ind.order.insert (ind.order.begin () + static_cast<std::ptrdiff_t> (to), gene);
            break;
         }
         case 2: { // reverse a short run
            const size_t start = pick (rng);
            const size_t len = std::min (n - start, static_cast<size_t> (2 + rng () % 4));
            std::reverse (ind.order.begin () + static_cast<std::ptrdiff_t> (start),
                          ind.order.begin () + static_cast<std::ptrdiff_t> (start + len));
            break;
         }
         default: { // pin or free the rotation of one copy
            if (!ind.rotIndex.empty ()) {
               std::uniform_int_distribution<int> rot (-1, params.rotations - 1);
               ind.rotIndex[pick (rng) % ind.rotIndex.size ()] = rot (rng);
            }
            break;
         }
      }
   }
   ind.evaluated = false;
}

void GaEngine::evolve (std::vector<Individual> &pop, std::mt19937 &rng, const GaParams &params)
{
   const size_t n = pop.size ();
   if (n < 2) {
      return;
   }
   std::stable_sort (pop.begin (), pop.end (), [] (const Individual &a, const Individual &b) {
      return a.fitness < b.fitness;
   });

   // Rank selection: the best individual is n times more likely to be picked than the worst.
   std::vector<double> weights (n);
   for (size_t i = 0; i < n; ++i) {
      weights[i] = static_cast<double> (n - i);
   }
   std::discrete_distribution<size_t> select (weights.begin (), weights.end ());
   std::bernoulli_distribution doMutate (params.mutationRate);

   std::vector<Individual> next;
   next.reserve (n);
   const size_t elite = std::min (n, static_cast<size_t> (std::max (1, params.elite)));
   for (size_t i = 0; i < elite; ++i) {
      next.push_back (pop[i]);
   }
   while (next.size () < n) {
      const Individual &a = pop[select (rng)];
      const Individual &b = pop[select (rng)];
      Individual child = crossover (a, b, rng);
      child.evaluated = false;
      // A child identical to a parent would be a wasted evaluation: always change it a little.
      if (doMutate (rng) || child.order == a.order) {
         mutate (child, rng, params);
      }
      next.push_back (std::move (child));
   }
   pop = std::move (next);
}

} // namespace nestalis
