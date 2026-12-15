#ifndef _GRAFDATA_H_
#define _GRAFDATA_H_

#include "dr_types.h"

extern CARMA_CONST tGraf_data gGraf_data[2];
extern CARMA_CONST tGraf_data* gCurrent_graf_data;
extern int gGraf_data_index;

void CalcGrafDataIndex(void);

#endif
