// Limit stencils at each control vertex of a Catmull-Clark mesh: position and
// the two derivatives, as CSR over the control points (OpenSubdiv).
#include <opensubdiv/far/topologyDescriptor.h>
#include <opensubdiv/far/topologyRefinerFactory.h>
#include <opensubdiv/far/patchTableFactory.h>
#include <opensubdiv/far/stencilTableFactory.h>
#include <opensubdiv/far/ptexIndices.h>
#include <cstdio>
#include <fstream>
#include <memory>
#include <vector>
using namespace OpenSubdiv;
int main(int argc, char **argv) {
    if (argc != 3) return 2;
    std::ifstream in(argv[1]);
    int nv, nf; in >> nv >> nf;
    std::vector<int> counts(nf); int corners = 0;
    for (auto &c : counts) { in >> c; corners += c; }
    std::vector<int> idx(corners); for (auto &i : idx) in >> i;
    if (!in) return 2;
    Far::TopologyDescriptor desc;
    desc.numVertices = nv; desc.numFaces = nf;
    desc.numVertsPerFace = counts.data(); desc.vertIndicesPerFace = idx.data();
    Sdc::Options o; o.SetVtxBoundaryInterpolation(Sdc::Options::VTX_BOUNDARY_EDGE_AND_CORNER);
    using F = Far::TopologyRefinerFactory<Far::TopologyDescriptor>;
    std::unique_ptr<Far::TopologyRefiner> refiner(F::Create(desc, F::Options(Sdc::SCHEME_CATMARK, o)));
    if (!refiner) return 3;
    Far::PtexIndices ptex(*refiner);
    const auto &base = refiner->GetLevel(0);
    // One location per vertex, at its corner of its first incident face.
    std::vector<int> faceOf(nv, -1), cornerOf(nv, 0);
    for (int f = 0; f < nf; ++f) {
        auto fv = base.GetFaceVertices(f);
        for (int c = 0; c < fv.size(); ++c) if (faceOf[fv[c]] < 0) { faceOf[fv[c]] = f; cornerOf[fv[c]] = c; }
    }
    refiner->RefineAdaptive(Far::TopologyRefiner::AdaptiveOptions(3));
    Far::PatchTableFactory::Options po; po.endCapType = Far::PatchTableFactory::Options::ENDCAP_GREGORY_BASIS;
    std::unique_ptr<Far::PatchTable const> patches(Far::PatchTableFactory::Create(*refiner, po));
    std::vector<float> s(nv), t(nv);
    std::vector<Far::LimitStencilTableFactory::LocationArray> locs;
    static const float cs[4] = {0, 1, 1, 0}, ct[4] = {0, 0, 1, 1};
    for (int v = 0; v < nv; ++v) {
        if (faceOf[v] < 0) return 4;
        Far::LimitStencilTableFactory::LocationArray a;
        a.ptexIdx = ptex.GetFaceId(faceOf[v]); a.numLocations = 1;
        s[v] = cs[cornerOf[v]]; t[v] = ct[cornerOf[v]];
        a.s = &s[v]; a.t = &t[v];
        locs.push_back(a);
    }
    std::unique_ptr<Far::LimitStencilTable const> table(
        Far::LimitStencilTableFactory::Create(*refiner, locs, nullptr, patches.get()));
    if (!table || table->GetNumStencils() != nv) return 5;
    std::vector<uint32_t> offsets{0}, indices; std::vector<float> weights;
    auto &sizes = table->GetSizes(); auto &off = table->GetOffsets();
    auto &ci = table->GetControlIndices();
    const std::vector<float> *groups[3] = {&table->GetWeights(), &table->GetDuWeights(), &table->GetDvWeights()};
    for (int v = 0; v < nv; ++v)
        for (auto *g : groups) {
            for (int k = 0; k < sizes[v]; ++k) {
                float w = (*g)[off[v] + k];
                if (std::abs(w) < 1e-7f) continue;
                indices.push_back(ci[off[v] + k]); weights.push_back(w);
            }
            offsets.push_back(indices.size());
        }
    std::ofstream out(argv[2], std::ios::binary);
    uint32_t n[3] = {uint32_t(offsets.size()), uint32_t(indices.size()), uint32_t(weights.size())};
    out.write((char*)n, sizeof n);
    out.write((char*)offsets.data(), offsets.size()*4);
    out.write((char*)indices.data(), indices.size()*4);
    out.write((char*)weights.data(), weights.size()*4);
    std::printf("%d vertices, %zu stencil entries\n", nv, indices.size());
    return out ? 0 : 6;
}
