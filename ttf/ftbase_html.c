/**
 * @file ftbase_html.c
 * @brief FreeType's ftbase.c amalgamation for htmlttf.gadget.
 *
 * ftobjs.c of FreeType 2.3.8 uses PS_FontInfoRec without including
 * t1tables.h when the Type1 driver is not configured, so it is included
 * here first.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <ft2build.h>
#include FT_TYPE1_TABLES_H
#include "ftbase.c"
