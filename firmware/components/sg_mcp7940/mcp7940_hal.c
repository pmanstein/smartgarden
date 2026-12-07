#include "sg_rtc.h"
#include "mcp7940.h"

const sg_rtc_t sg_rtc = {
    .name = "MCP7940",
    .init = mcp7940_init,
    .get = mcp7940_get,
    .set = mcp7940_set,
};
