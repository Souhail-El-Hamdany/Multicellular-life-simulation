#include "Genome.h"
#include <algorithm>
#include <iterator>
#include <random>

namespace {
    constexpr GeneGroup ABILITY = GeneGroup::AbilityPct;
    constexpr GeneGroup NONE = GeneGroup::None;
    constexpr GeneGroup ADHESION = GeneGroup::Adhesion;
}

inline GeneSpec GENE_TABLE[] = {
    /* Radius        */ { &CellTraits::radius,        0.5f,  5.0f,  0.1f,  1.0f,  5.0f,   NONE    },
    /* ConsumerPct   */ { &CellTraits::consumerPct,   0.0f, 100.0f, 10.0f, 30.0f, 80.0f,  ABILITY },
    /* ProducerPct   */ { &CellTraits::producerPct,   0.0f, 100.0f, 10.0f,  0.0f, 30.0f,  ABILITY },
    /* StoragePct    */ { &CellTraits::storagePct,    0.0f, 100.0f, 10.0f,  0.0f, 20.0f,  ABILITY },
    /* SensorPct     */ { &CellTraits::sensorPct,     0.0f, 100.0f, 10.0f, 25.0f, 70.0f,  ABILITY },
    /* MotorPct      */ { &CellTraits::motorPct,      0.0f, 100.0f, 10.0f, 15.0f, 60.0f,  ABILITY },
    /* SenseRange    */ { &CellTraits::senseRange,    1.0f, 121.0f, 10.0f, 20.0f,120.0f,  NONE    },
    /* MetabolismRate*/ { &CellTraits::metabolismRate,0.1f,  3.0f,  0.1f,  0.2f,  1.5f,   NONE    },
    /* AdhesionStrength*/ { &CellTraits::adhesionStrength,0.0f,100.0f, 10.0f,  0.0f, 50.0f, ADHESION },
    /* AdhesionRange  */ { &CellTraits::adhesionRange,  0.5f,  3.0f,  0.2f,  0.5f,  2.0f, ADHESION },
    /* DivisionProb   */ { &CellTraits::divisionProbability,0.0f,1.0f,0.05f,  0.0f,  0.2f, NONE    },
    /* DivisionCost   */ { &CellTraits::divisionCost,   0.0f,100.0f, 10.0f,  0.0f, 50.0f, NONE    },
};
static_assert(std::size(GENE_TABLE) == static_cast<size_t>(TraitId::Count));

void setGeneRandomRange(size_t geneIndex, float randomMin, float randomMax) {
    if (geneIndex >= std::size(GENE_TABLE)) {
        return;
    }
    // Founder randomization is not clamped to trait bounds, so keep the
    // sampling range inside [min, max] to avoid out-of-bounds phenotypes.
    GENE_TABLE[geneIndex].randomMin = std::clamp(randomMin, GENE_TABLE[geneIndex].min, GENE_TABLE[geneIndex].max);
    GENE_TABLE[geneIndex].randomMax = std::clamp(randomMax, GENE_TABLE[geneIndex].min, GENE_TABLE[geneIndex].max);
    if (GENE_TABLE[geneIndex].randomMin > GENE_TABLE[geneIndex].randomMax) {
        std::swap(GENE_TABLE[geneIndex].randomMin, GENE_TABLE[geneIndex].randomMax);
    }
}

Genome::Genome() {
    cellTraits.emplace_back();
}

void CellTraits::mutate(std::mt19937& rng, float mutationRate) {
    for (size_t i = 0; i < static_cast<size_t>(TraitId::Count); ++i) {
        const GeneSpec& spec = GENE_TABLE[i];
        if (!std::bernoulli_distribution(mutationRate)(rng)) {
            continue;
        }
        float& value = this->*(spec.field);
        value += std::uniform_real_distribution<float>(-spec.mutDelta, spec.mutDelta)(rng);
        value = std::clamp(value, spec.min, spec.max);
    }
    normalizeSlot();
}

void CellTraits::normalizeSlot() {
    float sum = 0.0f;
    for (size_t i = 0; i < static_cast<size_t>(TraitId::Count); ++i) {
        const GeneSpec& spec = GENE_TABLE[i];
        if (spec.group == GeneGroup::AbilityPct) {
            sum += this->*(spec.field);
        }
    }
    if (sum <= 0.0f) {
        return;
    }
    const float scale = 100.0f / sum;
    for (size_t i = 0; i < static_cast<size_t>(TraitId::Count); ++i) {
        const GeneSpec& spec = GENE_TABLE[i];
        if (spec.group == GeneGroup::AbilityPct) {
            this->*(spec.field) *= scale;
        }
    }
}

void Genome::randomize(std::mt19937 &rng) {
    cellTraits.resize(1);
    for (auto& slot : cellTraits) {
        for(size_t i = 0; i < static_cast<size_t>(TraitId::Count); ++i) {
            const GeneSpec& spec = GENE_TABLE[i];
            slot.*(spec.field) = std::uniform_real_distribution<float>(spec.randomMin, spec.randomMax)(rng);
        }

        std::uniform_int_distribution<int> channelDist(60, 255);
        slot.color = sf::Color(channelDist(rng), channelDist(rng), channelDist(rng));
        slot.normalizeSlot();
    }
}

void Genome::mutate(std::mt19937& rng, float mutationRate) {
    for (auto& slot : cellTraits) {
        slot.mutate(rng, mutationRate);
    }
}

std::vector<float> Genome::normalizedTraitVector(size_t slotIndex) const {
    std::vector<float> out;
    if (slotIndex >= cellTraits.size()) {
        return out;
    }
    const CellTraits& slot = cellTraits[slotIndex];
    out.reserve(static_cast<size_t>(TraitId::Count));
    for (size_t i = 0; i < static_cast<size_t>(TraitId::Count); ++i) {
        const GeneSpec& spec = GENE_TABLE[i];
        const float value = slot.*(spec.field);
        out.push_back((value - spec.min) / (spec.max - spec.min));
    }
    return out;
}

std::vector<CellTraits> Genome::develop() const {
    std::vector<CellTraits> phenotype = cellTraits;
    if (phenotype.empty()) {
        phenotype.emplace_back();
    }
    for (auto& traits : phenotype) {
        traits.normalizeSlot();
        traits.senseRange = std::max(1.0f, std::min(
            121.0f * std::sqrt(traits.sensorPct / 100.0f), traits.senseRange));
        const float normalized = traits.senseRange * traits.sensorPct / 12000.0f;
        constexpr float TAU = 6.2831853f;
        traits.FOV = std::clamp(TAU * (1.0f - normalized), 0.3f, TAU);
    }
    return phenotype;
}