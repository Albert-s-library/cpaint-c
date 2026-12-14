/* fileio.h - persistence: colour memory, project file, BMP */
#pragma once

#include "app.h"

/* all names are plain file names, the platform adds the storage prefix */
#define CPC_CONFIG_FILE "pixelstudio.cfg"
#define CPC_PROJECT_FILE "pixelstudio.cpc"
#define CPC_BMP_FILE "pixelstudio.bmp"

int app_save_config(cp_app *a);
int app_load_config(cp_app *a);
int app_save_project(cp_app *a, const char *name);
int app_load_project(cp_app *a, const char *name);
int app_export_bmp(cp_app *a, const char *name);

/* 0 ok, BMP_EOPEN / BMP_EFMT / BMP_EBIG */
#define BMP_EOPEN (-1)
#define BMP_EFMT  (-2)
#define BMP_EBIG  (-3)
int app_load_bmp(cp_app *a, const char *name);
