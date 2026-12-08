#include "Chunk.h"
#include "../Math/Noise/PerlinNoise.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <functional>

std::size_t ChunkCoord::Hash::operator()(ChunkCoord coord) const noexcept
{
    const auto x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(coord.x));
    const auto z = static_cast<std::uint32_t>(coord.z);
    std::uint64_t bits = (x << 32) | z;
    bits = (bits ^ (bits >> 30)) * 0xbf58476d1ce4e5b9ULL;
    bits = (bits ^ (bits >> 27)) * 0x94d049bb133111ebULL;
    return static_cast<std::size_t>(bits ^ (bits >> 31));
}

ChunkCoord ChunkCoord::fromBlock(int x, int z)
{
    const auto floorDiv = [](int value, int size) {
        return value / size - (value % size < 0 ? 1 : 0);
    };
    return {floorDiv(x, CHUNK_X), floorDiv(z, CHUNK_Z)};
}

Chunk::Chunk(ChunkCoord coord) : coord(coord) {}

void Chunk::generate(const Edits& edits)
{
    const auto position = coord.origin();
    float tree_noise = PerlinNoise::Noise_2d(1, 1, position.x, position.z);
    int tree_x = abs((int)(tree_noise * 100)) % (CHUNK_X - 6) + 3;
    int tree_z = abs((int)(tree_noise * 100)) % (CHUNK_Z - 6) + 3;

    for(int x = 0; x < CHUNK_X; x ++)
    {
        for(int z = 0; z < CHUNK_Z; z ++)
        {
            int max_y =
                PerlinNoise::Noise_2d(0.2, 64, position.x + x, position.z + z) +
                PerlinNoise::Noise_2d(0.8, 32, position.x + x, position.z + z) +
                PerlinNoise::Noise_2d(1.6, 16, position.x + x, position.z + z) + 130;

            float temperature = PerlinNoise::Noise_2d(0.3, 1, position.x + x, position.z + z);

            for(int y = 0; y < CHUNK_Y; y ++)
            {
                /*float noise_3d = PerlinNoise::Noise_3d(1, 1, position.x + x, position.y + y, position.z + z);
                if (noise_3d > y * 0.005 && y > 10) continue;*/

                if (y > max_y)
                {
                    loadBlock(x, y, z, Air);
                }
                else if (y < 60)
                {
                    loadBlock(x, y, z, StoneBlock);
                }
                else if (temperature > 0.3f) // 沙漠
                {
                    loadBlock(x, y, z, SandBlock);
                    // 仙人掌
                    if (y == max_y)
                    {
                        float noise = PerlinNoise::Noise_2d(90, 1, position.x + x, position.z + z);
                        if (noise > 0.8f && y > SEA_HORIZON)
                        {
                            int height = abs((int)(noise * 100)) % 3 + 3;
                            generateCactus(y, x, z, height);
                        }
                    }
                }
                else if (temperature > 0.0f) // 草原
                {
                    if (y == max_y)
                    {
                        loadBlock(x, y, z, y >= SEA_HORIZON ? GrassBlock : ClayBlock);
                        // 树
                        if (tree_noise < 0.3 && x == tree_x && z == tree_z && y > SEA_HORIZON)
                        {
                            int height = abs((int)(tree_noise * 100)) % 5 + 4;
                            generateTree(y, x, z, height);
                        }
                    }
                    else
                    {
                        loadBlock(x, y, z, ClayBlock);
                    }
                }
                else  // 雪地
                {
                    if (y == max_y)
                    {
                        loadBlock(x, y, z, SnowBlock);
                    }
                    else
                    {
                        loadBlock(x, y, z, ClayBlock);
                    }
                }
            }
        }
    }
    for (const auto& [cell, type] : edits)
        blocks[cell] = type;
}

int Chunk::get(int x, int y, int z) const
{
    if (y < 0 || y >= CHUNK_Y || x < 0 || x >= CHUNK_X || z < 0 || z >= CHUNK_Z)
        return -1;
    return blocks[index(x, y, z)].type();
}

void Chunk::set(int x, int y, int z, Block_Type type)
{
    blocks[index(x, y, z)] = type;
}

Chunk::Border Chunk::border(Side side) const
{
    Border result;
    for (int y = 0; y < CHUNK_Y; ++y)
    {
        for (int i = 0; i < CHUNK_X; ++i)
        {
            const int x = side == Left ? 0 : side == Right ? CHUNK_X - 1 : i;
            const int z = side == Back ? 0 : side == Front ? CHUNK_Z - 1 : i;
            result[y * CHUNK_X + i] = blocks[index(x, y, z)];
        }
    }
    return result;
}

void Chunk::loadBlock(int x, int y, int z, Block_Type type)
{
    if (y < 0 || y >= CHUNK_Y)
        return;
    Block& block = blocks[index(x, y, z)];
    if (block.type() == Air)
        block = y == SEA_HORIZON && type == Air ? Water : type;
}

void Chunk::generateTree(int y, int x, int z, int height)
{
    for (int i = 1; i <= height; i++)
    {
        loadBlock(x, y + i, z, LogBlock);
    }
    for (int _y = 0; _y < 2; _y++)
    {
        for (int _x = -2; _x <= 2; _x++)
        {
            for (int _z = -2; _z <= 2; _z++)
            {
                if(_x == 0 && _z == 0)
                {
                    continue;
                }
                loadBlock(x + _x, y + _y + height - 1, z + _z, LeaveBlock);
            }
        }
    }

    for (int _x = -1; _x <= 1; _x++)
    {
        for (int _z = -1; _z <= 1; _z++)
        {
            loadBlock(x + _x, height + y + 1, z + _z, LeaveBlock);
        }
    }
    loadBlock(x, height + y + 2, z, LeaveBlock);
    loadBlock(x - 1, height + y + 2, z, LeaveBlock);
    loadBlock(x + 1, height + y + 2, z, LeaveBlock);
    loadBlock(x, height + y + 2, z - 1, LeaveBlock);
    loadBlock(x, height + y + 2, z + 1, LeaveBlock);
}

void Chunk::generateCactus(int y, int x, int z, int height)
{
    for (int i = 1; i <= height; i++)
    {
        loadBlock(x, y + i, z, CactusBlock);
    }
}

namespace {
struct Face
{
    glm::ivec3 normal;
    int uAxis, vAxis, depthAxis;
    glm::mat4 rotation;
    TextureManager::TexureName (Block::*texture)() const;
};

const std::array<Face, 6> faces = {{
    {{-1, 0, 0}, 2, 1, 0, glm::rotate(glm::mat4(1), glm::radians(90.0f), glm::vec3(0, 1, 0)), &Block::getLeftTexture},
    {{1, 0, 0}, 2, 1, 0, glm::rotate(glm::mat4(1), glm::radians(-90.0f), glm::vec3(0, 1, 0)), &Block::getRightTexture},
    {{0, 0, -1}, 0, 1, 2, glm::mat4(1), &Block::getBackTexture},
    {{0, 0, 1}, 0, 1, 2, glm::rotate(glm::mat4(1), glm::radians(180.0f), glm::vec3(0, 1, 0)), &Block::getFrontTexture},
    {{0, 1, 0}, 0, 2, 1, glm::rotate(glm::mat4(1), glm::radians(90.0f), glm::vec3(1, 0, 0)), &Block::getTopTexture},
    {{0, -1, 0}, 0, 2, 1, glm::rotate(glm::mat4(1), glm::radians(-90.0f), glm::vec3(1, 0, 0)), &Block::getBottomTexture}
}};
constexpr int topFace = 4;
constexpr int waterTile = 255;
}

ChunkMesh Chunk::buildMesh(const Borders& neighbors) const
{
    ChunkMesh mesh;
    const glm::ivec3 size(CHUNK_X, CHUNK_Y, CHUNK_Z);
    const glm::vec3 origin(coord.origin());
    const auto adjacent = [&](glm::ivec3 p) -> Block {
        if (p.y < 0 || p.y >= CHUNK_Y) return Air;
        if (p.x < 0) return neighbors[Left][p.y * CHUNK_X + p.z];
        if (p.x >= CHUNK_X) return neighbors[Right][p.y * CHUNK_X + p.z];
        if (p.z < 0) return neighbors[Back][p.y * CHUNK_X + p.x];
        if (p.z >= CHUNK_Z) return neighbors[Front][p.y * CHUNK_X + p.x];
        return blocks[index(p.x, p.y, p.z)];
    };

    std::array<std::uint8_t, CHUNK_Y * CHUNK_X> mask;
    for (std::size_t faceIndex = 0; faceIndex < faces.size(); ++faceIndex)
    {
        const Face& face = faces[faceIndex];
        const int columns = size[face.uAxis];
        const int rows = size[face.vAxis];
        const auto emit = [&](glm::ivec3 p, int width, int height, int tile, bool inset) {
            glm::vec3 center = origin + glm::vec3(p) + glm::vec3(0.5f);
            center[face.uAxis] += (width - 1) * 0.5f;
            center[face.vAxis] += (height - 1) * 0.5f;
            center += glm::vec3(face.normal) * (tile == waterTile ? 0.3f : inset ? 0.4f : 0.5f);
            const glm::mat4 matrix = glm::scale(glm::translate(glm::mat4(1), center) * face.rotation,
                                               glm::vec3(width, height, 1));
            if (tile == waterTile)
                mesh.water.push_back(matrix);
            else
            {
                mesh.textures.push_back(static_cast<float>(tile - 1));
                mesh.blocks.push_back(matrix);
            }
            mesh.minY = std::min(mesh.minY, p.y);
            mesh.maxY = std::max(mesh.maxY, p.y + (face.vAxis == 1 ? height : 1));
        };

        for (int depth = 0; depth < size[face.depthAxis]; ++depth)
        {
            std::fill_n(mask.begin(), rows * columns, 0);
            glm::ivec3 p(0);
            p[face.depthAxis] = depth;
            for (int row = 0; row < rows; ++row)
            {
                p[face.vAxis] = row;
                for (int col = 0; col < columns; ++col)
                {
                    p[face.uAxis] = col;
                    const Block& block = blocks[index(p.x, p.y, p.z)];
                    const Block_Type type = block.type();
                    if (type == Air) continue;
                    if (type == Water)
                    {
                        if (faceIndex == topFace && adjacent(p + face.normal).type() != Water)
                            mask[row * columns + col] = waterTile;
                        continue;
                    }
                    const Block neighbor = adjacent(p + face.normal);
                    const bool cactus = type == CactusBlock;
                    const bool inset = cactus && face.normal.y == 0;
                    if (!inset && (!neighbor.isTransparent() || (cactus && neighbor.type() == CactusBlock)))
                        continue;
                    const int tile = (block.*face.texture)() + 1;
                    if (cactus || type == LeaveBlock)
                        emit(p, 1, 1, tile, inset);
                    else
                        mask[row * columns + col] = static_cast<std::uint8_t>(tile);
                }
            }

            // Merge rectangles of identical material within one face plane.
            for (int row = 0; row < rows; ++row)
            {
                for (int col = 0; col < columns; ++col)
                {
                    const int tile = mask[row * columns + col];
                    if (!tile) continue;
                    int width = 1;
                    while (col + width < columns && mask[row * columns + col + width] == tile) ++width;
                    int height = 1;
                    while (row + height < rows)
                    {
                        const auto start = mask.begin() + (row + height) * columns + col;
                        if (!std::all_of(start, start + width, [tile](int value) { return value == tile; })) break;
                        ++height;
                    }
                    for (int v = row; v < row + height; ++v)
                        std::fill_n(mask.begin() + v * columns + col, width, 0);
                    p[face.uAxis] = col;
                    p[face.vAxis] = row;
                    emit(p, width, height, tile, false);
                }
            }
        }
    }
    return mesh;
}
