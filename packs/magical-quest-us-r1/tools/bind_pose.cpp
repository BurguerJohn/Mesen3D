// Build the neutral authoring matrices with the game's own joint solver.
// No ROM or savestate needed. Matrices are stored as three affine rows.
#include "../src/encounters.h"
#include "../src/serpent.h"
#include <iostream>
#include <iomanip>

using namespace mq;
class BindPose {
    Bundle bank;
    SceneAssembler scene;
    bool first = true;

    void emit(const char* name) {
        const int index = bank.lookup.at(name);
        const size_t start = scene.instances.at(index).at(0);
        size_t end = scene.joints.size();
        for (const auto& batch : scene.instances)
            for (size_t offset : batch)
                if (offset > start)
                    end = std::min(end, offset);
        std::cout << (first ? "" : ",\n") << "  \"" << name << "\": [\n";
        first = false;
        for (size_t n = start; n < end; ++n) {
            const auto& j = scene.joints[n];
            std::cout << "    [" << j.x.x << ',' << j.y.x << ',' << j.z.x << ',' << j.p.x << ',' << j.x.y
                      << ',' << j.y.y << ',' << j.z.y << ',' << j.p.y << ',' << j.x.z << ',' << j.y.z << ','
                      << j.z.z << ',' << j.p.z << (n + 1 == end ? "]\n" : "],\n");
        }
        std::cout << "  ]";
    }
    static Bundle load(const char* path) {
        Bundle result;
        result.load(path);
        return result;
    }

  public:
    explicit BindPose(const char* path) : bank(load(path)), scene(bank) {}
    void create() {
        std::cout << std::setprecision(9) << "{\n";
        M neutral[bones];
        PoseSolver::solve(neutral, {0, 0, 1, 0, 0});
        scene.add("Mickey", M{}, Player, white, neutral, bones);
        emit("Mickey");
        struct Sample {
            const char* name;
            int actor;
            int pose;
        };
        const Sample samples[] = {{"Guard", 0x3e, 0},     {"Tumblebug", 0x35, 0}, {"Pip", 0x4d, 0},
                                  {"Nightwing", 0x4c, 0}, {"Otter", 0x45, 0},     {"Starfish", 0x37, 1},
                                  {"Springer", 0x37, 12}, {"Magician", 0x40, 0},  {"Bumble", 0x5b, 0},
                                  {"Dozer", 0x55, 5},     {"Serpent", 0x48, 0}};
        for (const auto& sample : samples) {
            Game game{};
            auto& actor = game.actors[1];
            actor.raw[Actor::State] = 1;
            actor.raw[Actor::Type] = uint8_t(sample.actor);
            actor.raw[Actor::PoseId] = uint8_t(sample.pose);
            actor.raw[8] = 8;
            actor.raw[Actor::PositionY] = 688 & 255;
            actor.raw[Actor::PositionY + 1] = 688 >> 8;
            if (sample.actor == 0x48)
                serpent(scene, game);
            else
                resident(scene, actor, 0);
            emit(sample.name);
        }
        std::cout << "\n}\n";
    }
};

int main(int argc, char** argv) {
    if (argc != 2)
        return 1;
    try {
        BindPose(argv[1]).create();
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
