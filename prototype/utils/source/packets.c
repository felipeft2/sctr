#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <cJSON.h>

#include "packets.h"

int serialize_packet(char* buffer, size_t len, struct output_packet outp){
    const char json_format[] =
    "{\n"
    "    \"mcu_id\": %d,\n"
    "    \"ts\": %d,\n"
    "    \"result50\": %d,\n"
    "    \"result51\": %d\n"
    "}";
    int sz = snprintf(
        buffer, len, json_format,
        outp.mcu_id, outp.ts,
        outp.tripped50, outp.tripped51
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

    int32_t mcu_id, ts;
    bool ok = get_int32(jmcu_id, &mcu_id)
        && get_int32(jts, &ts)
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
