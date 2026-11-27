#pragma once

#include <algorithm>
#include <cmath>
#include <complex>

namespace chord15 {

// Two identical unity-gain Sallen-Key sections: 30k, 18k, 1nF feedback,
// 470pF to ground. Integrate their continuous response between PWM edges.
class HardwareOutput
{
public:
    double render (float sample, double from, double to)
    {
        const double duty = (1.0 + sample) * 0.5;
        double area = 0.0;
        for (int pulse = 0; pulse < 4; ++pulse)
        {
            const double start = pulse * 0.25;
            const double edge = start + duty * 0.25;
            const double end = start + 0.25;
            area += advance (1.0, std::min (to, edge) - std::max (from, start));
            area += advance (-1.0, std::min (to, end) - std::max (from, edge));
        }
        return area;
    }

private:
    using Complex = std::complex<double>;
    static constexpr double omega = 62770.2980962254; // sqrt(3940110323.089)
    static constexpr double radiansPerDeviceTick = omega / (48000000.0 / 4096.0);
    // H(s) = 1 / ((s-p)(s-conj(p)))^2 in units of omega.
    inline static const double damping = 88888.8888888889 / (2.0 * omega);
    inline static const Complex pole { -damping, std::sqrt (1.0 - damping * damping) };
    inline static const Complex delta = pole - std::conj (pole);
    inline static const Complex second = 1.0 / (delta * delta);
    inline static const Complex first = -2.0 * second / delta;

    double advance (double input, double duration)
    {
        if (duration <= 0.0)
            return 0.0;

        const double time = duration * radiansPerDeviceTick;
        const Complex e = std::exp (pole * time);
        const Complex oldZ = z, oldV = v;
        const Complex steadyZ = -input / pole;
        const Complex steadyV = -steadyZ / pole;
        z = steadyZ + e * (oldZ - steadyZ);
        v = steadyV + e * (oldV - steadyV + time * (oldZ - steadyZ));

        // Return the integral for host-sample averaging. This attenuates
        // residual carrier energy before it can fold into the audio band.
        const Complex integralZ = (z - oldZ - input * time) / pole;
        const Complex integralV = (v - oldV - integralZ) / pole;
        return 2.0 * std::real (first * integralZ + second * integralV) / radiansPerDeviceTick;
    }

    Complex z {}, v {};
};

}
