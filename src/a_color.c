#include <nexus.h>

#include "../agora.h"

#define AGORA_ERROR_LIBRARY_IDENTIFIER NEXUS_PROGRAM_ERROR_LIBRARY_IDENTIFIER_CREATE((uint32)'A', (uint32)'G', (uint32)'O', (uint32)'R')
#define AGORA_ERROR_COLOR_FACILITY     NEXUS_PROGRAM_ERROR_FACILITY_IDENTIFIER_CREATE((uint32)'C', (uint32)'O', (uint32)'L', (uint32)'R')

#define AGORA_COLOR_ERROR_LIST(X, library, facility) X(AGORA_ERROR_COLOR_INVALID_HEX, 0u, 1u, library, facility)

NEXUS_ERROR_FACILITY_DEFINE(AgoraColorError, AGORA_ERROR_LIBRARY_IDENTIFIER, AGORA_ERROR_COLOR_FACILITY, AGORA_COLOR_ERROR_LIST)

AColor agora_color_hsva_create(real32 hue, real32 saturation, real32 value, real32 alpha) {
  return blaze_color_hsva_make(hue, saturation, value, alpha);
}

AColor agora_color_hsla_create(real32 hue, real32 saturation, real32 lightness, real32 alpha) {
  return blaze_color_hsla_make(hue, saturation, lightness, alpha);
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
