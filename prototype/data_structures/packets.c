#include <ctype.h>
#include <stdint.h>
#include <arpa/inet.h>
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
    char result[16];
};
void serialize_packet(char* buffer, size_t len, struct output_packet outp){
    const char json_format[] =
    "{\n"
    "    \"mcu_id\": %d,\n"
    "    \"ts\": %d,\n"
    "    \"result\": \"%s\"\n"
    "}";
    int sz = snprintf(buffer, len, json_format, outp.mcu_id, outp.ts, outp.result);
    return;
}

// void serialize_packet(const struct packet_data *pkt, uint8_t buffer[12]) {
//     uint32_t net_id = htonl((uint32_t)pkt->mcu_id);
//     uint32_t net_ts = htonl((uint32_t)pkt->ts);
// 
//     uint32_t raw_x;
//     memcpy(&raw_x, &pkt->x, sizeof(raw_x)); // Extract float bits
//     uint32_t net_x = htonl(raw_x);          // Convert bits to big-endian
// 
//     memcpy(buffer + 0, &net_id, 4);
//     memcpy(buffer + 4, &net_ts, 4);
//     memcpy(buffer + 8, &net_x,  4);
// }

bool parse_packet_data(
    const uint8_t *buffer, 
    size_t len, 
    struct packet_data *pkt
) {
    cJSON *json = cJSON_Parse(buffer);
    if(json == NULL){
        const char *error_ptr = cJSON_GetErrorPtr();
        if(error_ptr)
            printf("Error: %s\n", error_ptr);
            cJSON_Delete(json);
            return 1;
    }

    cJSON *jmcu_id = cJSON_GetObjectItemCaseSensitive(json, "mcu_id");
    cJSON *jts = cJSON_GetObjectItemCaseSensitive(json, "ts");
    cJSON *jx = cJSON_GetObjectItemCaseSensitive(json, "current");

    double x = cJSON_GetNumberValue(jx);
    int ts, mcu_id;
    if (cJSON_IsNumber(jmcu_id))
        mcu_id = jmcu_id->valueint;
    if(cJSON_IsNumber(jts))
        ts = jts->valueint;
    *pkt = (struct packet_data){
        .x=x,
        .mcu_id=mcu_id,
        .ts=ts
    };

    cJSON_Delete(json);
    cJSON_Delete(jmcu_id);
    cJSON_Delete(jts);
    cJSON_Delete(jx);
}