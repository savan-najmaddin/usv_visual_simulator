//
// Created by amadeus on 11/23/26.
//

#ifndef PATH_PLANNER_SPLITVIEW_HPP
#define PATH_PLANNER_SPLITVIEW_HPP

#include <opencv2/imgproc.hpp>

#include "opencv2/imgcodecs.hpp"
#include <chrono>
#include <bits/this_thread_sleep.h>


//todo gjøre prosseserings vinduet mindre.

using namespace std::chrono_literals;
class StereoCamera {
public:
    StereoCamera(PerspectiveCamera& camera, float lenseDistance) {
        m_stereoCamera = Group::create();
        m_leftCamera=PerspectiveCamera::create();
        m_rightCamera=PerspectiveCamera::create();
        camera.rotateY(-std::numbers::pi/2);

        m_leftCamera->copy(camera, false);
        m_leftCamera->aspect/=2;
        m_leftCamera->name = "leftcamera";
        m_leftCamera->position.z -= lenseDistance/2; //todo verify first is left
        m_leftCamera->updateProjectionMatrix();
        m_leftHelper = CameraHelper::create(*m_leftCamera);
        m_leftHelper->visible=false;

        m_rightCamera->copy(camera, false);
        m_rightCamera->aspect/=2;
        m_rightCamera->position.z += lenseDistance/2;
        m_rightCamera->name = "rightcamera";
        m_rightCamera->updateProjectionMatrix();
        m_rightHelper=CameraHelper::create(*m_rightCamera);
        m_rightHelper->visible=false;

        m_stereoCamera->add(m_leftCamera);
        m_stereoCamera->add(m_rightCamera);
    }


    void hideView(VulkanRenderer& renderer) const{
        renderer.hideView(m_leftHandle);
        renderer.hideView(m_rightHandle);
    }

    std::pair<std::shared_ptr<CameraHelper>, std::shared_ptr<CameraHelper>> getHelpers()
    {
        return {m_leftHelper, m_rightHelper};
    }

    auto encodeImage(VulkanRenderer& renderer, uint32_t handle) {
        auto frame = renderer.readViewRGBPixels(handle);
        std::vector<unsigned char> image;
        cv::imencode(".jpg", frame,image, {cv::IMWRITE_JPEG_QUALITY, 80});
        return image;
    }

    auto sendImage() {

    }
    void initalizeStereo(VulkanRenderer&renderer, WindowSize size) {
        initializeViewDisplay(renderer, size);
        m_leftHelper->visible=true;
        m_rightHelper->visible=true;
    }

    // Follow the boat's camera mount. heading is the NED heading psi in radians.
    void update(Vector3& cameraposition, double heading = 0.0) {

        m_stereoCamera->position=cameraposition;
        m_stereoCamera->rotation.y = static_cast<float>(-heading); // same convention as USV::setPose
    }

    void saveImages(VulkanRenderer& renderer) const {

        auto save = [&](uint32_t handle, const std::string& path) {
            int w = 0, h = 0;
            if (!renderer.viewSize(handle, w, h)) return;

            auto pixels = renderer.readViewRGBPixels(handle);
            if (pixels.size() != static_cast<std::size_t>(w) * h * 3) return; // view still warming up

            cv::Mat rgb(h, w, CV_8UC3, pixels.data());
            cv::Mat bgr;
            cv::cvtColor(rgb, bgr, cv::COLOR_RGB2BGR);
            cv::imwrite(path, bgr);
        };
        std::this_thread::sleep_for(3s);
        save(m_leftHandle,  "left.png");
        save(m_rightHandle, "right.png");
    }
    auto getCamera() const {
        return m_stereoCamera;
    }

    std::pair<uint32_t, uint32_t> getHandles() const {
        return {m_leftHandle, m_rightHandle};
    }


private:
    std::shared_ptr<Group> m_stereoCamera;
    std::shared_ptr<PerspectiveCamera> m_leftCamera;
    std::shared_ptr<PerspectiveCamera> m_rightCamera;

    std::shared_ptr<CameraHelper> m_leftHelper;
    std::shared_ptr<CameraHelper> m_rightHelper;

    WindowSize m_screenSize;
    std::array<int,3> m_redLower{0,100,100};
    std::array<int,3> m_redUpper{10,255,255};


    uint32_t m_leftHandle=0;
    uint32_t m_rightHandle=0;

    void initializeViewDisplay(VulkanRenderer& renderer, WindowSize size) {
        m_leftHandle=renderer.addView(*m_leftCamera, size.width()/2,size.height() );
        m_rightHandle=renderer.addView(*m_rightCamera, size.width()/2, size.height());
    }

    cv::Mat makeMask(const cv::Mat& bgr) {
        cv::Mat hsv;
        cv::cvtColor(bgr, hsv, cv::COLOR_BGR2HSV);

        cv::Mat mask;
        cv::inRange(hsv, m_redLower, m_redUpper, mask);
        return mask;
    }




};
#endif //PATH_PLANNER_SPLITVIEW_HPP
