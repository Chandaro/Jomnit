#define _CRT_SECURE_NO_WARNINGS
// Checks that models/fall_model.h (the code that will run on the ESP32-C6) gives the same
// scores as the Python model. Reads models/check_windows.csv: 200*6 raw values + python score per row.
#include <stdio.h>
#include <stdlib.h>
#include "fall_model.h"

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "check_windows.csv";
  FILE *fp = fopen(path, "r");
  if (!fp) { printf("cannot open %s\n", path); return 2; }
  static float win[FALL_WIN][6];
  float f[FALL_NFEAT], py;
  int row = 0, bad = 0;
  while (1) {
    for (int i = 0; i < FALL_WIN; i++)
      for (int c = 0; c < 6; c++)
        if (fscanf(fp, " %f ,", &win[i][c]) != 1) goto done;
    if (fscanf(fp, " %f", &py) != 1) break;
    fall_features(win, f);
    float s = fall_score(f);
    int ok = fabsf(s - py) < 0.02f;
    bad += !ok;
    printf("window %d: C %.4f  python %.4f  %s\n", row++, s, py, ok ? "OK" : "MISMATCH");
  }
done:
  fclose(fp);
  printf("%d windows, %d mismatches\n", row, bad);
  return bad != 0 || row == 0;
}
