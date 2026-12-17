#pragma once
#include <stdint.h>

typedef struct Ufc3ShapeV1 {
  float footLength, footWidth, footHeight;
  float toeLength, toeWidth, toeThickness;
  float toeCurlDegrees, toeElevationMm;
} Ufc3ShapeV1;
typedef struct Ufc3ShapeKeyV1 {
  uint32_t id;
  uint8_t occupant[32];
} Ufc3ShapeKeyV1;
