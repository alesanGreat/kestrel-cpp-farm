// Ice Keys - nucleo: PRNG, parser, motor de reglas, solucionador, replay
#include "icekeys.hpp"
#include <cstring>
#include <sstream>
#include <unordered_map>

uint64_t Rng::next() {
  s += 0x9E3779B97F4A7C15ull;
  uint64_t z = s;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

int carried(const Level& L, const St& S, int col) {
  return static_cast<int>((S.km & L.colMaskKeys[col]).count()) -
         static_cast<int>((S.dm & L.colMaskDoors[col]).count());
}

int applyMove(const Level& L, St& S, int dir) {
  static const int DR[4] = {-1, 1, 0, 0}, DC[4] = {0, 0, -1, 1};
  const int dr = DR[dir], dc = DC[dir];
  int r = S.r, c = S.c;
  auto isWall = [&](int rr, int cc) {
    return rr < 0 || rr >= L.h || cc < 0 || cc >= L.w ||
           L.terr[static_cast<size_t>(rr) * L.w + cc] == 0;
  };
  if (isWall(r + dr, c + dc)) return 0;  // pared pegada: no-movimiento
  St T = S;
  auto leave = [&](int rr, int cc) {  // salir de una grieta intacta la rompe
    const int ci = L.crack[static_cast<size_t>(rr) * L.w + cc];
    if (ci >= 0) T.cm.set(static_cast<size_t>(ci));
  };
  bool moved = false;
  for (;;) {
    const int nr = r + dr, nc = c + dc;
    if (isWall(nr, nc)) break;  // se detiene en la casilla actual
    const size_t ni = static_cast<size_t>(nr) * L.w + nc;
    const int di = L.door[ni];
    if (di >= 0 && !T.dm.test(static_cast<size_t>(di))) {  // puerta cerrada
      const int col = L.doorCol[di];
      if (carried(L, T, col) > 0) {  // gasta una llave, entra y SE DETIENE
        T.dm.set(static_cast<size_t>(di));
        leave(r, c);
        r = nr; c = nc;
        moved = true;
      }
      break;  // sin llave: se detiene antes de la puerta
    }
    const uint8_t t = L.terr[ni];
    const int ci = L.crack[ni];
    if (t == 3 || (ci >= 0 && T.cm.test(static_cast<size_t>(ci)))) {  // agujero o grieta rota
      leave(r, c); T.r = nr; T.c = nc; S = T; return 3;
    }
    if (t == 2) { leave(r, c); T.r = nr; T.c = nc; S = T; return 1; }  // nieve
    if (t == 4) { leave(r, c); T.r = nr; T.c = nc; S = T; return 4; }  // salida
    leave(r, c);
    T.r = nr; T.c = nc;
    const int ki = L.key[ni];
    if (ki >= 0 && !T.km.test(static_cast<size_t>(ki)))  // recoge y sigue
      T.km.set(static_cast<size_t>(ki));
    r = nr; c = nc;
    moved = true;
  }
  if (!moved) return 0;
  T.r = r; T.c = c;
  S = T;
  return 1;
}

ParseRes parseLevel(const std::string& text) {
  ParseRes res;
  auto bad = [&](const std::string& e) {
    res.ok = false; res.err = e; return res;
  };
  // Split exacto: "a\nb\n" -> ["a","b",""]; una linea vacia final se ignora
  std::vector<std::string> lines;
  std::string seg;
  for (char ch : text) {
    if (ch == '\n') { lines.push_back(seg); seg.clear(); } else seg += ch;
  }
  lines.push_back(seg);
  for (auto& ln : lines)
    while (!ln.empty() && ln.back() == '\r') ln.pop_back();
  if (!lines.empty() && lines.back().empty()) lines.pop_back();  // UNA linea vacia final
  if (lines.empty()) return bad("nivel vacio");
  // Cabecera: exactamente 2 tokens numericos
  std::istringstream hs(lines[0]);
  std::string t1, t2, t3;
  if (!(hs >> t1) || !(hs >> t2) || (hs >> t3)) return bad("cabecera invalida");
  auto digits = [](const std::string& t) {
    if (t.empty()) return false;
    for (char ch : t)
      if (ch < '0' || ch > '9') return false;
    return true;
  };
  if (!digits(t1) || !digits(t2)) return bad("cabecera invalida");
  uint64_t wv = 0, hv = 0;
  for (char ch : t1) { wv = wv * 10 + (ch - '0'); if (wv > 100000) break; }
  for (char ch : t2) { hv = hv * 10 + (ch - '0'); if (hv > 100000) break; }
  const int W = static_cast<int>(wv), H = static_cast<int>(hv);
  if (W < 3 || W > 32 || H < 3 || H > 32) return bad("W/H fuera de rango");
  if (lines.size() != static_cast<size_t>(1 + H)) return bad("numero de filas incorrecto");
  Level& L = res.L;
  L.w = W; L.h = H;
  L.terr.assign(static_cast<size_t>(W) * H, 1);
  L.crack.assign(static_cast<size_t>(W) * H, -1);
  L.door.assign(static_cast<size_t>(W) * H, -1);
  L.key.assign(static_cast<size_t>(W) * H, -1);
  for (int r = 0; r < H; r++) {
    const std::string& row = lines[1 + r];
    if (row.size() != static_cast<size_t>(W))
      return bad("fila con largo incorrecto");
    for (int c = 0; c < W; c++) {
      const char ch = row[c];
      const size_t i = static_cast<size_t>(r) * W + c;
      if (ch == '#') { L.terr[i] = 0; continue; }
      if (ch == '.') { continue; }
      if (ch == 'P') {
        if (L.pr >= 0) return bad("mas de un P");
        L.pr = r; L.pc = c; continue;
      }
      if (ch == 'E') {
        if (L.er >= 0) return bad("mas de un E");
        L.terr[i] = 4; L.er = r; L.ec = c; continue;
      }
      if (ch == '_') { L.terr[i] = 2; continue; }
      if (ch == 'O') { L.terr[i] = 3; continue; }
      if (ch == 'x') { L.crack[i] = L.nCracks++; continue; }
      int kc = -1;
      if (ch == 'a') kc = 0; else if (ch == 'b') kc = 1; else if (ch == 'c') kc = 2;
      if (kc >= 0) {
        L.key[i] = L.nKeys++;
        L.keyCol.push_back(static_cast<uint8_t>(kc));
        continue;
      }
      int dc = -1;
      if (ch == 'A') dc = 0; else if (ch == 'B') dc = 1; else if (ch == 'C') dc = 2;
      if (dc >= 0) {
        L.door[i] = L.nDoors++;
        L.doorCol.push_back(static_cast<uint8_t>(dc));
        continue;
      }
      return bad(std::string("caracter invalido: '") + ch + "'");
    }
  }
  if (L.pr < 0) return bad("falta P");
  if (L.er < 0) return bad("falta E");
  for (size_t i = 0; i < L.terr.size(); i++) {
    if (L.key[i] >= 0) L.colMaskKeys[L.keyCol[L.key[i]]].set(static_cast<size_t>(L.key[i]));
    if (L.door[i] >= 0) L.colMaskDoors[L.doorCol[L.door[i]]].set(static_cast<size_t>(L.door[i]));
  }
  res.ok = true;
  return res;
}

namespace {
// Clave BFS: pos (2 bytes LE) + cm + dm + km serializados en (n+7)/8 bytes.
// El tamanio depende solo del nivel, asi que la clave es inyectiva.
std::string encKey(const Level& L, const St& s, size_t cmB, size_t dmB, size_t kmB) {
  std::string k(2 + cmB + dmB + kmB, '\0');
  const uint16_t pos = static_cast<uint16_t>(s.r * L.w + s.c);
  k[0] = static_cast<char>(pos & 0xff);
  k[1] = static_cast<char>(pos >> 8);
  char* p = &k[2];
  auto wr = [&](const std::bitset<1024>& b, size_t nbits) {
    for (size_t i = 0; i < nbits; i++)
      if (b.test(i)) p[i >> 3] |= static_cast<char>(1 << (i & 7));
    p += (nbits + 7) / 8;
  };
  wr(s.cm, static_cast<size_t>(L.nCracks));
  wr(s.dm, static_cast<size_t>(L.nDoors));
  wr(s.km, static_cast<size_t>(L.nKeys));
  return k;
}
void decKey(const Level& L, const std::string& k, St& s) {
  const uint16_t pos = static_cast<uint16_t>(static_cast<uint8_t>(k[0]) |
                                             (static_cast<uint8_t>(k[1]) << 8));
  s.c = static_cast<int>(pos) % L.w;
  s.r = static_cast<int>(pos) / L.w;
  s.cm.reset(); s.dm.reset(); s.km.reset();
  const char* p = k.data() + 2;
  auto rd = [&](std::bitset<1024>& b, int nbits) {
    for (int i = 0; i < nbits; i++)
      if (p[i >> 3] & (1 << (i & 7))) b.set(static_cast<size_t>(i));
    p += (nbits + 7) / 8;
  };
  rd(s.cm, L.nCracks);
  rd(s.dm, L.nDoors);
  rd(s.km, L.nKeys);
}
}  // namespace

SolveRes solve(const Level& L, const St* start) {
  SolveRes res;
  const size_t cmB = (static_cast<size_t>(L.nCracks) + 7) / 8;
  const size_t dmB = (static_cast<size_t>(L.nDoors) + 7) / 8;
  const size_t kmB = (static_cast<size_t>(L.nKeys) + 7) / 8;
  St s0 = start ? *start : St(L.pr, L.pc);
  std::unordered_map<std::string, uint32_t> vis;  // clave -> padre*4 + movimiento
  vis.reserve(1u << 16);
  std::vector<std::string> nodes;
  nodes.reserve(1u << 16);
  nodes.push_back(encKey(L, s0, cmB, dmB, kmB));
  vis.emplace(nodes[0], 0);
  int winParent = -1, winMove = 0;
  for (size_t head = 0; head < nodes.size() && winParent < 0; head++) {
    St s;
    decKey(L, nodes[head], s);
    for (int d = 0; d < 4 && winParent < 0; d++) {
      St t = s;
      const int o = applyMove(L, t, d);
      if (o == 0 || o == 3) continue;  // no cuenta / nunca es solucion
      if (o == 4) { winParent = static_cast<int>(head); winMove = d; break; }
      const std::string k2 = encKey(L, t, cmB, dmB, kmB);
      if (vis.find(k2) == vis.end()) {  // BFS: primera vez = distancia minima
        vis.emplace(k2, static_cast<uint32_t>(head * 4 + d));
        nodes.push_back(k2);
      }
    }
  }
  res.states = nodes.size();
  if (winParent < 0) return res;
  std::vector<int> mv;
  mv.push_back(winMove);
  int cur = winParent;
  while (cur > 0) {
    const uint32_t p = vis[nodes[static_cast<size_t>(cur)]];
    mv.push_back(static_cast<int>(p & 3));
    cur = static_cast<int>(p >> 2);
  }
  res.solvable = true;
  res.min = static_cast<int>(mv.size());
  for (auto it = mv.rbegin(); it != mv.rend(); ++it) res.moves += "UDLR"[*it];
  return res;
}

bool replay(const Level& L, const std::string& moves) {
  St s(L.pr, L.pc);
  for (size_t i = 0; i < moves.size(); i++) {
    const int d = static_cast<int>(std::string("UDLR").find(moves[i]));
    if (d < 0 || d > 3) return false;
    const int o = applyMove(L, s, d);
    if (o == 0) return false;
    if (o == 3) return false;
    if (o == 4) return i + 1 == moves.size();
  }
  return false;
}

bool reachableE(const Level& L) {
  // Pre-chequeo estatico 4-vecinos: pared y agujero bloquean
  std::vector<uint8_t> vis(static_cast<size_t>(L.w) * L.h, 0);
  std::vector<int> q;
  q.push_back(L.pr * L.w + L.pc);
  vis[static_cast<size_t>(q[0])] = 1;
  static const int DR[4] = {-1, 1, 0, 0}, DC[4] = {0, 0, -1, 1};
  for (size_t i = 0; i < q.size(); i++) {
    const int idx = q[i], r = idx / L.w, c = idx % L.w;
    if (L.terr[static_cast<size_t>(idx)] == 4) return true;
    for (int d = 0; d < 4; d++) {
      const int nr = r + DR[d], nc = c + DC[d];
      if (nr < 0 || nr >= L.h || nc < 0 || nc >= L.w) continue;
      const int ni = nr * L.w + nc;
      if (vis[static_cast<size_t>(ni)]) continue;
      const uint8_t t = L.terr[static_cast<size_t>(ni)];
      if (t == 0 || t == 3) continue;
      vis[static_cast<size_t>(ni)] = 1;
      q.push_back(ni);
    }
  }
  return false;
}
