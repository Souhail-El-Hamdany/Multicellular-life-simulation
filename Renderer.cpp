#include "Renderer.h"
#include "Simulation.h"
#include "MulticellStats.h"
#include "Utils.h"

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace {
	constexpr int CIRCLE_SEGMENTS = 12;

	void appendCircle(sf::VertexArray& array, Vec2 center, float radius, sf::Color color) {
		const sf::Vector2f sfCenter{ center.x, center.y };
		for (int i = 0; i < CIRCLE_SEGMENTS; ++i) {
			const float angle0 = 2.0f * PI * static_cast<float>(i) / CIRCLE_SEGMENTS;
			const float angle1 = 2.0f * PI * static_cast<float>(i + 1) / CIRCLE_SEGMENTS;
			const sf::Vertex vertices[3] = {
				sf::Vertex{ sfCenter, color },
				sf::Vertex{ { sfCenter.x + radius * std::cos(angle0), sfCenter.y + radius * std::sin(angle0) }, color },
				sf::Vertex{ { sfCenter.x + radius * std::cos(angle1), sfCenter.y + radius * std::sin(angle1) }, color }
			};
			for (const auto& vertex : vertices) {
				array.append(vertex);
			}
		}
	}

	// Bonds are intra-organism but cell positions are world-space; near the
	// toroidal seam the shortest path wraps, so draw the wrapped segment.
	void appendBondLine(sf::VertexArray& array, Vec2 a, Vec2 b,
		sf::Color color, float width, float height) {
		Vec2 delta = b - a;
		if (delta.x > width * 0.5f) delta.x -= width;
		else if (delta.x < -width * 0.5f) delta.x += width;
		if (delta.y > height * 0.5f) delta.y -= height;
		else if (delta.y < -height * 0.5f) delta.y += height;
		const Vec2 wrapped = a + delta;
		array.append(sf::Vertex{ { a.x, a.y }, color });
		array.append(sf::Vertex{ { wrapped.x, wrapped.y }, color });
	}

	// Cell fill = weighted blend of per-ability colors. The ability
	// percentages are normalized to 100 by develop(), so the result is a
	// convex mix: a pure consumer is green, a motor/sensor blend shows both.
	sf::Color abilityColor(const CellTraits& traits) {
		struct AbilityColor {
			int r, g, b;
			float CellTraits::*pct;
		};
		static const AbilityColor palette[] = {
			{ 90, 220, 90, &CellTraits::consumerPct },   // consumer: green
			{ 255, 200, 60, &CellTraits::producerPct },  // producer: gold
			{ 90, 140, 255, &CellTraits::storagePct },   // storage: blue
			{ 90, 220, 220, &CellTraits::sensorPct },    // sensor: cyan
			{ 235, 90, 130, &CellTraits::motorPct },     // motor: pink
		};
		float r = 0.0f, g = 0.0f, b = 0.0f, total = 0.0f;
		for (const auto& entry : palette) {
			const float pct = traits.*(entry.pct);
			total += pct;
			r += static_cast<float>(entry.r) * pct;
			g += static_cast<float>(entry.g) * pct;
			b += static_cast<float>(entry.b) * pct;
		}
		if (total <= 0.0f) {
			return sf::Color(140, 140, 140);
		}
		const float inv = 1.0f / total;
		return sf::Color(
			static_cast<std::uint8_t>(std::clamp(r * inv, 0.0f, 255.0f)),
			static_cast<std::uint8_t>(std::clamp(g * inv, 0.0f, 255.0f)),
			static_cast<std::uint8_t>(std::clamp(b * inv, 0.0f, 255.0f)));
	}

}

Renderer::Renderer(sf::RenderWindow& window, Simulation& simulation)
	: window(window), simulation(simulation), text(font) {
	fontLoaded = font.openFromFile("C:/Windows/Fonts/arial.ttf");
	text.setCharacterSize(16);
	text.setFillColor(sf::Color::White);
	text.setPosition({ 10.f, 10.f });

	organismCenters.setPrimitiveType(sf::PrimitiveType::Triangles);
	cells.setPrimitiveType(sf::PrimitiveType::Triangles);
	foods.setPrimitiveType(sf::PrimitiveType::Triangles);
	bonds.setPrimitiveType(sf::PrimitiveType::Lines);
	deformedMarkers.setPrimitiveType(sf::PrimitiveType::Triangles);
}

void Renderer::render() {
	window.clear(sf::Color(12, 16, 24));

	organismCenters.clear();
	cells.clear();
	foods.clear();
	bonds.clear();
	deformedMarkers.clear();

	for (const auto& food : simulation.getWorld().getFoods()) {
		if (food && food->isAlive()) {
			appendCircle(foods, food->getPosition(), food->getRadius(),
				sf::Color(255, 220, 80, 180));
		}
	}

	for (const auto& organism : simulation.getWorld().getOrganisms()) {
		if (!organism->isAlive()) {
			continue;
		}
		// Body-plan origin marker: only meaningful for aggregates; for a
		// single offset cell it just looks like a stray dot.
		if (organism->getAliveCellCount() > 1) {
			appendCircle(organismCenters, organism->getPosition(), 3.0f,
				sf::Color(255, 255, 255, 60));
		}
		for (const auto& cell : organism->getCells()) {
			if (cell->isAlive()) {
				const CellTraits& traits = cell->getTraits();
				appendCircle(cells, cell->getPosition(), cell->getRadius(),
					abilityColor(traits));
			}
		}

		const Vec2 orgPos = organism->getPosition();
		const float orientation = organism->getOrientation();
		for (const auto& cell : organism->getCells()) {
			if (!cell->isAlive()) {
				continue;
			}
			// Anchor marker when the cell is visibly deformed from its slot.
			if (showBondOverlay && cell->getDynamicOffset().length() > 0.5f) {
				const Vec2 anchor = orgPos + polarToCartesian(cell->getPolarCoords(), orientation);
				appendCircle(deformedMarkers, anchor, 1.5f, sf::Color(255, 180, 60, 220));
			}
			for (const Bond& bond : cell->getBonds()) {
				if (bond.otherCellId < cell->getCellId()) {
					continue; // draw each pair once
				}
				const Cell* other = nullptr;
				for (const auto& candidate : organism->getCells()) {
					if (candidate && candidate->getCellId() == bond.otherCellId) {
						other = candidate.get();
						break;
					}
				}
				if (!other || !other->isAlive()) {
					continue;
				}
				const Vec2 a = cell->getPosition();
				const Vec2 b = other->getPosition();
				const sf::Color bondColor(120, 200, 255, 180);
				appendBondLine(bonds, a, b, bondColor,
					simulation.getWorld().getWidth(), simulation.getWorld().getHeight());
			}
		}
	}

	window.draw(foods);
	window.draw(organismCenters);
	window.draw(bonds);
	if (showBondOverlay) {
		window.draw(deformedMarkers);
	}
	window.draw(cells);

	updateStats();
	window.display();
}

void Renderer::updateStats() {
	if (!fontLoaded) {
		return;
	}
	const MulticellStats stats = simulation.getStats();
	text.setString("Organisms: " + std::to_string(stats.organismCount) +
		"\nCells: " + std::to_string(stats.totalCellCount) +
		"\nMulticellular: " + std::to_string(stats.multicellularCount) +
		"\nFPS: " + std::to_string(FPS()));
	window.draw(text);
}

float Renderer::FPS() {
	static sf::Clock clock;
	return 1.0f / clock.restart().asSeconds();
}
