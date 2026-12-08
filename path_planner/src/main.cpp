#include <thread>
#include "threepp/threepp.hpp"
#include "SceneManager.hpp"
#include "threepp/extras/imgui/ImguiContext.hpp"
#include "threepp/loaders/AssimpLoader.hpp"
#include "threepp/renderers/VulkanRenderer.hpp"
#include "USV.hpp"
#include "HUD.hpp"
#include "threepp/helpers/CameraHelper.hpp"
#include "StereoCamera.hpp"
#include "threepp/renderers/RenderTarget.hpp"
#include "nlohmann/json.hpp"
#include <opencv2/imgproc.hpp>
#include <opencv2/highgui.hpp>
#include <simple_socket/TCPSocket.hpp>
#include "Mailbox.hpp"

using namespace threepp;
//todo make paths relative to the project

using json = nlohmann::json;


class SimulationObject {
public:
    SimulationObject(const std::string &filepath, const Vector3 &initialPosition) {
        m_object = loadObj(filepath);
        m_object->position = initialPosition;
    }

    SimulationObject(const std::shared_ptr<Object3D> &object, const Vector3 &initialPosition) {
        m_object = object;
        m_object->position = initialPosition;
    }

    std::shared_ptr<Object3D> getObject() const {
        return m_object;
    }

    void scaleObject(const int scale) {
        m_object->scale *= scale;
    }

private:
    AssimpLoader m_loader;
    std::shared_ptr<Object3D> m_object;

    std::shared_ptr<Group> loadObj(const std::string &path) {
        return m_loader.load(path);
    }
};


double focalLength(int height, float fov) {
    return (height / 2) / std::tan(math::degToRad(fov) / 2);
}


struct States {
    std::array<double, 4> rpm;
    std::array<double, 4> angle;
    std::array<double, 3> states;
};

int main() {
    const int width = 1600 / 2;
    const int height = 900 / 2;
    Canvas canvas("DEMO", {{"vsync", false}, {"size", WindowSize{width, height}}});
    VulkanRenderer renderer{canvas};
    RenderTarget leftCamera(300, 300, {});
    RenderTarget rightCamera{300, 300, {}};


    simple_socket::TCPServer server(8080); // claim port 8080 and listen
    std::cout << "listening on port 8080..." << std::endl; // endl flushes before we block

    auto conn = server.accept(); // block until a client connects

    PerspectiveCamera camera(50.f, canvas.aspect(), 0.1f, 2000.f);
    // Third-person camera: fixed offset behind and above the boat (scene units)
    const float cameraBehind = 30.f;
    const float cameraAbove = 12.f;

    SceneManager sceneManager(canvas, renderer, true);

    USV usv;
    sceneManager.addToScene(usv.getUSV());

    SceneManager hudScene(canvas, renderer, false);
    HUD hud(hudScene);

    auto cubeMat = MeshBasicMaterial::create();
    cubeMat->color = Color::red;
    auto cube = Mesh::create((BoxGeometry::create(2, 3, 4)), cubeMat);

    SimulationObject object(cube, {30, 2, 0});
    object.scaleObject(2);

    sceneManager.addToScene(object.getObject());
    Vector3 idealPos{0, 0, 0};


    PerspectiveCamera boatCamera(50.f, canvas.aspect(), 0.01, 1000);

    StereoCamera stereo(boatCamera, usv.getLenseDistance());
    std::cout << "lense distance:" << usv.getLenseDistance();
    stereo.initalizeStereo(renderer, canvas.size());

    auto noe = focalLength(height, boatCamera.fov);
    std::cout << "focal length: " << noe << std::endl;

    sceneManager.addToScene(stereo.getCamera());

    sceneManager.addToScene(stereo.getHelpers().first);
    sceneManager.addToScene(stereo.getHelpers().second);


    bool manual = false;
    std::array<float, 4> manualAngle{};
    std::array<float, 4> manualRpm{0, 0, 0, 0};

    double heading = 0.0; // latest boat heading psi [rad]

    ImguiFunctionalContext ui(canvas, renderer, [&] {
        ImGui::Checkbox("manual thrusters", &manual);
        ImGui::SliderFloat4("servo angle [rad]", manualAngle.data(), -2.27f, 2.27f);
        ImGui::SliderFloat4("rpm", manualRpm.data(), -1, 1);
    });

    Vector3 obj1;
    object.getObject()->getWorldPosition(obj1);


    Vector3 obj2 = usv.getCameraCenter();

    double distance = obj2.distanceTo(obj1);

    std::cout << "distance: " << distance << std::endl;


    Mailbox<States> autoStates;
    std::jthread updateState([&conn, &autoStates](std::stop_token stop) {
        std::array<std::uint8_t, 1024> buffer{};
        std::string message; // survives between reads

        while (!stop.stop_requested()) {
            int n = conn->read(buffer);
            if (n <= 0) break; // connection closed

            message.append(buffer.begin(), buffer.begin() + n); // bytes -> text

            std::size_t newline;
            while ((newline = message.find('\n')) != std::string::npos) {
                json parsed = json::parse(message.substr(0, newline)); // text -> JSON
                States states;
                states.rpm = parsed["rpm"]; // JSON -> struct
                states.angle = parsed["angle"];
                states.states = parsed["states"];
                autoStates.set(states);
                message.erase(0, newline + 1); // drop the used message
            }
        }
    });

    canvas.animate([&] {
        if (manual) {
            std::array<double, 4> angle{}, rpm{};
            for (int i = 0; i < 4; i++) {
                angle[i] = manualAngle[i];
                rpm[i] = manualRpm[i];
            }
            usv.updatePropulsionSystem(angle, rpm);
        } else if (auto s = autoStates.latest()) {
            usv.updatePropulsionSystem(s->angle, s->rpm);
            usv.setPose(s->states);
            heading = s->states[2];
        }
        hud.setHeading(heading);

        // Third-person view: behind the bow direction (north = +x, east = +z, see USV::setPose)
        const Vector3& boat = usv.getUSV()->position;
        camera.position.set(boat.x - cameraBehind * std::cos(heading), boat.y + cameraAbove,
                            boat.z - cameraBehind * std::sin(heading));
        camera.lookAt(boat);

        renderer.autoClear = true;
        boatCamera.position = usv.getCameraCenter();

        stereo.update(boatCamera.position, heading);
        renderer.render(*sceneManager.getScene(), camera);

        renderer.autoClear = false;
        renderer.clearDepth();

        renderer.render(*hudScene.getScene(), *hud.getCamera());

        ui.render();
        //todo 60fps
    });
}
