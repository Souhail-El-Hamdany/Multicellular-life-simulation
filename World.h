#pragma once

#include "Organism.h"
#include "MulticellStats.h"
#include "Food.h"
#include "SpatialGrid.h"
#include "MulticellConfig.h"

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <memory>
#include <random>
#include <unordered_set>
#include <vector>

enum class LightMode {
	Uniform,
	RadialCenter,
	RadialEdge
};

class World {
private:
	float width;
	float height;
	unsigned int seed;
	std::mt19937 rng;

	std::vector<std::unique_ptr<Organism>> organisms;
	SpatialGrid<Organism> organismGrid;
	std::vector<std::unique_ptr<Organism>> pendingAdditions;
	std::unordered_set<Organism*> pendingRemovals;

	std::vector<std::unique_ptr<Food>> foods;
	SpatialGrid<Food> foodGrid;
	std::unordered_set<Food*> pendingFoodRemovals;

	int births = 0;
	int deaths = 0;
	int detachments = 0; // cumulative bond breaks this run
	int stressDetachments = 0;    // bond breaks where smoothed stretch exceeded the threshold
	int starvationDetachments = 0; // bond breaks where a bonded cell sat at zero energy
	int divisions = 0; // cumulative cell divisions this run

	uint64_t nextCellId = 1;
	uint32_t nextOrganismId = 1;

	float lightLevel = MulticellConfig::LIGHT_LEVEL;
	LightMode lightMode = LightMode::RadialCenter;

	// Energy flux accumulated during the current update interval (reset each tick).
	float energyProduced = 0.0f;
	float energyConsumed = 0.0f;
	float energyMetabolized = 0.0f;
	float energyAdhesion = 0.0f;

	void processQueues();
	void stampOrganismIds(Organism* organism);

public:
	World(float width, float height);

	void reset(unsigned int newSeed);
	void setSeed(unsigned int newSeed);
	unsigned int getSeed() const { return seed; }

	std::mt19937& getRng() { return rng; }
	Vec2 randomPosition();
	Vec2 randomPosition(Vec2 origin, float minDistance, float maxDistance);

	float getWidth() const { return width; }
	float getHeight() const { return height; }

	void update(float deltaTime);
	void populate();
	void handleBoundaries(); // toroidal boundaries

	void updateFood();

	void addOrganism(std::unique_ptr<Organism> organism);
	void queueOrganismForAddition(std::unique_ptr<Organism> organism);
	void queueOrganismForRemoval(Organism* organism);
	void addFood(std::unique_ptr<Food> food);

	float getLightLevel(Vec2 pos) const;
	float getLightLevel() const { return lightLevel; }
	void setLightLevel(float level) { lightLevel = std::max(0.0f, level); }
	LightMode getLightMode() const { return lightMode; }
	void setLightMode(LightMode mode) { lightMode = mode; }

	uint64_t allocateCellId() { return nextCellId++; }
	uint32_t allocateOrganismId() { return nextOrganismId++; }
	void addDetachment(bool stressBreak) {
		++detachments;
		if (stressBreak) {
			++stressDetachments;
		}
		else {
			++starvationDetachments;
		}
	}
	void addDivision() { ++divisions; }

	void addEnergyProduced(float amount) { energyProduced += std::max(0.0f, amount); }
	void addEnergyConsumed(float amount) { energyConsumed += std::max(0.0f, amount); }
	void addEnergyMetabolized(float amount) { energyMetabolized += std::max(0.0f, amount); }
	void addEnergyAdhesion(float amount) { energyAdhesion += std::max(0.0f, amount); }
	void resetEnergyFlux() { energyProduced = energyConsumed = energyMetabolized = energyAdhesion = 0.0f; }
	float getEnergyProduced() const { return energyProduced; }
	float getEnergyConsumed() const { return energyConsumed; }
	float getEnergyMetabolized() const { return energyMetabolized; }
	float getEnergyAdhesion() const { return energyAdhesion; }

	const std::vector<std::unique_ptr<Organism>>& getOrganisms() const { return organisms; }
	const std::vector<std::unique_ptr<Food>>& getFoods() const { return foods; }
	MulticellStats getStats() const;

	SpatialGrid<Food>& getFoodGrid() { return foodGrid; }
	SpatialGrid<Organism>& getOrganismGrid() { return organismGrid; }

	size_t getPopulation() const { return organisms.size() + pendingAdditions.size() - pendingRemovals.size(); }
	Vec2 wrapPosition(const Vec2& pos) const;
};
