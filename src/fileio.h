/* fileio.h - persistence: colour memory, project file, BMP export */
#pragma once

#include "app.h"

/* all names are plain file names, the platform adds the storage prefix */
#define CPC_CONFIG_FILE "cpaint.cfg"
#define CPC_PROJECT_FILE "cpaint.cpc"
#define CPC_BMP_FILE "cpaint.bmp"

int app_save_config(cp_app *a);
int app_load_config(cp_app *a);
int app_save_project(cp_app *a, const char *name);
int app_load_project(cp_app *a, const char *name);
int app_export_bmp(cp_app *a, const char *name);
int app_load_bmp(cp_app *a, const char *name);
