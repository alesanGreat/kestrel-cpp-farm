// Ice Keys - juego interactivo (seccion 5 de TASK.md)
#include "icekeys.hpp"
#include <conio.h>
#include <cstdio>
#include <io.h>
#include <vector>

namespace {
const int DR[4] = {-1, 1, 0, 0}, DC[4] = {0, 0, -1, 1};

void draw(const Level& L, const St& s, int moves, uint64_t seed, bool fromFile) {
  std::printf("=== Ice Keys %s===\n", fromFile ? "(archivo) " : ("(seed " + std::to_string(seed) + ") ").c_str());
  for (int r = 0; r < L.h; r++) {
    std::string row;
    for (int c = 0; c < L.w; c++) {
      const size_t i = static_cast<size_t>(r) * L.w + c;
      char ch = '#';
      if (L.terr[i] == 1) ch = '.';
      else if (L.terr[i] == 2) ch = '_';
      else if (L.terr[i] == 3) ch = 'O';
      else if (L.terr[i] == 4) ch = 'E';
      const int ci = L.crack[i];
      if (ci >= 0) ch = s.cm.test(static_cast<size_t>(ci)) ? 'O' : 'x';  // rota = agujero
      const int di = L.door[i];
      if (di >= 0) ch = s.dm.test(static_cast<size_t>(di)) ? '.' : "ABC"[L.doorCol[di]];
      const int ki = L.key[i];
      if (ki >= 0 && !s.km.test(static_cast<size_t>(ki))) ch = "abc"[L.keyCol[ki]];
      if (r == s.r && c == s.c) ch = '@';
      row += ch;
    }
    std::printf("%s\n", row.c_str());
  }
  std::printf("Llaves: a:%d b:%d c:%d   Movimientos: %d\n",
              carried(L, s, 0), carried(L, s, 1), carried(L, s, 2), moves);
  std::printf("[WASD/flechas mover | Z deshacer | R reiniciar | H pista | N siguiente seed | Q salir]\n");
}

// Lee una tecla; devuelve: -1 salir (EOF/Q), 0-3 direccion, 'z','r','h','n', 0x100 ignorar
int readKey() {
  std::fflush(stdout);  // con stdout redirigido el bufer no se vacia solo
  int ch;
  if (_isatty(_fileno(stdin)) == 1) {
    ch = _getch();  // consola real: sin eco, flechas llegan en 2 bytes
    if (ch == 0 || ch == 224) {
      const int ch2 = _getch();
      if (ch2 == EOF) return -1;
      if (ch2 == 72) return 0;
      if (ch2 == 80) return 1;
      if (ch2 == 75) return 2;
      if (ch2 == 77) return 3;
      return 0x100;
    }
  } else {
    ch = std::getc(stdin);  // stdin redirigido (pipe/archivo): byte a byte
    if (ch == '\r' || ch == '\n') return 0x100;  // saltos de linea no son teclas
  }
  if (ch == EOF || ch == 'q' || ch == 'Q') return -1;
  if (ch == 'w' || ch == 'W') return 0;
  if (ch == 's' || ch == 'S') return 1;
  if (ch == 'a' || ch == 'A') return 2;
  if (ch == 'd' || ch == 'D') return 3;
  if (ch == 'z' || ch == 'Z') return 'z';
  if (ch == 'r' || ch == 'R') return 'r';
  if (ch == 'h' || ch == 'H') return 'h';
  if (ch == 'n' || ch == 'N') return 'n';
  return 0x100;
}
}  // namespace

int runInteractive(uint64_t seed, bool hasFile, const std::string& path) {
  Level L;
  if (hasFile) {
    // leer archivo completo
    std::string text;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
      std::fprintf(stderr, "no se pudo abrir: %s\n", path.c_str());
      return 2;
    }
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    fclose(f);
    const ParseRes pr = parseLevel(text);
    if (!pr.ok) {
      std::fprintf(stderr, "nivel invalido: %s\n", pr.err.c_str());
      return 2;
    }
    L = pr.L;
  }
  for (;;) {  // bucle de niveles (N cambia de seed)
    if (!hasFile) {
      const std::string txt = generateLevelText(seed, nullptr, nullptr);
      if (txt.empty()) {
        std::printf("seed %llu sin nivel tras 500 intentos\n", static_cast<unsigned long long>(seed));
        return 1;
      }
      const ParseRes pr = parseLevel(txt);
      if (!pr.ok) {
        std::fprintf(stderr, "nivel generado invalido: %s\n", pr.err.c_str());
        return 2;
      }
      L = pr.L;
    }
    const SolveRes opt = solve(L, nullptr);  // optimo desde el inicio
    St s(L.pr, L.pc);
    std::vector<St> undoStack;
    int moves = 0;
    bool dead = false, won = false;
    for (;;) {
      draw(L, s, moves, seed, hasFile);
      if (won)
        std::printf("GANASTE! movimientos usados: %d, optimo: %d\n", moves, opt.min);
      else if (dead)
        std::printf("Caiste en un agujero! (Z deshacer, R reiniciar, Q salir)\n");
      const int k = readKey();
      if (k < 0) return 0;
      if (k == 0x100) continue;
      if (k == 'n') { seed++; hasFile = false; break; }
      if (k == 'r') {
        s = St(L.pr, L.pc);
        undoStack.clear();
        moves = 0;
        dead = false;
        won = false;
        continue;
      }
      if (k == 'z') {
        if (!undoStack.empty()) {
          s = undoStack.back();
          undoStack.pop_back();
          moves--;
          dead = false;
          won = false;
        }
        continue;
      }
      if (k == 'h') {
        if (dead || won) {
          std::printf("sin solucion desde aqui\n");
          continue;
        }
        const SolveRes cur = solve(L, &s);
        if (cur.solvable)
          std::printf("Pista: %c\n", cur.moves.empty() ? '?' : cur.moves[0]);
        else
          std::printf("sin solucion desde aqui\n");
        continue;
      }
      if (k > 3 || dead || won) continue;
      const St prev = s;
      const int o = applyMove(L, s, k);
      if (o == 0) {
        s = prev;  // no-movimiento: no cuenta ni cambia nada
        continue;
      }
      undoStack.push_back(prev);
      moves++;
      if (o == 3) dead = true;
      if (o == 4) won = true;
    }
  }
}
