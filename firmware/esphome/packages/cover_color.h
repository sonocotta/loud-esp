#pragma once

// Dominant colour of a decoded cover art frame, for the RGB LED bar
// (light-status-addon-cover-art.yaml).
//
// Sendspin's own colour role would be the right source for this: the server derives a palette
// from the audio and sends primary / accent / background colours with a timestamp to apply them
// on. ESPHome does not wire that role up - components/sendspin/__init__.py sets
// CONFIG_SENDSPIN_ENABLE_COLOR to False unconditionally, so the role is not even compiled into
// the sendspin-cpp library - and there is no hub callback to subscribe to. So the colour is
// worked out here, from a small artwork frame the device asks the server for and decodes itself.
//
// This is deliberately not the same thing. One colour from the cover image is not a
// contrast-checked palette derived from the audio, and it arrives when the artwork decodes
// rather than on a timestamp. If the colour role is ever exposed, this file is what it replaces.
//
// Method: a weighted hue histogram, not a mean. Averaging RGB over a whole image pulls
// everything towards grey - a red and green cover averages to mud. Instead each sampled pixel
// votes for a hue bucket, weighted by how colourful and how bright it is, and the winning
// bucket's pixels are averaged. Buckets are scored together with their two neighbours so a hue
// landing near a bucket edge is not beaten by a narrower peak.
//
// Greys and near-blacks carry no usable hue and are skipped, so a black-and-white cover produces
// no winner at all; dominant() reports that rather than inventing a colour.

#include "esphome/components/image/image.h"
#include "esphome/core/color.h"

#include <algorithm>
#include <cstdint>

namespace cover_color {

/// @brief An RGB colour as 0..1 channels, normalised so the strongest channel is 1.0.
///
/// Normalised because the LEDs should show the artwork's hue at the bar's own brightness: a
/// dark navy album cover should give a clear blue, not a near-black one.
struct Rgb {
  float r;
  float g;
  float b;
};

/// @brief Dominant hue of an image, sampled every `step` pixels on both axes.
///
/// @param img   Any image::Image whose pixels are readable, including a Sendspin ArtworkImageView.
///              Main loop only: a view's frame is only valid there.
/// @param step  Sampling stride in pixels. 2 over the 64x64 frame this board asks for is 1024
///              samples, which is a fraction of a millisecond and runs once per artwork change.
/// @param out   Set only when the function returns true.
/// @return      False when nothing in the image carries a hue (greyscale, or almost black), when
///              the image is empty, or when no frame is set. `out` is untouched.
inline bool dominant(const esphome::image::Image *img, int step, Rgb &out) {
  if (img == nullptr) {
    return false;
  }
  const int width = img->get_width();
  const int height = img->get_height();
  if (width <= 0 || height <= 0) {
    return false;
  }
  if (step < 1) {
    step = 1;
  }

  // 24 buckets is 15 degrees of hue each: fine enough to tell orange from yellow, coarse enough
  // that one bucket still collects a meaningful number of pixels.
  constexpr int BUCKETS = 24;
  // Below these a pixel is treated as having no hue. Both are 8-bit levels: MIN_VALUE rejects
  // near-black, where hue is mostly decode noise, and MIN_CHROMA rejects greys and near-whites.
  constexpr int MIN_VALUE = 24;
  constexpr int MIN_CHROMA = 24;

  float weight[BUCKETS] = {};
  float sum_r[BUCKETS] = {};
  float sum_g[BUCKETS] = {};
  float sum_b[BUCKETS] = {};

  for (int y = 0; y < height; y += step) {
    for (int x = 0; x < width; x += step) {
      // get_pixel() does the RGB565 unpacking, so this does not depend on how the frame is laid
      // out in memory
      const esphome::Color pixel = img->get_pixel(x, y);
      const int value = std::max(pixel.r, std::max(pixel.g, pixel.b));
      if (value < MIN_VALUE) {
        continue;
      }
      const int chroma = value - std::min(pixel.r, std::min(pixel.g, pixel.b));
      if (chroma < MIN_CHROMA) {
        continue;
      }

      // Chroma x value, so a vivid mid-tone outweighs both a washed-out pastel and a dark corner
      const float vote = (chroma / 255.0f) * (value / 255.0f);

      // Hue in sixths of the circle, the usual max/min form, kept in 0..6
      float hue;
      if (value == pixel.r) {
        hue = static_cast<float>(pixel.g - pixel.b) / chroma;
      } else if (value == pixel.g) {
        hue = 2.0f + static_cast<float>(pixel.b - pixel.r) / chroma;
      } else {
        hue = 4.0f + static_cast<float>(pixel.r - pixel.g) / chroma;
      }
      if (hue < 0.0f) {
        hue += 6.0f;
      }

      int bucket = static_cast<int>(hue * (BUCKETS / 6.0f));
      if (bucket >= BUCKETS) {  // only reachable if hue lands exactly on 6.0
        bucket = BUCKETS - 1;
      }
      weight[bucket] += vote;
      sum_r[bucket] += pixel.r * vote;
      sum_g[bucket] += pixel.g * vote;
      sum_b[bucket] += pixel.b * vote;
    }
  }

  // Score each bucket with its neighbours, so a hue straddling an edge is not split in half
  int best = -1;
  float best_weight = 0.0f;
  for (int bucket = 0; bucket < BUCKETS; bucket++) {
    const float window = weight[(bucket + BUCKETS - 1) % BUCKETS] + weight[bucket] +
                         weight[(bucket + 1) % BUCKETS];
    if (window > best_weight) {
      best_weight = window;
      best = bucket;
    }
  }
  if (best < 0) {
    return false;  // nothing voted: greyscale or near-black artwork
  }

  // Average the winning window, weighted the same way the votes were
  float total = 0.0f;
  float red = 0.0f;
  float green = 0.0f;
  float blue = 0.0f;
  for (int offset = -1; offset <= 1; offset++) {
    const int bucket = (best + offset + BUCKETS) % BUCKETS;
    total += weight[bucket];
    red += sum_r[bucket];
    green += sum_g[bucket];
    blue += sum_b[bucket];
  }
  if (total <= 0.0f) {
    return false;
  }
  red /= total;
  green /= total;
  blue /= total;

  const float peak = std::max(red, std::max(green, blue));
  if (peak <= 0.0f) {
    return false;
  }
  out = Rgb{red / peak, green / peak, blue / peak};
  return true;
}

}  // namespace cover_color
