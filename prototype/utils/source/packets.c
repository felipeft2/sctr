#include <inttypes.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <cJSON.h>

#include "packets.h"

int serialize_packet(char* buffer, size_t len, struct output_packet outp){
    // One line, fixed key order. "result50"/"result51" keep their old
    // meaning (state of each function) for consumers of the first format.
    int sz = snprintf(
        buffer, len,
        "{\"type\":\"protection_event\",\"mcu_id\":%d,\"ts\":%" PRId64 ","
        "\"function\":%d,\"event\":\"%s\",\"trip\":%s,"
        "\"result50\":%d,\"result51\":%d,\"current\":%.6g,\"seq\":%" PRIu32 "}",
        outp.mcu_id, (int64_t)outp.ts,
        (int)outp.function, outp.event == EVENT_START ? "start" : "end",
        (outp.tripped50 || outp.tripped51) ? "true" : "false",
        outp.tripped50, outp.tripped51, outp.x, outp.seq
    );
    // snprintf returns the length it *wanted* to write; a caller that sends
    // that many bytes would read past the buffer.
    if(sz < 0 || (size_t)sz >= len)
        return -1;
    return sz;
}

static bool get_int32(const cJSON* item, int32_t* out){
    if(!cJSON_IsNumber(item))
        return false;
    double v = item->valuedouble;
    if(!isfinite(v) || v != floor(v) || v < INT32_MIN || v > INT32_MAX)
        return false;
    *out = (int32_t)v;
    return true;
}

// JSON numbers are doubles: integers are exact only up to 2^53.
#define JSON_INT_MAX 9007199254740992.0

static bool get_int64(const cJSON* item, int64_t* out){
    if(!cJSON_IsNumber(item))
        return false;
    double v = item->valuedouble;
    if(!isfinite(v) || v != floor(v) || v < -JSON_INT_MAX || v > JSON_INT_MAX)
        return false;
    *out = (int64_t)v;
    return true;
}

// TODO read field names from a config file instead of hardcoding them
bool parse_packet_data(
    const char *buffer,
    size_t len,
    struct packet_data *pkt
) {
    cJSON *json = cJSON_ParseWithLength(buffer, len);
    if (json == NULL)
        return false;

    const cJSON *jmcu_id = cJSON_GetObjectItemCaseSensitive(json, "id");
    const cJSON *jts = cJSON_GetObjectItemCaseSensitive(json, "ts");
    const cJSON *jx = cJSON_GetObjectItemCaseSensitive(json, "current");

    int32_t mcu_id;
    int64_t ts;
    bool ok = get_int32(jmcu_id, &mcu_id)
        && get_int64(jts, &ts)
        && cJSON_IsNumber(jx)
        && isfinite(jx->valuedouble);

    if (ok) {
        *pkt = (struct packet_data){
            .x = jx->valuedouble,
            .mcu_id = mcu_id,
            .ts = ts
        };
    }

    cJSON_Delete(json);
    return ok;
}
