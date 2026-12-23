#pragma once

#include <stdbool.h>

// WiFi setup portal: an open access point whose page asks for the WiFi network
// and password. Saving them restarts the clock.
void portal_start(void);

// Does nothing if the portal isn't running
void portal_stop(void);

// True while somebody is probably filling in the page
bool portal_in_use(void);
