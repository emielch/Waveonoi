// Geometry and topology of the LED wall, built at boot from the exact layout
// in src/wallLayout.h (generated from the layout tool's mesh).
//
// Wall coordinates: u = left -> right, v = bottom -> top, in layout units
// (1 = 7.5 mm, LED pitch ~2.3). The strips form a planar network of Voronoi
// lines: LEDs linked along each straight segment and across the junctions
// where segments meet. "Edges" are the lines between junctions (segments
// joined across bends), "cells" are the faces of the network.
#pragma once
#include "Config.h"
#include "WallTypes.h"

namespace wv {

struct Edge {
  uint16_t a, b;          // end LEDs (junction or dead end)
  uint16_t first, count;  // interior LEDs are edgeLeds[first .. first+count)
  float len;              // length along the strip
  float mu, mv;           // midpoint
};

struct Cell {
  float cu, cv;                   // centroid
  float area;                     // layout units^2
  uint16_t ringFirst, ringCount;  // outline: cellRing[ringFirst .. +ringCount)
  bool border;                    // touches the panel edge
  bool outside;                   // a large open region outside the network (not a real cell)
};

struct Node {
  float u, v;
  uint8_t degree;  // segments meeting here: 1 open end, 2 bend, 3 junction
};

class WallMap {
 public:
  // scratch is only used during build (cell construction).
  void build(const WallData& wall, bool flipU, bool flipV, void* scratch, int scratchBytes);

  int n = 0;
  float u[kMaxLeds], v[kMaxLeds];
  uint16_t strip[kMaxLeds];  // index for the LED driver: channel * ledsPerStrip + index
  float uMax = 0, vMax = 0;  // panel size: u in [0,uMax], v in [0,vMax]

  int nodeCount = 0;
  Node nodes[kMaxNodes];

  // Network
  uint8_t deg[kMaxLeds];
  uint16_t nbr[kMaxLeds][kMaxNbr];
  float nlen[kMaxLeds][kMaxNbr];
  float jglow[kMaxLeds];  // 1 on junctions, fading to 0 a few LEDs away

  // Segments between junctions
  int edgeCount = 0;
  Edge edges[kMaxEdges];
  int16_t edgeOf[kMaxLeds];  // -1 for junctions / unassigned
  float edgePos[kMaxLeds];   // 0..1 along the edge from a to b
  uint16_t edgeLeds[kMaxLeds];

  // Cells: the faces of the network, closed along the panel edge where the
  // network is cut off.
  static constexpr int kMaxRing = 1024;
  int cellCount = 0;
  Cell cells[kMaxCells];
  uint16_t cellRing[kMaxRing];            // outline corners: node ids, nodeCount+k = panel corner k
  uint8_t cellOf[kMaxLeds][2];            // the cells either side of each LED's segment, 0xFF = none
  uint8_t cellHop[kMaxCells][kMaxCells];  // hop distance between cells, 0xFF = unreachable

  int nearest(float pu, float pv) const;
  // Cell containing a point, -1 if none.
  int cellAt(float pu, float pv) const;
  // Position of an outline corner (see cellRing).
  void ringPoint(int k, float& pu, float& pv) const;
  float linkLen(int a, int b) const;
  // Directly linked. Junctions have no LED of their own: the end LEDs of the
  // segments meeting there are all linked to each other (a triangle at a
  // 3-way junction).
  bool linked(int a, int b) const;
  // Dijkstra over the network. dist holds seeds (finite) and >= 1e8 elsewhere.
  void relax(float* dist) const;
  // Distance along the strips from a point; starts at the LEDs closest to it.
  void geodesicFrom(float pu, float pv, float* dist) const;

  // Calls f(i) for LEDs in grid cells overlapping the box (superset of the box).
  template <class F>
  void forEachInBox(float u0, float u1, float v0, float v1, F&& f) const {
    int x0 = gcoord(u0, gw), x1 = gcoord(u1, gw);
    int y0 = gcoord(v0, gh), y1 = gcoord(v1, gh);
    for (int gy = y0; gy <= y1; gy++)
      for (int gx = x0; gx <= x1; gx++) {
        int c = gy * gw + gx;
        for (int k = gridStart[c]; k < gridStart[c + 1]; k++) f((int)gridLeds[k]);
      }
  }
  // Calls f(i, d2) for LEDs within radius r.
  template <class F>
  void forEachNear(float pu, float pv, float r, F&& f) const {
    float r2 = r * r;
    forEachInBox(pu - r, pu + r, pv - r, pv + r, [&](int i) {
      float du = u[i] - pu, dv = v[i] - pv;
      float d2 = du * du + dv * dv;
      if (d2 <= r2) f(i, d2);
    });
  }

 private:
  static constexpr int kMaxGrid = 64 * 48;
  float gsize = 8.f, ginv = 1.f / 8.f;
  int gw = 1, gh = 1;
  uint16_t gridStart[kMaxGrid + 1];
  uint16_t gridLeds[kMaxLeds];

  int gcoord(float x, int lim) const {
    int c = (int)(x * ginv);
    return c < 0 ? 0 : (c >= lim ? lim - 1 : c);
  }
  bool link(int a, int b);
  void buildGrid();
  void buildGraph(const WallData& wall);
  void buildJunctionGlow();
  void buildEdges();
  void buildCells(const WallData& wall, uint8_t* scratch, int scratchBytes);
};

}  // namespace wv
