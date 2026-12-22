/* Shrinks a raw screenshot on the tablet, so that a series of stills can be pulled over a slow link.
 * usage: screencap | shot_small <n> | gzip > x.ppm.gz    (n x n pixels averaged into one, written as PPM)
 * Raw format of screencap: width, height, pixel format, color space (uint32 each), then RGBA8. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int
main(int argc, char **argv)
{
   uint32_t h[4];
   const uint32_t n = argc > 1 ? (uint32_t)atoi(argv[1]) : 6;

   if (!n || fread(h, 4, 4, stdin) != 4 || h[2] != 1 || h[0] < n || h[1] < n) {
      fprintf(stderr, "no RGBA8 screenshot on stdin\n");
      return 1;
   }
   const uint32_t w = h[0] / n, rows = h[1] / n;
   uint8_t *line = malloc((size_t)h[0] * 4), *out = malloc((size_t)w * 3);
   uint32_t *sum = calloc((size_t)w * 3, 4);

   if (!line || !out || !sum)
      return 1;
   printf("P6\n%u %u\n255\n", w, rows);
   for (uint32_t y = 0; y < rows * n; y++) {
      if (fread(line, 4, h[0], stdin) != h[0])
         return 1;
      for (uint32_t x = 0; x < w * n; x++)
         for (uint32_t c = 0; c < 3; c++)
            sum[x / n * 3 + c] += line[x * 4 + c];
      if (y % n != n - 1)
         continue;
      for (uint32_t i = 0; i < w * 3; i++) {
         out[i] = (uint8_t)(sum[i] / (n * n));
         sum[i] = 0;
      }
      fwrite(out, 3, w, stdout);
   }
   return 0;
}
