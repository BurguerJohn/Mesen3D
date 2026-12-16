#pragma once
#include "game.h"
#include <m3d/validation.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <unordered_map>
#include <stdexcept>
#include <string>
#include <array>

namespace mq {
struct Vertex {
    V p;
    int8_t normal[4];
    uint8_t color[4], material, joint, wind, flex;
};
struct Place {
    uint32_t mesh, layer;
    M local;
    float radius;
    V tint;
};
static_assert(sizeof(Vertex) == 24 && sizeof(Place) == 72);
struct Joint {
    V x;
    float red;
    V y;
    float green;
    V z;
    float blue;
    V p;
    float kind;
};
struct Shape {
    char key[32];
    uint32_t first, count;
};
struct Bundle {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Place> places;
    std::vector<Shape> shapes;
    std::unordered_map<std::string, int> lookup;
    template <class T> void array(std::ifstream& in, std::vector<T>& items, int count) {
        items.resize(count);
        if (count && !in.read(reinterpret_cast<char*>(items.data()), sizeof(T) * count))
            throw std::runtime_error("Truncated mesh table");
    }
    void load(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        struct Header {
            char tag[8];
            uint32_t shapes, places, vertices, indices;
        } header{};
        if (!in.read(reinterpret_cast<char*>(&header), sizeof(header)) || memcmp(header.tag, "MQSTAGE3", 8) ||
            !header.shapes || header.shapes > 1024 || !header.places || header.places > 80000 ||
            !header.vertices || header.vertices > 4000000 || !header.indices || header.indices > 20000000)
            throw std::runtime_error("Invalid Treetops asset");
        array(in, shapes, header.shapes);
        array(in, places, header.places);
        array(in, vertices, header.vertices);
        array(in, indices, header.indices);
        if (m3d::Environment::development()) {
            if (in.peek() != std::char_traits<char>::eof())
                throw std::runtime_error("Dados excedentes em Treetops");
            for (const auto& vertex : vertices)
                if (!m3d::finiteFloats(&vertex.p, 3) || vertex.joint >= bones)
                    throw std::runtime_error("Coordenada ou junta inválida em Treetops");
            for (const auto& place : places)
                if (!m3d::finiteFloats(&place.local, 16))
                    throw std::runtime_error("Transformação inválida em Treetops");
        }
        for (size_t i = 0; i < shapes.size(); ++i) {
            Shape& shape = shapes[i];
            if (!shape.key[0] || shape.key[31] || !shape.count || shape.first >= header.indices ||
                shape.count > header.indices - shape.first || shape.count % 3)
                throw std::runtime_error("Invalid mesh range");
            if (!lookup.emplace(shape.key, int(i)).second)
                throw std::runtime_error("Nome de malha duplicado em Treetops");
        }
        for (auto& instance : places)
            if (instance.mesh >= header.shapes)
                throw std::runtime_error("Invalid instance");
        for (auto i : indices)
            if (i >= header.vertices)
                throw std::runtime_error("Invalid vertex");
        if (!lookup.count("Mickey"))
            throw std::runtime_error("Missing actor");
    }
};
constexpr size_t jointLimit = 16384;
enum Kind {
    Scenery = 0,
    Player = 1,
    Creature = 2,
    Treasure = 3,
    NearLeaves = 4,
    Mist = 5,
    SpriteFx = 6,
    Inside = 7
};
constexpr V white = {1, 1, 1};
struct SceneAssembler {
    Bundle& bank;
    std::vector<Joint> joints;
    std::vector<uint32_t> refs;
    std::vector<std::vector<uint32_t>> instances;
    std::vector<uint32_t> batches;
    float frameNumber = 0, centerX = 0, centerZ = 0, indoor = 0, dip = 0;
    explicit SceneAssembler(Bundle& bundle) : bank(bundle) {
        instances.resize(bank.shapes.size());
        joints.reserve(4096);
        refs.reserve(4096);
    }
    void start(const Game& game, const PackFrame& frame) {
        joints.clear();
        refs.clear();
        batches.clear();
        for (auto& batch : instances)
            batch.clear();
        frameNumber = float(frame.number % 1000000);
        centerX = game.cameraX + 128.f;
        centerZ = 688.f - game.cameraY - 112.f;
        dip = frame.view == 2 ? .265f : frame.view == 3 ? .076f : .155f;
        indoor = 0;
    }
    void add(int id, const M& local, Kind kind = Scenery, V tint = white, const M* pose = nullptr,
             int jointCount = 1) {
        if (joints.size() + jointCount >= jointLimit)
            return;
        auto& batch = instances[id];
        if (batch.empty())
            batches.push_back(id);
        batch.push_back(uint32_t(joints.size()));
        for (int poseIndex = 0; poseIndex < jointCount; ++poseIndex) {
            M transform = pose ? local * pose[poseIndex] : local;
            joints.push_back(
                {transform.x, tint.x, transform.y, tint.y, transform.z, tint.z, transform.p, float(kind)});
        }
    }
    void add(const char* name, const M& local, Kind kind = Scenery, V tint = white, const M* pose = nullptr,
             int jointCount = 1) {
        auto it = bank.lookup.find(name);
        if (it != bank.lookup.end())
            add(it->second, local, kind, tint, pose, jointCount);
    }
    void set(const Game& game);
    void cast(const Game& game, const PackFrame& frame);
    void assemble(const Game& game, const PackFrame& frame) {
        start(game, frame);
        set(game);
        cast(game, frame);
        for (auto index : batches) {
            auto& batch = instances[index];
            refs.insert(refs.end(), batch.begin(), batch.end());
        }
    }
};
} // namespace mq
