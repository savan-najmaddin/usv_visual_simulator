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
#include <Eigen/Sparse>
//todo change many member variables to local variables, so the code is more readable
#include "ThrusterAllocator.hpp"


using namespace Eigen;
using json = nlohmann::json;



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

    Vector3d desiredForce{1,1,1};
    if (argc == 4) {
        desiredForce = {std::stod(argv[1]), std::stod(argv[2]), std::stod(argv[3])};
    }

    ThrusterAllocator thruster(forceVector,pwmVector,rpmVector, batterylevel,initialValues,desiredForce);

    simple_socket::TCPClientContext ctx;
    auto conn = ctx.connect("127.0.0.1", 8080);
    if (!conn) {
        std::cerr << "no visualisation on 127.0.0.1:8080\n";
        return 1;
    }

    const auto period = std::chrono::milliseconds(50);
    auto next = std::chrono::steady_clock::now();

    while (true) {
        thruster.update(desiredForce);

        Vector4d rpm = thruster.getRPM();
        Vector4d angle = thruster.getAngle();

        json j = {
            {"rpm",    std::vector<double>(rpm.data(), rpm.data() + rpm.size())},
            {"angle",  std::vector<double>(angle.data(), angle.data() + angle.size())},
            {"states", std::vector<double>{0, 0, 0}}
        };

        if (!conn->write(j.dump() + "\n")) {
            break;
        }

        next += period;
        std::this_thread::sleep_until(next);
    }

    return 0;
}