// Ice Keys - punto de entrada y CLI
#include "icekeys.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
bool readFile(const std::string& path, std::string* out) {
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return false;
  out->clear();
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) out->append(buf, n);
  fclose(f);
  return true;
}

int usage() {
  std::fprintf(stderr,
               "uso: icekeys [--selftest | --gen <seed> | --solve-file <ruta> |\n"
               "             --seed <n> | --file <ruta>]\n");
  return 1;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return runInteractive(1, false, "");  // sin args: seed 1
  const std::string a1 = argv[1];
  if (a1 == "--selftest") return runSelftest();
  if (a1 == "--gen") {
    if (argc < 3) return usage();
    const uint64_t seed = strtoull(argv[2], nullptr, 10);
    const std::string txt = generateLevelText(seed, nullptr, nullptr);
    if (txt.empty()) {
      std::fprintf(stderr, "seed %llu: sin nivel tras 500 intentos\n",
                   static_cast<unsigned long long>(seed));
      return 1;
    }
    std::fputs(txt.c_str(), stdout);
    return 0;
  }
  if (a1 == "--solve-file") {
    if (argc < 3) return usage();
    std::string text;
    if (!readFile(argv[2], &text)) {
      std::fprintf(stderr, "no se pudo abrir: %s\n", argv[2]);
      return 2;
    }
    const ParseRes pr = parseLevel(text);
    if (!pr.ok) {
      std::fprintf(stderr, "nivel invalido: %s\n", pr.err.c_str());
      return 2;
    }
    const SolveRes s = solve(pr.L, nullptr);
    if (!s.solvable) {
      std::printf("UNSOLVABLE\n");
      return 0;
    }
    std::printf("MIN %d\n", s.min);
    std::printf("MOVES %s\n", s.moves.c_str());
    return 0;
  }
  if (a1 == "--seed") {
    if (argc < 3) return usage();
    return runInteractive(strtoull(argv[2], nullptr, 10), false, "");
  }
  if (a1 == "--file") {
    if (argc < 3) return usage();
    return runInteractive(1, true, argv[2]);
  }
  return usage();
}
