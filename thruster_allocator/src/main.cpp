#include "Eigen/Dense"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include "OsqpEigen/OsqpEigen.h"
#include <osqp.h>
#include <fstream>
#include <thread>
#include <utility>
#include <vector>
#include <sstream>
#include <Eigen/Sparse>
#include "nlohmann/json.hpp"
#include <simple_socket/TCPSocket.hpp>

//todo change many member variables to local variables, so the code is more readable

using namespace Eigen;
using json = nlohmann::json;

class AllocatorPublisher {
public:
    AllocatorPublisher(const std::string& ip, uint16_t port) {
        m_connection = m_client.connect(ip, port);
        if (!m_connection) {
            throw std::runtime_error("could not connect to " + ip + ":" + std::to_string(port));
        }
    }

    bool publish(const Vector4d& pwm, const Vector4d& angle) {
        json msg;
        msg["pwm"] = std::vector<double>(pwm.data(), pwm.data() + pwm.size());
        msg["angle"] = std::vector<double>(angle.data(), angle.data() + angle.size());
        return m_connection->write(msg.dump() + "\n");
    }

private:
    simple_socket::TCPClientContext m_client;
    std::unique_ptr<simple_socket::SimpleConnection> m_connection;
};


class ThrusterAllocator{
public:
    ThrusterAllocator(const VectorXd& forceVector,const VectorXd& pwmVector, int& batteryLevel,
    Vector<double, 11>& initialConditions, Vector3d desiredForce)
        : m_forceVector(forceVector), m_pwmVector(pwmVector), m_batteryLevel(batteryLevel){


        m_desiredForce = std::move(desiredForce);

        m_forceVector*=9.81; //convert kgf ->Newton
        onBatteryChange();
        m_f0 = initialConditions.segment(0, 4);
        m_alph0 = initialConditions.segment(4,4);
        m_s0 = initialConditions.segment(8,3);

        auto T = updateThrustConf(m_alph0);
        updateLowerBound(T);
        updateUpperBound(T);
        updateHessian();
        updateGradient();
        m_constrainMatrix=updateConstraintMatrix(m_alph0).sparseView();
        initSolver();
    }

    void update(Vector3d desiredForce) {
        m_desiredForce = std::move(desiredForce);
        onBatteryChange();

        updateConstraints();

        m_solver.solveProblem();
        updateVariables();

        solvePWM(m_f0);


        //printStatus();
    }

    void updateConstraints() {
        auto T = updateThrustConf(m_alph0);
        updateLowerBound(T);
        updateUpperBound(T);
        updateGradient();

        m_solver.updateBounds(m_lowerBound, m_upperBound);
        m_solver.updateGradient(m_gradient);
        m_constrainMatrix = updateConstraintMatrix(m_alph0).sparseView();

        m_solver.updateLinearConstraintsMatrix(m_constrainMatrix);

    }

    void updateVariables() {
        m_f0 += m_solver.getSolution().segment<4>(0);
        m_alph0 += m_solver.getSolution().segment<4>(4);
        m_s0=m_solver.getSolution().segment<3>(8);
    }

    const double mapInterval(float v) {
        return m_fMin+(v+1)/(1+1)*(m_fMax-m_fMin);
    }
    const Vector4d getPWM() {
        return m_pwm;
    }
    const Vector4d getAngle() {
        return m_alph0;
    }
private:
    // NB! bytt avstanden fra thrust til cg, men ikke fortegn
    // avstand fra thrust til CG
    OsqpEigen::Solver m_solver;
    // index batterylevel at 201 elements
    int m_batteryLevel;
    const double m_pi{3.141592653589793};
    const float m_dt{0.05}; //placeholder
    const float m_maxAnglularVelocity{1}; //placeholder

    Vector<double, 1206> m_forceVector; //we have 1206 rows
    Vector<double, 1206> m_pwmVector;
    Vector<double, 1206> m_rpmVector;


    double m_p{1};
    double m_q{1e3};
    double m_o{3};

    SparseMatrix<double> m_constrainMatrix;

    Matrix4d m_P = m_p*Matrix4d::Identity(); //thrust weight
    Matrix3d m_Q = m_q*Matrix3d::Identity(); //error weight
    Matrix4d m_O = m_o*Matrix4d::Identity(); //angle weight
    SparseMatrix<double> m_hessian;
    Vector<double,11> m_gradient;

    Vector<double, 11> m_lowerBound{};
    Vector<double, 11> m_upperBound{};

    Vector<double, 4> m_thrusterForce;
    Vector<double, 4> m_thrustAngle;
    Vector<double, 3> m_desiredForce;

    Vector<double, 4> m_f0;
    Vector<double, 4> m_alph0;
    Vector<double, 3> m_s0;
    Vector<double, 4> m_pwm;


    double m_fMin{};
    double m_fMax{};
    const double m_alphMin{-130*m_pi/180};
    const double m_alphMax{130*m_pi/180};
    const double m_alphDMin{-m_maxAnglularVelocity*m_dt};
    const double m_alphDMax{-m_alphDMin};

    float m_singularityScalar{1};
    double m_epsilon{1e-3};

    const float m_lx{0.49};//gjør faktisk målinger
    const float m_ly{0.29};//gjør faktisk målinger
    std::chrono::steady_clock::time_point m_lastPrint{}; //temp
    void printStatus() {
        auto now = std::chrono::steady_clock::now();
        if (now - m_lastPrint < std::chrono::milliseconds(500)) return;
        m_lastPrint = now;

        std::cout << "tau   = [" << m_desiredForce.transpose() << "]\n"
                  << "f     = [" << m_f0.transpose() << "] N\n"
                  << "alpha = [" << (m_alph0 * 180.0 / m_pi).transpose() << "] deg\n"
                  << "s     = [" << m_s0.transpose() << "]\n\n"
                  << "batteryLevel = [" <<m_batteryLevel<<"] V\n"
                  << "fmin & f_max =["<< m_fMin << " "<< m_fMax<<"] N"<<std::endl;
    }


    Matrix<double, 3, 4> updateD(Vector4d alph) {
        Matrix<double, 3, 4> D;

        for (int i = 0; i < 4; i++) {
            alph(i) = std::clamp(alph(i), -m_pi, m_pi);
            D(0, i) = -m_f0(i) * std::sin(alph(i));
            D(1, i) =  m_f0(i) * std::cos(alph(i));
            D(2, i) =  m_f0(i) * (m_l(i,0) * std::cos(alph(i)) + m_l(i,1) * std::sin(alph(i)));
        }
        return D;
    }

    void updateLowerBound(Matrix<double, 3,4> T) {
        m_lowerBound= Vector<double, 11>{
            {m_fMin-m_f0(0,0)},
            {m_fMin-m_f0(1,0)},
            {m_fMin-m_f0(2,0)},
            {m_fMin-m_f0(3,0)},
            {std::max(m_alphMin-m_alph0(0,0), m_alphDMin)},
            {std::max(m_alphMin-m_alph0(1,0), m_alphDMin)},
            {std::max(m_alphMin-m_alph0(2,0), m_alphDMin)},
            {std::max(m_alphMin-m_alph0(3,0), m_alphDMin)},
            {m_desiredForce(0,0)-(T.row(0).dot(m_f0))},
            {m_desiredForce(1,0)-(T.row(1).dot(m_f0))},
            {m_desiredForce(2,0)-(T.row(2).dot(m_f0))}
            }; //updateThrustCoeff needs to be called prior
        };
    void updateUpperBound(Matrix<double, 3,4> T) {
        m_upperBound = Vector<double, 11>{
                {m_fMax-m_f0(0,0)},
                {m_fMax-m_f0(1,0)},
                {m_fMax-m_f0(2,0)},
                {m_fMax-m_f0(3,0)},
                {std::min(m_alphMax-m_alph0(0,0), m_alphDMax)},
                {std::min(m_alphMax-m_alph0(1,0), m_alphDMax)},
                {std::min(m_alphMax-m_alph0(2,0), m_alphDMax)},
                {std::min(m_alphMax-m_alph0(3,0), m_alphDMax)},
                {m_desiredForce(0,0)-(T.row(0).dot(m_f0))},
                {m_desiredForce(1,0)-(T.row(1).dot(m_f0))},
                {m_desiredForce(2,0)-(T.row(2).dot(m_f0))}
        };
    };
    Matrix<double,11,11> updateConstraintMatrix(Vector4d alph) {
        Matrix<double,11,11> M;

        M.block<4,4>(0,0) = Matrix4d::Identity();
        M.block<4,7>(0,4) = Matrix<double,4,7>::Zero();

        M.block<4,4>(4,0) = Matrix4d::Zero();
        M.block<4,4>(4,4) = Matrix4d::Identity();
        M.block<4,3>(4,8) = Matrix<double,4,3>::Zero();

        M.block<3,4>(8,0) = updateThrustConf(alph);
        M.block<3,4>(8,4) = updateD(alph);
        M.block<3,3>(8,8) = Matrix3d::Identity();

        return M;
    }

    void updateHessian() {
        Matrix<double, 11, 11> H = Matrix<double, 11, 11>::Zero();
        H.block<4,4>(0,0) = 2*m_P;
        H.block<4,4>(4,4) = 2*m_O;
        H.block<3,3>(8,8) = 2*m_Q;
        m_hessian = H.sparseView();
    }
    double singularConfiguration(Vector4d alph) {
         return m_singularityScalar/(m_epsilon+(updateThrustConf(alph)*updateThrustConf(alph).transpose()).determinant()); //assuming W is a identity matrix

    }

    void solvePWM(Vector4d f) { //change onBatteryChange() so forcevector only has the relevant indices.
        Vector4d pwm;
        int start =m_batteryLevel*201;
        auto iterator = m_forceVector.segment<201>(start);
        for (int i=0;i<4;i++) {
            Index j;
            (iterator.array()-f(i)).abs().minCoeff(&j);
            m_pwm(i)= m_pwmVector[start+j];
        }

    }

    Vector4d updateSingularity() { //
        Vector4d V;
        const double h{1e-6};
        for (int i =0; i<4; i++) {
            Vector4d e =Vector4d::Unit(i);
            V(i)= (singularConfiguration(m_alph0 + h*e) - singularConfiguration(m_alph0 - h*e)) / (2*h);
        }
        return V;
    }
    void updateGradient() {
        m_gradient.segment<4>(0) =2*m_P*m_f0;
        m_gradient.segment<4>(4)= updateSingularity();
        m_gradient.segment<3>(8)=Vector3d::Zero();
    }

    void onBatteryChange() {
        m_fMin= m_forceVector[m_batteryLevel*201];
        m_fMax = m_forceVector[(m_batteryLevel*201) + 200];
    };



    void initSolver() {
        m_solver.data()->setNumberOfVariables(11);
        m_solver.data()->setNumberOfConstraints(11);
        m_solver.data()->setLowerBound(m_lowerBound);
        m_solver.data()->setUpperBound(m_upperBound);
        m_solver.data()->setHessianMatrix(m_hessian);
        m_solver.data()->setGradient(m_gradient);
        m_solver.data()->setLinearConstraintsMatrix(m_constrainMatrix);
        m_solver.initSolver();
    }



    const Matrix<float, 4,2> m_l{ //left hull front-left hull back... NED convention
        {m_lx,-m_ly}, //l1
        {-m_lx,-m_ly}, //l2
        {m_lx,m_ly}, //l3
        {-m_lx,m_ly} //l4
    };

    Matrix<double, 3, 4> updateThrustConf(Vector4d alp){
        Matrix<double, 3, 4> T;
        Vector3d temp;
        for (int i=0; i<4; i++){
            alp(i) = std::clamp(alp(i), -m_pi, m_pi);
            temp[0] = std::cos(alp(i));
            temp[1] = std::sin(alp(i));
            temp[2] = m_l(i,0)*std::sin(alp(i))-m_l(i,1)*std::cos(alp(i));
            T.col(i) = temp;
        }
        return T;
    };


    //Matrix<float, 4, 4> m_updateCoeffMatrix(){};
};

int main()
{
    std::ifstream file{std::string(PROJECT_SOURCE_DIR) + "/T200_performance_10-20V.csv"};
    std::vector<std::vector<double>> data(7); // one vector per column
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

    int batterylevel = 4; //0:10V-1:12V-2:14V-3:16V-4:18V

    const double deg45=45*3.141592653589793/180;
    Vector<double, 11> initialValues{1,1,1,1,-deg45,deg45,-deg45,deg45,2,2,2}; //thrust-angle-error


    const std::string serverIp{"127.0.0.1"}; //placeholder
    const uint16_t serverPort{8081}; //placeholder

    Vector3d desiredForce{1,1,1}; //placeholder

    ThrusterAllocator thruster(forceVector,pwmVector,batterylevel,initialValues,desiredForce);

    AllocatorPublisher publisher(serverIp, serverPort);

    while (true) {
        thruster.update(desiredForce);
        if (!publisher.publish(thruster.getPWM(), thruster.getAngle())) {
            std::cerr << "connection lost" << std::endl;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    return 0;
}
