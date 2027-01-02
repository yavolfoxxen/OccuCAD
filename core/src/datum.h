// SPDX-License-Identifier: LGPL-2.1-or-later
// Construction planes, axes and points (the feature "datum"), and construction solids (the field "frame" of a solid).
#pragma once
#include "session.h"
#include <functional>
#include <optional>
namespace vrcad {
using Planes = std::map<int, gp_Ax3>;
inline const char* const kDatum[] = {"plane", "axis", "point"};
struct Datum { gp_Ax3 ax; double size = 0; int solutions = 1; };   // solutions: how many results the selection has. The Z direction is the normal of a plane, or the direction of an axis. size: of the face or the edge that gives it, or 0
std::string datumName(const Document& d, const json& p);
int datumKind(const json& p);   // The index in kDatum
bool isDatum(const Document& d, int id, int kind = -1);
Datum datumPlace(const Document& d, const Feature& f, const std::map<std::string, double>& vars, const Planes& planes, const std::map<int, TopoDS_Shape>& bodies, json& now, const Moves& moves, const std::map<int, std::shared_ptr<const Sketch>>* solved = nullptr);
// The field "from" of the document, from the field "from" of a command. pos: only the features before this position are available.
json datumFrom(const json& c, const json& p, const Document& d, size_t pos, const std::function<TopoDS_Shape(int)>& solid);
void datumCheck(const json& p);
// The guide point or the guide line of a construction object in a sketch: a plane gives the line where it meets the sketch plane. No result if the two planes are parallel. size: as in Datum
std::optional<Geometry> datumGuide(const json& p, const gp_Ax3& a, double size, const gp_Ax3& sketch);
FaceInfo datumFace(const gp_Ax3& a);   // For a pad that stops at a construction plane
// A construction solid helps to make other solids. It is not in the exports, and no feature selects it without the user.
bool isFrame(const Document& d, int body);
json frames(const Document& d);
template<class B> int lastSolid(const Document& d, const B& bodies) { for (auto i = bodies.rbegin(); i != bodies.rend(); ++i) if (!isFrame(d, i->first)) return i->first; return bodies.empty() ? 0 : bodies.rbegin()->first; }
}
