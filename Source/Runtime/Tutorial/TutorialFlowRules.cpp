#include "TutorialFlowRules.h"

#include <algorithm>
#include <cmath>

#include "../Common/VectorMath.h"

namespace Project_TD2_2::TutorialFlowRules {

using namespace VectorMath;

int GoalCount(int step) { return step == kStepWalk || step == kStepFire ? 2 : 1; }

float GoalTarget(const TutorialFlow& flow, int step, int goal) {
    switch (step) {
    case kStepWalk: return goal == 0 ? flow.walkMeters : flow.lookDegrees;
    case kStepDash: return flow.dashMeters;
    case kStepShoot: return static_cast<float>(flow.shotHits);
    case kStepAbsorb: return flow.absorbSmoke;
    case kStepDodge: return static_cast<float>(flow.dodgeCount);
    case kStepSwallow: return static_cast<float>(flow.swallowCount);
    case kStepFire: return goal == 0 ? 1.0f : static_cast<float>(flow.fireShotHits);
    case kStepLock:
    case kStepHeal: return 1.0f;
    default: return 0.0f;
    }
}

float GoalValue(const TutorialFlow& flow, int goal) { return goal == 0 ? flow.goalA : flow.goalB; }

float GoalFraction(const TutorialFlow& flow, int goal) {
    const float target = GoalTarget(flow, flow.step, goal);
    if (!(target > 0.0f))
        return 1.0f;
    return std::clamp(GoalValue(flow, goal) / target, 0.0f, 1.0f);
}

bool StepDone(const TutorialFlow& flow) {
    if (flow.step < 0 || flow.step >= kStepCount)
        return false;
    for (int goal = 0; goal < GoalCount(flow.step); ++goal) {
        if (GoalFraction(flow, goal) < 1.0f)
            return false;
    }
    return true;
}

float WalkedDistance(Vec3 from, Vec3 to, float maxStep) {
    const float distance = std::hypot(to.x - from.x, to.z - from.z);
    return distance > maxStep ? 0.0f : distance;
}

float TurnedDegrees(Vec3 from, Vec3 to) {
    const Vec3 a = Normalize(Vec3{from.x, 0.0f, from.z}, Vec3{});
    const Vec3 b = Normalize(Vec3{to.x, 0.0f, to.z}, Vec3{});
    if (Length(a) < 0.5f || Length(b) < 0.5f)
        return 0.0f;
    const float dot = std::clamp(a.x * b.x + a.z * b.z, -1.0f, 1.0f);
    return std::acos(dot) / kRadiansPerDegree;
}

bool StepUsesSlashes(int step) {
    return step == kStepDodge || step == kStepSwallow || step == kStepFire || step == kStepHeal;
}

} // namespace Project_TD2_2::TutorialFlowRules
