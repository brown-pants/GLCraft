#include "Math/FixedStep.h"
#include "Math/Noise/PerlinNoise.h"
#include "Math/VoxelRay.h"
#include "World/Chunk.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>

namespace {
void require(bool condition, const char* description)
{
    if (condition) return;
    std::cerr << description << '\n';
    std::exit(1);
}

void voxelRay()
{
    const auto negative = traceVoxel({0.5f, 1.5f, 2.5f}, {-1, 0, 0}, 10, [](auto cell) {
        return cell.x == -2;
    });
    require(negative && negative->cell == glm::ivec3(-2, 1, 2), "negative ray hit");
    require(negative->previous == glm::ivec3(-1, 1, 2), "placement uses the entered face");

    const auto diagonal = traceVoxel({15.5f, 4.5f, 15.5f}, {1, 0, 1}, 10, [](auto cell) {
        return cell == glm::ivec3(16, 4, 16);
    });
    require(diagonal && diagonal->previous == glm::ivec3(16, 4, 15), "diagonal ties keep a face-neighbor");
    require(!traceVoxel({0.5f, 0.5f, 0.5f}, {1, 0, 0}, 10, [](auto cell) { return cell.x == 11; }),
            "ray stops at the interaction range");
    require(!traceVoxel({0, 0, 0}, {0, 0, 0}, 10, [](auto) { return true; }), "zero direction is rejected");
}

void timing()
{
    for (const int fps : {30, 60, 120, 144})
    {
        FixedStep physics(1.0 / 120, 8);
        FixedStep water(1.0 / 10, 2);
        int physicsTicks = 0, waterTicks = 0;
        for (int i = 0; i < fps * 10; ++i)
        {
            physics.advance(1.0 / fps, [&](float) { ++physicsTicks; });
            water.advance(1.0 / fps, [&](float) { ++waterTicks; });
            require(physics.alpha() >= 0 && physics.alpha() < 1, "interpolation factor stays in range");
        }
        require(physicsTicks == 1200 && waterTicks == 100, "tick counts are independent of render FPS");
    }
    FixedStep stalled(1.0 / 120, 8);
    int ticks = 0;
    stalled.advance(2.0, [&](float) { ++ticks; });
    require(ticks == 8, "long frames cap catch-up ticks");
}

void mesh()
{
    require(ChunkCoord::fromBlock(-1, -17) == ChunkCoord{-1, -2}, "negative block positions use floor division");
    auto chunk = std::make_unique<Chunk>(ChunkCoord{-1, 0});
    auto borders = std::make_unique<Chunk::Borders>();
    for (int x = 0; x < CHUNK_X; ++x)
        for (int z = 0; z < CHUNK_Z; ++z) chunk->set(x, 9, z, StoneBlock);
    auto flat = chunk->buildMesh(*borders);
    require(flat.blocks.size() == 6 && flat.textures.size() == flat.blocks.size(), "flat 16 x 16 slab merges to six quads");
    require(flat.minY == 9 && flat.maxY == 10, "bounds match the mesh height");
    for (int z = 0; z < CHUNK_Z; ++z) (*borders)[Chunk::Left][9 * CHUNK_X + z] = StoneBlock;
    require(chunk->buildMesh(*borders).blocks.size() == 5, "an opaque neighbor removes the shared chunk face");

    chunk->set(5, 10, 5, Water);
    chunk->set(6, 10, 5, Water);
    const auto withWater = chunk->buildMesh(*borders);
    require(withWater.water.size() == 1, "adjacent water merges without a visible seam");
    require(std::abs(withWater.water[0][3].y - 10.8f) < 0.001f, "water stays below the top of the voxel");

    PerlinNoise::Init(7);
    auto generated = std::make_unique<Chunk>(ChunkCoord{-1, 0});
    const Chunk::Edits edits = {{Chunk::index(0, 20, 0), Air}, {Chunk::index(15, 245, 0), StoneBlock}};
    generated->generate(edits);
    require(generated->get(0, 20, 0) == Air && generated->get(1, 20, 0) == StoneBlock,
            "saved excavation overrides generated terrain");
    require(generated->get(15, 245, 0) == StoneBlock, "saved placement outside the terrain is applied");
}
}

int main()
{
    voxelRay();
    timing();
    mesh();
    std::cout << "Voxel traversal, fixed steps, chunk mesh and saved edits passed.\n";
}
