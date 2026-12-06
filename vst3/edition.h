#pragma once
// Two editions are built from these sources:
//   Timox SC FX Direct (SCFX_DIRECT)  SuperCollider in the plug-in, between the track's input and output.
//   TimoxVasio SC FX                  the same SuperCollider engine and editor, whose source (IN) and
//                                     destination (OUT) can be TimoxVasio ports instead of the track.
// Code for the SuperCollider engine and editor sits under SCFX_EMBEDDED_SC (both editions); TimoxVasio
// routing sits under SCFX_ROUTING (TimoxVasio SC FX only). Direct never uses TimoxVasio.
#define SCFX_EMBEDDED_SC 1
#ifdef SCFX_DIRECT
#define SCFX_ROUTING 0
#else
#define SCFX_ROUTING 1
#endif
