/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file codec.c Sprite compression for GRF container version 2, called from pack.py. */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/**
 * Encode 5 byte (RGBA + mask) pixels in rows of runs, leaving out transparent pixels.
 * @param px The pixels.
 * @param w Width of the sprite.
 * @param h Height of the sprite.
 * @param out Output buffer; needs room for h * 4 + w * h * 9 + h * 8 bytes.
 * @param wide_offsets Whether row offsets are 4 bytes instead of 2.
 * @return Number of bytes written.
 */
size_t Chunk(const uint8_t *px, int w, int h, uint8_t *out, int wide_offsets)
{
	int os = wide_offsets ? 4 : 2;
	int limit = w > 256 ? 0x7FFF : 0x7F;
	size_t p = (size_t)h * os;
	for (int y = 0; y < h; y++) {
		const uint8_t *row = px + (size_t)y * w * 5;
		for (int i = 0; i < os; i++) out[y * os + i] = (uint8_t)(p >> (8 * i));
		size_t head = 0;
		int x = 0;
		for (;;) {
			while (x < w && row[x * 5 + 3] == 0) x++;
			if (x == w) break;
			int start = x;
			while (x < w && x - start < limit && row[x * 5 + 3] != 0) x++;
			int n = x - start;
			head = p;
			if (w > 256) {
				out[p++] = n & 0xFF; out[p++] = n >> 8; out[p++] = start & 0xFF; out[p++] = start >> 8;
			} else {
				out[p++] = n; out[p++] = start;
			}
			memcpy(out + p, row + start * 5, (size_t)n * 5);
			p += (size_t)n * 5;
		}
		if (head == 0) {
			head = p;
			memset(out + p, 0, 4);
			p += w > 256 ? 4 : 2;
		}
		out[head + (w > 256 ? 1 : 0)] |= 0x80;
	}
	return p;
}

/**
 * Compress data with the LZ77 variant of GRF files.
 * @param in The data.
 * @param n Number of bytes.
 * @param out Output buffer; needs room for n + n / 64 + 16 bytes.
 * @return Number of bytes written.
 */
size_t Compress(const uint8_t *in, size_t n, uint8_t *out)
{
	enum { HASH = 1 << 15, WINDOW = 2047, TRIES = 48 };
	int64_t *first = malloc(HASH * sizeof(*first));
	int64_t *prev = malloc((n + 1) * sizeof(*prev));
	for (int i = 0; i < HASH; i++) first[i] = -1;
	size_t o = 0, lit = 0, i = 0;
#define KEY(q) ((((q)[0] << 10) ^ ((q)[1] << 5) ^ (q)[2]) & (HASH - 1))
#define FLUSH(end) while (lit < (end)) { size_t c = (end) - lit; if (c > 127) c = 127; out[o++] = (uint8_t)c; memcpy(out + o, in + lit, c); o += c; lit += c; }
	while (i < n) {
		int best = 0;
		size_t dist = 0;
		int max = n - i < 16 ? (int)(n - i) : 16;
		if (max >= 3) {
			int64_t c = first[KEY(in + i)];
			for (int t = 0; c >= 0 && t < TRIES && i - c <= WINDOW; c = prev[c], t++) {
				int l = 0;
				while (l < max && in[c + l] == in[i + l]) l++;
				if (l > best) { best = l; dist = i - c; if (l == max) break; }
			}
		}
		int step = best >= 3 ? best : 1;
		if (best >= 3) {
			FLUSH(i);
			out[o++] = (uint8_t)((-best * 8) | (dist >> 8));
			out[o++] = dist & 0xFF;
			lit = i + best;
		}
		for (; step > 0; step--, i++) {
			if (i + 2 < n) { int k = KEY(in + i); prev[i] = first[k]; first[k] = i; } else { prev[i] = -1; }
		}
	}
	FLUSH(n);
	free(first);
	free(prev);
	return o;
}
