#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Get and decode a field of an application/x-www-form-urlencoded body.
// False if it is missing or doesn't fit in `out`.
bool form_field(const char *body, const char *key, char *out, size_t out_size);

// Write `in` to `out` escaped for a JSON string. Needs up to 6 bytes per
// character plus the terminator; stops early if `out` is too small.
void json_escape(const char *in, char *out, size_t out_size);

// Turn the DNS query in `packet` into a reply that gives `ip` for every name.
// Returns the length of the reply, or 0 if there is nothing to send.
size_t dns_reply(uint8_t *packet, size_t len, size_t packet_size, const uint8_t ip[4]);
