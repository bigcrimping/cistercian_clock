// Parsing for the setup portal, without any ESP-IDF dependencies

#include "portal_proto.h"

#include <stdio.h>
#include <string.h>

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool form_field(const char *body, const char *key, char *out, size_t out_size)
{
    const size_t key_len = strlen(key);
    const char *p = body;
    while (strncmp(p, key, key_len) != 0 || p[key_len] != '=') {
        p = strchr(p, '&');
        if (p == NULL) {
            return false;
        }
        p++;
    }

    size_t len = 0;
    for (p += key_len + 1; *p != '\0' && *p != '&'; p++) {
        if (len + 1 >= out_size) {
            return false;
        }
        char c = *p;
        if (c == '+') {
            c = ' ';
        } else if (c == '%' && hex_value(p[1]) >= 0 && hex_value(p[2]) >= 0) {
            c = (char)(hex_value(p[1]) << 4 | hex_value(p[2]));
            p += 2;
        }
        out[len++] = c;
    }
    out[len] = '\0';
    return true;
}

void json_escape(const char *in, char *out, size_t out_size)
{
    size_t len = 0;
    for (; *in != '\0' && len + 7 <= out_size; in++) {
        const unsigned char c = *in;
        if (c == '"' || c == '\\') {
            out[len++] = '\\';
            out[len++] = c;
        } else if (c < 0x20) {
            len += snprintf(out + len, out_size - len, "\\u%04x", c);
        } else {
            out[len++] = c;
        }
    }
    out[len] = '\0';
}

size_t dns_reply(uint8_t *packet, size_t len, size_t packet_size, const uint8_t ip[4])
{
    enum { HEADER = 12, ANSWER = 16, TYPE_A = 1 };

    // Only a standard query with one question
    if (len < HEADER || (packet[2] & 0xF8) != 0 || packet[4] != 0 || packet[5] != 1) {
        return 0;
    }

    // Find the end of the question. Extra records can follow it (EDNS), and
    // are left out of the reply.
    size_t pos = HEADER;
    while (pos < len && packet[pos] != 0) {
        if (packet[pos] > 63) {
            return 0;
        }
        pos += packet[pos] + 1;
    }
    pos += 1 + 4;  // end of the name, type, class
    if (pos > len || pos + ANSWER > packet_size) {
        return 0;
    }
    const bool is_a = packet[pos - 4] == 0 && packet[pos - 3] == TYPE_A;

    packet[2] = 0x80 | (packet[2] & 0x01);  // response, recursion desired as asked
    packet[3] = 0x80;                       // recursion available, no error
    memset(packet + 6, 0, 6);               // no answer, authority, additional
    if (!is_a) {
        return pos;
    }
    packet[7] = 1;

    const uint8_t answer[ANSWER] = {
        0xC0, HEADER,  // name: the one in the question
        0, TYPE_A, 0, 1,
        0, 0, 0, 0,    // TTL 0, so no device remembers the fake address
        0, 4, ip[0], ip[1], ip[2], ip[3],
    };
    memcpy(packet + pos, answer, ANSWER);
    return pos + ANSWER;
}
