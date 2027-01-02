// SPDX-License-Identifier: LGPL-2.1-or-later
// Joints between solids: a hinge, a slide, or the two together. The movement is only for the view. Each solid has one joint or none, so there are no closed chains.
#pragma once
#include <array>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace vrcad {
struct Joint {
    int id = 0, body = 0, to = 0;                 // "body" moves. "to" is the solid that holds it. 0: nothing holds it, and the joint stays in the room.
    bool turns = true, slides = false; gp_Ax1 axis; bool good = true;   // good: the axis exists
    std::optional<std::array<double, 2>> angle, distance;   // The limits in degrees and mm
    int gear = 0; double ratio = 0;               // This joint moves the joint "gear": its value is ratio * the value of this joint. The value is the angle, or the distance of a slide that does not turn.
};
struct JointValue { double angle = 0, distance = 0; };
using JointValues = std::map<int, JointValue>;
std::string wrongJoints(const std::vector<Joint>& j);   // The error, or an empty text
// Changes one joint, and the gears that turn with it. All of them stay in their limits.
void moveJoint(const std::vector<Joint>& all, JointValues& v, int id, std::optional<double> angle, std::optional<double> distance);
std::map<int, gp_Trsf> jointPoses(const std::vector<Joint>& all, const JointValues& v);   // The movement of each solid that is not at its normal position
}
