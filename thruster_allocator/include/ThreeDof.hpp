#ifndef THRUSTER_ALLOCATOR_THREEDOF_HPP
#define THRUSTER_ALLOCATOR_THREEDOF_HPP
#include <cmath>
#include <Eigen/Eigen>

using namespace Eigen;

// 3 DOF surface vessel model (Fossen): M*nu_dot + C(nu)*nu + D*nu = tau
// eta = [x, y, psi]  position and heading in NED
// nu  = [u, v, r]    body-fixed surge, sway and yaw rate
// tau = [X, Y, N]    body-fixed forces/moment, same layout as ThrusterAllocator's desiredForce
class ThreeDof {
public:
    ThreeDof(double mass, double inertiaZ, double xG,
             const Matrix3d& addedMass, const Matrix3d& damping)
        : m_mass(mass), m_Iz(inertiaZ), m_xG(xG), m_MA(addedMass), m_D(damping) {
        m_MRB << m_mass,          0,             0,
                      0,     m_mass,   m_mass*m_xG,
                      0, m_mass*m_xG,          m_Iz;
        m_M = m_MRB + m_MA;
        m_Minv = m_M.inverse();
    }

    // Default parameters, placeholders until real measurements exist.
    // Damping is high enough to keep the model stable at full thrust (top speed ~2 m/s at 100 N);
    // with lower sway/yaw damping the added-mass (Munk) moment makes it spin at speed.
    ThreeDof() : ThreeDof(30.0, 5.0, 0.0,
                          Vector3d{3.0, 15.0, 2.0}.asDiagonal(),
                          Vector3d{50.0, 100.0, 25.0}.asDiagonal()) {}

    // Advance one time step with forward Euler
    void step(const Vector3d& tau, double dt) {
        Vector3d nuDot = m_Minv * (tau - coriolis(m_nu) * m_nu - m_D * m_nu);
        m_nu += nuDot * dt;
        m_eta += rotation(m_eta(2)) * m_nu * dt;
        m_eta(2) = std::remainder(m_eta(2), 2 * m_pi); // wrap heading to [-pi, pi]
    }

    void setState(const Vector3d& eta, const Vector3d& nu) { m_eta = eta; m_nu = nu; }
    const Vector3d& getEta() const { return m_eta; }
    const Vector3d& getNu() const { return m_nu; }

private:
    const double m_pi{3.141592653589793};

    double m_mass;
    double m_Iz;  // yaw moment of inertia
    double m_xG;  // longitudinal centre of gravity relative to body origin
    Matrix3d m_MA;
    Matrix3d m_D;

    Matrix3d m_MRB;
    Matrix3d m_M;
    Matrix3d m_Minv;

    Vector3d m_eta{Vector3d::Zero()};
    Vector3d m_nu{Vector3d::Zero()};

    // Coriolis-centripetal matrix from the rigid-body mass only (skew-symmetric form).
    // The added-mass part is left out: with only diagonal damping, its Munk moment
    // (M22 - M11)*u*v turns any sideways motion at speed into a spin.
    Matrix3d coriolis(const Vector3d& nu) const {
        const double u = nu(0), v = nu(1), r = nu(2);
        const double c13 = -m_MRB(1,1)*v - 0.5*(m_MRB(1,2) + m_MRB(2,1))*r;
        const double c23 =  m_MRB(0,0)*u;
        Matrix3d C;
        C <<     0,     0,  c13,
                 0,     0,  c23,
              -c13,  -c23,    0;
        return C;
    }

    // R(psi): body velocities -> NED rates
    static Matrix3d rotation(double psi) {
        const double c = std::cos(psi), s = std::sin(psi);
        Matrix3d R;
        R << c, -s, 0,
             s,  c, 0,
             0,  0, 1;
        return R;
    }
};

#endif //THRUSTER_ALLOCATOR_THREEDOF_HPP
