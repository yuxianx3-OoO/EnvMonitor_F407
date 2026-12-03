#ifndef ENV_NETWORK_H
#define ENV_NETWORK_H

#include "env_sample.h"
#include <stdbool.h>

bool EnvNetwork_Service(const EnvSample *sample, bool ready);
void EnvNetwork_RequestProbe(void);
unsigned EnvNetwork_Status(void);

#endif
