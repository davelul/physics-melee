#include "anatomy/body.h"
std::shared_ptr<const CpuMesh> buildArmor(const BodyDef&, PartId, uint16_t) { return nullptr; }
std::shared_ptr<const CpuMesh> applyDents(const CpuMesh& base, const std::vector<Dent>&) { return std::make_shared<CpuMesh>(base); }
