#include "tds_calc.h"

float tds_from_voltage(float v, float temp_c, float factor)
{
    float comp = 1.0f + 0.02f * (temp_c - 25.0f);
    float cv = v / comp;
    float ec_us = 133.42f * cv * cv * cv - 255.86f * cv * cv + 857.39f * cv; /* µS/cm */
    float tds = ec_us * 0.5f * factor;
    return tds < 0 ? 0 : tds;
}
