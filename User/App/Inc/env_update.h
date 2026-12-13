#ifndef ENV_UPDATE_H
#define ENV_UPDATE_H

#include "cmsis_os.h"
#include <stdbool.h>

bool EnvUpdate_Request(void);
bool EnvUpdate_Notify(const char *manifest);
void EnvUpdate_Service(void);
bool EnvUpdate_Draw(void);
unsigned EnvUpdate_Status(void);
unsigned EnvUpdate_Progress(void);
void EnvUpdate_Heartbeat(void);

#endif
