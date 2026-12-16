#pragma once

// Private batch interface. The Studio worker stages only the two selected
// submeshes and this build's compiled shaders. No ROM or game state is loaded.
struct PreviewView {
    uint32_t model, role;
    float yaw, pitch, span;
    V target;
    m3d::JointMatrix pose[Constants::meshJoints];
};
static_assert(sizeof(PreviewView) == 32 + 256 * 48);

extern "C" __declspec(dllexport) int RenderActorPreview(
    const PreviewView* views, size_t bytes, unsigned side, uint32_t* pixels, size_t pixelCount,
    char* message, size_t capacity) {
    if (!views || !pixels || !message || capacity < 2 || side < 128 || side > 1280 ||
        bytes % sizeof(PreviewView) != 0)
        return 0;
    const size_t count = bytes / sizeof(PreviewView);
    const size_t area = size_t(side) * side;
    if (!count || count > 16 || count * area != pixelCount)
        return 0;
    try {
        Graphics graphics(side, side, 2, m3d::debugView(), false);
        // Consistent fair lighting, with no room geometry, dynamic attack,
        // time of day or baked obstruction from an unrelated room.
        Room booth{};
        booth.effects = CT_OUTDOOR;
        booth.sun = {-0.47f, -0.58f, 0.78f};
        Constants scene;
        for (size_t i = 0; i < count; ++i) {
            const auto& view = views[i];
            require(view.model < 2 && (view.role == 0 || view.role == 1 || view.role == 3) &&
                        m3d::finiteFloats(&view.yaw, 6) && m3d::finiteFloats(view.pose, 256 * 12) &&
                        view.span > 0,
                    "Vista de revisão inválida");
            booth.mesh = view.model ? "reference" : "actor";
            scene.begin(booth);
            scene.instances.front().flags = view.role;
            for (unsigned j = 0; j < Constants::meshJoints; ++j)
                scene.joints.at(scene.current, j) = view.pose[j];
            scene.day = 1;
            scene.camera(view.yaw, view.pitch, view.target, view.span);
            scene.lamps[3] = {view.target, 0};
            scene.sun.w = max(86.f, 1.8f * view.span);
            for (auto& contact : scene.contacts)
                contact = {{0, 0, -900}, 0};
            graphics.draw(scene, nullptr, nullptr);
            graphics.previewPixels(pixels + i * area);
        }
        strncpy_s(message, capacity, graphics.adapterName().c_str(), _TRUNCATE);
        return 1;
    } catch (const std::exception& error) {
        strncpy_s(message, capacity, error.what(), _TRUNCATE);
    } catch (...) {
        strncpy_s(message, capacity, "D3D11 preview failed", _TRUNCATE);
    }
    return 0;
}
