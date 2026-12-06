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
#include <atomic>
#include <mutex>
#include <thread>

using namespace threepp;
//todo make paths relative to the project

using json = nlohmann::json;



class SimulationObject {
public:
    SimulationObject(const std::string &filepath, const Vector3 &initialPosition) {
        m_object = loadObj(filepath);
        m_object->position = initialPosition;
    }
    SimulationObject(const std::shared_ptr<Object3D>& object, const Vector3 &initialPosition) {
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
    return (height/2)/std::tan(math::degToRad(fov)/2);
}



struct States {
    std::array<double, 4> pwm;
    std::array<double, 4> angle;
    std::array<double, 3> states;
};


class AllocatorServer {
public:
    explicit AllocatorServer(uint16_t port) : m_server(port) {
        m_thread = std::thread([this] { run(); });
    }

    ~AllocatorServer() {
        m_running = false;
        m_server.close();
        {
            std::lock_guard lock(m_mutex);
            if (m_connection) m_connection->close();
        }
        m_thread.join();
    }

    std::array<double, 4> getPWM() const {
        std::lock_guard lock(m_mutex);
        return m_pwm;
    }

    std::array<double, 4> getAngle() const {
        std::lock_guard lock(m_mutex);
        return m_angle;
    }

private:
    simple_socket::TCPServer m_server;
    std::unique_ptr<simple_socket::SimpleConnection> m_connection;
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::atomic<bool> m_running{true};
    std::array<double, 4> m_pwm{};
    std::array<double, 4> m_angle{};

    void run() {
        auto connection = m_server.accept();
        if (!connection || !m_running) return;
        auto* conn = connection.get();
        {
            std::lock_guard lock(m_mutex);
            m_connection = std::move(connection);
        }

        std::array<uint8_t, 1024> buffer{};
        std::string pending;
        while (m_running) {
            const int bytesRead = conn->read(buffer);
            if (bytesRead <= 0) break;
            pending.append(reinterpret_cast<const char*>(buffer.data()), bytesRead);

            size_t newline;
            while ((newline = pending.find('\n')) != std::string::npos) {
                const auto msg = json::parse(pending.substr(0, newline), nullptr, false);
                pending.erase(0, newline + 1);
                if (msg.is_discarded()) continue;

                std::lock_guard lock(m_mutex);
                m_pwm = msg["pwm"].get<std::array<double, 4>>();
                m_angle = msg["angle"].get<std::array<double, 4>>();
            }
        }
    }
};



int main() {
    const int width = 1600/2;
    const int height = 900/2;
    Canvas canvas("DEMO", {{"vsync", false}, {"size", WindowSize{width, height}}});
    VulkanRenderer renderer{canvas};
    RenderTarget leftCamera(300,300,{});
    RenderTarget rightCamera{300,300,{}};


    AllocatorServer allocatorServer(8081);
    States states{};

    simple_socket::TCPServer server(8080);
    std::cout << "waiting for dynamics on port 8080..." << std::endl;
    auto conn = server.accept();


    PerspectiveCamera camera(50.f, canvas.aspect(), 0.1f, 2000.f);
    camera.position.set(40.f, 18.f, 60.f);

    OrbitControls controls{camera, canvas};
    controls.update();

    SceneManager sceneManager(canvas, renderer, true);

    USV usv;
    sceneManager.addToScene(usv.getUSV());

    SceneManager hudScene(canvas, renderer, false);
    HUD hud(hudScene);

    auto cubeMat = MeshBasicMaterial::create();
    cubeMat->color=Color::red;
    auto cube = Mesh::create((BoxGeometry::create(2,3,4)),cubeMat);

    SimulationObject object(cube, {30, 2, 0});
    object.scaleObject(2);

    sceneManager.addToScene(object.getObject());
    Vector3 idealPos{0, 0, 0};





    PerspectiveCamera boatCamera(50.f, canvas.aspect(), 0.01, 1000);

    StereoCamera stereo(boatCamera, usv.getLenseDistance());
    std::cout << "lense distance:"<< usv.getLenseDistance();
    stereo.initalizeStereo(renderer, canvas.size());

    auto noe = focalLength(height, boatCamera.fov);
    std::cout << "focal length: " <<noe<<std::endl;

    sceneManager.addToScene(stereo.getCamera());

    sceneManager.addToScene(stereo.getHelpers().first);
    sceneManager.addToScene(stereo.getHelpers().second);


    bool pov = false;

    ImguiFunctionalContext ui(canvas, renderer, [&] {
        ImGui::SliderFloat("x", &idealPos.x, 0, 100);
        ImGui::SliderFloat("y", &idealPos.y, 0, 100);
        ImGui::SliderFloat("z", &idealPos.z, 0, 100);
        ImGui::Checkbox("pov", &pov);
    });

    Vector3 obj1;
    object.getObject()->getWorldPosition(obj1);


    Vector3 obj2=usv.getCameraCenter();

    double distance = obj2.distanceTo(obj1);

    std::cout<<"distance: "<<distance<<std::endl;




    canvas.animate([&] {
        states.pwm = allocatorServer.getPWM();
        states.angle = allocatorServer.getAngle();

        renderer.autoClear = true;
        boatCamera.position = usv.getCameraCenter();

        stereo.update(boatCamera.position);
        renderer.render(*sceneManager.getScene(), camera);

        renderer.autoClear = false;
        renderer.clearDepth();

        renderer.render(*hudScene.getScene(), *hud.getCamera());

        ui.render();
        controls.update();



        
    });
}
