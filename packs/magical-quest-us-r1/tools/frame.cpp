// Resolve the current draw list with the same scene and skeleton code as the
// D3D11 renderer. Blender consumes the matrices, it never needs emulator RAM.
#define _CRT_SECURE_NO_WARNINGS
#include "../src/scene.h"
#include <iostream>

using namespace mq;
int main() {
    try {
        std::ifstream input("input.frames", std::ios::binary);
        PackFrame frame{};
        input.seekg(-std::streamoff(sizeof(frame)), std::ios::end);
        if (!input.read(reinterpret_cast<char*>(&frame), sizeof(frame)) || frame.version != 0x31443343)
            throw std::runtime_error("Invalid PackFrame");
        Game game{};
        memcpy(&game, frame.tiles + 8192, sizeof(game));
        if (game.stamp != signature || game.stage < 1 || game.stage > 4)
            throw std::runtime_error("Invalid stage snapshot");

        Bundle bundle;
        bundle.load(m3d::Environment::root() / "assets/treetops.mq3");
        SceneAssembler scene(bundle);
        scene.assemble(game, frame);
        static_assert(sizeof(Joint) == 64);
        std::ofstream output("scene.bin", std::ios::binary);
        const uint32_t counts[] = {uint32_t(scene.joints.size()), uint32_t(scene.refs.size())};
        const float view[] = {scene.centerX, scene.centerZ, scene.dip, scene.frameNumber};
        output.write(reinterpret_cast<const char*>(counts), sizeof(counts));
        output.write(reinterpret_cast<const char*>(view), sizeof(view));
        output.write(reinterpret_cast<const char*>(scene.joints.data()), sizeof(Joint) * counts[0]);
        for (int index : scene.batches) {
            for (auto joint : scene.instances[index]) {
                const uint32_t pair[] = {uint32_t(index), joint};
                output.write(reinterpret_cast<const char*>(pair), sizeof(pair));
            }
        }
        output.close();
        return output.good() ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
}
