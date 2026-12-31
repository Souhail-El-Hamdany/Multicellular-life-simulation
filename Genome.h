#pragma once

#include <SFML/Graphics.hpp>
#include <vector>
#include <random>


struct CellTraits {
    float radius = 4.0f;
    sf::Color color = sf::Color(255, 255, 255);
    float consumerPct = 50.0f;
    float producerPct = 0.0f;
    float storagePct = 0.0f;
    float sensorPct = 50.0f;
    float motorPct = 0.0f;
    
    float senseRange = 120.0f;
    float FOV = 2.0f * 3.14159f; // 360 degrees in radians
    float metabolismRate = 0.5f;

    // Phase 4 adhesion/division genes (not part of the ability mix).
    float adhesionStrength = 0.0f;   // 0-100, bond strength at creation
    float adhesionRange = 1.0f;      // rest-length scale for new bonds
    float divisionProbability = 0.0f; // 0-1 per-tick division gate
    float divisionCost = 0.0f;       // energy units paid on division

    void mutate(std::mt19937& rng, float mutationRate);
    void normalizeSlot();
};

class Genome {
public:
    // Inheritable traits
   std::vector<CellTraits> cellTraits;

   Genome();
   Genome(const Genome&) = default;
   Genome& operator=(const Genome&) = default;

   void randomize(std::mt19937& rng);
   void mutate(std::mt19937& rng, float mutationRate);
   std::vector<CellTraits> develop() const;
   // Blueprint traits of a slot normalized to [0,1] via gene bounds, in
   // TraitId order. Empty if slotIndex is out of range. Used for genome
   // diversity statistics.
   std::vector<float> normalizedTraitVector(size_t slotIndex = 0) const;

   // Blueprint access to the first cell slot. Cells get phenotype traits via
   // develop(); use primaryTraits() only for genome-level inspection/mutation.
   // Undefined if cellTraits is empty — the constructor guarantees >= 1 slot.
   CellTraits& primaryTraits() { return cellTraits.front(); }
   const CellTraits& primaryTraits() const { return cellTraits.front(); }
};

// Overrides the founder randomization range [randomMin, randomMax] for the
// gene at geneIndex (TraitId order, clamped to trait bounds). Experiment use.
void setGeneRandomRange(size_t geneIndex, float randomMin, float randomMax);

enum class TraitId : uint8_t {
    Radius,
    ConsumerPct,
    ProducerPct,
    StoragePct,
    SensorPct,
    MotorPct,
    SenseRange,
    MetabolismRate,
    AdhesionStrength,
    AdhesionRange,
    DivisionProbability,
    DivisionCost,
    Count
};

enum class GeneGroup : uint8_t {
    None,
    AbilityPct,
    Adhesion
};

struct GeneSpec {
    float CellTraits::*field;
    float min;       // clamp values to this range
    float max;
    float mutDelta;  // mutation step size
    float randomMin; // for mutation
    float randomMax;
    GeneGroup group;
};
