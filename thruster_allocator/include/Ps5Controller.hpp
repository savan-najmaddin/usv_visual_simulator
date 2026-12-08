#ifndef THRUSTER_ALLOCATOR_PS5CONTROLLER_HPP
#define THRUSTER_ALLOCATOR_PS5CONTROLLER_HPP
#include <SDL3/SDL.h>
#include <Eigen/Eigen>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace Eigen;

// Reads a PS5 (DualSense) controller with SDL3 and turns the sticks into a desired force
// tau = [X, Y, N] in the body frame (NED):
//   left stick up/down     -> surge X (up = forward)
//   left stick left/right  -> sway  Y (right = starboard)
//   right stick left/right -> yaw   N (right = clockwise)
// With no controller connected, read() returns zero.
//
// SDL is initialised in the constructor, so create and use the object on one thread.
class Ps5Controller {
public:
    explicit Ps5Controller(Vector3d maxForce = Vector3d{100.0, 100.0, 30.0}, double deadzone = 0.1)
        : m_maxForce(std::move(maxForce)), m_deadzone(deadzone) {
        // Keep default Ctrl+C / kill behaviour; SDL would otherwise turn them into a quit event
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
        if (!SDL_Init(SDL_INIT_GAMEPAD)) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }
    }

    Ps5Controller(const Ps5Controller&) = delete;
    Ps5Controller& operator=(const Ps5Controller&) = delete;

    ~Ps5Controller() {
        if (m_pad) SDL_CloseGamepad(m_pad);
        SDL_Quit();
    }

    // Handles plug/unplug events and returns the current desired force
    Vector3d read() {
        handleEvents();
        if (!m_pad) return Vector3d::Zero();
        return {
            -readAxis(SDL_GAMEPAD_AXIS_LEFTY) * m_maxForce(0),
             readAxis(SDL_GAMEPAD_AXIS_LEFTX) * m_maxForce(1),
             readAxis(SDL_GAMEPAD_AXIS_RIGHTX) * m_maxForce(2)
        };
    }

    bool connected() const { return m_pad != nullptr; }

private:
    Vector3d m_maxForce;
    double m_deadzone;
    SDL_Gamepad* m_pad{nullptr};

    // Stick axis in [-1, 1], with a deadzone and the remaining range rescaled to [0, 1]
    double readAxis(SDL_GamepadAxis axis) const {
        double v = std::clamp(SDL_GetGamepadAxis(m_pad, axis) / 32767.0, -1.0, 1.0);
        if (std::abs(v) < m_deadzone) return 0.0;
        return std::copysign((std::abs(v) - m_deadzone) / (1.0 - m_deadzone), v);
    }

    // Keeps the first connected gamepad open
    void handleEvents() {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_GAMEPAD_ADDED && !m_pad) {
                m_pad = SDL_OpenGamepad(e.gdevice.which);
                if (m_pad) std::cout << "controller connected: " << SDL_GetGamepadName(m_pad) << std::endl;
            } else if (e.type == SDL_EVENT_GAMEPAD_REMOVED && m_pad &&
                       e.gdevice.which == SDL_GetGamepadID(m_pad)) {
                SDL_CloseGamepad(m_pad);
                m_pad = nullptr;
                std::cout << "controller disconnected, desired force set to zero" << std::endl;
            }
        }
    }
};

#endif //THRUSTER_ALLOCATOR_PS5CONTROLLER_HPP
