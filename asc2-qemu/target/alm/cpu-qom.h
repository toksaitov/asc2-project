/*
 * The QOM type of the Alm CPU. The model "asc2" is the CPU of the
 * Almurut II SoC, the only one there is.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef ALM_CPU_QOM_H
#define ALM_CPU_QOM_H

#include "hw/core/cpu.h"

#define TYPE_ALM_CPU "alm-cpu"

OBJECT_DECLARE_CPU_TYPE(AlmCPU, AlmCPUClass, ALM_CPU)

#define ALM_CPU_TYPE_SUFFIX "-" TYPE_ALM_CPU
#define ALM_CPU_TYPE_NAME(model) model ALM_CPU_TYPE_SUFFIX

#endif
