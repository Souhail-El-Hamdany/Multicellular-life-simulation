#pragma once

#include <SFML/Graphics.hpp>
#include "Food.h"
#include "SpatialGrid.h"
#include "Utils.h"
#include "Genome.h"

struct Bond {
    uint64_t otherCellId;
    float strength; // from adhesionStrength gene + noise (normalized)
	float restLength; // rest separation distance in local units to organism
	float stretch; // last tick smoothed stretch ratio (debug/stats)
};

class Cell { // Cell color is determined by kind (unordered map)
private:
	uint64_t cellId = 0; // assigned by World, unique per run
	uint32_t organismId = 0; // assigned by World/Organism on insertion, unique per run
	Vec2 polarCoords; // organism-local polar coords: x = angle radians, y = range from organism center
	Vec2 dynamicOffset{0,0}; // dynamic offset from organism center (displacement vector) cartesian
	Vec2 offsetVelocity{0,0}; // for damped integration
	std::vector<Bond> bonds; // adjacency list
	Vec2 position; // absolute position in world coordinates 
	CellTraits traits;
	float heading;
	float energy;
	bool alive;
	float halfFOVcos;
	float mass;

public:
	Cell(Vec2 localOffset, const CellTraits& traits = CellTraits{});

	uint64_t getCellId() const { return cellId; }
	void setCellId(uint64_t id) { cellId = id; }
	uint32_t getOrganismId() const { return organismId; }
	void setOrganismId(uint32_t id) { organismId = id; }

	Vec2 getPolarCoords() const { return polarCoords; }
	void setPolarCoords(Vec2 newPolarCoords) { polarCoords = newPolarCoords; }

	Vec2 getPosition() const { return position; }
	void setPosition(Vec2 newPosition) { position = newPosition; }
	
	Vec2 getDynamicOffset() const { return dynamicOffset; }
	void setDynamicOffset(Vec2 newDynamicOffset) { dynamicOffset = newDynamicOffset; }

	Vec2 getOffsetVelocity() const { return offsetVelocity; }
	void setOffsetVelocity(Vec2 newOffsetVelocity) { offsetVelocity = newOffsetVelocity; }

	std::vector<Bond>& getBonds() { return bonds; }
	const std::vector<Bond>& getBonds() const { return bonds; }
	float calculateBondsCost(float deltaTime);

	float getRadius() const { return traits.radius; }
	float getMass() const { return mass; }
	const CellTraits& getTraits() const { return traits; }

	float getHeading() const { return heading; }
	void setHeading(float newHeading) { heading = newHeading; }

	float getEnergy() const { return energy; }
	void setEnergy(float newEnergy) { energy = newEnergy < 0.0f ? 0.0f : newEnergy; }

	float gainEnergy(float amount, float maxEnergy);
	float consumeFood(Food* food, float maxEnergy);
	float metabolize(float deltaTime);
	float burnEnergy(float amount);

	bool isInVision(Vec2 target, float worldWidth, float worldHeight) const;
	Food* senseFood(SpatialGrid<Food>& foodGrid, float worldWidth, float worldHeight) const;

	bool isAlive() const { return alive; }
	void die() { alive = false; }

	bool canConsume() const;

	Vec2 genForce(float bodyRotation) const;
	float produceEnergy(float deltaTime, float lightLevel);

	void addBond(Bond bond);
};
