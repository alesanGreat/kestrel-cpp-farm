// Ice Keys (Kestrel) - cabecera comun
#pragma once
#include <bitset>
#include <cstdint>
#include <string>
#include <vector>

// Terreno por celda: 0 pared, 1 hielo, 2 nieve, 3 agujero, 4 salida
struct Level {
  int w = 0, h = 0, pr = -1, pc = -1, er = -1, ec = -1;
  int nCracks = 0, nDoors = 0, nKeys = 0;
  std::vector<uint8_t> terr;
  std::vector<int> crack, door, key;   // indice de grieta/puerta/llave o -1
  std::vector<uint8_t> doorCol, keyCol;  // color por indice de puerta/llave
  // Mascara por color de todas las llaves/puertas del nivel.
  // 1024 = maximo de celdas (32x32): ningun nivel valido queda fuera del modelo.
  std::bitset<1024> colMaskKeys[3], colMaskDoors[3];
};

// Estado completo del jugador: posicion + mascara de grietas rotas,
// puertas abiertas y llaves recogidas. Nada mas es mutable en el nivel.
struct St {
  int r = 0, c = 0;
  std::bitset<1024> cm, dm, km;
  St() = default;
  St(int rr, int cc) : r(rr), c(cc) {}
};

// PRNG splitmix64 (prohibido rand/std::uniform_*/random_device)
struct Rng {
  uint64_t s = 0;
  uint64_t next();
  uint64_t R(uint64_t n) { return next() % n; }
};

struct ParseRes {
  bool ok = false;
  std::string err;
  Level L;
};

struct SolveRes {
  bool solvable = false;
  int min = 0;
  std::string moves;   // cadena de U/D/L/R
  size_t states = 0;
};

// Resultado de applyMove: 0 = no-movimiento, 1 = normal (o parada en nieve),
// 3 = fatal (agujero o grieta rota), 4 = gano (entrada a E).
// Actualiza S solo si devuelve 1, 3 o 4.
int applyMove(const Level& L, St& S, int dir);
int carried(const Level& L, const St& S, int col);

ParseRes parseLevel(const std::string& text);
SolveRes solve(const Level& L, const St* start);   // start=null -> posicion inicial
bool replay(const Level& L, const std::string& moves);
bool reachableE(const Level& L);

// Generador con garantias. Devuelve "" si agota los 500 intentos.
std::string generateLevelText(uint64_t seed, int* attempts, int* minOut);

int runSelftest();
int runInteractive(uint64_t seed, bool hasFile, const std::string& path);
