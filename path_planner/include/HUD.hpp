//
// Created by amadeus on 11/21/26.
//

#ifndef PATH_PLANNER_HUD_HPP
#define PATH_PLANNER_HUD_HPP

//todo legg til en funksjon som transformerer HUD ved resizing

class HUD {
public:
    HUD(SceneManager hudScene) {
        m_hud = Group::create();
        std::shared_ptr<Sprite> map = makeSprite(PROJECT_SOURCE_DIR"/assets/png/map.png");
        map->name="map";
        map->scale.set(300, 300, 1);       // size in pixels
        map->position.set(170, 170, 0);    // centre of the sprite, in pixels from bottom-left
        auto compass = makeSprite(PROJECT_SOURCE_DIR"/assets/png/compass.png", &m_compassMaterial);
        compass->scale.set(300,300,1);
        compass->position.set(170,170,0);

        // Fixed arrow in the middle of the compass: the boat, bow pointing up
        auto boatMarker = makeSprite(PROJECT_SOURCE_DIR"/assets/png/boat_marker.png");
        boatMarker->scale.set(90, 90, 1);
        boatMarker->position.set(170, 170, 0);

        map->renderOrder=0;
        compass->renderOrder=1;
        boatMarker->renderOrder=2;

        m_hud->add(map);
        m_hud->add(compass);
        m_hud->add(boatMarker);



        hudScene.addToScene(m_hud);


        m_camera = OrthographicCamera::create(0, 1600, 900, 0,-10, 10);


    }

    // Heading-up compass: the boat arrow always points up, and the rose turns so N
    // shows where north is. psi is the NED heading in radians (clockwise from north),
    // so the rose turns the other way (counter-clockwise) by the same angle.
    void setHeading(double psi) {
        m_compassMaterial->rotation = static_cast<float>(psi);
    }

    void scaleSprite(Vector3& size) {
        m_hud->getObjectByName("map")->scale=size;
    }

    auto getHUD() const {
        return m_hud;
    }

    auto getCamera()const {
        return m_camera;
    }

private:
    std::shared_ptr<OrthographicCamera> m_camera;
    std::shared_ptr<Group> m_hud;
    std::shared_ptr<SpriteMaterial> m_compassMaterial;

    TextureLoader m_loader;

    std::shared_ptr<Sprite> makeSprite(const std::string path, std::shared_ptr<SpriteMaterial>* materialOut = nullptr) {
        auto texture = m_loader.load(path);
        auto material = SpriteMaterial::create(SpriteMaterial::Params{}.map(texture));
        if (materialOut) *materialOut = material;
        auto sprite = Sprite::create(material);
        return sprite;
    }
};


#endif //PATH_PLANNER_HUD_HPP
