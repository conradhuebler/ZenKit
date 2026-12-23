// Copyright © 2026 GothicKit Contributors.
// SPDX-License-Identifier: MIT
#include <zenkit/Archive.hh>
#include <zenkit/Error.hh>
#include <zenkit/Mesh.hh>
#include <zenkit/Stream.hh>
#include <zenkit/World.hh>

#include <doctest/doctest.h>

#include <cstring>

using namespace zenkit;

static World make_world() {
	World world {};
	Material mat {};
	mat.name = "S:NAVIGATION_NW_MONASTERY_STEPS_20";
	mat.texture = "NW_MONASTERY_STEPS_20.TGA";
	world.world_mesh.materials = {mat, mat, mat};
	world.world_mesh.vertices = {Vec3 {1, 2, 3}, Vec3 {4, 5, 6}, Vec3 {7, 8, 9}};
	world.world_mesh.features.resize(3);
	world.world_bsp_tree.mode = BspTreeType::OUTDOOR;
	world.world_bsp_tree.nodes.push_back(BspNode {});
	world.world_bsp_tree.leaf_node_indices = {0};
	world.world_bsp_tree.light_points = {Vec3 {}};
	world.way_net = std::make_shared<WayNet>();
	return world;
}

static std::vector<std::byte> save_world(World const& world) {
	std::vector<std::byte> data {};
	auto w = Write::to(&data);
	// Like the worlds of mods: other than the binary format it holds no offsets that a changed length breaks
	auto ar = WriteArchive::to(w.get(), ArchiveFormat::ASCII);
	ar->write_object("%", &world, GameVersion::GOTHIC_2);
	ar->write_header();
	return data;
}

/// \return The offset of the size of the first chunk with the type, behind the marker of the mesh.
static size_t size_of_chunk(std::vector<std::byte> const& data, uint16_t type) {
	size_t pos = 0;
	for (;; ++pos) {
		uint16_t t = 0;
		uint32_t bsp = 0;
		REQUIRE(pos + 10 < data.size());
		std::memcpy(&bsp, &data[pos], 4);
		std::memcpy(&t, &data[pos + 8], 2);
		if (bsp == 0x4090000 && t == 0xB000) break;
	}
	pos += 8;
	for (;;) {
		uint16_t t = 0;
		uint32_t size = 0;
		REQUIRE(pos + 6 <= data.size());
		std::memcpy(&t, &data[pos], 2);
		std::memcpy(&size, &data[pos + 2], 4);
		if (t == type) return pos + 2;
		pos += 6 + size;
	}
}

static void check_world(std::vector<std::byte> const& data) {
	World world {};
	auto r = Read::from(&data);
	world.load(r.get(), GameVersion::GOTHIC_2);
	REQUIRE_EQ(world.world_mesh.materials.size(), 3);
	CHECK_EQ(world.world_mesh.materials[2].texture, "NW_MONASTERY_STEPS_20.TGA");
	REQUIRE_EQ(world.world_mesh.vertices.size(), 3);
	CHECK_EQ(world.world_mesh.vertices[2], Vec3 {7, 8, 9});
	CHECK_EQ(world.world_bsp_tree.mode, BspTreeType::OUTDOOR);
}

TEST_SUITE("MeshChunks") {
	TEST_CASE("intact world") {
		check_world(save_world(make_world()));
	}

	TEST_CASE("material chunk declared too short") {
		auto data = save_world(make_world());
		auto const at = size_of_chunk(data, 0xB020);

		// World::save leaves out the alpha test byte that Gothic II writes behind the materials
		uint32_t size = 0;
		std::memcpy(&size, &data[at], 4);
		data.insert(data.begin() + static_cast<std::ptrdiff_t>(at + 4 + size), std::byte {1});

		// 177 bytes are missing in the world of a mod. Some lengths lead back to a chunk by accident, so try others too
		for (uint32_t missing : {177u, 1u, 2u, 3u, 4u, 5u, 6u, 50u, 100u, 200u}) {
			CAPTURE(missing);
			uint32_t const declared = size + 1 - missing;
			std::memcpy(&data[at], &declared, 4);
			check_world(data);
		}
	}

	TEST_CASE("mesh without an end") {
		auto data = save_world(make_world());
		uint32_t const size = 0x7FFFFFFF;
		std::memcpy(&data[size_of_chunk(data, 0xB030)], &size, 4);

		World world {};
		auto r = Read::from(&data);
		CHECK_THROWS_AS(world.load(r.get(), GameVersion::GOTHIC_2), ParserError);
	}
}
