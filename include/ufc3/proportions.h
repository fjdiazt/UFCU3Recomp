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
enum { UFC3_SHAPE_FIGHT, UFC3_SHAPE_EDITOR, UFC3_SHAPE_DRAFT };
typedef struct Ufc3RosterV1 {
  uint32_t generation, availableMask;
  uint64_t xuid;
  const wchar_t* userRoot;
  Ufc3ShapeKeyV1 keys[2];
  uint32_t context;
} Ufc3RosterV1;

typedef struct Ufc3ShapeUiV1 {
  int32_t (__cdecl *slider)(const char*,float*,float,float);
  int32_t (__cdecl *button)(const char*);
  void (__cdecl *text)(const char*);
} Ufc3ShapeUiV1;

typedef struct Ufc3ProportionsV1 {
  uint32_t size, version;
  void (__cdecl *bind)(const Ufc3RosterV1*);
  void (__cdecl *edit)(const Ufc3ShapeUiV1*,uint32_t generation);
  int32_t (__cdecl *patch)(uint32_t generation,uint32_t role,const Ufc3FootFrameV1*,Ufc3FootPatchV1*);
} Ufc3ProportionsV1;
typedef int32_t (__cdecl *Ufc3ProportionsInitV1)(uint32_t,Ufc3ProportionsV1*);

// Optional extension supplied by the same proportions provider.
typedef int32_t (__cdecl *Ufc3SectionV1)(const char*);
typedef struct Ufc3BodyPatchV1 { float matrix[20][3][4]; } Ufc3BodyPatchV1;
typedef struct Ufc3BodyV1 {
  uint32_t size, version;
  void (__cdecl *edit)(const Ufc3ShapeUiV1*,uint32_t generation,Ufc3SectionV1);
  // Zero inherits the parent group, UINT32_MAX excludes the subtree until overridden.
  // Patch returns a bit per changed palette slot.
  uint32_t (__cdecl *group)(const char* bone);
  uint32_t (__cdecl *patch)(uint32_t generation,uint32_t role,float scale,
                            const uint32_t groups[20],Ufc3BodyPatchV1*);
} Ufc3BodyV1;
typedef const Ufc3BodyV1* (__cdecl *Ufc3BodyInitV1)(void);
