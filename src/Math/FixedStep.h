#ifndef FIXED_STEP_H
#define FIXED_STEP_H

#include <algorithm>
#include <cmath>

class FixedStep
{
public:
    FixedStep(double seconds, int limit) : step(seconds), maxTicks(limit) {}

    template<class Tick>
    void advance(double seconds, Tick tick)
    {
        accumulator += std::clamp(seconds, 0.0, step * maxTicks);
        for (int i = 0; i < maxTicks && accumulator + 1e-9 >= step; ++i)
        {
            tick(static_cast<float>(step));
            accumulator -= step;
        }
        accumulator = std::max(0.0, accumulator);
    }

    float alpha() const { return static_cast<float>(accumulator / step); }

private:
    double step, accumulator = 0;
    int maxTicks;
};
#endif
