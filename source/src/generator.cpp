// Ice Keys - generador con garantias (cfgA). Secuencia de PRNG exacta:
// cualquier cambio de orden en los draws altera los niveles producidos.
#include "icekeys.hpp"
#include <sstream>

namespace {
const int MAXATT = 500;
const int DENS[8] = {200, 240, 170, 280, 220, 260, 190, 310};  // por mil
}  // namespace

std::string generateLevelText(uint64_t seed, int* attempts, int* minOut) {
  Rng rng{seed};
  const int W = 12 + static_cast<int>(rng.R(5));
  const int H = 10 + static_cast<int>(rng.R(3));
  for (int att = 0; att < MAXATT; att++) {
    const int dens = DENS[att % 8];
    // 1) paredes interiores, barrido row-major (un draw por celda)
    std::vector<uint8_t> wall(static_cast<size_t>(W) * H, 0);
    for (int r = 1; r <= H - 2; r++)
      for (int c = 1; c <= W - 2; c++)
        if (rng.R(1000) < static_cast<uint64_t>(dens))
          wall[static_cast<size_t>(r) * W + c] = 1;
    std::vector<char> spec(static_cast<size_t>(W) * H, 0);  // 0 = sin especial
    auto free = [&](int r, int c) {
      const size_t i = static_cast<size_t>(r) * W + c;
      return !wall[i] && !spec[i];
    };
    // 2) take: 40 intentos con draws; fallback: primer libre row-major
    auto take = [&]() -> int {
      for (int t = 0; t < 40; t++) {
        const int r = 1 + static_cast<int>(rng.R(H - 2));
        const int c = 1 + static_cast<int>(rng.R(W - 2));
        if (free(r, c)) return r * W + c;
      }
      for (int r = 1; r <= H - 2; r++)
        for (int c = 1; c <= W - 2; c++)
          if (free(r, c)) return r * W + c;
      return -1;
    };
    // 3) P
    const int pIdx = take();
    if (pIdx < 0) continue;
    spec[pIdx] = 'P';
    const int pr = pIdx / W, pc = pIdx % W;
    // 4) E: siempre 40 iteraciones (2 draws c/u); maxima manhattan; exigir >= 10
    int bestE = -1, bestD = -1;
    for (int t = 0; t < 40; t++) {
      const int r = 1 + static_cast<int>(rng.R(H - 2));
      const int c = 1 + static_cast<int>(rng.R(W - 2));
      if (!free(r, c)) continue;
      const int d = (r > pr ? r - pr : pr - r) + (c > pc ? c - pc : pc - c);
      if (d > bestD) { bestD = d; bestE = r * W + c; }
    }
    if (bestE < 0 || bestD < 10) continue;
    spec[bestE] = 'E';
    // 5) puertas: nD = 1+R(2); color antes de posicion
    const int nD = 1 + static_cast<int>(rng.R(2));
    std::vector<int> doorCols;
    bool ok = true;
    for (int k = 0; k < nD && ok; k++) {
      const int col = static_cast<int>(rng.R(3));
      const int p = take();
      if (p < 0) { ok = false; break; }
      spec[p] = "ABC"[col];
      doorCols.push_back(col);
    }
    if (!ok) continue;
    // 6) una llave por puerta, del color de la puerta
    for (int k = 0; k < nD && ok; k++) {
      const int p = take();
      if (p < 0) { ok = false; break; }
      spec[p] = "abc"[doorCols[k]];
    }
    if (!ok) continue;
    // 7) llave extra con prob. 1/2, color de una puerta al azar
    if (rng.R(2) == 0) {
      const int col = doorCols[rng.R(doorCols.size())];
      const int p = take();
      if (p < 0) continue;
      spec[p] = "abc"[col];
    }
    // 8) grietas: nX = 2+R(4); fallo de colocacion descarta el intento
    const int nX = 2 + static_cast<int>(rng.R(4));
    for (int k = 0; k < nX && ok; k++) {
      const int p = take();
      if (p < 0) { ok = false; break; }
      spec[p] = 'x';
    }
    if (!ok) continue;
    // 9) nieves: nSn = R(3); fallo de colocacion solo omite
    const int nSn = static_cast<int>(rng.R(3));
    for (int k = 0; k < nSn; k++) {
      const int p = take();
      if (p >= 0) spec[p] = '_';
    }
    // 10) agujeros: nHo = R(2); fallo de colocacion solo omite
    const int nHo = static_cast<int>(rng.R(2));
    for (int k = 0; k < nHo; k++) {
      const int p = take();
      if (p >= 0) spec[p] = 'O';
    }
    // 11) texto con borde '#'
    std::string text = std::to_string(W) + " " + std::to_string(H) + "\n";
    std::string mod = text;  // variante: grietas->pared, puertas/llaves->hielo
    for (int r = 0; r < H; r++) {
      std::string row, rowm;
      for (int c = 0; c < W; c++) {
        char ch;
        if (r == 0 || r == H - 1 || c == 0 || c == W - 1) ch = '#';
        else {
          const size_t i = static_cast<size_t>(r) * W + c;
          ch = spec[i] ? spec[i] : (wall[i] ? '#' : '.');
        }
        row += ch;
        if (ch == 'x') rowm += '#';
        else if (ch == 'A' || ch == 'B' || ch == 'C' || ch == 'a' || ch == 'b' || ch == 'c') rowm += '.';
        else rowm += ch;
      }
      text += row + "\n";
      mod += rowm + "\n";
    }
    // 12) parse (valida charset, dims, un P, un E)
    const ParseRes p1 = parseLevel(text);
    if (!p1.ok) continue;
    // 13) alcanzabilidad estatica (pared y agujero bloquean)
    if (!reachableE(p1.L)) continue;
    // 14) minimo en [8,20]
    const SolveRes s1 = solve(p1.L, nullptr);
    if (!s1.solvable || s1.min < 8 || s1.min > 20) continue;
    // 15) alguna grieta o puerta es imprescindible
    const ParseRes p2 = parseLevel(mod);
    if (!p2.ok) continue;
    const SolveRes s2 = solve(p2.L, nullptr);
    if (s2.solvable && s2.min == s1.min) continue;
    if (attempts) *attempts = att + 1;
    if (minOut) *minOut = s1.min;
    return text;
  }
  return "";
}
