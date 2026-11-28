#include <nexus.h>

#include "../agora.h"

#define AGORA_ERROR_LIBRARY_IDENTIFIER NEXUS_PROGRAM_ERROR_LIBRARY_IDENTIFIER_CREATE((uint32)'A', (uint32)'G', (uint32)'O', (uint32)'R')
#define AGORA_ERROR_COLOR_FACILITY     NEXUS_PROGRAM_ERROR_FACILITY_IDENTIFIER_CREATE((uint32)'C', (uint32)'O', (uint32)'L', (uint32)'R')

#define AGORA_COLOR_ERROR_LIST(X, library, facility) X(AGORA_ERROR_COLOR_INVALID_HEX, 0u, 1u, library, facility)

NEXUS_ERROR_FACILITY_DEFINE(AgoraColorError, AGORA_ERROR_LIBRARY_IDENTIFIER, AGORA_ERROR_COLOR_FACILITY, AGORA_COLOR_ERROR_LIST)

AColor agora_color_hsva_create(real32 hue, real32 saturation, real32 value, real32 alpha) {
  real32 scaled_hue;
  real32 fraction;
  real32 low;
  real32 falling;
  real32 rising;
  real32 red;
  real32 green;
  real32 blue;
  uint32 sector;

  NEXUS_PROGRAM_PRECONDITION(hue >= 0.0f && hue <= 360.0f && saturation >= 0.0f && saturation <= 1.0f && value >= 0.0f && value <= 1.0f &&
                                 alpha >= 0.0f && alpha <= 1.0f,
                             "Agora HSV hue must be finite in 0..360 and other channels in 0..1");

  scaled_hue = hue >= 360.0f ? 0.0f : hue / 60.0f;
  sector     = (uint32)scaled_hue;
  fraction   = scaled_hue - (real32)sector;

  low     = value * (1.0f - saturation);
  falling = value * (1.0f - (saturation * fraction));
  rising  = value * (1.0f - (saturation * (1.0f - fraction)));

  switch (sector) {
  case 0:
    red   = value;
    green = rising;
    blue  = low;
    break;
  case 1:
    red   = falling;
    green = value;
    blue  = low;
    break;
  case 2:
    red   = low;
    green = value;
    blue  = rising;
    break;
  case 3:
    red   = low;
    green = falling;
    blue  = value;
    break;
  case 4:
    red   = rising;
    green = low;
    blue  = value;
    break;
  default:
    red   = value;
    green = low;
    blue  = falling;
    break;
  }

  return agora_color_rgba_create(red, green, blue, alpha);
}

AColor agora_color_hsla_create(real32 hue, real32 saturation, real32 lightness, real32 alpha) {
  real64 value;
  real64 hsv_saturation;
  real64 distance;

  NEXUS_PROGRAM_PRECONDITION(hue >= 0.0f && hue <= 360.0f && saturation >= 0.0f && saturation <= 1.0f && lightness >= 0.0f && lightness <= 1.0f &&
                                 alpha >= 0.0f && alpha <= 1.0f,
                             "Agora HSL hue must be finite in 0..360 and other channels in 0..1");

  distance       = lightness < 0.5f ? (real64)lightness : 1.0 - (real64)lightness;
  value          = (real64)lightness + ((real64)saturation * distance);
  hsv_saturation = value > 0.0 ? 2.0 * (1.0 - ((real64)lightness / value)) : 0.0;

  return agora_color_hsva_create(hue, (real32)hsv_saturation, (real32)value, alpha);
}

NexusError *agora_color_hex_parse(const char *text, AColor *out_color) {
  const char *digits;
  uint_large  length;
  uint_large  index;
  uint32      packed;
  uint32      digit;
  uint32      red;
  uint32      green;
  uint32      blue;
  uint32      alpha;
  char        character;

  NEXUS_PROGRAM_PRECONDITION(text != NULL && out_color != NULL, "Agora hex text and output color must not be NULL");

  digits = text[0] == '#' ? text + 1 : text;
  length = (uint_large)nexus_strings_string_length_get(digits);

  if (length != 3 && length != 4 && length != 6 && length != 8) {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_COLOR_INVALID_HEX, "%s", "Hex colors need 3, 4, 6, or 8 digits");
  }

  packed = 0;

  for (index = 0; index < length; index++) {
    character = digits[index];

    if (character >= '0' && character <= '9') {
      digit = (uint32)(character - '0');
    } else if (character >= 'a' && character <= 'f') {
      digit = (uint32)(character - 'a') + 10u;
    } else if (character >= 'A' && character <= 'F') {
      digit = (uint32)(character - 'A') + 10u;
    } else {
      return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_COLOR_INVALID_HEX, "%s", "Invalid hex color digit");
    }

    packed = (packed << 4u) | digit;
  }

  if (length == 6) {
    *out_color = agora_color_hex_rgb_create(packed);
  } else if (length == 8) {
    *out_color = agora_color_hex_rgba_create(packed);
  } else {
    alpha = 255u;

    if (length == 4) {
      alpha = (packed & 0xfu) * 17u;
      packed >>= 4u;
    }

    red   = ((packed >> 8u) & 0xfu) * 17u;
    green = ((packed >> 4u) & 0xfu) * 17u;
    blue  = (packed & 0xfu) * 17u;

    *out_color = agora_color_rgba_create((real32)red / 255.0f, (real32)green / 255.0f, (real32)blue / 255.0f, (real32)alpha / 255.0f);
  }

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}
