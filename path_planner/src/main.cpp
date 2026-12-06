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



int main() {
    const int width = 1600/2;
    const int height = 900/2;
    Canvas canvas("DEMO", {{"vsync", false}, {"size", WindowSize{width, height}}});
    VulkanRenderer renderer{canvas};
    RenderTarget leftCamera(300,300,{});
    RenderTarget rightCamera{300,300,{}};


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
