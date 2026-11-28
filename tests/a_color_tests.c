#include <stdlib.h>

#include <nexus.h>

#include "../agora.h"

#define AGORA_COLOR_CHECK(condition) color_test_check((boolean)(condition), #condition, __LINE__)

static void color_test_check(boolean condition, const char *expression, int line) {
  if (!condition) {
    (void)nexus_stdio_stderr_write_formatted("Agora color test failed at line %d: %s\n", line, expression);
    exit(1);
  }
}

static void color_test_equal(AColor actual, AColor expected) {
  AGORA_COLOR_CHECK(actual.red - expected.red >= -0.00001f && actual.red - expected.red <= 0.00001f);
  AGORA_COLOR_CHECK(actual.green - expected.green >= -0.00001f && actual.green - expected.green <= 0.00001f);
  AGORA_COLOR_CHECK(actual.blue - expected.blue >= -0.00001f && actual.blue - expected.blue <= 0.00001f);
  AGORA_COLOR_CHECK(actual.alpha - expected.alpha >= -0.00001f && actual.alpha - expected.alpha <= 0.00001f);
}

int main(void) {
  const real32 primaries[][3] = {{1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 1.0f},
                                 {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 1.0f}, {1.0f, 0.0f, 0.0f}};
  const char  *valid_hex[]    = {"#F00", "0f0", "#00F", "#1234", "cAfE", "#1020FE", "1020fe80", "#00000000", "#FFFFFFFF"};
  const uint32 expected_hex[] = {0xff0000ffu, 0x00ff00ffu, 0x0000ffffu, 0x11223344u, 0xccaaffeeu, 0x1020feffu, 0x1020fe80u, 0x00000000u, 0xffffffffu};
  const char  *invalid_hex[]  = {"", "#", "#12", "#12345", "#1234567", "#123456789", "#GGG", "#1234567z", " #fff", "#fff ", "##fff", "#fff\377"};
  AColor       color;
  AColor       expected;
  AColor       unchanged;
  NexusError  *error;
  uint_large   index;
  char         leaks[1024];

  color = agora_color_rgba_create(0.1f, 0.2f, 0.3f, 0.4f);

  AGORA_COLOR_CHECK(color.red > 0.09999f && color.red < 0.10001f);
  AGORA_COLOR_CHECK(color.green > 0.19999f && color.green < 0.20001f);
  AGORA_COLOR_CHECK(color.blue > 0.29999f && color.blue < 0.30001f);
  AGORA_COLOR_CHECK(color.alpha > 0.39999f && color.alpha < 0.40001f);

  color_test_equal(agora_color_rgb_create(0.1f, 0.2f, 0.3f), agora_color_rgba_create(0.1f, 0.2f, 0.3f, 1.0f));
  color_test_equal(agora_color_hex_rgb_create(0x112233u), agora_color_rgba_create(17.0f / 255.0f, 34.0f / 255.0f, 51.0f / 255.0f, 1.0f));
  color_test_equal(agora_color_hex_rgba_create(0x11223344u), agora_color_rgba_create(17.0f / 255.0f, 34.0f / 255.0f, 51.0f / 255.0f, 68.0f / 255.0f));

  for (index = 0; index < NEXUS_SIZEOF(primaries) / NEXUS_SIZEOF(primaries[0]); index++) {
    expected = agora_color_rgba_create(primaries[index][0], primaries[index][1], primaries[index][2], 0.25f);

    color_test_equal(agora_color_hsva_create((real32)index * 60.0f, 1.0f, 1.0f, 0.25f), expected);
    color_test_equal(agora_color_hsla_create((real32)index * 60.0f, 1.0f, 0.5f, 0.25f), expected);
  }

  color_test_equal(agora_color_hsv_create(30.0f, 0.5f, 0.8f), agora_color_rgb_create(0.8f, 0.6f, 0.4f));
  color_test_equal(agora_color_hsv_create(300.0f, 0.0f, 0.4f), agora_color_rgb_create(0.4f, 0.4f, 0.4f));
  color_test_equal(agora_color_hsv_create(90.0f, 1.0f, 0.0f), agora_color_rgb_create(0.0f, 0.0f, 0.0f));
  color_test_equal(agora_color_hsl_create(30.0f, 0.5f, 0.5f), agora_color_rgb_create(0.75f, 0.5f, 0.25f));
  color_test_equal(agora_color_hsl_create(0.0f, 1.0f, 0.25f), agora_color_rgb_create(0.5f, 0.0f, 0.0f));
  color_test_equal(agora_color_hsl_create(0.0f, 1.0f, 0.75f), agora_color_rgb_create(1.0f, 0.5f, 0.5f));
  color_test_equal(agora_color_hsl_create(210.0f, 0.0f, 0.4f), agora_color_rgb_create(0.4f, 0.4f, 0.4f));
  color_test_equal(agora_color_hsl_create(90.0f, 1.0f, 0.0f), agora_color_rgb_create(0.0f, 0.0f, 0.0f));
  color_test_equal(agora_color_hsl_create(90.0f, 1.0f, 1.0f), agora_color_rgb_create(1.0f, 1.0f, 1.0f));
  color_test_equal(agora_color_hsva_create(60.0f, 1.0f, 1.0f, 0.0f), agora_color_rgba_create(1.0f, 1.0f, 0.0f, 0.0f));

  for (index = 0; index < NEXUS_SIZEOF(valid_hex) / NEXUS_SIZEOF(valid_hex[0]); index++) {
    error = agora_color_hex_parse(valid_hex[index], &color);

    AGORA_COLOR_CHECK(error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);

    color_test_equal(color, agora_color_hex_rgba_create(expected_hex[index]));
  }

  unchanged = agora_color_rgba_create(0.1f, 0.2f, 0.3f, 0.4f);

  for (index = 0; index < NEXUS_SIZEOF(invalid_hex) / NEXUS_SIZEOF(invalid_hex[0]); index++) {
    color = unchanged;
    error = agora_color_hex_parse(invalid_hex[index], &color);

    AGORA_COLOR_CHECK(error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code);

    color_test_equal(color, unchanged);
  }

  AGORA_COLOR_CHECK(nexus_memory_leak_report(leaks, NEXUS_SIZEOF(leaks)) < NEXUS_SIZEOF(leaks));
  AGORA_COLOR_CHECK(nexus_strings_string_contains(leaks, "0 leak(s)"));

  return 0;
}
