//
// Created by amadeus on 11/20/26.
//

#ifndef PATH_PLANNER_USV_HPP
#define PATH_PLANNER_USV_HPP


class USV {
public:
    USV() {
        assembleUSV();
    }

    // Root object to add to the scene. Moving it moves the whole boat.
    std::shared_ptr<Group> &getUSV() {
        return m_root;
    }

    // Place the boat from the simulator state eta = [x, y, psi] (NED: north, east, heading).
    // Scene is Y-up with the bow along +x, so north -> +x, east -> +z,
    // and psi (clockwise seen from above) -> rotation of -psi about +y.
    void setPose(const std::array<double, 3>& eta) {
        m_root->position.x = static_cast<float>(eta[0] * m_worldPerMeter);
        m_root->position.z = static_cast<float>(eta[1] * m_worldPerMeter);
        m_root->rotation.y = static_cast<float>(-eta[2]);
    }

    std::pair<Vector3,Vector3> getLensPosition()const {
        Vector3 leftCameraPosition;
        Vector3 rightCameraPosition;

        m_usv->getObjectByName("leftlense")->getWorldPosition(leftCameraPosition);
        m_usv->getObjectByName("rightlense")->getWorldPosition(rightCameraPosition);
        return { rightCameraPosition,leftCameraPosition};
    }
    auto getCameraCenter() {
        Vector3 cameraCenter;
        m_usv->getObjectByName("centerlense")->getWorldPosition(cameraCenter);

        return cameraCenter;
    }

    float getLenseDistance() const{
        return m_lenseDistance;
    }

    void updatePropulsionSystem(std::array<double, 4> servoAngle, std::array<double, 4> rpm) {
        for (int i = 0; i<4; i++) {
            m_propeller[i]->rotateX(rpm[i]);
            // Allocator angles are positive toward starboard; +z rotation here turns toward port
            m_servo[i]->rotation.z = -servoAngle[i];
        }

    }



    //todo make code for stereo camera and object detection.


private:
    // Scene units per metre: thrusters sit 4.5 units from centre in the scene, 0.49 m on the real boat
    static constexpr double m_worldPerMeter{10.0};
    std::shared_ptr<Group> m_root; // world pose (position + heading)
    std::shared_ptr<Group> m_usv;  // the boat model, with its own fixed orientation and scale
    std::array<std::shared_ptr<Group>, 4> m_servo;
    std::array<std::shared_ptr<Group>, 4> m_propeller;
    std::shared_ptr<Group> m_selene;
    std::shared_ptr<Group> m_camera;
    AssimpLoader m_loader;
    float m_lenseDistance;

    auto initBody() {
        auto userBoat = m_loader.load(PROJECT_SOURCE_DIR"/assets/simp_usv.obj");
        //userBoat->rotateX(-std::numbers::pi / 2);
        return userBoat;
    }

    std::shared_ptr<Group> initCamera(Vector3 center, Vector3 size) {
        float lenseDistance=2.0f;
        auto lens1 = CylinderGeometry::create(0.3, 0.2, 0.2);
        auto lenmat1 = MeshBasicMaterial::create();
        auto lenMesh1 = Mesh::create(lens1);
        lenMesh1->name = "leftlense";

        auto lens2 = CylinderGeometry::create(0.3, 0.2, 0.2);
        auto lenmat2 = MeshBasicMaterial::create();
        auto lenMesh2 = Mesh::create(lens2);
        lenMesh2->name = "rightlense";

        auto square = BoxGeometry::create(5, 1, 0.5);
        auto mat = MeshBasicMaterial::create();
        mat->color = Color::black;
        auto squareMesh = Mesh::create(square, mat);
        auto camera = Group::create();
        camera->add(squareMesh);

        camera->add(lenMesh1);
        lenMesh1->position.x -= lenseDistance;
        lenMesh1->position.y += 0.5;

        camera->add(lenMesh2);
        lenMesh2->position.x += lenseDistance;
        lenMesh2->position.y += 0.5;


        auto cameraCenterMat = MeshBasicMaterial::create();
        cameraCenterMat->color=Color::green;
        auto cameraCenter=Mesh::create((CylinderGeometry::create(0.2,0.2, 0.3)), cameraCenterMat);
        cameraCenter->position.y+=0.5;
        cameraCenter->name="centerlense";
        camera->add(cameraCenter);
        camera->position = center;
        camera->position.x+=size.x/2;
        camera->rotateZ(-std::numbers::pi/2);

        return camera;
    }

    void findLenseDistance(Object3D& leftLense, Object3D& rightLense) {
        Vector3 vec1;
        Vector3 vec2;

        leftLense.getWorldPosition(vec1);
        rightLense.getWorldPosition(vec2);

        m_lenseDistance= vec2.distanceTo(vec1);

    }


    auto initBox(std::shared_ptr<Group> &boat) {
        Box3 box;
        box.setFromObject(*boat, true);
        return box;
    }

    auto initThrusters(const Vector3 &dimensions, const Vector3& center) {
        Vector2 dimCenter = {dimensions.x / 2, dimensions.y / 2};
        const float height = 1;
        const float offsetx = 45;
        const float offsety= 29;
        // Same order as the allocator's m_l. Model frame: +x = bow, +y = port, +z = up
        std::vector<Vector3> thrusterPositions{
            {offsetx + center.x, offsety + center.y, height},   // 0: front port
            {-offsetx + center.x, offsety + center.y, height},  // 1: back port
            {offsetx + center.x, -offsety + center.y, height},  // 2: front starboard
            {-offsetx + center.x, -offsety + center.y, height}  // 3: back starboard
        };

        std::vector<std::shared_ptr<Group> > propulsionSystem;
        for (int i = 0; i < 4; i++) {
            auto servo = m_loader.load(PROJECT_SOURCE_DIR"/assets/thruster.obj");
            m_servo[i] = servo;
            auto propeller = m_loader.load(PROJECT_SOURCE_DIR"/assets/propeller.obj");
            // The propeller is modelled in thruster coordinates, off the origin. Spin a pivot
            // placed at its centre instead, with the propeller shifted back onto the pivot.
            const Vector3 propCenter = Box3().setFromObject(*propeller).getCenter();
            auto pivot = Group::create();
            pivot->position = propCenter;
            propeller->position = propCenter.clone().negate();
            pivot->add(propeller);
            m_propeller[i] = pivot;
            servo->add(pivot);
            auto pos = thrusterPositions[i];
            servo->position=pos;
            propulsionSystem.emplace_back(servo);
            propulsionSystem[i]->name="thruster" +std::to_string(i);
        }
        return propulsionSystem;
    }

    void assembleUSV() {
        m_usv=Group::create();
        auto body = initBody();
        m_usv->add(body);
        auto box = initBox(body);
        auto thruster = initThrusters(box.getSize(), box.getCenter());
        for (auto elem: thruster) {
            m_usv->add(elem);
        }
        auto camera = initCamera(box.getCenter(), box.getSize());
        m_camera = camera;
        m_usv->add(camera);
        m_usv->rotateX(-std::numbers::pi/2);

        m_usv->scale*=0.1;
        m_root = Group::create();
        m_root->add(m_usv);
        findLenseDistance(*m_usv->getObjectByName("leftlense"), *m_usv->getObjectByName("rightlense"));
    }
};

#endif //PATH_PLANNER_USV_HPP
