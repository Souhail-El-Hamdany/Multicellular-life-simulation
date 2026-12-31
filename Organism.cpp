
#include "Organism.h"
#include "MulticellConfig.h"
#include "Utils.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <unordered_map>
#include <unordered_set>

Organism::Organism(Vec2 position, float orientation, const Genome& genome, Vec2 cellOffset)
	: position(position), orientation(orientation), alive(true), targetFood(nullptr), genome(genome) {
	const auto phenotype = genome.develop();
	cells.reserve(phenotype.size());
	for (const auto& traits : phenotype) {
		addCell(std::make_unique<Cell>(cellOffset, traits));
	}
}

std::unordered_map<uint64_t, size_t> Organism::buildCellIndexById() const {
	std::unordered_map<uint64_t, size_t> index;
	for (size_t i = 0; i < cells.size(); ++i) {
		if (cells[i] && cells[i]->isAlive()) {
			index[cells[i]->getCellId()] = i;
		}
	}
	return index;
}

void Organism::metabolize(float deltaTime, World& world) {
	for (auto& cell : cells) {
		if (cell && cell->isAlive()) {
			world.addEnergyProduced(cell->produceEnergy(deltaTime, world.getLightLevel(cell->getPosition())));
			world.addEnergyMetabolized(cell->metabolize(deltaTime));
			if (cell->isAlive()) {
				world.addEnergyAdhesion(cell->burnEnergy(cell->calculateBondsCost(deltaTime)));
			}
		}
	}
}

void Organism::update(float deltaTime, World& world) {
	if (!alive) {
		return;
	}
	if (cells.empty()) {
		die();
		return;
	}
	metabolize(deltaTime, world);
	cullDeadCells();
	age += deltaTime;
	if (age >= MulticellConfig::MAX_AGE_SECONDS) {
		die();
		return;
	}
	if (getTotalEnergy() <= 0.0f) {
		die();
		return;
	}

	internalDynamics(deltaTime);
	breakStressBonds(world);

	if (divisionCooldown > 0.0f) {
		divisionCooldown = std::max(0.0f, divisionCooldown - deltaTime);
	}
	// At most one division per organism per tick.
	for (size_t i = 0; i < cells.size(); ++i) {
		if (cells[i] && cells[i]->isAlive() && tryDivideCell(i, world)) {
			performDivision(i, world);
			break;
		}
	}

	if (reproductionCooldown > 0.0f) {
		reproductionCooldown = std::max(0.0f, reproductionCooldown - deltaTime);
	}
	else if (canReproduce()) {
		createOffspring(world);
	}

	if (!targetFood || !targetFood->isAlive()) {
		targetFood = seekFood(world);
	}

	if (!targetFood) {
		wander(deltaTime, world);
		return;
	}

	Cell* eater = closestCellTo(targetFood->getPosition(), world, [](Cell* cell) { return cell->canConsume(); });
	if (!eater) {
		targetFood = nullptr;
		return;
	}

	const float eatRadius = eater->getRadius() + MulticellConfig::FOOD_RADIUS;
	const Vec2 toFood = toroidalDelta(eater->getPosition(), targetFood->getPosition(),
		world.getWidth(), world.getHeight());
	if (toFood.lengthSquared() <= eatRadius * eatRadius) {
		world.addEnergyConsumed(eater->consumeFood(targetFood, MulticellConfig::CELL_MAX_ENERGY));
		if (!targetFood->isAlive()) {
			targetFood = nullptr;
		}
		return;
	}

	const Vec2 toTarget = toroidalDelta(position, targetFood->getPosition(),
		world.getWidth(), world.getHeight());
	const Vec2 direction = toTarget.normalize();
	if (direction.lengthSquared() > 0.0f) {
		move(deltaTime, world, direction);
	}
}

void Organism::move(float deltaTime, World& world, Vec2 directionNormalized) {
	applyMotorForce(deltaTime, directionNormalized, MulticellConfig::MOVEMENT_SPEED);
}

void Organism::applyMotorForce(float deltaTime, Vec2 desiredDirection, float maxSpeed) {
	Vec2 morphology(0.0f, 0.0f);
	for (const auto& cell : cells) {
		if (cell && cell->isAlive() && cell->getTraits().motorPct > 0.0f) {
			const Vec2 polar = cell->getPolarCoords();
			if (polar.y > 1e-6f) {
				morphology += Vec2(std::cos(polar.x), std::sin(polar.x)) * cell->getTraits().motorPct;
			}
		}
	}
	if (desiredDirection.lengthSquared() > 1e-12f) {
		const float desiredAngle = std::atan2(desiredDirection.y, desiredDirection.x);
		const float morphologyAngle = morphology.lengthSquared() > 1e-12f
			? std::atan2(morphology.y, morphology.x) : 0.0f;
		const float targetOrientation = desiredAngle - morphologyAngle;
		const float angleDelta = wrapAngle(targetOrientation - orientation);
		const float maxStep = MulticellConfig::ORGANISM_TURN_RATE * deltaTime;
		orientation += std::clamp(angleDelta, -maxStep, maxStep);
	}
	syncCellPositions();

	Vec2 force(0.0f, 0.0f);
	for (const auto& cell : cells) {
		if (cell && cell->isAlive()) {
			force += cell->genForce(orientation);
		}
	}
	const float thrust = force.length();
	if (thrust <= 1e-6f) {
		return;
	}
	const float speed = maxSpeed * std::min(thrust, 100.0f) / 100.0f;
	position += force.normalize() * (speed * deltaTime);
	syncCellPositions();
}

void Organism::wander(float deltaTime, World& world) {
	wanderTimer -= deltaTime;
	if (wanderTimer <= 0.0f) {
		std::uniform_real_distribution<float> angleDist(0.0f, 2.0f * PI);
		std::uniform_real_distribution<float> durationDist(
			MulticellConfig::WANDER_DIRECTION_MIN_SECONDS,
			MulticellConfig::WANDER_DIRECTION_MAX_SECONDS);
		const float angle = angleDist(world.getRng());
		wanderDirection = Vec2(std::cos(angle), std::sin(angle));
		wanderTimer = durationDist(world.getRng());
	}
	applyMotorForce(deltaTime, wanderDirection, MulticellConfig::WANDER_SPEED);
}

template<typename Func>
Cell* Organism::closestCellTo(Vec2 target, const World& world, Func predicate) const {
	Cell* best = nullptr;
	float bestDistanceSquared = std::numeric_limits<float>::max();
	for (const auto& cell : cells) {
		if (!cell || !cell->isAlive() || !cell->canConsume()) {
			continue;
		}
		const float distanceSquared = toroidalDistanceSquared(cell->getPosition(), target,
			world.getWidth(), world.getHeight());
		if (distanceSquared < bestDistanceSquared && predicate(cell.get())) {
			bestDistanceSquared = distanceSquared;
			best = cell.get();
		}
	}
	return best;
}

void Organism::addCell(std::unique_ptr<Cell> cell) {
	if (!cell) {
		return;
	}
	cells.push_back(std::move(cell));
	syncCellPositions();
}

void Organism::setPosition(Vec2 newPosition) {
	position = newPosition;
	syncCellPositions();
}

void Organism::setOrientation(float newOrientation) {
	orientation = newOrientation;
	syncCellPositions();
}

Vec2 Organism::getCenterOfMass() const {
	if (cells.empty()) {
		return position;
	}

	Vec2 center(0.0f, 0.0f);
	for (const auto& cell : cells) {
		center += cell->getPosition();
	}
	return center / static_cast<float>(cells.size());
}

void Organism::syncCellPositions() {
	const float cosO = std::cos(orientation);
	const float sinO = std::sin(orientation);
	for (auto& cell : cells) {
		// Anchor: existing behavior — polar slot rotated by body orientation.
		const Vec2 anchor = polarToCartesian(cell->getPolarCoords(), orientation);

		// dynamicOffset is organism-local Cartesian; rotate into world frame.
		const Vec2& off = cell->getDynamicOffset();
		const Vec2 rotatedOffset(off.x * cosO - off.y * sinO,
		                         off.x * sinO + off.y * cosO);

		const Vec2 offset = anchor + rotatedOffset;
		cell->setPosition(position + offset);
		cell->setHeading(offset.lengthSquared() > 1e-6f
			? std::atan2(offset.y, offset.x) : orientation);
	}
}

void Organism::internalDynamics(float deltaTime) {
	// cellId -> index into cells, for resolving bond.otherCellId
	std::unordered_map<uint64_t, size_t> cellIndexById = buildCellIndexById();
	std::vector<Vec2> forces(cells.size(), Vec2(0.0f, 0.0f));
	for (size_t i = 0; i < cells.size(); ++i) {
		Cell* cell = cells[i].get();
		if (!cell || !cell->isAlive()) {
			continue;
		}
		for (auto& bond : cell->getBonds()) {
			// bonds are stored symmetrically on both cells; handle each pair once
			if (bond.otherCellId < cell->getCellId()) {
				continue;
			}
			const auto it = cellIndexById.find(bond.otherCellId);
			if (it == cellIndexById.end()) {
				continue;
			}
			const size_t j = it->second;
			Cell* otherCell = cells[j].get();

			const Vec2 delta = otherCell->getDynamicOffset() - cell->getDynamicOffset();
			const float rawStretch = delta.length() / std::max(0.0001f, bond.restLength);
			const float smoothed = bond.stretch <= 0.0f ? rawStretch : bond.stretch + (rawStretch - bond.stretch) * MulticellConfig::STRETCH_SMOOTHING;
			bond.stretch = smoothed;
			for (auto& otherBond : otherCell->getBonds()) {
				if (otherBond.otherCellId == cell->getCellId()) {
					otherBond.stretch = smoothed;
					break;
				}
			}
			const float contactDistance = otherCell->getRadius() + cell->getRadius();
			if (delta.lengthSquared() < contactDistance * contactDistance) {
				// push the pair apart: delta points cell -> otherCell
				const Vec2 repulsion = delta.normalize() * -(contactDistance - delta.length());
				forces[i] += repulsion;
				forces[j] += repulsion * -1.0f;
			}
			else {
				// spring: stretched bonds pull together, compressed push apart
				const float stretch = delta.length() - bond.restLength;
				const Vec2 force = delta.normalize() *
					(MulticellConfig::stiffness * bond.strength * stretch);

				forces[i] += force;
				forces[j] += force * -1.0f;
			}
		}
	}

	const float damping = std::exp(-MulticellConfig::OFFSET_DAMPING * deltaTime);
	for (size_t i = 0; i < cells.size(); ++i) {
		Cell* cell = cells[i].get();
		if (!cell || !cell->isAlive()) {
			continue;
		}
		// anchor spring pulls the cell back toward its body-plan slot
		const Vec2 totalForce = forces[i] - cell->getDynamicOffset() * MulticellConfig::ANCHOR_SPRING_K;
		// drift-then-kick: advance the offset with the old velocity, then
		// update velocity. The kick-drift order is weakly unstable for this
		// stiff, heavily damped system.
		Vec2 offset = cell->getDynamicOffset() + cell->getOffsetVelocity() * deltaTime;
		Vec2 velocity = (cell->getOffsetVelocity() + totalForce * (deltaTime / cell->getMass())) * damping;
		const float offsetLength = offset.length();
		if (offsetLength > MulticellConfig::MAX_CELL_OFFSET) {
			offset = offset * (MulticellConfig::MAX_CELL_OFFSET / offsetLength);
		}
		cell->setOffsetVelocity(velocity);
		cell->setDynamicOffset(offset);
	}

	
}

float Organism::getTotalEnergy() const {
	float total = 0.0f;
	for (const auto& cell : cells) {
		if (cell && cell->isAlive()) {
			total += cell->getEnergy();
		}
	}
	return total;
}

float Organism::burnEnergy(float amount) {
	float remaining = std::max(0.0f, amount);
	float spent = 0.0f;
	for (auto& cell : cells) {
		if (!cell || !cell->isAlive() || remaining <= 0.0f) {
			continue;
		}
		const float before = cell->getEnergy();
		cell->burnEnergy(remaining);
		const float used = before - cell->getEnergy();
		spent += used;
		remaining -= used;
	}
	return spent;
}

size_t Organism::getAliveCellCount() const {
	size_t count = 0;
	for (const auto& cell : cells) {
		if (cell && cell->isAlive()) {
			++count;
		}
	}
	return count;
}

void Organism::die() {
	alive = false;
	targetFood = nullptr;
	for (auto& cell : cells) {
		if (cell) {
			cell->die();
		}
	}
}

Food* Organism::seekFood(World& world) {
	std::vector<Food*> foundFood;
	for (auto& cell : cells) {
		if (!cell || !cell->isAlive() || !cell->canConsume()) {
			continue;
		}
		Food* food = cell->senseFood(world.getFoodGrid(), world.getWidth(), world.getHeight());
		if (food) {
			foundFood.push_back(food);
		}
	}

	if (foundFood.empty()) {
		return nullptr;
	}

	Food* closestFood = foundFood[0];
	float closestDistanceSquared = toroidalDistanceSquared(closestFood->getPosition(), position,
		world.getWidth(), world.getHeight());
	for (size_t i = 1; i < foundFood.size(); ++i) {
		const float distanceSquared = toroidalDistanceSquared(foundFood[i]->getPosition(), position,
			world.getWidth(), world.getHeight());
		if (distanceSquared < closestDistanceSquared) {
			closestDistanceSquared = distanceSquared;
			closestFood = foundFood[i];
		}
	}
	return closestFood;
}

bool Organism::canReproduce() const {
	return alive && getTotalEnergy() >= MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD &&
		reproductionCooldown <= 0.0f;
}

void Organism::createOffspring(World& world) {
	if (!canReproduce()) {
		return;
	}

	if (world.getPopulation() >= MulticellConfig::MAX_POPULATION) {
		return;
	}

	const Vec2 nearParent = world.randomPosition(position,
		MulticellConfig::MIN_SPAWN_DISTANCE, MulticellConfig::REPRODUCTION_RADIUS);
	const Vec2 newPosition = world.wrapPosition(nearParent);
	const float newOrientation = std::uniform_real_distribution<float>(0.0f, 2.0f * PI)(world.getRng());
	Genome childGenome = genome;
	childGenome.mutate(world.getRng(), MulticellConfig::MUTATION_RATE);
	std::uniform_real_distribution<float> offsetAngleDist(0.0f, 2.0f * PI);
	std::uniform_real_distribution<float> offsetRangeDist(2.0f, 8.0f);
	const Vec2 childOffset(offsetAngleDist(world.getRng()), offsetRangeDist(world.getRng()));
	auto child = std::make_unique<Organism>(newPosition, newOrientation, childGenome, childOffset);
	for (auto& cell : child->cells) {
		if (cell && cell->isAlive()) {
			cell->setEnergy(MulticellConfig::OFFSPRING_ENERGY);
		}
	}
	world.queueOrganismForAddition(std::move(child));

	reproductionCooldown = MulticellConfig::REPRODUCTION_COOLDOWN;
	burnEnergy(MulticellConfig::REPRODUCTION_COST);
}

static bool removeBond(Cell* cell, uint64_t otherCellId) {
	auto& bonds = cell->getBonds();
	const auto it = std::find_if(bonds.begin(), bonds.end(),
		[otherCellId](const Bond& b) { return b.otherCellId == otherCellId; });
	if (it == bonds.end()) {
		return false;
	}
	bonds.erase(it);
	return true;
}

void Organism::breakStressBonds(World& world) {
	struct BreakPair {
		Cell* cell;
		uint64_t cellId;
		Cell* otherCell;
		uint64_t otherCellId;
		bool stressBreak;
	};
	std::unordered_map<uint64_t, size_t> cellIndexById = buildCellIndexById();
	std::vector<BreakPair> pairsToBreak;
	for (auto& cellPtr: cells) {
		Cell* cell = cellPtr.get();
		if (!cell || !cell->isAlive()) {
			continue;
		}
		
		for (const Bond& bond : cell->getBonds()) {
			if (bond.otherCellId < cell->getCellId()) {
				continue;
			}
			auto it = cellIndexById.find(bond.otherCellId);
			if (it == cellIndexById.end()) { // dangling -> mark for cleanup
				continue;
			}
			Cell* otherCell = cells[it->second].get();
			const bool starved = cell->getEnergy() <= 0.0f || otherCell->getEnergy() <= 0.0f;
			const bool overstretched = bond.stretch > MulticellConfig::BOND_BREAK_THRESHOLD;
			if (overstretched || starved) {
				// A bond that is both overstretched and starved is counted as a
				// stress break: mechanical failure is the proximate cause.
				pairsToBreak.push_back({cell, cell->getCellId(), otherCell, otherCell->getCellId(), overstretched});
			}
		}
	}
	
	for (const BreakPair& pair : pairsToBreak) {
		const bool removedA = removeBond(pair.cell, pair.otherCellId);
		const bool removedB = removeBond(pair.otherCell, pair.cellId);
		if (removedA || removedB) {
			world.addDetachment(pair.stressBreak);
		}
	}
}

void Organism::cullDeadCells() {
	std::unordered_set<uint64_t> deadCellIds;
	for (const auto& cell : cells) {
		if (cell && !cell->isAlive()) {
			deadCellIds.insert(cell->getCellId());
		}
	}
	if (deadCellIds.empty()) {
		return;
	}
	cells.erase(std::remove_if(cells.begin(), cells.end(),
		[](const std::unique_ptr<Cell>& cell) {
			return !cell || !cell->isAlive();
		}),
		cells.end());
	for (auto& cell : cells) {
		if (!cell) {
			continue;
		}
		auto& bonds = cell->getBonds();
		bonds.erase(std::remove_if(bonds.begin(), bonds.end(),
			[&deadCellIds](const Bond& bond) {
				return deadCellIds.count(bond.otherCellId) > 0;
			}),
			bonds.end());
	}
}

bool Organism::tryDivideCell(size_t cellIndex, World& world) {
	if (cells.size() >= MulticellConfig::MAX_CELL_COUNT) {
		return false;
	}
	if (divisionCooldown > 0.0f) {
		return false;
	}
	Cell* parent = cells[cellIndex].get();
	if (!parent->isAlive()) {
		return false;
	}
	if (parent->getEnergy() < MulticellConfig::MIN_DIVISION_CELL_ENERGY) {
		return false;
	}
	const CellTraits& traits = parent->getTraits();
	if (std::uniform_real_distribution<float>(0.0f, 1.0f)(world.getRng()) > traits.divisionProbability) {
		return false;
	}
	return true;
}

bool Organism::performDivision(size_t cellIndex, World& world) {
	Cell* parent = cells[cellIndex].get();
	if (!parent || !parent->isAlive()) {
		return false;
	}
	const float divisionCost = parent->getTraits().divisionCost;
	if (getTotalEnergy() < divisionCost ||
		genome.cellTraits.size() >= static_cast<size_t>(MulticellConfig::MAX_CELL_COUNT)) {
		return false;
	}

	// Record the daughter in the blueprint so genome.develop() and offspring
	// inheritance stay consistent with the actual cell count.
	genome.cellTraits.push_back(parent->getTraits());
	genome.cellTraits.back().mutate(world.getRng(), MulticellConfig::MUTATION_RATE);
	const CellTraits daughterTraits = genome.cellTraits.back();

	// Anchor: candidate slots on the parent's ring; pick the slot with the
	// largest clearance from existing cells (fallback: least-bad slot).
	const Vec2 parentPolar = parent->getPolarCoords();
	const float candidateAngles[] = { PI, PI * 0.5f, -PI * 0.5f,
		PI * 0.25f, -PI * 0.25f, PI * 0.75f, -PI * 0.75f, 0.0f };
	Vec2 daughterPolar = parentPolar;
	float bestClearanceSq = -1.0f;
	for (float angle : candidateAngles) {
		const Vec2 candidate(parentPolar.x + angle, parentPolar.y);
		const Vec2 candidatePos = polarToCartesian(candidate);
		float clearanceSq = std::numeric_limits<float>::max();
		for (const auto& cell : cells) {
			if (!cell || !cell->isAlive()) {
				continue;
			}
			clearanceSq = std::min(clearanceSq,
				candidatePos.distanceSquared(polarToCartesian(cell->getPolarCoords())));
		}
		if (clearanceSq > bestClearanceSq) {
			bestClearanceSq = clearanceSq;
			daughterPolar = candidate;
		}
	}
	const float normAngle = std::fmod(daughterPolar.x, 2.0f * PI);
	daughterPolar.x = normAngle < 0.0f ? normAngle + 2.0f * PI : normAngle;

	auto daughter = std::make_unique<Cell>(daughterPolar, daughterTraits);
	daughter->setCellId(world.allocateCellId());
	daughter->setOrganismId(organismId);
	daughter->setEnergy(parent->getEnergy() * MulticellConfig::ENERGY_TRANSFER_FRACTION);
	parent->setEnergy(std::max(MulticellConfig::MIN_DIVISION_CELL_ENERGY,
		parent->getEnergy() * (1.0f - MulticellConfig::ENERGY_TRANSFER_FRACTION)));
	burnEnergy(divisionCost);
	divisionCooldown = MulticellConfig::DIVISION_COOLDOWN;
	world.addDivision();

	// Adhesion is consensual: a bond forms only when both cells' adhesion
	// genes average to a positive strength. The daughter bonds to its parent
	// and to any cell whose anchor separation is within adhesionRange.
	Cell* daughterPtr = daughter.get();
	const float reach = daughterTraits.adhesionRange * MulticellConfig::REST_LENGTH_SCALE;
	const Vec2 daughterAnchor = polarToCartesian(daughterPolar);
	auto attemptBond = [&](Cell* other, bool isParent) {
		if (!other || !other->isAlive()) {
			return;
		}
		const float separation = (daughterAnchor - polarToCartesian(other->getPolarCoords())).length();
		if (!isParent && separation > reach) {
			return;
		}
		const float strength = std::clamp(
			(daughterTraits.adhesionStrength + other->getTraits().adhesionStrength) * 0.005f,
			0.0f, 1.0f);
		if (strength <= 0.0f) {
			return;
		}
		const float restLength = std::clamp(separation,
			MulticellConfig::MIN_REST_LENGTH, MulticellConfig::MAX_REST_LENGTH);
		createBond(daughterPtr, other, strength, restLength);
	};
	for (auto& cell : cells) {
		attemptBond(cell.get(), cell.get() == parent);
	}

	cells.push_back(std::move(daughter));
	syncCellPositions();
	return true;
}

void Organism::createBond(Cell* cell1, Cell* cell2, float strength, float restLength) {
	cell1->addBond(Bond(cell2->getCellId(), strength, restLength));
	cell2->addBond(Bond(cell1->getCellId(), strength, restLength));
}

