#pragma once

// Start the firmware update web server on port 80, and confirm the running
// firmware as good. Call once WiFi is connected: firmware that never gets this
// far is rolled back at the next reset.
void ota_start(void);
