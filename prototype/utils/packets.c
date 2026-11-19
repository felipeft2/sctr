#include <stdint.h>
#include <stdbool.h>
#include <cJSON.h>

typedef int32_t timestamp;
typedef double current; // cast to float
struct packet_data{
    int32_t mcu_id;
    timestamp ts;
    current x;
};

struct output_packet{
    int mcu_id;
    int ts;
    bool tripped50;
    bool tripped51;
};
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
    return sz;
}

bool parse_packet_data(
    const uint8_t *buffer,
    size_t len,
    struct packet_data *pkt
) {
    cJSON *json = cJSON_Parse((const char *)buffer);

    if (json == NULL) {
        const char *error_ptr = cJSON_GetErrorPtr();
        if (error_ptr)
            printf("Error: %s\n", error_ptr);

        return false;
    }

    cJSON *jmcu_id = cJSON_GetObjectItemCaseSensitive(json, "mcu_id");
    cJSON *jts = cJSON_GetObjectItemCaseSensitive(json, "ts");
    cJSON *jx = cJSON_GetObjectItemCaseSensitive(json, "current");

    double x = cJSON_GetNumberValue(jx);
    int ts = 0, mcu_id = 0;

    if (cJSON_IsNumber(jmcu_id))
        mcu_id = jmcu_id->valueint;

    if (cJSON_IsNumber(jts))
        ts = jts->valueint;

    *pkt = (struct packet_data){
        .x = x,
        .mcu_id = mcu_id,
        .ts = ts
    };

    cJSON_Delete(json);

    return true;
}