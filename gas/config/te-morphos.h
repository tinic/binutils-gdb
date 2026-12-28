/*
 * te-morphos.h -- MorphOS target environment declarations.
 */

#define TE_MORPHOS 1
#define MORPHOS_TARGET 1
#ifndef MORPHOS_SDK_RELEASE_ID
#define MORPHOS_SDK_RELEASE_ID 1
#endif

#define LOCAL_LABELS_DOLLAR 1
#define LOCAL_LABELS_FB 1

#ifdef OBJ_HEADER
#include OBJ_HEADER
#else
#include "obj-format.h"
#endif
