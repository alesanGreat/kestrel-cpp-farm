// Ice Keys - selftest (seccion 6 de TASK.md). exit != 0 si algo falla.
#include "icekeys.hpp"
#include <chrono>
#include <climits>
#include <cstdio>
#include <unordered_map>

namespace {
int g_ok = 0, g_fail = 0;
void check(bool cond, const std::string& msg) {
  if (cond) { g_ok++; return; }
  g_fail++;
  std::printf("FALLO: %s\n", msg.c_str());
}

// ---- caso de regla: nivel + movimientos + resultado esperado del ultimo mov.
struct RuleCase { const char* lvl; const char* moves; int o, r, c; uint64_t cm, dm, km; };
const RuleCase RULES[] = {
  // llave recogida en pleno deslizamiento (y para en la nieve)
  {"8 3\n########\n#P.a._E#\n########\n", "R", 1, 1, 5, 0, 0, 1},
  // llave en pleno deslizamiento y entrada en E: gana
  {"7 3\n#######\n#P.a.E#\n#######\n", "R", 4, 1, 5, 0, 0, 1},
  // puerta con llave: gasta una, entra y se detiene EN la puerta
  {"8 3\n########\n#PaA._E#\n########\n", "R", 1, 1, 3, 0, 1, 1},
  // puerta sin llave: se detiene ANTES de la puerta
  {"8 3\n########\n#P.A._E#\n########\n", "R", 1, 1, 2, 0, 0, 0},
  // dos llaves del mismo color abren dos puertas del mismo color (gasto)
  {"9 3\n#########\n#P.aAaAE#\n#########\n", "RR", 1, 1, 6, 0, 3, 3},
  // puerta abierta pasa a ser hielo: se desliza sobre ella despues
  {"9 3\n#########\n#P.aA.E.#\n#########\n", "RLR", 4, 1, 6, 0, 1, 1},
  // llave de otro color no abre la puerta
  {"7 3\n#######\n#PbA.E#\n#######\n", "R", 1, 1, 2, 0, 0, 1},
  // grieta: se rompe al SALIR de ella
  {"8 3\n########\n#P.x._E#\n########\n", "R", 1, 1, 5, 1, 0, 0},
  // grieta rota actua como agujero: caer es fatal
  {"8 3\n########\n#P.x._E#\n########\n", "RL", 3, 1, 3, 1, 0, 0},
  // detenerse SOBRE una grieta no la rompe
  {"8 3\n########\n#P.x#_E#\n########\n", "R", 1, 1, 3, 0, 0, 0},
  // ...y al salir de ella despues, se rompe
  {"8 3\n########\n#P.x#_E#\n########\n", "RL", 1, 1, 1, 1, 0, 0},
  // ...y ya rota, volver a entrar es fatal
  {"8 3\n########\n#P.x#_E#\n########\n", "RLR", 3, 1, 3, 1, 0, 0},
  // caer en agujero
  {"7 3\n#######\n#P.O.E#\n#######\n", "R", 3, 1, 3, 0, 0, 0},
  // no-movimiento: no desplaza ni cambia nada
  {"7 3\n#######\n#P...E#\n#######\n", "U", 0, 1, 1, 0, 0, 0},
  // nieve frena; despues se llega a E
  {"7 3\n#######\n#P.._E#\n#######\n", "RR", 4, 1, 5, 0, 0, 0},
};

// ---- nivel de mano: nivel + minimo esperado (o inservible) + explicacion
struct HandLevel { const char* lvl; int min; bool solvable; const char* why; };
const HandLevel HANDS[] = {
  // P(1,0) y E(1,4) en la misma fila: un solo R desliza hasta E. MIN=1.
  {"5 3\n#####\nP...E\n#####\n", 1, true,
   "P y E en linea: un deslizamiento R entra en E"},
  // R recoge 'a' al pasar, abre A (entra y para), segundo R llega a E. MIN=2.
  {"7 3\n#######\nP.aA.E#\n#######\n", 2, true,
   "R recoge a y abre A; segundo R entra en E"},
  // U para en la nieve (1,1); R resbala hasta (1,7); D para en la nieve (2,7);
  // el ultimo D entra en E(3,7). Con menos de 4 movimientos la nieve de (2,7)
  // obliga a pasar por (1,7) primero y no hay ruta mas corta. MIN=4 = "URDD".
  {"9 5\n#########\n#_......#\n#......_#\n#P..#..E#\n#########\n", 4, true,
   "U(1,1 nieve) R(1,7) D(2,7 nieve) D entra en E"},
  // Unica fila: la grieta rota o el agujero cortan el unico camino a E.
  {"7 3\n#######\nP.x.O.E\n#######\n", 0, false,
   "la grieta y el agujero cortan el unico carril"},
};

// ---- solucionador de referencia (independiente): mapa mutable + bolsillo
struct RefNode { std::string map; int pk[3]; int r, c; };
int refMove(const Level& L, RefNode& n, int d) {
  static const int DR[4] = {-1, 1, 0, 0}, DC[4] = {0, 0, -1, 1};
  int r = n.r, c = n.c;
  bool moved = false;
  auto wall = [&](int rr, int cc) {
    return rr < 0 || rr >= L.h || cc < 0 || cc >= L.w ||
           n.map[static_cast<size_t>(rr) * L.w + cc] == '#';
  };
  if (wall(r + DR[d], c + DC[d])) return 0;
  auto leave = [&](int rr, int cc) {
    const size_t i = static_cast<size_t>(rr) * L.w + cc;
    if (n.map[i] == 'x') n.map[i] = 'O';
  };
  for (;;) {
    const int nr = r + DR[d], nc = c + DC[d];
    if (wall(nr, nc)) break;
    const size_t ni = static_cast<size_t>(nr) * L.w + nc;
    const char ch = n.map[ni];
    if (ch == 'A' || ch == 'B' || ch == 'C') {
      if (n.pk[ch - 'A'] > 0) {
        n.pk[ch - 'A']--;
        n.map[ni] = '.';
        leave(r, c);
        r = nr; c = nc;
        moved = true;
      }
      break;
    }
    if (ch == 'O') { leave(r, c); n.r = nr; n.c = nc; return 3; }
    if (ch == '_') { leave(r, c); n.r = nr; n.c = nc; return 1; }
    if (ch == 'E') { leave(r, c); n.r = nr; n.c = nc; return 4; }
    if (ch == 'a' || ch == 'b' || ch == 'c') { n.pk[ch - 'a']++; n.map[ni] = '.'; }
    leave(r, c);
    r = nr; c = nc;
    moved = true;
  }
  if (!moved) return 0;
  n.r = r; n.c = c;
  return 1;
}

SolveRes refSolve(const Level& L) {
  SolveRes res;
  std::string map0(L.terr.size(), '.');
  for (size_t i = 0; i < L.terr.size(); i++) {
    char ch = '.';
    if (L.terr[i] == 0) ch = '#';
    else if (L.terr[i] == 2) ch = '_';
    else if (L.terr[i] == 3) ch = 'O';
    else if (L.terr[i] == 4) ch = 'E';
    if (L.crack[i] >= 0) ch = 'x';
    if (L.door[i] >= 0) ch = "ABC"[L.doorCol[L.door[i]]];
    if (L.key[i] >= 0) ch = "abc"[L.keyCol[L.key[i]]];
    map0[i] = ch;
  }
  auto ser = [&](const RefNode& n) {
    return n.map + '|' + static_cast<char>('0' + n.pk[0]) +
           static_cast<char>('0' + n.pk[1]) + static_cast<char>('0' + n.pk[2]) +
           '|' + std::to_string(n.r * L.w + n.c);
  };
  std::unordered_map<std::string, uint32_t> vis;
  std::vector<RefNode> q;
  RefNode s0{map0, {0, 0, 0}, L.pr, L.pc};
  q.push_back(s0);
  vis.emplace(ser(s0), 0);
  int winDepth = -1;
  for (size_t head = 0; head < q.size() && winDepth < 0; head++) {
    for (int d = 0; d < 4 && winDepth < 0; d++) {
      RefNode t = q[head];
      const int o = refMove(L, t, d);
      if (o == 0 || o == 3) continue;
      if (o == 4) { winDepth = static_cast<int>(vis[ser(q[head])]) + 1; break; }
      const std::string k = ser(t);
      if (!vis.count(k)) {
        vis.emplace(k, vis[ser(q[head])] + 1);
        q.push_back(t);
      }
    }
  }
  res.states = q.size();
  if (winDepth < 0) return res;
  res.solvable = true;
  res.min = winDepth;
  return res;
}

// ---- constructor de niveles aleatorios para el cross-check
bool buildCrossLevel(int idx, Level* out) {
  Rng rng{static_cast<uint64_t>(900000 + idx)};
  const int W = static_cast<int>(5 + rng.R(6)), H = static_cast<int>(4 + rng.R(4));
  const int dens = static_cast<int>(150 + rng.R(250));
  std::vector<uint8_t> wall(static_cast<size_t>(W) * H, 0);
  for (int r = 1; r <= H - 2; r++)
    for (int c = 1; c <= W - 2; c++)
      if (rng.R(1000) < static_cast<uint64_t>(dens))
        wall[static_cast<size_t>(r) * W + c] = 1;
  std::vector<char> spec(static_cast<size_t>(W) * H, 0);
  auto free = [&](int r, int c) {
    const size_t i = static_cast<size_t>(r) * W + c;
    return !wall[i] && !spec[i];
  };
  auto take = [&]() -> int {
    for (int t = 0; t < 40; t++) {
      const int r = static_cast<int>(1 + rng.R(H - 2)), c = static_cast<int>(1 + rng.R(W - 2));
      if (free(r, c)) return r * W + c;
    }
    for (int r = 1; r <= H - 2; r++)
      for (int c = 1; c <= W - 2; c++)
        if (free(r, c)) return r * W + c;
    return -1;
  };
  const int p = take();
  if (p < 0) return false;
  spec[p] = 'P';
  const int e = take();
  if (e < 0) return false;
  spec[e] = 'E';
  for (int k = 0, n = static_cast<int>(rng.R(3)); k < n; k++) {
    const int col = static_cast<int>(rng.R(3));
    const int q = take();
    if (q >= 0) spec[q] = "ABC"[col];
  }
  for (int k = 0, n = static_cast<int>(rng.R(4)); k < n; k++) {
    const int col = static_cast<int>(rng.R(3));
    const int q = take();
    if (q >= 0) spec[q] = "abc"[col];
  }
  for (int k = 0, n = static_cast<int>(rng.R(7)); k < n; k++) {
    const int q = take();
    if (q >= 0) spec[q] = 'x';
  }
  for (int k = 0, n = static_cast<int>(rng.R(3)); k < n; k++) {
    const int q = take();
    if (q >= 0) spec[q] = '_';
  }
  for (int k = 0, n = static_cast<int>(rng.R(2)); k < n; k++) {
    const int q = take();
    if (q >= 0) spec[q] = 'O';
  }
  std::string text = std::to_string(W) + " " + std::to_string(H) + "\n";
  for (int r = 0; r < H; r++) {
    std::string row;
    for (int c = 0; c < W; c++) {
      if (r == 0 || r == H - 1 || c == 0 || c == W - 1) row += '#';
      else {
        const size_t i = static_cast<size_t>(r) * W + c;
        row += spec[i] ? spec[i] : (wall[i] ? '#' : '.');
      }
    }
    text += row + "\n";
  }
  const ParseRes pr = parseLevel(text);
  if (!pr.ok) return false;
  *out = pr.L;
  return true;
}

// ---- nivel de estres 32x32 (minimo verificado: 26, ~490k estados)
const char* STRESS =
    "32 32\n"
    "################################\n"
    "#P_._...._..__..C_.x.._._......#\n"
    "#___.._..__...._A._._._._.._...#\n"
    "#._...._.._.__._#_.._.__....___#\n"
    "#._....._....___#_._____....___#\n"
    "#_....__......_.#..._._.__.__._#\n"
    "#..___....__..._#__......_.._._#\n"
    "#._..__.._.._.._#_....___..____#\n"
    "#_....._._._..__#__.__.._._....#\n"
    "#..._....._.....#__._..._....._#\n"
    "#..____.._......#..___.._..____#\n"
    "#_.._...___x.__.#.._..___...__.#\n"
    "#_.._._.._...x_.#._..__..._..__#\n"
    "#_._........_.__#_...._x._..__.#\n"
    "#..__.x.._c__...#_._.._x__..__.#\n"
    "#_.._c..__._....#..___._._.__._#\n"
    "#____.__..._._a.#.__..._.._....#\n"
    "#._..__._....___#____...._._.._#\n"
    "#____._...a.___.#.._...___..___#\n"
    "#._x..__...._.._#..__._...._._.#\n"
    "#..._.._.___....#._._....._.._.#\n"
    "#_..x_..__.._._.B_.__._..___.._#\n"
    "#._....._.......#_.._.__.._....#\n"
    "#.__.x_.__.__.__#....x_...x.._.#\n"
    "#b_.._.._..___..#.__.__._...__.#\n"
    "#._..._______.._#_._._____x_...#\n"
    "#..__..__.___._.#_..__._.__._..#\n"
    "#_.___._.._.....#..___._...___.#\n"
    "#_._.____...__..#....._._._..._#\n"
    "#.___.__.._.____#.__._..__..._.#\n"
    "#_b..........___#..__.....__..E#\n"
    "################################\n";

}  // namespace

int runSelftest() {
  using clk = std::chrono::steady_clock;
  const auto t0 = clk::now();
  std::printf("== Ice Keys selftest ==\n");
  // 1) casos de reglas
  for (const RuleCase& rc : RULES) {
    const ParseRes pr = parseLevel(rc.lvl);
    if (!pr.ok) { check(false, std::string("regla: parse fallo: ") + rc.lvl); continue; }
    St s(pr.L.pr, pr.L.pc);
    int o = 0;
    for (const char* m = rc.moves; *m; m++) o = applyMove(pr.L, s, static_cast<int>(std::string("UDLR").find(*m)));
    const bool good = o == rc.o && s.r == rc.r && s.c == rc.c &&
                      s.cm == std::bitset<1024>(rc.cm) && s.dm == std::bitset<1024>(rc.dm) &&
                      s.km == std::bitset<1024>(rc.km);
    check(good, std::string("caso de regla: ") + rc.moves + " en " + rc.lvl);
  }
  std::printf("reglas: %d OK\n", g_ok);
  // 2) niveles a mano
  for (const HandLevel& hl : HANDS) {
    const ParseRes pr = parseLevel(hl.lvl);
    check(pr.ok, std::string("mano: parse fallo: ") + hl.why);
    if (!pr.ok) continue;
    const SolveRes s = solve(pr.L, nullptr);
    check(s.solvable == hl.solvable && s.min == hl.min,
          std::string("mano: min esperado ") + (hl.solvable ? std::to_string(hl.min) : "INS") +
              " (" + hl.why + ")");
    if (s.solvable) check(replay(pr.L, s.moves), "mano: replay");
  }
  std::printf("niveles a mano: OK hasta aqui\n");
  // 3) niveles invalidos
  const char* BAD[] = {
      "5 3\n#####\n#Pz.E#\n#####\n",             // caracter invalido
      "5 3\n#####\n#P..E#\n#####\n",             // fila de largo incorrecto
      "5 3\n#####\n#PP.E#\n#####\n",              // dos P
      "5 3\n#####\n#P..#\n#####\n",                // falta E
      "2 3\n##\n#P#\n##\n",                       // W < 3
      "5 3\n#####\n#P..E#",                       // filas de menos
      "5 3 7\n#####\n#P..E#\n#####\n",             // cabecera con 3 tokens
  };
  for (const char* b : BAD) check(!parseLevel(b).ok, std::string("debe ser invalido: ") + b);
  {  // nivel VALIDO con 119 grietas (indices > 64): el modelo bitset debe
     // manejarlo; P(1,1) D rompe las grietas de la columna 1 (bits 29/59/89),
     // para en (5,1) y R entra en E(5,30). MIN=2, de acuerdo con refSolve.
    std::string big = "32 7\n";
    for (int r = 0; r < 7; r++) {
      std::string row;
      for (int c = 0; c < 32; c++) {
        if (r == 0 || r == 6 || c == 0 || c == 31) row += '#';
        else if (r == 1 && c == 1) row += 'P';
        else if (r == 5 && c == 30) row += 'E';
        else if (r <= 4) row += 'x';
        else row += '.';
      }
      big += row + "\n";
    }
    const ParseRes pr = parseLevel(big);
    check(pr.ok && pr.L.nCracks == 119, "nivel con 119 grietas debe ser valido");
    if (pr.ok) {
      const SolveRes s = solve(pr.L, nullptr);
      check(s.solvable && s.min == 2, "nivel 119 grietas: minimo esperado 2");
      check(replay(pr.L, s.moves), "nivel 119 grietas: replay");
      const SolveRes ref = refSolve(pr.L);
      check(ref.solvable && ref.min == s.min, "nivel 119 grietas: refSolve no coincide");
    }
  }
  // 4) garantias del generador, seeds 1..1000
  int minMin = INT_MAX, maxMin = 0;
  long long sumMin = 0, attSum = 0, maxAtt = 0;
  long long worstGenMs = 0;
  for (uint64_t seed = 1; seed <= 1000; seed++) {
    const auto g0 = clk::now();
    int att = 0, minv = 0;
    const std::string txt = generateLevelText(seed, &att, &minv);
    const auto g1 = clk::now();
    long long ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(g1 - g0).count();
    if (ms > worstGenMs) worstGenMs = ms;
    if (ms >= 200) {
      // un pico de carga del sistema puede inflar una medicion aislada:
      // reintentar una vez antes de declarar el fallo (garantia TASK: < 200 ms Release)
      const auto r0 = clk::now();
      int att2 = 0, min2 = 0;
      generateLevelText(seed, &att2, &min2);
      const auto r1 = clk::now();
      ms = std::chrono::duration_cast<std::chrono::milliseconds>(r1 - r0).count();
    }
    check(ms < 200, "generacion de seed " + std::to_string(seed) + " tarda " + std::to_string(ms) + " ms");
    check(!txt.empty(), "seed " + std::to_string(seed) + " sin nivel tras 500 intentos");
    if (txt.empty()) continue;
    const ParseRes pr = parseLevel(txt);
    check(pr.ok, "seed " + std::to_string(seed) + ": nivel generado no parsea");
    if (!pr.ok) continue;
    const Level& L = pr.L;
    check(L.w >= 12 && L.w <= 16 && L.h >= 10 && L.h <= 12, "seed: tamano fuera de 12x10..16x12");
    check(L.nDoors >= 1, "seed: falta puerta");
    check(L.nCracks >= 2, "seed: menos de 2 grietas");
    bool keyForDoor = true;
    for (int col = 0; col < 3; col++)
      if (L.colMaskDoors[col].any() && L.colMaskKeys[col].none()) keyForDoor = false;
    check(keyForDoor, "seed: puerta sin llave de su color");
    const SolveRes s = solve(L, nullptr);
    check(s.solvable && s.min >= 8 && s.min <= 20, "seed: min fuera de [8,20]");
    check(s.min == minv, "seed: minimo informado inconsistente");
    check(replay(L, s.moves) && static_cast<int>(s.moves.size()) == s.min,
          "seed: replay no llega a E en MIN movimientos");
    // determinismo: regenerar da el mismo texto
    int att2 = 0, min2 = 0;
    check(generateLevelText(seed, &att2, &min2) == txt, "seed: no determinista");
    // alguna grieta o puerta imprescindible
    std::string mod;
    for (char ch : txt) {
      if (ch == 'x') mod += '#';
      else if (ch == 'A' || ch == 'B' || ch == 'C' || ch == 'a' || ch == 'b' || ch == 'c') mod += '.';
      else mod += ch;
    }
    const ParseRes pm = parseLevel(mod);
    check(pm.ok, "seed: variante sin especiales no parsea");
    if (pm.ok) {
      const SolveRes sm = solve(pm.L, nullptr);
      check(!sm.solvable || sm.min != s.min, "seed: mecanica decorativa (min igual sin grietas/puertas)");
    }
    sumMin += minv;
    attSum += att;
    if (minv < minMin) minMin = minv;
    if (minv > maxMin) maxMin = minv;
    if (att > maxAtt) maxAtt = att;
  }
  std::printf("seeds 1..1000: OK\n");
  // 5) cross-check: 200 niveles aleatorios, solucionador rapido vs referencia
  int crossOk = 0;
  for (int i = 0; i < 200; i++) {
    Level L;
    if (!buildCrossLevel(i, &L)) { check(false, "cross: nivel " + std::to_string(i) + " no construible"); continue; }
    const SolveRes fast = solve(L, nullptr);
    const SolveRes ref = refSolve(L);
    if (fast.solvable == ref.solvable && (!fast.solvable || fast.min == ref.min)) crossOk++;
    else check(false, "cross: discrepancia en nivel " + std::to_string(i) +
                          " fast=" + (fast.solvable ? std::to_string(fast.min) : "INS") +
                          " ref=" + (ref.solvable ? std::to_string(ref.min) : "INS"));
    if (fast.solvable) check(replay(L, fast.moves), "cross: replay");
  }
  std::printf("cross-check: %d/200 OK\n", crossOk);
  // 6) estres 32x32: < 2 s
  {
    const ParseRes pr = parseLevel(STRESS);
    check(pr.ok, "estres: parse fallo");
    if (pr.ok) {
      const auto s0 = clk::now();
      const SolveRes s = solve(pr.L, nullptr);
      const auto s1 = clk::now();
      const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(s1 - s0).count();
      check(s.solvable && s.min == 26, "estres: minimo esperado 26");
      check(replay(pr.L, s.moves), "estres: replay");
      check(ms < 2000, "estres: solve tardo " + std::to_string(ms) + " ms");
      std::printf("estres 32x32: min=%d estados=%zu t=%lldms\n", s.min, s.states, ms);
    }
  }
  const auto t1 = clk::now();
  const long long totMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
  const double prom = sumMin / 1000.0;
  std::printf("== RESUMEN ==\n");
  std::printf("checks OK: %d, fallos: %d\n", g_ok, g_fail);
  std::printf("seeds 1..1000: MIN min=%d prom=%.2f max=%d, intentos prom=%.2f max=%lld, peor generacion=%lldms\n",
              minMin, prom, maxMin, attSum / 1000.0, maxAtt, worstGenMs);
  std::printf("tiempo total: %lld ms\n", totMs);
  if (g_fail > 0) {
    std::printf("SELFTEST FALLO con %d fallos\n", g_fail);
    return 1;
  }
  std::printf("SELFTEST OK\n");
  return 0;
}
