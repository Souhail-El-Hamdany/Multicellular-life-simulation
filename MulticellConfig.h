#pragma once

#include <string>
namespace MulticellConfig {
	inline const std::string DATA_LOG_FILE = "multicell_data.csv";

	inline constexpr float WORLD_WIDTH = 800.0f;
	inline constexpr float WORLD_HEIGHT = 800.0f;
	inline constexpr unsigned int SIMULATION_SEED = 1u;
	inline constexpr float LOG_INTERVAL_SECONDS = 1.0f;
	inline constexpr float GRID_CELL_SIZE = 100.0f;

	inline constexpr int TARGET_FOOD_COUNT = 200;
	inline constexpr float FOOD_ENERGY = 10.0f;
	inline constexpr float FOOD_RADIUS = 2.0f;
	inline constexpr int INITIAL_CREATURE_COUNT = 10;

	inline constexpr float INITIAL_CELL_ENERGY = 100.0f;
	inline constexpr float CELL_MAX_ENERGY = 100.0f;
	inline constexpr float CELL_SENSE_RANGE = 120.0f;
	inline constexpr float CELL_FIELD_OF_VIEW = 6.2831853f; // full circle until specialization exists
	inline constexpr float MOVEMENT_SPEED = 80.0f;
	inline constexpr float WANDER_SPEED = 12.0f;
	inline constexpr float ORGANISM_TURN_RATE = 6.0f; // radians per second
	inline constexpr float WANDER_DIRECTION_MIN_SECONDS = 0.5f;
	inline constexpr float WANDER_DIRECTION_MAX_SECONDS = 2.0f;

	inline constexpr float CELL_METABOLISM_RATE = 0.5f; // energy per second per alive cell
	inline constexpr float MAX_AGE_SECONDS = 50.0f;

	inline constexpr float REPRODUCTION_COST = 40.0f;
	inline constexpr float REPRODUCTION_ENERGY_THRESHOLD = 50.0f;
	inline constexpr float REPRODUCTION_RADIUS = 10.0f;
	inline constexpr float MIN_SPAWN_DISTANCE = 8.0f;
	inline constexpr float OFFSPRING_ENERGY = 30.0f;
	inline constexpr int MAX_POPULATION = 100;
	inline constexpr float REPRODUCTION_COOLDOWN = 5.0f;
	inline float MUTATION_RATE = 0.05f; // per-gene probability per reproduction; runtime-settable for experiments

	inline constexpr float LIGHT_LEVEL = 1.0f;
	inline constexpr float PRODUCER_ENERGY_PER_LIGHT_UNIT = 0.5f;

	inline constexpr float GENOME_RADIUS_MIN = 0.5f;
	inline constexpr float GENOME_RADIUS_MAX = 5.0f;

	inline constexpr float GENOME_METABOLISM_MIN = 0.1f;
	inline constexpr float GENOME_METABOLISM_MAX = 1.0f;

	inline constexpr float stiffness = 1.0f;

	inline constexpr float ANCHOR_SPRING_K = 2.0f;
	inline constexpr float OFFSET_DAMPING = 4.0f;
	inline constexpr float MAX_CELL_OFFSET = 24.0f;
	
	inline float ADHESION_MAINTENANCE_RATE = 0.1f; // runtime-settable for experiments
	inline float BOND_BREAK_THRESHOLD = 2.5f;      // runtime-settable for experiments
	inline constexpr float STRETCH_SMOOTHING = 0.2f;
	inline constexpr float REST_LENGTH_SCALE = 4.0f; // adhesionRange gene -> world-unit bond reach
	inline constexpr float MIN_REST_LENGTH = 1.0f;
	inline constexpr float MAX_REST_LENGTH = 32.0f;
	inline constexpr float DIVISION_COOLDOWN = 2.0f;

	inline constexpr int MAX_CELL_COUNT = 8;
	inline constexpr float MIN_DIVISION_CELL_ENERGY = 50.0f;
	inline constexpr float ENERGY_TRANSFER_FRACTION = 0.5f;
}
