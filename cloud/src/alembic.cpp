// SPDX-License-Identifier: LGPL-2.1-or-later
// Alembic files (.abc): the point clouds of Meshroom before version 2026.
#include "sink.h"
#include <Alembic/AbcCoreOgawa/All.h>
#include <Alembic/AbcGeom/All.h>
namespace occucloud {
namespace {
namespace G = Alembic::AbcGeom;
void walk(const G::IObject& o, const Imath::M44d& parent, Sink& s, Task& t, int depth) {
    if (depth > 64) return;
    t.at(0.5f);
    Imath::M44d m = parent;
    if (G::IXform::matches(o.getHeader())) {
        G::XformSample x;
        G::IXform(o, G::kWrapExisting).getSchema().get(x);
        for (size_t i = 0; i < x.getNumOps(); ++i) if (x[i].getNumChannels() == 0) throw Error("The file is damaged.");   // A type that Alembic does not know
        m = x.getInheritsXforms() ? x.getMatrix() * parent : x.getMatrix();
    } else if (G::IPoints::matches(o.getHeader())) {
        G::IPointsSchema q = G::IPoints(o, G::kWrapExisting).getSchema();
        const G::P3fArraySamplePtr p = q.getValue().getPositions();
        Alembic::Abc::C3fArraySamplePtr c;
        const Alembic::Abc::ICompoundProperty geom = q.getArbGeomParams();
        if (geom) if (const auto* h = geom.getPropertyHeader("color")) {
            if (G::IC3fGeomParam::matches(*h)) c = G::IC3fGeomParam(geom, "color").getExpandedValue().getVals();
        }
        for (size_t i = 0; p && i < p->size(); ++i) {
            Imath::V3d v((*p)[i]);
            m.multVecMatrix(v, v);
            if (!s.add(v.x, v.y, v.z)) continue;
            if (c && c->size() == p->size()) s.color((*c)[i].x * 255.0, (*c)[i].y * 255.0, (*c)[i].z * 255.0); else s.rgb.push_back({});
        }
    }
    for (size_t i = 0; i < o.getNumChildren(); ++i) walk(o.getChild(i), m, s, t, depth + 1);
}
}
void readAlembic(const std::string& path, Sink& s, LoadInfo& info, Task& t) {
    try {
        Alembic::Abc::IArchive a(Alembic::AbcCoreOgawa::ReadArchive(1, false), path);
        walk(a.getTop(), Imath::M44d(), s, t, 0);
    } catch (const Error&) { throw; }
    catch (const std::exception&) { throw Error("The app cannot read this .abc file. Make a .ply file in Meshroom with the node ConvertSfMFormat."); }
    if (s.pos.empty()) throw Error("This file has no points. In Meshroom, use the file densePointCloud.abc of the node Meshing.");
    info.format = "Alembic";
    info.in_file = s.seen;
}
}
