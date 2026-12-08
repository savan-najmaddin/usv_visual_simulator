#include <simple_socket/TCPSocket.hpp>
#include <nlohmann/json.hpp>
#include <chrono>
#include <thread>
#include <string>
#include <cmath>
#include <iostream>
#include "OsqpEigen/OsqpEigen.h"
#include "osqp/osqp.h"
#include <fstream>
#include <utility>
#include <vector>
#include <sstream>
#include <mutex>
#include <stop_token>
#include <Eigen/Sparse>
//todo change many member variables to local variables, so the code is more readable
#include "ThrusterAllocator.hpp"
#include "ThreeDof.hpp"
#include "Ps5Controller.hpp"


using namespace Eigen;
using json = nlohmann::json;

// Data exchanged between the control loop (main thread) and the simulator thread
struct SharedState {
    std::mutex mutex;
    Vector3d tau{Vector3d::Zero()}; // allocator output -> simulator
    Vector3d eta{Vector3d::Zero()}; // simulator -> control loop / visualisation
    Vector3d nu{Vector3d::Zero()};
    Vector3d desiredForce{Vector3d::Zero()}; // controller -> control loop
};

// Polls the PS5 controller at a fixed period and writes the stick force to shared.desiredForce.
// The controller (and SDL) is created inside the thread, so all SDL calls stay on that thread.
std::jthread startController(SharedState& shared, std::chrono::milliseconds period) {
    return std::jthread([&shared, period](std::stop_token stop) {
        Ps5Controller controller;
        if (!controller.connected()) std::cout << "waiting for PS5 controller..." << std::endl;
        auto next = std::chrono::steady_clock::now();

        while (!stop.stop_requested()) {
            const Vector3d force = controller.read();
            {
                std::lock_guard lock(shared.mutex);
                shared.desiredForce = force;
            }
            next += period;
            std::this_thread::sleep_until(next);
        }
    });
}

// Runs the vessel model at a fixed sampling time until a stop is requested.
// The vessel is moved into the thread, so the thread owns it.
std::jthread startSimulator(ThreeDof vessel, SharedState& shared, std::chrono::milliseconds sampleTime) {
    return std::jthread([vessel = std::move(vessel), &shared, sampleTime](std::stop_token stop) mutable {
        const double dt = std::chrono::duration<double>(sampleTime).count();
        auto next = std::chrono::steady_clock::now();

        while (!stop.stop_requested()) {
            Vector3d tau;
            {
                std::lock_guard lock(shared.mutex);
                tau = shared.tau;
            }

            vessel.step(tau, dt);

            {
                std::lock_guard lock(shared.mutex);
                shared.eta = vessel.getEta();
                shared.nu = vessel.getNu();
            }

            next += sampleTime;
            std::this_thread::sleep_until(next);
        }
    });
}


int main(int argc, char * argv[])
{
    std::ifstream file{PROJECT_SOURCE_DIR"/T200_performance_10-20V.csv"};
    std::vector<std::vector<double>> data(7);
    std::string line, cell;

    std::getline(file, line);

    while (std::getline(file, line)) {
        std::stringstream ss{line};
        int col = 0;
        while (std::getline(ss, cell, ',')) {
            data[col].push_back(std::stod(cell));
            col++;
        }
    }
    const Map<VectorXd> pwmVector(data[0].data(), data[0].size());
    const Map<VectorXd> forceVector(data[5].data(), data[5].size());
    const Map<VectorXd> rpmVector(data[1].data(), data[1].size());

    int batterylevel = 4;

    const double deg45=45*3.141592653589793/180;
    Vector<double, 11> initialValues{1,1,1,1,-deg45,deg45,-deg45,deg45,2,2,2};

    // With three arguments the desired force is constant, otherwise it comes from the PS5 controller
    Vector3d desiredForce{Vector3d::Zero()};
    const bool useController = (argc != 4);
    if (!useController) {
        desiredForce = {std::stod(argv[1]), std::stod(argv[2]), std::stod(argv[3])};
    }

    ThrusterAllocator thruster(forceVector,pwmVector,rpmVector, batterylevel,initialValues,desiredForce);
    ThreeDof vessel;

    simple_socket::TCPClientContext ctx;
    auto conn = ctx.connect("127.0.0.1", 8080);
    if (!conn) {
        std::cerr << "no visualisation on 127.0.0.1:8080\n";
        return 1;
    }

    SharedState shared;
    const auto simSampleTime = std::chrono::milliseconds(10); // simulator sampling time
    std::jthread simulator = startSimulator(std::move(vessel), shared, simSampleTime);
    // simulator stops and joins automatically when it goes out of scope

    shared.desiredForce = desiredForce;
    std::jthread controller;
    if (useController) {
        controller = startController(shared, std::chrono::milliseconds(10));
    } else {
        std::cout << "using constant desired force [" << desiredForce.transpose() << "]" << std::endl;
    }

    const auto period = std::chrono::milliseconds(50); // control/allocator period, matches m_dt
    auto next = std::chrono::steady_clock::now();

    while (true) {
        {
            std::lock_guard lock(shared.mutex);
            desiredForce = shared.desiredForce;
        }
        thruster.update(desiredForce);

        Vector4d rpm = thruster.getRPM();
        Vector4d angle = thruster.getAngle();

        Vector3d eta;
        {
            std::lock_guard lock(shared.mutex);
            shared.tau = thruster.getAchievedForce();
            eta = shared.eta;
        }

        json j = {
            {"rpm",    std::vector<double>(rpm.data(), rpm.data() + rpm.size())},
            {"angle",  std::vector<double>(angle.data(), angle.data() + angle.size())},
            {"states", std::vector<double>(eta.data(), eta.data() + eta.size())}
        };

        if (!conn->write(j.dump() + "\n")) {
            break;
        }

        next += period;
        std::this_thread::sleep_until(next);
    }

    return 0;
}