#pragma once
#include "Export.hpp"
#include "io/SvgParser.hpp"

#include <functional>
#include <random>
#include <vector>

namespace nestalis
{

/**
 * @brief One candidate layout for the genetic search.
 *
 * `order` is a permutation of the copies to place (the placer takes them in this order) and
 * `rotIndex[c]` pins the rotation of copy `c` (-1 = let the placer pick the best rotation).
 * Note that `rotIndex` is indexed by copy, not by position in `order`.
 */
struct Individual {
   std::vector<int> order;
   std::vector<int> rotIndex;
   double fitness {0.0}; ///< Lower is better. Only meaningful when `evaluated` is true.
   bool evaluated {false};
};

/// Tuning of GaEngine::evolve().
struct GaParams {
   int rotations {1}; ///< Number of allowed rotations (rotation genes are in [-1, rotations)).
   int elite {2}; ///< Best individuals copied unchanged to the next generation.
   double mutationRate {0.5}; ///< Probability that a child is mutated at all.
};

/**
 * @brief Minimal genetic algorithm over part order and rotation (the search used by NestingSolver).
 *
 * It knows nothing about geometry: the caller supplies the fitness function.
 */
struct NESTALIS_API GaEngine {
   /// Random population: shuffled orders, all rotations free (-1).
   static std::vector<Individual> initialize (int nPieces, int population, unsigned seed);

   /**
    * @brief Evaluates every individual that is not evaluated yet.
    *
    * @param fitness Fitness function (lower is better). Must be thread-safe when threads > 1.
    * @param threads Worker threads (values < 1 are treated as 1).
    * @return Number of individuals evaluated.
    */
   static int evaluate (std::vector<Individual> &pop, const std::function<double (const Individual &)> &fitness,
                        int threads = 1);

   /**
    * @brief Replaces the population by the next generation.
    *
    * The `elite` best survive unchanged (and stay evaluated); the rest are children obtained by
    * order crossover of two rank-selected parents followed by mutation. All individuals must be
    * evaluated.
    */
   static void evolve (std::vector<Individual> &pop, std::mt19937 &rng, const GaParams &params);

   /// Order crossover (OX): keeps a slice of `a`, fills the rest in the order of `b`.
   static Individual crossover (const Individual &a, const Individual &b, std::mt19937 &rng);

   /// Random small change: swap two copies, move one, reverse a short run, or change a rotation.
   static void mutate (Individual &ind, std::mt19937 &rng, const GaParams &params);
};

} // namespace nestalis
