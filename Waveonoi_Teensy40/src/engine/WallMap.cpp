#include "WallMap.h"

#include <math.h>
#include <string.h>

namespace wv {

static constexpr float kInf = 1e9f;

// ---------------------------------------------------------------- build

void WallMap::build(const WallData& wall, bool flipU, bool flipV, void* scratch, int scratchBytes) {
  n = wall.ledCount < kMaxLeds ? wall.ledCount : kMaxLeds;
  uMax = wall.width;
  vMax = wall.height;
  for (int i = 0; i < n; i++) {
    const WallLed& l = wall.leds[i];
    u[i] = flipU ? uMax - l.y : l.y;
    v[i] = flipV ? vMax - l.x : l.x;
    strip[i] = (uint16_t)(l.channel * wall.ledsPerStrip + l.index);
  }
  nodeCount = wall.nodeCount < kMaxNodes ? wall.nodeCount : kMaxNodes;
  for (int k = 0; k < nodeCount; k++) {
    nodes[k].u = flipU ? uMax - wall.nodes[k].y : wall.nodes[k].y;
    nodes[k].v = flipV ? vMax - wall.nodes[k].x : wall.nodes[k].x;
    nodes[k].degree = 0;
  }
  buildGrid();
  buildGraph(wall);
  buildJunctionGlow();
  buildEdges();
  buildCells(wall, (uint8_t*)scratch, scratchBytes);
}

void WallMap::buildGrid() {
  gsize = 8.f;
  while (uMax / gsize >= 63.f || vMax / gsize >= 47.f) gsize += 1.f;
  ginv = 1.f / gsize;
  gw = (int)(uMax * ginv) + 1;
  gh = (int)(vMax * ginv) + 1;
  int cells = gw * gh;
  memset(gridStart, 0, sizeof(gridStart));
  for (int i = 0; i < n; i++) gridStart[gcoord(v[i], gh) * gw + gcoord(u[i], gw) + 1]++;
  for (int c = 0; c < cells; c++) gridStart[c + 1] += gridStart[c];
  uint16_t fill[kMaxGrid];
  memcpy(fill, gridStart, sizeof(uint16_t) * cells);
  for (int i = 0; i < n; i++) gridLeds[fill[gcoord(v[i], gh) * gw + gcoord(u[i], gw)]++] = (uint16_t)i;
}

bool WallMap::linked(int a, int b) const {
  for (int k = 0; k < deg[a]; k++)
    if (nbr[a][k] == b) return true;
  return false;
}

bool WallMap::link(int a, int b) {
  if (a == b || linked(a, b) || deg[a] >= kMaxNbr || deg[b] >= kMaxNbr) return false;
  float du = u[a] - u[b], dv = v[a] - v[b];
  float d = sqrtf(du * du + dv * dv);
  if (d < 0.5f) d = 0.5f;
  nbr[a][deg[a]] = (uint16_t)b;
  nlen[a][deg[a]++] = d;
  nbr[b][deg[b]] = (uint16_t)a;
  nlen[b][deg[b]++] = d;
  return true;
}

float WallMap::linkLen(int a, int b) const {
  for (int k = 0; k < deg[a]; k++)
    if (nbr[a][k] == b) return nlen[a][k];
  float du = u[a] - u[b], dv = v[a] - v[b];
  return sqrtf(du * du + dv * dv);
}

// LEDs are linked along each segment, and the end LEDs of all segments that
// meet at a node are linked to each other.
static uint16_t ends[kMaxNodes][kMaxNbr];  // end LEDs of the segments at each node

void WallMap::buildGraph(const WallData& wall) {
  memset(deg, 0, sizeof(deg));
  for (int s = 0; s < wall.segCount; s++) {
    const WallSeg& g = wall.segs[s];
    if (g.count == 0 || g.first + g.count > n) continue;
    for (int k = 1; k < g.count; k++) link(g.first + k - 1, g.first + k);
    const uint16_t endLed[2] = {g.first, (uint16_t)(g.first + g.count - 1)};
    const uint16_t endNode[2] = {g.a, g.b};
    for (int e = 0; e < 2; e++) {
      int nd = endNode[e];
      if (nd >= nodeCount) continue;
      if (nodes[nd].degree < kMaxNbr) ends[nd][nodes[nd].degree] = endLed[e];
      nodes[nd].degree++;
    }
  }
  for (int nd = 0; nd < nodeCount; nd++) {
    int m = nodes[nd].degree < kMaxNbr ? nodes[nd].degree : kMaxNbr;
    for (int p = 0; p < m; p++)
      for (int q = p + 1; q < m; q++) link(ends[nd][p], ends[nd][q]);
  }
}

void WallMap::buildJunctionGlow() {
  for (int i = 0; i < n; i++) jglow[i] = deg[i] >= 3 ? 0.f : kInf;
  relax(jglow);
  for (int i = 0; i < n; i++) {
    float t = 1.f - jglow[i] / 7.f;
    jglow[i] = t > 0.f ? t * t : 0.f;
  }
}

void WallMap::buildEdges() {
  edgeCount = 0;
  int used = 0;
  for (int i = 0; i < n; i++) {
    edgeOf[i] = -1;
    edgePos[i] = 0.f;
  }
  for (int a = 0; a < n; a++) {
    if (deg[a] == 2) continue;
    for (int k = 0; k < deg[a] && edgeCount < kMaxEdges; k++) {
      int c = nbr[a][k];
      if (deg[c] != 2 || edgeOf[c] >= 0) continue;
      Edge& e = edges[edgeCount];
      e.a = (uint16_t)a;
      e.first = (uint16_t)used;
      int cnt = 0;
      float len = nlen[a][k];
      int prev = a, cur = c;
      while (deg[cur] == 2 && edgeOf[cur] < 0) {
        edgeOf[cur] = (int16_t)edgeCount;
        edgePos[cur] = len;
        edgeLeds[used++] = (uint16_t)cur;
        cnt++;
        int next = nbr[cur][0] == prev ? nbr[cur][1] : nbr[cur][0];
        len += linkLen(cur, next);
        prev = cur;
        cur = next;
      }
      e.b = (uint16_t)cur;
      e.count = (uint16_t)cnt;
      e.len = len;
      for (int q = 0; q < cnt; q++) edgePos[edgeLeds[e.first + q]] /= len;
      int mid = edgeLeds[e.first + cnt / 2];
      e.mu = u[mid];
      e.mv = v[mid];
      edgeCount++;
    }
  }
}

// Cells are the faces of the planar network of segments (straight lines
// between nodes). Where the network is cut off at the panel edge, its open
// ends are chained along the edge, with the panel corners, to close the
// border cells. Walking around each face (at every node, turn onto the next
// line clockwise) visits every cell once and tells each segment, and so each
// of its LEDs, which cell lies on either side.
void WallMap::buildCells(const WallData& wall, uint8_t* scratch, int scratchBytes) {
  cellCount = 0;
  memset(cellOf, 0xFF, sizeof(cellOf));
  memset(cellHop, 0xFF, sizeof(cellHop));

  // Build-time arrays live in the scratch memory.
  uint8_t* sp = (uint8_t*)(((uintptr_t)scratch + 7) & ~(uintptr_t)7);
  uint8_t* const spEnd = scratch + scratchBytes;
  bool roomy = true;
  auto take = [&](int bytes) -> void* {
    uint8_t* p = sp;
    sp += (bytes + 7) & ~7;
    roomy &= sp <= spEnd;
    return roomy ? p : nullptr;
  };
  const int V = nodeCount + 4;  // nodes, then the panel corners
  const int maxE = wall.segCount + V;
  uint16_t* eA = (uint16_t*)take(maxE * 2);
  uint16_t* eB = (uint16_t*)take(maxE * 2);
  int16_t* eSeg = (int16_t*)take(maxE * 2);  // -1: along the panel edge
  uint16_t* pv = (uint16_t*)take(V * 2);     // vertices on the panel edge ...
  float* pt = (float*)take(V * 4);           // ... and their position around it
  if (!roomy) return;

  int E = 0;
  for (int s = 0; s < wall.segCount; s++) {
    const WallSeg& g = wall.segs[s];
    if (g.count == 0 || g.first + g.count > n || g.a >= nodeCount || g.b >= nodeCount || g.a == g.b) continue;
    eA[E] = g.a;
    eB[E] = g.b;
    eSeg[E++] = (int16_t)s;
  }

  // Close the network along the panel edge: the open ends the layout cut off
  // there, and the corners, in order around the panel (counter-clockwise
  // from (0, 0)). Junctions close to the edge stay off it.
  const float kOnEdge = 1.f;
  int np = 0;
  for (int k = 0; k < V; k++) {
    if (k < nodeCount && nodes[k].degree != 1) continue;
    float pu, pw;
    ringPoint(k, pu, pw);
    const float d[4] = {pw, uMax - pu, vMax - pw, pu};
    int side = 0;
    for (int q = 1; q < 4; q++)
      if (d[q] < d[side]) side = q;
    if (d[side] > kOnEdge) continue;
    if (k >= nodeCount) {  // a corner, unless a node already sits there
      bool taken = false;
      for (int q = 0; q < np && !taken; q++) {
        float qu, qv;
        ringPoint(pv[q], qu, qv);
        taken = fabsf(qu - pu) <= kOnEdge && fabsf(qv - pw) <= kOnEdge;
      }
      if (taken) continue;
    }
    const float t[4] = {pu, uMax + pw, uMax + vMax + (uMax - pu), 2.f * uMax + vMax + (vMax - pw)};
    int at = np++;
    for (; at > 0 && pt[at - 1] > t[side]; at--) {
      pv[at] = pv[at - 1];
      pt[at] = pt[at - 1];
    }
    pv[at] = (uint16_t)k;
    pt[at] = t[side];
  }
  for (int q = 0; q < np && np >= 3; q++) {
    int a = pv[q], b = pv[(q + 1) % np];
    bool dup = false;  // a segment may already run along the edge
    for (int e = 0; e < E && !dup; e++) dup = (eA[e] == a && eB[e] == b) || (eA[e] == b && eB[e] == a);
    if (dup) continue;
    eA[E] = (uint16_t)a;
    eB[E] = (uint16_t)b;
    eSeg[E++] = -1;
  }

  // Half-edges: 2e runs eA -> eB, 2e+1 back. Outgoing ones sorted by angle
  // around each vertex.
  const int H = 2 * E;
  auto org = [&](int h) { return (int)((h & 1) ? eB[h >> 1] : eA[h >> 1]); };
  uint16_t* outStart = (uint16_t*)take((V + 1) * 2);
  uint16_t* outList = (uint16_t*)take(H * 2);
  uint16_t* slot = (uint16_t*)take(H * 2);  // where each half-edge sits in outList
  float* ang = (float*)take(H * 4);
  int16_t* face = (int16_t*)take(H * 2);  // cell on the left, -1 none, -2 not walked yet
  uint8_t* adj = (uint8_t*)take(kMaxCells * kMaxCells);
  if (!roomy) return;
  memset(outStart, 0, (V + 1) * 2);
  for (int h = 0; h < H; h++) {
    float u0, v0, u1, v1;
    ringPoint(org(h), u0, v0);
    ringPoint(org(h ^ 1), u1, v1);
    ang[h] = atan2f(v1 - v0, u1 - u0);
    outStart[org(h) + 1]++;
  }
  for (int k = 0; k < V; k++) outStart[k + 1] += outStart[k];
  {
    uint16_t* fill = (uint16_t*)take(V * 2);
    if (!roomy) return;
    for (int k = 0; k < V; k++) fill[k] = outStart[k];
    for (int h = 0; h < H; h++) {  // insertion sort into each vertex's run
      int k = org(h), s = outStart[k], at = fill[k]++;
      for (; at > s && ang[outList[at - 1]] > ang[h]; at--) outList[at] = outList[at - 1];
      outList[at] = (uint16_t)h;
    }
    for (int q = 0; q < H; q++) slot[outList[q]] = (uint16_t)q;
  }
  // Arriving at a vertex along h, the boundary of the face on h's left goes on
  // along the next line clockwise from the way back.
  auto next = [&](int h) {
    int back = h ^ 1, k = org(back), q = slot[back];
    return (int)outList[q == outStart[k] ? outStart[k + 1] - 1 : q - 1];
  };

  for (int h = 0; h < H; h++) face[h] = -2;
  int ringUsed = 0;
  for (int h0 = 0; h0 < H; h0++) {
    if (face[h0] != -2) continue;
    float a2 = 0.f, mu = 0.f, mv = 0.f;
    bool border = false;
    int len = 0, h = h0;
    do {
      float u0, v0, u1, v1;
      ringPoint(org(h), u0, v0);
      ringPoint(org(h ^ 1), u1, v1);
      float cr = u0 * v1 - u1 * v0;
      a2 += cr;
      mu += (u0 + u1) * cr;
      mv += (v0 + v1) * cr;
      border |= eSeg[h >> 1] < 0;
      face[h] = -1;
      len++;
      h = next(h);
    } while (h != h0 && len <= H);
    // Cells wind counter-clockwise; the outline of the whole network winds
    // the other way and is not a cell.
    if (a2 <= 0.02f || cellCount >= kMaxCells || ringUsed + len > kMaxRing) continue;
    Cell& c = cells[cellCount];
    c.area = 0.5f * a2;
    c.cu = mu / (3.f * a2);
    c.cv = mv / (3.f * a2);
    c.ringFirst = (uint16_t)ringUsed;
    c.ringCount = (uint16_t)len;
    c.border = border;
    c.outside = false;
    h = h0;
    do {
      face[h] = (int16_t)cellCount;
      cellRing[ringUsed++] = (uint16_t)org(h);
      h = next(h);
    } while (h != h0);
    cellCount++;
  }

  // Each LED borders the cells either side of its segment.
  memset(adj, 0, kMaxCells * kMaxCells);
  for (int e = 0; e < E; e++) {
    if (eSeg[e] < 0) continue;
    const WallSeg& g = wall.segs[eSeg[e]];
    int fa = face[2 * e], fb = face[2 * e + 1];
    if (fa < 0 || fa == fb) {
      fa = fb;
      fb = -1;
    }
    for (int i = g.first; i < g.first + g.count; i++) {
      cellOf[i][0] = fa < 0 ? 0xFF : (uint8_t)fa;
      cellOf[i][1] = fb < 0 ? 0xFF : (uint8_t)fb;
    }
    if (fa >= 0 && fb >= 0) adj[fa * kMaxCells + fb] = adj[fb * kMaxCells + fa] = 1;
  }

  // Regions on the panel edge that are much bigger than a typical cell lie
  // outside the network (e.g. beyond the zigzag on the left).
  {
    float areas[kMaxCells];
    int na = 0;
    for (int k = 0; k < cellCount; k++)
      if (!cells[k].border) areas[na++] = cells[k].area;
    for (int a = 1; a < na; a++)  // insertion sort, few dozen values
      for (int b = a; b > 0 && areas[b - 1] > areas[b]; b--) {
        float t = areas[b];
        areas[b] = areas[b - 1];
        areas[b - 1] = t;
      }
    float median = na ? areas[na / 2] : 1e9f;
    for (int k = 0; k < cellCount; k++) cells[k].outside = cells[k].border && cells[k].area > 1.6f * median;
  }

  // Hop distances between cells that share a segment.
  for (int s = 0; s < cellCount; s++) {
    uint8_t* hop = cellHop[s];
    uint8_t q[kMaxCells];
    int qh = 0, qt = 0;
    hop[s] = 0;
    q[qt++] = (uint8_t)s;
    while (qh < qt) {
      int c = q[qh++];
      if (cells[c].outside && c != s) continue;  // light does not travel around the outside
      for (int d = 0; d < cellCount; d++)
        if (adj[c * kMaxCells + d] && hop[d] == 0xFF) {
          hop[d] = (uint8_t)(hop[c] + 1);
          q[qt++] = (uint8_t)d;
        }
    }
  }
}

// ---------------------------------------------------------------- queries

int WallMap::nearest(float pu, float pv) const {
  int best = 0;
  float bd = kInf;
  for (int i = 0; i < n; i++) {
    float du = u[i] - pu, dv = v[i] - pv;
    float d2 = du * du + dv * dv;
    if (d2 < bd) {
      bd = d2;
      best = i;
    }
  }
  return best;
}

void WallMap::ringPoint(int k, float& pu, float& pv) const {
  if (k < nodeCount) {
    pu = nodes[k].u;
    pv = nodes[k].v;
    return;
  }
  k -= nodeCount;  // panel corners, counter-clockwise from (0, 0)
  pu = k == 1 || k == 2 ? uMax : 0.f;
  pv = k >= 2 ? vMax : 0.f;
}

int WallMap::cellAt(float pu, float pv) const {
  for (int c = 0; c < cellCount; c++) {
    const uint16_t* r = cellRing + cells[c].ringFirst;
    int len = cells[c].ringCount;
    bool in = false;
    for (int k = 0, j = len - 1; k < len; j = k++) {
      float ku, kv, ju, jv;
      ringPoint(r[k], ku, kv);
      ringPoint(r[j], ju, jv);
      if ((kv > pv) != (jv > pv) && pu < ku + (pv - kv) * (ju - ku) / (jv - kv)) in = !in;
    }
    if (in) return c;
  }
  return -1;
}

void WallMap::relax(float* dist) const {
  static uint16_t heap[kMaxLeds];
  static int16_t pos[kMaxLeds];  // -1 = not queued, -2 = done
  int hn = 0;
  auto up = [&](int h) {
    uint16_t x = heap[h];
    while (h > 0) {
      int p = (h - 1) >> 1;
      if (dist[heap[p]] <= dist[x]) break;
      heap[h] = heap[p];
      pos[heap[h]] = (int16_t)h;
      h = p;
    }
    heap[h] = x;
    pos[x] = (int16_t)h;
  };
  auto down = [&](int h) {
    uint16_t x = heap[h];
    for (;;) {
      int c = 2 * h + 1;
      if (c >= hn) break;
      if (c + 1 < hn && dist[heap[c + 1]] < dist[heap[c]]) c++;
      if (dist[x] <= dist[heap[c]]) break;
      heap[h] = heap[c];
      pos[heap[h]] = (int16_t)h;
      h = c;
    }
    heap[h] = x;
    pos[x] = (int16_t)h;
  };
  for (int i = 0; i < n; i++) {
    pos[i] = -1;
    if (dist[i] < 1e8f) {
      heap[hn] = (uint16_t)i;
      up(hn++);
    }
  }
  while (hn) {
    int a = heap[0];
    pos[a] = -2;
    if (--hn) {
      heap[0] = heap[hn];
      pos[heap[0]] = 0;
      down(0);
    }
    for (int k = 0; k < deg[a]; k++) {
      int b = nbr[a][k];
      if (pos[b] == -2) continue;
      float nd = dist[a] + nlen[a][k];
      if (nd < dist[b]) {
        dist[b] = nd;
        if (pos[b] < 0) {
          heap[hn] = (uint16_t)b;
          up(hn++);
        } else {
          up(pos[b]);
        }
      }
    }
  }
}

void WallMap::geodesicFrom(float pu, float pv, float* dist) const {
  float dmin = kInf;
  for (int i = 0; i < n; i++) {
    float du = u[i] - pu, dv = v[i] - pv;
    dist[i] = sqrtf(du * du + dv * dv);
    if (dist[i] < dmin) dmin = dist[i];
  }
  for (int i = 0; i < n; i++) dist[i] = dist[i] <= dmin + 20.f ? dist[i] - dmin : kInf;
  relax(dist);
}

}  // namespace wv
