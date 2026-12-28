#pragma once

#include "FrameDesign.h"

struct Tower;

// Preliminary design of the building. The structural part follows the Eurocodes with the German national annexes. It reads the spans of the beams
// from the model that was generated, so it checks what is really in the file. The second part checks rules of the building regulations.
//
// It shows that the sections, connections and the layout are reasonable. It does not replace the structural analysis, the fire protection
// concept and the independent checks that are required for a building permit.

DesignResult runDesign(Tower& t);
