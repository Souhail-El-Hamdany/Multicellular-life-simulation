#include "SelfTest.h"

#include "Cell.h"
#include "Organism.h"
#include "Simulation.h"
#include "SpatialGrid.h"
#include "World.h"
#include "Utils.h"
#include "MulticellConfig.h"

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string& name) {
	std::cout << (condition ? "PASS  " : "FAIL  ") << name << std::endl;
	if (!condition) {
		++failures;
	}
}

std::unique_ptr<Organism> makeOrganism(Vec2 position) {
	return std::make_unique<Organism>(position);
}

Organism* bruteNearest(const std::vector<std::unique_ptr<Organism>>& organisms,
	Vec2 position, float maxDistance, float width, float height) {
	Organism* best = nullptr;
	float bestDistanceSquared = maxDistance * maxDistance;
	for (const auto& organism : organisms) {
		if (!organism->isAlive()) {
			continue;
		}
		const float distanceSquared = toroidalDistanceSquared(position, organism->getPosition(), width, height);
		if (distanceSquared < bestDistanceSquared) {
			bestDistanceSquared = distanceSquared;
			best = organism.get();
		}
	}
	return best;
}

int gridMismatches(const std::vector<std::unique_ptr<Organism>>& organisms,
	const SpatialGrid<Organism>& grid, Vec2 position, float radius,
	float width, float height) {
	Organism* expected = bruteNearest(organisms, position, radius, width, height);
	Organism* actual = grid.nearest(position, radius);
	if (expected == nullptr) {
		return actual == nullptr ? 0 : 1;
	}
	if (actual == nullptr) {
		return 1;
	}
	const float expectedDistance = toroidalDistanceSquared(position, expected->getPosition(), width, height);
	const float actualDistance = toroidalDistanceSquared(position, actual->getPosition(), width, height);
	return std::fabs(expectedDistance - actualDistance) < 0.001f ? 0 : 1;
}

void testSpatialGrid() {
	std::cout << "-- SpatialGrid organism queries --" << std::endl;
	constexpr float width = 800.0f;
	constexpr float height = 800.0f;
	constexpr float cellSize = 100.0f;

	std::vector<std::unique_ptr<Organism>> organisms;
	organisms.push_back(makeOrganism(Vec2(795.0f, 795.0f)));
	organisms.push_back(makeOrganism(Vec2(2.0f, 2.0f)));
	organisms.push_back(makeOrganism(Vec2(799.0f, 1.0f)));
	organisms.push_back(makeOrganism(Vec2(1.0f, 799.0f)));
	organisms.push_back(makeOrganism(Vec2(400.0f, 400.0f)));

	SpatialGrid<Organism> grid(width, height, cellSize);
	grid.rebuildGrid(organisms);

	check(gridMismatches(organisms, grid, Vec2(1.0f, 1.0f), 150.0f, width, height) == 0,
		"grid: wrapped corner query matches brute force");
	check(grid.nearest(Vec2(400.0f, 400.0f), 0.001f) == organisms[4].get(),
		"grid: occupant found at tiny radius");
	check(grid.nearest(Vec2(50.0f, 50.0f), 0.5f) == nullptr,
		"grid: empty radius returns nullptr");

	organisms[0]->die();
	organisms[1]->die();
	check(gridMismatches(organisms, grid, Vec2(1.0f, 1.0f), 150.0f, width, height) == 0,
		"grid: dead organisms skipped without rebuild");
}

void testWorldLifecycle() {
	std::cout << "-- World deferred lifecycle --" << std::endl;
	World world(800.0f, 800.0f);
	world.reset(123u);

	world.queueOrganismForAddition(makeOrganism(Vec2(100.0f, 100.0f)));
	world.update(1.0f / 60.0f);
	MulticellStats stats = world.getStats();
	check(stats.organismCount == 1 && stats.births == 1 && stats.totalCellCount == 1,
		"world: queued addition appears after update");

	Organism* organism = world.getOrganisms().front().get();
	organism->getCells()[0]->setEnergy(MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD - 1.0f);
	world.queueOrganismForRemoval(organism);
	world.update(1.0f / 60.0f);
	stats = world.getStats();
	check(stats.organismCount == 0 && stats.deaths == 1,
		"world: queued removal disappears after update");

	world.queueOrganismForAddition(makeOrganism(Vec2(200.0f, 200.0f)));
	world.update(1.0f / 60.0f);
	world.getOrganisms().front()->die();
	world.update(1.0f / 60.0f);
	stats = world.getStats();
	check(stats.organismCount == 0 && stats.deaths == 2,
		"world: dead organism swept after update");
}

void testDeterministicRandom() {
	std::cout << "-- Deterministic world RNG --" << std::endl;
	World first(800.0f, 800.0f);
	World second(800.0f, 800.0f);
	first.reset(456u);
	second.reset(456u);

	const Vec2 a = first.randomPosition();
	const Vec2 b = second.randomPosition();
	check(a.x == b.x && a.y == b.y, "world: same seed produces same random position");
}

void testDataLogger() {
	std::cout << "-- CSV data logger --" << std::endl;
	const std::string path = "multicellsim_selftest.csv";
	DataLogger logger;
	logger.open(path);

	SimSnapshot snapshot;
	snapshot.simTime = 1.0f;
	snapshot.organismCount = 2;
	snapshot.unicellularCount = 1;
	snapshot.multicellularCount = 1;
	snapshot.totalCellCount = 3;
	snapshot.births = 1;
	snapshot.deaths = 0;
	snapshot.avgOrganismEnergy = 12.5f;
	snapshot.avgCellEnergy = 8.0f;
	snapshot.avgCellsPerOrganism = 1.5f;
	snapshot.maxCellsPerOrganism = 2;
	snapshot.avgConsumerPct = 55.5f;
	snapshot.stdDevSensorPct = 3.25f;
	logger.logSnapshot(snapshot);
	logger.save(path);

	std::ifstream input(path);
	std::string contents((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	check(contents.find("time,organisms") != std::string::npos && contents.find("1,2,1,1,3") != std::string::npos,
		"logger: CSV header and row written");
	check(contents.find("avg_consumer_pct") != std::string::npos &&
		contents.find("stddev_sensor_pct") != std::string::npos,
		"logger: trait stat columns in header");
	check(contents.find("energy_produced,energy_consumed,energy_metabolized") != std::string::npos,
		"logger: energy flux columns in header");
	check(contents.find("genome_diversity") != std::string::npos &&
		contents.find("mutation_rate") != std::string::npos,
		"logger: genome stat columns in header");
	check(contents.find("55.5") != std::string::npos && contents.find("3.25") != std::string::npos,
		"logger: trait stat values in row");
	input.close();
	std::filesystem::remove(path);
}

void testFoodSystem() {
	std::cout << "-- Food spawning and consumption --" << std::endl;

	World first(800.0f, 800.0f);
	World second(800.0f, 800.0f);
	first.reset(21u);
	second.reset(21u);
	first.populate();
	second.populate();

	check(first.getFoods().size() == second.getFoods().size(),
		"food: same seed produces same food count");
	bool sameFood = first.getFoods().size() == second.getFoods().size();
	for (size_t i = 0; sameFood && i < first.getFoods().size(); ++i) {
		const Vec2 a = first.getFoods()[i]->getPosition();
		const Vec2 b = second.getFoods()[i]->getPosition();
		sameFood = a.x == b.x && a.y == b.y &&
			first.getFoods()[i]->getEnergy() == second.getFoods()[i]->getEnergy();
	}
	check(sameFood, "food: same seed produces same food positions and energy");

	World world(800.0f, 800.0f);
	world.reset(5u);
	for (int i = 0; i < MulticellConfig::TARGET_FOOD_COUNT; ++i) {
		world.addFood(std::make_unique<Food>(Vec2(700.0f + static_cast<float>(i % 10) * 5.0f, 700.0f),
			MulticellConfig::FOOD_ENERGY, MulticellConfig::FOOD_RADIUS));
	}
	world.addFood(std::make_unique<Food>(Vec2(106.0f, 100.0f),
		MulticellConfig::FOOD_ENERGY, MulticellConfig::FOOD_RADIUS));
	Genome foodGenome;
	foodGenome.primaryTraits().consumerPct = 98.0f;
	foodGenome.primaryTraits().sensorPct = 2.0f;
	// consumerPct is an assimilation fraction: each bite transfers only that
	// percentage of the food's remaining energy, so the food takes several
	// bites to deplete. Keep starting energy below the reproduction threshold
	// so repeated feeding cannot trigger a birth during the test.
	const float startEnergy = 10.0f;
	auto eater = std::make_unique<Organism>(Vec2(100.0f, 100.0f), 0.0f, foodGenome);
	eater->getCells()[0]->setEnergy(startEnergy);
	world.addOrganism(std::move(eater));

	const float dt = 1.0f / 60.0f;
	for (int i = 0; i < 10 && world.getStats().foodCount > MulticellConfig::TARGET_FOOD_COUNT; ++i) {
		world.update(dt);
	}
	const MulticellStats stats = world.getStats();
	check(stats.foodCount == MulticellConfig::TARGET_FOOD_COUNT,
		"food: consumed food removed and target restored");
	check(stats.organismCount == 1 && stats.totalCellCount == 1,
		"food: organism remains unicellular");

	const float actualEnergy = world.getOrganisms().front()->getTotalEnergy();
	const float expectedEnergy = startEnergy + stats.energyConsumed - stats.energyMetabolized;
	check(std::fabs(actualEnergy - expectedEnergy) < 0.001f,
		"food: energy transferred from food to cell");
}

void testMetabolismAndMortality() {
	std::cout << "-- Metabolism, starvation, and mortality --" << std::endl;
	constexpr float dt = 1.0f / 60.0f;

	CellTraits traits;
	traits.radius = 4.0f;
	Cell cell(Vec2(0.0f, 0.0f), traits);
	cell.setEnergy(0.001f);
	const float burned = cell.metabolize(1.0f);
	check(std::fabs(burned - 0.001f) < 0.0001f && cell.getEnergy() == 0.0f && !cell.isAlive(),
		"cell: metabolism clamps at zero and dies");

	World emptyWorld(800.0f, 800.0f);
	emptyWorld.reset(9u);

	auto starving = makeOrganism(Vec2(100.0f, 100.0f));
	starving->getCells()[0]->setEnergy(MulticellConfig::CELL_METABOLISM_RATE * dt * 0.5f);
	starving->update(dt, emptyWorld);
	check(!starving->isAlive(), "organism: dies when metabolism exceeds energy");

	auto elder = makeOrganism(Vec2(200.0f, 200.0f));
	elder->getCells()[0]->setEnergy(50.0f);
	elder->setAge(MulticellConfig::MAX_AGE_SECONDS - dt);
	elder->update(dt, emptyWorld);
	check(!elder->isAlive(), "organism: dies at max age");

	auto survivor = makeOrganism(Vec2(300.0f, 300.0f));
	survivor->getCells()[0]->setEnergy(50.0f);
	survivor->update(dt, emptyWorld);
	check(survivor->isAlive(), "organism: survives metabolism with sufficient energy");
	const float survivorRadius = survivor->getCells()[0]->getRadius();
	check(std::fabs(survivor->getTotalEnergy() -
		(50.0f - MulticellConfig::CELL_METABOLISM_RATE * dt * survivorRadius)) < 0.001f,
		"organism: metabolism reduces energy once per tick");

	World world(800.0f, 800.0f);
	world.reset(4u);
	auto doomed = makeOrganism(Vec2(400.0f, 400.0f));
	doomed->getCells()[0]->setEnergy(0.001f);
	world.addOrganism(std::move(doomed));
	world.update(dt);
	const MulticellStats stats = world.getStats();
	check(stats.organismCount == 0 && stats.deaths == 1,
		"world: starved organism swept after update");
}

void testReproduction() {
	std::cout << "-- Asexual reproduction --" << std::endl;
	constexpr float dt = 1.0f / 60.0f;

	World emptyWorld(800.0f, 800.0f);
	emptyWorld.reset(5u);
	auto poor = makeOrganism(Vec2(50.0f, 50.0f));
	poor->getCells()[0]->setEnergy(MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD - 1.0f);
	const float poorEnergy = poor->getTotalEnergy();
	poor->createOffspring(emptyWorld);
	check(emptyWorld.getPopulation() == 0 && std::fabs(poor->getTotalEnergy() - poorEnergy) < 0.001f,
		"repro: below energy threshold cannot reproduce");

	World world(800.0f, 800.0f);
	world.reset(6u);
	auto parent = makeOrganism(Vec2(100.0f, 100.0f));
	parent->getCells()[0]->setEnergy(MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD + 5.0f);
	world.addOrganism(std::move(parent));
	Organism* parentPtr = world.getOrganisms().back().get();
	const float parentEnergy = parentPtr->getTotalEnergy();
	parentPtr->createOffspring(world);
	const float expectedParentEnergy = parentEnergy - MulticellConfig::REPRODUCTION_COST;
	check(std::fabs(parentPtr->getTotalEnergy() - expectedParentEnergy) < 0.001f,
		"repro: parent pays reproduction cost");
	check(world.getPopulation() == 2, "repro: offspring is queued before queue processing");
	parentPtr->createOffspring(world);
	check(world.getPopulation() == 2 &&
		std::fabs(parentPtr->getTotalEnergy() - expectedParentEnergy) < 0.001f,
		"repro: cooldown blocks immediate second birth");
	world.update(dt);
	const MulticellStats stats = world.getStats();
	check(stats.births == 1 && stats.organismCount == 2,
		"repro: offspring added after queue processing");
	Organism* child = nullptr;
	for (const auto& organism : world.getOrganisms()) {
		if (organism.get() != parentPtr) {
			child = organism.get();
		}
	}
	check(child != nullptr, "repro: child organism exists");
	if (child) {
		check(std::fabs(child->getTotalEnergy() - MulticellConfig::OFFSPRING_ENERGY) < 0.001f,
			"repro: child starts with offspring energy");
		const Vec2 childPos = child->getPosition();
		check(childPos.x >= 0.0f && childPos.x < world.getWidth() &&
			childPos.y >= 0.0f && childPos.y < world.getHeight(),
			"repro: child position wrapped inside world");
		const float distSq = toroidalDistanceSquared(childPos, parentPtr->getPosition(),
			world.getWidth(), world.getHeight());
		const float maxDist = MulticellConfig::REPRODUCTION_RADIUS + 2.0f;
		const float minDist = std::max(0.0f, MulticellConfig::MIN_SPAWN_DISTANCE - 2.0f);
		check(distSq <= maxDist * maxDist && distSq >= minDist * minDist,
			"repro: child spawned near parent");
	}

	World cappedWorld(800.0f, 800.0f);
	cappedWorld.reset(7u);
	for (int i = 0; i < MulticellConfig::MAX_POPULATION; ++i) {
		cappedWorld.addOrganism(makeOrganism(Vec2(10.0f + static_cast<float>(i), 20.0f)));
	}
	auto breeder = makeOrganism(Vec2(700.0f, 700.0f));
	breeder->getCells()[0]->setEnergy(MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD + 5.0f);
	const float breederEnergy = breeder->getTotalEnergy();
	breeder->createOffspring(cappedWorld);
	check(cappedWorld.getPopulation() == MulticellConfig::MAX_POPULATION &&
		std::fabs(breeder->getTotalEnergy() - breederEnergy) < 0.001f,
		"repro: population cap blocks offspring");

	World detA(800.0f, 800.0f);
	World detB(800.0f, 800.0f);
	detA.reset(11u);
	detB.reset(11u);
	auto detParentA = makeOrganism(Vec2(120.0f, 120.0f));
	detParentA->getCells()[0]->setEnergy(MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD + 5.0f);
	detA.addOrganism(std::move(detParentA));
	auto detParentB = makeOrganism(Vec2(120.0f, 120.0f));
	detParentB->getCells()[0]->setEnergy(MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD + 5.0f);
	detB.addOrganism(std::move(detParentB));
	detA.getOrganisms()[0]->createOffspring(detA);
	detB.getOrganisms()[0]->createOffspring(detB);
	detA.update(dt);
	detB.update(dt);
	bool deterministic = detA.getOrganisms().size() == detB.getOrganisms().size();
	for (size_t i = 0; deterministic && i < detA.getOrganisms().size(); ++i) {
		const Vec2 a = detA.getOrganisms()[i]->getPosition();
		const Vec2 b = detB.getOrganisms()[i]->getPosition();
		deterministic = std::fabs(a.x - b.x) < 0.0001f && std::fabs(a.y - b.y) < 0.0001f;
	}
	check(deterministic, "repro: same seed produces identical offspring placement");
}

bool traitsEqual(const CellTraits& a, const CellTraits& b) {
	return std::fabs(a.radius - b.radius) < 0.0001f &&
		std::fabs(a.consumerPct - b.consumerPct) < 0.0001f &&
		std::fabs(a.producerPct - b.producerPct) < 0.0001f &&
		std::fabs(a.storagePct - b.storagePct) < 0.0001f &&
		std::fabs(a.sensorPct - b.sensorPct) < 0.0001f &&
		std::fabs(a.motorPct - b.motorPct) < 0.0001f &&
		std::fabs(a.senseRange - b.senseRange) < 0.0001f &&
		std::fabs(a.FOV - b.FOV) < 0.0001f &&
		std::fabs(a.metabolismRate - b.metabolismRate) < 0.0001f &&
		std::fabs(a.adhesionStrength - b.adhesionStrength) < 0.0001f &&
		std::fabs(a.adhesionRange - b.adhesionRange) < 0.0001f &&
		std::fabs(a.divisionProbability - b.divisionProbability) < 0.0001f &&
		std::fabs(a.divisionCost - b.divisionCost) < 0.0001f;
}

std::unique_ptr<Organism> makeOrganismWithTraits(Vec2 position,
	float consumer, float motor, float producer, float sensor, float storage) {
	Genome genome;
	genome.primaryTraits().consumerPct = consumer;
	genome.primaryTraits().motorPct = motor;
	genome.primaryTraits().producerPct = producer;
	genome.primaryTraits().sensorPct = sensor;
	genome.primaryTraits().storagePct = storage;
	return std::make_unique<Organism>(position, 0.0f, genome);
}

void testPopulationStats() {
	std::cout << "-- Population trait statistics --" << std::endl;

	World empty(800.0f, 800.0f);
	const MulticellStats emptyStats = empty.getStats();
	check(emptyStats.avgConsumerPct == 0.0f && emptyStats.stdDevConsumerPct == 0.0f &&
		emptyStats.avgSensorPct == 0.0f && emptyStats.stdDevSensorPct == 0.0f,
		"stats: empty world yields zero trait stats");

	World uniform(800.0f, 800.0f);
	uniform.addOrganism(makeOrganismWithTraits(Vec2(100.0f, 100.0f), 60.f, 20.f, 10.f, 5.f, 5.f));
	uniform.addOrganism(makeOrganismWithTraits(Vec2(200.0f, 200.0f), 60.f, 20.f, 10.f, 5.f, 5.f));
	const MulticellStats uniformStats = uniform.getStats();
	check(std::fabs(uniformStats.avgConsumerPct - 60.0f) < 0.001f &&
		std::fabs(uniformStats.stdDevConsumerPct) < 0.001f,
		"stats: identical traits give mean and zero stddev");

	World mixed(800.0f, 800.0f);
	mixed.addOrganism(makeOrganismWithTraits(Vec2(100.0f, 100.0f), 60.f, 20.f, 10.f, 5.f, 5.f));
	mixed.addOrganism(makeOrganismWithTraits(Vec2(200.0f, 200.0f), 80.f, 0.f, 0.f, 20.f, 0.f));
	const MulticellStats stats = mixed.getStats();
	check(stats.totalCellCount == 2, "stats: two cells counted");
	check(std::fabs(stats.avgConsumerPct - 70.0f) < 0.001f &&
		std::fabs(stats.stdDevConsumerPct - 10.0f) < 0.001f,
		"stats: consumer pct mean and stddev");
	check(std::fabs(stats.avgMotorPct - 10.0f) < 0.001f &&
		std::fabs(stats.stdDevMotorPct - 10.0f) < 0.001f,
		"stats: motor pct mean and stddev");
	check(std::fabs(stats.avgProducerPct - 5.0f) < 0.001f &&
		std::fabs(stats.stdDevProducerPct - 5.0f) < 0.001f,
		"stats: producer pct mean and stddev");
	check(std::fabs(stats.avgSensorPct - 12.5f) < 0.001f &&
		std::fabs(stats.stdDevSensorPct - 7.5f) < 0.001f,
		"stats: sensor pct mean and stddev");
	check(std::fabs(stats.avgStoragePct - 2.5f) < 0.001f &&
		std::fabs(stats.stdDevStoragePct - 2.5f) < 0.001f,
		"stats: storage pct mean and stddev");
}

void testGenomeTraitsAndMutation() {
	std::cout << "-- Genome traits, inheritance, and mutation --" << std::endl;

	Genome customGenome;
	customGenome.primaryTraits().radius = 2.5f;
	customGenome.primaryTraits().consumerPct = 80.0f;
	customGenome.primaryTraits().sensorPct = 20.0f;
	customGenome.primaryTraits().senseRange = 50.0f;
	customGenome.primaryTraits().metabolismRate = 1.0f;

	auto organism = std::make_unique<Organism>(Vec2(100.0f, 100.0f), 0.0f, customGenome);
	check(organism->getCellCount() == 1, "traits: organism has one cell");
	Cell* cell = organism->getCells()[0].get();
	check(std::fabs(cell->getRadius() - 2.5f) < 0.001f,
		"traits: cell radius inherited from genome");
	check(cell->canConsume(), "traits: consumerPct > 0 enables consumption");
	check(std::fabs(cell->metabolize(1.0f) -
		customGenome.primaryTraits().metabolismRate * customGenome.primaryTraits().radius) < 0.001f,
		"traits: cell metabolize uses trait rate");

	CellTraits noConsumerTraits = customGenome.primaryTraits();
	noConsumerTraits.consumerPct = 0.0f;
	Cell disabledCell(Vec2(0.0f, 0.0f), noConsumerTraits);
	check(!disabledCell.canConsume(), "traits: consumerPct = 0 disables consumption");

	std::mt19937 rng(12345u);
	Genome mutated = customGenome;
	for (int i = 0; i < 200; ++i) {
		mutated.mutate(rng, 1.0f);
	}
	const auto developed = mutated.develop();
	const CellTraits& t = developed.front();
	const bool percentagesOk =
		t.consumerPct >= 0.0f && t.consumerPct <= 100.0f &&
		t.producerPct >= 0.0f && t.producerPct <= 100.0f &&
		t.storagePct >= 0.0f && t.storagePct <= 100.0f &&
		t.sensorPct >= 0.0f && t.sensorPct <= 100.0f &&
		t.motorPct >= 0.0f && t.motorPct <= 100.0f;
	const float pctSum = t.consumerPct + t.producerPct + t.storagePct + t.sensorPct + t.motorPct;
	check(percentagesOk && t.radius >= 0.5f && t.radius <= 5.0f &&
		t.senseRange >= 1.0f && t.senseRange <= 121.0f &&
		t.FOV >= 0.0f && t.FOV <= 6.2832f &&
		t.metabolismRate >= 0.1f && t.metabolismRate <= 3.0f,
		"mutation: traits stay within bounds after 200 mutations");
	check(std::fabs(pctSum - 100.0f) < 0.01f,
		"mutation: ability percentages renormalize to 100");

	constexpr float dt = 1.0f / 60.0f;
	World worldA(800.0f, 800.0f);
	World worldB(800.0f, 800.0f);
	worldA.reset(31u);
	worldB.reset(31u);
	auto parentA = std::make_unique<Organism>(Vec2(100.0f, 100.0f), 0.0f, customGenome);
	parentA->getCells()[0]->setEnergy(MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD + 5.0f);
	worldA.addOrganism(std::move(parentA));
	auto parentB = std::make_unique<Organism>(Vec2(100.0f, 100.0f), 0.0f, customGenome);
	parentB->getCells()[0]->setEnergy(MulticellConfig::REPRODUCTION_ENERGY_THRESHOLD + 5.0f);
	worldB.addOrganism(std::move(parentB));
	Organism* parentPtrA = worldA.getOrganisms()[0].get();
	Organism* parentPtrB = worldB.getOrganisms()[0].get();
	// Rate 1.0 guarantees every gene is a mutation candidate; at the default
	// rate a child can inherit an unchanged genome (~coin flip), making the
	// "differs from parent" check flaky.
	const float savedMutationRate = MulticellConfig::MUTATION_RATE;
	MulticellConfig::MUTATION_RATE = 1.0f;
	parentPtrA->createOffspring(worldA);
	parentPtrB->createOffspring(worldB);
	MulticellConfig::MUTATION_RATE = savedMutationRate;
	worldA.update(dt);
	worldB.update(dt);
	check(worldA.getOrganisms().size() == 2 && worldB.getOrganisms().size() == 2,
		"mutation: offspring spawned in both worlds");

	Organism* childA = nullptr;
	Organism* childB = nullptr;
	for (const auto& o : worldA.getOrganisms()) {
		if (o.get() != parentPtrA) childA = o.get();
	}
	for (const auto& o : worldB.getOrganisms()) {
		if (o.get() != parentPtrB) childB = o.get();
	}
	check(childA != nullptr && childB != nullptr, "mutation: child organisms identified");
	if (childA && childB) {
		const auto childGenomeA = childA->getGenome().develop();
		const auto childGenomeB = childB->getGenome().develop();
		const CellTraits& childTraitsA = childGenomeA.front();
		const CellTraits& childTraitsB = childGenomeB.front();
		check(traitsEqual(childTraitsA, childTraitsB),
			"mutation: same seed produces identical offspring genomes");
		check(!traitsEqual(childTraitsA, customGenome.develop().front()),
			"mutation: offspring genome differs from parent");
		if (!childA->getCells().empty()) {
			check(std::fabs(childA->getCells()[0]->getRadius() - childTraitsA.radius) < 0.0001f,
				"mutation: child cell traits match mutated genome");
		}
		const float childPctSum = childTraitsA.consumerPct + childTraitsA.producerPct +
			childTraitsA.storagePct + childTraitsA.sensorPct + childTraitsA.motorPct;
		check(std::fabs(childPctSum - 100.0f) < 0.01f,
			"mutation: offspring percentages sum to 100");
	}
}

void testGenomeArchitecture() {
	std::cout << "-- Genome architecture (Phase 3) --" << std::endl;

	std::mt19937 rng(777u);

	// randomize: single slot, bounded traits, percentages sum to 100
	Genome randomized;
	randomized.randomize(rng);
	check(randomized.cellTraits.size() == 1, "genome: randomize produces one cell slot");
	const auto randomizedDev = randomized.develop();
	check(randomizedDev.size() == 1, "genome: develop returns one trait set");
	if (!randomizedDev.empty()) {
		const CellTraits& rt = randomizedDev.front();
		const float pctSum = rt.consumerPct + rt.producerPct + rt.storagePct + rt.sensorPct + rt.motorPct;
		check(rt.radius >= 0.5f && rt.radius <= 5.0f &&
			rt.senseRange >= 1.0f && rt.senseRange <= 121.0f &&
			rt.metabolismRate >= 0.1f && rt.metabolismRate <= 3.0f &&
			rt.FOV >= 0.0f && rt.FOV <= 6.2832f &&
			std::fabs(pctSum - 100.0f) < 0.01f,
			"genome: randomize yields bounded normalized traits");
	}

	// normalizedTraitVector: one component per gene, all within [0,1]
	const std::vector<float> traitVec = randomized.normalizedTraitVector();
	bool vecOk = traitVec.size() == static_cast<size_t>(TraitId::Count);
	for (float v : traitVec) {
		vecOk = vecOk && v >= 0.0f && v <= 1.0f;
	}
	check(vecOk, "genome: normalized trait vector covers all genes in [0,1]");
	check(randomized.normalizedTraitVector(5).empty(),
		"genome: out-of-range slot yields empty trait vector");

	// mutation rate 0: genome is bit-for-bit equivalent after mutation
	Genome base;
	base.primaryTraits().radius = 2.5f;
	base.primaryTraits().consumerPct = 60.0f;
	base.primaryTraits().sensorPct = 30.0f;
	base.primaryTraits().motorPct = 10.0f;
	base.primaryTraits().senseRange = 80.0f;
	base.primaryTraits().metabolismRate = 0.7f;
	Genome zeroMut = base;
	zeroMut.mutate(rng, 0.0f);
	check(traitsEqual(zeroMut.develop().front(), base.develop().front()),
		"mutation: rate 0 leaves genome unchanged");

	// mutation rate 1.0: every gene is a candidate, traits diverge
	Genome fullMut = base;
	fullMut.mutate(rng, 1.0f);
	check(!traitsEqual(fullMut.develop().front(), base.develop().front()),
		"mutation: rate 1.0 modifies traits");

	// multi-slot blueprint: develop() and Organism produce one cell per slot
	Genome multi = base;
	CellTraits secondSlot = base.primaryTraits();
	secondSlot.consumerPct = 10.0f;
	secondSlot.motorPct = 80.0f;
	secondSlot.sensorPct = 10.0f;
	multi.cellTraits.push_back(secondSlot);
	check(multi.develop().size() == 2, "genome: two blueprint slots develop two trait sets");

	auto multiOrg = std::make_unique<Organism>(Vec2(100.0f, 100.0f), 0.0f, multi);
	check(multiOrg->getCellCount() == 2, "genome: organism develops one cell per slot");

	World multiWorld(800.0f, 800.0f);
	multiWorld.addOrganism(std::move(multiOrg));
	const MulticellStats multiStats = multiWorld.getStats();
	check(multiStats.avgGenomeCells == 2.0f && multiStats.multicellularCount == 1 &&
		multiStats.totalCellCount == 2,
		"stats: avgGenomeCells and multicellular counts reflect blueprint slots");

	// mutation applies to every slot and keeps each normalized and bounded
	Genome mutatedMulti = multi;
	for (int i = 0; i < 50; ++i) {
		mutatedMulti.mutate(rng, 1.0f);
	}
	const auto mutatedDev = mutatedMulti.develop();
	bool slotsOk = mutatedDev.size() == 2;
	for (const auto& slot : mutatedDev) {
		const float sum = slot.consumerPct + slot.producerPct + slot.storagePct +
			slot.sensorPct + slot.motorPct;
		slotsOk = slotsOk && slot.radius >= 0.5f && slot.radius <= 5.0f &&
			slot.senseRange >= 1.0f && slot.senseRange <= 121.0f &&
			slot.metabolismRate >= 0.1f && slot.metabolismRate <= 3.0f &&
			std::fabs(sum - 100.0f) < 0.01f;
	}
	check(slotsOk, "mutation: all slots stay bounded and normalized after 50 full mutations");

	// develop() on an emptied blueprint falls back to a single default slot
	Genome emptyGenome;
	emptyGenome.cellTraits.clear();
	check(emptyGenome.develop().size() == 1,
		"genome: empty blueprint develops one default slot");

	// genomeDiversity: identical genomes -> 0, divergent genomes -> > 0
	World identicalWorld(800.0f, 800.0f);
	identicalWorld.addOrganism(makeOrganism(Vec2(100.0f, 100.0f)));
	identicalWorld.addOrganism(makeOrganism(Vec2(200.0f, 200.0f)));
	check(identicalWorld.getStats().genomeDiversity < 0.0001f,
		"stats: identical genomes give zero diversity");

	World diverseWorld(800.0f, 800.0f);
	diverseWorld.addOrganism(makeOrganismWithTraits(Vec2(100.0f, 100.0f), 80.f, 10.f, 5.f, 5.f, 0.f));
	diverseWorld.addOrganism(makeOrganismWithTraits(Vec2(200.0f, 200.0f), 20.f, 60.f, 10.f, 10.f, 0.f));
	check(diverseWorld.getStats().genomeDiversity > 0.01f,
		"stats: divergent genomes give positive diversity");

	World loneWorld(800.0f, 800.0f);
	loneWorld.addOrganism(makeOrganism(Vec2(100.0f, 100.0f)));
	check(loneWorld.getStats().genomeDiversity == 0.0f,
		"stats: single organism gives zero diversity");
}

void testVisionCone() {
	std::cout << "-- Vision cone geometry --" << std::endl;

	CellTraits traits;
	traits.senseRange = 100.0f;
	traits.FOV = 0.5f; // narrow cone
	Cell cell(Vec2(0.0f, 0.0f), traits);
	cell.setPosition(Vec2(400.0f, 400.0f));
	cell.setHeading(0.0f); // facing +x

	check(cell.isInVision(Vec2(450.0f, 400.0f), 800.0f, 800.0f),
		"vision: target inside cone detected");
	check(!cell.isInVision(Vec2(350.0f, 400.0f), 800.0f, 800.0f),
		"vision: target behind cell not detected");
	check(!cell.isInVision(Vec2(400.0f, 450.0f), 800.0f, 800.0f),
		"vision: target outside cone angle not detected");
	check(!cell.isInVision(Vec2(550.0f, 400.0f), 800.0f, 800.0f),
		"vision: target beyond sense range not detected");

	cell.setPosition(Vec2(790.0f, 400.0f));
	check(cell.isInVision(Vec2(10.0f, 400.0f), 800.0f, 800.0f),
		"vision: target across wrapped boundary detected");

	CellTraits wideTraits = traits;
	wideTraits.FOV = 2.0f * PI;
	Cell panoramic(Vec2(0.0f, 0.0f), wideTraits);
	panoramic.setPosition(Vec2(400.0f, 400.0f));
	panoramic.setHeading(0.0f);
	check(panoramic.isInVision(Vec2(350.0f, 400.0f), 800.0f, 800.0f) &&
		panoramic.isInVision(Vec2(400.0f, 450.0f), 800.0f, 800.0f),
		"vision: 360-degree FOV detects all directions");
}

void testMotorLocomotion() {
	std::cout << "-- Motor-cell propulsion --" << std::endl;
	constexpr float dt = 1.0f / 60.0f;

	World world(800.0f, 800.0f);
	world.reset(31u);
	world.addFood(std::make_unique<Food>(Vec2(160.0f, 100.0f),
		MulticellConfig::FOOD_ENERGY, MulticellConfig::FOOD_RADIUS));
	world.getFoodGrid().rebuildGrid(world.getFoods());

	// Percentages must sum to 100: develop() normalizes them, and the
	// senseRange cap (121*sqrt(sensorPct/100)) must still reach the food.
	Genome genome;
	genome.primaryTraits().consumerPct = 20.0f;
	genome.primaryTraits().sensorPct = 30.0f;
	genome.primaryTraits().motorPct = 50.0f;
	genome.primaryTraits().senseRange = 121.0f;
	genome.primaryTraits().metabolismRate = 0.1f;

	auto organism = std::make_unique<Organism>(Vec2(100.0f, 100.0f), 0.0f, genome, Vec2(0.0f, 5.0f));
	organism->getCells()[0]->setEnergy(50.0f);
	Organism* swimmer = organism.get();
	world.addOrganism(std::move(organism));

	swimmer->update(dt, world);

	check(swimmer->getPosition().x > 100.5f, "motor: organism translates toward food");
	check(std::fabs(swimmer->getPosition().y - 100.0f) < 0.001f, "motor: thrust produces no lateral drift");
	check(std::fabs(swimmer->getOrientation()) < 0.001f, "motor: body steers along travel direction");
	check(std::fabs(swimmer->getCells()[0]->getHeading()) < 0.001f,
		"motor: cell heading faces direction of travel");

	World stillWorld(800.0f, 800.0f);
	stillWorld.reset(32u);
	stillWorld.addFood(std::make_unique<Food>(Vec2(200.0f, 100.0f),
		MulticellConfig::FOOD_ENERGY, MulticellConfig::FOOD_RADIUS));
	stillWorld.getFoodGrid().rebuildGrid(stillWorld.getFoods());

	Genome sessileGenome = genome;
	sessileGenome.primaryTraits().motorPct = 0.0f;
	auto sessile = std::make_unique<Organism>(Vec2(100.0f, 100.0f), 0.0f, sessileGenome, Vec2(0.0f, 5.0f));
	sessile->getCells()[0]->setEnergy(50.0f);
	Organism* rooted = sessile.get();
	stillWorld.addOrganism(std::move(sessile));

	rooted->update(dt, stillWorld);

	check(std::fabs(rooted->getPosition().x - 100.0f) < 0.001f &&
		std::fabs(rooted->getPosition().y - 100.0f) < 0.001f,
		"motor: zero motorPct cannot translate");

	World driftWorld(800.0f, 800.0f);
	driftWorld.reset(33u);
	auto drifter = std::make_unique<Organism>(Vec2(400.0f, 400.0f), 0.0f, genome, Vec2(0.0f, 5.0f));
	drifter->getCells()[0]->setEnergy(50.0f);
	Organism* wanderer = drifter.get();
	driftWorld.addOrganism(std::move(drifter));

	float dirX = 0.0f, dirY = 0.0f;
	float pathLength = 0.0f;
	int steps = 0;
	Vec2 previous = wanderer->getPosition();
	for (int i = 0; i < 120; ++i) {
		wanderer->update(dt, driftWorld);
		const Vec2 delta = wanderer->getPosition() - previous;
		previous = wanderer->getPosition();
		if (delta.lengthSquared() > 1e-8f) {
			const Vec2 dir = delta.normalize();
			dirX += dir.x;
			dirY += dir.y;
			pathLength += delta.length();
			++steps;
		}
	}
	const float resultant = std::sqrt(dirX * dirX + dirY * dirY) /
		static_cast<float>(std::max(1, steps));
	check(resultant > 0.5f, "wander: heading persists across ticks instead of jittering");
	check(pathLength > 3.0f, "wander: organism drifts without food");
}

void testProducerEnergy() {
	std::cout << "-- Producer light energy --" << std::endl;
	constexpr float dt = 1.0f / 60.0f;

	CellTraits traits;
	traits.producerPct = 100.0f;
	traits.metabolismRate = 0.0f;
	Cell producer(Vec2(0.0f, 0.0f), traits);
	producer.setEnergy(50.0f);

	const float expectedGain = 100.0f * dt * 1.0f * traits.radius * traits.radius *
		MulticellConfig::PRODUCER_ENERGY_PER_LIGHT_UNIT / 100.0f;
	const float gained = producer.produceEnergy(dt, 1.0f);
	check(std::fabs(gained - expectedGain) < 0.0001f &&
		std::fabs(producer.getEnergy() - (50.0f + expectedGain)) < 0.0001f,
		"producer: gains energy scaled by light and producerPct");

	const float beforeZero = producer.getEnergy();
	check(producer.produceEnergy(dt, 0.0f) == 0.0f &&
		std::fabs(producer.getEnergy() - beforeZero) < 0.0001f,
		"producer: zero light produces nothing");

	CellTraits noProducerTraits = traits;
	noProducerTraits.producerPct = 0.0f;
	Cell nonProducer(Vec2(0.0f, 0.0f), noProducerTraits);
	nonProducer.setEnergy(50.0f);
	check(nonProducer.produceEnergy(dt, 1.0f) == 0.0f &&
		std::fabs(nonProducer.getEnergy() - 50.0f) < 0.0001f,
		"producer: producerPct = 0 disables production");

	producer.setEnergy(MulticellConfig::CELL_MAX_ENERGY - expectedGain * 0.5f);
	const float clampedGain = producer.produceEnergy(dt, 1.0f);
	check(clampedGain < expectedGain &&
		std::fabs(producer.getEnergy() - MulticellConfig::CELL_MAX_ENERGY) < 0.0001f,
		"producer: gain clamps at CELL_MAX_ENERGY");

	World world(800.0f, 800.0f);
	world.reset(1u);
	check(world.getLightLevel(Vec2(400.0f, 400.0f)) >
		world.getLightLevel(Vec2(0.0f, 0.0f)),
		"light: center brighter than corner");
	check(std::fabs(world.getLightLevel(Vec2(1.0f, 400.0f)) -
		world.getLightLevel(Vec2(799.0f, 400.0f))) < 0.001f,
		"light: gradient continuous across wrap seam");
	world.setLightLevel(0.0f);
	check(world.getLightLevel(Vec2(400.0f, 400.0f)) == 0.0f,
		"light: ambient level zeroes the field");

	world.setLightLevel(MulticellConfig::LIGHT_LEVEL);
	world.setLightMode(LightMode::Uniform);
	check(std::fabs(world.getLightLevel(Vec2(0.0f, 0.0f)) - MulticellConfig::LIGHT_LEVEL) < 0.001f &&
		std::fabs(world.getLightLevel(Vec2(400.0f, 400.0f)) - MulticellConfig::LIGHT_LEVEL) < 0.001f,
		"light: uniform mode is flat");
	world.setLightMode(LightMode::RadialEdge);
	check(world.getLightLevel(Vec2(0.0f, 0.0f)) > world.getLightLevel(Vec2(400.0f, 400.0f)),
		"light: edge mode inverts the gradient");
	world.setLightMode(LightMode::RadialCenter);
}

void testEnergyAccounting() {
	std::cout << "-- Energy flux accounting --" << std::endl;
	constexpr float dt = 1.0f / 60.0f;

	World world(800.0f, 800.0f);
	world.reset(41u);
	world.setLightMode(LightMode::Uniform);
	world.setLightLevel(1.0f);

	Genome genome;
	genome.primaryTraits().producerPct = 100.0f;
	genome.primaryTraits().consumerPct = 0.0f;
	genome.primaryTraits().sensorPct = 0.0f;
	genome.primaryTraits().motorPct = 0.0f;
	genome.primaryTraits().storagePct = 0.0f;
	genome.primaryTraits().metabolismRate = 0.5f;
	genome.primaryTraits().senseRange = 1.0f;

	auto organism = std::make_unique<Organism>(Vec2(400.0f, 400.0f), 0.0f, genome, Vec2(0.0f, 0.0f));
	organism->getCells()[0]->setEnergy(10.0f);
	world.addOrganism(std::move(organism));

	for (int i = 0; i < 60; ++i) {
		world.update(dt);
	}
	const MulticellStats stats = world.getStats();

	const float cellRadius = genome.primaryTraits().radius;
	const float expectedPerTick = 100.0f * dt * 1.0f * cellRadius * cellRadius *
		MulticellConfig::PRODUCER_ENERGY_PER_LIGHT_UNIT / 100.0f;
	check(std::fabs(stats.energyProduced - expectedPerTick * 60.0f) < 0.01f,
		"flux: light production accumulates over interval");
	check(std::fabs(stats.energyMetabolized - 0.5f * dt * cellRadius * 60.0f) < 0.01f,
		"flux: metabolism burn accumulates over interval");
	check(stats.energyConsumed == 0.0f, "flux: no consumption without consumers");

	world.resetEnergyFlux();
	world.update(dt);
	const MulticellStats afterReset = world.getStats();
	check(afterReset.energyProduced < stats.energyProduced,
		"flux: counters reset between intervals");
}

std::unique_ptr<Organism> makeTwoCellOrganism(Vec2 position, const Genome& genome = Genome()) {
	Genome copy = genome;
	copy.cellTraits.resize(2);
	return std::make_unique<Organism>(position, 0.0f, copy);
}

void bondCells(Cell* a, Cell* b, float restLength = 8.0f) {
	a->getBonds().push_back(Bond{ b->getCellId(), 1.0f, restLength, 0.0f });
	b->getBonds().push_back(Bond{ a->getCellId(), 1.0f, restLength, 0.0f });
}

void testBondAdhesion() {
	std::cout << "-- Bond adhesion, breaking, and culling --" << std::endl;
	constexpr float dt = 1.0f / 60.0f;

	// World stamps unique cell/organism IDs on insertion.
	World idWorld(800.0f, 800.0f);
	idWorld.reset(3u);
	auto idOrg = makeTwoCellOrganism(Vec2(400.0f, 400.0f));
	idOrg->getCells()[0]->setPolarCoords(Vec2(0.0f, 6.0f));
	idOrg->getCells()[1]->setPolarCoords(Vec2(3.0f, 6.0f));
	idWorld.addOrganism(std::move(idOrg));
	Organism* stamped = idWorld.getOrganisms().back().get();
	Cell* idA = stamped->getCells()[0].get();
	Cell* idB = stamped->getCells()[1].get();
	check(idA->getCellId() != 0 && idB->getCellId() != 0 && idA->getCellId() != idB->getCellId(),
		"bonds: world assigns unique nonzero cell IDs");
	check(stamped->getOrganismId() != 0 &&
		idA->getOrganismId() == stamped->getOrganismId() &&
		idB->getOrganismId() == stamped->getOrganismId(),
		"bonds: organism and member cells share organism ID");

	// Stretch break: offset beyond BOND_BREAK_STRETTH removes the bond.
	World stretchWorld(800.0f, 800.0f);
	stretchWorld.reset(4u);
	auto stretchOrg = makeTwoCellOrganism(Vec2(400.0f, 400.0f));
	stretchOrg->getCells()[0]->setPolarCoords(Vec2(0.0f, 6.0f));
	stretchOrg->getCells()[1]->setPolarCoords(Vec2(3.0f, 6.0f));
	stretchWorld.addOrganism(std::move(stretchOrg));
	Organism* agg = stretchWorld.getOrganisms().back().get();
	Cell* cellA = agg->getCells()[0].get();
	Cell* cellB = agg->getCells()[1].get();
	bondCells(cellA, cellB);
	cellA->setEnergy(20.0f);
	cellB->setEnergy(20.0f);
	cellA->setDynamicOffset(Vec2(60.0f, 0.0f)); // 60 / restLength 8 = 7.5x stretch

	stretchWorld.update(dt);
	MulticellStats stretchStats = stretchWorld.getStats();
	check(cellA->getBonds().empty() && cellB->getBonds().empty(),
		"bonds: overstretched bond removed from both cells");
	check(stretchStats.detachments == 1 && stretchStats.totalBondCount == 0,
		"bonds: detachment counted in stats");
	check(stretchStats.stressDetachments == 1 && stretchStats.starvationDetachments == 0,
		"bonds: overstretched break counted as stress detachment");

	// Starvation break: adhesion upkeep drains the last energy; bond cuts
	// while the cell is still alive (mortality handles it next tick).
	World starveWorld(800.0f, 800.0f);
	starveWorld.reset(5u);
	auto starveOrg = makeTwoCellOrganism(Vec2(400.0f, 400.0f));
	starveOrg->getCells()[0]->setPolarCoords(Vec2(0.0f, 6.0f));
	starveOrg->getCells()[1]->setPolarCoords(Vec2(3.0f, 6.0f));
	starveWorld.addOrganism(std::move(starveOrg));
	Organism* starving = starveWorld.getOrganisms().back().get();
	Cell* poor = starving->getCells()[0].get();
	Cell* rich = starving->getCells()[1].get();
	bondCells(poor, rich);
	rich->setEnergy(20.0f);
	// metabolism costs 0.5*dt*4 = 0.0333; adhesion costs 0.1*1.0*dt = 0.00167.
	// Energy above metabolism but below metabolism+adhesion leaves the cell
	// at exactly 0 after upkeep, triggering the starvation break.
	poor->setEnergy(0.034f);

	starveWorld.update(dt);
	check(poor->getBonds().empty() && rich->getBonds().empty(),
		"bonds: starvation break removes bond from both cells");
	check(starveWorld.getStats().detachments == 1,
		"bonds: starvation detachment counted");
	check(starveWorld.getStats().starvationDetachments == 1 &&
		starveWorld.getStats().stressDetachments == 0,
		"bonds: zero-energy break counted as starvation detachment");
	check(poor->getEnergy() <= 0.0f, "bonds: starving cell energy exhausted by upkeep");

	// Dead-cell cleanup: killing a bonded cell strips the reference from
	// the survivor without counting a detachment.
	World deadWorld(800.0f, 800.0f);
	deadWorld.reset(6u);
	auto deadOrg = makeTwoCellOrganism(Vec2(400.0f, 400.0f));
	deadOrg->getCells()[0]->setPolarCoords(Vec2(0.0f, 6.0f));
	deadOrg->getCells()[1]->setPolarCoords(Vec2(3.0f, 6.0f));
	deadWorld.addOrganism(std::move(deadOrg));
	Organism* doomed = deadWorld.getOrganisms().back().get();
	Cell* survivor = doomed->getCells()[0].get();
	Cell* victim = doomed->getCells()[1].get();
	bondCells(survivor, victim);
	survivor->setEnergy(40.0f);
	victim->die();

	deadWorld.update(dt);
	check(doomed->getCellCount() == 1 && survivor->getBonds().empty(),
		"bonds: dead cell culled and bond reference stripped");
	check(deadWorld.getStats().detachments == 0 &&
		deadWorld.getStats().totalBondCount == 0,
		"bonds: culling is not counted as detachment");
}

Organism* setupBondedPair(World& world, Vec2 position, const Genome& genome = Genome()) {
	auto org = makeTwoCellOrganism(position, genome);
	org->getCells()[0]->setPolarCoords(Vec2(0.0f, 6.0f));
	org->getCells()[1]->setPolarCoords(Vec2(3.0f, 6.0f));
	world.addOrganism(std::move(org));
	Organism* agg = world.getOrganisms().back().get();
	bondCells(agg->getCells()[0].get(), agg->getCells()[1].get());
	return agg;
}

void testBondDynamics() {
	std::cout << "-- Bond dynamics: conservation, restoring, cost, determinism --" << std::endl;
	constexpr float dt = 1.0f / 60.0f;

	// Bond/repulsion/anchor forces are internal: mirrored offsets on equal-mass
	// cells must produce zero net momentum change.
	World consWorld(800.0f, 800.0f);
	consWorld.reset(7u);
	Organism* pair = setupBondedPair(consWorld, Vec2(400.0f, 400.0f));
	Cell* consA = pair->getCells()[0].get();
	Cell* consB = pair->getCells()[1].get();
	consA->setEnergy(20.0f);
	consB->setEnergy(20.0f);
	consA->setDynamicOffset(Vec2(5.0f, 0.0f));
	consB->setDynamicOffset(Vec2(-5.0f, 0.0f));
	consWorld.update(dt);
	check((consA->getOffsetVelocity() + consB->getOffsetVelocity()).length() < 0.001f,
		"bonds: internal forces conserve momentum");

	// Anchor spring + damping decay a displaced offset back toward the slot.
	// The relaxation timescale is ~30 sim-seconds, so run enough ticks; a
	// non-consuming, metabolism-free cell keeps the test isolated.
	World anchorWorld(800.0f, 800.0f);
	anchorWorld.reset(8u);
	Genome anchorGenome;
	anchorGenome.primaryTraits().consumerPct = 0.0f;
	anchorGenome.primaryTraits().metabolismRate = 0.0f;
	auto solo = std::make_unique<Organism>(Vec2(400.0f, 400.0f), 0.0f, anchorGenome);
	solo->getCells()[0]->setEnergy(45.0f);
	solo->getCells()[0]->setDynamicOffset(Vec2(10.0f, 0.0f));
	anchorWorld.addOrganism(std::move(solo));
	Organism* anchorAgg = anchorWorld.getOrganisms().back().get();
	Cell* soloCell = anchorAgg->getCells()[0].get();
	for (int i = 0; i < 6000; ++i) {
		anchorWorld.update(dt);
		if (i % 500 == 499) {
			anchorAgg->setAge(0.0f); // MAX_AGE_SECONDS would kill it mid-test
		}
	}
	check(soloCell->getDynamicOffset().length() < 2.0f,
		"bonds: anchor spring restores displaced offset");

	// Adhesion upkeep burns actual energy; the flux reports the partial
	// payment when a cell cannot cover the full cost.
	World fluxWorld(800.0f, 800.0f);
	fluxWorld.reset(9u);
	// Non-consuming cells: world.update spawns food, and eaters would refill
	// the starved cell's energy before we can check the flux.
	Genome noEatGenome;
	noEatGenome.cellTraits.resize(2);
	for (auto& traits : noEatGenome.cellTraits) {
		traits.consumerPct = 0.0f;
	}
	Organism* fluxPair = setupBondedPair(fluxWorld, Vec2(400.0f, 400.0f), noEatGenome);
	Cell* poor = fluxPair->getCells()[0].get();
	Cell* rich = fluxPair->getCells()[1].get();
	const float cellRadius = poor->getRadius();
	const float metabCost = poor->getTraits().metabolismRate * dt * cellRadius;
	const float adhCost = MulticellConfig::ADHESION_MAINTENANCE_RATE * dt; // strength 1
	poor->setEnergy(0.034f);
	rich->setEnergy(20.0f);
	fluxWorld.update(dt);
	const float expectedFlux = std::max(0.0f, 0.034f - metabCost) +
		std::min(adhCost, 20.0f - metabCost);
	check(std::fabs(fluxWorld.getStats().energyAdhesion - expectedFlux) < 0.0005f,
		"bonds: adhesion flux reports actual burned energy");
	check(poor->getEnergy() <= 0.0f, "bonds: starving cell energy exhausted by upkeep");
	check(fluxWorld.getStats().detachments == 1, "bonds: partial payment leads to starvation break");

	// Determinism: identical seeds and manual bond state give identical
	// offsets and bond sets.
	World detA(800.0f, 800.0f);
	World detB(800.0f, 800.0f);
	detA.reset(11u);
	detB.reset(11u);
	Organism* detPairA = setupBondedPair(detA, Vec2(400.0f, 400.0f));
	Organism* detPairB = setupBondedPair(detB, Vec2(400.0f, 400.0f));
	for (int w = 0; w < 2; ++w) {
		Organism* agg = w == 0 ? detPairA : detPairB;
		agg->getCells()[0]->setEnergy(20.0f);
		agg->getCells()[1]->setEnergy(20.0f);
		agg->getCells()[0]->setDynamicOffset(Vec2(3.0f, 1.0f));
		agg->getCells()[1]->setDynamicOffset(Vec2(-3.0f, -1.0f));
	}
	for (int i = 0; i < 10; ++i) {
		detA.update(dt);
		detB.update(dt);
	}
	bool deterministic = true;
	for (size_t c = 0; c < 2; ++c) {
		const Vec2 offA = detPairA->getCells()[c]->getDynamicOffset();
		const Vec2 offB = detPairB->getCells()[c]->getDynamicOffset();
		deterministic = deterministic && std::fabs(offA.x - offB.x) < 0.0001f &&
			std::fabs(offA.y - offB.y) < 0.0001f;
	}
	check(deterministic, "bonds: same seed produces identical offsets");

	// maxBondStretch reports the tail of the stretch distribution: the
	// mirrored offsets (6,2) apart over restLength 8 give raw stretch ~0.79.
	const MulticellStats detStats = detA.getStats();
	check(detStats.maxBondStretch > 0.1f && detStats.maxBondStretch <= 1.0f,
		"bonds: maxBondStretch reports smoothed stretch tail");

	// Anchor invariance: with no bonds or offsets, cell world position is
	// organism position + rotated anchor, matching pre-Phase-4 behavior.
	World invWorld(800.0f, 800.0f);
	invWorld.reset(12u);
	constexpr float invOrientation = 0.7f;
	auto invOrg = std::make_unique<Organism>(Vec2(300.0f, 300.0f), invOrientation, Genome(),
		Vec2(0.5f, 8.0f));
	invOrg->getCells()[0]->setEnergy(45.0f);
	invWorld.addOrganism(std::move(invOrg));
	invWorld.update(dt);
	Organism* invAgg = invWorld.getOrganisms().back().get();
	Cell* invCell = invAgg->getCells()[0].get();
	const Vec2 expectedPos = invAgg->getPosition() +
		polarToCartesian(invCell->getPolarCoords(), invAgg->getOrientation());
	check((invCell->getPosition() - expectedPos).length() < 0.001f,
		"bonds: zero offset preserves anchor positioning");
}

Genome makeDivisionGenome(float divisionProbability, float divisionCost,
	float adhesionStrength, size_t slots = 1) {
	Genome genome;
	genome.cellTraits.assign(slots, CellTraits{});
	for (auto& traits : genome.cellTraits) {
		traits.consumerPct = 0.0f;
		traits.producerPct = 0.0f;
		traits.storagePct = 0.0f;
		traits.sensorPct = 0.0f;
		traits.motorPct = 0.0f;
		traits.metabolismRate = 0.0f;
		traits.divisionProbability = divisionProbability;
		traits.divisionCost = divisionCost;
		traits.adhesionStrength = adhesionStrength;
		traits.adhesionRange = 2.0f;
	}
	return genome;
}

void testCellDivision() {
	std::cout << "-- Cell division and bond formation --" << std::endl;
	constexpr float dt = 1.0f / 60.0f;

	// Happy path: gates pass -> +1 cell, blueprint slot, unique ID, parent bond.
	World divWorld(800.0f, 800.0f);
	divWorld.reset(21u);
	auto divOrg = std::make_unique<Organism>(Vec2(400.0f, 400.0f), 0.0f,
		makeDivisionGenome(1.0f, 0.0f, 80.0f));
	// 100 energy splits exactly in half; the MIN_DIVISION_CELL_ENERGY floor
	// would otherwise mask the split by propping the parent up to 50.
	divOrg->getCells()[0]->setEnergy(100.0f);
	divWorld.addOrganism(std::move(divOrg));
	Organism* agg = divWorld.getOrganisms().back().get();
	Cell* parentCell = agg->getCells()[0].get();
	const uint64_t parentId = parentCell->getCellId();
	const float parentEnergyBefore = agg->getTotalEnergy();

	// Drive performDivision directly: update() would also reproduce and burn
	// REPRODUCTION_COST, masking the energy-conservation check.
	check(agg->performDivision(0, divWorld), "division: performDivision succeeds");
	check(agg->getCellCount() == 2, "division: cell divides when gates pass");
	check(agg->getGenome().cellTraits.size() == 2,
		"division: blueprint gains daughter slot");
	check(divWorld.getStats().cellDivisions == 1, "division: counter incremented");

	Cell* daughter = nullptr;
	for (const auto& cell : agg->getCells()) {
		if (cell->getCellId() != parentId) {
			daughter = cell.get();
		}
	}
	check(daughter != nullptr && daughter->getCellId() != 0 &&
		daughter->getCellId() != parentId,
		"division: daughter gets unique nonzero cell ID");
	bool parentBonded = false;
	for (const Bond& bond : parentCell->getBonds()) {
		if (daughter && bond.otherCellId == daughter->getCellId()) {
			parentBonded = true;
		}
	}
	check(parentBonded, "division: daughter bonded to parent");
	check(daughter && !daughter->getBonds().empty(), "division: bond stored symmetrically");
	check(std::fabs(agg->getTotalEnergy() - parentEnergyBefore) < 0.001f,
		"division: energy split conserves total when cost is zero");

	// Cooldown: the next ticks cannot divide again (set by performDivision).
	divWorld.update(dt);
	divWorld.update(dt);
	check(agg->getCellCount() == 2 && divWorld.getStats().cellDivisions == 1,
		"division: cooldown blocks immediate re-division");

	// Probability gate: divisionProbability = 0 never divides.
	World noDivWorld(800.0f, 800.0f);
	noDivWorld.reset(22u);
	auto noDivOrg = std::make_unique<Organism>(Vec2(400.0f, 400.0f), 0.0f,
		makeDivisionGenome(0.0f, 0.0f, 80.0f));
	noDivOrg->getCells()[0]->setEnergy(90.0f);
	noDivWorld.addOrganism(std::move(noDivOrg));
	Organism* noDiv = noDivWorld.getOrganisms().back().get();
	for (int i = 0; i < 3; ++i) {
		noDivWorld.update(dt);
	}
	check(noDiv->getCellCount() == 1 && noDivWorld.getStats().cellDivisions == 0,
		"division: probability 0 never divides");

	// Energy floor: a cell below MIN_DIVISION_CELL_ENERGY cannot divide.
	World poorWorld(800.0f, 800.0f);
	poorWorld.reset(23u);
	auto poorOrg = std::make_unique<Organism>(Vec2(400.0f, 400.0f), 0.0f,
		makeDivisionGenome(1.0f, 0.0f, 80.0f));
	poorOrg->getCells()[0]->setEnergy(10.0f);
	poorWorld.addOrganism(std::move(poorOrg));
	Organism* poorAgg = poorWorld.getOrganisms().back().get();
	for (int i = 0; i < 3; ++i) {
		poorWorld.update(dt);
	}
	check(poorAgg->getCellCount() == 1, "division: energy floor blocks division");

	// Cost gate: divisionCost exceeding total energy aborts the division.
	// Call performDivision directly — update() would also reproduce and burn
	// REPRODUCTION_COST, masking the check.
	World costWorld(800.0f, 800.0f);
	costWorld.reset(24u);
	auto costOrg = std::make_unique<Organism>(Vec2(400.0f, 400.0f), 0.0f,
		makeDivisionGenome(1.0f, 200.0f, 80.0f));
	costOrg->getCells()[0]->setEnergy(90.0f);
	costWorld.addOrganism(std::move(costOrg));
	Organism* costAgg = costWorld.getOrganisms().back().get();
	const float costEnergyBefore = costAgg->getTotalEnergy();
	check(!costAgg->performDivision(0, costWorld) && costAgg->getCellCount() == 1 &&
		std::fabs(costAgg->getTotalEnergy() - costEnergyBefore) < 0.001f &&
		costAgg->getGenome().cellTraits.size() == 1,
		"division: unaffordable divisionCost aborts without spending");

	// Cap: an organism at MAX_CELL_COUNT cannot add more cells.
	World capWorld(800.0f, 800.0f);
	capWorld.reset(25u);
	auto capOrg = std::make_unique<Organism>(Vec2(400.0f, 400.0f), 0.0f,
		makeDivisionGenome(1.0f, 0.0f, 80.0f, MulticellConfig::MAX_CELL_COUNT));
	for (auto& cell : capOrg->getCells()) {
		cell->setEnergy(90.0f);
	}
	capWorld.addOrganism(std::move(capOrg));
	Organism* capped = capWorld.getOrganisms().back().get();
	capWorld.update(dt);
	check(capped->getCellCount() == MulticellConfig::MAX_CELL_COUNT,
		"division: MAX_CELL_COUNT cap blocks further division");
}

void testSimulationFixedStep() {
	std::cout << "-- Simulation fixed-step shell --" << std::endl;
	const std::string path = "multicellsim_selftest_sim.csv";
	Simulation simulation(1.0f, sf::Clock());
	simulation.startSim(99u, path);

	for (int i = 0; i < 10; ++i) {
		simulation.stepFixed();
	}
	const MulticellStats stats = simulation.getStats();
	check(std::fabs(simulation.getSimTime() - 10.0f / 60.0f) < 0.0001f,
		"simulation: fixed timestep advances sim time");
	check(stats.organismCount >= MulticellConfig::INITIAL_CREATURE_COUNT &&
		stats.deaths == 0 && stats.foodCount > 0 && stats.foodCount <= MulticellConfig::TARGET_FOOD_COUNT,
		"simulation: populated world remains stable");
	simulation.save();
	std::filesystem::remove(path);
}

}

namespace SelfTest {

int runAll() {
	std::cout << "=== MulticellSim self-test ===\n";
	testSpatialGrid();
	testWorldLifecycle();
	testDeterministicRandom();
	testDataLogger();
	testFoodSystem();
	testMetabolismAndMortality();
	testReproduction();
	testPopulationStats();
	testGenomeTraitsAndMutation();
	testGenomeArchitecture();
	testVisionCone();
	testMotorLocomotion();
	testProducerEnergy();
	testEnergyAccounting();
	testBondAdhesion();
	testBondDynamics();
	testCellDivision();
	testSimulationFixedStep();
	std::cout << "===============================\n";
	if (failures == 0) {
		std::cout << "SELFTEST PASSED\n";
		return 0;
	}
	std::cout << "SELFTEST FAILED (" << failures << " failure(s))\n";
	return 1;
}

}
