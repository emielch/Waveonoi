#include "ActKit.h"

namespace wv {

namespace {
JunctionMap junctions WV_BIG;
float grid[CoarseGrid::kMax] WV_BIG;
}  // namespace

JunctionMap& junctionMap() { return junctions; }
float* scratchGrid() { return grid; }

WV_FLASH void JunctionMap::build(const WallMap& m) {
  for (int k = 0; k < kMaxNodes; k++) led[k] = kNone;
  for (int i = 0; i < m.n; i++) {
    ofLed[i] = 0xFF;
    if (m.deg[i] < 3) continue;
    float bd = 1e9f;
    for (int k = 0; k < m.nodeCount && k < 255; k++) {
      float du = m.nodes[k].u - m.u[i], dv = m.nodes[k].v - m.v[i];
      if (du * du + dv * dv < bd) {
        bd = du * du + dv * dv;
        ofLed[i] = (uint8_t)k;
      }
    }
    if (ofLed[i] != 0xFF) led[ofLed[i]] = (uint16_t)i;
  }
  for (int k = 0; k < kMaxEdges; k++) {
    endA[k] = k < m.edgeCount ? ofLed[m.edges[k].a] : 0xFF;
    endB[k] = k < m.edgeCount ? ofLed[m.edges[k].b] : 0xFF;
  }
}

WV_FLASH int nearestJunction(const WallMap& m, float u, float v) {
  int best = -1;
  float bd = 1e9f;
  for (int k = 0; k < m.nodeCount; k++) {
    if (m.nodes[k].degree < 3) continue;
    float du = m.nodes[k].u - u, dv = m.nodes[k].v - v;
    if (du * du + dv * dv < bd) {
      bd = du * du + dv * dv;
      best = k;
    }
  }
  return best;
}

}  // namespace wv
