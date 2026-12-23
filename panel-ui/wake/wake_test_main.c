#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "wake_local.h"

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s file.raw [quiet]\n", argv[0]); return 1; }
    FILE * f = fopen(argv[1], "rb");
    if (!f) { perror("open"); return 1; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    int16_t * pcm = (int16_t *)malloc((size_t)sz + 2);
    if (!pcm) return 1;
    size_t got = fread(pcm, 1, (size_t)sz, f);
    fclose(f);
    int n = (int)(got / 2);
    if (wake_local_init() != 0) return 2;
    int detects = 0;
    struct timespec t0, t1;
    clock_t c0 = clock();
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int pos = 0; pos < n; pos += 320) {
        int cnt = n - pos > 320 ? 320 : n - pos;
        if (wake_local_process(pcm + pos, cnt)) {
            detects++;
            if (argc < 3) printf("DETECT at %.2fs\n", pos / 16000.0);
            wake_local_reset();
        }
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    clock_t c1 = clock();
    double wall = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
    printf("samples=%d audio=%.2fs detections=%d wall=%.3fs cpu=%.3fs (%.1f%% of realtime, %.2fx realtime)\n",
           n, n / 16000.0, detects, wall, (double)(c1 - c0) / CLOCKS_PER_SEC,
           100.0 * ((double)(c1 - c0) / CLOCKS_PER_SEC) / (n / 16000.0),
           (n / 16000.0) / wall);
    free(pcm);
    return detects ? 0 : 1;
}
