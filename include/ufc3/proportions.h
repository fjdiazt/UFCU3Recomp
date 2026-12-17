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
typedef struct Ufc3FootFrameV1 {
  float heel[3], toeBase[3], forward[3], lateral[3], up[3], unitsPerMm;
} Ufc3FootFrameV1;

typedef struct Ufc3FootPatchV1 {
  float foot[3][4], toe[3][4];
} Ufc3FootPatchV1;
